# Tactical target distances and the army path lengths without the detour (ticket 5835)

One plain speed fix for the x64 DLL (A), speed layer of D429, no thread and no key, so every player gets it, in multiplayer
too; a second (B) was counted and dropped (section 3). They came out of epic 5628: 5635 (`mt-ai-c4.md` 12 and 13) and 5634 (`mt-ai-c3.md` 6.3) counted that most of the gain of
two parallel items needs no second thread. Written by impl-5835b from 2026-12-19. Code adapted from OberjarlMagnus's "VP64 Multithreaded AI"
build v0.1.0-beta, who stays the author of the commits. `[C]` read in the source or a log, `[L]` run, `[I]` inferred.

## 0. State

| Part | Define | Fork commit (local) | State |
|---|---|---|---|
| A, tactical target distances | `VP64_SPEED_TARGETS` | `9542719ea` on the pin `e90b3913f` (moved 2026-12-20; before: `0a614bf55` on `b44ba16e5`, the same lines) | counted, verified, identical in play; **faster on oldpc, 4.1**; goes into pin batch 6 (5876), whose pair game is also its multiplayer proof (section 5) |
| B, closest-city map by army steps | `VP64_SPEED_CITYPATHS` | `50af47c34` | **dropped 2026-12-20**: 0.33 and 0.35 % of a turn, under the limit of 0.5 |

## 1. What the two parts do `[C]`

- **A.** `TacticalAIHelpers::UpdatePlotDistanceToTarget` runs two general breadth-first searches from the target (land, sea),
  each with a record per plot, a sorted index and copies, and package P3 then copies the step counts into two arrays, which are
  all `GetPlotDistanceToTarget` reads. Now each plot is read once into one byte (may land enter, may sea enter) and two floods
  write P3's arrays. Files: `CvTacticalAI.cpp`, `VP64SpeedTargets.h`.
- **B.** `CvDistanceMapByPathLength::Update` searches from every city and asks the army step callbacks anew in every search.
  Now they are asked once per step of the map, and each city's search, run by a finder of its own, looks the answers up. Files:
  `CvAStar.cpp`, `CvAStar.h`, `CvDistanceMap.cpp`, `VP64SpeedCityPaths.h`, `.inl`.

`tools/x64-dll/build.py` has a marker row for A (`VP64SpeedTargets.h` gives `VP64_SPEED_TARGETS`); without it the code would be in
the source and not in the DLL.

## 2. Read against the pin's source, before the first build (2026-12-19, impl-5835b) `[C]`

| Question | A | B |
|---|---|---|
| Does it read something later than stock, or not at all? | No. `isRevealed`, the terrain tests, `getOwner`, `IsFriendlyTerritory`, `IsAtWarWith`, `isMajorCiv`, `isCoastalCityOrPassableImprovement` and `CanCross*` are all read at the moment stock reads them, and nothing is written between them | The cost callback's read of the closest-city-by-plots map, which rebuilds it when dirty, is replayed after the search that would have made it; nothing in between reads that map |
| Does stock write something there that is now missing? | No cache, counter or random draw in those functions. The map's two entries are made empty; with P3 in the build only `empty()` reads them before the next `clear()` | The shared finder's generation number is moved as before. Its last configuration and lists differ; each next search sets both first |
| More reads than stock? | Yes: every revealed plot is tested, not only those a flood touches. All are const reads | Every step of the map is asked once, also steps no search would reach; const reads, and the flag that skips the enemy-city block keeps the closest-city map unread |
| Is the ownership answer right once per owner? | Yes: it reads the team of the plot's owner, the player and the owner, nothing else of the plot | - |
| When does stock run instead? | No target, a target or a map outside the model, an owner outside the player table, P3's verify, count and spoil builds. All before the first write | Core debugging, a path type, callback or map size outside the model, a cost that could overflow, a step without an answer. That city and all after it go to stock |
| Memory | Per call one byte per plot and one queue, freed at the end; a neighbour table kept for the map's life (24 bytes per plot). Stock made two records lists and an index per call | A finder with its nodes and four tables, made in every update and freed at its end |
| Threads | None. The neighbour table is a static beside P3's arrays, used in the same place | None. Everything lives in the update's own object |

No defect found in either.

## 3. The count, and the rule for B (written 2026-12-19 14:38 EST, before the count)

B was counted at 0.41 and 0.29 % of a turn, with a finder that was kept from update to update. The plain form makes it anew each
time. **Rule: B stays only if its net share, setup included, is at least 0.5 % of a turn on H551-T200 or VP55-HUGE_0350-B.** Otherwise it
goes out, and no D24, multiplayer or oldpc time is spent on it.

- **Count build**: local branch `speed-targets-count` (`5c6e3b92a`, never a product). Every call of the two functions runs twice on
  the same state, once with the package and once as stock, in alternating order, each timed as a whole. For B the
  closest-city-by-plots map is made clean first, so that its rebuild is in neither time. For A the two answers are compared.
- Share = (stock - package) / (turn time without the package's extra run). The turn after the load is left out.
  `server/evidence/5835/countsum_5835.py`.
- Workstation, fast build: good enough to rule a part out, no speed claim.

Counted 2026-12-19 14:57 to 15:09 EST on `b44ba16e5` `[L]` (`server/evidence/5835/count-2026-12-19/`):

| Part | Save | Turns, calls | Stock, ms a turn | Package, ms a turn | Net share of a turn |
|---|---|---|---|---|---|
| A | H551-T200 | 20, 1,713 | 110.3 | 38.0 | **1.01 %** |
| A | VP55-HUGE_0350-B | 7, 606 | 166.4 | 52.1 | **1.65 %** |
| B | H551-T200 | 20, 13 | 95.4 | 71.8 | **0.33 %** |
| B | VP55-HUGE_0350-B | 7, 4 | 79.6 | 55.3 | **0.35 %** |

A's answers were the same in all 2,319 calls. The order matters for A (package/stock 0.38 to 0.40 when the package runs first, 0.26 to
0.30 when it runs second on warm memory), so the true saving may be a little lower than the average of the two orders `[I]`; the A/B decides.
**Decision: A stays, B is out.** B's searches keep most of their cost (each city still runs its own
search); asking the step answers once removes only about a quarter `[L]`. B's patch stays in `server/evidence/5635/plain-fix/`
for whoever finds a save where city changes are frequent.

## 4. Results

| Step | Result |
|---|---|
| Host test of A's floods (`server/evidence/5635/plain-fix/run_targets_test.py`) | PASS: clang-cl x64 and MSVC x64 with ASan, one checksum `58d6c334ad1ecff9`; each spoiled reference (land, sea) fails exactly once, on both `[L, 2026-12-19 14:29]` |
| Compile check of `CvTacticalAI.cpp`, `CvDistanceMap.cpp`, `CvAStar.cpp` with both defines, count build | 0 errors, 0 warnings `[L, 2026-12-19 14:3x]` |
| `tools/x64-dll/tests/test_marker_defines.py` | 20 passed `[L]` |
| Verify build on `b44ba16e5` (both ways in every call, every plot compared) | H551-T200 11 turns: 24,962,346 checks; VP55-HUGE_0350-B 3 turns: 3,440,976; **0 differences**. With one value spoiled: 1 difference, named with its plot `[L, 2026-12-19]` |
| Move to the pin `e90b3913f` | its seven new commits touch none of `CvTacticalAI`, `CvAStar`, `CvDistanceMap`; picked without a conflict, the same 247 lines `[C, 2026-12-20]` |
| Verify build on `e90b3913f` | H551-T200 11 turns: 24,962,346 checks; VP55-HUGE_0350-B 8 turns: 12,391,610; REL55-TINY turns 8 to 80: 3,941,218; **0 differences**; the spoiled value reported `[L, 2026-12-20]` |
| D24 (`tools/d10/run_d10.py`), x64 fast `edb01f1c` of the pin with A against the pin's x86 twin `14243518` | **PASS** on tiny, standard and huge, writer identity, behaviour and cross-load; 36,853, 386,888 and 618,356 rows identical, the pin's own counts for standard and huge `[L, 2026-12-20]` (`server/evidence/5835/proof-2026-12-20/`) |
| Save corpus crosswise (`corpus_5835.py`, 9 saves: pin and fix each load, write, play 2 turns, then load each other's save) | First run, fast build against the pin's release-pgo DLL: 6 equal, 3 with bytes that are 1 in the pin's save and above 1 in ours (2, 844 and 28 bytes), already in the save written right after the load: raw bools of the old saves (`mt-ai-c8.md` 9.8), which a fast build writes as they are. Repeated **fast against fast** (`edb01f1c`, `06c784e5`): **9 of 9 saves equal, byte for byte and crosswise** `[L, 2026-12-20]` |
| Release-pgo of the pin with A, profile trained on that source (5 windows, 97 s; link 311 s) | DLL `07ac4b54`, profile `133a76ee`; 0 of 30,234 functions unmatched `[L, 2026-12-20]` |
| Speed on oldpc, quiet, grade A, the form players get (release-pgo) | **H551-T200 -1.28 % a turn (95 % -1.37 to -1.20), VP55-HUGE_0350-B -1.61 % (-1.89 to -1.32)**; the same game in both arms: section 4.1 `[L, 2026-12-20]` |

### 4.1 The A/B on oldpc, 2026-12-20 09:59 to 10:48 EST `[L]`

Judged by `server/evidence/5835/RULE_AB.md`, written before any timing; its point 4 (the quiet check) was made exact at 09:59, before any result was opened (queue #53134).
Evidence: `server/evidence/5835/oldpc-db8f/` (job 20261220-095732-db8f, run from commit 21235625b).

```
Metric / tool:        seconds per AI turn, x64 server, headless; perf/tbjobs/series.py, analyze.py, server/evidence/5835/judge_5835.py
Builds:               pin = the pin's own release-pgo DLL 19f8a259 (e90b3913f, profile 3459fa09); fix = pin + A, 07ac4b54 (9542719ea, profile 133a76ee,
                      trained on that source); the same server 55b750d0 and libraries; release-pgo, clang 19.1.7
Game / config:        H551-T200 turns 201 to 212 (decides; no training window plays it), VP55-HUGE_0350-B turns 351 to 358 (350 to 355 train both arms);
                      AI logging off, statistics log on, VP 5.5.1
Series:               16 interleaved runs per arm and game, order rotated; quiet testbed job, alone, undisturbed, foreign cores 0.026
```

| Game | pin, s a turn (sd) | fix, s a turn (sd) | fix - pin, all 32 runs | flagged runs out | smallest detectable |
|---|---|---|---|---|---|
| H551-T200 | 3.0179 (0.004) | 2.9792 (0.003) | **-38.8 ms, -1.28 %** (95 % -1.37 to -1.20) | the same, none flagged | 3.4 ms |
| VP55-HUGE_0350-B | 2.6520 (0.010) | 2.6093 (0.011) | **-42.6 ms, -1.61 %** (95 % -1.89 to -1.32) | -1.69 % (-1.93 to -1.45), 1 flagged (fix) | 10.2 ms |

1. **Same game:** round 1's `stats.db` identical in both games, 15 tables, 129,730 and 102,566 rows.
2. **Gain:** shown on both. Every one of the 12 and 8 timed turns is shorter in its mean.
3. **Explanation:** A stops `UpdatePlotDistanceToTarget` from running two general searches (`GetPlotsInReachSimple`: a record per plot, a sorted index, copies) and
   floods two byte maps instead. In the sampled profiles (one per arm and game, `point3.txt`) that function with everything it calls goes

   | Game | pin | fix | fix - pin, points of a turn (95 % sampling interval) |
   |---|---|---|---|
   | H551-T200 | 1.85 % | 1.06 % | -0.79 (-1.42 to -0.17) |
   | VP55-HUGE_0350-B | 1.69 % | 0.53 % | -1.16 (-1.86 to -0.45) |

   `GetPlotsInReachSimple` is gone from below it; what is left is the reading of the plots and the floods. The measured gains lie inside both
   sampling intervals, and the earlier count of the function's own net saving, 1.01 and 1.65 %, agrees with them.
4. **Quiet check:** not red (0 and 1 of 32 runs flagged, limit 4; the verdict is the same without the flagged run).

**What this does not show.** (a) How much of the gain is A alone: the profiles' middle values (0.79 and 1.16) are below the measured gains (1.28 and 1.61), and one profile per arm cannot
say whether the rest is sampling noise, less work for the memory manager and the caches, or the code layout of another training run. Both DLLs were trained apart, so a part of
0 to about 1 point may belong to the training. (b) Another machine: this is oldpc's number (4 cores, 8 threads). (c) Small and early games: not timed; the function's
work grows with the map and the number of tactical targets. (d) What a player waits: the turn's computing in the server, not the time the game's window needs.

## 5. Not verified

- **Multiplayer: no network game has been played with A.** Rehearsed offline on 2026-12-20 (`server/evidence/5835/test_jobmp_5835.py`); the live pair of pin batch 6 (ticket 5876) stands for it (MC, queue #53234), and A is
  the first pick to come out if that pair fails. What the pair must show: `server/evidence/5835/PAIR_5876.md`.
- The batch's own DLL: A picks clean after the batch's other 15 commits on `e90b3913f` and its two files stay byte for byte the same `[C, 2026-12-20]` (`picktry_5835.sh`), but that source was not compiled, and its speed is not measured.
- The limits named at the end of 4.1. In public texts the gain is "about 1 % on huge late games".
