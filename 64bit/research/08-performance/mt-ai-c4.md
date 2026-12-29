# Multithreaded AI port, child C4: tactical target distances and the tactical analysis map's zone passes (ticket 5635)

Epic 5628 (D420), child C4, rows G6 and G10 of [multithreaded-ai-port.md](multithreaded-ai-port.md) section 4.1.
Written 2026-12-17 from 22:54 EST by impl-5635 (account B, workstation). The desk was held for the whole first session
(DESK HOLD A+B order #46623; impl-5635 had no entry), so that session was code and reading only. **Compiled, counted and
tested on 2026-12-19: the result is in sections 12 and 13; sections 1 to 11 are the state before it**, with both items in the
code. Confidence: `[C]` read in the source by impl-5635 (the fork at the 0.1b9d
pin and C1, the build's source copy), `[I]` inferred; no `[L]`.

## 0. In brief

**Result (2026-12-19).** G10 (`AiParallelZones`) is dropped: at best 0.03 % of a huge turn by the rule of section 10. G6
(`AiParallelTacticalTargets`) plays the same game (D24 tiny and standard, 12.5) and saves at best 1.15 to 1.47 % of a huge
turn by the count, but nine tenths of that needs no thread: it goes on as a plain fix for every player, ticket 5835
(section 13), and the key goes when that lands. C4 is not proposed for beta 10. No speed was measured on oldpc.

As first written, 2026-12-17:

- **Fork branch `mt-ai-c4`** of VoxPopuliTeam/VP64, cut from C1's `mt-ai-c1` `dea0fcb57` (which sits on the x64 0.1b9d
  pin `cd49e5a20`): one commit `f6cf11b73`, author OberjarlMagnus (the code is adapted from his build), committer the
  fork handle, `Co-Authored-By` the model. Files: `VP64MtAiC4.h` (new: description, the data-only kernels, the
  declarations), `VP64MtAiC4.inl` (new: definitions, included at the end of `CvTacticalAnalysisMap.cpp`), blocks in
  `CvTacticalAI.cpp` (3), `CvTacticalAnalysisMap.cpp` (3), `CvTacticalAnalysisMap.h` (2, the friend lines) and
  `VP64SpeedP4.h` (6). Every block is `#if defined(VP64_MT_AI_C4)...` with `#line N` after it; the define-off text equals
  the base line for line (`perf/evidence/0562/5322/linecheck55.py --base cd49e5a20 --define VP64_MT_AI_C1,VP64_MT_AI_C4`:
  OK, 5 files, 2026-12-17 `[C]`). The marker row `VP64MtAiC4.h -> VP64_MT_AI_C4` is already in `tools/x64-dll/build.py`
  (C1, section 3 of [mt-ai-c1.md](mt-ai-c1.md)).
- **Two keys, both off**: `AiParallelTacticalTargets` (G6) and `AiParallelZones` (G10), read through C1's accessor
  (`VP64MtAi::ItemOn`: the key, `AiWorkerThreads` > 0, not multiplayer, the game core's update, core debugging off;
  environment `VP64_AI_PARALLEL_TACTICAL_TARGETS` / `VP64_AI_PARALLEL_ZONES` until ticket 6043). Each item also needs the
  package it extends, without that package's test switches: G6 needs `VP64_SPEED_P3` (not `_VERIFY`, `_COUNT`,
  `_SPOIL`, `_SPOIL_EVERY`), G10 needs `VP64_SPEED_P4` (not its statistics builds). Both packages ship (marker rows).
  Multiplayer always runs stock.
- **Both items are exact by reading** (sections 2 and 3): with a key on, every value the game reads equals stock's, in
  stock's order. Skipped side effects: none (G6 skips filling a map that nothing reads in the P3 build; every other
  skipped or added call is a const query).
- **Not taken** (section 4): the paired zone capture, the packed hit layout, the single-threaded indexed scan, the
  posture links (`PostureLinks.h`, `PosturePlan.inl`) and `LabThreatOracle.inl` (it is G11's, C7a).

## 1. Origin and credit

The code is adapted from OberjarlMagnus's "VP64 Multithreaded AI" v0.1.0-beta, source zip of gameplay revision
`676ffbfeb` (SHA-256 `ef3800a1...beca98`, [multithreaded-ai-port.md](multithreaded-ai-port.md) section 1):
`BetaH2Targets.inl` and `BetaDistance.h` (G6), `LabNeighborhood.h/.inl` and `LabStrength.h/.inl` (G10), and their call
sites in `CvTacticalAI.cpp` (`UpdatePlotDistanceToTarget`), `CvTacticalAnalysisMap.cpp` and `VP64SpeedP4.h`
(`Strengths` with a projection). The build's files carry no copyright line; the build is a derivative of the Vox Populi
DLL and under its licence (`License.rtf`), and so is this port. The fork commit names the author as git author;
`VP64MtAiC4.h` names the origin. The 0.2Alpha patches 02, 11 and 12 (the same items) were deleted by the author on
2026-12-17 ([mt-ai-02alpha.md](mt-ai-02alpha.md)), so the port is from the 0.1 zip.

**The source copy.** `C:/c5-64bit-work/5629/` (5629's extracted copy, named in the ticket) no longer existed on
2026-12-17 22:5x EST. 5630's copy of the same zip is in `C:/c5-64bit-work/5630/zip/` (SHA-256 `ef3800a1...beca98`,
checked 2026-12-17 `[C]`) with its extraction in `C:/c5-64bit-work/5630/src/VP64-Multithreaded-AI-676ffbfeb-source/`;
that extraction was read (only read; nothing of it was built or run).

## 2. G6, AiParallelTacticalTargets: the tactical target distances

### 2.1 Stock `[C]`

`TacticalAIHelpers::UpdatePlotDistanceToTarget(ePlayer, pTarget)` (`CvTacticalAI.cpp`; called once per tactical target
from the target loop and from one helper) clears the global map `gDistanceToTargetPlots`, runs
`GetPlotsInReachSimple(pTarget, land data)` and then the same with the sea data (`PT_NAVAL_UNIT_SIMPLE`, plus
`MOVEFLAG_NO_OCEAN` when the team cannot build ocean crossing units), stores both `ReachablePlots` in the map, sets
`gTargetPlot`, and (package P3, shipped) `VP64P3Ta2Fill` copies each list's step counts into the dense arrays
`s_vVP64P3Ta2Dist[0..1]` (`INT_MAX` where not reached).

`GetPlotsInReachSimple` (`CvAStar.cpp`) is a breadth-first search: the start enters at 0 whatever its own test says;
each neighbour is tested once, when first touched, with `LandUnitSimplePlotValid` or `NavalUnitSimplePlotValid`, and
enters at one step more if it passes. The tests read only the plot and the player: revealed for the team; land: not
water with `MOVEFLAG_NO_EMBARK`, not deep water without `CanCrossOcean`, not a mountain without `CanCrossMountain`;
sea: water or `isCoastalCityOrPassableImprovement(player, false, true)`, not deep water with `MOVEFLAG_NO_OCEAN`; both:
not ice without `CanCrossIce`, and the owner check (no owner, `IsFriendlyTerritory`, at war, or not a major civ).

With P3 on, `GetPlotDistanceToTarget` reads only `gDistanceToTargetPlots.empty()` and the dense arrays; the map's
contents are read only by P3's verify build (`VP64P3Ta2Orig`). Nothing else reads the map (grep of the fork: the clears
at the two other sites and these reads) `[C]`.

### 2.2 The port

`VP64MtAiC4::TargetDistances` (the `.inl`): for exactly `GetPlotsInReachSimple`'s own model (land simple path, no turn,
distance or moves limit, this player), the game thread captures one byte per plot (bit 1: the land test passes, bit 2:
the sea test passes) and the map's neighbour table as plot indices (kept between calls while width, height, wrap flags
and the direction tables are unchanged), and runs the two floods (`VP64MtAiC4Core::Flood`, the same breadth-first
search over the bytes) as one `VP64MtAi::Run` batch of two jobs: two lanes on maps of 4096 plots or more, else both on
the game thread. The caller then gives the map its two entries, empty (so `empty()` is false as in stock), swaps the
two arrays into `s_vVP64P3Ta2Dist`, sets `gTargetPlot`, and returns.

Why it is exact `[C]`: the capture is the two tests' conjunction term by term (their order does not matter: every term
is a const query); `IsFriendlyTerritory(ePlayer)` reads the plot's team, which is its owner's team (`CvPlot::getTeam`),
so the owner check is decided once per owner; the start enters at 0 in both; a breadth-first search's first step count
of a plot is its shortest one, whatever the neighbour order; plots that fail stay `INT_MAX` in both.

Skipped: building the two `ReachablePlots` (and their index) and filling the map with them, which the P3 build never
reads; the per-plot calls of `CanCrossOcean`/`CanCrossMountain`/`CanCrossIce` (made once instead). Added: the tests on
plots the stock flood never touches (const queries). No cache fill, counter or random draw is skipped `[C]`.

Difference from the build: it ran stock unless 2 or more lanes and 4096 plots; here one lane (or a small map) runs the
same floods on the game thread, so the lanes-1 identity arm and the tiny D24 game exercise the code.

## 3. G10, AiParallelZones: the zone neighbourhood and the strength projection

Both passes run inside `CvTacticalAnalysisMap::RefreshIfOutdated` (game core's update only), after `CreateDominanceZones`
has stamped the map (so `GetZoneByID`/`GetDominanceZoneID`'s own refresh is a no-op there).

### 3.1 Neighbourhood `[C]`

Stock (P4's `VP64P4::Neighborhood`, shipped): clear every zone's list; walk x outer, y inner; for each plot with zone id
`a` != 0 and its next row (x, y+1) and next column (x+1, y), wrapped as `CvMap::plot` wraps them, with id `b` != 0 and
`b` != `a`: unless both zones are `TACTICAL_TERRITORY_NONE`, `zoneA.AddNeighboringZone(b)` and
`zoneB.AddNeighboringZone(a)` (which skip the zone's own id and -1, and push only ids not yet in the list).

Port: `VP64MtAiC4Core::ScanZones` does the same walk over a range of the x-major ordinals and writes the
`AddNeighboringZone` calls as (zone index, id) edges; `VP64MtAiC4Zones::Neighborhood` runs ranges of 768 plots as jobs
on the executor (`AiWorkerThreads` lanes) and `MergeZones` replays the edges in job order with the same find-then-push.
A list's entries are then the stock calls' first appearances in walk order, so every list equals stock's, order
included. A job may drop an edge equal to one it already wrote (a 64-slot last-edge filter): such an edge is never a
first appearance. An id with no zone (stock would dereference NULL) makes the job fail and P4's scan runs. Snapshot:
zone ids and territory flags, `m_IdLookup` as a sorted vector, `m_vPlotZoneID` read in place while the game thread
waits in the batch. Skipped side effects: none (the stock pass only writes the lists).

### 3.2 Strength projection `[C]`

Stock (P4's `VP64P4::Strengths`, shipped): per non-barbarian unit that passes its filters, walk the city zones of the
rows within `iMaxDistance` (row by row, zone index order within a row; the unit's own zone id skipped), measure
`plotDistance(unit plot, city plot)` and call `AddPair` for those within `iMaxDistance`; then call `AddPair` for every
zone with the unit's own zone id (distance to its city, or 0). `AddPair` reads the unit's strengths once (lazily) and
adds integers to the zone.

Port: `VP64MtAiC4Zones::Strengths` builds the same rows and sorted ids, takes one site per plot that holds a unit of a
player below `MAX_CIV_PLAYERS` (its x, y and zone id), and runs `VP64MtAiC4Core::Project` for 64 sites per job on the
executor: the same row walk with stock's `plotDistance` and `wrapCoordDifference`, writing the (zone index, distance)
pairs. Then P4's own `Strengths` runs with the projection: for a unit whose plot was projected for its zone id it calls
`AddPair` on the pairs in order and skips its own walk; any other unit walks as before. So `AddPair` gets the same
calls, in the same order, as stock.

The jobs read the map's width, height and wrap flags through stock's `plotDistance` (values fixed for the game; the
game thread waits in the batch); nothing else of the game. Skipped: the walk's distance computations for projected
units (pure). Added: one walk over every player's unit list to find the sites (const). No side effect is skipped `[C]`.

Difference from the build: the build measured with its own hexagonal copy of the distance and pruned row candidates
with an extra east-west bound; here stock's `plotDistance` and P4's walk are used as they are, so there is no
re-implementation to keep equal.

## 4. Not taken from the build, and why `[C]`

| Part | Why |
|---|---|
| Paired zone capture (`LabZoneCapture.inl`, `TryPairedZones`, `RunWithOwner` overlap of the scan with collecting sites) | The author dropped it from his 0.2 series ([mt-ai-02alpha.md](mt-ai-02alpha.md) section 0); it only overlaps the site capture with the scan |
| Packed hit layout (`VP64_MT_STRENGTH_LAYOUT=packed`) | Off by default in the build ("original" layout); dropped in 0.2 |
| Single-threaded indexed scan (`LabZoneDispatch`, `Indexed`, default on in the build) | The parallel scan with one lane is the same index walk; with the key off P4's scan runs |
| Posture links (`PostureLinks.h`, `PosturePlan.inl`, `UpdatePostures`' second pass; threshold 512 links) | A few hundred `m_IdLookup` lookups per call, of the order of the executor's fork-join cost (15-20 us per batch, [mt-ai-c1.md](mt-ai-c1.md) section 4); it also needs a revision guard against `isInDangerOfFalling` re-entering the map. [mt-ai-02alpha.md](mt-ai-02alpha.md) (patch 14) judges its 0.2 form "probably not worth threads" and plans to measure it against a serial table first. A follow-up if a profile shows `UpdatePostures` |
| `LabThreatOracle.inl` | Included by `CvCity.cpp`; it is the threat rosters' verify oracle (G11, C7a), listed under G10 by the inventory |
| The build's switches, trace files (`VP64_MT_NEIGHBORHOOD_TRACE`, `VP64_MT_STRENGTH_TRACE`, `VP64_BETAH2_VERIFY_DIST`, `VP64_ZONE_LOOKUP_USE`), fault injection (`_FAIL`), the game-core lock its passes took | C1's keys and verify switch instead; the passes run inside the map's refresh on the game core's update, where stock takes no lock either |

## 5. Verify mode and counters

`VP64_MT_AI_C4_VERIFY=1` (read once per process; tests only): G6 computes its arrays, stock's floods and P3's fill run,
the arrays are compared, stock's are kept; G10's scan computes its lists, P4's scan runs and sets them, every zone's
list is compared; the strength pass records, per projected unit, the pairs P4's walk reaches `AddPair` with and
compares them with the projection's, P4's walk is used. The game is then stock's.

`VP64_MT_AI_C4_DIR` = a folder: `VP64MtAiC4-<pid>.txt` is rewritten there at most once a second after an item's call
and at once after a mismatch: the keys, the lanes, which items this build has, verify mode, and the counters
`target_calls/taken/stock/threaded/compared/mismatches`, `nb_calls/taken/stock/jobs/compared/mismatches`,
`st_calls/taken/stock/jobs/sites/units_taken/units_stock/mismatches`, `microseconds` (executor time) and `lanes`.
`server/evidence/5635/counters_5635.py <folder>` sums a folder (exit 1 on any mismatch).

## 6. Scripts (`server/evidence/5635/`; since 2026-12-19 for G6 alone, the old forms at commit 30eab15fc)

| Script | What |
|---|---|
| `clone_5635.sh` | the own `--shared` clone `C:/c5-64bit-work/5635/fork`, handle identity, branch `mt-ai-c4` from `vp64/mt-ai-c1` (run 2026-12-17 23:0x) |
| `test/run_c4_test.py`, `test/c4_kernel_test.cpp` | host test (no DLL build, no game; a GAP place): clang-cl x64 `/W3 /WX /O2`, the three kernels on C1's executor against references written from the stock functions (the BFS of `GetPlotsInReachSimple` with P3's fill; P4's scan with `AddNeighboringZone`; P4's unit walk with the pin's `plotDistance`), random maps with and without wrap, lanes 1, 8, 16 and none; one checksum for all lane counts; three negative runs (`--spoil 1/2/3`) must fail once each; `--asan` adds MSVC ASan |
| `build_5635.sh fast` / `rel` | 5632's form: x64 fast (GAP) and release-pgo with the 0.1b9d profile `vp64-cd49e5a20.profdata` (`175a9855`, LTO place) of the fork clone; outputs `C:/c5-64bit-work/5635/fast-on`, `rel-on` |
| `d24_5635.sh <arms> [DLL]` | 5646's form on the workstation (one SLOT): run_d10 tiny + standard `--jobs 1` per arm against the x86 twin `115de941`, server bin = the hash-checked copies in `C:/c5-64bit-work/5646-run/inputs/pinbin` (server.exe `ee255619`); arms `l1`, `l8`, `l16` (both keys on, those lanes), `verify` (lanes 8, verify mode), `off`; counters per arm |
| `counters_5635.py` | sums the counters |
| `counts_5635.sh`, `countsum_5635.py`, `countpair_5635.py` | the count of section 10, its sums by the rule, and the check of the meter's fault (12.2) |
| `waitgap_5635.py` | waits for the desk place by MC-B's order, then starts the step |
| `privacy_5635.sh` | fork_identity + grep of `dea0fcb57..mt-ai-c4` before a push (run 2026-12-17: clean) |

## 7. What remains

Nothing for C4 itself: the release-pgo build, the oldpc series and the push of `mt-ai-c4` are not done on MC-B's word (12.7).
The work goes on in ticket 5835, section 13. (The steps planned on 2026-12-17 are in this file at commit 30eab15fc.)

## 8. Traps met (2026-12-17) `[C]`

- The ticket's source copy `C:/c5-64bit-work/5629/src/` was gone; 5630's copy of the same zip (hash checked) was used.
- `C:/c5-64bit-work/0986/` (the pin bin of 5632's `mtai_id.py`/`d24ws_mtai.sh`) is gone: `d24_5635.sh` reads the
  hash-checked copies in `C:/c5-64bit-work/5646-run/inputs/` (server.exe `ee255619`, x86 twin `115de941`). 5632's
  `mtai_id.py inputs` still names the 0986 folder and `F:/c5-64bit-work/5381/testdata551` (empty now) and would fail.
- `perf/evidence/0562/5322/linecheck55.py` needs a `#line N` after a block at the very end of a file too (the file's
  final newline makes an empty last line); `--fix` then sets it.

## 9. Not verified

- The gain on a quiet machine: there is only the count, shares inside runs on a busy workstation (12.2).
- D24 huge, the live game, beta 10's pins.

## 10. Is an item worth keeping? The rule, written before the count (2026-12-19 08:3x EST, impl-5635)

Asked by MC-B: seconds per turn, at best, with eight lanes; below 0.5 % of a huge turn the item is proposed to be
dropped, and then the long identity runs, the release link and the oldpc series are not run for it.

- **Count build**: define `VP64_MT_AI_C4_MEASURE`, local branch `mt-ai-c4-count` (own commit, set by no normal build;
  `server/evidence/5635/count-build.patch`). One line per call of `UpdatePlotDistanceToTarget`,
  `EstablishZoneNeighborhood`, `CalculateMilitaryStrengths` and the whole `RefreshIfOutdated`, whoever answered it: the
  time of the function, the time inside the executor, whether the item took it, whether the game core's update asked.
- **Saves**: H551-T200, turns 201-210 and VP55-HUGE_0350-B, turns 351-356; the turn right after the load is left out.
  Arms `off`, `l1` (both keys, one lane), `l8`, `verify`; `off` and `l1` twice, in turn.
- **Per item and save**: `T` = seconds per turn and `A` = seconds per turn in stock's function, both in arm `off`;
  `L` = seconds per turn in the item on one lane (arm `l1`), `R` = the part of `L` inside the executor, which other lanes
  can share; `L - R` is capture, merge and the rest of the pass, which they cannot.
  - **G6** has two jobs (the land and the sea flood), so eight lanes help it no more than two:
    **best case = (A - (L - R) - R / 2) / T**.
  - **G10** (both passes of its one key together): **best case = (A - (L - R) - R / 8) / T**.
  - Printed beside it: `(A - L) / T`, what one lane alone saves (better code, no thread).
- **Keep** an item whose best case is at least 0.5 % of the turn on at least one of the two saves; **propose to drop** it
  otherwise. Ratios inside runs of the fast build on a busy workstation: good enough to rule an item out, no speed claim.
- **Expected from the old profiles** `[I]`: `GetPlotsInReachSimple` itself 0.9-1.0 % of the turn on the second save and
  0.4-0.6 % on a turn-200 save (5513, `perf/evidence/5513/oldpc-47e0/top-*.txt`), about 1.5 % with its index, the copies and
  P3's fill: **G6 about 1 % at best on the second save, near the limit on H551.** `VP64P4::Strengths` 0.5-0.7 % and
  `VP64P4::Neighborhood` 0.5-0.6 % of the turn, and the strength pass keeps its additions on the game thread: **G10 about
  0.5 to 0.8 % at best, near the limit.**

## 11. Second reading against stock, before the first build (2026-12-19, impl-5635) `[C]` unless marked

No defect that could change a game was found. What was asked, and what shows it:

| # | Question | Answer, and the counter or arm |
|---|---|---|
| 1 | Does the per-owner access test equal the per-plot one? | `IsFriendlyTerritory` reads `getTeam()` of the plot (its owner's team) and the player only; `IsAtWarWith` and `isMajorCiv` read the owner. `target_mismatches` 0 with `target_compared` > 0 in `verify` |
| 2 | A skipped cache fill, counter, draw or log line? | None: the two plot tests, `CanCross*`, `IsFriendlyTerritory` and `isCoastalCityOrPassableImprovement` are const reads without a cache; the searches stock runs here (`GetPlotsInReachSimple`) do not touch the step finder, so no generation number moves. Behaviour identity in `l1`, `l8`, `l16` |
| 3 | Does anything read the distance map G6 leaves empty? | Only `empty()` and, in P3's verify build, the lookup; G6 is off in that build. `tt` arm identical |
| 4 | Is the neighbour list's order stock's? | The job order is the walk order and the merge keeps first appearances. `nb_mismatches` 0 with `nb_compared` > 0 |
| 5 | Are the strength pairs stock's? | Every pair is recorded in stock's walk and compared in order. `st_mismatches` 0, `st_units_taken` > 0, `st_units_stock` 0 |
| 6 | What do workers read while the game thread writes? | Nothing: the game thread is lane 0 and stays in `Run`. The floods read two vectors; the zone scan reads the snapshot and `m_vPlotZoneID`; the projection reads the map's size and wrap flags through `plotDistance`. `l1`, `l8`, `l16` identical |
| 7 | A refresh inside a refresh? | `CreateDominanceZones` stamps the map first, so the `GetDominanceZoneID` of the unit loop returns at once, as in stock |
| 8 | Is the item refused silently? | The counters count no call the shared guard refuses (interface thread, multiplayer). The count build's lines do: column `core` |

Speed doubts, answered by the count and not by the identity runs:

- G6 tests every revealed plot, stock only those a flood touches; the sea test (`isCoastalCityOrPassableImprovement`)
  is then asked for every revealed land plot.
- G10's strength pass walks every player's units once more to find the plots, civilians included, and projects plots whose
  only unit the pass then leaves out; the strengths themselves stay on the game thread.
- Each refresh starts two small batches; C1 measured 15-20 us for a fork and join.

## 12. Results, 2026-12-19 (impl-5635, workstation)

### 12.1 Host test and builds `[L]`

GAP 08:54-09:05 EST (desk #50729), fork `f6cf11b73` unchanged: it compiled and linked at the first try.

| Step | Result |
|---|---|
| Kernel host test (`run_c4_test.py --asan`) | PASS 14/14: clang-cl x64 with 1, 8, 16 lanes and none, MSVC ASan x64 with 1 and 16 lanes; one checksum `cb1bbb5e6c9d7ad9` for all; each of the three spoiled references fails exactly once |
| Compile check of the two units | 0 errors, 0 warnings |
| x64 fast | rc 0, 0 unresolved, narrowing 0 new; defines `VP64_MT_AI_C1`, `VP64_MT_AI_C4`; DLL `85e9275b` |
| x64 fast, count build (`b7863a21a`, `VP64_MT_AI_C4_MEASURE`) | rc 0, DLL `6e56c596` (never a product) |

### 12.2 The count `[L]`

GAP 10:23-10:40 EST (desk #51012), workstation, other jobs running beside it, count build `6e56c596` (x64 fast, no LTO),
15 headless runs one at a time, all rc 0. Shares inside these runs; **no speed claim**. Whole output:
`server/evidence/5635/countsum-c1.txt` (the rule of section 10) and `countpair-c1.txt` (the check below).

| | H551-T200, 10 turns | VP55-HUGE_0350-B, 6 turns | limit |
|---|---|---|---|
| Seconds per turn, key off | 8.33 | 8.32 | |
| G6: stock, ms per turn | 148.5 (1.78 %) | 174.0 (2.09 %) | |
| G6: one lane, ms per turn | 62.8 | 64.0 | |
| **G6 best case by the rule** | **1.15 %** (pairs 0.99-1.30) | **1.47 %** (1.02-1.91) | 0.5 %: **keep** |
| of it already on one lane | 1.03 % | 1.32 % | |
| G10 neighbour pass, stock, ms per turn | 43.0 (0.52 %) | 24.7 (0.30 %) | |
| G10 strength pass, stock / one lane, ms per turn | 80.0 / 111.4 | 51.3 / 73.9 | |
| **G10 best case by the rule, both passes** | **0.03 %** | **-0.11 %** | 0.5 %: **below** |
| G10 ceiling (neighbour pass's own work taken as free) | 0.36 % | 0.19 % | |
| G10 neighbour pass alone: paired / same ceiling | 0.25 / 0.50 % | 0.15 / 0.28 % | |

- **About nine tenths of G6's best case needs no thread**: it comes from writing the dense arrays directly in place of
  stock's two reach searches. The second lane adds 0.12-0.15 % of the turn at most.
- **The strength pass is slower with the key on**, also on one lane (by 31 and 23 ms per turn): the projection is extra
  work and the additions stay on the game thread.
- **Tiny save** REL55-TINY_0008 (59 turns, 0.13 s per turn, one run per arm): G6 0.86 ms stock, 0.71 on one lane, 0.64
  on eight; neighbour pass 0.67 / 0.39 / 1.01; strength pass 1.10 / 1.26 / 1.37. G6 costs nothing there; G10 costs
  about 0.6 ms per turn with eight lanes.
- **A fault of the meter, found after the run.** With a key on and `VP64_MT_AI_C4_DIR` set, `MaybeFlush` rewrites the
  counters file at most once a second inside the measured call. The neighbour pass is the first item of a rebuild and
  gets nearly all of these writes `[I]`, from the code and from this: all four calls over 100 ms (184, 291, 309,
  1391 ms) are neighbour calls with the key on, with 0.05-0.28 ms in the executor. Stock runs have no such write, so the
  means are biased **against G10**. The game of a player is not touched (no folder set). Two checks, both written after
  the count and so not part of the rule: each call paired over the repeats with the smallest time (G6 0.85 and 1.04 %,
  G10 0.18 and 0.13 %), and the ceiling in the table. No way of reading brings both passes of G10 to 0.5 %. The
  neighbour pass alone would reach 0.50 % on H551 only if its work outside the executor cost nothing.
- **Same game in these runs**: the `stats.db` of every arm equals the first keys-off run of its save (108815, 79433 and
  13283 rows, all tables); verify mode 0 mismatches over 1654 target calls and 107999 zone lists, and no call fell back
  to stock's code. 9-10 and 59 turns on the count build: not the D24.

### 12.3 Decision: G10 is out; G6's one-lane part as a plain fix

- **G10 is out** (MC-B #51097, 2026-12-19; fork commit `e5647995c` on `mt-ai-c4`, local). Sections 1 to 11 describe it as it
  was written and counted. Code and numbers: `server/evidence/5635/g10-dropped.patch`. `CvTacticalAnalysisMap.cpp`/`.h` and
  `VP64SpeedP4.h` equal the base again; the definitions (`VP64MtAiC4.inl`) are now included by `CvTacticalAI.cpp`. The key
  `AiParallelZones` is still in C1's table and does nothing: it must not be offered as an option.
- **G6 without a thread.** Stock runs two general searches per target (`GetPlotsInReachSimple`: a record per plot, an index
  with a stable sort, copies into the map) and P3 copies the step counts into two arrays `[C]`. The port reads every plot
  once and writes the arrays directly. On one lane that already saves 1.03 / 1.32 % of a turn (paired 0.76 / 0.93 %)
  `[L, workstation, shares only]`. Proposed to MC-B as a ticket of its own, together with 5634's one-lane part of G4
  (`mt-ai-c3.md` 6.3): speed layer, no key, also in multiplayer.
- **Then the threads of G6 are worth 0.12 to 0.15 % of a turn at most**, on maps from 4096 plots only, so under the
  limit of section 10. If the plain fix lands, the key `AiParallelTacticalTargets` should go.
- The plain fix is ticket 5835; its code is written, not compiled: section 13.

### 12.4 G6 alone: builds, and the PGO profile

- GAP 10:57-11:05 EST (desk #51140), `e5647995c`: host test PASS 12/12 (clang-cl x64 with 1, 8, 16 lanes and none, ASan
  with 1 and 16), compile check clean, x64 fast rc 0, 0 unresolved, narrowing 0 new, DLL `13a41496` `[L]`. The head
  `a3a9efb2f` adds one `#line` after the last include and no code.
- **Functions that lose their PGO profile** `[C, read in the diff; no release-pgo build was made, so no build log shows it]`:
  C4 changes the source of one profiled function, `TacticalAIHelpers::UpdatePlotDistanceToTarget` (97 calls per turn on
  H551, not hot itself). C1 changes `CvGame.cpp` only (`CvGame::uninit`). The three hot path finder functions
  impl-5633 found (`CvAStar::Reset`, `CvAStar::CreateChildren`, `CvPathFinder::GetMultiplePaths`) are neither's. New functions
  such as the floods have no counts in an old profile: a timing of them needs a retrained one and an arm with the pin's DLL.

### 12.5 D24 of G6 alone `[L]`

GAP 12:01-14:17 EST (desk #51340), workstation, headless, x64 fast DLL `13a41496` (`e5647995c`) against the pin's x86 twin
`115de941`, VP 5.5.1 data, `run_d10.py` tiny (100 turns) and standard (200 turns), key `AiParallelTacticalTargets` on. Huge was
not run. Each arm: writer identity, behaviour identity and cross-load. Reports: `server/evidence/5635/d24-<arm>-report.txt`.

| Arm | Result | Target calls taken / stock | On two lanes | Compared / mismatches |
|---|---|---|---|---|
| verify, 8 lanes | PASS | 32234 / 0 | 28182 | 32226 / 0 |
| 1 lane | PASS | 32132 / 0 | 0 | |
| 8 lanes | PASS | 32324 / 0 | 28176 | |
| 16 lanes | PASS | 32200 / 0 | 28172 | |

On a full machine the second lane cost far more than the work: a finding of its own, 12.6.

The counts are the last state each process wrote, at most a second before its end. Two lanes run on the standard map only:
tiny has fewer than 4096 plots. No arm with the key off was run on this DLL; the count runs (12.2) had one, on the count
build.

### 12.6 Finding: the executor waits without a bound for a helper that gets no core

For every item of the port that uses C1's executor (`VP64MtAi.inl`, `dea0fcb57`), not for C4 alone.

**Measured** `[L]`, the D24 of 12.5. Executor time is the wall time inside the batches of the target distances; the games and so
the batches are the same in every arm (28267 in the four x64 runs of the standard map that play turns):

| Arm | Executor time, s | Per batch in the three long standard runs, ms | Jobs done by helpers |
|---|---|---|---|
| 1 lane | 1.1 | 0.04 | 0 |
| verify, 8 lanes | 3.1 | 0.06 to 0.15 | 20466 |
| 8 lanes | 46.0 | 1.0, 1.1 and 3.1 | 12731 |
| 16 lanes | 1.7 | 0.05 to 0.09 | 21252 |

A batch is two jobs (the land flood and the sea flood of one target), so it asks for one helper whatever `AiWorkerThreads`
says, and both jobs together are 0.04 ms of work on the standard map; a batch goes to a helper from 4096 plots on. The counter
files of every process are in `server/evidence/5635/d24-counters/<arm>/` (`VP64MtAi-<pid>.txt` the executor, `VP64MtAiC4-<pid>.txt` C4).

Eight and sixteen lanes run the same code here (one helper), one after the other; the load of the machine is the only
difference known `[I]`, and it was not recorded. In no arm of this D24 was the pair faster than one lane (the count of 12.2, on
huge maps, saw a gain of 0.12 to 0.15 % of a turn for it).

The eight-lane arm ran while the desk was fullest: the x86 runs, which have none of this code, were slower there too (`x86
continues x86-T50` 403 s against 223 s with one lane and 195 s with sixteen). The results were identical.

**The bound, by reading** `[C]`. `CpuPool::run` submits the helpers, then the game thread claims jobs from the shared cursor
until none is left. So a late helper costs no work: the game thread does it all itself. It does not spin. But then it calls
`WaitForThreadpoolWorkCallbacks(ticket, FALSE)` for every helper, with no time limit, and that waits for helpers that **have
not started yet** as well. Two cases:

1. The helper never got a core before the jobs ran out: the game thread waits for a callback that has nothing to do. With
   two jobs a batch, this was so in **at least 55 % of the eight-lane arm's batches** (12731 helper jobs in 28267 batches) and
   28 and 25 % of the verify and the sixteen-lane arm's. This wait is avoidable.
2. The helper claimed a job and lost its core in the middle: the game thread must wait for it. Nothing bounds this.

How the 46 s divide between the two was not measured `[I]`.

**Proposed mend, not made, not tested**: `TRUE` instead of `FALSE` in `run` (line 293), which drops callbacks that have not
started and still waits for running ones. It looks safe by reading: after the game thread's own loop every job is claimed, a
dropped lane keeps `completed` 0 from `reset`, and the executor's stop path already does the same. It ends case 1 only.

**For a player** `[I]`: any load beside the turn (a browser, a stream, our renderer's own workers) can turn a small gain by
threads into a loss. Batches as short as these (0.04 ms) should not go to a second thread at all.

### 12.7 Verdict (2026-12-19)

- **G10 dropped** by the count. **G6 is correct by every test run here, and the count shows a gain, but it belongs into a
  plain fix** (ticket 5835): nine tenths of it need no thread, and on a full machine the threads cost more than they save
  (12.6). When that lands, the key `AiParallelTacticalTargets` goes, and C4 leaves nothing in the port. C4 is not proposed for beta 10's line.
- **Not done, on purpose** (MC-B #51126): the release-pgo build and the oldpc series of the keyed version, so there is **no
  speed claim** for it. Not done at all: D24 huge, a run in the live game, the move to beta 10's pins.
- Until the key goes, both of C4's keys stay out of any option list.

## 13. Ticket 5835: the plain fix, as it stands (2026-12-19)

**Written and read, nothing compiled, nothing run.** Fork branch `speed-targets` on the beta 10 x64 pin `b44ba16e5`, local in
`C:/c5-64bit-work/5635/fork-plain` (a worktree of `C:/c5-64bit-work/5635/fork`; bundle `speed-targets-50af47c34.bundle`
beside it), two commits by author OberjarlMagnus, patches in `server/evidence/5635/plain-fix/`:

| Commit | Define | Files |
|---|---|---|
| A `0a614bf55` target distances | `VP64_SPEED_TARGETS` | `VP64SpeedTargets.h` (new), `CvTacticalAI.cpp` |
| B `50af47c34` closest-city map by army steps | `VP64_SPEED_CITYPATHS` | `VP64SpeedCityPaths.h`, `.inl` (new), `CvAStar.cpp`, `CvAStar.h`, `CvDistanceMap.cpp` |

The branch is on one disk only, so the patches are the safe copy: applied in order to `b44ba16e5` with `git apply --cached`
(carriage returns stripped from the patch files first) they give the two commits' trees, `460061f3f` and `b418dda4b`
(checked 2026-12-19). A fresh worker needs nothing else from this session; the acceptance is in ticket 5835.

`linecheck55.py --base b44ba16e5` is clean for each commit's files under its own define (it names the other commit's files as
FAIL, because it strips one define only).

What differs from the ports, besides the missing executor, lanes, key and guard `[C]`:

- **A**: one pass over the plots, both floods after each other with one queue, straight into P3's arrays. Nothing is written
  before the last test that can refuse. It stays off in P3's verify, count and spoil builds.
- **B**: no batch. The answers are asked at the first city, then each city's search runs inside stock's own loop, so a
  refusal gives only that city and those after it to stock. The closest-city map read is replayed after the search that makes
  it, not after the whole update. The finder lives in the update's own object, so an update on the game client's other
  thread cannot meet it; its nodes are allocated anew in every update. **That cost is not in the 0.41 / 0.29 % of the
  count**, where the finder was kept. The lock is taken per city, as in stock. It stays off while core debugging is on.

To do, in this order:

1. Two marker rows in `tools/x64-dll/build.py`: `('VP64SpeedTargets.h', ('VP64_SPEED_TARGETS',))` and
   `('VP64SpeedCityPaths.h', ('VP64_SPEED_CITYPATHS',))`. Without them the code is not in the DLL.
2. Host test of A: `plain-fix/run_targets_test.py` (only its Python was compiled). B has none: its search needs the DLL.
3. Compile check, fast build, a verify build with both `_VERIFY` defines. `VP64SpeedTotals.csv` must show checks above 0
   for `TARGETS` and `CITYPATHS` and 0 differences; then one build with each `_SPOIL=1`, which must report differences.
   B's verify does not notice a map read that stock makes and B would not: 5634's count run showed none.
4. D24 tiny, standard and huge (B needs a game in which a city is founded or taken), save corpus.
5. Multiplayer, oldpc and the laptop: one build, a mid-game save at war with ships on both sides, equal digests on every
   turn over at least 30 turns, and the verify build in the same setup with more than 0 checks on both machines. 30 is
   impl-5635's number (H551 asks for A about 97 times a turn); for B a city must change hands or be founded.
6. A/B on oldpc, release-pgo, A and B each alone and together, with **a profile retrained on the new source** (a changed
   function loses its old profile silently, 12.4) and **an arm of the pin's own DLL**. A part whose gain is not shown goes
   out again. B is the doubtful one: its count is under the 0.5 % limit even before the finder's setup in every update.
