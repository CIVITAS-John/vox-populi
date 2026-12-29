# Epic 5628 C6: the army paths of UpdateAttackTargets in parallel (item G9 of the "VP64 Multithreaded AI" build), ticket 5637

Written 2026-12-16 from 20:30 EST by impl-5637 (account A, workstation). Epic 5628 (D420), child C6, row G9 of
[multithreaded-ai-port.md](multithreaded-ai-port.md) section 4.1. It runs on C1's executor and key accessor
([mt-ai-c1.md](mt-ai-c1.md)). Confidence marks: `[C]` read in the code (the pin's files, the fork branch, the build's
source copy in `C:/c5-64bit-work/5629/src/`, read only, nothing of it run), `[L]` run here, `[I]` inferred. Times are EST.

## 0. In brief

- **Branch:** fork VoxPopuliTeam/VP64 `mt-ai-c6`, cut from C1's `mt-ai-c1` `dea0fcb57` (on the x64 0.1b9d pin
  `cd49e5a20`). Define `VP64_MT_AI_C6` (needs `VP64_MT_AI_C1`; the marker `VP64MtAiC6.h` has its row in
  `tools/x64-dll/build.py` since 5632). Commits:

  | Commit | What | Author |
  |---|---|---|
  | `01cfd154a` | the port: `VP64MtAiC6.h/.inl`, blocks in `CvAStar.h`, `CvAStar.cpp` (`Reset`, the `.inl` at the end), `CvMilitaryAI.cpp` (`UpdateAttackTargets`), `CvGame.cpp` (`uninit`) | OberjarlMagnus |
  | `52294494d` | review notes: the game-core lock is released once the rows are no longer read; every path finder spoil build refused | our own |

  The author is OberjarlMagnus under their GitHub noreply address (the code is adapted from their build); the committer
  is the project's handle. Pushed to VP64 2026-12-16 21:0x (privacy check and `fork_identity.py` clean).
- **Key** `[Performance] AiParallelArmyPaths`, read by C1's accessor from `VP64_AI_PARALLEL_ARMY_PATHS` (`1` or `on`)
  until ticket 6043; it needs `AiWorkerThreads` (`VP64_AI_WORKER_THREADS`) 1-16. Off by default.
- **Guard** `[C]`: `VP64MtAi::ItemOn(ITEM_PARALLEL_ARMY_PATHS)` (key, lanes > 0, not multiplayer, the game core's update,
  `MOD_CORE_DEBUGGING` off), plus `MOD_EVENTS_LIBERATION` off (section 3.3), plus not a path finder test build
  (OPENLIST/P5/P6/P14 verify or spoil: they count every search in globals). Multiplayer always runs stock.
- **The result is stock's bit for bit by construction** `[C]`: each private search runs the step finder's own search
  code with the stock army costs and validity answers on a snapshot taken at the start of the call; section 3 names
  every piece of shared state and why the game stays the same. D24 and the gain: section 6.

## 1. What the build does and what was taken `[C]`

Stock `CvMilitaryAI::UpdateAttackTargets` (`CvMilitaryAI.cpp`, pin line 960) walks the player's cities. For each it
calls `GetArmyPathsFromCity(city, false)` and `(city, true)`: each builds the list of foreign city plots the player
knows (other teams, allied city states left out, `isAdjacentRevealed`), the search data
`SPathFinderUserData(player, PT_ARMY_LAND or PT_ARMY_WATER, NO_PLAYER, INT_MAX)` with `iMaxNormalizedDistance` = the
trade route range of that city and domain and the flags `MOVEFLAG_IGNORE_RIGHT_OF_PASSAGE | MOVEFLAG_IGNORE_ENEMIES`, and
calls `GC.GetStepFinder().GetMultiplePaths(city plot, targets, data)`: one step finder flood without a destination and
the path to every target plot that was closed. The rows are then scored (approach, path quality, attack score) city by
city.

The build (`ArmyPathBatch.inl`, `ArmyPathWorker.h/.inl`, the call site, `ArmyPathBatch::Release` in `CvGame::uninit`)
takes one snapshot before the loop, runs every city's two searches as one batch on its executor with a private
`CvStepFinder` per lane whose callbacks read the snapshot, and hands each city its rows in the loop's order.

Taken (adapted) into `VP64MtAiC6.h/.inl`: the snapshot (`Capture`: per plot water, route, rough, city, land-enterable,
water-enterable; the target plots; the jobs), the job model check (`JobFits`, `GridFits`), the private finder and its
`Collect` (GetMultiplePaths' walk over the closed nodes), the lane workspace, the city-order and turn-slice checks, the
two generation steps per city (the build's `RetireLabTradeSearch`), the verify mode and the release at `uninit`.

Changed against the build:

| The build | VP64 |
|---|---|
| switch `VP64_MT_ARMY_PATH` (compiled default "parallel"), `VP64PlayerOption` | C1's `ItemOn`, off by default; `VP64_MT_AI_C6_VERIFY=1` for verify mode (tests) |
| `m_labPrivate` checked in `CvAStar::Reset`, and a private branch inside `FindPathWithCurrentConfiguration` | the same flag in `Reset` (`m_bVP64MtAiC6Private`, an early return before the path log globals); the private finder runs its own copy of the search loop (`Finder::Flood`), so `FindPathWithCurrentConfiguration` is untouched (its debug block writes `g_bPathFinderLogging` and `saiRuntimeHistogram`) |
| step costs from `LabDistance::EdgeCost` (its own base 120) | the same scales written with `PATH_BASE_COST`, and before every batch each lane's finder runs stock `CvStepFinder::Configure` for the land and the water job and checks that the cost and validity callbacks are the ones the copy models (`VP64P5ArmyStepCost`, `VP64P5ArmyStepValidLand/Water` with P5, else the plain ones), no destination, extra-children, begin or end hook, base cost `PATH_BASE_COST`; else stock runs |
| `PrivateTopology` (own allocation) | `CvAStar::Initialize` on the game thread |
| generation step only | the generation step and P5's destination stamp step (section 3.2) |
| lock held for the whole `UpdateAttackTargets` | held from the snapshot to the last row, released when the batch is refused or dropped (review note, `52294494d`) |
| `std::abort` when the release failed; a trace CSV (`VP64_MT_ARMY_PATH_TRACE`) | no abort (nothing can be building at `uninit`); test counters only (`VP64_MT_AI_C6_DIR`) |

Not taken: `LabArmyKeys.h` (the build's four-way open queue). It belongs to the mixed flood (G8, C5) and is not used by
the army path worker; C5 left it out because our open-list package already pops the same order (mt-ai-c5.md 3.3).

## 2. The stock functions it replaces, and their side effects `[C]`

Per city, the batch replaces the two `GetArmyPathsFromCity` calls. What runs in stock and is skipped:

| Stock call | What it reads or writes | Kept how |
|---|---|---|
| `GetArmyPathsFromCity`: the target loop | `getTeam`, `GetMinorCivAI()->GetAlly`, `firstCity/nextCity`, `CvPlot::isCity`, `isAdjacentRevealed` (reads) | made once in `Capture`; the same answers while nothing changes them (3.3) |
| `CvPlayerTrade::GetTradeRouteRange` (const) | traits, team range, city and player modifiers, corporation (reads) | made once per city and domain in `Capture` |
| `GetMultiplePaths`: the game-core lock | taken if not held | the batch takes it for the snapshot and holds it to the last row |
| `Configure` | the step finder's `m_sData`, callbacks, `m_iBasicPlotCost` | not observable (3.2) |
| `VP64TradeLookup` / `VP64TradeStore` (trade package) | return before any write for army path types | nothing to keep |
| P5 PF15 destination stamp | `++uDestStamp` (with its wrap), slot fills | the stamp steps as stock's (`RetireStepSearch`); slot contents are stamp-guarded |
| `FindPathWithCurrentConfiguration` | `m_iCurrentGenerationID++`, `Reset`, the flood, the debug block (`g_bPathFinderLogging = ...`, `saiRuntimeHistogram[bin]++`, a stopwatch) | the generation steps as stock's; the debug globals: the histogram is never read, the logging flag stays false (both interesting unit ids are `INT_MAX`) |
| the flood's callbacks: `VP64P5ArmyStepCost` / `ArmyStepCost` | `isRoute`, `isRoughGround`, `isWater`, `isCity`; with `MOVEFLAG_IGNORE_ENEMIES` never `GetClosestCityDistanceInPlots` (its lazy distance map is not touched) | the same reads in `Capture`, for every plot |
| `VP64P5ArmyStepValidLand/Water` -> `ArmyStepValidLand/Water` -> `ArmyCheckTerritory` | `isRevealed`, `isWater`, `isMountain`, `CanCrossMountain`, `isCoastalCityOrPassableImprovement` (-> `isCoastalLand` with the cached flag, `IsImprovementPassable`, `IsFriendlyTerritory`), `isIce`, `CanCrossIce`; territory is TRUE for every plot under `MOVEFLAG_IGNORE_RIGHT_OF_PASSAGE` (all earlier branches return TRUE too) | the same reads in `Capture`; all are plain reads (no lazy fill) |
| P5 memo (`uCostGen`, `uValidGen`, flags) | per plot, stamped with the search's generation | read only on stamp equality: stale entries are never read (3.2) |

**Side effects that a later reader sees: none.** No random number is drawn on these paths (grep of `CvAStar.cpp` army
callbacks and `CvMilitaryAI.cpp`), no Lua hook is raised by the search, and no game object is written.

**Why each row equals stock's** `[C]`: the private finder is a `CvStepFinder`; it runs `Reset`, `GetBest`,
`CreateChildren`, `LinkChild`, `NodeAddedToPath`, `AddToOpen`, `UpdateOpenNode` and `UpdateDownstreamNodes` of the
pin, so the open-list order (the open-list package's heap: total cost, heuristic, y, x, stop flag; no ties) and the
link rules are stock's. Its callbacks answer as stock's for the jobs' flags: costs 54 / 157 / 213 / 67 / 100 % of
`PATH_BASE_COST` in stock's order of tests; validity by the plot alone, TRUE for the start node; the heuristic is never
computed without a destination (`NodeAddedToPath` needs `isValid(m_iXdest, m_iYdest)`), so leaving it out is exact.
Stock's P5 runs PF13 (a child whose known cost is at most the node's plus the smallest step is skipped); the private
finder does not, and LinkChild returns `NS_OBSOLETE` or `NS_FORBIDDEN` for exactly those children before any write, so
the node and heap operations are the same (independent review, section 5). `Collect` is GetMultiplePaths' walk: the
same turn tests, a target plot takes the one closed node on it (each node is closed once: the step finder never
reopens a closed node), the same `SPath` fields (`iTotalCost`, `iNormalizedDistanceRaw` with the same integer
expression, `iTotalTurns`, `sConfig` = `m_sData`, `iTurnSliceGenerated` = the snapshot's slice, checked equal at each
city), the same 10,000-node failsafe and the reversed plot list; the key is the plot index (`Capture` checks
`GetPlotIndex() == x + y * width` for every plot).

## 3. Shared state, threads and determinism

### 3.1 Threads `[C]`

The game thread takes the snapshot (`Capture`), prepares one private finder per lane (`CvAStar::Initialize` when the
map size changed; the `Configure` check), and calls C1's `Run` (it is lane 0). Job j writes only row j. Each lane
uses only its own finder (nodes, open heap, closed and child lists, `m_sData`) and reads only the snapshot and the job
list. `Run` joins every job before it returns; the game thread then hands the rows out in the loop's order. So the
rows do not depend on the lane count or on which lane ran which job (lanes 1, 8 and 16 in D24, section 6).

What a worker could touch outside its finder, and how it is kept out:

- `CvAStar::Reset` writes `g_bPathFinderLogging` and `g_svPathLog`: a private finder returns before them
  (`m_bVP64MtAiC6Private`).
- `FindPathWithCurrentConfiguration`'s debug block (`g_bPathFinderLogging`, `saiRuntimeHistogram`): not called; the
  private loop is its search loop for a search without a destination and without begin, end and destination hooks.
- `CreateChildren`'s package blocks: P14, P6 and P5's PF4 run only for `udCost == PathCost`, PF13 only for
  `VP64P5ArmyStepCost`, PF12 only with extra children (none); `LogNodeAction` reads `g_bPathFinderLogging` only, and
  no thread writes it during a batch (every search entry point takes the game-core lock, which the game thread holds).
- Test builds that count every search in globals (OPENLIST verify/spoil, P5, P6, P14 verify/spoil): C6 is off.
- Allocation: the DLL's heap is serialized (`HeapCreate(0)`), the CRT heap is thread-safe; `FMALLOCALIGNED` runs only
  on the game thread (`Initialize`).

### 3.2 The shared step finder `[C]`

Stock's two searches per city leave the step finder (`GC.GetStepFinder()`) changed; with the batch they do not run.

| State | After stock's search | With the batch | Observable later? |
|---|---|---|---|
| `m_iCurrentGenerationID` | +1 per search (0 skipped) | +1 per answered search (`VP64MtAiC6RetireSearch`) | equal values |
| P5 `uDestStamp` | +1 per `GetMultiplePaths` (wrap: slots cleared, 1) | the same step (`RetireStepSearch`) | equal values |
| P5 memo entries, destination slots | stamped with that search | older stamps | no: read only on stamp equality; after the 32-bit counter wraps a stale stamp could match, as it already can in stock (review note 3) |
| nodes, open, closed and child lists, `m_pBest`, counters, start and destination | that search's | the previous search's | no: every user of the step finder starts with `Configure` and a search whose `Reset` clears every listed node; no reader of these outside a search exists (grep: `VP64ClosedNodes` and the missionary reader use the two-layer finder) |
| `m_sData`, callbacks, `m_iBasicPlotCost` | army water of the last city | the previous user's | no: set by the next `Configure` |

### 3.3 Timing: the snapshot is taken before the loop `[C]`

Stock runs each city's searches after the previous city's scoring. The snapshot is the same only if nothing in the loop
body changes a search input (plots' route, water, rough, city, revealed state, ownership, improvements; the cities;
the minor allies; the trade ranges; the turn slice). The loop body calls `IsPlayerValid`, `SetWaypoints`, P7's approach
memo and `P7EvaluateTargetApproaches` (or `EvaluateTargetApproach`), `P7ForwardPathIsGood`/`ArmyPathIsGood`,
`ScoreAttackTarget`, `SPath::invert`; a scan of these and their callees (`isValidMovePlot`, `HasAccessToArea`,
`GetOtherPlayerImprovementDamage`, `canSeePlot`, `GetClosestCity*`, `IsFriendlyTerritory`, `IsActiveQuestForPlayer`,
`GetPlayerToLiberate`, `IsTryingToLiberate`, `CountTerrain`, `IsHasResourceLocal`, `getEconomicValue` and others) found
no write of those inputs and one Lua hook: `GetPlayerToLiberate` -> `CanLiberatePlayer` raises `PlayerCanLiberate`
under `MOD_EVENTS_LIBERATION`, and a script could change anything. So C6 is off when that option is on (as the build
did). `GetClosestCityDistanceInPlots` may rebuild its lazy distance map, which no search input reads. `Take` also checks
at each city that the city is the next job's and that the turn slice is the snapshot's; otherwise stock runs for the
rest of the call. Verify mode runs both and compares every row (section 6).

### 3.4 The lock `[C]`

Stock's `GetMultiplePaths` takes the game-core lock for each search when the caller does not hold it. The batch takes it
(if not held) before the snapshot and releases it after the last city's rows are taken, or when the batch is refused
or dropped; stock's searches after that take it themselves. Holding it is what keeps the UI thread (Lua path queries)
from changing state between the snapshot and the rows.

### 3.5 Where it overlaps C5 and C7b (both also change `CvAStar.cpp`) `[C]`

- `CvAStar.cpp`: C6 adds an early return in `CvAStar::Reset` and the `.inl` include at the end of the file. C5
  (`mt-ai-c5`) changes `FindPathWithCurrentConfiguration` (the flood request) and adds its `.inl` include; C7b
  (`mt-ai-c7b`) adds `StepDepth` in `FindPathWithCurrentConfiguration`, hooks in `UnitPathInitialize` and
  `UpdateNodeCacheData`, a header include near the top and its `.inl` include at the end. The end-of-file includes of
  C5, C7b and C6 touch the same place: a merge keeps all three (text conflict only). No hunk of C6 touches a C5 or C7b
  hunk otherwise.
- `CvAStar.h`: C6 adds `VP64MtAiC6RetireSearch` after `GetCurrentGenerationID` and the member
  `m_bVP64MtAiC6Private` after `m_bChangePortCitiesChecked`; C5 and C7b add declarations to `CvPathFinder` /
  `CvStepFinder`. No shared hunk.
- Behaviour: C6's private searches never enter `FindPathWithCurrentConfiguration`, so C5's flood request and C7b's
  `StepDepth` (both on the shared step finder) are not involved. C5's flood serves the tactical `PT_ARMY_MIXED`
  searches, C7b's G20 the city connection searches: other path types, other callers.
- `CvMilitaryAI.cpp`: P7 (pin) and C6 only; `CvGame.cpp`: C1's stop, then C6's `Release` (C7b adds counters in
  `CvGame::update` and `uninit`, separate hunks).

## 4. Memory and cost `[I]`

Measured 2026-12-18 `[L]` (6.1): the server's peak working set on the huge save grows by 11 MB at 4 lanes and 23 MB at 8, about
3 MB a lane. That is twice the estimate below, so 16 lanes may cost about 45 MB `[I]`, not 24.

One private finder per lane used (at most `min(jobs, lanes)`), kept between calls: about 1.5 MB on a Huge map
(128 x 80 = 10,240 nodes of about 100 B plus 6 neighbour pointers each), so up to about 24 MB at 16 lanes, freed at
`CvGame::uninit`. The snapshot is 2 B per plot. With the key off the only cost is one `ItemOn` per
`UpdateAttackTargets` call (the `ArmyPaths` object's constructor). With the define on and the key off the loop does
`Take` (returns at once) and assigns stock's two rows into empty maps: the same values.

## 5. Independent review `[C]`

A read-only review agent (2026-12-16 20:52-21:01, given the diff and the stock code, not this file) found no blocker and
nothing that must be fixed; five notes: (1) the lock was held through the scoring after the loop: fixed in
`52294494d`; (2) the test-build list missed OPENLIST/P6/P14 spoil defines, unreachable in a private search: added in
`52294494d`; (3) after a 32-bit generation wrap stale P5 memo stamps could match, as in stock (3.2); (4) maps above
32,767 plots always run stock (`GridFits`; node coordinates are 16-bit): a limit for the massification ideas; (5) the
lane workspace is a function static: on the normal path `Release` empties it at `uninit`, and the server's
`TerminateProcess` runs no destructors. It checked as fine: the cost and validity copy, PF13 and PF15, `Collect`, tie
order, overflow guards (`JobFits`), timing with liberation events off, the step finder state, thread safety, lanes,
failure paths, verify mode, define off text (`#line`).

## 6. Results

| Check | Result |
|---|---|
| `linecheck55.py --base cd49e5a20 --define VP64_MT_AI_C1,VP64_MT_AI_C6` at `01cfd154a` | OK, 4 files (CvAStar.cpp 2 blocks, CvAStar.h 2, CvGame.cpp 5, CvMilitaryAI.cpp 3) `[L, 2026-12-16 20:4x]` |
| tucheck (5639's `tucheck.py`, template `5632/fast-on` + `VP64_MT_AI_C6`): `CvAStar.cpp`, `CvMilitaryAI.cpp`, `CvGame.cpp` | exit 0, 0 errors, 0 warnings in the tree `[L, 20:4x]`; `CvAStar.cpp` again after `52294494d` exit 0 |
| privacy (`privacy_5637.sh`) and `fork_identity.py` | clean; `mt-ai-c6` pushed at `52294494d` `[L, 21:0x]` |
| rerun 2026-12-17 18:2x after main f780d4f78 merged (account B): linecheck55 (same command), tucheck of the three units with `--define VP64_MT_AI_C6` and without it | linecheck OK (4 files); tucheck exit 0 both ways, 0 errors, 0 warnings in the tree; `mt-ai-c1` still `dea0fcb57` (no rebase needed) `[L]` |
| x64 fast (`gap_5637.sh`, GAP #46728, entry 82 of hold #46707) | fork `52294494d`: exit 0 in 134 s (`--jobs 4`, below normal), 0 errors, 0 unresolved; marker defines end with `VP64_MT_AI_C1`, `VP64_MT_AI_C6`; DLL `27786a37` (13,969,408 B), repeatability check OK `[L, 2026-12-18 00:41-00:43]` |
| x64 release-pgo (`lto_5637.sh`, LTO #46733, entry 83) | fork `52294494d`: exit 0 in 332 s, 0 errors, 0 unresolved; profile vp64-cd49e5a20 (175a9855), 54 of 30175 functions unmatched (0.179 %, current; C1 alone had 26); narrowing 0 new (796 sites, 13 gone); DLL `97824c77` (17,295,360 B), repeatability OK `[L, 2026-12-18 00:43-00:49]` |
| D24 inputs (`d24_5637.sh inputs`) | 0986's pin server bin is deleted (MC-B #46569): the inputs step runs 5632's `mtai_id.py` from a generated copy whose `SRV_BIN` is 5646's hash-checked copy `C:/c5-64bit-work/5646-run/inputs/pinbin` (server.exe `ee255619`, checked by the harness); x86 twin `115de941` from `C:/c5-64bit-work/5632/in/x86` `[L, 2026-12-18 00:5x]` |
| **D24 l1 / l8 / l16 / verify** on the workstation (`d24_5637.sh run`, release-pgo `97824c77` against the x86 twin `115de941`, SLOT #46736 to #46741) | **PASS, PASS, PASS, PASS**: tiny and standard, parts 1-3 (writer, behaviour, cross-load) in every arm; 924 / 914 / 890 / 894 s; no refused line. The huge game was not run (`--allow-subset`). Evidence `server/evidence/5637/d24ws/` `[L, 2026-12-18 00:52-01:52]` |
| Did the batch really serve the games? (C6 counters, 24 server processes per arm) | l1, l8, l16: 16,200 calls, 16,200 batches built, 0 refused, 0 dropped, 63,082 rows taken, 0 rows from stock, 333,921 paths, the same numbers in all three arms. verify (8 lanes): 63,082 rows compared with stock's, **0 mismatches** `[L, 2026-12-18]` |
| Gain, oldpc (6.1) | about 2 to 3 % of the turn at 4 or 8 lanes on one huge save, in two series, both marked as disturbed; no gain claimed at 1 lane; same game `[L, 2026-12-18]` |

### 6.1 The gain: two series on oldpc, 2026-12-18 `[L]`

Both series: one release-pgo DLL `97824c77` in server `ee255619`, headless huge game from H551-T200, timed turns 201-220, AI
logging off, statistics logging on, 6 rounds interleaved with rotated order, 24 of 24 runs good. The arms differ only in the
key and the lane count. O2 = job `20261218-023009-98cc` (02:31-02:59), O3 = its repeat `20261218-030511-d931`
(03:06-03:33). Evidence `server/evidence/5637/oldpc-98cc/` and `oldpc-d931/`; statistics `pool_5637.py` and `perf/tbjobs/analyze.py`.

| Arm | O2 s/turn (sd) | O2 against off | O3 s/turn (sd) | O3 against off | Flagged runs left out, O2 / O3 |
|---|---|---|---|---|---|
| off | 3.157 (0.020) | | 3.170 (0.039) | | |
| l1 | 3.126 (0.037) | -31 +- 41 ms, -0.98 %, not significant | 3.128 (0.016) | -43 +- 42 ms, -1.34 %, barely significant | -1.45 % / -0.64 % (not significant) |
| l4 | 3.076 (0.017) | -82 +- 25 ms, -2.58 % | 3.088 (0.012) | -83 +- 42 ms, -2.61 % | -2.65 % / -1.91 % |
| l8 | 3.069 (0.011) | -88 +- 22 ms, -2.79 % | 3.086 (0.018) | -84 +- 41 ms, -2.66 % | -2.79 % / -2.14 % |

(+- is the 95 % interval. "Flagged" is the standard `windowcheck.py`: O2 l1 round 5 and l4 round 3; O3 off rounds 4 and 6 and l8 round 6.)

- **What the data carries: the turn is about 2 to 3 % shorter at 4 or 8 lanes on this save**, significant in both series, with
  and without the flagged runs. **Neither series is a clean grade A**: the runner marks both `undisturbed: false` (other load
  over the bound in 7 of 50 and 10 of 51 windows of 30 s, at most 0.37 and 0.43 cores, mostly Defender's background work). The
  load fell mostly on the off arm (O2: the windows touch 4 of 6 off runs and one or two of each other arm; O3: two of the
  three flagged runs are off), which makes the gain look larger. Leaving out every O2 run such a window touches gives -2.2 %
  (l4) and -2.1 % (l8), with only two off runs left; that cut was chosen after seeing the data.
- **Nothing is pooled.** The rule for the repeat was committed before it ran (`pooling-rule-O3.txt`): pool only if the repeat is
  undisturbed. It was not. `pool_5637.py` prints a pooled block for two series all the same; it is not a result.
- **One lane: no gain claimed.** The two series do not agree on it.
- **Why it is faster.** C6's counter times the executor's batch (without the snapshot and the scoring). Per turn, O2 / O3: 75.6 /
  74.9 ms with one lane, 27.3 / 27.5 ms with four, 25.9 / 26.0 ms with eight. Searching in parallel therefore saves 47-50 ms a
  turn, about 1.5 %, and the measured turns agree: l4 against l1 is -51 +- 40 and -40 +- 18 ms, l8 against l1 -57 +- 41 and
  -42 +- 22 ms. The rest of the gain against off is not explained by a measurement: stock's own time in these searches was
  not taken, so a private search that is cheaper than stock's is `[I]`, and part of the rest is the disturbed off arm.
- **More than four lanes brings nothing here**: l8 against l4 is -7 +- 19 and -2 +- 20 ms. A call has 7.4 jobs on average
  (33,768 in 4,536 calls) and used 3.8 lanes on average with eight allowed, 2.7 with four.
- **The batch served every call**: 33,768 rows taken, 0 from stock, 0 refused in each key-on arm of each series.
- **Same game**: the round 1 statistics of off against l1 and off against l8 are identical in both series (15 tables, 217,283
  rows). l4 was not compared.
- oldpc's Defender background load made two quiet series in a row `undisturbed: false` at night, with no scan scheduled and
  Defender idle just before the second one: a 28-minute series there may not get a clean mark by repeating alone.

## 7. Not verified

- A clean grade A figure: both series were disturbed (6.1). The gain on other saves, map sizes or the standard game; any gain in the windowed product.
- D24 ran the tiny and standard games only; a huge map is covered by the oldpc series' round-1 comparison (section 6), not by D24.
- The "off" side of D24 is the x86 twin without C6 (stock), not this DLL with the key off; the oldpc series compares the same DLL with the key off and on.
- Multiplayer (always stock by the guard) was read in the code, not run. No windowed game was run with the key on.
- (History: the interim hand-back of 2026-12-17 07:0x had nothing built or run; its places and its grant 5637-O1 lapsed unused.)

## 8. Scripts

`server/evidence/5637/` (own code, run from the worktree root): `clone_5637.sh` (own `--shared` fork clone, handle
identity, fetches `mt-ai-c1`, `mt-ai-c5`, `mt-ai-c7b`), `edit_fork.py` (the blocks by unique anchors, `#line 0`
placeholders, then `linecheck55.py --fix`), `commit_5637.sh <message file> [author]`, `build_5637.sh fast|rel`,
`gap_5637.sh` / `lto_5637.sh` (desk 0136 START/END around the build), `deskwait_5637.sh`, `bn_5637.sh`,
`privacy_5637.sh`, `push_5637.sh` (new branch by name, fast-forward only), `d24_5637.sh inputs|run` (5632's harness,
arms l1, l8, l16, verify), `counters_5637.py <dir>`, `tb5637.py arms|inputs|submit`, `job5637.py` (oldpc gain: one
DLL, arms off, l1, l4, l8 differ only in `VP64_AI_PARALLEL_ARMY_PATHS` and `VP64_AI_WORKER_THREADS`), `oldpc_go.sh`
(grant checks: memprobe >= 6 GB, VNC viewer, tb status, RTSS, branch pushed), `grant_5637.sh`, `analyze_5637.sh`.
