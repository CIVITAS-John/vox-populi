# Multithreaded AI port, child C5: the path finder's reach without the index and the mixed flood (ticket 5636)

Epic 5628 (D420), child C5, rows G7 and G8 of [multithreaded-ai-port.md](multithreaded-ai-port.md) section 4.1. Written
2026-12-16 from 00:30 EST by impl-5636 (account B, workstation) while the OWNER PLAYS hold #44550 held (light builds
only, no game, no LTO). Confidence: `[C]` read in the source by impl-5636 (the pin's files, the build's source copy in
`C:/c5-64bit-work/5629/src/`, read only, nothing of it run), `[L]` run, `[I]` inferred.

## 0. In brief

- Fork branch **`mt-ai-c5`** of VoxPopuliTeam/VP64, from the x64 0.1b9d pin **`cd49e5a20`** (branch `x64-0.1b9d-pins`):
  the port **`8b7524c17`** (pushed 2026-12-16 00:59 EST), author OberjarlMagnus (the code is adapted from that
  build), committer the fork handle, and `91f0cb25c` (the test counters written while the game runs, section 4). Files:
  `VP64MtAiC5.h` (new: description, keys, sites), `VP64MtAiC5.inl` (new: definitions, included at the end of
  `CvAStar.cpp`), blocks in `CvAStar.h`, `CvAStar.cpp`, `CvTacticalAI.cpp` and `CvHomelandAI.cpp`. Every block is
  `#if defined(VP64_MT_AI_C5)` with the stock text in its `#else` branch and `#line N` after it; the define-off text
  equals the pin line for line (`perf/evidence/0562/5322/linecheck55.py --base cd49e5a20 --define VP64_MT_AI_C5`: OK,
  4 files, 12 blocks, 2026-12-16 `[C]`).
- **Two keys, both off by default**: `[Performance] AiReachNoIndex` (G7) and `[Performance] AiMixedFlood` (G8). Until
  C1 (ticket 5632) gives the DLL its options reader, each key is read once per process from an environment variable,
  `VP64_AI_REACH_NO_INDEX` / `VP64_AI_MIXED_FLOOD` (`1` or `on` = on; unset or anything else = off), the form MC-B
  approved for the interim (#44621). The define has **no marker row** in `tools/x64-dll/build.py` yet (MC-B #44621: C1's
  or each child's, asked of the MC in #44620); builds pass it through `CL=/DVP64_MT_AI_C5`.
- **Both items are exact by reading** (sections 2 and 3): the game with a key on is the game with it off `[C]`. Live
  (section 5): D24 PASS with both keys on (release-pgo `33a9c338`, tiny and standard), and a tiny game with the
  counters shows every site taking the shortcut (12,743 calls without the index, 4,432 floods, 0 refused) with the
  game IDENTICAL to keys off by statscmp (2026-12-16) `[L]`. **The gain** (grade A, oldpc, huge H551 turns 201-220,
  6 rounds, 2026-12-16, ticket 5656, section 5): both keys on **-0.95 %** s/turn (95 % CI -1.44 .. -0.46 %), significant;
  `AiReachNoIndex` alone -0.52 % and `AiMixedFlood` alone -0.09 %, neither significant; all three games IDENTICAL to
  keys off `[L]`. (Replaced 2026-12-16 20:48: "The gain (grade A, oldpc) is not yet measured.")
- **Guards**: a key acts only outside network multiplayer (`isGameMultiPlayer`), on the game core's update
  (`CvGame::IsGameCoreUpdate`, which also covers `EnableGameCoreThreading = 0`), with `MOD_CORE_DEBUGGING` off;
  otherwise the stock call runs. The flood has its own finder guard (section 3.2).
- **Not taken from the build**: its army queue (`LabArmyKeys::OpenSet`, the flood's default "mode 2"): our pin already
  has the open-list package (`VP64_SPEED_OPENLIST`, ticket 5329), whose heap pops the same order, and the build's
  queue works on `m_openNodes`, which that package leaves empty (section 3.3). Also not taken: the trace files
  (`VP64_MT_FLOOD_TRACE`, the requirement and explorer traces), the build's environment switches, and the
  re-entrancy counter `LabDirect::sharedDepth` (replaced by a request taken at the search's start, section 3.2).

## 1. Origin and credit

The code is adapted from OberjarlMagnus's "VP64 Multithreaded AI" v0.1.0-beta, source zip of gameplay revision
`676ffbfeb` (SHA-256 of the zip in [multithreaded-ai-port.md](multithreaded-ai-port.md) section 1): `LabMixedFlood.inl`
(the flood), `CvAStar.cpp` (`LabCollectReach`, `GetPlotsInReachForIteration`, `LabTacticalIteration`,
`LabExplorerIteration`, the flood's guard in `FindPathWithCurrentConfiguration`), `CvTacticalAI.cpp`
(`GetAllPlotsInReachThisTurnImpl`, sites 2003 and 5004), `CvHomelandAI.cpp` (the explorer site). The build's files carry
no copyright line; the build is a derivative of the Vox Populi DLL and under its licence (`License.rtf`), and so is
this port. The fork commit names the author as git author and states the adaptation; `VP64MtAiC5.h` names the origin.

## 2. G7, AiReachNoIndex: reach queries without the lookup index

### 2.1 What the stock code does `[C]`

`CvPathFinder::GetPlotsInReach(x, y, data)` (`CvAStar.cpp`, pin line 4674) floods without a destination, collects
every closed node that may end a turn into a `ReachablePlots` with `insertNoIndex`, and then calls
`ReachablePlots::createIndex()`: it fills `lookup` with (plot index, position) pairs and `stable_sort`s them. The index
serves only `find()` (a `lower_bound` in `lookup`) and `operator==`/`!=` (which compare `lookup` too). `createIndex`
reads only the container; it touches no game state, cache, counter or random number. `begin()`, `end()`, `size()` and
`empty()` read `storage` alone.

### 2.2 The five sites and what their callers do with the result `[C]`

| Site (key `VP64MtAiC5::Site`) | Stock call (pin line) | Finder, path type | What the caller does with the result |
|---|---|---|---|
| `SITE_TACTICAL_RECRUIT` | `CvTacticalAI::PlotReinforcementMoves`, `GetStepFinder().GetPlotsInReach(pTargetPlot, data)` (2003) | step finder, PT_ARMY_MIXED, wildcard player | one forward walk (`relevantPlots`, lines 2006-2076); no other use |
| `SITE_TACTICAL_HARASS` | `CvTacticalAI::FindUnitsForHarassing`, `GetStepFinder().GetPlotsInReach(pTarget, data)` (5004) | step finder, PT_ARMY_MIXED, own player | one forward walk (line 5007); no other use in the function |
| `SITE_SIM_MOVES` | `CvTacticalPosition::updateMoveAndAttackPlotsForUnit`, `TacticalAIHelpers::GetAllPlotsInReachThisTurn(...)` (11218) | path finder (two-layer), unit movement | `size()` for `CanStopCountingSafePlots`, one forward walk that copies the kept entries into `reachablePlotsPruned`, which gets its own `createIndex()` before it is cached |
| `SITE_SIM_SUPPORT` | `CvSupportPosition::updateMovePlotsForUnit`, the same call (12796) | as above | as above |
| `SITE_EXPLORER` | `CvHomelandAI::GetBestExploreTarget`, `GetPathFinder().GetPlotsInReach(iRefX, iRefY, data)` (327) | path finder, unit movement | `empty()`, one forward walk (lines 330-337); no other use |

No site calls `find()`, compares two containers or hands the container to another function. So the index is never
read, and leaving it out changes nothing but the time and the memory `[C]`. The same holds for the build's own reading
(inventory row G7, "low if each such caller truly never looks up by plot").

### 2.3 The port

`CvPathFinder::VP64GetPlotsInReachForWalk(x, y, data, site)` (and a `const CvPlot*` overload with the stock null check):
with both keys off or the guard refusing, it returns the stock virtual `GetPlotsInReach(x, y, data)`. Otherwise it runs
the stock body (the same statements: lock, `Configure`, `FindPathWithCurrentConfiguration`, the closed-node walk with
`CanEndTurnAtNode`, unlock) and leaves out `createIndex()` when `AiReachNoIndex` is on. The two tactical simulation
sites go through `VP64MtAiReachThisTurnForWalk` in `CvTacticalAI.cpp`, the same search data as
`TacticalAIHelpers::GetAllPlotsInReachThisTurn`. Other callers of `GetPlotsInReach` are unchanged.

## 3. G8, AiMixedFlood: the army mixed reach search as one loop

### 3.1 What the stock search does at the two tactical sites `[C]`

The step finder configured for `PT_ARMY_MIXED` (pin `CvStepFinder::Configure`, with `VP64_SPEED_P5`): cost
`VP64P5ArmyStepCost`, validity `VP64P5ArmyStepValidMixed`, heuristic `StepHeuristic`, no destination test, no extra
children, no initialise or uninitialise callback, `m_iBasicPlotCost = PATH_BASE_COST` (120). With no destination
(-1, -1) `FindPathWithCurrentConfiguration` loops: round, `GetBest()`, `CreateChildren(best)` until the open list is
empty (`IsPathDest` is false for -1, -1, so `m_iDestHitCount` stays 0). Per popped node, `CreateChildren` visits the six
neighbours: `m_iTestedNodes++`; P5's PF13 skip (a child whose known cost is above 0 and at most the node's known cost
plus `PATH_BASE_COST * 54 / 100` = 64); `udValid`; `LinkChild` (refuses every child when `m_iMoves == 0` and
`m_iTurns + 1 >= iMaxTurns`; then the cost, `NS_OBSOLETE` when it does not improve a known cost, the parent loop check,
the child appended to the node's contiguous children, and the step finder's `NodeAddedToPath`); `m_iProcessedNodes++`
on `NS_VALID`; `AddStopNodeIfRequired` (always false in a step finder). The step finder's `NodeAddedToPath` sets parent,
known cost, total = known * `giKnownCostWeight` + heuristic * `giHeuristicCostWeight` (the heuristic is computed only
for a valid destination, so it stays 0 after the node's `clear()`), `m_iMoves = 0`, `m_iTurns = parent + 1`, and
`AddToOpen` for a new node (an open node is updated by `LinkChild`'s `UpdateOpenNode`).

Step costs (`VP64P5ArmyStepCost`, PF14: the same scales as stock `ArmyStepCost`) are 54, 67, 100, 157 or 213 % of 120,
doubled near an enemy city: never below 64. With positive costs and total = known, the search is Dijkstra's: a closed
node's known cost is at most that of any node popped after it, so a closed node is never improved (the
`ASNC_CLOSEDADD_UP` branch and `UpdateDownstreamNodes` never run here) and every closed node except the start (known
cost 0) falls under PF13 when it is met again.

### 3.2 The flood and its guard (`VP64MtAiC5.inl`) `[C]`

`CvAStar::VP64MtAiMixedFlood()` runs the loop above with the same open list (`GetBest`, `AddToOpen`,
`UpdateOpenNode`: with `VP64_SPEED_OPENLIST` the package's heap, which pops the stock order) and the same counters
(rounds, tested, processed). It differs from the stock calls only where their answer cannot change anything:

| Shortcut | Stock calls skipped | Their side effects | Why nothing changes |
|---|---|---|---|
| A node at the turn limit: count its neighbours as tested, link nothing | PF13 test, `VP64P5ArmyStepValidMixed` per neighbour, `LinkChild`'s refusal | the P5 validity memo of land plots (`uValidGen`, `bValid`) | `LinkChild` refuses before reading a cost; the memo is a per-search cache of a pure answer (stock `ArmyStepValidMixed`: `isRevealed`, terrain, `ArmyCheckTerritory`, no write) and is refilled by the next caller when stale |
| A wildcard search (`ePlayer == NO_PLAYER`, the reinforcement site): no validity call | `VP64P5ArmyStepValidMixed` | the same memo | stock `ArmyStepValidMixed` returns TRUE for a wildcard before reading anything |
| A child with a known cost whose two cost memos are filled in this search: cost first, dropped when it cannot improve | the validity call (cost is read from the memo) | the validity memo | `LinkChild` returns `NS_OBSOLETE` for any validity answer; reading a filled cost memo has no effect |
| The start node met again (known cost 0) | none: the stock `udValid` and `LinkChild` run | | the shortcuts above assume known cost > 0 |
| Linking | the calls `LinkChild` and `NodeAddedToPath` | none | the flood writes the same fields in the same order (children contiguous, as each node is expanded once) |

New pairs are tested for validity before their cost is first computed, as in stock, so the first fill of a cost memo
(which reads `GetClosestCityDistanceInPlots`, a lazily refreshed distance map by plots, `CvDistanceMapByPlots`, no path
search) happens for the same pairs and in the same order as in stock. Even where a refresh moves, it gives the same map
(the P3 package's TA14 note, `CvPlayerAI::IsNicePlotForCitadel`: "rebuilding an up-to-date map gives the same map")
`[C]`.

The guard `CvAStar::VP64MtAiFloodGuard()` (the build's guard, kept whole): the finder is `GC.GetStepFinder()`, path
logging off, the game-core lock held, `giKnownCostWeight == 1`, no destination, no destination/initialise/uninitialise/
extra-children callback, `udValid == VP64P5ArmyStepValidMixed`, `udCost == VP64P5ArmyStepCost`,
`m_iBasicPlotCost == PATH_BASE_COST`, `PT_ARMY_MIXED`, no route, build, route purpose, rivers, unit, start moves,
minimum moves, flags or ZOC plots, `iMaxNormalizedDistance == INT_MAX`, and `0 < iMaxTurns <= 65535` (`m_iTurns` is an
unsigned short). Both tactical sites build their search data with the army constructor
(`SPathFinderUserData(player, PT_ARMY_MIXED, NO_PLAYER, turns)`), which sets exactly those values.

The flood is asked for by the reach call (`VP64GetPlotsInReachForWalk`, only at the two tactical sites, only with
`AiMixedFlood` on and the guard holding): it sets a request naming the finder right before
`FindPathWithCurrentConfiguration`, which takes (clears) it as its first statement. A search started later from a
callback cannot see it. The build counted the step finder's nesting depth instead (`LabDirect::sharedDepth == 1`). The
flood is compiled only with `VP64_SPEED_P5` and without P5's verify and spoil builds (it calls P5's callbacks and memo).

### 3.3 Why the build's army queue is not taken `[C]`

The build's flood has two queue modes; its default (`VP64_MT_TACTICAL_QUEUE` unset = on) is mode 2,
`LabArmyKeys::OpenSet<CvAStarNode,256>` over `m_openNodes`, ordered "cost, then y, then x". The build's base
(`b13925c`) has no open-list package. Our pin's `AddToOpen` puts nodes into `m_vp64Open` (`VP64_SPEED_OPENLIST`) and
leaves `m_openNodes` empty, so mode 2 would start from an empty set and its fallback (`SiftDownOpenNode` over
`m_openNodes`) would work on the wrong list. The open-list package already does what mode 2 was for: packed keys in a
binary heap, with PrNodeIsBetter's whole order (total, heuristic, Y, X, stop flag). With heuristic 0 and no stop nodes
that order is "cost, y, x", so mode 2 would pop the same sequence anyway. Mode 1 (the finder's own `GetBest`) is
ported.

## 4. Counters and the test switch

`VP64_MT_AI_C5_DIR=<folder>`: the DLL writes `VP64MtAiC5-<pid>.txt` there, at most once a second while the counts
change and at unload (from `91f0cb25c`; `8b7524c17` wrote it only at unload, which the server never reaches: it ends
with `TerminateProcess` (`server/src/srv_main.cpp`, "The DLL's static destructors and threads are not run"), so the
D24 of 2026-12-16 left 0 files `[L]`). It holds: the two keys, whether the
flood is compiled, per site the calls that ran stock, without the index and with the flood asked for, and the floods
that ran or were refused by the finder guard. An identity run uses it to show that the shortcuts ran (a key-on arm
whose counters stay at zero proves nothing). Because the server's `TerminateProcess` still cuts off the last rewrite,
a file holds the counts up to about one second before the end: two runs of the same game can show totals a few
per cent apart (2026-12-16: 12,743 against 13,126 over a tiny game of 13-14 s, section 5) `[L]`. Compare the games by
statscmp, never by these totals.

## 5. Builds, identity and measurement

Scripts in `server/evidence/5636/` (run from the repository worktree root): `clone_5636.sh` (own `--shared` clone,
handle identity, remote `vp64`, the x64 0.1b9*/0.1b10* pin branches, refuses when `mt-ai-c5` exists on VP64),
`branch_5636.sh`, `edit_fork.py` (applies the blocks to the pin's text by anchors, `#line 0` placeholders; then
`linecheck55.py --fix`), `commit_5636.sh <message> [author]`, `fast_5636.sh on|off` (x64 fast `--unlocked`
`--shorten --jobs 4`, `CL=-DVP64_MT_AI_C5` for `on`, through `quietlock.py run`, below normal through `bn_5636.sh`),
`privacy_5636.sh` (fork_identity.py check and the grep of the new commits), `push_5636.sh` (the new branch by name).
`fast_5636.sh rel` is the release-pgo build (an LTO place only) with the 0.1b9d pin's profile
`keep/pgo/vp64-cd49e5a20.profdata` (sha256 `175a9855...`, `--profile-unlocked`). `d24_5636.sh on|off [dll] [--dry-run]`
is the D24 SLOT (5563's form): run_d10 tiny + standard `--jobs 1`, x64 with C5 in a copy of the pin's server bin
(server.exe `ee255619`) against the pin's i0 x86 twin (i0-0.1b9d-pins `9c47a68cc` release, `115de941`, the same pair
as the pin's own D24 of 5569, 956 s), arm `on` with both keys on through the environment (run_d10 hands its
environment to the server), and the counters summed by `counters_5636.py`. Identity of arm `on` with the x86 twin is
identity with key off, which runs the pin's code.

Done 2026-12-16 `[L]`: x64 fast of `9672569b5` (the commit before a comment-only amend to `8b7524c17`: two header
comment lines changed, no line count changed) with `VP64_MT_AI_C5`: exit 0 in 135 s, 0 errors, 0 unresolved, the
narrowing gate 0 new (796 sites, baseline 809), DLL sha256 `a7ca1dca...` 13,945,856 bytes, holds both key names and the
counters file name (desk GAP #44633-#44634, MC hold #44630 place 59). The first try failed at the PCH in 9 s:
`CL=/DVP64_MT_AI_C5` reached clang-cl as a Git path (runbook section 0).

Done 2026-12-16 `[L]` (workstation, MC hold #44723 places): release-pgo of `8b7524c17` with the define and the 0.1b9d
profile: exit 0 in 319 s (link 242 s), 0 errors, 0 unresolved, PGO 18 of 30,175 functions unmatched (0.06 %), narrowing
0 new, DLL sha256 `33a9c338...` 17,205,760 bytes (SLOT #44725). **D24 PASS** with BOTH keys on (environment) on that
DLL against the x86 twin `115de941`: tiny and standard, writer, behaviour and cross-load all pass, 963 s (04:00-04:16
EST, SLOT #44729, `C:/c5-64bit-work/5636/d24-on/d24/report.txt`). Not shown by that run: that the keys acted (0
counters files, section 4).

**The keys act, and the game is unchanged** (2026-12-16 10:19-10:22 EST, workstation, SLOT #44954-#44957 at the
place of hold #44882, `proof_5636.sh`) `[L]`: x64 fast of `91f0cb25c` with the define, exit 0 in 116 s, 0 errors, 0
unresolved, narrowing 0 new, DLL sha256 `d56f4b97...` 13,946,368 bytes; then `run_server.py` on the D10 tiny spec
(`continents-tiny-fixed-seed.json`, new game to turn 100, `--save-mods none`, `--dll-log-flags 0`) twice in a copy of
the pin's server bin (server.exe `ee255619`), VP 5.5.1 data:

| arm | keys | autoplay | site calls stock / without index / flood asked | floods ran / refused |
| --- | --- | --- | --- | --- |
| on | both `1` | 13.8 s | 0 / 12,743 / 4,432 | 4,432 / 0 |
| off | unset | 12.2 s | 13,126 / 0 / 0 | 0 / 0 |

Per site with the keys on: tactical reinforcement 1,214 and harass 3,218 (each with the flood), sim moves 6,649, sim
support 38, explorer 1,624 (section 2.2's five sites, all reached). `tools/d10/statscmp.py` off against on:
**IDENTICAL**, 16 tables, 36,853 rows (the same row count as the D24 x86/x64 direct pair). Evidence:
`server/evidence/5636/proof-20261216/`. The two autoplay times are single runs of a 13-second game: no speed claim
can be read from them. The script's first form also compared the final save parts by hash: the pregame part was the
same, the body differed. That says nothing: the body carries the game GUID, which is not drawn from the seeded RNG
and differs between any two runs (the reason statscmp skips `uuid_hex`) `[I]`; the script now compares by statscmp.

Grade A on oldpc (`job5636.py`, `tb5636.py`, `oldpc_go.sh`, `analyze_5636.sh`; copies of impl-5642's job form for
5642, itself 5630's): one bin folder with the release-pgo DLL `33a9c338` (`8b7524c17`, which writes no counters in
a run: the timing arms carry no counter cost), 5630's save H551-T200 (`3229379c...`, VP 5.5.1 H spec Huge, 12
majors), timed turns 201-220, 6 rotated rounds of four arms: `off`, `g7` (`VP64_AI_REACH_NO_INDEX=1`), `g8`
(`VP64_AI_MIXED_FLOOD=1`), `on` (both); statscmp of round 1, off against each arm. The machine record is written by
the standard library and the Win32 API (`machine_text`), and `oldpc_go.sh` checks RTSS by `tasklist` (no PowerShell
in this ticket). TB_GRANT 5636-O1 given by MC-B (#44961): it yields to 5545 and 5642-O1, and needs the 6 GB free
commit floor, which oldpc did not meet on 2026-12-16 (5.74 GB at 06:33, waiting for the owner's reboot).

**Grade A not run** (2026-12-16, third impl-5636) `[L]`: at 12:59 EST oldpc passed every check of the grant
(`oldpc_go.sh`: memprobe `20261216-125854-c116` free commit 9.15 GB of an 18.29 GB limit, 8.11 of 15.92 GB physical
available; `tb.py status` empty; RTSS not running) and job `20261216-130006-4611` was submitted at 13:00:06 from
`task-5636` `1bedd2d86` (job code equal to the granted `e6735415c`; upload hashes in `server/evidence/5636/inputs.json`,
GRANT START #45043). It never started: the runner held it the whole time for a connected VNC viewer on oldpc (not the
MC's; quiet-testbed.md section 37.5). The grant lapsed at 18:00 and the job was cancelled before it started (MC-B
#45094's answer). The job, its inputs and the command stay ready for a new grant. (Rerun below, ticket 5656.)

### 5.1 Grade A result (ticket 5656, 2026-12-16 20:15-20:42 EST, oldpc) `[L]`

The job above, unchanged, run once by impl-5656 under TB_GRANT 5656-O1 (MC-B #45198): job
**`20261216-201417-9e04`**, submitted 20:14:17 from `task-5656` `3ac00a985` (the job code is main `4388fe715`'s
`server/evidence/5636/`; every upload checked equal to `inputs.json` first, `server/evidence/5656/check_inputs.py`).
Before it: `netstat` on oldpc showed TCP 5900 LISTENING only (no viewer), memprobe `20261216-201303-9c76` free commit
24.65 GB, `tb.py status` empty, RTSS not running. **Builds**: one bin folder, release-pgo DLL `33a9c338` (fork
`mt-ai-c5` `8b7524c17` with `VP64_MT_AI_C5`, 0.1b9d profile `175a9855`), server.exe `ee255619`, VP 5.5.1 data.
**Game**: save H551-T200 (`3229379c...`), timed turns 201-220 (to turn 221), AI logging off, statistics logging on (every run
writes the `stats.db` that statscmp reads); per-turn AI time from the server's `turn-times.tsv`, boot and load excluded. **Series**: 6 rounds of the four arms,
order rotated per round, one process at a time, 24 runs, 0 failed, 20:15:26-20:42:45; quiet job alone, foreign cores
0.097 (Defender's MsMpEng in 22 of 24 runs at 5-28 % of one core; one run flagged by windowcheck, `off` round 1);
oldpc i7-6700K, 4 cores / 8 threads, owner logged on (D74), free commit 24.4 GB of 34.3 GB at the end. Machine CPU
mean 16.6-16.7 % in every arm.

| arm | keys | mean s/turn | sd | median | min - max | 95 % CI | change vs off (95 % CI) | significant |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| off | none | 3.141 | 0.011 | 3.142 | 3.124 - 3.157 | 3.129 - 3.152 | | |
| g7 | AiReachNoIndex | 3.125 | 0.018 | 3.124 | 3.107 - 3.154 | 3.106 - 3.143 | -0.52 % (-1.13 .. +0.10 %), -16 ms | no (detectable ~0.75 %) |
| g8 | AiMixedFlood | 3.138 | 0.012 | 3.138 | 3.117 - 3.154 | 3.125 - 3.151 | -0.09 % (-0.58 .. +0.39 %), -3 ms | no (detectable ~0.60 %) |
| on | both | 3.111 | 0.013 | 3.113 | 3.091 - 3.127 | 3.097 - 3.124 | **-0.95 % (-1.44 .. -0.46 %)**, -30 ms | **yes** (detectable ~0.61 %) |

With the flagged run left out the picture is the same (on - off -0.85 %, CI -1.32 .. -0.38 %; g7 -0.41 %, g8 +0.01 %,
both not significant). **Games**: statscmp of round 1, off against g7, g8 and on: each **IDENTICAL** (15 tables,
217,283 rows), as sections 2 and 3 predict. Evidence: `server/evidence/5656/oldpc-9e04/` (analyze.txt,
windowcheck-series.txt, series.json, judge.txt, machine.txt, the three compares, ledger run records).

**Grade**: A for the series (6 interleaved runs per arm, quiet testbed, spread and load recorded). The one significant
result, both keys together at -0.95 %, lies under the 1 % line below which PERFORMANCE.md section 4 asks for 12 runs per
arm on a logged-on testbed, so it is a grade A series whose result wants a 12-round confirmation before it is used to
switch a key on by default. Per key: no significant gain from either key alone at this resolution.

**Why the numbers moved** (from the counters of the tiny proof game, section 5 above, and the code; no counters or
profile for H551, see section 6) `[I]`: of the 12,743 reach calls of the tiny game, sim moves made 52 %, harass 25 %,
explorer 13 %, reinforcement 10 %, sim support under 1 %; `AiReachNoIndex` saves at every one of them a `lookup` fill
(an allocation) and a `stable_sort` of the reachable plots, while `AiMixedFlood` acts only at the two tactical sites
(35 % of the calls) and saves only call overhead per neighbour (`udValid`, `LinkChild`, `NodeAddedToPath`) and the
neighbour visits of nodes at the turn limit, on top of a stock path that already has P5's validity and cost memos and
the open-list heap. That matches the order of the measured effects: g7 about -16 ms a turn, g8 within +/-15 ms of zero
(its upper bound, 18 ms, is the most it can save here). Both together, -30 ms, is more than the two alone (-19 ms);
the 11 ms gap is inside either arm's interval, and no mechanism makes the keys interact beyond the two tactical sites
taking both shortcuts, so it is read as noise, not synergy. Against the 43 % of a huge late turn that 0911's profile
puts in the path finder (turn-time-now.md), these five sites are a small part: about 1 % of a turn.

## 6. Not verified

- (Closed 2026-12-16 10:22 EST: the keys reach the DLL and act, and the game is identical with them on; section 5.
  Replaced: "no run has yet shown the shortcuts acting".) The D24 on `33a9c338` ran the same environment through
  run_d10 (which hands its environment to the server), so it ran with the shortcuts acting `[I]`; its counters were
  lost to `TerminateProcess` (section 4).
- (Closed 2026-12-16 20:42 EST, ticket 5656: the gain is measured, section 5.1. Replaced: "The gain is not measured
  (grade A ... held unstarted until the grant lapsed); rerun: `oldpc_go.sh` ... then `analyze_5636.sh`".) The command
  as run: `bash server/evidence/5636/oldpc_go.sh <grant id> "<name>" 55 -- --save H551-T200.Civ5Save --runs 6`, then
  `bash server/evidence/5636/analyze_5636.sh <job id> off` (it writes into `server/evidence/5636/oldpc-<last 4>` and
  fetches into `C:/c5-64bit-work/5636/`; 5656 moved both to its own folders). Both scripts submit as `impl-5636`
  (fixed in the script).
- Both keys together gain -0.95 % (section 5.1), under the 1 % line where PERFORMANCE.md asks for 12 runs per arm on a
  logged-on testbed: a 12-round series (`--runs 12 --arms off,on`; about 68 s a run on oldpc, so about 30 min for the two arms `off`
  and `on`, about 55 min for all four)
  confirms it before a default-on decision. Neither key alone is shown to gain anything.
- No counters and no profile of the H551 turns: the explanation in section 5.1 rests on the tiny game's call mix and the
  code `[I]`. A counters run of H551 201-220 with the counters build (`91f0cb25c`, DLL `d56f4b97`) would give the calls
  per turn per site and so the time saved per call; a sampled profile (perf/sampler) of `off` and `on` would show the
  cost that moved (`ReachablePlots::createIndex` and the step finder's `CreateChildren`).
