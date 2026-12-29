# Epic 5628 C2: trade path searches in parallel and trade bounds (items G2 and G3 of the "VP64 Multithreaded AI" build), ticket 5633

Written 2026-12-17 from 22:40 EST by impl-5633 (account B, workstation). Epic 5628 (D420), child C2, rows G2 and G3 of
[multithreaded-ai-port.md](multithreaded-ai-port.md) section 4.1. It runs on C1's executor and key accessor
([mt-ai-c1.md](mt-ai-c1.md)) and follows C6's form (`research/08-performance/mt-ai-c6.md` on branch `task-5637`).
Confidence marks: `[C]` read in the code (the pin's files, the fork branch, the build's source copy), `[L]` run here,
`[I]` inferred. Times are EST.

## 0. In brief

- **Branch:** fork VoxPopuliTeam/VP64 `mt-ai-c2`, cut from C1's `mt-ai-c1` `dea0fcb57` (on the x64 0.1b9d pin
  `cd49e5a20`). Define `VP64_MT_AI_C2` (needs `VP64_MT_AI_C1`; the marker `VP64MtAiC2.h` has its row in
  `tools/x64-dll/build.py` since 5632). Work clone `C:/c5-64bit-work/5633/fork`.

  | Commit | What | Author |
  |---|---|---|
  | `040efcd9c` | the port: `VP64MtAiC2.h/.inl`, blocks in `CvAStar.h`, `CvAStar.cpp` (`Reset`, `CreateChildren`, the `.inl` at the end), `CvTradeClasses.cpp` (`UpdateTradePathCache`, `UpdateFurthestPossibleTradeRoute`), `CvGame.cpp` (include, `uninit`) | OberjarlMagnus |
  | `97f821a63` | review notes: bound (b) off in verify mode; a refused or river-missed batch keeps the lanes' finders | our own |
  | `90b508c9c` | a kept result is checked once per memo generation, not twice (section 4b) | our own |
  | `2bcbf9383` | test counters and the test switch for the lower limit | our own |
  | `0b5278b62` | a batch needs at least 8 searches (section 4a) | our own |
  | `2ef4be413` | ticket 5844's executor change: a helper that has not started is not waited for | our own |

  The last four (2026-12-19) are not on the fork: they are in the work clone and as patch files in
  `server/evidence/5633/patches/`. The author of the port is OberjarlMagnus under their GitHub noreply address (the code is adapted from their build); the committer
  is the project's handle. The first two were pushed to VP64 2026-12-17 23:4x (privacy check and `fork_identity.py` clean).
- **Keys** (C1's accessor; environment names until ticket 6043; not in the pin):
  - `[Performance] AiParallelTrade` from `VP64_AI_PARALLEL_TRADE` (`1` or `on`). It needs `AiWorkerThreads`
    (`VP64_AI_WORKER_THREADS`) 1-16.
  - `[Performance] AiTradeBounds` from `VP64_AI_TRADE_BOUNDS`.
  - Both are off by default.
- **Guard** `[C]`: `VP64MtAi::ItemOn(...)` (the key, lanes, not multiplayer, the game core's update,
  `MOD_CORE_DEBUGGING` off), plus not a test build of the path finder or the trade package (OPENLIST, P5, P6 and P14
  verify or spoil, OPENLIST_MEASURE, TRADE verify or spoil). Multiplayer always runs stock.
- **Test switches** (test only, never in a player's setup):
  - `VP64_MT_AI_C2_VERIFY=1` computes every search both ways and uses stock's rows (with `AiTradeBounds` on, the worker
    rows carry bound (a); bound (b) is off in verify mode, since `97f821a63`). Counters `compared` and `mismatches`.
  - `VP64_MT_AI_C2_DIR=<folder>` writes `VP64MtAiC2-<pid>.txt` with the counters; since `2bcbf9383` also the times of
    the searches, the plans and the TR7 walks (with the keys off too) and the calls by searches left.
  - `VP64_MT_AI_C2_MINJOBS=<n>` replaces the lower limit of 8 searches per batch.
- **State on 2026-12-20:** measured on oldpc against 0.1b9's own DLL (section 6.4, grade B, one huge save, a quiet 4-core machine) `[L]`.
  - `AiParallelTrade` with 4 lanes: **-1.71 % of the AI turn (95 % CI -1.84 .. -1.58 %)**, a lower bound (the profile was trained with the keys off).
  - `AiTradeBounds` alone: **no gain by the rule** (-0.16 % against the pin, CI -0.36 .. +0.03 %).
  - The code compiled in with both keys off: no loss shown (+0.04 %, CI -0.13 .. +0.21 %), once the profile is trained on the branch.
  - Games identical in all arms; D24 PASS; 150,728 searches compared with stock's, 0 different.
  - Both keys stay off by default (D420). The branch is on the 0.1b9 pin `cd49e5a20`; the speed on pin `e90b3913f` is inferred, not measured (section 7).

## 1. What the build does and what was taken `[C]`

**Source.** The source is OberjarlMagnus's "VP64 Multithreaded AI" v0.1.0-beta, gameplay revision 676ffbfeb. The files
are `LabTrade.h/.inl`, `LabTradeRange.h`, `LabTradeBounds.inl`, and the call sites in `CvTradeClasses.cpp` and
`CvAStar.cpp`. The licence is the build's `License.rtf`; see [multithreaded-ai-port.md](multithreaded-ai-port.md) for
its terms and the release digest.

**Source copy.** The brief names `C:/c5-64bit-work/5629/src/`, which no longer exists on 2026-12-17. This port read the
copy of ticket 5630 instead: the zip `C:/c5-64bit-work/5630/zip/VP64-Multithreaded-AI-676ffbfeb-source.zip`, SHA-256
`ef3800a1c097c4f931485c3acf934ec2c94127241918b0a652ccbc3808beca98`. That equals the release digest recorded in the
port file. It was extracted to `C:/c5-64bit-work/5630/src/`, and only read: nothing of it ran. The later 0.2Alpha series
was deleted by its author ([mt-ai-02alpha.md](mt-ai-02alpha.md)), so C2 is ported from 0.1.

What the build does for G2:

- **Snapshot.** It captures a grid of cells per plot. Each cell holds land, sea, enemy city, enemy port, city,
  destination, woods, rivers, crossing, penalty, route, yield and water cost.
- **Searches.** Private finders with snapshot callbacks run every origin's water and land search on workers.
- **Hand-back.** A `Batch::take()` hands the rows back in the loop's order. This bypasses our trade package (TR3/TR4
  of 4808, [speedup-trade.md](speedup-trade.md)).
- **Generation.** It steps only the shared finder's generation id.
- **Optional parts.** It has an optional bucket-queue flood (`LabTradeQueue`), row reuse across calls in a turn
  (`LabTradeReuse`), and route scoring on workers (`LabRouteScore`).

For G3 it has two parts:

- **(a)** In private trade searches it skips a child whose known cost is greater than 0 and at most its parent's known
  cost plus the smallest step.
- **(b)** In the TR7 fast walk of `UpdateFurthestPossibleTradeRoute` it skips a destination whose cached raw length is
  not above the longest so far.

**Taken and reworked.**

- **The searches on workers,** with a private `CvStepFinder` per lane, as C6 does. The flood is the step finder's own
  open list, `CreateChildren` and `LinkChild`. The callbacks are line-for-line copies of `TradePathLandCost/Valid` and
  `TradePathWaterCost/Valid` that read the snapshot. `CvStepFinder::Configure` is checked before every batch (same
  callbacks, no destination hook, no extra children, the base cost).
- **The trade package kept, not bypassed** (our change; the build's design would throw away the package's 83-87 %
  reuse):
  - **On the game thread, before the batch:** the package's lookup is asked without effects (`StoreWouldAnswer`: the
    same tests as `VP64TradeLookup`). Searches it will answer stay with it, and only the rest go to workers.
  - **At each search of the loop:** the real `VP64TradeLookup` runs as in stock.
  - **On a miss:** the worker's row is stored with `VP64TradeStore`. Its touched-plot record (`g_s.aRec`) is the list
    the worker's callbacks built. It is the same set that stock's `VP64TradeTouch` calls make, since the callbacks touch
    the same plots in the same cases.
- **The snapshot is computed with stock's own functions,** so it is exact by construction:
  - `isValidMovePlot(player,false)`, `isCoastalCityOrPassableImprovement(player,false,false)`, `IsImprovementPassable`,
    `isRevealed`, `getRevealedImprovementType` and the at-war test.
  - The river answers come from `IsRiverSide`, `IsAlongSameRiver(neighbour)` and
    `isRiverCrossing(directionXY(plot, neighbour))` per neighbour.
  - The yield discount uses stock's formula.
  - The player's data (`CanCrossOcean`, `CanCrossMountain`, the two traits, the alternate Iroquois option) is read once.
- **G3 (a)** as a hook in `CvAStar::CreateChildren`, active only in private trade finders. The smallest step is 30 on
  land (`120*(120-70-20)/120`: a railroad's 70 plus the capped yield 20) and 120 on water. This is P5 PF13's form for
  army paths.
- **G3 (b)** in the TR7 fast branch. The raw lengths are copied before the walk, and the skip needs the destination
  city's plot to equal the row's key plot.

**Not taken.**

- `LabTradeQueue` (a re-coded flood: its order and ties are not the step finder's, and the gain is unproven).
- `LabTradeReuse` and `LabTradeRetire` (our TR3 already reuses across calls, with plot hashes).
- `LabRouteScore` and `LabTradeTilePlan`. Its author measured the same scoring 1.5-1.7 % slower in the 0.2Alpha series;
  see [mt-ai-02alpha.md](mt-ai-02alpha.md), patch 04.
- Trace files and PGO capture.
- Any abort of the process.

## 2. The stock functions it shortcuts, and their side effects `[C]`

| Stock step | Skipped or replaced how | Side effect and why it is safe |
|---|---|---|
| `CvStepFinder::GetMultiplePaths` (water and land, per city, in `CvGameTrade::UpdateTradePathCache`) | For a row a worker built: not called | See the rows below. |
| `Configure(data)` | Not called for that search | It writes the shared step finder's data, callbacks and base cost. The next search's `Configure` overwrites them all. No reader sits between them in the loop. |
| P5 PF15 `++uDestStamp` | `RetireStepSearch` steps it (with stock's wrap, which clears the slots) | It is a counter, moved exactly as the skipped search moves it. A store hit returns before the stamp in stock, and the replay does not step it on a hit either. |
| `FindPathWithCurrentConfiguration`: `m_iCurrentGenerationID++` | `VP64MtAiC2RetireSearch` (skips 0, as stock does) | Same. |
| `SanitizeFlags`, `Reset` | Not run on the shared finder | They clear the last search's nodes and the debug counters. The next search on the shared finder runs its own `Reset` first. The nodes of the shared finder keep the last stock search's values until then, and nothing reads them in between `[C]`. |
| `TradePathInitialize` / `TradePathUninitialize` | Not run on the shared finder | They fill and read only the finder's scratch buffer. Every trade search fills it again before reading it. The unit path callbacks that read the same buffer re-initialise it per search. |
| The debug block (path log, run-time histogram) | Not run | It is active only with `g_bPathFinderLogging` (MOD_CORE_DEBUGGING), which C1's guard refuses. |
| `VP64TradeLookup` | Run as in stock, at the same point in the loop | Its statistics, its plot-signature memo and the `bVisited` flag are as in stock. On a miss it opens a record (`bRecording`, `uRecGen++`, `aRec.clear()`). |
| `VP64TradeTouch` (four callbacks) | The worker's own list, in the same cases (land cost: from and to; land valid: parent and to; water cost: to; water valid: parent and to) | The package uses `aRec` only as a set (`BuildTouched` sorts and dedups it) `[C]`. The worker's list is the same set. |
| `VP64TradeStore` | Run as in stock with the worker's row | It applies the same cap, tree and erase rules. |
| `UpdateFurthestPossibleTradeRoute`'s TR7 walk: `CanCreateTradeRoute` and `GetValidTradeRoutePathLength` for a destination whose cached length is not above the longest (G3 b) | Not called | Both are reads with `MOD_EVENTS_TRADE_ROUTES` off, which TR7's fast branch requires. `GetValidTradeRoutePathLength` calls `UpdateTradePathCache`, which returns early (the cache counter is the turn), and `ClearTradePathsCacheIfRequested`, which is a no-op mid-walk: requests come only from game events (`CvCity.cpp:680`, `CvUnit.cpp:13754`, `CvBarbarians.cpp:1007`). A skipped destination returns at most the cached raw length, which cannot raise the maximum. |
| `CreateChildren` / `LinkChild` for a child with known cost > 0 and ≤ parent + smallest step (G3 a, private finders only) | Validity and cost not asked | `LinkChild` would return FORBIDDEN or OBSOLETE without writing. A step finder adds no stop node. The touched set is unchanged, because the child and the parent were touched when they were linked. |

**No RNG draw** is skipped: none of these functions draws. **Counters** that differ:

- `m_iTestedNodes`, `m_iProcessedNodes` and `m_iRounds` of the shared finder (debug counters, reset per search).
- The C2 counters themselves.

## 3. Shared state, threads and determinism

**3.1 Threads** `[C]`

Workers run only the private finders and read only the snapshot. The private finder sets `m_bVP64MtAiC2Private`, so
`CvAStar::Reset` returns before it writes the path-log globals. The finder's loop is its own copy of
`FindPathWithCurrentConfiguration`'s loop, without the debug block. `SPath::getNormalizedDistanceBase()` returns a
constant. The touch stamps are per finder.

**3.2 The game-core lock** `[C]`

The batch takes the lock when the game thread does not hold it. It keeps the lock from the snapshot to the last row
that is taken, or until the batch is refused or dropped. After that, stock's searches take the lock themselves, as
without the batch. Stock's `GetMultiplePaths` takes the lock per search, so holding it across the loop only removes the
yields between searches.

**3.3 Order and turn slice** `[C]`

The rows are handed out in the loop's order: city order from `firstCity`/`nextCity`, water then land. A job whose
origin, data, destination list or turn slice differs from the snapshot's drops the batch for the rest of the call
(`dropped`). The snapshot is taken after `VP64Trade::Begin`, inside `UpdateTradePathCache` and before the city loop. No
game state changes between the snapshot and the searches: the loop only searches and inserts into the trade path
cache. `AddTradePathToCache` reads the tactical analysis map (`IsInEnemyDominatedZone` calls `RefreshIfOutdated`), and
that file makes no trade or path-finder calls `[I]`.

**3.4 Where it overlaps C5, C6 and C7b** `[C]`

C6 changes `CvAStar.h` (a private flag), `CvAStar::Reset` (the same early return under its own define) and the end of
`CvAStar.cpp`. The hunks conflict only as text: both early returns can stand side by side.

## 4. Memory and cost `[I]`

- **Snapshot size.** The snapshot is 12 bytes per plot, plus a river entry (32 bytes) per land plot with a river side
  (every land plot with the woodland trait), plus 1 byte per plot for destinations. A standard map (80x52) needs well
  under 0.5 MB.
- **Capture cost.** The capture calls `isValidMovePlot` and the coastal predicate once per plot, which is about
  5-10 ms on a huge map `[I]`. It runs only when at least 2 searches miss the trade package's store.
- **The open question** is the share of misses against the cost of the capture. The counters `predicted_hits`,
  `small`, `jobs`, `capture_microseconds` and `microseconds` answer it. The gain series decides whether
  `AiParallelTrade` is worth a default.

## 4a. The lower limit of a batch: the rule, fixed before the count (2026-12-19 07:24 EST, impl-5633)

The snapshot reads every plot of the map for each `UpdateTradePathCache` call, and the trade package already answers
most searches. A call with few searches left (a city state: at most 2) may cost more as a batch than as stock's searches.
The limit (`kMinJobs`, 2 until now) is set by **counted work**, not by the times of a few runs on a busy machine.

- **Counted:** for each number of searches left, *n* (groups 1, 2-3, 4-7, 8-15, 16-31, 32 and more), the mean number of
  children tested per batch, *S* (the same number stock's search tests), and the plots of the map, *P*. Arm `work` (one lane, every batch
  however small) on the huge save H551-T200, 10 turns.
- **The model** `[I]`: a tested child costs stock 2 plot reads (its validity and cost callbacks read the parent and the child). The
  snapshot costs 4 reads per plot (the plot once for all callbacks, and its neighbours for the rivers). With L lanes,
  L = min(*n*, 4), the batch's longest lane has 2*S*/L reads. (Four lanes: 5637 found no gain beyond four on oldpc.)
- **The rule:** a batch pays when 2*S*(1 - 1/L) >= 4*P*, with *n* taken as the group's lowest number (2 for 2-3, 4 for 4-7 and up): **S >= 4P** at 2-3, **S >= 2.67P**
  from 4 up. The limit is the lowest *n* of the first group from which this holds for that group and every larger group
  seen. If it holds for no group, `AiParallelTrade` is proposed to be dropped.
- The times the same runs print (`t...`) are shown beside it and decide nothing.

**The count** (2026-12-19 08:13-08:20 EST, GAP #50572, workstation beside other work, fast DLL `3b423c49` of `2bcbf9383`, server
`ee255619`, H551-T200, 10 turns; 955 calls, 18,186 searches, of which the trade package answers 15,528 = 85 %) `[L]`:

| Searches left | Calls | Children tested per batch, S | Needed | Pays |
|---|---|---|---|---|
| 0 | 605 | no batch | | |
| 1 | 22 | 5,012 | | no |
| 2-3 | 69 | 16,554 | 49,280 | no |
| 4-7 | 100 | 32,156 | 32,893 | no (2 % short) |
| 8-15 | 123 | 103,055 | 32,893 | yes |
| 16-31 | 36 | 219,567 | 32,893 | yes |

**The limit is 8** (`0b5278b62`). The group 4-7 misses narrowly, and the rule is applied as written. The times of the same runs
(below) would have favoured 4-7 too, but the runs were on a busy machine. On this save 159 of 955 calls now make a batch, and those
hold 82 % of the children tested by all the batches of this run (`w8_15` + `w16_31` = 20,580,138 of 25,048,224).

The five arms of the count (counter files in `server/evidence/5633/counts/`), all with the same game at the end (`final-summary.txt` `0cc355a1`):

| | off | plan (stock searches, key on) | work (1 lane) | l4 | verify (8 lanes) |
|---|---|---|---|---|---|
| Trade searches, s in 11 turns | 3.95 | 5.04 | 2.65 | 2.37 | (both ways) |
| TR7 walks, s | 0.19 | 0.08 | 0.06 | 0.07 | 0.21 (bound off) |
| TR7 destinations skipped | 0 | 430,604 of 532,133 | same | same | 0 |
| Children skipped by bound (a) | | | 67 % | 67 % | 69 % |
| Rows compared with stock's / different | | | | | **18,186 / 0** |

The seconds only describe: the machine was shared and the same turn took 7.2 to 9.2 s in the five runs. What they suggest, for the
series to test: the trade searches are about 4 % of a turn here, the TR7 walks about 0.2 %.

## 4b. The second check of a kept result (`90b508c9c`, 2026-12-19) `[C]`

`Validate` (`VP64SpeedTrade.inl`) reads only the entry and the memoised plot signatures of the current memo generation; the
first full check has filled the memo for each of the entry's touched plots. So a second full walk in the same generation
must give the same answer, and the entry now remembers the generation of its last yes. The generation changes in `Begin` (each scope) and at
the first lookup or plan after `LockYield` (two places in `CvTacticalAI.cpp`, where the game thread lets the lock go; neither is
reached from the loop). If it has changed, the full check runs. A replaced entry starts with generation 0.

## 5. Independent review `[C]`

An independent read-only review of `040efcd9c` (2026-12-17, a fresh agent given the code and six questions) found no
blocker. It confirmed:

- the four snapshot callbacks against stock, bit by bit and in stock's test order;
- the touched set (including `UpdateDownstreamNodes`' calls and bound (a));
- the replay through `VP64TradeLookup` and `VP64TradeStore`;
- that `StoreWouldAnswer` changes only the memo and `g_stats`;
- the exactness of both bounds;
- thread safety, the retire, the lock paths and nested calls.

Taken in `97f821a63`:

- **Verify mode.** It now leaves bound (b) off. The header said verify mode is "stock's game", and bound (b), although
  exact, would have run.
- **Finders kept.** Only an incomplete run discards the lanes' finders. Before, a refusal by the executor or a river
  miss also discarded them, which costs performance only.

Notes kept as they are:

- **Path log.** `LogNodeAction` reads `g_bPathFinderLogging` on workers. It can only be true when
  `g_iInterestingUnitIDa`/`b` are set, which only a debugger does.
- **Lock length.** The lock is held across `AddTradePathToCache` (and `RefreshIfOutdated`), so the interface thread
  may wait longer than with stock's lock per search.
- **The design's assumption.** The design assumes the loop body changes nothing the callbacks read. The only runtime
  check is the turn slice, so a future edit of that loop must keep it read-only.
- **Shutdown.** Without `CvGame::uninit`, the static workspace is freed at static destruction.

### 5.1 Second reading before the first build, and which check shows each doubt (2026-12-19, impl-5633) `[C]`

Read again against stock at `97f821a63`: the four callbacks, `GetMultiplePaths`, `CreateChildren`, `LinkChild`,
`NodeAddedToPath`, the river helpers, the trade package's lookup and store, and the TR7 walk. No blocker. The doubts, each with
its check:

| Doubt | What shows it |
|---|---|
| 1. The rows equal stock's | verify arm: `compared` > 0, `mismatches` 0; the key arms identical to the 32-bit twin |
| 2. The item was really taken | `built`, `rows_taken` > 0 (l1, l8, l16, trade); `tr7_skipped` > 0 (l1, l8, l16, bounds); `bound_skipped` > 0 with both keys, 0 in the trade arm |
| 3. An input changes inside the loop: the snapshot is taken once, and `AddTradePathToCache` may refresh the tactical map between two searches | verify arm: `mismatches` |
| 4. Skipped side effects (generation id, P5 stamp, the package's touched plots) | D24 part 2 of the key arms; `rows_store` + `rows_stock` equals `predicted_hits` (corrected 2026-12-19: first written without `rows_stock`, which holds the answered searches of the calls too small for a batch) |
| 5. Threads | equal `rows_taken`, `paths`, `bound_tested` in l1, l8 and l16; identical games |
| 6. Bound (b) alone | the bounds arm, `tr7_skipped` > 0 |
| 7. Speed: the snapshot reads the whole map per call while the package answers most searches | section 4a |
| 8. Speed: an answered search was validated twice (plan, then loop) | mended in its own commit, `90b508c9c`: the second check returns at once within one memo generation (the reason is in the commit and in section 4b) |

## 6. Results

| Check | Result |
|---|---|
| **x64 fast build** of `2bcbf9383` (GAP #50534) | rc 0 in 210 s at the first try, 0 errors, 0 unresolved, narrowing 0 new; marker defines end with `VP64_MT_AI_C1`, `VP64_MT_AI_C2`; DLL `3b423c49` (13,982,720 B) `[L, 2026-12-19 08:02-08:06]` |
| TU check, the three changed units, `--define VP64_MT_AI_C2` and without, template `C:/c5-64bit-work/5632/fast-on` | rc 0, 0 errors, 0 warnings in the tree (2026-12-17 23:11-23:12); `CvAStar.cpp` again after `97f821a63`, rc 0 `[L]` |
| linecheck55 (`--define VP64_MT_AI_C1,VP64_MT_AI_C2`) | OK, 5 files at `0b5278b62` `[L, 2026-12-19]` |
| Huge save H551-T200, 10 turns, arms off, plan, work, l4, verify (`2bcbf9383`) | the same `final-summary.txt`; verify 18,186 compared, 0 different (section 4a) `[L, 2026-12-19]` |
| **x64 release-pgo build** of `0b5278b62` (LTO #51075), 0.1b9d profile `175a9855` | rc 0 in 926 s beside other work (link 670 s), 0 errors, 0 unresolved, narrowing 0 new; 71 of 30,175 functions without a matching profile (0.235 %, limit 1 %); DLL `6bccb845` (17,156,608 B) `[L, 2026-12-19 10:40-10:56]` |
| **D24 tiny and standard**, six arms of `6bccb845` against the pin's 32-bit twin `115de941` (GAP #51246) | **all six PASS** (section 6.2) `[L, 2026-12-19 11:28-13:11]`; no arm with both keys off yet |
| Gain (oldpc, 60 runs, 2026-12-20) | AiParallelTrade -1.71 % against the pin, AiTradeBounds none by the rule, keys off no loss shown (section 6.4) |

### 6.2 D24, six arms (2026-12-19) `[L]`

`run_d10` tiny (to turn 100) and standard (to turn 200), parts 1 to 3, VP 5.5.1 data, server `ee255619`; reports, hashes and counters
in `server/evidence/5633/d24ws/`. All arms but l8 and bounds run every batch however small (limit 1).

| | l8 (limit 8) | verify | l1 | l16 | trade alone (8 lanes) | bounds alone |
|---|---|---|---|---|---|---|
| D24, seconds | PASS, 1417 | PASS, 1013 | PASS, 1007 | PASS, 988 | PASS, 818 | PASS, 921 |
| Calls / batches built | 10,388 / 348 (*) | 14,566 / 14,566 | 14,566 / 4,948 | same as l1 | same as l1 | 0 |
| Searches taken from the batch | 3,265 (*) | 0 (compared) | 22,065 | same | same | 0 |
| Compared with stock's / different | | **150,728 / 0** | | | | |
| Paths | 70,603 (*) | 1,981,100 | 490,705 | same | same | 0 |
| Children tested / skipped by bound (a) | 9.9 M / 5.8 M (*) | 261 M / 150 M | 57.9 M / 32.2 M | same | 57.9 M / 0 | 0 |
| TR7 destinations skipped | 837,578 (*) | 0 | 1,231,845 of 1,822,034 | same | 0 | same as l1 |

(*) 23 of 24 counter files: one process got the process id of an earlier one and wrote over its file (4,178 calls: 10,388 + 4,178 =
14,566; the other files match the verify arm's one to one).

- Every counter that does not measure time is equal in l1, l16 and, apart from the bound, trade (8 lanes): the result does not
  depend on the number of lanes.
- `dropped` 0 and `refused` 0: no batch was thrown away because an input changed in the loop (doubt 3 of section 5.1).
- With the limit of 8 these small maps build 348 batches (one file missing), about 3 % of the calls, so
  AiParallelTrade has little to work on there `[I]`.

### 6.3 D24 of the DLL with the retrained profile (2026-12-19 14:12-14:56, GAP #51648) `[L]`

DLL `623c2fa4`, tiny and standard, parts 1 to 3, against the pin's 32-bit twin `115de941`; evidence in `server/evidence/5633/d24ws2/`.

| | l8 (both keys, 8 lanes, limit 8) | off (both keys off, what every player runs) |
|---|---|---|
| D24, seconds | PASS, 1283 | **PASS**, 1305 |
| Calls / batches built / searches taken | 14,566 / 603 / 5,883 | 0 / 0 / 0 |
| TR7 destinations skipped | 1,231,845 | 0 |
| Trade searches / TR7 walks, s (shared machine, describes only) | 10.8 / 0.27 | 13.9 / 0.46 |

All 24 counter files are there in both arms, so 603 is the whole count that section 6.2 could not give for the limit of 8 (4 % of the calls).

**The wait of the executor** (5844, [multithreaded-ai-port.md](multithreaded-ai-port.md)'s executor of C1): impl-5635 saw batches of 1 to 3 ms for 0.035 ms of work on
a full machine, because the batch waited for helpers that never got a core. C2's own D24 counters do not show it: executor time per
batch was 0.58 ms with one lane, 0.44 with 16, 0.35 in the trade arm (8 lanes), 0.89 in l8 (the larger batches only), and 0.76 in l8 of this
section. C2's batches are longer. The change of 5844 (a helper that has not started is not waited for) is taken all the same.

**The DLL of the series** (2026-12-19 15:01-15:10 and 2026-12-20 01:44-01:50) `[L]`: `2ef4be413` = `0b5278b62` plus 5844's change, same
profile `7270a7ba`, 0 of 30,240 functions without a profile, DLL `e3b23600`. D24 tiny against `115de941` (GAP #52176): **off PASS**, **l8m1 PASS** (both keys,
8 lanes, every batch however small: 396 batches, 944 searches taken, 97 us per batch in the executor), evidence in `server/evidence/5633/d24ws3/`. Standard was not
repeated with this one-word change, and huge was never run.

### 6.4 The gain against the pin (2026-12-20 02:26-03:33 EST, oldpc) `[L]`

Job `20261220-022443-138f`, grant #52193; rule `server/evidence/5633/gain-rule.txt` (written before any timing), read by `judge_5633.py`; evidence
`server/evidence/5633/oldpc-138f/`. Metric: seconds per AI turn, `perf/tbjobs/series.py`, mean of turns 201-220 of the huge save H551-T200, headless, AI
logging off, statistics logging on. Arm `pin` = 0.1b9's DLL `e5a66a05`; the other arms = `e3b23600` (fork clone `2ef4be413`), one DLL, only the keys
differ. Server `ee255619`. 12 rounds interleaved, order rotated, 60 of 60 runs good. Machine: i7-6700K, 4 cores, 8 threads.

| Arm | s/turn mean (sd, min-max) | against off (95 % CI) | against the pin (95 % CI) |
|---|---|---|---|
| pin | 3.0771 (0.0042, 3.0676-3.0845) | | |
| off | 3.0784 (0.0073, 3.0683-3.0941) | | +0.04 % (-0.13 .. +0.21) |
| bounds | 3.0720 (0.0089, 3.0597-3.0915) | -0.21 % (-0.43 .. +0.02) | -0.16 % (-0.36 .. +0.03) |
| trade4 | 3.0245 (0.0049, 3.0170-3.0314) | **-1.75 % (-1.93 .. -1.58)** | **-1.71 % (-1.84 .. -1.58)** |
| both4, all runs | 3.0291 (0.0418, 3.0113-3.1608) | -1.60 % (-2.49 .. -0.72) | -1.56 % (-2.44 .. -0.68) |
| both4, flagged run out | | -1.99 % (-2.17 .. -1.81) | -1.95 % (-2.08 .. -1.81) |

- **Grade B, by point 4 of the rule:** the runner reports undisturbed=False. The virus scanner ran in four windows around 02:49 and fell on one run of
  both4 (+4.75 %). The other four arms have no flagged run, so their two lines are the same. Foreign load over the whole job: 0.035 cores.
- **Games:** round 1, off against each other arm, the pin included: identical (15 tables, 217,283 rows each).
- **Why it moved** (point 5): trade4's trade searches took 54.5 ms less per turn, the turn 53.9 ms less. The searches fall from 4,150 to 3,062 ms per run;
  3,924 batches in 12 runs took 46,800 searches, 1.46 ms each in the executor plus 0.65 ms for the snapshot. bounds: the TR7 walks fell by 5.7 ms per turn, the
  turn by 6.3 ms. No sampling profile was taken: the DLL's own timers are the explanation.
- **AiTradeBounds:** the work it saves is real but about 0.2 % of a turn, and the rule does not call that a gain. On top of trade4 it shows -0.24 % (CI -0.39 .. -0.10)
  with the flagged run out and nothing with all runs; the rule wants both. Point 0 would allow one second training with the keys on for such a near miss; not done.
- **Holds for a machine with free cores.** On a loaded machine the executor's batches were slow before 5844's change; C2 was not timed there.

### 6.1 The path finder loses its profile (2026-12-19) `[L, compile.log of 6bccb845]`

With `VP64_MT_AI_C1` and `VP64_MT_AI_C2` compiled in, clang discards the profile of `CvAStar::Reset`, `CvAStar::CreateChildren`
(up to 1,559,029,774 counts) and `CvPathFinder::GetMultiplePaths` ("control flow change detected, hash mismatch"). The retrain
rule (1 % of the functions) calls the profile current all the same, because it counts functions and not their weight. So these
functions are compiled without a profile for every player, also with both keys off. The cost is not measured.

**How much they weigh in a late turn:**

| Function | Block counts in the profile `175a9855` (47.08 billion in all) `[C]` | Own time, huge (G) | Own time, Large (L) |
|---|---|---|---|
| `CreateChildren` | 1,559,029,774 = 3.31 %, second of 30,165 functions | 2.58 % | 1.10 % |
| `GetMultiplePaths` | 160,623,146 = 0.34 % | 0.32 % | 0.12 % |
| `Reset` | 29,738,526 = 0.06 % | under 0.1 % | under 0.1 % |
| **together** | **3.7 %** | **about 2.9 %** | **about 1.3 %** |

Own time: sampled release-pgo turns on an older VP 5.5 pin, `perf/evidence/0562/shares-bc9f5dde3-a.txt` `[L, other pin]`. So if the
three ran twice as slow, a huge turn would grow by about 3 % `[I, arithmetic]`. That is not a ceiling: `CreateChildren` with all it
calls is 37.7 % of the huge turn, and without its profile the compiler also chooses what to inline there without counts. Three
trade functions lose their profile too (`UpdateTradePathCache`, `UpdateFurthestPossibleTradeRoute`, the trade package's
`Validate`), together 0.09 % of the counts. For comparison, all trade searches are about 4 % of a turn in section 4a's count, so a
loss here could eat the whole gain of the keys.

**The profile is whole again after a training on the branch's source** (2026-12-19 13:52-14:11) `[L]`. The instrumented build took 8 min
(DLL `1f53913a`), the training 2 min (windows G, L, S and W of `tools/x64-dll/pgo/runs.py`, both keys off; profile `7270a7ba`, record in
`server/evidence/5633/c2-pgo.lock.txt`), the release build 7 min (DLL `623c2fa4`). 0 of 30,240 functions are without a profile (71 of
30,175 before); `CvAStar::CreateChildren` has its counts. So a port that changes a hot function costs one instrumented build, a short training and
one more link, about 20 min of machine time. The pin's profile `175a9855` was trained without the window W (the code that writes a save);
no save is written in the timed turns of the series.

**Two rules from here** (MC-B #51156): the build that could ship is judged against the pin, and it is built with a profile trained
on the branch's own source (`tools/x64-dll/pgo/train.py`). The series therefore has the arms pin, off, bounds, trade4 and both4
(`server/evidence/5633/gain-rule.txt`, revised 2026-12-19 before any timing). The training runs with both keys off, the profile every
player would get (MC-B #51210). The batch code then has no counts of its own and may be compiled for size, so the series gives a
lower bound for the keys. A second training with the keys on is made only if a key comes out near zero or just short of the rule.

## 7. Not verified, and next steps

**Not verified:** the gain on any other save, map size or machine (the epic's "proven" asks for a Large setup too, port file section 8); more than 4 lanes; a loaded
machine; D24 huge; D24 standard with 5844's one-word change (tiny only); a 43-civ game and the 100-turn soak; multiplayer (by reading: always
stock); the live game. The profiles of the pin and of C2 differ also by the training window W, so `off - pin` is the sum of the code and that window.

**Next:**

1. **The move to pin `e90b3913f`** (read, not built): of C2's files the new pin changes `CvGame.cpp` (merges by itself) and `CvTradeClasses.cpp` (one
   conflict, `#line` numbers only). Then instrumented build, training (the new pin's profile has the window K too), release link and D24 tiny and standard: 70 to
   90 min of machine time. The speed on that pin is an inference until it is measured there.
2. **A series on a Large save**, and the laptop at grade B, before anybody asks for a default.
3. **After any push order for the fork:** `bash server/evidence/5633/privacy_5633.sh` first. The fork has the port up to `97f821a63`; the four commits after it are
   in `server/evidence/5633/patches/`.

## 8. Scripts

`server/evidence/5633/`:

- `edit_fork.py` makes the hook edits by unique anchors.
- `bn_5633.sh`, `build_5633.sh`, `gap_5633.sh`, `lto_5633.sh` and `d24_5633.sh` are C6's forms (impl-5637) for this
  ticket.
- `counters_5633.py` sums the counters.
- `counts_5633.sh` runs a save with the counters (section 4a); `counts/` holds the counter files.
- `gain-rule.txt`, `job5633.py`, `tb5633.py`, `oldpc_go.sh`, `analyze_5633.sh`: the oldpc series (C6's forms); `judge_5633.py` applies the
  rule to the fetched series (every arm against off and against the pin, with and without the flagged runs).
- `privacy_5633.sh` runs `fork_identity.py` and a grep of the new commits before a push.
