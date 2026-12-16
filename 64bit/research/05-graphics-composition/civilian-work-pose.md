# Civilians idle in the middle of a tile action; missionaries play no spread animation (ticket 5461)

Ticket 5461 (account B, impl-5461, from 2026-12-10 20:05 EST), from a player's report relayed by the owner on
2026-12-10: VP 5.5.1, late game (turn 1,199, 40+ cities). (1) Civilians in the middle of a tile action (building or
repairing improvements, excavating) are drawn idle until the player orders them again; (2) missionaries on land play
no animation when they spread religion. This file is the ticket's record: the offline reading first, then the live
repro against stock, then the cause and the fix proposal.

Marks: `[C]` confirmed by code, files or a dump (the line names it); `[L]` seen live; `[I]` inferred.
`[C DLL]` = read in upstream's `Release-5.5.1` tag (7b6fd9864, the x64 clone `Community-Patch-DLL-x64`, read only by
`git show`; these functions are the same in the x64 port). `[C code]` = this repository's server at main 8caf5fc52.

## 1. Offline reading (2026-12-10 20:05-20:20 EST)

### 1.1 Report (1): the work pose after a load

- **The DLL restores the work state at a unit's graphical setup [C DLL].** `CvUnit::setupGraphical` (`CvUnit.cpp`
  1753-1796), run for every unit when a save loads (and at a unit's creation), posts `GameplayUnitCreated`, the dim
  flag, `GameplayUnitFortify(IsFortified())`, the damage, and **`GameplayUnitWork(unit, getBuildType())` when the unit
  can work (`IsWork()`: a work rate above 0: workers, archaeologists, ...) and has a build**. So stock's EXE is told,
  at the load, that the worker is in its tool clip (the tool by the build's Type, `unit-controller.md` 14.1).
- **During play the DLL posts a work once per mission start [C DLL].** `CvUnitMission::StartMission` posts
  `GameplayUnitWork(unit, build)` for `MISSION_BUILD` (`CvUnitMission.cpp` 1845); a build that runs over several
  turns keeps `ACTIVITY_MISSION` and is continued by `ContinueMission` (`AutoMission`, lines 58-95) with no new post;
  the stop (-1) comes when the build is done (831) or the mission is deleted (251). So the only work event a
  multi-turn build ever has, after its first turn, is the setup's at a load.
- **The server drops the load's setup events [C code].** `AnimFeed::take` (`server/src/units/srv_units_anim.cpp`
  53-55) returns while the controller has not started; the controller starts at the first drawn frame of the unit
  scene (`UnitsHost::animFrame`, `srv_units_scene.cpp` 2343-2350), after the load, and `AnimFeed::start` clears the ops
  and creates every unit of the core's table in the default state (`m_startPending`, lines 1445-1450). The logs show
  the start with the whole table already there (e.g. `units: the controller starts at frame 139 with the table's 853
  units`, the huge save, `server/evidence/0375/4467/huge_units_on_fail.txt`). The table's `UnitRecord` keeps the
  fortified bit (from kind 17) but no work field (`srv_feed.h` 283-312), so the fortify survives the start and the
  work does not. **Every worker that was mid-build at the load is drawn idle until its next `StartMission` (a new
  order, or the next build of an automated worker)** [C code; L to be confirmed in 2].
- The same loss, by the same path, when the controller re-creates a unit from the table: `m_resync` after a feed
  overflow (`srv_units_core.cpp` 709; a dropped kind 18 is not replayed), and the table follow of issue 4739 (a create
  not formed, or an embarked bit that differs) [C code; whether either happens in the player's game is not known].
- "After a turn change" and "when the unit comes into view" (the ticket's other guesses): no path found that resets a
  working unit at a turn change or a visibility change (`Visibility` and the held clock of 0450 keep the state)
  [C code for the controller's events; I for the rest]. To be looked at live (2).

### 1.2 Report (2): the missionary's spread

- **What the DLL posts [C DLL].** `CvUnit::DoSpreadReligion` (`CvUnit.cpp` 11406-11430): when the plot is visible to
  the active player (and, with `UI_QUICK_ANIMATIONS` on together with Quick Movement, only when the target city is a
  human's and the missionary an AI's; the option is 0 in VP 5.5.1's `NewCustomModOptions.xml` 615), it posts
  `GameplayUnitActivate`; then, if the unit has spreads left, **at once** `GameplayUnitResetAnimationState` ("the
  Activate animation will possibly put the animation state into an end-state, we will force a reset"), else
  `kill(true)` (a delayed death: the removal follows). The same pair is in `CvUnit::build` for a kill build of a
  prophet with spreads left (13518-13534).
- **What the server does with the pair [C code].** Kind 20 becomes `action activate` (request 1990 on path 4,
  `render/src/unitanim/controller.cpp` 83 / `bridge.cpp` 173); kind 31 becomes `Reset`, which re-creates the unit with
  every figure in the default state at time 0 (`controller.cpp` 755-768). Both arrive in the same server frame (one
  DLL call, consecutive feed seqs) [I: same drain], and the controller applies a frame's events in order before it
  advances any clock (`unit-controller.md` 1), so the 1990 request is wiped before a single frame of the activate clip
  is drawn. On the last spread the unit's removal (kind 14) follows; the controller drops a removed unit at once
  (`Remove`), so the clip is not drawn either [C code; I that the removal is in the same or the next frame].
- **Stock** plays the activate clip and the reset after it [I: the player's comparison; to be seen in 2]; how the
  EXE orders the two (a per-unit queue that waits for the action's end, `ECComplete`, as for combat) is not read.
- "On land": an embarked missionary has the embarked art, whose machine may have no 1990 (no request: the no-op rule
  of 0439) [I]; not part of the report.

### 1.3 Stock or ours (offline answer, before the live check)

Both look like **the server's (the patch's) own behaviour**, not VP's or the EXE's: the DLL posts what stock needs in
both cases, and the server's AnimFeed / controller drop it [C code]. The live comparison below confirms or corrects.

## 2. Live repro: stock against the patch (2026-12-10, c5h-551-a)

Set-up `[L]`: c5h-551-a (C:, Goldberg, VP 5.5.1 in the mods form, EXE 26577625), claimed by impl-5461, the harness's
hidden launcher with a dialog watcher on every launch, on the MC's GO #39519 (SLOT on desk 0136). The driver is
`server/evidence/5461/live5461.sh` with the in-game steps in `t5461.lua` and the contact sheets and frame differences
from `sheet5461.py`. Save: a copy of `VP55-HUGE_0350-B` (87fbdfec..., Huge, turn 350, Egypt, 10 cities, Quick Movement
on) as `C5461-HUGE-T350`. Load it with `cp,vp,eui`, the frontend's default. With `cp,vp` the EXE raises the known
`Texture Load Error ... DC45_WorkerPlanner.dds` box; it came up at the first launch, and its OK was pressed under
MC-B's override #39536. The stimulus, made by Lua in the stock arm and saved as `C5461-HUGE-S00` (5eef9de3...):
- two new workers given a `MISSION_BUILD` as the interface gives it: 131654 a farm on 44,45 (build 14) and 131655 a
  mine on 45,45 (build 15), each in `ACTIVITY_MISSION`;
- two new missionaries of religion 2 beside Washington (113,19, player 1): A 131656 on 114,20 with 2 spreads left
  (Activate followed by ResetAnimationState) and B 131657 on 114,19 with 1 spread left (Activate followed by the
  delayed death).

PrintWindow pictures take about 3 s each on this copy, and some of them do not show the unit figures at all (EFFECTIVENESS
E9). Only the frames that show figures are compared.

### 2.1 Stock (no patch; the copy's VP 5.5.1 -ia DLL 5b131612) `[L]`

- **Right after the order** (`burst stock-order`, zoomed in 3 steps): both workers' figures hold their tools, and the
  poses differ between frames 1 and 4. They are working.
- **Missionary A's spread** (`burst stock-spread-A`, first frame about 1 s after the order): the figures raise their
  arms inside a bright white glow (the activate clip and its effect). From the second frame (about 3 s later) they
  stand idle again. **Missionary B's last spread:** the same glow and pose in the first frame, then the unit is gone.
  So stock plays the activate in both cases, then idles the unit (A) or removes it (B).
- **After the load** (the save `C5461-HUGE-S00` loaded in a new session, `burst stock-load`): both workers are
  `ACTIVITY_MISSION` with build 14 / 15 and 0 moves. Their figures hold their tools in poses that change from frame to
  frame (5 of the 6 frames show the figures). **Stock draws a mid-build worker working at once after a load.** The work
  event that `setupGraphical` sends at the load is what keeps it working (1.1).

### 2.2 The patch: the 0.1b8 release installer for VP 5.5.1 (0c155d8b...) on VP 5.5.1's own DLL (68737006...) `[L]`

Release options: `ServerUnits = 1`, `AiSkipVisualDrain = 1`, `AiDrainUnordered = 1`. The server's build is `repo
fa640f42e`, dll_pin 22a12e2bc. The same save, `C5461-HUGE-S00`, loaded in a new session:
- **After the load** (`burst prod-load`, the same camera as 2.1): the figures of both workers stand upright with their
  tools lowered, with no change of pose between frames (frame difference about 1.9 against 5.8 in stock). They are
  idle. In the server log, `units: the controller starts at frame 230 with the table's 768 units` at 69.2 s, after the
  load: every setup event of the load came before the controller's start and was dropped (1.1). **Report (1)
  reproduced: stock works, the patch idles.**
- **Ordered again** (`reorder`: `PopMission` and the same `MISSION_BUILD`, with moves given back; a worker with no
  moves left only takes the order on hold, `ACTIVITY_HOLD`, and posts no work): the figures swing their tools from
  frame to frame (`burst prod-reorder2`). That is the player's "until it is ordered again".
- **Missionary A's spread** (2 spreads): in the first frame after the order the EXE's white glow is there (the effect
  is still the EXE's, drawn at its own hidden figure; `effects-formats.md` 15.1), but the server's figures stand idle.
  No arm is raised at any frame. **Missionary B's last spread** (a second pair made in the same session, 131658 /
  131659, because the first B's burst came after the camera had moved to the next selected unit): the glow is there in
  the first frame and the figures are already gone. Stock showed the raised arms inside the glow (2.1). **Report (2)
  reproduced, in both of its forms.**
- A turn end in this session (350 -> 351, `turns.py end`) did not test the turn change: one worker was gone at turn 351
  and the other had finished its mine. **The turn-change case is NOT VERIFIED.** No path that resets a working unit at
  a turn change is known (1.1).
- Other things in the server log of this run: 23 LOUD lines. They are issue 0314's "a Unit instance ... is no longer
  live" (the missionaries that died) and one models-tap line. None of them is about the unit controller.

Clean-up `[L]`: harness stop, the remover, the CP DLL back to 5b131612 by hash, `backup.py verify` rc 0, Assets/DLC
identical, the autosave snapshot restored, this check's saves moved to the work folder, `provision.py verify --full`
ok / clean, claim released (20:52).

## 3. Cause `[C code + L]` and the fix proposal (for the MC; no code before its word)

Both are the server's behaviour, not VP's or the EXE's. The DLL posts what stock needs, and the server drops or wipes
it.

**(1) The load's work event.** `AnimFeed::take` ignores every feed event until `AnimFeed::start` (the first drawn
units frame). The start then creates every unit of the core's table in its default state, and the table has no work
field. So a worker that was mid-build at the load is idle until its next `StartMission`. The same happens to a unit
that `m_resync` (a feed overflow) or 4739's table follow creates again.
- **Fix F1 (server only, no EXE write, a fault fix with no option, D255):** `UnitsCore` keeps each unit's last kind-18
  build from the feed, also before the controller starts. A build sets it; -1 clears it, and so do a removal, a kind
  11 creation (its own setup posts the work again), an embark and a `kLoadBegin`. `AnimFeed`'s three re-create paths
  (the start, the resync and the table follow) give `action work <build>` right after the `create` when the core
  holds a build for the unit. Counted as `work_restored=` on the units totals line.
- **Tests, failing first:** a feed case (a kind 18 before the start, then the start: `create, action work`; a -1
  before the start: `create` alone; an overflow resync of a working unit), and a host case with the install's worker
  files (the tool clip after a start where the feed held a build; idle without one).

**(2) Activate followed by ResetAnimationState, or by the death.** Kind 20 asks for 1990, and the kind 31 of the same
DLL call re-creates the unit in its default state in the same frame. On the last spread, the removal takes the figures
before a frame of the clip is drawn.
- **Fix F2:** `AnimFeed` holds back a unit's kind 31 that follows its kind 20 until the controller stops playing 1990
  on figure 0 (`Controller::playing(owner, id, 0, 1990)`, 4782's additive query, read by the host that holds both), with a bound of 10 s. It then gives
  the reset. **F2b, the last spread:** the unit's removal (kind 14 after a kind 20) waits the same way [I: the design is not yet read against the seed]. Where it is
  held is the open point, because the scene's unit list follows the core's table and the record is gone at the
  removal. The candidate is the existing hold of a removal behind its visuals (the seed's `exposed` window, as for a
  unit that dies in a fight), given by the clip's end or the bound.
- **Tests, failing first:** the feed sequence `action activate, reset` in one frame keeps 1990 for the clip's length,
  then 1000; `activate, destroyed` keeps the figures for the clip's length, then removes them; a reset with no
  activate before it goes through at once.

The fix ticket's touches: `server/src/units/srv_units_anim.{h,cpp}`, `server/src/units/srv_units_core.{h,cpp}` (the
kept build; for F2b the removal hold, or `srv_units_seed.cpp` if the hold lives there), `server/src/units/srv_units_scene.cpp`
(the counters on the totals line), `server/tests/units/` (a new `test_scene_units_restorework.inc` and
`..._activate.inc`, registered in `test_scene_units.cpp`), this file and `unit-controller.md` (a section that points
here). Estimate: F1 3-4 h, F2 3 h, F2b 2-3 h, plus one live check on a 5.5.1 copy (this driver, about 40 min).

**Decision (MC #39577, 2026-12-10 21:0x):** the plan is accepted as two tickets. F1 is done under 5461 (section 4);
F2 and F2b are ticket 5465 (p7, after 5461).

## 4. F1 as built (ticket 5461, 2026-12-10, branch `task-5461-civilian-work-pose`)

**Correction (2026-12-11, section 6):** F1 passes its offline tests, but live on VP 5.5.1 the workers stay idle after a
load with F1, as in 0.1b8. F1 alone does not fix report (1). *(The cause, 2026-12-11 03:3x, section 7: the kept work
lives in the AnimFeed, and the host makes a new AnimFeed when it sees the load's database, after the setup was taken.)*

- **Where the build is kept:** in `AnimFeed` itself (`m_workKept`, `AnimFeed::keepWork`), not in `UnitsCore`.
  `UnitsCore` hands every event that passes its queues to `AnimFeed::take`, including those that come before the
  controller's start, so `take` sees each kind 18 in feed order. A queued visual (0973) reaches `take` when it is given.
  This is a minor decision of the implementer: it changes no part of the plan's effect, and `srv_units_core` stays
  untouched (5151 changes it).
- **Rules** `[C code]`:
  - a kind 18 with a build sets the kept build, and -1 erases it;
  - a kind 17 with fortify on erases it. A fortify off is kept: setupGraphical posts `Fortify(false)` before the work;
  - kinds 11, 21 and 14 erase it. A new creation's own setup posts its work again, an embarked unit does not work,
    and a removed unit is gone;
  - `kLoadBegin` clears the whole map;
  - the three creates from the core's table (`m_startPending` at the controller's start, the overflow's `m_resync`, and
    issue 4739's follow of a unit not held) go through `createFromTable`. It gives `action work <build>` right after
    the create, in the same frame, and also sets 5222's `m_routeBuild`, as a kind 18 does. A kind 11 during play, and
    the embark swap's remove + create, keep the plain create: their kind 18 follows as an op.
  - Counter `AnimCounters::workRestored`, printed as ` work_restored=` on the units totals line after ` route_work=`.
- **Tests** (`server/tests/units/test_scene_units_restorework.inc`):
  - `restorework_feed`: the load's setup (Created, Fortify 0, Work 3) gives `create, action` at the start. Nothing is
    given after a stop, after a fortify, after a `kLoadBegin` with a new setup, or after a later creation. A creation and
    its work during play give one action, as before. A kind 18 dropped for a unit not held is given at the overflow's
    resync.
  - `restorework_host`: on the product path, with the install's worker files and Work(0) = BUILD_ROAD (the shovel), the
    feed is given before the first drawn frame. The shovel is expected with `work_restored=1`. With a stop, or with no
    work, the worker stays idle.
- **Results** `[C]` (2026-12-10 21:36-21:4x EST, workstation, GAP START #39649 on desk 0136, every step through
  `quietlock.py run`, `server/evidence/5461/gap5461.sh`, no game):
  - the branch (main of 21:36 merged) built with `build_units_tests.py --out C:/c5-64bit-work/5461/gap/units` in 55 s;
  - on that build, `restorework_feed`, `restorework_host`, `routework_feed`, `routework_host`, `afterwalk_feed` and
    `afterwalk_worker_host` all PASS. In `restorework_host` the kept work gives the shovel in 70 of 75 frames from the
    controller's start (last frame `worker_euro_shovel.gr2`, `work_restored=1`); with the stop and with no work the
    worker is idle (0 of 75, `worker_euro_idlea/idleb`);
  - **failing first:** a `git archive` copy of 0c3ecdc5c (the tests and the counter without the logic), built against
    the branch build's `c5render` (`render/` is the same at both), FAILS both cases. `restorework_feed` fails at line 57
    (`create:1001` alone), and `restorework_host` fails at line 168 (the shovel in 0 of 75 frames, idle, `work_restored=0`).
    That is the player's picture.
  - the whole `test_scene_units.exe` on the branch build: **196 of 196 PASS** (21:4x).
  - The MC's DESK HOLD #39664 (21:45) stopped the remaining steps, so that GAP ended at 21:52. They ran in a second plain
    GAP (START #39762, 2026-12-10 23:29 EST, the branch with main of 22:01 merged, the units build above reused):
    `build_units_extras_tests.py` + `test_units_extras.exe` **18 of 18 PASS**; `totals_line_whole` measures the units
    totals line, now with ` work_restored=`, at **1,080 bytes** (limit 1,535) and the extras line at 578 bytes.
    `run_units_queue_test.py` **OK**: 8,542 and 8,624 checks passed, 0 failed, both inject negatives fail as they must.
    Each step took under 40 s.

## 5. F2 as built: the spread's activate before its reset (ticket 5465, 2026-12-10, branch `task-5465-missionary-spread-animation`)

The MC accepted the PLAN (#39819, option (a)): F2 first, in `AnimFeed` only; F2b (the last spread's removal) after 5151's
merge, in the core's 0973 queue (5465's touches gained `srv_units_core.{h,cpp}`).

- **Rules** `[C code]` (`srv_units_anim.{h,cpp}`, `AnimFeed::holdBehindActivates`, called in `close()` right after
  `fightsFrame`):
  - a kind 20 given to a held unit opens its **activate hold** (the frame time is kept);
  - every later op of that unit then waits in the hold in feed order: the kind 31 of the same DLL call first, and also a
    damage, a move or a removal. Two kinds pass: combat records (25, 28), whose `m_combats` index lives for one close only;
  - a creation of the unit (an era change, an embark's swap) and a load (kind 32) give the waiting ops first and end the
    hold (`activateByEvent`);
  - at each close, before the frame's ops, the hold asks `Controller::playing(owner, id, figure 0, 1990)` (4782; it also
    answers for 2990), which reads the controller's state as of the last apply. The hold gives its ops back first in that
    close in three cases: 1990 was seen and is no longer playing (`activateEnded`); 1990 was never seen within
    `kActivateGraceSec` = 1 s (`activateNoClip`: the art has no 1990, e.g. an embarked unit, or there is no controller);
    or `kActivateBoundSec` = 10 s have passed (`activateBound`, one LOUD line per launch);
  - a reset with no activate before it passes at once, as before. `setActivateHolds(false)` restores the rule before 5465
    byte for byte. There is no player, host or options-file key (a fault fix, D255). Tests use `setPlayingQuery`.
  - `activateOpen(owner, id)`: true from the kind 20's `take` until its hold ends. This is for F2b: the core will hold a
    removal behind it.
- **The missionary's clips** `[C]` (`activate_host`, the install's VP 5.5.1 / G&K art `ART_DEF_UNIT_MISSIONARY`, three
  members of one figure each, `Missionary*.fxsxml`): before the batch figure 0 plays `missionary_idlea.gr2`. After the
  spread's pair it plays `missionary_build.gr2`, then `missionary_build_activate_idle.gr2`, for **57 of 150 frames** (about
  1.9 s at 33 ms a frame). Then it plays `missionary_idlea.gr2` again. A reset alone: 0 frames off idle.
- **Tests** (`server/tests/units/test_scene_units_activate.inc`, registered in `test_scene_units.cpp`):
  - `activate_feed`: the pair gives `action` at once and `reset` only after the fake query's 1990 has ended; with no
    clip the reset comes after 1 s; with a clip that never ends, at 10 s; a reset alone passes at once; another unit's ops
    pass while the held unit's damage waits behind its reset; a load or a creation gives the waiting ops first; two spreads
    in one batch give two holds, one behind the other; off gives both in one frame;
  - `activate_host`: the clips above; with a reset alone there is no clip.
- **Results** `[C]` (2026-12-10 23:51 to 2026-12-11 00:03 EST, workstation, GAP START #39836 on desk 0136, a light plain GAP while the
  owner played, every step through `quietlock.py run`, `server/evidence/5465/gap5465.sh` and `gaprun5465.sh`, no game):
  - `build_units_tests.py --out C:/c5-64bit-work/5465/gap/units` OK. `activate_feed`, `activate_host`, `restorework_feed`,
    `restorework_host` and `routework_feed` all PASS;
  - **failing first:** a `git archive` copy of 8b58bcbe9 (the tests, the API and the counters without the logic), linked
    with the branch build's `c5render`, FAILS both cases. `activate_feed` fails at line 51 (`action:1001,reset:1001` in
    one frame) and `activate_host` fails at line 276 (0 of 150 frames off idle). That is the player's picture. The copy
    needed one line, `(void)m_activateBoundLoud;`, to compile: the commit's unused field breaks `-Werror`. The line was
    added in the copy only.
  - the whole `test_scene_units.exe` on the branch build: **202 of 202 PASS**. `test_units_extras` 18 of 18 (the totals line
    is still 1,080 bytes); `run_units_queue_test.py` OK, 0 failing (GAP END 2026-12-11 00:03 EST).
- **The totals line's field** (MC #39831 added `srv_units_scene.cpp` to the touches): ` activate=O/H/E/N/B/V` after
  ` work_restored=`. The six numbers are holds opened, ops held, ended by the clip's end, no clip, the bound, and ended by
  an event. In `activate_host` the spread gives `activate=1/1/1/0/0/0` and a reset alone `activate=0/0/0/0/0/0` `[C]`.
  The units totals line is now 1,101 bytes (limit 1,535; `totals_line_whole`, GAP #39876-#39882, 2026-12-11 00:04-00:07
  EST).
- **Not yet:** F2b. For the live check see section 6.

## 6. The live check of F1 and F2 (2026-12-11 01:25-01:55 EST, c5h-551-a) `[L]`

Set-up: the MC's GO #39797, SLOT #40035-#40062 on desk 0136. The instance is c5h-551-a (VP 5.5.1 in the mods form with
EUI, EXE 26577625), hidden, with a dialog watcher; no box came up. The drivers are `server/evidence/5461/liverun5461.sh`,
`arm5461.sh` and `live5461.sh` (branch `task-5461-civilian-work-pose`, record `server/evidence/5461/acceptance.txt`). The
pictures are in the Visual Checks feed under issue 5461, and the frame sheets come from `sheets5461.sh`.
- **The save:** S01 is S00 (section 2) plus two workers. R 131658 has a plain `MISSION_BUILD BUILD_ROAD` on 84,51 (2
  turns). Q 131659 has `MISSION_ROUTE_TO` from 46,46 to 47,48 under Quick Movement (its build is 1, the railroad's row, at
  turn 350). Each arm loads S01 in a new session, and `look()` gives the same camera at the default zoom.
- **After the load:**

  | Arm | Build | Farm, mine, road (R), Route To (Q) |
  |---|---|---|
  | stock | the copy's -ia DLL 5b131612 | all four **work**: the tools swing from frame to frame |
  | 0.1b8 | installer 0c155d8b, VP64Server.exe da4ba8db | all four **idle**: the tools are lowered, and the EXE's dust still plays on R's plot (fork #77's picture) |
  | 0.1b8 + F1 + F2 | only VP64Server.exe swapped, d72d6037 (`server/evidence/5465/srv5465.sh`: fa640f42e + the two diffs) | all four still **idle**, as in 0.1b8 |

- **F1 does not fix the player's case live.** The cause was not known at this check. *(Found offline 2026-12-11 03:3x:
  `UnitsHost::startDatabase` replaces the AnimFeed after the load's setup was taken, which wipes the kept work;
  section 7. The bullets below are kept as the record of this check.)*
  - F1's tests (section 4) feed the load's setup to a host whose pre-check and runner are already up.
  - Live, the core logs the end of the load's setup at 48.07 s (`load setup 1 ended ... 2656 unit events`). The
    pre-check ends at 64.26 s, and the controller starts at 66.26 s (frame 220, 770 units).
  - Where the kept work is lost between those two points is not known. The core hands its events to `AnimFeed::take` from
    its construction (`srv_units_scene.cpp` 551) `[C]`, so the gap is elsewhere `[I]`.
  - The units totals line (`work_restored=`, `activate=`) is written only at the render thread's clean end
    (`srv_render_host.cpp` 2951) `[C]`. The harness stop gave no such line, so the counter could not be read.
  - Next: record a live F1 load's feed (5222's `RECORD` route, `render_test_record`) and read it offline. Then write a
    failing-first test with the live order.
- **Turn change: NOT VERIFIED.** After a forced turn end in the stock arm, the farm worker, R and Q no longer existed,
  and the mine was done. The cause was not looked at `[I: these are Lua-made units]`. The other arms ran without the turn
  end (`TURN=0`). `turns.py end` also does not run the human's missions (runbook 3.5b).
- **The missionaries' spread (5465 F2): NOT VERIFIED live.**
  - In every arm the first frame (about 1 s after the order) shows the EXE's glow over the figures.
  - The next frames, 3 s apart, come after the 1.9 s clip of `activate_host` (section 5) and show the figures idle in
    every arm.
  - At this zoom, PrintWindow's cadence cannot show the clip. A check needs a close camera and a faster capture (a render
    bundle or the frame recorder).
- **Restored:**
  - VP64Server.exe back by hash, and the remover's exit was 0;
  - the CP DLL back to 5b131612 by hash, and `backup.py verify` returned 0;
  - DLC identical, and the autosave snapshot restored (36 files);
  - this check's saves moved to `C:/c5-64bit-work/5461/live2`;
  - `provision.py verify --full` ok, and the claim released at 01:54.

## 7. Why F1 missed live: a new AnimFeed after the load's setup (2026-12-11, branch `task-5461-live-order`)

Found offline by impl-5461 (the third worker, dispatcher-B #161) from section 6's logs and the code, with no new game
run. The recording that section 6 proposed (5222's `RECORD` route) was not needed for the cause.

- **F1's restore did run live, for 5 units only `[L, the F1 arm's server.log]`.** The controller's first frame logged
  `770 units held (775 events)` in the F1 arm and `770 units held (770 events)` in the 0.1b8 arm (same save S01, same
  770 units). The 5 extra events are F1's `action work` after the creates. The four test workers were idle, so their kept
  work was gone by the start. Logs: `C:/c5-64bit-work/5461/live2/c5h-551-a/logs-{b8,f1}-load/run/*/server.log`.
- **Where it is lost `[C code]`.** `UnitsHost::poll` calls `startDatabase` when the port gives a new unit database
  generation. `startDatabase` (`server/src/units/srv_units_scene.cpp`, after `m_core.setDatabase`) resets the
  controller with `m_animFeed = AnimFeed();`. That drops F1's `m_workKept` with the rest of the feed's state. UnitsCore
  keeps its pointer to the same member object, so later events go to the new feed.
- **The live order `[L, the F1 arm's server.log and render.log]`.** The times are seconds from the server's start:
  - 44.85: the feed pushes `kLoadBegin` at `ICvPlayer1::SetupGraphical(0)`;
  - 44.94: the render thread drains it (`units mode: load 1 begins`). The load's `setupGraphical` events (Created,
    Fortify, Work) come in the same burst `[I: posted within the same DLL call chain]`;
  - 44.98: the feed side copies the load's database (`units-1.1.db`, generation 1);
  - 45.04: the next `poll()` sees generation 1, and `startDatabase` begins (`pre-check started`);
  - about 47.59: `startDatabase` reaches the reset, after it opens the runner (the `city shot (5062)` line logged at
    47.594 follows the runner's open). The render thread is in this call from 45.04, so no drain falls between;
  - 48.07: the setup ends at the first event that is not a setup call (kind 24 of player 0);
  - 64.26: the pre-check ends;
  - 66.26: the controller starts (frame 220) and restores only the works taken after the reset.
- **Why F1's tests passed `[C]`.** `restorework_host` called `poll()` and waited for the pre-check BEFORE it fed the
  setup. So the setup reached the new AnimFeed. The live order is the reverse: the setup first, then the load's database.
- **The fix `[C code]`** (542d99ce8). `startDatabase` hands the old feed's kept work to the new feed with
  `AnimFeed::takeWorkKept` / `keepWorkFrom`. The rest of the reset is unchanged. `kLoadBegin` still clears the map, so a
  later load starts empty. The map holds only the newest load's setup and works taken after it.
- **Failing-first test** (d680b50cc): `restorework_host_live_order` in `server/tests/units/test_scene_units_restorework.inc`,
  registered in `test_scene_units.cpp`. It feeds `kLoadBegin` + Created + Fortify(0) + Work(0) (BUILD_ROAD, the shovel)
  BEFORE the host's first `poll()`, then waits for the pre-check and draws 75 frames. It expects the shovel and
  `work_restored=1`. With a stop or no work it expects idle.
- **GAP results `[C]`** (2026-12-11 03:51-04:0x EST, workstation, a light plain GAP beside LTO 5480 on the MC's #40195 /
  #40203: GAP START #40201, `gap5461b.sh all` below normal with `quietlock run --light` and `C5_JOB_CLASS=idle`, log
  `C:/c5-64bit-work/5461/gap4/gap-all.log`):
  - the branch (`task-5461-live-order` @5a8bdde5b, with main and 5465's branch merged) built with `build_units_tests.py`;
  - on that build `restorework_host_live_order` PASSES: the shovel in 70 of 75 frames from the controller's start, last
    `worker_euro_shovel.gr2`, `work_restored=1`. Stopped and no work: idle (0 of 75). The 8 other cases
    (`restorework_*`, `routework_*`, `afterwalk_*`, `activate_*`) PASS;
  - **failing first:** a `git archive` copy of d680b50cc (the case without the fix), built against the same c5render,
    FAILS at line 199: the shovel in 0 of 75 frames, `worker_euro_idlea/idleb`, `work_restored=0`. That is the live
    F1 arm's picture (section 6);
  - the whole `test_scene_units.exe`: **203 of 203 PASS**; `test_units_extras` **18 of 18 PASS** (`totals_line_whole`:
    units totals 1,101 bytes, extras 578); `run_units_queue_test` **OK** (0 failing, both inject negatives fail as they
    must). The whole GAP took about 12 min.
- **Not verified:** the live check of the fix (a SLOT); the turn change (section 6); the missionary clip (5465 F2,
  section 6).

## 8. The live check of the fix (2026-12-11 04:04-04:13 EST, c5h-551-a) `[L]`

Set-up: the MC's GO #40194, SLOT START #40211 on desk 0136, beside LTO 5480. The launch ran as `quietlock run --light`
with `C5_JOB_CLASS=idle`, as in the MC's #40199, because impl-5480's priority window held every launch. The instance was
c5h-551-a (VP 5.5.1 in the mods form with EUI, EXE 26577625), hidden, with a dialog watcher; no box came up. The claim
was under 5465, because 5461 is done on the queue. Drivers: `liverun5461.sh prep1` (the F1 check's S01 save and its
ids), `live5461.sh install` (0.1b8 for VP 5.5.1), `liverun5461.sh fx` (`arm5461.sh fx`, `TURN=0`), and
`liverun5461.sh end`. Work folder: `C:/c5-64bit-work/5461/live3`. The pictures are in the Visual Checks feed under issue
5461 (12 entries, vc-20261211-0409.. to 0411..).
- **The server:** VP64Server.exe 9d7357a1..., built by `server/evidence/5461/srv5461b.sh`: 0.1b8's fa640f42e + F1 +
  5465 F2 + the fix (542d99ce8's diff), pin 22a12e2bc, `--no-proxy`, swapped into the installed 0.1b8.
- **The controller's first frame:** `770 units held (822 events)`, so 52 works were restored. The F1 arm had 775
  events (5 restored) and 0.1b8 had 770 (section 7). The load's order was the same: `kLoadBegin` at 46.96 s, the
  pre-check started at 47.18 s, the setup ended at 49.01 s, and the controller started at 67.05 s (frame 213).
- **After the load, the four workers all WORK** (`sheets5461.sh`: the mean difference between frames in the centre box
  around the unit that `look()` centred; tools swing from frame to frame):

  | Worker | stock | 0.1b8 | 0.1b8 + F1 + F2 | **+ the fix** |
  |---|---|---|---|---|
  | farm 131654 | 8.21 | 0.72 | 1.54 | **8.47** |
  | mine 131655 | 10.53 | 1.89 | 2.36 | **10.02** |
  | R 131658, plain Build Road (fork #77's road worker) | 9.19 | 3.29 | 3.32 | **7.72** |
  | Q 131659, Route To under Quick Movement | 8.59 | 2.26 | 2.76 | **8.66** |

  The contact sheets (`sheet-fx-load-*.png`) show the road worker's shovels and the farm worker's hoes in a different
  pose in each frame, with the road's dust. **Report (1) is fixed live for a load.**
- **The missionaries (5465 F2): still NOT VERIFIED live.** As in section 6, the first frame of A's spread shows the
  EXE's glow over the figures, the later frames (3 s apart) show them idle, and B is gone. PrintWindow's cadence cannot
  show the 1.9 s clip.
- **The turn change: NOT VERIFIED** (`TURN=0`, section 6).
- **LOUD lines:** 4, the same kinds as in the F1 arm: three models-tap lines and one 0314 "Unit instance ... no longer
  live". None of them is about the unit controller.
- **Restored:** VP64Server.exe back by hash (da4ba8db), the remover's exit 0, the CP DLL back to the -ia 5b131612 by
  hash, `backup.py verify` rc 0, DLC identical, the autosave snapshot restored (36 files), this check's saves moved out,
  `provision.py verify` ok, and the claim released at 04:13.

## 9. Offline-equals-live bundle moved by the fix (2026-12-11) `[L]`

The live-order fix (8e63420dd) changes scene bundle C5H-0301-HUGE_0350: one modern-era Worker at the left edge holds its work pose from the load where the 2026-11-22 recording has it idle (8e63420dd^ equal 8/8 frames, 8e63420dd differs 8/8). The bundle carries a KNOWN_GAPS entry in 5461's name until its re-record (ticket 5492); unit-combat-server.md 18.108.
