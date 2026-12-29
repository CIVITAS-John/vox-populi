# Epic 5628 C1: the executor, the key accessor, the define rows and the identity harness (ticket 5632)

Written 2026-12-16 by impl-5632 (account A, workstation). Decision D420 (the owner, 2026-12-15): port the third-party
"VP64 Multithreaded AI" build change by change, each behind its own key, off by default. The inventory is
[multithreaded-ai-port.md](multithreaded-ai-port.md) (5629); this file covers its row G1 and the parts every other
child uses. Confidence: `[C]` read in the code or the build's source, `[L]` run here, `[I]` inferred.

## 0. In brief

- **Fork branch `mt-ai-c1`** (VoxPopuliTeam/VP64) from the x64 0.1b9d pin `cd49e5a20`: one commit, author
  OberjarlMagnus (the build's author; the GitHub noreply form of that handle, as 5636 used), committer the project's
  handle identity, `Co-Authored-By` the model. Files: `CvGameCoreDLL_Expansion2/VP64MtAi.h` (the marker),
  `VP64MtAi.inl` (included at the end of `CvGame.cpp`), and three `#if defined(VP64_MT_AI_C1)` blocks in `CvGame.cpp`
  (the include, the stop at the start of `CvGame::uninit`, the `.inl`), each followed by its `#line`
  (`perf/evidence/0562/5320/linecheck55.py --define VP64_MT_AI_C1` OK) `[C]`.
- **Nothing calls the executor yet.** With the define on and every key on, the game must be the pin's; the D24 runs
  of section 5 check that, with lanes 1, 8 and 16.
- **The define rows of every child** are in `tools/x64-dll/build.py` `MARKER_DEFINES` (section 3); no other child edits
  that file (MC #44622).
- **No gain of its own.** C1 is infrastructure: a gain is measured by each threaded child (C2, C3, C4, C6, and C7a's
  sight pass). What C1 costs is shown here: nothing while no item calls it (section 6).

## 1. What was taken from the build, and what changed

From `LabCpu.h`, `LabCpu.inl` and the stop in `CvGame::uninit` of the source zip (gameplay revision 676ffbfeb) `[C]`:

| Part | The build | VP64 (`VP64MtAi.h/.inl`) |
|---|---|---|
| Fork-join batch | `LabCpu::Run`: a Windows thread pool (`CreateThreadpool`, at most 15 helpers), one shared job cursor, the caller is lane 0, each job writes its own slot, joined before return | the same; `Run(kind, turn, player, jobs, ctx, fn, lanes, report)` keeps the build's signature so a child adapts its calls by the namespace only. One lane runs every job on the calling thread without the pool |
| Owner batch | `RunWithOwner` (`enum class OwnerResult`) | the same; a plain enum `OWNER_UNAVAILABLE / OWNER_FAILED / OWNER_COMPLETE` |
| Background batch | `Begin` / `Join` on an `AsyncTicket`, at most one, owned by the thread that began it | the same |
| Lanes | `LabCpu::Threads()`: `VP64_MT_THREADS`, else `VP64_LAB_LANES` (default **16**), **8** when invalid | `Lanes()`: `VP64_AI_WORKER_THREADS` (later `[Performance] AiWorkerThreads`), **0 or unset = off**, 1-16 lanes, invalid = off |
| Item switches | `VP64PlayerOption(fallback, ENVKEY)` in the PCH, compiled default **on** for nearly every item | `KeyOn(item)`: one table of every item's key (section 2), unset = off; read once per process |
| Guard | each item checks single player, game-core thread, lock, `MOD_CORE_DEBUGGING` on its own | `Guard()` = not `isGameMultiPlayer()` (network, hot seat, PBEM), `CvGame::IsGameCoreUpdate()`, `MOD_CORE_DEBUGGING` off (5636's guard); `ItemOn(item)` = key on, `Lanes() > 0` for a threaded item, `Guard()` |
| Stop | `CvGame::uninit`: `if (!LabCpu::Stop() \|\| !ArmyPathBatch::Release()) std::abort();` | `VP64MtAi::Stop()` at the start of `CvGame::uninit`; never aborts (section 1.1). `ArmyPathBatch::Release` is C6's |
| Active ticket destroyed | `~AsyncTicket` aborted on a foreign thread or without the dispatch gate | drains in every case (waiting for callbacks is safe from any thread) |
| Traces | `VP64_MT_TRACE`, `VP64_MT_OVERLAP_TRACE` CSV files, overlap tick counters, PGO capture hooks (`VP64_LAB_CAPTURE_PGO`, `TrainingIdle`) | none; `VP64_MT_AI_DIR` = a folder gets one counters line per stop (test only) |

Not taken with G1 (they belong to the items that use them) `[C]`: `LabFirst.h` (the danger first-reach cache, G12,
C7a; its window notes sit in `CvGame::update`, `CvGame::Read`, `CvMap::Read`, `CvDllGame`), `LabRankGuard.h` (settle,
G14, C7b), the trace headers `LabRequirementTrace.h`, `LabRankTrace.h`, `LabPassiveFrame.h`, `LabDiplomaticTrace.h`,
`LabSightTrace.h`, `LabThreatGroup.h` (their per-update `Frame` objects in `CvGame::update` belong to G15, G14, G16,
G13, G18, G11). The build's `CvGameCoreDLLPCH.h` reader `VP64PlayerOption` and `CvDllGame.cpp`'s PGO capture are not
taken (D255 keys; our own PGO, D184).

### 1.1 The clean stop

The build's stop failed (and aborted the process) when its dispatch gate was held by someone else, which in its
design means `Stop` ran inside a job or beside another thread's batch. VP64's `Stop()`:

1. Inside a job of the executor (any lane, the caller's lane 0 included; a thread-local counter): the gate belongs to
   the batch that runs this job and that batch's inputs are alive, so waiting would never end. The stop is refused,
   counted (`stops_refused`), and the executor is **shut** for the rest of the process: every later `Run`, `Begin` and
   `RunWithOwner` returns false (counted as `refused`) and the callers keep their stock path. The game goes on.
2. Elsewhere: it waits for the gate (held only for the length of one batch call), cancels and drains an active
   background batch (callbacks that have not started are dropped; running ones finish), closes the ticket, closes
   the thread pool, and returns true. The next batch opens a new pool (a new game after `uninit`).

Nothing is done at DLL unload itself: thread-pool calls under the loader lock can deadlock, and after `uninit` no
callback can be running (every batch is joined inside its own call), so an idle pool left at process end is harmless
`[I]`. Host test case 14 runs (1) and case 10 runs (2) with a live background batch `[L]` (section 4).

## 2. The keys

**Current state (ticket 5645, 2026-12-23)** `[C]`, read in the source of pin 197833007 and on main; the input of ticket 6043
(the plan for the next DLL batch). Five keys exist in `[Performance]`, ids 70-74, all 0. **Every other key comes with the change
that pins its code**: a row in `options/src/vp64_options.cpp` and one in `kKeys` of `server/src/srv_dll_keys.cpp`. The
accessor in the DLL stays as it is (it reads its environment variables); the server sets them before it loads the DLL (the MC,
#57518). Replaced: "5645 changes only the two readers to read `VP64Options.ini` first". A variable already set (a test's) wins,
as for `VPSHELL_MAX_FPS`, `VPSHELL_MODEL_CAPTURE_STAGING` and `VPPROXY_LEADER_SCENES`, so no harness is overridden by an ini.

| Item | Key | Variable | Where the code is | In which pin | Gain and condition |
|---|---|---|---|---|---|
| G22 (5640, 5758) | **SaveWriteBlocks** (id 70) | VP64_SAVE_WRITE_BLOCKS | DLL `VP64MtAiC8.*` | 197833007 | whole save -5 %, headless huge T350; turns no shorter |
| R1 (5641, 5765) | **BackgroundAutosave** (71) | VP64_BACKGROUND_AUTOSAVE | proxy, main | needs none | with R3: 0.26 s an autosave, Large T200 |
| R3 (5641) | **AutosaveBufferReuse** (72) | VP64_AUTOSAVE_BUFFER_REUSE | server, main | needs none | only measured with R1 |
| R5 (5642, 5793) | **EndTurnQuickTick** (73) | VP64_END_TURN_QUICK_TICK | proxy, main | needs none | 0.14 to 0.17 s after End Turn, windowed |
| R8 (5643) | **BakeFreshFirst** (74) | C5_RENDER_BAKE_FRESH_FIRST | server, main | needs none | last land tile 9.5 s sooner after a load |
| G1 (5632, 5844) | later: AiWorkerThreads (0 off, 1-16) | VP64_AI_WORKER_THREADS | 5879's layer; key-off form A2 (5892) `6be5d2a97a`, bundle in the state backup | none | the lanes of G2, G4, G9 |
| G2 (5633) | later: AiParallelTrade | VP64_AI_PARALLEL_TRADE | the same layer | none | AI turn -1.71 %, 4 lanes, headless; with G4 -2.75 to -3.06 % |
| G4 (5634) | later: AiParallelDistance | VP64_AI_PARALLEL_DISTANCE | the same layer | none | -1.00 %, 8 lanes, headless |
| G9 (5637) | later: AiParallelArmyPaths | VP64_AI_PARALLEL_ARMY_PATHS | fork branch `mt-ai-c6` | none | about 2 to 3 %, disturbed series, not grade A |
| G7, G8 (5636) | later: AiReachNoIndex, AiMixedFlood | VP64_AI_REACH_NO_INDEX, VP64_AI_MIXED_FLOOD | fork branch `mt-ai-c5` | none | both -0.95 %; neither alone shown |
| G13-G17, G20 (5639) | later: AiDiploShortcuts, AiSettleShortcut, AiBuildingShortcuts, AiReligionPassiveSkip, AiMissionShortlist, AiDirectConnections | VP64_AI_ and the name | fork branch `mt-ai-c7b` `46d23c009` | none | all six -5.06 %, headless; G20 -2.39 %, G15 -1.55 % |
| G21 (5642, 5650) | later: TacticalYieldZero | VP64_TACTICAL_YIELD_ZERO | fork branch `mt-ai-c10` | none | -1.06 % headless; none shown windowed |
| G11, G12, G18 (5638) | none unless taken up again | VP64_AI_THREAT_ROSTERS, _DANGER_FIRST_REACH, _SIGHT_FAST_PASS | branch `mt-ai-c7a` | none | open; kept out of batch 3 |
| G3 (5633) | none: no gain shown | VP64_AI_TRADE_BOUNDS | left out of 5879's layer | none | -0.16 % (not significant) |
| G5 (5634) | none: a name in the table below, does nothing | VP64_AI_PARALLEL_GEOMETRY | - | none | - |
| G6 (5635) | none: replaced by the plain fix 5835 | VP64_AI_PARALLEL_TACTICAL_TARGETS | - | none | - |
| G10 (5635) | none: dropped | VP64_AI_PARALLEL_ZONES | - | none | 0.03 % |
| P2, P1 (5644) | none: P2 is an own fix of the installer, off; P1 not ported (5415) | - | - | - | - |

### 2.1 The accessor's table (2026-12-16)

One table in `VP64MtAi.inl`; every item reads its key through `VP64MtAi::KeyOn(ITEM_...)`. Each
key is an environment variable, read once per process: on for `1` or `on` (any case), off when unset or anything
else.

| Key | Environment variable | Child | Row | On the executor |
|---|---|---|---|---|
| AiWorkerThreads (0 = off, 1-16) | VP64_AI_WORKER_THREADS | C1 5632 | G1 | the lane count; 0 turns every threaded item off |
| AiParallelTrade | VP64_AI_PARALLEL_TRADE | C2 5633 | G2 | yes |
| AiTradeBounds | VP64_AI_TRADE_BOUNDS | C2 5633 | G3 | no |
| AiParallelDistance | VP64_AI_PARALLEL_DISTANCE | C3 5634 | G4 | yes |
| AiParallelGeometry | VP64_AI_PARALLEL_GEOMETRY | C3 5634 | G5 | yes |
| AiParallelTacticalTargets | VP64_AI_PARALLEL_TACTICAL_TARGETS | C4 5635 | G6 | yes |
| AiParallelZones | VP64_AI_PARALLEL_ZONES | C4 5635 | G10 | yes |
| AiReachNoIndex | VP64_AI_REACH_NO_INDEX | C5 5636 | G7 | no |
| AiMixedFlood | VP64_AI_MIXED_FLOOD | C5 5636 | G8 | no |
| AiParallelArmyPaths | VP64_AI_PARALLEL_ARMY_PATHS | C6 5637 | G9 | yes |
| AiThreatRosters | VP64_AI_THREAT_ROSTERS | C7a 5638 | G11 | no |
| AiDangerFirstReach | VP64_AI_DANGER_FIRST_REACH | C7a 5638 | G12 | no |
| AiSightFastPass | VP64_AI_SIGHT_FAST_PASS | C7a 5638 | G18 | **yes**: the build's `LabSightPass.h` runs its border batch through `LabCpu::Run` `[C]`, so C7a needs C1 for this item (5629's section 7 lists C7a without a dependency) |
| AiDiploShortcuts | VP64_AI_DIPLO_SHORTCUTS | C7b 5639 | G13 | no |
| AiSettleShortcut | VP64_AI_SETTLE_SHORTCUT | C7b 5639 | G14 | no |
| AiBuildingShortcuts | VP64_AI_BUILDING_SHORTCUTS | C7b 5639 | G15 | no |
| AiReligionPassiveSkip | VP64_AI_RELIGION_PASSIVE_SKIP | C7b 5639 | G16 | no |
| AiMissionShortlist | VP64_AI_MISSION_SHORTLIST | C7b 5639 | G17 | no |
| AiDirectConnections | VP64_AI_DIRECT_CONNECTIONS | C7b 5639 | G20 | no |
| SaveWriteBlocks | VP64_SAVE_WRITE_BLOCKS | C8 5640 | G22 | no |
| TacticalYieldZero | VP64_TACTICAL_YIELD_ZERO | C10 5642 | G21 (DLL part) | no |

Keys of items outside the DLL (not in this table; the current ones are in section 2): `BackgroundAutosave` (R1) and
`AutosaveBufferReuse` (R3) of C9 5641 (server and proxy), `EndTurnQuickTick` (R5) of C10 5642 (proxy),
`[Renderer] BakeFreshFirst` (R8) of C11 5643, `DeferHiddenTechPanel` (P1) of C12 5644 (Lua).

5636 (C5) reads its two keys through its own `VP64MtAiC5.h` with the same variable names, because it was written
before this accessor existed (fork branch `mt-ai-c5`). Once both branches are in one tree, its `KeyOn` can call
`VP64MtAi::KeyOn(ITEM_REACH_NO_INDEX / ITEM_MIXED_FLOOD)`; until then both read the same variables, so behaviour is
the same. Every later child calls `VP64MtAi::ItemOn` and includes `VP64MtAi.h` inside its own define.

## 3. The define rows (`tools/x64-dll/build.py`)

`MARKER_DEFINES` gets one row per child with DLL code, after the open list's row: a source whose
`CvGameCoreDLL_Expansion2` holds the marker header gets the define (`VP64_MARKER_DEFINES=0` still turns all off).

| Marker header | Define | Child |
|---|---|---|
| VP64MtAi.h | VP64_MT_AI_C1 | 5632 C1 |
| VP64MtAiC2.h | VP64_MT_AI_C2 | 5633 C2 |
| VP64MtAiC3.h | VP64_MT_AI_C3 | 5634 C3 |
| VP64MtAiC4.h | VP64_MT_AI_C4 | 5635 C4 |
| VP64MtAiC5.h | VP64_MT_AI_C5 | 5636 C5 (its own names, kept) |
| VP64MtAiC6.h | VP64_MT_AI_C6 | 5637 C6 |
| VP64MtAiC7a.h | VP64_MT_AI_C7A | 5638 C7a |
| VP64MtAiC7b.h | VP64_MT_AI_C7B | 5639 C7b |
| VP64MtAiC8.h | VP64_MT_AI_C8 | 5640 C8 |
| VP64MtAiC10.h | VP64_MT_AI_C10 | 5642 C10 (G21's DLL part) |

C9, C11 and C12 have no DLL code and no row. A threaded child's branch is cut from `mt-ai-c1`, so its tree carries
both markers and gets both defines (C1 first). Test: `tools/x64-dll/tests/test_marker_defines.py`
(`test_the_multithreaded_ai_children_of_5628`, 19 tests pass, 2026-12-16 `[L]`). The pins' compile lines are
unchanged (no pin has a 5628 marker).

## 4. The executor's host test

`server/evidence/5632/test/run_executor_test.py --src <tree> [--asan]` (no DLL build, no game; light): clang-cl x64
(the DLL's toolchain, `/W3 /WX /O2`) runs `executor_test.exe` with `VP64_AI_WORKER_THREADS` = 1, 8, 16, unset, 0, 17
and `abc`; MSVC ASan x64 at 1 and 16. Cases: the keys (2 on, a non-switch value off, out-of-range lanes off, every key
name distinct); a batch of 1000 jobs equal to the serial values; fewer jobs than lanes; a throwing job (batch false,
no abort); a run inside a job refused; bad arguments; a background batch beside a foreground one (helpers split,
one background batch at most, `RunWithOwner` refused meanwhile); the owner callback; a ticket destroyed without
`Join` (drained); `Stop` with a live background batch; `Stop` then a new pool; the counters file; `Stop` from inside a
job (refused, executor shut, no abort). PASS when every run passes, every lane count prints the same checksum, and the
`--expect-fail` run fails exactly once.

Result 2026-12-16 02:4x EST, workstation (busy: other agents' builds), fork `mt-ai-c1` dea0fcb57: **PASS 13/13**,
checksum `286ec6f227e97ca5` at every lane count, ASan clean `[L]`. Log: `server/evidence/5632/exectest.log`.
Cost of one batch of 64 small jobs (2000 batches, median / p90, busy workstation, grade C): 1 lane 3 / 3 us, 8 lanes
15 / 19 us, 16 lanes 16 / 19 us (clang-cl `/O2`); under ASan 8 / 19 us and 33 / 45 us. So a threaded item gains only
where a batch's work is well above about 15-20 us; the children's own profiles must show it.

**Since 2026-12-19 (5844)** the batch no longer waits for helpers that have not started; until then a batch on a busy PC could
wait 1 to 3 ms for a helper with nothing to do. The change and its host test (`run_wait_test.py`, beside this one):
[mt-ai-executor-wait.md](mt-ai-executor-wait.md).

## 5. D24 identity: the harness, and C1's own runs

The harness (`server/evidence/5632/`), for every child:

- `mtai_id.py inputs --json server/evidence/<t>/inputs-id.json --x64-dll <DLL> [--keys-on K,K | --arm NAME=K=V,...]`
  writes the inputs (server.exe ee255619 and the x64 libraries of 0986's pin bin, the DLL under test, the x86 twin of
  the pin = i0-0.1b9d-pins 9c47a68cc release `115de941`, VP 5.5.1's databases and game folder of 5381's item (t), the
  huge reference save) with their SHA-256. Default arms `l1`, `l8`, `l16`: the keys on and
  `VP64_AI_WORKER_THREADS` = 1, 8, 16. Commit the JSON (the job runs HEAD).
- `mtai_id.py submit --json ... --host laptop --grant <MC-B's entry> --name ... --expect-min ...` submits
  `tjob_mtai_id.py`: per arm, run_d10 tiny + standard `--jobs 1` of the DLL against the x86 twin, in an environment
  that holds only that arm's keys and `VP64_MT_AI_DIR` = `OUT/counters/<arm>` (the executor's counters line shows the
  keys and lanes the DLL read). An arm that passes is identical to key off, because the x86 twin runs the pin's code
  (the form 5636 and the speed packages used). Pass: every arm's run_d10 exit 0, report pass, parts 1-3 of both games.
  `OUT/judge.txt` ends with `tjob_mtai_id: PASS`.
- On the laptop (standing rule #44638: headless, no game EXE, no Steam, `--jobs 1`, MC-B's per-job grant). **Trap
  (2026-12-16 06:22, job 20261216-061858-71b6 `[L]`): run_d10's launch gate refused every arm on the laptop, free
  commit 6.1 GB below its 8 GB floor; a no-game memprobe (20261216-062404-cd9d) showed 5.99 GB free of an 18.26 GB
  commit limit with only 4.99 GB of process private bytes (explorer, steamwebhelper, svchost, MsMpEng, copilotapp,
  dwm, steam): the rest is the laptop's own baseline. So the laptop cannot run a D24 now; never override the gate.**
  The workstation form: `bash server/evidence/5632/d24ws_mtai.sh <inputs json> <new work dir> <who> <ticket>
  [--arms a,b] [--dry-run]` (the same inputs JSON; one SLOT START/END around all arms; 5636's `d24_5636.sh` form).

C1's own runs: see section 7 (results). Reports: `server/evidence/5632/d24ws/` (report-<arm>.txt, counters-<arm>.txt, hashes.txt).

## 6. Measurement

C1 adds no code to any turn path: the only new call in the game is the stop at the start of `CvGame::uninit` (once
per game end; it reads the keys for its counters line), and no stock function is shortcut, so there is no skipped
side effect to name `[C]`. A turn-time series of C1 alone would compare two identical turn paths, so none was run on
oldpc; the gain and the executor's join cost are measured per threaded child against its own key off
(multithreaded-ai-port.md section 8), with the fork-join overhead of section 4 as the floor to beat.

## 7. Results

| Check | Build | Result | When |
|---|---|---|---|
| `#line` numbers (linecheck55 `--define VP64_MT_AI_C1` against cd49e5a20) | fork dea0fcb57 | OK (3 blocks) `[C]` | 2026-12-16 02:4x |
| Executor host test (section 4) | fork dea0fcb57 | PASS 13/13 `[L]` | 2026-12-16 02:4x |
| `test_marker_defines.py` | task-5632 | 19 passed `[L]` | 2026-12-16 02:5x |
| x64 fast (`build_5632.sh fast`, GAP #44691) | fork dea0fcb57 | exit 0 in 85 s, 0 errors, 0 unresolved, narrowing 0 new; DLL `7de46d00` (13,950,976 B); marker defines end with `VP64_MT_AI_C1` `[L]` | 2026-12-16 02:51-02:53 |
| fork_identity + privacy (`privacy_5632.sh`) | fork dea0fcb57 | clean; pushed to VoxPopuliTeam/VP64 `mt-ai-c1` | 2026-12-16 02:5x |
| x64 release-pgo (`build_5632.sh rel`, SLOT #44974/#44977) | fork dea0fcb57 | exit 0 in 303 s (link 249 s), 0 errors, 0 unresolved, narrowing 0 new; profile vp64-cd49e5a20 (175a9855), 26 of 30175 functions unmatched (current); DLL `a782d064` (17,243,136 B) `[L]` | 2026-12-16 10:50-10:55 |
| D24 on the laptop (`inputs-id-c1.json`, fast DLL `7de46d00`, job 20261216-061858-71b6) | | NOT RUN: refused by run_d10's 8 GB commit gate (laptop 6.0 GB free, its baseline; section 5 trap) `[L]` | 2026-12-16 06:22 |
| **D24 l1 / l8 / l16 on the workstation** (`d24ws_mtai.sh`, `inputs-id-c1-rel.json`, release-pgo `a782d064` vs x86 twin `115de941`, every item key on, `VP64_AI_WORKER_THREADS` 1 / 8 / 16; SLOT #44978) | fork dea0fcb57 | **PASS, PASS, PASS**: tiny and standard parts 1-3 (writer, behaviour, cross-load) pass in every arm; 1051 / 983 / 1012 s; no `refused` line. Counters: 24 server processes per arm, 96 stop lines, each `stop lanes <1/8/16> keys <all 20 items>` with `batches 0 pools 0 stops_refused 0 shut 0` (the DLL read every key and the lane count; `CvGame::uninit` runs 4 times per server process) `[L]` | 2026-12-16 10:56-11:46 |

## 8. For the children

- Include `VP64MtAi.h` inside your own define; gate with `VP64MtAi::ItemOn(VP64MtAi::ITEM_...)`; a threaded item
  passes `VP64MtAi::Lanes()` as the requested lanes (or `ForegroundLanes(Lanes())`) and keeps its stock path when a
  call returns false.
- The build's `LabCpu::X(...)` calls map one to one onto `VP64MtAi::X(...)`; `OwnerResult::Complete` is
  `OWNER_COMPLETE`; `LabCpu::Threads()` is `Lanes()` (0 = off, never 16 by default).
- C6 adds `ArmyPathBatch::Release()` (or its own) to the stop block in `CvGame::uninit` inside `VP64_MT_AI_C6`, without
  an abort.
- Run `mtai_id.py` with your keys (`--keys-on`); for a single-threaded child one arm is enough.
