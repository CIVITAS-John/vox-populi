# Multithreaded AI port, child C3: the city distance map by path length in parallel (G4; G5 dropped)

Ticket 5634 (epic 5628, D420). Fork branch `mt-ai-c3` (local, not pushed), first commit `81af33e31`, cut from 5632's `mt-ai-c1`
`dea0fcb57` (x64 0.1b9d pin `cd49e5a20`). Define `VP64_MT_AI_C3` (marker `VP64MtAiC3.h`; the define row is already in
`tools/x64-dll/build.py`). Keys `AiParallelDistance` (G4) and `AiParallelGeometry` (G5), environment names
`VP64_AI_PARALLEL_DISTANCE` / `VP64_AI_PARALLEL_GEOMETRY` until ticket 6043, both off by default; lanes from
`AiWorkerThreads` (`VP64_AI_WORKER_THREADS`). impl-5634, account B, 2026-12-17.

## 0. In brief

- **G4** (`CvDistanceMapByPathLength::Update`): every city's step finder flood runs at once on C1's executor, one
  private `CvStepFinder` per lane. The rows are applied on the game thread by stock's own `UpdateDistanceIfLower` and
  `SCityTiebreak`, in stock's player and city order. **Costs are not hard-coded**: the build's `LabDistance` uses literal
  army step scales (100/54/157/213/67) times a base of 120. Here, before each batch, the game thread calls the callbacks
  that `CvStepFinder::Configure` installs (stock `ArmyStepCost` or P5's `VP64P5ArmyStepCost`, and the army validity
  callbacks) for every step of the map and stores the answers in per-edge tables. The workers read only those tables.
- **G5** (`CvDistanceMapByPlots::Update`): the author's kernel. It captures the hex coordinates once, finds each plot's
  closest city with stock's tie rule, and splits the plots into ranges of 256, one range per job.
- A refusal of any kind (a configuration outside the model, the executor refused, a job threw, a city out of order)
  runs stock's code for the whole update.
- `VP64_MT_AI_C3_VERIFY=1` runs both the batch and stock, compares them and keeps stock's result (tests only).
  `VP64_MT_AI_C3_DIR` writes `VP64MtAiC3-<pid>.txt` counters.
- Not taken from the build: the trace files, the "folded" distance variant (`LabGeometryFoldSwitch.inl`), the
  background overlap mode, and the build's proof-or-fallback for the closest-city map read. That read is replaced by an
  exact replay (section 2).
- **State on 2026-12-20 12:26 EST: G4 is kept and has earned its place** by a rule written before the timing: 8 lanes are 1.00 % faster on a huge
  turn than the base without C3 (95 % 0.86 to 1.14), on a machine with free cores (6.9). **G5 is out** (6.2); its key does nothing. Every
  counted and timed game is the same with the key on; D24 on tiny, standard and huge is green (6). Fork head `9cacfc3ea` on the
  pin `cd49e5a20` (local; patches 0001 to 0005 in `server/evidence/5634/`). Not done: build and D24 on the pin `e90b3913f` (6.7).

## 1. Origin and licence `[C]`

- Source: OberjarlMagnus, "VP64 Multithreaded AI" v0.1.0-beta, gameplay revision `676ffbfeb`. The files used are
  `LabDistance.h/.inl`, `LabGeometry.h/.inl`, `LabGeometryFoldSwitch.inl` (read only, not taken), `BetaDistance.h`, and
  the two `Update` functions of `CvDistanceMap.cpp`.
- Licence: the Vox Populi DLL's own licence (`License.rtf`), the same as the DLL.
- The fork commit's author is OberjarlMagnus under their GitHub noreply address.
- **The source copy named in the ticket, `C:/c5-64bit-work/5629/src/`, no longer exists** (2026-12-17 `[L]`). The same
  zip is at `C:/c5-64bit-work/5630/zip/VP64-Multithreaded-AI-676ffbfeb-source.zip`. Its SHA-256 is `ef3800a1…a88beca98`,
  which equals 5629's recorded hash. MC-B confirmed this route on 2026-12-17.
- Only the needed members were extracted (unzip, read only) to
  `C:/c5-64bit-work/5634/src/VP64-Multithreaded-AI-676ffbfeb-source/`. Nothing from it ran.

## 2. The stock functions it replaces, and their side effects `[C]`

### 2.1 G4: `CvDistanceMapByPathLength::Update`

Each city calls `GC.GetStepFinder().GetPlotsInReach(cityPlot, SPathFinderUserData(NO_PLAYER, PT_ARMY_*, NO_PLAYER,
36))`. Every side effect of that call:

| Side effect | Where | In C3 |
|---|---|---|
| Takes and releases the game-core lock | `GetPlotsInReach` | `PathBatch::Build` takes it once, if not held, and holds it until the update ends (stock holds it per search; no other thread takes it between searches while the game thread runs the update) |
| `Configure` writes `m_sData`, the function pointers and `m_iBasicPlotCost` of the shared step finder | `CvStepFinder::Configure` | Skipped on the shared finder. The next search's `Configure` overwrites all of it before anything reads it `[C]` (impl-5634, 2026-12-19, grep at `81af33e31`: every use of `GC.GetStepFinder()` outside C3 calls `GetPath`, `GetPlotsInReach`, `GetMultiplePaths`, `DoesPathExist` or `GetPathLengthIn*`, and each of those configures first; was `[I]`) |
| `m_iCurrentGenerationID++` (node cache version) | `FindPathWithCurrentConfiguration` | Replayed: `Finish` calls `VP64MtAiC3RetireSearch()` once per city, so the shared finder's generation ends where stock leaves it. P5 and P6 memos are stamped with it |
| `Reset()`: node lists cleared, counters, `g_bPathFinderLogging = false`, `g_svPathLog.clear()` + `reserve(10000)` (`MOD_CORE_DEBUGGING` is always defined) | `CvAStar::Reset` | The shared finder's lists stay as the previous search left them. The next search resets them first `[I]`. The two log globals: the batch's update writes no log, and every later search sets them again before use. The private finders run their own copy of `Reset` without that part (`Finder::ResetPrivate`, fork `bd96a910e`; until then a branch inside `Reset`, see 6.5), so workers never touch the globals |
| Debug block: `cvStopWatch`; `g_bPathFinderLogging = (iUnitID == g_iInterestingUnitIDa/b)` (false: both default to `INT_MAX`); `saiRuntimeHistogram[bin]++` | `FindPathWithCurrentConfiguration` | Skipped. The histogram is a global counter that nothing reads. The stopwatch is timing only |
| `ArmyStepCost` (without `MOVEFLAG_IGNORE_ENEMIES`) calls `GC.getGame().GetClosestCityDistanceInPlots(toPlot)` for an owned destination plot. P5's `VP64P5ArmyStepCost` reads an owned plot on either side. **That call rebuilds `m_cityDistancePlots` if it is dirty (a cache fill)** | `ArmyStepCost`, `VP64P5ArmyPlotFlags` | Replayed exactly: each private search records whether stock's callback would have read the map (`PathJob::bReadsMap`, by the read rule of whichever callback `Configure` installed). `Finish` makes one read for the first such city, `GetClosestCityDistanceInPlots(plot)`. Nothing between that search and `Finish` changes what the rebuild reads, and later reads in stock only read. Verify mode checks the prediction against stock's dirty flag (`path_read_mismatches`, under P3) |
| `ReachablePlots::createIndex` (a sorted lookup) | `GetPlotsInReach` | Not built: the update iterates the storage in insertion order and never calls `find` |
| RNG | none | No random draw anywhere in either path (`[C]`, read) |

The cost callback with `NO_PLAYER` never doubles a cost (the doubling needs `ePlayer != NO_PLAYER`). So the per-edge
cost table is filled with `MOVEFLAG_IGNORE_ENEMIES` set on the private finder's copy of the data. That flag skips only
the enemy-city block, and it keeps the calibration itself from reading the closest-city map. The validity table uses
the unchanged data. With `NO_PLAYER`, Mixed returns true, Land returns `!water`, Water returns `water`, and a `NULL`
parent returns true.

### 2.2 G5: `CvDistanceMapByPlots::Update`

The stock function makes only plain reads: `plotDistance`, plot owners, cities, `getCity(id)` and
`getGameTurnFounded` (through `SCityTiebreak`). It has no cache, counter or RNG. The kernel's `Distance` equals
`plotDistance`: `dy` is wrapped by `dyWrap` (`uiRange >> 1`) and x/z are wrapped together by `dx - dz`. `FitsSentinel`
keeps every distance below `SHRT_MAX`, stock's empty value, which stock's tie rule must never meet.

### 2.3 `SCityTiebreak` (both items)

A is the incumbent, B the newcomer; the result 1 means B wins:

1. The plot's owner is A's owner: 1.
2. The plot's owner is B's owner: -1.
3. A's city is not found by id: 1.
4. B's city is not found by id: -1.
5. Otherwise the earlier founding turn wins.
6. A remaining tie returns 0, and A stays.

G4 calls stock's function as it is. G5 re-implements it in `Closest::NewcomerWins` from values captured on the game
thread.

## 3. Design notes

- **The private flood** (`Finder::Flood`) is a copy of `FindPathWithCurrentConfiguration`'s loop without the debug
  block. Without a destination, `IsPathDest` is false and `m_iDestHitCount` stays 0. `Calibrate` refuses any
  configuration with a destination check, extra children, or begin or end hooks.
- **Callbacks in the private flood**: `Finder::Valid` and `Finder::Cost` answer from the tables by the edge slot,
  which is the index in `m_apNeighbors`. An edge not in the table sets `bBad`, and the whole batch is then refused.
  `CanEndTurnAtNode` is true and `NodeAddedToPath` counts steps as turns with moves 0 (stock `CvStepFinder`).
- **Flood radius**: `LinkChild` forbids a step before computing its cost once `m_iTurns + 1 >= 36`. A flood therefore
  covers about 35 steps, and a search that reaches no owned plot reads no map.
- **Calibration cost**: about 6 callback calls per plot and per pass, two passes per update. This runs on the game
  thread. It is the main serial cost of G4 and must be weighed in the measurement (section 7).
- **Memory**: up to 16 private finders, each about the size of the shared one (about 2 MB of nodes on a Huge map
  `[I]`). They are kept until `CvGame::uninit` (`VP64MtAiC3::Release`, after C1's `Stop`). C6 keeps its own finders as
  well.
- **Test builds**: G4 stays off in the path finder's test builds (the `*_VERIFY` and `*_SPOIL*` defines of OPENLIST,
  P5, P6 and P14), because those builds count globals in every search.
- **Grid limit**: G4 refuses a map of more than `SHRT_MAX` plots (16-bit node coordinates). G5 refuses one where
  `width + 2*height >= SHRT_MAX`.

### 3.1 Second reading against stock, before the first build (2026-12-19, impl-5634) `[C]` unless marked

No defect that could change a game was found. What was checked again, and what came of it:

- **The predicted map read and P5's PF13.** Stock's `CreateChildren` leaves out a step that cannot be better (PF13) and
  then asks no cost for it, so a read could have been predicted that stock does not make. It cannot: a node with a
  known cost above 0 was linked through the cost callback earlier in the same search, its plot was read then, and so
  was every parent but the start node, whose neighbours are all new when it is expanded.
- **Speed flaw, mended in its own commit `62a06015c`.** PF13 asks for P5's own cost callback
  (`udCost == VP64P5ArmyStepCost`). A private finder has its own, so it looked up the validity and cost of every step.
  Its validity callback now makes the same test, with the smallest cost taken from the calibrated table, not a number
  in the code. Same rows, less work.
- **Threads.** The game thread is lane 0 and stays in `Run`. Workers read the edge tables and their own finder; of the
  globals they read only `g_bPathFinderLogging` and the two cost weights, which nothing writes meanwhile.
- **Not shown by any check:** the batch holds the game-core lock for the whole update, stock for each search. In a
  game the interface thread may wait once for longer. Headless runs cannot show it.

## 4. Merge notes with C6 (`mt-ai-c6`, 52294494d) `[C]`

C3 and C6 add blocks at the same places, which gives two trivial conflicts (2 and 3):

1. `CvAStar::Reset`: no conflict any more; since `bd96a910e` C3 leaves it alone (6.5), C6 still has its branch there.
2. `CvGame.cpp`: the include block after C1's.
3. `CvGame.cpp`: the release call after C1's `Stop` in `uninit`.

The end of `CvAStar.cpp` (the `.inl` include) and `CvAStar.h` may also need their `#line` numbers set again:
`linecheck55.py --fix` on the merged tree.

## 5. Scripts (`server/evidence/5634/`, run from the worktree root; copies of 5637's, adapted)

| Script | What it does |
|---|---|
| `build_5634.sh fast\|rel` | Builds into `C:/c5-64bit-work/5634/fast-on` or `rel-on` |
| `gap_5634.sh` / `lto_5634.sh` | Desk START/END around the build |
| `bn_5634.sh` | Runs a script below normal priority |
| `privacy_5634.sh` | `fork_identity.py` plus a grep of the commits after `dea0fcb57` |
| `push_5634.sh` | Pushes the fork branch |
| `d24_5634.sh inputs\|run` | 5632's harness, through a temporary copy that reads `C:/c5-64bit-work/5634/inputs` (`pinbin` ee255619, `x86` 115de941, copied from `5646-run/inputs` and checked by SHA-256 on 2026-12-17), because 0986's pin bin is gone. Arms l1, l8, l16, verify; both keys on |
| `counters_5634.py <dir>` | Sums the counters files |
| `job5634.py` (5637's `job5637.py` lacks `import argparse` and stops at its argument parser; fixed here 2026-12-17 `[L]`) / `tb5634.py` / `oldpc_go.sh` / `grant_5634.sh` / `analyze_5634.sh` | The oldpc grade A job, run on an MC-B grant. One DLL; arms `off`, `l1`, `l4`, `l8` (both keys), `g4` and `g5` (one key, 8 lanes). H551-T200, turns 201-220 |

## 6. Results

| Check | Result |
|---|---|
| `linecheck55.py --base dea0fcb57 --define VP64_MT_AI_C3` | OK, 5 files: CvAStar.cpp 2 blocks, CvAStar.h 2, CvDistanceMap.cpp 7, CvDistanceMap.h 2, CvGame.cpp 2 `[L, 2026-12-17 23:1x]` |
| Read check of the names, signatures and access used (CvAStar members, the C1 API, the lock calls, ReachablePlots, CvMap) | Consistent `[C]` (read only, no compiler) |
| `privacy_5634.sh` (`fork_identity.py` plus grep) | Clean. `mt-ai-c3` pushed at `81af33e31` `[L, 23:1x]` |
| Compile check (`tucheck.py`), fork `62a06015c` | rc 0, PCH and the three units, 0 errors, 0 warnings in the tree `[L, 2026-12-19 08:23, GAP #50618]` |
| x64 fast, fork `62a06015c` (81af33e31 + the PF13 repair) | exit 0 at the first try, 0 errors, 0 unresolved, narrowing 0 new, repeatability check OK; DLL `6bc09e7d` (13,979,136 B) `[L, 08:24-08:29]` |
| x64 fast of the count build (`mt-ai-c3-count` `24cf43a8a`, `CL=-DVP64_MT_AI_C3_MEASURE`) | exit 0; DLL `9e8741c4` (13,982,720 B) `[L, 08:29-08:35]` |
| x64 fast of G4 alone: `db8ee001a`, then `bd96a910e` (own copy of `Reset`) | exit 0 both, DLL `8f3a26f1` and `caf2c2cc` `[L, 2026-12-19 10:57-11:03 and 11:29-11:39]`; the second is the D24's DLL |
| x64 release-pgo of `bd96a910e`, 0.1b9d's profile (`175a9855`), LTO #51647 | exit 0 in 662 s, DLL `357679b4`, 0 unresolved, narrowing 0 new `[L, 2026-12-19 14:11-14:23]`; one function lost its profile (6.5) |
| **D24, G4 alone, tiny and standard** (DLL `caf2c2cc` against the pin's x86 twin `115de941`, 5.5.1 data, GAP #51363) | **PASS in all five arms, all three parts**: key off, 8 lanes, verify, 1 lane, 16 lanes. `path_taken` 225 and 0 refused or dropped in each lane arm; verify: 8,650 city searches (22,990,821 rows) compared, 0 different `[L, 2026-12-19 12:07-13:42]`. Reports and counters: `server/evidence/5634/d24-g4/` |
| **D24 huge** (turns 350 to 400, 8 lanes, the same DLL `caf2c2cc`, GAP #51694) | **PASS, all three parts**: `path_taken` 58 (7,124 searches, 22.9 M rows), 0 refused `[L, 2026-12-19 14:34-15:03]`. Reports: `server/evidence/5634/d24-g4huge/`. An earlier run (#51573) is void: its wrapper was stopped |
| With 5844's executor mend: release-pgo of fork `9cacfc3ea` (patch 0005), LTO #51802 | exit 0 in 388 s, DLL `9634866d`, 0 unresolved, narrowing 0 new; the same one lost profile as before `[L, 2026-12-19 15:11-15:18]`. **D24 tiny of this release DLL PASS** with the key off and with 8 lanes (52 updates from the batch, 0 refused; GAP #52182, `server/evidence/5634/d24-g4tiny-release/`) `[L, 2026-12-20 01:49-01:55]`; oldpc times this DLL |
| **Gain, oldpc**: series 2 of 2 (job 20261220-111234-3dde), section 6.9 | **1.00 % faster than the base without C3 (95 %: 0.86 to 1.14), 1.13 % than the key off: by the rule G4 earns its place** `[L, 2026-12-20 11:14-12:25]`. Free cores only |
| Gain, oldpc: series 1 (job 20261220-041657-927c), section 6.8 | NOT SHOWN by its own rule: one disturbed run of the base arm `[L, 2026-12-20 04:19-05:26]` |

### 6.1 Is an item worth keeping? The rule, written before the count (2026-12-19 08:1x EST)

Asked by MC-B (#50533): in seconds per turn, at best, with eight lanes; below 0.5 % of a huge turn the item is proposed
to be dropped. 0.5 % is also about the smallest difference an oldpc series of 6 runs per arm can show on this save
(5630: 0.015 s of 3.2 s).

- **Count build**: define `VP64_MT_AI_C3_MEASURE`, local branch `mt-ai-c3-count` (own commits, never in a normal build).
  It writes one line per rebuild (turn, cities, steps tested, validity and cost callbacks, calibration callbacks, time)
  and the steps tested by every search of the game.
- **Saves**: H551-T200, turns 201-220 (the window of the grade A series) and VP55-HUGE_0350-B, turns 351-358 (5583's
  window). Arms `off`, `l1` (both keys, one lane), `l8`, `verify`; `off` and `l1` twice, in turn.
- **Per item and save**, the first rebuild after the load left out (a game that goes on has none), the plot map's
  rebuild inside a path length rebuild counted only for the plot map:
  - `A` = seconds per turn in stock's update (arm `off`); `T` = seconds per turn of the same run;
  - `L` = seconds per turn in the batch's update on one lane (arm `l1`), `R` = the part of `L` inside the executor (the
    part that can run on other lanes); `L - R` is the capture, the calibration and the row application, which cannot;
  - **best case = (A - (L - R) - R / 8) / T**: eight lanes that share the work perfectly and cost nothing.
- **Keep** an item whose best case is at least 0.5 % on at least one of the two saves; **propose to drop** it otherwise.
  The numbers are ratios inside runs on the workstation: good enough to rule an item out, no claim that it is faster.
- **Expected, from the old profiles (5583 `share.txt`, 5594's count)**: path length 1.6 % of the turn on the second save
  in 6 rebuilds (1 of them after the load), so at best about 1 %; plot map 0.45 %, so at best about 0.35 %: **G5 is
  expected to be dropped; G4 needs about 0.8 rebuilds per turn on H551 to pass there.**
- **The cost of the one known repair** (the PF13 flaw of section 3.1) was 15 lines; it is already in the build that is counted, so
  a near miss is not decided twice.

### 6.2 The count and the decision (2026-12-19 09:29-09:51 EST, GAP #50854) `[L]`

`counts_5634.sh` on the count build `9e8741c4`, VP 5.5.1 data, headless, one process at a time, 11 runs, all rc 0. Full table:
`server/evidence/5634/count-c1-summary.txt`. **Workstation numbers beside two to three other jobs: indications inside a run,
no timing claim.** Seconds per turn there are about 2.3 times those of oldpc.

| Per turn, mean of two runs | H551-T200, turns 200-220 | VP55-HUGE_0350-B, turns 350-358 |
|---|---|---|
| Path length (G4): rebuilds after the first | 9 in 21 turns, 2.62 M steps tested each | 5 in 9 turns, 2.29 M each |
| stock's update (arm `off`) | 77.6 ms = 0.99 % of the turn | 71.2 ms = 1.13 % |
| the batch on one lane (arm `l1`) | 45.2 ms, of which 41.4 ms can be shared out | 53.2 ms, of which 48.0 ms |
| **best case with eight lanes** | **68.6 ms = 0.88 %** (0.82 to 0.94 over the repeats) | **60.0 ms = 0.95 %** (0.93 to 0.97) |
| Plot map (G5): rebuilds after the first | 18, 1.71 M distances each | 12, 1.23 M each |
| stock's update | 22.0 ms = 0.28 % | 22.9 ms = 0.36 % |
| the batch on one lane | 9.7 ms, of which 8.2 ms can be shared out | 11.7 ms, of which 10.0 ms |
| **best case with eight lanes** | **19.5 ms = 0.25 %** (0.24 to 0.26) | **19.9 ms = 0.31 %** (0.31 to 0.32) |

- **By the rule of 6.1: G4 is kept (at least 0.5 % on both saves); G5 is proposed to be dropped (below it on both).** Even
  removing stock's whole plot map update would not reach 0.5 %.
- **A good part of G4's gain needs no thread**: on one lane the batch already takes 32 ms (H551) and 18 ms (VP55) less per turn
  than stock, because the calibrated tables replace stock's callbacks. The one run on eight lanes (H551) had 10.0 ms per turn
  left of stock's 77.6. Not separated: how much of the one-lane gain is the tables and how much the smaller node of the
  private finder.
- The expectation in 6.1 that G4 needs about 0.8 rebuilds per turn on H551 was wrong: it passes with 0.43, as one rebuild
  costs more there than the old profile's 0.12 G cycles suggested.
- 5583's 5 city-change rebuilds in turns 350-359 are confirmed here (5 after the first). The sentence "one rebuild, no city
  changed hands" in `upstream-dll-takes.md` 30.9 does not fit its own 37.4 nor this count.
- **Same game, first evidence (not the D24):** arm `verify` compared 1,347 + 716 rows of cities and 18 + 12 plot maps with
  stock's: 0 mismatches, 0 refused, 0 dropped. The `stats.db` of every arm equals arm `off` of the same save in all 15
  tables (`tools/d10/statscmp.py`; 217,283 and 102,380 rows), and `off` against `l1` differs in exactly the updates' own
  searches (250,753 - 249,406 = 1,347, the sum of the cities over the ten rebuilds). Count build only, 21 and 9 turns.

- **G5 is out** (MC-B #50924; fork commit `db8ee001a`, local): sections 1 to 5 describe it as it was counted. Its code and numbers
  are kept in `server/evidence/5634/g5-dropped.patch`. The key `AiParallelGeometry` is still in C1's table and does nothing:
  it must not be offered as an option.

### 6.3 What G4 saves without any thread (MC-B's question, #50924)

**What it is.** Whether an army may step from one plot to the next, and what the step costs, does not depend on the city in
this update (no player, no unit, the same path type). Stock asks again in every city's search: 0.90 M validity and 0.84 M
cost callbacks per rebuild on H551-T200. The batch asks once per step of the map (147 k callbacks, about 3 ms `[L, workstation]`)
and every search looks the answers up `[C]`.

**What an ordinary fix would need.** The same tables and look-up search, run city after city on the game thread without the
executor, the lanes and C1's guard; a marker of its own; the fallback to stock kept; a D24; and a check in multiplayer,
because there it would be on too (the batch is off there). **What it is worth:** 32 ms of 7.8 s (0.41 %) on H551 and 18 ms of
6.3 s (0.29 %) on VP55 per turn, so less than the lanes add on H551, and below the 0.5 % limit by itself. It would be the
only part that every player gets without a key. Not built, not decided.

### 6.4 Small maps (2026-12-19 10:57-11:21 EST, GAP #51135, count build `9e8741c4`, G4 alone) `[L]`

The two new games of the D24, one run per arm; the same workstation caveat as in 6.2. Full table: `count-small-summary.txt`.

| | Tiny, turns 0-100 | Standard, turns 0-200 |
|---|---|---|
| Rebuilds after the first | 19 | 61 |
| stock's update per turn | 2.94 ms = 1.15 % of the turn | 15.75 ms = 1.12 % |
| on one lane | 1.72 ms | 10.91 ms |
| on eight lanes, as run | 0.74 ms | 5.51 ms |
| **best case by the rule** | **0.93 %** | **0.93 %** |

**Where it costs time:** with one or two cities only. One rebuild there took 1.0 to 2.9 ms in stock; with the key on it took 0.1 to
1.5 ms more (single rebuilds, one measurement each; on one lane one of the four was faster). From 3 cities on every group
was faster, on one lane and on eight. A game has at most a handful of such rebuilds in its first turns, so a lower limit of cities is
not worth a rule. The statistics tables of all arms are identical to the key off (36,853 and 377,682 rows).

### 6.5 The PGO profile of old functions (2026-12-19) `[C]` for the rule and the edit, the release build's own list is open

A release build drops the trained profile of every function whose control flow changed, also when the key is off
(5633's finding, #51148). Until `db8ee001a` C3 had a branch in `CvAStar::Reset`, which every search of the game runs. The same kind of
branch cost C6 exactly that profile (5637's `rel-on/compile.log`: `Reset@CvAStar`, up to 29,738,526 counts). Since `bd96a910e`
the private finder has its own copy and no existing function of `CvAStar` is changed. By reading, two old functions
still change: `CvDistanceMapByPathLength::Update` (its time is nearly all inside the searches) and `CvGame::uninit`
(cold). C1 alone changes none (5632's release log: `hash_mismatch 0`).

**The list from the release build (2026-12-19) `[L]`.** `grep "hash mismatch" rel-on/compile.log` names one function:
`CvDistanceMapByPathLength::Update`, the function the port changes. The base without C3 (5632's release build, `a782d064`)
names none. `llvm-profdata show --counts` puts its weight at 4,197,089 of 47,080,911,736 counts, **0.0089 %** of the training;
`CvGame::uninit`, which was expected by reading, is not in the log and weighs 4,562 counts. So G4 alone needs no newly trained
profile; what the lost profile costs with the key off shows in the oldpc series (arm `off` against arm `c1`).

### 6.6 On a full machine: the batch waits for helpers that never started (2026-12-19)

impl-5635 found (entries #51582, #51612) that the executor of `dea0fcb57` waits without a limit for every helper, also for one that
got no core (`VP64MtAi.inl` line 293, `WaitForThreadpoolWorkCallbacks(ticket, FALSE)`) `[C, the line read by impl-5634]`. MC-B proposes
a ticket of its own for it; no lane becomes a default before that is in.

What G4 shows in its own D24 (tiny and standard, 225 updates with 8,650 searches per arm, workstation shared with up to five other
heavy steps, the arms one after another, so the load differed) `[L]`:

| Arm | Executor time in all | Per update |
|---|---|---|
| 1 lane | 4,729 ms | 21.0 ms |
| 8 lanes | 1,084 ms | 4.8 ms |
| verify, 8 lanes | 869 ms | 3.9 ms |
| 16 lanes (the fullest hour) | 2,234 ms | 9.9 ms |

So G4 kept a gain on a busy machine where G6's batches of 0.035 ms turned into a loss: one update is about 38 searches and 21 ms of
work, large against a late helper. Sixteen lanes were slower than eight; whether from the load of that hour or from the lanes
is not separated `[I]`. These are indications from a shared machine, not timing claims. By reading, G4 does not need every
helper to have run: it accepts a batch only when the executor reports all jobs completed, whoever did them `[C]`.

### 6.7 Moving to the pin `e90b3913f` (checked 2026-12-20, not built)

All proofs above are on the pin **`cd49e5a20`** (fork base `dea0fcb57`), with its x86 twin `115de941`; `main` is on `e90b3913f` since
2026-12-19. Tried in a scratch worktree of the clone `[L]`:

- `git cherry-pick cd49e5a20..9cacfc3ea` on `e90b3913f`: six commits, no conflict, `range-diff` calls all six equal. Kept as the
  local branch `mt-ai-c3-e90` (`e4d5f2520`).
- Of the files the port changes only `CvGame.cpp` differs between the two pins. `CvAStar.cpp`, `CvAStar.h` and `CvDistanceMap.cpp` are the
  same, so stock's step rules and the private copies of them still agree. In `CvPlot.cpp` only the save code changed.
- `linecheck55.py`: one number is wrong there, `#line 15208` in `CvGame.cpp` must be 15211. It stands in C1's block, not in C3's.
- Still to do after the move: a release link with the pin's own profile (`vp64-e90b3913f.profdata`) and its list of lost
  profiles, and the D24 against the new pin's x86 twin, because the pins between change games (#13914, #13915, 5828).

### 6.8 The gain on oldpc (2026-12-20 04:19-05:26, TB_GRANT #52214) `[L]`

Job `20261220-041657-927c`, quiet, headless, i7-6700K (4 cores, 8 logical processors), save H551-T200, timed turns 201 to 220, 12 rounds, five
arms. Evidence: `server/evidence/5634/oldpc-927c/`; the rule was written before: `server/evidence/5634/gain-rule.txt`.
DLLs: the port `9634866d` (arms off, l1, l8); `c1` = the base without C3 `a782d064`; `pin` = `3a027f87`, **0.1b9h1's x64 DLL** (the same
source and profile as 0.1b9's `e5a66a05`, not byte-equal, `release-builds.md`). 5633's series compares with `e5a66a05`: do not set
the two percentages side by side.

**Valid:** 12 good runs per arm; statistics of off identical to l8, l1, c1 and pin (15 tables, 217,283 rows); 120 map updates from the
batch in l1 and in l8, none refused, none in off; the order of the arms turned every round, read from the start times (`order.txt`).
**Disturbed:** the runner's verdict is "undisturbed=False". `windowcheck.py` (bound 0.15 cores, fixed since 2026-11-30) flags two runs of
round 6: l8 (3.137 s, +0.25 cores) and c1 (3.452 s, +1.56 cores), beside Defender, Edge's updater and Explorer.

| Seconds per turn | off | l1 | l8 | c1 | pin |
|---|---|---|---|---|---|
| all 12 runs | 3.0775 | 3.0673 | 3.0518 | 3.1046 | 3.0758 |
| without the flagged runs | 3.0775 | 3.0673 | 3.0440 | 3.0730 | 3.0758 |

| Comparison (95 % interval) | All runs | Without the two flagged runs |
|---|---|---|
| **l8 against off** | **-0.84 %** (-1.40 to -0.27) | -1.09 % (-1.23 to -0.95) |
| **l8 against c1** | -1.70 % (-3.99 to +0.58), **not shown** | **-0.94 %** (-1.04 to -0.85) |
| l8 against pin | -0.78 % (-1.36 to -0.21) | -1.03 % (-1.15 to -0.92) |
| l1 against off (no threads) | -0.33 % (-0.56 to -0.10) | the same |
| l8 against l1 (the threads) | -0.51 % (-1.10 to +0.08), not shown | -0.76 % (-0.97 to -0.55) |
| off against c1 (cost with the key off) | -0.87 % (-3.14 to +1.40), not shown | **+0.15 %** (+0.02 to +0.28) |
| off against pin | +0.05 % (-0.09 to +0.20), not shown | the same |

**By the letter of the rule, over all runs, G4 has not earned its place:** point 1 asks for a sure gain against c1 as well, and the one
disturbed c1 run widens that interval over 0. The rule did not say what happens to flagged runs; that was my omission, and leaving
them out after seeing the result is a choice, not the rule. Who leaves them out must do so everywhere: then point 1 is met (0.94 %,
more than 0.5 %) **and point 4 applies too**: the port costs 0.15 % with the key off, so no merge without a newly trained profile.

**Why the number moved** (looked at afterwards; medians per turn, no run left out, `perturn_5634.py`): of the 610 ms that l8 saves over
the 20 turns, 597 ms lie in the seven turns in which the count had seen the map rebuilt (nine rebuilds, three of them in turn 218) and
13 ms in the other thirteen. That is 66 ms per rebuild: 26 ms without threads, 40 ms by the threads. The executor's own clock
agrees: 54.4 ms per batch with one lane, 12.1 ms with eight (134.7 searches per batch), 42.3 ms less. c1 and pin differ from off by less
than 10 ms in nearly every turn, on rebuild turns and others alike.

The result holds for a machine with free cores. A loaded machine was not measured for G4 (5844 measured the executor alone).

**Ruling (MC-B #52740, 2026-12-20): this series stands as NOT SHOWN.** One new complete series is judged alone, as the last one. Its
rule (`gain-rule-2.txt`, commit `d59a7f2a8`, pushed before any grant) finds disturbed runs from other processes' CPU only: the mean
of the runner's 30-second windows (`quiet/windows.tsv`, column `other_cores`) over the run, limit 0.15 cores in every arm.
`windowcheck.py series` was not used for it because it reads the whole machine's load, the run's own threads included. On the series
above that test takes out the same two runs: l8 round 6 (0.350 cores) and c1 round 6 (1.423); off, l1 and pin lose none; the
nearest below the limit is l1 round 6 (0.145). Normal is 0.03 (`oldpc-927c/counts-by-rule-2.txt`) `[L]`. The test was written down when the
two runs were already known, and counted only after the commit.

### 6.9 The second and last series (2026-12-20 11:14-12:25, TB_GRANT #53235) `[L]`

Job `20261220-111234-3dde`: the same machine, save, turns, DLLs and arms as in 6.8, 12 rounds, judged alone by `gain-rule-2.txt` with
`judge_5634.py`, both unchanged since `d59a7f2a8`. Evidence: `server/evidence/5634/oldpc-3dde/` (`verdict-rule-2.txt`).

**Valid:** 60 of 60 runs good; statistics of off identical to l8, l1, c1 and pin; order of the arms right in all twelve rounds; 120 map updates from
the batch in l1 and l8, none refused, none in off. One run left out by other processes' CPU: l8 round 7 (0.233 cores).

| Comparison (95 % interval) | Valid runs (decide) | All runs |
|---|---|---|
| **l8 against c1** | **-1.00 %** (-1.14 to -0.86) | -0.84 % (-1.21 to -0.48) |
| **l8 against off** | **-1.13 %** (-1.32 to -0.94) | -0.98 % (-1.36 to -0.60) |
| off against c1 (cost with the key off) | +0.14 % (-0.07 to +0.34), not shown | the same |
| l1 against off (no threads) | -0.38 % (-0.62 to -0.14) | the same |
| l8 against l1 (the threads) | -0.76 % (-0.95 to -0.56) | -0.60 % (-0.98 to -0.22) |
| l8 against pin (`3a027f87`, 0.1b9h1's DLL) | -0.89 % (-1.01 to -0.78) | -0.74 % (-1.10 to -0.38) |
| c1 against pin | +0.10 % (-0.02 to +0.23), not shown | the same |
| off against pin (not in the rule) | +0.24 % (+0.05 to +0.43) | the same |

**Both series side by side**, never pooled; each by its own rule (per cent; 95 % interval):

| | Series 1, `...-927c`, rule 1, all runs (decided) | Series 1 without its two disturbed runs (decided nothing) | Series 2, `...-3dde`, rule 2, valid runs (decided) |
|---|---|---|---|
| l8 against c1 | -1.70 (-3.99 to +0.58) | -0.94 (-1.04 to -0.85) | -1.00 (-1.14 to -0.86) |
| l8 against off | -0.84 (-1.40 to -0.27) | -1.09 | -1.13 (-1.32 to -0.94) |
| off against c1 | not usable: c1 round 6 disturbed (1.423 cores) | +0.15 (+0.02 to +0.28) | +0.14 (-0.07 to +0.34) |
| off against pin | +0.05 (-0.09 to +0.20) | | +0.24 (+0.05 to +0.43) |
| Verdict | **NOT SHOWN** | | **earns its place** |

**Verdict: G4 earns its place** (point 1). Point 2, "needs the training", is not shown. Seconds per turn, valid runs: off 3.0802, l1 3.0685, l8 3.0453, c1
3.0760, pin 3.0728.

- **A cost to watch:** with the key off the port's DLL was 0.24 % slower than the pin's; series 1 did not show it (+0.05 %, -0.09 to +0.20).
  A newly trained profile should take it away `[I]`; that has not been tried.
- **Why it is faster:** as in 6.8 the gain sits in the seven turns with a rebuild (medians, no run left out: -625 ms there, +22 ms in
  the other thirteen, `perturn.txt`). Executor per batch 54.6 ms with one lane, 12.2 ms with eight, 134.7 searches.
- **Limits:** a machine with free cores, one save (huge, 139 cities), oldpc's 4 cores. The part without threads (0.38 %) is what the ordinary
  fix of section 6.3 would also give; with that fix in stock, the threads' 0.6 to 0.8 % remain.

## 7. Not verified, and how to finish

- **Open on 2026-12-20 12:26 EST:** the move to the pin `e90b3913f` (section 6.7) with a newly trained profile: release link, list of lost
  profiles, D24 against that pin's x86 twin. It is ticket 5879: the last layer of pin batch 6 (5876), with one training and one link for both.
- Not shown by any of this: the interface thread's wait while the batch holds the game-core lock (3.1), the windowed game, a soak.
- Scripts: `waitgap_5634.py` waits for a desk place, `counts_5634.sh` and `countsum_5634.py` make the count, `gap1_5634.sh` the builds.
