# Camera-move baseline 2: stock, 0.1b9h3 and main (ticket 6007)

Written 2026-12-24 by impl-6007 (account B, branch `task-6007-camera-baseline-2`). It repeats 5522's series
([auto-cycle-pan-cost.md](auto-cycle-pan-cost.md) 14) on today's builds. `[L]` measured in the game, `[C]` read in code or files,
`[I]` inferred. Rule, written before any run: `perf/evidence/6007/RULE.md`; tables: `perf/evidence/6007/tables/`.

## 1. Answer

- **The epic's limits read "met" for 0.1b9h3 and for main on both saves** `[L]`: no freeze over 50 ms was seen (2.1 to 2.4 min of
  camera movement a build and save), and the world-update 1 % low is 94.8 % / 96.2 % of stock's on Large and 110.9 % / 99.5 % on Huge
  (limit 90 %). None of the four 1 % low verdicts is shown: every interval crosses the limit. **n = 6 cannot tell 85 % from 90 %; about 50
  launches an arm would.**
- **On Large the 1 % low passes only because stock's own longest frame is longer** (the first frame of the first auto pan: 154 ms in stock,
  about 112 ms in ours). Read afterwards without each launch's longest frame, it is 84 % / 86 % of stock's, under the limit (section 4).
- **The product is still slower than stock while the camera moves** `[L]`: frame mean +3.08 ms (0.1b9h3) and +2.67 ms (main) on
  Large, +1.12 and +0.87 ms on Huge; the p99 is 2.2 to 5.8 ms longer. All shown.
- **Main is a little faster than 0.1b9h3 on Large**: frame mean -0.41 ms (2.3 %), p99 -1.33 ms, both shown. On Huge no difference is
  shown (-0.26 ms, smallest detectable 0.41).
- **On Large the server alone cannot reach stock any more** `[I]`: main's frame without any wait for the server is 16.2 ms, stock's
  whole frame 14.8 ms. On Huge it is 13.25 against 13.70 ms.

## 2. The series `[L]`

| | |
|---|---|
| machine | laptop, copy tb1-551, EXE build 4390913, VP 5.5.1; back buffer 1530 x 835, window client 3825 x 2087; vsync off, exact lockstep; RTSS not running |
| arms | stock; h1 = the released 0.1b9h3 with its defaults; main = h1 with the files of main `c250ddda94` laid over it (`mset-main.txt`; DLL pin `90095357a`, DLL batch 7 not in it) |
| saves | C5522-LARGE-T200 (turn 200, 28 pans a launch), C5522-HUGE_0350 (turn 350, 24 pans); the same camera course in every launch |
| jobs | 6 a save, one launch of each arm in each, orders shm hms msh smh mhs hsm. All 12 counted by the rule, none void or replaced |
| background load | foreign cores 0.174-0.191 (Large), 0.180-0.209 (Huge): audiodg (the game's sound) the most, then MsMpEng and svchost. The quiet record says `undisturbed=False` (its limit is 0.1), so the series is not called grade A although n = 6 interleaved |
| raw logs | `D:/c5-64bit-evidence/6007/` (L, H; the uncounted first launches in first, first2) |

- **What main - 0.1b9h3 compares**: two builds as they are, not one change. The installer's files are its release build; main's were
  built without LTO, and keys newer than 0.1b9h3 take the table's default.
- **The break.** Large jobs 1 to 4 ran on 2026-12-23 11:43-13:51 EST, Large 5 and 6 and all Huge jobs in the night from 22:18 to 12-24. In
  between, pair games ran on the laptop and its Steam client changed to another account (16:03), a change of the machine. No restart, the same
  Windows build and graphics driver on both sides. Steam's processes had 3.6-3.9 % of the foreign CPU time before it, 4.0-4.8 % after it.
  Every job holds all three arms, so the change falls on all alike. Frame mean, arm - stock, a job: h1 3.08 2.78 3.41 3.44 before, 2.98 2.79
  after; main 2.68 2.69 2.64 3.07 before, 2.21 2.72 after. 1 % low, main - stock: -0.88 -0.51 -2.96 -3.36 before, -0.42 +1.96 after.
  The rest: `tables/L-extra.tsv`. Two jobs after it are too few to show or rule out an effect.

## 3. The limits (architect-2026-11-22-frame-pacing-epic.md section 5) `[L]`

| limit | save | 0.1b9h3 | main |
|---|---|---|---|
| 1a no freeze over 50 ms | Large | met: 0 in 2.41 min | met: 0 in 2.32 min |
| | Huge | met: 0 in 2.10 min | met: 0 in 2.06 min |
| 1b 1 % low at least 90 % of stock's | Large (stock 27.4 fps) | 26.0 fps, 94.8 %: met, undecided at 95 % | 26.4 fps, 96.2 %: met, undecided at 95 % |
| | Huge (stock 27.8 fps) | 30.8 fps, 110.9 %: met, undecided at 95 % | 27.7 fps, 99.5 %: met, undecided at 95 % |
| 1b's margin, arm - 0.9 x stock, fps | Large | +1.31 [-0.02, +2.65] | +1.71 [-0.21, +3.64] |
| | Huge | +5.80 [-1.07, +12.66] | +2.65 [-9.44, +14.74] |
| 1c 0.1 % low, fps (no limit; stock 6.6 Large, 16.0 Huge) | Large | 8.9 | 9.1 |
| | Huge | 21.3 | 14.4 |
| 4 every freeze has a named cause | both | met: there was none | met: there was none |
| 2 workstation under load, 3 memory of P5 and P6, 5 the owner's check | - | not tested | not tested |

"No freeze" means none seen in those minutes, not that none exist. World intervals over 50 ms with a single present (long frames, not freezes):

| save | stock | 0.1b9h3 | main | where |
|---|---|---|---|---|
| Large | 7, up to 182 ms | 6, up to 130 ms | 6, up to 122 ms | one a launch at the first auto pan, in every arm; class EXE-before-insertion (the EXE's own work). Stock has one more of 53 ms |
| Huge | 4, up to 337 ms | 1, 197 ms | 3, up to 221 ms | auto pan 6; class EXE-update (its part `pre` is 190-213 ms). Stock has one more of 65 ms at pan 1 |

On Huge the frame at auto pan 6 came in some launches only (stock 3 of 6, 0.1b9h3 1, main 3). A launch with it has a 1 % low of
17-23 fps, one without it 31-38. So the Huge 1 % low counts how often that frame came, and its interval is wide for that reason. What the EXE
does in it is not known.

## 4. The Large 1 % low without the longest frame (thought of after the numbers were known; no verdict)

The low is the mean of the slowest 1 %, about 13 frames a launch. `extra6007.py` leaves the single longest one out, in every arm:

| save | stock | 0.1b9h3 | main |
|---|---|---|---|
| Large, fps | 36.8 | 31.0 = 84.1 %; margin -2.17 [-4.25, -0.09] | 31.6 = 85.8 %; margin -1.56 [-3.00, -0.12] |
| Huge, fps | 36.0 | 33.0 = 91.6 %; margin +0.59 [-1.66, +2.84] | 33.0 = 91.9 %; margin +0.68 [-1.86, +3.22] |

The Large drags, which have no frame over 50 ms, say the same: 1 % low 44.7 in stock, 32.8 (73 %) and 34.6 (77 %) in ours. On Huge the drags
have 43.2 against 40.9 and 42.7. So "met" on Large should not be read as "as smooth as stock".

## 5. The comparisons `[L]` (Welch 95 %; "shown" = the job-paired interval excludes 0 too)

| while the camera moves | stock | 0.1b9h3 | main | 0.1b9h3 - stock | main - stock | main - 0.1b9h3 |
|---|---|---|---|---|---|---|
| **Large** frame mean, ms | 14.82 | 17.90 | 17.49 | **+3.08 [+2.78, +3.39]** | **+2.67 [+2.34, +3.00]** | **-0.41 [-0.72, -0.10]** |
| frame p99, ms | 23.0 | 28.8 | 27.5 | **+5.83 [+4.60, +7.06]** | **+4.50 [+3.12, +5.88]** | **-1.33 [-2.52, -0.14]** |
| world-update 1 % low, fps | 27.4 | 26.0 | 26.4 | not shown (detectable 2.1) | not shown (2.4) | not shown (1.9) |
| world updates a second | 68.8 | 57.0 | 58.3 | -11.8 | -10.5 | +1.3 |
| world intervals over 25 ms a minute | 23 | 203 | 133 | +180 | +110 | -70 |
| **Huge** frame mean, ms | 13.70 | 14.82 | 14.56 | **+1.12 [+0.82, +1.42]** | **+0.87 [+0.58, +1.15]** | not shown (0.41) |
| frame p99, ms | 24.3 | 27.5 | 26.5 | **+3.17 [+1.95, +4.39]** | **+2.17 [+1.10, +3.23]** | not shown (1.7) |
| world-update 1 % low, fps | 27.8 | 30.8 | 27.7 | not shown (13.6) | not shown (13.9) | not shown (9.0) |
| world updates a second | 74.3 | 68.6 | 69.8 | -5.7 | -4.5 | +1.2, not shown |
| world intervals over 25 ms a minute | 33 | 79 | 66 | +46 | +33 | -13, not shown |

- The frame mean, frame p99 and 1 % low were named as the primary metrics before the run; the others describe.
- The picture shown was the camera's own in every present of both builds (exact share 1.000). World age p50 / p99: Large 14.3 / 24.4 ms in
  0.1b9h3, 13.9 / 22.7 in main; Huge 11.2 / 22.3 and 11.0 / 20.9.
- The far jump had no frame over 50 ms in any arm.
- Private memory, highest, EXE / server: Large 1517 / 2418 MB in 0.1b9h3, 1498 / 2393 in main; Huge 1458 / 2941 and 1455 / 2927.
  Stock's is not sampled by this job.
- Stock's frames come from the Lua hook's 1 ms clock; the product's world intervals from the compositor's record.

**Beside 5522** (2026-12-12, the same method and laptop, but other VP DLL and release: an indication, no interval). Frame mean over
stock's: Large +6.39 ms (0.1b8h1) then, +3.08 (0.1b9h3) now; Huge +3.75 then, +1.12 now. The Large 1 % low was 85.1 % and 80.3 % of stock's
then, both under the limit; the Huge one 77.0 %. Stock itself read 16.15 ms on Large then and 14.82 now.

## 6. Where main's frame goes, and 6006's open question `[L]` (6006's tools on this series; 6 launches an arm)

| ms a frame (exact presents) | Large 0.1b9h3 | Large main | main - 0.1b9h3 | Huge 0.1b9h3 | Huge main | main - 0.1b9h3 |
|---|---|---|---|---|---|---|
| frame | 17.75 | 17.37 | | 14.71 | 14.45 | |
| head (the EXE, present to the next camera publish) | 3.46 | 3.64 | +0.18 [+0.03, +0.34] | 3.54 | 3.70 | +0.16 [+0.02, +0.29], paired not shown |
| E (the EXE, publish to insertion) | 11.45 | 12.05 | +0.60 [+0.27, +0.94] | 8.80 | 9.14 | +0.35 [+0.13, +0.56] |
| S (the server, publish to ready) | 13.62 | 12.91 | -0.71 [-0.99, -0.43] | 10.43 | 9.80 | -0.63 [-0.85, -0.41] |
| what the server adds, max(E, S) - E | 2.30 | **1.14** | | 1.94 | **1.20** | |
| S: wake | 1.10 | **0.02** | -1.07 [-1.44, -0.71] | 0.20 | 0.02 | -0.17 [-0.26, -0.09] |
| S: predraw | 1.40 | 0.87 | -0.53 [-0.73, -0.33] | 2.48 | 1.31 | -1.16 [-1.41, -0.92] |
| S: units (Large: 4.55 of main's 5.10 at the join) | 4.61 | 5.10 | +0.49 [+0.22, +0.75] | 0.59 | 0.69 | +0.10 [+0.08, +0.12] |
| S: models | 1.99 | 2.23 | +0.24 [+0.13, +0.36] | 1.20 | 1.48 | +0.28 [+0.22, +0.34] |
| S: water | 1.28 | 1.35 | +0.07 [+0.02, +0.12] | 0.88 | 1.10 | +0.22 [+0.17, +0.26] |

The stage rows hold only presents with a `pass long:` line (33 to 34 % on Large, 28 to 30 % on Huge), which lean to long passes.

- **6006's question is answered: with 5708 in the build the wake on Large is 0.02 ms**, from 1.10. What the server adds to the frame halved
  to 1.14 ms (6.6 % of the frame).
- **Why main is only 0.4 ms faster on Large** `[I]`: 5708's poll job took the wake and 5612's walks the predraw's list work (the caches and copies
  parts, 0.24 and 0.17 ms, are 0.01 and 0.02 in main `[L]`), both after 0.1b9h3 `[C]`. Of that, 0.71 ms reached S, because the units join grew again as in
  6006; and E and head rose by 0.8 ms together. The cause of that rise is not measured: a server that starts at once beside the EXE on four cores, and
  main's build without LTO, are both possible. The build options may also explain the longer models and water stages.
- **What is left on the server's side in main, counterfactual** `[I]`: on Large the whole pass gone 1.19 ms; 1 ms off the units job 0.52, the models
  stage halved 0.66, water halved 0.42, hand-over halved 0.22, 1 ms before the join 0.03. On Huge the whole pass 1.36; models halved
  0.47, water halved 0.34, hand-over halved 0.25, 1 ms before the join 0.46, 1 ms off the units job 0.10. So 6006's order changes on
  Large: models, the units job, water, hand-over.
- The rest of the gap is on the EXE's side: head + E + tail is 16.2 ms on Large.

## 7. Not verified

- The 1 % low verdicts (section 1). A firm answer needs about 50 launches an arm or a steadier metric; the drags' 1 % low has intervals that
  exclude 0 on Large at n = 6.
- Main with LTO; DLL batch 7; oldpc and the workstation; vsync on; RTSS open.
- The cause of the Huge frame at auto pan 6, and why it comes in some launches only.
- Main's memory difference: under 30 MB, not a claim.
- `meas0904.py`'s live field `back_buffer.log` stays null in these jobs (it looks in the wrong folder); the compositor's size was read from the
  fetched `shell_composite.log`.

## 8. Commands

The series: `perf/evidence/6007/README.md` and `RULE.md`. The analysis, about 2 min on one core, `<wt>` = the worktree's full path:
```
J=D:/c5-64bit-evidence/6007/L; T=perf/evidence/6007/tables; E=<wt>/perf/evidence      # and H
python -E -P -X utf8 $E/0686/c1/an5522.py $J/2026* --arms stock,h1,main --base stock --tsv $T/L-an.tsv --json AN.json --long-tsv $T/L-long.tsv
python -E -P -X utf8 $E/0686/c1/an5522.py $J/2026* --arms h1,main --base h1 --tsv $T/L-an-h1.tsv
python -I -X utf8 perf/evidence/6007/limits6007.py AN.json --tsv $T/L-limits.tsv
python -I -X utf8 perf/evidence/6007/extra6007.py AN.json --before 4 --tsv $T/L-extra.tsv       # H without --before
python -E -P -X utf8 $E/0686/c2/split5532.py $J/2026* --arms main,h1 --base h1 --tsv $T/L-split5532.tsv
python -E -P -X utf8 $E/0686/c2b/split5537.py $J/2026* --arms main,h1 --tsv $T/L-split5537.tsv
python -E -P -X utf8 $E/0686/c2c/split5538.py $J/2026* --arms main,h1 --base h1 --tsv $T/L-split5538.tsv
python -E -P -X utf8 $E/6006/path6006.py $J/2026* --arm main --tsv $T/L-path6006-main.tsv        # and --arm h1
```
