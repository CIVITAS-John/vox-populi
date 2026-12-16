# Ticket 5513: six tactical AI fixes by CIVITAS-John (#13838, #13839, #13842, #13844, #13846, #13849): picks and AI turn time on VP 5.5.1

Ticket 5513 (2026-12-12, impl-5513, account B): take upstream VoxPopuliTeam/Vox-Populi #13838, #13839, #13842, #13844,
#13846 and #13849 (CIVITAS-John, trusted list D358, all merged 2026-12-12 18:53-18:59 EST) into the fork. Checks:
a fast build, D24 save identity, and an AI turn-time comparison done as in 0986 (`turn-time-0986.md`), by
`docs/briefs/PERFORMANCE.md`. Marks: `[C]` read in code or a dump, `[L]` measured in a run, `[I]` inferred.

**In brief** (2026-12-12, oldpc job `20261212-200800-47e0`, grade A: 12 interleaved rounds of three arms per window,
all release-pgo with the pin's profile on the VP 5.5.1 x64 pin `623567bc1` with #13734 under every arm):
- **The six together make the AI turn faster.** G (Huge 351-355): -0.97 % (95 % CI -1.67 .. -0.27 %). L (Large
  201-210): -1.58 % (CI -1.82 .. -1.34 %). Both are significant. These are different games from the first timed turn
  (351 and 201), so the comparison is "the same save played by each build's AI", which is what the take changes for a
  player.
- **The AI does more tactical work but each search costs less.** Counting builds: L has +3.6 % calls and +4.1 %
  searches. Yet the unit-assignment search's share of a turn falls (L 18.3 % to 15.4 %, one profile per arm), so a
  search costs about 20 % less on L `[I]`. Candidates: #13846 drops a tactical-plot lookup and blocker test per
  reachable plot from `updateMoveAndAttackPlotsForUnit`, and #13839 stops copying a `std::map` per support step.
- **#13849 alone (`p49`)**: the game is IDENTICAL to base on G and L (statscmp over every table), as upstream says. Its
  time is not measurably different: G -0.06 % (CI -0.86 .. +0.74 %), L +0.22 % (CI -0.31 .. +0.76 %). Its function
  `CvAIOperation::GetGatherTolerance` gets 0.00 % of the sampled cycles in every profile, so the gain it was taken for
  is below anything a turn can show. Under D358 it costs nothing measurable and changes no game.
- **Checks**: D24 PASS (tiny and standard, all three parts, the take against its 32-bit twin, on the workstation); fast
  build exit 0; every pick clean with upstream's patch id.
- **Verdict for the take**: the AI turn time does not get worse; it improves by about 1-1.6 % in these windows.

## 1. What the six change `[C, upstream commits, read 2026-12-12]`

Upstream's merge order, oldest first; every commit is a squash commit by John Chen (CIVITAS-John), all in
`CvGameCoreDLL_Expansion2/`:

| PR | Upstream commit | Files (+/-) | What it changes |
|---|---|---|---|
| #13849 | `43d2f7de3` | CvAIOperation.cpp +13 -7 | `CvAIOperation::GetGatherTolerance`: a naval operation's `pArmy->IsAllOceanGoing()` is asked once, at the first water plot of the 19 ring-2 plots, not once per water plot. The commit says the result is the same; the function walks the army's units each time ("Walking the army can also clear duplicate slots") |
| #13844 | `f7b87070a` | CvTacticalAI.cpp/.h +36 -27 | the simulation (`CvTacticalPosition::addAssignment`, `CvTacticalPlot::removeEnemyUnitIfPresent(bool bMovingIn)`): killing a city's garrison no longer counts as taking the city. The plot stays an enemy city until a unit moves in, so it is not freed and stays a target; defenders are counted before this attack's damage is applied |
| #13846 | `9fc676934` | CvTacticalAI.cpp/.h +18 -9 | `updateMoveAndAttackPlotsForUnit` no longer drops reachable plots that have no tactical plot yet. The new `getTactPlotForMove` checks the tactical plot and its non-simulated blockers when a move is considered, so a plot revealed by an earlier move of the same plan can be used |
| #13842 | `a3786c7d6` | CvTacticalAI.cpp +18 -6 | `ExecuteUnitAssignments`: held units (A_HEAL, A_FINISH) are collected, and whether each still needs healing is decided on the final board after every attack. A wounded unit whose adjacent enemy died later in the plan stays available to retreat and heal |
| #13838 | `0747ca360` | CvTacticalAI.cpp +19 -5 | `addAssignment`: after new contact (visibility) or a city capture, the simulation restarts even when no unit is left, if a unit on a temporary finish (A_FINISH_TEMP, moves left, alive, land or sea) can still act |
| #13839 | `240d22ca5` | CvTacticalAI.cpp/.h +37 -57 | `AddSupportMoves` / `CvSupportPosition`: the checkpoints become a vector of the attack positions plus the final position, so support units (a Great General) can reposition after the last attack; `makeNextAssignments` took a `std::map` of positions BY VALUE (a copy per call) and now takes a const reference to the vector |

All six change AI decisions except #13849 (upstream: same result). Without #13734 under them they do not apply:
#13846 conflicts on the x64 pin `623567bc1` alone (section 2).

## 2. Picks and branches `[C, 2026-12-12]`

My own `--shared` clone `C:/c5-64bit-work/5513/fork` (handle identity, D329; `perf/evidence/5513/clone_5513.sh`).
`git cherry-pick` without `-x` (D95: no cherry-pick line), authors and author dates kept, committer the handle:

| Branch (fork VP64) | Base | Commits | Note |
|---|---|---|---|
| `take/upstream-13838-551` | VP 5.5.1 x64 pin `623567bc1` (`deps/dll.lock`, x64-0.1b9-pins) | `1148c0933` #13734, `5ffc67ce3` #13849, `803b3f8f8` #13844, `552b47ec1` #13846, `b18a36332` #13842, `a089892e0` #13838, `61c52d00b` #13839, `186ba30dc` `#line` (head) | the take for the next pin move |
| `take/upstream-13838-551-i0` | VP 5.5.1 i0 pin `f8326e6d8` (`deps/i0.lock`) | `98e81171d` #13734, `626bb2402`, `72355e8be`, `bae3cd197`, `e88ea2544`, `6ba1b1b05`, `70e127a5f` (head) | D24's 32-bit twin; i0 files have no `VP64_` block or `#line` |
| `scratch/5513-base` (local only) | `623567bc1` | #13734 `9af72b7bf` + `#line` `5e494c16c` | timing arm `base` |
| `scratch/5513-p49` (local only) | `623567bc1` | #13734 `3a28ebeee` + #13849 `9239741b2` + `#line` `20a7a14dd` | timing arm `p49` |

- Every pick is clean, and `git patch-id --stable` of each equals upstream's (#13734 `42a9b63f`, #13849 `2c6b855f`,
  #13844 `04ae49cd`, #13846 `42668b10`, #13842 `560fb30b`, #13838 `b3251961`, #13839 `be79080b`;
  `perf/evidence/5513/branches.log`).
- **#13734 is under the six.** In upstream's history #13734 (`5ec0e50e5`) comes before them. The pin has no #13734
  (0986's take waits for the next pin move). The six alone on `623567bc1`: #13849 and #13844 apply, #13846 conflicts in
  CvTacticalAI.cpp (`trypick_5513.sh`). So the take branch carries #13734 first. If the next pin move takes #13734 from
  0986's branch (`task-0986-tactsim-551`, made on 0.1b8h1's pin), it takes these six after it and checks the `#line`
  numbers again.
- **`#line`.** At the pin, CvTacticalAI.cpp has 32 `#line` lines and CvTacticalAI.h has 12, all correct
  (`perf/evidence/0986/line_check_0986.py`). After the seven picks, 21 and 11 of them are wrong; the numbers-only commit
  `186ba30dc` ("VP64 packages: #line numbers after the upstream picks", 32 lines changed) fixes them, and the check
  passes at the head. CvPlot.cpp and CvAIOperation.cpp have no `#line` lines.
- **VP 5.4.8: no pick** (MC #42300: AI changes stay on the 5.5.1 line; D410 gives 5.4.8 crash fixes only). The code is
  not there in this form anyway: on the 5.4.8 x64 pin `40f92d7b6`, #13734 conflicts in CvTacticalAI.cpp/.h, and #13846
  conflicts after the two picks that apply (#13849, #13844). CvTacticalAI.cpp differs from the 5.5.1 pin's by 1,547
  lines (+1,527 -290 over the three files; `diff548.log`: upstream changed the tactical AI in about 25 commits since
  Release-5.4.8).

## 3. Method

The form is 0986's section 3.

- **Builds** (`build_5513.sh`, workstation, 2026-12-12; `build-results.txt`). Fast builds ran in plain GAP #42307
  (19:38-19:44 EST). The LTO links ran in LTO slot #42318 (--beside-plain, the MC's GO #42300 and #42305; 19:46-20:10).
  Outputs are under `F:/c5-64bit-work/5513/<kind>/`:

| Kind | Source | Configuration | DLL SHA-256 | Time | PGO unmatched (of 30,175) |
|---|---|---|---|---|---|
| `fast` | take head `186ba30dc` | fast | `269e9ae0...` | 83 s, 0 errors, 0 unresolved | - |
| `cbase` | `5e494c16c` + counters | fast, `CL=-DVP64_SPEED_P3_COUNT` | `8b3ef5f3...` | 84 s | - |
| `csix` | `186ba30dc` + counters | the same | `e9150493...` | 87 s | - |
| `base` | `5e494c16c` | release-pgo, `vp64-623567bc1` | `13516d8d...` | 378 s | 15 (12 hash, 3 missing): #13734's functions |
| `six` | `186ba30dc` | the same | `17cca864...` | 370 s | 22 (13 + 9) |
| `p49` | `20a7a14dd` | the same | `66d8de8e...` | 463 s | 16 (13 + 3) |
| `x86` | i0 `70e127a5f` | `build_vp_clang.py --config release` | `750a89a7...` | 336 s | - |

- **Arms** (all `tools/x64-dll/build.py --config release-pgo --profile vp64-623567bc1.profdata --profile-unlocked`, the
  pin's own profile `71f784ac...`, `perf/evidence/5513/build_5513.sh`): `base` = pin + #13734 + `#line`, `six` = the
  take branch, `p49` = pin + #13734 + #13849 + `#line`. Each ships with server.exe `ee255619` and the x64 libraries of
  5423's inputs (`tb5513.py arms`).
- **One oldpc quiet job** (`perf/evidence/5513/job5513.py --mode all`, TB_GRANT 5513-O1, MC-B #42302) on VP 5.5.1's test
  data (5381's `testdata551`): (1) a grade A series per window, `perf/tbjobs/series.py`: G = `VP55-HUGE_0350-B` timed
  351..355, L = `HI-0771-LC21B55-T200` timed 201..210, 12 rounds of the three arms interleaved with the order rotated,
  AI logging off, statistics logging on. statscmp compares round 1's stats.db of `six` and of `p49` against `base` (a
  report, giving the first differing turn). (2) four sampled profile runs, base and six on G and L (`perf/sampler`,
  10 ms). (3) one run each of the counting builds `cbase` / `csix` (fast, `-DVP64_SPEED_P3_COUNT`, 0986's counters in
  `FindAndExecuteBestUnitAssignments`, `count_trees_5513.sh`) on G and L.
- **Metric and statistics** as 0986: seconds per AI turn = the mean of server.exe's `turn-times.tsv` over the timed
  turns; `perf/tbjobs/analyze.py`; the quiet proof and `perf/quietlock/windowcheck.py`. The job must meet the count rule
  of MC-B #41658: foreign cores under 0.35 and `disturbed_by` empty.
- **Why three arms**: `six` against `base` is what the take changes for a player (a different game once a decision
  differs). `p49` against `base` isolates #13849, which should leave the game unchanged, so its timing difference is
  code cost alone. D358 asks the comparison to show #13849's gain.
- **D24** on the workstation (oldpc's commit floor refuses it, 0986 4.4): `tools/d10/run_d10.py --games tiny,standard
  --allow-subset --jobs 1` of `six` against its 32-bit twin.

## 4. Results `[L, oldpc, job 20261212-200800-47e0, 2026-12-12]`

Submitted 20:08 EST on TB_GRANT 5513-O1 (MC-B #42302), from the pushed branch `task-5513-upstream-13838-take`
`3e04f05f2`. The job ran alone and quiet on oldpc: series G 20:10:24-20:21:31, L 20:21:32-20:33:13, then profiles and
counting runs; it ended 20:36:25 with exit 0. Count fields (MC-B #41658): foreign cores 0.072, `disturbed_by` empty,
no games outside the job, no `refused` line in job.log; the runner's `undisturbed=False` comes from the windowcheck
flags below. Evidence: `perf/evidence/5513/oldpc-47e0/`.

### 4.1 Timing, grade A

All three arms are release-pgo with the pin's profile and server `ee255619`. AI logging is off and statistics logging
on. Each window has 12 rounds of the three arms, interleaved, with the order rotated each round, one process at a time.
The metric is seconds per AI turn over the timed turns (boot and load excluded: G about 5.2 s, L about 3.5 s in every
arm). Statistics by `perf/tbjobs/analyze.py --ref base` (`analyze-G.txt`, `analyze-L.txt`):

| Window | base s/turn (sd, cv) | six (sd, cv) | p49 (sd, cv) | six - base (95 % CI) | p49 - base (95 % CI) |
|---|---|---|---|---|---|
| G 351-355 (Huge) | 2.626 (0.027, 1.01 %) | 2.601 (0.014, 0.53 %) | 2.625 (0.023, 0.86 %) | -0.0254 s, **-0.97 %** (-1.67 .. -0.27 %), significant; detectable 0.024 s | -0.0016 s, **-0.06 %** (-0.86 .. +0.74 %), not significant; detectable 0.028 s |
| L 201-210 (Large, 21 majors) | 1.573 (0.005, 0.31 %) | 1.549 (0.004, 0.24 %) | 1.577 (0.012, 0.79 %) | -0.0249 s, **-1.58 %** (-1.82 .. -1.34 %), significant; detectable 0.005 s | +0.0035 s, **+0.22 %** (-0.31 .. +0.76 %), not significant; detectable 0.011 s |

Medians: G 2.616 / 2.598 / 2.615, L 1.572 / 1.549 / 1.571. Min-max: G 2.601-2.692 / 2.588-2.640 / 2.606-2.669, L
1.565-1.584 / 1.544-1.555 / 1.567-1.600.

`windowcheck.py` flagged 4 of 51 measured windows (`windowcheck-proof.txt`; at most 0.34 cores, mostly MsMpEng.exe at
about 0.1 core). Without the flagged runs the verdicts are the same: G six -1.10 % (CI -1.76 .. -0.45), p49 -0.32 % (CI
-1.08 .. +0.44); L six -1.45 % (CI -1.65 .. -1.25), p49 +0.35 % (CI -0.16 .. +0.87). Never compare these numbers across
sets: 0986's arms sat on 0.1b8h1's pin (G 2.684, L 1.586), these on `623567bc1` with #13734.

**The games** `[L]`: statscmp of round 1's stats.db. `six` against `base` is DIFFERENT from the first timed turn, G at
351 (15 tables, 68,020 rows) and L at 201 (16 tables, 71,492 rows): the six change AI decisions at once in both late
games. `p49` against `base` is IDENTICAL in every table (G 68,014 rows, L 71,538 rows). So #13849 changes no decision
here, and the `p49` difference is the cost of its code alone.

### 4.2 The counts `[L, the same job, counting builds cbase / csix, one run each]`

These are 0986's counters in `TacticalAIHelpers::FindAndExecuteBestUnitAssignments`, cumulative to the last turn
rewritten (G to 355, L to 210). The counting arms play the timed arms' games again (csix against cbase: DIFFERENT from
351 and 201, as above).

| Counter | G base | G six | L base | L six |
|---|---|---|---|---|
| calls (`TS_CALL`) | 420 | 428 | 1,414 | 1,465 |
| searches (`TS_ITER`) | 460 | 467 | 1,576 | 1,640 |
| searches with no plan (`TS_EMPTY`) | 123 | 127 | 553 | 585 |
| ... that dropped units and searched again (`TS_DROP`) | 5 | 4 | 15 | 16 |
| plans executed (`TS_EXEC`) | 337 | 340 | 1,023 | 1,055 |
| executions that failed (`TS_EFAIL`) | 36 | 36 | 147 | 159 |
| calls that ended with success (`TS_OK`) | 301 | 304 | 876 | 896 |
| calls that ended after four searches (`TS_FOUR`) | 1 | 1 | 0 | 0 |

The base column equals 0986's pin and #13734 columns exactly. 0986 found #13734 changed no decision in these windows,
so its counts were the pin's. With the six, the AI makes more tactical calls (G +1.9 %, L +3.6 %), runs more searches
(G +1.5 %, L +4.1 %) and executes more plans (G +0.9 %, L +3.1 %). That fits #13838's restarts after new contact and
#13844's continued attacks on a city whose garrison fell `[I]`. The share of failed executions stays the same (G 10.7 %
and 10.6 %, L 14.4 % and 15.1 %).

### 4.3 Why the turn is faster: the profile `[L, the same job, one sampled run per window and arm]`

`perf/sampler`, 10 ms, CPU mode, symbolized inline-aware against each DLL's PDB (`inline0911.py`, `share0976.py`;
`share.txt`, `top-*.txt`; physical-frame moves in `delta-*.txt`):

| Inclusive (% of sampled cycles) | G base | G six | L base | L six |
|---|---|---|---|---|
| all sampled cycles | 41.0 G | 40.4 G | 54.4 G | 53.3 G |
| tactical AI (`CvTacticalAI::` family) | 22.4 | 22.0 | 31.7 | 31.6 |
| `FindAndExecuteBestUnitAssignments` | 12.7 | 11.5 | 20.6 | 18.7 |
| - unit-assignment search (`FindBestUnitAssignments`) | 8.5 | 8.2 | 18.3 | 15.4 |
| - `ExecuteUnitAssignments` | 2.7 | 2.1 | 1.9 | 2.3 |
| `AddSupportMoves` | 0.3 | 0.4 | 1.9 | 1.2 |
| `CvTacticalPosition::` | 7.3 | 5.5 | 14.2 | 11.3 |
| `CvTacticalPlot::` | 1.2 | 0.5 | 1.5 | 1.5 |
| `CvAIOperation::GetGatherTolerance` (#13849) | 0.00 | 0.00 | 0.00 | 0.00 |
| path finding (`FindPathWithCurrentConfiguration`) | 38.0 | 39.9 | 22.4 | 24.3 |

- **Cost per search** `[I]`, from one profile and one count per arm. L: 9.95 G cycles over 1,576 searches is about 6.3 M
  a search for base; 8.22 G over 1,640 is about 5.0 M for six (-21 %). G: 7.5 M against 7.1 M (-6 %). The time inside
  `CvTacticalPosition::` falls most (L 7.70 G to 6.03 G, G 2.98 G to 2.21 G); `getPreferredAssignmentsForUnit` and
  `addAssignment` lead the self-time drops in `delta-L.txt`.
- **#13846** `[C, the diff]`: the base code made a `getTactPlot` lookup plus an `isBlockedByNonSimUnit` test for every
  reachable plot of every unit in every position (`updateMoveAndAttackPlotsForUnit`; the comment called it the "last
  (expensive) check"). The take moves that test into `getTactPlotForMove`, which runs only for the plots
  `getPreferredAssignmentsForUnit` actually looks at. That is the likeliest source of the cheaper search.
- **#13839** `[C, the diff]`: `CvSupportPosition::makeNextAssignments` took
  `const map<const CvTacticalPosition*, const CvTacticalPosition*>` BY VALUE: a copy of the map for each support position
  expanded. It now takes a const reference to a vector. Matching this, `AddSupportMoves` on L falls from 1.9 % to
  1.2 % of a turn although the six place support units after the last attack as well.
- **Path finding** rises by 1.6-1.9 points of share, and in absolute cycles (L 12.2 G to 13.0 G). Different games move
  different units, so this is the games differing, not the code `[I]`. The six do not touch the path finder.
- One profile per arm is noisy: moves under about 0.5 G of self time are within chance (0986 4.3). The direction is
  the same in both windows and agrees with the timed series, which is the result; the attribution above is the
  explanation, `[I]` where marked.

### 4.4 #13849 on its own

The p49 arm differs from base only in `CvAIOperation.cpp` (`git diff --stat`, section 2). The game is the same in both
windows (4.1), and no sampled cycle in four profiles falls in `GetGatherTolerance`, inlined or not. The function runs
for a naval operation's gathering check, over 19 ring-2 plots, at most once per army per turn `[I]`. The upper bound
of the gain is therefore below the 10 ms sampler's resolution: under 0.01 % of a turn in these windows. The series puts
it inside -0.86 .. +0.74 % (G) and -0.31 .. +0.76 % (L). The gain upstream's message describes is real but too small to
see in a turn here. #13849 changes no game result in these windows, and its cost is not measurable either way.

### 4.5 D24 and the sanity run

- **Sanity** `[L]`: all 72 timed runs, 4 profile runs and 4 counting runs ended normally (series exit 0, no failed run;
  `judge.txt`: job5513 all PASS).
- **D24 on the workstation: PASS** `[L, 2026-12-12 20:13-20:37 EST]`: `tools/d10/run_d10.py --games tiny,standard
  --allow-subset --jobs 1` of `six` (`17cca864`, server bin `ee255619`) against its 32-bit twin (`750a89a7`), VP 5.5.1
  data. Tiny and standard pass all three parts (writer identity, behaviour identity x64 = x86, cross-load) in 1,409 s;
  huge was not run (the subset form of 0986 and 5423); no `refused` line in the log (`perf/evidence/5513/d24ws/report.txt`).
  So the take is deterministic across the two bitnesses and changes no save layout `[C: no diff touches a Read or
  Write]`.
- **Desk note**: D24 ran in a plain GAP (#42334). MC-B said afterwards that a headless D24 is a game run, so it is a
  SLOT that needs the MC's GO. The run finished; no later run was started without that GO.

## 5. Not verified

- **Other games and turns**: only two late windows on oldpc (G 351-355, L 201-210). The six change decisions from the
  first turn in both, so other phases (early wars, naval maps, sieges with garrisons, Great Generals at the front) may
  show other times. Not measured on the workstation, the laptop or the 32-bit DLL.
- **Behaviour**: that the AI plays better (keeps attacking a city after its garrison falls, heals, repositions support
  units) is upstream's claim. Here only "different games, deterministic, faster" is shown; no AI-quality measure and no
  game was watched.
- **The attribution** (4.3) rests on one profile per arm and window. The two named sources are read from the diffs and
  agree with the profile, but neither was isolated by its own arm.
- **#13849's gain** is not shown: it is below what a turn or a 10 ms profile can see (4.4).
- **PGO**: every arm uses the pin's profile `vp64-623567bc1`, and the changed tactical functions are unmatched (15 to 22
  of 30,175). The retrain at the next pin changes all arms' code.
- **VP 5.4.8**: no pick (section 2); nothing measured there.
- **Headed and windowed**: no game window, no product path, no human-input journey of the change.
- **The next pin move**: the take branch sits on `623567bc1`. If the next pin moves elsewhere, the picks and the
  `#line` numbers are redone there (`branches_5513.sh` shows how).

## 6. Commands

```
bash perf/evidence/5513/clone_5513.sh            # own --shared fork clone, both lines' pins, upstream master
bash perf/evidence/5513/trypick_5513.sh <n> <base> [picks first]   # a dry try in a throwaway worktree
bash perf/evidence/5513/branches_5513.sh         # take branches + arm trees, #line commits, patch ids
bash perf/evidence/5513/count_trees_5513.sh      # counting trees src-cbase, src-csix (scratch)
bash perf/evidence/5513/build_5513.sh fast cbase csix   # a plain GAP
bash perf/evidence/5513/build_5513.sh base six p49 [x86]   # an LTO slot, one link at a time
python -I -X utf8 perf/evidence/5513/tb5513.py saves|arms|inputs
python -I -X utf8 perf/evidence/5513/job5513.py --mode all --dry-run
python -I -X utf8 perf/evidence/5513/tb5513.py submit --grant <GO> --name "5513 ..." --expect-min 50 -- --mode all
bash perf/evidence/5513/analyze_5513.sh <job>    # fetch, analyze.py --ref base, windowcheck, compares, counts, profiles (~5 min)
bash perf/evidence/5513/d24ws_5513.sh            # D24 on the workstation (about 24 min; a SLOT on the MC's GO, see 4.5)
bash perf/evidence/5513/push_5513.sh [push]      # identity and privacy check, then the two take branches to VP64
```
`slot_5513.sh` posts its desk START itself. `ticketq.py post` prints `posted #<id>` on stderr, so a script that reads
the id captures `2>&1` (the first GAP lost its id this way, 2026-12-12 19:38).
