# Epic 5628 C11: the terrain bake order (item R8 of the "VP64 Multithreaded AI" build), ticket 5643

Written 2026-12-16 from 20:4x EST by impl-5643 (account A, workstation). Repository branch `task-5643` (from main
`9ad96f3c0`); no DLL code, so no fork branch. Confidence marks: `[C]` read in the code, `[L]` run here, `[I]` inferred.
The inventory row is R8 of [multithreaded-ai-port.md](multithreaded-ai-port.md) section 4.2. The residency itself:
[terrain-bake-residency.md](../05-graphics-composition/terrain-bake-residency.md) (sections 2, 10 and 11).

## 0. In brief

- **Result (2026-12-18, oldpc, grade A by the rule fixed before job 1)** `[L]`: on VP55-HUGE_0350-B the last land tile gets
  its first bake **9.5 s sooner** with the key at 1: 26.2 s instead of 35.6 s after the field (-27 %; six pairs, 95 % interval
  -13.7 to -5.3 s). The end of the bake-ahead, the first drawn frame and the memory show no difference (5.3). The cost: a
  visible tile raised after its first bake waits longer for its re-bake; how long was not measured.
- **Same settled pictures** `[L]`: offline-equals-live at 0:0 passes 18/18 at 0, 1 and 2 (section 4).
- **Ported, off by default.** `c5r::bake::ResidencyOptions::freshFirst` and `balancedBake` (render library), set by the
  server's host key `render_bake_fresh_first` (server.cfg): **0 off** (the default, the ring order of every release so
  far), **1** fresh first with the balanced visible re-bakes (the author's default), **2** fresh first alone. Absent from
  server.cfg: the environment variable `C5_RENDER_BAKE_FRESH_FIRST` (0, 1 or 2; a test and measurement switch), else 0.
  The options file's key is `[Performance] BakeFreshFirst` (id 74, off, at the next start; ticket 5645, 2026-12-23); server.cfg and the variable win over it.
- **What it changes** `[C]`: only WHEN a tile is baked during the bake-ahead after a load, never what a bake holds. At
  radius -1, while some land tile has no bake at all, `idle()` bakes those tiles (ring order, own cursor) before any
  re-bake of a tile whose bake is stale (raised by a decal generation or a plot change published after the field).
  With 1, every 8th admitted `idle()` bake of that pass goes to a visible stale tile, when there is one. The pass ends
  when every land tile holds a bake or the bake-ahead is done; from then on the order is the default's.
- **The picture** `[C; L in 4]`: once every tile is baked (the offline player's settle before every shot), the caches
  are the ones the default order gives: a bake's inputs are the tile's content generation, the field, the decal set in
  force and `areaChanged = gen > 1`, none of which depend on the order. While the bake-ahead runs, a visible tile raised
  after its first bake keeps drawing its older bake longer than in the default order (1: until one of the pass's 8th
  slots reaches it; 2: until every land tile has a bake, about the whole bake-ahead on huge). The stock EXE also leaves
  raised tiles stale until the view returns (terrain-bake-residency.md 3.3); the default order is still the closer one.
- Code: `render/include/c5r/bake/residency.h` (options, the counters `coverMs`, `coverBakes`, `coverRebakes`,
  `freshFirstBakes`, `balancedRebakes`), `render/src/bakeresidency/residency.cpp`, `server/src/render/srv_render_options.cpp`
  (`ParseRenderBakeFreshFirst`, `RenderBakeFreshFirst`), `srv_render_host.cpp` (`ParseHostConfig`, `SceneOpts`),
  `server/tools/sceneshot/sceneshot.cpp` (reads the same key), tests in `render/tests/bakeresidency/residency_test.cpp`.

## 1. Origin and credit

Adapted from OberjarlMagnus's "VP64 Multithreaded AI" v0.1.0-beta, `runtime/64bit/render/src/bakeresidency/residency.cpp`
(source zip of [multithreaded-ai-port.md](multithreaded-ai-port.md) section 1, read only in `C:/c5-64bit-work/5629/src/`,
nothing of it built or run): `nextFirstBake`, `nextVisibleRebake`, `nextFreshAttempts`, the selection in `idle()`, the
order in `nextBakes` and the cursor resets. The repository commit of that part names OberjarlMagnus as git author (their
GitHub no-reply form, as C5, C8 and C12 did); the server key, the counters, the cover line, the sceneshot read and the
tests are our own commit. Changes against the author's form: options instead of the two environment variables
`C5_RENDER_BETA_FRESH_FIRST` and `C5_RENDER_BETA_BALANCED_BAKE` (both **on when unset** there; off here, D420); main's
deferred rings (5586, terrain-bake-residency.md 11, which the author's base 0.1b8h2 did not have): `idle()` rebuilds a
deferred order before its slice reads it as before, and `nextBakes` recomputes the pass's next entry after its own
rebuild (the rebuild puts every cursor at 0); the counters and the cover line; the log lines reworded.

## 2. The stock order and what the pass skips `[C: residency.cpp at 9ad96f3c0]`

- **Default `idle()`** (per admitted bake): with `staleFirst` (off in the server) the stale pass first; then the one
  cursor over `order` (ring order from the visible set) to the first tile that `needsBake` (land, baked generation not
  its generation, not failed at it, in the radius): stale and unbaked tiles alike. `raiseTile` puts the cursor (and the
  stale cursor) at 0, so after each raise the walk starts again at ring 0 and re-bakes the raised tiles of the inner
  rings before it goes on with tiles that have no bake.
- **With the pass**: the fresh cursor walks the same order and stops only at a tile that needs a bake and has none;
  the default cursor is not advanced meanwhile (it is read again when the pass ends). Skipped side effects, all
  read: no counter of the default order is skipped (`staleFirstBakes` counts only the stale pass, which still runs
  after the pass); `nextBakes` (0712's prep hints) leaves out the visible stale tiles while the pass runs (unless
  `staleBeforeDraw`; the server runs with it off), so a prep product is not made ahead for a re-bake that will not come
  next; no random draw, no game state, no DLL call, nothing written to the EXE. `beforeDraw` is unchanged: the first
  draw's catch-up and the burst still bake every visible tile without a bake before the draw (no gray tile from the
  pass), and with `staleBeforeDraw` on the visible re-bakes before the draw still happen.
- **When it is off on its own**: radius >= 0 at init (the author's rule; the init line says "in force 0"), after an
  out-of-memory drop (a radius is then in force), once the bake-ahead is done, once every land tile is resident.
- **A failed first bake**: a tile whose bake failed at its generation is skipped (as by the default); a raise of such a
  tile puts the fresh cursor at 0 so the pass tries it again.

## 3. Multiplayer, D24, the DLL

Nothing of the DLL changes and the key reaches no game state: D24 (`run_d10`, headless, no renderer) cannot see it
`[C]`, so no D24 run was made. The order is the server's own texture schedule on the player's machine; in multiplayer
each player's server bakes for itself and no bake is sent, so the key cannot desync a game `[C]`. The x64 fast and
release-pgo builds of the ticket's acceptance are DLL builds; this item builds the render library and server.exe
instead (section 4).

## 4. Builds and tests

**GAP 5643 ran on 2026-12-18 04:08 to 04:21 EST** (workstation, account B, #47070 to #47094; code at 791dc3a40 = main
c6956d4c7 merged) `[L]`. (Before it, 2026-12-16 and -17, only clang-cl `/Zs` checks ran; no desk place came.)

| Step | Result |
|---|---|
| `red` (the pass switched off: `nextFirstBake` returns at once) | exit 1 as expected: the second and third cases below fail (10 checks of 55 cases); the other 53 pass |
| `red2` (the fresh cursor's reset in `raiseTile` taken out) | exit 1 as expected: only the fifth case fails |
| `green` | the test passes, 0 skipped (ctest keeps no case list of a passing run) |
| `asan` (MSVC) | 55 cases run, 0 failed checks, 0 skipped, 0 ASan reports, canary run |
| `srv` | `build_server.py` OK in 193 s: `VP64Server.exe` 844c7431..., proxy 7c0d0a56..., x64 DLL 3a027f87... (= the kept deps' DLL) |
| `mset` | `F:/c5-64bit-work/5643/mset/m`, mset.txt d3e3cbd6... |

Two things the GAP taught. (1) `red` was first written to fail the fifth case too; it cannot: with the pass off the default
order's own cursor, also reset by `raiseTile`, retries the failed tile. `red2` is the change that case guards. (2) main's
render library does not build under `--asan`: C4456 in `updateDrawCopies` (a second `k` since 5612, an error under `/WX`;
not this ticket's line). The GAP passed it with `CL=-wd4456`, which `gap5643.sh`'s `asan` step sets; **renamed since, in
efa3892ca** (lead-5671 #47277): byte-identical `/O2` object, so GAP, rule A and the series stand, and the file compiles with
the ASan flags without the switch (the whole ASan build was not run again). The step also builds
`c5r_asan_canary` first, without which `build.py --asan --test` refuses.

| Case | Asserts |
|---|---|
| `fresh_first_off_by_default_and_the_ring_order` | options default off; V (a visible tile raised after its first bake) re-baked at the first idle bake; nextBakes' 10 hints baked at exactly their steps; no 5643 line logged; the cover line logged |
| `fresh_first_bakes_every_tile_without_a_bake_before_a_rebake` | key 2: V re-baked at the step after the cover; every bake before the cover is a fresh-pass bake; the same bakes, re-bakes, resident tiles, cache bytes, slices and steps as off; the cover one bake sooner |
| `fresh_first_balanced_rebakes_a_visible_tile_in_every_eighth_slot` | key 1: V at step 8 and as the 8th hint; the same end as off |
| `fresh_first_not_in_force_with_a_radius` | radius 3: "in force 0", the default order |
| `fresh_first_retries_a_failed_first_bake_after_a_raise` | a failing tile raised after the pass passed it is tried again at once |

**Kept for the remaining steps**: the lock's source copy `C:/c5-64bit-work/5643-pin/src-1ce8dcba5` (git archive of
`1ce8dcba5`, fingerprint v1 0a1fd845... 508 files = deps/dll.lock's, `pin_5643.sh src`, 11 s `[L]`); its shared clone
`C:/c5-64bit-work/5643-pin/fork`.

**No LTO turn any more (MC #46263, 18:22):** the series server is built against the kept beta 9 pin deps
`F:/c5-64bit-work/keep/pin-cd49e5a20-release-pgo` (5686's release-pgo of `cd49e5a20`, the pin the 0.1b9 installer of the
series ships; both arms run on one build, so the DLL pin does not touch the comparison). `build_server.py` still takes
`--src` the lock's copy `src-1ce8dcba5` (it checks a plain copy's fingerprint against deps/dll.lock; 5670-S built the same
way); the purity file of the m set comes from the DLL's own source, an own copy `C:/c5-64bit-work/5643-pin/src-cd49e5a20`
(`C5_PIN_COMMIT=cd49e5a203c4021648fe344084e3f0b0740e802e C5_PIN_BRANCH=x64-0.1b9d-pins bash server/evidence/5643/pin_5643.sh
src`, fingerprint v1 965bd0ba... 508 files = that of 5686's source of the kept deps `[L]`).

**RULE A 5643 ran on 2026-12-18 04:25 to 05:19 EST** (workstation, #47103 to #47233) `[L]`: `offline-equals-live` at 0:0, 18
passed, 0 failed, 0 skipped in each arm, at `C5_RENDER_BAKE_FRESH_FIRST` 0 (726 s), 1 (749 s) and 2 (625 s); 16 to 19 min an arm
with its builds. Each arm's own sceneshot named its value, and at 1 and 2 logged "fresh first: first bake of the pass". The
heads of the arms differ (1b1d396df, fbdd572fe, cb7d23541), only in `server/evidence/5643/` and this file. This is the exact
proof that the settled pictures do not depend on the key; the live pictures of 5.3 are not.

### 4.1 The steps as they were run (from the worktree `C:/c5-64bit-work/5643` at task-5643, Git Bash)

All done by 2026-12-18 05:41 EST; kept for whoever repeats them.

Each desk item: read `python -I -X utf8 tools/queue/desk_slots.py --kind <KIND> --who impl-5643 [--plain] --account B`
(exit 0), post `<KIND> START 5643` on 0136, recheck with `--after-start <id>`, run, post `<KIND> END 5643` (runbook 6.1a).

1. ~~LTO 5643~~: dropped by MC #46263 (the kept cd49e5a20 deps above; the source copies exist).
2. ~~GAP 5643~~: done 2026-12-18 (13 min, `asan` run three times: the C4456, the missing canary, then clean): `bash server/evidence/5643/gap5643.sh red red2 green
   asan srv mset` with `W=C:/c5-64bit-work/5643/gap`.
3. ~~RULE A 5643~~: done (54 min): `W=C:/c5-64bit-work/5643/ra bash server/evidence/5643/rulea5643.sh` (offline-equals-live
   at 0:0 three times, `C5_RENDER_BAKE_FRESH_FIRST` 0, 1, 2; each arm also replays one bundle with the suite's sceneshot
   and keeps its output, which must name "bake fresh first N" and, at 1 and 2, the residency's "fresh first: first bake
   of the pass" line). Exit 0 = every settled picture byte-equal with the key on and off (the D66 / D137 proof).
4. ~~The oldpc series~~, done (MC-B's grant: post `TB_GRANT` request TO MC-B on 0136 with the job, arms and uploads; MC-B
   #45243, #45254): push task-5643 first (the job runs the pushed HEAD), then `ORDERS="mf fm mf fm mf fm"
   OUT=F:/c5-64bit-work/5643/oldpc SAVE=VP55-HUGE_0350-B SAVEFILE=F:/c5-64bit-work/0771/saves/VP55-HUGE_0350-B.Civ5Save
   INSTALLER=C:/c5-64bit-work/5569/deliverables/0.1b9/VP64-Patch-0.1b9-for-VP5.5.1.exe MSET=F:/c5-64bit-work/5643/mset/m
   TB_GRANT=<grant id> HOST=oldpc bash server/evidence/5643/series5643.sh` (12 launches on tb1-551: 4.5 min a
   launch, 9 to 10 min a job of two, 65 min in all `[L]`), then `python -I -X utf8 server/evidence/5643/an5643.py F:/c5-64bit-work/5643/oldpc --json <f> --tsv <f>`
   (per arm: cover, bake-ahead end, first draw, re-bakes before the cover, arrays MB; fresh - main with Welch's 95 %
   interval). Results into section 5; the save name and the instance are 5586's and 5536's; check them against the grant.
5. Hand-back: KB sections 4 and 5, tracker log, runbook lines (runbook 2.4 and 4.35: the rule A form and the series),
   `ticketq.py handback 5643 ...`, MERGE-REQUEST on 5643.

## 5. What it saves (PERFORMANCE.md)

### 5.1 The plan of the oldpc series, fixed before its first job (2026-12-18 04:3x EST; TB_GRANT 5643-O1 #47101, MC-B #47109, #47119)

- **Metric and expected direction:** `cover_ms`, the time from the field to the last land tile's first bake. Expected:
  **lower** with the key on (arm f, `render_bake_fresh_first=1`) than off (arm m, `=0`). Mechanism: the pass puts the
  re-bakes behind the first bakes. Size `[I]`: 5622's launches of this save on this machine made 6,135 to 7,327 bakes for
  5,345 land tiles before the bake-ahead ended, so 13 to 27 % of the bakes were re-bakes; at most that share of the
  time can go, less what already came after the cover. Every other figure of `an5643.py` is described, not tested.
  (This replaces the Welch rule written at 03:5x the same night, before any launch.)
- **The series:** 6 jobs of two launches, orders mf fm mf fm mf fm, one build, save VP55-HUGE_0350-B, 90 s at rest after
  the map is reached (the camera first moves after the bake-ahead), one unit cycle, then one picture.
- **Foreign load**, from each job's `quiet/windows.tsv`, the windows that overlap the span field to cover, the game and the
  server subtracted (the standard `windowcheck.py proof` counts both as foreign and is reported beside it). The
  subtraction counts only when this launch's own process ids are the only game and server running.
  (a) **Left out:** a window above 1.5 foreign cores, or one foreign process other than System at 0.5 core or more.
  (b) **Marked, not left out:** the span's mean foreign load lies more than 0.25 core above the median of all launches of
  this series, computed for all together without the arm or the metric (MC-B #47119, 04:3x, before job 1 was submitted; it
  replaced "a window above 0.5 foreign cores", which every earlier launch there would have met). (c) The **main result** uses all launches not left out,
  paired by job (95 % t interval); a **second line** leaves the marked ones out too. (d) The mean foreign load of the span
  is reported per arm. If the arms differ by more than 0.1 core, or the two results differ in sign or significance, the
  series proves no gain, whatever the main result says. (e) **Grade A** only if no launch is left out and the two results
  agree; else grade B, said so. Grade A also needs six pairs.
- **Expected of (a), said beforehand** `[L]`: of the 49 earlier launches of this save on this machine (5588: 19, 5622: 30)
  it would leave one out (Defender at 0.54 core; highest window 1.50).
- **Expected spread** `[L]`: the default arm's bake-ahead end lay between 80 and 98 s after the field in those launches
  (arm h1), so six pairs can show a difference of roughly 9 s or more, not a small one.
- **Stopping:** all six jobs run unless a job is not sound (`check5643.py`: rc, restore by hash, the key read back, a box, an
  unknown LOUD line, a leftover process, a flat picture), a picture of job 1 looks wrong to the eye, or the clock passes
  06:25. After job 3 the series ends early only if two or more of its six launches are left out. No stop and no repeat
  rests on the size or the significance of the difference. A launch left out is listed and not replaced.

### 5.2 What was expected before any launch, and what became of it

- **Bake time per tile, first frame, memory unchanged by construction** `[C]`: the bakes are the same calls with the same
  inputs; `beforeDraw` bakes the first draw's visible tiles and the pass does not touch it; the BC1 arrays hold two slices per
  resident tile from its first bake (0137). Seen so in the series (5.3).
- **The size was expected far too small** (written 2026-12-16): 0.25 to 0.6 s, from 0365's 88 to 200 tiles baked twice in a
  bake-ahead of 15 s. On today's product about 2,100 of 7,450 bakes before the end are re-bakes, and the bake-ahead takes
  31 to 41 s, so the gain is 9.5 s. 5.1's "at most 13 to 27 % of the bakes" was the right order.
- 5.1's expected spread (bake-ahead end 80 to 98 s) did not hold: this series' key-off launches ended at 31 to 41 s. Over all
  49 earlier launches of this save there (5588, 5622) the end ran from 33 to 99 s, median 84 s. Why today's are at the fast
  end was not looked into (other builds and other job settings), so the 9.5 s belongs to this build and setting.

### 5.3 The series of 2026-12-18 `[L]`

oldpc, tb1-551, TB_GRANT #47101, 04:34 to 05:40 EST, six jobs, 12 launches, none left out, none marked. Installed 0.1b9 (VP
5.5.1) with this branch's server set laid (server 844c7431..., DLL of pin cd49e5a20), save VP55-HUGE_0350-B, 5,345 land tiles.
Fetched jobs `F:/c5-64bit-work/5643/oldpc`, the GAP and rule A logs `F:/c5-64bit-work/5643/logs`, rows `F:/c5-64bit-work/5643/an.tsv` and `an.json`.

| Job | order | cover off, ms | cover on (1), ms | on - off | mean foreign cores off / on |
|---|---|---|---|---|---|
| 20261218-043359-165d | off, on | 34,525 | 25,987 | -8,538 | 0.664 / 0.649 |
| 20261218-044716-65b3 | on, off | 30,819 | 26,397 | -4,422 | 0.671 / 0.771 |
| 20261218-045752-478d | off, on | 34,891 | 27,022 | -7,869 | 0.585 / 0.666 |
| 20261218-050830-ee16 | on, off | 37,041 | 26,308 | -10,733 | 0.490 / 0.496 |
| 20261218-051909-ddb0 | off, on | 41,451 | 24,926 | -16,525 | 0.602 / 0.546 |
| 20261218-052939-71da | on, off | 35,094 | 26,324 | -8,770 | 0.540 / 0.526 |
| **mean (sd)** | | **35,637 (3,495)** | **26,161 (693)** | **-9,476 (4,019), 95 % -13,695 to -5,258** | 0.592 / 0.609 |

**Verdict by 5.1's rule:** gain shown, in the direction named beforehand, grade A: nothing left out, the second line (marked
launches out too) is the same six pairs, the arms' foreign load differs by 0.017 core. The standard `windowcheck.py proof`
flags 12 or 13 of 17 or 18 windows in every job, because it counts the game and the server as foreign; the jobs' own line reads
alone=True undisturbed=False. The load windows are about 20 to 30 s long, so a span holds one to three of them: a short
disturbance inside one would show only in its mean.

| Described, not tested | off | on (1) | on - off, Welch 95 % |
|---|---|---|---|
| bakes before the cover | 7,450 | 5,502 | -1,948 (-2,170 to -1,727) |
| of them re-bakes | 2,105 | 157 | the same |
| bake-ahead end, ms | 35,637 | 36,897 | +1,260 (-2,512 to +5,032) |
| bakes by then | 7,450 | 7,241 | -209 (-435 to +16) |
| first draw, ms | 346.5 | 348.9 | +2.4 (-10.9 to +15.7) |
| baker GPU time, ms | 4,056 | 3,983 | -73 (-266 to +121) |
| texture arrays, MB | 447.9 | 447.9 | 0 |

**Why:** the time per bake is the same in both arms (35,637 / 7,450 = 4.78 ms, 26,161 / 5,502 = 4.75 ms). The key takes 1,948
re-bakes out of the time before the cover, and 1,948 x 4.78 ms = 9.3 s, which is the gain. The work is moved, not saved: the
bake-ahead as a whole does not end sooner (a change of under about 4 s could not be seen with six pairs).

**What the player gets** `[I]`: for about 9 s less after loading a huge late save, a pan or jump can meet land that has no bake
yet. **What it costs:** the re-bakes after the load's later decal generations come later; 157 of about 1,900 ran before the
cover. Not measured: how long a visible tile shows its older bake, value 2 live, any other save or map size, the laptop.

**LOUD lines:** every launch, off and on alike, has one line each of "models: the reflection pass's store drew N instance(s)
the drawn tap should have held" and "models: the scene pass's store ..." (ticket 0789) in render.log and server.log; 43 and 37
of 49 earlier launches there have them too. No other unknown LOUD line, no popup, 0 failed bakes.

**Pictures** `[L]` (`pics5643.py`, one picture a launch after the bake-ahead): terrain complete in all 12. The railways and the
bridge west of Pi-Ramesses run differently from launch to launch inside the off arm and inside the on arm alike (differing pixels
in that box, medians: off/off 3.4 %, on/on 3.7 %, off/on 3.6 %), as extras.md records for routes per session.

**One difference seen only with the key on, not explained:** the three pigs of the pasture there stand in nearly the same pose
in all six off pictures; with the key on, one or more stand clearly differently in jobs 2, 3 and 5. It was noticed
afterwards, and 3 of 6 against 0 of 6 can be chance (Fisher, two-sided, p = 0.18). The key reaches only the order of
terrain bakes `[C]`, and these animals are animated models the EXE's landmark manager places (cities-and-landmarks.md);
the likely way is different timing of the same animation `[I]`. No older picture at this camera was found to show whether
the poses vary without the key. Repeating the key-off launch with pictures would settle it.
