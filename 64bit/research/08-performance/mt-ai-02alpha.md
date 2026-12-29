# The multithreaded AI build's 0.2Alpha (11 patches on VP64 0.1b9) mapped to epic 5628's steps (ticket 5692)

Written 2026-12-17 07:16-07:35 EST by impl-5692 (account A, workstation), read only: no patch was built or run, no game
ran. The patches were read whole, their SHA-256 checked, then applied in the author's order to a scratch sparse checkout
of the VP64 fork at `a545ce0fb` (outside this repository) only to diff the resulting files against the 0.1 build's source
copy of ticket 5629. Epic 5628 (D420); the 0.1 inventory is [multithreaded-ai-port.md](multithreaded-ai-port.md) (row ids
G1-G24, R1-R9, P1-P3 and the C-steps of its section 7). Nothing of the author's code is copied here; descriptions are in
our own words. Confidence: `[C]` read in the patch, the base or our branches by this ticket, `[I]` inferred; no `[L]`.

## 0. In brief

- **What 0.2Alpha is.** OberjarlMagnus published it 2026-12-17 07:04-07:05 EST as 11 issues (#2-#12) and 11 branches
  `mt-0.2alpha/NN-...` in his repository, each branch holding one patch against VP64 0.1b9 (fork master `a545ce0fb`,
  whose DLL sources equal our x64 0.1b9d pin `cd49e5a20`: `git diff cd49e5a20 a545ce0fb` over `CvGameCoreDLL_Expansion2`,
  `CvGameCoreDLLUtil`, `FirePlace` is empty `[C]`). No release, no binary, no PR to VP64. Every option is off by default
  under `[Performance]` in `VP64Options.ini`.
- **It is not new work.** The 11 patches are the **threaded** items of the 0.1 build (G1, G2, G4, G5, G6, G9, G10, G18),
  repackaged: the same algorithms, now switched by `VP64Options.ini` keys that the server pushes into the DLL, on a
  rewritten executor. Every patch maps to an existing row and C-step (section 2). Whitespace-insensitive diffs of the
  0.2 files against the 0.1 source copy: `LabStrength.h`, `LabNeighborhood.h`, `LabDistance.h`, `LabSightKernel.h`,
  `LabSightBatch.h`, `PostureLinks.h` 0 lines changed; `ArmyPathWorker.h/.inl` 4 and 14; `LabGeometry.h/.inl` 13 and
  19; the rest plumbing (section 4) `[C]`.
- **Dropped from 0.2:** every single-threaded shortcut of 0.1 (G3, G7, G8, G11-G17, G20), the save, runtime, render and
  Lua items (G21, G22, R1-R8, P1, P2), 0.1's overlap modes (the background `Begin`/`Join` pipeline of the distance maps,
  the zone-capture pairing of 11/12, the folded geometry, the packed strength layout) `[C]`. Ticket 5630 found the 0.1
  DLL's -18.3 % came mostly from less work on the game thread, not from threads `[I, multithreaded-ai-port.md 11]`;
  0.2 keeps exactly the part that gave the least.
- **Verdicts on our in-flight ports** (section 3): **keep all five.** 5637 C6 (army paths): keep, 0.2's patch 10 is
  0.1's G9 with plumbing changes, and our port already has what 10 still lacks. 5638 C7a: keep, patch 13's kernel and
  batch are byte-for-byte 0.1's (which C7a ported), and 13 touches neither G11 nor G12. 5641 C9, 5643 C11, 5646 C8:
  keep, 0.2 has no save, runtime or render change. **No rebase, no replacement.**
- **Correction 2026-12-17 16:2x EST (MC, fork watcher's 16:12 report) [C: the author's repository]:** the author deleted
  issues #2-#12 and all eleven `mt-0.2alpha` branches (last push 15:46 EST); only `main`, issue 1 and the v0.1.0-beta
  release remain. 5692's clone `C:/c5-64bit-work/5692/src` no longer exists and no copy of the 0.2 patches was found
  in the work folders or the state backup. So C2, C3, C4 port from the 0.1 zip as first planned (multithreaded-ai-port.md
  7); this file's maps stay valid as a description, the hashes in section 1 identify the lost patches. Replaced: the
  line below, "port from the 0.2 patches".
- **Not started steps C2, C3, C4** (sections 5, 6), superseded by the correction above: port from the 0.2 patches instead of the 0.1 zip (smaller, already
  split per caller, already options-file aware), onto our C1 executor through a thin adapter. Drop patch 04 (route
  scoring on workers: the author measured it **1.5-1.7 % slower**). Patch 14 is small and probably not worth threads.
- **Keys (for 5645):** 0.2 adds 11 ids `62`-`72` (kCount 73). On main id 62 is `WarSongsOnly` and 5605 holds 63
  (`LeanLuaCrossing`), so the ids clash and must be renumbered; the **key names** are what players see. Decision for
  the MC: take the author's names for the items that match (so one `VP64Options.ini` works with both builds) or keep
  C1's table (section 4.2).
- **The author's evidence** (section 7): one 43-civ Huge Communitas-VP save, 12 living majors, turns 200-202, headless,
  "matched stock gameplay checkpoints and decoded saves" with all callers on; job counts per caller; no turn-time gain
  for any patch; patch 13's threaded branch never ran in his games (peak 3,071 sources against a 4,096 threshold).

## 1. Provenance and hashes `[C]`

Read 2026-12-17 07:17-07:20 EST with `gh issue view` and a clone of the author's repository into a new empty folder
(`C:/c5-64bit-work/5692/src`, source only). Each issue names a pinned commit; it is the tip of its branch. The patch's
SHA-256 (`sha256sum` of `patches/0.2alpha/<name>.patch` at that commit) equals the issue's value for all 11.

| Step | Issue | Branch tip | Patch SHA-256 (matches the issue) | Lines | DLL + / runtime + lines |
|---|---|---|---|---|---|
| 00 helper pool | #2 | `1f6604de6` | `b4e5af58d197b0a8ae0a18df6f107ed1858f85a39d6a3c8550ba56040abee911` | 2011 | 1087 / 517 |
| 01 trade route worker pool | #3 | `fd4127e60` | `b4f48472bd23e3a4bda31c8dcc77cce7d74c88e224afd0b9d0dfa8dfcd939abe` | 773 | 513 / 16 |
| 02 tactical target distance reuse | #4 | `6ca467948` | `b5ebff1be857e6ea179ed93e1b0458279e54d69a515025178f7dc34de29834a1` | 334 | 213 / 15 |
| 04 trade route scoring | #5 | `8fcb54c28` | `e8c33c065b3d699f6fbef36cf2452b8377541496ce0ff8cff9bde9a393cfe82b` | 377 | 206 / 15 |
| 09 geometric city distance maps | #6 | `80db4e66c` | `e31333942a5ac836a752335fd08c7cdb826a266db9128a433cfffbd9bc351e26` | 695 | 536 / 15 |
| 08 city path distance maps | #7 | `3fe789ad0` | `517b12589bcfea39b71d817e239f9b320ad59b09d7b950b7677bd11a29ca2929` | 736 | 580 / 15 |
| 10 army path evaluation | #8 | `d0830268d` | `b2e23fbba24794557f02ef978fab1e484773cfaa8caa4bda608211e1ad217c7c` | 744 | 576 / 15 |
| 11 tactical neighborhood analysis | #9 | `5d077e735` | `3d3beb1259cad903235f3af40e4caeefc80161944a2bde82d2eabf1a68230520` | 661 | 522 / 15 |
| 12 military strength projection | #10 | `bd8631703` | `55233f529c946a2818d7fe1b9af4fb77be2a7584c9058ffe9d9317c987fc3b44` | 879 | 692 / 15 |
| 13 tactical visibility batches | #11 | `d97fe4dcb` | `8fb77763e2312d08b7c994f36a313100ecc8c0b35a80e1e1f8d27d9a7880e7e1` | 915 | 691 / 15 |
| 14 diplomatic posture links | #12 | `94982f8a0` | `936ab56bf3457bbda7a8810e1c80b0e6293b3a912329c4af85419509d9e05f1d` | 303 | 159 / 15 |

- Apply order (the issues): 00, 01, 02, 04, 09, 08, 10, 11, 12, 13, 14. In that order all 11 pass `git apply --check`
  and apply on `a545ce0fb` (49 paths changed). On top of 00 alone only 01 applies; every other patch conflicts, through
  the shared options, test and `VP64CpuWorkers` lines and through real dependencies: 04 on 01's includes, 08 on 09's
  includes and 01's private-finder flag, 10 on 08's `LabDistance.h` and 01's flag, 12 on 09's `LabGeometry.h`, 11, 12
  and 14 on the same P4 file `[C]`. They are a series, not 11 independent changes.
- Paths: `CvGameCoreDLL_Expansion2/...` (the DLL) and `64bit/...` (our runtime as exported into the fork: `options/`,
  `server/src/`, `docs/OPTIONS.md`, a new `tests/LabCpuTests.cpp`). In this repository those are `options/`,
  `server/src/`, `docs/OPTIONS.md`.
- Licence: the author confirmed on his issue #1 (2026-12-16 23:33 UTC) that his runtime contributions are under
  VP64's terms (GPL-3.0-or-later with its section 7 permission) and his DLL contributions under Vox Populi's
  `License.rtf`. The new server header carries an SPDX GPL-3.0-or-later line; the new DLL files carry no header. The
  branches' README and licence index are 0.1's, unchanged. Nothing blocks taking the code with credit `[C]`.

## 2. Mapping table

"Same" = the 0.1 row's algorithm with plumbing changes only; "changed" = the algorithm or its scope differs from 0.1;
"new" = no 0.1 row. Our step states on 2026-12-17 07:30 EST from `tracker/issues`.

| 0.2 patch (key) | 0.1 row | Our step (ticket, state, branch) | Same / changed / new | What differs from 0.1 `[C]` |
|---|---|---|---|---|
| 00 helper pool (`CpuHelperPool`) | G1 | C1 (5632, done, fork `mt-ai-c1` `dea0fcb57`) | **changed** | Executor rewritten (0.1 `LabCpu.inl` 378 lines, 0.2 717 + `LabCpuDiagnostics.inl` 122): helper work handles kept per lane for the pool's life, a dispatch gate keyed by thread id, refusal of nested and foreign-thread calls, per-turn CSV summaries, a standalone host test (`64bit/tests/LabCpuTests.cpp`, 401 lines, run under ASan per its header). Lane count: `VP64_MT_THREADS`, else `VP64_LAB_LANES`, unset = "auto" = the process affinity's CPUs capped at 16 (0.1: 16), invalid = 8. New wrapper `VP64CpuWorkers` (one master switch, a per-caller "used" bit) and `VP64WorkerBatch` (game-core lock guard, "private floods allowed" = no path-finder verify build and `MOD_CORE_DEBUGGING` off). New: the server pushes every key into the DLL (4.1). Still there: `std::abort()` in `CvGame::uninit` when the stop fails and in `~AsyncTicket` on a foreign thread; the background `Begin`/`Join` and `RunWithOwner` are kept but no 0.2 caller uses them |
| 01 trade route worker pool (`TradeRouteWorkers`) | G2 (search part) | C2 (5633, ready, not started) | **changed** (smaller) | 0.1's `LabTrade*` (7 files, about 1,000 lines with queue, reuse, tile plan, rivers, capacity, retire) replaced by one `VP64TradeRouteWorkers.inl` (325 lines): a per-plot map snapshot, one private `CvStepFinder` subclass per lane with its own trade land and water cost and validity functions over the snapshot, all origins' land and sea floods as one batch, rows handed out in the loop order with a per-origin configuration check. G3 (trade bounds, `LabTradeRange`/`LabTradeBounds`) is **not** in 0.2 |
| 02 tactical target distance reuse (`TacticalMapReuse`) | G6 | C4 (5635, ready, not started) | **changed** | 0.1's `BetaH2Targets.inl` (146 lines, two overlapped jobs on the P3 dense fill) replaced by `TacticalMapDistances.h`: a cached neighbour table, one passability capture (land and sea bits per plot, re-coding `LandUnitSimplePlotValid` and `NavalUnitSimplePlotValid`), two breadth-first floods as two jobs writing P3's two dense arrays directly. Only with `VP64_SPEED_P3` (not its verify build) and maps of at least 4,096 plots |
| 04 trade route scoring (`TradeRouteScore`) | G2 (scoring part) | C2 (5633) | **same** | 0.1's `LabRouteScore` as `VP64TradeRouteScore.inl`: the game thread reads every distinct plot's danger, passing and terrain inputs once (a map keyed by plot), workers only sum per route. Refused while the tactical map is stale |
| 09 geometric city distance maps (`GeometricCityDistance`) | G5 | C3 (5634, ready, not started) | **same** (minus a variant) | `LabGeometry` without 0.1's "folded" distance and its switch file; otherwise 13 + 19 lines of plumbing |
| 08 city path distance maps (`CityPathDistance`) | G4 | C3 (5634) | **same** (minus the overlap mode) | `LabDistance.h` identical (the hard-coded edge cost scales stay); `LabDistance.inl` loses 0.1's background pipeline (`Begin`/`Join`, mode "overlap") for chunks of 2 jobs per lane run one after the other |
| 10 army path evaluation (`ArmyPathEvaluation`) | G9 | C6 (5637, in flight, fork `mt-ai-c6` `52294494d`, task-5637 `7a400f10e` interim) | **same** | Switch and lock plumbing; the two generation steps per city now one call `AdoptArmyFloodSnapshot` (generation +2, `Configure`, `Reset` on the shared finder) in place of 0.1's two `RetireLabTradeSearch`; `MOD_CORE_DEBUGGING` test folded into "private floods allowed"; the release at `uninit` no longer aborts |
| 11 tactical neighborhood analysis (`TacticalNeighborhood`) | G10 (zones) | C4 (5635) | **same** (minus pairing) | `LabNeighborhood.h` identical; the `.inl` loses 0.1's `RunWithOwner` pairing with the strength capture |
| 12 military strength projection (`MilitaryStrength`) | G10 (strength) | C4 (5635) | **same** (minus pairing and layout) | `LabStrength.h` identical; the `.inl` loses the zone-capture pairing and the `VP64_MT_STRENGTH_LAYOUT` switch (the packed layout code stays but nothing turns it on) |
| 13 tactical visibility batches (`TacticalVisibility`) | G18 | C7a (5638, in flight, fork `mt-ai-c7a` `a94bcd9e7`, task-5638 `ac30bd0e0` interim) | **same** | `LabSightKernel.h`, `LabSightBatch.h` identical to 0.1; `LabSightPass.h` 12 lines (executor names, `1LL*` in one size test, a catch around the trace push); the frame now also needs the key |
| 14 diplomatic posture links (`DiplomaticPosture`) | G10 (posture: `PostureLinks.h`, `PosturePlan.inl`) | C4 (5635) | **same** | `PostureLinks.h` identical; switch plumbing only. Despite the name it is the tactical map's posture pass, not diplomacy |

Rows of 0.1 that 0.2 does not touch, with our steps: G3 (C2), G7 and G8 (C5, done), G11 and G12 (C7a), G13-G17 and
G20 (C7b, done), G21 (C10, done), G22 (C8, done; 5646 A/B in flight), R1 and R3 (C9, 5641), R5 (C10), R8 (C11, 5643),
P1 and P2 (C12, done).

## 3. Verdicts on our in-flight ports

| Ticket | Step | Verdict | Reasons from the diffs `[C]` |
|---|---|---|---|
| 5637 | C6 army paths (G9) | **Keep our port** | Patch 10 is 0.1's G9 (`ArmyPathWorker.inl` 14 changed lines, `ArmyPathBatch.inl` 34, all plumbing). Our port already goes further where 10 is still weaker: (1) 10 prices steps with `LabDistance::EdgeCost` (base 120 written in), ours writes the scales with `PATH_BASE_COST` and before each batch checks through stock `Configure` that the step finder's callbacks are the ones the copy models; (2) 10's `AdoptArmyFloodSnapshot` steps the generation but not P5's destination stamp, which ours steps as stock's `GetMultiplePaths` does (mt-ai-c6.md 3.2); (3) 10 runs inside a private branch added to `FindPathWithCurrentConfiguration`, ours leaves that function untouched; (4) 10 holds the game-core lock for the whole `UpdateAttackTargets`, ours releases it after the last row; (5) 10's executor still aborts on a failed stop. Nothing in 10 is missing from ours. No rebase |
| 5638 | C7a threat rosters, danger first reach, sight pass (G11, G12, G18) | **Keep our port** | Patch 13's kernel and batch are byte-identical to 0.1's (0 changed lines), which C7a took; 13 adds only the executor names, a `1LL*` size product (our port's `iWidth * iHeight` cannot overflow at Civ V map sizes `[I]`) and a catch around a trace push. 13 also keeps an always-compiled copy of stock `CvPlot::ChangeKnownAdjacentSight` with verify hooks (stock's text compiled out under `VP_OUT_OF_PROCESS && _WIN64`): our port rightly does not take it (an upstream change to that function would not reach the x64 build). G11 and G12 are not in 0.2 at all |
| 5641 | C9 background autosave, reused buffer (R1, R3) | **Keep** | 0.2 has no save, proxy or server save change (its runtime lines are options, the key push and a test) |
| 5643 | C11 terrain bake order (R8) | **Keep** | 0.2 has no render change |
| 5646 | C8 SAVEBLK forward port against G22 | **Keep** | 0.2 has no save-writing change; the A/B of 5646 stands as planned |

## 4. What every 0.2 patch shares

### 4.1 How the options reach the DLL `[C]`

- Each patch adds one `[Performance]` key (0 or 1, default 0) to `options/` (`vp64_options.h` id, `vp64_options.cpp`
  row with description and title, `kCatNone`, no `needsKey`), a `docs/OPTIONS.md` section and a test-count bump; 00 adds
  a loop test that every new key starts at 0, takes its maximum, and refuses maximum + 1.
- 00 adds `server/src/srv_gameplay_options.h`: after the DLL loads (both server modes, `srv_main.cpp` and the remote
  main), the server calls the DLL export `VP64<Key>Control(int)` of every key, the pool's first; a caller is pushed
  its value only if the pool key is on, a missing export is logged, and at session end each `VP64<Key>Uses()` export
  is logged ("used = 0/1"). This is the pattern our `SrvHiddenEmbark::Apply` and `SrvDeferAIDiplomacy::Apply` already
  use, so it fits the product's options path.
- Inside the DLL each key is a plain `bool` set by its export; with the key on, an environment variable
  `VP64_MT_<ITEM>_MODE` may still pick serial, verify or (default) parallel, and `VP64_MT_*_TRACE`, `*_FAIL` (fault
  injection) and `VP64_MT_SUMMARY`/`VERIFY`/`TRACE`/`OVERLAP_TRACE` remain. The lane count is not a key (section 2, 00).
- The multiplayer guard is in each caller (`isGameMultiPlayer()`), with the game-core thread test; the wrapper itself
  does not test multiplayer. Everything is inside `VP_OUT_OF_PROCESS && _WIN64`, so the i0 (32-bit) build is untouched.
- `#line` directives follow the inserted blocks, as our own packages do.

### 4.2 The keys against ours (for 5645)

| 0.2 key | Our key (C1's table, mt-ai-c1.md 2) |
|---|---|
| CpuHelperPool (0/1; lanes automatic) | AiWorkerThreads (0 = off, 1-16 lanes) |
| TradeRouteWorkers, TradeRouteScore | AiParallelTrade (one key for G2) |
| GeometricCityDistance / CityPathDistance | AiParallelGeometry / AiParallelDistance |
| TacticalMapReuse | AiParallelTacticalTargets |
| TacticalNeighborhood, MilitaryStrength, DiplomaticPosture | AiParallelZones (one key for G10) |
| ArmyPathEvaluation | AiParallelArmyPaths |
| TacticalVisibility | AiSightFastPass |

Ids: 0.2 numbers its keys 62-72 from 0.1b9's kCount 62; main has `kWarSongsOnly = 62` and 5605 reserves 63, so a port
renumbers (5645 planned ids from 64). Recommendation: 5645 takes the author's key names where the item and its scope
match (players can then share one options file between his build and ours; our split of G2 and G10 into several keys
then follows his), keeps `AiWorkerThreads` as the lane count beside `CpuHelperPool`, and delivers the values by his
server-push pattern into C1's accessor (one `Control` export per item, or one export taking the item and the value).
The MC decides; nothing here depends on it.

### 4.3 Memory and allocation notes `[C]`

01 keeps up to 16 private step finders (each with a full node array) for the game's life in `CvGameTrade`; 10 keeps 16
in a static workspace until `uninit`; 08 builds up to 16 private finders on every `CvDistanceMapByPathLength::Update`
call and frees them after. On a Huge map that is about 10,240 nodes per finder `[I: size per node not measured]`. A
port measures the peak working set with the keys on (the metrics ledger's memory sampler).

## 5. Findings per patch for a port (what D24 and a verify run must cover) `[C]` unless marked

- **00:** take nothing that changes C1's contract. Worth taking into C1: the automatic lane count from the process
  affinity (cap 16) as the meaning of "on" when no count is given, and the ASan host test's cases that our host test
  lacks (nested refusal, 120 lane combinations, partial setup failure and retry). Not to take: the aborts, the
  environment lane variables, the CSV diagnostics (our counters cover them).
- **01:** its land cost and validity are a hand re-coding of stock `TradePathLandCost`/`TradePathLandValid` (and the
  water pair): the route discounts 70/54, woodland 40, river 40 or ignore terrain, the passing-yield discount capped at
  20, the desert/snow/forest/jungle/marsh and hills penalties, `IsAlongSameRiver` rebuilt from river-side bit masks.
  Read against stock 2026-12-17 the branches and constants match; equality must still be proven by a verify mode
  (stock cost per edge against the copy) because stock reads live plots and the trade cache's scratch data. Its
  closed-node walk does **not** call `CanEndTurnAtNode` as stock `GetMultiplePaths` does (check what that returns for
  trade path types). It bypasses the trade package's `VP64TradeLookup`/`VP64TradeStore`/`VP64TradeTouch`
  (`VP64_SPEED_TRADE`, 4808): stored results and touch records of the package are not refreshed for worker rows
  `[I: results equal, the package's later hit rate may change]`. `AdoptTradeRouteSnapshot` steps the generation once
  per search but not P5's destination stamp (C6 found both needed, mt-ai-c6.md 3.2). C6's approach (stock callbacks
  checked through `Configure`, stamps stepped) is the model for C2.
- **02:** the passability capture re-codes stock's two simple validity functions, with one owner-access cache per
  owner; distances are breadth-first hop counts, which must equal `GetPlotsInReachSimple`'s `iPathLength` for both
  domains, including the start plot accepted when it cannot be entered (the patch says so). The reuse path leaves
  `gDistanceToTargetPlots` with two empty tables (a non-empty map, so P3's dense reader answers): any reader of those
  tables other than P3's (only the P3 verify build, which turns the patch off) would see nothing.
- **04:** the author's two paired runs were 1.53 % and 1.74 % **slower** with it on; all live reads stay on the game
  thread and only additions move to workers. Recommendation: do not take.
- **08:** `LabDistance::EdgeCost` still writes the army step scales into the code against a base of 120 (the 5629
  inventory's "high" risk); `TurnLimit` 36 equals stock's own literal. The patch restructures stock
  `CvDistanceMapByPathLength::Update` into a function used by both paths (the key-off path's text is stock's). It
  handles the lazy read of `GetClosestCityDistanceInPlots` that a NO_PLAYER army step cost can make (it repeats one
  such read when the geometric map is dirty, else falls back to stock).
- **09:** the tie rule equals stock's `SCityTiebreak` as `UpdateDistanceIfLower` applies it (plot owner equal to the
  incumbent's owner replaces; a missing incumbent city replaces; an earlier founding turn replaces), and the default
  slot (`SHRT_MAX`, owner `0xFFFF`, feature -1) equals stock's `SContent` default. Low risk.
- **10:** see section 3 (C6).
- **11:** edges are emitted per 768-plot job in x-major order and merged job by job with de-duplication; equality with
  P4's own neighbourhood order is by construction `[I]`, to be shown by its verify mode.
- **12:** the projected path does not count `nPairs` (P4's statistics counter, read only by its counting build); the
  projection radius is recomputed as `(era + AI_TACTICAL_RECRUIT_RANGE) / 2`, which must equal P4's own.
- **13:** see section 3 (C7a). Below 1,024 sources nothing changes; from 1,024 to 4,095 the re-coded kernel runs on the
  game thread; threads only from 4,096.
- **14:** the threaded work is a binary search per neighbour link (at least 512 links, 192 per job) to replace
  `GetZoneByID` lookups in the posture pass; it is re-checked against the live lookup after a danger refresh. The work
  per job is tiny `[I: dispatch likely costs more than it saves]`; a serial precomputed slot table would keep the gain.

## 6. Proposed steps (replacing the not-started parts of C2, C3, C4)

Common to each: an adapter header mapping the author's `VP64CpuWorkers::Run`/`LaneCount` and `VP64WorkerBatch` onto
C1's `VP64MtAi::Run`/`Lanes()`/`ItemOn()` (about 40 lines, once, in C2a), so the caller files are taken from the 0.2
patch with the author as commit author; the item's switch replaced by C1's `KeyOn`; the environment mode, trace and
fault variables removed or kept test-only; D24 key on against off at lanes 1, 8, 16; a verify run; the PERFORMANCE.md
series. Hours are porting and functional checks; each measurement series adds about 4-6 oldpc hours as before.

| Step | From 0.2 | Replaces | Size | Notes |
|---|---|---|---|---|
| C2a trade route searches on workers | 01 (+ the adapter) | C2's G2 search part | 9 h | Costs checked against stock per edge in verify mode; `CanEndTurnAtNode` and the trade package's store and touch records settled; P5 stamp stepped (C6's rule) |
| C2b trade bounds | none (0.1 G3) | C2's G3 part | 3 h | Unchanged from the 0.1 plan; single-threaded |
| C2 scoring | 04 | C2's G2 scoring part | 0 h | **Not taken**: the author measured it slower; written down here as the reason |
| C3a geometric city distance | 09 | C3's G5 | 4 h | Low risk |
| C3b city path distance | 08 | C3's G4 | 8 h | The hard-coded edge scales checked against stock's army step callbacks as C6 does (or read from them) |
| C4a tactical target distances | 02 | C4's G6 | 5 h | Hop counts against `GetPlotsInReachSimple` on mixed coasts and disconnected areas |
| C4b zone neighbours and strength | 11, 12 | C4's G10 | 9 h | Both on P4; one verify run each |
| C4c posture links | 14 | C4's G10 (posture) | 2 h, or drop | Measure the threaded form against a serial slot table first; take the faster |

Total about 40 h against the 43 h of C2, C3, C4 in the 0.1 plan (multithreaded-ai-port.md 7), with C2's scoring part
dropped. The 0.2 split also lets the MC order them by expected gain: the author's job counts (section 7) put most
helper work in trade searches (01), strength (12) and neighbours (11).

## 7. The author's evidence and open checks (issues #2-#12, read 2026-12-17)

- **Common evidence:** "The combined 43-slot build matched stock gameplay checkpoints and decoded saves" on Huge
  Communitas-VP with 12 living major civilizations, turns 200-202, 2026-12-17 05:20:35-05:23:55 CST (06:20-06:23 EST),
  headless. Controls with only the pool, the master off and all off submitted zero batches; with all callers on 4,277
  batches completed without reported failures. Identity is his own method (checkpoints and decoded saves), not our D24;
  3 turns of one save; lane count and machine not stated.
- **Work per caller with that caller alone** (helper jobs of all jobs, batches): 01 3,163 of 3,582 (202); 02 344 of 790
  (395); 04 370 of 148,386 (2,638); 09 68 of 78 (3); 08 222 of 242 (8); 10 374 of 484 (58); 11 1,100 of 3,393 (377);
  12 3,002 of 5,025 (377); 14 249 of 1,515 (219). He notes these show how work was distributed, not a gain.
- **Timings:** only 04: two short headless pairs (turns 203-206, runs started 05:54-05:56 CST) took 1.53 % and 1.74 %
  longer with scoring on, games and saves matched. **No turn-time gain is claimed for any 0.2 patch.**
- **13:** eligible sources peaked at 3,071 on turns 200-202 and 3,494 on turns 260-262, under the 4,096 threshold, so
  no helper ran in game; native checks at 4,096 and 4,099 passed.
- **Open checks he lists** (each issue also lists "repeatable on/off turn times on the same save and gameplay and save
  parity before changing defaults"): 00 single-lane fallback, other CPU counts, repeated starts, clean shutdown, no work
  with the master off or pool only; 01 reachable destinations, paths and ties for coastal, inland and blocked cities;
  02 land and naval distances on mixed coasts and disconnected areas, target order; 04 longer paired timings, snapshot
  and dispatch cost apart, ties between equal scores; 09 equal-distance ties, wrapping, founding and capture; 08
  unreachable cities, ownership changes, equal-cost paths, after a route change; 10 transports, disconnected land,
  blocked routes, fallbacks, selected paths and operations against stock; 11 ordered neighbour lists at map edges,
  coasts and zone borders, repeated evaluations; 12 zone totals and decisions after reinforcement, movement and losses,
  other worker counts; 13 a replay with at least 4,096 sources where a helper really works; 14 links and postures
  across war, peace and visibility changes, danger refreshes and the serial fallback.
- Our D24 (key on against off, tiny and standard, lanes 1, 8, 16) and the PERFORMANCE.md series cover his parity
  check; his edge cases are the verify-mode inputs for each step.

## 8. Not verified

- Nothing of 0.2 was built or run here; "applies" means `git apply --check` on `a545ce0fb` only.
- The equality claims of section 5 are from reading the patches against the base, not from runs.
- The memory figures of 4.3 are not measured.
- Whether the server-push pattern or the DLL reading the options file suits C1's accessor better is a design choice
  left to 5645.

## 9. Commands (2026-12-17, run from `C:/c5-64bit-work/5692/`)

```
gh issue view <n> -R OberjarlMagnus/Experimental-Build-VP64-5.5.1- --json number,title,body,comments   # n = 2..12
git clone https://github.com/OberjarlMagnus/Experimental-Build-VP64-5.5.1-.git src                     # new empty folder
git -C src show origin/mt-0.2alpha/<name>:patches/0.2alpha/<name>.patch > patches/<name>.patch; sha256sum patches/*.patch
git clone --filter=blob:none --no-checkout https://github.com/VoxPopuliTeam/VP64.git fork
git -C fork worktree add --no-checkout ../base a545ce0fb
MSYS_NO_PATHCONV=1 git -C base sparse-checkout set --no-cone /CvGameCoreDLL_Expansion2/ /64bit/options/ /64bit/server/src/ /64bit/docs/OPTIONS.md /64bit/tests/
for n in 00 01 02 04 09 08 10 11 12 13 14; do git -C base apply --check ../patches/$n-*.patch && git -C base apply ../patches/$n-*.patch; done
diff -u -w --strip-trailing-cr <5629 source copy>/gameplay/CvGameCoreDLL_Expansion2/<file> base/CvGameCoreDLL_Expansion2/<file>
```

Git Bash rewrites a leading `/` in `sparse-checkout` patterns into a Windows path; `MSYS_NO_PATHCONV=1` prevents it (the
first attempt checked out nothing). `git grep` over a blobless clone fetches every blob: use the sparse checkout.
