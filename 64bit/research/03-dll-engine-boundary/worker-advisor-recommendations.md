# The worker advisor recommends a road or improvement that is already there (ticket 5477, fork #76)

Report: VP64 fork issue #76 (VP 5.5.1 with EUI, 2026-12-10): "build road graphic displays when road is already present".
The owner (2026-12-11): a long-standing known issue of Vox Populi, also for improvements, also without the patch.
Earlier reading of the same prompt: [unit-controller.md](../05-graphics-composition/unit-controller.md) 21.3 (b).

Source read (2026-12-11 01:00-01:30 EST, impl-5477): the VP 5.5.1 x64 pin 623567bc1 as checked out in
`C:/c5-64bit-work/5466/src-pin` (the pin plus ticket 5466's two notification-bound commits, which touch none of the
files below). VP64's own changes in `CvBuilderTaskingAI.cpp` are the `VP64_SPEED_P7` blocks (planning speed, verified
equal to the original by `VP64_SPEED_P7_VERIFY`); none of them is on the path below, so the path is VP's own
(confirmed [L] by the stock 32-bit arm of section 4, which shows the same stale recommendation).

## 1. The path from the DLL to the picture [C, source]

1. **Planning, once per turn.** At turn start `CvPlayer::setTurnActive(true)` invalidates a human player's homeland AI
   (`GetHomelandAI()->Invalidate()`). `CvGame::updateMoves` then calls `CvPlayerAI::AI_unitUpdate(true)` ->
   `CvHomelandAI::Update(true)` -> `PlanImprovements()` -> `CvBuilderTaskingAI::Update()` (route plots, canal plots,
   `UpdateImprovementPlots()`), which rebuilds `m_directives` and **clears `m_assignedDirectives`**.
2. **Assignment.** `CvHomelandAI::ExecuteWorkerMoves()` (from `Update` or `AssignHomelandMoves`) also takes a human's
   non-automated builders (worker, work boat, great people that build) and gives each the best remaining directive:
   `pBuilderTaskingAI->SetAssignedDirective(pBuilder, eDirective)` ("Assign non-automated worker to this directive").
   Automated builders execute theirs at once (`ExecuteWorkerMove`). Each directive goes to one builder only
   (`ignoredDirectives`).
3. **Re-planning mid-turn happens only when the player edits worker plans** (`CvBuilderTaskingAI::RefreshPlans`, from
   the worker-plan net messages), which keeps old assignments still in the new `m_directives`
   (`BuilderDirective::operator==` compares build and plot only) and re-assigns the rest
   (`CvHomelandAI::RefreshWorkerAssignments` = `ExecuteWorkerMoves(true)`). Nothing else touches
   `m_assignedDirectives` during the turn; it is not saved in the game file.
4. **The getter.** `CvLuaPlayer::lGetRecommendedWorkerPlots` (`Lua/CvLuaPlayer.cpp`) takes the first selected unit with a
   work rate, reads `GetBuilderTaskingAI()->GetAssignedDirective(pWorkerUnit)` and, when its build is not `NO_BUILD`,
   returns `{ { plot = <directive plot>, buildType = <directive build> } }`. **It does not look at the plot again.**
5. **The picture.** `(1) Community Patch/Core Files/Overrides/InGame.lua`, `OnUpdateSelection` (on
   `Events.UnitSelectionChanged`): clears the previous anchors, then, when `UI.CanSelectionListWork()`, calls
   `player:GetRecommendedWorkerPlots()` and shows each entry with
   `Events.GenericWorldAnchor(GenericWorldAnchorTypes.WORLD_ANCHOR_WORKER, true, x, y, buildType)` (unless the player
   turned tile recommendations off). The EXE draws the build's icon on that plot and its tooltip is the build's
   recommendation text ("I recommend you Construct a Road here! ..."). EUI has no caller of its own (no
   `GetRecommendedWorkerPlots` or `WORLD_ANCHOR_WORKER` under `(3a) VP - EUI Compatibility Files` or `UI_bc1`), so EUI
   players get the same `InGame.lua`.

## 2. Why it shows a build that is already there

**At planning time the planner never proposes a build that is already present** [C]:
- improvements: `AddImprovingPlotsDirective` skips `eImprovement == eExistingImprovement`; a pillaged one gets
  `REPAIR_IMPROVEMENT` with the repair build (its own "repair" text), and `KEEP_IMPROVEMENT` carries `NO_BUILD`;
- routes: `AddRouteDirectives` adds `BUILD_ROUTE` only when `getRouteType() != eRoute` and `REPAIR_ROUTE` (repair
  build) when the same route is pillaged; `AddRouteDirective` also needs `m_pPlayer->canBuild(pPlot, eRouteBuild)`,
  and `CvPlot::canBuild` refuses a route already on the plot (not pillaged) and an improvement already on the plot.

**Root cause [C, source; L section 4 on stock, 0.1b8 and the fix; I which trigger the reporter met]: the assignment is
a snapshot taken at turn start, and the getter returns it unchecked for the rest of the turn.** Any change to the plot after the assignment and before the
next turn start leaves the directive pointing at a plot that already has that road or improvement, and every
selection of that builder (each `UnitSelectionChanged`) shows the stale recommendation again. Changes that happen
during the human's own turn:
- another builder of the player completes the same build on that plot: `CvUnit::build` adds a turn's progress at once
  when a build mission starts with moves left (`CvUnitMission::ContinueMission` -> `UnitBuild` -> `build` ->
  `CvPlot::changeBuildProgress`), so a build with earlier progress, or one shorter than the builder's work rate (common
  from the mid game on: faster builders, policies), finishes mid-turn;
- a Route To (`MISSION_ROUTE_TO`) that lays several road tiles in one turn (the fork #51 screenshot showed a worker
  stack beside a road between cities: the shape this produces);
- great-person improvements, a builder of a stack the player split, a Lua mod's `SetImprovementType` /
  `SetRouteType`.

Builds that finish at the end of the turn (missions continued by the end-of-turn auto moves, `CvGame::updateMoves`
-> `AutoMission`) are seen by the next turn's planning, so they do not cause it.

## 2a. A separate case: the railroad-to-road downgrade (not changed by the fix; the owner may want it next)

[C, source; I how often] The planner can ask for a road on a plot that has the player's own railroad: a downgrade to
save maintenance when the plot is on a planned road but no longer on a planned railroad. `AddRouteDirective` returns
early only for a minor civ, a route built by the master of a vassal, or a route another team is responsible for, and
`CvPlot::canBuild` refuses only the same route type, so `BUILD_ROAD` on a railroad plot passes. The prompt then reads
"I recommend you Construct a Road here!" on a railroad tile, which a player reads as "a road is already there". It is
a deliberate AI choice, not a stale directive: the plot test of the fix allows it, so it still shows after the fix.
A fix would be a separate decision (for example never downgrade a human's route in the advisor, or a "Remove
Railroad" text for it); ticket 5477 leaves it as it is (MC #40031).

**Not the cause [C]:** the anchor clean-up in `InGame.lua` (it removes the previous list on every selection change and
on `UnitSelectionCleared` when the selection cannot work); the patch's renderer (it does not draw world anchors'
choice; the DLL is the stock builder logic, x64 build).

## 3. The fix plan (posted to the MC on the ticket thread, 2026-12-11; product code only after its OK)

DLL, VP64 fork, new branches off the pins (VP 5.5.1 x64 pin 623567bc1; the 0.1b8 x64 commit 22a12e2bc for the live
swap, as ticket 5466 did; a VP 5.4.8 branch only if the owner wants a 5.4.8 hotfix, D410):
- `CvLuaPlayer::lGetRecommendedWorkerPlots`: before returning the assigned directive, check it against the plot as it
  is now with the plot test the planner used to make it, `pPlot->canBuild(eBuild, ePlayer)` (`CvPlot::canBuild`:
  refuses a route or improvement already there and a repair with nothing pillaged); when it fails, return nothing (Lua
  already handles nil: no anchor). The plan (#40029) said `pkPlayer->canBuild`; the commit uses the plot test alone, so
  that nothing but the plot's state (no gold, no resource-count test of `CvPlayer::canBuild`) can hide a
  recommendation.
- Done (MC OK #40031, 2026-12-11 01:2x): VP64 fork branch `fix-5477-advisor-stale-x64` = pin 623567bc1 + a18d7fdad;
  `fix-5477-on-0.1b8` = 0.1b8's x64 commit 22a12e2bc + 7cd6d77aa (cherry-pick -x of a18d7fdad), for the live swap.
  Fork clone `C:/c5-64bit-work/5477/fork` (driver `server/evidence/5477/fork5477.sh`), fast builds
  `server/evidence/5477/build5477.sh b8|pin`.
- Read-only: no game state changes, so nothing differs between multiplayer machines (the getter runs only in the
  local UI) and no save format change. Cost: one `canBuild` per selection change.
- Not chosen: re-planning on a plot change (game state; the planner's full `Update` costs a route-planning pass) or a
  Lua-only filter in `InGame.lua` (would need the build-to-route/improvement mapping in Lua and fixes only that
  caller; the DLL getter covers every caller).
- After the fix the builder has no recommendation for the rest of that turn (it gets a new one at the next turn start
  or on a worker-plan edit), which matches what the planner would do: the stale plot no longer needs work.

## 4. Live reproduction and check [L, 2026-12-11 01:29-01:52 EST, impl-5477, MC GO #40033]

Copy `c5h-551-mpk` (F:, VP 5.5.1 modpack form, EXE build 26577625, Goldberg, hidden, a watcher per launch), driver
`server/evidence/5477/drv5477.sh` (phases in its header), Lua `probe5477.lua` (MODE probe reads; MODE stim gives one
recommended plot its build's result, then reads again), `setup5477.lua`, `prod5477.lua`. Raw output:
`server/evidence/5477/live/` (`probe-*.txt`, `setup.txt`, `F-boot-line.txt`).

Set-up: a copy of `MPK55-STD-T0019` (its human Aztecs have no city at T19): capital and a second city founded by Lua,
the early worker techs granted, 3 then 5 more workers spawned, cities given production, saved by Lua as
`C5477-SETUP-T21` (a copy is kept in `C:/c5-64bit-work/5477/live/inst-c5h-551-mpk/`). The read selects each builder
with `UI.SelectUnit` on one frame and calls `Player:GetRecommendedWorkerPlots()` on the next (from a one-shot
`Events.LocalMachineAppUpdate` handler); the stimulus is `Plot:SetImprovementType` / `SetRouteType` with the
recommended build's result, which is what a finished build sets.

| Arm | DLL | Stimulus | Result |
|---|---|---|---|
| S (stock) | the copy's own 32-bit VP 5.5.1 DLL (`5b131612...`, instance-aware build) | T21: mine on worker 131077's recommended (55,37) | 131077 still recommends `BUILD_MINE` at (55,37), plot has the mine: **stale** |
| S | same | T22 (after a turn end): road on worker 131083's recommended (55,37) | 131083 still recommends `BUILD_ROAD`, plot has the road (route 0): **stale**; the 7 other workers unchanged |
| B8 | 0.1b8 for VP 5.5.1 laid (x64 DLL `9dc38795...`, fork 22a12e2bc) | road at (55,37) for 131083, then mine at (57,35) for 131077 | both **stale**, and 131083 stays stale at the next read (every selection) |
| F | 0.1b8 with the fix's x64 DLL swapped in (`8aa44ba5...`, 22a12e2bc + 7cd6d77aa, fast build; boot line names it) | the same two | 131083 and 131077: **no recommendation**; the 6 others keep theirs (valid) |
| F | same | one turn ended (T22) | 6 of 8 workers get new, valid recommendations; 2 get none (no directive left for them); no stale |

Also seen:
- Loading `C5477-SETUP-T21` gives the builders their assignments at once (B8 and F probes right after the load equal
  S's at T22, the same directive per worker): the homeland AI plans on the loaded turn, even though
  `m_assignedDirectives` is not in the save [L].
- The planner re-plans at the next turn start: in S at T22 the mined (55,37) got a road directive instead of the mine,
  consistent with section 2 [L].
- Arm S met a continuable assert, `CvPlayer.cpp:34610 GetEndTurnBlockingType() == NO_ENDTURN_BLOCKING_TYPE, got 3`,
  when `turns.py` forced the end turn with the Lua-founded cities' production unset: a test artefact, closed on the
  MC's override (#40058); `prod5477.lua` queues production before each forced turn end since. Trap for others who
  found cities by Lua.
- Pictures (Visual Checks, issue 5477, DIAGNOSTIC): the advisor's icon could not be recognized over the plot in a
  half-size screenshot; the Lua reads are the evidence. Not verified: the stimulus by a real second worker's build or a
  Route To (the plot state they leave is the same as `SetRouteType` / `SetImprovementType` set).
