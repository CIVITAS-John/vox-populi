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
