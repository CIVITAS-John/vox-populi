# The server's units stage: cost per drawn unit, where it goes, the cuts (ticket 0909, 0867's P2)

Written 2026-11-29 from 04:12 EST by impl-0909 (account B, branch `task-0909-units-stage-cost` from main a629921ce).
Marks: `[C]` read in the code (at the 0.1b5h2 source c44bba594 unless named), `[L]` measured live (machine, build and save
named), `[I]` inferred. Every time is EST. **Current state: section 1.**

## 1. Result in short

Written 2026-11-29 16:1x by impl-0909 (account A, second run); every number below is from sections 5-8.

- **The units stage is the camera-movement frame gap to stock on a server-bound machine** `[L: oldpc, grade A, section
  5]`: 21-civ Large T200, stock 176.5 / 160.2 / 147.2 fps (rest / pan / dense view, 61 units drawn) against the 0.1b5h2
  product 114.7 / 98.5 / 80.2; the frame gap 3.06 / 3.93 / 5.73 ms, the units stage 2.89 / 3.88 / 6.37 ms.
- **The stage is the join's wait for the units job**; the job grows **about 100-109 us a drawn unit** on oldpc (190 us on
  0867's laptop), with a fixed part of about 1.4 ms for about 780 held units.
- **Where a drawn unit's time goes** `[L: the TEST ONLY timer servers, section 6]`: skeleton sampling 40 us (6.5-7.6 us a
  figure, about 6 figures a unit), the rest of the pose calls 18, prepare's own containers 13, Controller::apply 12,
  fillFigures 10, art rows and placement 7. Upload (0.10 ms) and draw submission (0.19 ms) are small; the GPU is not in
  the stage. The second frame-jobs worker is idle (R5: the pool never splits a job).
- **Cuts** (section 7): cut 1, the prepare split over the idle worker, 2.0-2.4 ms at the dense view (needs the Architect:
  frame-jobs R5, then lead-0042); cuts 2-6 in epic 0042's folders, 1.6-2.2 ms together, picture-identical by
  construction; cut 8 (more recording beside the job), the Architect. Each is a proposed ticket for the MC; none is
  implemented here (0042's files).
- **Cut 7, implemented on this branch** (section 8): `models/src/anim_curves.cpp` eval_curve reads the knot vector in
  place, bit-identical (test_anim, 126,576 evaluations). Its saving is small and real `[L: oldpc A/B, 6 per arm]`: the
  skeleton sampling -6 to -8 % (0.10-0.17 ms a drawn frame), the units stage -0.11 to -0.18 ms; the frame rate within
  the noise. Every builder of anim_curves.cpp builds and its tests pass (22 steps).
- **Cut 3, implemented by ticket 5239** (section 10, 2026-12-05): the controller skips the held units that are not
  drawn and have not changed (`ControllerOptions::skip_quiet`, default on, outputs byte-equal). Live on the laptop
  (grade A, 6 an arm, Large T200, 980 held): the controller -1.58 ms, the units job -1.7 ms and the join wait -1.8 ms a
  frame at rest; while moving the job -0.6 ms (prepare grows +0.95 ms, cause not established), the auto pan's frame
  -0.5 ms (paired), the drag's -2.2 ms.

## 2. What the `units` stage holds `[C: server/src/render/srv_render_scene.cpp, server/src/units/srv_units_scene.cpp]`

The pass's `units` mark (`vp_pacing.h` kStUnits) covers, on the render thread, per drawn frame:

1. `Scene::forkFrameJobs` (ticket 0711 J1): the fog's plot states and plot table handed to the units module, then
   `UnitsHost::beginHead` (readiness, the drawing renderer's open, route S's grid and poll), then the fork of the
   units' frame job;
2. after the record-ahead recording (ticket 0753 J3, the render thread records the terrain, the middle stretch and the
   draw stage's end into command lists while the job runs; that time counts to `draw`), `Scene::unitShadowStep`
   joins the job (`joinUnitsJob`: the render thread WAITS for the worker, or runs the job itself when no worker has
   claimed it) and casts the units into the shadow map (`UnitShadow::apply` with `UnitsHost::drawMask`);
3. `UnitsHost::drawScene`: the scene pass (`UnitRenderer::draw` per wrap copy: the palette and id uploads, then a
   draw call per mesh and palette buffer).

The job's body (`UnitsHost::beginBody`, on a frame-jobs worker) is `UnitsCore::build` (every held unit: fades, checks,
the cull) and the fog filter, the controller's frame (`AnimRunner::apply`: `Controller::apply` over every unit, the
trigger tap, the pose programs of the drawn figures, `fillFigures`), and `UnitRenderer::prepare` per wrap copy (per
drawn unit: the art row, the placement of its figures, the pose rows of every mesh of every figure (`ControllerPose::rows`
-> `ModulePose::rowsProgram` -> `memoRows`: the skeleton's world transforms sampled or taken from the memo, then the
palette rows), the palette blocks and draws). Its time is `units 1s` `job_ms` and `begin_ms` B/A/P (build + fog,
the controller, prepare); the render thread's wait is `join_wait_ms`. The reflection pass of the units
(`drawReflection`) is under the `water` mark, not `units`.

So the stage is about **the join's wait plus a small rest**, and the wait is the job's length minus what the render
thread does between the fork and the join (mostly the record-ahead recording).

## 3. The existing data: 0867's laptop jobs, read again `[L: 0867's logs; reader perf/evidence/0909/existing0909.py]`

Laptop (i7-7700HQ, Quadro P3000, 1530 x 835), beta 5 installer-laid on tb1-55, uncapped, VP 5.5, 2026-11-28 14:00-16:3x;
per drawn frame, one launch per row (`perf/evidence/0909/existing-0867-laptop.tsv`; grade B at best):

| save, window | drawn / held | units stage | join wait | stage rest | job | build | controller | prepare | prepare per drawn unit | recording beside the job |
|---|---|---|---|---|---|---|---|---|---|---|
| Large T200 (21 civs), rest, job 4363 | 29 / 914 | 6.83 | 5.99 | 0.84 | 9.94 | 0.75 | 3.63 | 5.57 | 192 us | 3.06 |
| Large T200, pan, job 4363 | 38 / 914 | 7.80 | 6.91 | 0.88 | 11.25 | 0.75 | 4.12 | 6.38 | 166 us | 3.04 |
| Large T200, rest, job 6d47 | 29 / 914 | 6.80 | 5.89 | 0.90 | 9.96 | 0.79 | 3.75 | 5.42 | 187 us | 3.14 |
| Huge T350 (22 civs), rest, job 6451 | 20 / 764 | 0.71 | 0.08 | 0.63 | 5.72 | 0.59 | 2.71 | 2.41 | 121 us | 4.59 |
| Huge T350, pan, job 6451 | 22 / 764 | 0.98 | 0.32 | 0.66 | 6.24 | 0.57 | 2.70 | 2.96 | 132 us | 4.36 |
| Tiny T8, rest, job 5f25 | 2 / 22 | 0.38 | 0.00 | 0.38 | 1.23 | 0.12 | 0.42 | 0.69 | 344 us | 2.29 |

Reading `[L; I where marked]`:
- On the Large T200 the units stage is almost all the join's wait (5.9-6.9 of 6.8-7.8 ms): the job (9.9-11.3 ms) is
  three times the render thread's recording beside it (3.0-3.1 ms). On the Huge T350 the recording (4.4-4.6 ms) nearly
  covers the job (5.7-6.2 ms) and the wait is 0.1-0.3 ms.
- The job grows with BOTH counts: the controller with the held units (2.7 ms for 764, 3.6-4.1 ms for 914: about 4 us a
  held unit on this laptop, with the drawn units' graphs on top), prepare with the drawn units, and per drawn unit the
  Large T200's units cost more (166-192 us against 121-132 us on the Huge) `[I: different unit types or more figures
  per unit; section 5 measures the figures and poses]`.
- The stage's rest (the plot copies, the head, the cast, the scene pass) is 0.6-0.9 ms on both saves.

## 4. Method of this ticket's series

- **Kit** (`perf/evidence/0909/`): `job0909.py` (job0867's stock and installer-laid product arms on one VP 5.5 copy,
  plus an optional server.exe swapped in after the install and put back by SHA-256 before the removal, and TEST ONLY
  server.cfg lines through vpproxy.ini `server_cfg_extra`), `meas0909.py` (meas0867's frame hook and windows `rest`
  and `pan` at the load's capital view after a 60 s settle, then the most units-dense view the active team sees:
  every drawable unit counted in a box of +-6 x +-4 plots around each such unit's plot, the best plot looked at with
  the one-argument `UI.LookAt`, 20 s, windows `rest_d` and `pan_d`), `series0909.sh` (one quiet headed testbed job at a
  time, fetched), `an0909.py` (per window: fps of each arm as an0867, and the product's units stage per drawn frame
  against the units drawn from render.log; with the diagnostic server the split of section 2 by part).
- **The diagnostic server** (`perf/evidence/0909/diag0909.diff`, TEST ONLY, never merged, built from c44bba594 with
  runbook 1.2's command and `--no-proxy`): steady_clock timers summed per second and written as a render.log line
  `units diag0909 1s:` (its own line: `units 1s` is near RLog's 1536-byte body): the head, the fork, the join, the
  shadow step, the mask, scene and reflection passes on the render thread; in the job prepare's art rows, placement and
  pose rows (in them the checks and memo search, the world transforms on a memo miss, the palette rows), with counts of
  units, figures, poses, static meshes, palette blocks and draws, the memo's hits and samples; the controller's
  `Controller::apply`, trigger tap and programs; in each `UnitRenderer::draw` by pass kind the whole call, the uploads
  (Map, memcpy, Unmap), the draw calls, maps and bytes.

## 5. Set A: stock against the product, the units stage against the units drawn `[L: oldpc, grade A]`

oldpc (the quiet testbed, RTX 2080, logged on), testbed instance tb1-55 (VP 5.5, Vibrant Textures), save
`HI-0771-LC21B55-T200` (21 civs, Large, turn 200; copy `TBCAP-...`), 1920 x 1080 windowed, vsync off, uncapped, the
instance's High settings (shadows 3, reflections 1). Stock = the 32-bit EXE with VP 5.5's own DLL; product = the 0.1b5h2
installer (SHA-256 366edec2..., source c44bba594) laid by the installer on the same copy. Six jobs, arms interleaved sp,
ps, sp, ps, sp, ps, 2026-11-29 04:15-05:47 EST (jobs in `perf/evidence/0909/setA-jobs.txt`; each job ran alone,
`quiet: alone=True`, the runner's other-core share 0.51-0.56 as every oldpc job of the day). Per window 30 s (rest, pan
at the capital view) and 20 s settle + the windows `rest_d`, `pan_d` at the most units-dense view of the active team.
Means of 6 launches, sd, 95 % interval (`setA-oldpc-sum.txt`, `setA-oldpc-an.txt`; reader `an0909.py` then `sum0909.py`):

| window | units drawn / listed | stock fps (ft ms) | product fps (ft ms) | frame gap ms (95 % CI) | units stage ms | join wait | job | build | controller | prepare | recording beside |
|---|---|---|---|---|---|---|---|---|---|---|---|
| rest | 29 / 779 | 176.5 (5.67) | 114.7 (8.73) | 3.06 [2.72, 3.41] | 2.89 +-0.12 | 2.54 | 4.42 | 0.42 | 1.55 | 2.46 | 1.43 |
| pan | 38.7 / 781 | 160.2 (6.24) | 98.5 (10.17) | 3.93 [3.51, 4.34] | 3.88 +-0.16 | 3.46 | 5.45 | 0.43 | 1.83 | 3.19 | 1.48 |
| rest_d | 61 / 805 | 147.2 (6.79) | 80.2 (12.52) | 5.73 [4.82, 6.64] | 6.37 +-0.48 | 5.84 | 7.79 | 0.43 | 2.33 | 5.03 | 1.50 |
| pan_d | 61.8 / 808 | 144.9 (6.90) | 78.2 (12.85) | 5.95 [4.84, 7.06] | 6.34 +-0.50 | 5.80 | 7.79 | 0.43 | 2.34 | 5.02 | 1.50 |

(ms per drawn frame; build, controller and prepare are the job's parts, `begin_ms` B/A/P.)

Reading `[L; I where marked]`:
- On oldpc the product is server-bound (frame-rate-phase2.md: lockstep wait 1.3 ms a present, 98 % of presents wait), and
  **the units stage is about the whole frame gap to stock**: 2.89 of 3.06 ms at rest, 6.37 of 5.73 at the dense view
  (the rest of the server's pass and the EXE-side work overlap) `[I: the stage is on the critical path one for one]`.
- **The stage is the join's wait** (2.54-5.84 ms) plus 0.35-0.54 ms of its own; the wait is the job (4.4-7.8 ms) less
  the render thread's recording beside it (1.4-1.5 ms) less the head and fork.
- **Per drawn unit** (rest 29 -> dense 61, the same save): the stage +109 us, the job +105 us, of it prepare +80 us
  and the controller +24 us; build does not move (0.42-0.43 ms). At zero units drawn the job would be about 1.4 ms
  (controller about 0.84 ms for about 780 held units, about 1.1 us a held unit; prepare about 0.13 ms) and the stage
  about 0 `[I: linear extrapolation of two points; the pan point (38.7 drawn) lies on the line within 0.1 ms]`.
- The spread of the product's dense windows (sd 0.45 ms) is the launch-to-launch spread of the job (sd 0.46): oldpc's
  frame rate there is the job's length.
- On 0867's laptop runs (section 3) the same save cost 190 us a drawn unit in prepare: oldpc's CPU does it at about half.

## 6. Set B and the A/B's base arm: where the time goes, by part `[L: oldpc, the TEST ONLY timer servers]`

Set B: product-only jobs with the TEST ONLY timer server (`diag0909.diff` on c44bba594, server.exe d2bc3049...), frame
jobs `auto` (2 workers), `fj1` (1 worker) and `fj0` (no worker: the job runs inline at the join), 2026-11-29 12:13-13:35
on oldpc, the save and windows of section 5. **Two of its six jobs are set aside** (20261129-130133-4897 fj0 and
-132348-67c3 auto: RTSS was opened on oldpc for 0895 meanwhile, MC 13:36, D309; the second one's quiet proof lists RTSS
and a VNC server). Kept: auto 1, fj0 1, fj1 2 (`setB-jobs.txt`, `setB-oldpc-sum.txt`). The A/B's base arm (section 8,
`diag0909b.diff` on top: the controller's own parts) gives the controller's split. The timers cost little: the job
with them is within 0.15 ms of set A's without (7.67-7.93 against 7.79 ms at the dense view).

Per drawn frame, ms (auto and fj1 together, n = 3 launches, unless named) `[L]`:

| part | rest (29 drawn of 779) | dense (61 drawn of 805) | per added drawn unit |
|---|---|---|---|
| **the job** | 4.42-4.58 | 7.67-7.93 | 102 us |
| build (UnitsCore::build + the fog filter) | 0.41-0.43 | 0.42-0.43 | 0 |
| **controller** (begin A) | 1.53-1.58 | 2.30-2.41 | 25 us |
| - the feed's close (AnimFeed::close) `[A/B base, n=1]` | 0.15 | 0.17 | |
| - AnimRunner::apply before Controller::apply (players, walk facings, the fights' hold, motions) `[n=1]` | 0.13 | 0.13 | 0 |
| - **Controller::apply** (events, settle, clocks and steps of the drawn units, collect) | 0.94-0.95 | 1.31-1.36 | 12 us |
| - programs handed to ControllerPose, statuses | 0.05 | 0.12 | |
| - **fillFigures + mergeWalkTurns** (per wrap copy) `[n=1]` | 0.28 | 0.59 | 10 us |
| **prepare** (UnitRenderer::prepare per wrap copy) | 2.45-2.57 | 4.91-5.18 | 79 us |
| - art rows (rowOf, loadRow) | 0.10 | 0.18-0.19 | 3 us |
| - placement | 0.11 | 0.21-0.22 | 3.5 us |
| - **pose rows** (ControllerPose::rows -> ModulePose::rowsProgram -> memoRows), 235 / 539 poses | 1.84-1.89 | 3.74-3.88 | 61 us |
| -- **skeleton sampling** (sampleWorld or programWorld on a memo miss), 167-169 / 374-381 samples of 189 / 416 figures | 1.23-1.27 (7.3-7.6 us a sample) | 2.48-2.56 (6.5-6.8 us a sample) | 40 us |
| -- palette rows (paletteOf, copyRows) | 0.27-0.28 | 0.54-0.57 | 9 us |
| -- the checks, the clip and memo search | 0.09 | 0.19-0.20 | 3 us |
| -- the rest of a pose call (identity rows twice, the program look-up, allocations) | about 0.35 | about 0.55 | 6 us |
| - prepare outside those parts (per-unit maps, the palette blocks pushed and copied, draws) | about 0.36 | about 0.78 | 13 us |
| render thread: fork (plot copies, head) | 0.01 | 0.01 | |
| render thread: the cast into the shadow map (shadow step without the join) | 0.15 | 0.23 | |
| render thread: scene pass (UnitRenderer::draw), 84 / 197 draw calls | 0.11 | 0.19-0.21 | |
| reflection pass (under the `water` mark, not `units`) | 0.10 | 0.18-0.19 | |
| the palette upload in each of the three passes (Map + memcpy + Unmap), 369,612 / 847,500 B each | 0.05 | 0.10 | |

Counts per dense frame `[L]`: 61 units prepared, 416 figures, 539 poses (all skinned, no static mesh), 162-165 memo
hits (a figure's second and third mesh on the same skeleton), 374-381 skeleton samples, 197 draw calls a pass.

Reading:
- **Per drawn unit about 100 us of job on oldpc**: skeleton sampling 40, the rest of the pose calls 18, prepare's own
  13, Controller::apply 12, fillFigures 10, art row and placement 7. The fixed part is about 1.4 ms (build 0.42, the
  controller's per-held-unit work about 0.6 ms in Controller::apply for about 780 units not drawn, the feed and the
  rest).
- **The skeleton sampling is 6.5-7.6 us a figure** (a skeleton's bones: three curve evaluations, the compose, the world
  product). Figures of one unit play the same clip at different times, so the memo only catches a figure's other meshes.
- **Upload and draw submission are small**: 0.10 ms of upload and 0.19 ms of scene pass at 61 units; the GPU side is not
  in the units stage.
- **The frame jobs save about 1.4-1.5 ms here** `[L, n=1 each]`: inline (fj0) the job is 0.3-0.4 ms shorter (4.00
  against 4.42, 7.36 against 7.67 ms) but the units stage is 4.26 / 7.81 ms against 2.90 / 6.26 and the frame rate 105 /
  74 against 116 / 82 fps. One worker (fj1) and auto (2 workers) are the same within the spread: the second worker is
  idle (R5: the pool never splits a job).

## 7. The cuts, ranked by the saving at the dense view `[I from section 6's parts, unless marked]`

While the job is longer than the render thread's work beside it (always on this save: the wait is 2.5-5.8 ms), a
millisecond off the job is a millisecond off the wait, the units stage and, on a server-bound machine (oldpc, section 5),
the frame. Savings below are per drawn frame at the dense view (61 drawn, about 805 held, oldpc); at rest (29 drawn)
the per-drawn-unit parts are about half.

| # | cut | what it takes off (section 6) | expected saving, dense (rest) | picture | where, and who |
|---|---|---|---|---|---|
| 1 | **Prepare split over the second frame-jobs worker** (auto starts 2 workers, the second is idle): the drawn units of a wrap copy in two halves, each with its own pose memo and scratch, merged in unit order | about half of prepare (4.9-5.2 ms) | **2.0-2.4 ms** (1.0-1.2) | identical if the halves' rows are byte-equal (the memo only shares, never changes, a result `[C: pose.cpp 4466 note]`) | render/src/units/draw.cpp, pose.cpp (ModulePose's memo and clip caches are not thread-safe `[C]`), server/src/units/srv_units_scene.cpp, server/src/render/srv_frame_jobs.*: **R5 of the frame-jobs design says the pool never splits a job: the Architect first**, then lead-0042 |
| 2 | **fillFigures indexes the programs once per frame**, not once per wrap copy (3 copies: a std::map with every single-sample program's clip string copied, three times) | most of fillFigures' 0.59 ms | 0.3-0.4 ms (0.15-0.2) | identical (same inputs per copy) | server/src/units/srv_units_anim.cpp: epic 0042 |
| 3 | **Controller::apply skips the quiet units with nothing to do** (an index of units with a settle pending or a figure whose program may fail, kept by the events), instead of walking all about 805 held units and looking each up in the drawn set twice (apply and collect) | the fixed about 0.6 ms of Controller::apply | 0.4-0.5 ms (0.4-0.5) | identical when the index is exact (the settle and the quiet program checks still run for those units) | render/src/unitanim/controller.cpp: epic 0042 |
| 4 | **Pose calls without the repeated work**: the identity rows written once (ControllerPose::rows and ModulePose::rowsProgram both fill 96 rows), checkProgram once per figure not per mesh, no std::vector per call in paletteOf (skin + rows) and sampleWorld (local + world), rows written straight into the Float4 block | palette 0.54-0.57 + checks 0.19 + the rest about 0.55 | 0.4-0.6 ms (0.2-0.3) | identical if the float operations keep their order (test_pose's byte-equal rows) | render/src/units/pose.cpp, render/src/unitanim/controller_pose.cpp: epic 0042 |
| 5 | **Prepare's per-unit containers**: figIn and drawOf std::maps per unit, the warnings copy, the palette blocks pushed per pose (98 Float4) and then copied again into the plan (out.palette.insert): about 845 KB copied twice a frame | about 0.78 ms outside the parts | 0.3-0.5 ms (0.15-0.25) | identical | render/src/units/draw.cpp: epic 0042 |
| 6 | **One palette upload a frame**: the mask, reflection and scene passes each upload the same 847,500 B palette (0.10 ms each) | 0.20 ms of the 0.30 | 0.2 ms on the render thread (0.1) | identical | render/src/units/draw.cpp: epic 0042 |
| 7 | **eval_curve without the copy of the padded knot vector** (this ticket, done: section 8) | a part of the skeleton sampling | measured in section 8 | bit-identical `[L: test_anim]` | models/src/anim_curves.cpp (not 0042's) |
| 8 | **More of the pass recorded beside the job** (J3's record ahead, extended: the models stage's set-up, the water's CPU part) while the wait is above 0 | up to the wait | 0.3-0.5 ms `[I, not measured]` | identical (recorded, not changed) | server/src/render/srv_render_scene.cpp (0753's design): the Architect |

Cuts 2-6 together: **about 1.6-2.2 ms of the job at the dense view, 0.9-1.2 ms at rest**, all in epic 0042's folders,
all picture-identical by construction; cut 1 alone takes as much and more, but needs a design change of the frame jobs.
After cuts 1-6 the dense view's job would be about 3.7 ms against about 1.5 ms of recording beside it: the wait would
still be about 2.2 ms; the units stage reaches 0 only when the job fits beside the render thread's own work `[I]`.
Not cuts: drawing fewer units or figures, a lower animation rate, skipping the shadow cast: each changes the picture.

## 8. Cut 7, implemented: eval_curve reads the padded knot vector in place

**The change** `[C]` (`models/src/anim_curves.cpp`, commit 84af67dfa): `c5m::eval_curve` (de Boor on the clamped knot
vector T = [0 x (k+1), K(k) .. K(n-1), K(n-1) x k]) built T on every call by copying all n + k + 1 values into a stack
array (a heap vector above 264), then used about 2k + log2(n) of them. It now reads T[x] in place (0 for x <= k, K(x-1)
up to n, K(n-1) above): the same floats in the same operations, so the same bits.

**Identity** `[L, 2026-11-29]`: `models/tests/test_anim.cpp` test_eval_curve_in_place_equals_copy compares it with the
copying version kept in the test, bit for bit: 126,576 evaluations over degrees 0-3, 0-300 knots (past the old 264-value
array), repeated knots, a first knot of one quantum, t below, on, inside and past the knots, dims 3, 4 (quaternion) and
9: 0 differ; the whole test 1,520 checks, 0 failures, also under MSVC ASan. Mutation check: with `x < k` in place of
`x <= k`, 6,169 evaluations differ and the test fails (205 failures). NaN t is not a case: `clip_time` and the pose checks
hand eval_curve finite times only (both versions read out of range on a NaN `[C]`).

**Builders** `[L]` (`perf/evidence/0909/allb0909.sh`, main + the cut at main's pin ac472986a; `tools/exebuild/compiled_by.py`
lists the builders of anim_curves.cpp): **all 22 steps exit 0**, 2026-11-29 16:21-18:19 EST on the workstation, branch
at 9c0a5043c (main 093478acc merged), fresh build folders `F:/c5-64bit-work/0909/builders-a` (log
`F:/c5-64bit-work/0909/allb3/allb.log`): server (build_server, release, offline, DLL archive of ac472986a), models +
test_anim (1,520 checks, 0 failures), render ctest `pose|unit|anim` (44 of 44), units (build + 7 pytest passed), units
extras (14 of 14), unitfeed, unit shadow, sceneshot (--smoke), render tests, farm, forest, fow, overlay, scene shadow,
scene bundle, trigger scene, effect routes (0 failing), walk effects (0 failing). (An earlier try at 16:18 with the
predecessor's build folders failed at configure: section 9's second trap.)

**Before/after** (A/B of two TEST ONLY timer servers from one source, c44bba594 + diag0909.diff + diag0909b.diff, the
cut the only difference: base2 server.exe bcf219dd..., cut2 1db47403...; `ab0909.sh`, product-only jobs in the order
BAAB x 3 on oldpc): `[L, oldpc, 2026-11-29]` **6 launches per arm**, all rc 0, `quiet: alone=True` (other-core share
0.50-0.76, as every oldpc job of the day); the arms interleaved in one order (ab/jobs.txt) but run in two sittings: 2
jobs 12:39-13:05 (base 125502-fbd7, cut 123900-91ad), 10 jobs 17:43-19:38 after RTSS was closed (MC #23190); the 3 jobs
of the RTSS hours are set aside (`F:/c5-64bit-work/0909/ab-rtss`: 131534-4191 done with RTSS open, 132828-ead3
cancelled, 133605-e9d3 failed at its provision verify). Readers: `an0909.py F:/c5-64bit-work/0909/ab --json
F:/c5-64bit-work/0909/ab.json`, `sum0909.py ... --diff product-diag-base,product-diag-cut`
(`perf/evidence/0909/ab-oldpc-an.txt`, `ab-oldpc-sum.txt`). Cut minus base, ms per drawn frame, Welch 95 % interval:

| window | skeleton sampling (d_world) | pose rows (d_rows) | prepare | job | units stage | frame time | fps |
|---|---|---|---|---|---|---|---|
| rest (29 drawn) | -0.104 [-0.150, -0.057] (-8.0 %) | -0.113 [-0.195, -0.031] | -0.138 [-0.266, -0.010] | -0.174 [-0.383, +0.035] | -0.159 [-0.336, +0.018] | -0.30 [-0.93, +0.33] | +3.4 [-3.3, +10.1] |
| pan (38.8) | -0.105 [-0.156, -0.055] (-6.5 %) | -0.098 [-0.189, -0.007] | -0.116 [-0.250, +0.018] | -0.124 [-0.328, +0.080] | -0.113 [-0.290, +0.063] | -0.05 [-0.55, +0.45] | +0.4 [-4.1, +4.9] |
| rest_d (61) | -0.155 [-0.216, -0.093] (-6.0 %) | -0.120 [-0.215, -0.025] | -0.117 [-0.258, +0.024] | -0.127 [-0.313, +0.060] | -0.116 [-0.301, +0.069] | -0.09 [-0.48, +0.31] | +0.5 [-1.9, +2.9] |
| pan_d (61.6) | -0.172 [-0.236, -0.107] (-6.7 %) | -0.151 [-0.255, -0.047] | -0.177 [-0.323, -0.031] | -0.199 [-0.389, -0.010] | -0.184 [-0.364, -0.003] | -0.20 [-0.56, +0.16] | +1.2 [-0.9, +3.3] |

(base: d_world 1.30 / 1.63 / 2.56 / 2.55 ms, units stage 3.06 / 4.03 / 6.48 / 6.46 ms.)

Reading: **the cut takes 6-8 % off the skeleton sampling (0.10-0.17 ms a drawn frame, about 0.4 us of the 6.5-7.6 us
a sample), every window's interval below zero** `[L]`; the whole of it reaches the job and the units stage (-0.11 to
-0.18 ms, the same size as the sampling's change, the interval below zero at pan_d and touching zero in the others).
**The frame rate does not move measurably** (+0.4 to +3.1 %, every interval across zero; oldpc's launch-to-launch sd of
1-6 fps is larger than a 0.15 ms change). Why it moved: eval_curve no longer writes the n + k + 1 knot values (and, above
264, allocates) on every one of the three curve evaluations per bone per sample; what is left of a sample is the de
Boor arithmetic, the compose and the world product. Grade: A by PERFORMANCE.md's count (one machine, one interleaved
order, 6 per arm, quiet and alone), with the two sittings noted; it is a small, real saving, not a frame-rate change.

## Sources

0867's jobs `F:/c5-64bit-work/0867/laptop*` (not in git); this ticket's jobs `F:/c5-64bit-work/0909/setA`, `setB`, `ab`
(set aside: `setB-rtss`, `ab-rtss`; not in git); `research/08-performance/frame-rate-triage.md` 5, 8;
`research/05-graphics-composition/pan-coherence.md` 5.12b, 5.16, 5.20; `unit-server-scene.md` 20; the frame-jobs rules
`server/src/render/srv_frame_jobs.h` (R1-R9).

## 9. Testbed trap met: a cancelled job0909 leaves the product laid

A testbed cancel kills job0909.py without its restore. 2026-11-29 13:34 the MC cancelled 20261129-132828-ead3 in its
product arm (to let 0895 run): tb1-55 kept the beta laid (VP64, vpproxy.ini, the x86 DLL), VP 5.5's DLL set and the
swapped server.exe; the next job stopped at its provision verify (exit 7, nothing run). Repair `[L]`: one functional
job, `perf/evidence/0909/fix0909.py --instance tb1-55 --from-job <the cancelled job>` with the installer shipped
(runbook 4.36): the kept server.exe back, the installer's remove, the DLL back by SHA-256 from the job's work folder, the
standard backup restored, provision verify 0 (job 20261129-134013-5e1a, about 1 min).

**Second trap `[L, 2026-11-29 16:18]`: a CMake build folder belongs to the worktree that configured it.** The resumed
sweep (`allb0909.sh` with the predecessor's `B=F:/c5-64bit-work/0909/builders`, now run from another worktree) stopped
at once: `CMake Error: The source ".../agent-.../render/CMakeLists.txt" does not match the source
"C:/c5-64bit-work/0909/wt/render/CMakeLists.txt" used to generate cache` (server, models and render tests), and the
step `test_anim` "passed" by running the stale binary left in that folder. A take-over of a ticket gives `allb0909.sh` a
new `B=` (here `builders-a`), a full build; an exit 0 of a step that only runs a binary means nothing when the build
step before it failed.

## 10. Cut 3 implemented: the controller skips the quiet units (ticket 5239, U1 of auto-cycle-pan-cost.md 11.5)

Written 2026-12-05 from 07:06 EST by impl-5239 (account A, branch `task-5239-quiet-units` from main f15d0d3c3).

### 10.1 The change `[C: render/src/unitanim/controller.cpp, controller.h]`

What a held unit that is not drawn cost on every frame before (main f15d0d3c3), in `Controller::apply(frame, drawn)`:
the map walk over every held unit with a look-up in the drawn set, the settle test, then in `collect` a second walk
and look-up, and per figure `f.cur` and the virtual `programMayFail()` of its graph instance (a program built and
dropped where it may fail), and a copy of its status into `statuses_`. Each figure's graph instance is its own heap
object, so on a cold cache that is several misses a figure for about 4,500-5,900 figures of about 800-980 held units.

`ControllerOptions::skip_quiet` (default on; off = the rule before 5239 byte for byte, kept as the reference path):
- The controller keeps `unchecked_`, the held units whose quiet check must run on the next frame: a unit is put in it
  when it is created (a new key, or a replacement by Reset, Place or Embark), when any event of the frame reaches it
  (Choice and Steer included), and kept while its settle is pending (a figure in a graphless state draws its chooser's
  rolls every frame, drawn or not); it leaves the set once a frame has worked on it with no settle pending (its quiet
  check or its drawn programs passed, or it failed).
- The frame's work list is the merge, in key order, of the drawn set (held units only) and `unchecked_`; without a
  drawn set, every unit. The bodies of apply's and collect's loops (`frameUnit`, `collectUnit`) run on that list only.
- `statuses()` still lists every held unit in key order: the vector is rebuilt when the held set changed (a new key or
  a removal) or every unit was worked on, otherwise the entries of the units worked on are written in place, found by
  binary search.
- `ApplyCounts::visited` (additive): the units worked on. `quiet_programs` now counts the programs built for the quiet
  units worked on; a checked unit's program is not built again.

Why the outputs cannot change `[C]`: a unit left out is not drawn, so it takes no clock and no step (0450); it has no
settle pending, so settle is a no-op (0441); no event reached it. Its quiet check reads only its figures' `cur` and
their graphs' `program(opts)`, which is const and reads only the instance's clock and the shared immutable shape
(`graph.cpp` `Shape`, 0470; `Graph` is the only `GraphInstance` in the product). Those change only in `enterState`,
`advance` and `restart` (settle, step, create) and the options only in events, settle and step. So the check passed on
an earlier frame against the same state and passes again; a failed unit stays failed until an event replaces or removes
it. Every unit that does change runs the same code in the same key order as on the rule's path, so the clip-instance
ids, the random draws, the triggers' order, the programs' order, the dead-entry lines and every count but
`quiet_programs` are the same. **D242**: nothing the composite pairs or waits on changes (the drawn units' programs and
the frame's camera are the same bytes), and a skipped unit is not drawn, so it shows nothing the interface could
disagree with.

### 10.2 Tests `[L, 2026-12-05, workstation]`

`render/tests/unitanim/test_controller_quiet_skip.cpp` (ctest `c5r_unitanim_test_controller_quiet_skip`), over the real
graph evaluator (bindGraph) and hand-built logic (no game file):
- **quiet_units_not_walked** (the failing-first test): 200 held units (W: 3 figures, Q: 4 figures over an idle graph
  whose program may fail), 5 drawn, no event after frame 1. Frames 2-21: the graphs are asked `programMayFail` 0 times
  and 360 programs are built (the drawn units' 18 a frame). **On main f15d0d3c3 it fails**: 13,640 `programMayFail`
  calls and 8,120 programs over the same 20 frames (`perf/evidence/5239/ff5239.sh`, output
  `perf/evidence/5239/failing-first-main.txt`; main's source by `git archive` with the test cut to what compiles there).
- **skip_quiet_outputs_byte_equal**: two controllers, skip_quiet on and off, 3 seeds x 900 frames, 48 ids of four types
  (W; F, whose fortify graph fails at 1500; Q; R, a roll machine whose idle goes to a graphless state on a roll and comes
  back only on a roll of 0.3, so a unit is hidden with its settle pending), random events (fortify on and off, damage,
  attack, remove, create or replace a failed unit, move, arrive, place, embark, steer, garrison, a work order the bridge
  refuses, kill), a drawn window of 8 sliding like a pan plus a random flicker, a key drawn but never held, every 97th
  frame no drawn set, every 131st an empty set, dt among 0, 1/115 .. 0.3 s. Programs (with clip-instance ids), triggers,
  statuses, the counts and the dead-entry lines are compared on every frame: equal; about 13,000 programs, 165 triggers,
  23,500-24,000 unit-frames skipped a seed.
- **visited_follows_the_changes**: visited is every unit on the creation frame, then the drawn units plus those an event
  reached; a remove and a re-create keep the statuses in key order; no set: every unit; an empty set: none; a refused
  frame (dt -1) reports none.
- **Mutations** (`perf/evidence/5239/mut5239.sh`, `mutations.txt`): no touch on an event (189 failed checks), the pending
  settles dropped from the unchecked set (17,301), the statuses not written in place (799): 3 of 3 caught. (The first
  test version missed the second mutation: its roll machine failed a unit at creation instead of leaving it pending;
  the roll machine now starts in its idle.)
- The render ctest `c5r_unitanim|c5r_units_` 45 of 45 plain (2026-12-05 07:2x, `C:/c5-64bit-work/5239/rb`), with
  test_controller_drawn's drawn-set cases unchanged (they run with skip_quiet on now: its default).

### 10.3 Offline cost: the bench, main against the branch `[L, workstation, an indication (COMMON 23)]`

`render/tests/unitanim/bench_frame.cpp` (0441's bench) gained `--no-skip`, `--rotate N` (the drawn set moves by one held
unit every N frames: units leave and enter it, as in a pan) and `--evict MB` (a buffer of MB megabytes written before
each frame's apply, outside the timing: the controller's data cold, as on the server's render thread, which runs its
whole pass between two frames), and prints the units worked on a frame. Inputs: 0470's huge timeline
(`F:/c5-64bit-work/0470/workstation/bench/timeline.c5anim`, 853 units held), c5h-c's install, mods 1, 2, 3a, VP's
catalogue database of 0327; 1200 frames of 1/115 s, 120 warm-up. Base = main f15d0d3c3's source with this bench
(`perf/evidence/5239/basebench5239.sh`), new = this branch; `perf/evidence/5239/bench5239.sh`, summary `an5239.py`.

- **Warm caches, 0 drawn (main)**: apply 0.034 ms a frame for 853 held units, about 40 ns a unit. **The quiet units cost
  almost nothing while their data is in the cache: the cost is cache misses.**
- **Series A** (2026-12-05 07:1x-07:3x, 32 drawn, fixed, `--evict 64`, 6 rounds, the order turned each round; 4-5 other
  owners' heavy jobs on the machine): apply median main 0.832-0.898 ms (mean 0.870), branch 0.369-0.425 ms and one
  0.732 (mean 0.461); **branch - main, paired by round: -0.41 ms [-0.57, -0.25] a frame (-47 %)**. Units worked on a
  frame: 853 on main, 32 on the branch. The outputs hash (programs, triggers, statuses, pose rows, 1208 frames) is
  `35560d6345d3715a` in all 12 runs.
- **Series B** (32 drawn, `--rotate 4`, one pair before the series was stopped to free the machine): main 0.844, branch
  0.389 ms; hash `7a1c66a1d04a59af` in both: **with units entering and leaving the drawn set the branch's outputs equal
  main's byte for byte too.**
- Warm caches, 32 drawn, one run each: main 0.263-0.268, branch 0.121 ms (the branch's `--no-skip` path 0.351 ms in one
  run among 6 other jobs; not used as the base).

**Expected live gain** `[I]` (corrected 2026-12-05 09:4x by 10.4: the laptop's controller lost 1.58 ms, so the estimate
below, 0.8-1.1 ms, was low, and 5226's 1.5-2 ms was right for the controller; the frame gained less, 10.4): the cut takes the quiet units' cache misses off the controller's part of the units job,
about 0.4-0.5 ms a frame at 853 held units on this workstation's CPU; on 0867's and 5226's laptop (i7-7700HQ, about 2x
slower per unit in 0909's data, section 3) and about 980 held units, about 0.8-1.1 ms. That is below 5226's 1.5-2 ms
estimate (auto-cycle-pan-cost.md 11.5, read from the controller's whole 3.0-3.4 ms, which also holds the feed's close,
AnimRunner's own work and fillFigures). While the units job is longer than the work beside it (5226: join wait 3.9-4.3
ms), the gain goes one for one into the join's wait and the frame. The live A/B decides (10.4).
- **The builders** (`perf/evidence/5239/allb5239.sh`, 2026-12-05, workstation, `[L]`): phase 1 the whole render ctest,
  115 of 115 passed, 0 skipped (07:44-07:53); phase 2 over that c5render: `test_scene_units` 141 of 141 cases,
  `test_units_extras` 14 of 14, unitfeed's pytest 25 passed, trigger scene built, effect routes, units fights, queue,
  records and seed runners 0 failing, unit shadow built (07:54-08:04); phase 4 the render ctest `c5r_unitanim|c5r_units_`
  under MSVC ASan, 45 of 45, 0 ASan reports (08:04-08:31), and `test_scene_units` on its own ASan c5render under
  memcap, 141 of 141 cases, peak 1,683 MB (08:33-08:57). After main was merged (a52400553, 09:3x; its units changes do
  not touch the controller's API): `test_scene_units` 155 of 155 (`perf/evidence/5239/unitsmerged5239.sh`, on F:).
  **Rule A** (MC GO #31674; 2026-12-05 19:42-20:32, alone; the branch with main of 18:58 merged; `allb5239.sh 3`,
  `perf/evidence/5239/rulea-branch.txt`) `[L]`: scenebundle-programs 5 passed, scenebundle-py 42 passed, render-host 318
  passed and 3 failed, offline-equals-live 17 passed and 1 failed. **Neither failure is this change's**: the three
  render-host cases (`test_decal_wiring` install_failure_is_fatal_once) asserted the id D125 in a fatal text that 0859
  had made id-free (main fixed the test at 20:10, ae5bf3380), and the failing bundle, C5H-0742-OVERTAKE_0009_20261204-055050
  (frame 1497 equal, 1547-1897 differ by 23,000-35,000 pixels), fails the same way on main ae5bf3380 alone
  (`perf/evidence/5239/oelmain5239.sh`, 20:35-20:50): **the ten COMPARE lines are byte-identical between main and the
  branch**, and both pass the other 17 bundles. So skip_quiet's pictures equal main's on all 18 bundles of the library;
  OVERTAKE broke on main between 5191's rule A (18:38, b598aaf2a) and ae5bf3380 (left to the MC, #31756).

### 10.4 Live A/B on the laptop, main against the branch (2026-12-05 07:44-09:31, grade A) `[L]`

MC GO #31127 (thread 0136). 5226's form (auto-cycle-pan-cost.md 11.3): laptop testbed copy `tb1-55` (VP 5.5, EXE
26577625), save `C5226-LARGE-T200` (699e9bde..., 980 units held), 0.1b7's installer (132c61b1...) laid silently per arm,
then an x64 DLL and a server.exe laid over it and put back by hash: the same DLL in both arms (778fd342..., built from
5226's pin copies), server.exe **m** = main f15d0d3c3 (28ff5b14...) and **u** = this branch (dab9876a...), both
`build_server --no-proxy --config release` against the same copies (`perf/evidence/5239/srv5239.sh`, 106-108 s). Jobs
`perf/evidence/5239/job5239.py` (5226's job5226.py with these two arms), `series5239.sh`: 6 jobs, orders mu um mu um mu um
(20261205-074312-6e35 .. -091321-3b22), every job rc 0, quiet and alone (foreign cores 0.22-0.24), every swapped file back
by hash, the DLL at the end equal; 16 skips (auto pans) and the drags each launch, lockstep CSV, `render_pass_long_ms=8`.
No controller failure line and 18 LOUD lines in each arm (all `models: ... store drew N instance(s)`, the same in both).
Fetch root `F:/c5-64bit-work/5239/live`. Per-launch means, n = 6 an arm; Welch 95 % and job-paired 95 %.

**The units job by part** (`perf/evidence/5239/units5239.py`, the `units 1s` lines' medians per launch; tables
`perf/evidence/5239/live-units.txt`, `live-units-moving.txt`):

| ms, u - m (paired 95 %) | every second (15 drawn median) | seconds with > 15 drawn (30 median: pans over armies) |
|---|---|---|
| controller (begin A) | 3.14 -> 1.56: **-1.58 [-1.61, -1.55]** | 3.67 -> 2.12: **-1.55 [-1.65, -1.45]** |
| prepare (begin P) | 3.83 -> 3.83: -0.01 [-0.09, +0.07] | 4.68 -> 5.63: **+0.95 [+0.62, +1.27]** |
| the job (job_ms) | 7.97 -> 6.28: -1.69 [-1.88, -1.50] | 9.35 -> 8.73: -0.62 [-0.98, -0.26] |
| join wait, mean | 4.20 -> 2.39: **-1.81 [-1.91, -1.71]** | 5.73 -> 5.12: -0.62 [-0.96, -0.28] |
| join wait, max | 7.27 -> 5.09: -2.18 [-2.36, -2.00] | 8.81 -> 8.22: -0.59 [-0.99, -0.19] |

**The frames** (`perf/evidence/5226/an5226.py --base main`, `perf/evidence/5239/an5239-live.txt` and `.tsv`; 96 auto pans and
the drags an arm):

| ms, u - m | Welch 95 % | paired 95 % |
|---|---|---|
| auto pan, middle mean interval 20.09 -> 19.60 | -0.49 [-1.56, +0.58] | **-0.49 [-0.84, -0.14]** |
| auto pan, median interval 19.56 -> 18.95 | -0.60 [-1.67, +0.47] | -0.60 [-1.23, +0.02] |
| auto pan, middle: lockstep wait 4.59 -> 3.88 | **-0.71 [-1.06, -0.37]** | -0.71 [-0.85, -0.57] |
| auto pan, middle: the server's pass 14.18 -> 13.59 | -0.59 [-1.10, -0.08] | -0.59 [-0.81, -0.37] |
| auto pan, intervals over 25 ms a pan 5.53 -> 5.28 | -0.25 [-2.06, +1.56] | -0.25 [-1.20, +0.70] |
| auto pan, first interval 52.50 -> 54.90 | +2.40 [-2.58, +7.37] | +2.40 [-0.82, +5.62] |
| drag, middle mean 25.60 -> 23.39 | -2.21 [-5.20, +0.78] | **-2.21 [-3.60, -0.82]** |
| drag, middle: lockstep wait 5.49 -> 4.15 | **-1.34 [-2.28, -0.40]** | -1.34 [-1.91, -0.77] |
| drag, middle max 61.08 -> 50.08 | **-11.0 [-20.7, -1.3]** | -11.0 [-17.6, -4.4] |

Reading:
- **The cut does what it says** `[L]`: the controller's part of the units job is 1.55-1.58 ms shorter (about half of it),
  at rest and while moving, and at rest the job and the join's wait shrink by the same amount (-1.7 / -1.8 ms). This is
  5226's estimate (1.5-2 ms of the controller), larger than this section's offline reading (10.3: 0.4-0.5 ms on the
  workstation's faster CPU with 853 held units; the laptop's misses cost more). The estimate of 10.3 was low.
- **While the camera moves, prepare grows by about 0.95 ms with the cut** `[L]`, so the job and the wait shrink by only
  0.6 ms there, and the auto pan's frames by about 0.5 ms (-0.49 ms paired; the Welch interval crosses 0): the frame's
  lockstep wait -0.71 ms, the server's pass -0.59 ms. Why prepare grows is **not established** `[I]`: prepare now starts
  about 1.5 ms earlier in the job and overlaps more of the render thread's record-ahead (the terrain, the middle stretch)
  and the predraw of the moving camera, whose memory traffic it shares on the laptop's 4 cores; at rest that work is
  smaller and prepare does not move. What would confirm it: the job's prepare with frame jobs inline (`fj0`, section 6)
  in both arms, or 0909's timer server's per-part split while moving.
- **Drags gain more** (-2.2 ms a middle frame paired, -11 ms on the worst frame), auto pans little; the auto pan's first
  frame (the selection's Lua, 5226 (5)) does not move (+2.4, interval across 0).
- Per PERFORMANCE.md: grade A (one machine, one interleaved order, 6 an arm, quiet and alone). **Claimed: the units job
  -1.7 ms and the join wait -1.8 ms a frame at rest, -0.6 ms while moving; the auto pan's frame -0.5 ms (paired only).**
  Not claimed: a change of the auto pan's intervals over 25 ms (-0.25, across 0), its p95 or its first frame.
- U1 alone leaves most of the +5.5 ms gap to stock (11.3) in place; the levers that act on the moving frames are U2
  (prepare split) and U3 (more recording beside the job), and the new prepare growth while moving is a reason to measure
  U2 on top of U1, not on main.

## 11. U2 step 2: the evaluation as the frame job's pure range, helped at the join and by the idle worker (ticket 5250)

impl-5250, 2026-12-06 10:05-, branch `task-5250-units-evaluate-range` (from main 70092c905, which has 5240's step 1 at
beaae1ed5). The Architect's design: [architect-2026-12-05-units-prepare-split.md](../07-architecture-decisions/architect-2026-12-05-units-prepare-split.md)
sections 5, 6 and 9 (step 2); step 1 is [auto-cycle-pan-cost.md](auto-cycle-pan-cost.md) 12. Marks: `[C]` read in the
branch's code, `[L]` run here (the workstation, offline, no game), `[I]` inferred.

### 11.1 The pure part, read for statics first (the design's risk 1) `[C]`

Everything the evaluation (`evaluateUnit`, draw.cpp) reaches: `evaluatePose` (pose.cpp) -> `sampleWorldWith` /
`programWorldWith` / `paletteOfWith` (pose.cpp) -> `c5m::eval_curve`, `clip_time` (models/src/anim_curves.cpp),
`compose_transform`, `world_from_local`, `mul` (models/src/anim_pose.cpp), the rows and header helpers (`identityRows`,
`copyRows`, `paletteHeader`, `staticCb0`, `yawRows`). **No static, `thread_local` or `mutable` state in any of them**
(`grep` of anim_curves.cpp, anim_pose.cpp: none; pose.cpp / pose.h: only `kWorldMemo`, a constant, and `ClipLess::less`,
a static function). `eval_curve` reads the curve's knots and controls in place (0909's cut 7) and writes only `out`;
`world_from_local` resizes the caller's `world` (the claimer's scratch) and builds its error text only on a refused parent
order, which `buildPoseModel` already refuses at the resolve. Shared writes of one item: its own `UnitSlot` (palette
region, its draws' cb0 slots, its status) and the claimer's `PoseScratch`; a Reuse item reads an earlier item of the same
unit in the same scratch, so an item is a unit, never a mesh. The only allocation left on the evaluation's path is a
failure's message (the status text), as in step 1. So R5 (a)-(c) hold for the units' items by reading; the frozen check
and the byte-equal runs below test it.

### 11.2 The change `[C]`

- **The pool** (`server/src/render/srv_frame_jobs.{h,cpp}`): `FrameJob::range(n, fn)`, callable only inside the job's
  function (else a misuse, LOUD, run as a plain loop). Fewer than 4 items, help 0, or no helper possible (the job runs
  inline at the join and no worker may help): the plain loop on the job's thread, slot 0 (the reference, no atomics).
  Otherwise the range opens under the pool's mutex (a pool-wide number per range), the joining render thread is woken
  through `m_cvDone` and an idle worker through one help ticket; items are claimed by `next.fetch_add(1)`; the job's
  thread is slot 0, helpers take the lowest free slot of 1-3 (the render thread first). The close (the job's thread,
  once no item is left) marks the range closed, removes its tickets and waits on `m_cvRange` until no helper is
  registered (R10); `range_close_ms` is that wait. A ticket a worker took before the close but registers after it finds
  no open range of its number and runs nothing (`helpLate`). An item that throws stops the claims; the job's thread
  rethrows the failure of the lowest index (every lower index was claimed before it and runs to its end, so this never
  depends on timing). Helpers run under the job's MXCSR (R7) and are the threads the busy watch already counts.
  `FrameJob::runRange` is the seam's runner: `current()->range` inside a job, else the plain loop. The header's R5 is
  amended and R10 added as the design's 5.3 words them.
- **The join** (`FrameJobs::join`): waits as before; woken also by an open range with items left, it registers, takes
  items, unregisters and waits again for the job's end (emit and the job's tail). `joinWaitMs` stays the sleep only;
  the time in items is `FrameJobResult::joinHelpMs`. D242 untouched: the join is unconditional (R3), no camera, pairing
  or clock changes.
- **The key** `render_frame_jobs_help = auto | 0 | join | all` (server.cfg beside `render_frame_jobs`; `srv_render_host.cpp`,
  `SceneOptions::frameJobsHelp`, the pool's `Options::help`; no installer option, D255 by the MC). auto = **join on 4
  physical cores or fewer, all above** (`FrameJobsPhysicalCores`: `GetLogicalProcessorInformationEx` RelationProcessorCore,
  so the laptop's i7-7700HQ, 4 cores and 8 threads, gets join) `[I]` until the series of 11.5 runs. The pool's note at
  start: `frame jobs: help <0|join|all> (render_frame_jobs_help, ticket 5250): ...`. The players: a bundle records the
  resolved value (`render_frame_jobs_help`, never "auto"; absent = 0), sceneshot's TEST variable
  `C5_SCENESHOT_FRAME_JOBS_HELP` (auto / 0 / join / all) replaces it (rule A's arms).
- **The units host** (`srv_units_scene.cpp`): the renderer's evaluate runner is `FrameJob::runRange`; `units 1s` gains
  `range_items=<job>/<join>/<worker>` (units evaluated by each claimer in the second), `join_help_ms` (the render
  thread's mean time in items per job) and `range_close_ms=<mean per range>/<max>`.
- **The frozen check** (`units.h FrozenCaches`; design 5.3): armed, prepare freezes the caches around the evaluation and
  every call that could change one asks first: `UnitRenderer::rowOf` / `loadRow`, `ModulePose::rows`, `rowsProgram`,
  `resolve`, `resolveProgram`, `model` (so `bindAll`, `clipDuration`), `clipFor`, `memoRows`, `resolveMemo`, and
  `ControllerPose::setProgram`, `clearPrograms`, `rows`, `resolve` (the evaluation points into the programs: risk 3). A
  call while frozen is counted and handed to the handler; the server arms it in runs whose owner checks are fatal (the
  TEST key `render_test_frame_jobs_jitter=1`) with `FrameJobsReportViolation` (counted with the owner violations, LOUD,
  fatal there). Not armed (the product): one relaxed load per call, nothing frozen.

### 11.3 Tests `[L, 2026-12-06, workstation (24 physical / 32 logical cores), offline]`

- **Failing first** (`perf/evidence/5250/ff5250.sh`, `failing-first.txt`, 10:26): this branch's `frame_jobs_test.cpp`
  against main b250ca8ca's pool does not build (20 errors: no `ParseFrameJobsHelpKey`, `kFrameJobsHelp*`,
  `FrameJobsPhysicalCores`, `FrameJob::range` ...).
- **The pool** (`server/tests/render/frame_jobs/frame_jobs_test.cpp`, `test_frame_jobs.py`; `fj5250.sh plain|asan`):
  plain and ASan (MSVC) each `frame_jobs_test: OK (6828 checks)`, pytest 7 passed, 0 ASan reports. New cases: the key
  (auto by physical cores, 0, join, all; ten refusals); a range of 0, 1, 3 (no range), 4, 5, 17 and 1,000 items, each
  item once; a late help ticket (a worker held 40 ms) runs nothing (`tickets 1, late 1, worker helps 0`); items 9, 21
  and 30 throw: item 9 reported in 30 of 30 jittered runs, the uncaught case fails the job with it, a 3-item plain loop
  throws its first; the close waits for a helper inside a 40-ms item (`close 41.4 ms, join help 43.4 ms, join wait 2.9 ms,
  job 46.5 ms`: the help is not counted as asleep); `stop()` during a 64-item range (every item once, then the next job
  inline with no range); `range()` from outside the job (misuse counted, plain loop); the frozen child
  (`FrameJobsReportViolation` with fatal checks: exit 0xF1); and **byte-equality**: 160 frames of a pure denormal
  arithmetic range (0-40 items, half through `runRange`, FTZ/DAZ set after the pool started so a helper without the
  job's MXCSR would differ, which the test's sensitivity check shows) equal to the serial loop with help 0, join, all and
  all + jitter (4 seeds x 60 frames); items job/join/worker: help 0 3174/0/0, join 1649/1525/0, all 1145/1076/953; under
  the jitter join 26, worker 40 items; 144 tickets, 2 late; close max 0.030 ms.
- **The units over real art** (`render/tests/units/test_evaluate_range.cpp`, ctest `c5r_units_test_evaluate_range`, the
  pool compiled into the test as the server compiles it; 5240's scene rig moved to `prepare_rig.h` unchanged, and
  `test_prepare_phases.cpp` still passes with it, 81 s; `t5250.sh plain`, `tests-plain.txt`, 10:4x): the split renderer
  prepares 1-3 wrap copies inside one frame job (each prepare opens and closes its own range: risk 4) with
  `FrameJob::runRange` as its runner, the reference on the test's thread; every plan equal field by field and the palette
  byte for byte, 2 x 30 frames (controller) or 2 x 25 (module) an arm, the frozen check armed throughout:

  | source, arm (workers, help, jitter, the render thread's own work before the join) | calls | jobs inline | ranges | items job / join / worker | close max ms |
  |---|---|---|---|---|---|
  | controller, 1 claimer (1, 0, jitter, 0) | 118 | 19 | 0 | 2695 / 0 / 0 | 0 |
  | controller, 2 claimers (1, join, jitter, 0) | 124 | 21 | 81 | 2681 / 28 / 0 | 15.7 |
  | controller, 3 claimers (2, all, jitter, 0) | 123 | 23 | 123 | 2656 / 27 / 50 | 16.6 |
  | controller, 2 claimers (1, join, no jitter, 1.5 ms) | 118 | 0 | 118 | 1215 / 1317 / 0 | 0.228 |
  | controller, 3 claimers (2, all, no jitter, 1.5 ms) | 117 | 0 | 117 | 908 / 854 / 778 | 0.349 |
  | module, 2 claimers (1, join, jitter, 0) | 100 | 20 | 58 | 2200 / 56 / 0 | 14.4 |
  | module, 3 claimers (2, all, jitter, 0) | 97 | 15 | 97 | 2136 / 9 / 59 | 15.7 |
  | module, 3 claimers (2, all, no jitter, 1.5 ms) | 97 | 0 | 97 | 745 / 835 / 574 | 0.182 |

  Frozen-check violations while the ranges were open: 0 (controller and module). **frozen_check_fires_on_planted_write**:
  `ModulePose::rows` and `ControllerPose::rows` called inside the last item (on whichever thread ran it) are 2 violations
  through `FrameJobsReportViolation` with their LOUD lines; the same calls after prepare, and the planted calls with the
  check not armed, count nothing; the plans stay equal. 2 of 2 cases pass.
  Reading `[L]`: without the jitter and with the render thread arriving at the join while the job is still in its resolve
  (as the server's does, about 3.5 ms after the fork on the laptop), the claimers share the units about evenly and the
  close waits at most 0.18-0.35 ms on the workstation (the design's bound, one unit's evaluation, about 0.3 ms; the bar is
  < 0.5 ms on the laptop). Under the TEST jitter the close waits up to 17 ms: a helper sleeps between two of its items
  while registered (Sleep(1-2) is 15.6 ms at Windows' default timer resolution), which is the interleaving the jitter is
  there to take, not a product cost. With the render thread joining at once (the jittered arms) a fifth to a third of the
  jobs ran inline at the join (R4), where the join has no range to help and only a worker can.
  Correction note (2026-12-07, ticket 5130, unit-combat-server.md 18.95 (8)) `[C]`: the check `items[1] > 0` for the
  jittered help arms is a timing check. The arm `module, 3 claimers (2, all, jitter)` (join 9 items above) took 0 at
  the join once, in a full Release render ctest beside two other plain GAPs (items 2127 / 0 / 77; everything else in the
  test passed), and passed 5 of 5 alone again: 1 failure in 6 runs.
  **Fixed (2026-12-07, ticket 5351, impl-5351a; branch task-5351-evaluate-range-timing)** `[L]`. Why it failed `[C: the
  pool, srv_frame_jobs.cpp]`: every helper is opportunistic; the join helps only once its jitter sleep (0-5 ms, 15.6 ms
  at the default timer resolution) is over and the render thread is scheduled again, and the job's own thread may
  finish the range (n is the units of one prepare) before that, every time in an arm: under CPU load the join took
  nothing in a whole arm. The check now holds one range an arm (`HelperGate` in the test's
  evaluate runner): in the first range in which an expected helper that has not yet taken an item can come (n >= 4;
  the join only when the job is not inline at the join), each claimer waits after its first item until every expected
  helper has taken one (bounded 30 s; the wait follows the item's work, so plans are unchanged). Every other range keeps
  the jitter's interleavings. New exact check: job + join + worker items == the items asked for, in every arm. New
  negative case `helper_gate_ends_on_an_absent_helper` (a worker expected with help join: one timeout after 300 ms,
  every item once). The plans-equal and frozen checks are unchanged.
  Results (Release clang-cl, single-target build in `C:/c5-64bit-work/5351/rb`, runs through `c5r_test_launcher` and
  quietlock; load = `perf/evidence/5351/load5351.py`, 5291's form, 32 busy below-normal processes on the 32 logical
  CPUs; `perf/evidence/5351/gap5351.sh`, summary by `sum5351.py`, results in `perf/evidence/5351/results.txt`):
  failing first, main 7637366ca's test under the load: **failed on the first run** (`module, 2 claimers (1, join,
  jitter)`: items 2256 / 0 / 0 over 95 ranges, 47 of 50 jobs on the worker; 15:35-15:37 EST). The fixed test: **20 of 20
  alone** (62-91 s a run, 15:13-15:35) and **20 of 20 under the load** (94-205 s a run, 15:37-16:21); one or two held
  ranges an arm (two when the first held range ran inline at the join, where only the worker can help); the fewest
  items over the 40 runs in a jittered arm: join 4, worker 4 (without the held range the join could have taken 0 there,
  as in the failing first); job + join + worker == asked in every arm of every run; the negative case 40 of 40 (one
  timeout, 301-375 ms). Under the load the close max reached 276 ms (a helper descheduled inside an item; test only, the
  no-load figures above stand). Remaining non-determinism, stated: in a help-join arm the join can help only in a job
  that runs on the worker; if all 50-60 jobs of an arm ran inline at the join the check would still fail (the test then
  prints "every job ran inline at the join"); 0-33 of 50-60 were inline per jittered help arm in these 40 runs.

### 11.4 Not verified, and builders run

Run `[L, 2026-12-06 10:45-10:51, allb5250.sh 1 and the start of 2]`: the whole render tree (clang-cl Release, into
`C:/c5-64bit-work/5250/rb`) and its units ctest `c5r_unitanim|c5r_units_` 47/47; `build_units_tests.py` and
test_scene_units 183/183. The chain was stopped there for the 0136 order (step (c)'s LTO links); the rest is
`allb5250.sh 2b` and `4`. `2b` `[L, 12:06-12:12 and 13:16-13:47]`: units extras 14/14, unitfeed (build, pytest 25
passed), trigger scene, effect routes 0 failing, units fights / queue / records / seed 0 failing, unit shadow, scene
shadow, fow, forest, overlay scene and farm fields builds OK (each step through quietlock run; the steps resume after a
stop by `allb/<step>.ok` markers); `[L, 15:08-15:24]` sceneshot (`--smoke` OK), the scene-bundle tests' and the
render-host tests' builds OK: **phase 2b OK**. ASan `[L, 15:24-16:03, allb5250.sh 4 step render_asan]`:
c5r_units_test_evaluate_range under MSVC ASan passed (1,900 s, **0 ASan reports**): every plan byte-equal in all eight
arms, 0 frozen-check violations, the planted write caught; under ASan the no-jitter close max is 1.4-2.1 ms (ASan's
instrumentation makes one unit's evaluation several times slower), the jittered arms 15-48 ms (`tests-asan.txt`).
The units' ASan suite `[L, 2026-12-07 03:25-03:50, impl-5250r, allb5250.sh 4 on the branch @755c7a8e4 = fe1cb01af +
main merged, a plain GAP on 0136 #34691-#34702]`: `build_units_tests.py --asan` OK (61 s), **test_scene_units under
MSVC ASan 183 of 183 cases passed, 0 AddressSanitizer reports**, memcap peak 1,655 MB of 8,192
(`perf/evidence/5250/units-asan-r.txt`). (Corrected 2026-12-07; was: "Not run: the chain was stopped for 0136's
overload stop, MC #33539".) All builder logs: `perf/evidence/5250/allb-log.txt`.

- **Live**: nothing of this ticket ran in a game: no server.exe run with the key, no `units 1s` line with the new
  fields read; the per-machine default of `render_frame_jobs_help` is the design's expectation `[I]` (11.5).
- **server.exe** builds `[L, 2026-12-07 05:27-05:31 EST, impl-5250r, plain GAP 0136 #34730-#34742]`: the branch with main
  09dc372b0 merged (446e1ba4a) against the lock's x64 b2690b0e1, `--config debug` without `--deps` (no build_all folder
  at that commit existed on C: or F:, so the DLL and its libraries were built too; debug has no whole-program link, MC
  #34722), `perf/evidence/5250/srv5250.sh debug`: build_all OK in 72 s (smoke "Release-5.5-83-gb2690b0e1d Copy", 22
  majors), server OK in 138 s, proxy OK (purity 98/98), `build_server: OK in 276 s` (`server-build-r.txt`). A release
  (LTO) server.exe of this branch was not built. (Corrected 2026-12-07; was: "not built here (its build needs a DLL deps
  build at the lock's pin)".)
- **Rule A and the units' ASan suite: NOT RUN in impl-5250's pass** (handed back 2026-12-06 16:1x on the MC's word
  #33550: the slot (f2) was hours away); both run by impl-5250r on 2026-12-07 (the ASan suite above, rule A in 11.4a
  below). The commands as written for that worker, from the worktree `C:/c5-64bit-work/5250/wt`
  (branch `task-5250-units-evaluate-range`; merge main first), with `C5_JOB_OWNER`/`C5_POOL_OWNER`/`C5_QUIETLOCK_WHO`
  set, `RULE A START 5250` / `RULE A END 5250` on 0136 around the first, a plain GAP around the second:
  - `python -I tools/testrun/testrun.py -- bash perf/evidence/5250/allb5250.sh 3` (about 90 min; out
    `C:/c5-64bit-work/5250/ra`, logs copied to `C:/c5-64bit-work/5250/allb/<arm>-logs`). Expected: arm ra0
    (`C5_SCENESHOT_FRAME_JOBS=2`, help 0) `run_all: OK: 4 suite(s) passed`, as main's own rule A at the time (5240's of
    2026-12-06: render-host 326 passed, now plus this branch's 8 new key cases; scenebundle-programs 5; scenebundle-py 42;
    offline-equals-live 17 passed, 1 xfailed by 5262's KNOWN_GAPS); arms raj, raa, raaj (help join, all, all + jitter):
    offline-equals-live alone, the same 17 passed / 1 xfailed each, every bundle byte-equal. The step's `uniq -c` lines in
    `allb/allb.log` must show `frame jobs help <arm's value> (TEST: C5_SCENESHOT_FRAME_JOBS_HELP)` (else the arm did not
    take: not a result).
  - `python -I tools/testrun/testrun.py -- bash perf/evidence/5250/allb5250.sh 4` (about 20 min; its first step is
    skipped by `C:/c5-64bit-work/5250/allb/render_asan.ok`, which passed at 16:03): `build_units_tests.py --asan` into
    `C:/c5-64bit-work/5250/units-asan` and test_scene_units under memcap 8192 MB: expected `183 of 183 cases passed`,
    0 ASan reports (5240's run: 175/175 then, 183 on main now).
  The build trees of this pass were deleted after the hand-back's checks (MC #33550); both runs build their own.
- The jittered `range_close_ms` (up to 17 ms) is a TEST-only figure; the product's bound (without the jitter) was seen
  only offline on the workstation (0.18-0.35 ms), not on the laptop.
- Whether the render thread arrives at the join early enough to help in a real frame (the design's 6: 3.5-4 ms after
  the fork against the range opening 3-4 ms after it) is not measured; `join_help_ms` and `range_items` of the series
  answer it.

### 11.4a Rule A: PASS `[L, 2026-12-07 03:50-05:04 EST, impl-5250r, workstation, alone in a RULE A slot on 0136 (#34703-#34717)]`

Branch @cc18aeb2f (fe1cb01af + main merged at 755c7a8e4), `python -I tools/testrun/testrun.py -- bash
perf/evidence/5250/allb5250.sh 3`, exit 0, run_all's own priority window; record `perf/evidence/5250/rulea-r.txt`.

| arm (`C5_SCENESHOT_FRAME_JOBS=2`) | render-host | scenebundle-programs | scenebundle-py | offline-equals-live |
|---|---|---|---|---|
| ra0, help 0 | 351 passed (main's 343 + this branch's 8 key cases) | 5 passed | 42 passed | 17 passed, 1 xfailed (KNOWN_GAPS) |
| raj, help join | | | | 17 passed, 1 xfailed |
| raa, help all | | | | 17 passed, 1 xfailed |
| raaj, help all + jitter | | | | 17 passed, 1 xfailed |

Expected and found: the same counts in every arm, so every bundle replays equal to live with each helper setting (R5 as
amended: the plan does not depend on who takes the items). **The script's own arm check did not work:** its grep for
`render_config: frame jobs help` in run_all's logs found nothing, because test_offline_equals_live.py captures the player's
output and shows it only on a failure (negative result; runbook 2.4 "Proving an arm took"). The environment reaches the
player `[C: run_all.py env0 = dict(os.environ, ...); the test's subprocess.run passes no env=]`, and inside the same slot
`perf/evidence/5250/armproof5250.sh` ran the player run_all built on C5H-0301-HUGE_0350 with each arm's environment and the
test's command line: each arm printed its `frame jobs help 0 / join / all` line (raaj also the jitter's LOUD line) and 8 of
8 frames colour EQUAL and depth EQUAL, byte-equal to the server's own dump `[L]`.

### 11.5 The live series and its analysis plan (NOT RUN in this pass)

The workstation has no game runs until 5229 lifts its stop, and the laptop needs MC-B's window; so the key's per-machine
default stays the expectation of 11.2 `[I]`, and nothing below is measured yet.

- **Script**: `perf/evidence/5250/job5250.py` (job5226 with three arms: `z` help 0, `j` join, `a` all; the same
  server.exe and x64 DLL from this branch laid over 0.1b7's installer in every arm, one server.cfg line apart), 5226's
  form: the laptop, the mid save (Large T200), 16 auto cycles and a drag per arm, n = 6 jobs an arm with the order
  rotated (zja, jaz, azj, ...), grade A (quiet and alone); one series of the same on a second machine (oldpc, 4 cores /
  8 threads: also join under auto; or the workstation, all under auto).
- **Read per arm first**: the pool's note names the arm's value; `units 1s` shows `range_items` with join > 0 in arms j
  and a and worker > 0 only in a (an arm whose helpers took nothing is not a result). The reader
  `perf/evidence/5250/unitsline5250.py <render.log>...` does both checks and prints per arm the median / p90 across seconds
  of prepare, the job, job_ms, join_wait_ms, join_help_ms and range_close_ms, all seconds and the heavy ones (> 15
  drawn) (`--self-test` on a sample line passes, 2026-12-06 `[L]`); the frame intervals and the EXE's insertion-publish
  come from 5226's `an5226.py` as in 5239's series.
- **Bars** (the design's 9, step 2, for the arm that becomes the default): prepare (`begin_ms`'s third part) down by
  >= 1.0 ms at the median second and >= 1.5 ms in the seconds with more than 15 drawn; `join_wait_ms` down by the same
  within 0.3 ms; the auto pan's middle mean interval down with a paired 95 % interval that excludes 0 (an5226's pairing
  by job); the EXE's insertion - publish p50 not up by more than 0.2 ms (the helpers must not take the EXE's cores);
  `range_close_ms` max under 0.5 ms. If `all` is not better than `join` beyond the spread (paired interval of a - j
  across 0), the default is `join`. Statistics per docs/briefs/PERFORMANCE.md: per-arm medians, Welch and paired 95 %
  intervals, the reason the numbers moved (`join_help_ms` against the drop in `join_wait_ms`).
- **Expected** `[I, design 7]`: 1.0-2.0 ms off the job at the laptop's median, 1.5-2.9 ms in army pans; the first row
  (1.0 / 1.5 ms) if step 1's open question (prepare grows while moving: memory traffic or a shared core) also slows a
  helper.

**The live result, as shipped (ticket 5522, 2026-12-12, w1-0686) `[L]`.** The arm series above (z / j / a) was not run;
5522's camera-move baseline measured the shipped default instead: 0.1b8h1 (which carries 5239, 5240, 5250 and 5298) and
main against stock on the laptop's VP 5.5.1 copy `tb1-551`, the same Large T200 save as 5226 and 5239 (kit save
699e9bde...), 6 interleaved jobs, n = 6 launches an arm (auto-cycle-pan-cost.md 14.3; `perf/evidence/0686/c1/large/`).
render.log's `units 1s` lines, medians across about 312 seconds a launch (`perf/evidence/0686/c1/beginparts5522.py`):

| ms | build + fog (A) | controller (B) | prepare (P) | job | join wait mean / max | join help | animated drawn |
|---|---|---|---|---|---|---|---|
| 0.1b7 (5226's series, 6 launches) | 0.88 | 3.21 | 3.86 | 8.0 | 4.2 / 7.2 | - | 15 |
| 5239's branch (its series, 6) | 0.85 | 1.56 | 3.82 | 6.3 | 2.4 / 5.1 | - | 15 |
| 0.1b8h1 (6) | 8.68 | 1.64 | 2.01 | 12.6 | 8.3 / 12.0 | 0.95 | 30 |
| main (6) | 8.71 | 1.66 | 2.03 | 12.6 | 8.3 / 12.0 | 0.95 | 30 |

- The pool runs `help join` (range items in job 1's h launch: 239,673 taken by the job, 234,151 at the join, 0 by the worker, over 311 seconds;
  `unitsline5250.py`), as
  11.2 expected for the laptop. Prepare is 3.8 -> 2.0 ms, so 5240 + 5250 take about 1.8 ms off it (the bar of 9: at least
  1.0 ms at the median: met), on top of 10.4's controller cut (B 3.2 -> 1.6 ms).
- The job as a whole did NOT shrink: part A grew from 0.9 to 8.7 ms. `[I, strong]` This is the `[Extras]
  FixUnitPlacement` extra, on since beta 8 (D392): about 38,600 root overrides and 46,300 foot-radius unit-frames a second
  on this save, against 0 in the 5226 and 5239 logs (the extra was off there). The join wait follows the job (8.3 ms).
  Confirmed on the huge save (5522's h0 arm, n = 6, auto-cycle-pan-cost.md 14.4) `[L]`: with `FixUnitPlacement = 0`
  part A is 7.55 -> 0.70 ms, the job 9.26 -> 3.35 ms, the join wait 2.84 -> 0.00 ms; the frame while moving -1.02 ms
  [-1.73, -0.31]. Its Large-save share is not measured.
- Animated units drawn, median 15 -> 30: the camera's course, not the build (corrected 2026-12-23, ticket 6012, section
  11.7; this read "doubled, every second; not explained"). The rows above are therefore not medians over the same views.

### 11.6 Part A's FixUnitPlacement cost: the split and the cache (ticket 5531, w2-0686, 2026-12-12)

**The split** `[L, laptop tb1-551, one launch, grade B]`: job `20261212-145306-47b6`, arm a = 0.1b8h1 with main + the
extra's `place 1s:` note (server 65978c7e6, DLL lock 623567bc1) laid by hash, Large T200 save (699e9bde...), 5522's job
(16 auto pans + drags + one far jump), 311 s, medians across seconds (`perf/evidence/0686/5531/place5531.py`,
`perf/evidence/0686/c1/beginparts5522.py`): part A 8.54 ms (5522's main 8.71), job 12.40, join wait 8.13 / 11.93 max;
inside the extra per frame (its own clock on 1 frame in 8): unit() 7.11 ms = 534 ground signatures 6.52 ms (12.2 us each)
+ 0.58 ms for 798 land unit-frames (std::map rest state, plotCentre, the choice); beginFrame's sweep 0.07 ms; picks 0.
Outside the extra 1.36 ms of part A. Method and the fix: research/05-graphics-composition/extras-units.md 4982.12.

**Why the numbers should move** `[I]`: the fix removes the signatures (6.52 ms) from every frame without a height write
and replaces the map and per-unit plotCentre by one hash lookup and cached values: expected part A about 1.5 ms.

**The live A/B** `[L, laptop tb1-551, grade A, 2026-12-12 15:19-17:54 EST]`: jobs `20261212-151807-286b`,
`-154436-2c08`, `-161049-11a7`, `-163633-33ca`, `-170222-7aa8`, `-172820-8e99`, orders hnz nzh zhn hzn znh nhz, every job
rc 0, disturbed_by empty, DLL, m set and VP64Options.ini back by hash. Arms: **h** = 0.1b8h1 (VP 5.5.1) as installed,
**n** = h with the fix's server build (d58c3f7fe, lock 623567bc1) laid by hash, key at its release value 1, **z** = h with
`FixUnitPlacement = 0` in the instance's options file. Same Large T200 save and job as 5522 (14.3). Foreign cores
0.333-0.361: the MC counted jobs under 0.40 for this series only (#42093; #41658's rule is 0.35; MsMpEng 220-236 cpu-s a
job is what grew). Jobs 5 and 6 show `outside_is_own=False` because the testbed's quiet record misses the job's own THIRD
EXE (pids 1828, 7420; no outside game) `[L]`. n = 6 launches an arm; Welch 95 % and the job-paired difference (n = 6):

| measure (camera moving, per-launch means) | h | n (fix) | z (key off) | n - h | n - z |
|---|---|---|---|---|---|
| units part A, ms | 9.00 | **1.41** | 1.05 | -7.59 [-7.90, -7.28], paired -7.59 [-7.88, -7.30] | **+0.37 [+0.33, +0.40]**, paired +0.37 [+0.33, +0.41] |
| units job, ms | 12.98 | 6.93 | 6.48 | -6.05 [-6.47, -5.63] | +0.46 [+0.27, +0.64] |
| join wait mean / max, ms | 8.51 / 12.2 | 1.53 / 4.3 | 1.07 / 3.6 | -6.98 [-7.29, -6.67] / -7.90 | +0.45 [+0.38, +0.53] / +0.74 [+0.54, +0.94] |
| extra's signatures a frame / own time a frame | 534 / 7.1 ms (series a) | **0 / 0.30 ms** | - | | |
| F1 EXE frame mean, ms | 23.16 | **20.21** | 20.23 | -2.95 [-3.45, -2.46], paired -2.95 [-3.33, -2.57] | -0.02 [-0.46, +0.42] |
| F1 p50 / p99, ms | 22.5 / 35.3 | 19.2 / 32.3 | 19.2 / 33.7 | p99 -3.0 [-4.7, -1.3] | p99 -1.3 [-3.3, +0.6] |
| F2 world-update 1 % low, fps | 20.16 | **22.34** | 20.18 | +2.18 [-0.79, +5.15] | +2.16 [-0.90, +5.22] |
| F2 0.1 % low, fps | 7.34 | 7.77 | 6.99 | +0.42 [-1.35, +2.19] | +0.77 [-0.81, +2.35] |
| F2 world updates a second | 44.3 | 50.6 | 50.6 | +6.3 [+5.1, +7.4] | 0.0 |
| F3 freezes over 50 ms | 0 | 0 | 0 | | |

The acceptance's bound (part A with the key on within 1 ms of the key-off arm) is **met**: +0.37 ms, the interval's top
+0.41. Against stock, from 5522's series of the same morning (14.3: stock 16.15 ms, F2 1 % low 24.5 fps; another series,
an indication only): n's frame +4.06 ms over stock (h's was +6.39 there), n's 1 % low 22.3 fps = 91 % of stock's.
**Why it moved** `[C+L]`: the extra's own time fell 7.11 -> 0.30 ms a frame (signatures 534 -> 0 at rest; nothing writes
heights in place while the camera moves), so part A fell by about that (-7.59). The join wait falls with it (-6.98): the
units job is no longer the pass's last worker, so the EXE's lockstep wait for the server shrinks; the frame drops less
(-2.95) because the rest of the pass and the EXE's own frame overlap the job. The residue against the key-off arm (+0.37
ms part A) is the extra's remaining per-unit work (798 hash lookups and cached answers, about 0.30 ms) plus applying its
overrides. n and z draw the same frame time (-0.02 ms [-0.46, +0.42]).

**Trend against the foreign load** (MC #42093; `perf/evidence/0686/5531/trend5531.py`): per-job paired deltas against
foreign cores 0.333-0.361, least-squares slope per 0.01 core with its 95 % interval: n - h frame -0.06 [-0.48, +0.37] ms,
1 % low +0.48 [-2.41, +3.37] fps, part A -0.16 [-0.40, +0.08] ms; n - z frame +0.08 [-0.34, +0.50], 1 % low -0.95
[-4.41, +2.51], part A +0.02 [-0.01, +0.06]; z - h frame -0.14 [-0.43, +0.16], 1 % low +1.43 [-0.58, +3.44], part A
-0.18 [-0.43, +0.08]. No slope differs from zero (|r| at most 0.70 over 6 points): the deltas do not trend with the load.

**5532 check (b), z - h on the Large save** (FixUnitPlacement's whole share before the fix; closes the open item of
auto-cycle-pan-cost.md 14.5): frame mean -2.93 [-3.30, -2.56] ms (paired -2.93 [-3.25, -2.62]), 1 % low +0.02 [-3.67,
+3.72] fps, part A -7.96 [-8.27, -7.64] ms, join wait -7.43 [-7.74, -7.12] ms. So the extra explained 2.9 of 5522's
6.4 ms gap on this save; with the fix it costs 0.0 of frame time (n - z above).

Tables: `perf/evidence/0686/5531/series/` (an5522's `an6.txt`/`an6.tsv` base h, `an6-h0.txt` base z, `partA6.tsv`,
`trend6.tsv`, `jobs-status.tsv`, the series log).

### 11.7 The animated count did not double between 0.1b7 and 0.1b8h1: the two series' cameras stood at different places (ticket 6012, impl-6012, 2026-12-23)

Reading of code and recorded logs only, no run. Logs: 5226's mid series (0.1b7's cut e626876d1 and two branch builds on it,
18 product launches, `F:/c5-64bit-work/5226/mid`), 5239's live series (12, `F:/c5-64bit-work/5239/live`), 5522's Large series
(0.1b8h1 = 12730802c, and main, 12, `D:/c5-64bit-evidence/0686/c1/L`). Tool and output: `perf/evidence/6012/anim6012.py`, `.txt`.

**Answer.** Nothing doubled. 15 and 30 are medians over a launch's seconds, and the two series spent those seconds at
different camera places. Where both looked at the same place, both builds animated the same number of units `[L]`.

**The counter means the same in both** `[C: render/src/unitanim/controller.cpp and srv_units_scene.cpp at e626876d1 and
12730802c]`: `anim_drawn` = held units that are in the frame's drawn set (after the cull and the fog filter; units, not
figures); `anim_quiet` = the other held units. 5239 changed how the loop walks them, not what is counted; drawn + quiet
= table = 980 in the lines read of both.

**The same place gives the same count** `[L]`: 15 camera places (EXE eye position to 1 world unit, camera still) occur in more
than one series; the median count is equal at all 15, and at the 11 that both 0.1b7's and 0.1b8h1's series visited, table,
listed, culled and fog_hidden are equal too:

| camera eye (x, y) | listed / culled / fog_hidden | drawn, 0.1b7 series | drawn, 0.1b8h1 and main |
|---|---|---|---|
| (-1247, -1659), the 90 s of rest at the start | 845 / 815 / 31 | 30 | 30 |
| (-992, -441) | 848 / 843 / 28 | 5 | 5 |
| (-1120, -1219) | 864 / 817 / 12 | 47 | 47 |
| (-1091, -1166) | 863 / 821 / 13 | 42 | 42 |
| (-897, -1155) | 869 / 829 / 7 | 40 | 40 |
| (-673, -995) | 871 / 856 / 5 | 15 | 15 |

**Why the medians differ** `[L]`: save bytes (699e9bde...), job form, settle time and quick modes are the same; the camera's
course is not. In 5226 and 5239 the unit cycle stuck: only 7 different units were skipped in 16 cycles, and from cycle 7
on the camera stayed at (-673, -995), where 15 units are in view, for 164-178 of about 320 seconds a launch in 5226. That is
more than half, so the median is 15. In 5522 all 16 cycles skipped a different unit and the camera went on to views of 16 to 56
units; no view holds half of the seconds. Means: 23.0-23.4 against 33.3-33.8.

**Why the cycle stuck** (all 24 launches of 5226, stock included, against all 18 of 5522): the window's size. `[L]` 5226's
back buffer is 1914 x 1018 (copy `tb1-55`), 5522's 1530 x 835 with a client of 3825 x 2087 (copy `tb1-551`).
`meas0904.drag_ends` drags only when both ends lie in a central box. In cycle 6 the start is at 764.5 of 1018 px, 1 px under the
box's edge (763.5): skipped; in 5522 it is at 1556-1557 of 2087, inside (1565). Without that drag the camera stands exactly
on plot (32, 19) in cycle 7, whose next unit is on the same plot, so the drag is 2 px long; after it the selected
unit is again the one just skipped (131172, not 131143), and every later cycle repeats this. The 2-px drag acts
as a click that selects the plot's first unit: 450 of 450 recorded ones changed the selection, no longer drag did (`[L]`,
2026-12-23, ticket 6017, auto-cycle-pan-cost.md 14.7; this was `[I, strong]`).

**The candidates:**
- FixUnitPlacement: ruled out `[L]`. It was off in the 0.1b7 series and on in 0.1b8h1's, with equal counts at 11 places; on
  the huge save h and h0 (on / off, one series) both have a median of 14.
- VP 5.5 -> 5.5.1 data (and the EXE build): ruled out for this count `[L]`, by the same equal table, listed and culled counts.
- Wasted work: no sign of it `[C, L]`: units outside the view or in fog are not in the count. Not checked: how tightly the cull
  fits the screen; the logs do not say.

**What it changes in other sections.** (1) 11.5's and auto-cycle-pan-cost.md 14.3's tables put medians of 5226 / 5239 beside
5522's: different views and back buffers, so differences there in the parts that follow the number of drawn units (prepare
above all) are not build differences. FixUnitPlacement's part A cost does not rest on them (h0 and 5531's series measured it within one
series). (2) 5522's arms compare within one series with one course and one back buffer: not affected; its limits hold at
1530 x 835, not 1920 x 1080. (3) 5226's and 5239's "every second" medians are mostly one view at rest.

**Not verified:** why the two copies' windows differ. 5531's raw logs were not found (`F:/c5-64bit-work/0686/w2`
is gone; only its tables are committed), so its back buffer and course are not checked; the answer does not need them.

**For the next series** (done by ticket 6017, auto-cycle-pan-cost.md 14.7): the job skips a drag shorter than about 10 px, ends non-zero or flags the
launch when a skipped unit comes back, and records the back buffer's size; a table across series compares seconds at the same place.

Command (reads logs only, a few seconds):
```
python -I -X utf8 perf/evidence/6012/anim6012.py "0.1b7=F:/c5-64bit-work/5226/mid/2026*" "5239=F:/c5-64bit-work/5239/live/2026*" "0.1b8h1+main=D:/c5-64bit-evidence/0686/c1/L/2026*"
```
