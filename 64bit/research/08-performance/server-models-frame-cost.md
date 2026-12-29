# What the server's cities, landmarks and farm fields cost per frame (ticket 5622, from 2026-12-17)

**The report** (relayed by the owner, 2026-12-15; a player advising another player, Proton on Linux). With
`[Renderer] ServerCities`, `ServerLandmarks` and `ServerFarmFields` set to 0, "everything else related to 64 bit" at the
defaults, the player saw about +40 % frame rate over the default 64-bit setup and about +20 % over plain 32-bit.
Releases ship all three at 1 (`tools/release/releases/Release-5.5.1.json`; D230/D231, D375). No logs, no save, no GPU
named. Not measured by us before this ticket.

Confidence marks: `[C]` read in the code at main 2af230131 (2026-12-17); `[L]` measured live; `[I]` inferred, with what would
confirm it.

**State (2026-12-17 19:05 EST), Phase 1 done on Windows, grade A on two machines (3.2-3.4).**
- All three keys at 0, against the release, while the camera moves: **+37 %** on oldpc (Large T200), equal to stock
  there, and **+14 %** on the laptop (huge T350).
- ServerFarmFields costs nothing measurable.
- The cost is the model tap: the capture on the EXE side, about 1.0 ms a present, and on the server side the models
  stage plus a wake delay, about 1.8-1.9 ms a present. It is fixed in ms, so its share depends on the machine.
- Proton itself is not measured (4). Where a fix can cut is in 5.

## 1. What each key switches (the code)

- **ServerCities / ServerLandmarks = 1** `[C: proxy/src/proxy_shell.cpp OneModelLine, ModelLines]`. The proxy writes
  `render_cities=1` / `render_landmarks=1` into server.cfg, and logs `shell: [Renderer] ServerCities = 1: server.cfg gets
  render_cities=1 ...`. The server's model module then reads the compositor's model tap, publishes its identity set and
  sets the mode word's bits. The compositor drops the EXE's **colour-pass** draws of those models and the server draws
  them from the records (frame-rate-phase2.md 4.5.3). The EXE's **shadow-pass** draws of the same models stay
  (ShadowRaw/ShadowBlur feed the server's terrain). So with a key at 1 the EXE still issues the shadow draws, the
  compositor records each tapped colour draw (its constants and instance data), and the server draws the model a second
  time in its own pass.
- **Both at 0** `[C: shell/composite/unit_filter.cpp, the latch at the end of the present (g_mDropBits, g_mTapBits,
  g_mActive)]`. The mode word has neither bit and the server wants none, so `drop | want` is 0 and the tap is not active:
  no record is taken and no constant-buffer map is staged or forwarded for it. The EXE draws the models itself, and the
  server's models stage has nothing to draw. One key at 0 leaves the other class tapped.
- **ServerFarmFields = 1** `[C: proxy_shell.cpp FarmLines; shell/composite/farm_guard.h]`. server.cfg gets
  `render_farmfields=1` and `render_farmfields_keep_tap=0`; `VPSHELL_FARM_BUILDER=0` goes into the EXE's environment,
  so the compositor's farm guard never calls the EXE's farm builder. The server lays out its own farm fields and tracks
  (terrain scene, `srv_farmfields.h`), and the EXE places each farm building at the server's points (0655). At 0 the EXE
  builds its fields and the decal tap's farm records are drawn as tapped. At 1 this is the mitigation of the farm-field
  double free K1 (known-crash-causes.md). So ServerFarmFields = 0 is not a setting to recommend to players, whatever it
  costs.

**Why Proton can pay more** `[I, from proton-dxvk-frame-rate.md and frame-rate-phase2.md 4.5.3]`:
- Under Wine, every direct map counts as write-combined (0943), so the capture reads mapped memory with streaming loads.
- With `ModelCaptureStaging = 1` (the default since D340), every `WRITE_DISCARD` constant-buffer map that a tapped draw
  reads takes the staged route under Wine. The EXE writes a staging copy, `Unmap` copies it over the driver's pointer,
  and the record copies the staging.
- On fork #18's machine the capture was the whole frame before 0943 (34 ms a present). That cost exists only while the
  tap is active, and turning both model keys off ends it.
- What would confirm it: a Proton run folder with both keys at 1, with `shell_composite.log`'s `modelfilter 1s:` lines
  (the `copy_ms`, `fwd_ms`, `direct_ms` and `map_cb_staged` fields).

## 2. Method (written 2026-12-17, before any run)

- **Build**: the released 0.1b9 installer for VP 5.5.1 (`VP64-Patch-0.1b9-for-VP5.5.1.exe`, SHA-256 `8d452f03...`), laid
  silently and removed for each launch by job5522's steps. The player's 32-bit DLL is VP 5.5.1's own.
- **Arms** (`perf/evidence/5622/job5622.py`; letter -> folder). Each arm edits only the instance's own
  `VP64Options.ini` (kept, edited, put back and checked by SHA-256 before the removal):
  - s -> stock: no patch.
  - h -> h1: the release as installed.
  - c -> c0: ServerCities = 0.
  - l -> l0: ServerLandmarks = 0.
  - f -> f0: ServerFarmFields = 0.
  - a -> a0: all three at 0, the player's setting.
  - Phase 2: w -> w1 and v -> v0 are h and a with the compositor's TEST ONLY `model_direct_wine=1`. That is the Wine
    capture route on Windows: it reproduces the route's code, not Proton's memory speeds.
- **Arm check**: each product launch must show its keys in its own run folder: vpproxy.log's `options: [Renderer] <key>
  = <v>` for all three, server.cfg's `render_*` lines present exactly for the keys at 1, and the Wine line for w and v.
  Otherwise the launch is void and the series stops.
- **Saves**: `C5622-HUGE_0350` = Release-5.5-HUGE_0350 (`87fbdfec...`, turn 350; the late-game Huge save) and
  `C5622-LARGE-T200` = HI-KIT-MEDIEVAL-LARGE-55-T200 (`699e9bde...`; the mid-game save). This departs from the ticket:
  it is a Large map, not a Standard one, because it is the mid-game save the camera-move tools are calibrated on (5226,
  5522), and the only VP 5.5 Standard save at hand is at turn 19.
- **Workload**: job5522's camera-move measure (perf/evidence/0904/meas0904.py: 16 auto unit cycle pans and 16 drags of
  the same vector, one far jump), the lockstep CSV and `render_pass_long_ms=8`. The game is uncapped, 1920x1080, VSync
  off.
- **Series**: one quiet headed testbed job at a time per machine, 3 launches a job, 6 rounds of the 6 arms with the order
  rotated (`ORDERS="hac lfs fls cah ash flc clf hsa lhs acf sfa lhc"`). The laptop runs the huge save and oldpc the
  Large one. Per PERFORMANCE.md this gives grade A inside each machine's set; arms are never compared across machines.
- **Measures**:
  - The frame rate: an5522.py F1 (the camera-step interval while moving, p50/p95/p99 and the 1 % low) and F2 (world
    updates a second inside the pans), Welch and job-paired against h1.
  - Where the time goes: `perf/evidence/5622/cost5622.py`, per launch inside the move window. Server side: from
    render.log `pass 1s:` (passes a second, busy ms a second, each stage's ms a second: models, terrain, forest, units,
    draw, ...). Compositor side: from `modelfilter 1s:` (the capture's hash/copy/fwd/direct/tail/draw/publish/place/merge
    ms a second, and the counts a second of tapped and dropped draws and staged maps).
  - The per-present split: split5532.py (S = the server's chain, E = the EXE's own work, and the stages' counterfactual
    gains).

## 3. Results

### 3.1 The smoke jobs (one launch an arm: an indication, not a result) `[L, 2026-12-17]`

Jobs `20261217-130703-a880` (laptop, huge, arms h, a, c) and `20261217-130622-9b29` (oldpc, Large T200, arms h, a,
c). Every arm check passed, and each VP64Options.ini was put back by hash. The laptop job ran with foreign cores 0.326,
which tb marks `undisturbed=False`. Means of the seconds inside the camera-move window, from `cost5622.py`:

| measure (a second of camera movement) | laptop huge h1 | a0 | c0 | oldpc Large h1 | a0 | c0 |
|---|---|---|---|---|---|---|
| server passes (frames the server drew) | 139.8 | 155.2 | 140.0 | 280.0 | 365.8 | 291.2 |
| server busy ms | 842 | 689 | 836 | 849 | 776 | 846 |
| server models stage ms | 73.3 | 0.0 | 50.8 | 88.3 | 0.0 | 66.6 |
| server terrain stage ms | 93.7 | 103.5 | 95.5 | 67.7 | 88.1 | 70.5 |
| compositor capture ms (sum of its timers) | 186.2 | 1.4 | 132.0 | 319.8 | 1.9 | 262.4 |
| of it: copy / draw / publish / merge | 46.6 / 53.9 / 27.1 / 13.9 | 0 | 25.5 / 49.6 / 24.1 / 11.1 | 53.7 / 105.9 / 72.5 / 24.3 | 0 | 34.6 / 99.5 / 67.9 / 21.1 |
| tapped draws | 14,325 | 0 | 11,024 | 65,636 | 0 | 56,515 |
| of them dropped: cities / landmarks | 3,211 / 11,101 | 0 / 0 | 0 / 11,014 | 11,307 / 54,115 | 0 / 0 | 0 / 56,295 |

What this indicates (n = 1 per arm; grade C until the series ends):
- **With both model keys at 0 the capture is gone** (cap 1-2 ms a second, the decal and unit taps' share). That
  confirms section 1 `[L]`. The server's models stage goes to 0, and the server draws +11 % (laptop) and +31 % (oldpc)
  more frames a second while moving.
- **Landmarks carry most of the cost.** They are about 78-83 % of the tapped draws. ServerCities = 0 alone removes 29 %
  (laptop) and 18 % (oldpc) of the capture time and 25-31 % of the models stage, and it moved the frame rate by +0 %
  and +4 %. ServerLandmarks = 0 alone runs in the series' later jobs (arm l).
- The capture's timers run on the EXE's threads. Some run on its deferred contexts' worker threads (draw, copy), so
  their sum is not all on the frame's critical path `[I]`. split5532's E (the EXE's own work per present) will say
  how much of it is.
- The terrain stage takes longer with a0. That is expected: more frames means more terrain passes. It is per second,
  not per frame.

### 3.2 oldpc, Large T200: the series, grade A `[L, 2026-12-17 13:06-18:24 EST]`

oldpc (i7-6700K, RTX 2080), instance tb1-551, 0.1b9 VP 5.5.1 (`8d452f03...`), save C5622-LARGE-T200 (`699e9bde...`),
1920x1080 uncapped, VSync off. 12 jobs (`20261217-130622-9b29` to `-175757-8049`), 6 launches an arm, interleaved,
one job at a time, every arm check ok, every file back by hash. tb marks every job `undisturbed=False` (foreign cores
0.25-0.28). The cause is oldpc's standing Defender + svchost load, about 0.10 core each and even across arms
(load5588.py), so no job is left out and the table with only undisturbed jobs is empty. The analysis outputs are in
`F:/c5-64bit-work/5622/an/` (anL, costL, splitL).

**Frame rate while the camera moves** (an5522 `## move`: 16 auto pans + 16 drags a launch; n = 6 a launch; arm - h1
with the Welch 95 % interval):

| arm | world updates a second (F2) | arm - h1 | % | present interval p50 ms (F1p) | 1 % low fps (F1) |
|---|---|---|---|---|---|
| h1 release (all three 1) | 132.5 | | | 7.45 | 80.1 |
| c0 ServerCities 0 | 141.5 | +9.0 [5.9, 12.1] | +6.8 % | 7.00 (-0.45 [-0.67, -0.24]) | 83.3 (ns) |
| l0 ServerLandmarks 0 | 154.6 | +22.1 [18.4, 25.7] | +16.7 % | 6.37 (-1.08 [-1.29, -0.87]) | 90.3 (+10.1 [-0.5, 20.8]) |
| f0 ServerFarmFields 0 | 133.4 | +0.8 [-2.2, 3.8] | ns | 7.39 (ns) | 72.6 (ns) |
| a0 all three 0 | 181.7 | +49.2 [46.1, 52.2] | **+37.1 %** | 5.45 (-2.00 [-2.21, -1.79]) | 108.1 (+27.9 [23.0, 32.9]) |
| stock (32-bit, no patch) | 182.7 | +50.1 [46.9, 53.4] | +37.8 % | - | 116.3 (+36.1 [26.1, 46.2]) |

Smallest detectable difference of F2: about 4.2 world updates a second. For stock, F2 is its own EXE frames (an5522: F2 = F1).

- **The report reproduces on Windows on this machine**: all three keys at 0 gives +37 % frame rate over the release
  (the player: about +40 %). It does **not** beat stock here: a0 - stock = -1.0 world updates a second, inside the
  noise. The player's +20 % over 32-bit is not seen on oldpc.
- **ServerFarmFields costs nothing measurable** (+0.6 %, ns), so it is no part of the gain. Keep it at 1: it is the
  fix of crash K1.
- **c0 + l0 (+31.1) is less than a0 (+49.2)**: part of the cost is fixed while either model key is on (below).

**Where the time goes, per present** (split5532 over the exact presents in the pans, ms; n = 6):

| arm | E (the EXE's work) | S (the server's chain) | of S: wake | of S: pass | max(S, E) |
|---|---|---|---|---|---|
| h1 | 5.29 | 6.15 | 0.81 | 5.34 | 6.23 |
| c0 - h1 | -0.05 (ns) | -0.38 [-0.56, -0.20] | -0.10 (ns) | -0.28 [-0.34, -0.22] | -0.35 |
| l0 - h1 | -0.11 [-0.20, -0.01] | -1.06 [-1.24, -0.87] | -0.36 [-0.53, -0.19] | -0.69 [-0.75, -0.64] | -0.81 |
| f0 - h1 | ns | ns | ns | ns | ns |
| a0 - h1 | **-1.00 [-1.05, -0.94]** | **-1.79 [-1.96, -1.61]** | **-0.80 [-0.95, -0.65]** | **-0.99 [-1.03, -0.94]** | -1.66 [-1.82, -1.51] |

**Per second of camera movement** (cost5622, means of 6 launches):
- The compositor's model capture costs **272 ms of thread time a second** at the release defaults: copy 55, draw 103,
  publish 71, merge 24, place 14 and 5 more, for 63,800 tapped draws a second. *(Corrected 2026-12-20, 5708: it said 317;
  cost5622's sum counted the copy's parts forward, tail and direct twice. The same in c0's and l0's differences below and in 3.3.)*
- c0 removes 56 ms [48, 64] of it and l0 41 ms [33, 49]. a0 removes all of it (1.9 ms remain: the unit and decal taps).
- The server's models stage takes 86 ms a second, 0.31 ms a pass, and 0 in a0.
- In a0 every other server stage grows by about a third (draw +31, terrain +23, units +94 ms a second), because the
  server draws 33 % more passes a second (365 against 275). The work per pass is unchanged.

**What the cost is** `[L for the sizes; I for the reading]`:
1. **The EXE side (E, about 1.0 ms a present)** is the tap: it records every tapped draw's constants and instance rows,
   copies the mapped buffers, publishes the frame's records and merges the deferred lists. It runs while either model
   key is on. One key at 0 removes that class's records, but the per-frame work stays: E falls by 0.05-0.11 ms.
2. **The server side (S, about 1.8 ms a present)** has two parts:
   - The pass, 1.0 ms a present. Of that, the models stage (the server drawing the cities and landmarks again from the
     records) is about 0.6 ms: 0.31 ms a pass, about two passes a present. The rest is spread over the other stages
     `[I]`.
   - A **wake delay of 0.8 ms** that goes away with the tap. While the model tap is live, the server's pass starts
     later after the camera publish. *(Corrected 2026-12-17 by 5708, 6.1 `[C]`+`[L]`: the camera's pass waits for the
     prepare pass's model accept on the render thread, not for the model publication; replaced "[I: the pass waits for the
     frame's model publication ...]".)*
3. The present waits on S (S > E in 89 % of presents at h1), so the server side sets the frame. Turning the models off
   cuts both sides, and max(S, E) falls 1.66 ms: from about 7.4 to 5.5 ms a present, which is the +37 %.

### 3.3 laptop, huge T350: the series, grade A `[L, 2026-12-17 13:08-18:59 EST]`

The laptop (i7-7700HQ, Quadro P3000), instance tb1-551, the same build and settings, save C5622-HUGE_0350
(`87fbdfec...`, turn 350). 12 jobs (`20261217-130703-a880` to `-183209-8faf`), 6 launches an arm, every arm check ok,
every file back by hash. tb marks every job `undisturbed=False` (foreign cores 0.30-0.39, the same in every job).
Outputs are in `F:/c5-64bit-work/5622/an/` (anH, costH, splitH).

| arm | world updates a second (F2) | arm - h1 | % | present interval p50 ms (F1p) | 1 % low fps (F1) |
|---|---|---|---|---|---|
| h1 release | 65.2 | | | 15.29 | 29.8 |
| c0 ServerCities 0 | 66.6 | +1.3 [-1.2, 3.8] | ns | 15.03 (ns) | 30.9 (ns) |
| l0 ServerLandmarks 0 | 69.8 | +4.6 [2.0, 7.2] | +7.0 % | 14.34 (-0.95 [-1.49, -0.40]) | 32.4 (+2.6 [0.1, 5.0]) |
| f0 ServerFarmFields 0 | 66.4 | +1.2 [-1.3, 3.8] | ns | 15.12 (ns) | 31.0 (ns) |
| a0 all three 0 | 74.2 | +8.9 [6.1, 11.8] | **+13.7 %** | 13.49 (-1.81 [-2.40, -1.21]) | 34.3 (+4.5 [2.1, 6.8]) |
| stock | 71.5 | +6.3 [3.6, 9.0] | +9.6 % | - | 34.8 (+5.0 [2.4, 7.6]) |

Smallest detectable difference of F2: about 3.5-4.0 world updates a second.

Per present (split5532, ms):

| | E | S | wake | pass | max(S, E) |
|---|---|---|---|---|---|
| h1 | 9.54 | 10.94 | 0.34 | 10.59 | 11.36 |
| a0 - h1 | -0.97 [-1.39, -0.55] | -1.87 [-2.24, -1.50] | -0.32 [-0.45, -0.19] | -1.55 [-1.87, -1.23] | -1.76 [-2.17, -1.35] |
| l0 - h1 | ns | -1.20 [-1.57, -0.83] | -0.31 | -0.89 | -1.02 |
| c0 - h1 | ns | -0.41 [-0.77, -0.06] | -0.21 | ns | -0.40 |

Per second (cost5622): capture 151 ms a second at h1 (it said 184, see 3.2's correction) (13,700 tapped draws a second), gone in a0. The models stage is
69 ms a second (0.51 ms a pass), and 0 in a0.

- **The same costs in ms as on oldpc** (E -1.0, S -1.9, max(S, E) -1.8 ms a present), but on a frame twice as long
  (11.4 ms against 6.2), so the gain in percent is about a third of oldpc's: +14 % against +37 %. The share of the frame
  that the models take is what varies between machines.
- **Here a0 is above stock** (74.2 against 71.5 world updates a second, about +4 %; not tested as its own pair). The
  release is 9 % below stock on this machine and save, against 27 % on oldpc Large.
- ServerFarmFields: ns again.

### 3.4 Summary across both machines (grade A each, never pooled)

| | oldpc Large T200 | laptop huge T350 |
|---|---|---|
| release against stock, moving | -27 % | -9 % |
| all three keys at 0, against the release | **+37 %** | **+14 %** |
| ServerLandmarks 0 alone | +17 % | +7 % |
| ServerCities 0 alone | +7 % | ns |
| ServerFarmFields 0 alone | ns | ns |
| a0 against stock | about equal | about +4 % |
| ms a present saved by a0: E / S / max(S, E) | 1.00 / 1.79 / 1.66 | 0.97 / 1.87 / 1.76 |

The player's "+40 % over the default 64-bit" is reproduced on Windows on a fast GPU (oldpc). Their "+20 % over 32-bit"
is not reproduced on Windows (oldpc about 0 %, laptop about +4 %). Its Proton part is open (section 4).

## 4. Proton

No Linux or Proton machine is reachable by the project (proton-dxvk-frame-rate.md: "there is no Linux machine here").
So the Proton numbers are **not measured**. What carries over `[I]`:
- The mechanism is the same: the tap is on while either model key is 1, and it is off with both at 0.
- Under Wine the capture takes the streaming read and staged-map route (0943, D340). On fork #18's AMD/DXVK machine
  that route still cost several ms a present after 0943. So the EXE-side share (1.0 ms a present on oldpc) is likely
  larger there, and the same keys at 0 likely gain more.
- The player's +40 % over the release fits the oldpc result (+37 %). The player's +20 % over 32-bit does not appear on
  Windows (a0 = stock on oldpc). Under Proton the 32-bit game has its own DXVK costs, which we have not measured.

Not yet done:
- Phase 2 of this ticket (a new grant): the Wine-route arms w1 / v0 (h / a with `model_direct_wine=1`). They give the
  code-path cost on Windows.
- The player's pair of run folders (keys at 1 and at 0). The request text for the MC is in the 5622 ticket log.

## 5. What a fix can take (for the follow-up ticket; nothing changed in the product here)

Sizes from oldpc (3.2), per present while the camera moves. Ranked by size, all `[I]` until built and measured:
1. **The wake delay, 0.8 ms of S.** The server starts its pass later while the model tap is live. *(5708, 6.1: it waits
   for the prepare pass's model accept on the render thread.)* If it waits for the frame's model publication, it could instead start the terrain, forest and units stages at once and join the models
   records only at the models stage (the record-ahead jobs, 5554, are the pattern). This needs the models layer's
   frame/accept timing first (5538's counters).
2. **The EXE-side capture, 1.0 ms of E**: draw 103, publish 71, copy 55, merge 24 ms a second on oldpc. E is under S
   today (S > E in 89 % of presents), so a cut here pays only after item 1. Under Proton it may be the larger part.
3. **The models stage, about 0.6 ms of the pass.** The server draws the landmarks and cities a second time. Landmarks
   are most of the tapped draws (ServerLandmarks = 0 removes 60 % of them) and carry most of it (l0 -0.69 ms of pass against c0 -0.28).
4. **ServerFarmFields: nothing to take** (ns on both machines; it fixes crash K1).

A player-facing note, until a fix lands `[I]`: ServerCities and ServerLandmarks at 0 give the stock EXE's drawing of
those models, i.e. stock's look and stock's speed. The keys' reasons for being 1 (D230/D231 and the city-renderer
epic) are listed in city-renderer.md and landmark-renderer.md; whether either is a fix of a stock fault that 0
brings back is not checked here. ServerFarmFields stays at 1.

## 6. Phase 2 (ticket 5708, from 2026-12-17): the wake delay's cause, and the change

### 6.1 The wake delay is the prepare pass's model accept `[C]` + `[L]` (2026-12-17, impl-5708)

**The code** `[C: main 21e05c713, server/src/render/srv_render_host.cpp Loop, TakeInputs, PollScene; srv_render_scene.cpp
Scene::poll; landmarks/srv_models_scene.cpp poll; shell/composite/shell_composite.cpp LkTapsDone, LkWritePublish]`:
- split5532's `wake` is `srv_wake_qpc - srv_cam_pub_qpc`. `srv_wake_qpc` is the `now` at the top of the render loop's
  pass that drew the camera (DrawFrame's `wakeQpc`). So "wake" is the time from the camera's publish to the start of the
  pass that draws it, not only the thread's wake-up. When the render thread is busy at the publish, the wake holds the rest
  of that work.
- The compositor sets `<base>.Tap` once every tap of a Present is written; with the model tap live that is after the
  model publication's worker has written the frame (ticket 0876: `UnitFilter_TapsDone`, `LkTapsDone`). The next camera's
  publish (`LkWritePublish`, at UpdateViews) comes later, after a join of that worker.
- The server's loop wakes on `<base>.Tap` and runs a **prepare pass** (ticket 0713): `TakeInputs(prepare)` = the feed's
  drain and `PollScene` (every tap's poll). The model module's poll is one of them (`Scene::poll`, step `models`): the
  model tap reader's poll, the layer's **accept** of the new frame (read, resolve, CPU resolve, the store's sightings and
  missed checks), the geometry poll, the identity set's publication and the mode bits. A camera published while that pass
  runs waits for its end: the loop has one thread, and the camera's pass then goes straight to decide (`cam_hits`).
- With both model keys at 0 the module has nothing to poll, the prepare pass takes 0.03-0.08 ms, and the wake is the
  thread's wake-up only (0.012 ms on oldpc, 0.025 on the laptop).

**The counters** (`perf/evidence/5708/wake5708.py` over 5622's fetched jobs, the move window of cost5622; per launch, n = 6
an arm; `[L]`, the data of 3.2 and 3.3; output `C:/c5-64bit-work/5708/wakeL.tsv`, `wakeH.tsv`, not kept):

| a second of camera movement (means of launches) | oldpc h1 | oldpc a0 | laptop h1 | laptop a0 |
|---|---|---|---|---|
| wake mean / p50 / p90, ms | 0.78 / 0.80 / 1.37 | 0.012 / 0.012 / 0.015 | 0.24 / 0.017 / 0.61 | 0.025 / 0.015 / 0.051 |
| share of presents with wake > 0.25 ms | 83 % | 0 % | 17 % | 0.1 % |
| gap: the camera's publish - the present before, p50 ms | 0.93 | 0.84 | 3.07 | 3.12 |
| prepare passes a second / camera passes that found the tap prepared (cam_hits) | 106 / 137 | 182 / 182 | 67 / 67 | 75 / 75 |
| model accepts in the polls a second ("models accepts: poll n") | 137 | 0 | 67 | 0 |
| ms an accept (read, resolve, cpu, rest; rest holds missed and sight) | 0.89 | - | 1.53 | - |
| the prepare stage, ms a prepare pass | 1.12 | 0.026 | 2.22 | 0.079 |
| the polls stage of camera passes, ms a second | 42 | 0.6 | 0.85 | 0.97 |

- **One accept per drawn camera.** On both machines the accepts a second equal the camera passes a second. On oldpc 31 of
  the 137 a second ran in a camera pass itself (woken by the tap with the camera already set: the polls stage, 42 ms a
  second, 1.35 ms each), the rest in a prepare pass before it.
- **The wake follows the prepare pass one for one.** Across the 18 oldpc launches of h1, c0 and l0 the launch's mean wake
  against its prepare stage per prepare pass: slope 1.12, intercept -0.49 ms, r = 0.978. On the laptop (6 h1 launches):
  slope 0.37, r = 0.986. c0 and l0 shorten the accept (0.70 and 0.51 ms) and the wake with it (0.64 and 0.35 ms).
- **Why the machines differ.** On oldpc the EXE publishes the next camera 0.93 ms after its present, before the prepare
  pass (1.12 ms) has ended, so 83 % of the cameras wait for it. On the laptop the gap is 3.07 ms and the pass (2.2 ms)
  mostly ends first: only the 17 % of cameras whose prepare pass ran late wait. So the wake is 0.8 ms on oldpc and 0.24 ms
  on the laptop (3.2 and 3.3 measured 0.81 and 0.34 by split5532).
- Not a cause: the thread's wake-up itself (0.012-0.025 ms), the model publication's join in the compositor
  (pub_join 4.2 ms a second on oldpc), and beginFrame's pairing wait (the accepts in beginFrame are 0: `frame n=0`).

So section 5's reading 1 is confirmed in form, with one correction: the pass does not wait for the frame's model
publication as such; it waits for the **server's own accept of that publication**, which runs on the render thread in the
prepare pass (or in the camera pass's polls).

### 6.2 The change: the model poll as a frame job (lever 1; branch task-5708, written 2026-12-17) `[C]`

What changed (server only; the EXE side and the compositor are untouched):
- `server/src/render/srv_models_poll_job.h` (new, no D3D): one frame-job slot of the scene's pool for the model module's
  poll, its log collector (W8: the module's RNote / RLog lines inside the job are written after the join, in order) and its
  counters (`models job 1s:` in render.log: forks, joins, worker / inline runs, failures, changed, the render thread's wait
  at the joins and the job's own ms, the joins by site).
- `Scene::poll` (srv_render_scene.cpp), the models step: inline as before unless the host allowed a job for this poll; then
  `poll(qpc)` (and, in a prepare pass whose loop calls idle next, the module's library preparation `idle(budget)` with the
  budget the loop would give) is forked on the pool with one clock value (R1), and the render thread goes on.
- The host (`TakeInputs`, srv_render_host.cpp) allows it for the polls of a prepare pass and of a pass with a camera
  waiting (`kSiteCamPoll`, or `cameraPending()`), never with a recorder; key `render_models_poll_job = auto | 0 | 1`
  (absent = auto = 1); with 0 pool workers (`render_frame_jobs=0`, or a 2-core machine's auto) nothing is forked.
- **Joins.** Every render-thread call into the module goes through `Scene::modelsJoined(site)` / `joinModelsJob`, so no
  thread enters the module while the job owns it. The planned join is `beginFrame` (site `begin`): the models stage of the
  camera's pass, after decide, the slot, the predraw, the draw head, the fog, the units' shadow step and the terrain. Other
  sites: `fork` (the next poll while one is still in flight: a pass that did not draw), `decide` (only for a redraw of the
  camera already drawn with nothing dirty: the poll's "changed" decides it), `line` (the 1 s lines, once a second), `idle`
  (a pass whose loop calls the module's idle outside the job), `other` (configure, device, attach, load, the recorder's
  accessor).
- **Same decisions.** The poll's "changed" sets the scene dirty at every join except `begin`, where the frame being drawn
  takes it (draw() clears m_dirty before its record point: set there, it would ask for one extra frame). A new camera is
  drawn whatever m_dirty says, so its decide does not wait. The fatal step (ModelsFatalStep, right after the poll) reads the
  failure seen at the last join while a job is in flight, so a module failure ends the server one poll later than before.
  A job that throws is rethrown at its join (the render loop ends with it, as an exception of the inline poll did).
  `resetPollSplit` while in flight is applied after the join (the log-only "polls split" models part loses the job's poll).
- **Rules of the pool** (srv_frame_jobs.h R1-R9): kept, except that the job is forked by one pass (the prepare pass) and
  joined by the next (the camera's), not inside one pass. R3 holds: joined before every use, and by releaseDevice, detach
  and the destructor (the slot is declared after the module and the pool).
- **Why the picture is the same** `[I until the pictures are compared]`: the module runs the same calls in the same order on
  one thread at a time (poll, then idle, then beginFrame and the draws), only on another thread; its outputs to the
  compositor (the identity set, the mode bits, the acks) are written before the camera's frame is handed over, as before
  (under lockstep the EXE presents only after that frame). Timing-dependent inputs (the bridge placer and RoadClearance's
  slot, both extras off by default) were already read across threads.

Expected `[I]`, from 6.1: on oldpc the camera's pass can start 0.78 ms earlier and the accept overlaps the 1.5+ ms of
render-thread work before the models stage (S -0.7 ms, max(S, E) about -0.6 ms of 6.2 ms: about +10 % frame rate while
moving, if E does not bind); on the laptop only the late 17 % gain (wake 0.24 ms: about +1-2 %, likely below the series'
detectable 5 %). Tests: models_test cases `poll_job_rules` (the class's rules with stand-in polls) and `scene_poll_job` (the
module through the job on a 2-worker pool against the same loop inline: the same end state).

### 6.3 The series: its rule (impl-5708b, 2026-12-20) `[C: the scripts and their self-tests]`; results in 6.5

Epic 5671 brought lever 1 to main (4fb80ac54) on by default, without a frame rate or a picture behind it. Added since:
- **The rule**, written before any timing: `perf/evidence/5708/RULE.md` (arms, orders, verdicts, pictures).
- **The key's own effect is measured in one build**: arms `off` and `on` differ by the server.cfg line
  `render_models_poll_job` alone; the released 0.1b9 is the third arm (the ticket's acceptance asks for it) and its
  difference holds all of main's other changes.
- **No build is needed**: 5737's test installer of main (9b6e75e0c, SHA-256 `a006ed77902b4fea...`) holds the change. A diff to
  main 37bd6318e shows nothing in the model module, the poll's job, the frame jobs or the capture (RULE.md section 1).
- **Scripts**: `job5708.py` (one job, three launches, timing then still pictures), `series5708.sh`, `check5708.py` (the orders, a
  job's wholeness; prints no timing), `judge5708.py` (the verdict), `pics5708.py` (the pictures and the server's counts).
  Dry run of the readers and the judge on 5622's oldpc jobs: h1 against a0 gives +48.6 world updates a second [42.1, 55.0] again.
- **What six pairs can show** `[I: from the launch spread of 3.2 and 3.3]`: about 3 % on oldpc, 6 % on the laptop. Lever 1's expected
  +1 to 2 % on the laptop is under that; there the series shows the wake and excludes a loss.

### 6.4 Lever 2, the plan: what the EXE-side capture costs per present and the cheapest change (impl-5708b, 2026-12-20; nothing built)

**The cost per present while the camera moves** `[L: 5622's launches, n = 6 an arm; perf/evidence/5708/cap5708.py]`:

| ms of thread time | thread `[C]` | oldpc h1 | c0 | l0 | laptop h1 | c0 | l0 |
|---|---|---|---|---|---|---|---|
| draw path (`ModelDraw`) | the recording contexts (4 and the immediate one) | 0.755 | 0.686 | 0.567 | 0.800 | 0.738 | 0.626 |
| copy at Unmap, constant buffers (`direct_ms`) | recording contexts | 0.172 | 0.001 | 0.173 | 0.322 | 0.002 | 0.335 |
| copy at Unmap, the rest (instance and palette buffers) | mostly the main thread (M1: 87 %) | 0.231 | 0.236 | 0.227 | 0.354 | 0.360 | 0.227 |
| placement, publish step, join | main thread | 0.142 | 0.108 | 0.071 | 0.154 | 0.134 | 0.105 |
| merge and publish | the publication's own worker (0876) | 0.691 | 0.614 | 0.413 | 0.620 | 0.525 | 0.373 |
| **sum** | | **1.99** | 1.65 | 1.45 | **2.25** | 1.76 | 1.67 |
| model draws seen / tapped | | 466 / 466 | 473 / 392 | 468 / 163 | 204 / 204 | 207 / 160 | 209 / 70 |
| constant-buffer maps copied | | 897 | 2 | 903 | 610 | 2 | 613 |

**Why it costs that**:
1. **Merge and publish (a third) already run beside the frame** and do not lengthen E; the joins wait 0.03 ms. Nothing to take.
2. **Two thirds of the draw path is finding out which model a draw is, not recording it** `[I: two arms' equations, the third
   checks them]`. h1 and l0 give 1.0 us a draw seen and 0.6 us a draw tapped on oldpc (2.5 and 1.4 us on the laptop); they
   predict c0 at 0.72 and 0.75 ms against 0.69 and 0.74 measured. Each draw asks D3D11 for the target, the index and vertex buffers,
   five views and their resources, looks seven identities and the key up, and gives about 15 references back `[C]`. So one key at 0
   saves little (3.2): the other key keeps the question alive for every model draw.
3. **The constant-buffer copies are nearly all for nothing.** The VS cb0 that single models (material 3) read is one small buffer the EXE maps
   for other draws too: 897 maps a present are copied on oldpc for about 25 such draws, 610 for about 17 on the laptop. At the Unmap
   nobody knows yet which draw reads it, so they cannot be skipped; but a copy is 250 bytes and takes 0.19 us (0.53 us on
   the laptop), nearly all of it bookkeeping: the buffer's entry and copy looked up by hash, two clock reads and eight
   counters shared by all recording threads `[C]`. The Map side of the same 897 calls (two D3D queries, three look-ups, three shared counters) is in no timer.
4. **On which path** `[I]`: with the capture off E falls 1.00 ms on oldpc and 0.97 on the laptop, although the EXE then draws those models itself. The main
   thread's share of the capture inside E is about 0.25-0.35 ms; so most of the recording threads' 0.93 (1.12) ms lies on E's
   path as well: one recording thread seems to carry most model draws and the main thread waits for it. A count per context would confirm it.

**What lever 2 can be worth** `[I: a model over 5622's presents, perf/evidence/5708/ecut5708.py]`. S is over E in 89 % of oldpc's moving presents (76 % on the
laptop), so E alone pays almost nothing; with lever 1 at its best S is over E in 50 % (71 %):

| E shorter by | 0.2 ms | 0.4 ms | 0.6 ms | 1.0 ms (the whole capture) |
|---|---|---|---|---|
| oldpc, before lever 1 | +0.3 % | +0.4 % | +0.6 % | +0.7 % |
| oldpc, after lever 1 | +1.3 % | +2.2 % | +2.8 % | +3.4 % |
| laptop, after lever 1 | +0.4 % | +0.7 % | +1.0 % | +1.5 % |

**The cheapest change (2a): take the bookkeeping out of the hot path.** One file, `shell/composite/unit_filter.cpp`:
- the counters of `OnMap`, `OnUnmap` and `ModelDraw` move into the context's own slot (as the draw counts `mc[]` already are) and
  are summed at the 1 s line; the clock is read for one call in 64 and scaled (the line says so);
- each context remembers the last constant buffer it mapped: its interest entry, its copy, its size and its memory kind, checked by
  the buffer's address and dropped when the interest table or the copy changes, so a repeated map does one compare and one 250-byte copy;
- the 1 s line gains the model draws and their time per context: it settles point 4 and is worth having before anything larger;
- and it counts how often a draw's buffers and textures are those of the draw before it in the same list: whether 2b pays.

**Measured (corrected 2026-12-21, ticket 5901, 6.7)** `[L]`: on oldpc 2a moves neither E (+0.006 ms [-0.164, +0.177]) nor the capture's draw + copy time (-0.005 ms [-0.029, +0.018]); the bookkeeping is not where the capture's 1.16 ms go, and 2a is not merged. Replaced text: "Expected `[I]`: 0.15-0.3 ms of E on oldpc, 0.3-0.4 on the laptop: about +1 to 2 % and +0.5 to 0.7 % of frame rate after lever 1."
**Lockstep and the picture stay by construction**: the same bytes are copied at the same point of the same call, the same draws are dropped, no wait,
order or message changes (D242). Checks: the stand-in's frame-bytes tests (13.2 of frame-cost-exe-side.md), `model_map_cache=verify` live, the server's refusals at 0.

**2b, only if 2a's count says so** (answered 2026-12-23: not worth a ticket, at most 0.059 ms a present, 6.8): keep the identity found for a draw while the next draw of the same list binds the same objects. The memo must hold its own references
until the list ends, so that no address can be reused under it. It could halve point 2's question, 0.2-0.25 ms more on oldpc.
**Not proposed**: one class's capture only (3.2: 0.05-0.11 ms), skipping constant-buffer copies by the bound shader (the EXE may map before it binds: a
wrong record), and any deferral of the copy past the Unmap (the bytes are the driver's after it).

**How it would be accepted**: a frame rate series cannot show 1-2 % (6.3). The measure is E itself (split5532; its arms' intervals in 3.2 were 0.06-0.13 ms)
and the capture's own ms per present, with the frame rate as the no-loss check.

**Recommendation**: judge lever 1 first. If oldpc says GAIN, build 2a as its own small ticket (4-6 h, one compositor build, no server build);
if it does not, S still hides E and 2a shows nothing. The larger part left is on the server: the models stage (section 5, item 3).

Not verified (answered for oldpc in 6.7, 2026-12-21: the per-context split and the repeat rate of 2b): the per-context split; the Map side's untimed cost; the repeat rate of 2b; Proton, where each D3D11 query goes through DXVK and may cost more or less.

### 6.5 The series on the laptop: the wake goes, the frame rate does not rise (impl-5708b, 2026-12-20) `[L]`

Batch `20261220-063103-ccb8`, 06:35 to 09:22 EST, save C5622-HUGE_0350, main 9b6e75e0c against released 0.1b9, six jobs of three
launches in balanced order, all whole. Outputs: `perf/evidence/5708/laptop/`. Paired in a job, six pairs, 95 % intervals:

| measure | off | on - off | on - 0.1b9 | off - 0.1b9 |
|---|---|---|---|---|
| world updates a second | 77.96 | -0.94 [-2.11, +0.23] (-1.2 %) | +1.47 [+0.35, +2.59] | +2.40 [+1.49, +3.31] |
| 1 % low, fps | 33.2 | +0.30 [-1.66, +2.26] | +0.37 [-1.55, +2.29] | +0.07 [-2.48, +2.63] |
| own camera's picture, share | 1.000 | 0 | 0 | 0 |
| wake, ms | 0.137 | **-0.116 [-0.142, -0.090]** | -0.195 | -0.079 [-0.178, +0.019] |
| server chain S, ms | 9.00 | +0.04 [-0.09, +0.17] | -0.58 | -0.62 |
| game's side E, ms | 8.04 | **+0.26 [+0.11, +0.40]** | +0.37 | +0.11 [-0.08, +0.31] |
| max(S, E), ms | 9.38 | +0.12 [+0.004, +0.245] | -0.35 | -0.48 |

- **Verdict by the rule: NO GAIN SHOWN, a loss of 4 % excluded.** The gain over 0.1b9 comes from main's other changes: `off` has it too.
- The job does what 6.1 asked of it: the prepare pass's 133 ms a second leave the render thread, every poll runs on a worker (79 a
  second, 0 inline, 0 failed), the join waits 0.002 ms. The wake was only 0.14 ms here, so there was little to win.
- **E grows by 3 %.** `[I]`: the job's 118 ms a second of worker time takes processor time from the game's threads on this
  machine. Not shown; the EXE-side capture itself costs the same in both arms.
- **Counts**: draw errors, refused frames, losses and failed jobs 0. Two `on` launches have one `lag2` each, at 94 and 165 accepted frames,
  i.e. at the load. By the rule as it stood that is not a pass. Over the arms: off 0, on 2, 0.1b9 0. Such counts come
  without the key too: 5622's launches without it have them
  as well (1 to 7, at 137 to 235 frames; 6 launches on oldpc, 1 on the laptop). RULE.md
  section 4 was changed for this after these data were seen; whether the key makes them more frequent is open (2 of 6 against 0 of 6), oldpc's series reports them per arm.
- **Pictures**: p = 0.30; seven of eight plots have no steady difference. Plot (86, 61) has one of 61 pixels: a **farm building facing another
  way**. The quarter turn is the game's random pick per placement (`farm-fields-layout.md` section 8); the farm beside it and two at plot
  (118, 38) show mixed turns in both arms. That the flagged one split cleanly by arm is taken for chance `[I]`; oldpc tests it again.
- **One `on` launch of six (job 1) shows bare ground in a straight-edged strip over the fields at plot (118, 38).** In that launch the first
  decal set was published in the 4111 rule's order, not the EXE's walk, and the second came as a delta; the other eleven `off` and
  `on` launches had whole sets in the walk's order. Three of the six 0.1b9 launches and many of 5622's had the fallback order too, so the order
  is not the key's doing `[L: logs]`; that it causes the strip is **not established**.
- **Limit of these pictures**: the laptop's desktop is scaled and the crop took the lower right of the game's picture with the minimap in it:
  about half of the intended view. Corrected (`drawn_size`) before oldpc.
- Oldpc answered the open points: 6.6.

### 6.6 The series on oldpc: GAIN, +5 %; the key stays on (impl-5708b, 2026-12-21) `[L]`

Batch `20261220-230015-75fe`, 23:01 to 02:10 EST, TB_GRANT #53943, save C5622-LARGE-T200 (`699e9bde...`), the same builds as 6.5
(main 9b6e75e0c `a006ed77...`, 0.1b9 `8d452f03...`), six jobs whole in balanced order, alone, foreign 0.157 cores. The rule had the two
changes of RULE.md section 4 (made after the laptop's data were seen; the verdict's section untouched). Outputs: `perf/evidence/5708/oldpc/`.

| measure | off | on - off | on - 0.1b9 | off - 0.1b9 |
|---|---|---|---|---|
| world updates a second | 143.8 | **+7.28 [+5.28, +9.28] (+5.1 %)** | **+10.22 [+8.94, +11.50] (+7.3 %)** | +2.94 [+0.55, +5.33] |
| present interval p50, ms | 6.98 | -0.36 [-0.43, -0.29] | -0.50 | -0.14 |
| 1 % low, fps | 98.5 | +0.3 [-15.3, +15.9] | +5.6 [-11.1, +22.3] | +5.3 [+2.8, +7.9] |
| own camera's picture, share | 1.000 | 0 | 0 | 0 |
| wake, ms | 0.673 | **-0.659 [-0.740, -0.578] (-98 %)** | -0.658 | +0.001 |
| server chain S, ms | 5.82 | -0.52 [-0.60, -0.45] (-9 %) | -0.48 | +0.04 |
| game's side E, ms | 5.03 | **+0.28 [+0.24, +0.32] (+5.5 %)** | +0.40 | +0.12 |
| max(S, E), ms | 5.86 | -0.35 [-0.43, -0.28] (-6 %) | -0.30 | +0.05 |

- **Verdict by the rule: GAIN on oldpc**; the laptop says NO GAIN SHOWN, neither LOSS nor LOSS NOT EXCLUDED. By RULE.md section 3 **the key stays on by
  default** (`render_models_poll_job` auto = on, as on main since epic 5671). **Acceptance met**: on - 0.1b9 is wholly above 0 on oldpc.
- Where the time goes: the prepare pass's 140 ms a second leave the render thread (146 -> 5.7), the render thread's busy time falls by 80 ms a
  second, the job runs 181 ms a second on workers, 0 inline, 0 failed, the join waits 0.001 ms. The wake of 6.1 is gone.
- **E grows on both machines** (+0.28 ms here, +0.26 ms on the laptop). `[I]`: the worker's time is taken from the game's threads; on the
  laptop, where the wake was small, that eats the gain. With the key on, oldpc's S (5.29 ms) and E (5.31 ms) are now about equal: a further
  gain needs both sides shorter (lever 2 for E, lever 3 for S).
- **Pictures the same** (p = 0.0108; steady patches 0 to 14 px at all eight plots, under 25). The large single patches lie in both arms (largest
  9232 px in an `off` launch); looked at in a reduced sheet: clouds and water `[I: at a glance]`. Counts: draw errors, refused frames, losses,
  failed jobs and lags after the load 0 in all 18 launches. **The load's lag counts** (RULE.md 4, reported not judged): off 1, 0, 0, 0, 1, 1 (sum 3);
  on 1, 0, 0, 0, 1, 0 (sum 2); 0.1b9 sum 2. Not higher with the key. The laptop's 2 against 0 (6.5) is therefore not taken for the key's.
- The farm building's turn and the bare strip of 6.5 did not show up here as a difference at any plot (no steady patch); `[I]`: the laptop's turn was chance.
- **Limit**: measured on main 9b6e75e0c. Since then main has 5801's live worker and 5604's worker changes, and 5889's latch; the key's
  own code (`srv_models_poll_job.h`) is unchanged. A gain on 9b6e75e0c is not proven on today's main; the next release's timing confirms it.

### 6.7 Lever 2a built: the unit filter's bookkeeping out of the hot path (ticket 5901, impl-5901, 2026-12-21): no gain, not merged

**Not merged** (MC-B, 2026-12-21, after the series below): the change is kept only as `perf/evidence/5901/lever2a.diff` (unit_filter.cpp and its case, against main 2d8af1c32; it applies to 9b6e75e0c at offsets). The product's unit_filter.cpp is unchanged.

**The change** `[C: perf/evidence/5901/lever2a.diff]` (6.4's step 2a; nothing else in the product):
- **Counters per context.** OnMap, OnUnmap, Forward and ModelDraw add to `UfCtx::hq[]` (plain uint32 adds by the context's own
  thread; `UfCtx` aligned to 64 bytes so two contexts never share a line) instead of about a dozen interlocked counters shared
  by every recording thread. The stats line folds each context's difference since the last line into the old global totals
  (`HotFold`), so every key of the "modelfilter 1s:" and "totals:" lines keeps its name and meaning. `g_cachedOpen` stays
  interlocked (it gates the Unmap hook).
- **The clock for one call in 64.** `QueryPerformanceCounter` is read for one Unmap and one model draw in 64 of each context;
  the sampled ticks are scaled by 64. copy_ms, fwd_ms, tail_ms, direct_ms and draw_ms are therefore estimates from main on.
- **A constant-buffer memo per context**: the last 4 constant buffers the context mapped, each with its interest entry, its
  copy (shadow) and its ByteWidth. A map of one of them is answered by one address compare and the buffer's `GetType` (no
  `GetDesc`, no look-up of the interest entry or the copy, no palette look-up). Valid while a global generation is unchanged;
  it rises when an interest entry is added, grows or is marked a palette, and at every buffer or 2D texture creation (an
  object at an old address). Four entries, not one: the stand-in maps cb0 and cb1 in turn, and one entry would miss for good
  `[I: the EXE's order of maps was not looked at]`.
- **The interest table's add without its lock** when the buffer is in it with at least these bytes (every tapped draw's case
  after its first: 3 to 4 exclusive locks a tapped draw before, taken by every recording thread). Not in 6.4's list; the
  same file, the same kind of cost.
- **A new line**, written right after each "modelfilter 1s:" and "totals:" line: `modelfilter hot 1s: timed_1_in=64
  sampled=copy_ms,fwd_ms,tail_ms,direct_ms,draw_ms unmap_n= draw_n= memo_hit= memo_miss= rpt_asked= rpt_same= rpt_bufs=
  ctx=s<slot><i|d|u>:<model draws>:<their ms>:<Unmaps>:<their ms>,...`. rpt_* is 2b's question: of the model draws keyed,
  those that bind the same IB, VB 0 (format, offsets, stride) and five views as the draw before them in the same list
  (`rpt_same`), and the same IB and VB 0 only (`rpt_bufs`). ctx answers 6.4 point 4 (which context carries the model draws).
- **Why a new line** `[L: 5708's fetched logs, 2026-12-21]`: the "modelfilter 1s:" line already reaches 2008 characters in
  5708's laptop launches, and the log writes at most 2047 (shell_composite.cpp `Log`). **The "modelfilter totals:" line is
  cut at 2047 already**, so in a long game its end (part of `progs`) is lost. That was so before 5901 and is not changed here (changed by ticket 6013, 6.8).
- **The same bytes, the same draws**: no copy, record, drop, wait or order changes (D242). Only what is counted, where it is
  counted and how often the clock is read change.
- **Its case** (in the diff, not merged): `shell/tests/test_model_filter.py::test_hot_counts_5901` (2 tests, staging 0 and 1; passed in the GAP of 2026-12-21 with the whole model and unit filter suites, 296 passed).

**The series' rule, written before any timing**: `perf/evidence/5901/RULE.md`. Arms off/on: 5708's installer of main
9b6e75e0c with the compositor built from that tree without and with the change, laid as an m set
(`perf/evidence/5901/gap5901.sh` step arms, `job5901.py`). Lever 1 is on in both arms. 8 jobs on oldpc. The measure is E
(split5532) and the capture's draw + copy ms a present (`cap5901.py`), with the frame rate as the no-loss check; judged by
`judge5901.py`. A dry run of the readers and the judge on 5708's oldpc jobs (as off/on) gives E +0.276 [0.236, 0.316] again
(6.6).

**A trap found on the way** `[L, 2026-12-21]`: cost5622's time-of-day fit (`tod_to_qpc`) gets a negative slope when a launch
crosses midnight, and that launch then has no capture numbers. Seen in 5708's oldpc job j3 `off` (23:59): cap5708 has 5 of 6
`off` launches there. Series that read the capture lines should not cross 00:00.

**The series** `[L]` (oldpc, 2026-12-21 04:33-08:01 EST, TB_GRANT #54120; 8 jobs of 2 launches, orders `no on on no no on on no`, all 8 whole,
each alone; save C5622-LARGE-T200; 5708's installer of main 9b6e75e0c with the m sets off `efbd677a` / on `adc66442`, lever 1 on in both;
fetches `C:/c5-64bit-work/5901/L`, judged by `bash perf/evidence/5901/judge5901.sh C:/c5-64bit-work/5901/L oldpc`). on - off, paired in
the job, 95 %:

| measure | off | on - off | 95 % | smallest visible |
|---|---|---|---|---|
| E, the game's side, ms | 5.310 | +0.006 | [-0.164, +0.177] | 0.20 |
| the capture's draw + copy ms a present | 1.165 | -0.005 | [-0.029, +0.018] | 0.028 |
| the capture's all ms a present | 1.779 | +0.002 | [-0.037, +0.041] | 0.046 |
| draw_ms / copy_ms | 0.738 / 0.427 | +0.006 / -0.012 | [-0.008, +0.021] / [-0.027, +0.004] | |
| world updates a second | 151.1 | -1.06 (-0.7 %) | [-5.17, +3.05] | 4.9 (3.2 %) |
| 1 % low fps | 103.3 | -3.0 | [-12.3, +6.4] | |
| S, the server chain, ms | 5.308 | +0.049 | [-0.060, +0.158] | |
| own camera's picture | 1.0000 | 0 | | |

- **Verdict by RULE.md: LOSS NOT EXCLUDED** (the world updates' interval reaches -3.4 % of off, past the -3 % bound). No interval is wholly
  on one side; nothing points to a loss either. The series is noisier than 5708's on the same machine (E's smallest visible 0.20 ms against
  0.04). Off's numbers equal 5708's `on` arm (E 5.31, S 5.29, 151 world updates): the base is right.
- **Pictures the same** (pics5708: steady patches 0-9 px at all 8 plots, p = 0.48), the server's counts 0 in all 16 launches (the load's
  lag counts 1 and 1).
- **What this says** `[L]`: the bookkeeping 2a takes out (a dozen shared interlocked counters, two clock reads per Unmap and per model draw,
  the look-ups of a map) is worth less than about 0.03 ms of the capture's own time on oldpc, and E cannot see it. The memo answers 99.25 %
  of the constant-buffer maps, so the look-ups were not slow either. 6.4's 0.15-0.3 ms is withdrawn. `[I]` The capture's time is the
  work itself: the copies of the bytes and the identity and record of each model draw.
- **Where the model draws are** `[L]` (the hot line's ctx, one second of job 2): about 465 model draws a present, all on 3 deferred
  contexts in near-equal thirds (top context 33.5 %), about 1.6-2.0 us each; the Unmaps are on one other deferred context (124 k a second,
  about 0.2 us each), none on the immediate one. So the model draws already run on three recording threads at once.
- **2b's count** `[L]`: of the model draws, 48.9 % bind the same index buffer, vertex buffer 0 and five views as the draw before them in the
  same list (`rpt_same`), 81.6 % the same buffers only (`rpt_bufs`); the same in all 8 launches (47.5-50.6 %). By RULE.md's proposed reading
  (0.3 or more) 2b would be worth its own ticket; but after this result its gain is also bounded by the draw path's own time
  (0.74 ms a present spread over three threads) and is not likely to reach E. Not proposed without a measured share of the identity in
  draw_ms first (measured 2026-12-23, 6.8: 19.9 %, at most 0.059 ms a present to save: 2b is dropped).
- **The series' tables** (no pictures): `perf/evidence/5901/oldpc/` (verdict.txt, cap.tsv, split.tsv, an.txt, cost.tsv, counters.txt, pics.txt, use.txt with the 8 job ids, series.log).

### 6.8 The model lines on two lines, and a timer for the identity's share (ticket 6013, impl-6013, 2026-12-23)

**Result `[L]`: the seven identities are 19.9 % of a model draw's time; a memo of the repeated binds (2b) could save at most 0.059 ms a present, under
the 0.09 ms set before the run: not worth a ticket.** oldpc, C5622-LARGE-T200, 2026-12-23, one launch with the timer; numbers below. No speed claim.

Tests (GAP of 2026-12-23 09:24-09:48 EST, commit e30a36e78): the suites 335 passed; the 8 new cases all fail on
main's unit_filter.cpp (8 failed, 214 deselected). With `model_identity_timer` unset, 0, 1 and 3 the hash of every tap frame and every dropped
draw is the same (test_identity_timer_changes_nothing, stand-in host). The real compositor's lines there: totals 1060 and more totals 864
characters, 116 keys read.

**The pair** `[L]` (oldpc tb1-551, job `20261223-095151-a78e`, 09:53-10:12 EST, one quiet headed job of two launches; main 9b6e75e0c's test
installer with its compositor rebuilt with this change, shell_composite.dll `4c7c0a85...`; TB_GRANT #57084). It counts by RULE.md 2: both
arms shown, rc 0, 1,207,255 timed draws in the camera's moves (20,000 wanted), and the timed draws cost 1.596 us of their own plus a clock
read where `draw_ms` says 1.599 us for every draw (1.626 us, 1.7 % apart, 10 % allowed). tb marks it `undisturbed=False`, foreign
cores 0.169, as all of 5901's jobs there (0.150-0.170). The instance was verified after the put-back (15,484 files, no miss).

| part of a model draw | us a draw, less the clock read | share |
|---|---|---|
| target (is the bound target ours) | 0.084 | 5.3 % |
| ask (the binds asked of the context) | 0.172 | 10.8 % |
| **ident (the seven identities)** | **0.318** | **19.9 %** |
| set (is the draw in the set) | 0.161 | 10.1 % |
| rest (the record) | 0.568 | 35.6 % |
| release (of the asked binds) | 0.294 | 18.4 % |

- One clock read in place costs 0.031 us, a tenth of the identity part, so every part is resolved. The identity's share over 21 blocks of 10 s:
  18.9-20.3 %; that is the spread inside one launch, not between launches.
- 49.9 % of the timed draws bind what the draw before them did (6.7 counted 48.9 %); their identities are 7.7 % of the draws' time = 0.059 ms a
  present, summed over three recording threads, so about 0.02 ms of the way through a frame. A ceiling: the memo's own compare is not in it.
- `draw_ms` a present: off 0.734, timer 0.762. One launch each, so not compared; what the timer costs a frame is not shown by it.
- The live lines are whole: 431 and 428 pairs in the two launches, 116 keys (132 with the timer), the longest line 1221 characters.
- Not measured: the laptop, other saves, Proton.

- **The lines** `[C: shell/composite/unit_filter.cpp MLog]`: "modelfilter 1s:" and "modelfilter totals:" are now two lines each. The first
  keeps every key that the readers of the 1 s lines use (the draw counts, all `*_ms`, `map_cached`, `map_direct`, `map_cb_staged`, the
  full-table counts, `late_pages`, `verify_bad`). The second, **"modelfilter more 1s:" / "modelfilter more totals:"**, written right after it,
  has the rest (`buf_*`, `tex_*`, `rb_*`, `rec_*`, `verify_kb`, `tail_diff`, `tail_vkb`, `direct_diff`, `direct_vq`, `pub_kb`, `pub_join_waits`, `place_n`, `merge_n`,
  `merge_diff`, `capture_staging`, `map_cb`, `cb_fwd_kb`, `tail_fwd_kb`, ...) and `progs`. No key is on both; none of the 119 is lost. With every
  number at its widest the lines are 2001 and 1847 characters `[C: computed from the format, 255 characters of off_why included]`; the log takes 2047.
- **Reading them**: `perf/evidence/5622/cost5622.py` `model_lines(path, "1s" | "totals")` joins the two lines and reads old logs too; cost5622 and
  cap5708 use it, and print the same as before on 5901's eight recorded jobs (sixteen launches, the old form), byte for byte `[L: 2026-12-23]`.
- **Older readers stop, they show no false 0**: `ab0719.py`, `an0758.py`, `an0878.py` (through an0758), `an0876.py` and `an5123.py` end with a message that names
  `model_lines` when a line of the new form lacks a key they read (`cost5622.whole_line`); logs of older builds pass. Tested on both forms, the
  new one made from the compositor's own format strings (`perf/evidence/6013/test_lines6013.py`). **Not guarded** `[C: read]`:
  `perf/evidence/0876/an0876m.py` (wants progs on the first line: finds no composite line at all) and `an0758ws.py` (prints nan); neither shows a false 0.
- **The timer** `[C]`: `model_identity_timer=<n>` in shell_composite.ini (or `VPSHELL_MODEL_IDENTITY_TIMER`), unset or 0 = off, the default. One model draw
  in n of each context is timed by part: the target, the binds asked, the seven identities, the set, the rest (the record), the release.
  Lines "modelfilter ident 1s:" / "totals:", only while it is on. It reads the clock and nothing else; a draw's calls, record and drop
  do not depend on it. n is best a prime (13), so that the samples walk through a frame's repeating order.
- **Its own cost is in the line**: a timed draw reads the clock twice in a row at one place, and `null_ms` is the sum of those gaps: one
  read's cost where it is spent. Every part holds one read, the whole draw seven; cap5708 takes them off. `clock_ns` is the same from a loop.
- **2b's question** is asked directly: `same_ident_ms` is the identity time of the timed draws that bind what the draw before them in
  the same list bound: the most a memo of the binds could save.
- **The rule of the pair**, before any run: `perf/evidence/6013/RULE.md` (one job, one compositor, timer off and on; 2b is worth a ticket at
  0.09 ms a present or more). Scripts: `gap6013.sh`, `job6013.py`, `pair6013.sh`, `share6013.py`.
- **RULE A does not see this change** `[C: server/tests/render/run_all.py]`: the render suite replays bundles through the server's player and
  never loads the compositor. The byte comparison that does takes its place (the MC's yes, 2026-12-23): `test_identity_timer_changes_nothing` (the hash of every tap frame, timer unset,
  0, 1 and 3).
