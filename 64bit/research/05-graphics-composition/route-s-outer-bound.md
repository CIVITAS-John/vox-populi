# Route S's outer bound in fork #85: a walk-held combat comes back behind the whole burst (ticket 5556, 2026-12-12)

Written 2026-12-12 19:44-20:xx EST by impl-5556 (account A), branch `task-5556-route-s-outer-bound` from main b2069ce15.
Offline only: no game, no live run. Marks: `[L]` the player's logs (read only), `[C]` code of main b2069ce15 or an
offline run of this branch, `[I]` reading. Clocks: proxy seconds are `vpproxy.log`'s; server seconds are `server.log`'s
(`render.log` has the same lines at wall time). Related: `unit-combat-server.md` 16.8 (the hold's bounds), 18.43 (0742,
the resumed record), 18.96 (5219, fork #49), 18.97 (5238, fork #55 and #56), 18.98 (5117, the end line), 18.99 (5257,
the stalled-queue bound and route B).

## 1. Result

**The server did play event 109038, 54.9 s after its take, last of a 21-fight burst; the hold's outer bound (44 s,
queue position 1) dropped it 11 s before that and disarmed route S.** `[L]` Its combat waited in the units feed behind
its attacker's walk (ticket 5066 (a)), came back 10.5 s after its take (ticket 0742's `resumed`) and the fight clock
appended it behind the 13 later fights it had queued meanwhile (`FightClock::add`: `fights_.push_back`). Under the AI
turn's barrier the clock plays its queue in that order, one fight at a time, so 109038 waited for all of them. `[C]`
The proxy had marked its hold *passed* (a later-taken fight started first, 5257's route B), so only the outer bound
applied, and it is computed from the queue position at the take as if the server played in take order.

Nothing was lost or missed: no clock refusal, no owner-0 end, no executor watchdog; the burst's one late result was
applied to its fight (`late=1 applied=1 late_fight=1`, `oz=0`). The server was
healthy and drawing (20 fights in 44 s); the bound fired on a server that was still working through its queue, which
D242 says it must not. **Not a crash**: the D118 popup `route-s-watchdog`, fights the EXE's way for the rest of the
process, and an AI turn held about 33 s at that fight before the popup `[I: the EXE's dispatch time of 109038 is not
logged; see 3]`.

**Fix (built by ticket 5557, 2026-12-12, section 6.1; was "proposed, not on this branch" in 5556):** `FightClock::add` puts a
resumed record in the DLL's order among the fights not yet started (after the last fight that started, before the first
later-seq one). On the recorded burst the fight then starts 14.8 s and ends 18.7 s after its take (bound 44 s). Failing-first
case, patch and results: `server/evidence/5556/` (section 6); as built: `server/evidence/5557/` (section 6.1). Same code on main b2069ce15 as in the player's build
(c1cf3e6f5: `srv_units_fights.{h,cpp}` and `proxy_combat_hold.cpp` unchanged since), so both VP lines carry it.

## 2. Inputs

Fork #85, reported 2026-12-12 19:14 EST: VP64 0.1b8h1 for VP 5.4.8 (the report's build line: repo c1cf3e6f5, DLL pin
fd3c5c9c0, built 2026-12-11), Steam EXE 26577625, VP 5.4.8 modpack + EUI, 22 civilizations, `ServerUnits` 1, Quick
Combat off. An AI war turn: Persia's first attacks after its declaration. Downloaded under D308 to
`D:/c5-64bit-work/fork85/in/` (outside git, untrusted, never committed): the report folder `report/x/20261213-000230-17644-1/`
(`vpproxy.log` 41,555 lines, `server.log` 8,023, `render.log` 205,920) and `save/save85.zip` (not used: the cause is read
from the logs). The player's paths in the logs are masked in everything committed.

## 3. The timeline `[L]` (`server/evidence/5556/timeline_5556.py`, output in `results/timeline-fork85.txt`)

Clock offset proxy - server: +0.554 s (median of 29 holds whose start the proxy logged; 0.528-1.421). Route S was
taken at server 145.7 s and stayed armed until the drop.

| proxy s | What |
|---|---|
| 6854.358-6856.761 | 28 takes in 2.4 s (positions 0-27). 109012 at position 0, **109038 at position 1, bound 44000 ms (due 6898.360)**, 109059 ... 109177 (2-13), later 109404 ... 110054 |
| 6854.47 | the server starts 109012 (a city's ranged attack, 1.13 s); OwnerEnd 6855.58 |
| 6855.64 | the server starts **109059** (position 2): 109038's hold is now *passed* (5257). The 13 fights 109059 ... 109177 had reached the clock at once (end lines: added at frames 424091-424101) |
| 6855.6-6864.9 | 109038's attacker (9/35589 UNIT_INFANTRY, a melee attack) walks; its combat (seq 262755) waits behind the walk in the feed `[C path; I which wait]` |
| 6864.64 | the server starts 109119 (position 7) |
| **6864.90** | **109038's record reaches the clock** (its end line: added at frame 424606, 17 frames after 109119's start; 10.5 s after its take), below the clock's last seq 263541: resumed, appended after 110054 |
| 6864.6-6909.2 | the clock plays 109119, then the 13 queued fights 109128 ... 110054 in add order, 1.1-4.6 s each, the next in the frame after each end |
| **6898.348** | **the outer bound drops 109038 after 44000 ms (queue position 1), "dispatch half"**: LOUD, route S DISARMED as one, 12 held fights released, the D118 report `route-s-watchdog` |
| 6897.85 (server) | the server reads DISARMED and sends no further trigger record; its clock goes on drawing the queue |
| 6909.25 | the server starts 109038 (Natural 3.873 s, ends server 6912.567 = proxy 6913.12): **54.9 s after its take** |

The session's counters at the disarm `[L]`: takes 41 (not visualised 1), drops 41 (OwnerEnd 28, watchdog 1, released 12),
started by the server 29, outer-bound drops 1, stalled-queue drops 0, `OwnerEnd for event id 109948, which has no hold` 1
(the executor's reset end at the detach, after the release). Server: `oz=0`, `late=1 applied=1 late_fight=1` from
01:56:45 (one late id, applied to its fight in the clock), `late_nofight=0`, no `the fight clock refused` line, `AnimFailed=4`
(none in the burst: server 2110, 5521, 8869 s); executor and effect player `watchdog 0`. Session totals: `fight_walk=38/275/0`
(38 combats waited behind a walk in the session).

**Questions of the ticket:**
- *The position-0 fight*: 109012, 1.13 s, started 0.1 s after its take; not involved.
- *The server's barrier*: every fight of the burst is `ai-turn` (the human watches: kCombatGameRead set, kCombatActiveTurn
  clear), so each waits for every fight before it in the clock's queue (`FightClock::frame` step (1)), `maxPlaying` 1. The
  barrier is right; the queue's order is not (section 4).
- *The render clock against the proxy clock*: +0.55 s, stable; it explains nothing of the 11 s.
- *Did the server play 109038 and the proxy miss its start or OwnerEnd?* No. The server started it 10.9 s after the
  disarm, when the proxy no longer listened (the trigger stream stops at the disarm). Its first record could not have come
  earlier: its fight had not started.
- *The EXE*: the drop found 109038's record in the dispatch half, so the EXE had walked the attacker and reached the
  fight's RunCombatSim, and waited there. Its arrival is what returned the combat to the clock, so the EXE waited from
  about 6864.9 to 6898.35 (about 33 s) `[I]`. Every EXE record behind 109038 waited too: the 8 other fights the server
  added late (109417 ... 109997, all passed, their walks behind 109038 in the EXE's queue) were played only after the
  disarm (end lines at server 6947-7013).

## 4. The cause `[C]` (main b2069ce15)

1. `AnimFeed::holdBehindWalks` (`server/src/units/srv_units_anim.cpp`, 5066 (a)): a combat whose attacker walks (or one of
   whose units waits in a walk's queue) waits by seq in `m_afterWalkCombats`; every op that names none of its units passes
   on, later combats included, and those are added to the fight clock at once. This is the only path that adds a drained
   combat in a later frame than its neighbours of the same drain: 109038 (seq 262755) came between 109012 (262735, added
   at frame 424091) and 109059 (262770, 424091) and was added at 424606.
2. At the walk's end `giveBackAfterWalk` gives the record back marked `resumed` (0742); `FightClock::add` takes it below
   the last seq (`resumedBelow`) and **appends it**: `fights_.push_back(f)` (`server/src/units/srv_units_fights.cpp`
   `FightClock::add`). The header still says "fights start in the DLL's call order" (`srv_units_fights.h`, first rule);
   0742 made the clock take such a record, not put it in that order.
3. `FightClock::frame` step (1) starts fights in `fights_` order; a barrier fight waits for every fight before it, so a
   resumed fight waits for every fight queued while it waited. Here 13 fights, 44.3 s.
4. The shell's hold (`proxy/src/proxy_combat_hold.cpp`, 16.8 / 18.99): the outer bound is take + 22 s x (1 + queue
   position), the position being the holds held at the take: it assumes the server plays in take order (the DLL's order,
   which is also the EXE's queue order). 109038 was marked *passed* at 109059's start and so kept that bound (route B:
   "a skipped fight keeps its outer bound"). Route B reads a passed hold as one the server skipped; here it was one the
   server had not yet been given.

**Why it needs a burst** `[C, I]`: the resumed fight is delayed by the sum of the fights queued while it waited. A walk-held
combat alone, or one that comes back while nothing later is queued, starts in the next frame (0742's case; the session had 38
walk-held combats and only 9 came back below a later fight, all in this burst: `results/timeline-fork85.txt`, last table).
The bound breaks when that sum exceeds 22 s x (1 + position) minus the walk: here position 1 (44 s), 13 queued fights of
1.1-4.6 s (44.3 s) after a 10.5 s walk wait.

## 5. Not the known outer-bound cases `[L, C]`

| Case | Its fault | Here |
|---|---|---|
| 0742, the owner's beta 4 game (18.43.1) | the clock refused a resumed record (no fight, no OwnerEnd) | taken (no refusal line); the fight played |
| 5219, fork #49 (18.96) | a walk no arrive ends: the second attack never reaches the clock (`fights` frozen) | reached the clock 10.5 s after its take; `fights` rose throughout |
| beta 7's live record 28407 (18.96, "The second record") | a late combat id lost in the walk wait: fight ends with owner 0 | `oz=0`; the one late id was applied to a fight (`late_fight=1`); the end line names event 109038 |
| 4740, S4 (16.12) | the sound executor's false watchdog swallowed the OwnerEnd of a started fight | executor `watchdog 0`; 109038 never started before the disarm |
| 5238, fork #55 (18.97) | a fight before the server took route S | route S taken at 145.7 s, the burst at 6854 s |
| 5257's stalled-queue bound (18.99) | a queue that stops moving for 22 s | the queue moved every 1-5 s; 109038 was passed, so not the head |

**Fork #56** (18.97: "takes 46 ... outer-bound drops 1, the drop after 44000 ms (the outer bound at queue position 1): a
second fight of a burst hours into a session", read there as 5219's class without the server log) has this case's
signature exactly: position 1, 44 s, deep in a burst. It may be this cause rather than 5219's `[I]`: its server log was
never read, and its files are not on the workstation. `unit-combat-server.md` 18.97's sentence should point here (left
for the MC: outside this ticket's touches).

## 6. The fix (proposal) and its failing-first case `[C]`

**The rule** (`server/evidence/5556/fix-proposal.patch`, `srv_units_fights.{h,cpp}` only): in `FightClock::add`, a record
taken below the last seq (resumed) is inserted after the last fight that has started and before the first later-seq fight
after it; a fight that started is never passed (it may name one of its units: the shares rule only looks at earlier
fights). Counted `resumedAhead` when it passes a queued fight. Every other add is `push_back` as before. Why this is the
right order: the DLL's call order is the EXE's queue order (queue B), the EXE waits at this fight's RunCombatSim while
the server plays fights behind it, and the shell's bound counts positions in that order. D242: no timer, no new wait;
the clock only plays first what the EXE is already waiting for. D255: a fault fix, no key (as 0742).

**The case** (`server/evidence/5556/fork85_clock_case.cpp`, built by `run_5556.py`): the product's `FightClock` driven by
the recorded burst (21 fights with their seqs, units, recorded seconds and add times; a test double plays each fight for
its recorded length), plus five small cases (a resumed fight in a barrier queue; one sharing a unit with a queued later
fight; one sharing a unit with a playing later fight in the human's turn, which must wait; two resumed in reverse order;
a resumed fight with nothing queued). The replay follows the recording: on main's clock 109038 starts 54.95 s after its
take (recorded 54.89 s), the first seven starts within 0.25 s of the recorded ones.

| Arm | Result (2026-12-12 19:5x EST, workstation, through quietlock; `results/run_5556-both.txt`) |
|---|---|
| main (this branch's `server/src`, = main b2069ce15) | **FAIL as expected**: 71 passed, 7 failed. 109038 starts 54.95 s, OwnerEnd 58.83 s (> 44 s); start order ... 110054, 109038; the small barrier cases start the resumed fight last |
| fix (`fix-proposal.patch` on copies) | **PASS**: 77 passed, 0 failed. 109038 starts 14.78 s (the frame after 109119's end), OwnerEnd 18.67 s; order ... 109119, 109038, 109128 ... |
| the clock's own suite with the patch applied (`run_units_fights_test.py`, reverted after) | PASS: `test_units_fights: 8105 passed, 0 failed`, the injected-failure arm exits 1 as designed (`results/fights-suite-with-fix.txt`) |

**Not run here** (for the fix ticket): the units suite (`test_scene_units`, notably `walkopen_later_combat_first`, which
expects c2 before c1: c2 has started by the time c1 comes back, so the rule leaves it unchanged `[I]`), ASan, the other
builders of `srv_units_fights.*` (runbook 2.10: trigger_scene, routes, emitter), RULE A, live.

**The proxy side is left as it is** (recommendation): with the clock fixed, a resumed fight waits at most for the fight
playing at its return, so the outer bound has room again (here 18.7 s of 44 s). A proxy change that defers a passed
hold's outer bound while the queue progresses would hide a server that skips a fight for good (route B's case) as long
as other fights play; the MC decides it if wanted. Residual `[I]`: the walk itself is not in the bound: a position-k fight
whose attacker walks longer than the slack of the fights ahead (k x 22 s minus their lengths) still meets its bound; no
such walk is known (here 10.5 s).

**Player mitigation until a build carries the fix** `[I: not run]`: Quick Combat on (no fights, no holds), or
`ServerCombat = 0`. After the popup the game goes on with stock fights; a reload of the game process arms route S again.

### 6.1 As built (ticket 5557, impl-5557, 2026-12-12) `[C]`

Branch `task-5557-fight-clock-resumed` from main f372dbc28. **The code is `fix-proposal.patch` as proposed** (comments
renamed to 5557; no key, D255; no proxy change): `FightClock::add` (`server/src/units/srv_units_fights.cpp`), when the
record is `below` (resumed, taken under the last seq): `at` = one past the last fight with `started`, then past every
queued fight of a lower seq; `resumedAhead` (`FightCounters`, `srv_units_fights.h`) counts the adds that pass at least one
queued fight; `fights_.insert(at)`. Every other add is `push_back` as before. A fight that started is never passed: in
the human's turn a later fight that shares a unit and already plays keeps the resumed one waiting (the shares rule looks
only at earlier entries).

**Tests** (`server/tests/units/test_units_fights.cpp`, namespace `resumed5557`, `testResumedInOrder*`): 5556's case file
moved in whole (the recorded burst with its 1/60 s frames and its own test double; the five small cases), plus
`resumedAhead` checks: burst 1, barrier queue 1, shares-queued 1, shares-playing 0, two reversed 2, empty queue 0, and
0742's refusals case 1 (its resumed 7 lands between the queued 5 and 11).

Results (2026-12-12 20:17-21:49 EST, workstation, every step through `quietlock.py run`, plain GAP #42337;
`server/evidence/5557/acceptance.txt`, `summary-5557.txt`):

| Check | Result |
|---|---|
| failing-first: the clock's suite with the moved cases on main's clock (git archive of the test-only commit d903c2f9a) | FAIL as expected: 16816 passed, 7 failed, all 7 in 5557's section; 109038 starts 54.95 s after its take |
| failing-first: `run_5556.py --arm both` on the same archive | rc 0: main FAIL (71/7), fix PASS (77/0) |
| the clock's suite on the branch, plain clang-cl and MSVC ASan | 16829 passed, 0 failed each; 109038 starts 14.78 s, OwnerEnd 18.67 s (bound 44 s) |
| `test_scene_units` whole (Release c5render) / its pytest runner | 237 of 237 (`walkopen_later_combat_first` and `_off` pass: c2 has started before c1 comes back) / 7 passed |
| `test_scene_units` whole under ASan (own ASan c5render, memcap 8 GB) | 237 of 237, no report (2902 s, peak 1830 MB) |
| rule A (`run_all.py`'s four suites, C: library copy, GO #42370) | not run by 5557: stopped by OWNER PLAYS #42550 before its turn; the MC runs `allb5557.sh ra` at the merge |
| units extras (six tests), unitfeed + `test_unitfeed.py` | 74 of 74 cases; 25 passed |
| trigger_scene branch vs main (git archive of f372dbc28), `run_trigger_scenes.py --effects` | 19/19 each; 0 files differ (dumps, CSV, effects CSV): no trigger scene has a resumed fight behind a queue |
| effect routes, trigger emitter, scene bundle tests, sceneshot `--smoke`, `build_server.py` (compile check, lock source) | rc 0 each |

Commands: `server/evidence/5557/allb5557.sh <prep|ff|f|2|x|a|ra> <worktree>` (its header lists the phases and the
environment; run a CR-stripped copy). The clock's suite alone: `python -I perf/quietlock/quietlock.py run --who <t>
--what "fights" -- python -I server/tests/units/run_units_fights_test.py --out <dir> [--asan]` (about 1 min with ASan).

## 7. Commands

- Timeline: `python -I -X utf8 server/evidence/5556/timeline_5556.py --proxy <report>/vpproxy.log --server <report>/server.log [--event N]`
  (any report with `fight end (5117)` lines: also lists every fight the clock added after a higher-seq fight, with its take,
  bound, take -> start and the start the fix would give).
- Case, both arms: `python -I perf/quietlock/quietlock.py run --who <t> --what "5556 clock case" -- python -I -X utf8
  server/evidence/5556/run_5556.py --out C:/c5-64bit-work/<t>/run [--arm main|fix|both]` (about 30 s; exit 0 when main
  fails and the fix passes).

## 8. Not verified

Live (no instance run; a reproduction needs an AI burst in which a walking attacker's combat returns while at least
two fights of 22 s total are queued behind the barrier: a save just before Persia's turn would do, the player's save is
just after it); which of the two waits held 109038 (its attacker's walk or a fighter's waiting queue: no log names it);
the EXE's own dispatch time of 109038; fork #56's cause.

## 9. A standstill of the game's main thread is not the server's delay (ticket 5778, 2026-12-18)

Written 2026-12-18 by impl-5778 (account B), branch `task-5778` from main 766c40e3c. `[L]` the logs of one live run (read
only, not in git): released 0.1b9h1 43-civ, EXE build 26577625, a huge map at turn 645, 2026-12-18, seen in one of three
loads. `[C]` the code of that main. Clocks: proxy seconds are `vpproxy.log`'s, server seconds `server.log`'s.

### 9.1 What happened

A fight was held, the server had started it, then the game's main thread showed no frame for 36.5 s. In its first frame
after that the hold's watchdog dropped the fight (22 s by the wall clock), route S was disarmed for the session and the
player got the error box `route-s-watchdog`. No crash; from there on the EXE drew the fights.

| Clock | What |
|---|---|
| proxy 176.604 | take of fight 52295 on the game-core thread, queue position 0 |
| proxy 177.187 | the server's first record of it is read: the 22 s run from here |
| proxy about 177.7 | the main thread's last frame (the 36th since the take; the compositor's `thaw` line: no clock read for 36.5 s before a Present) |
| server 178.03-213.66 | the server's render thread lives and polls, but draws nothing (`draws` stays 4254) |
| server 213.688 | its first frame after that: the fight ends, `Natural after 37.547 s (frames 2830-2864)`, its OwnerEnd is written |
| proxy 214.2398 | the next frame hook, at most 36 ms later: drop after 37,641 ms (36 frames), then `OwnerEnd for event id 52295, which has no hold`, then DISARMED, all within 0.05 ms |

- **Who measures `[C]`:** only `ProxyCombatHold::OnFrame`, on the main thread, once per frame, with `GetTickCount`. No other
  thread counts frames, so passing frames are a usable clock.
- **The order in one frame `[C]`:** the hold (drops and bounds), the sound executor (the only reader of the trigger stream
  for the hold: it passes `FightStarted` and `OwnerEnd`), the effect player, route S. An end that waits is read after the
  bounds are judged.
- **The fight had not ended in time `[L]`** (the ticket first said it had). The server draws only the frames the game asks
  for, so its fight clock stood still as well, and its first frame after the standstill took the whole gap as one step. The
  end was waiting only because the thread came back in the middle of a frame. Had it stopped at another point, the end would
  have come a frame or two after the judgement. So reading first is not enough; not counting the standstill is the fix.
- **What the standstill was `[L, the cause I]`:** a disk that did not answer. The server's log writer had one write of
  35,629 ms that ended at 213.660, and a once-a-second thread of the compositor wrote nothing in the same interval. Those
  writers are victims of the stall, not its cause: an LTO link ran on the machine at that time. What the main thread itself
  waited for is in no log. It was not the proxy's own log: a line gets its time before its write, and no main thread line
  has a time in the gap. An open leader's screen alone does not do it (another run had one open for about 6 minutes). The
  same stall class: `../06-tooling-and-workflows/multi-client-on-one-machine.md`, "C: stood still" (24.2 s of a main thread).

### 9.2 The fix `[C]`

*(5798, 2026-12-19: `MovePast` and `NotCounted` are gone; the same rule now lives in the clocks of `proxy_fight_bounds.h`, section
13.2. The times of a server that draws no more are unchanged; a fight taken in the middle of a standstill is let go up to 1 s
later than written here.)*

`proxy/src/proxy_combat_hold.{h,cpp}`, and the glue of `proxy_sound_exec.cpp`. A fault fix: no key (D255).

1. **A step between two frames counts at most `kStandstillMs` = 1000 ms** against a bound (`MovePast`, `NotCounted`). All
   three bounds move past the rest: the started fight's, the outer one, the stalled-queue one. A hold taken or started inside
   the step is charged only from there. The same rule and value as ticket 0997's `kFreezeGapMs` (`shell/composite/lk_hung.h`)
   and the server's `kLoadWaitStepCapMs`; route S's arming window has had it since 4730 (250 ms). No shared constant: the
   modules share no header otherwise.
2. **The waiting messages are read before a bound is judged.** In a frame where a bound is due, the hold first calls its
   reader (`SetEndsReader`; the product's is the sound executor's own step, `ReadWaiting`), then judges, in the same frame.
   In every other frame nothing changes, so an ordinary fight is let go in the same frame as before.

**The outer bound stays (D118, D242).** While at least one frame a second passes, every millisecond counts as before, so a hung
server is noticed after the same 22 s. Slower frames count 1 s each, so a hold always ends. A server that stops the frames
themselves is ended by the compositor's 30 s rule (0691, `server-hung`), which this does not touch.

New in the log: `combat hold: no frame for N ms while K fight(s) were held: the game's main thread stood still, the bounds count
1000 ms of it`, and in a drop line `(N ms of it a standstill of the main thread, not counted)`.

### 9.3 Tests

New cases in `proxy/tests/combat_hold_stall/combat_hold_stall_test.cpp` (the hold alone) and
`proxy/tests/route_s_stall/route_s_stall_test.cpp` (through a stand-in trigger stream, the real sound executor and route S). In
`combat_hold_test.cpp` the clock jumps of 22 s and more between two frames became frames: such a jump is a standstill now.

| Case | Main's proxy | With the fix |
|---|---|---|
| no frame for 36.5 s, OwnerEnd waiting | drop, disarm, report | the end counts, route S stays, the next fight is held and ends |
| the same, OwnerEnd five frames later | drop, disarm, report | the same as above, although the executor's own 22 s watchdog has stopped the sounds |
| really stuck, frames passing | disarm 22 s after the start | unchanged |
| a standstill, then really stuck | dropped in the first frame | 22 s after the start with 1 s of the standstill counted |
| the end waits in the frame in which the bound is due, no standstill | drop, disarm | the end counts |
| three fights in the queue, 100 s and 60 s without a frame (also with the clock passing 0) | drops | none; all three play to their ends |
| the outer and the stalled-queue bound after a standstill; a take in the middle of one | dropped in the first frame | the rest of the 22 s after the restart |
| frames of exactly 1 s, stuck | drop at the 22nd frame | unchanged |
| frames of 3 s: a stuck fight; two healthy fights of 20 frames each | drops | the stuck one at the 22nd frame; the healthy ones play to their ends |

Results (2026-12-18 18:23-18:25 EST, workstation, plain GAP #48592, through `quietlock.py run`;
`server/evidence/5778/summary-5778.txt`):

| Check | Result |
|---|---|
| failing-first: the new cases against `proxy/src` of main 766c40e3c | FAIL as expected: hold 14 of 116 checks, route S 21 of 62 |
| each half of the fix taken out on a copy | FAIL as expected: without the reader 3 + 6 checks, without the step rule 20 + 9 |
| `test_combat_hold_stall.py` (proxy toolchain and MSVC ASan) | 14/14; hold 128/128, route S 62/62 in each |
| `test_combat_hold.py`, `test_route_s.py` (both toolchains) | 15/15 (179/179, with the build table 198/198); 9/9 (280/280) |
| `test_sound_exec.py`, `test_effect_player.py`, `test_report_nonfatal.py` | 12/12, 12/12, 14/14 |
| `build_proxy.py` (release) at the lock's DLL commit | OK in 45 s |

Commands: `server/evidence/5778/suites_5778.sh` (a CR-stripped copy; about 2.5 min). One suite against older sources:
`test_combat_hold_stall.py --scratch <dir> --src <copy>/proxy/src --before-5778 --no-asan`.
The glue line that registers the reader (`ProxySoundExec::Init`) is compiled by the proxy build only; the tests register a
stand-in of the same two lines.

### 9.4 What else ends route S for the whole session (a list; the decision is the MC's)

`DisarmAsOne` and `Fallback` in `proxy/src/proxy_route_s.cpp`. Each shows the player one error box, once per process.

| Place | Cause | One lost fight, or a real fault? |
|---|---|---|
| `route-s-watchdog`, started bound | a started fight without an end for 22 s of frames | often one lost end (4740, 5219, beta 7's owner 0): the next fights would play. **Since 5783 (section 11) only the second such loss** |
| `route-s-watchdog`, outer bound | a fight never started within 22 s x (1 + position) | often one fight the server skipped or queued late (5556): the next fights would play. **Since 5783 only the second such loss** |
| `route-s-watchdog`, stalled-queue bound | nothing starts or ends for 22 s with a fight waiting | the server's fight queue stands still (5257): the next fights would most likely wait too |
| `route-s-combat-hold-fault` | a check of the EXE's queue or record failed at a take or a drop (`combat-hold-queue`, `-cs`, `-walk`, `-record`, `-counter`) | a real fault: the layout is not what it should be, nothing may be written any more. One record with a counter of 0 at the drop is the mildest of them |
| `route-s-sound-exec-fault`, `route-s-effect-player-fault` | an access fault in the EXE's audio or effect queue, or the reader is no longer attached | a real fault; without the sound executor no end reaches the hold |
| `route-s-combat-bit` at the engagement | the EXE's Combat bit does not have the value `config.ini` gives | a real fault, before any fight is held |
| `route-s-not-taken` | the server refused, or read no answer before its first fight | per load, not per fight. The server asks again at the next load, but the shell's answer then stays "disarmed" |
| `route-s-server-died` | the server process ended | the session's D33 route ends the game anyway |
| before the first fight (`Fallback`): a part refused, no answer within 5 s of step time, the bit cannot be cleared, the server died or did not take route S while arming | the route never came up | a real fault, no fight is lost |

**Decided (the MC, 2026-12-18) and built: section 11.** The recommendation it followed `[I]`: only the first two rows are a reason for one fight, not for a session. Proposal: let the first drop by
the started or the outer bound release that one fight with a LOUD line and no box, and disarm at the second such drop within a
short time (or at once when two fights are lost in a row). The player then waits 22 s at most twice. The rule "a player never
waits 22 s twice" (`proxy_route_s.h`, until 5783) was the reason it was as it was. The other rows should stay.

**A single skipped LAST fight still ends combat for the session:** when the fight the server skipped is the last one of a queue
(position 1 or more, nothing taken after it), the third row's bound drops it, not the second's. A report of one lost fight with
`the stalled-queue bound` in its line is this case, and it is decided, not a fault of 5783.

### 9.5 Other clocks that a standstill can trip (a list; nothing changed)

Judged on the wall clock right after a pause:

| Place | Bound | What a standstill does |
|---|---|---|
| sound executor, `Housekeep` (`proxy_sound_exec.cpp`) | 22 s without a record of a fight | after a standstill with no record waiting: LOUD, that fight's sounds are stopped and its later ones dropped. The end still reaches the hold (4740); tested here |
| effect player, `Housekeep` (`proxy_effect_player.cpp`) | 22 s without a record; 25 s of age for a lasting effect | the same for that fight's effects |
| the server's fight clock (`FightClock::frame`) | 12 s / 20 s | the first frame carries the whole gap as one step: the fight jumps to its end. The stock simulation also adds the frame time it is given, with no limit in its own loop (`combat-choreography.md`, the loop at 0x774FE0 `[C]`); *corrected 2026-12-18 by 5786 `[C]`: the EXE does limit it before that call, to 0.2 s a frame, so a stock fight goes on where it stood and the two do **not** agree: [frame-time.md](../02-exe-internals/frame-time.md) 1 and 4 (was: "was not read. If it does not, the two agree")* |
| model layer's open, `checkOpen` (`srv_models_mode.cpp`) | 60 s without progress | **fixed by ticket 5784, section 10.** Was: a disk that does not answer for 60 s while the game loads ends the game with the D118 report. The stall here was 35.6 s |
| compositor's model fog, `WaitTick` (`fow_models.cpp`) | 30 s with at least 60 map frames | **fixed by ticket 5784, section 10.** Was: a standstill over 30 s after the first 60 frames and before the first mask ends the wait at once; with a section there, that ends the game |
| farm fields' ids (`srv_farmfields.cpp`) | 20 s after the first plot table | one false LOUD line; the ids are still taken when they come |
| compositor's farm hold (`farm_guard.cpp`, `Hold`) | 20 s / 5 s | a building is placed at its plain point |
| background save (`proxy_bgsave.cpp`) | 15 s wait, 30 s worker | the save stays stored uncompressed; nothing is lost |
| Lua bridge's drain (`proxy_ui_bridge.cpp`) | 10 s without a drain | one more install of the listeners, when a Lua call comes before the first drain |
| turn status (`proxy_turnstatus.cpp`) | 10 s without a frame hook | during the standstill a status call from another thread is made at once on that thread, which is what ticket 5455 avoids otherwise |
| boot (`proxy_rt.cpp`) | `connect_timeout_ms` 60 s | a machine that sleeps during the boot fails the boot; no game is lost |

Already safe, the pause is left out: the compositor's lockstep, held run and stale rules (0997), route S's arming (4730), the
server's decal, shadow, ice and forest load waits (`LoadWaitClock`, 0958/0961) and its fog's own time (0429).
The two that could end a game were the model layer's open and the model fog's wait (both fixed, section 10). Section 10.5 adds
one this list missed: the proxy's limit on a server answer.

**Can the main thread wait for a log's disk write? `[C]`** The server's and the compositor's writers: no, a full queue drops lines
(5054, 0898); only a LOUD line of the compositor is written by its caller, after the writer's batch. **The proxy's own log: yes.**
`LogRaw` (`proxy_rt.cpp`) writes every line with a plain `WriteFile` on the calling thread under one lock, so a main thread line
waits for the disk, and also for any other thread that is inside its write. *Corrected by ticket 5785 (2026-12-18): no longer;
the proxy's log has a queue and a writer thread too (`../03-dll-engine-boundary/proxy-design.md` 44).*

### 9.6 Not verified

Live: no run was made with the fix. The cause of the main thread's wait. *(Answered 2026-12-18 by 5786: the stock fight does not jump after a pause,
[frame-time.md](../02-exe-internals/frame-time.md).)*

## 10. The two load waits that a standstill ended (ticket 5784, 2026-12-18)

Written 2026-12-18 by impl-5784 (account B), branch `task-5784` from main e68002783. `[C]` that main's code and this branch's
tests; no game was run. A fault fix: no key (D255).

### 10.1 What each wait waits for, and what a standstill did `[C]`

| | Model layer's open (server, `srv_models_mode.cpp` `checkOpen`) | Model fog's wait (compositor, `fow_models.cpp` `WaitTick`) |
|---|---|---|
| waits for | one worker thread: the database copy, the library's files, the art, the wire index, the programs (`ModelLayer::open`, no helper threads) | the server's first fog mask |
| judged on | the server's render thread, every poll | the game's main thread, every map frame without a mask |
| clock before | wall time since the last progress | wall time since the first map frame, less the EXE's boxes |
| progress | the worker's cycle count grew since the last poll | not looked at |
| bound before | 60 s | 30 s and 60 map frames; 180 s with fewer |
| the judging thread alone stands 40, 70, 120 s | no end: the worker's cycles are read before the bound in the same poll | after 60 frames each of them ended the game in the next map frame, if no mask was there. Often none can be: the server draws only the frames the EXE asks for |
| the working side alone | 40 s no end; 70 and 120 s ended the game, also for **one read that hangs** | the exact lockstep holds the main thread meanwhile, so the same as the row above once the server is back. A dead or hung server is ended by 0691 (30 s) and the process watch |
| both | 40 s no end; 70 and 120 s ended it in the first poll, unless the worker ran before it | as the first row |
| the player meanwhile | the bit is not set, so the EXE draws the cities and landmarks itself: the stock picture, the game goes on | the models read the white mask (no fog tint on them) |

**A hung read and a dead thread.** The thread's handle tells dead from alive at once. "Alive and inside a read the system still
works on" cannot be told in general: the game's packs are memory mapped (`render/src/gamefs/fpk.cpp`), so a read that hangs there
is a page fault, which `GetThreadIOPendingFlag` most likely does not count as the thread's I/O `[I]`. So the rule does not
ask for a read; it asks whether the worker lives.

### 10.2 The fix `[C]`

1. **The open's bound runs on the writer's step clock** (`step()`, ticket 0641, there for the bits already): a poll or a drawn
   frame adds at most 250 ms (`ModelOpenCounters::idleMs`). A standstill of any length costs 250 ms.
2. **The bound for a living worker is 300 s** (`render_models_open_stall_ms`, was 60 s): 8 times the longest single disk stall
   seen (35.6 s, section 9) and 5 times the old value. Waiting costs the player nothing visible, and an open that progresses slowly
   may take any time already (0947). The price: a worker that hangs for good is reported 4 minutes later.
3. **A worker that ended without a result fails the open at the next poll** (`ModelsScene::sampleOpen`, the thread's handle).
4. **The fog's wait adds its time step by step, at most 1 s per step between two map frames** (`lkhung::HeldStepMs`, ticket
   0997's rule, as 5778's). The box time is left out of the step first.

**The last bounds.** Open: 300 s of steps; a server whose loop itself stalls at every step ends it after 1201 steps. Fog: 30 s and
60 map frames; while a map frame a second passes nothing changed. Slower frames count 1 s each, so the wait ends at the 60th map
frame. The slow-load bound of 180 s (0491) stays in the code, but with the default keys fewer than 60 frames no longer reach it.

In the logs: the open's fatal text gives the counted time and the time by the clock; the compositor writes `fow_models: no
map frame for N ms in the wait for the first mask (...): 1000 ms of it count` (the first five of a wait).

### 10.3 Tests

| Case | Main | With the fix |
|---|---|---|
| open, stand-in clock: both sides stand 40 s, 70 s, 120 s, 8 h | ends from 70 s on | no end, both bits |
| open: the render thread alone, the same gaps | no end | no end |
| open: one read of 70 s, 120 s while the server's loop runs | ends | no end, both bits |
| open: a standstill, then a worker that hangs for good | ends at once | ends 299-301 s after the standstill |
| open: a server loop of 5-s steps, the worker hung | ends at the 13th step | ends at the 1201st |
| the module with a real worker thread: server loop and worker stand twice the bound, then the read returns | ends | no end, both bits |
| the module: the worker thread ends inside the open | ends by the bound | ends at once, naming it |
| fog, the stand-in host really suspended for 9 s (wait 6 s), the mask 1 s later | TIMEOUT | the mask is swapped in |
| fog, the same, never a mask | TIMEOUT at once after it | TIMEOUT after 6 s of counted time |

Results (2026-12-18 20:02-20:21 EST, workstation, plain GAP #48986, through `quietlock.py run`;
`server/evidence/5784/summary-5784.txt`):

| Check | Result |
|---|---|
| failing-first: the new cases against main's four server sources | FAIL as expected: `mode_install_bound`, `scene_failures` |
| failing-first: the two fog cases on a composite with main's `fow_models.{cpp,h}` | FAIL as expected, 2 of 2: TIMEOUT in the first frame after the standstill |
| each part taken out on a copy: the step clock; the 300 s; the dead worker | FAIL as expected, each on its own cases |
| `test_models.py` plain and MSVC ASan | 44/44 each, no report |
| `test_fow_models.py` plain and ASan | 35/35 each (478 s and 486 s side by side), no report |
| `test_model_filter.py -k "each_bit_drops or word_cleared"` (the EXE's draws pass without their bit) | 4/4 |
| `build_server.py --config release` at the lock's DLL commit | OK in 162 s |

**What the player sees while an open hangs `[C, two tests; live I]`:** the EXE's own cities and landmarks. `mode_install_bound`
checks that the mode word is not written once in a 120-s wait; the model filter's cases that a class without its bit is not dropped.

**A test that depended on the machine's timer.** `scene_full_path` failed four times in these runs, also on main's sources, and
passed 18 of 18 alone a few minutes later: it counted 30 loops of `Sleep(2)` where 300 ms must pass. It goes
by time now, in ticket 5728's words, which epic 5671's branch has too.

Commands: `server/evidence/5784/suites_5784.sh` (both chains, about 20 min) and `second_5784.sh` (CR-stripped copies).

### 10.4 Not verified

Live: no run was made, so the picture while an open hangs is inferred from the two tests. A real hanging disk read (the tests block the worker on an event). That `GetThreadIOPendingFlag` does not see
a page fault (not used). Wine: the suspended-host case ran on Windows only.

### 10.5 The list of 9.5 checked again `[C]`

Searched: every fatal step of the server's render host, every wait bound (`*WaitMs`, `*HoldMs`, `*StallMs`, `*LimitMs`) of `server/`,
`shell/` and `proxy/`, and the IPC library. The rest of 9.5 stands. Two more, nothing changed:

| Place | Bound | What a standstill does |
|---|---|---|
| **the proxy's wait for a server answer** (`clientCallTimeoutMs`, `ipc/src/wait.cpp`, bug 0113) | 600 s of wall time for each wait inside a call | **can end a game:** a computer that sleeps longer than 10 minutes while the EXE is inside a call (an AI turn) finds the limit passed at its first check after waking, unless the answer is there already. Worth a ticket of its own |
| the frame ring's GPU wait in CPU-sync mode (`shell/frame/ring_sink.cpp`) | the later of 2 s and the frame's lockstep deadline (30 s); since ticket 5927 (2026-12-21) in the render thread's running time | a standstill inside this wait gave that frame up if the GPU had not finished at the first look after it. Followed by ticket 5927 (10.6, 2026-12-21, `[C]`): the camera is drawn again (5167) and an ordinary GPU publishes it, nothing ends; a GPU slower than 2 s a frame never published it again (its deadline was past) and the game ended after `lockstep_hung_ms` of the composite's running time. Fixed: the limit counts running time. (Was: "whether it then ends was not followed `[I]`".) |

### 10.6 The frame ring's GPU wait across a standstill (ticket 5927, 2026-12-21)

Written 2026-12-21 by impl-5927 (account A), branch `task-5927-ring-sink-standstill` from main ea6a3246f. Offline only (the
owner was playing): no game, no GPU, no live run. `[C]` the code of main ea6a3246f and the offline test below; `[I]` reading.

**What happened to a frame whose wait a standstill interrupted, before 5927 `[C]`.** Frame F of exact lockstep (the default
`lockstep_mode=exact`); the ring in CPU sync (`ring_sync=cpu`, or a driver that refuses the shared fence: Wine and Proton,
VMware SVGA 3D, K55); the server's render thread inside `RingSink::end()`'s wait for F's GPU; the composite inside
`LkExactWait` for F. The whole machine stands still (a sleep, a paused VM) for longer than the wait's limit.

1. The composite has written F into the publish block with `deadlineQpc` = publish + `lockstep_hung_ms` (30 s;
   `LkWritePublish`) and waits in `LkExactWait`, which has no deadline of its own: it ends when F is ready, the server is
   dead, or it is hung (`lk_hung.h`). The EXE holds still for F, so no new camera is published.
2. The sink's wait compared wall QPC with the later of f0 + 2 s and `deadlineQpc`, and read the device's removed reason
   every 100 ms of wall time (5235).
3. After waking, its first look: the GPU done (F was submitted and flushed before the standstill): F is published, nothing
   happens. Not done yet: the removed reason is read first (100 ms have long passed); a device removed over the resume is
   DeviceLost and rebuilt (5235's path). Otherwise the limit has passed: `ring sink: GPU wait for frame F failed (0x00000001)
   after T ms`, the slot abandoned, `drawErrorsTotal` + 1, `SinkStatus::Error`.
4. The host (`srv_render_host.cpp` `DrawFrame`): `sinkErrors` + 1 and `NotPublished` (5167): the scene is marked dirty and
   the same camera is drawn again, the first three times without the pacing wait.
5. The redraw reads the same publish block: still F, its `deadlineQpc` now in the past, so its wait's limit is 2 s.
6. The composite's first pass after waking sees a gap over 1 s (`kFreezeGapMs`) and moves its clocks past it; the
   heartbeat's age counts from the later of the heartbeat and the wait's moved start (0997). Its 30 s run from the wake.
7. An ordinary GPU finishes the redraw within 2 s: F is published and taken exactly. **Nothing ends; one frame is drawn
   twice.**
8. **A GPU slower than 2 s a frame** (VMware SVGA 3D: 1.3-2 s frames for seconds at a time, K55): every redraw of F was
   given up at 2 s. Before the standstill the deadline carried such a frame (5167); after it the deadline was gone for good,
   because the composite does not publish F again. The busy rule (0922) carries the composite's wait only while the block
   says busy: between two redraws the render loop ticks, and the block says not busy for up to 500 ms
   (`VPFRAME_BUSY_AFTER_MS`) of every 2 s, which the 10-ms checks see. So after `lockstep_hung_ms` (30 s) of the
   composite's running time with no frame: `LKX_HUNG_NOPROG`, the LOUD hung line, the proxy's failure route (D118, D240):
   **the game ended.** `[C]` by reading the code; that a real driver is that slow after a resume is `[I]`.

**The fix `[C]`.** The wait is `CpuWait` in `ring_sink.cpp`: a template over the GPU's answer, the removed reason and the
clock, which `end()` calls with the device and QPC. Its limit counts the render thread's running time with
`ipc/src/run_clock.h` (ticket 5789's rule): one step of the spin counts at most 1 s. The limit itself is unchanged: 2 s,
or up to the deadline (`deadlineQpc` - f0 at the wait's start) when that is later. The removed reason is still read every
100 ms of wall time, so a device removed over the standstill is found at the first look after it. A GPU that never
finishes is still given up: after the limit in running time, at the latest after limit / 1 s standstills of any length.
Lines (`server.log` / `render.log`): `ring sink: GPU wait for frame F was not run for X s (a standstill ...); 1 s of it
counted, C ms of running time of its limit L ms (ticket 5927)` (the first 3 of a wait); `ring sink: GPU of frame F done
after T ms, C ms of running time (n standstill(s) not counted; ticket 5927)`; the failed line gains `, C ms of running
time (n standstill(s) not counted; ticket 5927)` after its `after T ms`. Lines without a standstill are as before, and so
are the prefixes `shell/tests/test_join_ring.py` reads.

**Tests (offline, 2026-12-21) `[C]`.** `shell/frame/tests/test_cpu_wait_clock.cpp` compiles `ring_sink.cpp` in and drives
`CpuWait` with a stand-in GPU (done at a clock value, or never, or failing), a stand-in removed reason and a stand-in clock
(1 ms a pass; a standstill is a jump of the clock between two reads), the 5789 pattern (no seam in the product). 15 cases:
eight without a standstill (5167's and 5235's behaviour unchanged: 2 s, the deadline, a 2.5-s GPU under lockstep, the
removed device within 100 ms, the test switch, a failed query, a deadline already past at the wait's start keeps 2 s) and
seven with one (a minute's sleep under lockstep with the GPU done 50 ms after it; an hour's sleep in the 2-s wait; a
minute's sleep and then a 2.5-s GPU; a GPU that never finishes after an hour's sleep, given up after 30 s of running time,
3,629 s of wall time; the same in the 2-s wait; standstills back to back, given up after 30 standstills and 30.5 s of
running time; a device removed over the sleep, found at the first look after it).
Commands: `bash server/evidence/5927/runs_5927.sh <worktree> <out>` through `quietlock.py run` (about 2 min): red, green,
green under ASan, and `ring_sink.cpp` with the server's clang-cl flags; results `server/evidence/5927/summary-5927.txt`.

| Run (2026-12-21) | Result |
|---|---|
| red: the test against the wait moved into `CpuWait` but counting wall time (cd480e517, as on main), x64 and x86 | FAILS as it must, 6 of 15 cases each: the six standstill cases whose outcome changes (the frame given up at the first look after waking; a GPU that never finishes given up at its wall deadline). The device removed over a sleep and the eight cases without a standstill pass |
| green: the branch (31c02abad), MSVC `/W4`, x64 and x86 | 15/15 each, exit 0 |
| green under MSVC `/fsanitize=address`, x64 and x86 | 15/15 each, no report |
| `ring_sink.cpp` alone, clang-cl 19.1.7 with the server's flags (`-m64`, C++14, `/W3 /WX`, `/O2`) | compiles, no warning |

**Not verified.** No live run: neither a real sleep nor a paused VM, and no slow GPU (the owner was playing; no game was
started). How fast a real driver finishes after a resume `[I]`. The joined-path cases of 5167 and 5235
(`shell/tests/test_join_ring.py -k cpu_wait`) were not run; they read lines whose prefixes did not change. **A standstill
outside the wait**, between the composite's publish and the wait's start, still used up the deadline here, and that frame's
waits then had 2 s each, as in step 8. Corrected 2026-12-22: ticket 5931 closes it (10.7).

### 10.7 A standstill between the publish and the GPU wait (ticket 5931, 2026-12-22)

Written 2026-12-22 by impl-5931 (account B), branch `task-5931-composite-thaw` from main 54558f003. `[C]` code and the
offline test below; no real sleep, no slow GPU, no game.

**One frame F, exact lockstep, CPU sync, a whole-machine standstill of over 1 s at each point `[C]`:**

| The standstill falls | Main before 5931 | With 5931 |
|---|---|---|
| after the publish, before the insertion's exact wait begins (the EXE draws its frame) | `deadlineQpc` is past, each GPU wait of F gets 2 s. A GPU slower than that: `LKX_HUNG_NOPROG` after 30 s, the game ends | the wait's start sees the gap since the publish and moves the deadline. At most one draw is given up (when the server read the old value first) |
| inside the exact wait, while the server wakes, waits for a slot or draws | the same | `Wait::Pass` sees the gap (as since 0997) and the deadline is moved |
| in the server's retry for a free slot (`DrawFrame`, `Busy`) | the retry ends, the camera is not marked drawn, the next pass takes it again and reads the block again | the same, with the moved deadline |
| in `RingSink::end()` between its reads of the clock and of the deadline | clock first, so the limit was right by luck: the deadline never moved | the deadline is read first; at most one draw given up |
| inside the GPU wait | 10.6 | 10.6 |
| anywhere, 1 s or less | uses up at most that second | the same, the block is not touched |

A long EXE frame (over 1 s between publish and insertion) looks the same to the composite and is treated the same.

**The change.** `LkMoveDeadline` (`shell_composite.cpp`), called by `LkExactWait` at the two places, writes
`deadlineQpc` = the wait's start moved past its standstills (`lkhung::Wait::from`) + `lockstep_hung_ms`: the moment the
composite's own limit runs out. Not "the thaw + 30 s" (the ticket's first text): that would give a GPU that never finishes
the running time before the standstill once more, and at every further standstill, while the server's spin counts as busy
and carries the composite's wait up to `lockstep_busy_cap_ms` (300 s). The hung verdicts do not read the deadline.

**A hung server is found as before `[C]`** (running time of the wait in the test): GPU never finishes: 30.0 s without a
standstill; with one after the publish 30.0 s; 20 s into the wait 31.0 s; one every 5 s 30.0 s; two in one frame 30.0 s. A
server that runs no more: heartbeat rule, 30.0 s. A dead process: the next 10-ms check. At most about 2.5 s more (a redraw
of 2 s begun just before the limit, and the busy block's 0.5 s).

**Why the read order in `end()` changed.** With the clock read first, a standstill of X s between the two reads, over which
the composite moved the deadline, gave a limit of X + 30 s. The test's case ran 89 s of running time instead of 30 s with a
minute's standstill. The window is microseconds.

**The store and its readers `[C]`.** One `InterlockedExchange64`, `seq` unchanged: the other fields of the block stay, so the old
and the new value are both a whole record, and no reader ever meets an odd `seq` (the proxy's 32-bit `FrameShown` tries only
three times, `ReadPublish` eight). Every reader of `deadlineQpc`:

| Reader | Build | How it reads |
|---|---|---|
| `ring_sink.cpp` `LockstepDeadline` | x64 in server.exe; x86 only in the compile check and the tests | `InterlockedCompareExchange64` since 5931 (x86: `cmpxchg8b`; before it two 32-bit loads, which an unchanged `seq` would not have caught) |
| `srv_render_host.cpp` `ReadPublish` (`DrawFrame`'s slot retry uses the value; `PassWoken`, `CompositeToFow` drop it) | x64 only | one aligned 64-bit load |
| `standin/ring_producer.cpp` (slot retry; test program) | x64 only | one aligned 64-bit load |
| the composite (`lklate::Count`, the CSV row) | x86 | its own copy `g_lkUvDeadline`, one thread, moved with the block |

**A second standstill in the same frame.** Before the server reads: the composite's next pass moves the deadline again. When the
server reads between the second standstill and that pass, it gets a value already used up: 2 s, one draw given up, the redraw reads the
second value.

**Cost of a normal frame:** one subtraction and one comparison at the start of an exact wait. No added clock read, store,
lock or event in the composite (counted in the test: one read at the start and one a pass, as before; the block stays byte for
byte the published one). In the server one interlocked read in place of a plain one per CPU-sync frame.

**Test:** `shell/tests/lk_thaw_test.cpp`, built and run by `shell/tests/test_lk_thaw.py` (x64 and x86, about 20 s). It compiles the
product's own `LkWritePublish`, `LkExactWait` and the wait of `end()`, cut out of the two sources, with a stand-in
clock, GPU and server loop; two threads take strict turns, so each run is the same. 19 cases. Results
(`server/evidence/5931/summary-5931.txt`, 2026-12-22): main 54558f003: 6 of 19 fail on x64 and on x86; the branch's
composite with main's `ring_sink.cpp`: 1 of 19 fails (the read order); the branch: 19/19 on both, and under ASan.
Log line: `lockstep: exact: X s passed without the wait (...): the frame's deadline for the server is moved by Y s ... (ticket 5931)`,
at most 20 a process.

**On the built product (2026-12-22):** `test_join_ring.py -k cpu_wait` 4 passed; `test_lockstep.py -k "exact_ or ring"` 36 passed, 1 failed
beside other heavy jobs (`test_ring_handover_lockstep[cpu]`, bounded mode, known load-sensitive) and 3 of 3 passed alone.

**Not verified:** no live run (no real sleep, no paused VM, no slow GPU). The stand-in server loop follows
`srv_render_host.cpp` by reading; it is not that code.

## 11. One lost fight is let go alone; the second disarms (ticket 5783, 2026-12-18)

Written 2026-12-18 by impl-5783 (account B), branch `task-5783` from main b0f2846a5. The MC's decision on 9.4. Proxy only, no
key (a fault path, as 5219 and 5238, D255). `[C]` the code and the offline tests; nothing live.

### 11.1 What happens to the lost fight L `[C]`

| Where | Started bound | Outer bound |
|---|---|---|
| the EXE's queue | the hold lowers the record's counter by one; the EXE collects it and runs what waited behind it (end, damage, death, advance, later fights), as with Combat off | the same |
| the hold's table | L's slot is free; the drop counts as progress for the stalled-queue bound | the same |
| the server's fight clock | L has ended there: it ends every started fight at its 12 / 20 s limit, so only the end was lost on the way (the ring overrun, owner 0, a swallowed end) | L was refused (nothing is left), or still waits (behind a walk, behind other fights) and is played later: a late picture of at most 20 s for units the EXE is finished with, whose later moves wait for it as for any fight |
| sounds and effects | a loop would go on until the readers' own 22 s of silence; since 5783 both readers end L at once (`EndLostFight`), and no later sound or effect of it starts | nothing sounds yet; a late play keeps its sounds with its picture |

**Late messages cannot touch the next fight N `[C]`.** The hold knows a fight by the EXE's event id, and those come from a counter
that only rises (`combat-choreography.md` 3), so N never has L's id. A late start or end of L names no hold: it ends nothing, is
no progress for the stalled-queue bound and marks no hold as passed. Two log lines say it (`OwnerEnd for event id N, which has
no hold`, `the server started fight N, which has no hold`).

**When N waits for L.** Units of their own: both play side by side. The same units, or a fight of an AI turn (a barrier): N starts
after L. N's bound is 22 s from its take and L plays at most 20 s, which is normally enough; if not, N is the second loss.

**What the player sees of a unit that L killed or moved `[C]`** (as 5783 left it; since ticket 5794 the server ends L at the
message, section 12) (`AnimFeed::holdBehindWalks`, `fightsFrame`, `UnitHold::take`). The
server neither draws a removed unit again nor drops L because its unit is gone: the DLL's results of L (damage, the removal, the
advance) reach the server at once, but wait there behind L. So from the drop on the game has the result (the flag is gone, the
winner has moved), while the server still draws both units as they stood before L, until it has played L (at most 20 s from its
start), then the death and the advance. If L never starts there (its attacker's walk never ends), the dead unit stays standing
until that walk ends or the next load. **This is not new:** the disarm of before 5783 stops only the server's records, not its
fight clock, so it left the same picture. It was the case for telling the server (section 12).

*(Corrected 2026-12-18, ticket 5794: this paragraph said that the server cannot be told; it is told now, section 12.)*

### 11.2 The rule `[C]`

`OneLostFight` and `LetFightGo` in `proxy_route_s.cpp` (`StepArmed`, where the disarm was decided before).

- **Counted:** drops by the started and the outer bound. The stalled-queue bound and every other row of 9.4 disarm at once, as
  before.
- **Let go** when it is the first such drop of the EXE process (`kLossesFirst` = 1), or when since the last one let go BOTH a held
  fight was played to its end (`kLossPlayedMin` = 1) AND `kLossWindowMs` = 10 minutes of running time have passed. Otherwise it disarms with the report and the box.
- Two fights lost in the same frame are two losses: disarmed. When a part does not answer in that frame (the hold refused at this
  very drop), the old path: disarmed.
- **Running time** as in 9.2: the gap between two frames, at most 1 s of it. The count goes on over a load.

Why both conditions. A server whose combat is broken ends no fight, so its second fight disarms however late it comes. A fault that
comes back now and then (5219's class) does so in a later burst, so within a few turns; 10 minutes cover several turns of a late
game `[I]`. The single losses known (5556: the only one in about 2 h; fork #56: hours into a session) lie far apart. So a player
waits for a lost fight at most twice in any 10 minutes (22 s each; the outer bound at queue position p is 22 s x (1 + p), as before).

**Not covered, by the decision:** one skipped fight that is the LAST of a queue (position 1 or more, nothing taken after it) is
dropped by the stalled-queue bound, and that still disarms the session although it is also only one lost fight.

### 11.3 In the log and the report

`LOUD: route S: ONE FIGHT LET GO: the hold's watchdog dropped fight event id N after M ms (started by the server, its 22 s bound |
never started, the outer bound) without the server's OwnerEnd; the server's combat goes on, because <it is the first loss | K fights were played since the last
one and 10 minutes passed> (...)`, where M is running time (a standstill is not in it; the hold's own line names it apart), after the hold's own LOUD drop
line. The counters line of the report: `watchdogs N (fights let go N)`. A disarm by the second loss names the first: `the second
loss: fight event id N was let go M ms of running time before, K fight(s) played to their end since`.
**A live check that looks for `route-s-watchdog` or `DISARMED` to find a lost fight must look for `ONE FIGHT LET GO` as well:** one
lost fight shows no box any more.

**The scripts that do (ticket 5795, 2026-12-18) `[C]`, offline on made-up logs.** Each names the line apart from a disarm, with the
event id and the bound in the line's brackets:

| Script | One fight let go |
|---|---|
| `tools/release/stages/hi_journey.py` (the release journeys; the tiers' stage plays through it) | red: the product replay's row gets exit 1 and the journey fails. New: before 5783 the disarm's box failed it, and the stage read no log. It reads `Logs/VP64/run/<stamp>-<pid>-<n>/vpproxy.log` of its own game after the stop; without one the row says "not checked" and stays as it was |
| `tools/release/stages/instance.py` (`count_log`, `arm_verdict`; also the tiers' instance stage) | red, and a disarm too |
| `server/evidence/0042/4780/soak_4780.py`, `check_4780.py` | counted per sample; the soak fails, as with a disarm |
| `server/evidence/0042/4778/premerge_4778.py`, `live_watch_4778.py` | the bar does not hold (item 8); the watch stops with exit 3, as with a disarm |
| `server/evidence/0042/4778/cost_4778.py` (`pair_4778.py` through it), `bars_4778.py` | reported, as a disarm is there |
| `server/evidence/5567/drv5567.sh routecheck` | exit 7, under its own heading |
| `server/evidence/5556/timeline_5556.py` (a player's report), `0042/4781/live_4781.sh` | reported |

**The other live stages (ticket 5800, 2026-12-19) `[C]`, offline on made-up logs; nothing live.**

| Where | One fight let go, or a disarm |
|---|---|
| `tools/release/tiers/stages/flash.py` | red: each product job's `out/vpproxy.log` (`capture_job.py` copies it from its game's run folder). The other jobs still run and are scored |
| `tools/release/tiers/stages/pacing.py` | red: the job's `out/h1/vpproxy.log`. The pacing values and the report stay in the outputs |
| `tools/release/tiers/stages/liveterrain.py` | red after the clean exit: the log beside the `render.log` of this launch; the edits' verdicts stay |
| `tools/release/tiers/stages/modpack.py` | red: its `turns.py ready` asks for the verdict (exit 9) |
| `tools/mp/oracles/gamesigns.py` (one machine, each split side, `twomachine.py`) | the sign `fight_lost`, exit 14; not called a divergence |
| `tools/harness/turns.py` `end`, `wait`, `ready` | one LOUD line on stdout before the result line, the exit code unchanged; with `--fail-on-lost-fight` a success becomes exit 9 |

- **One reader:** `tools/release/fightlog.py` (standard library only). `stages/_common.py` gives the same names as in 5795;
  `turns.py` and the pair load the file by path. `tools/release/tests/test_fight_let_go.py` fails when its words are no longer in
  `proxy_route_s.cpp`. The evidence scripts of the table above carry their own pattern, so a copied one needs nothing of this.
- **No log is red** in all of these gates ("fights let go not checked"), but not in `hi_journey`, as 5795 left it. `turns.py` without
  the flag says nothing then (a stock run has no such log).
- **Whose log:** `turns.py` and `hi_journey` take the run folder with their own game's pid; `turns.py` reads all of them (5956) and leaves out a folder
  stamped before that game's start (an earlier game with the same pid). The others read the log of the run folder their job or
  launch was given.
- **A loss a test makes on purpose is declared, never switched off:** `C5_EXPECT_LOST_FIGHTS=2` (a count) or `=id:31,id:55`
  (event ids) in the environment of the stage, the pair or `turns.py`, or `turns.py --expect-lost-fight` with the same words. A
  count allows that many, an id one loss of that event. Any other loss, a disarm, a missing log and a declaration that cannot be
  read are still red. The declaration stands in the result (`fights.declared`). `hi_journey` and the instance stage read none.
- **The six tools that call `turns.py` as a library (ticket 5940, 2026-12-22, `[C]`, offline on made-up logs; nothing live)** have the
  same line and a verdict of their own through one helper, `turns.fight_verdict(inst)` (this replaces 5800's "Not covered"):

  | Tool | A lost fight, a disarm, no log of a game with the patch, an unreadable declaration |
  |---|---|
  | `perf/capacity/games.py level` | the game's `error`, so exit 1; `fights` per game in `level.json` |
  | `tools/capture/capture_job.py` | exit 9; `fights` in `capture.json`. The flash stage lets 9 through to its own check, which knows the stage's declaration; any other code ends it as before |
  | `tools/harness/checklist.py` | result `fail` with `lost_fights` in `failed`, exit 1; `fights` in the result |
  | `tools/humanplay/humanplay.py` | exit 9, `rc` and `fights` in `run.json` |
  | `tools/i0b/run_1900.py` | exit 9 (it had no exit code before), `fights` in `run-result.json` |
  | `tools/testbed/jobs/steam_launch.py` session | exit 9, `fights` per game; `lost_fights` in the answer of the command during which the game ended |

  An earlier failing code or error stands. Each reads its own game by pid and start time, right after that game (the patch keeps
  10 run folders) and before its restore. **No log** is a fault only where the patch was in the game: `capture_job` by `--arm`,
  `humanplay` by `--stock`, `steam_launch` once a loaded game was seen, the other three by `turns.patch_laid(inst)` (the DLL
  is the proxy and its `vpproxy.ini` has no `mode=off`); a stock run says "fights let go not checked" and stays green.
  `games.py prep` lays the pinned 32-bit DLL, so its games are stock.
- **One EXE process can have two run folders** (`[C]` c5h-c pid 39968 and 11636, c5h-55-a pid 28660, 31224 and 9112, all 2026-12-07: the first
  log ends "after the orderly shutdown", the second starts about 30 s later). `fight_verdict` reads all of them, and since ticket
  5956 (2026-12-22) `turns.py`'s own `end`, `wait` and `ready` do too (`lost_fights` calls it). Before, they read the newest folder only:
  a loss in the first was no longer said, and `--fail-on-lost-fight` gave 0, once the second existed.
- **What 5956 changes for a caller** (`[C]`, offline on made-up logs; nothing live): a declared count or id covers the whole process,
  not each folder; every call says every loss of the process again, one line per folder that has one, as it did before for the newest
  folder. On the same real folders, read only: 206 games (212 folders, 6 games with two), 0 red before and after; the reader
  `fightlog.py` is not changed.
- **Cost of one read** (2026-12-22, workstation, file cache warm, median of 40 calls taken in turn with the old code): the largest real
  log (8.6 MB, c5h-c) 35 ms before, 29 ms after; that log repeated to 43 MB 169 and 164 ms; a second folder of 43 MB beside it 224 and 416 ms.
  The cost is the size of the logs read, and only a process with two folders reads more than before. The biggest real pair is 0.2 MB: 1.5 ms.
- **On real folders (read only, 2026-12-22):** the helper over 206 games (212 run folders) of the 22 test instances: 0 red and 0 "not
  checked" under each of the three rules for a missing log. The shared reader alone over fetched logs under the work folders:
  230 on C: with 1 red (section 9's fight 52295, a true loss) and 1034 on F: with none. A made-up pid without a log: 21 instances
  "not checked" and green, `c5h-551-b` red, the one with the patch laid at that time. What this cannot show: how often a real
  game with the patch leaves no log. The folders only show games that left one.
- **Not covered:** the scripts under `evidence/` that drive turns through `turns.py` themselves, not changed (a search for its three
  functions, 2026-12-22): `perf/evidence/` 0504/4807/soak, 5229/job_5229, 5793/look5793 and recover5793; `proxy/evidence/`
  0042/0599/live_0599, 0522/play, 0609/live_0609; `research/*/evidence/` 0620/w7_game, 0623/game, 0334/4255/leader_stall,
  2600/0489/run_0489, 2600/0498/run_0498, 2600/run_modpack_form, 9024/scripts/run_start, 0350/live_0350, 0843/drv_0843,
  5104/drv_5104; `server/evidence/` 0455/5197/job_5197, 0959/job_0959, 5112/load_5112, 5664/job5664, 5860/job5860;
  `shell/evidence/3308`; `tools/harness/evidence/` 0157, 1108, 1109, 1110, 1114, 1116; `tools/release/evidence/0626/g0626`.
  Also without a check: the dialog watcher, and the server's own line of section 12, which no gate reads.

`product_path.py`, `minimap_step_a.py` and `tools/humanplay/sends.py` count or group every LOUD line and so showed it already.

### 11.4 Tests

New cases in `proxy/tests/route_s_stall/route_s_stall_test.cpp` (the three real parts and route S through a stand-in trigger
stream). Three cases of `route_s_test.cpp` and one of the stall test expected the disarm at the first loss and now expect the rule.

| Case | Main's proxy | Now |
|---|---|---|
| the started bound, a loop and a lasting effect playing | disarm, box | LOUD, on; both stopped; late records and the late end of L during N: N held until its own end |
| the outer bound; the server plays L late, before N | disarm, box | LOUD, on; N ends by its own end |
| a second loss: nothing between; two good fights but 8 minutes; 11 minutes but no fight played; a 30 minute standstill; a load between | (already off) | disarm, one box |
| a loss, good fights and 10 minutes, a loss, then a third soon after | (already off) | let go, let go, disarm |
| two started fights whose ends are both lost | disarm, box | the same |
| the hold refuses at the drop (counter 0) | disarm, box | the same |
| the stalled-queue bound, a part fault, not taken, the refusals | disarm or not armed | the same (their cases unchanged) |

Results (2026-12-18 19:40-19:42 EST, workstation, plain GAP, `server/evidence/5783/summary-5783.txt`; commands
`server/evidence/5783/suites_5783.sh`, a CR-stripped copy, about 2.5 min):

| Check | Result |
|---|---|
| failing-first: the cases against `proxy/src` of main b0f2846a5 | FAIL as expected: stall test 86 of 142 checks pass, `route_s_test` 276 of 292 |
| one part taken out on a copy: ending the lost fight's sounds; the 10 minutes; the played fight; the 1 s rule of the window | FAIL as expected, each in its own case (2, 3, 1, 1 checks) |
| `test_combat_hold_stall.py`, `test_route_s.py`, `test_combat_hold.py` (proxy toolchain and MSVC ASan) | 14/14 (142/142 and 128/128), 9/9 (292/292), 15/15 (179/179, 198/198) |
| `test_sound_exec.py`, `test_effect_player.py`, `test_report_nonfatal.py` | 12/12, 12/12, 14/14 |
| `build_proxy.py` (release) at the lock's DLL commit | OK in 47 s |

The glue (`PartsFightsPlayed`, `PartsEndFight`) is compiled by the proxy build only; the tests register stand-ins of the same lines.

### 11.5 Not verified

Live: no run with the change. How often a fight is lost in players' games (the old box counted at most one per session). Whether
a late play of L looks wrong beside the EXE's finished fight.

### 11.6 The proposal to tell the server `[C]`

Built by ticket 5794: section 12 (the proposal's text is in this file's history at 095291531).

## 12. The server is told which fight was let go, and ends it at once (ticket 5794, 2026-12-18)

Written 2026-12-18 by impl-5794 (account B), branch `task-5794` from main 095291531. `[C]` the code and the offline tests;
nothing live. Server and proxy, no key (a fault path), no EXE address. Only a fight that is LET GO (11.2) is told; a disarm tells
nothing and is exactly as before.

### 12.1 The way of the message `[C]`

| Step | Where | What |
|---|---|---|
| 1 | `LetFightGo` (`proxy_route_s.cpp`), EXE main thread | `Parts::tellServer(generation, event id)`, for both bounds; the glue calls `VPTrigGiveUp` |
| 2 | the reader block of `<base>.Trig` (`vp_trigger.h`, rule R10) | `givenUp[4]`, each entry generation << 32 + event id in ONE 64-bit store, then `givenUpCount` + 1. Size, `VPTRIG_VERSION` 1 and wire protocol 3 are unchanged |
| 3 | `SectionSink::takeGivenUp`, the render thread, once per frame (`UnitsHost::beginHead`) | the entries since its last read, of its own generation only |
| 4 | `AnimFeed::giveUpFights`, before the frame's close | ends the fight, below |

An older server does not read the words; an older shell leaves the count 0. Both give the picture of before 5794.

**Half-written entries cannot be read.** An entry is one aligned 64-bit value, so the count/entry/count order is not needed for its
two halves; the count is read again after each entry only to see that the writer has come round to that place meanwhile. Then the
entry is counted as lost and the newer one is taken under its own number at the next read. **More than 4 between two reads:** the
newest 4 are taken, and one LOUD line gives the number lost. The proxy lets go at most one fight per 10 minutes (11.2), so this needs a fault.

### 12.2 What the server does with the fight `[C]`

| The fight | What happens, in the same frame |
|---|---|
| waits behind its attacker's walk (5066 (a)) | it leaves that queue; what waited behind it is examined again: another fight or a work order of the walker goes on waiting |
| queued in the clock | taken out (`FightClock::giveUp`, `FightEnd::Gone`); never played |
| playing | ended; its figures get an idle request and nothing more of the fight is asked of them; a unit that another playing fight names is left to that fight |
| not known (ended already, its record or its late result still to come) | the id is kept, at most 8, until a fight has it or a load; the oldest goes when a ninth comes |

**A unit is never removed by the message.** The message only ends the fight. The DLL's own results (damage, removal, advance), which
waited behind it, are then applied in their order. A unit that lives stays, with its figures, its flag and the DLL's health.

**A kept id cannot hit a later fight:** the EXE's event ids come from a counter that only rises (11.1), an id is compared with its
own generation, and a load forgets all kept ids.

**The next fight** of an AI turn, or of the same units, starts in the same frame, not after L's end.

**No new way to lose the session.** Nothing on this path returns an error, disarms or ends the game. Nonsense in the words (id 0,
another generation, a huge count) ends nothing. The worst outcome is the late picture of before 5794.

### 12.3 In the log

One plain line per id, each starting `units: fight given up by the shell (5794): event N`:
`(seq S) was playing: ended now after T s, its units go as the game has them`; `(seq S) was queued: ended now, ...`;
`(seq S) waited behind the walk of P/U: dropped, K held ops examined again`;
`no fight here has it (ended already, or not known yet): nothing changed` (said once per id; the started bound after the server's
own end gives this one). A kept id that goes: `forgotten, 8 newer ones are kept` or `forgotten at the load`. Lost entries:
`LOUD: units: route S (R10, generation G): K fight(s) the shell let go were overwritten before this frame read them`.

### 12.4 Tests

`server/tests/units/test_scene_units_givenup.inc` (five cases), `testGiveUp` in `test_units_fights.cpp`, `testGivenUp` in
`test_trigger_emitter.cpp`, `CaseServerIsTold` in `route_s_stall_test.cpp`, layout and two threads in `test_trigger_record.cpp`.
Commands: `server/evidence/5794/suites_5794.sh` (GAME = an install copy, SRC = the DLL source at the lock), mutants
`mutants_5794.py`, results `summary-5794.txt`.

Results (2026-12-18 23:00-23:57 and 2026-12-19 00:30-00:33 EST, workstation, plain GAP, other jobs beside it):

| Check | Result |
|---|---|
| failing first: these tests over main's sources (095291531) | red: the clock, the sink, the proxy's stall test (151 of 156 checks), all five scene cases. The dead unit is drawn 387 frames after the message (queued) and 356 (playing), with the fight lengths of the stand-in player; now 0 |
| ... of these only by the missing interface, so no proof of a wrong picture | the clock's, the sink's and `givenup_ids` |
| clock (16,855 checks), sink (4,929), both also with ASan | green |
| `test_trigger_record`, x64 and x86 (8,404 checks) | green |
| proxy: hold with stall 14/14 (route S stall test 156/156), route S 9/9, hold 15/15, sounds 12/12, effects 12/12; proxy toolchain and ASan | green |
| unit scene: the five cases; every case of `test_scene_units` by the runner | green |
| unit scene with ASan: the five cases and seven neighbours | green, 12 of 12 (2026-12-19 00:31) |
| `build_proxy.py`, `build_server.py` (release, no proxy) at the lock's DLL commit | OK |
| 12 mutants, one at a time | each red in its own case |

The mutants: any generation taken; the reader starts at 0; no line for lost entries; an early id not kept; kept over a load; the
give-up after the clock's frame; the walk's queue not given back; no idle request; the host does not read the ring; the proxy does
not tell; tells at a disarm; tells the wrong generation. The first one's first red was only a failed build (an unused parameter);
the script now refuses such a red, and the corrected mutant is red by the test.

### 12.5 Not verified

Live: no run with the change; the next SLOT that has the test switch forces one loss (the ticket's acceptance asks for no live run
before the merge). How the cut from a fight to idle looks: the offline case compares clip names, not pictures.

### 12.6 Where this meets other work

- **Ticket 5798 (the fight clock takes at most 0.2 s a frame).** With it a fight can play longer here than the hold's 22 s
  started bound, which counts up to 1 s a frame (9.2). The hold would then let go a fight that is still playing well, and since 5794 that ends its picture
  too (before, the server played it out). So 5798 must change the hold's step in the same change. `[I]` *Done so: section 13.*
- **Epic 5671 (branch `lead1-5671`, live options).** It does not touch the fight clock, `vp_trigger.h` or `proxy_route_s.*`. The two
  meet in `srv_units_scene.cpp` (`beginHead`: this ticket's read of the ring is its own block after the trigger stream's poll),
  in additions to `srv_units_anim.h` and in `route_s_test.cpp`. Turning ServerCombat off and on makes a new trigger stream: a new
  generation, and the reader starts at the count it finds, so nothing old is taken.

## 13. A fight takes at most 0.2 s of a frame, and the bounds count its own time (ticket 5798, 2026-12-19)

Built by impl-5798, branch `task-5798`. `[C]` code and offline tests; no live run. Why: the EXE gives its fights at most 0.2 s of a
frame (`../02-exe-internals/frame-time.md`, 5786), ours took the whole gap. So after a pause our fight ran ahead of stock, and after 20 s
it was over.

### 13.1 The server `[C]`

- `FightClock::frame` gets the whole gap and takes `min(gap, 0.2 s)`, **before** the quick playback rate (2x, 3x), as the figures'
  clock does (K6). The 12 s and 20 s limits count that time, so below 5 frames a second they come later on the wall, as in stock.
- `AnimFeed::close` gives the same step to the figures, the return flights, the trigger emitter and the effect routes. Props, model
  effects and the two particle scenes run on one clock type, `srvunits::EffectClock`, which has no other step.
- The test-only file of the controller's input (`render_test_units_anim`) holds the cut step now; a replay is the same, the controller
  always cut it itself.
- `AirAnimationMaxSeconds` (4988) is a promise in real seconds and stays one; a frame counts at most 1 s of it.
- `CombatRun` (the 4775 core) cut a step that already had the rate in it to 0.2 s, the controller to 0.2 s x rate. It now takes the
  rate too. Read at one place only, 5122's bound on a held stand: that came one frame late at 2x and 3x at 5 frames a second.
  No difference at 2x from 10 and at 3x from 15 frames a second up. Own commit, so it can be taken out alone.
- **A sound that already plays runs on in real time** while its fight slows down, as in stock; it is not started again.

### 13.2 The shell's bounds `[C]`

**Is one server frame one EXE frame?** On the map yes: 52,438 server frames of three recorded live runs of ticket 5770 (1,467, 26,697
and 24,274), every step of the frame id taken was 1 `[L]`. Not when the server holds a frame, and not in the strategic view or on a
leader's screen: EXE frames pass there and the fight does not move. So the shell does not guess; **the server tells what its fight
clock took** (rule R11: one 64-bit word in the server's block of the trigger section, offset 88, `unit-combat-server.md` 7.3).

`proxy/src/proxy_fight_bounds.h` has the clocks, the constants (one name each) and the reasons. The hold, the sound executor and the
effect player use it; each had a 22 s of its own.

| Clock | Counts |
|---|---|
| `fight` | what the server's fight clock took; not told (an older server, or before its first frame): min(gap, 0.2 s) of our own frames |
| `run` | at most 1 s of each gap between two frames (5778) |
| `still` | `run` since the server's fight clock last moved |

A fight is let go at the first of: **`fight` + `still` = 22 s** (the 20 s limit plus 2 s; the outer bound 22 s x (1 + position)), or
**`run` = 70 s** (x the same factor). Why 70: at 1 frame a second 70 s are 14 s of fight time, the EXE's 12 s limit plus 2 s; with the
first bound alone a server that lost a fight would be noticed there after 110 s. A lasting effect: 25 s and 85 s (12 s + 5 s at 1 frame a
second).

**When a lost fight is let go** (offline, `CaseSlowServer`):

| Frames a second | Server draws no more | Server plays on, but lost this fight | Before 5798, both |
|---|---|---|---|
| 60 | 22 s | 22 s | 22 s |
| 5 | 22 s | 22 s | 22 s |
| 3 | 22 s | 37 s | 22 s |
| 2 | 22 s | 55 s | 22 s |
| 1 | 22 s | 70 s | 22 s |
| 1 in 3 s | 66 s (22 frames) | 210 s (70 frames) | 66 s |

**The price:** below about 1.6 frames a second an air fight longer than 14 s of its own time is let go.

Route S's line still says "its 22 s bound" for the started bound (the release tools read that text); the time in the same line is the real
one, and the hold's drop line adds `(fight time N ms, the server's clock still for M)`.

### 13.3 Multiplayer: does a waiting fight hold up the turn? `[C, I]`

Not the DLL: `HasBusyUnit` stayed false and the end-turn blocking type unchanged during fights
(`../03-dll-engine-boundary/combat-on-the-product-path.md`, `[L]`, single player). **The EXE does, at one place:** it sends no update request
to the DLL while queue B has records and the first turn-active player changes, or the AI-turn flag turns on
(`../02-exe-internals/game-core-thread.md` 6.2, skips 2 and 3 `[C, L]`). A held fight keeps its record in queue B. So:

- While people play a simultaneous turn the first turn-active player does not change and nothing waits `[I]`.
- At the change to the AI players the machine whose fight still plays asks its DLL for the next update later. The others reach their end
  of turn and wait for it, as for any slow machine `[I]`.
- That wait is now as long as in stock at the same frame rate, because a stock fight slows down in the same way. New is only the
  worst case: a fight the server lost holds a machine at 1 frame a second for 70 s instead of 22 s, once (the second loss disarms,
  section 11).
- No game state depends on it: the fight's result is the DLL's before the fight is shown, so a different fight time on two machines
  cannot make them differ.

Not read: what the EXE does with a turn timer that runs out during such a wait. Nothing here was run in multiplayer.

### 13.4 The strategic view and a leader's screen: unchanged here, and a fault `[C, I]`

**Corrected 2026-12-19 by section 14 (5806), which is current.** This section said that the server gets no frame in either view, so that
its fight stands in both. That is true of the strategic view only: behind a leader's screen the server draws on (since 5819 the fight
stands there on purpose: section 15). It also gave stock's fight
in the strategic view as "most likely plays on unseen `[I]`": it does, `[C]`.

**The strategic view, before and after 5798:** the bounds count on. A started fight, or one that waits alone, is let go 22 s after its start
or take (one loss, section 11). One that waits behind another meets the stalled-queue bound, which **disarms route S for the session at
once**. Release 0.1b9h1 (8bc96ff34) has the same bounds without section 11's rule: there any such drop disarms (`proxy_route_s.cpp`,
`StepArmed`). `CaseHiddenMap` keeps today's times until 5806. One thing is better already: after less than 22 s there the fight has its
whole time again when the map comes back.

### 13.5 Tests and numbers (offline, 2026-12-19; no game) `[C]`

Commands and the list of runs: `server/evidence/5798/suites_5798.sh`, `summary-5798.txt`. Base: main 3c1f76439.

- **A gap of 20 s in a fight** (the product path with the real controller, two Warriors, 30 frames a second, 131 frames long) is the same as a
  frame of 0.2 s at the same place: 132, 126 and 126 frames with the gap in frame 30, 60 and 90. On main the fight was over in that frame.
- **At 60, 30 and 5 frames a second nothing changed:** the trigger records of that fight are the same as main's, byte for byte (84,635, 64,939 and
  44,642 bytes).
- **A fight's length in its own time depends a little on the frame rate, before and after 5798:** 4.23 s at 60 frames a second, 4.30 s at 30,
  5.00 s at 5. A phase waits for the controller's answer of the frame before, so a long frame at a phase change costs up to its own length.
- Failing first on main's sources: the hold's suite, route S's through the section, `framestep_feed` and `framestep_gap`. 20 mutants, all red.

### 13.6 Not verified

- Live `[L]` 2026-12-19 (5806's run, 14.7): the EXE's main thread stood 30.0 s in the middle of a shown fight of an AI turn; the fight went on
  and ended by the server's OwnerEnd 35.1 s after its start, the one waiting behind it after that. Not run: a machine below 5 frames a second.
- The stock side is read code (5786), not watched.

## 14. A fight while the map is hidden: what stock does, what ours does (ticket 5806, 2026-12-19)

Read in EXE build 4390913 (offline), in this repository's code and in logs of player and test runs. No game was run for it.

### 14.1 Stock `[C]`

- **The strategic view: a running fight plays on unseen.** The per-frame world update 0x6FBA80 runs while the flag `[GVS+0x1C0]` is set and
  calls the fight loop 0x774FE0 on bit 0x800 (Combat) of the mask `[GVS+0x1B4]`. Neither the loop nor the fight's step 0x571170 reads the
  view mode `[GVS+0x758]`: of the 29 code places with that displacement and the callers of its getter 0x6DA960, none is in the fight's code.
- **The EXE has Quick Combat on while the strategic view is open.** The mode switch 0x5FBFF0 (called by 0x6ADAB0) reads
  `ICvPreGame1::quickCombat`, calls `setQuickCombat(true)` on entering and puts the old value back on leaving. So the DLL makes no new
  visible fight there; only fights already open or posted matter. The call reaches our DLL: 53 calls in fork #85's run, which entered the
  view 24 times `[L]`.
- **A leader's screen: the fight stands and goes on afterwards.** The application's frame 0x4B3EA0 runs the current state's frame method
  only, and the leader state's (0x6A36A0) runs no world update. That state is the current one from the frame that takes the leader
  message's record to the leave (`[C]` since 5819, was `[I]`). In single player no running fight is ever covered by the screen: 15.1.

### 14.2 Ours before 5806 (with 5798; the leader's screen until 5819)

- **The strategic view:** the composite publishes about 135 camera blocks a second with the status NOT_MAP, the server is HIDDEN and draws
  nothing `[L]` (fork #85's log), so `UnitsHost::animFrame` does not run and the fight clock stands `[C]`. The `still` clock counts: 13.4.
  Until the bound fires the held fight is the barrier of the EXE's queue, so an AI turn can wait for it `[C]`.
- **A leader's screen:** there is no `UpdateViews`, so the composite publishes the last map camera at `Present`, status OK, without a wait, and
  the server draws on, 60 units frames a second over 326 s in 5772's run A1 `[L]`. A fight therefore plays to its end unseen and no bound
  fires `[C]`; no fight was open in that run. The difference from stock: the fight is over when the player comes back. Changed by 5819: 15.2.

### 14.3 Player reports looked through

| Report | A hidden map in the 44 s before the drop? |
|---|---|
| fork #85 (K77) | No: the server drew 2,328 frames and ended several fights in those 42 s. Whole session: 24 visits to the strategic view, median 4.7 s, longest 19.4 s; none overlapped one of its 41 held fights |
| 5778 (a test run of 5772) | No: no frame of any kind for 36.5 s with the world open, a standstill |
| fork #49 (K61) | Not decidable: its raw log is no longer kept. The fight did not start for 69 s while the server lived, which the strategic view would also do. `terrain: state OK -> HIDDEN (camera status NOT_MAP` in `render.log` would decide it |
| fork #55, the owner's beta 4 report | Not checked against a log; their recorded causes are others |
| fork #114 (no drop) | 60 held fights and 21 stretches without a world update, none overlapping |

So the fault is in the code, but no player is shown to have met it.

### 14.4 The change `[C]`

- **The server** closes a frame of the strategic view without a picture while a fight plays, is queued, waits behind a walk or has just
  been posted (`AnimFeed::fightWaits`): `Scene::closeUnseen`, called by the host's pass when `decide` drew nothing, runs the same begin as a
  drawn frame's (`beginHead`, `beginBody`) with the last map camera, this frame's id and the pass's clock. Nothing is drawn. Only a new
  block with the status NOT_MAP over the map whose field the server holds counts; with no fight open nothing is done.
- **The shell** reads trigger records up to the frame shown. No picture comes in that view, so the server writes a second number, the newest
  frame closed without one (`unseenFrameId`, offset 96 of its block, R12 in `shell/common/vp_trigger.h`), and the shell takes the larger of
  the two, never past the frame it published itself (`VPTrigFrameShown`). 0 = none, or an older server: as before. Frame ids only grow, so
  the first picture after the view is above every frame closed without one.
- **The bounds did not change.** The fight clock runs in the view, so 22 s and 70 s (section 13) hold there too, and a server that hangs in
  the view lets the fight go after 22 s as on the map.
- **Price:** the units' CPU work of a frame, on the server's render thread, only while a fight is open; the EXE waits for nothing in that view.
  `begin_ms` of the `units 1s` lines is that work: median 2.3 ms, 95th percentile 3.8 ms with 1,977 units on the workstation (5772's run
  A1), 6.6 ms and 9.4 ms with 1,440 units on the machine of fork #85 `[L]`.
- One line when the map is back: `units: the strategic view with a fight open: N frames closed without a picture (first-last), ms each`.

**Quick Combat read half way.** The DLL decides "a fight to show" and only then makes the combat call; in between it makes calls to the EXE
(`lookAt`, synchronous), while the EXE's main thread may open the strategic view and turn Quick Combat on. The server's feed reads the option
at the combat call, so such a fight arrived with both marks, "show it" and "Quick Combat": the shell held it (it goes by the first mark, as
the EXE does) and the server's clock refused it as no fight, so it was let go after 22 s `[C]`; not seen live. The DLL makes the call only with
Quick Combat off, so since 5806 the feed drops the second mark when the first is set (`srv_remote_feed.cpp`, `OnCombat`).

### 14.5 The fight behind a leader's screen (ticket 5819)

This section named a difference from stock, "stock's fight stands while the screen is up, ours plays on unseen", and a way to remove it.
5819 built that way: section 15. Corrected there: a running fight is never covered by the screen in single player; it is the player's own
first strike of a war that meets it.

### 14.6 Tests (offline, 2026-12-19; no game) `[C]`

Commands and the list of runs: `server/evidence/5806/suites_5806.sh`, `summary-5806.txt`.

- **Through route S and a queue as the EXE's** (`route_s_stall_test.cpp`): the view opened 1 s into a fight with a second one queued, for 60 s
  and for 5 min. The first leaves the queue 4.1 s later and the second 5.0 s after it, at their own ends; on main after 21.1 s and 21.9 s more,
  both by a bound, and route S was disarmed. In and out of the view ten times in one fight, a load in the view, a server that hangs there.
- **The product's fight, two in an AI turn** (`unseen_same_records`): on the map; with the view open in the middle; from before the first record
  on; in and out every 7 frames. The trigger records are the same byte for byte, so no time is lost or counted twice.
- Which frames are closed (`units_unseen_frames_5806`; also a load during the view, whose field comes before its map camera), the section's
  word, the feed's two marks. 15 mutants, each found by a test; ASan over the units', fog scene's, emitter's, feed's and proxy's cases.
- One unseen frame with 2 units costs 0.6 to 0.75 ms in the test's small scene; on a huge map the `begin_ms` above is the number.

### 14.7 Live `[L]` (2026-12-19, one launch, hidden test copy, VP 5.5.1; `server/evidence/5806/live-5806.txt`)

0.1b9h2's standard files with this branch's server and proxy; own save (Huge, turn 350, 786 units in the server's table, 650 drawn); barbarians
set beside weak units of the player, so every AI turn had shown fights. 45 held fights, all ended by the server's OwnerEnd; none let go,
route S armed to the end, no box.

| | View of 71 s | View of 318 s |
|---|---|---|
| When it opened, 2 s into a shown fight | 4 more fights waited | 6 more waited |
| They were all played, unseen, after | 19.8 s | 27.1 s |
| Frames closed without a picture | 573 | 798 |
| Cost of one | 6.6 ms, at most 12.9 | 5.3 ms, at most 11.2 |
| The AI turn | ended in the view (74 s) | ended in the view (84 s) |

- On main each of these waiting fights would have taken up to 22 s and route S would have been given up at the second.
- Quick Combat read on in the view and off again after it; a whole turn ended inside the view (53 s) held no fight. The turn after the views
  (132 s) held 19, as before them.
- The cost is above a drawn frame's begin on the same map (5 ms): other games and builds ran beside it. It falls on the server's render
  thread, which draws nothing then.
- The renderer's LOUD lines (forest decals, models' store, a deleted unit instance) are of the same kinds as in a run of 0.1b9h2 itself on this
  save; none is of the hold, route S, sounds or effects.

### 14.8 Not verified

- The units' places after the view: the pictures have a technology popup over the middle, and no unit was compared by its plot.
- The fight read half way (14.4) was not met live.


## 15. A leader's screen and the first strike of a war (ticket 5819, 2026-12-19)

Read in EXE build 4390913, in VP 5.5.1's Lua and in this repository's code.

### 15.1 When a fight meets a leader's screen `[C]`

- **A running fight is never covered by one in single player**, in stock or in ours (corrects the premise of 14.5). The DLL's leader
  message puts a record of type 0x97 into queue B, the queue of the fights, with the barrier mark, and it waits for every fight posted
  before it (`../02-exe-internals/game-core-thread.md` 2). Our hold keeps those records, so it waits for ours too.
- **A fight posted after the message waits for the screen.** The EXE keeps it behind the record; from the frame that takes the record to the
  leave the application runs no world update, so stock's fight begins after the screen. Our server begins a fight at the DLL's combat call
  and knew nothing of the screen: it played the fight behind it.
- **The way to get there is the player's own first strike of a war:** attacking a civilization at peace and answering Yes. VP's
  `DeclareWarPopup.lua` sends the war, the leader's answer (a leader's screen) and the attack, in this order, for a move and for a ranged strike.
- Not affected: an AI's declaration in its turn (its units move in a later `Update`, and `Update` is held while the screen is up); Quick
  Combat (no shown fight); network games (the DLL's `isNetworkMultiplayerGame`: no hold and no barrier, both play on).
- **No turn waits behind the screen**, in stock or in ours, because `Update` is held. Afterwards the turn waits for the fight, in both.

### 15.2 The change `[C]`

1. **The sign (composite).** A camera published at `Present` is marked with `VPCAM_FLAG_NO_WORLD` when `VPCamNoWorld` holds: the map's own
   camera (status OK), the hook on `UpdateViews` on since the `Present` before, and not one call of it since. It is ticket 5140's
   sign. With the hook off or refused, in the strategic view, or with no camera (a minimized window) the mark is never set.
2. **The stand (server).** In such a frame, with a fight open and no network game, the units' clock stands (`UnitsStandClock`) and the fight
   clock is not stepped (`AnimFeed::setStand`), so no fight begins, goes on or ends. The first map frame goes on from there with one
   frame's step: no jump and nothing to catch up.
3. **The bounds (shell).** The server adds the time it stood to one more word of its block (`standUs`, offset 104, R13 in
   `shell/common/vp_trigger.h`). While that word moves the three clocks of `proxy_fight_bounds.h` do not count.

| What | Behind the screen |
|---|---|
| Who ends it | the first frame with a world update |
| Longest | 10 min of one screen, then the fights go on unseen until the map is back; one plain line in `render.log`, no box |
| A server that dies or hangs there | its word stands; after 1 s the bounds count and let the fight go as on the map |
| An older composite / server | no mark, the fight plays unseen as before / the word is 0, the bounds count as before |
| Also on the units' clock | the idle figures, walking units, the fights' effects and the healing numbers stand with a fight open; the fog, the water and the camera do not |
| Fight options changed live (5670) | wait for the fight, and their 60 s LOUD line does not count the screen |
| A screen over the strategic view | not told apart from the view itself: the fight plays on unseen (14.4) |

One line at the end of a screen that held a fight: `units: a leader's screen with a fight open: the fights stood for X s, N frames from F`.

### 15.3 Tests (offline, 2026-12-19; no game) `[C]`

Commands: `server/evidence/5819/suites_5819.sh`; results: `summary-5819.txt` there.

- **The product's fights, two in an AI turn** (`stand_same`, the real controller, 32 frames a second): a leader's screen of 60 s, of 9 min and of
  0.3 s before the first frame of the fights, of 5 s inside one, and 18 short ones. Behind it no record is written and no time passes; after it
  all 545 trigger records and all 319 pictures of the map are the same byte for byte as without it, also those of a unit that comes and
  fades in after the screen. `stand_kill`: the same for a unit that the fight kills, with the screen before the fights or inside its own.
- **The records come behind the screen** (`stand_late_records`, the first strike of a war): no fight begins there; both are fought after it.
- **The bound** (`stand_bound`): after 10 min of one screen both fights end unseen, one plain line. `stand_others`: with no fight the units go on as
  before; a live change of the fight options waits through a screen of 89 s without its 60 s LOUD line.
- **Through route S and a queue as the EXE's** (`route_s_stall_test.cpp`): a screen of 60 s and 5 min over two held fights, also at one frame a
  second: none is let go, and each takes what it had left afterwards. On main's shell both go by a bound and route S is disarmed. A server
  that dies behind the screen: let go after 22 s and at most 1 s more. A load behind it: nothing is charged to the next fight.
- **Which frames stand** (`units_no_world_5819`, `CaseNoWorld`): the mark, the hook on now and one frame before, not in a network game.
- 23 mutants, each found by a test. A frame of the screen costs 0.5 to 1.7 ms in the test's small scene.
- **A trap for such tests:** frames of 1000/30 ms are no exact numbers; a clock that stood 60 s then differs in its last bits, a threshold of the figures'
  idle motion falls one frame later, and pictures and lengths differ though nothing is wrong. With 31.25 ms they are equal.

### 15.4 Live `[L]` (2026-12-19, two launches on hidden test copies, VP 5.5.1; `server/evidence/5819/live-5819.txt`)

Own save (Huge, turn 350), Quick Combat off, the same two places and units in each arm: a melee and a ranged strike at two civilizations at
peace, the three messages of 15.1 sent in one frame, the screen left about 30 s later.

| | 0.1b9h2 | Stock | 0.1b9h2 with this change |
|---|---|---|---|
| The screen was left after | 30.0 s, 29.0 s | 29.9 s, 30.4 s | 30.8 s, 28.9 s |
| The EXE's simulation ended, after the leave | 0.06 s, 0.04 s | 4.3 s, 3.8 s | 3.6 s, 4.6 s |
| Our server's fight was over | behind the screen, 4 s and 6 s after the strike | - | after the screen, 3.6 s and 4.7 s of fight |
| Sounds / effects begun behind the screen | 45 / 13, 48 / 19 | not counted | 0 / 0, 0 / 0 |
| Sounds / effects begun after it | 0 / 0, 0 / 0 | not counted | 43 / 13, 48 / 19 |
| The DLL's result (damage of both, moves, plots) | not noted | 25 and 25, 0 and 15 | the same |

- Before, the player saw and heard nothing of such a strike. With the change it is fought once, whole, after the screen, as in stock; the pictures
  after the screen show it in both.
- No box, no LOUD line of the hold, route S, sounds or effects; both fights ended by the server's OwnerEnd.
- A unit of the other civilization that stands in the player's borders is put out of them by the war, and the strike then meets nobody (the
  first run's stock arm): a test sets it on free or on its own land.

### 15.5 Not verified

- Live: a screen over a fight that has begun (it cannot happen in single player, 15.1), the 10 min bound, a network game, a screen over the
  strategic view. The first two are offline cases.
- How a city's strike or an air strike as the first act of a war looks: the same record and path `[C]`, not looked at.
