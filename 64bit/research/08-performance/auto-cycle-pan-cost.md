# The camera pan of the auto unit cycle: where its time goes (ticket 0904, epic 0686)

Written 2026-11-29 from 02:30 EST by impl-0904 (account B, branch `task-0904-auto-cycle-pan-cost`). Marks: `[C]` read in
the code, `[L]` measured live, `[I]` inferred. Times are EST. **Current state: section 1, with fix 1 measured in
section 8 (ticket 0917, 2026-11-29): the sort's memoisation takes 17.9 ms [13.4, 22.5] off the auto pan's first frame,
+19.3 ms over stock remain (mostly fix 2's action loop); fix 2 measured in section 9 (ticket 0918, 2026-11-29): the
unit panel's actions through one Game.CanHandleActions take another 10.4 ms [7.0, 13.8] off it (65.8 -> 46.7 -> 36.4 ms
from the release through 0917 to 0918), not shipped (needs the fork DLL and the owner's yes).** (Corrected 2026-12-04,
impl-5226: 0918 shipped in beta 6 by ticket 0981, D341.) **Section 10 (ticket 5226, 2026-12-04): the WHOLE pan frame by
frame on those series: after the first frame the product's glide has about 4 intervals over 25 ms a pan against stock's
0.5; most middle-of-glide hitches are the server merging the forest's Tree_Shadow decals into a new whole decal set on
the render thread in front of the camera's frame (about 2.45 merges a pan, P(slow) 0.75 with one against 0.04 without).**
**Section 13 (ticket 5243, 2026-12-06): the tree shadows' 0.3-1 s lag is the idle re-bake after a plot's FIRST build in
a view (89 % of the lagging changes; p50 373 ms, the merge 7-9 ms); fixed offline by making every record's decal ahead
(`render_forest_shadow_ahead`, default 1 proposed), which also removes the pans' forest merges.**
**Section 14 (ticket 5522, 2026-12-12): the camera-move baseline on VP 5.5.1 (laptop, n = 6 an arm): 0.1b8h1's frame
while moving is +6.4 ms over stock on the Large save and +3.75 ms on the huge one; no freeze over 50 ms; the world-update
1 % low is 85 % / 77 % of stock's (the 90 % limit not met); main equals 0.1b8h1. The [Extras] FixUnitPlacement extra (on
since beta 8) grew the server's units job by 5.9 ms on the huge save and costs 1.0 ms of its frame and all its world
intervals over 50 ms.** **Section 15 (ticket 5532, 2026-12-12): the gap is all the server's S over the EXE's E; with
the extra off (huge save) the job never waits and S is the render thread's serial pass (predraw 3.6, the record-ahead
recording 4.4, models 3.0 ms); the ranked cut is design 3's first part (record the ahead lists on the idle worker, up
to 3.0 ms), for the Architect; on the Large save 5531 alone is predicted to bring the frame near stock's `[I]`.**

The owner's report (2026-11-29 01:2x): "camera panning performance seems particularly bad on the 'auto unit selection
advance' option that automatically pans the camera to the next unit." Related: 0748/0738 (pan start), 0749/0822 (the
idle bakes after a load), 0659/0663 (far camera jumps), 0882/0899 (post-load bakes), frame-rate-phase2.md (epic 0686).

## 1. Answer

- **Reproduced, grade A** `[L]` (laptop, 6 interleaved stock/product launch pairs, 2026-11-29 03:05-04:54, the 0.1b5h2
  release installer's own layout, huge T350, 78 auto pans an arm): every pan the auto unit cycle makes **starts with one
  long frame in the product: 66.7 ms against stock's 29.3 ms, +37.4 ms [+32.9, +42.0]** (per-launch means, n = 6 an arm,
  smallest detectable 6.2 ms). The rest of the pan is also slower (longest later interval +13.5 ms [+12.4, +14.6], 54.2
  against 70.2 frames a second), and the glide lasts longer (868 against 679 ms) because it is counted in frames `[I]`.
- **A manual drag of the same screen vector has no such frame** (first interval +1.4 ms [-1.5, +4.3]); it shows only the
  product's general frame deficit (48.1 against 58.0 frames a second, the known epic 0686 gap). So the "particularly
  bad" pans are the selection, not the camera.
- **Where the time goes** `[L, C]`: in that one EXE frame the unit panel's Lua (VP's EUI `UnitPanel.lua`) runs three
  loops for the new selection, and in the product every DLL call they make crosses to the server: about 8,000 more Lua
  calls than a drag's window and 5,300 more engine calls back (four per `Game.CanHandleAction`). Timed alone (4.3,
  n = 15 an arm): the unit list's distance sort **31.5 against 4.7 ms**, the action loop (553 `CanHandleAction`)
  **16.4 against 4.5 ms**, the promotions loop 8.0 against 6.5 ms. The composite's split agrees: the EXE's own work
  before the insertion peaks at 56.5 ms in an auto pan's window against 19.5 in a drag's; the server's pass (22.6
  against 18.6 ms max) and the lockstep wait (15.8 against 9.1 ms max) are not that frame.
- **The fix, named** (section 5): first, compute each unit's distance once in the unit list's sort (Lua only: the
  memoised pattern measured 1.1 ms in the product instead of 31.5); second, `Game.CanHandleAction`'s four engine calls
  back (a batch Lua call in the DLL, or a product-only answer of three of them in the server). Together about 39 of the
  40 ms the loops cost over stock; what remains of the pan's deficit is epic 0686's general frame gap and the long
  glides' plot queries.

## 2. What the game does when a unit's moves end with the auto unit cycle on `[C]`

- The option is the player's "auto unit cycle" (`UserSettings.ini [InterfaceSettings] AutoUnitCycle`, Lua
  `OptionsManager.Get/SetAutoUnitCycle_Cached`). The DLL asks the EXE for it through `DoAutoUnitCycle()`.
- When the selected unit can no longer be selected (its moves used, a skip, a fortify, its death), the DLL sets the
  EXE's cycle counter (`setCycleSelectionCounter(1)`, `CvUnit.cpp`). The EXE then calls the DLL's
  `CvGame::updateSelectionList` (`CvGame.cpp` 2016-2057). With the option on, that calls `cycleUnits(true)`, which
  selects the next unit (`selectUnit`) and calls the EXE's `lookAtSelectionPlot()` (`CvGame.cpp` about 2650). The EXE
  moves its camera from where it is to the new selection.
- In the product the DLL runs in the server, so each of these calls (`DoAutoUnitCycle`, `GetHeadSelectedUnit`,
  `selectUnit`'s interface calls, `lookAtSelectionPlot`) crosses the process boundary. The new selection also makes
  the EXE's Lua (the unit panel, the plot help, EUI's panels) ask the DLL about the new unit; each such call crosses too
  unless the proxy answers it locally.
- The camera's move itself is the EXE's. Its controller update moves the camera toward its target (camera-and-picking.md
  2, the controller update "glide"); the server draws each EXE frame's camera under exact lockstep (D242).

## 3. The method (both arms alike) `[C: the scripts]`

`perf/evidence/0904/job0904.py` (one headed testbed job = one stock launch and one product launch on the same copy,
after job0867.py) and `meas0904.py` (the measurement):
- **Builds.** Stock: the copy's own VP 5.5 32-bit DLL. Product: the 0.1b5h2 release installer
  (`VP64-Patch-0.1b5h2-for-VP5.5.exe`, SHA-256 `366edec2...`), laid by itself on the copy with its own options, after
  `provision.py set-dll` VP 5.5's own DLL (the player's state).
- **Game.** Laptop copy `tb1-55` (VP 5.5, EXE 4390913), save `VP55-HUGE_0350-B` (huge, turn 350), CP + VP + EUI,
  windowed 1920 x 1080 requested, vsync off, no harness cap, quick movement and combat on.
- **The stimulus.** Per cycle, the head selected unit A gets the "skip turn" action (`Game.HandleAction` of the
  `MISSION_SKIP` action, as the unit panel's button). The game's own path then selects the next unit B and pans to it.
  When fewer units are ready than cycles, waiting units with moves left are woken first (`COMMAND_WAKE`, a test copy;
  nothing is saved).
- **The comparator.** A left-button drag by the same screen vector (A's plot centre, read by the EXE's camera, to the
  client's centre: the ground follows the cursor, so the camera travels the same ground vector back toward A), over
  `--drag-ms`.
- **Instruments, both arms.** `server/evidence/0748/cam0748.py` (read only: one row per EXE frame with a new camera,
  QPC); the Lua frame hook (`Events.LocalMachineAppUpdate`, `os.clock()` of every EXE frame); meas0867's load sampler.
  **Product only:** the composite's lockstep CSV (`lockstep_csv=1`), the server's `pass long:` lines (TEST ONLY
  `render_pass_long_ms=8`), and a labelled proxy snapshot around each stimulus (`vpproxy-snapshot-methods.tsv`: the
  calls crossed and answered locally per method).
- **Analysis.** `perf/evidence/0904/an0904.py`: per stimulus the latency to the first camera change, the move's
  duration, frames, fps, longest gap, the intervals over 50 ms, the travel; per arm and kind the statistics; product -
  stock and auto - drag with Welch intervals.

## 4. Results

### 4.1 The exploratory pair (job `20261129-024530-1cf5`, 2026-11-29 02:47-03:01, grade C: one launch an arm) `[L]`

Laptop `tb1-55`, order stock then product, 12 skips an arm (`--cycles 12 --csv --pass-long-ms 8`), rc 0, every file
back by hash. Load: `alone=True undisturbed=False foreign_cores=0.292`. Client 3825 x 2087. The scene: turn 350, map 128 x
80, 764 units, 118 cities; the active player has 68 units, 45 of them ready to select. Of the 12 skips, 9 moved the
camera by 112-3,321 world units (plot distances 2-58); 3 selected a unit on the same plot. The same 9 pans in both arms:
travel 1,030.5 against 1,030.6 world units (mean). Means over the 9 pans (an0904.py; camera frames = cam0748's
view-matrix rows):

| metric | stock auto | product auto | product - stock (95 %) | stock drag | product drag | product - stock |
|---|---|---|---|---|---|---|
| first camera interval of the move, ms | **27.6** | **67.6** | **+40.0 [+29.7, +50.3]** | 13.3 | 18.0 | +4.7 [+0.4, +9.0] |
| longest later interval, ms | 20.2 | 38.6 | +18.4 [+8.6, +28.2] | 59.3 | 59.3 | +0.1 [-56, +56] |
| frames a second after the first | 71.8 | 48.7 | -23.1 [-33.1, -13.1] | 58.7 | 48.7 | -10.0 [-31, +11] |
| move duration, ms | 695 | 973 | +278 [+3, +552] | 892 | 968 | +76 |
| camera frames in the move | 49.1 | 45.0 | -4.1 [-16.5, +8.3] | 48.4 | 42.1 | -6.3 |
| EXE frames over 50 ms in the 3 s (Lua hook) | 0 | 1.33 | | 0 | 0 | |

- **The cost is one frame at the start of each auto pan.** In every one of the 9 product pans the camera's second frame
  came 46-84 ms after its first; in stock 23-35 ms. The composite's CSV puts the EXE's own work before the insertion
  (`ins - pub`) at 36-79 ms in the present 37-80 ms after the move's first frame: the EXE's main thread, not the server
  (the server's pass in those windows: 14.2 ms mean, 24.3 ms max; the insertion wait 5.2 ms mean).
- **It is the selection, not the camera.** The drag of the same screen vector shows no long first frame in either arm
  (+4.7 ms) and the same longest interval (59.3 against 59.3 ms; the drags' own hitches are the posted drag's, both arms).
- **What runs in that frame: the unit panel's Lua, every call crossing to the server** (the proxy's labelled snapshots,
  pre<i> -> cyc<i> against prd<i> -> drg<i>):
  - an auto stimulus crossed 9,205 `rt:LuaCall` (UI Lua -> the DLL in the server) against 1,286 for a drag, which is
    8,400 more for about 200 frames;
  - the server served 6,339 engine calls back to the EXE against 1,136; the extra are four a call of
    `Game.CanHandleAction`: `GetHeadSelectedUnit` 1,090, `shiftKey` 1,081, `isCitySelection` 1,081,
    `CanDoInterfaceMode` 1,060, plus `Push(int)` 642 and `CallTestAll` 210 (the Lua hooks VP raises);
  - the run's Lua totals (`proxy-lua-calls.tsv`, the server's time per call): `Game.CanHandleAction` 15,688 calls, about
    1,300 a selection, **18.6 us each** (24 ms a selection); `Unit.IsHasPromotion` 13,605, `Unit.GetX`/`GetY` 13,160
    each, `Player.GetUnitByID` 12,522, `Map.PlotDistance` 11,947 (about 1,000-1,100 a selection each `[I: the totals
    / 12; the rest and drag windows make about 4 Lua calls a frame]`).
- **The Lua that makes them** `[C: VP 5.5's "(3a) VP - EUI Compatibility Files/LUA/UnitPanel.lua", read only]`:
  - `UpdateUnitActions` loops over every row of `GameInfoActions` and calls `Game.CanHandleAction(actionID, plot,
    true)` for each visible one, then again with `false` for those shown. `CvGame::canHandleAction` asks the EXE
    `shiftKey()`, `isCitySelection()`, `GetHeadSelectedUnit()` and `CanDoInterfaceMode()` each time (`CvGame.cpp`
    3190-), so in the product one action costs one crossing out and four back;
  - `UpdateDisplayNow`, when the selected unit changed: `Controls.UnitStack:SortChildren(sortUnitsByDistanceToSelectedUnit)`.
    Each comparison calls `GetUnitByID` twice, `GetX`/`GetY` six times and `Map.PlotDistance` twice: about 10
    crossings a comparison, a few hundred comparisons for 68 units;
  - `UpdateUnitPromotions`: `unit:IsHasPromotion(id)` for every row of `UnitPromotions`.
  - The panel runs them in the next frame after the selection (`ContextPtr:SetUpdate(UpdateDisplayNow)`), so they land
    in one EXE frame.
- **The second, smaller part: long glides.** The pans of 1,957-3,321 world units also have 40-67 ms intervals during
  the move (job pan 6: 13 such intervals). Their windows cross about 3,000 more plot queries than a drag (`GetPlot`,
  `IsRevealed`, `GetActiveFogOfWarMode`, `GetFeatureType`, `GetImprovementType`, `GetTerrainType`, the terrain's
  `GetWorldSoundscapeScriptId`). The plots coming into view are asked for one by one, and the drags travel less (114
  world units mean). The server's long passes in auto windows hold more `predraw` (117 against 58 ms summed) `[L]`.
  Which share is the plot queries and which the server is not split `[I]`.
- **The glide counts frames, not time** `[I: about the same number of camera frames in both arms (49 against 45) over
  695 against 973 ms]`, so a slower frame rate also makes the pan last longer.

### 4.2 The series (6 pair jobs, ABBA-style order sp ps sp ps sp ps, 16 skips an arm)

Jobs `20261129-030419-843c`, `-032110-4612`, `-034046-3b1e`, `-035822-b274`, `-041720-885e`, `-043614-2e8c`
(2026-11-29 03:05-04:54), each rc 0 and restored by hash (stock_restore ok; the DLL, vpproxy.ini and shell_composite.ini
back equal). One process at a time on the laptop: `alone=True undisturbed=False`, foreign cores 0.21-0.23. 16 skips an
arm a launch: 324 stimuli, 288 pans (36 skips selected a unit on the same plot); the same pans in both arms (travel 860.6
against 860.7 world units mean, plot distance 1-58). Run with `--cycles 16 --csv --pass-long-ms 8` (a TEST ONLY
server.cfg line in the product arm). Tables: `F:/c5-64bit-work/0904/series/an.txt` and `an.json` (an0904.py over the
six jobs).

Per-launch means (each launch's mean over its pans; n = 6 an arm; the Welch and the job-paired intervals agree):

| metric | stock | product | product - stock (95 %) | smallest detectable |
|---|---|---|---|---|
| auto: first camera interval, ms | 29.29 | 66.72 | **+37.43 [+32.90, +41.95]** | 6.20 |
| auto: EXE frame max in the 3 s (Lua hook), ms | 31.05 | 65.15 | +34.10 [+29.92, +38.28] | 5.74 |
| auto: EXE frames over 50 ms a pan | 0.01 | 1.21 | +1.19 [+0.94, +1.44] | 0.34 |
| auto: longest later interval, ms | 22.12 | 35.61 | +13.49 [+12.42, +14.56] | 1.48 |
| auto: frames a second after the first | 70.15 | 54.24 | -15.91 [-17.09, -14.72] | 1.64 |
| auto: duration, ms (camera frames) | 679 (47.0) | 868 (44.1) | +189 [+173, +205] | 22 |
| drag: first camera interval, ms | 15.93 | 17.36 | +1.43 [-1.46, +4.32] | 3.94 |
| drag: longest interval, ms | 56.27 | 61.92 | +5.64 [-1.67, +12.96] | 10.09 |
| drag: frames a second | 58.03 | 48.06 | -9.97 [-14.76, -5.19] | 6.67 |
| EXE frame at rest before the input (hook), ms | 13.07 | 15.30 | +2.23 [+1.59, +2.86] | 0.88 |

Within an arm, auto - drag on the first interval: stock +13.4 ms [+10.6, +16.2] (stock has a selection frame too),
product +49.4 ms [+46.3, +52.4] (per pan, n = 78 and 66).

Product only, per pan (78 auto, 66 drag): the EXE's own work before the insertion (`ins - pub`) max 56.5 against 19.5
ms, mean 11.3 against 9.5; the insertion wait max 15.8 against 9.1; the server's pass max 22.6 against 18.6, mean 13.3
against 12.7; the long passes' predraw 72.9 against 52.4 ms summed. Proxy snapshots a stimulus: 94,028 calls out over
202 frames (479 a frame) against 66,268 over 318 (211 a frame); 6,355 served back against 1,032.

Statistics: grade A by PERFORMANCE.md 2.6 for the launch-level rows (6 interleaved launches an arm, quiet testbed jobs,
one process at a time, load recorded), on the laptop only. Builds: the installer `VP64-Patch-0.1b5h2-for-VP5.5.exe`
(SHA-256 `366edec2...`) laid on `tb1-55`; stock = the copy's VP 5.5 DLL. Statistics and AI logging as the copy and the
installer have them; no AI turn is played (the player's turn only).

### 4.3 The three selection loops timed alone (meas0904's LUA_MICRO, jobs 2-6) `[L]`

The same Lua chunk in both arms, in the harness's Lua state, on the head selected unit after the cycles (3 repeats an
arm a job; the Lua clock counts whole milliseconds). Jobs 2-6, n = 15 an arm (the memoised pattern jobs 4-6, n = 9):

| loop (what EUI's unit panel does at a selection) | calls | stock ms | product ms | product - stock |
|---|---|---|---|---|
| `Game.CanHandleAction(i, plot, true)` for every visible action (553 rows) | 553 | 4.47 [3.92, 5.02] | 16.40 [14.97, 17.83] | +11.9 |
| the distance sort's comparison pattern, 536 comparisons (2 `GetUnitByID`, 6 `GetX`/`GetY`, 2 `PlotDistance`) | about 5,400 | 4.67 [4.02, 5.32] | 31.53 [28.72, 34.35] | +26.9 |
| the same 536 comparisons on distances computed once (fix route 1: 68 units x 4 calls) | about 270 | 0.33 | 1.11 [0.65, 1.57] | +0.8 |
| `unit:IsHasPromotion` over 429 `UnitPromotions` rows (the row iteration alone: 5.93 / 6.07 ms) | 429 | 6.53 | 8.00 | +1.5 |

The extras of the panel's three loops add to about 40 ms, the measured extra of the first frame (+37.4 ms
[+32.9, +42.0]). The real panel's comparison
count depends on its sort `[I: about n log n for 68 units, 400-550]`; `CanHandleAction` ran about 1,300 times a
selection in the exploratory run (15,688 / 12), so the panel runs its action loop more than once a selection `[I]`.

## 5. The fix, for the MC (no product code changed in this ticket)

Ranked by the time they remove from the selection's frame (laptop, 4.3; the first frame's extra is +37.4 ms):

1. **The unit list's sort: compute each unit's distance once** (measured by ticket 0917, section 8: **17.9 ms** of the
   first interval [13.4, 22.5]; corrected 2026-11-29, was "about 27 of the 40 ms" from the micro chunk's 536
   comparisons, while the real panel's sort makes about 280: about 2,800 crossings, not 5,400; the memoised pattern
   measured 1.1 ms in the product against 31.5). Done by 0917 (built, shipping pending the owner). A Lua-only change in VP's
   `(3a) VP - EUI Compatibility Files/LUA/UnitPanel.lua`, `UpdateDisplayNow` / `sortUnitsByDistanceToSelectedUnit`: read
   the head unit's position once and each ribbon unit's distance once into a table keyed by its id before
   `Controls.UnitStack:SortChildren`, then compare table entries (68 units: about 270 calls instead of about 5,400). The
   same order, so the same picture. Delivery: an upstream VP pull request, and in the meantime the installer lays VP's
   fixed file where the installed file has the release's exact hash (ticket 0638's route, D225). A product-only
   alternative without a Lua change: the proxy answers `Map.PlotDistance` locally (a pure function of the two plots and
   the map's size and wrap; about 1,070 of the 5,400 crossings) and `Player.GetUnitByID` / `Unit.GetX` / `GetY` from a
   mirror of the active player's unit positions (epic 0042 keeps unit positions for EUI's flags) `[I: that mirror's fit
   not checked]`. Files: `proxy/src/` (the UI-Lua local answers, `ProxyLocal`).
2. **`Game.CanHandleAction`'s four engine calls back** (about 12 ms a pass of the action loop). Done by 0918 with
   route (a) (section 9, 2026-11-29: -10.4 ms [7.0, 13.8] on the first interval against 0917; built, not shipped; route
   (b) would have removed only about 3 of the 8 crossings a call, 9.1). Each call asks the EXE
   `shiftKey`, `isCitySelection`, `GetHeadSelectedUnit` and `CanDoInterfaceMode` (`CvGame::canHandleAction`). Two
   routes: (a) a batch Lua function in the DLL, `Game.CanHandleActions(plot, bTestVisible)` returning the whole list in
   one call (fork: `CvGameCoreDLL_Expansion2/Lua/CvLuaGame.{h,cpp}`, `CvGame.cpp`), used by the same UnitPanel.lua when
   present: one crossing instead of about 2,700 (in and out) a pass, and faster on the 32-bit DLL too; (b) product-only:
   the proxy sends the EXE's `shiftKey`, `isCitySelection` and the head selected unit with each UI Lua call, and the
   server answers those three from the call's values while the EXE's UI thread is blocked in that call (`proxy/src/`
   the Lua call path, `server/src/` the engine stub) `[I: correct only while the EXE cannot change them during the
   call; three of the four calls back]`.
3. **The promotions loop** (about 1.5 ms): leave it.
4. **The long glides' plot queries and the server's predraw** (section 4.1, the second part): not split here; a
   follow-up measurement if the first frame's fix does not bring the pans to stock's.

Epic 0686 (frame pacing): this is a new item for its list, apart from F0-F4 (frame-rate-phase2.md 4.3): an
EXE-main-thread cost per selection, from UI Lua crossing call by call.

## 6. Not verified

- The micro chunk runs in the harness's Lua state, not in the unit panel's; the crossing cost of a call is the same on
  either channel `[I]`.
- How often the unit panel runs its action loop per selection (more than once, 4.3) was not traced.
- Only the laptop (Quadro P3000, i7-7700HQ, EXE 4390913), the huge T350 save, quick modes on, vsync off. A player with
  fewer units has a shorter sort (it grows with the units: n log n).
- The first frame's cost in the owner's own session was not read (no report of theirs was used).
- No fix was built or run: the gains in section 5 are the timed patterns of 4.3, not a patched unit panel.
- The real panel's loop counts in that frame (its sort's comparisons, the action loop's passes) are inferred from
  the proxy's totals and the code, not counted inside the panel.
- The long glides' extra (the longest later interval +13.5 ms, against +5.6 ms not significant on the shorter drags)
  is not split between the plot queries crossing and the server's predraw.
- The meas0904 skip uses `Game.HandleAction` through the Lua channel, as the unit panel's button does; the owner's
  pans follow a move that used the unit's moves. Both end in the same `updateSelectionList` path `[C]`.

## 7. Commands

```
# offline checks
python -X utf8 -m unittest discover -s perf/evidence/0904 -p test_an0904.py
python -I -X utf8 perf/evidence/0904/job0904.py --save VP55-HUGE_0350-B --dry-run
# the laptop series (in the background, inside MC-B's grant; the job runs the submitting HEAD: commit first)
# (the harness natives first: cmd //c "$(cygpath -w "$PWD/tools/harness/native/build.bat")")
ORDERS="sp ps sp ps sp ps" OUT=F:/c5-64bit-work/0904/series JOBARGS="--cycles 16 --csv --pass-long-ms 8" \
  bash perf/evidence/0904/series0904.sh          # about 17 min a pair job on the huge T350 save
# the tables (plain python: drag0738's helpers import OpenCV from the user site)
python -X utf8 perf/evidence/0904/an0904.py F:/c5-64bit-work/0904/series/2026* --json <f> --tsv <f>
```

## 8. Fix 1 measured: the unit panel's sort with each distance computed once (ticket 0917, 2026-11-29)

Written 2026-11-29 10:3x by impl-0917 (account A, branch `task-0917-unitpanel-distance-memo`). The change:
`tools/installer/vp_own_fixes.py` `unitpanel-sort` (`../03-dll-engine-boundary/upstream-lua-fixes.md` section 9).

### 8.1 Method `[C: the scripts]`

`perf/evidence/0917/job0917.py`: 0904's job with arms by letter, one launch each on the same copy: s = stock (the
copy's VP 5.5), p = product (the 0.1b5h2 installer laid, as 0904), f = product with the fixed `UnitPanel.lua` laid by
copy over VP's after the installer (VP's file kept, its SHA-256 `fbf8cab0...` checked before and put back by hash after
the stop), t = stock with the fixed file (acceptance (5)). Everything else is 0904's (save `VP55-HUGE_0350-B`, 16
skips, `--csv --pass-long-ms 8`, quick modes on, vsync off, meas0904's measurement). Each arm also runs LUA_EQUIV after
its cycles: the release's comparator and the fixed one (the very text of the edits, in the harness's InGame Lua state,
the same game calls) over every ordered pair of the active player's 68 units plus one missing ID, and an insertion
sort with each. Analysis `perf/evidence/0917/an0917.py` (an0904's per-stimulus metrics, the arm named by its folder;
launches as the runs, Welch and job-paired intervals; the Lua crossings per stimulus window from the proxy's labelled
snapshots). On 0904's own series an0917 gives 0904's numbers (product - stock first interval +37.43 [32.90, 41.95]).

Series: laptop `tb1-55` (EXE 4390913), 6 quiet headed jobs, orders `spft fps pfs sfp psf fsp` (each of s, p, f once
in each position twice), jobs `20261129-074912-2140`, `-082232-bfc7`, `-084743-5802`, `-091254-36b4`,
`-093829-2d59`, `-100439-a4b6`, 2026-11-29 07:49-10:30, each rc 0, `alone=True undisturbed=False`, foreign cores
0.25-0.27; every arm's file and DLL back by hash. About 8 min a launch. Tables `perf/evidence/0917/an0917-series.tsv`
(and `F:/c5-64bit-work/0917/series/an0917.json`).

### 8.2 Results `[L]` (per-launch means, n = 6 an arm, 78 auto pans and 60 drags an arm)

| metric | stock | product | product + fix | fix - product (95 %) | fix - stock (95 %) |
|---|---|---|---|---|---|
| auto: first camera interval, ms | 24.59 | 61.85 | **43.91** | **-17.94 [-22.47, -13.42]** (paired -17.94 [-21.60, -14.29]; mdd 6.3) | +19.32 [+16.64, +22.01] |
| auto: EXE frame max in the 3 s (Lua hook), ms | 28.32 | 60.40 | 43.03 | -17.37 [-21.54, -13.20] | +14.71 [+11.75, +17.66] |
| auto: EXE frames over 50 ms a pan | 0.03 | 1.08 | 0.28 | -0.79 [-1.07, -0.52] | +0.26 [+0.12, +0.40] |
| auto: the EXE's own work before the insertion, max (composite CSV), ms | - | 56.34 | 37.91 | -18.44 [-22.47, -14.40] | - |
| auto: longest later interval, ms | 18.28 | 28.36 | 29.65 | +1.29 [-1.36, +3.94] | +11.37 |
| auto: frames a second after the first | 82.16 | 67.21 | 65.79 | -1.42 [-5.25, +2.41] | -16.37 |
| auto: duration, ms | 593 | 746 | 738 | -8 [-43, +26] | +144 |
| drag: first camera interval, ms | 14.10 | 14.83 | 15.57 | +0.74 [-1.89, +3.36] | +1.47 [-4.08, +7.01] |
| drag: longest interval, ms | 37.71 | 45.05 | 46.02 | +0.96 [-5.82, +7.75] | +8.31 |
| Lua crossings (`rt:LuaCall`) per auto stimulus window | - | 7,010 | 4,184 | -2,827 | - |
| Lua crossings per drag window | - | 414 | 420 | +6 | - |

- The product's deficit reproduces 0904's: product - stock first interval **+37.27 [+32.87, +41.66]** (0904: +37.43).
- **The fix takes 17.9 ms off the first frame of every auto pan and leaves +19.3 ms over stock** (the ticket's
  expectation was "toward about +10 ms"). Nothing else moves: the rest of the pan, the drag (+0.7 ms [-1.9, +3.4]) and
  the frame at rest are unchanged within their intervals. The EXE frames over 50 ms fall from 1.08 to 0.28 a pan.
- **Why it moved, and why less than 0904 expected** `[L]`: the fixed arm crosses 2,827 fewer Lua calls per auto
  stimulus (7,010 -> 4,184; drags unchanged), so the real panel's sort made about 3,100 calls with the release's
  comparator (about 280 comparisons of 68 entries plus its own calls, against 0904's micro chunk of 536 comparisons
  and 5,400 calls). 17.9 ms / 2,827 = 6.3 us a crossing, the per-call cost 0904 measured ((31.5 - 4.7) ms / 5,400 =
  5.0 us). So the sort's share of the deficit was about 18 ms, not 27.
- **What remains of the +19.3 ms** `[I from 4.3 and these rows]`: the action loop's `Game.CanHandleAction` with its four
  engine calls back (micro 13.5 against 4.9 ms in this series, and the panel runs it more than once a selection, 4.3),
  the promotions loop (+1.7 ms), and the product's general frame gap (+2.4 ms at rest). Fix 2 of section 5 is the next
  step for the auto pan's first frame.
- **Same order** `[L]`: LUA_EQUIV in all 19 arms: 68 units, 4,761 ordered pairs, **0 pairs where the two comparators
  differ**, the same insertion-sort order; the release's comparator over the 4,761 pairs took 30-38 ms in stock and
  about 210 ms in the product, the fixed one 2-4 ms (the Lua clock, whole ms). The 16 selections of the auto cycle
  chose the same 16 units in the same order in all 19 launches (one distinct sequence). No `UnitPanel` line in
  `Lua.log` in any arm.
- **The 32-bit game with the fixed file** (arm t, job 1, one launch) `[L]`: the same 16 selections and pans, LUA_EQUIV
  0 differences, first interval 20.90 ms against the same job's stock 22.56 ms (one launch: a smoke, not a
  statistic); micro sort pattern 4.0 / memoised 0 ms.

Statistics: grade A by PERFORMANCE.md 2.6 for the s/p/f rows (6 interleaved launches an arm in rotating order, quiet
testbed jobs, one process at a time, load recorded), laptop only; arm t is one launch.

### 8.3 Not verified

- The fixed file was laid by copy over the installer-laid product, not by an installer carrying the row (the
  installer's handling is proved by the hermetic suites, `../03-dll-engine-boundary/upstream-lua-fixes.md` 9.3).
- Laptop only (Quadro P3000, i7-7700HQ), the huge T350 save with 68 units; a player with fewer units has a shorter sort.
- The split of the remaining +19.3 ms between the action loop, the promotions loop and the general gap is inferred,
  not measured with fix 1 in place.

### 8.4 Commands

```
# the fixed file once (vp_own_fixes.apply on the clone's Release-5.5 file, CRLF): C:/c5-64bit-work/0917/UnitPanel.fixed.lua
ORDERS="spft fps pfs sfp psf fsp" OUT=F:/c5-64bit-work/0917/series FIXED=C:/c5-64bit-work/0917/UnitPanel.fixed.lua \
  FIXED_SHA=806f7cb2b276d61e485021e5c97800b3b0c1778bc778ecd6187ee5a6292c336b JOBARGS="--cycles 16 --csv --pass-long-ms 8" \
  bash perf/evidence/0917/series0917.sh            # in the background; about 25 min a 3-letter job
python -X utf8 perf/evidence/0917/an0917.py F:/c5-64bit-work/0917/series/2026* --tsv <f> --json <f>
```

## 9. Fix 2: the unit panel's actions through one batch call, Game.CanHandleActions (ticket 0918, 2026-11-29)

Written 2026-11-29 from 14:14 EST by impl-0918 (account A, branch `task-0918-canhandleaction-crossings`). Route (a) of
section 5 item 2, approved by the MC (#22865, 14:4x): a batch Lua function in the DLL, used by the unit panel only when
the DLL has it. Shipping waits for the owner's yes with the measured gain; not in beta 6.

### 9.1 Why route (a), not (b) `[L: 0917's fixed-arm snapshots; C: CvGame.cpp]`

In 0917's fixed arm (job `20261129-100439-a4b6`, out/fixed, `vpproxy-snapshot-methods.tsv`, window cyc02, 201 frames)
one auto stimulus served `GetHeadSelectedUnit` 1,128, `isCitySelection` 1,120, `shiftKey` 1,120 and
`CanDoInterfaceMode` 1,099 times back to the EXE, and crossed `ICvPlayer1::GetUnit(int)` 1,504,
`ICvUnit1::IsDelayedDeathExported() const` 1,501 and `ICvUnknown::Destroy()` about 1,500 times to the server. The EXE's
`GetHeadSelectedUnit` turns the selection's head (an IDInfo) into a unit object by asking the DLL for it, so each
`Game.CanHandleAction` is about 8 crossings: the Lua call, four calls back, and three calls forward nested in the
`GetHeadSelectedUnit` callback. Route (b) (the proxy sends shiftKey, isCitySelection and the head unit with the Lua call)
removes three calls back but not the nested three: the proxy too can get the head unit only by that same EXE call, so
about 3 of 8 crossings (`[I]` about 40 %). Route (a) makes the whole loop one Lua crossing plus the four callbacks once
(and `CanDoInterfaceMode` once per interface mode met). `proxy-calls.tsv` of that run times the EXE's side of each
callback: `GetHeadSelectedUnit` 10.4 us a call (it holds the three nested crossings), `CanDoInterfaceMode` 1.8 us,
`shiftKey` 1.0 us, `isCitySelection` 0.95 us.

### 9.2 The change

- **DLL** (fork, local clone `C:/c5-64bit-work/0918/fork`, handle identity D329; not pushed until the hand-back): one
  commit, the same patch-id `b7cc450f2f65` on three branches: `x64-0918-canhandleactions-on-8459e414d` 3a3ebeac1 (on
  8459e414d, 0.1b5h2's x64 DLL commit, for the laptop A/B), `x64-0918-canhandleactions` 9bbfe1907 (on ac472986a, main's
  x64 pin) and `i0-0918-canhandleactions` 63003af46 (on a7949901d, main's i0 pin). (Two earlier forms, amended before
  any push: 7ed916c89 failed the narrowing gate, 366dbf991 tested hidden actions too, see 9.4.) `CvGame::canHandleAction(iAction, pPlot,
  bTestVisible)` is unchanged in behaviour: it calls a new overload with a `CvGame::ActionTestCache*` of NULL. The
  overload reads the shift key, the city selection, the head selected unit and `CanDoInterfaceMode(mode, bTestVisible)`
  through the cache when one is given; the cache asks the engine for each at most once while it lives (the head unit's
  engine reference is kept until the cache ends, as canHandleAction keeps it until it returns). Lua:
  `Game.CanHandleActions(pPlot, bTestVisible [, aiActions])` makes `canHandleAction` for every VISIBLE action
  (`CvActionInfo::isVisible`, the `Visible` of `GameInfoActions`, the rows a unit panel tests) or for the IDs in the
  array, with one cache, and returns a table with `[actionID] = true` for each action allowed. Hidden actions are not
  tested by default because one of them stops the game (9.4). `canDoControl`'s own
  engine reads (`isFocused`, `getSelectionPlot`) stay per action (about 20 control actions).
- **Why the cache is exact inside one call** `[C: CvGame.cpp canHandleAction, CvLuaGame.cpp; I: the EXE side]`: the
  batch is one DLL call; the EXE's UI thread is blocked in it (in the product: in the proxy's wait, which pumps no
  window messages, `proxy_rt.cpp` has no PeekMessage/GetMessage on that path; in the 32-bit game: in the DLL), and
  nothing in canHandleAction selects, presses, opens or changes the interface. So the four values cannot change between
  two actions of the batch. `[I]` A GameEvents hook raised from CanStartMission/canDoCommand runs Lua in the EXE's
  state; a mod whose hook changed the selection in the middle of the loop would see the old selection in the batch
  where the release's loop would see the new one. No such hook is known.
- **Unit panel** (`tools/installer/vp_own_fixes.py` `unitpanel-actions`, `'shipped': False`, so out of
  `for_release`, the fix table and every installer): the visible-actions loop takes `Game.CanHandleActions(plot, true)`
  once; the shown actions are tested with `Game.CanHandleActions(plot, false, <their IDs>)` once; where the DLL has no
  such function (VP's own DLL, the player's 32-bit DLL) the release's calls are made, unchanged. The edits do not touch
  0917's lines and apply with or without them. Shipping: the installer replaces a file by one table row, so the two
  fixes become one row of the file then (vp_lua_fixes.tsv regenerated; a touch outside this ticket).
- **Tests**: `tools/installer/tests/test_vp_own_fixes_actions.py` (6/6, 2026-11-29): the release's whole
  `UpdateUnitActions` and the fixed one, run under Lua 5.1 (lupa) on 120 random scenes, give the same buttons, order,
  enabled state and panel state; with the batch the panel calls `CanHandleAction` 0 times and `CanHandleActions` 1-2
  times; without it, exactly the release's calls; a batch wrong on one action is caught (>= 35 of 40); the fix is not
  shipped; it compiles; release + sort + actions in CRLF is the file the series measured (`d7a0f171...`).

### 9.3 Method (laptop, `perf/evidence/0918/job0918.py`, `series0918.sh`, `an0918.py`) `[C: the scripts]`

0917's job with arms by letter on the laptop's `tb1-55` (VP 5.5, EXE 4390913), save `VP55-HUGE_0350-B`, 16 skips,
`--csv --pass-long-ms 8`, quick modes on, vsync off: o = the 0.1b5h2 installer as is (0904's baseline), f = o + 0917's
UnitPanel.lua (`806f7cb2...`, 0917's arm), c = f + the x64 DLL of 3a3ebeac1 laid over the installer's (`df40f3af...`)
with `VP64/manifest.json`'s `x64_dll.sha256` set to it (both kept and put back by hash), b = c with 0918's
UnitPanel.lua (`d7a0f171...`), u = stock with the 32-bit DLL of 63003af46 (provision.py set-dll) and 0918's panel. The
x64 DLL is built `release-pgo` with 0.1b5h2's own profile (`keep/pgo/vp64-8459e414d.profdata`; 1 hash mismatch and 8
missing functions of 47,427, the new code), so c differs from f only in canHandleAction's code and the new function. In
c, b and u LUA_IDENT runs after the cycles: 12 units selected in turn (UI.SelectUnit), each on its plot, on nil and on a
plot two away, with bTestVisible true and false, every VISIBLE action's `Game.CanHandleAction` against
`Game.CanHandleActions` (the default, and the list form); then the visible-action loop against one batch call on the
head unit (5 repeats, the Lua clock). Recovery of an arm left by a failed job: `perf/evidence/0918/recover0918.py`.

### 9.4 Two smoke failures and what they taught `[L, C]`

- **Job 20261129-152445-50ae (15:28, arm b): "pack: hash-mismatch".** The proxy checks the x64 DLL against
  `VP64/manifest.json`'s `x64_dll.sha256` (`proxy/src/proxy_pack.cpp`, kHashMismatch) and the job had laid the DLL
  alone; the patch ended the game and showed its D118 popup, as designed. A swap of the x64 DLL into an installed
  layout must rewrite that hash (job0918's `lay_x64` now does, by hash both ways). Recovered by job
  20261129-153417-5b45 (rc 0, every file back by hash).
- **Job 20261129-153853-a788 (15:41, arm b): the server's dll-fatal `check: iData1 != NO_PLAYER
  (CvUnitMission.cpp:1017)`** during LUA_IDENT, after the 16 cycles had run with the batch panel. Root cause `[C:
  CvUnitMission.cpp CanStartMission, CvGameCoreUtils.cpp CvPreconditionFailedFormat; L: the D119 report
  `VP64/reports/20261129-154735`, "the Lua call that led there: Game.CanHandleActions(a Plot object, true, a table (640
  entries)) on the core channel"]`: LUA_IDENT asked the list form for every row of `GameInfoActions`, 640 rows of which
  553 are visible (the "553" of 4.3 is the visible ones), so 87 hidden actions were tested (the default form, meant to
  test every action, in fact tested none: the third bullet; the per-action loop would have met the same check next);
  for the hidden action of
  `MISSION_MOVE_TO_UNIT` the action's mission data is no player, and `CvUnitMission::CanStartMission` meets
  `PRECONDITION(iData1 != NO_PLAYER)`, which shows its dialog and traps in every build, stock VP's release DLL
  included (`CvPreconditionFailedFormat` ends in `BUILTIN_TRAP`). So `Game.CanHandleAction(<that action>)` from any
  Lua stops stock VP as well; the unit panels never reach it because they test only `action.Visible` rows. Fix: the
  batch's default is the visible actions (3a3ebeac1); LUA_IDENT tests the visible rows only. The game was ended by the
  server's fatal path and the patch's popup shown (D118, as designed). Recovered by job 20261129-160515-999d (rc 0).
- **Job 20261129-170028-8f72 (17:01, arms b, u): LUA_IDENT diff 488 of 39,816 tests**, every one "single true,
  list form true, default form false". Root cause `[C: CvLuaGame.cpp lCanHandleActions; L: proxy-lua-calls.tsv]`: the
  binding pushed its result table before it asked `lua_istable(L, 3)`, so with two arguments it found its own empty
  table at index 3, took the list path over 0 IDs and returned an empty table (the UI's calls: 36, 11 us and 16 bytes
  out each; the same in smoke 2's build). So the panel showed no action buttons in that arm and the crossing counts of
  smoke 2 (9.4 first lines of the issue log) measured a panel that tested nothing: they are void. The identity check
  did its job. Fixed in 0b3e5312d (the argument read first), heads `x64-0918-canhandleactions-on-8459e414d` 0b3e5312d,
  `x64-0918-canhandleactions` 00e33b6b8, `i0-0918-canhandleactions` 751942871, patch-id `ac8545d52aec` (this
  replaces the heads named in 9.2). The u arm (32-bit) never got in game: the harness's Lua channel needs the
  instance-aware build, and 0766's IA patch does not apply to i0-vp55's tree with 0902's Lua commits
  (CvLuaSupport.cpp/.h); the 32-bit arm was dropped from the series. All of the job's files were put back by its own
  restore (exit 10 is the identity's).

### 9.5 Results `[L]` (laptop series, grade A, 2026-11-29 18:02-21:32)

Six quiet headed jobs on `tb1-55`, one launch an arm each, orders `ofcb fcbo cbof bofc bcfo fobc`
(`F:/c5-64bit-work/0918/series3`, jobs `20261129-180213-56d9`, `-183758-be43`, `-191250-5199`, `-194740-3d83`,
`-202220-ac0d`, `-205748-88a7`), every job rc 0 and every file back by hash, `alone=True undisturbed=False`, foreign
cores 0.21-0.24; about 34 min a 4-arm job. Builds: the 0.1b5h2 installer (`366edec2...`; its x64 DLL `df40f3af...`,
release-pgo); the x64 DLL of 0b3e5312d `d2cd7662...` (release-pgo, the same profile). Smoke job `20261129-175237-30c7`
(arm b alone) is not in the tables. Tables `perf/evidence/0918/an0918-series.tsv` (an0918.py; JSON in the series
folder). Per-launch means, n = 6 an arm (78 auto pans and 60 drags an arm):

| metric | o: release | f: + 0917's sort | c: f + the batch DLL | b: c + the batch panel |
|---|---|---|---|---|
| auto: first camera interval, ms | 65.81 [61.54, 70.09] | 46.74 [43.77, 49.72] | 44.32 [42.79, 45.85] | **36.36 [33.84, 38.89]** |
| auto: EXE frame max in the 3 s (Lua hook), ms | 64.54 | 47.54 | 44.17 | 38.54 |
| auto: the EXE's own work before the insertion, max (composite CSV), ms | 59.88 | 40.73 | 38.17 | 29.98 |
| auto: EXE frames over 50 ms a pan | 1.26 | 0.59 | 0.42 | 0.32 |
| auto: frames a second after the first | 56.30 | 58.27 | 57.51 | 56.33 |
| drag: first camera interval, ms | 17.18 | 15.71 | 16.17 | 15.50 |

| comparison (auto: first camera interval) | Welch 95 % | paired by job | smallest detectable |
|---|---|---|---|
| b - o (against 0904's baseline) | **-29.45 [-33.89, -25.01]** | -29.45 [-33.10, -25.80] | 6.16 |
| b - f (against 0917) | **-10.38 [-13.78, -6.99]** | -10.38 [-13.49, -7.27] | 4.73 |
| b - c (the panel alone, same DLL) | -7.95 [-10.59, -5.32] | -7.95 [-9.87, -6.04] | 3.66 |
| c - f (the DLL build alone) | -2.43 [-5.46, +0.61] (not significant) | -2.43 [-4.94, +0.09] | 4.20 |
| f - o (0917 again) | -19.07 [-23.66, -14.48] | -19.07 [-22.62, -15.52] | 6.38 |

- **The batch takes 10.4 ms off the first frame of every auto pan against 0917's panel** (29.5 ms against the
  release); the EXE's own work before the insertion falls by 10.75 ms [7.65, 13.85] against f. f - o reproduces 0917
  (-19.1 against 0917's -17.9). The drag is unchanged (b - f +-0.2 ms [-2.2, +1.8]), as are the frame at rest and the
  glide's duration; the frame rate after the first frame is 1.9 fps lower in b than f, not significant
  (-1.94 [-5.00, +1.12]; at rest -3.14 [-6.23, -0.04] Welch, paired [-6.83, +0.56]) `[I: noise; nothing in the batch runs after the selection's frame]`.
- **The DLL build alone (c - f) is not a significant difference**: -2.4 ms [-5.5, +0.6]. With the same DLL, the panel's
  batch is worth 7.95 ms [5.3, 10.6]; the rest of b - f (about 2.4 ms) is c - f, inside its interval of zero. The
  claim of this ticket is the b - f and b - c rows.
- **Why it moved** (the proxy's labelled snapshots, mean an auto stimulus's window, n = 6): f against b:
  `rt:LuaCall` 4,255 -> 3,120 (-1,135: about 1,120 CanHandleAction calls become 2-3 CanHandleActions a selection);
  calls back to the EXE `shiftKey` 1,123 -> 6, `isCitySelection` 1,123 -> 6, `GetHeadSelectedUnit` 1,132 -> 16,
  `CanDoInterfaceMode` 1,100 -> 40 (once per interface mode met); nested in GetHeadSelectedUnit, `ICvPlayer1::GetUnit`
  1,541 -> 415 and `ICvUnit1::IsDelayedDeathExported` 1,548 -> 422. About 7,800 crossings fewer a selection for
  10.4 ms: 1.3 us each on average, the callbacks being cheaper than 0917's Lua crossings (6.3 us) `[I]`. c's counts
  equal f's (the DLL alone changes no call). In the harness's Lua state (LUA_IDENT micro, the Lua clock, 5 repeats):
  the 553 visible actions one call each 6.4-15.0 ms, one batch call 0.8-1.6 ms.
- **Identity** `[L]`: LUA_IDENT in all 12 arms with the batch DLL (c and b) and in the smoke: 12 units selected in
  turn, 553 visible actions, 3 plots (the unit's, nil, two away), bTestVisible true and false, the default and the list
  form: **0 differences in 39,816 tests each** (488 allowed), 517,608 tests in all. No `UnitPanel` error line in
  `Lua.log` in any arm. The panel's own tests: 9.2.
- **What remains**: b's first interval 36.4 ms; stock's was 24.6 ms in 0917's series (another set: not comparable at
  grade A, `[I]` about +12 ms). Of it the promotions loop (+1.5 ms, 4.3), the general frame gap (+2.4 at rest, 8.2),
  and the rest of the selection's Lua (the 3,120 remaining Lua calls a window: plot queries of the panel's other
  updates) `[I]`.

### 9.6 Not verified

- The 32-bit DLL with the function (751942871, release build `2f1d786f...`, it links) was not run: the laptop's
  instance needs the instance-aware build for the harness's Lua channel, and 0766's IA patch conflicts with i0-vp55's
  Lua commits (9.4). (Since 2026-11-29 evening main has `tools/release/ia/ia-a7949901d.patch`, ticket 0825: an IA patch
  for exactly that pin, which would make the u arm of job0918 runnable.) The 32-bit argument is code only: canHandleAction's behaviour is unchanged (a NULL cache), and the
  panel keeps the release's loop where the function is missing (the lupa test).
- The batch DLL was laid by copy over the installer's (with the manifest's hash), not built by a release take; it is
  not in any installer. The panel row is not shipped (`'shipped': False`); shipping needs the fork branch in the
  release's DLL, one row for the file with 0917's edits, and the owner's yes.
- Laptop only, the huge T350 save, quick modes on, vsync off. EUI's panel only; VP's and CP's own unit panels
  (`(2) Vox Populi/LUA/UnitPanel.lua`, `(1) Community Patch/LUA/UnitPanel.lua`) have the same loops and are not changed.
- The GameEvents caveat of 9.2 (a hook that changes the selection in the middle of the batch) is not tested.
- No D10 run: canHandleAction is reached only from UI paths (Lua, handleAction, GetAction for keys) `[C]`, so no
  game state can change.

### 9.7 Commands

```
# the fork branches (pushed at the hand-back): x64-0918-canhandleactions (ac472986a), i0-0918-canhandleactions
# (a7949901d), x64-0918-canhandleactions-on-8459e414d (8459e414d, the A/B's DLL)
python -I perf/quietlock/quietlock.py run --who <t> --what "x64 DLL" -- python -I -X utf8 tools/x64-dll/build.py \
  --src <fork tree at the -on-8459e414d branch> --unlocked --config release-pgo \
  --profile C:/c5-64bit-work/keep/pgo/vp64-8459e414d.profdata --profile-unlocked \
  --stubs C:/c5-64bit-work/keep/pins-5.5-8459e414d/deps-x64-release/stubs --out <out> --shorten --jobs 8 --clean
python -I perf/evidence/0918/mkfixed0918.py C:/c5-64bit-work/0917/UnitPanel.fixed.lua <out>/UnitPanel.batch.lua
python -X utf8 tools/installer/tests/test_vp_own_fixes_actions.py -v
ORDERS="ofcb fcbo cbof bofc bcfo fobc" OUT=<fetch root> FIXED=C:/c5-64bit-work/0917/UnitPanel.fixed.lua \
  BATCH=<UnitPanel.batch.lua> X64=<the x64 DLL> JOBARGS="--cycles 16 --csv --pass-long-ms 8" \
  bash perf/evidence/0918/series0918.sh            # in the background; about 34 min a 4-arm job; stops on a failed job
python -X utf8 perf/evidence/0918/an0918.py <fetch root>/2026* --tsv <f> --json <f>
# a job that stopped with a box open (exit 8) left its arm on the copy: put it back
python -I -X utf8 tools/testbed/tb.py --host laptop submit --headed --name "0918 recover <job>" --timeout 3600 \
  --file tools/harness/native/bin=native --file <installer .exe>=inst/installer.exe -- \
  "%TESTBED_PYTHON%" perf/evidence/0918/recover0918.py --job <job> --instance tb1-55 --dismiss-patch-popup
```

## 10. The whole pan, frame by frame (ticket 5226, 2026-12-04): step 0, offline, on 0917's and 0918's series

Written 2026-12-04 from 23:15 EST by impl-5226 (account B, branch `task-5226-auto-cycle-pan`). The owner, 2026-12-04
23:0x, after playing 0.1b7: "Camera movement is still choppy on the unit auto-cycle pan, even early game its quite
noticeable." Sections 4-9 measured the pan's FIRST interval; this section reads EVERY camera interval of every pan of the
series already fetched (no new run). Live 0.1b7 series (early and mid game): section 11, after MC-B's GO.

### 10.1 Method `[C: the script]`

`perf/evidence/5226/an5226.py` (tests `test_an5226.py`, 7/7, 2026-12-04) over the fetched jobs of 0917 (arms stock,
product = 0.1b5h2, fixed = + 0917's sort) and 0918 (series3: product, fixed, dllctl, batch = + 0918's
`Game.CanHandleActions` panel, the panel beta 6 and 0.1b7 ship). Both: laptop `tb1-55`, EXE 4390913, save
`VP55-HUGE_0350-B` (huge T350, 68 units of the active player), 16 skips and 16 drags a launch, vsync off, quick modes on,
TEST ONLY `render_pass_long_ms=8`; per-launch means, n = 6 launches an arm, grade A within each series (PERFORMANCE.md 2.6),
never across the two series. Per pan (cam0748's camera rows, one per EXE frame with a new camera, as an0904): intervals
g_1..g_n binned **first** (g_1, the selection's frame), **early** (g_2, g_3), **middle**, **last** (the last 3, the
ease-out); per pan the median interval, jank (intervals over 1.5x / 2x the pan's own median), intervals over 25 / 33.4 /
50 ms. Product arms: each camera interval split from the composite's lockstep rows (matched by `pub_qpc` within 8 ms of
the camera row) into **pre** (present to the next publish: the EXE's frame start, its update and the UI Lua run there),
**exe** (publish to insertion: the EXE's own work before the server's picture), **wait** (the lockstep wait), **tail**
(insertion to present). A slow interval (over 25 ms and over 1.5x its pan's median) gets the class of the part with the
largest excess over the same launch's drag frames: EXE-update, EXE-before-insertion, **server** (wait, with the server's
pass itself over its control by more than half the wait's excess), **publish-to-ready** (wait, the pass not longer:
the server started late or did other work before it), present, extra-frames (more than one EXE frame for one camera step:
the drags' posted moves, both arms). Beside it: the server's `pass long:` lines overlapping the interval (their stages),
and the decal work the server logs with a wall clock (`forest: merged N Tree_Shadow decals ... X ms`, `decals: set
generation ... in use: ... X ms`, put on the QPC scale by the `pass long:` lines, which carry both).

### 10.2 The whole auto pan against stock (0917's series: stock, release, + sort) `[L]`

Per-launch means, n = 6 an arm (`perf/evidence/5226/an5226-0917.tsv`; 247 auto pans, 190 drags):

| auto pan | stock | 0.1b5h2 | + 0917 sort | sort - stock (95 %) |
|---|---|---|---|---|
| first interval, ms | 24.59 | 61.85 | 43.91 | +19.32 [+16.64, +22.01] |
| early (2-3) mean, ms | 12.77 | 18.43 | 18.58 | +5.81 [+4.93, +6.69] |
| middle mean, ms | 12.43 | 15.79 | 16.06 | +3.63 [+2.85, +4.41] |
| middle max, ms | 17.47 | 27.88 | 29.28 | **+11.81 [+9.71, +13.92]** |
| last 3 mean, ms | 11.80 | 13.74 | 13.82 | +2.01 [+1.37, +2.65] |
| median interval of the pan, ms | 12.24 | 14.79 | 15.08 | +2.83 [+2.15, +3.52] |
| sd of the pan's intervals, ms | 2.61 | 8.29 | 6.11 | +3.50 [+3.10, +3.91] |
| intervals over 25 ms a pan | 0.50 | 4.10 | 4.31 | **+3.81 [+3.52, +4.10]** |
| intervals over 33.4 ms a pan | 0.08 | 2.49 | 2.42 | **+2.35 [+2.06, +2.63]** |
| jank (> 1.5x the pan's median) a pan | 1.47 | 4.00 | 3.65 | +2.18 [+1.85, +2.51] |
| longest interval, ms | 24.83 | 61.90 | 44.72 | +19.89 [+17.16, +22.62] |
| duration, ms (intervals) | 593 (46.6) | 746 (44.4) | 738 (44.3) | +144 [+117, +171] |

The drags of the same launches (control): middle mean 13.77 / 17.45 / 18.05, intervals over 25 ms 5.50 / 7.57 / 7.85 a
drag (the drag's own posted-move cadence makes uneven intervals in both arms; product - stock +2.07 [+0.31, +3.82]).

- **What "choppy" is in numbers:** stock's auto pan has about one interval in two pans over 25 ms and almost none over
  33 ms (an even 80 fps glide); the product's has about 4 over 25 ms and 2.4 over 33 ms **in every pan**, three of them
  after the first frame. The first frame is one hitch; the rest are in the glide's middle.

### 10.3 Which frames, and why (0918's series: the beta-6/0.1b7 panel, arm batch) `[L]`

`perf/evidence/5226/an5226-0918.tsv` (312 auto pans, 240 drags). Arm batch (the panel 0.1b7 ships): first 36.36 ms,
middle mean 18.26 ms (product 17.55; drag of the same launches 20.98), longest 39.38 ms, 5.44 intervals over 25 and 2.64
over 33.4 ms a pan. Slow intervals of the 78 batch auto pans by class and position:

| class | first | early | middle | last | ms over the pan's median, per pan |
|---|---|---|---|---|---|
| EXE-before-insertion | 74 | 7 | 22 | 0 | 24.1 |
| **server** | 0 | 9 | **103** | 0 | **25.9** |
| **publish-to-ready** | 0 | 1 | **43** | 0 | **10.4** |
| EXE-update | 0 | 4 | 9 | 0 | 3.5 |
| unmatched | 0 | 0 | 7 | 0 | 1.3 |

- **The first frame** is the EXE's own work before the insertion (the unit panel's Lua at the selection, sections 4-9):
  first `exe` 29.9 ms in batch against 59.9 in the release; what is left there is section 9.5's remainder.
- **The middle of the glide is the server**, and the server's long passes in those intervals are `polls` (server class:
  45 of 54 with a long pass, polls 12.3 ms an interval) or `prepare` (publish-to-ready: 21 of 24, prepare 11.9 ms):
  the same work, the drain and the polls of the scene's taps (`TakeInputs` / `Scene::poll`), run before the camera's
  frame in either kind of pass (pan-coherence.md 5.17).
- **The work in those polls is the forest's Tree_Shadow decals merged into the decal set** `[L, C]`. As the glide
  brings forest plots into view, the server's forest module builds them and makes their Tree_Shadow decals
  (`ForestScene::addShadow`, `srv_forest_scene.cpp`); the next poll (`Scene::forestDecalPoll`, `srv_render_scene.cpp`)
  composes a NEW whole decal set (`ForestScene::composeDecals` -> `c5f::mergeShadows`, `render/src/forest/shadows.cpp`:
  a copy of the tap's every decal and vertex, about 17,800 decals on this save, plus every shadow and the marks) and hands
  it to the residency (`ResidencySource::setDecals`, `srv_residency_source.cpp`: every texture name checked against the
  install, about 261 names, and the whole set copied once more when it holds farm references). Logged: the merge
  **8.0-17.1 ms (median 10.7)** and the set **0-7.4 ms (median 4.0)**, about **2.45 times a pan**, 46.7 ms of render
  thread work a pan in arm batch (33.6 merge + 13.1 set); drags (short travel, 131 world units) almost never
  (0.03 a drag). On the render thread, in front of the camera's frame the EXE waits for (D242), each one is a hitch:

| arm (0918 series) | auto intervals | with decal work | slow with it | slow without | P(slow given decal work) | P(slow otherwise) | its excess over the pan's median, ms a pan |
|---|---|---|---|---|---|---|---|
| batch | 3,366 | 214 | 161 | 118 | **0.752** | 0.037 | **38.5** |
| product | 3,374 | 217 | 150 | 106 | 0.691 | 0.034 | 41.1 |

  (0917's series: 0.650 / 0.030 with the sort, 0.623 / 0.031 release.) So in the beta-6 panel's pans, 161 of the 279
  slow intervals carry a decal merge, and nearly every middle-of-glide hitch of the server classes is one.
- **The rest of the middle**: the product's frame is serial under lockstep: the server's pass (12.9 ms middle mean in
  batch, `srv`) starts at the publish and the EXE's work before the insertion (10.0 ms) runs beside it, so the frame is
  about the server's pass + the EXE's start and end (pre 3.2 + wait 4.5 + exe 10.0 + tail 0.5 = 18.3 ms against stock's
  12.4 ms in the other series `[I: across series]`). That is epic 0686's general gap, not this ticket's selection.
- **Why the glide also lasts longer** (+144 ms): the EXE's glide counts frames (section 4.1), and the product's frames
  are longer.

### 10.4 Fixes named (for MC-B; none built yet)

Ranked by the hitches they remove on this save `[I: from 10.3]`:

1. **Take the Tree_Shadow merge and the set hand-over off the camera's frame** (product-only, server; no stock behaviour,
   no memory beyond one set copy in flight): compose the merged set on a worker (`composeDecals` is a pure function of
   the tap's set, a snapshot of the shadows and the marks) and hand the finished set and its tile changes to the
   residency in a later poll; or, simpler, coalesce: while cameras arrive, apply the forest's pending decal changes at most
   once per a set time and otherwise between camera frames. The Tree_Shadows reach the picture only through the
   tiles' re-bake, which the server already does 120-220 ms after the change (render.log `decals: generation ... re-baked
   ..., the last 120.2 ms after the publication`), so one or two frames more do not change what the player sees `[I]`.
   Expected: most of the 38.5 ms a pan of decal hitches, about 2 of the 2.6 intervals over 33 ms a pan.
2. **Make the set cheaper** where it must stay on the thread: cache `setDecals`' texture-name checks (the names rarely
   change between generations) and avoid the second whole-set copy for farm references; append the shadows to a kept
   copy of the tap's set instead of copying the tap's 17,800 decals again (`mergeShadows`).
3. **The first frame** (36.4 ms against stock's 24.6): what section 9.5 left (promotions loop, the panel's other
   updates); and epic 0686's general frame gap for the rest of the glide.

### 10.4a Fix 1 as written (2026-12-04, commit 592b5ac7d; built and measured in section 11) `[C]`

- **Key** `render_forest_decal_async` (server.cfg; `0 | 1`, default 1 in `ParseHostConfig`, `srv_render_host.cpp`
  `g_forestDecalAsync`; `SceneOptions::forestDecalAsync`, false for tools, the offline player and scene tests;
  `ForestSceneOptions::asyncCompose`). The key's existence and default are the MC's call (D255; MC-B #30724).
- **What changes** (`server/src/forest/srv_forest_scene.cpp`): while the tap's set is the one of the last merge, a change
  of the Tree_Shadow decals no longer merges on the caller's thread: `composeDecals` hands on the last finished set and
  starts one merge on a worker (`std::async`; a copy of the built decals and the marks, the tap set held by its
  `shared_ptr`, `c5f::mergeShadows` unchanged); the changes pending at its start ride with it and `takeDecalChanges` hands
  them on only once its set is taken (`asyncCollect`, never blocking), so the residency still gets the set before the
  changes that need it (P13). A new tap set (the EXE's decal tap, the roads' or the farm's compose, the fields' cap) or the
  first set of a load still merges at once and then holds every change so far (`asyncAllReady`; a worker merge in flight is
  dropped when it ends). A new load or a restored span drops what is in flight (`asyncReset`). A worker that cannot start
  (no thread) is LOUD once and the scene merges on the caller's thread from then on.
- **What the player could see** `[I]`: a newly built plot's Tree_Shadow reaches the residency's set one worker merge later
  (about 10 ms on the huge save, so one frame or two while moving); its tiles are raised for the re-bake only then, and the
  re-bake itself already lands 120-220 ms after the change (measured on the mid save, 11.5a: p50 330-480 ms, p90 up to
  1.1 s, with the key on or off; corrected 2026-12-05). The `decals: set ... in use` hand-over (4-6 ms) stays on the
  render thread (fix 2 of 10.4).
- **Log**: the worker's merge line reads `..., on a worker, X ms` (an5226 counts it apart, `ev_worker_*`); `forest 1s:`
  gains `| async started= taken= dropped= held= worker_ms_max=` when the key is on.
- **Tests** (`server/tests/render/forest/test_forest_scene.cpp`, not yet run: the build waits for its START-REQUEST):
  `shadow_async` (nothing goes on before a set holds it; the compose after a build hands on the old set with no merge on the
  caller's thread and starts one worker; a change goes on only with a taken set, whichever finishes first; the worker's set
  equals a scene's without the option byte for byte; a drop, then a new tap set: merged at once with the drop, the worker's
  merge taken or dropped, never used after; the second line; a new load while a merge may run), `shadow_async_off_fails`
  (the same case with the option off must fail at "the compose merged on the caller's thread": the failing-first form),
  `host_config` (the key's 0 / 1 / refusal).

### 10.5 Not verified (step 0)

- The 0.1b7 build (the roads and farm decal producers of 4934/4852 also compose the set, `farmDecalPoll`,
  `roadsDecalPoll`; the minimap tick of 5203 in `TakeInputs`) and the early game: section 11 will measure them.
- The decal log line's time is a 1-ms wall clock put on the QPC scale through the `pass long:` lines: a line counts to
  an interval when it falls inside it or up to 10 ms after; the split of the polls stage into the merge and the other taps
  is by this time match, not by a timer inside the poll.
- Laptop only, huge T350 save, EXE 4390913 (the laptop has 26577625 since), vsync off.

### 10.5a The owner's own 0.1b7 session (read only under D380, 2026-12-05) `[L]`

The owner's run folder of the reported play (VP64 run `20261204-224105`, 22:41-23:03 EST, the workstation, 0.1b7 installed,
the server's `render_pass_long_ms` default 20 ms; path masked), its `render.log` read with
`python -I perf/evidence/5226/polls_neighbours.py <render.log> 15` (the logged work beside each polls / prepare pass):
- 4,457 `pass long:` lines (passes over 20 ms) in about 20 minutes; top stage **polls 2,118, prepare 1,014**, idle 434,
  predraw 405, models 242, units 196. The polls / prepare top stage of the drawn frames: median 11.0, p90 34.7, max 112.9 ms.
- The forest's Tree_Shadow merges are small in that game (605 merges, median 2.0 ms, p90 3.3, max 5.5; the set hand-over
  median 1.3 ms; the tap set 314 -> 5,594 decals): of the 668 drawn frames whose polls / prepare stage was over 15 ms,
  about 100 have a merge or a set beside them, and **502 log no other work at all**. So on 0.1b7 in the owner's game the
  polls stage holds a larger cost that 0917/0918's series (before the minimap) did not have and that fix 1 does not touch.
- Candidates `[I]`: the server minimap of 5203/5207, whose tick and mesh conversion (`MinimapPass::meshes`: the polar ice
  mesh, 611,220 triangles converted in that run; the River mesh) run inside the polls stage (`TakeInputs`); its stats line
  at the end: 9,431 pictures published, 97 full, 2,465 partial, 6,869 frame-only, 54,003 unchanged; the live terrain
  step; the taps' polls. The `polls split:` line (10.4b) names the step.

### 10.4b The polls stage split by step (2026-12-05, commit after 592b5ac7d) `[C]`

`Scene::poll` times each step (units, tap, water, overlay, decal, shadow, ice, forest, forest_decal, roads, farm, models,
residency, live_terrain, tiles; one Qpc pair a step, `Scene::pollSplit`) and `TakeInputs` times `PollScene` and the
minimap's meshes and tick; with each `pass long:` line whose polls + prepare stage is 4 ms or more the host logs
`polls split: frame= polls_ms= qpc0= | scene= fatal_steps= minimap= | <step>=<ms> ...` (steps under 0.05 ms left out).
In every build of this branch; nothing else changes.

## 11. The live 0.1b7 series (ticket 5226, 2026-12-05): result in 11.3 and 11.5

Written 2026-12-05 from 01:30 EST by impl-5226. Laptop testbed, copy `tb1-55` (VP 5.5 mods, EXE 26577625), MC-B's grant
#30724, window to about 05:30 (#30850). Tools: `perf/evidence/5226/job5226.py` (arms s stock, p 0.1b7 as released, m p
with `render_minimap=0`, c p with this branch's server.exe and x64 DLL at 35ed84e90 and `render_forest_decal_async=0`, f
the same with `=1`), `series5226.sh`, analysis `an5226.py`, `stages5226.py`, `lkparts5226.py`. Installer
`VP64-Patch-0.1b7-for-VP5.5.exe` SHA-256 132c61b1...; its installed x64 DLL b6246f42..., server.exe 65035121...; the
build (`C:/c5-64bit-work/5226/srv/bin`, build_server OK in 1,076 s, 2026-12-05 01:1x): server.exe 1149196b..., x64 DLL
778fd342... Saves: named copies `C5226-LARGE-T200` (of HI-KIT-MEDIEVAL-LARGE-55-T200, 699e9bde...) and
`C5226-REL55-TINY_0008` (of REL55-TINY_0008, 6d1f3a10...).

### 11.1 Before the series: the copy's state (2026-12-05 00:00-00:55) `[L]`

tb1-55 was left in the proxy layout with the patch's `[DisableSystems]` keys in its config.ini by earlier jobs; the stock
arm first never reached the game, then crashed at file offset 0x4cc892 (River render, the D33-without-proxy crash). Put
back on MC-B's GO (jobs 06f4, 761e, a9e2, 6bc9; runbook 3.12 "TRAP: a copy left in the proxy layout").

### 11.2 Smokes, one launch an arm (grade C) `[L]`

- **Early save, Tiny T8** (job 20261205-005353-8128): only 2 units, one auto pan a launch: no statistics. The early series
  uses `--spawn 8` (8 warriors placed by Lua, the same in every arm).
- **Mid save, Large T200** (job 20261205-010907-c5ab, s then p, 16 skips, 6 auto pans an arm): product against stock,
  auto pans: median interval **22.2 against 15.1 ms**, intervals over 25 ms **13.3 against 0.8 a pan**, over 33 ms 2.3
  against 0.3, first interval 53.8 against 44.6 ms, middle mean 23.1 against 15.2 ms, glide 920 against 683 ms. The
  product's whole glide runs at about 45 frames a second against 66: on this save "choppy" is a slower pace of every
  frame more than single spikes. The frame's parts in the glide's middle (product): previous present to publish 3.3 ms,
  publish to insertion (the EXE) 13.2 ms, lockstep wait 5.9 ms, tail 0.5 ms; the server's submit - wake 15.5 ms is
  longer than the EXE's work, so the frame is about the EXE's start + the server's pass + the tail. Over the whole arm
  (`lkparts5226.py`): server wake - publish p50 0.9 ms, submit - wake p50 11.9 / p90 14.4 ms, ready - publish p50 13.3
  / p90 17.7 ms, the EXE's insertion - publish p50 10.0 ms. The server's long passes in the glide (sampled: at most 20
  `pass long:` lines a second) are led by `units` (2.3-5.2 ms an interval), then predraw, prepare, models. Decal merges:
  1.7 a pan, 11.3 + 6.7 ms (P(slow) 0.44 with one, 0.03 without).

### 11.3 The mid-save series (6 jobs 'spcf pcfs cfsp fspc fcps sfcp'), Large T200, grade A `[L]`

Fetch root `F:/c5-64bit-work/5226/mid`, job list `F:/c5-64bit-work/5226/mid/jobs.txt`: jobs 20261205-012708-375c to
20261205-042952-ed8c, 01:28-05:03 EST, every job rc 0, quiet and alone on the laptop (foreign cores 0.22-0.29), every file
back by hash. Arms s (stock VP 5.5), p (0.1b7 as released), c (this branch's server.exe + x64 DLL at 35ed84e90, key
`render_forest_decal_async=0`), f (the same, `=1`). Per-launch means, n = 6 an arm, Welch 95 % and job-paired
(`perf/evidence/5226/an5226-mid.tsv`; read 2026-12-05 06:4x by impl-5226's account-A successor). 36 auto pans and 18
drags an arm.

**(1) The whole auto pan, 0.1b7 against stock** (p - s, Welch 95 %):

| auto pan | stock | 0.1b7 | p - s (95 %) |
|---|---|---|---|
| first interval, ms | 48.35 | 53.77 | +5.42 [+1.10, +9.73] |
| early (2-3) mean, ms | 13.84 | 20.43 | +6.59 [+4.94, +8.24] |
| middle mean, ms | 14.90 | 20.88 | **+5.97 [+4.93, +7.02]** |
| middle max, ms | 19.76 | 32.10 | +12.34 [+8.13, +16.55] |
| last 3 mean, ms | 14.45 | 19.59 | +5.14 [+3.88, +6.39] |
| median interval of the pan, ms | 14.72 | 20.16 | **+5.43 [+4.47, +6.40]** |
| p95 interval, ms | 18.26 | 28.82 | +10.56 [+7.35, +13.77] |
| intervals over 25 ms a pan | 0.81 | 6.56 | **+5.75 [+4.42, +7.08]** |
| intervals over 33.4 ms a pan | 0.25 | 1.44 | +1.19 [+0.42, +1.97] |
| glide duration, ms (intervals) | 681 (43.9) | 870 (40.2) | +189 [+156, +221] |

The same launches' drags (the control, same travel each time): median interval 14.09 / 19.30, **+5.21 [+2.83, +7.59]**;
middle mean +5.93 [+3.70, +8.17]. **So on the mid save every frame of the auto pan, first to last, is about 5.5 ms
longer than stock's (about 50 against 68 frames a second), and a manual pan pays the same +5.2-5.9 ms a frame.** The
"choppy" glide is the product's general frame cost under lockstep, not something the auto cycle adds; the auto cycle adds
only its first frame (+5.4 ms here) and the decal hitches of (3). With a 20 ms median, ordinary jitter pushes 6.6
intervals a pan over 25 ms where stock (14.7 ms median) has 0.8.

**(2) Where the frame goes** (product arms; the frame split of 10.1, middle of the glide, ms):
pre 3.0 + exe 11.7 + wait 5.6 + tail 0.5 = 20.8; the server's pass from the publish (srv) 14.9. The EXE's own part (pre +
exe = 14.7 ms) equals stock's whole interval (14.7); the excess is the lockstep wait for the server's pass, which starts at
the publish and is longer than the EXE's work after it. `perf/evidence/5226/movestages5226.py` (tests
`test_movestages5226.py`) over every product arm's lockstep CSV and render.log, moving (a camera row within 60 ms before)
against rest; the six 0.1b7 arms, ranges over the jobs:

| server, ms | moving | rest |
|---|---|---|
| submit - wake (the drawing pass) p50 | 13.5-15.7 | 11.9-12.0 (all arms 11.9-12.2) |
| ready - publish p50 | 14.9-17.8 | 12.6-13.0 |
| the EXE's insertion - publish p50 | 10.6-12.9 | 9.6-10.1 |
| present interval p50 | 17.7-21.8 | 15.6-16.2 |
| drawn long passes: busy p50 | 14.0-16.8 | 12.2-12.9 |
| **units stage** (mean per drawn long pass) | **6.2-7.2** | 5.0-5.4 |
| models | 1.7-2.4 | 2.0-2.2 |
| predraw | 1.8-2.3 | 0.8-0.9 |
| draw / terrain / water | 1.0-1.3 / 0.8-1.0 / 0.6-0.9 | 1.1-1.3 / 0.8-0.9 / 0.8-0.9 |
| polls | 0.6-0.9 | under 0.1 |

(The host logs at most about 20 `pass long:` lines a second, so the stage means are a sample of the long passes.) **The
units stage is the largest part of the server's pass, at rest too** (`units 1s` on this save: table 980, about 15 animated
figures drawn, `begin_ms` mean 3.0 ms, `job_ms` 8.0, `join_wait_ms` mean 4.1-4.3, max 6.3-8.7). That is ticket 0909's
finding (`units-stage-cost.md` section 1: the stage is the camera-movement frame gap on a server-bound machine; its cuts 1-6
and 8 were proposed, cut 7 landed); moving adds about 1.3 ms of units and 1.1 ms of predraw. The models poll of job 1's
reading (below) is in the polls / prepare passes WITHOUT a frame (publish-to-ready class) and is small in the frame passes.

**(3) The slow intervals by class** (over 25 ms and 1.5x the pan's median; per launch, 36 auto pans an arm):
0.1b7: EXE-before-insertion 32 (25 of them the first frame: the unit panel's Lua at the selection, sections 4-9),
server 21 (15 middle), publish-to-ready 9 (middle), unmatched 6. Decal work: 1.56 Tree_Shadow merges a pan (11.7 ms) +
the set hand-over (5.6 ms); P(slow | decal work) 0.27 against 0.03 without.

**(4) Fix 1 alone (f - c, the same build, key on against off; Welch, job-paired)**: the server-class slow intervals
**-0.44 a pan [-0.83, -0.06]** (0.64 -> 0.19) and their excess **-9.1 ms a pan [-17.0, -1.3]**; merges on the render
thread 1.58 -> 0 a pan (1.64 a pan on the worker, 14.6 ms each). Not moved: the median interval +0.50 [-0.77, +1.78],
over 25 ms +0.69 [-2.29, +3.68], max +3.3 [-7.7, +14.3], glide +2.4 ms [-30.7, +35.6]; the set hand-over stays on the
thread (8.4 ms a pan with the key on, 5.9 off: in one pass now, where it was spread). **Why the numbers moved, or did
not**: on this save the merges are 1.6 a pan and 11.7 ms each, so they make one or two of the 6.6 slow intervals a pan;
the rest is the general frame cost of (1)-(2), which the fix does not touch. On 0917/0918's huge save (2.45 merges a pan,
38.5 ms of hitch excess a pan, section 10.3) the gain should be larger `[I: not measured on that save]`.

**(5) The first frame** (p - s +5.4 ms; first `exe` 48.4 ms in p): the selection's Lua (sections 4-9's remainder) on a
save with 21 majors; unchanged by c and f.

**Job 1 alone** (20261205-012708-375c, 01:28-02:01, order s p c f, rc 0, every file back by hash; one launch an arm,
grade C, an indication only) `[L]`: auto pans' median interval stock 14.2, 0.1b7 20.5, build key off 22.7, key on 22.0 ms;
intervals over 25 ms a pan 1.0 / 5.3 / 12.0 / 9.5. With the key on the merges ran on the worker (1.67 `on a worker` lines a
pan, 0 on the render thread) and the set hand-over stayed (9.1 ms a pan). **The `polls split:` lines name the polls stage
of 0.1b7 on this save: the models poll (`Scene::poll`'s `m_models->poll`, the city and landmark model tap of 4875,
`render_cities` / `render_landmarks`) is 88-91 % of it: per logged long pass (polls >= 4 ms, under 200 ms) polls p50 8.8 ms,
models p50 8.5 ms, p90 10.3 ms; the minimap 0.00 ms on average** (300 lines in arm c, 227 in arm f). The forest merge,
decal, live terrain and farm steps are each under 0.5 ms on average there. ~~So the next suspect for the mid game is the
models poll's cost on the render thread in front of the camera's frame.~~ (Corrected 2026-12-05 06:5x by the whole
series, item (2) above: the polls stage is a small part of the pan's frames (0.6-0.9 ms an interval while moving); the
pace gap is the drawing pass, led by the units stage. The models poll stays a cause of some publish-to-ready hitches.)

**The models poll, read further** (2026-12-05 02:15-02:30, impl-5226's successor; job 375c arm f's render.log; code at
35ed84e90) `[L]` unless marked:
- The long models polls sit almost all in passes WITHOUT a frame: 198 of 220 `polls split:` lines with a models step in
  arm f (269 of 293 in arm c) carry `frame=0`, i.e. the polls / prepare passes that run before the camera's frame (the
  publish-to-ready class of 10.3). In the frame passes the `models` stage (the model draw and `ModelsScene::beginFrame`) is
  1.9-2.4 ms on average per logged long pass, and their `polls` stage about 0.
- They come in bursts while the camera moves: the gap between two such lines p10 25 ms, **p50 71 ms**, p90 2.1 s; models
  step min 0.09, p50 8.49, max 18.08 ms (n = 220). Only 9 identity sets were published in the launch, so the 500-ms
  `publishIfChanged` rebuild is not the burst `[C: its 500-ms bound and the 9 'identity set:' lines]`.
- What the poll does each time the compositor published a new tap `[C: srv_models_scene.cpp, srv_model_tap.cpp]`:
  `ModelTapReader::poll` copies the slot, checks it, and runs the validator, which is the layer's whole
  `ModelLayerC5r::accept` (`readTap`, `resolve` against the library index, `resolveCpu`, the keep and R5 sets, the tap's
  camera rows); then the image compare, the geometry section's poll (`ModelGeomReader::poll`) and `freshness`. The models
  1s line's `copy_ms` (copy + checks + validator of the LAST frame, sampled once a second) reads **2.5-9.4 ms** in the pans
  (01:56-01:58) and 1.3-1.7 ms later in the launch, so the accept is the bulk of the step `[I]`.
- `ModelsScene::beginFrame` calls the same accept when the tap paired with the frame's Present is not the one the layer
  holds; with `pair older=19074 exact=0` and `max_lag=1` it pairs the tap of Present P - 1. Whether that second accept runs
  in every frame is not logged; the frame passes' `models` stage of about 2 ms says it is at most a small part `[I]`.
- Not the palette work of ticket 5234 (fork #52): that stays in the compositor (`shell/composite/unit_filter.cpp`), and
  touches neither `accept`, `readTap` nor `ModelTapReader::poll` (impl-5234 via dispatcher-B, 2026-12-05 02:2x).
- PLAN sent to MC-B (0136 #30932, 02:2x; no code until its GO): step 1, log only, time the accepts in the poll and in
  `beginFrame` and split `accept` into readTap / resolve / resolveCpu / sets (models 1s line, `polls split:` line); step 2
  by the numbers: one accept a frame (the poll checks structure only), or the parse and resolve on a worker with the
  pairing unchanged (P13: the layer takes a finished scene only). **Not built** (2026-12-05 06:5x): the whole series put
  the models poll among the minor classes (11.3 (2)), so the step-1 commit 18036e2c2 was reverted on the branch by a new commit
  (it stays in the history for a later ticket) and step 2 was not proposed.

### 11.4 The early-save series measured nothing (Tiny T8 with `--spawn 8`, 2026-12-05 05:03-07:1x) `[L]`

Jobs 20261205-050347-0113, -053017-8e5f, -055703-a002 (rc 0, all four arms) and -062434-2ead; the series was stopped at
the job boundary after job 4 (MC #31096, the STOP file; nothing killed). In every arm of every job the 16 skips leave the
SAME unit selected: `A` = `B` = unit 131081 (a warrior at (50, 11), 3 plots from the capital at (47, 11)), `plot_distance`
0, the selection's counts `ready 10 -> 9, waiting 0 -> 1`. So there is no auto pan, and since the job drags only the
vector of a pan, no drag either; `an5226` finds no pans. The 8 warriors made by Lua `InitUnit` in the middle of the turn
(`job5226.py spawn_lua`, `made=8` in every arm) are counted ready but the EXE's auto cycle does not move to them `[I: the
unit cycle order is built at the turn's start; not read in the DLL]`. **For a re-run**: a save whose units are the
game's own (a Small or Standard game played by autoplay to turn 20-30 on a VP 5.5 copy), or spawn and then end the turn
once (quick modes on) so the next turn starts with them; check one launch's `B` against `A` before the series (a smoke
that only checks rc 0 does not see it: smoke 3 had one pan, with the save's own second unit). The early-game claim
therefore rests on (1) of 11.3 and on the owner's own session (10.5a), not on a series of its own.

### 11.5 Causes and fixes, for the MC (2026-12-05) `[I from 11.3 unless marked]`

**The cause of the owner's "choppy" auto pan on 0.1b7**: not the auto cycle. Every frame of every camera move (auto or
manual) costs about 5.5 ms more than stock on the mid save (11.3 (1)): under lockstep (D242) the EXE waits for the
server's drawing pass, which starts at the publish and runs 14-16 ms while the camera moves (12 at rest), against 10.6-12.9
ms of the EXE's own work beside it. The auto cycle adds only (a) its first frame (+5.4 ms, the selection's Lua) and (b) the
Tree_Shadow merge hitches (1.6 a pan here, 2.45 on the huge save). At a 20 ms median every jitter of a few ms crosses 25 ms
(6.6 a pan against 0.8), which is what reads as choppy.

**The units job on the critical path** `[L: unitsline5226.py over the 12 product and fix arms of the mid series]`: per
second, median (p90) across the launch: the job (`job_ms`) 7.5-8.5 (10.3-11.5) ms = build + fog 0.8-1.0, the controller
3.0-3.4 (3.9-4.3), prepare 3.6-4.1 (5.7-6.3); the render thread's wait at the join (`join_wait_ms` mean) 3.9-4.3 (6.8-7.4)
ms; 980 units held, 15 (40 while panning over armies) animated figures drawn. The job is forked right after `decide`
(`srv_render_host.cpp`, ticket 0711) and joined in `unitShadowStep` before the shadow cast; beside it run the predraw,
the fog and 0753's record-ahead (about 3.5-4 ms), so about 4 ms of the job is the frame's critical path. **Taking the job
off the critical path is worth up to that wait: about 4 ms a frame on this save, two thirds of the +5.5 ms gap.**

Ranked levers (sizes are agent hours with tests; gains on the laptop's Large T200, per drawn frame, while moving):

| # | lever | gain | size | owner / needs |
|---|---|---|---|---|
| U1 | **0909's cut 3: Controller::apply skips the quiet units** (an index of units with a settle pending or a program that may fail, kept by the events), instead of walking all 980 held units twice | most of the controller's fixed part: about 1.5-2 of its 3.2 ms (15 of 980 units animated) | 4-6 h | epic 0042's folders (`render/src/unitanim/controller.cpp`); picture identical when the index is exact |
| U2 | **0909's cut 1: prepare split over the idle second frame-jobs worker** | about half of prepare: 1.8-2.0 ms (p90 about 3) | 8-12 h | the Architect first (frame-jobs R5: the pool never splits a job), then lead-0042 |
| U3 | **0909's cut 8, extended: record more of the pass beside the job** (the models' set-up and draw, the forest pass and the draw stage's middle, which do not read the units' output), so the wait is filled with work that must be done anyway | up to the wait left after U1-U2 (models about 2 + forest 0.5 + draw 1.1 ms of render-thread work today after the join) | 8-12 h | the Architect (0753's record-ahead design), then the frame-pacing epic 0686 |
| U4 | 0909's cuts 2, 4, 5, 6 (fillFigures once a frame, pose calls without repeated work, prepare's containers, one palette upload) | 0.5-1 ms together at 15-40 drawn | 6-8 h | epic 0042's folders; picture identical by construction |
| D1 | fix 1 of this ticket (`render_forest_decal_async`, built and measured: 11.3 (4)) | -0.44 server-class hitches a pan [-0.83, -0.06] on the mid save; more on forest-heavy maps (2.45 merges a pan on the huge save) | done | the MC: key and default (D255); product only, one set copy in flight, a new tree shadow one worker merge (10-15 ms) later |
| D2 | 10.4 fix 2: the decal set hand-over cheaper (cache `setDecals`' name checks, no second whole-set copy) | the 5.6-8.4 ms a pan of hand-over, about half `[I]` | 4-6 h | server residency; product only |

U1 + U2 together take the job from about 8 to about 4-4.5 ms, about the work already beside it, so the wait (and with it
most of the gap) goes `[I: the parts add only while the job is longer than the work beside it]`; U3 is the route when the
units grow (40 drawn while panning over armies: the job's p90 is 10.3-11.5 ms). Expected after U1-U2: the moving frame from
about 20 to about 16-17 ms against stock's 14.7; the rest is the predraw's move cost (+1.1 ms while moving) and the
serial pass. None changes stock behaviour or the picture; none costs memory beyond U2's second pose memo (small). Each
needs its own ticket and an oldpc or laptop A/B (PERFORMANCE.md) with the per-part `units 1s` numbers as the explanation.

**Follow-ups proposed**: (F1) the early-game re-run of 11.4 with a natural save (n = 6, arms s and p, about 3 h of laptop
jobs, plus a save made by autoplay, about 1 h); (F2) tickets for U1-U4 under 0686 / 0042 (U2 and U3 after the Architect);
(F3) D2.

### 11.5a Fix 1 and D242: can the later tree shadow show a picture the interface does not match? (2026-12-05) 

Asked by the MC (#31109) before the key keeps default 1. **Answer: no** `[C, L]`; it lengthens a delay that exists with the
key off as well, and that delay is inside the world picture. It is not a mismatch between the interface and the world.
- **What D242 binds** (the owner, 2026-11-22): the composite's lockstep shows every EXE frame over the server's picture of
  the SAME camera, never an older world, however slow. Fix 1 changes neither the camera, nor the pairing, nor the
  lockstep's wait: `decide()` and the frame hold wait only for the fog and the height field (`Scene::holdReasons`:
  `VPHOLD_FOG_*`, `VPHOLD_NO_FIELD`, `srv_render_scene.h` and `vp_frame.h`), never for a decal set, with the key on or off
  `[C]`. So which decal generation a frame holds was never tied to the camera frame. Fix 1 changes only how soon a
  generation exists.
- **What the interface shows of trees and their shadows**: nothing. The EXE's interface (unit flags, city banners, the
  plot's tooltip and yields, the selection) depicts features (a plot has a forest) but no tree shadow. The trees
  themselves are drawn by the server's forest module from its own build at once. Only their Tree_Shadow decal on the
  ground goes through the decal set, the residency and the tiles' re-bake `[C: srv_forest_scene.cpp, 10.3]`.
- **The delay, key off and on** `[L: perf/evidence/5226/rebake5226.py over the mid series' c and f arms, 6 launches each]`:
  - From a forest decal generation's publication to its last re-baked land tile, p50 342-480 ms (p90 686-1,082) with the
    key off, and p50 326-439 ms (p90 700-842) with it on: the same within the spread.
  - Fix 1 puts one worker merge in front of the publication: p50 7.9-10.1 ms, max 13.3 ms. The render thread's merges with
    the key off were p50 4.4-6.0, max 11.0 ms, and the key on keeps only the synchronous merges of a load or a new tap
    set (4 a launch).
  - So the shadow of a newly built (or removed) tree reaches the picture about 2-3 % later than it already does: one
    frame at most, on top of a third of a second.
- **Bounded** `[C: ForestScene::asyncStart / asyncCollect / asyncAllReady / asyncReset]`: at most one merge is in flight.
  Changes that arrive meanwhile wait for the next start, taken at the next poll after it finishes. A new tap set or a
  load merges on the caller's thread with every change so far and drops what is in flight. A change therefore waits at
  most about two worker merges. The residency still gets the set before the changes that need it (P13).
- **The real deviation is the existing one** `[I]`: stock bakes the shadow with the tree, and the product shows a tree
  without its ground shadow (or the shadow of a removed tree) for about 0.3-1 s after the change. That is a D66
  pixel-faithfulness lag of the decal re-bake path, present before this ticket and not caused by fix 1. It is worth a
  ticket of its own, under the decal residency's owner.
- **NOTE for a new ticket** (MC #31124; filed by the MC as ticket 5243, `tracker/issues/5243-tree-shadow-lag.md`; *2026-12-06,
  5243: measured per cause and fixed by making every record's decal ahead, section 13; "stock bakes the shadow with the
  tree" above is `[I]`, 13.2*). Title: "Tree shadows reach the ground 0.3-1 s
  after their trees (D66)". Measured on the 0.1b7 mid save (Large T200, laptop tb1-55, VP 5.5, 2026-12-05, 12 launches)
  `[L]`:
  - A forest Tree_Shadow decal generation's last re-baked land tile lands p50 326-480 ms and p90 686-1,082 ms after its
    publication, max 1,192 ms; 10-12 forest generations a launch.
  - The tiles are raised in the publishing pass, and the re-bake runs in the tile source's idle slices (`Scene::idle`,
    none while a camera waits), so the delay grows while the camera moves `[I]`.
  - Stock draws the shadow with its tree, so in the product a newly built tree stands without its ground shadow, and a
    removed tree's shadow stays, for that time.
  - Candidate routes `[I]`: bake the raised decal tiles in the frame's pre-draw for the tiles in view, as the pre-draw
    bakes already do; or draw the forest's shadow decals directly over the baked ground until their tiles are re-baked.
  - Reader: `perf/evidence/5226/rebake5226.py <arm folders>`.

### 11.6 Not verified

- The early game (11.4): no series; the claim that early-game pans pay the same per-frame cost is inferred from the mid
  save, the drags and the owner's own session (10.5a), not measured.
- The "same-length manual pan" control: the job's drag travels 124.8 world units against the auto pan's 470 (both arms
  the same); the per-frame cost is compared, not the whole pan's.
- The vsync-on pair (allowed last in MC-B's window) was not run: the window was used by the series.
- Fix 1's gain on the huge, forest-heavy save of 10.3 (the mid save has 1.6 merges a pan). (The rebuild on the merged head
  was done 2026-12-05 06:58-07:09: the forest scene tests 31/31 plain and 31/31 ASan, server.exe at the lock OK; the
  measured binaries are the 01:1x build at 35ed84e90 before `main` was merged; rule A passed 2026-12-05 11:58 at
  4acbe3d69: render-host 321, scenebundle-programs 5, scenebundle-py 42, offline-equals-live 17 passed, none failed or
  skipped.)
- U1-U4's gains are read from 0909's per-part data and this series' `units 1s` parts, not measured as cuts.

### 10.6 Commands

```
python -X utf8 -m unittest discover -s perf/evidence/5226 -p test_an5226.py
python -X utf8 perf/evidence/5226/an5226.py F:/c5-64bit-work/0917/series/2026* --tsv perf/evidence/5226/an5226-0917.tsv --json <f>
python -X utf8 perf/evidence/5226/an5226.py F:/c5-64bit-work/0918/series3/20261129-1[89]* F:/c5-64bit-work/0918/series3/20261129-20* \
  --base product --tsv perf/evidence/5226/an5226-0918.tsv --json <f>      # about 1 min each (plain python: OpenCV import)
# section 11 (2026-12-05): every helper's tests, then the mid series
python -X utf8 -m unittest discover -s perf/evidence/5226 -p "test_*5226.py"           # 10 tests
python -X utf8 perf/evidence/5226/an5226.py F:/c5-64bit-work/5226/mid/2026* --base stock --tsv perf/evidence/5226/an5226-mid.tsv --json <f>
python -X utf8 perf/evidence/5226/an5226.py F:/c5-64bit-work/5226/mid/2026* --base control --arms control,fix --json <f2>   # f - c
python -I -X utf8 perf/evidence/5226/stages5226.py <f>
python -I -X utf8 perf/evidence/5226/movestages5226.py F:/c5-64bit-work/5226/mid/2026*/out/product      # moving vs rest
python -I -X utf8 perf/evidence/5226/unitsline5226.py F:/c5-64bit-work/5226/mid/2026*/out/product/render.log   # units job parts
python -I -X utf8 perf/evidence/5226/rebake5226.py F:/c5-64bit-work/5226/mid/2026*/out/control F:/c5-64bit-work/5226/mid/2026*/out/fix   # 11.5a
# fix 1's suites and server.exe on the merged head (forest tests plain + ASan, server at the lock with the 01:0x deps):
bash C:/c5-64bit-work/5226/rebuild2.sh      # outside git; its steps: test_forest_build.py --out <B>/forest [--asan], the exe, build_server.py --deps
# the series themselves (laptop, under a TB_GRANT; the job runs the submitting HEAD: commit first)
N0=0 ORDERS="spcf pcfs cfsp fspc fcps sfcp" bash perf/evidence/5226/midseries.sh      # OUT F:/c5-64bit-work/5226/mid, about 33 min a job
# stop at a job boundary: touch <OUT>/STOP
```

## 12. U2 step 1: the units' prepare in three phases on one thread (ticket 5240, impl-5240, 2026-12-05/06)

The Architect's design: [architect-2026-12-05-units-prepare-split.md](../07-architecture-decisions/architect-2026-12-05-units-prepare-split.md)
(sections 4 and 9, step 1). Branch `task-5240-units-prepare-3phase`. Step 2 (the pure range and the helpers in the frame
jobs) is ticket 5250. Marks: `[C]` read in the branch's code, `[L]` run here (workstation, offline, no game), `[I]` inferred.

### 12.1 The change `[C]`

`UnitRenderer::prepare` (`render/src/units/draw.cpp`) now runs three phases; the one-pass prepare before 5240 is kept
unchanged as `prepareOnePass`, the **reference path**, behind `UnitRenderer::setPrepareReference(true)` (default off: the
new path). No server key (MC #31957); no installer option (D255: none needed).

- **Resolve** (calling thread, scene order): the one-pass loop with the arithmetic taken out. Players, colour, art cache
  (`rowOf`, `loadRow`), the figure map, placement, the draws list built straight into the plan, and per placed figure and
  mesh that needs a pose the pose source's new `PoseSource::resolve` (units.h). A unit that fails keeps nothing and takes
  no block (its draws and pose items are rolled back). Each unit that passes gets `first_block`, its block numbers in
  `MeshDraw::blocks` and its static cb0 slots as if every unit succeeds; `out.palette` is sized once.
- **Evaluate** (`evaluateUnit`, a free function in draw.cpp over a const `UnitWork`, the claimer's `PoseScratch`, the
  unit's own `UnitSlot`): `evaluatePose` (pose.h) per pose item, the identity rows and the bone rows written straight into
  the unit's palette region, the two header rows, `staticCb0` / `yawRows` into the draw's cb0 slot. How it runs is
  `UnitRenderer::setEvaluateRunner(runner)`: `runner(n, fn)` calls `fn(i, slot)` once per unit, slot < 4
  (`kEvaluateSlots`); null = a loop in order on the calling thread, slot 0. This is the seam ticket 5250's range uses:
  since 5250 (2026-12-06) the server's units host sets it to `FrameJob::runRange` (the frame job's pure range, helped by the
  render thread at the join and, with `render_frame_jobs_help=all`, an idle worker; [units-stage-cost.md](units-stage-cost.md) 11).
- **Emit** (calling thread): a unit that failed in the evaluation keeps nothing; every later unit's palette region is moved
  down (`memmove`) and its `first_block` and block numbers lowered (the compaction); draws without instances are dropped;
  `out.blocks` and `out.palette`'s size set.
- **The pose split** (pose.h, pose.cpp): `ModulePose::resolve` / `resolveProgram` do what `rows` / `rowsProgram` /
  `memoRows` do up to the arithmetic, with their statuses and messages, cache calls (`model`, `usableClip`, so the
  ClipCache fills and 5215's dropped-clip swap happen here) and counters (`samples`, `worldHits`, `worldSamples`), and
  append a `PoseWork` item (Identity, Sample, Program, Reuse, or Rows for a source that does not split) to a
  `PoseResolve`. `evaluatePose(ctx, i, scratch, out, fail)` computes the rows. `sampleWorld`, `programWorld` and
  `paletteOf` became thin wrappers of `sampleWorldWith`, `programWorldWith`, `paletteOfWith`, which take the containers
  from the caller: the reference path and the evaluation run the same arithmetic functions (risk 5).
- **The memo per figure** (design 4.3): decided in the resolve: an item whose figure already has a Sample or Program item
  with the same PoseModel, skeleton and pose (clip binding, t bits and loop rule; or the same program object) becomes a
  Reuse of that item's world slot (slots numbered per figure, kept in the scratch). The old ring of 8 stays for `rows()`.
- **The controller's source** (`controller_pose.h/.cpp`): `ControllerPose::resolve` does `rows()`'s look-up and mask
  resolve, then `ModulePose::resolveProgram`. A program whose masks are resolved by binding (4410) is kept per (model
  file, skeleton) for the frame in `Entry::split` (objects that never move; storage reused; `setProgram` resets the count):
  `rows()` keeps one resolved copy and overwrites it when the pair changes, which an evaluation after the resolve would
  read wrongly for a figure whose meshes use two skeletons.
- Sources that do not split (tests' fixed sources, the oracle) are asked `rows()` in the resolve; their 96 rows are kept in
  `PoseResolve::rows` and copied in the evaluation.

**Two deviations from the design, both for exactness** `[C]`:
1. programWorld's two basis checks ("blend of clips in different file bases", "a rest bone and a clip in different file
   bases") are made in the **resolve**, not the evaluation. They read only the bindings (each Sample's clip basis, and
   which bones a node leaves at rest: a Sample when its clip has no track for the bone, a Blend when both inputs do), so
   they can be made there in node order (`restMixAt` in pose.cpp computes the rest flags only in the rare case of a node
   whose basis differs from the model's). With them in the resolve the first failure of a unit in figure-mesh order is
   the one the one-pass rule reports, and the resolve stops where it stopped. The evaluation's only remaining failure is
   `world_from_local`'s, which cannot happen on a PoseModel `buildPoseModel` accepted (it refuses a parent at or after its
   child, the only other refusal). So the compaction has no natural trigger: `setEvaluateFailureForTests(pred)` makes a
   unit fail in the evaluation after writing its rows, for the compaction's tests.
2. The memo is decided in the resolve, not in the evaluation: the counters are exact per frame without summing slots,
   and the evaluation is order-free (a Reuse needs only an earlier item of the same unit, which the same call evaluates).

Counters that differ from the reference path by design: `worldHits` / `worldSamples` (per figure, not the ring's
cross-figure hits), `droppedRequests` on the program path (a Sample node's swap counts once per figure sample, where the
ring skipped it on a cross-figure hit), `sampleMs` (not counted on the new path). None is in a plan, a picture or
`units 1s` (`grep` of server/: no caller reads them; bench_frame prints the hits).

What 0909's cuts 4 and 5 this contains `[C]`: no per-call vectors in the evaluation (`local`, `world`, the program's
poses, `skin`, `rows` in the scratch), one identity fill per pose (the rows are written once into the palette, not into
an array and copied), checkProgram still once per mesh (it stays in the resolve, as in `memoRows`), the palette written
once into the plan (no per-unit vector copied into `out.palette`). Not in it: `figIn` / `drawOf` maps per unit (`drawOf`
became a per-member offset vector; `figIn` stays), cuts 2 and 6 (U4).

### 12.2 Tests `[L, 2026-12-06, workstation, F:/c5-64bit-work/5240/rb, Release]`

- `render/tests/units/test_pose.cpp` (ctest `c5r_units_test_pose`, synthetic, no game file), new cases:
  **split_rows_byte_equal**: two ModulePoses, `rows()`/`rowsProgram()` against `resolve()`/`resolveProgram()` then
  `evaluatePose()` (the frame resolved first, evaluated after, one scratch), 4 frames x 23 figures x 4 meshes (Body and
  Legs on skeleton 0, Cart on skeleton 1, Prop without bindings), stock and y-up models: 263 requests evaluated byte-equal,
  105 failures with the same code and message (7 distinct: a clip in no source, not named, not earlier nodes, a mask out
  of range, a weight not finite, a blend of clips in different file bases, a rest bone against a clip in another basis),
  61 memo reuses, 122 samples, 80 identity; the same clip files read. **split_memo_per_figure**: Sample, Reuse, Sample
  (Cart: another skeleton), Identity per figure; counters 2 hits, 4 samples. 15 of 15 cases pass.
- `render/tests/units/test_prepare_phases.cpp` (ctest `c5r_units_test_prepare_phases`, new; real art: the install, the
  0327 database copy, 4354's catalogue of 229 art rows plus one that does not load), two renderers, reference and new,
  each with its own pose source and caches, plans compared field by field and the palette byte for byte:
  - **phases_equal_reference_module** (ModulePose): 3 seeds x 60 frames x 1-3 wrap copies: 367 prepare calls equal,
    8,494 units drawn, 3,984 unit failures (BadInput 236, ClipNotFound 3,112, NoArtRow 215, PlacementFailed 421), 148
    dropped-clip requests (the loader refuses `archer_shuffle.gr2` as undecodable); evaluation in order, in reverse and
    shuffled over the 4 slots.
  - **phases_equal_reference_controller** (ControllerPose, 51,088 programs: Sample, blends, masks with bones, masks named
    by binding, five-node chains, dropped-clip Samples, figures without a program, programs failing their checks): 357
    calls equal, 8,137 drawn, 4,001 failures.
  - **phases_equal_reference_rows_only** (a source that does not split): 367 calls equal.
  - **evaluate_failure_compaction**: 24 frames x 5 sets (the first, a middle, the last unit, two, all): 120 cases, 571
    units failed in the evaluation, every plan equal to an oracle written in the test from the reference plan.
  - **evaluate_allocates_nothing** (the failing-first property): heap allocations in the evaluation per frame (a counting
    `operator new` in the test): controller `0:30 1:0 ... 11:0`, module `0:18 1:0 ... 11:0`; the ModulePose's and the
    ClipCache's counters unchanged across every evaluation (no cache asked).
  5 of 5 pass (`perf/evidence/5240/tests-plain.txt`).
- **Failing-first** (`perf/evidence/5240/ff5240.sh`, `failing-first.txt`, 2026-12-06 01:4x): both test files built on a
  copy of main 9711c2baa: neither builds (no `setPrepareReference`, `setEvaluateRunner`, `EvaluateFn`,
  `kEvaluateSlots`; no `PoseResolve`, `PoseScratch`, `PoseWork`, `resolve`, `resolveProgram`).
- **Mutations** (`mut5240.sh`, `mutations.txt`, 01:2x-01:4x; each mutant built, its test run): M1 the compaction left out
  (no `memmove`): 73 FAIL lines in test_prepare_phases (palette rows); M2 the block numbers not lowered: 73 (block
  numbers); M3 the figure memo keyed without the skeleton: 22 in test_pose (the Cart mesh, program path). 3 of 3 caught.
  (Whether M3 also fails test_prepare_phases on the real catalogue was not run.)
- Trap met: copies of the whole tree (`git archive | tar`) for these runs crawled on F: while F: was saturated (about
  8 KB/s; Git Bash's tar stalled twice); the scripts now archive to a file only what `render/build.py` reads (render,
  models, exebuild, deps, server/src, shell/common, shell/tools, tools/release, tools/exebuild, tools/testrun,
  perf/quietlock: about 50 MB) and extract with Windows' `tar.exe` on C:, a few seconds.
- Offline cost, an INDICATION (COMMON 23; the loaded workstation, the first frames' loads included, the two sides in
  turns): prepare total, reference against three phases: module 9,888 / 9,479 ms (-4 %), controller 11,926 / 11,229 ms
  (-6 %), rows-only 10,206 / 10,210 ms (no split, as expected). Not a result: the live series decides (12.5).

### 12.3 Suites and builders `[L, 2026-12-06, C:/c5-64bit-work/5240, head 165cdbb52 (main merged)]`

`perf/evidence/5240/allb5240.sh` (5239's form; `acceptance.txt`, `allb-chain.txt`): the whole render tree builds (473
targets, clang-cl); render ctest `c5r_unitanim|c5r_units_` plain 46/46; test_scene_units 175/175; test_units_extras 14/14;
unitfeed pytest 25 passed; trigger scene and unit shadow built; effect routes and the units fights, queue, records, seed
runners 0 failing; ASan (MSVC): build_units_tests `--asan` and test_scene_units 175/175 (peak 1,582 MB); the render ctest
`c5r_unitanim|c5r_units_` under `--asan` 46/46, 0 ASan reports (test_prepare_phases takes 2,539 s under ASan, about
3 min plain). The ASan render build first failed on the new
test (MSVC /W4 /WX C4457: a constructor parameter hidden by a loop variable; clang-cl does not warn): fixed. The whole
render ctest (116 tests) was not run to the end (stopped at 17/116 when F: saturated and the bake/decal tests crawled);
only the units' 46 ran. Rule A: run 2026-12-06, PASS (12.5; was "not run (12.4)").

### 12.5 Rule A `[L, 2026-12-06 08:39-09:30 EST, workstation, impl-5240ra, head e7210dae3 = d279e9ef2 + main 1a8ab2457]`

`run_all.py --only render-host --only scenebundle-programs --only scenebundle-py --only offline-equals-live
--sb-timeout-scale 2` through `quietlock.py run`, alone on 0136 (RULE A START #32762, END #32870), EXE copy build 4390913,
`C5_SCENE_LIBRARY` on the C: copy (run_all's scenelib check OK: 17 bundles, synced 2026-12-05 17:38), asset root
mods548-vt, out `C:/c5-64bit-work/5240/rulea` (867 MB): exit 0, `run_all: OK: 4 suite(s) passed (plain)`. render-host
326 passed (1,210 s); scenebundle-programs 5 passed (512 s, no timeout); scenebundle-py 42 passed (184 s);
offline-equals-live 17 passed, 1 xfailed (693 s): the xfailed case is `C5H-0742-OVERTAKE_0009_20261204-055050`, the
eighth in sorted order, held by 5262's dated `KNOWN_GAPS` entry (5237's walk stop, not 5240). So every live-recorded
bundle replays byte-equal through the three-phase prepare. Trap met: the first attempt stopped in 1 s at the c5render
build because main's catalogue (hash 99b0affcd0351a3d, `exebuild/symbols/shell.tsv` grew) had no EXE tables yet; runbook
1.14's two `gen_table.py` commands made them (498 of 498 each), then the run went through.

### 12.4 Not verified

- (Done 2026-12-06, 12.5: rule A passed. Replaced: "Rule A ... requested on 0136 ... no live-recorded bundle was
  replayed through the new path in this session.")
- The live series of the design (laptop, n = 6 an arm, base / step 1 / step 1 with `render_frame_jobs=0`): not run in
  this session; the workstation has no game runs until 5229 lifts its stop (MC 2026-12-05 23:2x), and the laptop needs
  MC-B's window. So section 7's two questions (was U1's +0.95 ms while moving the heap; why the job is slower on a worker
  than inline) are still open, and the bar "prepare not slower in any window" is not measured.
- That no multi-skeleton figure of the real catalogue met the memo: the synthetic Cart covers it (and catches mutation M3).
- (2026-12-06, ticket 5250, step 2: answered in part.) The evaluation's thread-independence, which step 1 only exercised
  on one thread in any order and slot: now run on 1, 2 and 3 real claimers of the frame-jobs pool, under the jitter,
  plans byte-equal to the reference path on the real catalogue, and the frozen check saw no resolve cache written while
  a range was open ([units-stage-cost.md](units-stage-cost.md) 11.3). Still open: the live series of step 1 and of step 2
  (step 2's `perf/evidence/5250/job5250.py`, arms help 0 / join / all); section 7's two questions of the design stay
  unanswered until one of them runs.

## 13. Tree shadows with their trees (ticket 5243, impl-5243, 2026-12-06)

Written 2026-12-06 from 10:48 EST by impl-5243 (account B, branch `task-5243-tree-shadow-lag`, from main 75b3a26ed). The
question (11.5a's note): after a forest change the server's Tree_Shadow decals reach the ground 0.3-1 s after their trees.
Offline only (MC-B #33002): the code, 5226's logs read-only, the forest scene's cases. **Answer: 89 % of the lagging
changes are a plot's FIRST build in a view, and the time is the idle re-bake of the raised tiles (p50 373 ms), not the
merge (7-9 ms) or the set (4 ms). Fix: every forest / jungle record's decal is made ahead, at the table's apply and at a
record's change, so a plot's first build in a view changes no decal: nothing to merge, raise or re-bake, and the tiles
the bake-ahead made already hold the shadow when the trees are first drawn.**

### 13.1 Where the time goes, per cause `[C, L]`

The path `[C: srv_forest_scene.cpp, srv_render_scene.cpp forestDecalPoll, srv_residency_source.cpp decalChanges,
residency.cpp idle]`: (a) `drawStage` builds a plot the first frame its centre is inside a view (frustum + 64 units, as
stock's 0x654420), and `hook` -> `addShadow` pends its decal; (b) the next poll merges every decal into a new whole set
(`composeDecals`; with `render_forest_decal_async=1` on a worker, taken at a later poll); (c) the residency takes the set on
the render thread (`setDecals`); (d) the change raises the decal's tiles; (e) the idle slices re-bake them
(`render_bake_stale_before_draw=0`: a stale visible tile is drawn with its old bake until then, issue 0140), one bake a
slice when a camera waits (`render_bake_yield=1`). (a) is not logged; it lasts at most one pass.

`server/evidence/5243/lag5243.py` (tests `test_lag5243.py`, 4/4) over 5226's mid series (Large T200, laptop tb1-55, 0.1b7
build of 35ed84e90, 6 launches an arm, `F:/c5-64bit-work/5226/mid`, read 2026-12-06 11:1x) `[L]`:

| arm | forest generations with land tiles (first sight / cut / ?) | (b) merge, ms p50 / p90 | (c) set, ms p50 / p90 | (e) raise to the last re-bake, ms p50 / p90 / max |
|---|---|---|---|---|
| c (`render_forest_decal_async=0`) | 69 (61 / 6 / 2) | 6.8 / 9.6 (render thread) | 3.3 / 4.9 | **379.8 / 848.5 / 1,139.1** |
| f (`=1`) | 71 (64 / 6 / 1) | 8.5 / 10.8 (worker) | 4.8 / 6.4 | **361.8 / 796.1 / 1,191.6** |

- (e) is 95-98 % of the delay in both arms. First-sight generations p50 372-394 ms, cut rebuilds p50 211-328 ms.
- Per tile: generations of 1-8 land tiles (103 of 140) take p50 342 ms, **68 ms a tile**; the load's first view (55
  tiles, at rest) 8.5 ms a tile. While the camera moves the idle slice bakes about one tile a pass (`pipeline steps 1s:
  idle n=40` at 40 passes a second, 01:57:35 in job 375c's f arm), and the forest's tiles, at the view's edge, wait behind
  stale tiles nearer the view (the idle order is rings from the visible set `[C: residency.cpp idle]`). The generations
  still re-baking at the raise: 0 -> p50 213 ms, 2-6 -> p50 366-479 ms `[L, the same TSV]`.
- So no faster merge (fix 2 of 10.4) or set can close the gap; the tiles have to be baked before the trees appear.

### 13.2 What stock does `[C, L from earlier sections; I where marked]`

Stock adds a plot's Tree_Shadow decal the first frame the plot is in a view (0x439E00 -> 0x770EE0; `trees.md` 2.5) and
AddDecal invalidates its tiles (+0x1CC; `terrain-bake-residency.md` 3.2). A tile already baked for the view (state 3) is
**not** re-baked while it stays in view (`terrain-bake-residency.md` 3.3, live road, 70.8 s); a tile entering the view
from the bake-ahead (state 1 -> request 3) is baked for the view within the frame's bake budget `[C: 3.5.1 of
terrain-bake-passes.md]`, and with the decal added in the same cull it would hold the shadow `[I: the order of 0x439E00
and the terrain cull in one frame is not traced]`. So 11.5a's "stock draws the shadow with its tree" is `[I]`, likely
for plots entering the view in a pan and not for a tile already in view. The fix below does not depend on it: the server
shows every tree's shadow in the tree's first frame, which is the picture D66 asks for wherever stock gets it right.

### 13.3 The fix: shadows made ahead (`render_forest_shadow_ahead`, default 1) `[C]`

Commit 16c098b88 and after on the branch; files `server/src/forest/srv_forest_scene.{h,cpp}`, the key in
`srv_render_host.cpp` / `srv_render_scene.{h,cpp}`, the player's line in `server/tools/sceneshot/sceneshot.cpp`.
- **At the table's apply** (a load, a re-read, new ids: `applyAll` -> `loadMarks`): `loadMarks` already builds every
  record's blocks and decal to set stock's tile marks (20-26 ms for the mid save's 228 records on the laptop, 5226's logs)
  and threw the decals away; now they are kept as the plots' own (`m_shadows`, pended as one change). The load's first
  composed set holds them, so the bake-ahead bakes them in and the first view needs no re-bake (the mid save's first view
  re-baked 55 tiles 373 ms after the first frame before).
- **A plot's first build in a view** (`drawStage`) runs as before; `addShadow` finds the same decal (hash and quads) and
  changes nothing: no merge, no change, no raise. Counted `seen_kept` / `seen_changed`.
- **A record's add or change** (`onBatch` -> `applyPlot` -> `aheadPlot`): its decal is made at once (its old one was dropped
  by the change), whether or not it is in a view.
- **The cut** (`pollCut`): the plots built in a view keep 4553's rule (`rebuildBuilt`, every built plot at once); the others
  are refreshed by a pass (`aheadRestart` / `aheadStep` / `aheadApply`): `kShadowAheadPerPoll` = 8 plots a poll (about 0.8
  ms on the laptop), their changes handed on as ONE change at the pass's end; a cut change during a pass hands on what it
  built and starts again (so changes closer than a pass still move the decals on). The same pass after a live window
  (4904), the field applied again (a device rebuild) and a new cut source. A plot seen during a pass is built under the cut
  in force; if the pass has not reached it its decal changes then, as before 5243 (the only remaining lag of this kind, for
  the 1-3 s after a cut change). The load's own cut changes (gens 2-3 at 0.6-2.6 s after the table on the mid save, 5226's
  logs) are such passes, before the first drawn frame.
- **Kept as before**: the area marks (stock's tile+0x300 bits), the merge and its worker (5226), the residency, D242's holds
  (`Scene::holdReasons` never waits for a decal set). In-view changes (a forest planted or cut in view, a cut rebuild of a
  seen plot) still go through the idle re-bake (p50 211-328 ms); stock does not re-bake such a tile in view at all (13.2).
- **What a player sees besides the lag** `[I]`: nothing. A plot not yet built in a view now has its shadow in the baked
  tiles, but that shadow is visible only on screen: its quads lie within the plot's trees plus 6 units, so a quad on
  screen means a plot centre within the view's 64-unit margin, which is a plot built in a view (stock builds it then
  too). Under the fog the baked shadow is covered as the plot's trees are. A refresh pass costs the polls stage up to
  about 0.8 ms a poll for ceil(n / 8) polls after a cut change (mid about 25, huge about 65 polls); cut changes are rare in
  play (5 a launch on the mid series, 3 of them at the load) `[L: 5226's forest 1s lines]`.
- **The replay**: `spanState` lists every decal's plot when the option is on (forest.bin's `built`, no format change), the
  player restores them as built plots; the bundle records `render_forest_shadow_ahead` and the player uses it (absent = 0:
  bundles before 5243). `[I]` a refresh pass under way at the span's start restores those plots under the span's cut.
- **Logs**: `forest: shadows ahead: N Tree_Shadow decals made at the table's apply ...`, `forest: shadows ahead: refreshed
  after <why>: ... decals changed, X ms in P polls`; `forest 1s:` gains `| ahead made= seen_kept= seen_changed= passes=
  pass_changed= pending=` with the key on. `lag5243.py` reads the effect: with the key on, the first-sight generations
  should be gone.

### 13.4 Cost `[C, I; measured offline in 13.5]`

- **CPU at the load**: none new for the builds (loadMarks built them already); one copy of each decal into `m_shadows`.
- **Memory** (8-byte vertices, about 690 a decal: 5226's merge lines, 11,550 vertices for 17 decals): mid 228 decals about
  1.2 MB, huge 584 records (0917's logs) about 3.2 MB in `m_shadows`, the same again in the merged set and once more while
  a worker merge runs; against today's seen plots only (mid 29: 0.16 MB; huge 64: 0.35 MB). So +2.5 MB (mid) to +8.5 MB
  (huge) of server memory at most `[I: arithmetic]`.
- **Each merge on the render thread** (a new tap set, the roads' or farm's compose, a load: `composeDecals`) copies every
  decal: the merged set grows from the tap's plus the seen shadows to the tap's plus every record's (huge: 0.79 M tap
  vertices + 0.40 M shadow vertices instead of + 0.04 M). From 5226's and 0917's merge lines (`lag5243.py --merge-fit`): ms
  = a + b tap_kdecals + c shadow_kvertices, c = 0.029 ms a thousand vertices on 0917's huge series (429 merges, rms 2.1
  ms) and 0.22-0.25 on 5226's mid series (123 + 71 merges; there the shadow count grows with the session, so c is
  confounded) `[L fit, I as a cost]`: +10 to +35 ms a merge by the fits, an upper bound. *Replaced by the direct measure
  (2026-12-06 13:3x, `shadow_ahead_merge_cost`, workstation, plain Release, two runs, other teams' plain builds beside it:
  an indication, not a timing result)* `[L]`: mergeShadows of a synthetic tap set without a walk, the median of 7 merges:
  **mid sizes** (9,080 tap decals / 0.41 M vertices) 29 shadows 2.89-2.95 ms against every record's 228 4.16-4.48 ms,
  **+1.3 to +1.5 ms a merge**; **huge sizes** (17,700 / 0.80 M) 64 shadows 6.47-6.76 ms against 584 8.81-10.26 ms, **+2.3
  to +3.5 ms a merge**. So the fits' coefficients were confounded; a laptop is about 1.5-2x slower than the workstation
  (5226's logs: huge merges 7-17 ms there) `[I]`.
- **The pan merges go away**: 5226's 2.45 merges a pan on the huge save (11-12 a launch on the mid series), each a worker
  merge plus a 4-6 ms set hand-over on the render thread, become 0 at first sight.
- **Re-bakes**: none new in play; at the load, the forest tiles already baked when the forest's first set arrives are
  re-baked once in the bake-ahead (on the mid save few: 35 tiles had a bake when the tap's first generation was raised,
  01:55:29 in job 375c's f arm, 9 s before the first drawn frame) `[I]`.

### 13.5 Tests

Runs `[L]` (workstation, `run_all.py --only forest-scene`, out `C:/c5-64bit-work/5243/ra`, EXE copy 4390913):
- 2026-12-06 13:22-13:32 (head a765f3cb6): built (c5render 197 s, forest 260 s); 33 of 35 cases passed; `shadow_ahead`
  and `shadow_ahead_off_fails` failed on the test's camera (the main camera sees every plot of the 32-record table, so
  nothing was left to make ahead), fixed in f948fae79 (a narrow camera panned a plot east).
- 2026-12-06 15:25-15:32 (head 1b5c7f5d2, main merged): built (c5render 131 s, forest 194 s); **36 of 37 cases passed**,
  every 5243 case among them (`shadow_ahead`, `shadow_ahead_off_fails`: the option off fails at "a plot's first build in
  a view changed the decals", `shadow_ahead_cut`: 32 decals, 16 plots not built in a view, the passes 4 and 2 polls,
  `shadow_ahead_merge_cost`, `host_config`) and 5226's; `ids_wait_reads` failed on time ("counted 200 held 2362", a
  load-sensitive case of 0961: eight plain GAPs and an LTO link ran beside it, MC-B #33475; it passed in the 13:2x run).
- **ASan** 2026-12-06 17:37-17:44 (impl-5243b, head 9d62b21e7 = this branch with main 8f3aeda2d merged; out
  `F:/c5-64bit-work/5243/ra-asan`, a new tree on F: under MC-B #33666; beside two plain GAPs): built (c5render-asan
  143 s, forest `/fsanitize=address` 86 s); the 37 cases ran to the end in 212 s, **36 passed**, every 5243 case among
  them; **no memory error**: the ASan report folder `asan-logs/forest-scene` stayed empty and no log has an
  AddressSanitizer or LeakSanitizer line. The one failure is again `ids_wait_reads` on time ("counted 200 held 2382"),
  main's 0961 case, which the change does not touch: a known flake under load (the check's strict `counted > 200`;
  [terrain-bake-slow-first-use.md](../05-graphics-composition/terrain-bake-slow-first-use.md) 7.7). (Replaced 2026-12-06: "ASan: NOT RUN", C: under the 46 GiB guard
  from 15:3x; the guard for this run was 43 GiB, its trees being on F:.)

Forest scene cases (`server/tests/render/forest/test_forest_scene.cpp`): `shadow_ahead` (the load's change holds every
record's decal; a narrow and then the main camera build plots for the first time with no change, no merge and the same
set; the decals equal a scene's without the option after the same frames; a record's add makes its decal at once; the
span state and a restored scene; a new load), `shadow_ahead_off_fails` (the same case with the option off must fail at
"a plot's first build in a view changed the decals": the failing-first form), `shadow_ahead_cut` (a new cut source and its
first grid, a full cut, two changes closer than a pass: the plots not built in a view refreshed in ceil(n / 8) polls,
one change at the end, the decals equal the plot built under the cut in force), `shadow_ahead_merge_cost` (an indication:
mergeShadows of synthetic mid / huge tap sets with the seen against every record's shadows), `host_config` (the key's 0 / 1
/ refusal). Also `test_render_host.py` (the key's refusals) and `test_recorder_host.py` (the bundle records "1"), run in
rule A.

### 13.6 Not verified

- Live: measured in 13.8. A first try (2026-12-06 19:00, job 20261206-185943-85cb) did not reach the game `[L]`: this
  branch's server.exe and x64 DLL swapped into the 0.1b7 installation ended the server at the save load with "save-read:
  the DLL threw a C++ exception while reading the save in ICvNetLoadGameInfo1::Read(FDataStream &) (FMemoryStream::ReadIt:
  read past the end of the stream)". Cause (ticket 5282, corrected 2026-12-06 20:4x; it replaced "the older pin's save on
  the newer pin's DLL" [I]): a MIXED set, 0.1b7's proxy from before ticket 5248 beside a server from after it (every
  Write* fails "bad arguments", then the read fails); the save and the DLL were fine
  ([cut-saves.md](../03-dll-engine-boundary/cut-saves.md) 5; runbook TRAP: never swap a server without its own proxy).
  tb1-55 was put back by `server/evidence/5243/recover5243.py` (job 20261206-191436-5fb9, every hash back).
- Stock's own timing at first sight (13.2) is `[I]`.
- (Measured 2026-12-07 in 13.9: pans from about 4 s after the load-screen dismiss on oldpc, 6 + 6 launches, frame
  intervals not worse than main. Replaced: "The load's extra re-bakes (13.8) were seen in the render log only: their effect
  on a pan made during the first 20 s after a load is not measured (the series' pans start after the settle).")
- Every job of the series was disturbed by the laptop's own background load (13.8): no frame-time speed-up is claimed.
- The merge cost of 13.4 on a real tap set with its walk (the indication uses synthetic decals without a walk).

### 13.8 Live A/B on whole product sets (ticket 5243, impl-5243b, 2026-12-06 21:47-23:36) `[L]`

Laptop tb1-55 (VP 5.5 mods, EXE 26577625), MC-B's grant #34200; save C5243-LARGE-T200 (a copy of
HI-KIT-MEDIEVAL-LARGE-55-T200, 699e9bde...); 1920x1080 windowed, gfx base, vsync off, 16 auto-cycle pans a launch after
a 90 s settle (meas0904); six headed quiet jobs `mb bm mb bm mb bm`, two launches each.
Each arm is a whole product set laid by the D33 product path (`server/evidence/5243/job5243p.py`: product_path's prep and
restore, job5226's measurement), server and proxy built together:
- **m** = main at the merge base 8f3aeda2d: server.exe e566d8a5..., proxy 6c6a8b3a...;
- **b** = this branch (`render_forest_shadow_ahead` at its default 1): server.exe 89b5539e..., proxy ea879b7a...;
- both: composite 61e56ca7..., x64 DLL 343333930c... (0960's release-pgo at the pin bc9f5dde3).
Every arm ended in game, product_path's restore ok and provision verify 0 after each; tb1-55 back to its start each job.

**Quiet:** all six jobs `undisturbed=False`, alone, foreign cores 0.23-0.28 a job against the 0.1 limit (job 1's top:
MsMpEng.exe 91 s, audiodg.exe 54 s, svchost.exe 30 s, Memory Compression 23 s). The A/B order spreads it over both arms,
but under PERFORMANCE.md no frame-time speed-up is claimed from this series.

**The lag (sum5243.py, `server/evidence/5243/sum5243-live.tsv`; the first forest generation, the load's apply, counted
apart):**

| per launch (6 + 6) | m (main) | b (branch) | b - m, Welch 95 % |
|---|---|---|---|
| forest generations with land tiles | 11.5 | 3.0 | -8.5 +- 0.6 |
| of them a plot's first build in a view | 9.5 | **0** | -9.5 +- 0.6 |
| first sight: raise to last re-bake, p50 / max | 130 ms / 382-569 ms | none | - |
| cut generations | 1.0 | 2.0 | +1.0 |
| land tiles raised by the load's generations (within 30 s of it) | 100 | 1,248 | +1,148 +- 5 |
| the load's generations: raise to their last re-bake | 2.0 s | 16.7 s | +14.7 +- 4.8 s |

So the change works as meant: in all six branch launches no plot's first sight in a view changed a decal, so a tree's
shadow is on the ground in the tree's first frame (main: 9-10 such changes a launch, each shadow 0.1-0.57 s late). The
cost moved to the load: every record's decal joins the load's first forest set (228 plots made ahead on this save) and
two cut changes right after it change 69-76 and then 84-86 of them again (1 s and 15 s later), so about 1,250 land tiles are re-baked in idle
slices for about 15-20 s after the load instead of about 100 for 2 s. Against the moment the harness hands the map over
(its load-screen dismiss in steps.jsonl, the same machine's clock; `server/evidence/5243/loadwin5243.py`) the
load's re-bakes end 12.3-27.5 s after it on the branch (six launches) and 6.4-8.2 s after it on main (five; one before
it): a player who pans in the first 10-25 s on the map does so while about 1,100 extra tiles re-bake. The pans of the
series start 110 s after the dismiss (20 s settle-load + 90 s settle), so they do not see it.

**The pans (an5226.py, auto pans, launch means, n = 6 + 6; `server/evidence/5243/an5226-5243.tsv`):** the forest's work
inside the pans is gone: set hand-overs 1.58 -> 0 a pan (5.96 ms -> 0 on the render thread), worker merges 1.58 -> 0
(10.05 ms -> 0 on the worker). The frame intervals show no difference past their noise: median interval -0.18 ms
[-1.21, 0.85], p95 +0.56 [-1.63, 2.74], max +2.73 [-1.28, 6.73], jank (> 1.5x median) +0.22 [-0.45, 0.90], frames
over 33 ms -0.08 [-0.33, 0.16]; one part moved in the Welch test only: early_exe +0.76 ms [0.06, 1.46] (job-paired
[-0.10, 1.63]), and middle_wait -0.14 ms [-0.27, -0.02]. Why the frame time did not move: the removed work was 1.6 set
hand-overs of 6 ms in 44 intervals a pan (about 0.2 ms an interval on average), below the 1.4 ms smallest detectable
difference of the median interval at this noise.

### 13.9 The early-pan case on oldpc: pans from about 4 s after the load (ticket 5243, impl-5243a, 2026-12-07 05:48-07:10) `[L]`

The MC's condition for the default (#34505, D255): `render_forest_shadow_ahead` = 1 only if a pan started within 5 s of the
load's end is not worse than main: the auto pans' frame-interval p95 and max, branch - main, Welch 95 % interval including
0 or below it. Run on the QUIET oldpc (MC grant #34762; RTSS not running, the queue empty): tb1-55 (VP 5.5 mods, EXE
26577625), the same product sets, save, graphics and measurement as 13.8 (shipA = main at 8f3aeda2d, shipB = the branch;
composite 61e56ca7..., x64 DLL 343333930c...), `job5243p.py --cycles 16 --csv --pass-long-ms 8 --settle-load 0 --settle 0`,
six headed quiet jobs `mb bm mb bm mb bm`, two launches each (jobs 20261207-054732-544b ... 20261207-065649-e8c2, fetched
to `F:/c5-64bit-work/5243/early`; about 13.5 min a job). Every arm in game, restored by hash, provision verify 0.
**Quiet:** all six jobs alone but `undisturbed=False`, foreign cores 0.19-0.22 a job (limit 0.1; job 1's top: MsMpEng.exe
54 s, one svchost.exe 53 s, Memory Compression 7 s): spread over both arms by the A/B order, as on the laptop.

**Timing of the case.** The load's end = the harness's load-screen dismiss (steps.jsonl); the server's load apply lies
-1.8 to +4.2 s around it. The first auto pan started 3.6-4.8 s after the dismiss in all twelve launches, the next two at
about 11 and 18 s; the pans within 30 s of the dismiss (3 a launch, 4 in one) are "early". The load's forest re-bakes
(loadwin5243.py's reading) ended 4.2-15.8 s after the dismiss on the branch and 11.3-12.9 s on main (on main the
first-sight re-bakes of these early pans fall in the same 30 s), so the first two pans of every launch ran while
re-bakes were still queued.

**Result: PASS** (`server/evidence/5243/early5243.py`, auto pans, launch means, n = 6 + 6;
`server/evidence/5243/early5243-oldpc.tsv`):

| early pans (within 30 s of the dismiss) | main | branch | branch - main, Welch 95 % | mdd |
|---|---|---|---|---|
| p95 interval, ms | 27.88 | 24.84 | -3.04 [-16.37, 10.29] | 18.6 |
| max interval, ms | 88.69 | 87.06 | -1.63 [-90.56, 87.30] | 124.0 |
| median interval, ms | 15.69 | 15.68 | -0.00 [-0.10, 0.10] | 0.14 |
| intervals over 33 ms a pan | 1.64 | 1.39 | -0.25 [-2.17, 1.67] | 2.7 |
| the same with the units' start-up frame's pans left out (`--drop-units-ms 250`): p95 | 24.15 | 21.00 | -3.15 [-13.18, 6.89] | 14.0 |
| ... max | 55.14 | 53.87 | -1.27 [-22.37, 19.82] | 29.4 |
| all 16 pans a launch: p95 / max | 19.47 / 36.98 | 19.08 / 37.92 | -0.38 [-3.52, 2.75] / +0.94 [-17.88, 19.76] | 4.4 / 26.2 |

Both intervals include 0, with and without the units' frame; the branch's means are lower, not higher. The power is low:
a regression smaller than the mdd (about 14-19 ms on p95, 29 ms on max without the units' frame) would not be seen.
**The max's spread is not the forest:** one early pan in each of two launches (branch in job 20261207-064301-7038, main
in job 20261207-065649-e8c2) holds a 620-635 ms interval whose server pass is the units stage (600.9 and 621 ms: render.log
"units: slow frame ... (drawn frame 1)", the units controller's first drawn frame after the load, 980 units held, about
475 ms in the controller). Every launch of both arms has that frame (354-621 ms; 17.8-23.3 s after the load's kLoadBegin,
alike in both arms); it lands inside a measured pan or not by timing alone. The forest stage of that pass took 0.49 ms.
A pan in the first seconds after a load can thus meet a 0.35-0.6 s stall from the units' start-up on either build (not
this ticket's; noted for the units epic). Each launch's first pan also has a 95-170 ms selection frame on both arms.
**Update (ticket 5298, 2026-12-07 13:30, `[L]` oldpc, 6 + 6 launches a series):** that units frame is now 69-78 ms
(mean 73.1) against main's 349-441 ms (Welch -320 [-358, -282] ms): fresh graph instances from one prototype per
(member, state), the art shared per row, and the controller, its pose module and its art resolver warmed on the
0704 worker before the first frame. What is left (controller about 30 ms, prepare about 37 ms of first-use pose
clips) and why it is not under 33 ms: unit-controller.md 22.5.
Drags (the third cycle's, within 30 s): p95 +0.01 [-0.34, 0.36], max +10.47 [-15.66, 36.60] (one drag a launch).

**The lag on oldpc** (sum5243.py, `server/evidence/5243/sum5243-oldpc.tsv`): first-sight forest generations a launch main
10.3, branch 0.8 (-9.5 +- 2.1); main's first-sight shadows land late by p50 0.6-1.6 s a launch (max 0.8-5.9 s), slower
than the laptop's 130 ms (13.10: the visible part is the pan's camera-moving bake hold, not the queue). The branch had
none in five launches and 4 in one (job 20261207-060204-1774; sum5243.py counts 5, the fifth being the ahead refresh's
own generation, 13.10): there the load's second cut change came 15 s after the load's apply, as the first auto pan
started, while the first view was being built. Load re-bakes: branch 1,250 land tiles, main 159 (+1,091 +- 14), as on
the laptop. *(Corrected 2026-12-07 by ticket 5299, 13.10. Replaced: "generations at 06:05:07.025-.077 ... waited up to
8.4 s for their re-bake behind the load's 1,935 raised tiles", with the follow-up "apply the cut refresh before the
builds, or bake visible raised tiles first".)*

**Default implied: 1** (the pass rule holds). The cost to name in the notes: about 1,100 more land tiles re-baked in idle
slices in the first 5-25 s after a load, no measured frame-time effect on pans made in those seconds (oldpc, n = 6 + 6,
mdd 14-19 ms on p95).

### 13.10 The one launch's late shadows re-read: no wait behind the load's queue (ticket 5299, impl-5299a, 2026-12-07) `[L]`

Ticket 5299 (p4) asked whether forest shadows the view needs wait behind the load's re-bakes of plots out of view. They
do not; **13.9's reading was wrong in two parts**, from the same render.logs (`F:/c5-64bit-work/5243/early`, the twelve
launches of 13.9) and the code:
- **The 8.4 s generation is not a first sight.** In job 20261207-060204-1774's branch arm the forest generations after the
  load's are 2-5 (06:05:07.025-.077; 50, 6, 4, 6 land tiles; last re-bake 4,429, 1,011, 741, 748 ms after the raise)
  and 6 (06:05:07.172, 360 tiles, 8,421 ms). Generation 6 follows the line "shadows ahead: refreshed after a cut change:
  204 plots not built in a view, 81 decals changed" (06:05:07.163): the ahead refresh of plots never built in a view,
  out of view by definition. lag5243.py's cause label is per second (a plot built in that second's 'forest 1s' line
  makes every generation raised in it "sight"), so it called the refresh "sight" here; every other branch launch has
  the same refresh generation (344-370 tiles, last re-bake 3.8-9.8 s), labelled "cut" (`perf/evidence/5299/vis5299-oldpc.tsv`).
  Generations 2-5 are the cut change's rebuild of the plots built so far (18 rebuilds) and 7 first builds in that
  second, 4 of them with a changed decal (seen_changed 0 -> 4): those decals changed because the cut changed the plots'
  trees, so applying the refresh before the builds would have raised the same tiles.
- **Visible tiles are not queued behind out-of-view ones.** c5r::bake::Residency re-bakes a stale tile (a bake older
  than its content) in ring order from the visible tiles, nearest first: `idle()` walks `order` (computeRings: a
  breadth-first ring walk from the view, rebuilt at every change of the visible set) from a cursor that every raiseTile
  resets to 0 (render/src/bakeresidency/residency.cpp; staleFirst 0 and staleBeforeDraw 0 in the product: a visible
  stale tile is drawn with its old bake until an idle slice re-bakes it) `[C]`. The residency counts every frame with a
  visible land tile whose bake is older than its content (terrain 1s `stale_frames=`): in that launch it grew 17 -> 193
  in the second to 06:05:08.105 (176 of 189 frames) and never again (193 to the end), while the load's stale tiles
  (1,195 pending at 06:05:08) were re-baked until 06:05:16 `[L]`. So the visible tiles of generations 2-6 were re-baked
  at most 1.03-1.08 s after their raise; the later "last re-bake" times are their tiles out of view, taken by distance.
  The camera moved 06:05:06.9-08.0 (near 1s cam_moving_frames 22 -> 86: the first auto pan), and in the 60 s after a
  load's first drawn frame no idle bake starts while the camera moves (ticket 0749), so the visible tiles waited for
  the pan's end `[I: the timing matches; the hold is the configured rule]`.

Upper bound of the visible staleness after each forest generation, all twelve launches (`perf/evidence/5299/vis5299.py`;
1 s resolution, any stale source counts, so an upper bound): the branch's first sights (one launch) 1.03-1.08 s; the
branch's refreshes 0.33-0.93 s; main's first sights 0.08-2.49 s, 1.1-2.5 s for those raised during the first auto pan
(every main launch). The same hold explains main's 0.6-1.6 s first-sight lag on oldpc against the laptop's 130 ms (13.8,
pans after the 110 s settle, outside the hold's 60 s) `[I]`. **No change made**: the order ticket 5299 asked for is
already the residency's. A pan in the first 60 s after a load can show a just-changed shadow until the pan ends, on
either build (the cost of 0749's frame-time rule); with `render_forest_shadow_ahead` = 1 that needs a cut change during
the pan (1 launch in 6). Ticket 5299 proposed for close. For lag measures, read vis5299.py beside sum5243.py: the
latter's "sight" is a per-second label and its delays run to the generation's last tile, in view or not.

### 13.7 Commands

```
python -I -X utf8 server/evidence/5243/lag5243.py --tsv <out.tsv> F:/c5-64bit-work/5226/mid/2026*/out/control F:/c5-64bit-work/5226/mid/2026*/out/fix
python -I -X utf8 server/evidence/5243/lag5243.py --merge-fit F:/c5-64bit-work/0917/series/2026*/out/product F:/c5-64bit-work/0917/series/2026*/out/fixed
python -I -X utf8 -m unittest discover -s server/evidence/5243 -p test_lag5243.py      # 4 tests, under a second
# a product set's server + proxy, built together (2026-12-06: 392 s for the branch, 212 s for the merge base from a
# `git archive` copy with --repo-commit; no build_all and no LTO link: 0960's finished release-pgo deps at bc9f5dde3, read
# only; --src any plain copy whose fingerprint matches deps/dll.lock); the composite once (shell/build.cmd, ~2 min)
C5_RELEASE_TEST_DB=C:/c5-64bit-work/keep/release-5.5-db/Civ5DebugDatabase.db python -I perf/quietlock/quietlock.py run --who 5243 \
  --what "build_server" -- python -I -X utf8 server/build_server.py --config release --offline --src <pin source copy> \
  --deps F:/c5-64bit-work/0960/r2/deps-pgo --out <out>
# ship folders <ship>/bin (server.exe, the x64 DLL as CvGameCore_Expansion2.dll, lua51_x64, CvGameDatabase_x64,
# CvLocalization_x64), <ship>/proxy/CvGameCore_Expansion2.dll, <ship>/composite/shell_composite.dll; then, under a TB_GRANT
# (about 17.5 min a job of two launches on the laptop):
TB_GRANT=<grant> ORDERS="mb bm mb bm mb bm" OUT=F:/c5-64bit-work/5243/livep SAVE=C5243-LARGE-T200 SAVEFILE=<copy of HI-KIT-MEDIEVAL-LARGE-55-T200> \
  SHIPA=F:/c5-64bit-work/5243/shipA SHIPB=F:/c5-64bit-work/5243/shipB JOBARGS="--cycles 16 --csv --pass-long-ms 8" \
  bash server/evidence/5243/series5243p.sh
python -I -X utf8 server/evidence/5243/sum5243.py F:/c5-64bit-work/5243/livep/2026120*-* --tsv server/evidence/5243/sum5243-live.tsv
python -X utf8 perf/evidence/5226/an5226.py F:/c5-64bit-work/5243/livep/2026120*-* --base main --arms main,branch --tsv server/evidence/5243/an5226-5243.tsv
# 13.9, the early-pan case on oldpc (about 13.5 min a job; per-job START/END notes by a wrapper):
TB_GRANT=<grant> HOST=oldpc ORDERS="mb bm mb bm mb bm" OUT=F:/c5-64bit-work/5243/early SAVE=C5243-LARGE-T200 SAVEFILE=<copy> \
  SHIPA=F:/c5-64bit-work/5243/shipA SHIPB=F:/c5-64bit-work/5243/shipB \
  JOBARGS="--cycles 16 --csv --pass-long-ms 8 --settle-load 0 --settle 0" bash server/evidence/5243/series5243p.sh
python -X utf8 server/evidence/5243/early5243.py F:/c5-64bit-work/5243/early/2026120*-* --tsv server/evidence/5243/early5243-oldpc.tsv
python -X utf8 server/evidence/5243/early5243.py F:/c5-64bit-work/5243/early/2026120*-* --drop-units-ms 250   # sensitivity
python -I -X utf8 server/evidence/5243/sum5243.py F:/c5-64bit-work/5243/early/2026120*-* --tsv server/evidence/5243/sum5243-oldpc.tsv
python -I server/evidence/5243/loadwin5243.py F:/c5-64bit-work/5243/early/2026120*-*
# 13.10 (ticket 5299): visible staleness per forest generation against its last re-bake, the same twelve launches
python -I -X utf8 perf/evidence/5299/vis5299.py F:/c5-64bit-work/5243/early/2026120*-* --tsv perf/evidence/5299/vis5299-oldpc.tsv
# (series5243.sh, the first route: a server and x64 DLL swapped into an installed release, is WRONG for any server after
# ticket 5248 beside an older release's proxy: 13.6)
```

## 14. The camera-move baseline on VP 5.5.1: stock, 0.1b8h1 and main (ticket 5522, epic 0686 C1, 2026-12-12)

Written 2026-12-12 by w1-0686 (account B, branch `task-5522-c1-baseline`). The baseline the MC takes to the owner for
the limits of the frame-pacing epic's definition of done (architect-2026-11-22-frame-pacing-epic.md 5). Measures F1-F6
as that note's section 3 names them. Evidence: `perf/evidence/0686/c1/` (scripts, `large/`, `huge/`); runbook line
"Camera moves on VP 5.5.1" (section 3).

### 14.1 What changed since 0.1b8h1 in the frame path, and the arms `[C]`

- 0.1b8h1's repository cut `12730802c` (task-5480-h1-cut-551) is beta 8's cut `fa640f42e` plus the pin move and five code
  picks (5455, 5472, 5469, 5461 F1, 5461/5465). It is NOT an ancestor of main. Main against h1, after it, changes the
  frame path in 72 source files: the units scene and AnimFeed (5098, 5150, 5186, 5391, 5396, 5398, 5470, 5502, 5506),
  render scene and model layer (5512 WonderPlacement, default 0), effects (5406, 5422, 4989, all default off), and the Lua
  crossing on both sides (5482, 5491, 5501), with the wire protocol 1 -> 2 (5482). The compositor has no source change.
- The DLL: main's lock is x64 `623567bc1` (0.1b9 pins: + upstream #13679 + 5329's open-list package); 0.1b8h1 is
  `0364c5b38` (22a12e2bc + 5466 x2, 5475, 5478, 5477). Neither touches the camera path `[I]`.
- 5239, 5240, 5243, 5250 and 5298 are all in 0.1b8 and in 0.1b8h1 (merge-base checks).
- Arms: **s** stock VP 5.5.1; **h** the 0.1b8h1 VP 5.5.1 installer (`79552f28...`, from the public release) laid
  silently; **m** (Large save only) h with main's build laid over it by hash (proxy, helper, `VP64Server.exe`, the x64 DLL
  and its three libraries, and a purity file derived for its DLL: 170 kept, 0 dropped; the old hashes rewritten in
  `VP64/manifest.json` and `shell_composite.sha256`, everything put back and checked before the removal). Main's build:
  repo `8a1b62356`, `build_all --config release-pgo` at the lock (no kept deps folder existed: 346 s), `build_server`
  with the proxy (118 s). **h0** (huge save only, replacing m after the Large result; the MC's YES on 0686 #41755): h with
  `[Extras] FixUnitPlacement = 0` in `VP64Options.ini`, set and restored by hash. Installer-side Lua changes after h1
  (`vp_own_fixes.py`) are not in m.

### 14.2 Method `[C: the scripts]`

`perf/evidence/0686/c1/job5522.py` (5226's job5226.py with these arms and one far jump a launch), `series5522.sh`,
`mset5522.sh`; laptop copy `tb1-551` (VP 5.5.1 mods, EXE build 4390913), 1920 x 1080, vsync off, quick modes on, TEST
ONLY `render_pass_long_ms=8`, lockstep CSV. Per launch: 90 s still, 16 auto unit cycles (each an auto pan, then a drag
of the same vector), then one far jump (Large: the player's farthest city, only 5 plots away; huge: the revealed land
plot farthest from the capital, MC-B #41658). 6 jobs a save, the orders the six permutations of the three arms (each arm
twice in each place), n = 6 launches an arm, each launch one run. Analysis `an5522.py` (pans by an5226: the camera's
move after each skip or drag, at least 6 camera steps):
- **F1** = the EXE frame interval while the camera moves, for both arms from the Lua frame hook (`frames.tsv`, 1 ms steps)
  put on the QPC clock by one shift a launch fitted to cam0748's camera rows (every window aligned, the shift's p90 spread
  0.3-0.6 ms; for the product it agrees with the composite's present intervals within 1-2 ms at p50 and max).
- **F2** = world-update intervals in the same windows (product: the lockstep CSV's `wu`; stock: = F1). **F3** = intervals
  over 25 / 33.4 / 50 / 100 ms a minute of camera movement; a freeze = a world-update interval over 50 ms with more than
  one present. Each interval over 50 ms gets an5226's class (the present's pre / exe / wait / tail against the launch's
  drag control) and the top stage of the server's `pass long:` lines over it. **F4**, **F5** from the lockstep CSV in the
  windows; **F6** from pacing_report over the whole launch (product only: no memory sampler for the stock EXE).
- Units stage: `units5522.py` and `beginparts5522.py` over render.log's `units 1s` lines (medians across seconds).
- Background load (MC-B #41658): a job counts when its only quiet flag is foreign cores under 0.35 with `disturbed_by`
  empty; tb's `games_outside_job` listed only each job's own three EXE pids (checked per job, `jobcheck5522.py`).

### 14.3 The Large save (C5522-LARGE-T200 = the VP 5.5 kit save HI-KIT-MEDIEVAL-LARGE-55-T200, 699e9bde..., turn 200) `[L]`

Jobs `20261212-085734-0ffe` .. `20261212-110358-a376`, 08:59-11:28 EST, orders shm hms msh smh mhs hsm, every job rc 0,
foreign cores 0.296-0.316 (MsMpEng about 190 cpu-s, audiodg 80, svchost 42 a job), every file back by hash; all six
counted. The 5.5 save loads under VP 5.5.1 (save-mod-mismatch.md 9: no hashed table changed): 16 cycles, A != B in every
one, the same unit path in every arm. 28 pans a launch (14 auto, 14 drags). Tables `perf/evidence/0686/c1/large/`.

While the camera moves (auto pans and drags), per-launch means, arm - stock with Welch 95 % (job-paired nearly equal):

| measure | stock | 0.1b8h1 | main | h - s | m - s |
|---|---|---|---|---|---|
| F1 EXE frame, mean ms | 16.15 | 22.54 | 22.92 | **+6.39 [+5.99, +6.78]** | +6.77 [+6.33, +7.20] |
| F1 p50 / p95 / p99 ms | 16.0 / 22.1 / 27.3 | 21.7 / 30.6 / 35.0 | 22.0 / 30.7 / 35.7 | p99 +7.7 [+5.3, +10.1] | p99 +8.3 [+6.1, +10.6] |
| F1 max ms (the selection frame) | 155 | 137 | 149 | -17 [-36, +2] | -6 [-28, +17] |
| F2 world update p50 ms | 16.0 | 21.0 | 21.6 | +5.03 [+4.61, +5.45] | +5.59 [+4.86, +6.33] |
| F2 world updates a second | 63.2 | 45.5 | 44.8 | -17.7 | -18.4 |
| **F2 1 % low fps** | 24.5 | 20.8 (85.1 %) | 19.7 (80.3 %) | -3.66 [-6.47, -0.84] | -4.82 [-7.95, -1.69] |
| F2 0.1 % low fps | 6.48 | 7.48 | 6.88 | +1.0 [+0.1, +1.9] | +0.4 [-0.7, +1.5] |
| **F3 freezes over 50 ms a minute** | (none by definition) | **0** | **0** | | |
| F3 world intervals over 50 / 33.4 / 25 ms a minute | 3.2 / 5.9 / 67 | 3.3 / 48.8 / 899 | 3.6 / 54.0 / 940 | 50: +0.1 [-1.4, +1.6] | 50: +0.4 [-1.7, +2.6] |
| F4 world age p50 / p99 ms | 0 | 18.2 / 30.6 | 18.6 / 30.5 | | |
| F5 exact share | 1 | 1.000 | 1.000 | | |
| F6 private MB max: EXE / server | - | 1499 / 2420 | 1504 / 2409 | | |

5226's own measures (an5226, auto pans): the pan's median interval 16.23 / 22.96 / 23.29 ms (h - s **+6.73 [+6.02,
+7.45]**); middle mean 16.39 / 23.30 / 23.66; intervals over 25 ms a pan 1.17 / 12.80 / 13.37; the drags' median
interval 15.76 / 21.82 / 22.70 (+6.05 [+5.42, +6.69]). **main - h: nothing significant** (frame mean +0.38 [-0.13,
+0.89], F2 p50 +0.56 [-0.20, +1.33], 1 % low -1.16 [-3.85, +1.53]; `large/L-mh.tsv`).

Every interval over 50 ms while moving has a name: in all arms about 3 a minute, the auto pan's first frame (the unit
panel's Lua at the selection, sections 4-9; product class EXE-before-insertion, some with the server's predraw or units
stage on top); in main also one frame of 157 ms publish-to-ready and one of 51 ms not matched to a present. The far jump
(5 plots on this save) had no frame over 50 ms in any arm (longest 25 / 28 / 32 ms).

**Why the product's frame is 6.4 ms longer** (the frame split of 10.1, h, middle of the auto pan): pre 3.29 + exe 11.15 +
wait 8.28 + tail 0.53 = 23.3 ms, the server's pass 17.2 ms. At 5226 (0.1b7): 3.0 + 11.7 + 5.6 + 0.5 = 20.8 ms, pass
14.9 ms. The EXE's own part is the same; the lockstep wait for the server's pass grew 2.7 ms. Inside the pass, the units
job (render.log `units 1s`, medians of about 312 seconds a launch, the six launches within 0.4 ms of each other):

| units job, ms | build + fog (A) | controller (B) | prepare (P) | job | join wait | animated drawn |
|---|---|---|---|---|---|---|
| 0.1b7, 5226's series | 0.88 | 3.21 | 3.86 | 8.0 | 4.2 | 15 |
| 5239's branch (U1), 5239's series | 0.85 | 1.56 | 3.82 | 6.3 | 2.4 | 15 |
| 0.1b8h1, this series | **8.68** | 1.64 | 2.01 | 12.6 | 8.3 | 30 |
| main, this series | 8.71 | 1.66 | 2.03 | 12.6 | 8.3 | 30 |

So 5239 (U1, controller -1.6 ms) and 5240/5250 (U2, prepare -1.8 ms; help mode `join`, range items taken at the join,
none by the worker) hold live. But part A (`UnitsCore::build` + `filterByFog`) grew from 0.9 to 8.7 ms, more than both
gains. `[I, strong]` The cause is the `[Extras] FixUnitPlacement` extra, on since beta 8 (D392): every product log says
`extras FixUnitPlacement on` (5226 and 5239: `off`), and its overrides count about 38,600 root overrides and 46,300
foot-radius unit-frames a second on this save (about 800 drawn units a frame), where 5226 and 5239 count 0. Its cost had
been measured offline only (extras-units.md 4982.5 E8). The doubled animated count (15 -> 30) is not explained `[I]`.
The huge series' h0 arm (14.4) measures the extra's share.

**Limits on the Large save** (epic 5, item 1): no freeze over 50 ms: **met** (h and m). The product's world-update 1 % low
at least 90 % of stock's: **not met** (85.1 % h, 80.3 % m). The 0.1 % low beside stock's: 7.48 / 6.88 against 6.48 fps
(the selection frame sets it in every arm). Every interval over the limit has a named cause (one main frame unmatched).

**Against 5226's 0.1b7 numbers** (same save bytes and method; other VP data 5.5 -> 5.5.1, another EXE build 26577625 ->
4390913, another day: an indication only): stock's pan median 14.72 -> 16.23 ms, the product's 20.16 -> 22.96 ms, the gap
+5.43 [+4.47, +6.40] -> +6.73 [+6.02, +7.45]; over 25 ms a pan 6.56 -> 12.80. Part A explains the product's growth
inside the server's pass; stock's own 1.5 ms is the data or the EXE build `[I]`.

**Background load**: the job-paired deltas against each job's foreign cores (0.296-0.316, a range too narrow to fit a
slope) show slopes of both signs (`large/L.tsv`, last table); the interleaving puts each job's load on all three arms.

### 14.4 The huge save (C5522-HUGE_0350 = VP55-HUGE_0350-B, 87fbdfec..., turn 350): stock, 0.1b8h1, h0 `[L]`

Jobs `20261212-113830-b4cd` .. `20261212-134641-1b76`, 11:39-14:12 EST on TB_GRANT 5522-L2, at `aa8734fbc`, orders shz
hzs zsh szh zhs hsz (z = h0), every job rc 0, foreign cores 0.306-0.337 (MsMpEng 196-217 cpu-s, audiodg 84-89, svchost
45-47), `disturbed_by` empty, games outside = own pids: all six counted. The h0 edit, every job: the instance's own
`C:\c5-testbed\instances\tb1-551\Documents\My Games\Sid Meier's Civilization 5\VP64Options.ini` (installed `9feaac46...`,
`FixUnitPlacement = 1` replaced by `= 0`, put back and equal by hash), and the server's own line `options: extras:
FixUnitPlacement: off: FixUnitPlacement = 0 (from the file)`. 24 pans a launch (13 auto, 11 drags: three of the 16 cycles
are a unit on the same plot or a neighbour, too short a move); the far jump went to a revealed land plot 86 plots from
the capital in every arm. The Lua clock's shift: 23-24 of 24 windows aligned, p90 spread at most 0.76 ms. Tables
`perf/evidence/0686/c1/huge/` (`H.tsv` against stock, `H-h0h1.tsv` h0 against h, `H-an5226.tsv`, `H-units.tsv`,
`H-beginparts.tsv`, `H-long.tsv`, `H-launches.tsv`, `jobs.tsv`).

While the camera moves, per-launch means (n = 6), arm - stock and h0 - h with Welch 95 % (job-paired in brackets after):

| measure | stock | 0.1b8h1 | h0 (extra off) | h - s | h0 - h |
|---|---|---|---|---|---|
| F1 EXE frame, mean ms | 14.31 | 18.06 | 17.03 | **+3.75 [+3.09, +4.41]** | **-1.02 [-1.73, -0.31]**; paired [-2.02, -0.02] |
| F1 p50 / p95 / p99 ms | 14.2 / 19.4 / 25.0 | 17.3 / 27.0 / 33.3 | 16.2 / 26.0 / 31.7 | p99 +8.3 [+6.1, +10.6] | p50 -1.17 [-2.04, -0.29] |
| F1 max ms | 57 | 62 | 50 | n.s. | n.s. |
| F2 world update p50 ms | 14.2 | 17.2 | 16.4 | +2.99 [+2.28, +3.70] | -0.80 [-1.49, -0.11] |
| F2 world updates a second | 71.2 | 56.6 | 59.9 | -14.6 | +3.3 |
| **F2 1 % low fps** | 33.2 | 25.6 (77.0 %) | 27.5 (82.7 %) | -7.64 [-12.45, -2.84] | +1.89 [-0.50, +4.28] |
| F2 0.1 % low fps | 25.2 | 16.9 | 21.0 | -8.3 [-18.5, +1.8] | +4.18 [-0.11, +8.47]; paired [+0.31, +8.05] |
| **F3 freezes over 50 ms a minute** | (none by definition) | **0** | **0** | | |
| F3 world intervals over 50 ms a minute | 0.52 | 3.87 | 0.50 | +3.35 [+0.10, +6.61] | **-3.38 [-6.63, -0.13]** |
| F3 world intervals over 33.4 / 25 ms a minute | 4.2 / 38 | 29.5 / 300 | 23.5 / 232 | | 25: -67 [-147, +12] |
| F4 world age p50 / p99 / max ms | 0 | 14.4 / 27.9 / 58.3 | 13.4 / 27.5 / 42.7 | | |
| F5 exact share | 1 | 1.000 | 1.000 | | |
| F6 private MB max: EXE / server | - | 1460 / 2930 | 1467 / 2956 | | |

5226's measures (an5226, auto pans): median interval 14.95 / 17.78 / 17.13 ms (h - s +2.83 [+2.16, +3.49]); middle mean
14.92 / 18.03 / 17.22; over 25 ms a pan 0.79 / 4.38 / 4.40; drags' median 14.97 / 18.50 / 18.26 (h - s +3.52).

Every interval over 50 ms has a name (`H-long.tsv`): stock one selection frame (170 ms); h 8 world intervals a launch set
(3.9 a minute), all class EXE-before-insertion, 2 with the server's units stage and 1 with draw on top; h0 one world
interval (62 ms, EXE-update) and 2 EXE frames not matched to a present (58, 65 ms). The far jump (86 plots): no frame
over 50 ms in any arm (the hook's longest 37 / 42 / 41 ms; present and world 39 / 38 ms).

**FixUnitPlacement's share (h0 against h)** `[L]`. The units job (`H-beginparts.tsv`, every launch within 0.1 ms):
part A (build + fog) **7.55 -> 0.70 ms**, the job 9.26 -> 3.35 ms (-5.91 [-6.06, -5.83], paired range), the render
thread's join wait 2.84 -> 0.00 ms (max 6.44 -> 0.01); 21,000 root overrides and 24,300 foot-radius unit-frames a second
-> 0; the controller B 0.90 -> 1.12 and prepare P 0.88 -> 1.55 ms (with the long job, more of the prepare range is taken
at the join; that time sits in the join wait). The frame gains less than the job: the units job runs beside the pass's
other stages, so only its overhang (the join wait, 2.8 ms on average) can come off the pass. The frame split (middle of
the auto pan, h -> h0): pre 3.21 -> 3.28, exe 8.70 -> 8.78, **wait 5.62 -> 4.72**, tail 0.43 -> 0.43; the server's pass
13.93 -> 12.93 ms. So the extra costs about 1.0 ms of the 3.75 ms frame gap here, and it causes the product's world
intervals over 50 ms (3.9 -> 0.5 a minute, stock's level). With it off, the 1 % low is still 82.7 % of stock's (not met).
On the Large save (about 1.8 times the overrides a second) its part A was 8.7 ms against 0.9 before the extra (14.3)
`[I]`: there its share of the 6.4 ms gap is probably larger. **Measured 2026-12-12** (ticket 5531's series, z - h, n = 6,
units-stage-cost.md 11.6) `[L]`: frame mean -2.93 [-3.30, -2.56] ms, part A -7.96 ms; with 5531's cache the key-on
arm draws the key-off frame (-0.02 [-0.46, +0.42] ms). (Replaced: "a short Large h/h0 pair would measure it".)

**Limits on the huge save:** freezes over 50 ms: **met** (0 in h and h0). The 1 % low at least 90 % of stock's: **not met**
(h 77.0 %, h0 82.7 %). Every interval over 50 ms named (two h0 EXE frames not matched to a present).

**Background load:** the job-paired deltas against foreign cores (0.306-0.337, again too narrow a range) give slopes of
both signs (h1 - stock f1_p50 r = 0.76 rests on one job at 0.306; h0 - stock r = 0.31); the h0 - h pairs share each job's
load.

### 14.5 Not verified

- ~~FixUnitPlacement's share on the Large save~~: measured by 5531's series (2026-12-12, units-stage-cost.md 11.6).
- Why the animated count doubled (15 -> 30) between 0.1b7 and 0.1b8h1 on the Large save.
- main on the huge save (the m arm was dropped there after main equalled 0.1b8h1 on the Large save).
- Stock's F6 (no memory sampler for the stock EXE in this job).
- F1 for stock rests on the Lua hook's 1 ms clock; its p50 values are whole milliseconds.

### 14.6 Commands

The runbook line "Camera moves on VP 5.5.1" (section 3); per series:
```
BUILD=C:/c5-64bit-work/0686/w1/srv-m SRC=C:/c5-64bit-work/0686/w1/src-623567bc1 OUT=C:/c5-64bit-work/0686/w1/mset bash perf/evidence/0686/c1/mset5522.sh
TB_GRANT=<grant> N0=0 ORDERS="shm" OUT=F:/c5-64bit-work/0686/w1/L SAVE=C5522-LARGE-T200 SAVEFILE=<copy> INSTALLER=<0.1b8h1 VP 5.5.1> MSET=<mset>/m bash perf/evidence/0686/c1/series5522.sh   # then N0=1 ORDERS="hms msh smh mhs hsm"
python -X utf8 perf/evidence/0686/c1/an5522.py F:/c5-64bit-work/0686/w1/L/2026121*-* --arms stock,h1,main --tsv large/L.tsv --json <F> --long-tsv large/L-long.tsv
python -X utf8 perf/evidence/5226/an5226.py F:/c5-64bit-work/0686/w1/L/2026121*-* --arms stock,h1,main --tsv large/L-an5226.tsv
python -I -X utf8 perf/evidence/0686/c1/units5522.py F:/c5-64bit-work/0686/w1/L/2026121*-* --arms h1,main
python -I perf/evidence/0686/c1/beginparts5522.py <job>/out/<arm>/render.log ...
sh perf/evidence/0686/c1/jobstsv5522.sh F:/c5-64bit-work/0686/w1/L large/jobs.tsv
# the huge series (arm z = h0): the same with SAVE=C5522-HUGE_0350, OUT=F:/c5-64bit-work/0686/w1/H, ORDERS "shz", then
# "hzs zsh szh zhs hsz"; analysis with --arms stock,h1,h0 (and --arms h1,h0 --base h1 for the extra's share):
python -X utf8 perf/evidence/0686/c1/an5522.py F:/c5-64bit-work/0686/w1/H/20261212-* --arms h1,h0 --base h1 --tsv huge/H-h0h1.tsv
python -I -X utf8 perf/evidence/0686/c1/units5522.py F:/c5-64bit-work/0686/w1/H/20261212-* --arms h1,h0
```

## 15. The server pass's critical path while moving, by stage, and the ranked cuts (ticket 5532, epic 0686 C2, 2026-12-12)

Written 2026-12-12 by w1-0686 (account B, branch `task-5532-c2-stage-split`). Read-only over the logs 5522 fetched
(section 14: laptop, tb1-551, n = 6 launches an arm; huge save h1 and h0, Large save h1 and main). No game run, no
build, no source change. Evidence: `perf/evidence/0686/c2/` (`split5532.py`, `drawsplit5532.py`, `test_split5532.py`,
`tables/split-huge.tsv`, `tables/split-large.tsv`, `tables/drawsplit-*.tsv`).

### 15.1 Method `[C: the scripts]`

Per present inside the pans (an5522's windows, auto pans and drags), exact presents only (kind 0), from the lockstep
CSV: **E** = insertion - publish, **S** = the server's ready - its camera publish = wake (pass start - publish) + pass
(submit - pass start) + post (ready - submit), the wait, head and tail. The frame is head + max(E, S) + tail under exact
lockstep (architect-2026-11-25-frame-gap-route.md 3); the means agree with F1 within 0.2 ms. Each present's pass is
matched to its render.log `pass long:` line by frame id (its `qpc0` equals the row's `srv_wake_qpc` in every match),
which gives the pass's stages. The stage marks (`vp_pacing.h`, `Scene::draw`) `[C]`: **predraw** = the residency's
`beforeDraw` (per camera: the visible set, copies; no predraw-kind tile bakes were logged in these runs), **fog**,
**terrain / draw / forest** = with record ahead on (`render_record_ahead=auto`, the laptop's driver has command lists:
`driver_lists=1`) these three stages are almost all the recording of the terrain, middle and end lists before the units'
join (`record ahead 1s`: record_ms_mean 4.5-5.2, exec_ms_mean 0.15-0.17), **units** = the units' render-thread work
**and the join wait** (`unitShadowStep` runs under the units mark), then **models** (cities and landmarks, two marks),
**water** (with its reflection), **handover**. The idle slice comes after the submit (not in S). Coverage: `pass long:`
lines exist only for passes over 8 ms (TEST ONLY `render_pass_long_ms=8`) and at most 20 a second, so 33-42 % of the
moving presents are matched; the matched presents' S is 0.4-0.5 ms above all presents' (a small bias to long passes).
"Still" = the drawn passes 20 s to 2 s before the first pan. Gains are counterfactual per present: mean(max(S, E)) -
mean(max(S - x, E)) for a cut x, which is the frame time saved under lockstep. A cut of render-thread work before the
join (predraw, fog, the recording) saves only max(0, x - w), w = that frame's join wait (the units stage minus 0.55 ms,
the units stage where the job never waits: huge h0): `*_joinaware` columns.

### 15.2 The split while moving, per present (means of 6 launches; Welch 95 % for h0 - h1) `[L]`

| ms | huge h1 | huge h0 (extra off) | h0 - h1 | Large h1 | Large main |
|---|---|---|---|---|---|
| E (the EXE beside) | 8.86 | 8.91 | +0.06 [-0.50, +0.61] | 10.77 | 11.06 |
| S | 14.11 | 12.99 | -1.13 [-1.66, -0.59] | 18.75 | 19.01 |
| of it: wake / pass / post | 0.30 / 13.80 / 0.01 | 0.40 / 12.58 / 0.01 | | **1.93** / 16.82 / 0.01 | 1.86 / 17.15 / 0.01 |
| lockstep wait | 5.36 | 4.16 | -1.21 [-1.52, -0.89] | 7.97 | 7.97 |
| presents with S > E | 95 % | 93 % | | 99.8 % | 99.7 % |
| S - E, p50 | 4.83 | 3.38 | | 7.62 | 7.61 |
| head + E + tail (the frame with no wait) | 12.54 | 12.70 | | 14.40 | 14.79 |
| stages (matched presents): predraw | 3.55 | 3.60 | | 1.77 | 1.64 |
| fog | 0.09 | 0.10 | | 0.08 | 0.08 |
| terrain + draw + forest (the recording ahead) | 4.40 | 4.37 | | 2.33 | 2.43 |
| units (own work + join wait) | 2.51 (wait 2.00) | **0.54 (0.09)** | -1.97 | **9.60 (9.05)** | 9.91 (9.36) |
| models | 2.44 | **2.97** | +0.53 [+0.26, +0.79] | 1.94 | 1.96 |
| water | 0.74 | 0.93 | +0.18 [+0.13, +0.24] | 0.88 | 0.89 |
| handover | 0.55 | 0.58 | | 0.45 | 0.47 |
| still: predraw / models | 1.67 / 2.39 | 1.83 / 3.09 | | 0.80 / 1.78 | 0.80 / 1.85 |

Read: **the whole frame gap to stock is S over E.** With no wait the product's frame would be head + E + tail = 12.7 ms on
the huge save and 14.4 on the Large one, under stock's 14.31 and 16.15 (the EXE draws no world). On the Large save the
units' join wait (9 ms, FixUnitPlacement's part A, section 14) is the critical path; on the huge save with the extra off
(h0) the job never waits (0.09 ms) and **S is the render thread's own serial pass**: predraw 3.6 + the recording 4.4 +
models 3.0 + water 0.9 + handover 0.6 + units 0.5. The predraw's move cost: 3.6 against 1.8 ms still (huge), 1.8 against
0.8 (Large). The draw stage's time is its end stretch (cloud planes, fog particles, the path: `drawsplit5532.py`, the
head and middle stretches are 0.02 ms). Not explained `[I]`: h0's models (+0.5 to +0.7 ms) and water (+0.2 to +0.3 ms)
are slower than h1's, moving and still alike; and the Large save's wake of 1.9 ms (the pass starts 1.9 ms after the
camera's publish; 0.3-0.4 ms on the huge save).

The cut S needs for parity with stock (`gain_cut_*`): huge h0 needs 2.7 ms off the frame = about 4.3 ms off every S
(a cut of x gives 0.91 / 1.73 / 2.38 / 2.86 / 3.23 ms of frame for x = 1 / 2 / 3 / 4 / 5 ms). The Large save needs 6.4 ms
= about 7.5 ms off S (1.0 ms of frame per ms of S up to 4 ms, 5.7 at 6 ms, 6.8 at 8 ms).

### 15.3 The ranked cuts (gains per moving frame, laptop; counterfactual `[I from 15.2]`, each to be measured by its own A/B)

| # | lever | frame gain, huge (state after 5531: h0) | frame gain, Large | size, first step | touches; checked 2026-12-12 against 0042, 5519, 5531, 0729 (the claimed tickets) |
|---|---|---|---|---|---|
| 0 | **5531 / C1b: FixUnitPlacement's cost** (already claimed) | the h0 arm: -1.02 ms measured (section 14.4) | `[I]` the largest: the job 12.6 -> about 5-5.5 ms (part A -7.8; prepare and controller lose the join's help: +0.9 ms on the huge save), the join wait 9 -> about 1-1.5 ms, so S - about 7.5 ms and the frame about -6.5 ms, near stock's 16.15 | claimed by w2-0686 | its own |
| 1 | **Design 3, first part: record the ahead lists (terrain, middle, end: 4.4 ms) on the frame-jobs worker that is idle once the units job is short**, beside the predraw | **up to 3.0 ms** (`gain_rec3_off_joinaware` 2.97), bounded by the render thread's work beside it before the terrain executes (predraw + fog, about 3.7 ms): about 2.5-3.0 ms | 0.06 now (under the join wait); after 5531 up to the part over the remaining wait | the Architect (design 3 of the frame-gap route: each recorded stage's CPU inputs final and safe off the render thread; deferred contexts recorded on another thread); then about 10-16 h | `server/src/render/srv_render_scene.{h,cpp}` (the record point, 0753's lists), `srv_frame_jobs.{h,cpp}`: no claimed ticket |
| 2 | **The predraw's move cost** (residency `beforeDraw` per camera: 2.0 ms over its still level while moving) | about 1.5 ms (`gain_predraw_move_joinaware` 1.51) | 0.3-0.4 now; about 0.9 after 5531 | a split line of `beforeDraw` (visible set, copies, decal pump) first, 2-3 h; then the cut (off the render thread beside the pass like 0712's prep, or less per camera) | `server/src/render/srv_residency_source.{h,cpp}`, `render/src/bakeresidency/residency.cpp`, `render/include/c5r/bake/residency.h`: no claimed ticket |
| 3 | **The models stage** (cities and landmarks: 2.4-3.0 ms huge, 1.9 Large, moving and still alike) | halved: 1.4 ms (gone: 2.6) | halved: 1.0 (after the join: valid now) | a split line of the two models marks first, 2-3 h; model-store.md's store costs about 0.7 ms at p90 of it | `server/src/render/landmarks/`: no claimed ticket (0042's touches are the models library's readers, not the layer) |
| 4 | Design 3, second part: models / water on workers too | with 1: most of the rest of S - E | | the Architect, after 1 | as 1 |
| 5 | The Large save's wake (1.9 ms from publish to the pass's start) | 0.1 (0.4 there) | up to 1.9 `[I: cause not read]` | read first: which pass runs at the camera's publish (a prepare pass, 0713; or the previous pass's idle slice) from `pass long:` qpc0/qpc1 against the publish, 1-2 h, read-only | `srv_render_host.cpp` (pacing): no claimed ticket |
| 6 | U4 (0909's cuts 2, 4, 5, 6) and U2 (prepare split) | 0 (the job never waits on the huge save with the extra off) | after 5531: up to the remaining join wait, about 1-1.5 ms `[I]` | after 5531's Large measurement | `render/src/units/`, `render/src/unitanim/`: epic 0042's folders (lead-0042's yes; 0042 claims `render/src/units/placement.cpp/h`, 5519 `render/src/unitanim/combat.cpp`) |
| 7 | U3 (record more beside the job) | 0 (no wait to fill) | after 5531: about as 6 | superseded by 1 where the job is short | as 1 |
| 8 | D2 (the decal set hand-over) | not in the median (the hitches over 25 ms, section 10) | | as 11.5 | server residency |
| - | water 0.9, terrain's execution, handover 0.5-0.6 | under 0.9 each | | | |

**For the MC (the acceptance's rule):** the top cut on the state 5531 leaves (huge save, h0) is **1, design 3's first
part**, so it goes to the MC for the Architect. It changes route 7 of the frame-gap note ("design 2, then design 3"):
with the job short, design 2 (the begin forked at the tap) gains nothing, and design 3 is the step. Cheap checks before
it, all config-only on the laptop (each a START-REQUEST): (a) `render_record_ahead=0` on h0 (does recording ahead cost
more than drawing at once when nothing waits?); (b) a Large h/h0 pair (5531's prediction for the Large save, cut 0);
(c) `render_bake_budget_ms` lower on h0 (the predraw; watch the gray-tile counters, D85/D86).

### 15.4 Not verified

- Every gain is counterfactual from per-present times; none is measured. Cut 1's bound assumes the worker records
  beside the predraw with no slow-down of either (the laptop's begin ran 1.9 times slower on the worker than inline,
  route note 4).
- The units stage's own work (0.55 ms) is taken from the huge save's h0 arm for both saves.
- The 20-lines-a-second limit and the 8 ms floor of `pass long:` select 33-42 % of the moving presents (biased long by
  about 0.5 ms of S).
- Why h0's models and water are slower than h1's; what the predraw does per camera while moving; the Large save's wake.

### 15.5 Commands

```
python -X utf8 perf/evidence/0686/c2/split5532.py F:/c5-64bit-work/0686/w1/H/20261212-* --arms h1,h0 --tsv perf/evidence/0686/c2/tables/split-huge.tsv
python -X utf8 perf/evidence/0686/c2/split5532.py F:/c5-64bit-work/0686/w1/L/20261212-* --arms h1,main --tsv perf/evidence/0686/c2/tables/split-large.tsv
python -X utf8 perf/evidence/0686/c2/drawsplit5532.py F:/c5-64bit-work/0686/w1/H/20261212-* --arms h1,h0 > perf/evidence/0686/c2/tables/drawsplit-huge.tsv
python -X utf8 perf/evidence/0686/c2/test_split5532.py
# run without -I (an5522's helpers import OpenCV from the user site); the job folders: D:/c5-64bit-evidence/0686/c1/{L,H}
```

## 16. The Large save's wake: the camera waits for the tap pass's models poll (ticket 5539, epic 0686 C2d, 2026-12-12)

Written 2026-12-12 by w4-0686 (account B, branch `task-5539-large-wake`). Read-only over 5522's job folders
(`D:/c5-64bit-evidence/0686/c1/L` arms h1 and main, `c1/H` arms h1 and h0; laptop, tb1-551, n = 6 launches an arm;
section 14). No game, no build, no source change. Code read on main at `4eeb81f3c`. Evidence: `perf/evidence/0686/c2d/`
(`wake5539.py`, `splits5539.py`, `tables/wake-large.tsv`, `tables/wake-huge.tsv`, `tables/splits.tsv`).

**Answer.** The 1.9 ms between the camera's publish and the drawn pass's start on the Large save is the rest of the
**tap pass** (0713's prepare phase) that is still running when the camera comes: the render thread is busy in
`Scene::poll`, and 96-98 % of a long prepare is one step, the **models poll** (`m_models->poll`: the city and landmark
model tap's copy and validator, the layer's whole accept; 11.3's reading). On the Large save the prepare takes 3.5 ms a
tap pass and the camera comes 1.8-1.9 ms after the tap pass started, so 91-94 % of the moving cameras wait for it; on
the huge save it takes 2.0-2.2 ms against 2.6-2.7 ms to the camera, so 34-38 % wait, and briefly. The cause is `[L]` by
the pass timing and `[C]` by the code path; why the accept costs 1.5 ms more on the Large save is `[I]` (below).

### 16.1 The path from the publish to the pass's start `[C: srv_render_host.cpp Loop, PassWoken; shell_composite.cpp LkTapsDone]`

1. The composite's Present hook writes its taps; after the last one (or on the model publication worker of 0876,
   whichever ends last: `UnitFilter_TapsDone` -> `LkTapsDone`) it stores the Present's number in
   `VPFramePublish::tapPresent` and sets `<base>.Tap`.
2. The server's render thread waits in `WaitForMultipleObjects` on stop, `<base>.Cam` and `<base>.Tap`. Woken by the
   tap with no camera pending, the pass is a **tap pass**: `TakeInputs(prepare)` = the feed's drain and `Scene::poll`
   (units, tap, water, overlay, decal, shadow, ice, forest, the decals, roads, farm, `wonderWorldPoll`, then the models
   poll: `ModelTapReader::poll` copies the slot and runs the validator), stage `prepare`; no decide, no draw; the idle
   slice gets budget 0 once a camera or tap is pending; then the log stage and the wait again.
3. The EXE's next frame publishes its camera (UpdateViews) and sets `<base>.Cam`. If the tap pass still runs, nothing
   reads the event until the pass reaches its wait; the wait then returns at once (`PassWoken` stores now - publish).
4. The next loop top is `srv_wake_qpc` (`now`, the pass's start). The camera's tap number equals the prepared one, so
   it is a **camera hit**: the feed drained once more (0970), decide, the units' job forked, `DrawFrame`.

So the wake = what is left of the tap pass at the publish, plus the thread's own wake (0.01-0.02 ms: the huge save's
p50). A camera published after the tap pass ended finds the thread in its wait and starts at once.

### 16.2 What runs at the publish, per moving present `[L]`

Method (`wake5539.py`): every present of the lockstep CSV drawn exactly (kind 0) whose camera moved more than 0.5
world units since the present before (the pans, the drags and the far jump; the wake's means agree with 15.2's pan-only
values within 0.1 ms); wake = `srv_wake_qpc` - `srv_cam_pub_qpc`. For each present whose previous drawn pass has a
`pass long:` line (about 40 % of them: 8 ms floor and 20 lines a second), the pass after it starts exactly at that
line's `qpc1` + `wait`; that start is compared with the publish and with the drawn pass's start. The prepare stage per
tap pass comes from the `pass 1s:` lines (the per-pass mean x passes / the second's prepare passes from `prepare 1s:`)
over the seconds with at least 20 moving presents. Means of 6 launches an arm:

| ms | Large h1 | Large main | huge h1 | huge h0 |
|---|---|---|---|---|
| wake mean (p50 / p90) | **1.87** (1.25 / 4.64) | **1.84** (1.25 / 4.48) | 0.39 (0.02 / 0.92) | 0.50 (0.02 / 1.30) |
| wake per launch, range | 1.61-2.11 | 1.31-2.34 | 0.26-0.48 | 0.41-0.64 |
| moving presents with a wake over 1 ms | 59 % | 57 % | 10 % | 13 % |
| a pass between the previous drawn pass and this one | 98.5 % | 99.6 % | 100 % | 100 % |
| the previous drawn pass's busy part after its ready (its idle slice, log) | 0.25 | 0.17 | 0.30 | 0.30 |
| that pass (the tap pass) starts after the previous ready | 2.11 | 2.11 | 1.60 | 1.59 |
| the camera's publish after the tap pass's start | **1.80** | **1.90** | 2.66 | 2.56 |
| the drawn pass's start after the tap pass's start | 3.82 | 3.79 | 3.07 | 3.08 |
| publishes before the drawn pass's start (the camera waited) | **94 %** | **91 %** | 34 % | 38 % |
| prepare stage per tap pass (moving seconds) | **3.50** | **3.50** | 1.98 | 2.24 |
| tap passes = camera hits a second; camera polls a second | 45.8 = 45.8; 0.6 | 45.9 = 46.0; 0 | 58.0 = 58.0; 0.04 | 62.7 = 62.7; 0.03 |

The previous drawn pass's tail ends about 3.7 ms before the publish, so its idle slice never holds the camera here
(unlike the workstation's idle bakes of pan-coherence.md 5.8); the units' job is joined inside the drawn pass
(`joinFrameJobs` on every path) and is not on the render thread at the publish. **What the camera waits for is the tap
pass**: 3.8 ms from its start to the drawn pass (3.5 of it the prepare stage) against a publish 1.8-1.9 ms after its
start leaves about 1.9 ms. Logged tap passes of 8 ms or more (2.6-2.7 % of the Large presents, prepare 9.5 ms) carry
6.1-6.5 ms wakes, 0.16-0.18 ms of the mean.

**The prepare is the models poll** (`splits5539.py`, the `polls split:` lines of passes without a frame, prepare of
4 ms or more, 287-658 lines a Large launch, 96-318 a huge one): the models step is 95-98 % of the scene part on the Large
save (8.6-9.0 ms of 8.9-9.2), 71-92 % on the huge save; tap, forest, decals and the rest under 0.35 ms on the Large save.
The `models:` 1 s line's `copy_ms` (copy, checks and validator of the second's last tap, sampled) has its launch medians
at **2.4-3.4 ms on the Large save** against 1.4-1.8 (h1) and 1.7-2.1 (h0) on the huge one, at 46 taps accepted a second
(Large) and 56-61 (huge); identity keys 5,572 (664 cities, 4,908 landmarks) and 5,553 alike.

**Why the accept is dearer on the Large save** `[I]`: not the identity set (same size); most likely the tap's instance
count (the EXE draws more city and landmark instances a frame on this map), which no line logs. The tap pass also starts
0.5 ms later after the ready (2.11 against 1.60 ms), consistent with the composite's model publication (0876) ending
later on the same larger tap `[I]`. h0's prepare (2.24 against h1's 1.98 ms) and `copy_ms` (+0.3 ms) are slower on the
same save, like its models and water stages (15.2): a general slowdown of the arm that draws more frames a second
`[I: open, 5538 names it]`.

### 16.3 Cut `[I: counterfactual from the per-present times, laptop]`

Frame gains under exact lockstep (`gain_*` columns: mean max(S, E) - mean max(S - removed wake, E)), where a prepare x
ms shorter removes at most x ms of each present's wake:

| frame gain, ms | Large h1 | Large main | huge h1 | huge h0 |
|---|---|---|---|---|
| the wake gone (the tap pass off the camera's path) | **1.83** | **1.79** | 0.37 | 0.46 |
| the prepare 1 / 2 / 3 ms shorter | 0.77 / 1.19 / 1.44 | 0.75 / 1.18 / 1.42 | 0.18 / 0.25 / 0.28 | 0.22 / 0.31 / 0.36 |

**The cut: the models tap's accept off the render thread's prepare**, in two steps:

1. **Split line first (counters only)**: the poll split by part and the layer's accepts by caller (the poll against
   `ModelsScene::beginFrame`) and by phase (readTap / resolve / resolveCpu / sets), plus the tap's instance count. The
   code exists: 5226's step-1 commit `18036e2c2` (reverted on its branch, still in the history; it touches
   `server/src/render/landmarks/srv_model_layer_c5r.cpp`, `srv_models_scene.{h,cpp}`, `srv_render_host.cpp`,
   `srv_render_scene.{h,cpp}`, the models tests). It fits **5538's** touches (`server/src/render/landmarks/` counters, one
   laptop pair): folded into 5538 it costs about 2 h more and confirms (a) the instance count against `copy_ms` on both
   saves, (b) whether the models stage of the drawn pass (5538's subject, 1.9-3.0 ms) holds a second accept of the paired
   older tap (`pair older` is every frame in these logs; 11.3's open point).
2. **Then the cut, by the numbers**: (a) the copy and validator on a worker started at the tap, joined where the drawn
   pass first needs the accepted image (the models stage, about 8-14 ms into the pass by 15.2's stages; the poll's dirty flag from
   "a new tap was seen", which is cheap), the pairing unchanged (P13: the layer takes a finished scene only): **gain up
   to the whole wake, about 1.8 ms a moving frame on the Large save, 0.4-0.5 on the huge save**; size about 8-12 h with
   tests; it puts a thread hand-over into the models layer, so the Architect first (frame-jobs R5: a worker that is
   free while the units job is short, 15.3 cut 1, or its own), then a laptop A/B on both saves. Or (b) a cheaper accept
   (the resolve kept across taps for unchanged instances): 1.2 ms on the Large save at -2 ms, 4-8 h, inside the layer,
   if step 1 shows resolve is the bulk. Touches: `server/src/render/landmarks/srv_model_tap.{h,cpp}`,
   `srv_models_scene.{h,cpp}`, `srv_model_layer_c5r.cpp`, `server/src/render/srv_render_scene.cpp` (`Scene::poll`);
   no claimed ticket holds them (checked 2026-12-12: 5538 is blocked on 5536 and holds the landmarks counters only; 0042
   holds the models library's readers, not the layer). It ranks with 15.3's cut 2 on the Large save and below it on the
   huge one; after 5531 the Large save's S shrinks by the join wait but the wake stays (it lies before the pass).

### 16.4 Not verified

- Every gain is counterfactual; no cut is built. A worker accept competes with the units' job for the laptop's four
  cores (the begin ran 1.9 times slower on the worker than inline, route note 4).
- The tap's instance count on either save (not logged); the tap pass's own stages for passes under 8 ms (only the
  per-second means); the 40 % of presents whose previous drawn pass was logged stand for all.
- Why h0's prepare is slower than h1's on the same save.

### 16.5 Commands

```
python -I -X utf8 perf/evidence/0686/c2d/wake5539.py D:/c5-64bit-evidence/0686/c1/L/20261212-* --arms h1,main --tsv perf/evidence/0686/c2d/tables/wake-large.tsv
python -I -X utf8 perf/evidence/0686/c2d/wake5539.py D:/c5-64bit-evidence/0686/c1/H/20261212-* --arms h1,h0 --tsv perf/evidence/0686/c2d/tables/wake-huge.tsv
python -I -X utf8 perf/evidence/0686/c2d/splits5539.py D:/c5-64bit-evidence/0686/c1/L/20261212-* D:/c5-64bit-evidence/0686/c1/H/20261212-* --arms h1,main,h0 > perf/evidence/0686/c2d/tables/splits.tsv
# stdlib only (python -I); about 1 min a save of 6 jobs on the workstation
```

## 17. Two config-only checks on main with 5531: record ahead off, and half the bake budget (ticket 5536, epic 0686 C2a, 2026-12-12)

Written 2026-12-12 by w5-0686 (account B, branch `task-5536-config-checks`). The cheap checks (a) and (c) of 15.3, run on
main after 5531 (the FixUnitPlacement cache), on the huge save, laptop. No default changed, no source change. Evidence:
`perf/evidence/0686/c2a/` (`job5536.py`, `test_job5536.py`, `series5536.sh`, `grays5536.py`, `tables/`).

### 17.1 The keys and their defaults `[C]`

- `render_record_ahead`: `auto` (-1) when absent (`server/src/render/srv_render_host.h:99`, parsed at
  `srv_render_host.cpp:4139`); `Scene::init` turns it on when the device has driver command lists and the frame jobs have
  a worker (`srv_render_scene.cpp`, the block that logs `record ahead: ...`). On the laptop it resolves to on (server
  line `record ahead: on ... (render_record_ahead=auto ...)`), so arm m records the terrain, the arc to the trees and the
  draw stage's end on a deferred context while the units' job runs (15.1).
- `render_bake_budget_ms`: **4.0 ms** (`HostConfig::bakeBudgetMs`, `server/src/render/srv_render_host.h:75`, "CPU per
  beforeDraw / idle call"; the residency's own default `srv_residency_source.h:135`; range 0-1000 at
  `srv_render_host.cpp:4083`). Half = 2 ms.

### 17.2 Method `[C: the scripts]` and the series `[L]`

Section 14.2's job (job5522: 90 s still, 16 auto unit cycles each an auto pan and a drag of the same vector, one far
jump), laptop copy `tb1-551` (VP 5.5.1, EXE 4390913), 1920 x 1080, vsync off, quick modes on, TEST ONLY
`render_pass_long_ms=8`, lockstep CSV. Save C5522-HUGE_0350 = VP55-HUGE_0350-B (`87fbdfec...`, turn 350). Every arm is
the installed 0.1b8h1 (installer `79552f28...`) with main's build laid by hash (the m set, `mset.txt` `500502c4...`:
server built 2026-12-12 18:5x from main fa28f805a, which equals 35448e208 for server/, render/, shell/, proxy/ and deps/,
release, DLL lock 623567bc1 from a copy of a release-pgo deps folder; VP64Server.exe `10daf06e...`, proxy `78a4e575...`,
x64 DLL `1ac8d8a8...`):
- **m** (folder main): as laid; **r** (ra0): m + `render_record_ahead=0`; **b** (bb2): m + `render_bake_budget_ms=2`.

The two keys go into the job's own `server_cfg_extra.cfg` beside `render_pass_long_ms=8`, named in the laptop copy's
vpproxy.ini and put back by hash after each launch (`vpproxy_ini_back_equal` true in all 24 launches). The server took
them: `record ahead: off ... (render_record_ahead=0` in every r launch, `residency: ... budget 2.0 ms` in every b launch
(m and r: 4.0) (`grays5536.py`'s last columns).

Jobs `20261212-190031-58a8` .. `20261212-220412-88ca`, 19:01-22:30 EST on TB_GRANT 5536-L1 (MC-B #42224), all at
131e38a55 (the job runs the submitting HEAD), orders mrb rbm bmr mbr brm rmb, then the re-runs mbr brm; every job rc 0,
the DLL, the m set and vpproxy.ini back by hash, `disturbed_by` empty, about 25 min a job. Foreign cores 0.343, 0.342,
0.349, **0.383**, **0.368**, 0.340, **0.359**, 0.341 (MsMpEng 224-272 cpu-s, audiodg 89-93, svchost 48-51). Count rule:
the MC's ruling #42424 counts this series under 0.40 (as 5531), so all **8 jobs count, n = 8 launches an arm**; the 0.35
subset (jobs 1, 2, 3, 6, 8; n = 5) is reported beside it. Job 6's `outside_is_own=False` is the testbed's known pid miss
(its own main-arm EXE, pid 5984, a reused number, named in that arm's `shell_composite.log`; #42392).

### 17.3 Results while the camera moves (per-launch means; arm - m with Welch 95 % and the job-paired interval) `[L]`

All 8 jobs (n = 8 an arm):

| measure | m (main) | r (record ahead off) | b (bake budget 2 ms) | r - m | b - m |
|---|---|---|---|---|---|
| F1 EXE frame mean, ms | 17.16 (sd 0.32, 16.58-17.63) | 17.31 (sd 0.33) | 17.10 (sd 0.30) | +0.15 [-0.20, +0.49]; paired [-0.26, +0.55]; mdd 0.49 | -0.06 [-0.39, +0.27]; paired [-0.42, +0.30]; mdd 0.47 |
| F1 p50 / p99, ms | 16.6 / 30.8 | 16.9 / 31.3 | 16.5 / 31.3 | +0.25 / +0.50, n.s. | -0.13 / +0.50, n.s. |
| F2 world update 1 % low, fps | 26.50 (sd 3.98) | 26.85 | 27.74 | +0.35 [-3.56, +4.26] | +1.25 [-3.13, +5.62] |
| F2 0.1 % low, fps | 17.2 | 18.7 | 20.8 | +1.6 [-8.0, +11.1] | +3.6 [-5.5, +12.7] |
| F2 world updates a second | 59.4 | 58.9 | 59.6 | -0.49 [-1.69, +0.71] | +0.19 [-0.98, +1.37] |
| F3 freezes over 50 ms | 0 | 0 | 0 | | |
| F3 world intervals over 50 ms a minute | 1.79 | 2.19 | 1.80 | +0.40 [-2.16, +2.96] | +0.01 [-2.59, +2.62] |
| F4 world age p50 / p99, ms | 13.55 / 26.2 | 13.04 / 26.5 | 13.52 / 26.7 | p50 **-0.52 [-0.80, -0.24]** | n.s. |
| F5 exact share | 1.000 | 1.000 | 1.000 | | |
| F6 private MB max, EXE / server | 1472 / 2937 | 1466 / 2928 | 1471 / 2944 | | |
| **S** (server ready - publish), ms | 13.05 | 12.57 | 12.99 | **-0.48 [-0.77, -0.20]**; paired [-0.82, -0.15] | -0.07 [-0.35, +0.22] |
| E (the EXE beside), ms | 8.99 | 8.75 | 8.97 | -0.24 [-0.47, -0.01] | -0.02 |
| lockstep wait, ms | 4.18 | 3.98 | 4.10 | -0.20 [-0.38, -0.02] | -0.08 [-0.22, +0.06] |
| head / tail of the present, ms | 3.39 / 0.47 | 3.81 / 0.63 | 3.42 / 0.47 | **+0.42 [+0.27, +0.56] / +0.16 [+0.14, +0.19]** | +0.03 / -0.00 |
| stages (matched presents): terrain + draw + forest (the recording), ms | 4.40 | **3.72** | 4.46 | **-0.69 [-0.84, -0.53]** | +0.06 [-0.11, +0.23] |
| units (own work + join wait), ms | 0.54 (wait 0.08) | **0.92 (wait 0.50)** | 0.54 (0.09) | join wait **+0.42 [+0.38, +0.45]** | 0.00 |
| water / handover, ms | 0.89 / 0.60 | 0.79 / 0.49 | 0.91 / 0.58 | -0.10 / -0.12 | +0.02 / -0.03 |
| predraw moving (its move cost over still), ms | 3.66 (2.07) | 3.71 (2.04) | 3.77 (2.14) | +0.05 [-0.32, +0.41] | +0.10 [-0.24, +0.45] |
| models, ms | 3.01 | 3.00 | 2.92 | -0.01 | -0.09 [-0.26, +0.09] |

The 0.35 subset (jobs 1, 2, 3, 6, 8; n = 5): F1 m 17.08, r - m +0.16 [-0.42, +0.73], b - m -0.17 [-0.63, +0.30]; S r - m
-0.44 [-0.91, +0.02]; the recording -0.62 [-0.81, -0.44], join wait +0.43; head +0.40 [+0.18, +0.62]; F2 1 % low r - m
+0.39 [-5.59, +6.38], b - m +3.78 [-1.76, +9.33]; b's 0.1 % low +9.7 [-1.6, +21.1] (paired [+0.2, +19.3]) rests on m's
single long intervals (141-171 ms in jobs 1, 2 and 8: two `publish-to-ready`, one EXE-before-insertion,
`tables/an8-long.tsv`; none a freeze), not on b. **The conclusion is the same in both sets.**

**Gray tiles and bakes (D85/D86)** `[L]` (`tables/grays8.tsv`, 24 launches): gray frames, gray tile-frames and
gray-after-ahead **0 in every launch of every arm**; from the first pan on **0 bakes, 0 rebakes, 0 gray tile-frames and
0 stale frames in every launch**: the whole-map bake-ahead (radius -1, D89) ends 15-42 s before the first pan (m 31.1 s
on average, r 29.7, b 32.4). The bake-ahead takes the same time with half the budget (ahead_ms 97.2 / 98.9 / 97.1 s) in
11 % more idle slices (5579 -> 6197): it is bound elsewhere (the bake rate or the GPU `[I]`), not by the per-call budget.
Stale frames (all during the load) 27 / 29 / 30 a launch.

**Trend against the foreign load** (`tables/trend8.tsv`, per-job paired deltas, foreign 0.340-0.383; slope per 0.01
core with its 95 % interval): r - m frame -0.06 [-0.36, +0.24] ms (r = -0.21), 1 % low -0.29 [-3.63, +3.06]; b - m frame
+0.07 [-0.20, +0.34] (r = +0.24), 1 % low -1.97 [-5.50, +1.56] (r = -0.49). No slope differs from zero. Per job
(foreign: r - m frame / b - m frame, ms): 0.343: +1.10 / +0.36; 0.342: +0.12 / -0.08; 0.349: -0.56 / -0.16; 0.383:
-0.10 / -0.03; 0.368: +0.14 / +0.06; 0.340: +0.27 / +0.07; 0.359: +0.34 / +0.34; 0.341: -0.15 / -1.03.

### 17.4 Why the numbers moved, and why they did not `[C+L; I where marked]`

- **r: record ahead off saves server time that the frame does not keep.** Drawn at once, the three ahead lists cost
  0.69 ms less than recorded (4.40 -> 3.72 ms: recording is about 1.18 times the inline draw on this save, less than the
  1.5 of 0753's laptop measurement, 5.20.8), and their later execution goes (water -0.10, handover -0.12). But with the
  units job short after 5531, the recording was what kept the render thread busy while the job ran: drawn inline, the
  render thread reaches the units' join earlier and waits there (+0.42 ms). Net S -0.48 ms. The frame does not follow:
  the present's head and tail on the EXE's side grow by +0.42 and +0.16 ms and eat the saving (frame = head +
  max(E, S) + tail: about -0.45 + 0.58 = +0.13, measured +0.15). Why the EXE side grows is not read `[I]`: probably the
  driver's immediate-context work now runs in the render thread's submission while the EXE builds its own frame on the
  laptop's cores at the same time (with command lists the driver batches that work into one execute). The world age p50 falls 0.52 ms
  (the server's picture is ready sooner) without a faster frame.
- **b: the budget has nothing to limit while the camera moves.** It caps the bake CPU per `beforeDraw` / idle call;
  every launch finished the whole-map bake-ahead before the pans, and no bake ran in any pan window, so halving it
  changes neither the predraw (+0.10 ms, n.s.) nor the frame (-0.06 ms, n.s.). So the predraw's move cost (2.0-2.1 ms
  over its still level, 15.3 cut 2) is **not bake work**: it is the visible set and the copies per camera, the target of
  cut 2's split line.

### 17.5 Recommendation per key (no default changed here)

- **`render_record_ahead`: keep `auto`.** Off is not faster on the huge save after 5531 (frame +0.15 [-0.20, +0.49] ms;
  S -0.48 ms, paid back on the EXE's side). For the Architect's design 3 (record on the worker,
  `research/07-architecture-decisions/architect-2026-12-12-record-on-worker.md` 7): **r did not beat m**, so the baseline
  that design 3's A/B has to beat stays today's default (m). The predicted gain of off, "about 1 ms" `[I]`, is not there in
  the frame, and its S-side part is 0.48 ms. Arm r is still a useful third arm for that A/B: it shows where the
  recording's time goes (into the join wait). No .ini change is needed for a kept default (D255).
- **`render_bake_budget_ms`: drop it from the levers (keep 4.0).** It does not touch the moving frame with the whole-map
  bake-ahead, and halving it does not slow the bake-ahead. Worth a look only for a bake radius under the whole map
  (D89's default is -1), where bakes happen while the camera moves.

### 17.6 Not verified

- Why the EXE's head and tail grow with record ahead off (17.4's first point is an inference).
- The Large save (its units job still differs after 5531, so the recording's share differs) and oldpc.
- A bake radius under the whole map, where `render_bake_budget_ms` binds while moving.
- The pass stages come from the `pass long:` lines (passes over 8 ms, at most 20 a second): 33-34 % of the moving
  presents are matched in each arm.

### 17.7 Commands

The runbook entry "A server config key as an arm of that job, on main's m set" (section 3); here:
```
python -I -X utf8 server/build_server.py --src C:/c5-64bit-work/0686/w5/src-623567bc1 --deps C:/c5-64bit-work/0686/w5/deps-623567bc1 --config release --offline --out C:/c5-64bit-work/0686/w5/srv-m
BUILD=C:/c5-64bit-work/0686/w5/srv-m SRC=C:/c5-64bit-work/0686/w5/src-623567bc1 OUT=C:/c5-64bit-work/0686/w5/mset bash perf/evidence/0686/c1/mset5522.sh
TB_GRANT=42224 N0=0 ORDERS="mrb" OUT=F:/c5-64bit-work/0686/w5/S SAVE=C5522-HUGE_0350 SAVEFILE=<copy> INSTALLER=<0.1b8h1 VP 5.5.1> MSET=C:/c5-64bit-work/0686/w5/mset/m bash perf/evidence/0686/c2a/series5536.sh   # then N0=1 ORDERS="rbm bmr mbr brm rmb", then N0=6 ORDERS="mbr brm"
python -X utf8 perf/evidence/0686/c1/an5522.py F:/c5-64bit-work/0686/w5/S/20261212-* --arms main,ra0,bb2 --base main --tsv tables/an8.tsv --long-tsv tables/an8-long.tsv --json <F>
python -X utf8 perf/evidence/0686/c2/split5532.py F:/c5-64bit-work/0686/w5/S/20261212-* --arms main,ra0,bb2 --base main --tsv tables/split8.tsv
python -I -X utf8 perf/evidence/0686/5531/trend5531.py --an <an json> --jobs F:/c5-64bit-work/0686/w5/S/20261212-* --pairs ra0-main,bb2-main --tsv tables/trend8.tsv
python -I -X utf8 perf/evidence/0686/c2a/grays5536.py F:/c5-64bit-work/0686/w5/S/20261212-* --tsv tables/grays8.tsv
sh perf/evidence/0686/c1/jobstsv5522.sh F:/c5-64bit-work/0686/w5/S tables/jobs-status.tsv
# the 0.35 subset: the same an5522 and split5532 lines over jobs 1, 2, 3, 6, 8 -> tables/an5-q035.*, tables/split5-q035.*
```

## 18. The model store indexed by ground cell: the drawn pass's store commit and kept selection visit only their boxes' cells (ticket 5555, epic 0686 C2e, 2026-12-13)

Written 2026-12-13 by w10-0686 (account B, branch `task-5555-store-index`), the cut 19.6 named. Evidence and scripts:
`perf/evidence/0686/c2e/`. Status of each part is marked; parts not yet run say so.

### 18.1 The change `[C]`

`CulledKeep` (`server/src/render/landmarks/srv_models_scene.h`), the model store of both passes, keeps a grid index of
its entries beside its map:
- **Cells.** An entry sits in the cell (floor(x / 256), floor(y / 256)) of its origin's world x, y (256 units = 4 hex
  columns of 64). An origin that is not finite or lies beyond 1e8 units goes to a far list, which every walk visits. No
  wrap folding: an origin is indexed where it lies.
- **Kept on every change.** Insert (a new sighting), move (a sighting whose origin changed cell, also into or out of
  the far list), and every erase: R3's removals, 0709's age bound, the memory bound's evictions, a load's step back and
  `clear`. The cells hold pointers to the map's nodes, which a rehash keeps; a copy or a move of the store rebuilds the
  index.
- **R3's absence walk** (`commit`) visits only the cells of the tap's rebuilt box widened by culledBy (0), with its wrap
  copies at -W and +W (`ft.wrapPeriod`, as `GroundBoxOutside` tests them), and of the tap's exact boxes (no wrap copies,
  as `ExactBoxOutside`), plus the far list. An entry R3 counts lies inside one of those by its rule, so no other entry
  can count. The removals are made after the walk (the walk's lists stay valid).
- **The selection** (`select`, called once a pass by the layer's `buildKept`) visits only the cells of camera P's box
  widened by `lead` (64), with its wrap copies, plus the far list: every rule (a)-(g) asks (e), inside that box.
- **The rules are unchanged.** Each walk's boxes are widened by their rule's margin plus 1 world unit for rounding, and
  each rule is still tested on every entry visited, word for word. So the entries chosen, R3's counts and removals, and
  the memory bound's choice are those of the full walk. A cell held by two boxes (overlapping wrap copies) is visited
  once.
- **Probe or scan.** A walk probes its boxes' cells one by one; when they outnumber the store's non-empty cells (a far
  zoom), it scans the non-empty cells and takes those inside a box. A box not finite or beyond 1e8 walks every cell.
- **`KeepStats::candidates`** now counts the candidates inside camera P's box + lead (it was counted before test (e),
  over every entry). It is printed nowhere; two unit cases read it, and both still hold.
- **`KeepOptions::index`** (default true) switches the index off for the unit tests' reference walk. It is no
  configuration key: the entries chosen are the same either way.
- **Counters (log only).** The `models store:` line ends with `index cells= commit_walks= commit_visited= commit_of=
  select_walks= select_visited= select_of= full=` for the scene store: its non-empty cells, R3's walks and the
  selections, the entries they visited against the entries a full walk would have visited, and the walks over every
  cell (`srv_models_scene.cpp` storeLine; `LayerDrawStats::index*` from `srv_model_layer_c5r.cpp`).

### 18.2 Tests `[L]` (2026-12-13, branch head 56a09ac13, clang-cl release; outputs in `perf/evidence/0686/c2e/`)

Results: plain build 44 passed (`tests-56a09ac13.txt`); ASan build 43 of 44, the three new cases and every store and
keep case pass with no ASan report; the one failure, `scene_full_path` (`block.word == 0` after 30 loops), is a timing
flake that main's own ASan build shows too (six interleaved runs each: main 4 pass, the branch 4 pass). Failing first:
(1) main 10c40c492's sources with the branch's test file fail to compile on the index API (`cellOfEntry`, `cellCount`,
`farCount`, `indexConsistent`: `failing-first-main.txt`); (2) the branch with `KeepOptions::index` defaulting to false
(the full walk) fails `store_index_visits` (8192 of 8192 entries visited where the rule says 560) and the visit checks
of `store_index_equal`, while its equality checks hold (`failing-first-index-off.txt`). In `store_index_equal` the index
visits 33,436 of 95,740 entries in the selections and 28,539 of 86,500 in R3's walks over the scripted taps (3,000
instances spread over the whole map; on a real save the share is far lower, 18.3).

`server/tests/render/cities/models_test.cpp`, three new cases (also in `test_models.py`):
- `store_index_cells`: inserted, moved (cell to cell, far list to cell, cell to far list) and erased (R3, the age bound,
  the memory bound, a load's step back, clear) entries sit in the right cell or the far list; `indexConsistent()` checks
  every list's slots against its entries; a copy and a move rebuild the index and select the same.
- `store_index_equal`: a scripted tap sequence (3,000 instances over a wrapped map, W 8192, some origins beyond 0..W; 240
  taps panning right across the wrap seam and back; cut taps, exact-box taps, still frames, instances removed from the
  world and moved) on two stores, index on and off, for the store, the store with a small memory bound and 0709's keep:
  on every frame the same entries (id, payload, absent), the same KeepStats, the same R3 removals and evictions; and the
  sequence exercises the rules (re-entries, absents, cut taps, entries chosen across the seam, removals, evictions).
- `store_index_visits`: the visit counter: a selection visits exactly the entries in the cells of camera P's box + 65
  and its wrap copies (the test's own statement of the rule), across the seam too; R3's walk those of the tap's box + 1
  and of its exact box; the far list on every walk; the full walk every entry.

### 18.3 The laptop A/B `[L]` (2026-12-13)

**Series.** Laptop tb1-551 under TB_GRANT 5555-L1 (#42934), job5555.py = job5522 plus arm `i` (the branch's set laid
from its own folder), `series5555.sh`; 0.1b8h1 for VP 5.5.1 (`79552f28...`) installed and removed per launch, one of
two sets laid over it, both servers built by `build_server.py --config release` against one deps copy (x64 DLL 623567bc1
release-pgo; no build_all at the 4035ac846 lock existed), so the arms differ only in `VP64Server.exe`, the proxy and the
helper: arm **m** = merge base 10c40c492 (mset.txt `2bb71531...`), arm **i** = the branch 56a09ac13 (`a3051808...`)
(hashes: `perf/evidence/0686/c2e/sets5555.txt`). 5522's arguments (16 auto pans, 16 drags, the far jump a launch,
`render_pass_long_ms=8` TEST ONLY). Interleaved, one job of two launches at a time, orders mi im mi im mi im, n = 6 a
save, about 18.5 min a job on the huge save. Saves by hash: `W10-5555-HUGE_0350` `87fbdfec...` (= C5522-HUGE_0350) and
`W10-5555-LARGE-T200` `699e9bde...` (= C5522-LARGE-T200). Count rule: every job exit 0, foreign cores under 0.40,
`disturbed_by` empty, the DLL back by hash, the sets back (`tables/jobcheck-*.txt`).

**Huge save, 6 jobs** (16:00-17:51; foreign cores 0.336-0.386, all six counted; the 0.35 subset is jobs 1-2 only).
Per-launch means while the camera moves, i - m with Welch 95 % and the job-paired interval (`tables/*-huge.tsv`):

| measure | m (main) | i (index) | i - m |
|---|---|---|---|
| models stage (split5538 moving), ms | 2.875 (sd 0.171) | **1.072** (sd 0.041) | **-1.80 [-1.99, -1.62]**; paired [-1.96, -1.65] |
| of which the store's commit, ms | 1.489 | 0.416 | **-1.07 [-1.18, -0.97]** |
| of which the kept selection, ms | 0.828 | 0.046 | **-0.78 [-0.87, -0.70]** |
| models stage still, ms | 3.140 | 1.880 | -1.26 [-1.43, -1.09] |
| **S** (server ready - publish), ms | 13.07 | **11.66** | **-1.42 [-1.83, -1.00]**; paired [-1.81, -1.02] |
| lockstep wait, ms | 4.25 | 2.50 | -1.75 [-2.02, -1.49] |
| E (the EXE beside), ms / head of the present | 8.92 / 3.41 | 9.37 / 3.86 | +0.45 [+0.20, +0.71] / +0.45 [+0.36, +0.53] |
| **F1 EXE frame mean**, ms | 17.21 (16.71-17.78) | **16.34** (15.82-16.74) | **-0.86 [-1.36, -0.37]**; paired [-1.23, -0.50]; mdd 0.69 |
| F1 p50 / p99, ms | 16.5 / 31.2 | 15.8 / 30.2 | -0.67 [-1.30, -0.04] / -1.0 n.s. |
| F2 world update 1 % low / 0.1 % low, fps | 27.0 / 18.7 | 29.4 / 23.6 | +2.4 [-1.8, +6.5] / +4.9 [-2.6, +12.4], n.s. |
| F2 world updates a second | 59.3 | 62.3 | **+3.0 [+1.3, +4.7]** |
| F3 freezes over 50 ms / world intervals over 50 ms a minute | 0 / 1.93 | 0 / 0.95 | 0 / -0.98 n.s. |
| F4 world age p50 / p99, ms | 13.56 / 27.3 | 12.26 / 25.5 | **-1.30 [-1.71, -0.89]** / -1.8 n.s. |
| F5 exact share | 1.000 | 1.000 | |
| F6 private MB max, EXE / server | 1470 / 2957 | 1473 / 2938 | +3 / -18, n.s. |
| auto pans only: F1 mean, ms | 17.67 | 16.81 | -0.86 [-1.51, -0.21] |

The 0.35 subset (jobs 1-2, n = 2 an arm, grade B): F1 mean m 16.86, i 16.04 (-0.82), the same as the whole series. The
frame difference does not trend with the jobs' foreign load (trend5531: r = -0.02, slope per 0.01 core -0.003
[-0.26, +0.25] ms; `tables/trend-huge.tsv`). Grade A for the huge save (6 interleaved jobs an arm, quiet, counted).

**Large save, 6 jobs** (17:52-19:11 and 19:46-20:24; foreign cores 0.350-0.372, all six counted, none under 0.35).
The owner began to play at 19:20 (MC #43127): job 5 as first submitted (`20261213-191245-1e11`) was cancelled in its
first launch and is not counted (the repair after it: runbook, the testbed-cancel trap); after the MC's lift (#43170)
jobs 5 and 6 ran in the same orders (mi, im). **n = 6 an arm, grade A.**

| measure | m (main) | i (index) | i - m |
|---|---|---|---|
| models stage (split5538 moving), ms | 2.947 (sd 0.095) | **2.120** (sd 0.051) | **-0.83 [-0.93, -0.72]**; paired [-0.90, -0.76] |
| of which the store's commit / the kept selection, ms | 1.141 / 0.533 | 0.665 / 0.114 | **-0.48 [-0.53, -0.43] / -0.42 [-0.44, -0.39]** |
| models stage still, ms | 2.754 | 2.337 | -0.42 [-0.53, -0.31] |
| **S**, ms | 15.72 | **14.99** | **-0.73 [-1.18, -0.28]**; paired [-1.21, -0.25] |
| lockstep wait, ms / E | 2.95 / 12.95 | 2.29 / 13.03 | -0.66 [-1.05, -0.27] / +0.08 n.s. |
| **F1 EXE frame mean**, ms | 20.48 (19.99-20.97) | **20.01** (19.64-20.56) | **-0.47 [-0.94, +0.00]**; paired **[-0.89, -0.05]**; mdd 0.66 |
| F1 p50 / p99, ms | 19.3 / 34.0 | 19.0 / 32.7 | -0.3 / -1.3, n.s. |
| F2 world update 1 % low / 0.1 % low, fps | 20.9 / 7.2 | 20.9 / 7.6 | -0.0 / +0.4, n.s. |
| F2 world updates a second | 49.9 | 51.1 | +1.2 [-0.0, +2.3]; paired [+0.1, +2.2] |
| F3 freezes over 50 ms / world intervals over 50 ms a minute | 0 / 3.12 | 0 / 4.86 | 0 / +1.7 [-0.4, +3.9] n.s. |
| F4 world age p50 / p99, ms | 16.15 / 28.7 | 15.62 / 27.7 | **-0.54 [-0.89, -0.19]** / -0.9 n.s. |
| F5 exact share | 1.000 | 1.000 | |
| F6 private MB max, EXE / server | 1509 / 2416 | 1518 / 2421 | +10 / +5, n.s. |
| auto pans only: F1 mean, ms | 21.21 | 20.68 | -0.53 [-1.44, +0.38] n.s. |

On the Large save the stage gain is about half the huge save's (the store holds about 4,600 entries, half the huge
save's, and the walks visit 24 % of them: 94 cells), and the frame is bound by the units stage and the EXE (E 13 ms,
units 4.3 ms, 5532/5539), so S falls by 0.73 ms and the frame by 0.47 ms (job-paired interval clear of zero, Welch's
just touching it). The F3 world intervals over 50 ms a minute (+1.7, n.s.) and the 1 % low (whose job difference trends
with the jobs' foreign load, trend5531 r = -0.86) are the only measures that moved the wrong way, neither significant;
no freeze in either arm. The index's memory is under 0.3 MB `[C: sizes]` (4,651 entries carry 16 more bytes each and 94
cell lists hold one pointer an entry); the server's +5 MB is n.s. (after 4 jobs it read +26 [+3, +48]: noise).

**The index's own counters** (`tables/sum5555-huge.tsv`, `tables/sum5555-large.tsv`: the last `models store:` line of
each i launch): huge 187-194 non-empty cells, about 20,500-21,600 commit walks and as many selections a launch, each
visiting 9.2-10.1 % of the entries a full walk would have visited; Large 93-94 cells, about 18,200-18,900 walks, 24 %;
both saves 0 walks over every cell.

### 18.4 Why the numbers moved `[C+L; I where marked]`

- **The cost that moved is the two walks.** On the huge save the store holds about 9,000 entries at the end of a launch
  (`keep_entries=9058` on m's `models:` line), and on main both R3's absence walk and the selection ran over every one
  of them on every drawn pass, each entry paying a hash-map step and a box test. With the index each walk visits about
  a tenth of them (18.3's counters): the selection's part fell from 0.83 to 0.05 ms and the commit's from 1.49 to
  0.42 ms. What stays in the commit is the per-sighting work, which the index does not touch: one map lookup and
  update per tap instance (about 950 a tap here) and the cell bookkeeping of new and moved entries `[I: from the code;
  no part counter splits it]`. The still frames' commit stays higher (0.93 ms) because a still tap is a full tap of the
  view with more sightings to fold in `[I]`.
- **From the stage to S.** The models stage runs on the server's render thread in the drawn pass, so its 1.80 ms come
  off the pass; S fell by 1.42 ms, not the whole 1.80, because the other stages grew a little with the faster pass
  (draw +0.17, units +0.04, render +0.04: the GPU and the EXE now overlap more of the pass `[I]`).
- **From S to the frame.** The EXE's frame is the larger of its own work and the server's: the wait in lockstep fell
  by 1.75 ms and S/E from 0.94 to 0.81, so in more frames the EXE beside (E 9.4 ms, its head +0.45 ms) sets the pace.
  The frame mean fell by 0.86 ms, the frame p50 by 0.67, the world age by 1.30, and the world updates a second rose
  by 3.0. Ticket 5555's projection (1.2-1.6 ms off the huge frame, `[I]`) assumed the whole S gain reaches the frame;
  the EXE's own share now bounds it. On the Large save (projection "up to 1 ms") the stage gain is 0.83 ms, S 0.73 ms
  and the frame 0.47 ms: there the units stage and the EXE set the pace (18.3).
- **The picture is the same.** The index changes which entries are visited, never the rule applied to each, and
  `store_index_equal` checks the same output on every frame of the scripted sequence (18.2); F5 exact share stays
  1.000. No configuration key is added (D255: no change in the picture or in the memory, server F6 -18 MB n.s.).

### 18.5 Rule A `[L]` (2026-12-13 20:17-21:15, RULE A START #43194 under the MC's GO #42920)

Branch at c3d8759aa (code 1d061702c = 56a09ac13 merged with main 72e5b407c), `perf/evidence/0686/c2e/rulea5555.sh`
(run_all's four suites, the checked C: library copy, the 4390913 copy): render-host 353 passed / 1 failed / 0 skipped,
scenebundle-programs PASS 5, scenebundle-py PASS 42, offline-equals-live PASS 18 (17 bundles and the case); run_all
exit 1 for the one render-host case, `test_bake_fit.py::test_fit_cuts_the_slice_to_the_camera_gap` (9 yields against 13
idle slices, the bound is under half: a timing bound on the terrain residency's idle bakes, code the index does not
touch). In the same slot (`rulea5555b.sh`): that case alone three times on the run's own build, 3 x PASS; and
offline-equals-live for GARRISON, GARRISON2, FOG_0008 and HUGE_0350 with `C5_P1_TOLERANCE=0:0`, 4 passed (byte-equal).
W11's rule A of the same evening (#43190) failed another `test_bake_fit` case the same way. Outputs:
`perf/evidence/0686/c2e/rulea5555.txt`.

### 18.6 Not verified

- The arms carry the x64 DLL of the release-pgo build_all 623567bc1, not of the 4035ac846 lock (no build_all at that
  lock existed on 2026-12-13); both arms carry the same one, so the difference is the server's alone.
- Only the drawn pass's walks are measured; a far zoom (a selection box with more cells than the store has non-empty
  cells, so the walk scans) is covered by the unit tests only, not by the laptop's camera moves.
- Stock is not an arm of this series; the stock frame on these saves is in 14.
- The still frames' remaining commit cost (0.93 ms on the huge save) is not split further (18.4).

### 18.7 Commands

The build GAP, the two sets and the laptop series: runbook "A server change against main as two laid sets in one
laptop job" (beside 5538's split line). Reading:
```
python -X utf8 perf/evidence/0686/c1/an5522.py <jobs> --arms main,index --base main --tsv F --json F
python -X utf8 perf/evidence/0686/c2/split5532.py <jobs> --arms main,index --base main --tsv F
python -X utf8 perf/evidence/0686/c2c/split5538.py <jobs> --arms main,index --base main --tsv F --json F
python -I -X utf8 perf/evidence/0686/c2e/sum5555.py --split <split5538 json> --jobs <jobs> --tsv F     # --self-test
python -I -X utf8 perf/evidence/0686/5531/trend5531.py --an <an5522 json> --jobs <jobs> --pairs index-main --tsv F
python -I perf/evidence/0686/c1/jobcheck5522.py <job>
```
(the first three without -I, as runbook says: OpenCV from the user site; under -I add the user site in a wrapper). Rule
A: `bash perf/evidence/0686/c2e/rulea5555.sh` in a RULE A place.

## 19. The models stage split by part while moving, the accepts by caller and phase, the tap's instance count (ticket 5538, epic 0686 C2c, 2026-12-12)

Written 2026-12-12 by w6-0686 (account B, branch `task-5538-models-split`). Counters and log lines only, no output change.
Server built at 0e33e3295: x64 DLL lock 623567bc1, release, against a copy of a release-pgo build_all. Laptop tb1-551
under TB_GRANT 5538-L1, 0.1b8h1 for VP 5.5.1 (79552f28...) with the branch's m set laid over it (mset.txt 4ad7ad90...).
Job 1 `20261212-223316-b4a0` was the huge pair: arm **n** = the branch with FixUnitPlacement on (its default), arm **n0**
= the same with `[Extras] FixUnitPlacement = 0`. Job 2 `20261212-225138-1e8f` was one Large launch of n. The job args
were 5522's (16 auto pans, 16 drags, the far jump, `render_pass_long_ms=8` TEST ONLY). One launch an arm, so the grade
is C. Evidence: `perf/evidence/0686/c2c/` (`split5538.py`, `tables/split-huge.tsv`, `tables/split-large.tsv`, the
failing-first outputs).

**Answer.**
- **The drawn pass's models stage holds no accept.** The put-backs and beginFrame's accepts are 0 over 20,666 (n huge),
  20,238 (n0 huge) and 18,804 (Large) drawn frames. The layer already holds the tap the frame pairs with. 5539's
  "second accept" does not exist, and 16.3's open point (b) is closed.
- **The stage is the layer's draw.** Of it, the **model store's commit and kept selection** take 2.47 of 3.04 ms
  moving on the huge save (9,272 entries) and 1.57 of 2.91 ms on the Large save (4,284 entries). The renderer's own
  draw calls take 0.48 ms (huge) and 1.15 ms (Large).
- **The split meets the 0.2 ms rule.** On every moving pass the two parts add up to the stage's mark within 0.2 ms;
  the largest gap is 0.08 ms.
- **The tap's instance count explains the Large save's dearer accept:** 849 instances a tap moving on the Large save
  against 421 on the huge save. 5539's `[I]` is now `[L]`.
- **The accept's resolve is not its bulk:** 17-18 % on both saves. This is 5555's gate; see 19.5.

### 19.1 The counters `[C]`

All are log-only. A part's time is the time between two `Qpc()` reads on the render thread; nothing outside the
counters changed.
- `ModelLayer::AcceptTimes` (5226 step 1, commit `18036e2c2`, cherry-picked unchanged). `C5rLayer::accept` is timed as
  readTap / resolve (with postClearance) / resolveCpu / rest. Rest holds the drawable filter, the bridges and wonders,
  checkMissed, the dropped keys, the held sets, drawsAtP's filter, the sightings, and the destruction of the frame and
  the scene.
- 5538 adds two stretches inside rest: `missed` (checkMissed) and `sight` (makeSightings and the pool sweep). It also
  adds the tap's draws, instances (every draw's instanceCount) and the instances of DROPPED draws.
- `ModelLayer::DrawTimes` per pass (new). `C5rLayer::draw` is timed as:
  - **commit**: the store's commit of the drawn tap's sightings and R3's absence walk over every stored entry, once
    per tap;
  - **kept**: buildKept, the store's selection at the frame camera;
  - **fill**: the frame inputs;
  - **cam**: applyFrameCamera;
  - **render**: the renderer's draw of the tap's records;
  - **keptdraw**: the kept instances' fill, camera and draw;
  - **lrest**: the stats and the early returns.
- The module (`srv_models_scene.cpp`):
  - beginFrame is timed whole (`begin`), with giveOwnership (`own`), the pairing and its wait (`pair`), the put-back
    (`put`, `puts`) and the accepts inside it;
  - drawScene and drawReflection are timed whole (`draw`, `refl`), with the layer's parts;
  - `module` = drawScene minus the layer's parts.
  All of this is kept per pass (reset with the polls split at each pass) and since the start.
- Lines:
  - `models split: frame= models_ms= qpc0= | begin= ... | draw= ... module= | other= | refl=` beside every `pass
    long:` line whose pass has a models stage, where other = the stage's mark minus begin minus draw;
  - the `models accepts:` 1 s line, now with missed, sight, draws, inst and dropped per caller, plus `| stage frames=
    ...` and `| refl n= ms= layer=`, all cumulative;
  - `polls split: ... | models: ...`, which gains missed, sight, draws, inst and dropped.
- Code: `server/src/render/landmarks/srv_models_scene.{h,cpp}`, `srv_model_layer_c5r.cpp`,
  `server/src/render/srv_render_scene.{h,cpp}` (`Scene::modelsFrameSplitText`, re-applied `resetPollSplit` and
  `modelsPollSplitText`), and `srv_render_host.cpp` (the `models split:` line).

### 19.2 Tests and rule A `[L, workstation, 2026-12-12]`

- `server/tests/render/cities/models_test.cpp`: the new case `scene_stage_split` (the pass's parts, its reset, no
  put-back on a frame of the held tap, the totals); `scene_accept_split` is extended (missed, sight, draws, inst,
  dropped per caller and in the polls split).
- Failing-first, with the commit before (the 18036e2c2-only module) in the work tree: `scene_stage_split` gave 15 FAIL
  lines and `scene_accept_split` 6, exit 1 (`failing-first-*.txt`).
- On the branch: `test_models.py` 41 passed, exit 0.
- `build_server.py` OK in 131 s (repo_commit 0e33e3295, dirty 0).
- Rule A, RULE A slot #42408-#42492, run_all on 41e0a9e8e (the same server, render, shell and proxy sources as
  0e33e3295), 21:52-22:52 EST: **exit 1**.
  - render-host 351 passed / **2 failed**, both in `test_bake_fit.py`:
    - `test_fit_cuts_the_slice_to_the_camera_gap`: yields 14 against a bound under 0.5 x 14 slices;
    - `test_post_load_fit_default_fits_the_bake_ahead_at_rest`: yields 10 against a bound under 0.75 x 13 slices.
  - scenebundle-programs 5/0; scenebundle-py 42/0; offline-equals-live 18/0 (the 17 library bundles byte-equal at the
    table default).
  - The two failures are the residency's camera-timing cases (stand-in rig, Python cameras), the load-sensitive class
    of ticket 0839. This branch does not touch the residency.
  - Reruns alone in the slot on the same rt build: the file 10 passed / 1 failed (the post-load case, yields 10 against
    a bound of 9.75); that case alone passed (11 of 15); the file again 11/11, exit 0.
  - Rule A is therefore exit 1 with two load-sensitive failures that passed on the reruns. It is not a clean pass; the
    MC judges it at the merge.

### 19.3 The split while moving, per logged pass (means of the moving passes; still = 20 s to 2 s before the first pan) `[L]`

| ms per drawn frame | huge n | huge n0 (key off) | n0 - n (Welch over passes, grade C) | Large n |
|---|---|---|---|---|
| passes matched (moving / still) | 411 / 323 | 379 / 326 | | 494 / - |
| **models stage (both marks)** | **3.04** | **3.15** | +0.11 [-0.17, +0.39] | **2.91** |
| begin (beginFrame) | 0.011 | 0.005 | | 0.005 |
| of it: own / pair / put | 0.006 / 0.001 / 0 | 0.002 / 0.000 / 0 | | 0.003 / 0.002 / 0 |
| draw (drawScene) | 3.02 | 3.14 | +0.12 [-0.16, +0.39] | 2.90 |
| of it: **store commit** | **1.59** | 1.66 | +0.07 [-0.11, +0.25] | **1.08** |
| **store kept (buildKept)** | **0.87** | 0.95 | +0.07 [-0.05, +0.19] | **0.49** |
| render (the tap's draw calls) | 0.48 | 0.46 | -0.02 | 1.15 |
| cam / fill / keptdraw / lrest / module | 0.05 / 0.02 / 0.004 / 0.004 / 0.002 | 0.04 / 0.02 / 0.003 / 0.004 / 0.002 | | 0.11 / 0.04 / 0.02 / 0.004 / 0.002 |
| **other = stage - begin - draw** (mean abs / max abs / share within 0.2 ms) | 0.005 / 0.05 / 100 % | 0.005 / 0.05 / 100 % | | 0.004 / 0.08 / 100 % |
| refl (drawReflection, in the water's stage) | 0.52 | 0.45 | -0.07 [-0.13, -0.01] | 0.70 |
| still: stage / commit / kept | 3.20 / 1.75 / 0.74 | 3.19 / 1.71 / 0.72 | | 2.73 / 0.98 / 0.29 |
| model store entries (scene / reflection, at the end) | 9,272 / 461 | 9,261 / 394 | | 4,284 / 126 |

**The per-second cross-check, over all frames.** The cumulative `models accepts:` line was read over the moving
seconds (20, 22 and 30 seconds) and over the whole launch. The pass 1s models stage (mean x passes) per drawn frame
minus begin + draw per frame is +0.012 / +0.007 / +0.003 ms on the moving seconds and +0.006 / +0.006 / +0.005 ms over
the whole launch (huge n / n0 / Large). Per frame: huge n 2.97 against 2.96; Large 2.73 against 2.73. The split
therefore holds for every drawn frame, not only the logged long ones.

### 19.4 The accepts by caller and phase, and the instance count (per accepted tap) `[L]`

| per tap | huge n moving | huge n0 moving | huge n launch | Large n moving | Large n launch |
|---|---|---|---|---|---|
| accepts by caller: poll / beginFrame | 1,165 / 0 | 1,312 / 0 | 20,663 / 0 | 1,553 / 0 | 18,803 / 0 |
| accepts a second (moving) | 58.3 | 59.6 | 61.5 (launch) | 51.8 | 55.1 (launch) |
| **accept ms** | **1.70** | 1.29 | 1.88 | **2.60** | 2.68 |
| read (readTap) | 0.45 | 0.33 | 0.46 | 0.73 | 0.66 |
| **resolve** (with postClearance) | 0.29 (**17 %**) | 0.22 (17 %) | 0.31 (17 %) | 0.46 (**18 %**) | 0.47 (17 %) |
| resolveCpu | 0.03 | 0.03 | 0.03 | 0.06 | 0.06 |
| rest | 0.93 | 0.71 | 1.07 | 1.35 | 1.49 |
| of rest: missed / sight | 0.08 / 0.10 | 0.08 / 0.09 | 0.10 / 0.12 | 0.13 / 0.18 | 0.14 / 0.20 |
| **instances in the tap** (of them DROPPED, the server's) | **421** (418) | 395 (392) | 546 (541) | **849** (845) | 833 (826) |
| draws in the tap | 236 | 226 | 285 | 481 | 485 |
| long prepares (`polls split:` with a models part, prepare >= 4 ms): instances a tap / resolve ms a tap | 1,043 / 1.16 | 1,159 / 1.19 | | 1,153 / 1.40 | |

Read:
- The accept costs about 1.5 times as much on the Large save as on the huge save. The Large tap holds twice the
  instances (849 against 421 while moving). That is 5539's "why is the accept dearer" `[L]`.
- The long prepares are the taps with more instances (about 1,050-1,150).
- Rest is the bulk: 52-55 % of the accept, of it 0.75-1.05 ms outside missed and sight (the sets, the filters, the
  frame's and scene's destruction). Next comes read at 26-28 %.

### 19.5 h0's models stage over h1's (5522), and 5555's gate `[L for the facts; I where marked]`

**h0 against h1.**
- 5522 measured the models stage at 2.44 ms on h1 (0.1b8h1, FixUnitPlacement on, the units job's join wait 2.0 ms
  before the stage) and 2.97 ms on h0 (key off, wait 0.09 ms).
- On main's build both arms carry 5531's placement cache, so both have a short units job. There the stage is 3.04 (key
  on) and 3.15 ms (key off), with no difference [-0.17, +0.39]; every part lies within 0.1 ms.
- So both main arms sit at h0's level. **h1 was the fast arm, not h0 the slow one.** The difference does not come from
  the key's own work in the models stage, which equals in n and n0.
- What made h1's models stage 0.5-0.7 ms cheaper is **open** `[I]`. h1's stage started about 2 ms later in the pass,
  after the join wait. A likely cause is the laptop's four cores: the models stage of h0 and n overlaps the EXE's own
  frame work (E = 8.9 ms against a stage starting about 8.5 ms into S), and h1's starts after it.
- What would confirm it: per moving present, the models stage's cost against whether the EXE's insertion (`ins_qpc`)
  came before the stage began. That needs a build with h1's long units job and these counters, which no current build
  has.
- The water stage's +0.2 ms (15.2) is the same pattern. Here refl is 0.45 (n0) against 0.52 ms (n).

**5555's gate: not met.** 5555 needs "resolve is the bulk of the accept on the Large save". Resolve is 18 % (0.46 of
2.60 ms moving). Kept across taps, it can save at most about 0.4 ms an accept on the Large save. The accept's rest
(1.35 ms) and read (0.73 ms) are larger. For the MC: re-scope 5555 to the rest's sets and filters, or drop it.

### 19.6 The next cut `[I: counterfactual from 19.3]`

**The model store's per-frame walk** (store commit plus kept) is 2.47 ms of the drawn pass's 3.04 ms models stage on
the huge save and 1.57 of 2.91 ms on the Large save, while moving.
- How it works: commit walks every stored entry for R3's absences (9.3k on the huge save, `CulledKeep::commit` in
  `srv_models_scene.h`), and select walks them again for the frame camera (`buildKept`).
- Both need only the entries near the tap's box and the frame camera's ground box. A grid index of the entries by
  ground cell (kept by insert and erase) would visit only the cells inside those boxes, with the same entries chosen.
  The picture would be identical by construction: rule A plus the store's unit cases.
- Counterfactual gain: up to the walk's share of the entries outside the boxes, about 1.5-2 ms of the stage on the
  huge save and 1 ms on the Large one. Under lockstep that is about 1.2-1.6 ms of frame on huge h0 (15.2's gain curve)
  and up to 1 ms on the Large save after 5531.
- Size: 6-10 h with tests. Touches: `server/src/render/landmarks/srv_models_scene.h` (CulledKeep),
  `srv_model_layer_c5r.cpp` (buildKept), `server/tests/render/cities/models_test.cpp` (keep_rule, store_rule,
  scene_store_*), `test_models.py`.
- Claims checked 2026-12-12 23:05: 5555 (blocked) holds `srv_model_layer_c5r.cpp` and the models tests.
- It ranks with 15.3's cut 2 (the predraw's move cost, about 1.5 ms) on the huge save.
- An alternative is the commit off the drawn pass, in the tap pass's accept. It is not recommended: on the Large save
  the tap pass is on the camera's path (16).
- This corrects 15.3's cut 3 ("model-store.md's store costs about 0.7 ms at p90 of it"). The store is most of the
  stage: 2.5 ms a moving frame on the huge save (2026-12-12, `[L]`).
- `research/05-graphics-composition/model-store.md` line 13's indication (+0.7 ms at p90) is outside this ticket's
  touches, so it is left for its owner.

### 19.7 Not verified

- One launch an arm (grade C). The passes are pooled as samples, but they are not independent.
- The Large save ran with n only. Its 0.388 foreign cores count by MC #42424 (under 0.40) but are not in the 0.35
  subset; the huge job's 0.341 is.
- h1's cheaper models stage: its cause (19.5).
- The index cut's gain: no index was built or measured.
- The DrawTimes and AcceptTimes laps of the real layer are covered by the laptop run and the per-pass check (other
  within 0.2 ms), not by a unit test: `build_models_tests.py` links the stand-in layer only.

### 19.8 Commands

```
python -I tools/exebuild/gen_table.py --identity --old <4390913 DX11 EXE>          # and --new <26577625> --steam-build 26577625; table.json back by hash after the build
python -I perf/quietlock/quietlock.py run --who <t> --what "server build" -- python -I -X utf8 server/build_server.py --src <copy>/src-623567bc1 --deps <copy>/deps-623567bc1 --config release --offline --out <W>/srv
BUILD=<W>/srv SRC=<copy>/src-623567bc1 OUT=<W>/mset bash perf/evidence/0686/c1/mset5522.sh
TB_GRANT=<entry> ORDERS="ny" OUT=<F: folder>/H SAVE=C5522-HUGE_0350 SAVEFILE=<copy> INSTALLER=<0.1b8h1 VP 5.5.1> MSET=<W>/mset/m bash perf/evidence/0686/5531/series5531.sh   # then ORDERS="n" SAVE=C5522-LARGE-T200
python -I perf/evidence/0686/c1/jobcheck5522.py <job>                              # the count rule's fields
python -X utf8 perf/evidence/0686/c2c/split5538.py <huge job> --arms n,n0 --tsv perf/evidence/0686/c2c/tables/split-huge.tsv
python -X utf8 perf/evidence/0686/c2c/split5538.py <Large job> --arms n --tsv perf/evidence/0686/c2c/tables/split-large.tsv
python -I -X utf8 perf/evidence/0686/c2c/split5538.py --self-test
# tools/harness/native/bin is a build output: copy it into the worktree before series5531.sh (else exit 2 "missing")
```

## 20. The residency predraw split by part while moving (ticket 5537, epic 0686 C2b, 2026-12-13)

Written 2026-12-13 by w9-0686 (account B, branch `task-5537-predraw-split`). Counters and log lines only, no output change.
Branch server built at 592e9daef (the counters; later commits touch only `perf/evidence/` and the tracker), main's at
1f23c3426 (the branch's merge base) from a `git archive` copy: x64 DLL lock 623567bc1, release, against a copy of a
release-pgo build_all (both `build_server.py` OK, 206 s and 212 s, below normal at 4 jobs, plain GAP #42587-#42592).
Laptop tb1-551 under TB_GRANT 5537-L1 (MC-B #42596), 0.1b8h1 for VP 5.5.1 (79552f28...) with each set laid over it: arm
**m** = main (mset.txt 439ecb50...), arm **b** = the branch (mset.txt 03ecc11d...); the x64 DLL is the same file in both
(1ac8d8a8...), the server and the proxy differ by the build id. Save C5522-HUGE_0350 = VP55-HUGE_0350-B (87fbdfec...,
turn 350). Job args 5522's (16 auto pans, 16 drags, the far jump, `render_pass_long_ms=8` TEST ONLY, lockstep CSV).
Evidence: `perf/evidence/0686/c2b/` (`split5537.py`, `job5537.py`, `series5537.sh`, `build5537.sh`, `buildmain5537.sh`,
`test5537.sh`, `stub5537.py`, `tables/`, the failing-first output).

### 20.1 The counters `[C]`

All are log-only: each part is the time between two `Qpc()` reads on the render thread, and nothing reads a counter back
into a decision.
- `c5r::bake::DrawLaps` (`render/include/c5r/bake/residency.h`), the last `Residency::beforeDraw`'s laps, read by
  `Residency::lastDrawLaps()`: **cull** (setView's frustum walk over the 8 x 8 tile blocks and their tiles at the three
  wrap copies, its sort by depth and the set compare), **rings** (computeRings' breadth-first walk over every tile and
  evictOutside, only when the visible set changed), **upres** (nearFrame: the EXE's visible list `exeFrameLod`, the near
  machine and its up-res bakes), **scan** (the visible tiles without a bake, and the first-draw probes: GetThreadTimes and
  K32GetProcessMemoryInfo, every call), **bake** (the burst and the catch-up), **copies** (updateDrawCopies: a walk over
  every tile, the draw copies of the tiles within one ring), **caches** (the hand-over walk over every tile:
  nearDraw per tile, setTileCache for the changed ones), **count** (the gray and stale count over the visible set, the
  counters, the log lines), total; and the counts visible, handed, drawCopies, bakes, changed, calls.
- `ResidencySource` (`server/src/render/srv_residency_source.{h,cpp}`), per live drawn frame (not the offline settle,
  not a held frame's preparation), by the residency's class (`ResidencyView::moving`: the view or projection changed
  since the last draw): **decals** (pumpHeldDecals), **head** (the checks, the fit's gap, the held camera's drop),
  **fwd** (forwardDraw without the residency's call), **res** (the residency's call, split by DrawLaps; **resrest** = res
  minus the eight laps), **prep** (requestPrep: nextBakes and the prep requests), **steps** (stepsLine), **line** (the
  last frame's own lines, which ran under its mark after its total was taken), **rest** = total minus every part. The
  frame's total is taken from the call's entry to its end plus the last frame's line time, so the sums over frames equal
  the sums of the scene's predraw marks (`vppacing::kStPreDraw` = `Scene::draw`'s StageScope around this call).
- Lines: `predraw split 1s: qpc_now= | moving <means per frame> | still <means> | tot moving <sums since the start> |
  tot still <sums>` once a second (`n= total= max= decals= head= fwd= res= cull= rings= upres= scan= bake= copies=
  caches= count= resrest= prep= steps= line= rest= changed= handed= dcopies= bakes= visible=`); `predraw frame: frame=
  moving= qpc0= | <the frame's parts>` for a frame whose predraw took 8 ms or more, at most 5 a second.

### 20.2 Tests `[L, workstation, 2026-12-13]`

- `render/tests/bakeresidency/residency_test.cpp`: the new case `draw_laps_split_the_call` (the laps add up to the
  call's total; the first draw counts its catch-up bakes, its hand-over, its draw copies and the visible set; the same
  camera again: no change, no rings, no bakes, nothing handed; a move runs the rings again; a residency without a field
  is not counted).
- Failing-first (`stub5537.py apply`: `lastDrawLaps()` returns zeros, as before 5537): the case gave 18 FAIL lines, the
  other 45 cases passed, `c5r_bakeresidency_test` exit 1 (`failing-first-draw_laps_split_the_call.txt`); the stub
  removed, residency.cpp back by hash (8034211c...).
- On the branch: `c5r_bakeresidency_test` 46 cases passed, ctest 1/1, exit 0 (`green-c5r_bakeresidency_test.txt`).
- `split5537.py --self-test`: OK.

### 20.3 The jobs `[L, laptop, 2026-12-13]`

Two jobs of two launches, 00:07-00:42 EST, at b84a18fe3 (the job runs the submitting HEAD): `20261213-000606-c0f0`
(order mb) and `20261213-002422-77bf` (order bm); both rc 0, the x64 DLL back equal, both sets back by hash in every
launch, `disturbed_by` empty; foreign cores **0.375** and **0.339** (MsMpEng 168 / 153 cpu-s, audiodg 62, svchost 32-34).
Both count under 0.40 (MC #42424); the 0.35 subset is job 2 alone, and every conclusion below holds in it.
The pair is n = 2 launches an arm: grade C for any main-against-branch difference; the split itself is per frame over
about 20,800 drawn frames a launch.

### 20.4 The split per frame, by the residency's class (both launches of b; ms per drawn frame) `[L]`

| part | moving (1,212 / 1,199 frames) | still (19,701 / 19,654) | moving - still |
|---|---|---|---|
| **total (the predraw)** | **3.42 / 3.46** | **1.83 / 1.78** | **+1.64** |
| cull (setView's frustum walk, sort, compare) | 0.345 / 0.346 | 0.376 / 0.364 | -0.02 |
| **rings (computeRings + evictOutside)** | **1.221 / 1.240** | 0 / 0 | **+1.23** |
| **upres (nearFrame, its bakes)** | **0.887 / 0.908** | 0.294 / 0.295 | **+0.60** |
| scan (unbaked count, the first-draw probes) | 0.013 / 0.014 | 0.013 / 0.013 | 0 |
| bake (burst, catch-up) | 0.002 / 0.002 | 0.002 / 0.002 | 0 |
| copies (updateDrawCopies: every tile) | 0.341 / 0.333 | 0.391 / 0.381 | -0.05 |
| caches (the hand-over: every tile) | 0.598 / 0.605 | 0.730 / 0.708 | -0.12 |
| count, resrest | 0.003, 0.001 | 0.003, 0.001 | 0 |
| decals + head + fwd + prep + steps + line + rest | 0.010 / 0.011 | 0.016 / 0.015 | 0 |
| visible tiles; set changed (share of frames) | 102.4; 0.55 / 0.57 | 104.0; 0 | |
| tiles handed; draw copies made (per frame) | 4.0; 3.9-4.0 | 0.29; 0.01 | |
| bakes before the draw | 0 | 0 | |

Read:
- **The move cost (1.6 ms a moving frame) is two parts: the rings (1.23 ms) and the up-res pass (+0.60 ms).** The rings
  run on 55-57 % of the moving frames, the ones whose visible set changed, at about **2.2 ms each**: computeRings walks
  every tile of the map breadth-first from the visible set and rebuilds the whole bake order, and evictOutside returns
  at once with the whole-map radius (-1, D89). With the whole-map bake-ahead done before the first pan (17.3: 0 bakes
  in every pan window) nothing the walk produces changes what is drawn but the ring-1 draw copies.
- The up-res pass costs 0.29 ms still and 0.89 ms moving `[I: its own parts not split]`: the EXE's visible list
  (`exeFrameLod`) is built every frame either way, and the moving frames add the near machine's work and its one up-res
  attempt a moving frame (the near pairs' bakes are inside upres, not in `bakes`).
- **The still level (1.8 ms) is the per-frame walks:** caches 0.71-0.73 (nearDraw on every tile of the map, setTileCache
  on the changed ones: 0.29 a still frame), copies 0.38-0.39 (every tile's ring test), cull 0.36-0.38, upres 0.29. The
  walks over every tile are 1.1 ms of every frame, moving or still.
- 17.4's "the visible set and the copies per camera" is now split: the visible set's own walk (cull) is the same moving
  and still; what moving adds is the rings and the up-res pass. The decal pump, prep and the ResidencySource's own parts
  are 0.01-0.02 ms together.

### 20.5 The check against the predraw mark (the acceptance's 0.2 ms) `[L]`

- **The parts add up to the total by construction** (rest 0.0002 ms; resrest 0.0015 ms: the residency call's own entry).
- **The total against the scene's predraw mark** (`pass 1s:` predraw mean x passes, cumulative, read at each split line):
  over every interval of the launch **+0.0013 / +0.0016 ms a frame** (20,893 / 20,833 frames); over the still windows
  (20 s to 2 s before the first pan) +0.004 / +0.007 ms. Over the pan intervals the same reading gives -0.19 / -0.26 ms,
  and read the other way (the split's cumulative curve read at the pass lines' seconds inside the pans) +2.2 % / +9.1 %:
  the sign flips with the side that is interpolated, so it is the 1 Hz lines' linear interpolation inside seconds whose
  frames are half moving and half still (`pan_moving_share` 0.55 / 0.64), not a gap in the split.
- **Per frame** (`predraw frame:` lines, frames of 8 ms or more, against the `pass long:` line of the same frame whose
  start is the last before the call's): 28 / 39 matched, mark - total mean +0.06 / +0.04 ms, **96 % / 95 % within
  0.2 ms**, at most 0.31 ms (frames during the load, at 00:27:41-00:27:51 of job 2).
- So every part is within 0.2 ms of its share of the mark: the split meets the acceptance.

### 20.6 Main against the branch: the counters cost nothing measurable (n = 2 an arm, grade C) `[L]`

From split5532.py and an5522.py over the same two jobs (`tables/split5532-mb.tsv`, `tables/an-mb.tsv`): the predraw
stage on the matched moving presents main 3.85, b 3.74 ms (b - main -0.11 [-0.79, +0.58]); its move cost over still
2.26 / 2.15 ms; S 12.94 / 12.83 ms; the EXE's frame F1 mean 17.03 / 16.83 ms (-0.20 [-1.00, +0.60]). No difference
reaches its interval. 15.2's 3.6 ms moving against 1.8 still holds on main after 5531 (3.85 against 1.76 on the matched
long presents, which are biased long by about 0.5 ms of S, 15.1).

### 20.7 The next cut `[I: counterfactual from 20.4]`

1. **The rings off the predraw** (1.2 ms of every moving frame; about 1.1 ms of frame on huge h0 by 15.2's gain curve, if
   the render thread's work before the join is the path, as on the huge save after 5531). In setView, when the visible
   set changed: compute only what the frame needs, the distance of the tiles within one ring of the new visible set (the
   ring-1 draw copies of updateDrawCopies; a bounded walk over about the visible set and its neighbours), and mark the
   full ring walk and the bake order stale; rebuild them in `idle()` (the idle slice after the pass) or when
   `nextBakes()` / a bake needs the order. The bake order after the rebuild must equal today's (the same breadth-first
   walk from the same visible set): `residency_test.cpp`'s ring and order cases (`visible_first_then_rings_and_gray_counter`,
   `radius_zero_evicts_after_a_move`, `next_bakes_follow_the_idle_order_and_the_visible_set`) and a new case that compares
   the order of a lazy rebuild with an eager one. With a radius under the whole map the eviction still runs at once
   (memory), only the order is deferred. Size: 4-6 h with tests, then one laptop pair. Touches:
   `render/src/bakeresidency/residency.cpp` (setView, computeRings, idle, nextBakes), `render/include/c5r/bake/residency.h`
   (doc lines), `render/tests/bakeresidency/residency_test.cpp`. Claims checked 2026-12-13 14:29 (tracker: no live ticket names residency.cpp but 5537): none of these held.
2. **The walks over every tile, moving and still** (caches 0.6-0.7 + copies 0.34-0.39 ms: about 1.0 ms of every frame):
   the hand-over walks every tile for `nearDraw` and the dirty flag, and updateDrawCopies tests every tile's ring. Keep a
   list of the dirty tiles and of the ring-1 tiles (changed only by setView, the bakes and the near machine) and walk
   those. Same touches as 1; the near pairs' state changes (`nearShown`) must mark tiles dirty where the walk now finds
   them, so the near tests (`near_draw_binds_the_pair_in_state_5_and_the_bc1_pair_otherwise` and the near_switch cases)
   are the guard. Size 4-6 h. This one also lowers the still level.
3. The up-res pass's move cost (+0.6 ms): split it first (exeFrameLod, the near machine's frame, the up-res bakes), 1-2 h,
   counters only, same touches.

Ranked against 19.6 (the model store's walk, 1.2-1.6 ms of frame on the huge save): cut 1 is about the same size and
smaller in code; cuts 1 and 2 together take the predraw from 3.4 to about 1.2 ms moving.

### 20.8 Not verified

- n = 2 launches an arm on one machine (the laptop); the Large save and oldpc not run.
- The up-res pass's own parts (20.7 cut 3), and why its moving cost is 0.6 ms.
- The gains of 20.7 are counterfactual; no cut was built.
- `predraw frame:` lines cover only frames of 8 ms or more (rare while moving: 67-68 a launch, most at the load).
- Rule A: see 20.9.

### 20.9 Rule A

`[L, workstation, 2026-12-13]` run_all exit 0 in 2,488 s (18:41-19:23 EST, below normal, desk 0136 #43094-#43134) on 3c59d0ff9 (the counters + main 72e5b407c), EXE 4390913 golden copy: render-host 354 passed, scenebundle-programs 5, scenebundle-py 42, offline-equals-live 18; 0 failed, 0 skipped. The counters write log lines only, and every picture comparison of the four suites passes.

### 20.10 Commands

```
# the builds (plain GAP, below normal, 4 jobs; exe tables generated and put back by hash), the tests (red, then green)
MSYS_NO_PATHCONV=1 cmd.exe /c "start /b /belownormal /wait bash <copy of perf/evidence/0686/c2b/build5537.sh>"
git archive -o $W/main-src.tar <base>; (cd $W/main-src && tar -x -f ../main-src.tar); echo <base> > $W/main-src/.repo-commit
MSYS_NO_PATHCONV=1 cmd.exe /c "start /b /belownormal /wait bash <copy of perf/evidence/0686/c2b/buildmain5537.sh>"
MSYS_NO_PATHCONV=1 cmd.exe /c "start /b /belownormal /wait bash <copy of perf/evidence/0686/c2b/test5537.sh> both"
BUILD=$W/srv SRC=$W/src-623567bc1 OUT=$W/mset-b bash perf/evidence/0686/c1/mset5522.sh        # and BUILD=$W/srv-main OUT=$W/mset-m
# the pair (laptop, under a TB_GRANT; tools/harness/native/bin copied into the worktree; the job runs the pushed HEAD)
TB_GRANT=<entry> ORDERS="mb bm" OUT=F:/c5-64bit-work/0686/w9/H SAVE=C5522-HUGE_0350 SAVEFILE=<copy> INSTALLER=<0.1b8h1 VP 5.5.1> MSET=$W/mset-m/m BSET=$W/mset-b/m bash perf/evidence/0686/c2b/series5537.sh
python -I perf/evidence/0686/c1/jobcheck5522.py <job>
python -X utf8 perf/evidence/0686/c2b/split5537.py F:/c5-64bit-work/0686/w9/H/20261213-* --arms b --tsv perf/evidence/0686/c2b/tables/split-huge.tsv
python -X utf8 perf/evidence/0686/c2/split5532.py F:/c5-64bit-work/0686/w9/H/20261213-* --arms main,b --base main --tsv perf/evidence/0686/c2b/tables/split5532-mb.tsv
python -X utf8 perf/evidence/0686/c1/an5522.py F:/c5-64bit-work/0686/w9/H/20261213-* --arms main,b --base main --tsv perf/evidence/0686/c2b/tables/an-mb.tsv
python -I -X utf8 perf/evidence/0686/c2b/split5537.py --self-test
# rule A (RULE A slot only)
MSYS_NO_PATHCONV=1 cmd.exe /c "start /b /belownormal /wait bash <copy of perf/evidence/0686/c2b/rulea5537.sh>"
```

## 21. The residency rings deferred out of the predraw: the laptop A/B (ticket 5586, epic 0686, 2026-12-15)

Written 2026-12-15 by w14-0686 (account B, fourth W14) from the third W14's series. 20.7's cut 1, built: at radius -1 a
visible-set change walks rings 0 and 1 only, and the whole ring walk and the bake order are rebuilt when a reader needs
them (`idle()` about to bake, `nextBakes` with a tile outside the view to bake). The change, its tests and the
residency's own parts: research/05-graphics-composition/terrain-bake-residency.md 11 (11.5 holds the part-by-part table
and why copies, caches and prep rose). Evidence: `perf/evidence/0686/ringcut/` (`tables/`, `rulea5586.txt`, `gap/`).

### 21.1 The series `[L]` (laptop tb1-551, TB_GRANT 5586-L1, 2026-12-15 08:22-12:41 EST)

5555's route (18.3): job5555.py, one job of two launches at a time, `series5586.sh`, orders mi im mi im mi im, arm
**main** = merge base 5fbf037db (mset `45a43c4a...`), arm **index** = the branch 62475924c (mset `698ca25c...`), both
servers `build_server.py --config release --offline` at the lock 4035ac846 against one release-pgo deps copy, so the
arms differ only in the server, the proxy and the helper. 0.1b8h1 for VP 5.5.1 (`79552f28...`), 5522's arguments (16
auto pans, 16 drags, the far jump, `render_pass_long_ms=8` TEST ONLY). Count rule (grant terms #43373): every job rc 0,
foreign cores under 0.40, `disturbed_by` empty, the instance's files back by hash (`backup_verify` equal in every job).
- Huge (C5522-HUGE_0350, `87fbdfec...`): 6 jobs `20261215-082245-a448` to `-100443-d675`, foreign cores 0.344-0.378,
  all counted. The 0.35 subset is jobs 1 and 6 (n = 2): F1 mean -0.33 ms, its interval meaningless at n = 2.
- Large (C5522-LARGE-T200, `699e9bde...`): 7 jobs; job 5 (`20261215-114316-250f`, mi) at 0.418 is over the limit, NOT
  counted, and was repeated as job 7 (`-122223-0531`, mi, 0.354); counted 0.348-0.395. The 0.35 subset is job 1 alone
  (n = 1): no interval.
- tb.py prints `undisturbed=False` for all 13 jobs: that flag uses the scheduler's own foreign limit (0.1 core); the
  grant's 0.40 rule and `disturbed_by` (empty in all 13) govern here, as in 18.3.

### 21.2 Results while the camera moves (per-launch means, n = 6 an arm; index - main, Welch 95 %, job-paired interval) `[L]`

| measure | huge main | huge index | huge index - main | Large main | Large index | Large index - main |
|---|---|---|---|---|---|---|
| rings (split5537, moving class), ms | 1.377 | 0.004 | **-1.373 [-1.412, -1.333]** | 0.418 | 0.004 | **-0.414 [-0.464, -0.364]** |
| **moving predraw total**, ms | 3.734 | 2.500 | **-1.233 [-1.383, -1.084]**; paired [-1.430, -1.037] | 1.919 | 1.554 | **-0.365 [-0.466, -0.264]**; paired [-0.491, -0.239] |
| predraw over the pan windows, ms | 3.164 | 2.367 | -0.798 [-1.075, -0.521] | 1.564 | 1.365 | -0.200 [-0.312, -0.088] |
| **F1 EXE frame mean**, ms | 16.670 | 16.006 | **-0.664 [-1.251, -0.078]**; paired [-1.269, -0.059]; mdd 0.811 | 20.337 | 20.554 | +0.217 [-0.188, +0.622] n.s.; paired [-0.280, +0.714]; mdd 0.562 |
| auto pans / drags: F1 mean, ms | 17.35 / 16.13 | 16.40 / 15.70 | -0.95 [-1.68, -0.22] / -0.43 [-0.96, +0.10] n.s. | 21.07 / 19.85 | 20.96 / 20.29 | -0.11 n.s. / +0.44 [-0.07, +0.95] n.s. |
| F1 p50 / p99, ms | 16.3 / 30.5 | 15.8 / 30.7 | -0.50 [-1.10, +0.10] / +0.2, n.s. | 19.2 / 33.3 | 19.5 / 33.0 | +0.33 / -0.33, n.s. |
| F2 world updates a second | 61.1 | 63.6 | **+2.5 [+0.3, +4.6]** | 50.2 | 49.7 | -0.5 [-1.5, +0.5] n.s. |
| F2 world update 1 % low / 0.1 % low, fps | 29.1 / 22.7 | 28.2 / 21.2 | -0.9 / -1.5, n.s. | 22.4 / 8.4 | 22.4 / 8.0 | +0.1 / -0.3, n.s. |
| F3 freezes over 50 ms / world intervals over 50 ms a minute | 0 / 0.43 | 0 / 2.26 | 0 / +1.8 [-1.5, +5.1] n.s. | 0 / 3.14 | 0 / 3.06 | 0 / -0.1 n.s. |
| F4 world age p50 / p99, ms | 12.62 / 26.1 | 11.81 / 25.7 | **-0.81 [-1.27, -0.35]** / -0.4 n.s. | 15.84 / 28.1 | 16.09 / 28.4 | +0.25 [-0.05, +0.54] / +0.2, n.s. |
| F5 exact share | 1.000 | 1.000 | | 1.000 | 1.000 | |
| F6 private MB max, EXE / server | 1467 / 2942 | 1468 / 2957 | +0.3 / +15, n.s. | 1507 / 2407 | 1514 / 2418 | +7 / +11, n.s. |

Tables: `perf/evidence/0686/ringcut/tables/` (`sum5586-{huge,large}.tsv` from `split5537-*.tsv`; `an5522-{huge,large}.txt`
and `.tsv`; `an5522-huge-sub035.tsv`; `series-{huge,large}.log`). Grade A on both saves (6 interleaved jobs an arm,
counted under the grant's terms).

### 21.3 Why the numbers moved `[C+L; I where marked]`

- **The stage.** The rings were a whole-map breadth-first walk on every visible-set change (54-55 % of the moving
  frames in both arms): about 2.5 ms a change on huge and 0.77 ms on Large. The branch walks rings 0 and 1 only
  (0.004 ms a moving frame). Of the 1.37 ms, 0.12 came back in the two other walks over every tile (copies, caches):
  on main they followed a walk that had just touched every tile, and on the branch they read the tile array as a still
  frame does `[I: the moving-against-still pattern in terrain-bake-residency.md 11.5]`. The moving predraw fell by
  1.23 ms on huge and 0.37 ms on Large.
- **From the predraw to the huge frame.** The predraw runs on the server's render thread before the pass, so the
  pass and S shorten. The EXE's frame is the larger of its own work and the server's (18.4): the huge frame fell by
  0.66 ms, about half the predraw's gain, the world updates a second rose by 2.5 and the world age p50 fell by 0.81 ms.
  20.7's counterfactual (about 1.1 ms of frame) assumed the whole stage gain reaches the frame; in the frames where the
  EXE beside sets the pace it does not `[I: S and E not split for this series]`. The auto pans gained more (-0.95 ms)
  than the drags (-0.43 n.s.).
- **The Large frame did not move** (+0.22 [-0.19, +0.62], n.s., mdd 0.56): there the gain in the predraw is 0.37 ms,
  under the frame's minimum detectable difference, and the frame is bound by the EXE and the units stage (E about
  13 ms, 18.3 and 15). Nothing is claimed for the Large frame, neither a gain nor a loss.
- **Measures that moved the wrong way, none significant:** huge world intervals over 50 ms a minute +1.8 (0.43 to 2.26;
  [-1.5, +5.1]), with no freeze in either arm; huge F2 1 % low -0.9 fps; Large drags +0.44 ms. No conclusion rests on
  them; a deferred rebuild runs the 2.5 ms walk in `idle()` or prep, far under 50 ms `[I]`.
- **The picture is the same:** rule A byte-equal at 0:0 (terrain-bake-residency.md 11.5), F5 exact share 1.000. Memory
  unchanged (F6 n.s.; the branch keeps two small tile lists, `near1` and `ringSeed`).

### 21.4 Not verified

- S, E and the lockstep wait were not split for this series (split5532 not run); the share of the predraw gain that
  reaches the frame is read from F1, F2 and F4 only.
- No counter counts the deferred rebuilds and their cost in `idle()` (terrain-bake-residency.md 11.6).
- Laptop only; oldpc not run. The 0.35 subsets are n = 2 (huge) and n = 1 (Large): no interval given.

### 21.5 Commands

The GAP (`gap5586.sh`), rule A (`rulea5586.sh`), the series (`series5586.sh`) and the reading are in the runbook, "the
deferred residency rings (5586)", beside 5555's lines. Reading, per save (`<label>` huge or large, the six counted job
folders):
```
python -E -P -X utf8 <worktree>/perf/evidence/0686/c2b/split5537.py <jobs> --arms main,index --json <F> --tsv perf/evidence/0686/ringcut/tables/split5537-<label>.tsv
python -I -X utf8 perf/evidence/0686/ringcut/sum5586.py --split <F> --label <label> --tsv perf/evidence/0686/ringcut/tables/sum5586-<label>.tsv
python -E -P -X utf8 <worktree>/perf/evidence/0686/c1/an5522.py <jobs> --arms main,index --base main --tsv perf/evidence/0686/ringcut/tables/an5522-<label>.tsv > perf/evidence/0686/ringcut/tables/an5522-<label>.txt
```
(`-E -P` instead of `-I` for these two only: OpenCV comes from the user site, which `-I` turns off; `-P` puts neither the
script's folder nor the current folder on the path, so give the script by its full path; MC-B's ruling, 2026-12-15.)
