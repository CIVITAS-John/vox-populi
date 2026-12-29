# Multithreaded AI port, child C10: the zero-sleep tactical yield (G21) and the quick tick after End Turn (R5) (ticket 5642)

Epic 5628 (D420), child C10, rows G21 and R5 of [multithreaded-ai-port.md](multithreaded-ai-port.md) section 4.
Written 2026-12-16 from 05:3x EST by impl-5642 (account A, workstation). Confidence: `[C]` read in the source (the pin's
files, this repository, the build's source copy in `C:/c5-64bit-work/5629/src/`, read only, nothing of it run), `[L]`
run, `[I]` inferred.

## 0. In brief

- **G21, `[Performance] TacticalYieldZero`** (DLL, fork branch **`mt-ai-c10`** of VoxPopuliTeam/VP64 from the x64
  0.1b9d pin **`cd49e5a20`**, one commit **`deacd7617`**, author OberjarlMagnus, committer the fork handle): where the
  tactical simulation lets the game core lock go every 500 positions, it sleeps 0 ms instead of 1 ms. Define
  `VP64_MT_AI_C10` (no marker row in `tools/x64-dll/build.py` yet: ticket 5632 adds every 5628 child's row; builds pass
  `CL=-DVP64_MT_AI_C10`). Key read once per process from `VP64_TACTICAL_YIELD_ZERO` (`1` or `on`; the name C1's
  `VP64MtAi.h` lists) until its key comes with ticket 6043 (ticket 5645, 2026-12-23: the code is not in the pin). The define-off text equals the pin line for line
  (`linecheck55.py --base cd49e5a20 --define VP64_MT_AI_C10`: OK, 6 blocks, 2026-12-16 `[C]`).
- **R5, `[Performance] EndTurnQuickTick`** (proposed name; proxy, this repository, branch `task-5642`): D165 option 3's
  replacement of the frame's `getSecsPerTurn` also answers the option's tick for up to 350 ms after the DLL's
  `sendTurnComplete` returns, while the AI-turn byte and the hold are 0. Key read once per proxy load from
  `VP64_END_TURN_QUICK_TICK` (`1`/`on` = on, `measure` = timed but never answered, else off); without the variable the option `[Performance] EndTurnQuickTick` decides (id 73, off, live; ticket 5645, 2026-12-23).
- **Neither item can change a game result** `[C]`: G21 changes only the time between a lock release and its re-take; R5
  changes only when the EXE's frame asks for the next `Update`, never what an `Update` does. Both keep multiplayer
  stock.
- **Risk found, G21 in the product (windowed)** `[C, I]`: in `--remote` mode another server thread does wait for this
  lock (the EXE's main thread takes it through the lock-want words, `srv_remote_objects.cpp` `LockSync`). With
  `Sleep(0)` the waiter is woken but the tactical thread usually takes the critical section back before it runs
  (Windows critical sections are not fair), so the hand-over the stock 1 ms exists for mostly fails: UI calls wait
  until the search ends. (2026-12-18: not seen on the huge save, 5.2.3.) Headless (no waiter) it
  is a pure saving: the tactical `Sleep(1)` was 1.2-1.4 % of headless turn wall time
  ([speedup-p3-tactical.md](speedup-p3-tactical.md) 7.8, `NtDelayExecution` -1.23 % G, -1.40 % L) `[L, earlier]`.
- **Measured, G21 headless (ticket 5650, oldpc, grade A, 12 rounds)** `[L]`: H551 turns 201-220, AI logging off,
  DLL `c27ae9bb`: off 3.151, on 3.117 s/turn, **-1.06 % (95 % CI -1.43 .. -0.69 %)**, games identical; 5,184 hand-overs
  per arm, about 1.5 ms saved each (section 5.1). Both keys stay off by default.
- **Measured, windowed (ticket 5664, oldpc, 2026-12-18, grade B, huge save turns 350-354)** `[L]`: **R5 takes 0.16 s off the wait after End
  Turn** (1.52 to 1.36 s, 99 % -0.20 .. -0.12): worth its key, not a default before a grade A run and a look at the units. **G21: no harm
  to the EXE's lock waits, no gain in turn time: no default.** Half of that 1.5 s wait is the post-turn autosave, 0.79 s (5.2.3).
- **Measured again, R5 x background autosave (ticket 5793, oldpc, 2026-12-19, grade A, 6 jobs, 24 launches, same save)** `[L]`: R5 takes **0.17 s** off the wait with the
  background save (1.19 to 1.02 s, 99 % -0.181 .. -0.155) and **0.14 s** with the stock save (1.47 to 1.33 s, 99 % -0.223 .. -0.054); same game in 60 of 60 pairs of saves, the units' moves equal. **Worth its key with the 350 ms window (`on`);
  the window until the AI turn (`until`) gains nothing more. No default without the owner's OK** (5.3.15).
- **Finding, R5 in the author's build** `[C]`: its generator edit inserts the turn-start cancel for
  `ICvUserInterface1::PublishActivePlayerTurnStart()`, but our model (and theirs: the generator is 0.1b8h2's) names that
  method `CvDLLInterfaceIFaceBase::PublishActivePlayerTurnStart()`, so that cancel was never generated; their check
  passed on `GameplayActivePlayerChanged` alone. Our port uses hand-written `EngHook_` functions for all four calls.
  *Corrected 2026-12-18 (5793):* our fourth one never ran either: it hooked the method of `CvDLLInterfaceIFaceBase`, and the DLL calls the
  one of `ICvUserInterface2` (5.3.8). Repaired the same night, with a test that makes the DLL's call (5.3.9).

## 1. Origin and credit

Adapted from OberjarlMagnus's "VP64 Multithreaded AI" v0.1.0-beta (source zip SHA-256 in
[multithreaded-ai-port.md](multithreaded-ai-port.md) section 1): G21 from `gameplay/.../midnight_tactical_yield.inl` and
its two calls in `CvTacticalAI.cpp`; R5 from `runtime/64bit/proxy/src/proxy_pacing.cpp` (`BetaEndConfig`,
`BetaEndCadence`, `BetaEndSend/Return/Cancel` and the site change) and `proxy/gen/gen_runtime.py` (the marks around
`sendTurnComplete` and the cancels). The fork commit names the author as git author (the address is GitHub's no-reply
form for that handle) and states the adaptation; `VP64MtAiC10.h` names the origin. The repository commit of R5 and
`proxy_pacing.h` name the origin; the code there was rewritten (hooks instead of the generator edit, the measure mode,
the multiplayer read, the counters), so the commit is our own with the origin stated.

Not taken: G21's receipt file (`steam-handoff.log` written into the working folder on every windowed start) and its
headless timing trace (`VP64_H2_TACTICAL_YIELD` measure/use with a CSV); the build's server switch that set the
environment variable only in windowed runs (`srv_main.cpp`, `SteamFastTacticalHandoff`; our key works on both hosts,
see 2.3). R5's queue-budget split and drain trace in the same `proxy_pacing.cpp` diff (`BetaQueueBudget`,
`BetaDrainTrace`) belong to other rows, not C10.

## 2. G21, TacticalYieldZero

### 2.1 Stock `[C]`

`TacticalAIHelpers::FindBestUnitAssignments` (pin `CvTacticalAI.cpp` 13228) and `TacticalAIHelpers::AddSupportMoves`
(13850) count the positions they examine; each time the count passes a multiple of 500 and the thread holds the game
core lock (`gDLL->HasGameCoreLock()`), they run `VP64Trade::LockYield()` (the trade package's note that the UI thread
may change state), `VP64P3Ta11::Reset()` when TA11 is compiled (it is not in shipped builds), then
`gDLL->ReleaseGameCoreLock(); Sleep(1); gDLL->GetGameCoreLock();` ("be a good citizen and let the UI run in between").
TA17 (`VP64_SPEED_P3_TA17`, skips the hand-over on the headless host) has **no row in `build.py`**: shipped and test
builds hand over on both hosts.

### 2.2 The change `[C]`

With the define, `VP64MtAiC10::YieldMs(site)` is called **before** the release (it reads the game) and returns 0 when
the key is on, `MOD_CORE_DEBUGGING` is off, `CvGame::IsGameCoreUpdate()` and `!GC.getGame().isGameMultiPlayer()`
(network, hot seat, PBEM); else 1. The sleep takes that value. The release, `LockYield`, TA11's reset and the re-take
are unchanged. Skipped stock side effects: none; `Sleep` has none in the game, and no counter, cache or random draw is
involved. `YieldMs` itself counts per site (two `long long` counters, tests only) and, with `VP64_MT_AI_C10_DIR` set,
rewrites `VP64MtAiC10-<pid>.txt` there at most once a second and at unload (the server ends with `TerminateProcess`, so
the unload write alone never runs there; 5636's lesson). `counters_5642.py` sums them.

### 2.3 Hosts `[C, I]`

- **Headless** (`server.exe` without `--remote`; D24, the turn-time series): `srv_ifaces.cpp` `GetGameCoreLock` is a
  plain critical section and no other thread wants it during the DLL's turn, so `Sleep(0)` returns at once: the whole
  1 ms (or more at a coarse timer) per hand-over is saved. The author's switch was off headless; ours is not, so the
  headless series can measure it.
- **Windowed** (`--remote`): the EXE's main thread takes the lock through the proxy's lock-want words, served by a
  server channel thread with `EnterCriticalSection(&s_csCore)` (`srv_remote_objects.cpp` `LockSync`). After the DLL's
  `LeaveCriticalSection` that waiter is woken, but `Sleep(0)` gives the processor only to a ready thread on the same
  processor, and the DLL thread's next `EnterCriticalSection` usually wins the race against a waiter waking on another
  core `[I]`. The stock 1 ms is what lets the waiter in. So in the product the key trades UI responsiveness in long
  tactical searches for turn time. A better product form `[I]` (as `external-port-speedups-review.md` already
  proposed for TA17): hand over only when a waiter exists; the server knows (the lock-want words), the DLL does not.

## 3. R5, the quick tick after End Turn

### 3.1 Stock pacing `[C]`

D165 option 3 (`proxy_pacing.h`, [d165-pacing-fix-design.md](d165-pacing-fix-design.md) 3): the EXE's frame asks the
game core thread for the next `ICvGame1::Update` when its accumulated frame time passes `getSecsPerTurn()` (0.1 s).
With `[Performance] AiUpdateTickMs` = 0..100 (default 0) the proxy's replacement answers that tick at the frame's call
site, on the main thread, while the AI-turn byte is 1 and the hold 0; otherwise the EXE's 0.1. Option 3 stays out of
the human's turn because the human's units' mission timers count `Update`s (`CvUnitMission::CalculateMissionTimer`).
After End Turn the byte is still 0, so the `Update` that ends the human's turn and starts the AI players waits for the
0.1 s tick.

### 3.2 The change `[C]`

- Window: one 64-bit word, `(id << 32) | GetTickCount()` at `sendTurnComplete`'s return (low half 0 while the call
  runs), changed only by interlocked compare-exchange. `EndTurnSend` before the EXE's call opens it (none while one
  is open: counted as "a window already open"), `EndTurnReturn` stamps it, a failed crossing cancels it.
- At the frame's site on the main thread, after option 3's own rule: a stamped window younger than 350 ms answers the
  option's tick (mode on); older, it is counted ("frames after 350 ms") and the EXE's tick runs. The AI-turn byte
  leaving 0 ends the window and records its age (the hand-back latency: mean and max in the counters line); the hold
  ends it too.
- Cancels: `sendTurnUnready` (the human took the End Turn back), `PublishActivePlayerTurnStart` (never reached until the repair of 5.3.9),
  `GameplayActivePlayerChanged`, multiplayer, off, unload. All four engine calls are hand-written `EngHook_` functions
  in `proxy_pacing.cpp` that forward to the generated body (`EngFwd_`), found by `gen_runtime.py`'s `scan_hooks` (the
  proxy's hooked count goes from 97 to 101; no generator change).
- Off: key off; `host=headless` (no frame); `AiUpdateTickMs = -1` (option 3 off: nothing installed answers);
  multiplayer: after each outermost `Update` while the key is on, `ICvPreGame1::isNetworkMultiplayerGame() ||
  isHotSeatGame()` (a new DLL call of the proxy, `GlueMultiplayerInner`; an unanswered read counts as multiplayer).
  `tools/ifcat/static/patch_callers.py` (epic 5300's catalogue, outside this ticket) does not list that caller yet.
- Mode `measure`: windows open and are timed, nothing is answered: the stock hand-back latency for a comparison in one
  build.
- Log: one line at the first `Update` when the key is set, one when the multiplayer answer changes, the counters line
  every 60 s with option 3 active and at unload (`detach: end-turn quick tick counters: ...`).

### 3.3 What it can change `[I]`

Only when the frame requests `Update`s, in a window of at most 350 ms between the human's End Turn and the AI's start:
more `Update`s per second there. Game results do not depend on wall time between `Update`s (D24 runs show the DLL is
deterministic for a given call sequence); the human's units that still animate in that window move faster on screen
(the reason option 3 avoids the human's turn), for at most 350 ms. The gain is one EXE tick (about 0.1 s,
less the part already elapsed) per End Turn, plus any further `Update`s the turn change needs before the AI-turn byte
is 1 (measured 2026-12-18: 0.16 s of a wait of 1.52 s, 5.2.3).

## 4. Builds and tests

| What | Result |
|---|---|
| Offline pacing unit (`test_proxy_rt.py --only-offline pacing`, clang-cl -m32 and `--asan`), new case `TestEndTurn` on both EXE layouts | **756/756** `[L, 2026-12-16 05:4x]` |
| `gen_runtime.py` with the new hooks | hooked 101, the four `EngHook_`/`EngFwd_` pairs declared `[L]` |
| `linecheck55.py --base cd49e5a20 --define VP64_MT_AI_C10` | OK, 6 blocks `[L]` |
| x64 fast with `VP64_MT_AI_C10` (`fast_5642.sh on`, deacd7617) | rc 0 in 130 s, 0 errors, 0 unresolved, narrowing 0 new; DLL **8b417f08** `[L, 2026-12-16 05:56-05:59, GAP #44791]` |
| x86 proxy with R5 (`build_proxy.py --unlocked`, task-5642 81dcad3b9) | OK in 52 s; proxy **a5f0b80f**; purity test not run (`--unlocked` source) `[L, same GAP]` |
| x64 release-pgo with `VP64_MT_AI_C10` and the 0.1b9d profile 175a9855 (`lto_5642.sh`) | rc 0 in 413 s, 9 of 30175 functions unmatched (0.03 %), narrowing 0 new; DLL **c27ae9bb** `[L, 2026-12-16 11:48-11:55, LTO #44993]` |
| D24 tiny + standard, `VP64_TACTICAL_YIELD_ZERO=1`, c27ae9bb in 0986's pin bin (server ee255619) against the x86 twin 115de941 | **PASS** (parts 1-3 both games), 977 s; the counters: 7 server processes, key on in all, **3,853 hand-overs slept 0 ms** (FindBestUnitAssignments; AddSupportMoves 0), none slept 1 ms `[L, 2026-12-16 11:55-12:12, SLOT #44999; server/evidence/5642/d24-on/]` |

## 5. Measurements (PERFORMANCE.md)

### 5.1 G21 headless, grade A (ticket 5650, 2026-12-16 22:22-22:49 EST, oldpc) `[L]`

*(Replaced 2026-12-16 22:5x EST: "Not measured yet. ... oldpc's memprobe read 5.79 GB free commit, under the 6 GB floor
... the job is ready"; the floor stopped binding after oldpc's page file on F:, quiet-testbed.md 46.)*

5642's prepared job, copied as `server/evidence/5650/job5650.py` (only the ticket id, paths and submitter changed), run
once by impl-5650 under TB_GRANT 5650-O1 (MC-B #45290): job **`20261216-222027-796d`**, submitted 22:20:27 from
`task-5650` `1d62d96ae`. Before it: `netstat` on oldpc showed TCP 5900 LISTENING only (no viewer), memprobe
`20261216-221859-c469` free commit 24.26 GB, `tb.py status` empty, RTSS not running. **Builds**: one bin folder,
release-pgo DLL **`c27ae9bb`** (fork `mt-ai-c10` `deacd7617` with `VP64_MT_AI_C10`, 0.1b9d profile `175a9855`),
server.exe `ee255619`, VP 5.5.1 data. **Game**: save H551-T200 (`3229379c...`), timed turns 201-220 (to turn 221), AI
logging off, statistics logging on; per-turn AI time from the server's `turn-times.tsv`, boot and load excluded.
**Series**: arms `off` (`VP64_TACTICAL_YIELD_ZERO` unset) and `on` (`=1`), **12 rounds** (12 per arm because the
expected gain was about 1 %, PERFORMANCE.md section 4 for a logged-on testbed), order rotated per round, one process at a
time, 24 runs, 0 failed, 22:22:11-22:49:28; quiet job alone, foreign cores 0.106 (Defender's MsMpEng in 22 of 24 runs;
one run flagged by windowcheck, `off` round 10); oldpc i7-6700K, 4 cores / 8 threads, owner logged on (D74), free commit
24.25-24.31 GB through the series; machine CPU mean 16.6 % in both arms.

| arm | key | mean s/turn | sd | median | min - max | 95 % CI | change vs off (95 % CI) | significant |
| --- | --- | --- | --- | --- | --- | --- | --- | --- |
| off | unset | 3.151 | 0.016 | 3.148 | 3.129 - 3.177 | 3.140 - 3.161 | | |
| on | `VP64_TACTICAL_YIELD_ZERO=1` | 3.117 | 0.010 | 3.118 | 3.102 - 3.136 | 3.110 - 3.124 | **-1.06 % (-1.43 .. -0.69 %)**, -33 ms | **yes** (detectable ~0.49 %) |

With the flagged run left out: -0.99 % (CI -1.34 .. -0.63 %). **Games**: statscmp of round 1, off against on:
**IDENTICAL** (15 tables, 217,283 rows), as 2.2 predicts. **Counters** (`VP64_MT_AI_C10_DIR`, both arms): 12 files per
arm, **5,184 hand-overs per arm** (432 a run, 21.6 a timed turn), all at `FindBestUnitAssignments` (AddSupportMoves 0);
`off` slept 1 ms at every one, `on` 0 ms at every one; the equal counts agree with the identical games. Evidence:
`server/evidence/5650/oldpc-796d/` (analyze.txt, windowcheck-series.txt, series.json, judge.txt, machine.txt,
counters.txt, cmp-off-on, ledger run records).

**Grade**: A (12 interleaved runs per arm, quiet testbed, spread, load and free commit recorded). The gain is just over
the 1 % line, and at 12 runs per arm the interval excludes zero by a wide margin.

**Why the numbers moved** `[C for the path, I for the per-call cost]`: the only difference between the arms is the
argument of the `Sleep` between `ReleaseGameCoreLock` and `GetGameCoreLock` in `FindBestUnitAssignments` (2.1-2.2);
headless, no other thread wants the lock (2.3), so `Sleep(0)` returns at once while `Sleep(1)` waits for the next timer
tick. The saving per timed turn, 33.4 ms, over 21.6 hand-overs a turn is **about 1.5 ms per `Sleep(1)`**, the usual cost
of a 1 ms sleep at a 1 ms timer resolution (it sleeps to the next tick boundary and a little beyond) `[I]`. That is
also the size the earlier profile put on `NtDelayExecution` (1.2-1.4 % of a headless turn, speedup-p3-tactical.md 7.8).
No sampled profile was taken in this series (the counters already give the count of the one call that moved).

**Verdict (G21)**: a real headless gain of about 1 % with identical games. It stays a key, off by default: in the
product (windowed) the 1 ms is the hand-over that lets the EXE's main thread take the lock (2.3), and that is not
measured yet (5.2). A safer product form is still the one 2.3 names: hand over only when the lock-want word shows a
waiter `[I]`. Headless hosts (the turn-time series, D24) may use it freely.

### 5.2 The windowed part: plan (2026-12-16, impl-5650; 2026-12-17, ticket 5664); run 2026-12-18, results in 5.2.3 `[C, I]`

**Ticket 5664 (impl-5664, account B, 2026-12-17 20:00-20:26 EST): the job, the series, the build and the reading are
written and tested offline; nothing ran live (the desk's next GAP place for account B was about 17 h away, ETA
2026-12-18 ~13:50 by `desk_slots.py --eta` at 20:08).** What changed against impl-5650's plan below `[L]` unless marked:

- **No LTO place.** A kept release-pgo build_all of the pin now exists: `F:/c5-64bit-work/keep/pin-cd49e5a20-release-pgo`
  (`build_all.json`: config release-pgo, `src_commit` cd49e5a203c4..., rc 0; made 2026-12-17 07:30 by ticket 5686; its
  x64 DLL `3a027f87...`). The build is one light **GAP** (server and proxy only, `--deps` that copy). (Replaced: "No
  build_all folder at `cd49e5a20` is kept ... so the build is an LTO place".)
- **Source:** a `--shared` clone (no longer allowed since 2026-12-18) of the owner's fork clone at `C:/c5-64bit-work/5664/fork`, `mt-ai-c10` fetched from
  VP64, detached at **`deacd7617`** (= `cd49e5a20` + G21; the fork identity set, COMMON 33): `build_server.py --src
  <it> --unlocked --deps <copy of the keep folder>`. The pin's x64 DLL in the output's `bin/` is then replaced by 5642's
  G21 DLL **`c27ae9bb`** (kept beside it as `.pin`); the m set's purity is derived from `deacd7617` and `c27ae9bb`
  (`mset5522.sh`). Inputs step done 2026-12-17 20:16 EST in 12 s (clone, fetch, the 529 MB deps copy, the DLL, the
  installer `8d452f03...38fa` = released 0.1b9 for VP 5.5.1, the save copy `C5664-HUGE_0350` = `VP55-HUGE_0350-B`,
  `87fbdfec...`).
- **The job** (`server/evidence/5664/job5664.py`) is 5622's form of job5522 (install the released 0.1b9, lay the m set
  by hash, launch, in-game exit, collect, put back by hash, remove) with three arms that lay the **same m set** and differ
  only in the EXE's environment (the server gets it through the proxy's `MergeEnvBlock`): **a** (folder `rm`)
  `VP64_END_TURN_QUICK_TICK=measure`; **b** (`ro`) `=on`; **c** (`rg`) `measure` + `VP64_TACTICAL_YIELD_ZERO=1`. Every
  arm also sets `VP64_TURN_BUDGET=1` (ticket 4652's turn budget: `budget-proxy.tsv` gives the EXE's round trips per
  turn and class; class `lock` = `rt:LockSync` and the core-lock yields, so G21's lock waits can be read **per played
  turn**, not only over the launch as `vpproxy-calls.tsv` gives them) and `VP64_MT_AI_C10_DIR` (the DLL's G21 counters,
  copied into `out/<folder>/c10/`). The measurement replaces job5522's camera cycles: capture_job's set-up Lua (quick
  movement and combat on, autoplay off), 30 s settle, then 5 End Turns by `turns.end_turn` (it forces the end with
  `CONTROL_FORCEENDTURN`, which in the DLL calls `gDLL->sendTurnComplete()`, `CvGame.cpp` 3933-3960 at `1ce8dcba5`
  `[C]`, so R5's `sendTurnComplete` hook sees it as it sees the End Turn button) and `turns.wait_turn`, the wall times
  in `turns5664.json`, 15 s after each turn for the autosave. **A launch is void** (exit 9, series stops) unless its run
  folder shows the arm: vpproxy.log's R5 line with the arm's mode, the budget line, and G21 counters files with the key
  on in all (c) or none (a, b); no counters file at all = the environment did not reach the server.
- **Reading** (`an5664.py`): per launch the R5 counters line (the `detach:` one at the unload, else the last periodic
  one, marked), `rt:LockSync` out from `vpproxy-calls.tsv`, the played turns of `budget-proxy.tsv` (lock seconds and
  calls per turn, the worst turn, turn wall), End Turn wall times, the G21 counters; per arm n, mean, sd, 95 % CI;
  b - a and c - a by Welch. **What the counters cannot give:** the largest single `LockSync` wait (the proxy keeps only
  sums per method); the worst turn's lock seconds stands in for "largest waits". R5's latency is `GetTickCount` based
  (10-16 ms steps) and reported per launch as the mean and max of its windows.
- **Series** (order and smoke replaced 2026-12-18 by 5.2.1)**:** `series5664.sh` on oldpc (`tb1-551`), a smoke first (order `c`, 2 End Turns, about 15 min), then 6 jobs of
  three launches, orders `abc bca cab acb cba bac` (each arm twice in each place), 5 End Turns a launch: about 13-14 min
  a launch on the huge save (runbook 3.12, 5197's oldpc times: load about 4.5 min, a human-seat AI turn of turn 350
  31-51 s; plus install, settle, 15 s after each turn, stop and removal), so **about 4-4.5 h on oldpc** with the smoke,
  more than impl-5650's 2-2.5 h. Per job: the owner-plays check,
  a memprobe (6 GB floor), the RTSS check (D317), then `an5664.py --check` on the fetched job.
- **Offline checks** `[L]`: `test_job5664.py` 16 tests OK (the arm table in job5522, the environment set and put back
  also when an arm raises, each void reason, the End Turn loop on a fake harness: success, blocked end, failed wait, not
  the human's turn, failed set-up; the argument split and refusals); `an5664.py --self-test` OK; `job5664.py --dry-run`
  parses; `bash -n series5664.sh` OK.

The rest of this subsection is impl-5650's plan of 2026-12-16, kept for its reasons; where it differs from the list
above, the list is current.

Not run on 2026-12-16: the MC placed the build after impl-5646's GAP in the DESK HOLD order (#45307, position 49 of
58) and the windowed place on oldpc after the queued headless series (5638-O1, 5637-O1, impl-5643), with no
workstation SLOT (#45307). What a resumer needs, checked from the sources that night:

- **Product set, all at the 0.1b9d pin `cd49e5a20` (beta 9's pin) with main's tools.** Between beta 9's cut
  `2f40f079f` and main `57d4578b3` the proxy, server and composite sources differ by R5 (`proxy_pacing.*`), the music
  state (`proxy_music_state.*`), `srv_units_anim.*` and `proxy/model/slot-proof.json` (`git diff --stat`) `[C]`; so
  build server and proxy together from the branch, not a proxy alone over beta 9's server. **No build_all folder at
  `cd49e5a20` is kept** (beta 9's take folder `C:/c5-64bit-work/5569/take` holds only `cut2`, the draft and the export
  since its clean-up; none found under `C:/c5-64bit-work` or `F:/c5-64bit-work`, 2026-12-16 22:3x) `[L]`, so the build
  is an **LTO place**, not a light GAP: `server/build_server.py` at the branch with `--src` a plain copy of
  `cd49e5a20` (or 5642's clone at `deacd7617` with `--unlocked`) and no `--deps` (runbook 1.2, "No shared deps
  folder"; set `C5_RELEASE=Release-5.5.1` for the smoke), then the G21 DLL `c27ae9bb`
  (`C:/c5-64bit-work/5642/arms/c10/bin/CvGameCore_Expansion2.dll`: the same source plus the define, key off = the
  stock path) put into the output's `bin/`. The proxy passes the EXE's environment to the server (`proxy_rt.cpp`,
  `MergeEnvBlock` of the parent's block) and the harness launch keeps the job's environment (`Instance.env` only sets
  and removes its own names), so both keys can be set per launch from the job's environment `[C]`.
- **Job form:** 5531's (`perf/evidence/0686/5531/job5531.py`, runbook 3.12 "A branch's own server build as an arm of
  that job"): installed 0.1b9 on oldpc `tb1-551`, the build's m set laid by hash (`mset5522.sh`), arms by environment
  instead of an options key: **A** `VP64_END_TURN_QUICK_TICK=measure`, **B** `=on`, **C** `measure` plus
  `VP64_TACTICAL_YIELD_ZERO=1`; 6 launches each, order rotated per job, one late VP 5.5.1 save (VP55-HUGE_0350-B or a
  Large T200 save), K = 5 End Turns a launch through `tools/harness/turns.py` `end_turn` and `wait_turn` (each End
  Turn's wall time recorded). About 18 launches of 5-7 min: 2-2.5 h on oldpc (D63: no focus guard there).
- **Metrics:** R5: vpproxy.log's `detach: end-turn quick tick counters: ...` per launch (hand-backs, mean and max ms
  from `sendTurnComplete`'s return to the AI-turn byte; mode `measure` = the stock latency), A against B, Welch over
  launches. R5 is worth its key only if B's mean hand-back is shorter by a margin the series detects and the End Turn
  wall time does not grow. G21: `rt:LockSync` (calls and seconds: the EXE main thread's waits for the game core lock)
  from `vpproxy-calls.tsv`, and the End Turn wall time, A against C; G21 may become a default only if C's LockSync wait
  per call and its largest waits are not above A's (2.3). Both: 0 LOUD, no box (D155 watcher), the instance restored
  by hash.

#### 5.2.1 2026-12-18: what changed since the plan, and the judging rule (written before the first result) `[C]`

**The pin stays `cd49e5a20` (+ G21 = `deacd7617`), on purpose.** main's pin is `f3ecf56a4` since 2026-12-18 (ticket 5757).
The question is the same there: R5 is proxy code of main (`proxy_pacing.*` unchanged since the plan), G21's two places are
the same in both sources, and every arm uses one DLL. Between `cd49e5a20` and `f3ecf56a4` (`git diff --stat`) the DLL differs
by the `#13875` pick (support units outside the tactical radius stay put), the citadel queue guard, fields set on reset, the
Wine-only click fix and the removal of TA11, which no shipped build compiled. Moving would cost two LTO links (the pin with
and without G21), a new D24 for the G21 DLL, and would part the windowed numbers from 5.1's headless ones, which were
taken on `c27ae9bb`. What the kept pin does not show: the absolute turn times of the new pin.

**One trap found:** main's purity baseline is now audited at `f3ecf56a4` and dropped a `Key` body that `cd49e5a20` still has:
`derive_purity.py` then keeps 169 of 170 rows for this older source and drops `ICvUnit1::GetFacingDirection` (one more
round trip per call in every arm, so more lock takes than a player's build). `gap5664.sh`'s mset step therefore uses the
baseline audited at `1ce8dcba5` (main `5966bc695`): 170 of 170 `[L]` (2026-12-18 17:37). Rule for later tickets: an older
source needs the baseline of its own time.

**A second trap, found before the first launch** `[L]`: job5522's stop ends the EXE process (after the saves have settled), and the
proxy then writes none of its end files: 5643's fetched jobs hold no `vpproxy-calls.tsv`, no `detach:` line and would have no
last turn in `budget-proxy.tsv`. 5.2's reading rested on them. `job5664.py` now asks for the in-game exit after the last turn
(`exit_game`: `cancel_exit.end_game`, settled saves, `UI.ExitGame`, the process gone; `exit5664.json`); job5522's stop runs after
it and ends a game only if the exit failed (then the R5 numbers come from the last line of the 60 s kind, marked `periodic`).
New beside it: the server's own count of the same lock takes (`kRt_LockSync` in `proxy-calls.tsv`), reported, not judged.

**The build** `[L]` (GAP 5664, 2026-12-18 17:47 to 17:51, main merged at `91403be78`): all steps rc 0, server and proxy in
159 s; m set `mset.txt` 118f486d...; proxy 194abb0d, server cb211aaa, x64 DLL c27ae9bb, helper 389e1af4.

**Order.** No separate smoke: the first job (`abc`, full length) is the smoke. `job5664.py` prints each launch's R5, lock and
G21 numbers into the job log, read after two launches. Jobs in the order `abc cab bca acb bac cba`.
- *Settle* 60 s, not 30 (`JOBARGS`): on this save and machine the server's bake-ahead runs 31 to 41 s after the field
  ([mt-ai-c11.md](mt-ai-c11.md) 5.2), so the first End Turn would have fallen into it.
- *Left out* (as 5643's rule (a); told by `an5664.py` from `quiet/windows.tsv` over the played turns, the game and the server
  subtracted): a launch with a window above 1.5 foreign cores or one foreign process other than System at 0.5 core. One left
  out makes the series grade B unless its arm still has 6 launches. The mean foreign load is reported per launch.
- *Usable* (after two launches, else the series is cancelled): no void launch; 5 hand-backs in 5 windows; at least 4 whole
  played turns in the budget file with lock calls above 0; arm a's mean hand-back between 1 and 350 ms (this limit replaced 2026-12-18 by 5.2.2).
- *Sound* (each job, `an5664.py --check`; a fault stops the series): job exit 0, every file back by hash, launch and stop rc 0,
  no box. LOUD lines beyond the kinds 5643 lists as known are printed by kind and reported; they change no number.
- *First look* after two jobs (about 90 min, 2 launches an arm), *second* after four: 99 % intervals, grade B at most. The
  series stops early only for harm, or when R5's gain is beyond its threshold at 99 % **and** G21 already shows harm.
- *Final look*: 6 launches an arm, 95 % intervals, grade A.

**Rule** (`an5664.py` `judge()` prints it; Welch over launches, the launch is the unit; sd = arm a's over its launches):
- **R5 is worth its key** when the mean hand-back of b is below a's with the whole interval under 0 and by at least
  max(16 ms, sd): 16 ms is one frame at 60 Hz and `GetTickCount`'s step. It is **not** when the End Turn wall time of b is
  above a's with the whole interval above 0 and by more than its sd. Else "not shown". Its most possible gain is arm a's whole
  hand-back; that share of an End Turn is given with the verdict.
- **G21 may be a default** only when for all three lock numbers (the EXE's lock seconds per played turn, microseconds per
  take, seconds of the worst turn) the upper end of c - a is not above max(10 % of a's mean, sd), **and** the End Turn wall
  time is shorter with the whole interval under 0. **No default** when one lock number is above a's with the whole interval above
  0 and by more than its sd. Else "not shown": it stays off.

#### 5.2.2 2026-12-18 19:0x: the rule changed after two launches, before the new series (MC-B #48755 on 5664)

**Seen** `[L]`: job 1 of the first series (`20261218-184240-dbec`, oldpc, order abc), its first two launches: mean hand-back arm a
1,584 ms (largest 2,265), arm b 1,381 ms (largest 1,969); and the lock seconds per turn of both, where turn 350 had 0.68 and
0.79 s and the turns after it 0.13 to 0.21 s. 5.2.1's limit for arm a (1 to 350 ms) was missed, so the series was stopped by
its own rule. Arm c (the third launch) is **not read** before the new series is judged. **Job 1 counts in no verdict.**

**Why the limit was wrong:** 350 ms is how long R5 may answer ticks after End Turn. The counter runs on until the AI-turn byte is 1,
however long that takes. 3.3 and 5.2 took the stock wait to be about one tick (0.1 s); here it is about 1.6 s.

**Changed:**
1. The limit of 350 ms goes. In its place, for every launch of arm a (the first one at once; a miss stops the series): 5
   hand-backs in 5 windows; the largest at most 3 times the median; their sum not above the wall time of the shortest played
   turn in the budget file. The log gives only mean m and largest M: of five values the median is at least (5m - 2M)/3, so
   **M <= 5m/3** proves the second point (a miss means "not proven" and stops too). The check can fail: one wait of 3 s among
   four of 1 s misses it.
2. The three lock numbers of G21 come from turns 351 to 355, for all arms: the bucket of turn 350 holds the quiet minute before
   the first End Turn. The last bucket, closed by the exit, is left out as before (5.2), so turns 351 to 354 are read.
3. A new series of six jobs, the same orders. **One** look, after job 2.

**Not changed:** the arms, the build, the save, the thresholds, the intervals (99 % at the look, 95 % at the end), the stop rules, the
load rule, the reading of both verdicts.

**What six jobs can still show, said beforehand** `[C, I]`: with 6 launches an arm the series resolves 2.8 standard errors =
1.62 times the spread (sd) of a launch's mean hand-back. That is more than R5's threshold, max(16 ms, sd), as soon as the sd is
above 10 ms, which is to be expected of a wait of 1.6 s (the tick phase alone, 0 to 100 ms, gives a mean of five a spread of about
13 ms). So: **a gain of about one EXE tick (100 ms) or more can be shown if the sd is at most 62 ms. A gain between the threshold
and 1.62 times the sd cannot be told from none and stays open**; if the sd is above 62 ms, R5's question stays open unless its
interval clears zero all the same. "Not shown" will not mean "no gain". G21's lock numbers are not touched by this.

#### 5.2.3 The windowed series of 2026-12-18 `[L]` (grade B)

oldpc, test copy tb1-551 (VP 5.5.1, installed 0.1b9, this build's m set 118f486d laid over it), save `C5664-HUGE_0350` (copy of
VP55-HUGE_0350-B, 87fbdfec), turns 350 to 354 ended by `turns.end_turn`, TB_GRANT #48510, rule 5.2.2 (commit `2f4e32302`, pushed before
the first launch). Six quiet jobs 19:03 to 21:09 EST, orders `abc cab bca acb bac cba`, 18 launches, about 6 min each, all valid, every
game left by the in-game exit, no box, free commit 23.2 to 23.4 GB before each job. Rows `server/evidence/5664/oldpc-20261218.tsv`, the whole
reading `oldpc-20261218.txt`, the look after job 2 `oldpc-20261218-look.txt`; fetched jobs `F:/c5-64bit-work/5664/series2`.

| Per launch, mean (sd) | a: stock (measure), n 6 | b: R5 on, n 5 | c: G21 on, n 6 | b - a (99 %) | c - a (95 %) |
|---|---|---|---|---|---|
| Wait after End Turn until the AI turn begins, ms | 1,523.5 (19.2) | 1,364.0 (21.4) | 1,546.7 (31.9) | **-159.5 (-201.1 .. -117.9)** | +23.2 (-11.9 .. +58.2) |
| Largest of the five, ms | 2,000 (76) | 1,819 (114) | 2,102 (155) | -181 (95 %: -327 .. -35) | +102 (-65 .. +269) |
| End Turn to the human's next turn, s (polled once a second) | 12.74 (0.46) | 12.47 (0.46) | 12.58 (0.40) | -0.27 (-1.20 .. +0.67) | -0.15 (-0.71 .. +0.41) |
| EXE's lock wait per played turn, s | 0.166 (0.006) | 0.166 (0.011) | 0.164 (0.009) | -0.001 (95 %: -0.014 .. +0.013) | **-0.003 (-0.014 .. +0.008)**, margin +0.017 |
| Microseconds per lock take | 2.50 (0.10) | 2.51 (0.13) | 2.50 (0.14) | +0.02 (95 %: -0.15 .. +0.19) | **+0.003 (-0.155 .. +0.161)**, margin +0.25 |
| Lock wait of the worst turn, s | 0.199 (0.003) | 0.197 (0.016) | 0.188 (0.014) | -0.002 (95 %: -0.023 .. +0.018) | **-0.012 (-0.027 .. +0.003)**, margin +0.020 |

**Grade B, not A.** One launch of arm b (job 3) is left out by the load rule of 5.2.1 (4.05 foreign cores in a window), so arm b has five
and the rule then asks for 99 %. That launch had 1,471 ms, the slowest of its arm, so leaving it out favours R5: **with it** the
difference is -141.7 ms (95 % -193.0 .. -90.3; 99 % -219.5 .. -63.8), the same verdict. The load figure is probably not real `[I]`: the
window lasted 132 s instead of 30, the game ended inside it, and 3.7 of its cores are booked to no process. The rule was kept. No
launch was repeated after the result was known. Foreign load while playing, the left-out launch apart: 0.57 / 0.60 / 0.60 core (a/b/c).

**Job 1 of the first series** (`20261218-184240-dbec`, thrown out by 5.2.2, in no number above): a 1,584, b 1,381, c 1,515 ms; lock per turn
0.151 / 0.151 / 0.154 s. It points the same way.

**Verdict R5: worth its key (grade B).** The wait after End Turn is 0.16 s shorter of 1.52 s (10 %), about 1 % of the time until the
human's next turn; no launch with it was as slow as any launch without it. The whole End Turn is not shown to be shorter: 0.16 s lies
far below what that clock resolves (0.8 s). **Not a default yet:** PERFORMANCE.md accepts a change on grade A only, and nobody has looked at
the human's units, which may move faster on screen in the window (3.3).

**Why it moved, and by more than one tick** `[C, I]`: 3.3 took the gain to be at most one tick of 0.1 s. But the game takes several
`Update`s from End Turn to the first AI player, each waiting for its own tick in the stock game. With R5 about 50 frames per End Turn
(252 in five) are answered at once in the 350 ms window, so more than one tick's wait goes.

**Verdict G21: no default.** No harm shown: all three lock numbers stay below their margins. No gain shown either, and none could be
expected here: the five turns have 110 hand-overs, at 1.5 ms each (5.1) 0.03 s a turn, against 0.7 s the End Turn clock resolves. The
starvation feared in 2.3 is not seen: the upper end, +0.008 s per turn over 22 hand-overs, is at most 0.35 ms more waiting per
hand-over. That holds for this save; a war with many long tactical searches was not measured.

**What fills the 1.5 s** (MC-B's question, #48755) `[C, L]`: about half is **the post-turn autosave**. `CvPlayer::setTurnActive(false)` of the
first living player calls `gDLL->AutoSave(false, true)` (`CvPlayer.cpp` 34241 at `deacd7617`) before any AI player starts, on the game
thread. The budget files (row `save`, turns 350 to 354) give **0.79 s a turn** in arm a (launch means 0.77 to 0.82), 52 % of the wait; b 0.81, c 0.80.
At least 0.16 s is waiting for ticks (what R5 takes away). The remaining 0.57 s is not divided here: the end of the human's turn, the
game's own turn change and the ticks after the 350 ms.
- It is a wait nobody needs in full: ticket 5641's background autosave ([mt-ai-c9.md](mt-ai-c9.md)) took 0.26 s off the autosave of a
  Large turn 200 game, and it acts in exactly this wait. Not measured on this save, nor both keys together.
- **R5's window closes too early** `[I]`: the save alone outlasts the 350 ms, so the ticks after it run at the stock 0.1 s. A window that
  opens again when the save has returned, or lasts until the AI-turn byte with an upper limit, could save more. Not tried. *(Doubted 2026-12-18
  by ticket 5793 from the sources, 5.3.1: no tick is waited for after the save, so a longer window should add nothing here. Not measured yet.)*

**Seen beside it:** (1) turn 353 takes either about 14 or about 18 s in all arms alike (18 s in 3, 1 and 1 of 6 launches of a, b, c, and 16.5 s
once in b); that makes the End Turn clock coarse; cause unknown. (2) One kind of LOUD line beyond 5643's known ones, 20 in every launch of
every arm (17 and 3 for two units): `a Unit instance ... is no longer live for this object` (ticket 0314's answer to a script that holds a
deleted unit; [mt-ai-c12.md](mt-ai-c12.md) P2 is its known source in EUI `[I]`). So "0 LOUD" is not met as worded, and the arms do not differ.
(3) The copy was put back and equals the list taken before the first job: 15,839 files, digest a5444f6d (`list5664.py`).
(4) *Added 2026-12-19 (5793):* the copy had the game's automatic end of turn on (`SinglePlayerAutoEndTurnEnabled = 1`) in all 21 launches. The numbers
above stand: it was the same in every arm, and both ways of ending a turn go through `sendTurnComplete`, where the wait's clock starts (5.3.8).

### 5.3 R5 with a window until the AI turn, with and without the background autosave: design (ticket 5793, 2026-12-18) `[C, I]`

Nothing is built or run yet. 5.3.4 is the judging rule; it was committed and pushed as final before the change was written.

#### 5.3.1 What the sources say before any run

- **After the save no tick is waited for** `[C]`. The human's End Turn needs two `Update`s: one sets the end-turn flag, the next runs the
  units' queued moves, ends the human's turn (the post-turn save is in there) and makes the next player active
  (`CvGame::updateMoves`, `CheckPlayerTurnDeactivate`, `CvPlayer::setTurnActive`, read at `deacd7617`). After it the EXE's frame raises the AI-turn byte in
  the first frame in which queue B is empty, and that test runs every frame, before the tick (`perf/evidence/0437/4665/notes.md`, steps 4 to 8).
  So both ticks come **before** the save, and the 350 ms window already covers them when the first `Update` is short.
- **5664's data fit this** `[L, 5664's files read again]`. The wait less that launch's own mean save (`budget-proxy.tsv`, row `save`):
  737 ms (sd 15) stock, 571 (17) with R5; difference over the six jobs **-165 ms, sd 11** (all six launches, the left-out one too).
  Two ticks of about 0.107 s are at most 0.21 s. The launch the load rule took out (job 3, arm b) is no outlier there: its first save took 1.09 s, the others 0.75 to 0.91.
- **Prediction** `[I]`: on this save a window until the AI turn gains nothing over 350 ms, and R5's gain is the same with the background save.
  Where a longer window can matter: End Turn pressed while a unit of the human still moves or fights (the turn then ends only when it is done).
- **The danger of a longer window** `[C]`: when the human ends the turn the EXE gives the DLL a budget of 600 `Update`s for busy units
  (`SetBusyUnitUpdatesRemaining(600)`, `research/sources/civ5-headless/engine-contract.md`), counted down by one per `Update` (`CvPlayer::updateTimers`). When it is
  used up, `updateMoves` ends the turn although a unit still fights. At the stock tick that is about 60 s; at a quick tick of one `Update` per
  frame (7 ms on oldpc) about 4 s. So the window needs a limit in `Update`s, not only in time.
- **The harness ends the turn at a favourable moment** `[C, I]`: its Lua runs at the top of an `Update`, so a full tick always lies ahead. A player's click comes
  at any point of the tick; the gain should then be about 0.05 s smaller. The look of 5.3.5 ends some turns from the main thread, as the button does, to check it.

#### 5.3.2 The change

- **A new value, `VP64_END_TURN_QUICK_TICK=until`.** `on` stays the 350 ms window, `measure` and off stay as they are; no default changes. Off = today's code path.
- **The moment the AI turn begins** is the AI-turn byte leaving 0, read by the replacement at the frame's site on the main thread, as today.
- **Limits of `until`:** the quick tick is answered until the byte, the hold or a cancel, and for at most **60 `Update`s begun in the window** and **10 s**.
  60 leaves 540 of the 600, and is about what the 350 ms window can reach at 170 frames a second. Past a limit the EXE's tick runs; the window is still timed and the limit counted.
- **Stays off:** multiplayer (no window), headless (no frame), `AiUpdateTickMs = -1`, autoplay (the DLL sends no End Turn for a player the AI runs). The next human turn's start, `sendTurnUnready`
  and a change of the active player end a window, so it never reaches a second turn of the human. All as built in 5642.
- **A trace, only with the key set:** one log line per window, written at the next `Update`: begin and end of its first `Update`s, of the post-turn save, the byte's time, the human's next turn start (all
  in ms after `sendTurnComplete`), the `Update`s begun by a quick tick within and after 350 ms, and the limit if one was met. It divides the 0.57 s of 5.2.3 and answers the prediction in every launch.
- **What else could go wrong:** (a) the main thread: its frames already run at 7 ms through the whole wait (5664's counters: 49 frames within and 141 after 350 ms per
  End Turn), so the tick adds `Update`s, not frames; (b) UI Lua needs the gaps between `Update`s (ticket 4660): one request per frame stays, so the gaps stay;
  (c) handlers of `GameCoreUpdateBegin/End` run up to 60 times in under a second; (d) the human's mission timers count `Update`s: 5.3.5.

#### 5.3.3 Arms, size and order

| Arm | R5 | Post-turn save |
|---|---|---|
| p | `measure` | stock |
| q | `until` | stock |
| r | `measure` | background (`VP64_BACKGROUND_AUTOSAVE=1`, `VP64_AUTOSAVE_BUFFER_REUSE=1`, as 5641 measured them) |
| s | `until` | background |

- **s - r answers the ticket** (R5 once the save is in the background); q - p repeats 5664 with the longer window; (s - r) - (q - p) says whether the two keys depend on each other; r - p is the save's own gain in the wait.
  No arm with the 350 ms window: the trace counts in every launch what the time after 350 ms gave.
- **Six jobs of four launches, 24 launches, 5 End Turns each** (huge save T350 to 354, as 5664). Orders `pqsr rsqp qrps sprq pqsr rsqp`: every arm's mean place is the same after jobs 2, 4 and 6.
- **What six jobs can show** (differences inside a job, t test at 99 %, 80 % power; sd of a job's difference from 5664: 30 ms for the whole wait, 11 ms for the wait less the save):

| Difference | half-width of the 99 % interval | smallest gain found | expected |
|---|---|---|---|
| s - r or q - p, whole wait | 49 ms | 63 ms | about 150 |
| the same, wait less the save | 18 ms | 23 ms | about 165 |
| (s - r) - (q - p), whole wait / less the save | 71 / 26 ms | 91 / 33 ms | 0 |
| the whole End Turn | about 0.9 s | about 1.2 s | 0.15 s: cannot be shown |

  The sd under the background save is not known; the same is assumed.

#### 5.3.4 The judging rule (final 2026-12-18, accepted by MC-B in queue entry #49172 with the three points marked (a) to (c); not changed after this commit)

- **Unit:** a launch's mean over its 5 End Turns; differences inside a job, 99 % t intervals over the jobs. No early stop for a result, no look at differences before job 6. The series stops only for harm: a crash, a box, a failed turn, a file not restored, a LOUD kind 5664 did not have.
- **A launch is void** when its log does not show its arm (the R5 line with the value; r and s: 5 saves published in the background; p and q: none), when it has not 5 windows with 5 hand-backs and 5 trace lines, or when the exit was not the in-game one. A void launch stops the series; its cause is fixed and the **whole job** runs again.
- **Load rule, blind and for whole jobs.** A script that sees only the load record and the turns' clock times says IN or OUT **before** the waits of that job are read, and its output is committed with the data. OUT: during the played turns a process other than the game, the server and System
  holds 0.5 core or more in a window, or all of them together 1.0. CPU that Windows books to no process counts only in windows of at most 45 s in which no game process ended (5664's false alarm was a window of 132 s across the game's end). Windows it cannot judge are listed. OUT takes the **whole job** out, all four arms, and the same order runs again at the end, two repeats at most.
  (b) **Two verdicts are computed**, one from all jobs and one from the jobs that are IN. They **differ** when the verdict **word** differs ("worth it", "not worth it", "not shown"), not when only a number does; if they differ, the verdict is "open".
- **(a) The measure that decides.** The **whole wait** (End Turn until the AI-turn byte) decides the verdict on the key. The wait less that launch's own mean save only explains it: when the two disagree, the whole wait's word stands and the disagreement is reported.
- **(c) A limit met is not a fault of the launch.** A window that meets the limit of 60 `Update`s or of 10 s in a measured launch does not make the launch void; such windows are counted per arm and limit and reported beside the verdict.
- **R5 is worth its key with the background save** when s - r of the whole wait has its whole interval under 0 and is at least max(16 ms, sd of r's launches). The same for q - p with the stock save. **Not worth it** when the whole End Turn is longer with its whole interval above 0. Else "not shown".
- **The longer window is worth having over 350 ms** only when the trace shows, as the mean over q's and s's launches, at least 16 ms an End Turn gained after 350 ms (each `Update` begun there by a quick tick counts as what was left of the EXE's tick). Otherwise the recommendation is the 350 ms window, the one that touches less.
- **Same game:** each job's post-turn saves of q against p and of s against r pass `server/evidence/5641/slice_5641.py` (only the two named counters differ). An open pair, or a fault in 5.3.5, means no recommendation until it is explained.
- **No default** in any case without the owner's OK. Grade A needs six jobs IN.

#### 5.3.5 The human's units in the window (a part of its own, no timing)

- **What could look wrong:** a unit still walking when End Turn is pressed jumps or finishes too early; a fight is cut short or its result shows late; a queued move starts in the wrong order or from the wrong plot; the AI's first moves show over the human's. The EXE raises the AI-turn byte only with queue B empty, so the last should not happen `[C]`.
- **Cases**, quick movement and quick combat **off**, the same save, the same orders by Lua: (1) a unit with a move over several turns; (2) End Turn while a unit is on a walk of 3 plots or more; (3) End Turn while a unit fights; (4) five plain End Turns from the main thread, as the button does. Each with R5 `measure` and `until`, (1) to (3) twice.
- **What shows it:** frames from 1 s before to 4 s after End Turn (`tools/capture` dupcap), off and on side by side through the visual check feed; each unit's plot, health and moves before and after; the trace (`Update`s begun, limit met or not); the post-turn save of off against on by `slice_5641.py`.
- **Passes when** the saves and units are equal, no limit of 60 is met in (1) and (2), and nobody can name a difference in the frames except that the AI turn starts earlier. Two launches, about 25 min, before the series: a fault here stops it.

#### 5.3.6 Build and cost

- **No LTO.** One light GAP, about 10 min: main's proxy and server with this change on the kept `pin-cd49e5a20-release-pgo` (5664's pin, so the numbers stand beside its own; G21 is not needed, the pin's own x64 DLL serves), the m set, the offline tests. The source is an own clone from GitHub. Before it one light desk entry for the pacing unit.
- **oldpc: about 3 h 25 min**: hash list 3 min, the look 25 min, six jobs of 26 min (5664: 6 min a launch, 2.5 min between jobs), hash list 3 min, about 15 min to spare. Two repeats add 55 min: **hard end 4 h 30 min after the start**.
- **With half the time:** p and q go. 5664 has R5 with the stock save already, and s - r is the ticket's question. Six jobs of two launches (`rs sr rs sr rs sr`), about 1 h 30 min, still grade A for s - r; the look stays with one repeat, 15 min; about 1 h 50 min in all. Lost: whether the two keys depend on each other, and the save's own gain in the wait.

#### 5.3.7 As written (2026-12-18, before any measured launch) `[C]`

- **The 60 counts every `Update` begun in the window**, whoever asked for it (a quick tick or the EXE's own), because the DLL's 600 for busy units
  counts every `Update` too. The 60th may be begun by a quick tick, the 61st not: no second request can lie between an answer and the begin of its `Update`,
  because the request sets the pending count on the main thread and every request is skipped while one is pending ([game-core-thread.md](../02-exe-internals/game-core-thread.md) 6.2). The tick is answered at 9,999 ms, not at 10,000.
- The counters line's frames without an answer mean "after 350 ms" with on and "past a limit" with until: never compared between the modes; the analysis reads the trace only.
- **Trace line** (`vpproxy.log`, with the key on, until or measure; `an5793.py --trace <log>` reads it): `pacing: end-turn trace: id=1 mode=until end=ai limit=none
  updates=3 quick=2+1 left=120.0+20.0 sent=5.0 u1q=10.0 to=50.0 ... save=80.0 to=380.0 ai=450.0 next=8980.0 (ms after sendTurnComplete)`. `quick` and
  `left`: `Update`s begun by a quick tick within + after 350 ms, and what was left of the EXE's tick then; `q` marks such an `Update`; `sent` is the
  end of the `Update` in which End Turn came; only the first 8 `Update`s are listed. It is written at the first `Update` after the human's next turn start.
- **What was left of the tick:** the EXE sets its accumulator to 0 at every tick, asked or not ([game-core-thread.md](../02-exe-internals/game-core-thread.md) 6.1), so
  the stock request would have come at the next whole 0.1 s after the last `Update`'s begin: 100 ms less (the time since then, modulo 100).
- **An unknown value** of the key is off with one log line (it was off without a line before).
- **Load rule, one reading:** the load record names five processes a window. Where System is not among them its share is unknown (at most the smallest
  of the five); a sum counts as OUT only if it reaches 1.0 without that much, else the window is listed. Accepted by MC-B (#49211); listed windows are named in the result. 5664's six jobs read so are all IN.

- **Built and tested** `[L, offline, 2026-12-18 22:36-22:51 EST]`: branch 0e0f8b7d1 (main with 5783, 5785, 5792 merged) on the pin cd49e5a20's kept release-pgo: pacing unit
  1062/1062, also under ASan; 11 of 11 mutants found; series tests 19/19; `test_proxy_session.py --asan` 271/271, `test_proxy_rt.py --asan` 359/359. Proxy feb1851a, server
  86a31dfb, x64 DLL 3a027f87 (the pin's own, unchanged), m set `mset.txt` 177cad14 in `F:/c5-64bit-work/5793/mset/m`. No game has run with it yet.

#### 5.3.8 The first two starts of the look (2026-12-18 23:01-23:40 EST): no result yet, four findings

Test copy of VP 5.5.1 on oldpc, m set 177cad14, save C5664-HUGE_0350. Only case 1 of arm m (measure) was played whole, twice; `until` has not run in a game.

- **The turn-start cancel is never reached** `[C, L]`. `EngHook_CvDLLInterfaceIFaceBase_PublishActivePlayerTurnStart` (proxy_pacing.cpp) is the wrong
  interface: `DLLUI` is `GC.GetEngineUserInterface()`, an `ICvUserInterface2*` (CvGlobals.h 2593, 2823; the call: CvPlayer.cpp 34589), and the generated
  dispatch of that method calls the EXE without a hook. Live: the human's turn 351 came, and the trace line still had `next=-` and was written at the
  unload. Harm: none seen; a window ends at the AI-turn byte, long before, and `sendTurnUnready`, the active player's change and the two limits work
  without it. Missing: a safety net, and the trace's `next` (no analysis reads it; the line is then written at the next End Turn or the unload).
  Repaired the same night, before anything was measured: 5.3.9.
- **What the wait of a turn with animations is made of** `[L]` (two windows, no timing verdict): `sent=0.8 u1=103.9 u2=214.4 to=1529.0 save=234.4
  to=1029.6 ai=3903.6` and `u1=107.8 u2=218.2 to=1644.7 save=237.1 to=1067.5 ai=4060.4`. As 5.3.1 predicted there are two ticks, both before the save, and no
  `Update` after it: with quick movement and combat off the other 2.4 s go by after the second `Update`, while the EXE empties queue B. No tick, quick or not, can shorten that part.
- **The copy has the game's automatic end of turn on** (`SinglePlayerAutoEndTurnEnabled = 1` in UserSettings.ini) `[L]`. Then a city that can attack blocks the turn
  (CvNotifications.cpp 488), and 1 s after the last unit's move the DLL ends the turn by itself when nothing blocks (CvGame.cpp 2406). It was on in all
  launches of 5664 (the copy's whole list is the same before and after it). **5664's numbers stand**: of its 21 launches' five End Turns the last
  four took one try, with the units' moves taken away and End Turn sent in one Lua call, so nothing could come before it; the first took five tries in every launch,
  a second apart, and after the fourth the game may have ended the turn itself, up to 1 s before the fifth `[I]`. Both ways go through `sendTurnComplete`, where the wait's clock starts,
  and it is the same in every arm. The series of 5.3 keeps the setting as 5664 had it; the look runs with it off.
- **An AI leader's screen in the AI turn silences the Lua channel** `[L]`; one Escape to the game's window closed it and the turn went on. The
  handler must be armed before End Turn (bug 0122); `turns.end_turn` does it, the look's own End Turn did not.

Repaired and tested on recorded answers (`test_5793.py`, 22 tests): look5793.py sets the automatic end of turn off and reads it back, clears the
blocks before every End Turn, notices one that did not take, presses Escape after 30 s of silence, and goes on after a case that could not be set up. job5793.py leaves the game in
order after a failed turn (the series too), so that the copy goes back and the machine is free; its waits are 120 s of silence and 300 s a turn instead of 600
and 1,500. recover5793.py does the same for a game that an ended job left. Another program's window covers the left half of the test machine's
screen: the pictures are taken from the free right part.

#### 5.3.9 The turn-start cancel repaired before the look and the series (2026-12-18 and 19) `[C]`

By MC-B's order (queue entry #49397): what is measured is what is merged.

- **The change**: the hook is `EngHook_ICvUserInterface2_PublishActivePlayerTurnStart`. Nothing of the wire or the server changes: the generated files
  differ only in the proxy's `proxy_engdispatch.gen.cpp` and `proxy_ifaces.gen.h`.
- **Seen live by**: one log line at the first turn start of a load with the key set (`... the active player's turn start reaches the window's
  cancel`), `; turn starts seen N` at the end of the counters line (every turn start, a window open or not), and a number in the trace's `next=`. A launch
  of the look or the series whose count is lower than its End Turns is void (`job5793.py`), and a case of the look with `next=-` is a fault.
- **The test that would have found it**: hutest, where a fake DLL built with the DLL's headers calls `PublishActivePlayerTurnStart()` on the
  `ICvUserInterface2*` the server gave it, as CvPlayer.cpp 34589 does. The unit and the rt suite call `EndTurnCancel` by its own name and could not see it.
  `build_hutest.py` asks for exactly one such log line (`turn_start_reaches_cancel`) and for one arrival at the engine (`turn_start_forwarded`).
- **The other hooks** are on the right interface: `sendTurnComplete`, `sendTurnUnready`, `GameplayActivePlayerChanged` (5642) and `AutoSave` (5641, 5793)
  are called through `gDLL`, an `ICvEngineUtility4*` (CvGlobals.h 2583, 2821), and all four are `EngHook_ICvEngineUtility4_...`. The dispatch has
  one hooked case for each of the 20 `EngHook_` functions of the proxy, and none of them now names a base interface.
- **Built and tested** `[L, offline, 2026-12-19 00:34-00:50 EST, GAP #49459]`: branch fddccf1b1, same pin and release-pgo as 5.3.7. hutest against the build
  before the repair: 94 checks, exactly the one failure; against this one 94 of 94, and `--break` PASS. Pacing unit 1064/1064, also under ASan; 13 of 13
  mutants; `test_proxy_session.py --asan` 271/271, `test_proxy_rt.py --asan` 359/359. Proxy **855cca60**, server 3e497fe6, x64 DLL 3a027f87 (the pin's own,
  unchanged), m set `mset.txt` **649d2527** in `F:/c5-64bit-work/5793/mset/m`. This m set is the one that is measured; 177cad14 is out of use (`mset-old`).
- **Quiet jobs** (what 5638 learnt, quiet-testbed.md 47): `series5793.sh` asks the machine nothing between the submit and the planned end (6 min a launch), then
  once a minute, and a failed question is asked again. The runner's prune pass (every 1,801 s, 0.8 core for up to 133 s) falls between two jobs: `prunegap.py` reads the
  last pass's begin and waits so that the job ends before the next; a job starts every 30 min. A pass that meets a job all the same is listed in its load line.
  Dry run of the whole series on stand-ins: `dry5793.sh`, OK (2026-12-19). *Correction:* 5664's window of 132 s (5.3.4) was such a pass, as were its windows of 94, 47 and
  99 s at 18:52, 19:22 and 20:22 `[L, runner_cores 0.74 to 0.83]`; three of its six counted jobs met one. Its result is not judged again here.

#### 5.3.10 The look (2026-12-19 01:23-01:47 EST, oldpc, job 20261219-012157-a075, 8a4619e31, m set 649d2527) `[L]`

One launch of m (measure) and one of u (until), quick movement and quick combat off, automatic end of turn off, the save C5664-HUGE_0350, six End Turns each, all played.

- **The cancel runs**: every one of the 12 trace lines has a time in `next=` (52.7 to 87.1 s after End Turn), and both counters lines say so.
- **The window**: two `Update`s in every window. With until both are begun by a quick tick (the second at 15 to 35 ms instead of 150 to 219 ms), 163 to 173 ms of tick saved; no
  `Update` comes after the save, none begins after 350 ms, no limit is met. So with animations, too, the longer window has nothing to answer (5.3.1's prediction).
- **The human's units** are equal in place, damage and moves before and after in all six cases.
- **The saves** (350 to 355, six pairs of 36.6 MB, `saves5793.py`): the same game. What differs: the `Update` counters (by 1 to 3, also the older shifts of earlier turns, which
  `slice_5641.py` calls a "wrong shift": it was written for one End Turn), and from turn 353 on one record, the saved path of one unit of the human (131346 at 29,44, which
  never moves): u has a path to (45,48) written at counter 12119, m none at 353 and one to (91,53) written at 12155. No other byte. Who asks for that path is not known; the
  interface's path line for a selected unit does `[I]`. Whether two launches of one arm part in the same way: the control, below.
- **By eye** (m over u at equal times after End Turn): the walk and the long move look alike, the button says "Please wait" a little earlier with until. Nothing jumps or is cut short.
- **Limits of the look:** (1) at the attack the camera jumps to the next unit in both arms, so the fight itself was on no picture, only its end state is compared; (2) the Escape that freed
  the AI turn after the plain End Turn left the game menu open, in both arms alike, so walk2 and fight2 were played behind it; (3) the pictures show the right part of the screen
  only; (4) one launch an arm; (5) the fetch of 525 MB took 64 min over the slow link: later fetches leave the pictures and the saves on the machine.
- **Control** (job 20261219-030055-44ba, a51c857dc, order m n u v = m, m, u, u, the same cases without pictures; the rule was fixed before it ended: MC-B #49805): all four launches ended, no error, no limit met, the cancel live in all 24 windows, until saves 167 to 174 ms of tick; the human's units equal in all runs and cases.
  The saves (six pairs, 350 to 355): m against m and u against u differ in counters only. **Each m against each u differs in one path record more, at turn 352 only**: the
  test's attacker (131655 at 84,62) holds a 13-step path towards (90,52), flags 0x8000, in both m runs, and an empty record in both u runs. By the rule that is the fault
  branch: **no series** (MC-B #49952). The first look's difference (131346) did not come back.

#### 5.3.11 The record that parts the control: who writes it, who reads it (2026-12-19, on the files; the DLL's source at the pin cd49e5a20)

- **Writer** `[C]`: `CvUnit::ComputePath` (CvUnit.cpp 30518), from `GeneratePath(pToPlot, MOVEFLAG_APPROX_TARGET_RING1)` in `CvGame::GetCombatPrediction` (CvGame.cpp 13867), the
  fight forecast. Every other caller with exactly these flags is an AI's. Its Lua caller is `EnemyUnitPanel.lua` 446, on `SerialEventMouseOverHex`: a melee unit is selected and the
  hex under the mouse pointer holds an enemy. (The other caller, the bad-attack warning in CvUnitMission.cpp 409, asks for the attacked plot, here 85,62, not 90,52.) The look
  parked the pointer at 97 % / 12 % of the screen; with EUI that is on the leader list `[I]` (corrected 2026-12-19, was "still over the map"), and it makes no difference: the EXE
  names the hex under the pointer whatever interface lies over it (human-input-testing.md 6.2 `[L]`), and the panel's `OnMouseOverHex` (1472) calls `UpdateCombatSimulator` before it
  tests `g_bWorldMouseOver` (1604) `[C]`. That the camera's jump brings an enemy's hex under that place is `[I]`.
- **When**: before End Turn was pressed, in both m runs. The record's counter is 4 under the save's (11989 and 11993; 11998 and 12002); the counter rises at the end of each
  `CvGame::update` (CvGame.cpp 1794) and the window has two, the save in the second, so End Turn came at 1 under the save's `[C]` from code, trace and save. The order to attack was 0.4 s before it.
- **R5 cancels nothing here**: the arms part before the turn's window opens. In one u run the forecast was not asked for once in the whole game (`proxy-lua-calls.tsv` `[L]`):
  control m 4, m 4, u 0, u 1; first look m 2, u 1.
- **It does not always follow the arm**: the first look's m run holds an empty record for the same unit at the same turn, as its u run does. So filled in 2 of 3 m, 0 of 3 u.
- **NOT settled**: why m asks for the forecast more often (4, 4, 2 against 0, 1, 1). Three against three apart happens by chance in 1 of 20 in this direction, so chance is not
  excluded and neither is an effect of the earlier turns' windows on camera and pointer. In the control the arm goes with the order of the launches (m, m, u, u), so a drift would look the same.
- **The equality from 353 on proves nothing about this record**: the look's own clean-up (`CLEAR`) kills the attacker before the save of 353, and the record goes with the unit.
- **Readers that check the record's age** `[C]`: `HaveCachedPathTo` wants the same `Update` counter, so `GeneratePath` and `VerifyCachedPath` never take an older path; they make it anew. The AI's
  readers (tactical, homeland, operations) read straight after `GeneratePath`.
- **Readers that do not check it** `[C]`: `SentryAlert` (CvUnit.cpp 30447), `IsDoingPartialMove` (30198), `IsUnitInActiveMoveMission` (15737): all three only for a unit **with a queued
  move order**; `ComputePath` with `MOVEFLAG_CONTINUE_TO_CLOSEST_PLOT` (30530): for the human's units only in squad moves, which clear the path first (15611); `Unit:GetPathEndTurnPlot` in Lua: no
  shipped Lua file calls it, a mod could. So for a unit without a queued order, as here (the fight clears the queue and the path together, `ClearMissionQueue`; the record was
  written after it), no shipped code reads the record before it is made anew. For a unit with a queued move order a forecast can overwrite its path, in the
  stock game too, with or without R5; what comes of it: the next point.
- **A fault of the stock DLL, not of our work**: a forecast made because the pointer rests on an enemy replaces the stored path of the selected unit, on that player's machine only, and the record is saved with the unit (29387-29391).
  Corrected 2026-12-19 (5825): a combat unit with a move order never reaches SentryAlert, so the forecast changes only the record in default options; with Squads on it can send a unit elsewhere; see save-determinism.md 2c.
  (It replaces this file's reading that `SentryAlert` and `IsDoingPartialMove` could then stop the unit, or let it go on, wrongly.) The row is MP10 in `../03-dll-engine-boundary/mp-fault-causes.md`; the DLL change of 5825 stores nothing for such questions and waits for the next pin batch.
- The first look's record (131346, from 353, u only) has flags 0 and the counter 12119; `GetMeleeAttackFromPlot`, asked by the same panel, writes such records, but so do others: its writer is not named `[I]`.

**Proposal for a new rule, not frozen, not run; not used** (MC-B #49958, #49986: the stricter rule of 5.3.12 instead). A path record of a save may differ between the arms if ALL hold: (1) it belongs to a unit of the human; (2) its flags are exactly 0x8000;
(3) its counter is at least 2 under the save's, so it was written before End Turn; (4) the unit has no queued order in either save; (5) where the other arm's record is not empty, the same four
hold for it. Any other differing record, one with flags 0 included, stays a fault. `saves5793.py` then needs the owner, the flags and the length of the order queue of the record's unit; it reads
none of these yet except the flags. Better, and first: take the source away (how: 5.3.12; parking the pointer over the interface, as first proposed here, does not do it) and
demand 0 forecasts in `proxy-lua-calls.tsv`. Then one control in the order u m m u (about 50 min) says whether the arms still part: with no forecast, any differing record is a fault and no exception is needed.

#### 5.3.12 The second control and the series without forecasts: the rule, frozen before the run (2026-12-19, accepted by MC-B in #49958 and #49986; not changed after this commit)

**The scene, alike in every arm of the control and of the series** (`perf/evidence/5793/park5793.py`): the pointer is put on the middle of the minimap before the launch and again after the load, and
read back from the game; in the Lua state `EnemyUnitPanel` the function that asks, `UpdateCombatSimulator`, is replaced by one that only counts and notes turn, unit, enemy and hex. No file
of the game, of the DLL or of the proxy changes, and it ends with the process.

**A launch is void** when one of these does not hold, beside 5.3.4's reasons: the replacement read back as in force, in a request of its own, before the first End Turn, and again after the last turn; the
pointer read back on the minimap before the first End Turn; 0 calls of `Game.GetCombatPrediction` **and** of `Unit.GetMeleeAttackFromPlot` in `proxy-lua-calls.tsv`, with both names in `proxy-lua-names.tsv`
as counted. The last is the gate on the DLL's side: the proxy counts what reaches the DLL, whoever asks, so it does not rest on the function that took the panel's place.
A launch without the replacement is not played: the job ends there.

**The control** (one job, order u m n v = u, m, m, u; n and v are m and u again; the six cases of 5.3.5, no pictures). Judged by `control5793.py`, which has no option that softens it:
- VOID when a launch is void or a save of 350 to 355 is missing. Nothing is concluded; the cause is fixed and the whole job runs again, on a new grant.
- FAULT when, in any of the four pairs m against u, the units or the trace of a case differ (`look5793.py`'s comparison) or **any** saved record differs beside the `Update` counters 5.3.10 names. A path record
  counts in full; 5.3.11's exception is not used. Then no series, and the writer of the record is named.
- CLEAN otherwise. m against m and u against u are compared and reported the same way; they change no word.
- An End Turn that did not take in **both** arms of a pair is a note, not a fault (in the control of 03:00 the plain End Turn met a screen in all four launches); in one arm it is a fault.
Tried on the control of 03:00: VOID as it stands (forecasts 4, 4, 0, 1), and FAULT in all four pairs at turn 352 if the gate is taken away, with m-m and u-u equal `[C]`.

**What CLEAN does not prove**: one save, one machine, four launches; and nothing about why m asked for forecasts more often than u (5.3.11). The list of what would have been asked, per launch, is reported for that.

**The series** keeps 5.3.4 as it is, with this scene in all four arms and one change, the stricter way: "same game" is judged by `saves5793.py --strict` (any differing path record is a fault). **Against a
player's game**: the enemy unit panel's forecast numbers are not computed, so the cost of the forecasts is not in the waits. 5664's 21 windowed launches on the same save asked for none
by themselves (`proxy-lua-calls.tsv` of all seven jobs `[L]`), so the series should lose nothing; a player who leaves a melee unit selected with the pointer on an enemy has that cost, with and without R5.

#### 5.3.13 The second control: CLEAN (2026-12-19 04:58-05:47 EST, oldpc, job 20261219-045714-2c82, d11e853b0, m set 649d2527) `[L]`

- **Gate**: all four launches (u, m, m, u) valid. The replacement read back as in force before the first End Turn and after the last, the pointer on the minimap, and 0 calls of both functions reached the DLL.
- **Saves** (350 to 355, all six pairs): the same game. m against u, like m against m and u against u, differ in the `Update` counters only (by 0 to 6); **no path record differs**.
- **Units and traces** of the six cases equal; no limit met; the cancel ran in all 24 windows; until begins both `Update`s by a quick tick, and the AI turn comes 41 to 195 ms earlier (first m against first u; not a measurement). The plain End Turn met a screen in all four launches, as in the first control (a note).
- **What would have been asked**: 18 (u), 17 (m), 16 (m), 17 (u) times, so **neither arm asks more often**, and the only two requests not in all four launches go with neither arm. All four would have asked at turn 352 for unit 131655 against the enemy at
  90,52: the unit and the end of the path that parted the first control. So its writer is now shown, not only read from the source: take the panel's request away and the record no longer differs. That m asked more often before (4, 4, 2 against 0, 1, 1) is
  not explained in detail; with the pointer on the same place and the same scene it is gone `[I: where the pointer's hex was while the camera jumped]`.
- **The copy**: before this control the whole list of tb1-551 was EQUAL to `list before` (job 20261219-045112-1e50); after it the same comparison is owed.
- **Not proven**: anything on another save, another machine or a longer game; any time (one launch pair, no load rule); a player's game in which forecasts do run beside R5.

#### 5.3.14 The series' first start was void: a posted mouse move lost (2026-12-19 06:00-06:15 EST, oldpc, job 20261219-055941-7101, order pqsr, 920393c78) `[L]`

- p and q were valid; in s the game's pointer read `-21124,5603` after the harness's one move, so the launch was not played and the job ended by the rule (5.3.12). No wait of the job was read. The gate worked; the fault is the harness's.
- **Cause**: `SetCursorPos` is refused for a job on oldpc (False before all 7 launches with the new scene; the real pointer stood at 1742,0 in every look and control since 01:23), so only the posted `WM_MOUSEMOVE` reaches the game, and one such move can be lost (human-input-testing.md, the hover
  note: 1 of 12). Before a first move has arrived the game's pointer holds no meaningful place `[I, from this one reading]`.
- **Fix** (`park5793.begin`): the move is posted again, each time from 4 px beside, until the game reads the place back exactly (at most 20 tries of 0.5 s and more, counted in `park5793.json`); otherwise void as before. Scene and rule are unchanged. The **whole job** runs again.
- **What it says about the first look and the first control**: their parking of the pointer (`cursor_away`, 97 % / 12 %) was `SetCursorPos` too, so it never happened; nothing placed the game's pointer. The hex under it was then whatever the game held, which may be
  why the number of forecasts differed from launch to launch `[I]`. This replaces 5.3.11's "the look parked the pointer at 97 % / 12 %".
- **p and q of the void job are used for nothing.** It ran on 920393c78; every job of 5.3.15 and its comparisons of saves are from one start, the six launch jobs all on d98f788e9.

#### 5.3.15 The series: R5 is worth its key with and without the background save, grade A (2026-12-19 06:33-09:38 EST, oldpc) `[L]`

Six jobs on d98f788e9 (20261219-063259-ad7d, -070434-7e3a, -073531-3236, -080620-790c, -083739-62cc, -090852-f6c8; orders pqsr rsqp qrps sprq pqsr rsqp), 24 launches of 5 End Turns, huge save turns 350-354, VP 5.5.1, the 0.1b9 layout with m set 649d2527, DLL from pin cd49e5a20, runner 5808.1.
- **Before the times were read**: all 24 launches valid, the pointer's move in place at the second post in each, 0 forecasts reached the DLL, and here none would have been asked; all six jobs IN by the blind load rule, no repeat (`load.txt` committed first; foreign load 0.14 to 0.16 core; free commit 23.1 to 23.4 GB);
  **the same game**: p against q and r against s, 60 of 60 pairs of saves, `Update` counters only, 0 path records differ (33 pairs without any difference). The test copy was put back, whole list EQUAL.

| ms, mean of 6 launches (sd) | p: neither | q: R5 | r: background save | s: both |
|---|---|---|---|---|
| wait, End Turn until the AI turn | 1473 (6) | 1334 (47) | 1190 (7) | **1022** (10) |
| median, min-max | 1473, 1465-1480 | 1316, 1308-1430 | 1188, 1180-1199 | 1019, 1011-1038 |
| of it the save | 780 | 801 | 436 | 439 |
| the wait less the save | 692 | 533 | 754 | 583 |
| the whole End Turn | 12085 (255) | 11849 (113) | 12130 (394) | 11862 (318) |

| paired difference over the 6 jobs | wait, ms (99 %) | wait less the save, ms (99 %) | whole End Turn, ms (99 %) | word by 5.3.4 |
|---|---|---|---|---|
| R5 with the background save, s - r | **-168** (-181 .. -155) | -171 (-179 .. -163) | -268 (-1139 .. +603) | **worth its key, grade A** |
| R5 with the stock save, q - p | **-139** (-223 .. -54) | -159 (-169 .. -149) | -236 (-507 .. +36) | **worth its key, grade A** |
| the background save, r - p | -283 (-296 .. -269) | | | (5641's) |

- **Why**: both `Update`s of the window are begun by a quick tick instead of the EXE's own tick; the trace counts 152 (q) and 150 ms (s) of tick time an End Turn that was left when they began. That is nearly all of the gain; the other 10 to 20 ms are not divided. The saves are as long with R5 as without
  (s - r: +3 ms), and the gains of R5 and of the background save add up (no interaction shown: -30 ms, 99 % -118 .. +58).
- **The wide interval of q - p** comes from one launch (job 5, q): its stock saves took 898 ms on average instead of 780. It stays in, as the rule says; less the save the six differences lie close together.
- **The whole End Turn is not shown to be shorter**: about 12 s, and it scatters by 0.1 to 0.4 s, more than the gain. Nothing points to it being longer.
- **The longer window is not worth having**: 0 ms were gained after 350 ms, no `Update` came there, no limit (60 `Update`s, 10 s) was met in 60 windows. **Recommendation: the value `on` (350 ms), not `until`**: it touches less. `on` itself was not run here; with no `Update` after 350 ms the two do the same on this save `[C from the
  trace]`, and 5664 measured `on` at -160 ms (grade B, 5.2.3).
- **Together**, R5 and the background save take the wait from 1.47 to 1.02 s. **No default changes without the owner's OK.**
- **Not proven**: another save, map size or machine; a turn in which an `Update` falls after 350 ms; a player's End Turn by the mouse; forecasts during a window (5.3.12); multiplayer (R5 is off there).

## 6. Not verified

- (2026-12-18, after 5.2.3; corrected 2026-12-19: R5 is grade A, with the background autosave too, and the units were looked at, 5.3.10, 5.3.13, 5.3.15) G21 windowed is grade B. For both: one save, one machine, turns ended by the harness, not by the mouse. G21 was not run on a
  save with many long tactical searches. The 0.57 s of the wait that are neither save nor R5's ticks are not divided.
- Seen live on 2026-12-18 (was: not yet seen): that `VP64_TURN_BUDGET=1` writes `budget-proxy.tsv` with turn boundaries
  in the installed 0.1b9 layout with main's server and proxy (built for it in epic 0437, 2026-11-16, last used on the
  S4 client then) `[I]`; that the environment reaches the server on oldpc's `tb1-551` launch route (5.2 says `[C]` from
  the code; the counters file is the live proof, and the job voids the launch without it); that `turns.end_turn`'s
  `CONTROL_FORCEENDTURN` opens R5's window as the End Turn button does (the same DLL call, `[C]`).
- The largest single EXE lock wait is not measurable without a code change (the proxy sums each method's time); 5664
  reads the worst turn's lock seconds instead.
- The windowed starvation of 2.3 is inferred from the lock's design; 5.2.3 looked for it and did not see it.
- The 1.5 ms per `Sleep(1)` of 5.1 is derived from the turn-time difference and the counters, not timed per call; no
  sampled profile of the H551 turns was taken.
- The counters files are rewritten at most once a second and the server ends by `TerminateProcess` (2.2); the two arms'
  equal totals (5,184) suggest no write was lost, but a lost last second would not show in the totals `[I]`.

## 7. Commands `[C]`

Ticket 5664 (worktree root of `task-5664`; 5.2's windowed job; scripts with CRLF from a fresh checkout need a
`tr -d '\r'` copy first). Inputs (no desk place, 12 s): `W=C:/c5-64bit-work/5664 bash server/evidence/5664/gap5664.sh
inputs`. The GAP (one light GAP after `python -I tools/queue/desk_slots.py --kind GAP --who impl-5664 --account B
--plain` exits 0; about 10-15 min): `W=C:/c5-64bit-work/5664 bash server/evidence/5664/gap5664.sh native server swap
mset tests` (log `$W/gap/gap.log`, `STEP name rc s`; the last mset line names mset.txt's SHA-256). Offline checks (seconds):
`python -I -X utf8 server/evidence/5664/test_job5664.py`, `python -I -X utf8 server/evidence/5664/an5664.py
--self-test`. The series on a TB_GRANT for oldpc, two jobs to a look (5.2.1; commit and push first; about 4-4.5 h):
```
HARD_END="<YYYY-MM-DD HH:MM>" TB_GRANT=<grant post> ORDERS="abc cab" OUT=F:/c5-64bit-work/5664/series2 \
  SAVE=C5664-HUGE_0350 SAVEFILE=C:/c5-64bit-work/5664/inputs/C5664-HUGE_0350.Civ5Save \
  INSTALLER=C:/c5-64bit-work/5664/inputs/VP64-Patch-0.1b9-for-VP5.5.1.exe \
  INSTALLER_SHA=8d452f03a022a8924e7f5ec46b475a57709a55280bb9e0a25e7bd1add85738fa MSET=C:/c5-64bit-work/5664/mset/m \
  DESK_SLOTS=<main checkout>/tools/queue/desk_slots.py bash server/evidence/5664/series5664.sh
... N0=2 ORDERS="bca acb", then N0=4 ORDERS="bac cba", each after its look (5.2.1); all else the same     # resume: N0=<jobs done>
python -I -X utf8 server/evidence/5664/an5664.py F:/c5-64bit-work/5664/series2/<job> ... --json <F> --tsv <T>
```
series5664.sh exits: 0 all ended, fetched and checked; 2 a file missing or a hash wrong; 3 a void or missing arm; 5 a
submit failed; 6 a job not rc 0; 8 owner plays; 9 the stop file `OUT/STOP`; 10 oldpc under 6 GB free commit; 11 RTSS
open on oldpc; 12 the next job would end after HARD_END.

Worktree root of `task-5642`: `bash server/evidence/5642/gap_5642.sh` (desk GAP: fast DLL + proxy),
`bash server/evidence/5642/lto_5642.sh` (desk SLOT/LTO: release-pgo), `bash server/evidence/5642/d24_5642.sh on`
(desk SLOT: D24), `python -I -X utf8 server/evidence/5642/counters_5642.py <dir>`, `bash
server/evidence/5642/privacy_5642.sh`, `bash server/evidence/5642/push_5642.sh`. Pacing unit: `python -I
perf/quietlock/quietlock.py run --light --who <t> --what pacing -- python -I -X utf8 proxy/tools/test_proxy_rt.py
--build <any> --scratch <dir> --only-offline pacing [--asan]` (seconds).

Ticket 5650 (worktree root of `task-5650`; the job of 5.1): `bash server/evidence/5650/oldpc_go.sh <grant> "<name>" 45
-- --save H551-T200.Civ5Save --runs 12` (memprobe, status, RTSS, push, then `tb5650.py submit`), then `bash
server/evidence/5650/analyze_5650.sh <job id> off` (fetch into `C:/c5-64bit-work/5650/`, evidence into
`server/evidence/5650/oldpc-<last 4>`). TRAP (2026-12-16 22:00-22:18 `[L]`): with F: saturated (360 % disk time, 0.2 s a
read) `tb.py submit` hashed the 7,095-file game folder on F: at about 1 MB a minute and sat in "submitting" for 10 min
(twice); the sources in `server/evidence/5650/inputs.json` now point at 5630's C: copies (same SHA-256 and folder
digest), and a stalled submit's reservation is released with `tbclient.host_submit(cfg, tr, "release", cfg["root"],
<job id>)` after ending one's own `tb.py`.

Ticket 5793 (worktree root of `task-5793-b`; the series of 5.3): `W=F:/c5-64bit-work/5793 bash perf/evidence/5793/gap5793.sh inputs` (no desk place), then
in a desk GAP `... gap5793.sh native tests dupcap server mset ses rt` (about 16 min; `tests` is the pacing unit with 11 mutants and ASan and `test_5793.py`). On a
TB_GRANT for oldpc, after a commit and a push (the copy's whole list before and after with `server/evidence/5664/list5664.py`, lists in `$W/lists`):
```
export TB_GRANT=<post> HARD_END="<YYYY-MM-DD HH:MM>" SAVE=C5664-HUGE_0350 SAVEFILE=F:/c5-64bit-work/5793/inputs/C5664-HUGE_0350.Civ5Save
export INSTALLER=F:/c5-64bit-work/5793/inputs/VP64-Patch-0.1b9-for-VP5.5.1.exe MSET=F:/c5-64bit-work/5793/mset/m
export INSTALLER_SHA=8d452f03a022a8924e7f5ec46b475a57709a55280bb9e0a25e7bd1add85738fa DESK_SLOTS=<main checkout>/tools/queue/desk_slots.py
LOOK=1 DUPCAP=F:/c5-64bit-work/5793/cap/dupcap.exe JOBMIN=30 OUT=F:/c5-64bit-work/5793/look bash perf/evidence/5793/series5793.sh   # 5.3.5, first
python -I -X utf8 perf/evidence/5793/look5793.py --compare F:/c5-64bit-work/5793/look/<job>                        # a fault stops the series
ORDERS="pqsr rsqp qrps sprq pqsr rsqp" OUT=F:/c5-64bit-work/5793/series bash perf/evidence/5793/series5793.sh           # exits: its header
python -I -X utf8 perf/evidence/5793/an5793.py --load F:/c5-64bit-work/5793/series/load.txt <the job folders> --tsv <T>  # after six jobs only
```
The same, one command a step, with those names in `F:/c5-64bit-work/5793/env5793.sh` (commit and push first; the steps refuse otherwise):
```
bash perf/evidence/5793/go5793.sh list <grant>                                # the copy's whole list, 2 min
bash perf/evidence/5793/go5793.sh look <grant> "<YYYY-MM-DD HH:MM>"           # about 30 min; then: judge <job folder> m u, and sheet5793.py
bash perf/evidence/5793/go5793.sh control <grant> "<YYYY-MM-DD HH:MM>"        # 5.3.12, 49 min and 5 min of fetch; then: verdict <job folder>
bash perf/evidence/5793/go5793.sh series <grant> "<YYYY-MM-DD HH:MM>"         # six jobs; resume with N0= and ORDERS=
bash perf/evidence/5793/go5793.sh judge <job folder> p q ; ... judge <job folder> r s
bash perf/evidence/5793/go5793.sh back <grant>                                # the copy put back and compared, 2 min
... tb.py submit --headed ... perf/evidence/5793/recover5793.py --from-job <job> --pid <game>   # a game a job left (exit 6): its docstring
```
