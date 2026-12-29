# Epic 0562: the second-tier speedups re-based on the VP 5.5 PGO pin (C1 plan)

Written 2026-12-05 21:4x to 2026-12-06 00:4x EST by lead-0562 (account B, branch `epic-0562-second-tier-speedups`) for
the MC's review (C1 of `docs/briefs/epic-0562-second-tier-speedups.md`). Nothing was built for it; one profile-only
testbed job ran on oldpc (section 2.2). The item census is two worker files: `perf/evidence/0562/census-a.md`
(w-0562-census-a: P3's rest, P4, P5, P6, P14, the re-base risk of TRADE and P3) and `perf/evidence/0562/census-b.md`
(w-0562-census-b: P7, P8, P11, P13, PO1, 5039's items). Marks: `[C]` read in code or a record, `[L]` measured (named),
`[I]` inferred. The external port's documents stay outside the repository (D179): items are cited by ID.

## 0. In brief

- **The base moved.** The proposal (2026-11-17) was written on 5.4.8's 04b1211b8 without PGO. Today's x64 pin is
  35ed84e90 (VP 5.5, `release-pgo`); the next pin, bc9f5dde3 (ticket 0960, READY), adds upstream's revised Lazy2DArray
  and three speedups of the D327 strand (0964 policy, 0965/0976 missionary, 5181 small heap). Every package branch is
  cut from bc9f5dde3 (or from the package before it on a shared file), so nothing is re-based twice.
- **Upstream VP 5.5 and our own pins already did part of the list** `[C, census-a 0.1]`: A10 (32-bit path-finder stamp,
  ticket 4806, pin batch 4), TA3's floods (now a plain breadth-first search), TA12, most of TA13, most of HL10/HL11,
  PF8 (gone with TA3's floods), PF11's copy and PF15's growth (5181), CB9 (5181), PO2 (0964).
- **Two finished packages are not in the pins:** TRADE (4808, -9.87 % plain / -10.32 % PGO per H turn on 5.4.8) and P3
  (4809: TA14, MB2, A5; M -10.04 % on 5.4.8). The trade family is still a quarter of a huge late turn (25.5 % at
  bc9f5dde3), so the TRADE re-base is the first child. Their hunks sit in functions unchanged since 5.4.8 except where
  named in section 3.1 `[C, census-a 1.2]`.
- **What passes the value floor (0.3 % of a G or L turn)** at bc9f5dde3, removable share G / L `[I]`: TRADE ~9 / 3.5;
  P3 re-base with MB1, TA2, TA17 ~2-3 / 4-6; P4 ~2 / 6; P5 ~4.5-5.5 / 3-4; P6 ~1.6-2.4 / 2-2.8; P14's rest ~1.5-2.4 /
  1.5-2; P7 ~1.4-2 / 0.5-0.7; P11's DI1 ~1 / 0.45 (plus PO3 and DI2 on event turns); PO1 ~1.5 G on policy turns.
  **Dropped by the floor:** P8 trimmed (no firm item) and P13 (the cost under `IsInDangerFromPlayers` is the danger
  rebuild, not the scan a table would save). Sum of the passing removable shares: roughly 25-30 % of a G turn and
  20-25 % of an L turn before overlaps `[I]`; the other port found its own estimates too high (their R6), so the
  planning figure is half that.
- **Children 5320-5331** (section 5): ten package children, one close, one idea; about 85-130 worker hours plus the
  testbed series. All p5 (D327); the idea 5329 at p1 (D275).

## 1. The base: what moved since the proposal

| What | At the proposal (2026-11-17) | Now (2026-12-05) |
|---|---|---|
| x64 pin | 04b1211b8 (VP 5.4.8) | 35ed84e90 (`x64-vp55-defer-render-events`, Release-5.5-62) `[C, deps/dll.lock]` |
| next pin | - | bc9f5dde3 (`x64-0960-on-0.1b7`, 0960 READY; identity G/L/S IDENTICAL against beta 7, D24 PASS) `[C, tracker 0960]` |
| shipped DLL | `release` (LTO, no profile) | `release-pgo` (D184); bc9f5dde3 has its own profile `vp64-bc9f5dde3` (9766958f) |
| speed defines in the pins | none | `VP64_SPEED_DANGER` + `_DG7` (4807, since 0.1b); at bc9f5dde3 also the policy, missionary and small-heap markers `[C]` |
| A10 | a question to the owner | in the pins since batch 4 (fork `fix-a10-x64` 2915322be, 4806): 32-bit stamp, 0 skipped (`CvAStar.cpp`:357-359) `[C, census-a]` |
| PO2 | not measured | 0964 `VP64_SPEED_POLICY`, -2.83 % of a G turn, grade A; in bc9f5dde3; `CheckUnitBuildSanity` 5.12 -> 0.15 % of G `[L, both profiles]` |
| missionary target choice | - | 0965/0976, -6.41 % of an L turn, grade A; in bc9f5dde3 (homeland L 27.4 -> 21.9 %) `[L]` |
| OT5, PF11's copy, PF15's growth, CB9 | P0 / P5 / P8 items | 5181 `VP64_SPEED_SMALLHEAP`, -3.5 / -4.5 % per AI turn; in bc9f5dde3 |
| MB6, VX1 | P0 item | 5038 `VP64_SPEED_SAVEBLK`, outside this epic |
| TRADE (TR3, TR4, TR7, TR8) | 0437's prototype 4673 | 4808's `perf/speed-trade` on 1b87dd185 (5.4.8), define off everywhere |
| P3 (TA14, MB2, A5) | wave 2 | 4809's `perf/speed-p3` on 1fd51353e (5.4.8), define off everywhere |

Among this epic's DLL files only `CvAStar.cpp` (28 lines), `CvAStar.h` (9), `CvCity.cpp` (27), `CvPlayer.cpp` (28) and
`CvPolicyAI.cpp` (9) differ between 35ed84e90 and bc9f5dde3 (0960's picks and the three speed markers) `[C, diff of
the two source copies]`; the census read every line it cites at bc9f5dde3.

## 2. The profile

### 2.1 What was used

0911's profile (`turn-time-now.md`: x64 79e4e8100 `release-pgo`, oldpc quiet, 2026-11-29; G = the huge
`VP55-HUGE_0350-B` 351-354 stands for H, L = the Large `HI-0771-LC21B55-T200` 201-209 stands for M: VP 5.5 has no
Standard mid-game save) for the census, and the confirmation profile below for every number in section 3. Queries:
`perf/evidence/0562/census_share.py` (inclusive and self share per function pattern), `census_b_under.py` (a frame
below another), and the scripts `shares_a.sh` / `more_a.sh` / `shares_b.sh` (`bash <script> <worktree> [inline
folder]`). Outputs: `shares-0911-a.txt` / `-b.txt` (the lead's first patterns) and `shares-bc9f5dde3-a.txt` / `-b.txt`
(the census patterns on the fresh profile). Shares are of the window's sampled cycles (attribution, not timing). Value
floor (epic 0504): 0.3 % of a G or L turn.

### 2.2 The confirmation profile on bc9f5dde3 `[L, oldpc, 2026-12-05 23:52-23:55 EST]`

Testbed job `20261205-235107-000f` (MC-B's grant #31956), `perf/evidence/0562/profile/job0562p.py` (0911's job with
0960r's builds: DLL 34333393, profile vp64-bc9f5dde3, server.exe ee255619; inputs checked by SHA-256), quiet, alone and
undisturbed (foreign cores 0.07), RTX 2080 driver 32.0.16.1088; profiles only: G-pgo three runs (11,522 walks, turns
351-354), L-pgo two (9,481 walks, 201-209); inline-expanded on the workstation with `inline0911.py` (light, under
quietlock). Raw stacks and families: `C:/c5-64bit-work/0562/oldpc-000f/` and `C:/c5-64bit-work/0562/inline/` (not
committed). AI logging off; the Release-5.5 test database with statistics logging on (as 0911; players have it off,
so `LogBuildingYields` 2.2 / 1.5 % is not a player's cost).

| Family (inclusive %) | G 0911 | G bc9f5dde3 | L 0911 | L bc9f5dde3 |
|---|---|---|---|---|
| unit AI | 49.3 | 51.3 | 54.7 | 51.9 |
| - homeland AI | 30.2 | 30.8 | 27.4 | 21.9 |
| - tactical AI | 21.4 | 22.7 | 29.7 | 32.6 |
| path search | 43.0 | 46.2 | 34.7 | 29.5 |
| trade-path cache | 25.2 | 25.5 | 10.4 | 10.8 |
| tactical analysis map | 6.6 | 6.1 | 11.0 | 12.7 |
| builder AI | 9.5 | 10.2 | 4.2 | 5.0 |
| diplomacy AI | 4.2 | 4.6 | 13.0 | 13.3 |
| policy / tech AI | 6.4 | 1.8 | 0.1 | 0.2 |
| danger plots | 3.0 | 3.0 | 5.5 | 5.9 |
| heap allocation and free | - | 2.2 | - | 4.7 |

Reading `[I]`: the policy share fell as 0964 measured, L's homeland share by the missionary package; everything else
rose by about the removed fraction or stayed within the sampling noise (about +-16 % relative near the floor, census-b).
No item changed its floor verdict between the two profiles except MI9, which reaches 0.44 % on L at bc9f5dde3 (0.30 at
79e4e8100): it goes into P5 with MI10.

**The current profile is `turn-time-profile-b10.md`** (ticket 6008, 2026-12-23: DLL batch 7 `1978330079`, release-pgo `7b751bf3`,
the same saves and turns, 16 runs a map with intervals); this 2.2 is the older one it compares against. Two of its items without a
ticket were counted by 6037 (that file, section 7).

## 3. Packages on the coming pin

"Removable" = the part of the turn the item can cut `[I]`, from the census's per-item reading of what the change
removes; shares `[L]` are inclusive at bc9f5dde3 (G / L %). Detail, line numbers and exactness notes are in the census
files; the rows below are the decision.

### 3.1 The finished packages, re-based

| Package | Items | Share now G / L | Removable G / L | Re-base risk `[C, census-a 1.2]` |
|---|---|---|---|---|
| TRADE (4808) | TR3, TR4, TR7, TR8 | trade-path family 25.5 / 10.8 | ~9 / 3.5 (4808: -9.87 % per H turn where the family was 27 %) | its hook functions unchanged since 1b87dd185; `GetMultiplePaths` changed only by 5181's two blocks (the hook points untouched); the two `Sleep(1)` blocks unchanged but their functions changed in 5.5; `CvGameCoreDLLPCH.h` an adjacent-line merge |
| P3 (4809) | TA14, MB2, A5; add MB1 (same function as MB2), TA2, TA17 (headless host only, after TRADE), TA11 last after a counting build; VX4's plot-score copies (MB2's family) | TA14 0.51 / 0.44; simulation allocation 0.96 / 2.75; MB1's wipe 0.56 / 1.16 (0911); TA2 0.36 / 0.48; TA17 0.76 / 1.36 of cycles (0911) plus the sleeps' wall time | ~2-3 / 4-6 | TA14's replay still valid (`GetBestCultureBombPlots` changed one line in a branch it never takes); A5's proof inputs unchanged; MB2's slots gained `pRootTactPlotSlots`, re-set in `initFromScratch`/`initFromParent`, so the argument holds (its kept-bytes count should add the slot table) |

### 3.2 P4, tactical analysis map (own files, identical since 5.4.8)

TA4 + TA6 (unit-major strength pass; every zone field an integer sum `[C]`), then TA5 + TA7. `CalculateMilitaryStrengths`
2.07 / 8.66, the map refresh 4.12 / 11.77, zones construction and neighbourhood 1.74 / 2.65. Removable ~2 / 6. Fail: none.

### 3.3 P5, path finder and units, quick

In order: PF1's `PathValid` part (a new exact deletion: `PathValid` recomputes `canEnterTerritoryAndTerrain` after the
cached test already required both answers, `CvAStar.cpp`:1686/1696 `[C]`; 1.12 / 0.91, verify mode), PF2 (one
`canEnterTerrain` evaluation, its fill part 0.78 / 0.75), PF13 + PF14 (army steps 3.13 / 2.35), PF9 (route costs 0.69 /
0.22, G), PF15 + TR5 (outside the search after 5181: `equal_range` per closed node and the sort; after TRADE, on top
of it), PF4 (obsolete child before `PathCost`: count first), PF12 (marginal: count first), MI9 + MI10 (`AI_promote`
0.25 / 0.44; needs the check that `canPromote` is false whenever no promotion is ready, and its Lua
`CanHavePromotion` raise at `CvUnit.cpp`:27884-27911 kept). Removable ~4.5-5.5 / 3-4 before overlap with P6. Fail:
PF3, MI7; gone: PF8; done: PF11's copy.

### 3.4 P6, path finder kept values (after P5, developed on PGO arms)

PF1's `GetCostsForMove` part (2.52 / 3.58 under `PathCost`), PF1's end-turn part (`PathEndTurnCost` 1.62 / 1.81), PF6
(bound or dead neighbours; `PathValid` 2.85 / 2.87, the stop-node condition is subtle). Removable ~1.6-2.4 / 2-2.8.

### 3.5 P14's rest (A10 is in the pins)

PF5 + PF7 (neighbour fills deferred to expansion, none for dead nodes; fills 3.75 / 4.26 under the two-layer add),
MI6 (G only, at the floor: 0.55 / 0.03), TA3's rest (the BFS's result building; optional, with TA2). Removable
~1.5-2.4 / 1.5-2. HL10/HL11 and TA3's floods are done upstream; P14 no longer touches `CvHomelandAI.cpp`.

### 3.6 P7, homeland, builder and military

HL7 (adjacent build lists kept within a worker pass, verify mode; `canBuild` under `ScorePlotBuildBase` 0.97 / 0.56),
MI4 (+ MI3, MI1: the approach walks; smaller than the review said because upstream already returns early on a wrong
staging terrain), and the `GetWeightedDirectives` group (HL1, HL3, HL4 and a new item: its four list and set
parameters passed by value, `CvHomelandAI.cpp`:3248-3254, which is MB4's homeland part at this pin), passing only
together. HL8 goes with HL7. Removable ~1.4-2 / 0.5-0.7. Fail: VX2 (0.02), MI5 stays a note. Files
`CvHomelandAI.cpp`, `CvBuilderTaskingAI.cpp`, `CvMilitaryAI.cpp` (not `CvAIOperation.cpp`).

### 3.7 P11, bursty yield passes

DI1 (city-state bonus passes: `DoSetBonus` 1.39 / 0.56, its yield updates 1.19 / 0.46 beneath) passes on the existing
windows, which already hold friendship changes; exactness needs a read of whether the fast yield path reads the
friendship rates (census-b 7). PO3 (era change, 0.15 on the one G era turn) and DI2 (no Congress session in either
window) are built only after an event-save measurement. Does not need P8.

### 3.8 PO1 (P12's row, kept)

`CvPlayer::CountAll*` under `ChooseNextPolicy` 1.58 % of G (policy-choice turns only), ~0 on L. An extension of 0964's
`VP64_POLICY_DECISION_SCOPE` (`CvPolicyAI.cpp`:124).
2026-12-08 (impl-5328, ticket 5328): built as `VP64_SPEED_PO1` on fork `perf/speed-po1` 6a384437d (package commit
`perf/speed-po1-pkg` 06d0ed3aa); exact; identity G/L/S IDENTICAL, verify 0 differences, D24 PASS, memory +0.30 %;
grade A on PGO arms **G -1.21 %** (significant), L -0.14 % (not). Details: `turn-time-0964.md` section 8.

### 3.9 Dropped, and 5039's items

- **P8 trimmed: drop.** No firm item at bc9f5dde3: CB16 0.28 / 0, EC4 (`GetBuildingYieldValue` 0.45 / 0.56 inclusive,
  less removable), CB5/CB6's loop about 0.06, CB10 under the floor, CB9 done by 5181, CB3-CB7, CB12, CB13 almost no
  samples; VX4's citizens list 0.48 / 0.25 inclusive, 0.15-0.25 removable. They stay candidates for plain upstream
  changes (the Architect's change 4).
- **P13: drop.** Under `IsInDangerFromPlayers` (0.41 / 2.29) the cost is the danger-map rebuild its `GetPlotDanger` read
  triggers (0.36 / 1.73 beneath), not the ring scan DG1/DG2's table would remove (at most 0.05); EC2 0.19 / 0.08 in the
  product (the rest is the statistics log), CB7 no samples, CB14 about 0.15.
- **5039:** VX2 fails (P7), VS1 and VS5 fail, VX4's citizens list falls with P8, VX4's plot-score copies go to 5321
  (MB2's family), **VS7** (`CvUnit::GetDanger` 1.25 / 2.06 beneath; the hoistable part ~0.2-0.4 `[I]`) sits in
  `CvDangerPlots.cpp`, the danger package's file, not P7/P8/P4: proposed as its own measure-first child (5331). 5039
  can close once 5331 is filed. **2026-12-08 (5331, measured):** split by source line from the bc9f5dde3 profile, the
  query under `CvUnit::GetDanger` is 1.249 / 2.056, its non-unit lines at most 0.253 / 0.458 and the exactly removable
  part <= 0.10 / <= 0.21 `[I]`: **VS7 under the floor, measured-only, not built** (`speedup-danger.md` section 10).
- **Below the floor in census-a:** TA8, TA9, TA10, MB3, MB4's tactical part, DG8 (0.12 / 0.71 inside the simulation at
  bc9f5dde3, 0.22 / 0.42 at 79e4e8100: borderline on L, left to 5321's counting build), PF3, MI7.
  2026-12-06 (5321's count, laptop J0 G 350-352 / L 200-202 `[L]`): DG8's calls repeat an earlier call's inputs in 53.5 % /
  49.8 % of cases (115,504 of 215,713 / 21,268 of 42,731), so a memo removes about 0.35-0.4 % `[I]`, at the floor:
  **DG8 dropped from P3** (lead-0562, #33734). TA11 passes its count (upper bound 77.7 % / 67.0 % reusable;
  `speedup-p3-tactical.md` 7.5).
- **Outside the lists, noted:** the path finder's open-list heap (upstream 5.5's positional binary heap; `SiftDownOpenNode`
  6.9 / 2.7 % at 79e4e8100): any faster queue must pop in exactly the same order, ties included: the idea child 5329
  at p1. `IsTestCityStrategy_UnderBlockade` 0.55 / 0.68 has no row in any list (a candidate for the same idea list).
  **2026-12-23 (6015, counted): no memo.** The function uses the city only for its owner (owner, capital, the owner's
  tactical analysis map, two zone flags) `[C]`; 6008's stacks (oldpc, `7b751bf3`) put all of its 0.460 / 0.269 % beneath
  `GetZoneByCity` -> the map's rebuild, 0 samples outside it `[L]`. Local counting build (pin `1978330079` + 121 counter
  lines, fast, DLL `977a7baa`, never committed to the fork or carried; workstation, saves `VP55-HUGE_0350-B` 350-355 and
  `HI-0771-LC21B55-T200` 200-210, VP64Server `14ccb12a`) `[L]`: G 563 calls, 422 (75.0 %) repeat an earlier call's
  inputs (owner, turn, capital, same map build; 0 with another answer), L 846 / 474 (56.0 %); but 99.2 / 99.4 % of the
  function's cycles are the 108 / 196 calls that rebuilt the map, and every one of those rebuilds was next read by another
  reader (the tactical AI), so the rebuild only moves here. A memo removes at most the repeats' look-ups: 0.77 / 0.57 % of
  the function = **0.0035 / 0.0015 % of a turn `[I]`**, far under the 0.3 % floor. Invalidation risk, had it been built:
  the key needs the map's build (every `Invalidate`, incl. war-state changes) and the capital. Evidence
  `server/evidence/6015/`; 6008's successor profile re-checks the share.
  `GetTotalBuildingCount` inside `LogBuildingYields` costs only with statistics logging on, which players do not have.

## 4. Order and files

### 4.1 What the two finished branches edit `[C, the forge's compare view, 2026-12-05]`

| Branch | Base | Commits | DLL files (added lines) |
|---|---|---|---|
| `perf/speed-trade` (4808) | 1b87dd185 | 2 | `CvAStar.cpp` +46, `CvTacticalAI.cpp` +8, `CvTradeClasses.cpp` +97, `CvMap.cpp` +4, `Lua/CvLuaSupport.cpp` +25, `CvGameCoreDLLPCH.h` +4, `VP64SpeedTrade.h/.inl` (new, 46 + 951), `VP64SpeedVerify.h` +27 |
| `perf/speed-p3` (4809) | 1fd51353e | 6 | `CvTacticalAI.cpp` +244, `CvTacticalAI.h` +4, `CvPlayerAI.cpp` +101, `CvGame.h` +5, `VP64SpeedVerify.h` +358 (the kit header; at bc9f5dde3 it is in the pin with the danger package) |

Every line is an addition behind its define, so a re-base is a text move, not a redesign `[I]`.

### 4.2 Shared files force an order

| Files | Packages, in this order |
|---|---|
| `CvAStar.*`, `CvUnit.*`, `CvUnitMovement.*` | TRADE (its `GetMultiplePaths` hook) -> P5 (PF15 + TR5 on top of TRADE) -> P6 -> P14's PF5/PF7 |
| `CvTacticalAI.*` | TRADE (+8, the `LockYield` hooks at the two `Sleep(1)` sites) -> P3 (with TA17 after TRADE) -> P14's TA3 rest |
| `CvPlayerAI.cpp` | P3 (+101) -> anything later |
| `CvArmyAI.cpp`, `CvAIOperation.cpp` | P14's MI6 only |
| `CvHomelandAI.cpp`, `CvBuilderTaskingAI.cpp`, `CvMilitaryAI.cpp` | P7 only |
| `CvTacticalAnalysisMap.*` | P4 only |
| `CvMinorCivAI.cpp`, `CvTeam.cpp`, `CvVotingClasses.cpp` | P11 only |
| `CvPolicyAI.cpp` | PO1 only (on 0964's scope, in the pin) |
| `CvDangerPlots.*` | VS7 (5331) only, beside the pinned danger package |
| `VP64SpeedVerify.h` (the speed kit's shared header) | every package may add counters; rule: a package keeps its own definitions in its `VP64Speed<Package>.h` and edits the shared header only for a kit change, so the pin batch merges cleanly |

Branches are cut as a **stack** where files are shared: a package that follows another on a shared file is cut from
that package's head (its define off), so the MC's pin batch takes them as one linear series; a package on its own
files is cut from bc9f5dde3.

### 4.3 Waves (2 workers at a time)

1. **Wave A:** 5320 TRADE re-base and 5323 P4 (no shared file).
2. **Wave B:** 5321 P3 re-base (from 5320's head) and 5322 P5 (from 5320's head; shares only `VP64SpeedVerify.h`).
3. **Wave C:** 5324 P7 and 5325 P6 (from 5322's head).
4. **Wave D:** 5326 P14's rest (from 5325's head; after 5321 for TA3's rest) and 5327 P11.
5. **Wave E:** 5328 PO1 and 5331 VS7 (measure first).
6. **Close:** 5330. The idea 5329 waits at p1 for a free place.

Each package's dev pair and grade A series take oldpc in turn; the LTO link place (D107) and oldpc are the scarce
resources, not agent places. All children need 0960's merge (their base is bc9f5dde3); until it merges, a child may
start on the source copy of bc9f5dde3, which equals the fork branch `x64-0960-on-0.1b7`.

## 5. Child tickets (drafts, 5320-5331)

Every package child carries the 0504 rules unchanged (`docs/briefs/epic-0504-speedups.md` "Rules for every package"):
fork branch `perf/speed-<package>-55` behind `VP64_SPEED_<PACKAGE>` with `_VERIFY` (and `_SPOIL` for the negative
control); define off byte-identical to the base's release DLL except the build identity; identity G/L/S IDENTICAL
(statscmp) and D24; coverage shown; verify 0 differences and the negative control caught; the statics list with the
two-thread answer; the memory after 10 turns; then the oldpc dev pair and grade A on PGO arms (each arm its own
profile, rule 5) with a profile delta. One commit per package for the MC's pin batch; define OFF in every product
build until the MC's word. Estimates are worker hours (build, identity, dev pair, hand-back); the grade A series runs
on the testbed besides. Every child: needs 0960 merged (or its source copy), priority p5 unless named.

| Id | Title (draft) | Fork files | Needs | Est. h |
|---|---|---|---|---|
| 5320 | TRADE on 5.5: re-base 4808's `perf/speed-trade` (TR3, TR4, TR7, TR8) onto bc9f5dde3; identity, verify and spoil, 0-300 verify game, 43-civ, the windowed S4 pair and the client soak again; grade A G/L on PGO arms | `CvAStar.cpp`, `CvTacticalAI.cpp`, `CvTradeClasses.*`, `CvMap.cpp`, `Lua/CvLuaSupport.cpp`, `CvGameCoreDLLPCH.h`, `VP64SpeedTrade.*` | 0960 | 8-14 |
| 5321 | P3 on 5.5: re-base 4809's `perf/speed-p3` (TA14, MB2, A5) from 5320's head, and add MB1 (wipe to a high-water mark), TA2, TA17 for the headless host only, VX4's plot-score copies; TA11 last after a counting build; grade A G/L | `CvTacticalAI.*`, `CvPlayerAI.cpp`, `CvGame.h`, `VP64SpeedP3.h` | 5320 | 10-16 |
| 5322 | P5 on 5.5: PF1's `PathValid` deletion, PF2, PF13 + PF14, PF9, PF15 + TR5, PF4 and PF12 after counts, MI9 + MI10; from 5320's head | `CvAStar.*`, `CvUnit.*`, `VP64SpeedP5.h` | 5320 | 12-16 |
| 5323 | P4: TA4 + TA6, TA5 + TA7, from bc9f5dde3 | `CvTacticalAnalysisMap.*`, `VP64SpeedP4.h` | 0960 | 8-12 |
| 5324 | P7: HL7 + HL8, MI4 + MI3 + MI1, the `GetWeightedDirectives` group (HL1, HL3, HL4, its by-value parameters), from bc9f5dde3 | `CvHomelandAI.cpp`, `CvBuilderTaskingAI.cpp`, `CvMilitaryAI.cpp`, `VP64SpeedP7.h` | 0960 | 8-12 |
| 5325 | P6: PF1's `GetCostsForMove` and end-turn parts, PF6; from 5322's head, developed on PGO arms; a 0-300 verify game | `CvAStar.*`, `CvUnitMovement.*`, `VP64SpeedP6.h` | 5322 | 14-22 |
| 5326 | P14's rest: PF5 + PF7, MI6, TA3's rest (optional); from 5325's head | `CvAStar.cpp`, `CvArmyAI.cpp`, `CvAIOperation.cpp`, `CvTacticalAI.cpp`, `VP64SpeedP14.h` | 5325, 5321 | 8-12 |
| 5327 | P11: DI1 first on the existing windows (exactness read of the fast yield path first); then PO3 and DI2 measured on event saves made headless from copies of G and L, built only if they pass | `CvMinorCivAI.cpp`, `CvTeam.cpp`, `CvVotingClasses.cpp`, `VP64SpeedP11.h` | 0960 | 6-10 |
| 5328 | PO1: the policy choice's `CountAll*` answers kept per decision, on 0964's `VP64_POLICY_DECISION_SCOPE` | `CvPolicyAI.cpp` (and `CvPlayer.cpp` only if the scope needs it) | 0960 | 3-5 |
| 5329 | Idea (p1): an exact faster open list for the path finder (same pop order, ties included), measure and prototype | `CvAStar.*` (after 5326) | 5326 | 6-10 |
| 5330 | Close: the accepted set under one umbrella define; the combined grade A series (pin + PGO against pin + PGO + the set) on G, L and the client; the 43-civ variant; 50 turns on the D157 stress map; a long verify game; the memory record; the windowed pair and the client soak (the Architect's change 10); the pin batch request | evidence and research | every accepted package | 6-10 |
| 5331 | VS7, measure first: the unit danger query's hoistable part (`CvDangerPlotContents::GetDanger`), beside the pinned danger package; build only if it passes. **Measured-only 2026-12-08: removable <= 0.10 % G / <= 0.21 % L, not built** (`speedup-danger.md` 10) | `CvDangerPlots.*` | 0960 | 3-5 |

Sum: about 86-134 worker hours (the issue's estimate was 40-90 h, before TRADE and P3 needed re-bases and before
PO1, P11's DI1, VS7 and the idea joined), plus about 10-14 oldpc series hours.

## 6. Priorities

All children **p5** (D327: turn time p5), the idea 5329 **p1** (D275). None of the packages changes camera movement:
the work they cut runs in AI turns, and the human's path preview is one search per hover, far below a frame `[I]`; so
no p6 case. Within p5 the wave order of 4.3 is expected seconds per late turn against risk: TRADE first (the largest
family, a finished design), P4 beside it (the largest L item outside the path finder, own files), P3 and P5 next.

## 7. Not verified

- Every "removable" figure is `[I]`: the census's reading of what an item removes, times the share. PF4, PF5, PF12,
  TA11 and PF15 after TRADE need counting builds; their packages count first.
- The shares are of two windows of two games (G 4 turns, L 9 turns): bursty items (PO1, PO3, DI2, DI1) depend on how
  often their events happen in a long game, not measured.
- Exactness not yet shown: DI1 (whether the fast yield path reads the friendship rates), MI9 (whether a Lua listener
  exists for `CanHavePromotion`), TA17 (whether the DLL can tell it runs headless), MI4 (the const tests' bodies).
- HL10/HL11's upstream bound is census-a's reading; census-b quotes it.
- The TRADE and P3 re-base risk is read from the compare view and the function texts, not from a build.
- No client profile (the EXE and the proxy) on 5.5: client turn shares are not in this plan.

## 8. P4 built (ticket 5323)

Phase 1 by impl-5323 (account B), 2026-12-06 02:38-04:05 EST, MC-B's grant #32248: code and builds on C: only, no
game, no test instance, no timing. Scripts, the exactness argument and the verdict files: `perf/evidence/0562/5323/`.

### 8.1 What was built `[C]`

Fork branch **`perf/speed-p4`** = bc9f5dde3 (`x64-0960-on-0.1b7`) + one commit **`ceac5de93`** (pushed to the fork): `CvTacticalAnalysisMap.cpp`
(7 blocks), `CvTacticalAnalysisMap.h` (2 blocks: `friend struct VP64P4;` in the zone and the map class) and a new
`VP64SpeedP4.h` (the fast passes, the verify compares, the counters). Every block is followed by `#line N` with the
base's logical line (the base files carry no `#line` of their own; impl-5320's `linecheck55.py`, copied into the
evidence folder, OK on both files). `VP64SpeedVerify.h` is not touched: the counters use its public `Log`/`Guard`
API from `VP64SpeedP4.h`; so `VP64SpeedInfo.txt` does not list P4's defines (each build's `kitbuild.json` does).

- **TA4 + TA6** (`CalculateMilitaryStrengths`): the city part stays zone by zone; the unit part is unit-major (each
  unit's filters, domain, both max strengths, embarked, visibility, range bonus and citadel read once, the strengths
  lazily at the first pair that passes the type test) and the per-pair part (zone type match, distance, the four
  modifiers, the add by side and domain) is the original's per pair. TA6: the city zones are bucketed by the row of
  their city; a unit scans only the rows within `iMaxDistance` (all rows with the wrapped row test when the map wraps
  in y), calls the original `plotDistance` and test for each city zone there, and then visits every zone with its own
  plot's zone id (with or without a city), which the row scan skips, so no pair counts twice.
- **TA5 + TA7** (`CreateDominanceZones`, `EstablishZoneNeighborhood`): the `std::set` of non-city plots becomes a byte
  per plot scanned upward by a cursor (the set's `begin()` was the lowest plot index left), the flood keeps the stack,
  the direction order and the area test; the id lookups of the first loop read `m_IdLookup` directly; the closest-city
  call is skipped when the distance already sends the plot to the non-city zones (TA7). The neighbourhood pass looks
  each plot's zone up once (a sorted copy of `m_IdLookup`) instead of `GetZoneByID` four to six times per plot and
  skips pairs inside one zone. `m_IdLookup` itself stays (it is in the save).
- **Defines**: `VP64_SPEED_P4`; `_VERIFY` (the original runs after every fast pass, every zone field, plot zone id, the
  id lookup and every neighbour list compared, package `P4`; the original result is played); `_SPOIL=<n>` /
  `_SPOIL_EVERY=<n>` (the n-th or every n-th stored fast result wrong: a zone's friendly melee strength +1000, a new
  zone's plot count +1, a neighbour list given the unknown zone 0); `_STATS` (counters only). Counters and checks only in
  a statistics build (STATS, VERIFY, SPOIL or SPOIL_EVERY); the product form takes no lock and writes no file.
  Counter rows (`VP64SpeedTotals.csv`, `checks` = the count): `P4_TA4` passes, `P4_TA4Z` zones, `P4_TA4U` units read
  once, `P4_TA4P` pairs added, `P4_TA6D` distances computed in the rows, `P4_TA6X` city-zone pairs the rows never
  looked at; `P4_TA5` zone builds, `P4_TA5Z` non-city zones flooded, `P4_TA7` closest-city calls skipped; `P4_TA5N`
  neighbourhood passes, `P4_TA5S` same-zone pairs skipped.

### 8.2 Why it is exact `[C]` unless marked

The full argument with line numbers is `perf/evidence/0562/5323/exactness.txt`; in short:

- **TA4**: every zone field the pass writes is an integer `+=` (`CvTacticalAnalysisMap.h`:123-239; the strengths are
  `unsigned int`, summed mod 2^32, the counts `int`, +1 per unit), and nothing else is written, so the order of the
  pairs cannot change a total. The per-unit values take no zone argument (`GetMaxAttackStrength(NULL,NULL,NULL,true,
  true)`, `GetMaxRangedCombatStrength(NULL,NULL,true,NULL,NULL,true,true)`, both `const`, `CvUnit.cpp`:16629, 17070) and
  no hook is raised in their text (no GAMEEVENT or Lua call in `CvUnit.cpp` 16249-17662); `[I]` their deeper callees are
  const reads whose `mutable` members are lazy caches of state the pass does not change.
- **TA6**: `plotDistance` (`CvGameCoreUtils.cpp`:544-576) is `(|dX| + |dyWrap(dy)| + |dZ|) / 2` with `dX + dZ = -dy`
  (the x-wrap correction keeps the sum), so it is never below `|dyWrap(cityY - unitY)|`: a city more than
  `iMaxDistance` rows away (wrapped in y only when the map wraps in y) cannot pass the distance test. Every city zone in
  reach still gets the original call and test; the unit's own zone(s) are visited by id, as the original's id compare
  does (two zones with one id would both count).
- **TA5**: the set ordered by plot index (`PrSortByPlotIndex`, `CvPlot.h`:1017) is only emptied after it is filled, so a
  cursor moving upward finds the same `begin()`; plot (x,y) is the array's `plotNum(x,y)` and has that index
  (`CvMap.h`:321-327, `CvPlot.cpp`:146), so pointers and indices agree. `GetZoneByID`'s `RefreshIfOutdated` is a no-op
  while the map is built (`IsUpToDate` true: sized at 649, stamped this turn at 648). Same zones, ids, plot order (the
  integer average in `Extend` depends on it), lookups and neighbour lists in the same order.
- **TA7**: `GetClosestCityByPlots`'s only side effect is the lazy `Update` of `m_cityDistancePlots`; the distance call
  one line before (same wrapper object) runs it first and `Update` clears the flag with no hook
  (`CvDistanceMap.cpp`:123-126, 226-269), so the skipped call is never made on a dirty map. Its VPDEBUG log fires only
  below distance 5, never for a skipped plot.
- **Statics and globals added: none.** Everything lives in locals of one call or in the map object as before; the
  counters and checks go through the kit's logger (its own SRW lock). Two-thread answer: nothing new is live across a
  hook raise (none is raised inside these passes) or reachable from a ui-thread DLL call.

### 8.3 Builds and the define-off check

Tools from a read-only worktree of `origin/task-0960-pins-on-release-line` 0a1cffe5f (its `deps/dll.lock` names
bc9f5dde3; main's still names the previous pin), every build through `quietlock.py run` from main (below-normal), the
46 GB guard on C: before each step. Hashes and times: `perf/evidence/0562/5323/builds.txt`.

- **Pin stubs** (release, no link; `defineoff_control.py --stubs-only`, impl-5320's control driver with two options
  added): 03:00-03:04 EST `[L]`.
- **The marker defines.** The shipped bc9f5dde3 DLL is built with seven marker defines on (`VP64_HIDDEN_EMBARK`,
  `VP64_SPEED_DANGER`, `VP64_SPEED_DANGER_DG7`, `VP64_DEFER_AI_DIPLOMACY`, `VP64_SPEED_SMALLHEAP`, `VP64_SPEED_POLICY`,
  `VP64_SPEED_MISSIONARY`: `tools/x64-dll/build.py` `MARKER_DEFINES`), and the kit (`defineoff.py`, `kitbuild.py` through
  `build_as_pin.py`) sets `VP64_MARKER_DEFINES=0`, so a kit build has them off (impl-5320 #32312, lead-0562 #32315).
  P4's builds were therefore made both ways; phase 2 uses the markers-on builds.
- **Fast builds** `[L, 2026-12-06]`, `kitbuild.py --config fast` on ceac5de93. Markers off (03:05-03:14 EST, trees
  removed): `on` A9EEE0A1..., `verify` 7C33FC22..., `spoil` 49AC6A92.... **Markers on** (the seven passed as `--define`
  as 4808's `kb.sh` did; 03:33-03:41 EST, kept in `C:/c5-64bit-work/5323/bmk-<arm>`): `on` (`VP64_SPEED_P4`)
  DA5AB620..., `verify` (+`_VERIFY`) C08C7A50..., `spoil` (+`_VERIFY`, `_SPOIL=1000`) C7E295F3...; all six rc 0, 102-164 s
  each; each `warnings.txt` has the same 86 sites as the bc9f5dde3 control build, none in `CvTacticalAnalysisMap.*`,
  `VP64SpeedP4.h` or `VP64SpeedVerify.h`.
- **Define-off check, control route** (the 0960 lock's release DLL of bc9f5dde3 is not on disk; the branch with no
  P4 define and bc9f5dde3 itself built with the same r0960 tools, epoch 1795654662 (tools 957531e59), stubs and version
  string, two release LTO links as one LTO START/END pair on 0136, then `dllcmp`): markers off `[L, 03:15-03:30 EST, LTO
  #32297-#32314]` **IDENTICAL-EXCEPT-BUILD-ID** (branch 91050409..., control 472052F9..., 16,625,152 B each; only the PE
  and debug time stamps and the PDB GUID differ); **markers on** (`defineoff_control.py --markers-on`: the seven in `CL`
  for both DLLs) `[L, 03:43-03:57 EST, LTO #32320-#32340]` **IDENTICAL-EXCEPT-BUILD-ID** (branch 92081F8B..., control
  5B725FBA..., 16,677,376 B each, the same build-identity fields). Verdict files `defineoff.txt` (markers off) and
  `defineoff-markers-on.txt`. `[I]` the markers-on control is bc9f5dde3 built by the kit's tools, not the 0960
  layout's shipped file (not on this machine); impl-5320's markers-on control of the same commit has the same size.

### 8.4 Not verified (phase 1)

- No game ran: identity (M, H, E windows, the plan's VP55-HUGE_0350-B 350-355, HI-0771-LC21B55-T200 200-210, the
  Standard fixed-seed 0-50 game), D24, the verify runs (clean and caught), the coverage counters, memory after 10 turns
  and every timing are phase 2 onwards (START-REQUESTs by lead-0562).
- TA6's y-wrap branch: the identity maps wrap in x only, so no planned window runs it; it is shown by the argument in
  8.2 alone.
- The removable share (census-a 1.3: 2.2 / 5.6 % G / L) is the census's `[I]`; nothing was timed.

### 8.5 Phase 2: functional checks (prepared 2026-12-06 04:0x-04:4x EST, run 04:59-05:4x EST)

Place: planned on oldpc after impl-5242d's quiet series (MC-B #32352); **run on the laptop** by MC-B's amended grant
(#32381, #32396: the laptop was free at 04:55), functional testbed jobs (not quiet, never timed); the workstation is
closed to headless games (MC #32341). Driver `perf/evidence/0562/5323/job5323.py` (0964's check
mode, its series child unchanged), `submit5323.py`, `inputs5323.py` (inputs on C: only, staged by `stage_5323.sh` into
`C:/c5-64bit-work/5323/in`; `inputs.json` 40 files, game folder 7,091 files `07f76e5a...`, the same digest as 0964's).

- **Arms**, all in 0960r's bc9f5dde3 `server.exe` ee255619 and its x64 libraries: `pin` = the shipped bc9f5dde3
  release-pgo DLL 34333393; fast builds with the seven marker defines (`C:/c5-64bit-work/5323/bmk-*`): `on`
  DA5AB620..., `verify` C08C7A50..., `spoil` (`_VERIFY`, `_SPOIL=1000`) C7E295F3..., `spoilevery` (`_SPOIL_EVERY=1`, fork
  2d8eec658, DEEB04EA...; replaced `_SPOIL_EVERY=100` 9C478859..., which left G and S unchanged in the 2-turn smoke),
  `stats` (`_STATS`) AD96AB2C..., `wrapy` (`_STATS`, `_TEST_WRAPY`, fork 2d8eec658) 5DA6DBD8....
- **Games**: G VP55-HUGE_0350-B 350 -> 355, L HI-0771-LC21B55-T200 200 -> 210, S the Standard fixed-seed game 0 -> 50
  (`server/specs/continents-standard-fixed-seed.json`); one run per arm, statscmp of each arm against `pin`.
- **Pass lines** (the job's `verdicts.txt`, last line `job5323: PASS`): on, verify, spoil, stats, wrapy IDENTICAL;
  spoilevery DIFFERENT (the identity negative); verify's P4 row checks > 0, 0 differences, 0 spoils; spoil's P4 row
  spoils >= 1 and differences > 0 (caught); the eleven `P4_*` counter rows present; wrapy's `P4_TA6D` not below the
  stats arm's (the wrapped scan adds rows only where a unit and a city lie within `iMaxDistance` of opposite map
  edges: G +0, L +79 in the smoke; "above" was the first rule, too strict). The kit's files are in
  `out/check-<game>/check-<game>/speed/<arm>-r1/` (`series.py` nests its sub folder; the first reader missed it).
- **TA6's y-wrap branch**: no map script of the 5.5 game folder or of VP sets WrapY (they only read `Map:IsWrapY()`),
  so no offline map wraps in y. Instead the test-only define `VP64_SPEED_P4_TEST_WRAPY` (fork 2d8eec658, only in
  `VP64SpeedP4.h`) forces the branch on these x-wrapping maps: it scans a superset of the rows (a wrapped row difference
  is never larger than the raw one) and every candidate still gets the original `plotDistance` and test, so the game
  must stay identical. This covers the branch's code; how it behaves on a map that really wraps in y (where
  `plotDistance` itself wraps y) stays covered by the argument in 8.2 alone.
- **D24** cannot run on the testbed as it stands (`tools/d10/run_d10.py` reads the workstation's civ5-headless and
  release descriptor): `d24_5323.sh` (0964's form: tiny and standard, `--allow-subset`, the on DLL in a copy of the pin
  bin, x86 = 0960r's i0 536ab00f1 24bd72df, outputs on C:) waits for the workstation to reopen to headless runs.
- **Estimates** (0964's check job on oldpc: 5 arms G 2.7 min, L 3.0 min, S about 1 min): about 15-25 min with 7
  arms, the upload of six new DLLs (about 100 MB, 1 min) and the input check; D24 about 40 min on the workstation.

**Results** `[L, laptop, 2026-12-06]` (evidence `perf/evidence/0562/5323/laptop-J0b/`, `laptop-J1/`):

- J0 smoke (20261206-045749-13de, 04:59-05:03): every identity line as wanted, but `job5323: FAIL` from the job's own
  faults: the totals reader missed `series.py`'s nested folder, S's 2 turns made 540 stores (the 1000th never came),
  and `_SPOIL_EVERY=100` left G and S unchanged in 1-2 turns. Fixed (w-5323 e23a4781e); J0b (20261206-051112-f8f3)
  **PASS**.
- **J1, the full check** (20261206-051740-03ad, 05:19-05:31, G 5 min, L 5 min, S 2 min): **`job5323: PASS`**.
  - Identity against the shipped bc9f5dde3 DLL: **on, verify, spoil, stats and wrapy IDENTICAL** on G (15 tables,
    56,752 rows), L (16 tables, 64,693 rows) and S (16 tables, 20,249 rows); **spoilevery DIFFERENT** on all three (the
    identity negative bites).
  - **Verify clean**: P4 checks G 83,553, L 311,112, S 45,921; 0 differences, 0 spoils.
  - **Spoil caught**: 1 spoil and 1 difference on each game (G and L at `TA5.nb`, a neighbour list given zone 0; S at
    `TA4`, a zone's friendly melee strength +1000).
  - **Coverage** (stats arm; the totals stop at the window's second-last turn, the kit writes them at a turn change):
    G: 313 strength passes over 26,510 zones and 145,434 units, 324,342 pairs added, 2,578,394 row distances computed
    and 9,032,432 city-zone pairs never looked at (78 % of them), 322 zone builds, 405,958 closest-city calls skipped
    (TA7), 1,394,534 same-zone neighbour pairs skipped. L: 1,159 passes, 100,226 zones, 640,830 units, 1,596,984 pairs,
    10,134,666 distances, 40,485,357 pairs skipped (80 %), 313,797 TA7 skips. S: 1,231 passes, 112,800 pairs, 192,787
    distances, 588,000 skipped (75 %).
  - **TA6's y-wrap branch** (wrapy): IDENTICAL on all three; its wrapped row scan computed the same distances as the
    stats arm on G and S and 415 more on L (rows near opposite map edges), all rejected by the original test.
- Not run: **D24** (waits for the workstation, MC #32341; `d24_5323.sh`); memory after 10 turns and every timing
  (the oldpc D178 pair and grade A on PGO arms are later phases).

### 8.6 Phase 4: PGO arms, training, the oldpc pair and the grade A series (prepared 2026-12-06 05:4x-06:1x EST; results below when run)

Prepared by impl-5323 (second run); nothing built, trained or timed yet: each job waits for MC-B's grant. Drivers
`perf/evidence/0562/5323/pgo5323.py` (workstation side: builds, adoption, merge, inputs, submits) and `tjob5323.py`
(the testbed job), impl-5320's `pgo5320.py` / `tjob5320.py` (w-5320 b9db8846c, speedup-trade.md 5.7) with this ticket's
paths and arm, plus two additions: `pgo5323.py adopt` and `tjob5323.py --arms`. `dry5323.sh` runs every driver dry
(import check of every module the job loads: series, hostruns, tbpair, statscmp, sampler, job0964): **all exit 0,
2026-12-06 05:49 EST**.

Pin status (2026-12-06 07:5x, MC-B #32687): bc9f5dde3 is now main's x64 pin, merged with 0960 at main add1b58a4 (x64
pin and i0 on upstream's revised #13522); until then it was 0960's candidate pin. w-5323 merged that main the same
hour.

**Arms** (ticket acceptance: PGO arms, each with its own trained profile), all in 0960r's bc9f5dde3 `server.exe`
ee255619 and its x64 libraries (`C:/c5-64bit-work/5323/in/pin/bin`):

- **pin** = bc9f5dde3 + the pin's 7 marker defines, `release-pgo` with its own profile. This is byte for byte the same
  source, defines, build tool (r0960's `build_as_pin.py`) and stubs (the pin's) as impl-5320's pin arm, so it is
  **adopted** from `C:/c5-64bit-work/5320/pgo` instead of built a second time: `pgo5323.py adopt pin rel` copies 5320's
  `rel-pin` DLL and PDB and its merged profile `vp64-5320-pin.profdata` after checking 5320's own build record
  (`pgo5320.json`: rc 0, commit, the 7 defines, config `release-pgo`, the DLL's SHA-256) and the profile's SHA-256
  against the record. 5320's pin profile is trained by `tjob5320.py`'s train mode, which is this file's train mode
  line for line, on the same host, so both arms are still trained by the same harness (the reason 5320 did not reuse
  the shipped pin's profile `9766958f`, which `train.py` made through `server/run_server.py` on the workstation). It
  saves two LTO links (about 13 min of the workstation) and the pin half of the training. Fallback, if MC-B prefers
  an own pin arm or 5320's is not there: `pgo5323.py build pin instr`, `--arms pin,on` in the training, `build pin rel`.
- **on** = fork `perf/speed-p4` **2d8eec658** (bc9f5dde3 + ceac5de93 P4 + 2d8eec658, the test-only define, inert when
  not set; the tree the squash will have), describe `0.1b5h3-42-g2d8eec6589+speed`, CL = markers + `VP64_SPEED_P4`.

**Jobs, in order** (each only after the previous one exits 0; after any other exit the cause is posted and MC-B's word
awaited):

| # | Job | Machine | Command | Rough time | Pass |
|---|---|---|---|---|---|
| P4-A | on instr build (one LTO link) | workstation, between rule A runs, LTO START/END on 0136 (the script posts them and waits for a clear 0136), main's quietlock run, 46 GB guard | `python -I -X utf8 perf/evidence/0562/5323/pgo5323.py build on instr` | 7-9 min (5320's pin instr: 376 s) | rc 0, `pgo/instr-on/pgo5323.json` rc 0 |
| P4-B | training of the on arm (functional, headless, never timed) | laptop's functional slot | `pgo5323.py inputs train --arms on`, commit, push; `pgo5323.py submit train --host laptop --grant <G> --name "5323 PGO train" --expect-min 15 -- --mode train` | 10-15 min (G 350-355, L 200-210, S 0-50, one run each, instrumented) | `tjob5323 train: PASS` (series exit 0 and exactly one non-empty raw per run) |
| merge | the on profile | workstation, seconds | `tb.py --host laptop fetch <JOB> --out C:/c5-64bit-work/5323/tb-<JOB> --include "out/raw/*"`; `pgo5323.py merge on --job-dir C:/c5-64bit-work/5323/tb-<JOB>` | 1 min | llvm-profdata rc 0, `merge.json` |
| P4-C | on release-pgo build (one LTO link) | workstation, as P4-A | `pgo5323.py build on rel` | 7-9 min | rc 0 |
| adopt | 5320's pin arm | workstation, seconds; after 5320's P4-3 `build pin rel` exits 0 | `pgo5323.py adopt pin rel` | 1 min | rc 0 (checks above) |
| P4-D | D178 development pair | oldpc, quiet | `pgo5323.py inputs time`, commit, push; `pgo5323.py submit time --host oldpc --quiet --grant <G> --name "5323 PGO pair" --expect-min 10 -- --mode pair` | about 8 min | `tjob5323 pair: PASS` (both series exit 0; round 1's statscmp on vs pin IDENTICAL in G and L = the release-pgo on build's identity) |
| P4-E | grade A series + sampled runs | oldpc, quiet, right after P4-D passes | `... --name "5323 PGO grade A" --expect-min 35 -- --mode grade` | about 30 min (0964's 12-run G and L series on oldpc: 10.5 and 12 min; 4 sampled runs) | `tjob5323 grade: PASS` |

Windows: G = VP55-HUGE_0350-B timed 351-355 (5 turns), L = HI-0771-LC21B55-T200 timed 201-210 (10 turns); the
post-load turn is not timed (tbpair). Pair 3 runs per arm, grade 12 runs per arm, interleaved, one series per window
(PERFORMANCE.md rule 6: grade A needs >= 6 interleaved runs per arm, quiet). Memory: every run records the server's
private bytes per turn and `memAfter10MB` (D151, the 10th timed turn; L has 10, G only 5, so G's figure is its 5th).
Expected memory `[I]`: no change beyond noise (P4 adds no static; phase 1: its working data are locals of one call or
members of the map object).

**After P4-E** (workstation, light): `python -I perf/tbjobs/analyze.py <fetch>/out/grade-G --ref pin` and the same for
L (mean seconds per AI turn per arm, the difference with its 95 % interval, spread, load); the profile delta
`python -I tools/x64-dll/pgo/profile_delta.py <fetch>/out/profile/G-pin-1/report.txt <fetch>/out/profile/G-on-1/report.txt`
(and L), which must show the time leaving `CvTacticalAnalysisMap::CalculateMilitaryStrengths`,
`CreateDominanceZones` and `EstablishZoneNeighborhood` (census 3.2: `CalculateMilitaryStrengths` 2.07 / 8.66 %, the
map refresh 4.12 / 11.77 %, zones and neighbourhood 1.74 / 2.65 % of G / L) and nothing else growing. Expected `[I]`:
about -2 % of a G turn and -6 % of an L turn (the census's removable share; not yet timed). Default-on only on grade A,
the profile delta and the MC's word.

**Totals**: workstation two LTO links (about 15-18 min) and seconds of merge and adoption; laptop about 15 min
functional; oldpc about 40 min quiet. Folder `C:/c5-64bit-work/5323`: 5.8 GB after the five phase 2 source copies were
removed (05:4x; `bmk-*/src` of verify, spoil, spoilevery, stats, wrapy; the DLLs stay), about 7.5 GB after phase 4.

**Results** `[L]`:

- **P4-A** (workstation, 2026-12-06 06:34-06:42 EST, LTO START/END #32582/#32602): `build on instr` exit 0 in 442 s
  (link 333 s), `pgo/instr-on` DLL `3C461DCCA012B272E1A273A2CB8412B2E846EA7DE0BEEB463EF839F0A3127D03`, repeatability
  check OK (no time-stamped link input). A race: impl-0960r's `RULE A START: 0960` (#32581) was posted a moment
  before this LTO START; MC-B (#32585) let the link finish (both go through quietlock run) and holds every further
  workstation link until 0960's RULE A END.
- **P4-B** (laptop, job 20261206-064305-cf58, 06:43-06:47): exit 0, `tjob5323 train: PASS`; the on arm's
  instrumented DLL played G 350-355 in 49 s (8.9 s per turn), L 200-210 in 43 s (3.9 s), S 0-50 in 17 s (0.22 s), one
  non-empty raw each (about 11.6 MB). Merged on the workstation (`p4m_5323.sh`): `pgo/profile-on/vp64-5323-on.profdata`
  11,250,984 B, SHA-256 `ae05d7d30ad267d80c6a333d56f00bf897c586cdae4cb9e2185fd063ecd9f560`, 47,464 functions, max
  count 1,620,912,760.
- **P4-C** (on rel link): HELD by MC-B #32633 at 06:50 (its waiting script had posted nothing; ended by the STOP file,
  exit 5 by design). Placed inside W261's `0042 SLOT START/END` after impl-5320's two P4-3 links, ending before W259's
  5183 RULE A (#32631); `slot5323.py` waits for that and then runs `pgo5323.py build on rel`.
- `lto_open.py` now also reads `RULE A START: NNNN` (the colon form, impl-5320's fix) and holds on an open `GAP START`
  (MC-B #32608, #32611); only a post that opens with `GAP START`/`GAP END` counts, since orders on 0136 mention the
  words in passing (lead-0042 #32622); offline test `test_lto_open_5323.py`.
  Corrected 2026-12-06 07:2x (impl-5323, third run): `lto_open.py` is now impl-5320's version (w-5320 @fabbe10e4:
  RULE A, GAP and SLOT count only in a post that OPENS with them, after the `[address]` and at most three words) with
  `LTO START/END` made opening-only as well, so a relay that quotes "LTO END: 5320 ..." can never close a running link.
  `slot5323.py` now (a) reads the slot with the same SLOT rule and requires it still OPEN (a `0042 SLOT END` after it
  means wait, then a re-arm by hand for the next gap MC-B names), (b) counts only posts later than #32630, (c) takes
  impl-5320's two `LTO END: 5320 PGO pin|on rel build rc N` only from impl-5320's own posts that open with them, and
  (d) retries an unreadable queue instead of dying. Offline test 34 cases PASS (impl-5320's 21, 3 LTO mention cases, 11
  slot cases including "ENDs quoted by MC-B only" and "slot ended"). Armed 07:28 EST (`C:/c5-64bit-work/5323/p4c3.out`);
  then 0960's RULE A #32581 was still open and no 0042 SLOT START had been posted.
- **Gate check against MC-B #32698** (third run, 2026-12-06 07:5x; after W262's 07:49 overlap, whose gate missed
  'RULE A GAP START'): `lto_open.py` already read impl-5256's and impl-5262's `RULE A GAP START NNNN` (#32671, #32673)
  as open GAPs (the opening prefix takes "RULE A" as two of its three words) - the live check at 07:5x printed both.
  Two gaps were closed: (1) an END with a ticket number of either kind (`RULE A GAP END`, `GAP END`, `RULE A END`) now
  closes that ticket's RULE A and GAP both, so a `RULE A GAP START` is matched whichever END form its holder uses;
  (2) a SLOT other than 0042's (impl-5267's `SLOT START: 5267` #32667, number after the words) now blocks, and only
  the 0042 SLOT is the place of 0562's links. 19 offline cases added from the real posts #32581, #32666, #32667,
  #32670, #32671, #32673 (openings verbatim) and their END forms: 53 cases PASS. The waiter was stopped by STOP-SLOT
  for the fix (07:5x, it had not started anything) and re-armed 07:58 (`C:/c5-64bit-work/5323/p4c4.out`).
- **P4-C placement changed** (MC-B #32851, agreed by the MC #32849, 2026-12-06 09:2x; replaces #32631/#32633's "inside
  W261's 0042 SLOT"): the workstation order after 5240's RULE A END is (a) GAP 5272; (b) impl-5324's GAP 5324 slot (1)
  and W263's 0042 SLOT side by side (plus W262's plain-build GAP, MC-B #32856); (c) 0562's three release-pgo links,
  impl-5320's two then this one; (d) 5183 RULE A; (e) 4791 RULE A; (f) GAP 5324 slot (2); (g) 5273. `slot5323.py` now
  waits for BOTH ENDs of (b) (the first GAP START/END 5324 and 0042 SLOT START/END after #32851; an unnumbered END
  counts only from the START's poster), impl-5320's two rel LTO ENDs and a clear 0136; `lto_open.py` now treats every
  open SLOT, 0042's included, as blocking. Offline test 58 cases PASS (20 new placement cases: a SLOT START alone, one
  half of (b) ended, colon and unnumbered END forms, W262's GAP, a new 0042 SLOT, (b) posts before #32851, quoted
  ENDs). STOP-SLOT for the fix at 09:27 (nothing had started), re-armed 09:30 with a 6 h deadline
  (`C:/c5-64bit-work/5323/p4c5.out`).
- **P4-C** `[L]` (workstation, 2026-12-06 11:09:42-11:15:41 EST, step (c) of MC-B #32851, after impl-5320's rel LTO
  ENDs #33046/#33048; LTO START/END #33050/#33058): `build on rel` exit 0 in 356 s (link 287 s), `pgo/rel-on` DLL
  `25156794AB90E02ED088453DD454C84BC4C487A39E8661CB17F71FCCD7D9075A` (19,236,864 B), profile `ae05d7d3...` (the on
  arm's own), repeatability check OK (187 link inputs, none time-stamped). One overlap not of this link's making:
  W264's 3.5-min fit run started the same minute (#33051, MC-B let both finish; the link is not timed).
- **Pin adoption** `[L]` (11:16): `pgo5323.py adopt pin rel` checks OK (5320's record rc 0, commit, the 7 defines,
  release-pgo, DLL and profile hashes, build_as_pin.py and stubs tree equal); `pgo/rel-pin` DLL
  `425B4C07104CC9EDDBFA316B23C9D399B3BE88C902F9B720EB54827ACC386D26`, profile `6ad1a277...2385` (5320's pin profile).
- **inputs time** (11:17): `inputs-time.json`, 16 files, arms pin,on; `dry5323.sh` 15 dry runs all exit 0 with the
  real inputs. Next: P4-D (pair) and P4-E (grade A) on oldpc, by ONE START-REQUEST to MC-B.
- **Adoption checks widened** (third run, 2026-12-06 07:3x) to lead-0562's grant "same source, defines, build_as_pin
  and training code": `pgo5323.py adopt` now also requires 5320's `r0960/perf/speedkit/build_as_pin.py` to be
  byte-equal to this ticket's (both SHA-256 `49da7bf9...58ff`, checked 07:3x) and the two stubs trees to be equal
  except the stubs build's own four logs and `build_stubs.json` (240 files equal; tree hash `e3e35ce1...ccc0`). Training
  code `[C]`: 5320's pin training job `20261206-063800-4353` (laptop, 06:40-06:44, exit 0) shipped `tjob5320.py`
  SHA-256 `c14ecec1...6514` = w-5320 6681b1b2c's file in CRLF form (`tjobver5323.sh`); against this branch's
  `tjob5323.py` (shipped by `20261206-064305-cf58` as `9f34d763...2f62`) the only differences are the docstring, the
  `--arms` option (train only), the label and the ticket number. Pin profile `vp64-5320-pin.profdata` `6ad1a277...2385`,
  47,450 functions, from G/L/S raws of that job; its instr DLL `87F41FEC...C45A` (5320's `instr-pin`, rc 0).
  `pgo5320.py` also re-checks C: and its STOP file after its 0136 wait; `pgo5323.py` took that fix the same day.
- **P4-D place** (fourth run, 2026-12-06 11:2x; MC-B GO #33065 = the TB_GRANT for P4-D and P4-E): right after
  impl-5320's oldpc series (its P4-5 grade A END on 0136 and oldpc idle). `place5323.py` (read only: 0136 and `tb.py
  --host oldpc status`; stop file `C:/c5-64bit-work/5323/STOP-PLACE`; submits nothing) waits for that place. RTSS on
  oldpc is checked read only before each submit: `ssh oldpc "powershell -NoProfile -Command -" < C:/c5-64bit-work/5323/scr/rtss.ps1`
  (`Get-Process RTSS,RTSSHooksLoader64,EncoderServer`; 11:2x: not running).
- **P4-D** `[L]` (D178 development pair, oldpc job `20261206-114454-59bc`, 2026-12-06 11:45-11:51 EST, quiet: alone,
  undisturbed, foreign cores 0.067; START/END on 0136 #33085/#33103): exit 0, `tjob5323 pair: PASS`; round 1's
  statscmp on vs pin IDENTICAL in G (15 tables, 68,036 rows) and L (16 tables, 71,437 rows) = the release-pgo on
  build plays the pin's game. Arms: pin DLL `425b4c07` (5320's adopted pin rel), on DLL `25156794`, both server
  `ee255619`, AI logging off. 3 interleaved runs per arm (grade B, a development pair, never an acceptance figure):
  G 351-355 pin 3.781 s/turn (sd 0.018), on 3.685 (sd 0.007), on - pin -0.096 s (-2.54 %, 95 % CI [-0.143, -0.050]);
  L 201-210 pin 2.096 (sd 0.003), on 1.930 (sd 0.001), on - pin -0.166 s (-7.91 %, CI [-0.173, -0.159]). The
  census's expectation (`[I]` about -2 % G, -6 % L) holds in sign and order. Memory: `memAfter10MB` is None in every
  run, by tbpair's own rule (the 10th timed turn is the last turn played and its sample is dropped as possible
  teardown; L's turn-210 sample is 0.1 MB), so `mem5323.py` reports the last kept sample instead: private MB after
  turn 209 (9 timed turns) L pin 239.2 / on 237.6, after turn 354 G pin 269.0 / on 269.6; growth 1.3 / 1.3 MB per
  turn (L), 2.7 / 2.8 (G); peak private L 242.8 / 244.4, G 276.5 / 277.0 = no change beyond the run-to-run spread.
  Analysis: `bash perf/evidence/0562/5323/post5323.sh C:/c5-64bit-work/5323/tb-20261206-114454-59bc pair` ->
  `perf/evidence/0562/5323/pair-results/`.
- **P4-E, GRADE A** `[L]` (oldpc job `20261206-115214-d6e5`, 2026-12-06 11:53-12:15 EST; START/END on 0136
  #33103/#33147): exit 0, `tjob5323 grade: PASS`; round 1's statscmp on vs pin IDENTICAL in G (15 tables, 68,036 rows)
  and L (16 tables, 71,437 rows); the 4 sampled runs ok (walks G 3875/3785, L 4747/4319). Report by PERFORMANCE.md
  section 6:

  ```
  Metric / tool:        seconds per AI turn (server turn-times.tsv, post-load turn not timed), perf/tbjobs/series.py
                        through perf/evidence/0562/5323/tjob5323.py (w-5323 26aaa8611 shipped), analyze.py --ref pin
  Builds:               pin = bc9f5dde3 + the pin's 7 marker defines, release-pgo with its own profile (impl-5320's
                        pin arm, adopted: DLL 425B4C07...6D26, profile 6ad1a277...2385);
                        on  = fork perf/speed-p4 2d8eec658 (bc9f5dde3 + ceac5de93 P4) + markers + VP64_SPEED_P4,
                        release-pgo with its own profile (DLL 25156794...075A, profile ae05d7d3...f560);
                        both trained by the same train mode on the laptop; server.exe ee255619 (0960r's bc9f5dde3 layout)
  Game / config:        G = VP55-HUGE_0350-B timed 351-355 (5 turns); L = HI-0771-LC21B55-T200 timed 201-210 (10 turns);
                        Release-5.5 dbs, AI logging off (DLL log flags 0), statistics logging on (stats.db written,
                        0 logger failures, compared by statscmp), the same for both arms; free commit 6.78-6.96 GB at
                        the starts and ends of all 48 runs
  Series:               12 interleaved runs per arm per window, oldpc (i7-6700K, 4 cores / 8 threads), quiet place,
                        G 11:53:28-12:03:35, L 12:03:36-12:13:25 EST
  Result G:             pin mean 3.800 s/turn, sd 0.028, median 3.800, min-max 3.757-3.860, 95% CI [3.782, 3.818]
                        on  mean 3.679 s/turn, sd 0.022, median 3.678, min-max 3.641-3.711, 95% CI [3.665, 3.694]
                        on - pin = -0.1206 s/turn (-3.17 %), 95% CI [-0.1422, -0.0990], detectable ~0.029 s
  Result L:             pin mean 2.105 s/turn, sd 0.013, median 2.101, min-max 2.085-2.125, 95% CI [2.096, 2.113]
                        on  mean 1.933 s/turn, sd 0.010, median 1.931, min-max 1.921-1.952, 95% CI [1.927, 1.939]
                        on - pin = -0.1721 s/turn (-8.18 %), 95% CI [-0.1821, -0.1622], detectable ~0.013 s
  Machine load:         the testbed's quiet summary: alone (no other job), machine CPU mean 16.0 %, max 31.1 %; foreign
                        load 0.077 cores (limit 0.10; MsMpEng 49.6 s, svchost 11.1 s CPU over 1299 s); undisturbed=False:
                        1 of 43 windows over bound (11:57:54-11:58:25, 0.325 other cores: RuntimeBroker, svchost,
                        MsMpEng, SearchApp; the desktop session); free memory min 7,225 MB. Without the two G runs that
                        overlap it (round 6, on 3.711 and pin 3.860): G on - pin -0.1180 s (-3.11 %), CI [-0.1373,
                        -0.0986], 11 per arm (window5323.py); L had no run in it. The result holds.
  Memory:               memAfter10MB is None by tbpair's rule (see P4-D); private MB at the last kept sample, mean of 12
                        (min-max): L after turn 209 pin 238.4 (232.1-243.1), on 238.4 (232.1-243.0) = +0.0 MB;
                        G after turn 354 pin 268.0 (259.3-269.3), on 268.2 (262.2-276.1) = +0.2 MB; peak private
                        L 244.3 / 246.0 (+1.7 MB, +0.7 %), G 276.8 / 276.5; growth L 1.3 / 1.2 MB per turn, G 2.1 / 2.6.
                        Inside the bound the MC set for 5320's default-on (+3 % private after 10 turns, #33134; 5323's
                        own is the MC's call) on every figure; a true memAfter10MB (L to 212) rides with D24.
  Profile before/after: perf/sampler, one sampled run per arm and window (attribution only), profile_delta.py
                        (perf/evidence/0562/5323/grade-results/delta-G.txt, delta-L.txt). SELF cycles, pin -> on:
                        L: CalculateMilitaryStrengths 5.72 -> 0.00 G, EstablishZoneNeighborhood 0.95 -> 0.00,
                           CreateDominanceZones 0.64 -> 0.00; new VP64P4::Strengths 1.23, VP64P4::Neighborhood 0.59
                           = P4's code 7.31 -> 1.82 G (-5.49 G = -7.6 % of the pin's 72.06 G); total -6.19 G (-8.6 %)
                        G: CalculateMilitaryStrengths 1.23 -> 0.00, EstablishZoneNeighborhood 0.59 -> 0.00,
                           CreateDominanceZones 0.45 -> 0.00; VP64P4::Neighborhood 0.37 (Strengths below the table)
                           = 2.27 -> 0.37 G (-1.90 G = -3.2 % of 60.13 G); total -1.58 G (-2.6 %)
                        The pin's shares match the census (3.2: CalculateMilitaryStrengths 2.07 / 8.66 % of G / L;
                        here 2.0 / 7.9 %). Other SELF moves are under 1.5 % each and of both signs (one sampled run
                        each; the largest growth L ntdll!RtlAllocateHeap 1.94 -> 2.68 G, +1.0 %, `[I]` possibly P4's
                        per-call buffers: row buckets, the byte-per-plot array, the sorted id copy); INCLUSIVE rows that
                        go to or from 0.00 are the top-N table's cutoff (profile_delta counts a missing row as 0).
  Why it moved:         TA4+TA6 (8.1): the unit strengths are read once per unit and a unit visits only the city zones
                        in the rows within iMaxDistance instead of every zone (the zone x unit double loop with
                        plotDistance per pair was the census's 2-9 %); TA5+TA7: the std::set flood becomes a byte
                        array with a cursor and the neighbourhood pass looks each plot's zone up once. L (more units at
                        war in T201-210) gains more than G, as the census's shares predict. Expected [I] -2 % / -6 %;
                        measured -3.2 % / -8.2 %.
  Correctness:          statscmp IDENTICAL on vs pin in both windows (this job and P4-D); phase 2's laptop J1:
                        identity IDENTICAL on G, L, S, verify 0 differences, spoil caught (8.5). D24 (run_d10 on the
                        release-pgo on build) NOT yet run: next, on the laptop with impl-5320's driver.
  ```
  Analysis: `bash perf/evidence/0562/5323/post5323.sh C:/c5-64bit-work/5323/tb-20261206-115214-d6e5 grade` ->
  `perf/evidence/0562/5323/grade-results/` (analyze-G/L, mem, delta-G/L) and `python -I
  perf/evidence/0562/5323/window5323.py <fetched job> grade-G|grade-L` (`window.txt`). Default-on waits for D24, the
  memory figure and the MC's word; the define stays OFF in product builds.
  (Update 2026-12-06 12:3x: the MC's word came, #33188: default-on yes on the same terms as 5320's, once D24 passes and
  memAfter10MB is within +3 %; P4-F below carries both.)

- **P4-F, D24 and memAfter10MB on the laptop (prepared 2026-12-06 12:2x-12:4x EST, impl-5323 fifth run; results below
  when run).** MC #33090 moved D24 off the workstation; impl-5320 wrote the testbed driver for it (`tjob5320.py --mode
  d24|d24mem|mem`, research/08-performance/speedup-trade.md 5.8). This ticket's port:
  `perf/evidence/0562/5323/port5320.py` writes `tjob5323.py`, `test_tjob5323_d24.py` and `stagecheck_d24.py` from
  impl-5320's files on w-5320 by exact one-match text edits (the global rename 5320 -> 5323, this ticket's header, arms,
  label and `--arms` for the training), so a later change on 5320's side is re-ported by running it again (it stops on
  any edit that no longer matches). `pgo5323.py inputs|submit d24` (17 files: the time layout of both release-pgo
  arms with their PDBs plus `x86/CvGameCore_Expansion2.dll`) is pgo5320.py's d24 mode with this ticket's paths.
  ```
  Job:     laptop, headless, functional (not quiet, no timing), one job, TB_GRANT = MC-B's grant entry
  Submit:  python -I -X utf8 perf/evidence/0562/5323/pgo5323.py submit d24 --host laptop --grant <entry>
             --name "5323 D24 + memory" --expect-min 90 --timeout 10800 -- --mode d24mem --jobs 1
  Step 1:  D24 = tools/d10/run_d10.py --games tiny,standard --allow-subset --jobs 1 (unchanged; run from tjob5323's
           child with a test-machine copy of the Release-5.5 descriptor whose db, loc db and huge save hashes are
           checked): x64 = the release-pgo ON DLL 25156794...075A (perf/speed-p4 2d8eec658 + markers + VP64_SPEED_P4)
           in the pin's server layout (server.exe ee255619) against x86 = the 32-bit pin i0-vp55 536ab00f1
           (24BD72DF...AD61). --jobs 1: at --jobs 4 the laptop's 8 GB free-commit launch gate refused hosts (impl-5320,
           #33126); the gate is never overridden. The job checks 12 GB free in its work folder (exit 2 before anything).
  Step 2:  memory = L HI-0771-LC21B55-T200 201 -> 212 (to-turn 212, so the 10th timed turn 210 is kept by tbpair),
           3 interleaved runs per arm, pin 425B4C07 (impl-5320's adopted pin arm) vs on 25156794, memAfter10MB per run,
           statscmp on,pin. Bound: on - pin <= +3 % private memory after 10 turns (MC #33134, #33188).
  Pass:    'd24: run_d10 exit 0, report PASS, tiny pass/pass/pass; standard pass/pass/pass ... -> PASS',
           'mem-L: series exit 0, on,pin IDENTICAL (...); memAfter10MB pin [..] on [..] ... -> PASS',
           'tjob5323 d24mem: PASS', job exit 0. Any other exit is a fail.
  Checks:  tjob5323.py --mode d24mem --jobs 1 --dry-run (TESTBED_* in a scratch folder, dry_d24_5323.sh) exit 0;
           test_tjob5323_d24.py OK; stagecheck_d24.py OK (the 17 inputs staged as tb submit does, input and
           descriptor hash checks clean, the d24 child's dry run with the workstation's c5h folder).
  Expect:  D24 PASS (P4 is exact: phase 2's identity, verify and the grade A series are IDENTICAL); memory within
           noise (P4-E's nearest sample was +0.0 MB at L T209).
  Run:     MC-B's grant #33222 (12:42); laptop job 20261206-124256-09d3 submitted 12:44 EST (START #33232 on 0136);
           impl-5320's same D24 step at --jobs 1 took 18 min (job 20261206-121913-2914, PASS), so --expect-min 40.
  ```
  Analysis: `python -I -X utf8 tools/testbed/tb.py --host laptop fetch <job> --out C:/c5-64bit-work/5323/tb-<job>`, then
  `bash perf/evidence/0562/5323/postd24_5323.sh C:/c5-64bit-work/5323/tb-<job>` (copies judge.txt, the D24 report and
  the memory series.json into `perf/evidence/0562/5323/d24-results/` and runs memstat.py; exit 0 only for the three
  pass lines and memory WITHIN the bound).

- **P4-F RESULT: D24 PASS and memAfter10MB PASS** `[L, laptop job 20261206-124256-09d3, 12:44:49-13:06:13 EST
  2026-12-06, exit 0, 'tjob5323 d24mem: PASS', no launch-gate refusal; EXE 4390913 not involved (headless c5h kit +
  server.exe); Release-5.5 dbs]`. postd24_5323.sh exit 0; files in `perf/evidence/0562/5323/d24-results/`.
  ```
  D24:     run_d10 tiny+standard --allow-subset --jobs 1, wall 1076 s (12:44:59-13:02:54), x64 = release-pgo ON
           25156794 (describe 0.1b5h3-42-g2d8eec6589+speed) vs x86 = i0-vp55 536ab00f1 (24BD72DF), AI logging off
           tiny:     part 1 writer: x86-T25, x86-T100, x64-T25, x64-T100 identical under exceptions (dll-version-string);
                     part 2 behaviour: x86 direct vs x64 direct identical (16 tables, 32,901 rows);
                     part 3 cross-load gates identical (28,177 and 28,179 rows), 4 round trips identical
           standard: part 1 x86-T50, x86-T200, x64-T50, x64-T200 identical under exceptions (dll-version-string);
                     part 2 identical (16 tables, 364,228 rows); part 3 gates identical (344,548 and 343,781 rows),
                     4 round trips identical; the controls DIFFERENT (non-gating), as in impl-5320's and 0960's passes
           huge not run (--allow-subset, the form of 0960's, 0964's and 5320's 5.5 runs)
  Memory:  L HI-0771-LC21B55-T200 201 -> 212, 3 interleaved runs per arm, server private MB after the 10th timed turn
           pin 425B4C07: 239.6, 245.1, 243.0   mean 242.57, sd 2.78
           on  25156794: 239.0, 242.3, 243.5   mean 241.60, sd 2.33
           on - pin = -0.97 MB (-0.40 %), Welch 95 % CI [-7.62, +5.69] MB = [-3.14, +2.35] %, df 3.9
           -> WITHIN the +3 % bound (MC #33134, #33188), the CI's top too; no measurable memory cost (P4's per-call
           buffers are freed each call). statscmp on,pin IDENTICAL (16 tables, 78,158 rows).
  ```
  With this, every default-on condition of MC #33188 that falls to this ticket is met (D24 PASS, memory within +3 %);
  the define stays OFF in product builds until the MC's pin batch adds `VP64_SPEED_P4` to the markers (MC #33197).
  The pin batch takes the fork commit `ab766767e` (`perf/speed-p4-55`, one commit on bc9f5dde3 whose tree equals
  `perf/speed-p4` 2d8eec658; `perf/evidence/0562/5323/squash55.txt`).

## 9. P7 built (ticket 5324)

Section 7's "MI4 (the const tests' bodies)" is answered in 9.2 (2026-12-06, impl-5324): the tests write nothing.

Written 2026-12-06 from 09:2x EST by impl-5324 (account A, branch `task-5324-speedups-p7`). Section 8 is P4's (5323);
this section is P7's alone. Evidence and scripts: `perf/evidence/5324/` (`STATE-5324.md` lists every path).

### 9.1 What was built `[C]`

Fork branch `perf/speed-p7` from bc9f5dde3 (`x64-0960-on-0.1b7`, main's x64 pin), first commit 8fc85adc5 (pushed), in a
`--shared` fork clone `C:/c5-64bit-work/5324/fork`. Files: `CvHomelandAI.cpp` (6 blocks), `CvBuilderTaskingAI.cpp`
(8 blocks), `CvMilitaryAI.cpp` (10 blocks), new `VP64SpeedP7.h`; every change inside `#if defined(VP64_SPEED_P7)`
with `#line` after every block (`linecheck55.py --define VP64_SPEED_P7`: OK, 3 files). No header of the DLL was touched
(the touches name none): the GetWeightedDirectives group reaches `CvHomelandAI`'s private members as member-function
pointers handed over by the caller, and HL7's per-pass table is a `thread_local` object in `VP64SpeedP7.h`. This is not
the explicit-instantiation access trick: `ExecuteWorkerMoves` (a member, so access is checked and granted where it
names them) forms `&CvHomelandAI::IsWorkerAtAllocatedRegion`, `GetWorkerRegionTargetPlot`, `GetBuilderNumTurnsAway`
and passes `this`, `m_pPlayer` and `&m_workedPlots` in a `P7GwdAccess` struct; a call through a member pointer needs no
access, so the file-static `P7GetWeightedDirectives` compiles without a friend line in `CvHomelandAI.h`.

| Item | Where | What the fast path does |
|---|---|---|
| GWD-REF | `CvHomelandAI.cpp`, both callers in `ExecuteWorkerMoves` | a file-static copy of `GetWeightedDirectives`' body (`P7GetWeightedDirectives`) takes the directive vector, the ignored-directive set, the worker list and the ignored-worker set by const reference (four container copies per call gone); `GetDirectiveWeight` takes its directive by reference |
| HL1 | same | `IsBestDirectiveForPlot` reads the list in place; after 4 scans in one call, one sort of (plot key, index) pairs and a `lower_bound` per query visit only the directives of the same plot |
| HL4 | same | `getUnit`, the ignored-worker test and "has a region target" made once per call (in the list's order) when the first directive reaches the worker loop |
| HL3 | same | after the call's first `GetDanger` (made in the original order), the build-time bound runs before `CanUnitPerformDirective` and `GetDanger` |
| HL7 | `CvBuilderTaskingAI.cpp` `ScorePlotBuildBase` | `CvPlayer::canBuild(adjacent plot, build, true)` kept per (plot, build) for one worker pass: `GetImprovementDirectives`' plot loop with its filters, and each rescoring loop of `ExecuteWorkerMoves` between two worker moves (`VP64P7::PassScope`) |
| HL8 | same | `GetPlotTheftLikelyhood` kept per plot for the same pass |
| MI4 | `CvMilitaryAI.cpp` `SetBestTargetApproach` | one walk instead of three calls: the staging plot's terrain picks land (one count) or naval + combined (one walk, two counts); the staging-distance test runs first |
| MI3 | `UpdateAttackTargets` | the approach kept per (staging plot, target plot, player) for the call (a local `std::map`) |
| MI1 | `UpdateAttackTargets` | the forward and the reverse `ArmyPathIsGood` of one path from one walk at the forward call |

Not built: VX2 (fails the floor, census-b), MI5 (a note), HL9 (threads).

### 9.2 Why it is exact `[C]` unless marked

- **GWD-REF:** the fast body only reads the four containers; the callers' arguments are locals of `ExecuteWorkerMoves`
  (`topDirectives`, `aNewDirectives`, `ignoredDirectives`, `allWorkers`, `processedWorkers`) that nothing changes during
  the call. The result vector is built and sorted (`stable_sort`) exactly as before.
- **HL1:** the original returns false as soon as one other directive qualifies (fallout scrub, or a higher max score) and
  true otherwise, so its answer does not depend on the order of the visit; every directive of another plot is skipped
  by plain field tests before anything else of it is read. The index visits exactly the same-plot directives.
- **HL4:** units, the ignored set and `m_aWorkerRegions` do not change inside the call; the table keeps the list's
  order and its duplicates.
- **HL3:** a pair the bound drops is dropped in both orders with the same values (the threshold changes only when a
  pair is accepted, and accepted pairs are the same). The calls the new order skips are pure reads under three guards:
  `MOD_EVENTS_PLOT` off (else `CvUnit::canBuild` raises `PlayerCanBuild`, `CvPlot::canHaveImprovement` raises
  `PlotCanImprove`), the builder AI log off (`ShouldBuilderConsiderPlot` writes log lines and reads `GetPlotDanger` for
  them), and the danger map already read in this call: `CvUnit::GetDanger` -> `CvPlayer::GetPlotDanger` runs
  `UpdateDangerPlotsIfDirty` (a rebuild on the game-core thread only), so the first `GetDanger` of a call is made in the
  original order and later ones are reads of a clean map. `GetTurnsToBuild`/`GetTotalRouteBuildTime` and their callees
  (`getBuildTime`, `getBuildProgress` via `map::find`, `workRate`) write nothing; `getBestDefender` is const.
- **HL7:** `canBuild(plot, build, bTestEra=true)` reads the plot, its neighbours' improvements, techs, traits and the
  player's improvement counts; none changes inside a pass (the pass writes only the builder AI's own members: projected
  yields, assumed improvements, route gains; `SBuilderState` is never read by `canBuild`). With `MOD_EVENTS_PLOT` on no
  pass opens (hook `PlotCanImprove`); the default is off (`NewCustomModOptions.xml` `EVENTS_PLOT` 0). The rescoring scope
  in `ExecuteWorkerMoves` opens after the worker move that may finish a build and ends before the next one.
- **HL8:** `GetPlotTheftLikelyhood` reads plot teams, owners, `isMajorCiv` and `GetVisibleApproachTowardsUs`; the pass
  writes none of them. Kept per plot for the pass owner's player only.
- **MI4:** every per-plot test of `EvaluateTargetApproach` is a const read (`isValidMovePlot`, `isCity`, ownership and
  open borders, `plotDistance`, `HasAccessToArea`, `isWater`, `isCoastalLand` with its cached default,
  `GetOtherPlayerImprovementDamage`, the terrain and route tests, `canSeePlot`), so their order does not change which
  plots count; the land approach is 0 at once on a water staging plot and both water approaches on a land one, so one
  walk on the staging plot's terrain gives all three. Off while `gDebugOutput` is set (the original writes a line per
  approach).
- **MI3:** `SetBestTargetApproach` writes only `m_iApproachScore` and `m_armyType`, from the staging plot, the target
  plot and the player (the muster plot is read only for the debug line); `UpdateAttackTargets` changes none of the
  state it reads. Off with `gDebugOutput`.
- **MI1:** the inverted path's middle plots (indices 3..n-4) are the same plots; its "second plot" is this path's
  second to last and its start and end are swapped, which the fused walk passes explicitly. The forward call's
  `GetClosestCityDistanceInPlots`/`GetClosestCityByPlots` run first in the same order as before (any lazy update of
  the city distance map happens there); the reverse call's reads of the same plots are pure. The reverse answer is used
  under the same condition as before (`target.m_iApproachScore > 0`, unchanged between the two calls).

### 9.3 Statics and globals added, with the two-thread answer

| Added | Live across a Lua hook raise? | Reachable from a ui-thread DLL call? |
|---|---|---|
| `VP64P7::Kept()`'s `static thread_local SKept` (HL7's and HL8's pass table: owner, generation, per-plot stamps, rows) | yes, while a pass is open on the AI thread (any hook raised inside the pass on that thread); no hook inside `canBuild` (`EVENTS_PLOT` off, else no pass opens) | no: thread-local; the ui thread's copy never has a pass open (it never runs `GetImprovementDirectives` or `ExecuteWorkerMoves`), so its `ScorePlotBuildBase` calls (the score breakdown at `CvBuilderTaskingAI.cpp`:7106-7178) take the original path |

Nothing else: the HL1 index, the HL4 worker table, the MI3 memo and the MI1 answer are locals of one call; the
counters go through the kit's logger (its own SRW lock), only in statistics builds.

A stale HL7/HL8 entry cannot be read: every pass start (`VP64P7::PassScope`) increments the generation, clears the
row store and sets the owner; a plot's row or theft value is used only while its stamp equals the open generation and
only for the owner `CvBuilderTaskingAI` (so never another player's, never an earlier pass's); the pass end clears the
owner, and a scope opened inside an open one keeps the original path. A new game with another plot count resizes the
stamps. The verify build compares every re-read kept `canBuild` and theft answer with a fresh call and plays the fresh
one.

### 9.4 Defines, counters, negative controls

`VP64_SPEED_P7`; `_VERIFY` (the original runs beside every fast answer and is played: the whole weighted-directive
vector at both call sites, each kept `canBuild` and theft answer at every re-read, the three approach scores, each kept
approach, the forward and the reverse path answer); `_SPOIL=<n>` / `_SPOIL_EVERY=<n>` (the n-th or every n-th stored
fast answer wrong: a kept `canBuild` flipped, a kept theft likelyhood swapped IMPOSSIBLE <-> CERTAIN, the first two
usable weighted directives swapped, the approach score +1, a kept approach +1, a kept reverse answer flipped);
`_STATS` (counters only). Counter rows: `P7_GWD`, `P7_GWDL`, `P7_GWDS`, `P7_GWDI`, `P7_HL4`, `P7_HL3O`, `P7_HL3B`,
`P7_HL7P`, `P7_HL7X`, `P7_HL7S`, `P7_HL7H`, `P7_HL8S`, `P7_HL8H`, `P7_MI4`, `P7_MI4W`, `P7_MI3H`, `P7_MI3M`, `P7_MI1`
(meanings in `VP64SpeedP7.h`).

### 9.5 Builds and checks

Route: the control route (`defineoff_control.py`), because main's `deps/dll.lock` names bc9f5dde3 but its `release`
line still names a2627c8a's layout `[C, 2026-12-06]`; tools from a read-only detached worktree of origin/main
(`C:/c5-64bit-work/5324/rmain`, d2ca54817).

- **Fast builds** `[L, workstation, 2026-12-06 09:51-10:04 EST]` (slot (1) of MC #32844 / MC-B #32851): the pin stubs,
  then `bmk-{verify,on,spoil,spoilevery,stats}` from fork ca1550573 with the 7 marker defines, each compiled in about
  86 s, each `warnings.txt` 86 lines (the base's 86 sites; none new). Hashes: `perf/evidence/5324/builds.txt`.
- **J0 smoke** `[L, laptop, job 20261206-100631-afb8, 10:07-10:11 EST]` (MC-B's grant #32929; 2 turns per game;
  `perf/evidence/5324/laptop-J0/`): on, verify, spoil and stats IDENTICAL to the shipped bc9f5dde3 DLL on G, L and S;
  verify 0 differences in 2,372,798 (G), 753,459 (L) and 40,690 (S) checks; spoil caught on L (4 differences) and S (2);
  spoilevery DIFFERENT on G and L. Failed: **G's spoil was not caught** (1 spoil, 0 differences): the 1000th store was a
  kept HL7 `canBuild` answer that was never read again, so a store-time spoil can go unseen. Fixed on fork cd1d48e5d:
  HL7's, HL8's and MI3's kept values are spoiled at a re-read, where the verify build always compares them (GWD, MI4 and
  MI1 were already spoiled where they are compared); the product and verify paths did not change. S's spoilevery
  stayed IDENTICAL and S's GWD and military counters were 0: two turns of a new game have no worker weighting or attack
  targets yet (the full 0-50 window has them).
- **Counters, G 350-352** (stats arm, smoke): 284 fast weightings, 25,103 indexed plot scans against 1,067 linear (247
  index builds), HL3: 201,278 pairs bound-first against 445 in the original order; HL4 2,135 workers
  tabled; HL7 286 passes, 232,190 `canBuild` answers stored and 2,275,155 read again (9.8 reads per call made); HL8
  6,067 stored, 19,497 re-read; MI4 7,836 evaluations (4,047 water staging walks fused); MI3 21,310 kept approaches
  read against 7,836 computed (73 % hits); MI1 13,703 fused path walks.
- **J1, the full check: PASS** `[L, laptop, job 20261206-102436-f8a1, 10:26-10:35 EST]` (TB_GRANT MC-B #32941; fast
  builds of fork cd1d48e5d, `builds.txt`; evidence `perf/evidence/5324/laptop-J1/`, last line `job5324: PASS`):
  - Identity against the shipped bc9f5dde3 DLL (34333393, 7 markers): **on, verify, spoil, stats IDENTICAL** on G
    350-355 (15 tables, 56,752 rows), L 200-210 (16 tables, 64,693 rows) and S 0-50 (16 tables, 20,249 rows);
    **spoilevery DIFFERENT** on all three (G 56,697 rows, L 64,567, S 20,079: the identity negative bites).
  - **Verify clean**: P7 checks G 5,822,881, L 3,724,115, S 3,619,867; 0 differences, 0 spoils.
  - **Spoil caught** on all three (1 spoil each at the 1000th use; differences G 40, L 33, S 4).
  - **Coverage over the job** (stats arm; every item's counter above 0): GWD 2,270 fast weightings (1,389 index builds,
    71,811 indexed scans, 7,179 linear); HL4 9,227 workers tabled; HL3 550,000 pairs bound-first, 3,622 in the
    original order (before the call's first `GetDanger`); HL7 3,269 passes, 2,004,316 `canBuild` answers stored,
    12,667,565 read again (6.3 reads per call made); HL8 37,734 stored, 104,499 re-read; MI4 57,883 evaluations
    (26,249 water walks fused); MI3 95,343 kept approaches read, 57,883 computed (62 % hits); MI1 71,980 fused path
    walks; `P7_HL7X` 0 (no pass refused: EVENTS_PLOT off, never nested).
  - Not covered by J1: the guarded original-order paths (9.6), D24, memory after 10 turns, every timing.
- **Define-off, markers off: IDENTICAL-EXCEPT-BUILD-ID** `[C, workstation, 2026-12-06 15:27-15:40 EST]` (impl-5324c;
  control route, two release LTO links on C: in one LTO START/END pair, #33474): fork perf/speed-p7 cd1d48e5d with no
  P7 define against bc9f5dde3 built the same way (rmain's tools 957531e59, epoch 1795654662, phase 1's stubs,
  `VP64_MARKER_DEFINES=0`); both 16,625,152 B; only the PE and debug time stamps and the PDB GUID+Age differ
  (`perf/evidence/5324/defineoff.txt`, `.json`). First link 279 s. The define-off release build has the same 86
  warning sites as all five fast builds (`warncmp.txt`; none new, none in P7's files).
- **Define-off, the 7 markers on (as the pin ships): IDENTICAL-EXCEPT-BUILD-ID** `[C, workstation, 2026-12-06
  16:23-16:35 EST]` (impl-5324c; the same route, trees on F: by MC #33472, LTO START #33576): both 16,677,376 B; only
  the PE and debug time stamps and the PDB GUID+Age differ (`defineoff-markers-on.txt`, `.json`). Links 268 s and
  about 300 s. Its 86 warning sites equal all five fast builds' (which carry the markers; `warncmp-markers-on.txt`).
- **Phase 4 arms** (PGO, each arm its own trained profile; drivers `pgo5324.py` and `tjob5324.py`, impl-5323's and
  impl-5320's with this ticket's paths and arm; all in 0960r's bc9f5dde3 `server.exe` and x64 libraries):
  - **pin** = bc9f5dde3 + the 7 marker defines, release-pgo, **adopted** from impl-5320's pin arm (`pgo5324.py adopt
    pin rel`, 2026-12-06 11:0x, after checking 5320's build record and the profile's SHA-256): DLL `425B4C07104C...`,
    profile `6ad1a277...` (trained by tjob5320.py's train mode, line for line this ticket's, on the laptop).
  - **on** = fork `perf/speed-p7` cd1d48e5d, describe `0.1b5h3-43-gcd1d48e5d8+speed`, CL = markers + `VP64_SPEED_P7`.
    **P4-A** instr link `[L, workstation, 2026-12-06 16:35-16:42 EST]` rc 0 in 405 s (tree on F:, LTO START #33589),
    DLL `B1121AF296D5...`. **P4-B** training `[L, laptop, job 20261206-164327-6945, 16:43-16:47]` exit 0
    (`tjob5324 train: PASS`, one raw of about 11.6 MB per set G/L/S; `perf/evidence/5324/laptop-train/`); merged
    profile `vp64-5324-on.profdata` 11,253,640 B, SHA-256 `593062f5...`, 47,466 functions (the pin's 11,246,032 B).
    **P4-C** release-pgo link `[L, workstation, 16:56-17:03 EST]` rc 0 in 401 s (link 310 s; LTO START #33654, placed
    right after LTO END 5277 by MC #33645), DLL `FF8B492536DB...`, 19,128,832 B, repeatability check OK
    (`build-rel-on.json`). The tool fetches the training raws only with `tb.py fetch --include "out/raw/*"`; a plain
    fetch leaves the `.profraw` files on the host.
- **P4-D, the oldpc D178 development pair** `[L, oldpc, job 20261206-170830-5046, 2026-12-06 17:10-17:15 EST]` (quiet,
  alone, foreign cores 0.103; TB_GRANT MC-B #33022; 3 interleaved runs per arm; `perf/evidence/5324/oldpc-pair/`,
  `pair-results/`): `tjob5324 pair: PASS`. The release-pgo on arm is **IDENTICAL** to the pin arm by statscmp on G
  351-356 (15 tables, 68,036 rows) and L 201-211 (16 tables, 71,437 rows). Time per AI turn, on - pin: **G -0.072 s
  (-1.89 %, 95 % CI [-0.116, -0.028] s)**, pin 3.801 s (cv 0.17 %), on 3.729 s (cv 0.44 %); **L -0.033 s (-1.52 %, 95 %
  CI [-0.056, -0.009] s)**, pin 2.133 s, on 2.100 s. Both significant at n = 3; the planned removable share was
  1.4-2 % of G and 0.5-0.7 % of L (lead-0562 #32756), so L moved more than planned `[I]`: the grade A series decides.
  Memory (private MB at the last kept sample, mean of 3): G after turn 354 on 269.2 / pin 268.7; L after turn 209 on
  239.2 / pin 238.5; peak private G 277.0 / 276.9, L 244.2 / 245.9: no change beyond the run-to-run spread.
- **P4-E, the grade A series** `[L, oldpc, job 20261206-171651-6e10, 2026-12-06 17:18-17:40 EST]` (quiet, alone;
  TB_GRANT MC-B #33022; 12 interleaved runs per arm per window, then one sampled run per arm and window;
  `perf/evidence/5324/grade-results/`): `tjob5324 grade: PASS`; on vs pin IDENTICAL on G (15 tables, 68,036 rows) and
  L (16 tables, 71,437 rows). The job's foreign-CPU mean was 0.108 cores, over the 0.10 limit, and 4 of its 44
  windows were over the testbed's per-window bound (0.15 cores above the 0.186 baseline; svchost, RuntimeBroker,
  MsMpEng). So the result is shown both ways (lead-0562 #33744, as 5320 and 5323 did; `window5324.py`, `window.txt`):

  | Window | Runs | pin s/turn | on s/turn | on - pin | 95 % CI |
  |---|---|---|---|---|---|
  | G 351-355, all runs | 12 / 12 | 3.835 (cv 0.45 %) | 3.754 (cv 0.60 %) | -0.081 s, **-2.11 %** | [-0.098, -0.064] s |
  | G, over-bound runs left out | 10 / 10 | 3.834 | 3.752 | -0.082 s, **-2.13 %** | [-0.102, -0.062] s |
  | L 201-210, all runs | 12 / 12 | 2.109 (cv 0.63 %) | 2.090 (cv 0.70 %) | -0.019 s, **-0.92 %** | [-0.031, -0.008] s |
  | L, over-bound runs left out | 10 / 11 | 2.107 | 2.086 | -0.021 s, **-0.98 %** | [-0.031, -0.010] s |

  The grade A claim stands on the rows without the over-bound runs (every remaining run under the bound, at least 10
  runs per arm): **G -2.13 %, L -0.98 % of an AI turn, both significant**, the two ways within 0.06 points of each
  other. Against the plan's removable share (1.4-2 % G, 0.5-0.7 % L) both are at or slightly above its top `[I]`.
  **Profile delta** (one sampled run per arm, `tools/x64-dll/pgo/profile_delta.py`, `delta-G.txt`, `delta-L.txt`): the
  function that moved is **`CvBuilderTaskingAI::ScorePlotBuildBase`** (HL7/HL8): self 1.93 -> 0.86 G cycles in G
  (-1.77 % of the pin's total), 1.61 -> 0.89 in L (-1.00 %); with it `MilitaryAIHelpers::EvaluateTargetApproach` (MI4)
  0.45 -> 0 (G) and 0.41 -> 0 (L) self, and `CvHomelandAI::GetWeightedDirectives` 0.36 -> 0 in G (now the P7 copy);
  `ExecuteWorkerMoves` inclusive 2.56 -> 2.04 in G. One growth worth a look `[I]`: `ntdll!memset` self 0.23 -> 0.80 G
  cycles in G (+0.95 %), likely HL7's per-pass row-store clear in `VP64P7::PassScope`; it is inside the measured net
  gain, and a lazy clear could take part of it back. The other moves (trade path costs, path finder) are not P7's
  code and differ by sampling noise between single runs. Memory (12 runs): G after turn 354 on 269.1 / pin 269.2 MB,
  L after turn 209 on 238.2 / pin 239.1 MB: no change.
- **D24 and the memory after 10 turns** `[L, laptop, job 20261206-171156-b0e0, 2026-12-06 17:13-17:35 EST]` (MC-B's
  grant #33659; functional, not timed; `tjob5324.py --mode d24mem --jobs 1`; `perf/evidence/5324/d24-results/`):
  `tjob5324 d24mem: PASS`. **D24 PASS**: run_d10 on the on release-pgo DLL (FF8B4925) against the 32-bit pin
  i0-vp55 536ab00f1 (24BD72DF), games tiny and standard (the subset form 5320 and 5323 used; huge not run), parts
  writer / behaviour / cross-load pass / pass / pass in both, 1084 s. **memAfter10MB** (L 201->212, 3 runs per arm, the
  10th timed turn): pin 240.8 MB (sd 1.5), on 239.8 MB (sd 1.7), on - pin -0.9 MB (-0.39 %, Welch 95 % CI [-2.15,
  +1.37] %): within the +3 % bound; that series is IDENTICAL on/pin (16 tables, 78,158 rows). The job started before
  its place (my waiter matched its trigger in my own post, #33700) and ran 17:13-17:16 beside impl-5321's J1, which was
  cancelled; no host start was refused and every run reached its turn.

### 9.6 Not verified

Rewritten 2026-12-06 17:2x EST by impl-5324d (phase 1's list: "nothing compiled, nothing ran"; HL3's, HL1's and MI3's
open questions; the guarded paths). Settled since: everything compiled and ran (9.5); MI3's hit rate is 62-73 %
(J1 and the smoke's counters); HL3 drops 550,000 pairs bound-first against 3,622 in the original order over J1.

- The guarded paths are not covered by the identity windows (logs off, `EVENTS_PLOT` 0): with `MOD_EVENTS_PLOT` on, no
  HL7/HL8 pass opens and HL3 keeps the original order; with the builder AI log on, HL3 keeps the original order; with
  `gDebugOutput` set, MI4 and MI3 call the original. Those paths are the original code, but no run exercised them.
- HL1's threshold of 4 linear scans before the index is a guess `[I]`; no run compared other thresholds.
- What each item contributes alone: the timing is of the whole package (one define); the profile delta names the
  functions that moved, not a per-item split.
- The 43-civ variant, a long verify game beyond S 0-50 and the windowed client: not run for P7 (5330's umbrella work).
- D24 ran on tiny and standard only (`--allow-subset`, as 5320 and 5323); huge was not run.
- The `memset` growth in G's profile delta (9.5) is attributed to HL7's pass clear by reasoning only `[I]`; one
  sampled run per arm, no call-stack split was made.

### 9.7 P7 on beta 8's base: upstream #13710 meets MI1 (lead-0562, fifteenth, 2026-12-08 13:3x EST)

`[C, by reading P7's package commit 0851c492b, CvMilitaryAI.cpp 795-822 and 986-1076, and upstream 67adf31ae]`.
Upstream #13710 ("Fix Tactical, Danger Plots, and Military AI bugs") changes both reverse-path checks of
`UpdateAttackTargets` (land and water) from `target.m_iApproachScore > 0 && ArmyPathIsGood(...)` to
`reverseTarget.m_iApproachScore > 0 && ...`. The edit lands in P7's `#else` branch with no textual conflict. The
`#if VP64_SPEED_P7` branch cannot take it by the same one-word change: MI1 fuses the two path walks, and the reverse
answer `bP7Reverse` is computed only inside `P7ForwardPathIsGood`, which runs only when `target.m_iApproachScore > 0`
(the `&&` short-circuits). With the old gate both checks had the same condition, so the kept answer always belonged to
the current path. With the new gate a path whose forward score is 0 or less and whose reverse score is above 0 would
read a STALE `bP7Reverse` (the previous path's, or the initial `false`) in release builds. The exact form for both
`#if` lines: `reverseTarget.m_iApproachScore > 0 && (target.m_iApproachScore > 0 ? P7ReversePathIsGood(it->second,
eOtherPlayer, m_pPlayer->GetID(), bP7Reverse) : MilitaryAIHelpers::ArmyPathIsGood(it->second, eOtherPlayer,
m_pPlayer->GetID(), 6))`. Sent to lead-5381 (beta 8's pin batch, ticket 5381) as #36574 on 0562, with a P7 verify
run (MI1R and MI3 checks above 0, 0 differences on G and L) required before release. Lesson for any package re-based
onto new upstream code: an upstream edit inside a package's `#else` branch applies silently, so every such region
needs a reading against the package's `#if` branch.

The same day (#36568) upstream #13674 rewrote `CvTacticalAI::FindUnitsForHarassing` (candidates sorted by an
estimated cost, `TurnsToReachTarget` in a second loop bounded by `accepted.size() < 2*iMaxNumUnits`). P3's A5 skip,
moved unchanged to just before that call in the second loop, stays exact: its inputs (unit, flags, team, target) do
not change within the call, and a skip equals a rejected search for the bound. A P3 verify run was asked for as
well, because upstream's keep-the-best-of-2x selection can hide a wrong skip from an identity run.

Third review (#36600, 2026-12-08 13:5x EST; a reading of impl-5381a's drift scan on the batch branch
`x64-0.1b8-pins` 249aac2a2, `[C, by reading]` the upstream diffs and the batch code). Every remaining overlap is exact as is:
- P3 against #13710 and its partial revert 25f74410b: neither touches `CvBasePosition::UpdateScore`.
  `getNumVisiblePlotsRange3` now returns Range3, and TA11's key image already writes Range2 and Range3.
- P5 and P6 against ff6b1086f (upstream's memoized `BuildRouteCost`, its #13518) and 2103d9bd6 (#13519, zones only),
  and against #13801 in `CvUnit.h`.
  - P6 acts only on unit paths.
  - P5's PF9 now caches on top of upstream's memo. That is exact under default options; the same
    `EVENTS_CITY_CONNECTIONS = 1` caveat holds as on b2690b0e1. A later simplification could let PF9 use upstream's
    memo directly.
- P7's `ExecuteWorkerMoves` against #13711: the one hunk feeds state set before HL7/HL8's pass, which never reads it.
- The pin's DANGER and HIDDEN_EMBARK blocks in `CvUnit::setXY` against #13801: the earlier embark flip still bumps the
  old plot, and `UnitMove` bumps old and new.

The danger package (DG7 included) against 67adf31ae's `ShouldIgnoreUnit` and `GetAirUnitDamage` edits: exact as is
(#36607, 14:0x EST). `ShouldIgnoreUnit` is evaluated live before `VP64Danger::Reach` and never stored. The cache holds only
the enemy unit's reach and DG7's tile lists, which carry nothing of the observer. `GetAirUnitDamage` runs at query time
on live units. Upstream's two hunks lie outside every VP64 block. (Replaced the 13:5x line "not read". An identity run
of the batch against arm U could not have covered it, because both arms carry the danger package. Only D24 against
the 32-bit DLL could have shown a difference there.)

## 10. P5 built (ticket 5322)

Written by impl-5322 (epic 0562 wave B, account B), 2026-12-06 from 11:52 EST. First run: the census and the code; no
build or game had run when this was first written. Sections 8 and 9 are 5323's and 5324's. Evidence and every
command: `perf/evidence/0562/5322/` (`STATE-5322.md` lists them). Marks as in section 0.

### 10.1 Base and branch `[C]`

Fork branch `perf/speed-p5-55`, one commit (`419e47026`; amended in place until its first push) on
**`1ae1b885f`** (`perf/speed-trade-55`, 5320's final TRADE code on `bc9f5dde3`; lead-0562's brief, MC #33093). Files:
`CvAStar.cpp` +337, `CvAStar.h` +20, `CvUnit.cpp` +125, `CvUnit.h` +6, `VP64SpeedP5.h` (new, 98); every line an
addition. `#line` numbers set and checked by `perf/evidence/0562/5322/linecheck55.py` (5320's checker; `--base
1ae1b885f --define VP64_SPEED_P5`): OK, 4 files, 17 blocks. Line numbers below are `1ae1b885f`'s physical lines.

### 10.2 Census of P5's items on that base

| Item | Where at `1ae1b885f` | What it removes | State in this package |
|---|---|---|---|
| PF1, `PathValid` part | `PathValid` 1640-1775: `canEnterTerritoryAndTerrain` (1629-1636) called at 1703 after the cache test at 1693 | one `canEnterTerritory` + one `canEnterTerrain` per visible, unit-free child plot | **built** |
| PF2 | `UpdateNodeCacheData` 1020-1138: two `canEnterTerrain` calls 1119-1120 | the second evaluation (all its tests but the three that read `MOVEFLAG_DESTINATION`) | **built** |
| PF4 | `CvAStar::LinkChild` 709-781: `udCost` at 717 before the obsolete test at 732 | `PathCost` for a child that cannot improve | **built** (fourth run, bound 0 with the danger guard, 10.8) |
| PF9 | `BuildRouteCost` 2821-2909 (parent unused), for `PT_BUILD_ROUTE` / `_MIXED` (`Configure` 3356-3363) | repeated cost evaluations of one plot within a search (up to six parents, plus river children) | **built** |
| PF12 | `AddCityConnectionRiverConnections` 2250-2297: one child per river per hex side | duplicate river children's `PathValid` + `LinkChild` | **built** (fourth run, repeats with a known cost skipped, 10.8) |
| PF13 | generic `CvAStar::CreateChildren` 617-705 for the army searches | validity and cost of children that cannot be linked | **built** (as a cost bound, 10.3) |
| PF14 | `ArmyStepCost` 4139-4174, `ArmyCheckTerritory` 4176-4214, `ArmyStepValidLand/Water/Mixed` 4216-4312 | repeated per-plot validity and cost-part evaluations within a search | **built** |
| PF15 | `CvPathFinder::GetMultiplePaths` 3561-3672: `equal_range` per closed node 3604-3605, `erase` 3661 (5181's growth and copy parts are in the pin) | the binary search per closed node and the vector erase per match | **built** |
| TR5 | same function, `std::stable_sort` 3589 | the sort | **built** (with PF15) |
| MI9 | `CvUnit::AI_promote` (`CvUnit.cpp` 32319-32439) -> `canPromote` 13705-13765 | nothing while the `CanHavePromotion` raise is kept (below) | **not built**: the MC's NO (0562 #33859, 2026-12-06): the Lua-visible raises stay (D181) |
| MI10 | `AI_promote`'s child scan 32350-32375 | the prerequisite scan per promotable promotion | **not built**: the MC's NO (0562 #33859): under the 0.3 % floor |

All present at `1ae1b885f` `[C]`. Shares: section 3.3 and census-a 1.4 (`[L]`, `bc9f5dde3`, without TRADE).

**MI9 and MI10 `[C]`.** `canPromote(e, -1)` calls `canAcquirePromotion(e)` (13739) before it reads
`isPromotionReady()` (13758), and `canAcquirePromotion` ends, once all its own tests pass, in the Lua test raise
(27884-27911: `GAMEEVENT_CanHavePromotion` and `GAMEEVENT_UnitCanHavePromotion` when `MOD_EVENTS_UNIT_UPGRADES` is on,
else `LuaSupport::CallTestAll(..., "CanHavePromotion", ...)`; the option is 0 in `NewCustomModOptions.xml`:1155, so VP
raises the legacy one). With the raise kept, a promotion that reaches it must still run every test before it, which is
all of `canAcquirePromotion`; a ready gate can skip only the two cheap tests after it. An early return on
`!isPromotionReady()` drops the raises themselves, which a Lua listener can see (call count, a listener with side
effects): a behaviour change (D181), not built. No CP, VP or EUI file in the fork registers a listener for it (only a
comment, `NewCustomModOptions.xml`:1150, and an unrelated local function of the same name, `InfoTooltipInclude.lua`:156)
`[C]`, so it would be invisible in this mod set; whether to make it is the MC's call. MI10 (each promotion's children
found once per call instead of a full scan per promotable promotion) is exact but sits in the 0.02-0.04 % of
`AI_promote` beside `canPromote` (census-a 1.4: 0.28 / 0.30 against 0.26 / 0.28), under the floor, and no accepted item
rewrites its function.

### 10.3 What each built item does, and why it is exact `[C]` unless marked

- **PF1.** The branch at 1703 is entered only with `bPlotVisibleToTeam` true, and 1693 has already returned FALSE
  unless `bCanEnterTerrainIntermediate` and `bCanEnterTerritoryIntermediate` are both true. The recompute is
  `(iMoveFlags & IGNORE_RIGHT_OF_PASSAGE) || canEnterTerritory(plot team, iMoveFlags & DESTINATION)` and
  `canEnterTerrain(*pToPlot, iMoveFlags)`; the cache (1118-1122) holds `canEnterTerrain(*pPlot, iMoveFlags)` with the same
  `iMoveFlags` and `HaveFlag(IGNORE_RIGHT_OF_PASSAGE) || canEnterTerritory(ePlotTeam, false)`; `iMoveFlags` never
  carries `MOVEFLAG_DESTINATION` (cleared at 1098) and keeps the finder's `IGNORE_RIGHT_OF_PASSAGE` bit. Both callees
  are `const` reads that raise nothing. So the recompute is true whenever it runs, provided the node's cache is this
  search's: A10's 32-bit generation stamp, 4813's refreshes (688 for extra children, 3160 for stop nodes) and
  `NodeAddedToPath`'s neighbour fills (1841-1866) give that. The verify build checks every recompute and records in the
  diff row (k4) whether the node's stamp was the current one.
- **PF2.** `CvUnit::VP64CanEnterTerrainBoth` is `canEnterTerrain`'s text with each test evaluated once and two outputs.
  `MOVEFLAG_DESTINATION` is read at three places only (impassable deep water for sea units 4761, impassable ice 4772,
  passable ocean 4799, `CvUnit.cpp`), where the outputs split. All callees are `const` and raise nothing. A later
  upstream change to `canEnterTerrain` must be repeated in it: the verify build compares both answers with the two stock
  calls at every fill.
- **PF9.** `BuildRouteCost` reads the node's plot, the player's builder AI and trait, and the search's route, build and
  purpose; `parent` is unused. Nothing it reads changes inside a search (no raise, no lock release), so the first answer
  per plot holds for the rest of the search. Memo: `CvAStar::m_kVP64P5.vMemo`, one entry per node of that finder,
  stamped with `GetCurrentGenerationID()` (never 0 during a search, one more per search).
- **PF13.** `ArmyStepCost` is at least `(PATH_BASE_COST * 54) / 100` = 64 (its smallest scale, a route; the enemy-city
  doubling only raises it). If a child already has `m_iKnownCost > 0` and the parent's `m_iKnownCost + 64 >=` it,
  `LinkChild` returns NS_FORBIDDEN (turn limit, negative cost, length cap) or NS_OBSOLETE (732) whatever the step cost,
  both before any state change; `m_iDestHitCount` and `m_iProcessedNodes` move only on NS_VALID, and the step finder's
  `AddStopNodeIfRequired` is `return false` (3314). So the child is skipped before its validity test (`m_iTestedNodes` is
  still counted). This is the census's "a closed node cannot improve" in a form that needs neither a closed node nor a
  consistent heuristic, only the step cost's lower bound.
- **PF14.** `ArmyStepValidLand` and `ArmyStepValidWater` read `parent` only for NULL; `ArmyStepValidMixed` reads it only
  for a water plot (into water only from water or the start plot), so a mixed search's water plots are not kept. Every
  other read (the plot, the player's `CanCrossMountain` / `CanCrossIce`, teams, war, open borders, the finder's flags and
  destination) is constant inside a search. `ArmyStepCost` is rebuilt from five kept flags of the child (route, rough,
  water, city, near a city of an enemy) and two of the parent (water, city), in the stock order.
- **PF15 + TR5.** `vDestPlots` is the function's own copy (by value), so the stock sort has no outside effect. The stock
  loop takes, for each closed node, the first remaining copy of its plot (`equal_range`, then `erase` of one element); a
  per-plot count of the remaining copies gives the same answer per node, also for duplicates in the list and for the
  two layers' nodes of one plot. The result key is the closed node's plot index either way. The count table is the
  finder's (`vDest`), stamped by its own per-call counter (`uDestStamp`), not the generation id: a search that
  `FindPathWithCurrentConfiguration` refuses before it counts a generation still gets a fresh table.

### 10.4 Statics and globals added, with the two-thread answer `[C]`

- **None in the product build** (`VP64_SPEED_P5` alone). The state is one member per finder object, `mutable
  VP64P5::FinderData CvAStar::m_kVP64P5` (two vectors, one counter).
- **Live across a hook raise?** No: an entry is read only inside the search that stamped it (PF9, PF14) or the
  `GetMultiplePaths` call that stamped it (PF15), and a search neither lets go of the game-core lock nor raises a hook
  (the callbacks are `const` reads; the entry points `GetPath`, `GetPlotsInReach`, `GetMultiplePaths` take the lock when
  the caller does not hold it, `CvAStar.cpp` 3560, 3641, 3698 and 965).
- **Reachable from a ui-thread DLL call?** The army and build-route searches run on `GC.GetStepFinder()`, ONE object for
  both threads (`CvGlobals.cpp` 3697-3700), unlike the unit path finder (`GetPathFinder()` picks the ui thread's own
  object, 3694). A ui-thread search on it takes the same lock, so it can run only between two core-thread searches, never
  inside one; it stamps with the next generation, so no entry of another search is read. The stock node arrays of that
  object already depend on the same lock.
- **Verify and spoil builds** add only `VP64SpeedVerify.h`'s logger statics (its own SRW lock), as every package.

### 10.5 Defines, counters, negative controls

`VP64_SPEED_P5` (the six items); `_VERIFY`: per-item rows `P5.PF1`, `P5.PF2`, `P5.PF9`, `P5.PF13`, `P5.PF14` (cost),
`P5.PF14v` (validity), `P5.PF15` in `VP64SpeedTotals.csv` (each item's coverage; the stock answer is played); `_SPOIL=n`:
each item's n-th fast answer wrong, so a verify run must report a difference per item; `_SPOIL_EVERY=n`: every n-th fast
answer wrong, verify off (the identity job's negative control). The verify build also counts, changing nothing, the two
items the plan builds only after counts: `P5.PF4calls` (`PathCost` evaluations in `LinkChild`), `P5.PF4bound0` (those
whose child already has a known cost no higher than the parent's: any cost >= 0 leaves it obsolete), `P5.PF4obsolete`
(all made obsolete by the cost test), `P5.PF12children` and `P5.PF12dups` (river children of the city-connection and
build-route searches, and the repeats within one node's list). PF4 is built only if `bound0` is a real share of `calls`
and the danger-map guard can be kept; PF12 only if `dups` is.

### 10.6 Builds, identity and timing (filled as they run)

Five fast define-on builds, `perf/evidence/0562/5322/fastbuilds_5322.sh`: `trade` (base arm), `on`, `verify`, `spoil`,
`spoilevery`, each with the pin's seven marker defines and the TRADE set (P5 is measured on top of TRADE). They wait for
MC-B's workstation slot (0562 #33124). Then the define-off byte check (control route, `defineoff_control.py`, two LTO
links, MC-B's word); identity (G 350-355, L 200-212, the Standard fixed-seed 0-50 game), verify, the negative controls,
the counts, memory after 10 turns and D24 on the laptop; the D178 pair and grade A on oldpc: each by START-REQUEST to
MC-B.

**Second run (impl-5322, 2026-12-06 from 13:57 EST).** The fork branch `perf/speed-p5-55` was pushed at `419e47026`
(14:0x, `push_fork_5322.sh`, plain; the remote head checked with `ls-remote`); later fixes go on top as new commits. The
workstation gate `gate_5322.py` now uses the shared slot reader `tools/queue/desk_slots.py` (ticket 5275) and MC-B's
HOTFIX HOLD #33302: GO needs (a) impl-5264's second `LTO END 5264` after #33302, (b) after it an MC-B post on 0136 or
0562 with GO and 5322 in one clause (MC-B #33435, 15:14, is that GO for plain GAPs), (c) `desk_slots.py --kind GAP
--plain --who impl-5322` exit 0, (d) fewer than three plain GAPs open (desk_slots's `beside` list), (e) C: >= 43 GB (one
fast build adds about 0.4 GB). Offline test `test_gate_5322.py` (the desk replayed as it stood before #33412, with
synthetic posts, and the real desk at 15:11): 12 of 12 as expected. Between builds the runner `gap_5322.sh` stops after
the current build when desk_slots reports a block (LTO, RULE A or a hold). Correction (2026-12-06 15:1x): the first form
also opened (b) on impl-5324b's `GAP END 5324`; at 15:09 that worker opened and closed a held slot with nothing built
(#33419/#33420), so the gate said GO early and GAP 5322 opened at 15:12 (#33429). It was stopped at 15:13 before any
P5 build (#33430/#33432). A held slot is not the end of anyone's step. **No P5 build had run at the second run's
hand-over (16:3x):** the gate waited on three open plain GAPs, then C: at 41.6 GB, then an open LTO 5324. The identity
job's L game now plays 200-212 with `perf/speedkit/tbpair.py`'s memory sampler, so `judge.txt` carries memAfter10MB per
arm (one run an arm, report only; the series of record is the D24 phase's, as 5320's and 5323's).

Expected: every arm compiles; warnings of `on`, `verify`, `spoil`, `spoilevery` equal to `trade`'s (`warncmp.py`), or
new ones only in the added lines.

**Third run (impl-5322, 2026-12-06 from 16:34 EST): builds and the smoke identity job.** `[C]`
- The five fast builds of `perf/speed-p5-55` @`419e47026` all compile (rc 0, about 2 min each, 16:48-17:12; a fast
  build tree is 0.75 GB measured, not 0.4 GB as first guessed). `warncmp.py`: `on`, `verify`, `spoil` and `spoilevery`
  carry exactly `trade`'s 86 warning sites, so P5 adds no warning. DLL SHA-256 heads: trade A82877EA, on 89A9FB8C,
  verify 8BDE0D5E, spoil 84CD2E3A, spoilevery 7235BB15 (full hashes in `perf/evidence/0562/5322/inputs.json`).
  C: reached its 43 GB floor after `trade`, so the other four trees are on F: (MC's F: rule; `C5322_OUT`).
- Gate form on main's `desk_slots.py` with ticket 5278's plain-GAP cap: the gate and the runner's re-checks pass
  `--ticket 5322` (one's own open GAP is not counted). An LTO and two other starts in the same minute (16:47) stopped
  the first GAP after `trade` (MC-B #33631); the runner now polls at a random 20-44 s step. A bash runner must not be
  edited while it runs (bash reads the file as it goes: the 16:50 runner died on a syntax error after its build and
  its GAP END had to be posted by hand); it now runs from a private copy.
- J0 smoke on oldpc (MC-B's grant #33696; the laptop was taken), job 20261206-174149-0d34, 2026-12-06 17:41-17:46,
  exit 0, `job5322: PASS`, 12 of 12 lines (`perf/evidence/0562/5322/j0-judge.txt`): on = trade IDENTICAL in G
  (350-352, 22511 rows), L (200-202, 12544 rows) and S (0-2, 516 rows); verify IDENTICAL with 0 differences in every P5
  row; spoil IDENTICAL with spoils 1 and differences 1 in each row; spoilevery DIFFERENT. Checks in G's two turns: PF1
  3.93 M, PF2 2.05 M, PF9 0.98 M, PF13 10.1 M, PF14 14.4 M (PF14v 7.4 M), PF15 2.80 M. The PF4 and PF12 count rows
  (reported, not built): G PF4 calls 7.21 M, of them bound 0 in 4.14 M and obsolete in 5.48 M; PF12 children 2.19 M,
  duplicates 1.02 M. Smoke runs end before turn 10, so memAfter10MB is empty in J0 (it comes from J1's L).
- J1 on oldpc, job 20261206-174902-a4fd, 2026-12-06 17:49-17:58, exit 0, `job5322: PASS`, 12 of 12
  (`perf/evidence/0562/5322/j1-judge.txt`): on = trade IDENTICAL in G 350-355 (56752 rows), L 200-212 (78158 rows) and
  S 0-50 (20249 rows); verify 0 differences in every P5 row; spoil caught; spoilevery DIFFERENT. Verify checks (G / L /
  S): PF1 9.10 / 8.34 / 1.40 M, PF2 4.70 / 6.41 / 1.14 M, PF9 2.43 / 0.73 / 0.06 M, PF13 18.4 / 20.7 / 4.40 M, PF14
  26.5 / 29.8 / 6.54 M, PF15 6.82 / 2.63 / 0.10 M. Count rows: PF4 calls 16.8 / 17.8 / 2.77 M, bound 0 in 9.67 / 9.24 /
  1.38 M, obsolete in 12.8 / 12.6 / 1.92 M; PF12 children 4.94 / 0.69 / 0.14 M, duplicates 2.31 / 0.31 / 0.07 M.
  L memAfter10MB, one run an arm (report only): trade 239.7, on 239.9 (+0.2 MB, +0.08 %), verify 242.1, spoil 232.6,
  spoilevery 240.4 MB.
- J2 V300 on oldpc, job 20261206-175928-ec51, 2026-12-06 17:59-18:14, exit 0, `job5322: PASS`
  (`perf/evidence/0562/5322/j2-judge.txt`): the Standard fixed-seed game 0-300, verify = trade IDENTICAL (1012228 rows),
  0 differences in every P5 row over PF1 124.7 M, PF2 70.1 M, PF9 23.4 M, PF13 162.1 M, PF14 234.6 M (PF14v 132.9 M),
  PF15 31.2 M checks. Counts: PF4 calls 219.4 M, bound 0 in 119.6 M (55 %), obsolete in 161.3 M (73 %); PF12
  children 37.9 M, duplicates 17.7 M (47 %).
- Not verified after the third run: any timing; the define-off byte identity; D24; memory beyond one run an arm.

### 10.7 Not verified (first run)

Everything after the code. PF1 rests on the node cache being this search's at every `PathValid` call (read in the code;
checked only by the verify run). PF13's gain depends on how often a neighbour's known cost is within 64 of the parent's,
unmeasured until the verify run. PF15's share after TRADE is unmeasured.

### 10.8 PF4 and PF12 built (fourth run, impl-5322, 2026-12-06 from 18:2x EST)

Lead-0562's decision (brief w-5322.md "Fourth run", on the counts of 10.6): build both in P5 before any timing, as new
commits on top of `419e47026`. Fork commit **`d627ef1f6`** on `perf/speed-p5-55` (`CvAStar.cpp` +115/-6,
`CvAStar.h` +11, `VP64SpeedP5.h` +24/-4); both items are under `VP64_SPEED_P5` itself, **no sub-define**: each has its
own verify rows, so a fault in one shows in its row without a separate arm. `linecheck55.py`: OK, 4 files (20 blocks
in `CvAStar.cpp`). Line numbers below are the fork file's at `d627ef1f6`.

**PF4, what it does `[C]`.** `CvAStar::LinkChild`, after the turn-limit test and before `udCost`: for the unit path
finder (`udCost == PathCost`; `CvTwoLayerPathFinder::Configure` sets no other cost) it returns `NS_OBSOLETE` without
calling `PathCost` when `VP64P5PF4Skip` holds: the child's known cost is `> 0` and `<=` the node's (bound 0), the path
log is off, and the danger guard holds.
- *Why the result cannot differ.* With bound 0, a cost `c >= 0` gives `c + node >= node >= check` (known costs), so the
  stock code returns `NS_FORBIDDEN` (the normalized-distance test) or `NS_OBSOLETE` (the
  obsolete test); `c < 0` gives `NS_FORBIDDEN`. No return before `NS_VALID` changes any node, list or counter. The two
  callers (`CreateChildren`'s two loops) tell only `NS_VALID` apart (`m_iProcessedNodes`, the destination count is
  outside LinkChild); `LogNodeAction` records the state only while `g_bPathFinderLogging` (a debug-build unit filter),
  hence the log guard.
- *PathCost's writes.* (1) `SetTempResult` (the moves and turns of the step): read only by
  `CvTwoLayerPathFinder::NodeAddedToPath` (non-initial), and every such call follows a cost call on the same pair
  (LinkChild's own on an `NS_VALID` link, or `UpdateDownstreamNodes`' `udCost` right before its `NodeAddedToPath`), never
  a skipped one, which returns before any link. (2) The child's end-turn danger cache (`PathEndTurnCost`:
  `kToNodeCacheData.iEndTurnDanger` / `bEndTurnDangerKnown`, filled by `pUnit->GetDanger`, which can search again).
  The guard skips only when that fill cannot happen: the unit is not AI-controlled (`PathEndTurnCost` returns before
  the danger part), the search has no danger (`doDanger()` false) or the child's danger is already known. Nothing else
  in `PathCost` / `PathEndTurnCost` writes (movement costs, plot and player reads, `GetExploreValue` are `const` reads).
- *Not covered.* An `int` overflow of `c + node` (stock UB; costs are far below it) `[I]`.

**PF12, what it does `[C]`.** In `CreateChildren`'s extra-children loop of the city-connection and build-route searches
(`udGetExtraChildrenFunc` is `CityConnectionLandGetExtraChildren` or `CityConnectionGetExtraChildren`; path log off),
each list gets a fresh stamp (`VP64P5NextSeen`, a per-finder counter; `PlotMemo::uSeen` per plot). A plot met again in
the same list whose node already has a known cost (`> 0`) is not tested and not linked; its destination hit
(`m_iDestHitCount`) is still counted, as the stock loop counts it after the test, and the parent test before it is
kept. A repeat of a plot whose known cost is still 0 runs the stock code (counted as `P5.PF12k0`).
- *Why the repeat is a no-op.* The validity callbacks (`CityConnectionLandValid`, `CityConnectionWaterValid`,
  `BuildRouteValid`) read only the two plots and the search's data; the cost is `PATH_BASE_COST` (no cost callback) or
  `BuildRouteCost` (the plot and the search's data, PF9). So the repeat sees the same validity and the same step cost
  `c` from the same node. If the first occurrence was linked, the child's known cost is `node + c` (or lower after a
  downstream update), so the repeat is `NS_OBSOLETE` provided that cost is `> 0`, which is the condition; if it was not
  linked, the repeat's inputs are the same and it is not linked either. The node's own known cost cannot fall during its
  expansion (costs are `>= 0`, so its descendants never cost less than it). `UpdateNodeCacheData` does nothing here
  (no unit). The zero case matters: `BuildRouteCost` is 0 for a city plot or a same-route trait plot, and a repeat of a
  node at known cost 0 is linked again by the stock code (a second `m_childNodes` entry, `m_iProcessedNodes`): such a
  repeat is not skipped.
- `m_iDestHitCount` is read only between two `CreateChildren` calls (`FindPathWithCurrentConfiguration`, `> 2` ends the
  search), so counting the skipped repeat's hit at its place in the loop keeps every read.

**Verify, spoil, counters (`_VERIFY`).** `P5.PF4`: for every child the fast build would skip (decided before the link),
the stock call runs and the child must not have been linked; `P5.PF4d`: its danger-known flag unchanged by the stock
call; `P5.PF4t`: at every non-initial `NodeAddedToPath`, the temp result belongs to the cost call on the same
(parent, node) pair (`PathCost` records the pair). `P5.PF12`: every skipped repeat must not have been linked. Counts:
`P5.PF4calls`, `P5.PF4bound0`, `P5.PF4guard` (bound 0 refused by the danger guard), `P5.PF4obsolete`,
`P5.PF12children`, `P5.PF12dups`, `P5.PF12k0`. `_SPOIL=n` (with verify): the n-th linked child that is not skippable is
claimed skippable (PF4, PF12), so a verify run must show a difference in each row; `_SPOIL_EVERY=n` (no verify): every
n-th cost call or extra child is skipped, so the game must change. `job5322.py` now lists `P5.PF4`, `P5.PF4d`,
`P5.PF4t`, `P5.PF12` among the rows that need 0 differences, `P5.PF4` and `P5.PF4t` among the rows that need checks, and
asks the spoil arm to catch `P5.PF4` and `P5.PF12` each in its own row (`test_job5322_pf.py`, 6 of 6).

**For P6 (impl-5325's questions, 5322 #33884) `[C]`.** (1) PF4 acts only in unit searches (`udCost == PathCost`); the
step finder's searches (routes, armies) are not touched by it (armies have PF13), so every `P5.PF4` check is a unit
search's and the P6 overlap is the whole of PF4 there. (2) The danger guard is kept: whether a lazy `GetDanger` in a
search is free of effects was not proven (`Configure` refreshes the owner's danger map before a unit search, but the
fill itself is a write that later cost calls of the same search read, and the pin's danger path carries
`VP64_SPEED_DANGER`'s caches); the guard is one function, `VP64P5PF4Skip` (static, end of `CvAStar.cpp`), and its
refusals are counted (`P5.PF4guard`). (3) Neither item can reach a Lua raise: `PathCost`, `PathEndTurnCost` and
`CvUnitMovement`'s cost functions call no `GAMEEVENT` / `CanMoveInto` (the raise is in `CvUnit::canMoveInto`,
`CvUnit.cpp` 5392, reached from validity, not cost), and PF12's skipped validity callbacks are the city-connection and
build-route ones, which raise nothing.

**Statics and threads.** None added in the product build: the PF12 stamp and marks are members of the finder object
(`m_kVP64P5`), as PF9's; the verify-only pair pointers too. The two-thread answer of 10.4 holds unchanged (the unit path
finder of the ui thread is its own object; the step finder's searches take the game-core lock).

### 10.9 Identity re-run of `d627ef1f6` (fifth and sixth runs, impl-5322, 2026-12-06)

**Builds `[C]`.** Fast builds (`perf/speedkit/kitbuild.py`, the pin's 7 markers + the TRADE set, + `VP64_SPEED_P5`
for the four P5 arms) of fork `perf/speed-p5-55` @`d627ef1f6`: `on` CE8AC62B and `verify` 5C92606D (fourth run, on F:),
`spoil` 3B300CC7 and `spoilevery` CBB2E4AE (GAP 5322 22:14-22:19, C:, rc 0 each, about 2 min each); `trade` A82877EA
(TRADE only, third run). `warncmp.py`: every P5 arm has the same 86 warning sites as `trade`. Job inputs: `inputs.json`
on `w-5322` @`b44b40e40` (34 files).

**Jobs (oldpc, MC-B grant #34301 `tb-5322-p5r`, alternating with impl-5325c's P6 jobs; headless functional, one run
an arm, AI logging off; `jr_5322.py`).** Pass lines: `job5322.py`'s docstring (on = trade and verify = trade
IDENTICAL over every stats.db table; 0 differences in every P5 row incl. `P5.PF4`, `PF4d`, `PF4t`, `PF12`; checks > 0
in `PF1`, `PF2`, `PF15`, `PF4`, `PF4t`; the spoil arm IDENTICAL with spoils and differences >= 1 and `P5.PF4` and
`P5.PF12` each caught in its own row; spoilevery DIFFERENT).
- J1r G,L,S: job `20261206-224614-d12e`, 22:46-22:56 (488 s), exit 0, **job5322: PASS** (12 of 12 lines; judge in
  `perf/evidence/0562/5322/j1r-judge.txt`) `[L]`. on = trade and verify = trade IDENTICAL in all three (G 15 tables
  56752 rows, L 16 / 78158, S 16 / 20249); every P5 row 0 differences, `P5.PF4`, `PF4d`, `PF4t`, `PF12` included; the
  spoil arm IDENTICAL with `P5.PF4` and `P5.PF12` each caught in its own row (diffs 1, spoils 1) in G, L and S;
  spoilevery DIFFERENT in all three. L memAfter10MB (one run an arm, report only): trade 241.0, on 240.7 MB (-0.3 MB).
  Counts from the verify arm (computed from the judge's numbers):

  | game | PF4calls | PF4 skips (share of calls) | bound 0 (share) | guard refusals (share of bound 0) | PF12 extra children | PF12 skips (share) | dups | k0 |
  |---|---|---|---|---|---|---|---|---|
  | G 350-355 | 16,779,273 | 5,561,096 (33.1 %) | 9,667,239 (57.6 %) | 5,115,912 (52.9 %) | 4,939,625 | 794,264 (16.1 %) | 2,305,163 | 1,472,054 |
  | L 200-212 | 17,767,936 | 7,823,731 (44.0 %) | 9,244,505 (52.0 %) | 2,906,442 (31.4 %) | 690,808 | 153,333 (22.2 %) | 312,823 | 145,000 |
  | S 0-50 | 2,772,034 | 1,457,677 (52.6 %) | 1,378,757 (49.7 %) | 246,124 (17.9 %) | 144,814 | 25,967 (17.9 %) | 71,310 | 44,549 |

  In all three, `P5.PF4d` checks = bound 0 - guard refusals exactly (G 4,551,327; L 6,338,063; S 1,132,633). PF4 skips
  exceed that number, so they also count skips outside the bound-0 counter's case `[I]`: not read in the code this
  run. The danger guard refuses about half of G's bound-0 children: a lazy danger fill proven free of effects would
  widen PF4 there (10.8 point (2)).
- J2r V300 (Standard fixed seed 0-300, arms trade and verify): job `20261206-225637-e6c9`, 22:56-23:12 (894 s), exit
  0, **job5322: PASS** (`perf/evidence/0562/5322/j2r-judge.txt`) `[L]`: verify = trade IDENTICAL over 16 tables,
  1,012,228 rows; 0 differences in every P5 row (no row with diffs > 0). `P5.PF4` 83,889,691 checks (38.2 % of
  219,446,626 `PF4calls`), `PF4d` 67,302,219, `PF4t` 52,448,822, `PF12` 8,588,739 (22.7 % of 37,894,353 extra
  children), `PF1` 124,734,476.
- Not verified by these jobs: timing (no timed run of PF4/PF12 yet), D24, the define-off byte identity of
  `d627ef1f6`, memory beyond one L run an arm.

### 10.10 PGO arms, define-off check, D24, memory and grade A (step 6, seventh run, impl-5322, 2026-12-07)

Lead-0562's decision (a) (#34153): both arms are built here with the same tool (`r0960` = 0a1cffe5f's
`perf/speedkit/build_as_pin.py`), the same stubs and session, each trained with its own profile (PERFORMANCE.md like
with like): **pin** = P5's base TRADE (fork `1ae1b885f`, the 7 markers + `VP64_SPEED_TRADE`, `_TR4`, `_TR7`, `_TR8`),
**on** = P5 (`d627ef1f6`, + `VP64_SPEED_P5`). Placed by MC-B's PLAN #34359 (S6 approved #34304; part 2 requested
#34586). Drivers: `perf/evidence/0562/5322/pgo5322.py` (builds, merges, inputs, submits), `tjob5322.py` (the testbed
job), `lane_5322.py` (one 'LTO START/END 5322' around a pair of links, so the pair holds the LTO lane),
`tr_5322.py` (one testbed job with START/END and the merges).

- S6-1 (workstation, LTO lane): `pgo5322.py build pin instr`, `build on instr` (config pgo-instr). Expected about 6-8
  min each (5320's same links 376 s and 456 s).
- S6-2 (oldpc, functional): training G 350->355, L 200->210, S 0->50, one run per arm and set, AI logging off; pass =
  exit 0 and one non-empty raw profile per run; merged with llvm-profdata on the workstation. Expected about 5 min.
- S6-3 (workstation, LTO lane): `build pin rel`, `build on rel` (release-pgo, each its own profile).
- S6-4 (workstation, LTO lane): define-off byte check by the control route (`defineoff_control.py --markers`).
- Then (part 2, #34586): D24 + memory on the laptop (`--mode d24mem --jobs 1`), the oldpc D178 pair (`--mode pair`)
  and grade A (`--mode grade`, 12 runs per arm, sampled profile delta), oldpc quiet.

Results are filled below as they come in.

**S6-1 `[C]` (2026-12-07 00:50-01:02, LTO lane turn 1 after impl-5325d's define-off pair; 'LTO START/END 5322'
#34595/#34636).** Both instrumented links rc 0: pin instr 370 s, DLL `05914761...`; on instr 322 s, DLL `EC179D4C...`
(records `C:/c5-64bit-work/5322/pgo/instr-{pin,on}/pgo5322.json`). The pin instr DLL differs from 5320's instr build
of the same commit and defines (`DBE0E9B5...`): instrumented builds are not compared by bytes here (the source copy's
path differs) `[I]`; the release-pgo arms are what the timing compares, each with its own profile.

**S6-2 `[L]` (oldpc, job `20261207-010221-934b`, 01:02-01:06, grant #34304, `tr_5322.py`).** Exit 0, `tjob5322
train: PASS`: six runs (pin and on; G 350->355, L 200->210, S 0->50), each series exit 0 with one raw profile of
11.56-11.60 MB. The raw profiles are above the host's fetch limit (5 MB): fetch them with `tb.py fetch <job> --include
"raw/*/*.profraw"` (tr_5322.py does since 01:1x). Merged on the workstation (llvm-profdata, rc 0):
`C:/c5-64bit-work/5322/pgo/profile-pin/vp64-5322-pin.profdata` 11,256,600 B sha256 `e5346241...`, 47,478 functions;
`profile-on/vp64-5322-on.profdata` 11,254,792 B sha256 `c8197938...`, 47,476 functions (records `merge.json` beside
each).

**S6-3 'on rel' ADOPTED, not built here `[C]` (eighth run, 2026-12-07 13:4x EST; lead-0562 #34411 conditions, brief
"Resumed eighth run").** Account B stopped 02:16-13:2x (weekly limit) before S6-3 ran; impl-5325e built this arm as
P6's base (`pgo5325.py build pin rel`, 03:15-03:20 EST, MC #34680; plan 11.6 on `task-5325-speedups-p6`).
`perf/evidence/0562/5322/adopt_rel_on_5322.py` (exit 0, RESULT ADOPT, `C:/c5-64bit-work/5322/pgo/rel-on-adopt.json`)
checked against this ticket's own records: record rc 0, commit `d627ef1f6` and describe `0.1b5h3-43-gd627ef1f6d+speed`,
the 12 defines and CL line equal to S6-1's `instr-on` record, config release-pgo, profile SHA-256 = this ticket's
`vp64-5322-on.profdata` (`c8197938...`, 47,476 functions, hashed now), PGO diagnostics all 0 and 0 unmatched functions;
build-log lines equal to S6-1's `instr-on` (source fingerprint `6f226783e587e6b9...` over 500 files, clang-cl / lld-link
19.1.7, MSVC 14.43.34808, SDK 10.0.26100.0, python 3.11.5, dll.lock `bc9f5dde3`, link environment `fe9449c6ced7fc39`,
marker-defines line, 22 majors, render messages on); this ticket's `r0960` `build_as_pin.py` SHA-256 `49da7bf9...58ff`
and stubs tree `e3e35ce1...ccc0` equal 5325's recorded values (5325's own `r0960` and stubs trees were deleted, so that
side is by its record). DLL `E7D32A16AA71DF5542E4013185A015A44CEB19EBE57AD7838026A45A4054B5F2` (= record and build
log), PDB `BA515D1B3ED1EF50120EAE14003336077D7A28C1F8D489DDFCBCC510F27AA5C0`; copied by `adopt_copy_5322.py` (hash
checked) to `C:/c5-64bit-work/5322/pgo/rel-on/` with a `pgo5322.json` record naming its origin. S6-3 is now only
`build pin rel` (one LTO link). D24 plays only the on arm, so `pgo5322.py inputs d24 --arms on` and `tjob5322.py --mode
d24` (checks the on arm only) let J-D24 run before the pin link; memory (`--mode mem`) needs both arms.

**J-D24 `[L]` (laptop, job `20261207-134928-c8df`, 2026-12-07 13:51-14:09 EST, the MC's GO #35106, `tr_5322.py --mode
d24 -- --mode d24 --jobs 1 --arms on`).** Exit 0, `tjob5322 d24: PASS`: run_d10 on the on release-pgo DLL
(`E7D32A16...`, version string `0.1b5h3-43-gd627ef1f6d+speed Copy`) in the pin's server layout (`server.exe` ee255619)
against the 32-bit pin i0-vp55 `536ab00f1` (`24BD72DF...`), games tiny and standard (subset form, huge not run, as
5320, 5323, 5324, 5325), parts writer / behaviour / cross-load pass / pass / pass in both, 1081 s; AI logging off in
both arms. run_d10's report names `dll.lock` b2690b0e1 because the job shipped the branch with main merged: the lock is
only reported there, the DLL played is the one hashed above `[C]`.

**S6-3 'pin rel' and S6-4 define-off `[C]` (ninth run, 2026-12-07 16:46-17:00 EST, one LTO turn opened by the MC's
'LTO START 5322' #35362, closed by 'LTO END 5322' #35386; `lane_5322.py --mc-go 35106`).**
- `pgo5322.py build pin rel` (release-pgo, profile `vp64-5322-pin.profdata` `e5346241...`, fork `1ae1b885f` + the 7
  markers + the TRADE set, `r0960`'s `build_as_pin.py`, stubs as S6-1): rc 0 in 338 s; DLL
  `E5B2047C3C56AEFF9F9D78A6E4DB6B8C8B60F0AE7A3CDEC0708C3D827241E8D8`, PDB
  `23909b7d3271856981d7d22e421b810eb9e311ef4202d39e2a4c794fd9ae806b`, in `C:/c5-64bit-work/5322/pgo/rel-pin/` with its
  `pgo5322.json`. Both timed arms now exist: pin `E5B2047C...`, on `E7D32A16...` (adopted, above).
- `defineoff_control.py --repo C:/c5-64bit-work/5322/r0960 --markers` (run inside `quietlock.py run`): P5's head
  `d627ef1f6` with the 7 markers on and `VP64_SPEED_P5` off, against the pin `bc9f5dde3` (Release-5.5-81) built the same
  way (release, no PGO): both links rc 0 (259 s, 250 s; repeatability check OK, 186 link inputs, no time stamps); DLLs
  `e4875a72...` and `6d9d76ef...`, 16,677,376 B each, **IDENTICAL-EXCEPT-BUILD-ID** (only `pe.TimeDateStamp`, the
  CODEVIEW time stamp and PDB GUID+age, the REPRO time stamp differ; `opt.CheckSum` equal). So P5's code compiles away
  completely with its define off. Record: `perf/evidence/0562/5322/defineoff-s64.{txt,json}`; the build trees were
  deleted after the check.

**J-mem `[L]` (laptop, job `20261207-170249-e2b7`, 2026-12-07 17:04-17:08 EST, the MC's GO #35390, `tr_5322.py --mode
time -- --mode mem`).** Exit 0, `tjob5322 mem: PASS`: save L (HI-0771, turns 200->210), 3 runs per arm, release-pgo pin
`E5B2047C...` against on `E7D32A16...`, AI logging off. Memory after 10 turns: pin 244.0 / 241.6 / 240.3 MB (mean
242.0), on 240.8 / 245.0 / 240.1 MB (mean 242.0): on - pin +0.0 MB (+0.00 %), inside the +3 % bound. The two arms'
stats.db are IDENTICAL (16 tables, 78,158 rows). Fetched to `C:/c5-64bit-work/5322/tb-J-mem/`.

**J-pair `[L]` (oldpc QUIET, job `20261207-170428-4d2a`, 2026-12-07 17:06-17:11 EST, GO #35390, `--mode pair`).** Exit 0,
`tjob5322 pair: PASS`: 3 runs per arm, interleaved, G 351-356 and L 201-210 (the post-load turn not timed), AI
logging off, pin `E5B2047C...` vs on `E7D32A16...`; stats.db IDENTICAL (G 15 tables / 68,036 rows, L 16 / 71,437).
Mean s/turn per run (a screen, not the grade): G pin 3.410 / 3.424 / 3.464, on 3.219 / 3.206 / 3.230 (about -5.9 %);
L pin 2.057 / 2.054 / 2.048, on 1.939 / 1.947 / 1.939 (about -5.5 %). No regression, so J-grade followed at once on the
same GO (#35390 named the QUIET pair and the grade).

**J-grade `[L]` (oldpc QUIET, job `20261207-171139-d058`, 2026-12-07 17:12-17:33 EST, GO #35390, `--mode grade`): job exit
1, because its sampled part failed; the timed series are complete.** 12 runs per arm, interleaved, same windows and
arms as J-pair; both series exit 0, stats.db IDENTICAL (G 15 tables / 68,036 rows, L 16 / 71,437). The quiet record:
alone, no disturbance, no over-bound window (foreign CPU 0.078 cores mean, limit 0.1; Defender 50 s CPU over the job).
`perf/evidence/5325/window5325.py` (no run left out):

| game | pin s/turn (n=12, cv) | on s/turn (n=12, cv) | on - pin | 95 % CI (Welch) | detectable |
|---|---|---|---|---|---|
| G 351-356 | 3.4141 (0.38 %) | 3.2086 (0.44 %) | -0.2055 s (**-6.02 %**) | -0.2170 .. -0.1940 s | 0.0155 s |
| L 201-210 | 2.0495 (0.40 %) | 1.9468 (0.44 %) | -0.1027 s (**-5.01 %**) | -0.1098 .. -0.0956 s | 0.0095 s |

Both significant (`perf/evidence/0562/5322/grade-{G,L}.txt`, judge `jgrade-judge.txt`). This is P5 against TRADE
(the arms differ only by `VP64_SPEED_P5`), each arm with its own trained profile.

**The sampled runs failed (tooling, not P5) `[C]`:** all four (`G-pin-1`, `G-on-1`, `L-pin-1`, `L-on-1`) ended with
`VP64Server.exe,server.exe did not start (exit 0)`: the server ran and exited 0 in about 20 s, but the sampler never
attached. Cause: ticket 5135 (`07dd48d31`, merged 2026-12-07 03:35, after 5325's grade) made
`tools/testbed/jobs/hostruns.py` `_x64_cmd` return the server name as the comma list `VP64Server.exe,server.exe`, and
`perf/sampler/sampler.py` `wait_for_child` compares ONE name exactly, so `perf/evidence/0964/job0964.py`
`profile_run` (used by tjob5322, and by 5320/5323/5324/5325's grade jobs) can no longer find the server. Every sampled
profile run through `profile_run` since 03:35 fails the same way until the sampler accepts a comma list. Workaround
in this ticket only: `tjob5322.comma_name_wait` wraps `wait_for_child` for the job (a comma list matches any of its
names; one name goes to the original); offline test `test_tjob5322_comma.py` 4/4. `--profiles-only` plays only the
sampled runs. The MC filed the sampler fix as ticket 5357 (#35428) and granted the re-run.

**J-prof `[L]` (oldpc QUIET, job `20261207-173820-9611`, 2026-12-07 17:38-17:41 EST, the MC's grant #35428, `--mode grade
--profiles-only`).** Exit 0, `tjob5322 grade: PASS`: the four sampled runs attached with the wrapper (walks G-pin 3,467,
G-on 3,250, L-pin 4,641, L-on 4,389; perf/sampler CPU mode, 10 ms). `tools/x64-dll/pgo/profile_delta.py` (pin -> on,
`perf/evidence/0562/5322/delta-{G,L}.txt`):

- Sampled total: G 53.78 -> 50.62 G cycles (**-5.9 %**), L 70.78 -> 67.13 (**-5.2 %**): the same size as the timed
  grade (-6.0 %, -5.0 %).
- **The function that moved: `CvAStar::FindPathWithCurrentConfiguration`** (the A* loop P5 works in), inclusive G
  20.90 -> 19.48 G (-1.42 G, -2.6 % of the total), L 19.58 -> 16.97 (-2.61 G, -3.7 %); self G 14.83 -> 14.45, L 14.35
  -> 13.41. Its callers follow: `CvPathFinder::GetPath` (G -0.88, L -1.36 G), `GetMultiplePaths` (-0.88, -1.34),
  `GetPlotsInReach` (-1.00, -1.01), `CvUnit::ComputePath` (-0.72, -1.35).
- `PathValid` self G 0.90 -> 0.00 G, L 1.25 -> 0.00 (PF1's deletion of the repeated territory/terrain test; a part
  may be inlining) and `ArmyStepValidMixed` / `ArmyStepValidWater` (G 0.26 + 0.51 G) are replaced by P5's
  `VP64P5ArmyStepValidMixed` at 0.41 G (PF9/PF13/PF14's cheaper step checks).
- Moves that are NOT P5's work (each arm is linked with its own profile, so the two DLLs inline differently): the
  inclusive `CvGameTrade::UpdateTradePathCache` (G 8.95 G, L 6.09 G) disappears from the on stacks because the on
  build inlines it into `HavePotentialTradePath` (the same `GetMultiplePaths` calls now sit directly under it), and
  several functions appear or vanish at 1-2.5 G inclusive for the same reason (`CvDangerPlots::UpdateDanger`,
  `CvUnit::GeneratePath`, `CvTacticalAI::ExecuteGatherMoves`, ...). Read only the A* chain above as P5's.

**Grade A `[L]`, judged by impl-5322 (2026-12-07 17:4x): PASS for G and L.** One interleaved series per game on
oldpc, 12 runs per arm under the quiet lock (alone, undisturbed), the arms differing only by `VP64_SPEED_P5`, each
with its own trained profile; stats.db identical; ledger records in the job's `out/grade-{G,L}/ledger/runs/2026-12/`
(24 run records each, job `20261207-171139-d058`). P5 on TRADE: **G -6.02 % (95 % CI -6.36 .. -5.68 %), L -5.01 %
(-5.36 .. -4.67 %)**, both significant, explained by the sampled delta (the A* loop's time). Memory after 10 turns
+0.00 % (J-mem), D24 PASS (J-D24), define off identical except the build id (S6-4), identity G/L/S and V300 identical
with verify 0 differences and the negative control caught (10.9).

## 11. P6 built (ticket 5325)

Written by impl-5325 (epic 0562 wave C, account A), 2026-12-06 from 18:3x EST. Section 10 is P5's (5322, on its own
branch until it merges). Evidence and every command: `perf/evidence/5325/` (`STATE-5325.md` lists them). Marks as in
section 0. Line numbers are the fork's physical lines at the P6 commit unless named.

### 11.1 Base, branch and files `[C]`

Fork branch `perf/speed-p6` on **`419e47026`** (`perf/speed-p5-55`, P5's pushed head; TRADE `1ae1b885f` below it,
`bc9f5dde3` below that). One package commit, `eda449d04` (local until its first clean compile; rebased onto P5's new
head before the first push when P5 adds PF4 and PF12, lead-0562 #33849). 2026-12-06 19:1x (impl-5325b): rebased
without conflicts onto impl-5322's local P5 head `d627ef1f6` (PF4, PF12; read from its clone) and the `P6.PF6g`
check added: `6d99063ce`, local; `linecheck55.py --base d627ef1f6 --define VP64_SPEED_P6` OK (3 files) and
`--base 1ae1b885f --define VP64_SPEED_P5,VP64_SPEED_P6` OK (5 files). If P5's pushed head differs, rebased again. Files: `CvAStar.cpp` +408, `CvAStar.h` +22,
`CvUnitMovement.cpp` +378, `VP64SpeedP6.h` (new, 120); every line an addition behind `VP64_SPEED_P6`. `#line` numbers
set and checked by `perf/evidence/5325/linecheck55.py --base 419e47026 --define VP64_SPEED_P6` (OK, 3 files, 14
blocks) and with `--base 1ae1b885f --define VP64_SPEED_P5,VP64_SPEED_P6` (OK, 5 files): no P6 block sits inside a P5
block, so P6's define-off text is P5's text.

### 11.2 Where the cycles are, at bc9f5dde3 (callees of the census profile) `[L, 0562's inline stacks of 2026-12-05]`

`perf/evidence/5325/callees5325.py` on `C:/c5-64bit-work/0562/inline/{G,L}-pgo/folded.txt` (% of all samples, G / L):

| Function (inclusive) | Main callees |
|---|---|
| `GetCostsForMove` 2.52 / 3.61 (all under `MovementCostNoZOC`, under `PathCost`) | self 1.18 / 1.21; `CvPlot::isValidRoute` 0.18 / 0.60 (the same answer the node caches hold); `plotDistance` 0.15 / 0.35 (PathCost computes it again); `isHuman`, `getPlayer`, `getOwner`, `isBALANCE_SANE_UNIT_MOVEMENT_COST`, `isIgnoreTerrainCostIn/From`, `CanEverEmbark`, `IsRoughTerrainEndsTurn`, the trait tests: 0.03-0.15 each |
| `PathEndTurnCost` 1.62 / 1.94 | `CvUnit::GetDanger` 1.13 / 1.37 (already once per node per search, upstream 472e1163d); self 0.18 / 0.16; `isHasPromotion`, `GetCurrHitPoints`, `defenseModifier` 0.08-0.14 |
| `PathCost` 8.63 / 9.93 | `MovementCost` 4.03 / 5.10; `PathEndTurnCost`; `plotDistance` 0.78 / 0.46; `visibilityRange` 0.69 / 0.41 and `GetExploreValue` 0.23 / 0.51 (explore searches only) |
| `PathValid` 2.85 / 2.87 | `canEnterTerritoryAndTerrain` 1.12 / 0.91 (P5's PF1 removes it); self 0.81 / 0.87; `canDisembarkOnto`, `canEmbarkOnto` 0.15-0.28; `canMoveInto` 0.13 |

So the end-turn part can remove little beyond its repeat calls (its danger is computed once per node already, and
stays), and the largest P6 lever is not a kept value but PF6's bound neighbours: P5's verify counts (section 10.6, J1)
show 52-58 % of `LinkChild`'s `PathCost` calls go to a child whose known cost is already not above the parent's (G
9.67 of 16.8 M, L 9.24 of 17.8 M). P5 builds that count's PathCost skip as PF4 (lead-0562 #33847); P6's PF6 acts one
level up and also drops the PathValid and the LinkChild call for those children.

### 11.3 What each item does, and why it is exact `[C]` unless marked

Common ground. All three act only in unit path searches (`udCost == PathCost`: only `CvTwoLayerPathFinder::Configure`
sets it, for `PT_UNIT_MOVEMENT`) and only when `CvAStar::VP64P6Active()`: the search's kept data were filled by this
search's `UnitPathInitialize` (stamped with the search's generation id, A10's 32-bit stamp, never 0 in a search) and the
unit's CanMoveInto Lua event cannot fire (`MOD_EVENTS_CAN_MOVE_INTO` and the unit class's `SendCanMoveIntoEvent`).
That event (`CvUnit::canMoveInto`, reached from `PathValid`) is the only hook raise found under the unit path callbacks:
`canEnterTerrain`, `canEnterTerritory`, `canEmbarkOnto`, `canDisembarkOnto`, `CvDangerPlots.cpp`, `CvUnitMovement.cpp`
and `CvAStar.cpp` hold no `GAMEEVENTINVOKE` or `LuaSupport` call (grep of the fork at `419e47026`); the `CvPlot.cpp`
raises are all in setters. Every value P6 keeps is read by the stock code from the unit, its owner, its team, its traits,
the game options, a plot or a node cache of the same search, and nothing in a search writes any of them: a search holds
the game-core lock from start to end (`FindPathWithCurrentConfiguration`, the entry points take it when the caller does
not hold it) and, with the guard above, raises no hook. The stock code already relies on the same stability (the node
cache is filled once per search and read for the rest of it, the end-turn danger is kept per node per search).

**PF1, GetCostsForMove part.** `PathCost` calls `VP64P6MovementCost` (`CvAStar.cpp`, before `NeedToCheckStacking`)
instead of `CvUnitMovement::MovementCost` / `MovementCostSelectiveZOC` / `MovementCostNoZOC`: the same zone of control
test first (`CvUnitMovement::IsSlowedByZOC`, the selective form when `MOVEFLAG_SELECTIVE_ZOC`), then
`VP64P6CostsForMove` (`CvUnitMovement.cpp`, after `GetCostsForMove`) and `MovementCostNoZOC`'s domain-change clamp.
`VP64P6CostsForMove` is `GetCostsForMove` line for line with three substitutions:
- the unit, owner, team, trait and game-option inputs come from `VP64P6::MoveKeep`, filled in `UnitPathInitialize`
  (owner, team, domain, the owner's `isHuman(ISHUMAN_AI_UNITS)`, five trait tests, 15 unit tests and counts,
  `baseMoves(false)`, `getExtraMoveDiscount`, three mod options, four game defines, the four fixed-type
  `isIgnoreTerrainCost{In,From}(HILL/MOUNTAIN)`); the per-type `isIgnore{Terrain,Feature}Cost{In,From}` answers for the
  plot's own terrain or feature are asked on first use in the search and kept (types 0-63; others asked every time);
- `isValidRoute(pUnit)` of the two plots is the node cache's `bIsValidRoute` when that cache carries this search's
  generation id (`UpdateNodeCacheData` fills it with `pPlot->isValidRoute(pUnit)` for this search's unit), else the call;
- the wormhole test's `plotDistance(from, to)` is computed once in `VP64P6MovementCost` and `PathCost`'s step weight
  reads the same number (the `(x, y)` and `CvPlot&` overloads are the same function, `CvGameCoreUtils.cpp`:578).
`GetCostsForMove` itself is unchanged and is still what every other caller uses (unit moves, the UI, other searches).

**PF1, end-turn part.** `PathCost` and `CvTwoLayerPathFinder::AddStopNodeIfRequired` call `VP64P6EndTurnCost` instead of
`PathEndTurnCost`. Its terms split in two:
- turn-independent: attack-readiness on a non-native plot, feature damage and extra path cost (when
  `PATH_DAMAGE_WEIGHT` is not 0), the unwelcome-evangelist territory term, and for AI control the foreign-territory,
  defence, explorer-in-minor-territory, land-unit-on-water, no-route and (with danger on) invisible-plot terms. They read
  the plot, the unit's search-constant facts and two node-cache bits (`bIsNonNativeDomain`, `bIsValidRoute`). Kept per
  plot per search in `VP64P6::PlotMemo` (a finder-owned vector, columns x rows, stamped with the generation id and keyed
  by the two bits, so a memo is used only for the same search and the same bits), together with
  `isNativeDomain(plot)` for the danger block;
- the danger block (depends on `iTurnsInFuture`, which is the node's `m_iTurns` at the call and differs between calls):
  computed at every call exactly as stock, from the node's cached danger (filled on first use with `GetDanger`, as stock),
  with the unit's combat class, hit points and the flags read once per search (`VP64P6::EndKeep`). The function's `-1`
  returns are in this block only.
The per-plot key is exact because `PathEndTurnCost` is only called for main-layer nodes (from `PathCost`'s `node`, a
neighbour or extra child, and from `AddStopNodeIfRequired`'s `current` after its `m_iMoves == 0` early return, which
every stop node has); a stop node's cache is a copy of its main node's (`AddStopNodeIfRequired`).

**PF6, bound or dead neighbours** (`CvAStar::CreateChildren`, the six direct neighbours; the extra children stay stock).
Stock runs, per neighbour: `PathValid`; if valid, `LinkChild` (which calls `PathCost`), then, while this node has no stop
node yet, `AddStopNodeIfRequired(node, check)`; a valid link counts processed nodes and destination hits.
- *Dead*: the neighbour's cache says revealed and not enterable for the intermediate step (`!bCanEnterTerrainIntermediate
  || !bCanEnterTerritoryIntermediate`). Every path through `PathValid` then returns FALSE, whatever the parent: the
  unrevealed test does not apply, the visible branch's quick check fails before `canMoveInto`, the invisible branch
  falls through to the revealed block, which fails. Nothing on the way has a side effect, and a FALSE `PathValid` runs
  nothing else. So `PathValid` is not called.
- *Bound*: the neighbour's known cost is above 0 and not above this node's. `LinkChild` returns `NS_VALID` only after
  its obsolete test `iStep + node.known < check.known`, which would need `iStep < 0`, and a negative step returns
  `NS_FORBIDDEN` first; every non-valid return precedes all of `LinkChild`'s writes. So the link can never be valid,
  for any step cost (no bound on `PathCost` is needed). What the skipped `PathCost` would have done besides its answer:
  `SetTempResult` (read only by `NodeAddedToPath` right after a valid link) and the neighbour's end-turn danger fill
  (a value the next call computes the same way). No lazy danger rebuild can happen inside a search `[C, fork at
  419e47026]`: `CvTwoLayerPathFinder::Configure` (`CvAStar.cpp`, "force an update before starting the actual
  pathfinding") calls `GetPlotDanger` for the unit's owner, which runs `CvPlayer::UpdateDangerPlotsIfDirty`
  (`CvPlayer.cpp`:9811-9815; it rebuilds only on the game-core thread) and leaves that owner's map clean; the only
  writers of the dirty flag are `CvPlayer::SetDangerPlotsDirty` (9818-9821), called only from `CvPlayerManager::Refresh`
  (`CvPlayerManager.cpp`:16-37; callers `CvGame::DoGameStarted` `CvGame.cpp`:1097 and the war/peace changes
  `CvTeam.cpp`:1239, 2187) and `CvTeam::DoNowAtWarOrPeace` (`CvTeam.cpp`:2156), and `CvDangerPlots`' load
  (`CvDangerPlots.cpp`:600): none is reachable from a path search, whose callbacks only read. So the skipped
  `GetDanger` could not have rebuilt anything. The verify build checks it (lead-0562 #33886; impl-5325b, 2026-12-06
  19:2x): at every bound neighbour, before the stock `LinkChild` runs, P5's PF4 guard `VP64P5PF4Skip` (P5's
  `CvAStar.cpp`, d627ef1f6) is asked; where it lets the child go (no lazy danger fill possible) the row `P6.PF6gk`
  counts it, and where it refuses (an AI unit's search with danger, the child's danger unknown: exactly where the skipped
  `PathCost` could call `GetDanger`) the row `P6.PF6g` checks that no rebuild is possible at that moment: the owner's
  danger plots are not dirty, or the thread is not the game-core thread (`CvPlayer::UpdateDangerPlotsIfDirty`'s own
  condition). `CvPlayer::m_pDangerPlots` is private and `CvPlayer.h` is outside the package's files, so the verify
  build reads it through an explicit template instantiation (which may name a private member), read only and in the
  verify build only (`VP64P6Verify::DangerRebuildPossible`, top of `CvAStar.cpp`). So `LinkChild` is not called.
- *The stop-node condition* (the census's "subtle" part): `AddStopNodeIfRequired` is called after `LinkChild` whenever
  `PathValid` is true, and for a bound neighbour it reads that neighbour's `m_iMoves` and cache, which the non-valid
  `LinkChild` left as they were. So for a bound neighbour `PathValid` is still needed exactly when a stop node can come
  of this call: this node has none yet and `AddStopNodeIfRequired`'s own tests on this node pass (`m_iMoves != 0`, no
  `MOVEFLAG_NO_STOPNODES`, a valid destination, `CanEndTurnAtNode(node)`), evaluated when the stock would evaluate them
  (nothing between changes this node). Then P6 runs `PathValid` and, if true, `AddStopNodeIfRequired`; otherwise it
  skips both.
- Not while `g_bPathFinderLogging` is on (the skipped calls would be missing from the debug log `LogNodeAction` writes).

### 11.4 Statics and globals added, with the two-thread answer `[C]`

- **None in the product build** (`VP64_SPEED_P6` alone). The state is one member per finder object, `mutable
  VP64P6::FinderData CvAStar::m_kVP64P6` (the kept unit inputs, a stamp, a flag and one vector of per-plot memos), and
  locals.
- **Live across a hook raise?** No: the data are read only inside the search that filled them (the generation stamp is
  checked at every use), and with the package's guard a unit search raises no hook and keeps the game-core lock.
- **Reachable from a ui-thread DLL call?** The unit path finder of the ui thread is its own `CvTwoLayerPathFinder`
  object (`CvGlobals::GetPathFinder` picks it by thread; census-a 1.5), with its own `m_kVP64P6`; the core thread's
  object is never used by a ui-thread call.
- **Verify and spoil builds** add only `VP64SpeedVerify.h`'s logger statics (its own SRW lock), as every package, and
  `VP64P6Verify` at the top of `CvAStar.cpp` (lead-0562 #34009, accepted for `_VERIFY` only): no data, only an
  explicit template instantiation whose friend function returns the member pointer `&CvPlayer::m_pDangerPlots` and a
  `static` function `DangerRebuildPossible` that reads, never writes, the owner's danger-plots dirty flag. Live across a
  hook raise: no (it keeps nothing). Reachable from a ui-thread call: only inside the core thread's unit search (the
  ui thread's finder runs the same code, where `IsGameCoreThread()` is false and the answer is "no rebuild").
  `perf/evidence/5325/ifstack5325.py` shows every line naming it sits under `#if defined(VP64_SPEED_P6_VERIFY)` (5 lines,
  PASS, 2026-12-06 20:2x `[C]`); the define-off check and the `on` arm do not contain it.

### 11.5 Defines, counters, negative controls

`VP64_SPEED_P6` (the three items); `_VERIFY`: the stock answer is computed beside every fast one and played; rows in
`VP64SpeedTotals.csv`: `P6.GCM` (GetCostsForMove, fast vs stock, keys from and to plot), `P6.ETC` (PathEndTurnCost,
keys plot, unit, turns), `P6.PF6d` (dead neighbours: fast FALSE vs stock `PathValid`), `P6.PF6b` (bound neighbours whose
`PathValid` was true: fast not-linked vs stock `LinkChild` valid), `P6.PF6n` (bound neighbours with no stop possible:
fast no-stop vs a stop node added), `P6.PF6s` (count only: bound neighbours whose `PathValid` ran for a possible stop),
`P6.PF6g` (bound neighbours that P5's PF4 guard would not skip: expected 1 = no danger rebuild possible, 11.3) and
`P6.PF6gk` (count only: bound neighbours the guard itself lets go). The verify arm is built over P5 (an `#error`
says so otherwise).
Each row's count is the item's coverage. `_SPOIL=n`: the n-th fast answer of GCM and ETC is off by one, and a decision
of PF6 is checked against a valid link or an added stop (so a verify run must report a difference per item);
`_SPOIL_EVERY=n`: every n-th fast answer wrong without verify (GCM, ETC off by one; PF6 skips a live neighbour), the
identity job's negative control (`_SPOIL_EVERY=1`, 5323's lesson). `perf/evidence/5325/fastbuilds_5325.sh` builds the
arms `p5` (markers + TRADE + P5: the base), `on`, `verify`, `spoil` (`_SPOIL=1000`), `spoilevery`.

### 11.6 Builds, identity and timing (filled as they run)

Phase 1 (offline, 2026-12-06 18:0x-18:3x EST): the code above, `linecheck55.py` OK.

Fast builds `[C]`, 2026-12-06 18:37-18:51 EST in GAP 5325 on desk 0136 (MC #33883; `gaprun5325.py`, which waited
for desk_slots and W268's place first), of `eda449d04` on `419e47026`, each with the seven markers, TRADE and P5 on:
all five rc 0 (142-177 s each; the folder is 4.4 GB on C: with five trees). `warncmp.py`: `on`, `verify`, `spoil`,
`spoilevery` have exactly the `p5` arm's 86 warning sites, so P6 adds no warning. DLL SHA-256 heads: p5 BBC87CD3, on
5C8B00C1, verify 077ADB68, spoil E137C39A, spoilevery 4D779042 (full in `C:/c5-64bit-work/5325/b-*/kitbuild.json`).
These builds are of P6 on 419e47026; after the rebase onto P5's new head they are built again. Identity, verify, the 0-300 verify game, memory, D24 and the define-off
check follow P5's new head (PF4, PF12) and the rebase; the define-off control is P5's head with TRADE and P5 on and the
seven markers on, by the same tools (lead-0562 #33811).

Rebase `[C]` (impl-5325b, 19:1x): `perf/speed-p6` = `d627ef1f6` (P5's head with PF4 and PF12, pushed by impl-5322 at
19:2x, #34031) + `6d99063ce`; clean, linecheck OK. The old b-* trees of `eda449d04` were removed (20:18).

The identity job (prepared 2026-12-06 20:1x, impl-5325c): `perf/evidence/5325/job5325.py`, `inputs5325.py`,
`submit5325.py`, written from impl-5322's by `make_5325.py` (offline test `test_job5325.py` PASS). Arms p5 (base),
on, verify, spoil (`_SPOIL=1000`), spoilevery (`_SPOIL_EVERY=1`); games G VP55-HUGE_0350-B 350-355, L
HI-0771-LC21B55-T200 200-212 (to 212 so the memory sampler's 10th turn lies inside the window, 5322's lesson; memory
after 10 turns per arm, report only), S the Standard fixed-seed game 0-50, V300 the same game 0-300 with p5 and verify
(the Architect's change 10). Pass rules: on, verify and spoil IDENTICAL to p5 by statscmp, spoilevery DIFFERENT;
verify: checks > 0 in P6.GCM, ETC, PF6b, PF6d, PF6n and 0 differences in every P6 row (PF6g included); spoil: each of
GCM, ETC, PF6b, PF6d caught in its own row (PF6n and PF6g spoil only on rarer events, so they are not required); and
job-wide every P6 checked row has checks > 0 in some verify run. Staged inputs (pin bin, saves, game folder, x86 DLL)
are a copy of 5322's in `C:/c5-64bit-work/5325/in`, hashes as recorded.

Fast builds of the pushed head `[C]`, 2026-12-06: GAP 5325 21:37-21:48 found a compile error in the verify-only
check P6.PF6g (it named `UnitPathCacheData`, defined later in `CvAStar.cpp`; verify and spoil rc 1, on, spoilevery, p5
rc 0). Fixed by asking `m_sData.ePlayer` (the unit's owner: `SPathFinderUserData`'s unit constructor sets it) with a
player-range guard, verify-only lines; the package commit became `8c7dbbf06` (linecheck OK, ifstack PASS). GAP 5325
22:06-22:19: all five arms of `8c7dbbf06` rc 0 (140-200 s each), `warncmp.py`: every arm has p5's 86 warning sites (P6
adds none). DLL SHA-256 heads: p5 B5F0162F, on B77618C7, verify F2C21AAC, spoil DBEACE48, spoilevery F5591738.
`perf/speed-p6` pushed at 22:2x (`8c7dbbf06` on `d627ef1f6`, ls-remote equal).

**Identity J1 `[L]`, 2026-12-06 22:22-22:3x, oldpc** (job `20261206-222233-f8a1`, grant MC-B #34298; fast builds of
`8c7dbbf06`, all with the 7 markers, TRADE and P5): **job5325 PASS** (`perf/evidence/5325/j1-judge.txt`).
G VP55-HUGE_0350-B 350-355 (15 tables, 56752 rows), L HI-0771-LC21B55-T200 200-212 (16 tables, 78158 rows), S the
fixed-seed Standard game 0-50 (16 tables, 20249 rows): on, verify and spoil IDENTICAL to p5, spoilevery (`_SPOIL_EVERY=1`)
DIFFERENT in all three. Verify: 0 differences in every P6 row; checks G / L / S: GCM 12.19 M / 11.35 M / 1.62 M,
ETC 3.51 M / 5.44 M / 1.01 M, PF6b 10.71 M / 10.78 M / 1.72 M, PF6d 1.21 M / 2.33 M / 0.31 M, PF6n 6.59 M / 7.58 M /
1.52 M, PF6g 5.15 M / 2.96 M / 0.26 M (the danger argument of PF6's bound skip held at every one); count rows PF6s
4.12 M / 3.20 M / 0.20 M, PF6gk 5.56 M / 7.82 M / 1.46 M. Spoil: every P6 checked row caught its own spoil (spoils 1,
differences >= 1) and the game stayed IDENTICAL. Memory after 10 turns (L, one run an arm, report only): p5 241.6 MB,
on 240.3 MB (on - p5 -1.3 MB, -0.54 %), verify 239.8, spoil 241.1, spoilevery 230.1.

**The 0-300 verify game J2 `[L]`** (the Architect's change 10), 2026-12-06 22:31-22:5x, oldpc, job
`20261206-223147-72ee`: **PASS** (`perf/evidence/5325/j2-judge.txt`). The fixed-seed Standard game 0-300, verify vs p5
IDENTICAL (16 tables, 1012228 rows), 0 differences in every P6 row: GCM 151.5 M checks, ETC 53.5 M, PF6b 136.7 M, PF6d
16.8 M, PF6n 90.8 M, PF6g 52.9 M; counts PF6s 45.9 M, PF6gk 83.9 M.

The define-off check (prepared 20:2x): `defineoff_5325.sh` runs 5320's `defineoff_control.py` with two options added
for P6, `--control-commit d627ef1f6` (the control is P5's head, not the pin) and `--define` (TRADE set and
`VP64_SPEED_P5` in CL for both builds, beside `--markers`); LTO START/END by `lto_hook_5325.sh`. Dry run OK.
Queued 2026-12-06 22:50 (impl-5325d) first in MC-B's LTO lane after 'RULE A END 5277' and MC-B's RESUME (PLAN
#34359), behind the 46 GB C: guard (C: was 38-42 GB free at 22:5x-23:0x; MC #34432 keeps the guard, the script waits
for disk in its lane place).

**Define-off check `[C]`, 2026-12-07 00:39-00:49 EST** (LTO START #34556 / END #34589 on 0136, after RULE A END 5277
and MC-B's RESUME #34535): **IDENTICAL-EXCEPT-BUILD-ID** (`perf/evidence/5325/defineoff.txt`, `.json`). Route:
the control route, `defineoff_control.py` with `--control-commit d627ef1f6`, both release (LTO) links by main's
`perf/speedkit/build_as_pin.py` (tools 957531e59) with the same stubs, `--describe pin` and the same CL (the seven
markers ON, the TRADE set, `VP64_SPEED_P5`); branch `perf/speed-p6` 8c7dbbf06 with `VP64_SPEED_P6` undefined gives
C4C1DB72, the control d627ef1f6 gives 96F60071, both 16,701,440 B; they differ only in the PE and debug time stamps and
the PDB GUID (links 301 s and 309 s). So with the define off, P6 adds no byte of code or data. The `#if` blocks of the
verify-only danger read are also absent from the on arm (`ifstack5325.py` PASS, above).

The timing phase (prepared 2026-12-06 22:5x-23:0x, impl-5325d): `perf/evidence/5325/pgo5325.py` and `tjob5325.py`,
impl-5322's `pgo5322.py` / `tjob5322.py` (w-5322 108771f94, themselves 5323's and 5320's) with this ticket's paths and
arms; the job drivers they load (perf/tbjobs, perf/speedkit, perf/sampler, perf/evidence/0964, tools/testbed, tools/d10,
server/run_server.py, server/specs) are byte-equal between w-5322 and this branch (git diff empty, 23:0x). Arms: **pin**
(this ticket's base) = P5 on, `d627ef1f6` + markers + TRADE set + `VP64_SPEED_P5`, release-pgo with its own profile:
planned as **adopted** (corrected 2026-12-07 03:2x: the instrumented DLL was adopted, the release-pgo DLL was BUILT
here with 5322's profile, see T3 below) from impl-5322's own PGO 'on' arm (lead-0562 #34411: same `build_as_pin.py` of 0a1cffe5f, SHA-256 49da7bf9,
and the same stubs tree, e3e35ce1, both checked equal 22:5x; the toolchain lines of both build records, the DLL, PDB and
profile SHA-256 checked at adoption by `pgo5325.py adopt` and `check`; any difference and the base is built here);
**on** = `8c7dbbf06` (describe `0.1b5h3-44-g8c7dbbf06f+speed`) + markers + TRADE set + P5 + `VP64_SPEED_P6`, built
here (`build on instr|rel`), trained by the same G/L/S job definition. START-REQUEST 0562 #34436 (T1 on instr link,
T2 training, T3 on rel link, T4 oldpc quiet pair then grade A with 4 sampled runs, T5 D24 + memory).

- **T1** `[C]`, workstation, 2026-12-07 01:05-01:11 EST (LTO START #34644 / END #34649 on 0136, last item of MC-B's
  LTO turn 1): `pgo5325.py build on instr` rc 0 in 313 s, on arm PGO-instrumented DLL `3CCDDD1D...`. Base arm
  instrumented DLL adopted from impl-5322's S6-1 `instr-on` (`EC179D4C...`): its record (rc 0, commit d627ef1f6, the
  defines, pgo-instr), `build_as_pin.py` 49da7bf9 and the stubs tree e3e35ce1 equal to this ticket's, and the
  toolchain lines of both build records equal (clang-cl / lld-link 19.1.7, MSVC 14.43.34808, SDK 10.0.26100.0, dll.lock
  bc9f5dde3): `pgo5325.py check instr` OK.
- **T2** `[L]`, oldpc job `20261207-011153-c7c3`, 2026-12-07 01:12-01:14 EST (grant MC-B #34441, functional,
  after impl-5322's S6-2): `tjob5325 train: PASS`, one raw each, G 11,601,256 B, L 11,597,736 B, S 11,568,392 B;
  merged on the workstation: `vp64-5325-on.profdata` 11,258,488 B, SHA-256 `8262580b...`, 47,485 functions (impl-5322's
  P5 on profile: 11,254,792 B, 47,476 functions).
- **T3** `[C]`, workstation, 2026-12-07 02:46-02:51 EST (LTO START/END 5325 T3 #34676/#34677, in the short LTO turn
  MC-B placed after RULE A END 5220, #34654/#34659): `pgo5325.py build on rel` (release-pgo with
  `vp64-5325-on.profdata`) rc 0 in 296 s, on arm DLL `373D628C...`, PDB `99A2DBBF...`.
- **The base arm was BUILT here by impl-5325e, not adopted** `[C]` (correction to the plan above, 2026-12-07 03:2x): impl-5322's S6-3
  release-pgo pair had not run (it never posted WAITING in that LTO turn), so by the MC's YES #34680 (lead-0562's
  fallback in #34411) `pgo5325.py build pin rel` ran 03:15-03:20 EST: P5 `d627ef1f6` (describe
  `0.1b5h3-43-gd627ef1f6d+speed`) + the seven markers + the TRADE set + `VP64_SPEED_P5`, release-pgo with impl-5322's
  own S6-2 profile of that arm (`vp64-5322-on.profdata`, SHA-256 `c8197938...`, copied and hash-checked by
  `pinprof_5325e.sh`; trained by tjob5322's same G/L/S definition on the instrumented DLL `EC179D4C...` that T1's check
  adopted), the same `build_as_pin.py` 49da7bf9 and stubs e3e35ce1: rc 0 in 298 s, DLL `E7D32A16...`, PDB
  `BA515D1B...`. `pgo5325.py check rel` OK: toolchain lines of both arms equal (clang-cl / lld-link 19.1.7, MSVC
  14.43.34808, SDK 10.0.26100.0, dll.lock bc9f5dde3); each arm its own profile.
- **T4 pair, the oldpc D178 development pair** `[L, oldpc, job 20261207-032117-e58c, 2026-12-07 03:23-03:27 EST]`
  (quiet, alone, foreign cores 0.07; grant MC-B #34441; 3 interleaved runs per arm; `perf/evidence/5325/pair-results/`):
  `tjob5325 pair: PASS`; on IDENTICAL to the base by statscmp on G 351-356 and L 201-211 (16 tables, 71,437 rows).
  on - base: **G -0.177 s/turn (-5.51 %, 95 % CI [-0.272, -0.083])**, base 3.217 s, on 3.040 s; **L -0.071 s (-3.64 %,
  CI [-0.076, -0.066])**, base 1.954 s, on 1.883 s; both significant at n = 3.
- **T4 grade A series** `[L, oldpc, job 20261207-032758-40d8, 2026-12-07 03:29-03:48 EST]` (quiet, alone; grant
  #34441; 12 interleaved runs per arm per window, then one sampled run per arm and window; `grade-results/`):
  `tjob5325 grade: PASS`; on IDENTICAL to the base on G (15 tables, 68,036 rows) and L (16 tables, 71,437 rows). The
  job's foreign-CPU mean was 0.096 cores (limit 0.10; MsMpEng 53 s, svchost 15 s), and three G runs (base r6, r7, on r7)
  overlap windows over the testbed's per-window bound (0.15 cores above the 0.197 baseline); L has none. So G is shown
  both ways (`window5325.py`, `window.txt`), as 5320, 5323 and 5324 did:

  | Window | Runs | base s/turn | on s/turn | on - base | 95 % CI |
  |---|---|---|---|---|---|
  | G 351-355, all runs | 12 / 12 | 3.248 (cv 1.17 %) | 3.063 (cv 0.47 %) | -0.186 s, **-5.71 %** | [-0.211, -0.160] s |
  | G, over-bound runs left out | 9 / 10 | 3.231 (cv 0.16 %) | 3.062 (cv 0.49 %) | -0.169 s, **-5.22 %** | [-0.180, -0.158] s |
  | L 201-210, all runs (none over bound) | 12 / 12 | 1.955 (cv 0.31 %) | 1.887 (cv 0.49 %) | -0.069 s, **-3.52 %** | [-0.076, -0.062] s |

  The grade A claim stands on the rows with every run under the bound: **G -5.22 %, L -3.52 % of an AI turn, both
  significant**; the all-runs G row is 0.5 points larger. Against the plan's removable share for P6 (about 1.6-2.4 % of
  G and 2.4-3.4 % of L, 3.4) G moved more than planned and L at the top of its range `[I]`.
  **Profile delta, why the numbers moved** (one sampled run per arm and window, `tools/x64-dll/pgo/profile_delta.py`,
  `delta-G.txt`, `delta-L.txt`): the function that moved is **`CvAStar::FindPathWithCurrentConfiguration`**, inclusive
  18.81 -> 16.41 G cycles in G (-2.40 G, -4.79 % of the base's total) and 17.48 -> 14.45 in L (-3.03 G, -4.52 %), with
  its caller `CvPathFinder::GetPlotsInReach` 8.44 -> 6.71 (G) and 8.93 -> 7.42 (L) inclusive: the reachable-plot and
  path searches where PF6's skipped bound and dead neighbours and PF1's kept move costs act. The sampled totals fell
  3.3 % (G) and 3.6 % (L). The self rows of the path finder are not comparable one by one: in the base arm's PGO build
  `PathCost`, `PathValid` and `TradePathLandCost` are inlined into `FindPathWithCurrentConfiguration` (self 14.15 G
  cycles), in the on arm they are separate functions (self 7.43 + 2.20 + 0.41 + 1.62), each arm laid out by its own
  profile; so the claim rests on the inclusive rows `[L]`. Why G exceeds the plan's share is not split `[I]`: the plan's
  share came from a non-PGO census, and the PGO arms inline and lay out the path finder differently (above), so part of
  the gain may be the on arm's better code layout around the smaller per-step work; no per-item split was measured.
  Memory (12 runs): G private after turn 354 on 272.6 / base 272.1 MB, L after turn 209 on 243.2 / base 242.3 MB: no
  change beyond the run-to-run spread (ranges 267-275 and 237-247 MB).
- **T5, D24 and the memory after 10 turns** `[L, laptop, job 20261207-032303-1d80, 2026-12-07 03:25-03:46 EST]`
  (grant #34441; functional, not timed; `tjob5325.py --mode d24mem --jobs 1`; `d24-results/`): `tjob5325 d24mem:
  PASS`. **D24 PASS**: run_d10 on the on release-pgo DLL (373D628C) against the 32-bit pin i0-vp55 536ab00f1
  (24BD72DF), games tiny and standard (the subset form 5320, 5323 and 5324 used; huge not run), parts writer /
  behaviour / cross-load pass / pass / pass in both, 1044 s. **memAfter10MB** (L 201->212, 3 runs per arm, the 10th
  timed turn): base 242.1 MB (sd 2.2), on 242.0 MB (sd 1.9), on - base -0.07 MB (-0.03 %, Welch 95 % CI [-2.24, +2.19]
  %): within the +3 % bound; that series is IDENTICAL on/base (16 tables, 78,158 rows).

### 11.7 Not verified

Rewritten 2026-12-07 03:5x EST by impl-5325e (phase 1's list began "Everything after the code: no build had run";
settled since: every build, identity, verify, define-off, timing and D24 step ran, 11.6).

- The dirty-danger argument for PF6's skipped `PathCost` (no lazy rebuild inside a search) is read, not proven by a full
  caller list of `SetDangerPlotsDirty`; the verify rows `P6.PF6g` held at every check (J1 and the 0-300 J2, 11.6), so it
  is tested on those games, not proven in general.
- The CanMoveInto guard: whether VP's database turns the event on for any unit class was not read; if it does, P6 is
  off for those units only (the original code runs).
- What each item (PF1's GetCostsForMove part, PF1's end-turn part, PF6) contributes alone: the timing is of the whole
  package (one define); the profile delta names the function that moved, not a per-item split. Why G's gain (5.2 %)
  exceeds the plan's share (1.6-2.4 %) is inferred, not measured (11.6, T4) `[I]`.
- The base arm's release-pgo DLL was built here with impl-5322's profile, not adopted from impl-5322's S6-3 (which had
  not run); if impl-5322 later builds its own, the two DLLs should differ only in build stamps (same commit, defines,
  profile, tools), but no one compared them.
- D24 ran on tiny and standard only (`--allow-subset`); huge was not run. The 43-civ variant and the windowed client:
  not run for P6 (5330's umbrella work).
- Fork commit identity (lead-0562, 11th, 2026-12-07 13:4x EST, review of the merge request): the package commit
  `8c7dbbf06` and the commits below it on `perf/speed-p6` above the pin (P5 `d627ef1f6`, `419e47026`, TRADE `1ae1b885f`)
  carry the owner's private identity as author and committer (made before D329). They are published and stay as pushed
  (COMMON 33: no rewrite). The pin batch that takes P6 makes the package commit fresh with the handle identity, as 5277
  did for TRADE (`acf43168a`) and P4 (`b2690b0e1`), and the fork commit named in that batch's lock is the fresh one.

## 12. P11 built (ticket 5327; grade A PASS 2026-12-07, 12.4; PO3/DI2 event profile 12.5: DI2 0 %, PO3 0.37 % G event turn, exactness read with the lead)

Fork branch `perf/speed-p11` from bc9f5dde3 (head 1cef52d32). Evidence: `perf/evidence/0562/5327/` (`exactness-di1.md`,
`statics.txt`, `gate_5327.py`, `gap_5327.sh`, `fastbuilds_5327.sh`).

### 12.1 DI1: what is exact and what is not `[C]`

- **Not exact, not built:** one `updateYield` per city after all of `DoSetBonus`'s rate changes. A non-plot pass is not
  idempotent: `m_iHappinessDelta` is written at its end from the cached gold and production (`CvCity.cpp`:2772, :20053,
  :21215, :21265) and read by the cached production of a city training a combat unit or settler (:22943 -> :12734 ->
  :12906/:12910); the cached yield y reads the special religion yield y (:25514) before the same pass refreshes it
  (:2765-2766), and those read the cached gold and science (:22505, :22517). One pass ends in another state than 17.
- **Built (exact):** per city, the plot pass once per call (the first pass is the original `updateYield`; later plot
  passes find every input equal: the full list of the city's reads in `calculateYieldFast`'s parts, `CvPlot.cpp`:10321-11345,
  holds nothing the loop writes), and a later non-plot pass left out only at a fixed point (its previous non-plot pass
  changed none of the cached yields, special religion yields and happiness delta, and the city's own bonus values for
  the yield are 0). The loop writes no player-, team- or game-level member, so those reads are constant across a call.
  Full argument: `perf/evidence/0562/5327/exactness-di1.md`. `NUM_YIELD_TYPES` = 17: 16 of 17 plot passes per city go,
  and all but a few non-plot passes; census-b's estimate ~1.0 % of a G turn, ~0.45 % of L `[I]`, unmeasured.

### 12.2 Defines and counters

`VP64_SPEED_P11` (the fast passes); `_VERIFY` (every original pass played; each left-out plot pass checked field by field,
every owned workable plot's 17 yields with its index and the terrain base array, row `P11.plot`; each left-out non-plot
pass, the cached and special religion yields, the happiness delta and the great-work cache, row `P11.nonplot`;
`P11.refusal` counts non-plot passes run after the first, `P11.first` the first passes); `_SPOIL=<n>` (the n-th left-out
pass of each kind compared against a kept value off by one: must show as a difference in its own row); `_SPOIL_EVERY=<n>`
(no verify: every n-th left-out non-plot pass adds 100 to the city's food store and 100 to its owner's treasury; fork
d957b4bdc, 2026-12-06 21:5x, lead-0562 #34115: stored values that no later yield pass recomputes, so the spoil reaches
the game by construction; it replaced "five cached yields 100 higher" of 1cef52d32, which a later non-plot pass could
overwrite before the turn used them). The verify build reads
`CvCity::m_GwYieldCache` (protected) through an explicit template instantiation in `VP64SpeedP11.h`, read only and
compiled only with `_VERIFY` (lead-0562's route, #34009); `CvCity.h` stays the base file. Statics: none in the product
form (`statics.txt`).

### 12.3 Not done yet

Fast builds (base, on, verify, spoil, spoilevery) wait for their plain GAP (after route S stage B, W266's 5130, 5322 and
5321; RULE A 5277 from about 23:30); the define-off check (LTO, START-REQUEST); the phase 2 job (job5320 pattern: G, L,
S, V300) and its START-REQUEST; PO3 and DI2 measured on event saves made from copies of G and L before anything is built
for them. Nothing has been compiled yet.

2026-12-06 20:4x (impl-5327, third run): the phase 2 job is written, `perf/evidence/0562/5327/job5327.py` (5320's form;
games G 350-355, L 200-210, S 0-50, V300; arms base, on, verify, spoil, spoilevery; rules in its docstring: on = base
IDENTICAL, verify IDENTICAL with 0 differences in `P11.plot` and `P11.nonplot` and checks and counters > 0 in G and L,
spoil caught in each of the two rows, spoilevery DIFFERENT; in S a control with no 50th left-out pass is reported "not
reached"), with `test_job5327.py` (10 cases, exit 0), `inputs5327.py`, `submit5327.py`, `stage_5327.sh` (shared inputs
staged and checked by hash on C:, 2026-12-06 20:41). PO3 and DI2's event-save plan (scan with the read-only probe
`p11-events.lua`, event saves from copies named `P11-EVT-*`, sampled profile of the event turn on oldpc, floor 0.3 % of
that turn): `perf/evidence/0562/5327/events-plan.md`. Not run.

2026-12-06 21:5x (impl-5327, fourth run): spoilevery changed to stored values (12.2; fork `perf/speed-p11` @d957b4bdc,
`linecheck55.py --define VP64_SPEED_P11 --rev perf/speed-p11`: OK, 2 files). The job got a cross-game rule: S's "not
reached" passes only when G and L both ran and passed, so spoil and spoilevery are each caught in both
(`cross_game_rule`, `test_job5327.py` 14 cases, exit 0; dry run exit 0). Fast builds base, on, verify, spoil (=50),
spoilevery (=1) of d957b4bdc, each with the pin's 7 markers: all rc 0 in GAP 5327 (22:20-22:30), warning sites equal to
base's in every arm (86 lines); DLL hashes in `perf/evidence/0562/5327/builds.txt`; fork branch pushed. Not run: the
phase 2 job (START-REQUEST on 0562), the define-off LTO check.

2026-12-06/07 (impl-5327, laptop, grant tb-5327-p11, #34345) `[L]`: **identity and verify PASS** (job
20261206-234214-1327, 23:43-00:09 EST, exit 0, `job5327: PASS`; MC-B #34521). Per game, against base by statscmp:
G 350-355 (15 tables, 56,752 rows), L 200-210 (16 tables, 64,693 rows), S 0-50 (16 tables, 20,249 rows): on IDENTICAL,
verify IDENTICAL with 0 differences, spoil IDENTICAL and caught in BOTH rows (1 spoil, 1 difference in P11.plot and in
P11.nonplot), spoilevery DIFFERENT (G 58,403 rows, 4,897 spoils; L 65,911, 1,375; S 23,900, 416). V300 verify IDENTICAL
(1,012,228 rows), 0 differences. Verify counters (checks / stores): G P11.plot 4,768 / 2,384, P11.nonplot 8,888 /
2,222, P11.refusal 162, P11.first 149; L 3,200 / 1,600, 5,952 / 1,488, 112, 100; S 608 / 304, 1,112 / 278, 26, 19; V300
101,984 / 50,992, 189,192 / 47,298, 3,694, 3,187. So about 93 % of the non-plot passes after a city's first are left
out at a fixed point (G 2,222 left out, 162 run: 93.2 %), and no control was "not reached" in S. The smoke before it (job
20261206-233648-d8cf, every game to start + 2) exited 1: every series exited 0 and G passed every rule, but L, S and V300
wrote no `VP64SpeedTotals.csv` in two turns (the file is first written when a counted call falls in a later turn than
an earlier one, `VP64SpeedVerify.h` `Log::Turn`) and the judge failed those lines. The full job was started on the
smoke's series exits, against the rule that an exit other than 0 waits for MC-B's word (#34512, answered #34526).
Fixed in source: such a line in a window of 2 turns or fewer is SKIP, a job with no judged line is not a PASS, and
`jr_5327.py` submits the full job only after a smoke exit 0 (`test_job5327.py` 19 cases, exit 0). Not done: grade A
timing, D24 and memory (D24 on the laptop after impl-5325d's T5 D24, MC-B #34521), the define-off LTO check, PO3/DI2's
event-save measurement.

2026-12-07 (impl-5327, fifth run) **D24 and memory after 10 turns, laptop** (MC-B #34604 put it first on the laptop;
grant tb-5327-p11, #34345, extended to 06:00 by #34521). Driver `perf/evidence/0562/5327/tjob5327.py --mode d24mem
--jobs 1`: 5320's `tjob5320.py` d24/mem modes (speedup-trade.md 5.8) with the arms renamed, run_d10 unchanged in a child
with the job's Release-5.5 descriptor copy. Arms are the fast builds of fork d957b4bdc (not release-pgo builds, as 5320's
were): base `8606C0EA` (the pin's 7 markers) and on `8DF32516` (+ `VP64_SPEED_P11`), in 0960's server layout (server
`ee255619`); x86 = the 32-bit pin i0-vp55 536ab00f1 (`24BD72DF`, copied by hash into the package's own folder). D24 =
run_d10 tiny and standard, `--allow-subset`, `--jobs 1` (5320's first laptop job at `--jobs 4` was refused by the 8 GB
free-commit launch gate); pass = run_d10 exit 0, report pass, parts 1-3 pass in both games. Memory = L 201 -> 212, 3
interleaved runs per arm, on,base statscmp IDENTICAL, `memAfter10MB` on - base within +3 % of base's mean (MC #33134,
MC-B #33095; `memstat5327.py`, Welch 95 % CI). The base is pinned to the recorded inputs (`inputs-d24.json` from
`inputs.json` and `builds.txt`); nothing reads `deps/dll.lock` (main's pin moved to b2690b0e1 on 2026-12-07; this
package stays on bc9f5dde3 by the lead's order). Offline checks 2026-12-07 00:57: `test_tjob5327_d24.py` exit 0,
`stagecheck5327.py` exit 0 (inputs staged as tb.py would, every hash and the game folder digest checked), dry run exit 0,
imports exit 0. Job `20261207-005948-0785` submitted 00:59 EST (START #34635).

**Result `[L]`: D24 PASS, memory WITHIN the bound** (job exit 0, 01:02-01:28 EST, 1,604 s; `tjob5327 d24mem: PASS`;
`perf/evidence/0562/5327/d24-0785/`). D24: run_d10 exit 0, report PASS, tiny and standard parts 1-3 (writer, behaviour,
cross-load) pass, 1,286 s at `--jobs 1`; the report names the on DLL `8DF32516` and x86 `24BD72DF` (its "locks" line
shows main's `deps/dll.lock` b2690b0e1 only because the job's source was this branch after the main merge: run_d10
reads it for the report, the arms are the ones named). Memory, L 201 -> 212, 3 interleaved runs per arm: statscmp on,base
IDENTICAL (16 tables, 78,158 rows); memAfter10MB base 238.0 / 242.7 / 242.5 (mean 241.07, sd 2.66), on 239.0 / 241.2 /
239.7 (mean 239.97, sd 1.12): **on - base -1.10 MB (-0.46 %), Welch 95 % CI [-8.27, +6.07] MB ([-3.43, +2.52] %)**, df
2.7: within +3 % on the mean (n = 3: the interval is wide; no memory change is claimed either way). The job's END post
was late (2026-12-07 13:4x): account B stopped at its weekly limit 02:16-13:2x before the result was read. Not done:
grade A timing, the define-off LTO check (`defineoff_5327.sh`, control route, dry run exit 0), PO3/DI2's event-save
measurement.

2026-12-07 13:4x-14:0x EST (impl-5327, sixth run) **grade A and the event scan prepared, not run** (lead-0562's
"Resumed fifth run" steps 2-3; the MC holds the workstation and testbed desk, MC #35046). Drivers in
`perf/evidence/0562/5327/`: `pgo5327.py` (from 5325's `pgo5325.py`: PGO links, merge, inputs, submits; each link waits
for the file `C:/c5-64bit-work/5327/LTO-GO`, made by hand only on the MC's GO naming 5327, then for `desk_slots.py
--kind LTO --who impl-5327` exit 0 by its own code, C: >= 46 GB and no game for 10 min, posts LTO START/END to the MC
and deletes the link's tree at its END), `tpgo5327.py` (5325's `tjob5325.py` train/pair/grade/mem; D24 left out, done
above), `post5327.sh`, `window5327.py`, `mem5327.py` (5325's analysis copies), `evscan5327.py` (below),
`test_pgo5327.py` (7 cases). Dry runs, imports and the unit test exit 0 (2026-12-07 13:5x).
- **Base arm `[C]`: built, not adopted.** The only kept release-pgo arm of bc9f5dde3 + the 7 markers is impl-5320's
  (DLL `425B4C07`, profile `6ad1a277`; copies in `C:/c5-64bit-work/5323/pgo` and `5324/pgo`, 5320's own folder is
  gone). It fails lead-0562 #34411's conditions: no `build-summary.json` (toolchain lines) of 5320's pin instr or rel
  build was kept, 5320's r0960 and stubs tree are gone (so build script and stubs cannot be compared by SHA-256; at
  the git level `perf/speedkit/` is equal between 0a1cffe5f and this ticket's r0960 c6ec92c84), and no record holds the
  PDB's SHA-256 (`pgo5327.py adopt pin rel --dry-run` prints the list; the record, DLL and profile hashes and the G/L/S
  training table do match). So pin = bc9f5dde3, describe "pin", the 7 markers, built here with its own profile (5320's
  form); on = d957b4bdc + the markers + `VP64_SPEED_P11`. Side check planned: the pin's pgo-instr DLL against 5320's
  `87F41FEC` (its merge record); equal bytes would show the same build inputs and toolchain.
- **Define-off** asked with the markers ON (`MARKERS=1 defineoff_5327.sh`, the shipped configuration, as 5325's);
  its trees are deleted at its END (the record, logs and both DLLs kept).
- **PO3/DI2 event scan, one functional laptop job** (`evscan5327.py`, events-plan.md steps 1-3 in one job): base fast
  build `8606C0EA`, copies `P11-EVT-G/L` of the job saves, the probe (now also printing `minor=` per era line, so the
  pick takes a major team), G 350 -> 420 and L 200 -> 300 scanned at once (the plan's extended windows: the laptop's
  fast-build turns are about 7.7 s on G and 4.0 s on L, phase 2's job, so the whole scan is about 20 min, not the 1.5 h
  first estimated), the first major-team era change and the first passed resolution picked, a save at each event
  turn - 1, and a check run from that save that must repeat the event. The sampled profile of each event save on oldpc
  is a later request, only if an event is found.
- ONE request on 0136 to the MC #35127 (items: define-off pair; PGO links instr then rel; oldpc training; oldpc quiet
  pair and grade A with the profile delta; the laptop event scan). Fast-build trees verify/spoil/spoilevery deleted
  (MC-B #35090); work folder 1.5 GB, C: 61 GB free.

2026-12-07 16:20-16:46 EST (impl-5327, seventh run) **PO3/DI2 event scan, laptop job 20261207-161816-7f78, exit 1**
`[L]` (the MC's GO 0136 #35291; details and save hashes in `perf/evidence/0562/5327/events-plan.md` "Result of steps
1-3", files in `events-7f78/`). Every run exited 0 and every probe printed. Era changes: G 28 in 350-420 (7 of major
teams), L 51 in 200-300 (30 major): `SetCurrentEra`'s loop is a recurring cost, not a once-a-game one. No
`ResolutionResult` event fired in either game (`MOD_EVENTS_RESOLUTIONS` off or not on this path `[I]`), so DI2's pick is
the first change of the active-resolution count (G turn 362, L turn 211), type unknown. Usable event saves: G era
(T351), G resolution count (T361), L era (T203); the L resolution save (T210) is not usable as the job defines it: from
the save the enactment comes one turn later (212) than in the scan (211), which is the job's one failing line. Step 4
(sampled profile of the event turns on oldpc) waits for the MC's word. (The MC's word, #35391: the result stands; step 4
runs on oldpc after grade A, with the three usable saves and the T210 save over turns 211-212.)

2026-12-07 17:29-18:3x EST (impl-5327, seventh run) `[C]`: **define-off PASS** with the pin's 7 markers on (control
route, `defineoff-markers-on.txt`): fork d957b4bdc without `VP64_SPEED_P11` (`A213E2E4`) and bc9f5dde3 (`6D9D76EF`)
are IDENTICAL-EXCEPT-BUILD-ID (same size; only the PE, CodeView and REPRO time stamps and the PDB GUID differ). PGO
instr links rc 0: pin `C160919A` (not the bytes of impl-5320's pin instr `87F41FEC`, so 5320's kept pin arm stays
unadopted), on `588B633C`. Training on oldpc `[L]` (job 20261207-180915-9f0e, exit 0, 176 s, 6 runs G/L/S x 2 arms,
`train-9f0e/`); profiles pin `b020416d...` (47,450 functions), on `ccd61063...` (47,457). Not done: the release-pgo links,
grade A with the profile delta, step 4.

2026-12-07 18:39-19:4x EST (impl-5327, eighth run): this section was section 10 until main's P5 (10) and P6 (11) took
those numbers (merge of 2026-12-07). **Step 4's driver written, not run:** `perf/evidence/0562/5327/evprof5327.py`
(inputs and submit by `pgo5327.py inputs|submit evprof`, oldpc `--quiet`; `test_evprof5327.py`, 10 cases with a
stand-in host and sampler, exit 0; dry runs exit 0). One sampler per run from the attach, its stack table cut at the turn
lines into an event window A and the next whole turn B; PO3's share = pattern(A) / total(A) on the era saves (A = the
event turn), DI2's = pattern(A) / total(B) on the resolution saves (A holds the load or two turns); each run passes only
when the read-only probe shows its event inside A, so a run whose trajectory moves the event fails instead of reading 0.
Windows and the reasons are in `events-plan.md` "Step 4's driver". The package's one fork commit is prepared locally
(`fork_squash_5327.sh`: branch `perf/speed-p11-pkg` dd834e00e, one commit on bc9f5dde3 with d957b4bdc's tree, the
handle identity; not pushed). The release-pgo links (b2) wait for their LTO turn after 5321's (MC 0136 #35530).

### 12.4 Grade A `[L]` (2026-12-07, oldpc, quiet)

- **Arms** (each release-pgo with its own profile from the same G/L/S training job 9f0e): pin = bc9f5dde3 + the pin's 7
  markers, DLL `59D4D815...` PDB `49B834D1...`, profile `b020416d...`; on = fork d957b4bdc + the markers +
  `VP64_SPEED_P11`, DLL `DF4E8C74...` PDB `9E6AEF00...`, profile `ccd61063...`. Links 20:01-20:12 EST (296 s, 311 s;
  clang 19.1.7, lld 19.1.7, MSVC 14.43.34808, SDK 10.0.26100.0, equal for both). Server ee255619.
- **D178 pair** (job 20261207-202832-fc65, 3 runs per arm): G -1.23 % (95 % CI -1.87..-0.58 %, significant), L -0.71 %
  (not significant); on,pin IDENTICAL by statscmp in G and L.
- **Grade A** (job 20261207-203627-b192, 20:37-20:59 EST, 12 interleaved runs per arm, quiet: alone, the runner's
  `undisturbed` false at about 0.12 foreign cores, the logged-on oldpc level): **G 351-355 pin 3.813 s/turn (sd 0.018),
  on 3.758 (sd 0.012): -1.44 %, Welch 95 % CI -1.79..-1.10 %; L 201-210 pin 2.113 (sd 0.010), on 2.091 (sd 0.007): -1.07
  %, CI -1.43..-0.71 %**; both significant and above the 0.3 % floor; on,pin IDENTICAL (G 15 tables, 68,036 rows; L 16
  tables, 71,437 rows). No run outside the bound (`window5327.py`: the same figure with and without). Memory after the
  windows: G on 269.4 vs pin 268.6 MB, L 240.5 vs 238.8 MB private (n = 12; memory after 10 turns was judged on the
  laptop with the fast builds, the fifth run's paragraph above: -0.46 %). Files: `perf/evidence/0562/5327/grade-results/`, `pair-results/`.
- **Why the numbers moved** (sampled runs of the same job, one per arm and game, `delta-G.txt`, `delta-L.txt`):
  sampled cycles G -1.1 %, L -1.3 %. The function that moved is the one P11 leaves out: `CvPlot::updateYieldFast` self
  1.17 -> 0 G cycles (G) and 0.80 -> 0 (L), part of it re-inlined under the separately trained on link as
  `CvPlot::calculateYieldFast` (0 -> 0.71 and 0 -> 0.54): net -0.46 and -0.26 G cycles on the plot-yield chain, about
  0.8 % and 0.4 % of the sampled cycles, in line with census-b's estimate for DI1 (1.0 % G, 0.45 % L `[I]`). The other
  moves of one-run profiles (path finder, tactical AI) are inlining and sampling differences of two PGO links, not
  attributed to P11. Verdict: **grade A PASS**.

### 12.5 PO3 and DI2 on their event turns `[L]` (2026-12-07, oldpc job 20261207-223107-d5dc)

Sampled profile (attribution, not timing; quiet, alone) of the pin's release-pgo arm `59D4D815` on the four event saves
of the laptop scan (events-plan.md "Result of steps 1-3"), 3 runs each, 2 ms, every run ok, exit 0
(`perf/evidence/0562/5327/evprof-d5dc/`; full table in events-plan.md "Result of step 4"):

- **PO3** (`CvTeam::SetCurrentEra`'s feature era-yield loop): **G median 0.368 % of the event turn** (runs 0.368, 0.175,
  0.440), **L 0.178 %** (0.178, 0.161, 0.196): above the 0.3 % floor in G on the event-turn basis, under it in L. Per
  average turn about 0.04 % (G) and 0.05 % (L), as the loop runs only on a major team's era change (G 7 in 70 turns,
  L 30 in 100) `[I]`. The whole cost is one full plot pass of the team's players per (feature, yield) with an era yield:
  `changeFeatureYieldChange` (`CvTeam.cpp`:7658-7671) calls `CvTeam::updateYield` (:1034) -> `CvPlayer::updateYield`
  (`CvPlayer.cpp`:10844, every owned plot's `updateYield`) after each change `[C]`.
- **PO3 exactness, first read** (posted to lead-0562 before any code, events-plan step 5) `[C]`: a candidate is to apply
  the loop's changes to `m_ppaaiFeatureYieldChange` and run the team's plot pass once at the loop's end (the point where
  the last call's pass runs now). Plot yields end equal: `calculateYieldFast` returns `max(0, ...)` and reads the
  tables, so `updateYieldFast` (`CvPlot.cpp`:11543-11576) stores the same final values and the city's
  `ChangeBaseYieldRateFromTerrain(new - old)` deltas telescope; nothing else runs between the loop's calls (:8866-8880);
  the loop raises no Lua event. **Open point, not settled:** each changed worked plot also calls
  `UpdateCityYields(eYield)` (`CvCity.cpp`:2775: `m_aiStaticCityYield[eYield] = getYieldRateTimes100(eYield, ...)`), a
  snapshot taken in the middle of the passes; with fewer passes the snapshot of a yield is taken at another point of
  the plot sequence, so the static yields at the end of `SetCurrentEra` may differ where `getYieldRateTimes100` of one
  yield reads another yield's base rate (DI1 met the same cache, 12.1 (b)). Whether the later steps of `SetCurrentEra`
  (:9089-9113 `UpdateCityYields` only for era-scaling buildings; :9225 a full plot pass) refresh every static yield is
  not read. Not built; the lead decides on the read.
- **DI2** (`CvActiveResolution::DoEffects`/`RemoveEffects` -> `updateYield`): **0.000 % in G and L** (every run):
  measured-only, not built. G's count change is a member removal (`CvLeague::RemoveMember`/`CheckResolutionsValid`), no
  `DoEffects`/`RemoveEffects` sample. L's enactment shows `DoEffects` at 0.648 % of the event turn, all of it deal
  cancellation (`CvGameDeals::DoCancelDealsBetweenPlayers`), none under `updateYield`. No improvement-yield resolution
  was enacted in G 350-420 or L 200-300, so DI2's target cost stays unmeasured.

## 13. P14 built (ticket 5326: PF5 + PF7; MI6 measured only; TA3's rest not in this run; grade A 2026-12-08: G -0.25 % n.s., L -1.50 %, 13.6)

Written by impl-5326 (epic 0562, account B), 2026-12-08 from 07:3x EST. Evidence and every command:
`perf/evidence/0562/5326/` (`STATE-5326.md` lists them). Marks as in section 0. Line numbers are the fork's physical
lines at the P14 commit `d9756e73e` unless named.

### 13.1 Base, branch and files `[C]`

Fork branch `perf/speed-p14` on **`8c7dbbf06`** (`perf/speed-p6`, P6's pushed head; P5 `d627ef1f6`, TRADE `1ae1b885f`
and `bc9f5dde3` below it). One package commit `d9756e73e` (local until its first clean build; handle identity by
`tools/fork/fork_identity.py set`). Files: `CvAStar.cpp` +261, `VP64SpeedP14.h` (new, 85); every line an addition
behind `VP64_SPEED_P14`. `linecheck55.py --base 8c7dbbf06 --define VP64_SPEED_P14` OK (11 blocks) and `--base 1ae1b885f
--define VP64_SPEED_P5,VP64_SPEED_P6,VP64_SPEED_P14` OK (5 files). `CvAStar.h` is not in the ticket's files, so P14 keeps
no member in the finder: the product build has no state at all (13.4). The base arm of every pair is P6's "on" (the
seven markers, the TRADE set, `VP64_SPEED_P5`, `VP64_SPEED_P6`).

### 13.2 Share (step 1, before code) `[L]` / `[I]`

From the census profile on bc9f5dde3 (without P5/P6; `C:/c5-64bit-work/0562/inline/{G,L}-pgo/folded.txt`,
`census_share.py`): every `UpdateNodeCacheData` sample is under `CvTwoLayerPathFinder::NodeAddedToPath`, G 3.75 / L 4.26
% inclusive (self 0.57 / 0.77); under `GetPlotsInReach` 2.13 / 1.93, under `GetPath` 1.62 / 2.33, under
`GetMultiplePaths` 0. What P14 removes `[I]`: the fills of the neighbours of nodes added but never expanded (a path
search ends with its frontier open) and of dead nodes (the outer ring of a turn-limited search), when no expanded node
shares them, plus the dead nodes' direct-child `PathValid` calls. Estimate ~40-50 % of the reach fills and ~30-50 % of
the path fills: G ~1.3-1.9, L ~1.5-2.0 % of the base turn. With P5/P6 on `[I]`: P5's PF2 halves `canEnterTerrain` inside
each fill, P6's PF6 already skips the `PathValid` of dead and bound neighbours (overlap with PF7's part), and P6's
-5 % turn raises every remaining share by ~5 % relative: planning figure G ~1.1-1.6, L ~1.2-1.7 %. The verify build
counts the fills both ways (13.5), which replaces this estimate with a measured split.

**MI6** (`CvArmyAI::AddUnit`'s search repeating `GrabUnitsFromTheReserves`'): `TurnsToReachTarget` under
`CvArmyAI::AddUnit` G 0.55 / L 0.03 % at bc9f5dde3 `[L]`, ~0.4-0.47 % of a P5+P6 G turn `[I]`. **Not exact in general,
not built** (lead-0562 #36154: skipped, measured only) `[C]`: between the grab's search (`CvAIOperation.cpp`:479, limit
`GetMaximumRecruitTurns()`) and `AddUnit`'s (`CvArmyAI.cpp`:614, limit `AI_OPERATIONAL_MAX_RECRUIT_TURNS_ENEMY_TERRITORY`
= 10) run `removeFromArmy`, `CanUpgradeRightNow` (whose `GetUpgradeUnitType` raises a Lua hook) and possibly
`DoUpgrade` (a new unit), and the other slots' `AddUnit` calls; and with two different turn limits the searches forbid
different node sets, so the open list's ties and the `m_iDestHitCount > 2` early stop can return an equal-cost path with
another turn count. A reuse would rest on "no listener, no upgrade" assumptions.

### 13.3 What PF5 and PF7 do, and why they are exact `[C]`

- **PF5.** `CvTwoLayerPathFinder::NodeAddedToPath` (2620-2730) filled, on every `ASNC_INITIALADD` and `ASNC_NEWADD`,
  the caches of the node's six neighbours and of its add-time extra children. With P14 it returns before that block
  (2681-2726) and `CvAStar::CreateChildren` fills each direct child at the top of its loop body (728), before P5's PF13,
  P6's PF6 (which reads the child's cache, 699 of the base) and `PathValid`. Why exact: (1) `UpdateNodeCacheData`
  (1530-1670) returns at once for a node that carries this search's generation id (A10's 32-bit stamp, never 0 in a
  search) and reads only the plot, the unit, its team and the finder's flags, destination and ZOC list, which no search
  writes (the game-core lock is held from start to end; with the guard below nothing raises a hook; P6's 11.3), so a
  node gets the same value whenever it is filled in one search. (2) Every cache read in a unit search is of a node the
  new route has filled before: the node being expanded (filled when it was linked, or at `INITIALADD`); its direct
  children (filled at 728); its extra children (refreshed in `CreateChildren` already, 4813's 872 of the base);
  `CommonNeighborIsPassable`'s nodes (it refreshes them itself); the stop node (a copy of `current`, which is being
  expanded); linked children in `UpdateDownstreamNodes`; `DestinationReached`'s node (popped or linked); the closed
  nodes read after the search (`GetPlotsInReach`, `GetMultiplePaths`, the danger package's `BuildRegion` in
  `VP64SpeedDanger.inl`). `LinkChild` is called only from `CreateChildren`; `PathValid` and `PathCost` read only parent
  and node; `VerifyPath` (reads caches without a new generation) has no caller. A stop node's neighbours are the main
  layer's (`m_ppaaPartialMoveNodes` share `m_ppaaNeighbors`). (3) Same links, same costs, same `AddToOpen` order: the open
  list's ties are untouched. The add-time extra-children listing is skipped with the fills; it only reads (the
  airlift/port "checked" flags are set in `CreateChildren`).
- **PF7.** A dead node: `m_iMoves == 0 && m_iTurns + 1 >= iMaxTurns`. `LinkChild` returns `NS_FORBIDDEN` at its first
  test (before any read of the child or write), and `AddStopNodeIfRequired` returns false at its first test
  (`m_iMoves == 0`), so for every direct child the stock steps link nothing, add no stop node and change no counter but
  the debug-only `m_iTestedNodes` (kept). P14 skips them (no fill, no `PathValid`, no `LinkChild`, no
  `AddStopNodeIfRequired`). `PathValid` has no side effect under the guard. The dead node's extra children stay stock
  (their listing sets the finder's airlift/port flags, 845-849 of the base). Not while path logging is on.
- **The guard** (D181, lead-0562 #36154; `VP64P14Guard`, 1315-1326): P14 acts only in unit searches (`udCost ==
  PathCost`) and only when nothing it skips can raise a Lua hook. Reachable raises from the skipped fills, the skipped
  add-time extra-children listing and the skipped `PathValid` (`hookscan5326.py`, a name-level call graph, read by
  hand at depth 1-3): `getAirliftFromPlot` / `getAirliftToPlot` (`MOD_EVENTS_AIRLIFT`, `CvUnit.cpp`:8537, 8484),
  `getSealiftFromPlot` / `getSealiftToPlot` (`MOD_EVENTS_SEALIFT`), `CvCity::CanAirlift` / `CanSealift`
  (`MOD_EVENTS_CITY_AIRLIFT` / `MOD_EVENTS_CITY_SEALIFT`, `CvCity.cpp`:19077, 19097), `canMoveInto`
  (`MOD_EVENTS_CAN_MOVE_INTO` with the unit class's `SendCanMoveIntoEvent`, `CvUnit.cpp`:5390), and air units
  (`canEnterTerrain` -> `canLoad`'s legacy `CanLoadAt` Lua call, `CvUnit.cpp`:6617-6640; `canMoveInto` ->
  `canRangeStrikeAt` / `canRebaseAt`). The options the guard reads: **EVENTS_AIRLIFT, EVENTS_SEALIFT,
  EVENTS_CITY_AIRLIFT, EVENTS_CITY_SEALIFT, EVENTS_CAN_MOVE_INTO** (with the class flag) and the unit's domain
  (DOMAIN_AIR). All four event options are 0 in `NewCustomModOptions.xml` (829, 833, 882; `EVENTS_CITY_SEALIFT` is not
  listed: 0). The answer is the same for a whole search (options; the unit and domain `UnitPathInitialize` stored), so
  the add (no fill) and the expansion (fill) always agree. Path logging does not enter PF5's guard (it is set after the
  initial add); PF7 checks it per expansion.

### 13.4 Statics and globals added, with the two-thread answer `[C]`

- **None in the product build** (`VP64_SPEED_P14` alone): two functions that read the finder's scratch data and the
  options, and locals.
- **Verify builds** add `VP64SpeedVerify.h`'s logger statics (as every package) and one `static thread_local` vector
  of shadow tables (`VP64P14ShadowOf`, 1332), one table per thread and finder object, one entry per plot, stamped with
  the generation id. Live across a hook raise: no (an entry is read only in the search that stamped it; with the guard a
  unit search raises nothing and keeps the lock). Reachable from a ui-thread DLL call: the ui thread's unit path finder
  is its own object and the table is the calling thread's own, so the two threads never share an entry.

### 13.5 Defines, counters, negative controls

`VP64_SPEED_P14`; `_VERIFY` plays the NEW route (so that a read of a cache the route did not fill shows) and checks:
`P14.PF5` (at the stock add-time point the stock fill is computed beside into the shadow table; where the new route
fills, the value must equal it and the stock must have filled the node by then; a node the new route has already
filled at the stock point must hold the stock value), `P14.gen` (every cache read in `PathValid`, `PathCost`,
`CanEndTurnAtNode`, `AddStopNodeIfRequired`'s next node, `UnitPathGetExtraChildren` and `DestinationReached`'s
native-domain test: the node carries this search's generation), `P14.PF7` (every skipped dead-node child runs the stock
`LinkChild` and `AddStopNodeIfRequired`, which must link and add nothing). Counts: `P14.PF5stock` (the stock add-time
fills in guarded searches), `P14.PF5fill` (the new route's fills; saved fills = stock - fill), `P14.PF5off` (the
stock fills in unit searches the guard leaves stock; coverage = stock / (stock + off), lead's condition 1),
`P14.PF7nodes`, `P14.search.on` and `P14.search.off.<reason>` (reasons NO_UNIT, DOMAIN_AIR, EVENTS_AIRLIFT,
EVENTS_SEALIFT, EVENTS_CITY_AIRLIFT, EVENTS_CITY_SEALIFT, EVENTS_CAN_MOVE_INTO: the options the guard reads, condition 3).
`_SPOIL=n`: the n-th check of each row reported wrong (the game unchanged); `_SPOIL_EVERY=n` (no verify): every n-th
fill of the new route skipped and every n-th live node treated as dead (the identity job's negative control). Arms
(`fastbuilds_5326.sh`): `p6` (base), `on`, `verify`, `spoil` (`=1000`), `spoilevery` (`=1`).

### 13.6 Builds, identity and timing (filled as they run)

- 2026-12-08 07:4x: the five arms and P14 alone pass a one-file `clang-cl /Zs` check of `CvAStar.cpp`
  (`syncheck5326.py`, under quietlock run; 6 compiles rc 0, no warning).
- Fast builds `[C]`, 2026-12-08 09:35-09:42 EST in GAP 5326 on 0136 (MC #36168/#36246; START #36274, END #36279),
  `fastbuilds_5326.sh` of `d9756e73e` (describe `0.1b5h3-45-gd9756e73e1+speed`), each with the seven markers, the TRADE
  set, P5 and P6: all five rc 0 (75-80 s each, about 0.9 GB a tree). `warncmp.py`: on, verify, spoil and spoilevery
  carry exactly p6's 86 warning sites (P14 adds none). DLL SHA-256 heads: p6 612C03B4, on 8A8A7913, verify 0387398B,
  spoil 92CF82F0, spoilevery BE1C4194 (full in `C:/c5-64bit-work/5326/b-*/kitbuild.json` and `inputs.json`).
- Fork branch `perf/speed-p14` pushed 2026-12-08 09:4x at `d9756e73e` (handle identity; ls-remote equal).
- **Identity J1 `[L]`, 2026-12-08 09:44-09:55 EST, laptop** (job `20261208-094430-367c`, MC grant #36282; fast builds
  of `d9756e73e`): **job5326 PASS** (`perf/evidence/0562/5326/j1-judge.txt`). G VP55-HUGE_0350-B 350-355 (15 tables,
  56,752 rows), L HI-0771-LC21B55-T200 200-212 (16 tables, 78,158 rows), S the fixed-seed Standard game 0-50 (16 tables,
  20,249 rows): on, verify and spoil IDENTICAL to p6, spoilevery DIFFERENT in all three. Verify 0 differences; checks
  G / L / S: P14.PF5 4.11 / 5.26 / 0.84 M, P14.gen 63.98 / 67.54 / 8.93 M, P14.PF7 2.04 / 3.57 / 0.81 M. Spoil: each
  P14 row caught its own (spoils 1, differences 1). L memAfter10MB (one run an arm, report only): p6 245.6, on 244.8 MB
  (-0.8 MB, -0.33 %).
- **Coverage and the measured split `[L]`** (J1's verify counts; lead's condition 1). Unit searches by guard answer: G
  21,329 on / 266 off (all `DOMAIN_AIR`), L 71,539 / 0, S 19,465 / 0; stock add-time fills in guarded searches G
  4,674,501 vs 1,596 in unguarded ones (99.97 % covered), L 6,337,923 vs 0. Fills the new route makes against the
  stock's: G 4,090,426 vs 4,674,501 (**-12.5 %**), L 5,192,030 vs 6,337,923 (**-18.1 %**), S 816,667 vs 1,119,480
  (-27.0 %). Dead nodes expanded G 340,688 / L 595,966, whose 2.04 / 3.57 M direct children P14 no longer visits. So
  most stock fills are of nodes that are expanded later anyway; the estimate of 13.2 (30-50 % of the fills) was too
  high. Removable now `[I]`: ~12-18 % of the fills' 3.3-3.6 % in a P5+P6 arm (~0.4 G / ~0.65 L %), plus the
  stock's early-return fill calls (six per add) and the dead nodes' `PathValid` calls not already skipped by P6's PF6:
  ~0.5-0.9 % of an AI turn, near the 0.3 % floor. Timing decides (13.6, later rows).
- **The 0-300 verify game J2 `[L]`** (the Architect's change 10, lead's condition 2), 2026-12-08 09:55-10:1x EST, laptop,
  job `20261208-095535-8408`: **PASS** (`j2-judge.txt`). The fixed-seed Standard game 0-300, verify vs p6 IDENTICAL (16
  tables, 1,012,228 rows), 0 differences over P14.PF5 58.2 M, P14.gen 833.8 M and P14.PF7 36.0 M checks. Counts: unit
  searches 576,645 guarded / 1,249 off (`DOMAIN_AIR`); stock fills 69.5 M in guarded searches vs 7,494 unguarded; the new
  route's fills 57.6 M (-17.0 %); dead nodes 6.0 M.
- Lead-0562 #36300: continue with the define-off pair, the PGO arms (the base P5+P6 arm built here: no kept one exists)
  and ONE oldpc D178 dev pair; if the on arm is under 0.3 % faster in both G and L there, stop before grade A.
- **PGO phase (2nd run, impl-5326, from 2026-12-08 10:18 EST)**, scripts in `perf/evidence/0562/5326/`: arms built by
  the r0960 worktree's `perf/speedkit/build_as_pin.py` (0a1cffe5f, SHA-256 49da7bf9..., = 5322's) with the pin's stubs:
  **pin** = `perf/speed-p6` `8c7dbbf06` + the 7 markers + TRADE set + `VP64_SPEED_P5` + `VP64_SPEED_P6` (the same
  definition as 5325's PGO on arm, which was not kept: built here with its own profile); **on** = `d9756e73e` + the
  same + `VP64_SPEED_P14`. Turn A `lto_turn_5326.sh A`: define-off pair + `pgo5326.py build pin|on instr`; laptop
  training `tjob5326.py --mode train --arms pin,on` (G 350-355, L 200-210, S 0-50, one run each); `pgo5326.py merge`;
  turn B: `build pin|on rel` (release-pgo, each its own profile) + `check rel`; oldpc QUIET `--mode pair` (3 runs an
  arm, G 351-355, L 201-210) beside laptop `--mode d24mem --jobs 1`. Stop rule (#36300): on under 0.3 % faster in both
  G and L (point estimates) = no grade A.
- **Define-off route `[C]`, 2026-12-08:** main's `deps/dll.lock` moved to `b2690b0e1` (800133c8a, beta 8's pin batch),
  which `perf/speed-p14` (on `bc9f5dde3`) does not contain, so `defineoff_control.py --repo <a main checkout>` stops
  ("does not contain the pin b2690b0e1"). The pair uses `--repo C:/c5-64bit-work/5326/r0960` (lock `bc9f5dde3`, tools
  957531e59, epoch 1795654662: the same epoch as 5325's pair). Any later package on the `bc9f5dde3` line needs the same.
- **Define-off `[C]`, 2026-12-08 12:23-12:33 EST** (LTO turn A, MC #36459): `d9756e73e` with P14 undefined against the
  control `8c7dbbf06`, both release links with the 7 markers, the TRADE set, P5 and P6 in CL:
  **IDENTICAL-EXCEPT-BUILD-ID** (8D186DF0... vs 69014CA8..., both 16,711,680 B; only the PE and debug time stamps and
  the PDB GUID differ; `perf/evidence/0562/5326/defineoff.txt`).
- **PGO instr links `[C]`**, same turn: pin `8c7dbbf06` 3CCDDD1D... (327 s), on `d9756e73e` 65C7823B... (320 s); toolchain
  equal (clang-cl / lld 19.1.7, MSVC 14.43.34808, SDK 10.0.26100.0, lock bc9f5dde3). Training: laptop job
  `20261208-124509-c852` PASS (G 350-355, L 200-210, S 0-50, one run each per arm; raw profiles 11.57-11.60 MB);
  merged pin `8c49f739...` (11,258,504 B), on `b41429e8...` (11,258,752 B) (`perf/evidence/0562/5326/train-results/`).
- **PGO release links `[C]`**, LTO turn B 13:4x-13:56 EST (MC #36585; trees on F:, MC #36586): release-pgo pin
  7390704E... (360 s), on 9E06EB56... (341 s), each with its own profile; `check rel` OK (toolchain equal). Pair:
  oldpc QUIET `20261208-135704-ccfb`; D24 + memory: laptop `d24mem`.
- **D178 dev pair `[L]`, oldpc quiet, 2026-12-08 14:00-14:04 EST** (job `20261208-135704-ccfb`, 3 runs an arm,
  `perf/evidence/0562/5326/pair-results/`): G 351-355 on 3.015 vs pin 3.037 s/turn, **-0.73 %** (95 % CI [-0.119,
  +0.075] s, not significant at n=3; G's run-to-run cv 1.2 % on pin); L 201-210 on 1.856 vs pin 1.881 s/turn,
  **-1.35 %** (CI [-0.0332, -0.0175] s, significant). on vs pin IDENTICAL in both (G 15 tables 68,036 rows, L 16
  tables 71,437 rows). Peak working set equal (G 214, L 186-187 MB). Both point estimates are above the 0.3 % stop rule,
  so ONE grade A series follows (#36300). The L figure is above the 0.5-0.9 % planning figure of the J1 split `[I]`:
  the grade A series and its sampled delta say where the rest comes from.
- **D24 and memory `[L]`, laptop, 2026-12-08 13:59-14:3x EST** (job `20261208-135910-cb53`, `--mode d24mem --jobs 1`,
  `perf/evidence/0562/5326/d24-results/`): D24 of the release-pgo on arm (9E06EB56) against the 32-bit pin i0-vp55
  536ab00f1: **PASS**, tiny and standard pass/pass/pass (writer / behaviour / cross-load), 1061 s. Memory after 10
  turns (L 201-212, 3 runs an arm): pin 243.3 / 245.4 / 243.9 (mean 244.2) MB, on 244.7 / 244.0 / 241.7 (mean 243.5)
  MB, **on - pin -0.7 MB (-0.30 %)**; on vs pin IDENTICAL (16 tables, 78,158 rows).
- **Grade A `[L]`, oldpc quiet, 2026-12-08 14:11-14:3x EST** (job `20261208-141118-882d`, MC #36639, 12 runs an arm,
  the same release-pgo arms, each its own profile; `perf/evidence/0562/5326/grade-results/`): **G 351-355 on 3.027 vs
  pin 3.035 s/turn, -0.25 %, 95 % CI [-0.0183, +0.0031] s, not significant** (detectable ~0.014 s = 0.47 %); **L
  201-210 on 1.853 vs pin 1.881 s/turn, -1.50 %, CI [-0.0358, -0.0206] s, significant** (cv 0.43-0.52 %). No run
  overlaps a quiet window over bound (`window5326.py`: all 12 runs an arm kept). on vs pin IDENTICAL (G 68,036, L
  71,437 rows). Memory per turn equal within the runs' spread (peak private G 278.6 vs 279.5 MB, L 246.3 vs 245.8 MB).
- **Sampled profile delta `[L]`** (one sampled run an arm, 10 ms, 3,057-4,248 walks; `delta-G.txt`, `delta-L.txt`): G
  `CvAStar::FindPathWithCurrentConfiguration` inclusive 15.79 -> 15.45 G cycles (-0.34 G, -0.71 % of the base's
  47.55 G), `CvPathFinder::GetPlotsInReach` -0.22 G, `GetPlotsInReachSimple` -0.39 G; L `GetPlotsInReach` inclusive
  6.80 -> 6.06 G (-0.74 G, -1.15 % of 64.68 G) while `FindPathWithCurrentConfiguration` inclusive is 13.04 -> 13.12 G
  (+0.08) and its self 6.37 -> 6.41 G. The fills (`UpdateNodeCacheData`) are inlined into the search in both PGO
  arms, so no row of their own moves. Reading `[I]`: one sampled run cannot resolve a 1-1.5 % move: the sampling
  error of a 20-33 % inclusive share at ~3,000-4,000 walks is about 0.7-0.9 % of the total, and the two arms' PGO
  layouts differ. The directions agree with the mechanism (most removed fills sit under `GetPlotsInReach`, 13.2),
  but the L gain is not pinned to one function by this profile. The timing is the measured result.
- **Verdict `[L]`:** exact (identity, verify, define-off as above), D24 PASS, memory -0.30 %; timing grade A G -0.25 %
  (not significant, under the 0.3 % floor), L -1.50 % (significant). For the lead's merge decision (#36300 rule: the
  pair was above 0.3 % in both, so grade A ran).

### 13.7 Not verified

- (2026-12-08 14:3x, replaces "not run yet: define-off, PGO arms, timing, D24") All run, 13.6. Not verified: which
  function carries L's -1.5 % (one sampled run an arm cannot resolve it, 13.6); a second sampled run per arm or an
  instrumented fill count on the PGO arms would. G's effect is below the detectable 0.47 %.
- The hook scan is a name-level call graph (it merges same-named functions); the raises it lists at depth 1-3 were read
  by hand, deeper ones were not.
- `SendCanMoveIntoEvent` (P6's open point too) is read now `[C, fork 8c7dbbf06]`: the column is added with default 0
  (`UnitTableChanges.sql`:124) and no CP, VP or EUI `.xml`/`.sql` file sets it, and `EVENTS_CAN_MOVE_INTO` is 0
  (`NewCustomModOptions.xml`:863), so in this mod set the guard is off only for air units. A mod that turns any of the
  named options on runs the stock code (not tested).


## 14. The open list (ticket 5329: an exact faster open list for the path finder; idea, p1)

Written by impl-5329 (epic 0562, account B), 2026-12-08 from 17:4x EST. Evidence and every command:
`perf/evidence/0562/5329/` (`STATE-5329.md` lists them). Marks as in section 0. Line numbers are the fork's physical
lines at P14's `d9756e73e` unless named. (Replaces the 3.9 note's premise that the pop order "depends on the heap's
internal positions": it does not, 14.2.)

### 14.1 Base, branch and files `[C]`

Fork branch `perf/speed-openlist` on **`d9756e73e`** (`perf/speed-p14`: P14 on P6 `8c7dbbf06` on P5 `d627ef1f6` on TRADE
`1ae1b885f` on `bc9f5dde3`); fork clone `C:/c5-64bit-work/5329/fork` (handle identity). Files: `CvAStar.cpp`,
`CvAStar.h` only. Base arm = the seven markers, the TRADE set, `VP64_SPEED_P5`, `VP64_SPEED_P6`, `VP64_SPEED_P14`.
Beta 8's pin batch (impl-5381a's local `x64-0.1b8-pins-h1` `077dc9808`) carries fresh P5/P6/P14 commits and upstream
#13702 and `ff6b1086f` in `CvAStar.cpp` (+257/-81 against `d9756e73e`), but its open-list code (`GetBest`,
`UpdateOpenNode`, `SiftUpOpenNode`, `SiftDownOpenNode`, `AddToOpen`, `PrNodeIsBetter`) is identical and no hunk
writes a key field (`b8diff_5329.sh`, 2026-12-08).

### 14.2 Why any correct queue is exact here `[C]` (accepted by lead-0562 #37008, 2026-12-08)

- **The order is total.** `PrNodeIsBetter` (`CvAStarNode.h`:361-377) compares total cost, then heuristic, then Y, then
  X, then the stop flag (upstream `2fa32cd4f`, "Make equal-cost pathfinding deterministic", 2026-09-27). Two distinct
  nodes of one finder always differ in (X, Y, stop): one main node per plot (`m_ppaaNodes`), one stop node per plot
  (`m_ppaaPartialMoveNodes`, X/Y set at `CvAStar.cpp`:3976-3977); `m_bIsStopNode` is false after `clear()`
  (`CvAStarNode.cpp`:22) and its only writer is 4156 (true, just before `AddToOpen` at 4158).
- **A node is open at most once.** `AddToOpen` runs for the start node (`ASNC_INITIALADD`), for an untouched node
  (`ASNC_NEWADD`, `m_iTotalCost == -1`, 1093) and for a stop node in `AddStopNodeIfRequired`, at most once per
  expansion (`bHaveStopNodeHere`) of a main node, which is popped once and never reopened (a closed node only gets
  `UpdateDownstreamNodes`, 1082-1088); a stop node's own expansion returns at 4072 (`m_iMoves == 0`).
- **Every key change of an open node is followed by `UpdateOpenNode` before any other heap step.** The only writers of
  `m_iTotalCost` / `m_iKnownCost` / `m_iHeuristicCost` are `NodeAddedToPath` (2627-2636 two-layer, 2952-2961 step
  finder) and the stop node's fill (4141-4152, not yet open). `NodeAddedToPath` reaches an open node only from 1077
  (then `UpdateOpenNode` at 1078) and 1149 (then 1151-1152), and adds to the heap only for `INITIALADD` / `NEWADD`.
  Costs only decrease. No package block (P5, P6, P14, TRADE, the markers) writes a key field.
- **Nothing outside the heap reads positions:** `m_iOpenListIndex` and the order of `m_openNodes` are read only by
  `GetBest`, `UpdateOpenNode`, `SiftUpOpenNode`, `SiftDownOpenNode`, `AddToOpen`, and `Reset` (317, clears every
  entry, order-free).
- Hence every `GetBest` returns the unique minimum of the open set, and the open set at each pop depends only on the
  earlier pops: any correct priority queue with the same comparison pops exactly the same sequence (same
  `m_closedNodes`, same `m_pBest`). There are no ties for the heap's positions to break.
- **The binary-heap variant (fork `ae9ac61d4`, 2026-12-09, lead-0562 #37986) compares by PrNodeIsBetter's order
  itself, as packed copies** `[C]`: `worse()` (`CvAStar.h`:164 at `ae9ac61d4`) compares `(uKey, uTail)`; `uKey` =
  total cost then heuristic, `uTail` (`Tail()`, 76) = Y then X then the stop flag, each signed field with its sign bit
  flipped, so the unsigned order of the pair is PrNodeIsBetter's order for every value of the five fields (T1 over
  extreme costs, T1b over the whole 16-bit coordinate range, 0 failures; in the game the verify build checks every
  compare against `PrNodeIsBetter` itself, `OL.cmp`). Both words are copies of the node's fields, written at the push
  (`Heap2::push`, 115-116) and refreshed at every update (`Heap2::update`, 152-153), which `UpdateOpenNode`
  (`CvAStar.cpp`:655) runs after every key write to an open node (third bullet); the tail's fields do not change while
  a node is open (X, Y fixed per node; the stop flag set before `AddToOpen`, first bullet), and the verify build also
  checks that both words of every compared entry equal the node's own (`OL.cmp`, flags 2, 4, 16, 32). So its pop
  sequence is the stock one by the same argument.

### 14.3 Share (step 1) `[L]` / `[I]`

Census profile on `bc9f5dde3` (inline-expanded; `C:/c5-64bit-work/0562/inline/{G,L}-pgo/folded.txt`,
`census_share.py`), 2026-12-08: **G** `SiftDownOpenNode` 7.07 % inclusive (self 4.08, `PrNodeIsBetter` 2.89 beneath;
under `GetMultiplePaths` 4.63, `GetPlotsInReach` 1.94, `GetPath` 0.50), `SiftUpOpenNode` 0.56 (step finder's
`AddToOpen` 0.48), `GetBest` self 0.16: the open list is **~7.8 % of G**. **L** `SiftDownOpenNode` 1.86 (self 1.22,
compare 0.61), `SiftUpOpenNode` 0.50, `UpdateOpenNode` 0.06: **~2.4 % of L** `[L]`. P14's grade profiles (5326,
`C:/c5-64bit-work/5326/tb-grade/out/profile/*-on-1`) are not inline-expanded: `FindPathWithCurrentConfiguration`'s self
15.97 % G / 10.05 % L holds the heap. Scaled by the callers' inclusive shares to the P14 arm `[I]`: ~6.5 % G, ~2.3 % L.
Removable by the candidate `[I]` (lead's condition 5: `[I]` until a PGO arm's sampled profile confirms it): 40-60 %
of that, G ~2.5-4 %, L ~1-1.4 %, above the 0.3 % floor. **Correction 2026-12-09 (impl-5329, 4th run):** the replay of
the game's recorded searches (14.7, T3) gives the built 4-ary heap no gain (heap-only 1.12 x the stock heap's time) and
the binary heap with the tail in its entry 0.78 x `[I]`: about 22 % of the open list's time, so G ~1.4 %, L ~0.5 % if
the replay's ratio held in the game (was "40-60 %, G ~2.5-4 %, L ~1-1.4 %").

### 14.4 What was built `[C]` (fork `perf/speed-openlist` `1063dec25`, pushed 2026-12-08 21:4x EST after its five clean fast builds; was "local until its first clean build")

`CvAStar.h` +238, `CvAStar.cpp` +244, every line an addition behind `VP64_SPEED_OPENLIST`; `linecheck55.py --base
d9756e73e --define VP64_SPEED_OPENLIST` OK (8 + 2 blocks) and `--base 1ae1b885f --define
VP64_SPEED_P5,VP64_SPEED_P6,VP64_SPEED_P14,VP64_SPEED_OPENLIST` OK (5 files). In the header, between the markers
`VP64 OPENLIST HEAP BEGIN` / `END` (the offline harness compiles that text as it stands): `VP64OpenList::Entry`
(16 bytes: `uKey`, the node), `Key()` (total cost and heuristic, each 32-bit value with its sign bit flipped, total in
the high half: unsigned order = `PrNodeIsBetter`'s order on those two fields, for every 32-bit value; a
`static_assert` holds the fields at 32 bits), `NodePos` (positions in `m_iOpenListIndex`), `NoCheck`, and
`Heap4<TPos, TCheck>`: a 4-ary min-heap (children of i at 4i+1..4i+4) whose compare is the packed keys, and
`PrNodeIsBetter` on the nodes only when the keys are equal; `push`, `pop` (last entry sifted down from the root),
`update` (key refreshed from the node, sift up, else sift down, as the stock `UpdateOpenNode`). Member `m_vp64Open` of
`CvAStar`. In `CvAStar.cpp`: `GetBest`, `UpdateOpenNode`, `AddToOpen` use the heap (the stock code is skipped);
`Reset` clears the heap's nodes and the heap; `DeInit` clears it. `m_openNodes` stays declared and empty.

**Replaced 2026-12-09 by the binary-heap variant, fork `ae9ac61d4` (on `1063dec25`, local until its fast builds pass;
lead-0562 #37986, after 14.7's replay put the 4-ary heap at 1.12 x the stock heap):** `Heap2<TPos, TCheck>` replaces
`Heap4` (not kept beside it): a binary min-heap (children of i at 2i+1, 2i+2: the stock heap's shape, and in the
replay exactly the stock heap's number of compares) of 24-byte entries `uKey`, `uTail`, the node (14.2's last bullet);
`bestChild` is one compare. The verify build's `OL.cmp` also checks both entries' tails; the `OL.tail` row now counts
the compares the packed tails decide (no node read). Everything else (defines, rows, members, the `.cpp` call sites) is
unchanged. `linecheck55.py --base d9756e73e --define VP64_SPEED_OPENLIST` OK (8 + 2 blocks) and `--base 1ae1b885f
--define VP64_SPEED_P5,VP64_SPEED_P6,VP64_SPEED_P14,VP64_SPEED_OPENLIST` OK (5 files). Builds: `gap4_5329.sh` into
`C:/c5-64bit-work/5329/v2` (14.7). The 4-ary prototype's numbers above and in 14.7 stay as its record.

### 14.5 Statics and globals added, with the two-thread answer `[C]` (lead's condition 4)

- **Product build: none.** The heap storage is a member of each finder object (`m_vp64Open`, a `std::vector` of
  16-byte entries); the rest are functions. The finder objects are the three of `CvGlobals` (`CvGlobals.cpp`:3549-3551):
  `m_pathFinder` (the game-core thread's unit path finder), `m_interfacePathFinder` (the ui thread's: `GetPathFinder()`
  picks by `IsGameCoreThread()`, 3691-3695) and `m_stepFinder` (one object for both threads, `GetStepFinder()`,
  3697-3700). The heap lives exactly where the stock `m_openNodes` lives, in the same object, read and written by the
  same calls, so the package adds no sharing: the ui thread's unit searches use their own object; the step finder's
  sharing is the stock one, unchanged. Live across a Lua hook raise: the heap is live only inside one search, as
  `m_openNodes` is. Memory: the product build fills `m_vp64Open` (16 bytes an entry, capacity kept between searches)
  instead of `m_openNodes` (8 bytes an entry, now empty): +8 bytes per entry of each finder's largest open list
  (some KB to tens of KB per finder `[I]`; the verify build's counts give the largest list, 14.7).
- **Verify build** adds `VP64SpeedVerify.h`'s logger statics (as every package), a per-finder `VerifyCheck` and
  `SidePos` (one int per node of the finder, 2 x columns x rows) inside `m_vp64Open`, and the read-only table of the
  `OL.max.*` row names. **With `_MEASURE`**: `s_kVP64OLLock` (an SRW lock), `s_pVP64OLFile`, `s_iVP64OLBytes`,
  `s_bVP64OLOpened`, shared by every finder and both threads and touched only under the lock, at a search's end
  (`Reset` of the next search, no hook raise inside); each finder buffers its own search's records in its
  `VerifyCheck`.

### 14.6 Defines, counters, negative controls

`VP64_SPEED_OPENLIST`; `_VERIFY` runs and plays the stock heap, the new heap runs beside it with its positions in the
side table (the stock heap keeps `m_iOpenListIndex`) and is checked: `OL.pop` (every pop: the node the stock pop
takes, compared before it), `OL.cmp` (every compare inside the new heap: the packed answer equals `PrNodeIsBetter`'s,
and both entries' cached keys equal their nodes' current keys), `OL.distinct` (every compare: the two nodes are
different objects and not equal under the order: the claim 14.2 rests on, lead's condition 2), `OL.size` (each
search's end: both heaps hold as many nodes). Counts: `OL.push`, `OL.dec` (updates), `OL.keytie` (pops whose
(total, heuristic) equals the runner-up's, lead's condition 1), `OL.tail` (compares the packed keys leave to the
tail), `OL.max.le16` .. `OL.max.gt4096` (searches by their largest open list), `OL.search.unit` / `OL.search.other`
(searches by cost function: coverage; there is no guard, every search uses the heap). `_MEASURE=<MB>` (verify only):
every 16th search's operations (`'S'` search, `'P'` push, `'U'` update, `'O'` pop; node, total, heuristic; 16 bytes
each) to `VP64OpenListOps-<pid>.bin` in `VP64_SPEED_DIR`, at most `<MB>` MB a process. `_SPOIL=n` (with verify): the
n-th check of each checked row reported wrong. `_SPOIL_EVERY=n` (without verify): every n-th pop returns the runner-up
(the root's best child is swapped to the root first; the best node rises back, the heap stays valid). Arms
(`fastbuilds_5329.sh`): `p14` (base: markers, TRADE set, P5, P6, P14), `on`, `verify` (`_MEASURE=32`), `spoil`
(`=1000`), `spoilevery` (`=1`).

### 14.7 Checks (filled as they run)

- **Offline harness `[C]`, 2026-12-08 17:5x-18:0x EST, workstation, under a minute each run**
  (`perf/evidence/0562/5329/olharness/`, `build_run.py --fork C:/c5-64bit-work/5329/fork --out
  C:/c5-64bit-work/5329/olh [--synth N] [recorded files]`; lead's condition 3): it compiles the header's heap block and
  the fork's `PrNodeIsBetter` as they stand. T1: 921,600 ordered pairs of 960 nodes (totals and heuristics INT_MIN,
  INT_MIN+1, -1e9, -65536, -1, 0, 1, 2, 119, 120, 65535, 65536, 1e9, INT_MAX-1, INT_MAX; ties on every field; both
  stop flags): the packed compare equals `PrNodeIsBetter` on every pair, and no distinct pair compares equal. T2: 3,000
  seeded random searches (INITIALADD first, pushes, stop nodes of popped plots with their plot's heuristic, cost
  changes up and down at the root (60,495), at a leaf (61,150) and anywhere, pops, a final drain): 202,583 pops, each
  the same node from the package heap, the stock algorithm and a brute-force minimum. **PASS, 0 failures in 2.1 M
  checks.** T3 replays recorded files (none yet; see the verify job).
- **Synthetic timing guide `[I]`, not game data** (2,000 A* searches on a 128 x 80 hex grid, half with a destination,
  half reach-like with heuristic 0; open lists up to 405; workstation under load, 5-7 rounds): heap-only time of the
  package heap 0.75-0.94 of the stock heap's (two runs), the tail decides 11.3 % of compares, 47.7 % of pops tie the
  runner-up's key. Small, cache-resident lists favour the stock heap's pointer reads; the game's lists and the oldpc
  pair decide. An experiment with the tail in a 24-byte entry (no node read in any compare): 0.84 (binary) and 0.90
  (4-ary) in the same run; kept in the harness only.
- **Fast builds `[C]`, workstation, 2026-12-08** (`fastbuilds_5329.sh`, fork `1063dec25`, pushed 21:4x as
  `perf/speed-openlist`; every arm the 14 base defines, config fast, `perf/speedkit/kitbuild.py`, each repeatable: no
  time stamp in any link input): syncheck PASS (12 one-file compiles); `p14` ce43d239..., `on` fec2272b..., `verify`
  9f9f95db..., `spoil` 79f8a7b4..., `spoilevery` eb517d7e... (all rc 0, 110-135 s of kitbuild each on C:). Warning
  compare (`warncmp.py`): every arm has the same 86 warning sites as `p14`. Trap seen: `p14` was built after main's
  `deps/dll.lock` moved to beta 8's h2 pin, so its record says lock 22a12e2bc and the other four 077dc9808; the source
  fingerprint (52aeab10..., 502 files of 1063dec25), describe string, flags and toolchain are equal, so the difference
  is in the record only `[I]`. Next: the laptop identity + verify job (G, L, S, V300), after beta 8's cut.
- **Laptop identity + verify job `[L]`, 2026-12-09** (`submit5329.py --host laptop --grant 37708 --name "5329 GLSV"
  --expect-min 60 -- --games G,L,S,V300`; MC GO #37705, MC-B TB_GRANT #37708; inputs `inputs.json`, check-staged PASS;
  functional, one run an arm, never timed). Games: G `VP55-HUGE_0350-B` 350-355, L `HI-0771-LC21B55-T200` 200-212
  (memAfter10MB, report only), S the Standard fixed-seed spec 0-50, each with arms p14, on, verify, spoil, spoilevery;
  V300 the same spec 0-300, p14 and verify. Pass rules (`job5329.py`): on/verify/spoil IDENTICAL to p14 (statscmp of
  every stats.db table), verify 0 differences with checks > 0 in OL.pop/cmp/distinct/size, spoil caught in each of the
  four rows on its own, spoilevery DIFFERENT. Job **`20261209-213840-accc`**, 21:40-22:07 EST (G 226 s, L 272 s, S
  91 s, V300 1024 s), inner exit 0, no "refused"; **job5329: PASS** (`judge.txt`, fetched to
  `C:/c5-64bit-work/5329/tb-glsv`). Verdicts: G (15 tables, 56,752 rows), L (16, 78,158), S (16, 20,249): on, verify,
  spoil IDENTICAL to p14, spoilevery DIFFERENT (G 56,485, L 78,290, S 19,384 rows); V300 verify IDENTICAL (16 tables,
  1,012,228 rows). Verify 0 differences in every checked row; spoil 1 spoil and 1 difference in each of OL.pop, OL.cmp,
  OL.distinct, OL.size in every game. Job-wide checks: OL.pop 157,406,181, OL.cmp and OL.distinct 1,686,186,169,
  OL.size 1,345,568. L memAfter10MB (one run an arm, report only): p14 242.3, on 240.0 MB (-2.3 MB, -0.95 %, noise
  level for n = 1).

  | game | searches | pushes | pops | updates | keytie (of pops) | compares | tail (of compares) | max <=16 / <=64 / <=256 / <=1024 / more | unit / other |
  |---|---|---|---|---|---|---|---|---|---|
  | G 350-355 | 55,557 | 16,381,053 | 15,924,298 | 478,536 | 11,546,598 (72.5 %) | 193,740,366 | 65,966,483 (34.0 %) | 29,519 / 18,624 / 7,375 / 39 / 0 | 21,650 / 33,907 |
  | L 200-212 | 118,024 | 13,050,844 | 12,740,699 | 742,558 | 7,293,221 (57.2 %) | 128,975,625 | 31,465,878 (24.4 %) | 81,684 / 32,629 / 3,687 / 24 / 0 | 71,769 / 46,255 |
  | S 0-50 | 74,425 | 2,121,084 | 2,096,193 | 114,286 | 1,161,827 (55.4 %) | 19,985,715 | 4,496,408 (22.5 %) | 68,239 / 5,897 / 276 / 13 / 0 | 19,514 / 54,911 |
  | V300 0-300 | 1,097,562 | 132,206,333 | 126,644,991 | 5,373,353 | 79,972,023 (63.1 %) | 1,343,484,463 | 394,164,597 (29.3 %) | 695,684 / 352,981 / 48,870 / 27 / 0 | 579,913 / 517,649 |

  No search's open list passed 1,024 entries in any game, so 14.5's memory line is at most +8 bytes x 1,024 = 8 KB
  per finder `[L]`. About 12 (G) and 10 (L) heap compares a pop; updates are 3-6 % of pushes.
- **T3 replay of the recorded searches `[C]` / timing guide `[I]`, 2026-12-09 22:1x EST, workstation, under a minute**
  (`build_run.py --fork C:/c5-64bit-work/5329/fork --out C:/c5-64bit-work/5329/olh` on the four
  `VP64OpenListOps-*.bin` of the job, every 16th search of each verify run): 30,613 searches (14,608 unit), 2,999,876
  pushes, 2,891,239 pops, 140,933 updates, largest list 328 (searches by largest list: <=16 23,056, <=64 6,680, <=256
  872, <=1024 5). **13,686,378 checks, 0 failures: PASS** (every recorded pop is the same node from the package heap,
  the stock algorithm and the brute-force minimum). Compares: package heap 31,160,374 (26.44 % decided by the tail,
  which reads the nodes), stock 27,762,831; 61.81 % of pops tie the runner-up's key. **Timing guide (best of 5):
  heap-only package 4-ary 0.1928 s vs stock 0.1723 s, ratio 1.120: the prototype is SLOWER than the stock heap on the
  game's real lists**; the harness's experiments: binary heap with the tail in the entry (24 bytes, no node read in any
  compare) ratio 0.776, 4-ary with the tail in the entry 0.847. Why: the game's lists are small (75 % of searches stay
  at 16 entries or fewer), so the 4-ary heap's shallower tree does not pay for its 12 % more compares, and a quarter of
  compares tie on the packed key and then read both nodes. The synthetic guide above (0.75-0.94) had larger lists and
  fewer ties; it is superseded by this replay for the variant choice `[I]`. The stand-in nodes are not the game's
  memory layout: the oldpc pair decides.
- **Harness on the binary-heap variant (fork working tree = `ae9ac61d4`) `[C]` / timing `[I]`, 2026-12-09 22:1x EST,
  workstation, each run under a minute** (`build_run.py --fork C:/c5-64bit-work/5329/fork --out
  C:/c5-64bit-work/5329/olh2 --reps 7 <one recorded file>`, then `olh2/olharness.exe --reps 7 <file>` for the
  others; timing now the median of 7 rounds, lead's condition 3, with the rounds' range). T1 921,600 pairs and T1b
  114,244 pairs (338 nodes with equal keys: X and Y over -32768 .. 32767, both stop flags) and T2 (3,000 searches,
  203,990 pops; the package heap makes exactly the stock heap's 1,186,507 compares) PASS in every run. T3 per recorded
  set, 0 failures each:

  | set | searches | pops | checks | compares package = stock | decided by the tail | keytie | heap-only ratio, median (range) | same entries 4-ary |
  |---|---|---|---|---|---|---|---|---|
  | G | 3,491 | 969,832 | 5,265,904 | 10,567,725 | 29.34 % | 72.52 % | **0.774** (0.714-0.809) | 0.895 |
  | L | 7,382 | 807,156 | 4,777,876 | 7,380,863 | 21.36 % | 56.74 % | **0.802** (0.784-0.805) | 0.868 |
  | S | 4,652 | 125,736 | 2,733,616 | 1,093,018 | 18.87 % | 55.47 % | 0.790 (0.779-0.796) | 0.870 |
  | V300 | 15,088 | 988,515 | 5,321,953 | 8,721,225 | 18.77 % | 56.26 % | 0.772 (0.761-0.853) | 1.116 |

  Below the lead's 0.9 bar on G and L, so the variant goes on (condition 3). Removable in the game `[I]` if the ratio
  held: about 22 % of the open list's ~6.5 % (G) / ~2.3 % (L) on the P14 arm, G ~1.4 %, L ~0.5 %; the oldpc pair and
  grade A decide. Next: GAP (`gap4_5329.sh`: syncheck, five fast builds into `v2`, warncmp) and one laptop identity +
  verify job of the variant (the 4-ary job's rules), both by REQUEST; then the PGO phase (`lto_turn_5329.sh A|B`,
  `pgo5329.py`, `tjob5329.py`, the base arm adopted).
- **Variant GAP `[C]`, workstation, 2026-12-09 from 23:29 EST** (MC GO #37997/#38004, GAP START #38018;
  `gap4_5329.sh 37997`: syncheck, five fast builds of `ae9ac61d4` into `C:/c5-64bit-work/5329/v2`, warncmp), END
  #38028 at 23:38, exit 0: syncheck 12 one-file compiles, 0 failed; fast builds (14 base defines as before, config fast,
  each repeatable: no time stamp in 187 link inputs, 75-86 s of kitbuild each) `p14` d1c4dc27..., `on` 302dac21...,
  `verify` 54aeed81..., `spoil` 8e532a4f..., `spoilevery` d2650446...; warncmp: every arm p14's 86 warning sites. Fork
  `perf/speed-openlist` pushed to **`ae9ac61d4`** after the privacy grep (identity status 0; the 2 private-term hits
  are the two commits' noreply author lines; the 7 id-like hits are the code's `ticket 5329` comments, none in a
  commit message: `idhits_5329.sh`). C: then stood at 42 GB: the 4-ary trees and old scratch on C: were removed (MC
  #38029, `clean_c_5329.sh`, 42 -> 45 GB); further build output goes to F:.
- **Variant laptop identity + verify job `[L]`** (MC-B TB_GRANT #37991; `C5329_OUT=C:/c5-64bit-work/5329/v2
  inputs5329.py write`, then `submit5329.py --host laptop --grant 37991 --name "5329 GLSV v2" --expect-min 35 --
  --games G,L,S,V300`; the 4-ary job's pass rules): job **`20261209-234118-01ba`**, 23:43-00:09 EST (G 219 s, L 268
  s, S 86 s, V300 1010 s), inner exit 0, no "refused"; **job5329: PASS** (fetched to
  `C:/c5-64bit-work/5329/tb-glsv2`). G, L, S: on, verify, spoil IDENTICAL to p14 (the same table and row counts as the
  4-ary job), spoilevery DIFFERENT; V300 verify IDENTICAL (1,012,228 rows); verify 0 differences in every row; spoil
  caught in each of OL.pop, OL.cmp, OL.distinct, OL.size. Pushes, pops, updates, key ties and list sizes equal the 4-ary
  job's to the unit (the game is the same); compares fall to the binary layout's: G 173,633,289 (4-ary 193,740,366,
  -10.4 %), L 114,330,924 (128,975,625), S 17,788,827, V300 1,190,551,696 (1,343,484,463); decided by the packed tail
  (no node read): G 51,279,191 (29.5 %), L 25,287,406 (22.1 %), V300 314,107,073 (26.4 %). L memAfter10MB (n = 1,
  report only): p14 241.2, on 242.2 MB (+1.0 MB, +0.41 %; the 4-ary job had -2.3 MB: noise at n = 1). T3 replay of
  this job's four recordings by the variant's harness (`olh2/olharness.exe --reps 7`, 2026-12-10 00:1x EST): 30,613
  searches (the same as the 4-ary job's), 11,030,125 checks, 0 failures; package compares = stock compares
  (27,762,831); heap-only median 0.818 x stock `[I]` (rounds 0.732-1.225: the workstation was busy). Next: the PGO
  phase by REQUEST after beta 8's installers are handed over (MC #37997).
- **PGO phase, LTO turn A `[C]`, workstation, 2026-12-10 02:09-02:27 EST** (MC GO #38146, order #38171, OWNER DONE
  #38174; LTO START #38179, END #38200; `bash perf/evidence/0562/5329/lto_turn_5329.sh A`; trees on F:, C: 59 GB and F:
  98 GB free at the start). (1) Define-off by the control route (`perf/evidence/0562/5326/defineoff_control.py
  --markers`, repo `C:/c5-64bit-work/5329/r0960` at 0a1cffe5f, lock bc9f5dde3, epoch 1795654662; CL = the 7 markers +
  TRADE, TR4, TR7, TR8 + P5 + P6 + P14 for both links, VP64_SPEED_OPENLIST undefined): `perf/speed-openlist`
  `ae9ac61d4` DLL 17287144... vs the control `perf/speed-p14` `d9756e73e` DLL a6db9ed5... (both 16,712,192 B, links
  291 s and 266 s): **IDENTICAL-EXCEPT-BUILD-ID** (only the PE and debug time stamps and the PDB GUID differ; the
  check sum is equal). DLLs and PDBs kept in `F:/c5-64bit-work/5329/defineoff-m/keep/{dll,dll-pin}`, trees deleted.
  (2) PGO instr link of `on` (`pgo5329.py build on instr`, `ae9ac61d4` + VP64_SPEED_OPENLIST, describe
  0.1b5h3-47-gae9ac61d4c+speed, config pgo-instr) rc 0 in 356 s: DLL **77DB81E1...**, PDB 211B1B2D...; `check instr`
  OK: toolchain equal to the adopted base arm's (clang-cl / LLD 19.1.7, MSVC 14.43.34808, SDK 10.0.26100.0, lock
  bc9f5dde3). Turn exit 0.
- **PGO training `[L]`, laptop, 2026-12-10 from 02:28 EST** (MC-B TB_GRANT #38141; TESTBED START #38206/#38207;
  `pgo5329.py inputs train` then `pgo5329.py submit train --host laptop --grant 38141 --name "5329 train" --expect-min
  10 -- --mode train`, functional, one run each of G 350-355, L 200-210, S 0-50 on the instr DLL): job
  **`20261210-022818-2569`**, 02:30-02:31 EST on the laptop, exit 0, no "refused", tjob5329 train PASS (G 6.31 s/turn,
  L 3.60, S 0.20 instrumented; raws G 11,602,928, L 11,599,408, S 11,570,048 B); END #38214/#38215; fetched with
  `tb.py --host laptop fetch <job> --out C:/c5-64bit-work/5329/tb-train --include "*.profraw"`. Merge (`pgo5329.py
  merge on --job-dir C:/c5-64bit-work/5329/tb-train`): `F:/c5-64bit-work/5329/pgo/profile-ol/vp64-5329-on.profdata`
  11,260,112 B, sha256 **22c4e867...**, 47,492 functions, maximum function count 1,331,042,769 (record `merge.json`
  beside it).
- **PGO release link, LTO turn B `[C]`, workstation, 2026-12-10 02:48-02:55 EST** (after impl-5330's W1 END #38233, MC
  order #38171; LTO START #38235, END #38255; `lto_turn_5329.sh B`): `pgo5329.py build on rel` (release-pgo,
  `--profile F:/c5-64bit-work/5329/pgo/profile-ol/vp64-5329-on.profdata --profile-unlocked`) rc 0 in 395 s: DLL
  **2EF364EC...**, PDB 6773A833... (`F:/c5-64bit-work/5329/pgo/rel-ol/dll`); `check rel` OK beside the adopted pin
  arm (9E06EB56..., its own profile b41429e8...): the same 14 base defines plus VP64_SPEED_OPENLIST on `on`, toolchain
  and lock equal.
- **D178 dev pair `[L]`, oldpc quiet** (MC-B TB_GRANT #38217; tb.py status: oldpc empty; RTSS not running by
  `ssh oldpc "powershell -NoProfile -Command -" < C:/c5-64bit-work/5329/scr/rtss.ps1`; START #38260/#38261;
  `pgo5329.py submit time --host oldpc --quiet --grant 38217 --name "5329 pair" --expect-min 6 -- --mode pair`, 3 runs
  an arm interleaved, G 351-355, L 201-210): job **`20261210-025553-3704`**, 02:57-03:02 EST, exit 0, no "refused",
  tjob5329 pair PASS (`bash perf/evidence/0562/5329/post5329.sh C:/c5-64bit-work/5329/tb-pair pair`,
  `perf/evidence/0562/5329/pair-results/`): G 351-355 on 2.997 vs pin 3.053 s/turn, **-1.86 %** (95 % CI [-0.140,
  +0.027] s, not significant at n=3; pin cv 1.23 %, on 0.85 %); L 201-210 on 1.871 vs pin 1.866 s/turn, **+0.28 %**
  (CI [-0.030, +0.041] s, not significant; detectable ~0.023 s). on vs pin IDENTICAL (G 15 tables, L 16 tables 71,437
  rows). Peak working set equal (G 214, L 187 MB). Quiet record: alone, no other jobs, 0 windows over bound,
  disturbed_by empty; `undisturbed` false only from the logged-on session (D74; foreign cores mean 0.106, max 0.346).
  Stop rule (#36300): G's point estimate is above 0.3 % faster, so ONE grade A series runs (END #38267/#38268).
- **D24 and memory `[L]`, laptop** (MC-B TB_GRANT #38218; START #38264/#38265; `pgo5329.py submit d24 --host laptop
  --grant 38218 --name "5329 d24mem" --expect-min 35 -- --mode d24mem --jobs 1`, beside impl-5330's L1 job on the
  laptop): job **`20261210-025759-4233`**, 03:00-03:04 EST, exit 1. **D24 NOT measured**: every run_d10 run was
  refused at 03:00:35 by the laptop's commit floor ("free commit 8.0 GB is below the floor of 8 GB for a heavy start
  (bug 0089 ...)"), with impl-5330's L1 job running beside it; reported verbatim (#38283), not re-run (grant rule).
  Lesson: a D24 job on the laptop needs the laptop to itself (P14's d24mem ran alone there). Memory after 10 turns
  (L 201-212, 3 runs an arm): pin 244.8 / 245.0 / 240.9 (mean 243.6) MB, on 242.9 / 244.7 / 241.0 (mean 242.9) MB,
  **on - pin -0.7 MB (-0.29 %)** PASS, **taken beside impl-5330's L1 job** (MC-B #38269/#38287: it stands, so
  marked); on vs pin IDENTICAL (16 tables, 78,158 rows). END #38281/#38282. The d24mem submit broke MC-B's
  one-laptop-job rule (#38248, passed on as #38249, which this worker had not read: no ticketq wait was running).
- **D24 `[L]`, laptop alone** (MC-B TB_GRANT #38287; START #38288-#38290; tb.py status: no running job; `pgo5329.py
  submit d24 --host laptop --grant 38287 --name "5329 d24" --expect-min 20 -- --mode d24 --jobs 1`): job
  `20261210-030959-aa33`, 03:11:44-03:11:52 EST, exit 1: the launch gate REFUSED run_d10 ("free commit 7.8 GB is below
  the floor of 8 GB for a heavy start"): impl-5330's L2 job (submitted 03:07:36) ran on the laptop, which the 03:09
  `tb.py status` look did not show. Not re-run (END #38298/#38299; reported #38301). **D24 still not measured**; it
  needs the laptop alone (after L2's END, a new MC-B grant). Lesson `[L]`: on the laptop (16 GB) one headless VP game
  job leaves under 8 GB free commit, so ANY second heavy job there is refused by the commit floor.
- **D24 `[L]`, laptop alone, third try** (MC-B TB_GRANT #38302, after impl-5330's L2 END #38328/#38329; START
  #38331-#38334): job **`20261210-033657-624f`**, 03:38-03:55 EST, exit 1, report FAIL, but only from refusals: tiny
  and standard **part 1 writer identity PASS, part 2 behaviour identity PASS, part 3 cross-load gates identical**
  (x64 continues x86-T25 vs owner 16 tables 28,177 rows, x86 continues x64-T25 28,179; standard T50 344,548 / 343,781
  rows). The 8 round-trip resave hops (x86/x64 resave of a resave, T25/T100 tiny, T50/T200 standard) were all REFUSED
  at 03:55:09 by the commit floor ("free commit 8.0 GB is below the floor of 8 GB for a heavy start") with nothing
  else on the laptop. Reported verbatim (#38366), not re-run; END #38363-#38365; MC-B decides the rest. Reading `[I]`:
  the laptop's free commit sits at the 8 GB floor late in a run_d10 series even alone (P14's d24mem passed there on
  2026-12-08), so the round-trip hops are a machine-capacity question, not the package's.
- **D24 `[L]`, oldpc, fourth try** (MC-B TB_GRANT #38368: "D24 is a gate, so it runs whole"; START #38371/#38373; the
  d24 mode uses the host's `TESTBED_C5H` kit, present on oldpc): job `20261210-035805-bac9`, 03:59:26-03:59:32 EST,
  exit 1: run_d10's launch gate refused at once ("free commit 6.7 GB is below the floor of 8 GB"), oldpc otherwise
  idle. END #38376/#38377, reported #38378. (MC-B's round-trip-only grant #38379 was not used: run_d10 has no part
  selection and the hops need the earlier run's resaves.)
- **D24 `[L]`, workstation, the gate run** (MC #38390, option (c): one whole headless D24 on the workstation, no memory
  override; `bash perf/evidence/0562/5329/d24ws_5329.sh 38390`: desk_slots GAP CLEAR, GAP START #38395, run_d10 inside
  `quietlock.py run`, `--games tiny,standard --allow-subset --jobs 1`, C5_RELEASE=Release-5.5, the on DLL 2EF364EC in
  the pin's server layout ee255619, x86 = i0-vp55 536ab00f1 24BD72DF): 04:08:35-04:26:39 EST, rc 0, no "refused",
  **D24 PASS: tiny and standard part 1 writer / part 2 behaviour / part 3 cross-load pass/pass/pass** (1064 s / 1083
  s); GAP END #38420. Report `perf/evidence/0562/5329/d24-results/report.txt` (`report.json`). The report's "locks"
  line names the worktree's main lock (22a12e2bc) and D18 x64 "None" (the workstation's fork checkout lacks
  ae9ac61d4): both are records of the tool's surroundings, not inputs of the DLLs tested `[I]`.
- **Verdict, updated 2026-12-10 04:2x EST `[L]`:** exact, D24 PASS, memory -0.29 %, grade A G -1.81 % and L -0.64 %
  (both significant). The package is complete; the define stays OFF in product builds until the MC's word.
- **Grade A `[L]`, oldpc quiet** (MC-B TB_GRANT #38217 (b); START #38270/#38271; tb.py status oldpc empty, RTSS not
  running; `pgo5329.py submit time --host oldpc --quiet --grant 38217 --name "5329 grade" --expect-min 25 -- --mode
  grade`, 12 runs an arm, one sampled run an arm per game): job **`20261210-030424-4050`**, 03:06-03:25 EST, exit 0,
  no "refused", tjob5329 grade PASS (`post5329.sh <fetched> grade`, `window5326.py`;
  `perf/evidence/0562/5329/grade-results/`): **G 351-355 on 2.989 vs pin 3.044 s/turn, -1.81 %, 95 % CI [-0.0747,
  -0.0355] s, significant** (detectable ~0.026 s; cv pin 0.89 %, on 0.56 %); **L 201-210 on 1.857 vs pin 1.869
  s/turn, -0.64 %, CI [-0.0187, -0.0053] s, significant** (detectable ~0.009 s; cv 0.49 / 0.31 %). Quiet record: alone,
  no other jobs, ONE window over bound, which overlaps only G's first pin and on runs: without them (n = 11 an arm) G
  -1.73 %, CI [-0.0738, -0.0316] s, significant; L has no overlapping run. on vs pin IDENTICAL (G 15 tables, L 16
  tables 71,437 rows). Memory per turn equal within the runs' spread (peak private G 278.0 vs 277.9 MB, L 246.7 vs
  248.8 MB). END #38318/#38319.
- **Sampled profile delta `[L]`** (one sampled run an arm, 3,027-4,201 walks; `grade-results/delta-G.txt`,
  `delta-L.txt`): L `CvAStar::FindPathWithCurrentConfiguration` self 7.09 -> 6.25 G cycles (-0.84 G, -1.31 % of the
  base's 63.98 G), inclusive 14.33 -> 13.49; `GetPlotsInReach` inclusive 7.63 -> 6.69. G
  `FindPathWithCurrentConfiguration` inclusive 15.85 -> 15.62 (-0.23 G), `GetPlotsInReach` 6.77 -> 6.15, `PathCost`
  self 2.50 -> 1.64. Reading `[I]`: the heap is inlined into `FindPathWithCurrentConfiguration` in both PGO arms, so
  its self time is where the open list shows; L's -0.84 G there is in line with the replay's ~20 % cut of the open
  list's ~6 % share at L. One sampled run an arm cannot pin G's -1.8 % to single functions (sampling error ~0.7-0.9 %
  of the total at these walk counts; the two arms' PGO layouts differ: rows such as `ContinueMission` move between
  inlined and not). The timing is the measured result.
- **Verdict `[L]` (2026-12-10 03:3x EST):** exact (identity G/L/S, V300 verify 0 differences, define-off
  IDENTICAL-EXCEPT-BUILD-ID, grade A identical), memory -0.29 % (beside another job), grade A G -1.81 % and L -0.64 %,
  both significant, above the 0.3 % value floor in both. D24: PASS on the workstation (below; was "not measured yet"
  at 03:3x).

## 15. 5330: the close on the shipped pin

Written 2026-12-10 01:5x-02:2x EST by impl-5330 (account B, branch `w-5330`): the re-scope (step 1 of
`perf/evidence/0562/briefs/w-5330.md`), for lead-0562's review; accepted as the route by lead-0562 #38164 (02:01,
decisions in 15.5, 15.6 and 15.7). Nothing was built or run for it. The fork reads were
read-only `git log` calls in the beta 8 take's clone (`perf/evidence/0562/5330/forklog_5330.sh`). Section 14 is kept
for 5329's open list (on its own branch).

### 15.1 What changed since the ticket (2026-12-06)

The ticket was written for an umbrella define `VP64_SPEED_0562` over a pin without the packages. Since then the two pin
batches took every accepted package **default on** `[C, deps/dll.lock comments "Re-pinned by ticket 5277", "... 5381
step 0", "... 5381's second run"]`. The shipped x64 pin is **22a12e2bc** (`x64-0.1b8-pins-h2`, beta 8, VP 5.5.1).
`tools/x64-dll/build.py` MARKER_DEFINES (`build.py`:687-706) gives every package's define when its marker header is
in the source. The PGO profile shipped with the pin is 077dc9808's (273a25dc, not retrained; 1 of 30,168 functions
unmatched in the take's link). So the close no longer asks whether the set may go on. It asks whether the set, as
shipped, plays the same games as the same source without it, and what it buys together. Every check below compares
the shipped source with all 0562 speed defines on against the same source with them off.

### 15.2 The packages in the shipped pin

| Ticket | Package | Fork package commit (source) | Pin commit carrying it | Define (marker header) | Default | Grade A (own arms, PGO; section) | Left to the close |
|---|---|---|---|---|---|---|---|
| 5320 | TRADE (TR3, TR4, TR7, TR8) | 1ae1b885f | acf43168a (5277, on bc9f5dde3; under 22a12e2bc) | `VP64_SPEED_TRADE` + `_TR4`, `_TR7`, `_TR8` (`VP64SpeedTrade.h`) | on | G -11.10 %, L -3.05 % (speedup-trade.md 5.7) | nothing of its own; its checks ran on bc9f5dde3, not on the 5.5.1 base |
| 5323 | P4 tactical analysis map | ab766767e | b2690b0e1 (5277) | `VP64_SPEED_P4` (`VP64SpeedP4.h`) | on | G -3.17 %, L -8.18 % (8.6) | V300, 43-civ, client |
| 5321/5362 | P3 tactical AI (TA14, MB2, A5, MB1, TA2) | 1ae1b885f..4df231818 | 70392d111 (5381; A5 adapted to upstream #13674) | `VP64_SPEED_P3` (`VP64SpeedP3.h`); TA11, TA17 behind their own defines, OFF | on | G -1.91 %, L -3.72 % without TA11/TA17 (speedup-p3-tactical.md) | client |
| 5322 | P5 path finder quick items | 1ae1b885f..d627ef1f6 | b5e4cfc09 (5381) | `VP64_SPEED_P5` (`VP64SpeedP5.h`) | on | G -6.02 %, L -5.01 % (10.10) | 43-civ, client |
| 5325 | P6 path finder kept values (needs P5) | d627ef1f6..8c7dbbf06 | ac643a330 (5381) | `VP64_SPEED_P6` (`VP64SpeedP6.h`) | on | G -5.22 %, L -3.52 % (11.6) | 43-civ, client (11.7) |
| 5324 | P7 homeland, builder, military | 0851c492b | 2b2af40f4 (5381; MI1's two `#if` lines adapted to upstream #13710, 9.7) | `VP64_SPEED_P7` (`VP64SpeedP7.h`) | on | G -2.13 %, L -0.98 % (9.5) | V300, 43-civ, client (9.6) |
| 5327 | P11 city-state bonus passes (DI1) | dd834e00e | bf8a96627 (5381) | `VP64_SPEED_P11` (`VP64SpeedP11.h`) | on | G -1.44 %, L -1.07 % (12.4) | 43-civ, client |
| 5328 | PO1 policy choice counts | 06d0ed3aa | 811a81a60 (5381) | `VP64_SPEED_PO1` (0964's `VP64SpeedPolicy.h` row; needs `VP64_SPEED_POLICY`) | on | G -1.21 %, L -0.14 % n.s. (3.8; turn-time-0964.md 8) | 43-civ, client |
| 5326 | P14 PF5 + PF7 | 8c7dbbf06..d9756e73e | dd6e432f0 (5381) | `VP64_SPEED_P14` (`VP64SpeedP14.h`) | on | G -0.25 % n.s., L -1.50 % (13.6) | 43-civ, client |
| 5331 | VS7 | - | - | - | - | measured only, not built | - |
| 5329 | open list (idea, p1) | `perf/speed-openlist` | - (beta 9 pin batch) | `VP64_SPEED_OPENLIST` | - | its own (5329's section) | not in the close; beta 9 pin batch (MC #38428, relayed by lead-0562 #38431, 2026-12-10) |

`[C]` The pin commits come from `git log --reverse ef800f36b..22a12e2bc` and `bc9f5dde3..b2690b0e1` in the take's
clone. The #line commits 249aac2a2, 434786df9, 9181cb884 and 077dc9808 sit between them. 22a12e2bc itself is 5386's
CvTeam fix. "V300" is the Standard fixed-seed game 0-300 in verify mode. TRADE, P3, P5, P6, P11, PO1 and P14 ran it;
P4 and P7 did not `[C, grep of the sections]`. The 43-civ variant ran only for TRADE and P3, and the windowed client
only for TRADE. Each grade A figure is against its own base, and the path finder ones are stacked, so they do not add
up `[I]`.

### 15.3 The two arms, and why no umbrella define

- **on** = 22a12e2bc with every MARKER_DEFINES define (19 defines; the product). **off** = the same source with the
  nine 0562 packages' defines off (TRADE's four, P4, P3, P5, P6, P7, P11, PO1, P14). The seven defines of the earlier,
  non-0562 rows stay on: `VP64_HIDDEN_EMBARK`, `VP64_SPEED_DANGER`, `VP64_SPEED_DANGER_DG7`,
  `VP64_DEFER_AI_DIPLOMACY`, `VP64_SPEED_SMALLHEAP`, `VP64_SPEED_POLICY` and `VP64_SPEED_MISSIONARY`.
- **build.py has no per-package switch** `[C, tools/x64-dll/build.py:685-723]`. `VP64_MARKER_DEFINES=0` turns ALL
  marker defines off, and a row is chosen only by whether its header is present. PO1 shares a row (and a header) with
  0964's POLICY, so even a header-based switch could not separate it.
- **The route that does it without any code change** is `perf/speedkit/build_as_pin.py`, with each arm's define list
  in `CL`. It sets `VP64_MARKER_DEFINES=0` (`build_as_pin.py`:74-77) and takes the defines from the `CL` environment
  variable (:18-20); `--describe pin` gives both arms the pin's version string. Every package's define-off control and
  PGO arms were built this way (5326's `defineoff_control.py --define`). No package header `#define`s a package define.
  The only cross-package guards are two `#error`s: PO1 without POLICY, and PO1_SPOIL without PO1_VERIFY `[C, grep of
  the 077dc9808 copy F:/c5-64bit-work/5381/src-h1]`.
- **Umbrella define: not needed, in the fork or as a build switch.** The close needs only the two define lists, which a
  script in `perf/evidence/0562/5330/` writes into `CL`. There is no fork branch `perf/speed-0562-set`, no new fork
  code and no build.py change (build.py is outside the ticket's touches). A route check makes the CL route
  trustworthy for the on arm (item W1): a fast build of the on list through `build_as_pin.py` must be
  IDENTICAL-EXCEPT-BUILD-ID to a fast build of the same copy through plain `build.py` (the marker route).
- Data: 22a12e2bc is for VP 5.5.1. Every job runs on the Release-5.5.1 test data (`F:/c5-64bit-work/5381/testdata551`,
  game551; tjob5381.py's form), with G and L as 5.5 saves (SAVES_OF_VP 5.5.1 -> 5.5, as in step 0's (f)). The package
  sections' own runs used Release-5.5 data on bc9f5dde3.

### 15.4 The remaining checks, as desk items (order = the order they run)

Each item is a REQUEST on 0136 to the MC (copy MC-B and lead-0562) and runs only on a GO naming impl-5330. Workstation
items marked "heavy" also wait for the MC's OWNER DONE plus 10 minutes (MC #38131). Lengths come from the package runs
named; `[I]` marks a combined run with no precedent. Trees go on `F:/c5-64bit-work/5330/` (disk rule #34450).

| # | Item | Machine | Command (scripts to write in `perf/evidence/0562/5330/`, dry-run first) | Length | Pass |
|---|---|---|---|---|---|
| W1 | Fast builds of a plain copy of 22a12e2bc: `ref` (plain build.py, marker route), `on` (CL), `off` (CL), `verify` (on + all nine `_VERIFY`), `spoil` (verify + `VP64_SPEED_TRADE_SPOIL=1000`), `spoilevery` (verify + `VP64_SPEED_TRADE_SPOIL_EVERY=1`), `off43`, `on43`, `verify43` (`--major-civs 43`); then `dllcmp ref on` | workstation, plain GAP, heavy | `bash fastbuilds_5330.sh <GO id>` (5326's `fastbuilds_5326.sh` adapted; quietlock run inside) | ~20 min (9 builds x 75-110 s, 5326 and 5381 (a)) | all rc 0; `ref` = `on` IDENTICAL-EXCEPT-BUILD-ID |
| W2 | Define-off check (15.5) | workstation, LTO lane, heavy | `defineoff_control.py --repo <w-5330> --fork F:/c5-64bit-work/5330/fork --branch 22a12e2bc --control-commit c105cee2b $(defs_5330.py kitargs off)`: both sides with the off list (all nine packages undefined) | ~12 min (two release links; 5326: 10 min) | IDENTICAL-EXCEPT-BUILD-ID |
| L1 | Identity G (VP55-HUGE_0350-B 350-355), L (HI-0771-LC21B55-T200 200-210), S (fixed-seed Standard 0-50): arms off, on (fast), ship (the take's release-pgo 9DC38795), verify, spoil, spoilevery | laptop | `submit5330.py --mode ident` (tjob5381 and tjob5326 adapted) | ~25 min (5326 J1: 11 min for 5 arms) | on, ship, verify, spoil IDENTICAL to off; verify: every package's row has checks > 0 and 0 differences; spoil caught (spoils >= 1, differences >= 1 on G and L); spoilevery DIFFERENT |
| L2 | The long verify game: fixed-seed Standard 0-300, arms off and verify | laptop | `--mode v300` | ~45-60 min `[I]` (one package's V300 took 15-20 min; nine verify sets at once are slower) | verify IDENTICAL to off, 0 differences, checks > 0 in each of the nine packages' rows |
| L3 | 43-civ once: Large 30 majors fixed seed 0-100 (5320's C43), arms off43, on43, verify43; and 50 turns on the D157 stress map (15.6) | laptop | `--mode m43` | ~15 min for C43 (5320: 385 s for three arms), plus the stress map `[I]` | on43 and verify43 IDENTICAL to off43, 0 differences; no crash |
| L4 | The windowed client on a 5.5.1 copy: cfgpeek, then the S4 pair L 200-210 windowed (off vs ship), then one soak of 25 AI turns with the HI sweeper's screen cycles on the verify DLL | laptop (copy named by MC-B) | `subcl5330.py submit -- --mode pair` and `--mode soak` (5320's `client5320.py` adapted) | ~70 min (5320: 5 + 25 + 26 min) | pair IDENTICAL with the same LOUD kinds; soak 25 turns, no box, checks > 0 and 0 differences in all nine rows |
| W3 | PGO instrumented links, off and on | workstation, LTO lane, heavy | `pgo5330.py build off|on instr` (5326's `pgo5326.py` adapted) | ~12 min | rc 0, toolchain equal |
| L5 | Training of both arms in ONE job (G 350-355, L 200-210, S 0-50) | laptop | `--mode train --arms off,on` | ~15 min | each series exit 0; then `pgo5330.py merge` |
| W4 | release-pgo links, off and on, each with its own profile | workstation, LTO lane, heavy | `pgo5330.py build off|on rel`, then `check rel` | ~17 min | rc 0; unmatched functions < 1 % |
| O1 | D178 dev pair, 3 runs an arm, G 351-355 and L 201-210 (L6 runs beside it) | oldpc, quiet, RTSS closed | `--mode pair` by START-REQUEST to MC-B | ~10 min | IDENTICAL; figures reported. **Stop rule** (5326's #36300 form, written 2026-12-10 04:4x before O1's result): O2 runs only if O1 is IDENTICAL on G and L and the on arm is at least 0.3 % faster than off in G or in L (point estimate); otherwise O2 is void |
| L6 | Memory after 10 turns (L 201-212, 3 runs an arm, the PGO arms); D24 only if the lead wants it on 22a12e2bc (15.7) | laptop | `--mode d24mem --jobs 1` (or `--mode mem`) | ~15 min (~33 min with D24) | within +3 % (the bound of #33134) |
| O2 | ONE combined grade A series: 12 interleaved runs an arm on G and L, one sampled run an arm and `profile_delta.py` | oldpc, quiet | `--mode grade` | ~35 min (5326: 14:11-14:3x) | PERFORMANCE.md section 6 form; the delta names the functions that moved |
| O3 | DROPPED by the MC (#38167): the client arm of the grade A series | - | no driver exists (15.7) | - | - |

Hours per machine `[I]`:
- **workstation**: about 1 h in four slots (W1 as a plain GAP; W2, W3 and W4 in the LTO lane), all after OWNER DONE
  plus 10 minutes;
- **laptop**: about 3.5-4 h in six jobs, plus the stress map's length (15.6);
- **oldpc**: about 0.75 h.

Order: W1 first, because every later item uses its DLLs. The MC's workstation order (#38171): after OWNER DONE plus
10 minutes, impl-5329's LTO turn A, then W1 (plain GAP), then impl-5329's LTO turn B, then W2 (LTO). L1-L4 and W2 can then run in any order. The PGO chain runs
W3 -> L5 -> W4 -> O1 (with L6 beside it) -> O2. No timing runs on the workstation or the laptop.

### 15.5 Define-off: what is needed

The 0504 rule ("define off byte-identical to the base's release DLL except the build identity") needs a package-free
source to compare against.

- **The seven packages of the 5381 batch have one.** Arm U-h2 `c105cee2b` (`x64-0.1b8-u2-h2`) is the same upstream base
  with the same CvTeam fix, without P3, P5, P6, P7, P11, PO1 and P14. Every `#line` of the pin names the package-free
  text's line (check_5381.sh, 27 files; linecheck55 over U-h2..22a12e2bc OK, dll.lock). W2 compares 22a12e2bc
  against c105cee2b, both built with the off list in `CL` (TRADE and P4 off the same way on both sides; lead-0562
  #38164), so the 22a12e2bc side is the series' own off arm, linked as `release`.
- **TRADE and P4 have no package-free commit on the 5.5.1 line**, because U is built on b2690b0e1, which carries both.
  Their define-off was shown on bc9f5dde3 (5320, 5323). Proposal: cite those, and do not cut a package-free scratch
  tree (it would be a hand-made source, not a fork commit). **Decided (lead-0562 #38164, 2026-12-10 02:0x):** W2 as
  above; TRADE and P4 cited from 5277 and their own define-off checks on bc9f5dde3. The record names both DLL hashes.

### 15.6 The D157 stress map on VP 5.5.1

The D157 save (`TSstd-deity-T200`, 9073, metrics-ledger.md 8.4) is a VP 5.4.8 game, made with a 5.4.8 m43 server on
the stock client's database. Whether it loads on the 5.5.1 data is not known `[I]`. No 5.5 or 5.5.1 stress save exists
`[C, grep of research and the 0562 and 5381 evidence]`. Options for lead-0562 and the MC:

- (a) A new game from 9073's spec (`research/08-performance/evidence/9073/spec-std-deity.json`: Tectonic 1.20, 42
  majors, 20 city states) on the 5.5.1 data with the 43-civ arms, turns 0 -> 50. Cheap (early turns), and it covers
  the tables sized by player count.
- (b) That game played to turn 200 first, then 200 -> 250 on the three arms. 9073's segments took hours on the
  workstation (0.2-10 s a turn up to turn 100, minutes a turn past 250).
- (c) First a one-minute try at loading the 5.4.8 T200 save on the 5.5.1 data; if it loads, (b)'s window on it.

Recommendation: (c), and (a) if the save does not load. **Decided (lead-0562 #38164):** (c) first, one short load,
counted as a desk item; if it fails, (a) on the stress map spec; never (b). **Replaced the same minute by the MC
(#38167, relayed #38168, 2026-12-10 02:01):** the stress map runs on 5.5.1 saves (the shipped pin's VP), and every
map row without a 5.5.1 save is named. A 5.4.8 save is not one, so (c) is dropped and the stress map runs as (a): a
new game from 9073's spec on the 5.5.1 data, 0 -> 50, arms off43, on43, verify43.

The saves of the close's rows `[C, deps and evidence read 2026-12-10; grep of research]`:

| Row | Save | VP of the save | A 5.5.1 save? |
|---|---|---|---|
| G | VP55-HUGE_0350-B 350-355 | 5.5 (loaded on the 5.5.1 data through SAVES_OF_VP 5.5.1 -> 5.5, as step 0 and the take did) | **no** |
| L, and the client's S4 pair and soak | HI-0771-LC21B55-T200 200-210 | 5.5 (the same route) | **no** |
| S, V300 | the fixed-seed Standard game from turn 0 | made at the run on the 5.5.1 data | no save needed |
| C43 | Large 30 majors, fixed seed, from turn 0 | made at the run on the 5.5.1 data | no save needed |
| D157 stress map | `TSstd-deity-T200` (9073) | 5.4.8 only; no 5.5 or 5.5.1 copy exists | **no**: replaced by a new 5.5.1 game from the spec, 0 -> 50 |

### 15.7 What beta 8's own checks already cover (cite, do not rerun)

| Check | What ran, on which build | Record |
|---|---|---|
| Identity of the seven batch packages together | step 0 (f): new 077dc9808 (all on) vs arm U b29f41ad5, release-pgo, oldpc: **IDENTICAL** on G 350-355 (15 tables, 68,014 rows) and L 200-210 (16 tables, 71,538 rows) `[L]`; 22a12e2bc differs from 077dc9808 only by the CvTeam fix | `tools/release/evidence/5381/verdict-step0.md` (f), job 20261208-171017-8118 |
| TRADE + P4 together | 5277: b2690b0e1 vs bc9f5dde3 pin, trade and p4 IDENTICAL on G and L; D24 PASS | `perf/evidence/0562/5277/verdict-5277.md` (5) |
| Verify of P3 and P7 on the 5.5.1 base | step 0 (h): vp3 and vp7 fast builds IDENTICAL to fast on G and L; P3 and P7 0 differences | `tools/release/evidence/5381/verify-judge.txt` |
| D24 of the set | step 0 (g): 077dc9808 release-pgo 4851315A, tiny + standard pass/pass/pass | verdict-step0.md (g), job 20261208-170313-dfec |
| The shipped set plays whole games | the take: std wholegames local1..4 exit 0; m43 wholegames (Large 30 majors, game over at turn 357, clean end); std savetest exit 0; liveterrain std and m43 | `tools/release/evidence/5381/take/acceptance.txt` |
| The shipped set in the windowed product, by hand-and-eye journeys | hi_journey std and m43 exit 0, D162 "for the owner: yes", on x64 9DC38795 (std) and 4973EFCA (m43) | the same file, 21:47 and 22:27 |

These do not cover anything that needs an all-off arm, so the following stay in 15.4:
- TRADE and P4 with the rest on the 5.5.1 base, and the S game;
- the verify of all nine at once (V300, the soak) and a spoil;
- the 43-civ identity and the stress map;
- the windowed pair against off, and the memory against off;
- the combined timing.

D24 of the exact pin is cited from 077dc9808 (lead-0562 #38164): 22a12e2bc differs from it only by 5386's CvTeam fix
(`CvTeam::updateTeamStatus`), which lies outside every package's files, so L6 measures memory only. No package ran a
client arm of the grade A series (O3), and no driver for one exists (client5320 has no timing mode). **The MC dropped
it (#38167, 2026-12-10 02:01)**, and the ticket's acceptance says so with the reason: the packages cut AI-turn DLL
work, which the headless G and L arms time. L4 (the windowed S4 identity pair and the verify-all soak) stays.

### 15.8 Not verified (this section)

- Every length in 15.4 for a combined run is inferred from single-package runs.
- Whether all nine `_VERIFY` sets compile and run together: no build has had them all. W1 shows the first, L1 the
  second.
- Which 5.5.1 game copy on the laptop the client items use (MC-B names it). **Named** (MC-B #38183, 2026-12-10):
  tb1-551 (profile mods551), the laptop's only 5.5.1 copy; a pair needing two copies goes on oldpc tb1-551 + tb2-551.
- (2026-12-10 05:2x, after every item ran; the two points above are answered in 15.9) Still not verified: D24 on
  22a12e2bc itself (cited from 077dc9808, 15.7); the D157 stress map past turn 50 (no 5.5.1 save; only the new spec game
  0-50 ran); a timed client arm (dropped by the MC); how L's -18.58 % splits per package (one sampled run an arm, the
  overlap reading in 15.9 is `[I]`); G and L use 5.5 saves loaded on the 5.5.1 data (15.6).

### 15.9 Results (filled as the items run)

- **W1 prep** (2026-12-10 02:28, workstation, GAP #38204): mirror clone of the take's fork clone into
  F:/c5-64bit-work/5330/fork, fork_identity set; plain copies src-pin (22a12e2bc) and src-u (c105cee2b); src-pin's
  fingerprint `v1 3482d52e... 506 files` = deps/dll.lock `[C]`. `ref` (plain build.py, marker route, fast) rc 0 in
  77 s, DLL 98601541... 13,932,544 B.
- **Trap `[L]`** (W1's first try, 02:30): every `CL` build failed at the PCH in under 1 s with clang-cl's "cannot
  specify '/Fo...' when compiling multiple source files". Cause: Git Bash (MSYS) rewrites a `/D...` word inside an
  environment variable passed to a native program into a path, so `CL='/DVP64_X'` reached clang-cl as
  `C:/Program Files/Git/DVP64_X` (an input file). Fix: `-DNAME` in `CL` (defs_5330.py `cl`, pgo5330.py; 5326's
  scripts already used `-D`). Candidate for the runbook's Git Bash line (outside this ticket's touches).
- **Trap `[L]`** (02:43): build.py's default SOURCE_DATE_EPOCH is the commit time of the worktree's HEAD, so a commit
  made between two builds gives them different `__TIME__` strings; lld's string merging then shifts .rdata (on vs
  ref: 1,716 bytes, .text offsets all -9). Fix: one fixed epoch, defineoff.py's default (the commit time of
  deps/dll.lock's tools commit 957531e59: 1795654662), in fastbuilds_5330.sh and pgo5330.py.
- **W1 result** (2026-12-10 02:31-02:47, GAP #38204-#38232) `[C]`: nine fast builds of 22a12e2bc, all rc 0, so the
  nine `_VERIFY` sets compile together (15.8's first point). **Route check: `on` (build_as_pin.py + CL) and `ref`
  (plain build.py, marker route) byte-IDENTICAL**, 2999CBE7..., 13,932,544 B, both with epoch 1795654662: the CL
  route builds exactly the product's define set. DLLs (SHA-256 prefix, major civs): off D286B2BF (22), on 2999CBE7,
  verify 93D2D2BC, spoil ECB49990, spoilevery CA0066E6, off43 25F55356 (43), on43 A23FBCA9, verify43 C847649D. The
  arms other than ref and on were built before the epoch fix (HEAD-time `__TIME__`); that string does not reach the
  game, so it does not matter to the statscmp checks they serve. inputs.json written (50 files, game551 7095 files).
- **L1 PASS** `[L, 2026-12-10 02:50-03:03:47 EST, laptop, job 20261210-025024-26f8, TB_GRANT MC-B #38248]`: exit 0,
  no "refused" in job.log, `job5330: PASS`; functional headless, Release-5.5.1 data, one run an arm. Arms off D286B2BF,
  on 2999CBE7, ship 9DC38795 (the beta 8 DLL), verify 93D2D2BC, spoil ECB49990, spoilevery CA0066E6.

  | Game | on, ship, verify, spoil vs off | spoilevery vs off | Series |
  |---|---|---|---|
  | G VP55-HUGE_0350-B 350-355 | IDENTICAL (15 tables, 56,720 rows) | DIFFERENT (56,792 rows) | 279 s |
  | L HI-0771-LC21B55-T200 200-210 | IDENTICAL (16 tables, 64,786 rows) | DIFFERENT (64,844 rows) | 295 s |
  | S fixed-seed Standard 0-50 | IDENTICAL (16 tables, 20,371 rows) | DIFFERENT (same row count, other values) | 113 s |

  Verify (checks / differences), all nine packages 0 differences on every game: G TRADE 12,483, P4 13,977,799, P3
  6,066,345, P5 163,289,496, P6 52,506,013, P7 12,969,025, P11 23,016, PO1 27,599, P14 112,681,605; L TRADE 17,582,
  P4 56,955,974, P3 11,558,803, P5 122,309,958, P6 46,214,615, P7 8,178,002, P11 13,824, PO1 858, P14 101,490,185; S
  TRADE 562, P4 1,386,226, P3 213,834, P5 29,276,829, P6 9,717,215, P7 7,705,424, P11 2,832, PO1 25,740, P14
  20,220,610. TA11/TA17 rows 0 checks. Spoil (TRADE_SPOIL=1000): caught on G and L (1 spoil, 1 difference, game still
  IDENTICAL because a verify build plays the original answer); on S no spoil fell in 562 checks (reported, not
  required). So: the shipped DLL plays the same G, L and S games as the same source with every 0562 package off, and
  all nine `_VERIFY` sets run together with 0 differences (15.8's second point answered). Fetch:
  `F:/c5-64bit-work/5330/tb-20261210-025024-26f8`.
- **L2 PASS, the long verify game** `[L, 2026-12-10 03:09:47-03:35:54 EST, laptop, job 20261210-030736-b253, TB_GRANT
  MC-B #38279]`: exit 0, no "refused", `job5330: PASS`. Fixed-seed Standard 0-300 on the 5.5.1 data, arms off (fast
  D286B2BF, 03:09:54-03:17:38) and verify (fast 93D2D2BC, 03:17:38-03:35:53; series 1,560 s). verify IDENTICAL to off:
  16 tables, 1,012,394 rows, turns 1-300. Every package 0 differences; checks: P5 1,784,239,683, P14 1,735,129,499,
  P6 804,577,093, P4 146,090,527, P3 145,107,872, P7 130,079,390, P11 340,984, PO1 295,581, TRADE 178,133. This is
  the first 0-300 verify game for P4 and P7 (15.2) and the first with all nine at once. Fetch:
  `F:/c5-64bit-work/5330/tb-20261210-030736-b253`.
- **L3 PASS, the 43-civ variant and the stress map** `[L, 2026-12-10 03:58-04:12:53 EST, laptop, job
  20261210-035659-347f, TB_GRANT MC-B #38335]`: exit 0, no "refused", `job5330: PASS`; arms off43 25F55356, on43
  A23FBCA9, verify43 C847649D (fast, `--major-civs 43`). **C43** (Large, 30 majors, fixed seed, 0-100; 475 s): on43
  and verify43 IDENTICAL to off43 (16 tables, 170,178 rows, turns 1-100). **X43** (a NEW game from 9073's D157 stress
  map spec on the 5.5.1 data: Tectonic Stress 1.20, Huge, 42 majors, 20 city states, deity, seeds 9071/9072, 0-50;
  362 s): on43 and verify43 IDENTICAL to off43 (16 tables, 81,006 rows, turns 1-50); no crash. Verify, 0 differences in
  every package: C43 TRADE 27,954, P4 95,585,125, P3 8,493,497, P5 355,419,486, P6 75,380,589, P7 49,154,020, P11
  28,348, PO1 102,674, P14 163,747,374; X43 TRADE 2,326, P4 13,374,337, P3 1,487,967, P5 270,795,225, P6 23,724,862,
  P7 23,839,554, P11 1,368, PO1 137,852, P14 51,433,607. Fetch: `F:/c5-64bit-work/5330/tb-20261210-035659-347f`. The
  stress map row has no 5.5.1 save (15.6); this run is the spec game, early turns only.
- **W2 PASS: define-off IDENTICAL-EXCEPT-BUILD-ID** `[C, 2026-12-10 03:12-03:21 EST, workstation LTO lane, LTO START
  #38297 / END #38315]`: `defineoff_5330.py` (5326's control route with `--sibling-control`) built 22a12e2bc and arm
  U-h2 c105cee2b as `release` through `build_as_pin.py --describe pin`, both with the off list in `CL` (the seven
  earlier marker defines, every 0562 package define absent), epoch 1795654662, tools 957531e59. DLLs 5E3A884B...
  (22a12e2bc) and 713B8FB1... (c105cee2b), 14,384,640 B each; only the PE and debug time stamps and the PDB GUID
  differ. So the seven packages of the 5381 batch (P3, P5, P6, P7, P11, PO1, P14) add no byte to the release DLL when
  their defines are off, on the shipped pin. TRADE and P4 are cited from their define-off checks on bc9f5dde3 (15.5).
  Records: `perf/evidence/0562/5330/defineoff.txt` and `.json`.
- **W3** `[C, 2026-12-10 03:40-03:52 EST, workstation LTO lane, GO MC #38341, LTO START #38342 / END #38361]`: PGO
  instrumented links of 22a12e2bc from F:/c5-64bit-work/5330/src-pin through `build_as_pin.py --describe pin`, rc 0:
  off 30F82FA2... (368 s), on 1BCD3F77... (347 s); `pgo5330.py check instr` OK, toolchain equal (clang-cl and LLD
  19.1.7, MSVC 14.43.34808, SDK 10.0.26100.0). Disk rule #34450's 46 GB is decimal GB (MC #38341); pgo5330's guard
  was changed from GiB to GB.
- **W4** `[C, 2026-12-10 04:21-04:32 EST, workstation LTO lane, GO MC #38397, LTO START #38416 / END #38434]`
  (`w4_5330.sh`): profiles merged from L5's raws (off `vp64-5330-off.profdata` 008a3d5d..., 7,409,248 B, 30,099
  functions; on `vp64-5330-on.profdata` 1df4e849..., 7,433,472 B, 30,168 functions); release-pgo links rc 0, each
  with its own profile: **off 8640F12F...** (305 s), **on 5C3B22F3...** (330 s); 0 unmatched functions and 0 hash
  mismatches in both links (build-summary.json); `check rel` OK, toolchain equal. These are the PGO arms of O1, L6 and
  O2 (`inputs-time.json`, 16 files).
- **L5 PASS** `[L, 2026-12-10 04:14-04:18:15 EST, laptop, job 20261210-041331-7b2c, TB_GRANT MC-B #38399]`: PGO
  training of both instrumented arms in one job, six series exit 0 (off and on x G 350-355, L 200-210, S 0-50, one run
  each), raw profiles 7.57-7.63 MB each; fetched with `--all` into `F:/c5-64bit-work/5330/tb-20261210-041331-7b2c`.
- **Trap `[L]`, L4's first job** (20261210-041910-8354, 04:20, exit 2 in 7 s, no game started, the copy unchanged):
  client5330's peek wanted every `[DisableSystems]` key = 0, but tb1-551's config.ini has `OverlayDebug = 1` and
  `ColorKeyEdit = 1`, the normal values (research/02-exe-internals/disable-systems-and-masks.md: "all systems on except
  OverlayDebug = 1 and ColorKeyEdit = 1"); the other 22 keys were 0, provision verify rc 0. 5320's tb1-55 had all 24
  at 0, so the rule copied from its J3-0 was too strict. Fixed (e88b9f95b): those two keys may be 1, every other must
  be 0. Re-submitted on MC-B's new grant #38415 (job 20261210-042155-6834).
- **L4 driver** (2026-12-10 02:5x, offline, dry run exit 0): `perf/evidence/0562/5330/client5330.py` (modes peek,
  pair, soak, and `l4` = all three in ONE laptop job) with `subcl5330.py` (stage, submit). The client layout is the
  beta 8 take's product layout of 22a12e2bc `[C, its SHA256.txt]`: `VP64Server.exe` E85A3F1C and the x64 libraries,
  proxy A5CA328C (built with ticket 5135's server name, so product_path and `provision.py set-proxy` lay
  `VP64Server.exe`), composite 6513C36A; only the DLL changes per arm (off D286B2BF, ship 9DC38795, verify 93D2D2BC).
  The save is the 5.5 save HI-0771-LC21B55-T200 (3a660ea8), which the take already loaded on tb1-551
  (`tools/release/evidence/5381/take/acceptance.txt` line 19). The pair compares off with ship (the product DLL); the
  soak's pass needs checks > 0 and 0 differences for each of the nine packages.
- **L4 PASS, the windowed client** `[L, 2026-12-10 04:22:59-05:11:10 EST, laptop headed, copy tb1-551 (VP 5.5.1),
  job 20261210-042155-6834, TB_GRANT MC-B #38415; END #38464 and verdict #38465 posted by the 3rd 5330 run]`: exit 0,
  no "refused", `client5330: l4: PASS`. Product layout of the beta 8 take (VP64Server.exe E85A3F1C, proxy A5CA328C,
  composite 6513C36A); only the DLL per arm.
  - Peek PASS: cfgpeek and provision verify rc 0, `[DisableSystems]` 24 keys, only OverlayDebug and ColorKeyEdit = 1,
    one SQLITE_LOGGING file, clean start, 4 autosaves.
  - **S4 windowed pair**, HI-0771-LC21B55-T200 200-210 (10 AI turns): arm off (D286B2BF) 680 s, arm ship (9DC38795,
    the beta 8 product DLL) 660 s; **ship vs off IDENTICAL, 16 tables, 66,944 rows**; LOUD 26 = 26 with the same kinds
    in each log (server-report 2: the two `Database::Connection` log imports the write recording does not cover;
    server.log 22: a no-longer-live Unit userdata line and the same two; composite 2: lockstep `held_skip` for
    fog-no-pair / fog-install). Both arms product_path raw exit 7 -> code 5 by MC-B #32542's rule (the only verify
    error is the CP `NewCustomModOptions.xml` hash while SQLITE_LOGGING is on; the driver's own provision verify after
    the put-back rc 0).
  - **Soak**: 25 AI turns (T200-225) on the verify DLL 93D2D2BC with the HI sweeper, 103 screen cycles (city 7,
    military 25, trade 22, economic 25), no box, product_path exit 5 (LOUD only), 1,536 s. **0 differences in all nine
    packages**, checks: P5 333,333,168, P14 264,143,277, P4 170,981,178, P6 120,322,430, P3 24,366,986, P7 20,393,776,
    P11 49,516, TRADE 45,165, PO1 14,443; no package without checks, 0 Diffs rows; TRADE spoils 0 (a verify build).
  - Copy put back `[C, out/product_path.json, out/client5330.json]`: after each pair arm the SQLITE_LOGGING file
    back to its before-hash ("sha256 ok"; the value is not logged) and autosaves equal; after the soak the backup
    verify by SHA-256 is "equal" for the install DLL c5483b58, the CP MODS DLL 5b131612, config.ini e856ff93,
    GraphicsSettingsDX11.ini a71765b6, MainMenu.lua 5c525c54, LoadScreen.lua b55f4563, FrontEnd.lua 35dd0987 and
    luaexec.enabled bd7dafd8; crashlogs markers and VP64Options.ini absent as before; provision verify rc 0; 2
    autosaves restored, 48 new removed, equal. (Supplement with these hashes: #38472.)
  - The product_path ledger marks each game's picture check "fail" with an "info" twin: PrintWindow gives a black
    picture of the game window on the laptop (quiet-testbed.md 19.2); not a defect of the run.
  Fetch: `F:/c5-64bit-work/5330/tb-20261210-042155-6834` (fetched by both the 3rd and the 4th run, the same job).
- **O1 PASS, the oldpc D178 dev pair** `[L, 2026-12-10 04:41:49-04:46:15 EST, oldpc QUIET, job 20261210-044004-5028,
  TB_GRANT MC-B #38441 (a), START #38449 / END #38450]`: exit 0, no "refused", `tjob5330 pair: PASS`. Release-pgo arms,
  each with its own profile: off 8640F12F (every 0562 package off), on 5C3B22F3 (the shipped set), server ee255619,
  3 runs an arm interleaved, VP 5.5.1 data. on vs off IDENTICAL (G 15 tables, 68,014 rows; L 16 tables, 71,538 rows).

  | Game | off s/turn (sd) | on s/turn (sd) | on - off | 95 % CI | Peak WS MB off / on |
  |---|---|---|---|---|---|
  | G VP55-HUGE_0350-B 351-355 | 3.713 (0.025) | 2.674 (0.008) | **-1.038 s, -27.97 %**, significant | [-1.104, -0.973] s | 213 / 214-215 |
  | L HI-0771-LC21B55-T200 201-210 | 1.955 (0.016) | 1.591 (0.002) | **-0.363 s, -18.59 %**, significant | [-0.403, -0.324] s | 190 / 192-193 |

  Stop rule (15.4): passes in both games, so O2 ran. Quiet: alone, no other jobs, 0 of 9 windows over the bound,
  disturbed_by empty; `undisturbed=False` only because the foreign-core mean was 0.104 against the 0.1 limit (Defender
  14.7 CPU-s), the same verdict as 5329's pair (#38268). Records: `perf/evidence/0562/5330/pair-results/`. Fetch:
  `F:/c5-64bit-work/5330/tb-20261210-044004-5028`. For scale `[I]`: the nine single grade A results of 15.2, each
  against its own base, compounded as independent factors (1 - product of (1 - x)) give G -28.51 % and L -24.31 %; O1's
  G matches that, its L is smaller. The single grades ran on other bases (5.5 data, bc9f5dde3 or a package stack), so
  this is a plausibility check only; O2 is the measured result.
- **O2 PASS, the combined grade A series** `[L, 2026-12-10 04:48:36-05:07:32 EST, oldpc QUIET, job
  20261210-044728-cc57, TB_GRANT MC-B #38441 (b), START #38451]`: exit 0, no "refused", `tjob5330 grade: PASS`.
  PERFORMANCE.md section 6:

  ```
  Metric / tool:        seconds per AI turn, perf/turnbench via perf/tbjobs (tjob5330 --mode grade, w-5330 e6afd6a73)
  Builds:               A = off: 22a12e2bc release-pgo, every 0562 package define off (defs_5330.py off list),
                            own profile 008a3d5d; DLL 8640F12F... (F:/c5-64bit-work/5330/pgo/rel-off)
                        B = on: 22a12e2bc release-pgo, the shipped define set, own profile 1df4e849;
                            DLL 5C3B22F3... (F:/c5-64bit-work/5330/pgo/rel-on); server ee255619 both
  Game / config:        G VP55-HUGE_0350-B 351-355, L HI-0771-LC21B55-T200 201-210; VP 5.5.1 data
                        (testdata551); AI logging off; headless
  Series:               12 interleaved runs per arm, 2026-12-10 04:48:36-05:06:09 EST, oldpc tb quiet slot (alone)
  Result G:             A 3.711 s/turn (sd 0.013, 3.685-3.737, CI [3.703, 3.719]); B 2.689 (sd 0.012, 2.672-2.716,
                        CI [2.681, 2.696]); B - A = -1.0224 s (-27.55 %), 95 % CI [-1.0329, -1.0119], significant;
                        detectable ~0.0141 s
  Result L:             A 1.953 s/turn (sd 0.005, 1.942-1.962, CI [1.950, 1.957]); B 1.590 (sd 0.004, 1.584-1.596,
                        CI [1.588, 1.593]); B - A = -0.3628 s (-18.58 %), 95 % CI [-0.3669, -0.3587], significant;
                        detectable ~0.0055 s
  Machine load:         CPU mean 16.9 %, max 27.1 %; alone, 0 of the windows over the bound, disturbed_by empty;
                        foreign cores mean 0.103 (limit 0.1; Defender 58.9 CPU-s, svchost 20.6) -> undisturbed=False
                        on that mean only, as O1 and 5329's series
  Profile before/after: one sampled run an arm (out/profile/{G,L}-{off,on}-1/report.txt): sampled total G 58.04 ->
                        42.15 G cycles (-27.4 %), L 67.60 -> 54.93 (-18.7 %), within 0.2 points of the timed result
  Correctness:          on vs off IDENTICAL in every series (G 15 tables 68,014 rows; L 16 tables 71,538 rows);
                        verify 0 differences in all nine packages: L1 (G/L/S), L2 (V300), L3 (C43, X43)
  ```

  Why it moved (the figures `[C, delta-G.txt, delta-L.txt]`; the package names beside them `[I]`, by the functions each
  package's section names):
  - **G** (share of the off arm's sampled total, inclusive): the path finder `CvAStar::FindPathWithCurrentConfiguration`
    -18.70 % (27.09 -> 16.24 G; `PathCost` self -5.83 %, `PathValid` -1.25 %, the army step functions gone into
    `VP64P5Army*`: P5, P6, P14); trade paths `CvGameTrade::HavePotentialTradePath` -14.11 % with
    `UpdateTradeConnectionValues` -4.67 %, `AddTradePathToCache` -3.96 %, `TradePath{Land,Water}{Valid,Cost}` gone or
    cut, against the new `CvGameTrade::UpdateTradePathCache` +13.46 % (TRADE: the cached paths cost 7.81 G and save
    more); `IsCityConnectedToCity` -4.21 % and the religion pressure chain -3.15 % (TRADE's connection answers);
    `ProcessDominanceZones` -4.31 % with `CalculateMilitaryStrengths` and `EstablishZoneNeighborhood` replaced by
    `VP64P4::Strengths` (P4); `ScorePlotBuildBase` self -1.70 % (P7). `CvHomelandAI::Update` -9.55 % is mostly path
    finder calls under it.
  - **L**: the path finder -12.36 % (21.77 -> 13.41 G; `PathCost` -4.85 %, `PathValid` -3.78 %); trade
    `HavePotentialTradePath` -5.32 %, `UpdateTradeConnectionValues` -3.64 %, `ScoreInternationalTR` -3.29 % against
    `UpdateTradePathCache` +5.86 %; `ProcessDominanceZones` -6.15 % (P4's map: `CalculateMilitaryStrengths`, `CreateDominanceZones`,
    `EstablishZoneNeighborhood` self gone, `VP64P4::Strengths` and `::Neighborhood` in their place);
    `TacticalAIHelpers::FindBestUnitAssignments` -4.21 % (tactical, P3).
  - **Why L is about 6 points under the compounded single grades (lead-0562 #38454)** `[I]`: the single grades were
    each measured against their own base (5.5 data; bc9f5dde3 or the package stack under it; 15.2), so their product
    assumes the savings do not overlap. They do on L: P3, P4 and P7 save tactical and homeland work whose largest
    cost is path finder calls, and P5, P6 and P14 make those same calls cheaper, so a call that P7 or P3 removes saves
    less in the combined build than it saved against a slow path finder. L's sampled profile fits this: the path
    finder is 32 % of L's off total (21.77 of 67.60 G) against 47 % of G's (27.09 of 58.04), and L's gain comes more
    from the tactical and homeland packages (P4 L -8.18 %, P3 L -3.72 %) whose singles were measured with the slow path
    finder underneath; on G the largest singles (TRADE -11.10 %, P5 -6.02 %) cut separate work (trade paths, path
    cost), so G's product holds. Data version and the CvTeam fix (5386) are two more base differences. One sampled
    run an arm cannot split L's 12.7 G saving per package; per-package off arms on the combined base would (not run,
    not asked by the acceptance).
  - Memory in the series (not the L6 figure): peak working set G 212 -> 214 MB, L 189 -> 193 MB; private bytes after
    the last kept turn G 268.4 -> 274.0 MB (+2.1 %), L 240.8 -> 246.9 MB (+2.5 %) (`mem.txt`, mem5323.py).
  Records: `perf/evidence/0562/5330/grade-results/` (analyze-G/L, delta-G/L, mem, judge, quiet-summary). Fetch:
  `F:/c5-64bit-work/5330/tb-20261210-044728-cc57`.
- **L6 PASS, memory after 10 turns** `[L, 2026-12-10 05:15-05:18:09 EST, laptop headless, job 20261210-051254-d632,
  TB_GRANT MC-B #38455, START #38472 / END #38479]`: exit 0, no "refused", `tjob5330 mem: PASS`. Release-pgo arms off
  8640F12F, on 5C3B22F3, L HI-0771-LC21B55-T200 201-212, 3 runs an arm; on vs off IDENTICAL (16 tables, 78,238 rows).
  **memAfter10MB** (private bytes after turn 210): off 241.0 MB (239.6-242.7), on 245.9 MB (245.6-246.3): **+4.9 MB,
  +2.02 %**, within the +3 % bound (#33134). Post-load (turn 200) off 225.1, on 238.0 MB (+12.9 MB; `[I]` the packages'
  kept tables and caches are filled at load, and the off arm grows into the gap over the turns); growth per turn off 1.7, on 0.9 MB; peak private 247.3 vs 253.0 MB;
  peak working set 190 vs 193 MB. The grade series agrees (private after the last kept turn G +2.1 %, L +2.5 %).
  Records: `perf/evidence/0562/5330/mem-results/`. Fetch: `F:/c5-64bit-work/5330/tb-20261210-051254-d632`.
- **The close in one paragraph (2026-12-10 05:2x EST)** `[L]`: on the shipped pin 22a12e2bc, the nine 0562 packages
  together (TRADE, P4, P3, P5, P6, P7, P11, PO1, P14) are exact (identity G/L/S, the 0-300 verify game, the 43-civ game
  and the 5.5.1 stress-spec game, the windowed S4 pair and the verify-on client soak: IDENTICAL and 0 differences in
  every package), add no byte when off (W2), cost +2.0 % memory after 10 turns, and make an AI turn **27.55 % faster
  on G and 18.58 % faster on L** (grade A, PGO arms with their own profiles, oldpc quiet). The walk of the ticket's
  acceptance: `perf/evidence/0562/5330/acceptance.txt`.

## 16. 5423: the open list in beta 9's x64 pin (VP64_SPEED_OPENLIST on)

Ticket 5423 (p5, account A, impl-5423, 2026-12-10), after 5329's merge (MC #38428: the define goes on in beta 9's pin
batch, not in 5330's close). Evidence and scripts `perf/evidence/0562/5423/`; own `--shared` fork clone
`C:/c5-64bit-work/5423/fork` (handle identity, origin `VoxPopuliTeam/VP64`); trees on `F:/c5-64bit-work/5423/`.

### 16.1 The fork branch `[C]` (2026-12-10 07:5x-08:3x EST, `branch_5423.sh`, `pick13679_5423.sh`, `check_5423.sh`)

`x64-0.1b9-pins` (local in the 5423 clone until the hand-back) = beta 8's shipped pin `22a12e2bc` (x64-0.1b8-pins-h2) +
- `bb7f8c276`: upstream #13679 (JohnsterID, trusted, merged upstream 2026-12-09 as `adb203948`: "Let each thread clear
  only its own copy of the trade path cache", a crash of the UI thread when the core cleared the maps under it), taken
  on the MC's word (#38618, D358) with `git commit -C` (author, date, message kept; committer the handle; no
  cherry-pick line). Its changed lines equal `adb203948`'s (40 lines, `pidcmp_5423.sh`); the patch ids differ only
  because a TRADE block lies in a hunk's context.
- `398c38115`: the TRADE package's `#line` numbers in `CvTradeClasses.cpp` after it (6 lines, +30 each), by 5381's
  method (`renum_wt_5423.py` imports `renum_pin_5381.py`; on the untouched pin it sets 0 numbers in CvTradeClasses.cpp
  and CvAStar.cpp, so it agrees with the pin's own numbering). Drift scan of every `VP64_` block of the two files,
  `22a12e2bc` -> `398c38115` (`scan_drift_5423.py`, 5381's tool): **0 #else drift**; 6 of 6 TRADE blocks share a
  function with the pick (two in `UpdateTradePathCache`, where #13679 adds `ClearTradePathsCacheIfRequested()` at the
  top, outside the blocks; TR7 and TR8 only through the `#line` commit). TRADE's identity on this base is a verify arm
  of job E (`tvfy`, MC #38618).
- `46c6e7ffd`: 5329's package commit `9ed9e2b21` (perf/speed-openlist-55, on P14's `d9756e73e`). One conflict, at the
  end of `CvAStar.cpp`: since `d9756e73e` the pin's line after P5's last block is `#line 4692` (upstream #13519's route
  memo moved the file by +77, later picks by more), where the package's side starts with `#line 4518` and then adds
  its two verify/spoil-every blocks. Resolution (`resolve_5423.py`): the pin's line kept, the package's blocks after it.
  Added lines (with `#line` numbers masked) and the message equal to `9ed9e2b21`'s; author and committer the handle.
- `fe5caed54`: the marker header `VP64SpeedOpenList.h` (the package has no header of its own; runbook: such a package
  gets a marker header in the fork, 0960's `VP64SpeedMissionary.h` form; no file includes it).
  `tools/x64-dll/build.py` MARKER_DEFINES gains `('VP64SpeedOpenList.h', ('VP64_SPEED_OPENLIST',))` after P14
  (`test_marker_defines.py` `test_openlist_row`; 18 passed).
- `623567bc1`: `#line` numbers only (5 lines: 494 -> 571, 519 -> 596, 793 -> 870, the two at the end 4518 -> 4692).
The three open-list commits were first cut directly on `22a12e2bc` (`08518e852`, `d443673e4`, `cce8ddf7e`, kept on the
local branch `x64-0.1b9-pins-ol1`, never built or pushed) and re-picked unchanged after #13679: the open-list part's
diff over `398c38115` equals the first cut's over `22a12e2bc`. `check_5423.sh` rc 0 (`check.log`): linecheck55 over
`398c38115..623567bc1` OK (CvAStar.cpp 8 blocks, CvAStar.h 2 blocks), each commit as above, only the five files, no
internal ids in our messages. Describe `Release-5.5-143-g623567bc16`; fingerprint v1 `10fadc66...e52f`, 507 files
(`--git` and `--dir` of a git archive copy equal). The i0 line does not move (x64-only batch; #13679 is not in the
32-bit line either). Pushed 2026-12-10 14:4x EST as the handle to VoxPopuliTeam/VP64 as the new branch
`x64-0.1b9-pins` = `623567bc1` (`push_fork_5423.sh`, `push_fork.log`: privacy grep and fork_identity check clean; plain
push, master untouched; `x64-0.1b9-pins-ol1` stays local).

### 16.2 Upstream changes `[C]` (`upstream_5423.sh`, `upstream.log`, fetched 2026-12-10 07:59 EST)

No tracker ticket named a DLL fix the MC had accepted since `22a12e2bc`; the PLAN (#38615) listed the candidates and
the MC chose (#38618): **#13679 taken** (16.1); #13828's Wine click-offset stays with ticket 5397; #13824 (crash on
quit, JohnsterID) does not apply (it guards #13776's UID release, which the pin lacks; its merge onto the pin
conflicts); #13690 stays held (H2, upstream-dll-takes.md 19); the VP 5.5.2 changes (#13781, #13771, #13736, #13559,
#13651, #13810, #13675, #13693) wait for a pin that moves to a VP release. Upstream master `b9853a10c` has 22 commits
after `aca3e581e` (Release-5.5.1's parent), 14 touching the DLL; #13808 is already in by patch id.

### 16.3 Lock and purity `[C]`

`deps/dll.lock` x64: repository `https://github.com/VoxPopuliTeam/VP64.git` (the fork's home since D394), branch
`x64-0.1b9-pins`, commit `623567bc1`, the fingerprint above; the profile lines stay `077dc9808`'s until the retrain
(16.4). Purity: at the first cut 16 rows dropped only for callee-name counts (the package's own `size`, `empty`, `Get`,
`Key` in `CvAStar.h`), re-audited and re-baselined (research/03-dll-engine-boundary/proxy-design.md 17.5, the
2026-12-10 bullet); at `623567bc1` 170 kept, 0 dropped, re-baselined there; test_pin_defaults, test_release_pgo,
test_marker_defines 44 passed.

### 16.4 Builds and runs (filled as the desk items run; each on the MC's GO on 0136)

- **A PASS** `[C, 2026-12-10 09:01-09:08 EST, workstation plain GAP, GO MC #38619, GAP START #38628 / END #38637]`
  (`gap_a_5423.sh`, `gap_a.log`): fast builds of `623567bc1` (no LTO, the 20 marker defines with OPENLIST): fast
  `3E3D2C19...` (97 s), vfy (+`VP64_SPEED_OPENLIST_VERIFY`) `69B7A702...` (84 s), tvfy (+`VP64_SPEED_TRADE_VERIFY`)
  `57C4FBB8...` (85 s), trees under `F:/c5-64bit-work/5423/pgo/`; DB import coverage on the fast DLL 3 passed;
  regen_model at `623567bc1`: interfaces, slot-proof, lua, model and policy table equal to the committed model except the
  source commit (and the source-path counts, information only), written to `proxy/model`; test_pin_defaults and
  test_hi_coverage 39 passed, 13 skipped.
- **B PASS** `[C, 2026-12-10 09:09-09:15 EST, workstation LTO lane, GO MC #38632, LTO START #38638 / END #38639]`:
  pgo-instr link of `623567bc1` rc 0 in 350 s, DLL `E19C537A...` (`build-instr.json`, `build_instr.log`).
- **C PASS** `[L, 2026-12-10 10:47-10:50:30 EST, laptop, job 20261210-104722-73e0, TB_GRANT MC #38663 (the MC granted
  for MC-B, silent since 06:24); TB START #38665 / END #38669]`: tjob5423 train, G 350-355, L 200-210, S 0-50 one run
  each, series exit 0, raw profiles 7.63 / 7.63 / 7.60 MB (`trainC-job.log`). Merged on the workstation
  (llvm-profdata 19.1.7): `vp64-623567bc1.profdata`, 7,434,984 B, sha256 `71f784ac...`, 30,175 functions; written to
  `deps/dll.lock` profile lines and `tools/x64-dll/pgo/pgo.lock` by `pgo5423.py lock`; keep copy
  `C:/c5-64bit-work/keep/pgo/vp64-623567bc1.profdata`. A first submit at 10:46 failed before any upload (ssh banner
  timeout to the laptop through oldpc; nothing created); the retry a minute later went through.
- **D PASS** `[C, 2026-12-10 13:30-13:52 EST, workstation LTO lane, GO MC #38667]` (`d_5423.sh`, `d.log`): (1)
  release-pgo link of `623567bc1` with that profile, rc 0 in 558 s, **DLL `F7816EDE...`**, 0 unmatched of 30,175
  profiled functions, no retrain needed (`build-rel.json`). (2) Define-off control route (`defoff_5423.sh`): release
  links (build_as_pin, OPENLIST off, the 19 other product defines in CL, one version string, one epoch) of `623567bc1`
  (`33ECCB9B...`) and its base `398c38115` (`D3D6A19B...`), 14,436,864 B each: dllcmp **IDENTICAL-EXCEPT-BUILD-ID**
  (only the PE and debug time stamps and the PDB GUID differ; `defoff-dllcmp.txt`). So the open-list package adds no
  byte to the release DLL with its define off. Item D waited 10:52-13:28 for a long plain GAP of another ticket (the
  desk rule: LTO runs alone).
- **E1 PASS, verify** `[L, 2026-12-10 10:51-11:09:32 EST, oldpc (not QUIET), job 20261210-105000-d7ec, TB_GRANT MC
  #38664; END #38670]` (`verifyE1-job.log`): arms fast `3E3D2C19`, vfy `69B7A702` (OPENLIST verify), tvfy `57C4FBB8`
  (TRADE verify). **V300** (Standard fixed seed 0-300): vfy,fast and tvfy,fast IDENTICAL (16 tables, 1,012,394 rows);
  OL 0 differences in every row (OL.pop 121,857,426 checks, OL.cmp and OL.distinct 1,159,944,773, OL.size
  1,009,353); TRADE 81,648 + TR7 96,144 + TR8 341 = 178,133 checks, 0 differences (the same total as 5330's L2 on
  22a12e2bc in section 15: #13679 does not change what the TRADE package checks). **L** (HI-0771-LC21B55-T200 200-210):
  IDENTICAL (64,786 rows); OL 0 differences (OL.pop 10,040,522); TRADE 17,582 checks, 0 differences.
- **E2 PASS, identity** `[L, 2026-12-10 13:56:42-13:58:48 EST, laptop, job 20261210-135432-9678, TB_GRANT MC-B
  #38859; START #38872 / END #38877]` (`identE2-job.log`): new = release-pgo `F7816EDE` of `623567bc1` (both changes:
  upstream #13679 and the open list) vs pin = beta 8's release-pgo `5BAA1650` (`22a12e2bc`, the shared pin folder),
  one headless run each: **G** 351-356 IDENTICAL (15 tables, 68,014 rows), **L** 201-211 IDENTICAL (16 tables, 71,538
  rows), **S** 0-50 IDENTICAL (16 tables, 20,371 rows). The TRADE package's game on the #13679 base is thereby the pin's.
- **E3 PASS, D24** `[L, 2026-12-10 14:14:53-14:40:47 EST, workstation plain GAP, GO MC #38891, GAP START #38902 / END
  #38963]` (`d24ws_5423.sh`, `d24ws.log`, `d24-results/report.txt`): the testbeds sit at or under run_d10's 8 GB
  free-commit floor (MC-B #38859), so the D24 ran on the workstation, 5329's form: run_d10 tiny + standard,
  `--allow-subset`, `--jobs 1`, x64 release-pgo `F7816EDE` (version string `Release-5.5-143-g623567bc16`) in 0562's
  server bin (server.exe `ee255619`) vs the 32-bit pin i0ship-f8326e6d (`06420951`), VP 5.5.1 data: **D24 PASS**,
  tiny and standard pass in all three parts (writer, behaviour, cross-load), 1,554 s wall; huge not run (subset).