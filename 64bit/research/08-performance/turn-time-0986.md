# Ticket 0986: upstream #13734 (the tactical simulation stops planning moves the game refuses), its AI turn time on VP 5.5.1

Ticket 0986 (2026-12-11, impl-0986, account B): measure the AI turn-time effect of upstream VoxPopuliTeam/Vox-Populi
#13734 (CIVITAS-John, merged 2026-12-11 as `5ec0e50e5`, a squash commit: `CvPlot.cpp`, `CvTacticalAI.cpp`/`.h`,
+112/-94) on VP 5.5.1, by `docs/briefs/PERFORMANCE.md`, before the MC takes it at the next pin change (D358: trusted
author; taken if the turn time does not get worse). Marks: `[C]` read in code or a dump, `[L]` measured in a run, `[I]`
inferred.

**In brief** (2026-12-11, oldpc job `20261211-163354-89a5`, grade A, 12 interleaved rounds, both arms release-pgo with
beta 8's profile on 0.1b8h1's pin `0364c5b38`): **no measurable change in AI turn time**: G (Huge 351-355) -0.12 %
(95 % CI -1.07 .. +0.82 %), L (Large 201-210) +0.51 % (CI -0.11 .. +1.14 %), both not significant. The reason is
plain: in both windows #13734 changes no decision (the games are IDENTICAL on G and on L to turn 209), and counters in
`FindAndExecuteBestUnitAssignments` are equal in both builds: of 337 (G) and 1,023 (L) executed plans, 36 and 147 are
refused, none of the kinds #13734 models; a fight is searched 1.1 times on average. So in late games like these there is
nothing for it to save (at most about 0.7 % of G and 1.9 % of L even if every retry went), and its own code costs less
than the series can see. The tactical simulation's profile share is the same in both (G 7.6 / 8.2 %, L 18.1 / 17.5 %, one
profile each). D24 PASS (tiny, standard; workstation: oldpc's commit floor refused it). Verdict for the take: the turn
time does not get worse within 0.8 % (G) and 1.1 % (L).

## 1. What the change does `[C, upstream 5ec0e50e5, read 2026-12-11]`

The commit message: "A refused move fails before any unit acts, so the next search returns the same plan and the fight
is dropped after four tries." The tactical simulation (`TacticalAIHelpers::FindBestUnitAssignments`, the
"unit-assignment search" of `turn-time-now.md` 3.1) plans a fight; `FindAndExecuteBestUnitAssignments` runs it up to
four times (`do ... while (!bSuccess && iCount < 4)`): when `ExecuteUnitAssignments` fails, the units are re-read and the
search is run again. #13734 makes the simulation model the rules the execution enforces, so fewer plans fail:
- plots of units that `addAvailableUnit` turns down are marked blocked;
- support moves use the plots freed by the position before their attack; each support group goes before the attack it
  was planned for; a group ends once its wait count reaches the units left;
- combat and embarked units take the same stacking slot;
- ships and land units block each other where the game does not let them mix, a blocker is moved within its own
  domain, swaps stay within one domain; the player's units outside the simulation follow the same rule
  (`CvTacticalPlot`'s constructor, which marked them only by `IsCanDefend`);
- a ranged kill of a hidden garrison (a submarine) is planned as a plain city attack (`ScoreAttackDamage`:
  `A_RANGEKILL` only when `isEnemyUnit(..., true, true)` sees the defender);
- `CvPlot::isCoastalCityOrPassableImprovement` with `bCityMustBeFriendly` counts the player's own city as friendly, so
  barbarian ships and land units can share a barbarian city.

It changes AI decisions, so the game with it is a different game from the pin's once a decision differs (no identity
gate; the ticket replaces it with D24 and the series' own runs).

## 2. Builds and branches `[C]`

Fork branches, made in my own `--shared` clone (handle identity, D329) and pushed to VP64 as two NEW branches at
2026-12-11 17:2x EST after the identity check and a grep of the new commits for local paths, internal ids and the
owner's names (`perf/evidence/0986/push_0986.sh`, `push.log`); nothing to master, a pin branch or upstream (D344):

| Branch | Commits | Note |
|---|---|---|
| `task-0986-tactsim-551` | 0.1b8h1's 5.5.1 x64 pin `0364c5b38` + `d1f2533ec` (cherry-pick of `5ec0e50e5`, clean, author kept, committer the handle, patch id `42a9b63f...` = upstream's) + `462e68190` (numbers only: 21 `#line` lines in `CvTacticalAI.cpp`, 11 in `CvTacticalAI.h`) | the take branch for the next pin change |
| `task-0986-tactsim-551-i0` | 0.1b8h1's i0 pin `5f113f9cb` + `93258ce19` (the same pick, clean, same patch id) | D24's 32-bit side; the i0 files carry no `VP64_` block or `#line` |

**The `#line` numbers** `[C]`: the x64 pin's `CvTacticalAI.cpp` and `.h` carry 32 and 12 `#line N` lines after the
P3 package's blocks (`VP64_SPEED_P3*`, one `VP64_SPEED_TRADE`); each names the number its next line has in the file
without the packages, so that `__LINE__` stays upstream's. #13734's hunks move those lines (-7 to +20), so 21 + 11 of
them were wrong after the pick. `perf/evidence/0986/line_check_0986.py` (5495's SMALLHEAP check generalised to every
block opened by an `#if` naming a `VP64_` macro) passes on the pin (0 wrong in both files: the rule is the pin's) and
sets the numbers on the branch (0 wrong after). Only `__LINE__` in those files changes; the code is the same.

The DLLs (`perf/evidence/0986/build_0986.sh`, each through `quietlock.py run`, workstation, 2026-12-11 15:45-16:15
EST, one LTO link at a time in an LTO slot on desk 0136, beside one plain GAP of another worker; outputs under
`F:/c5-64bit-work/0986/<kind>/`):

| Arm | Source | Configuration | DLL SHA-256 | Build | PGO match (unmatched of 30,168) |
|---|---|---|---|---|---|
| `pin` | `0364c5b38` | release-pgo, profile `vp64-077dc9808` (`273a25dc...`, `--profile-unlocked`) | `d77d8e46...` | 499 s | 12 (10 hash mismatches, 2 missing): the take's 12 of 0.1b8h1 (release-builds.md 0.1b8h1) |
| `on` | `462e68190` | the same | `de279e41...` | 554 s | 27 (22 + 5): +15, the functions #13734 changes |
| `x86` | i0 `93258ce19` | `build_vp_clang.py --config release` | `5e4e697f...` | 220 s | (no PGO) |
| `cpin` | `0364c5b38` + counters | fast, `CL=-DVP64_SPEED_P3_COUNT` | `70224972...` | 278 s | (not timed) |
| `cnew` | `462e68190` + counters | the same | `b0f88e43...` | 261 s | (not timed) |

Every arm ships with server.exe `ee255619...` and the x64 libraries of 5423's inputs (`tb0986.py arms`). Never name a
testbed arm `con`: the runner's `materialize` refused `bin\con` (a reserved Windows device name, WinError 267) at the
first submit (16:31, nothing started); the counting arm is `cnew`.

## 3. Method

- **Arms**: `pin` = the x64 pin's release-pgo DLL, `on` = the branch's, built the same way (tools/x64-dll/build.py
  `--config release-pgo --profile vp64-077dc9808.profdata --profile-unlocked`, the profile 0.1b8h1 ships: the
  Release-5.5.1 descriptor's `pgo_commit_override`). The changed tactical functions have no matching profile data in
  `on` (hash mismatches; they compile as without a profile), as in 0976. Both with server.exe `ee255619` and the x64
  libraries of 5423's inputs.
- **One oldpc quiet job** (`perf/evidence/0986/job0986.py --mode all`, submitted by `tb0986.py submit`), VP 5.5.1's
  test data (5381's `testdata551`: game folder 7,095 files `c706a197...`, database `0cd339f2...`, localization
  `b2244abc...`): (1) the grade A series, `perf/tbjobs/series.py` per window, G = `VP55-HUGE_0350-B` timed 351..355,
  L = `HI-0771-LC21B55-T200` timed 201..210 (5323's windows; the post-load turn not timed, `tbpair.install`), 12 rounds,
  arms interleaved and the order rotated per round, AI logging off, statistics logging on (the pin's D35 settings);
  round 1's stats.db of `on` against `pin` by statscmp (a report: the first differing turn); (2) four sampled runs
  (`perf/sampler`, 10 ms, CPU mode, attribution only) G and L per arm; (3) D24 (`run_d10.py --games tiny,standard
  --allow-subset --jobs 1`) of `on` against its 32-bit twin; (4) one functional run per counting arm on G and L.
- **Metric**: seconds per AI turn = the mean of server.exe's `turn-times.tsv` over the timed turns (boot and load
  excluded); statistics by `perf/tbjobs/analyze.py` (mean, sd, median, min, max, 95 % interval, Welch difference and its
  interval, smallest detectable difference); the job's quiet proof and `perf/quietlock/windowcheck.py`.
- **Explanation**: the profiles' inclusive shares (`perf/evidence/0911/inline0911.py`, inline-aware, against each DLL's
  PDB; `perf/evidence/0976/share0976.py`) of the tactical simulation and its callers, and the counts of the counting
  builds: `perf/evidence/0986/count_patch_0986.py` adds `VP64_P3_COUNT` counters (active only with
  `-DVP64_SPEED_P3_COUNT`) in `TacticalAIHelpers::FindAndExecuteBestUnitAssignments`, the same lines in both trees
  (the function is not changed by #13734): calls, searches, empty searches, units dropped and searched again,
  executions, failed executions, successes, and calls that end after four searches. Config fast, never timed.
- **Different games**: the two arms play the same save, but a changed decision makes a different game from that turn
  on; the timed comparison is then "the same save with the AI of each build", which is what the take changes for a
  player. The first differing turn is reported per window.

## 4. Results `[L, oldpc, job 20261211-163354-89a5, 2026-12-11]`

Submitted 16:33:54 EST on the MC's GO #40780 (quiet, alone on oldpc; the runner's verdict `alone=True,
undisturbed=False, foreign_cores 0.109`); series G 16:35:16-16:42:52, L 16:42:54-16:50:47, profiles 16:50-16:52, D24
refused 16:52 (4.4), counting runs 16:52-16:54, job exit 1 (D24 only). Evidence `perf/evidence/0986/oldpc-89a5/`.

### 4.1 Timing, grade A

Per PERFORMANCE.md: both arms release-pgo with the same profile and server `ee255619`, AI logging off, statistics logging
on, 12 interleaved runs per arm, order rotated per round, one process at a time, quiet job alone on oldpc (logged on),
seconds per AI turn = the mean of server.exe's per-turn times over the timed turns (boot and load excluded:
G 5.33 s, L 3.55 s in both arms). `perf/tbjobs/analyze.py` (`analyze-G.txt`, `analyze-L.txt`):

| Window | pin s/turn (sd, cv, 95 % CI) | on (#13734) s/turn (sd, cv, 95 % CI) | on - pin (95 % CI) | detectable |
|---|---|---|---|---|
| G 351-355 (Huge) | 2.684 (0.028, 1.06 %, 2.666-2.702) | 2.681 (0.031, 1.15 %, 2.661-2.701) | -0.0033 s, **-0.12 %** (-0.0286 .. +0.0220; -1.07 .. +0.82 %), not significant | 0.034 s (1.3 %) |
| L 201-210 (Large, 21 majors) | 1.586 (0.011, 0.71 %, 1.578-1.593) | 1.594 (0.012, 0.76 %, 1.586-1.602) | +0.0081 s, **+0.51 %** (-0.0018 .. +0.0181; -0.11 .. +1.14 %), not significant | 0.013 s (0.84 %) |

Medians G 2.672 / 2.673, L 1.581 / 1.595; min-max G 2.656-2.744 / 2.663-2.777, L 1.573-1.608 / 1.579-1.617.
Machine CPU per run 15.0-22.3 % (mean 16.9 %); 4 G runs flagged by `windowcheck.py series` (pin r4, r7; on r8, r11; +0.16
to +0.50 cores, no named process above 0.12 cores); without them G pin 2.6787, on 2.6818 (n 10 each), the same verdict.
No L run overlaps a flagged window. The pin's s/turn is lower than 0976's on its older pin (G 4.145, L 2.341 on
79e4e8100): the speed packages since then; never compare across sets.

**The game is the same** `[L]`: round 1's statscmp, `on` against `pin`: G **IDENTICAL** in all 15 tables (68,014 rows,
350-356); L identical in all 16 tables through turn 209, first differing turn **210** (the last turn played; 71,538
rows). So over G and L 201-209 #13734 made no AI decision differ, and both arms did the same work; the timed difference
of the windows is the cost of the changed code alone.

### 4.2 Why nothing moved: the counts `[L, oldpc, the same job, counting builds cpin / cnew, one run each]`

The counting builds count inside `TacticalAIHelpers::FindAndExecuteBestUnitAssignments` (section 3). Cumulative to the
last turn the logger rewrote (G 350-355, L 200-210 as the totals name them; the games of the counting arms are the timed
arms' again: G IDENTICAL, L first difference at 210):

| Counter | G pin | G #13734 | L pin | L #13734 |
|---|---|---|---|---|
| calls (`TS_CALL`) | 420 | 420 | 1,414 | 1,414 |
| searches (`TS_ITER`) | 460 | 460 | 1,576 | 1,576 |
| searches with no plan (`TS_EMPTY`) | 123 | 123 | 553 | 553 |
| ... that dropped units and searched again (`TS_DROP`) | 5 | 5 | 15 | 15 |
| plans executed (`TS_EXEC`) | 337 | 337 | 1,023 | 1,023 |
| executions that failed (`TS_EFAIL`) | 36 | 36 | 147 | 147 |
| calls that ended with success (`TS_OK`) | 301 | 301 | 876 | 876 |
| calls that ended after four searches (`TS_FOUR`) | 1 | 1 | 0 | 0 |

Every counter is equal. In these late-game windows the plans the simulation makes are refused 36 times of 337 (10.7 %,
G) and 147 of 1,023 (14.4 %, L), but none of those refusals is one of the cases #13734 models (mixed land and sea
stacking, embarked units' slot, blockers outside the simulation, a hidden garrison, a barbarian coastal city); the
search is repeated only 40 times in 420 calls (G) and 162 in 1,414 (L), 1.10 and 1.11 searches per call, and one call in
1,834 ends after four tries. So the retry loop the commit message describes is rare here, and #13734 removed none of it.

**The most it could save** `[I]`: the unit-assignment search is 7.6 % of a G turn and 18.1 % of an L turn (4.3); the
repeated searches are 8.7 % (G) and 10.3 % (L) of all searches, so even removing every retry would save at most about
0.7 % of G and 1.9 % of L (if a repeated search costs what a first one does), and these windows show no retry of the
kinds it fixes.

### 4.3 The profile before and after `[L, oldpc, the same job]`

One sampled run per window and arm after the timed rounds (`perf/sampler`, 10 ms, CPU mode; attribution only),
symbolized inline-aware against each DLL's PDB (`perf/evidence/0911/inline0911.py`, `inline.txt`, `top-*.txt`; shares by
`perf/evidence/0976/share0976.py`, `share.txt`; physical-frame moves by `tools/x64-dll/pgo/profile_delta.py`,
`delta-G.txt`, `delta-L.txt`):

| Inclusive (% of sampled cycles) | G pin | G on | L pin | L on |
|---|---|---|---|---|
| all sampled cycles | 41.7 G | 42.0 G | 54.5 G | 54.6 G |
| tactical AI (`CvTacticalAI`, `TacticalAIHelpers`; family) | 24.3 | 23.7 | 33.6 | 32.1 |
| - dominance zones (`ProcessDominanceZones`) | 20.7 | 21.4 | 29.3 | 29.7 |
| - unit-assignment search (`FindBestUnitAssignments`) | 7.6 | 8.2 | 18.1 | 17.5 |
| `FindAndExecuteBestUnitAssignments` | 10.5 | 11.2 | 20.4 | 20.8 |
| `ExecuteUnitAssignments` | 1.6 | 2.1 | 1.7 | 1.9 |
| `CvTacticalPosition::` | 6.1 | 6.7 | 14.2 | 14.1 |
| `CvTacticalPlot::` | 1.1 | 0.7 | 1.5 | 2.2 |

The totals differ by +0.3 % (G) and +0.3 % (L), and every row moves by less than 1.5 points in either direction, as
one profile per arm does by chance (a 10 ms sample is about 15 M cycles; the largest self moves in `delta-*.txt` are
0.2-0.5 G, tens of samples, in functions #13734 does not touch, such as `CvPlot::updateYieldFast`). The tactical
simulation's share is the same with and without #13734: it does the same searches (4.2).

**Where an L cost of +0.5 % could come from** `[I]`: the games are the same, so only code can cost; the point estimate
+0.5 % is inside the noise (CI -0.11 .. +1.14 %). Two candidates: the new checks in the simulation (`CvTacticalPlot`'s
domain and stacking tests, the support position's per-move updates), which run in every search; and PGO: the `on`
build has 15 more functions without matching profile data (27 against 12; the functions #13734 changes compile as
without a profile) until the profile is retrained at the next pin. Neither is shown; a retrained profile would remove
the second.

### 4.4 D24 and the sanity run

- **Sanity**: 24 timed runs of `on` (12 G, 12 L), one profile run each, and the counting build `cnew` on G and L all
  ended normally (series exit 0, no failed run); the game state matches the pin's as in 4.1.
- **D24 on oldpc: refused** `[L]`: `run_d10.py`'s launch gate refused at oldpc's 6.8 GB free commit (8 GB floor for a
  heavy start), as 5423 found (MC-B #38859: oldpc and the laptop sit at or under the floor): a D24 step in a testbed job
  never runs there; run it on the workstation (`perf/evidence/0986/d24ws_0986.sh`, a GAP on the MC's GO).
- **D24 on the workstation: PASS** `[L, 2026-12-11 17:14-17:34 EST, a plain GAP on the MC's GO #40945, beside two
  plain GAPs of other workers]`: `tools/d10/run_d10.py --games tiny,standard --allow-subset --jobs 1` of `on`
  (`de279e41`, server bin `ee255619`) against its 32-bit twin (`5e4e697f`), VP 5.5.1 data: tiny and standard pass all
  three parts (writer identity, behaviour identity x64 = x86, cross-load), 1,190 s; huge not run (the subset form of
  5423, 0976, 0964). Report `perf/evidence/0986/d24ws/report.txt`. So #13734 is deterministic across the two bitnesses
  and changes no save layout (it changes no saved field) `[C: the diff touches no Read/Write]`.

## 5. Not verified

- **Other games and turns**: two late windows (G 351-355, L 201-209) on oldpc only, in which #13734 changed no decision.
  Its cases (navies beside land units, embarked stacks, hidden submarines, barbarian coastal cities, support moves) may
  come up more in other phases (early wars, naval maps, barbarian-heavy games); there it changes the game and may save
  retries (bounded above at about 0.7 % G / 1.9 % L of a turn by 4.2's counts, if those windows are typical) or cost.
  Not measured on the workstation, the laptop or the 32-bit DLL.
- **The +0.5 % on L** is not significant; it is neither shown nor excluded below the detectable 0.84 %.
- **PGO**: both arms use beta 8's profile; `on` has 15 more unmatched functions. A retrain at the next pin (the retrain
  rule) changes both arms' code.
- **Headed and windowed**: no game window, no product path, no human-input journey of the change.
- **Counts per run**: one counting run per arm and window; the counts are deterministic for a fixed game (the games are
  identical), not sampled.

## 6. Commands

```
bash perf/evidence/0986/clone_0986.sh            # own --shared fork clone, VP64's 0.1b8h1 pins, upstream master
bash perf/evidence/0986/pick_0986.sh             # x64 pick onto 0364c5b38 (branch task-0986-tactsim-551)
bash perf/evidence/0986/lines_0986.sh fix        # the #line check and the numbers-only commit
bash perf/evidence/0986/trees_0986.sh            # the i0 pick and the build work trees src-pin, src-on, src-x86on
bash perf/evidence/0986/count_trees_0986.sh      # the counting work trees src-cpin, src-con (scratch)
bash perf/evidence/0986/build_0986.sh pin on x86 cpin con   # one LTO link at a time (an LTO slot), about 30 min
python -I -X utf8 perf/evidence/0986/tb0986.py saves|arms|inputs
python -I -X utf8 perf/evidence/0986/job0986.py --mode all --dry-run
python -I -X utf8 perf/evidence/0986/tb0986.py submit --grant <GO> --name "0986 ..." --expect-min 90 -- --mode all
bash perf/evidence/0986/analyze_0986.sh <job>    # fetch, analyze.py, windowcheck, compares, profiles (about 5 min)
bash perf/evidence/0986/d24ws_0986.sh <GO>       # D24 on the workstation (a plain GAP), about 20-25 min
```
