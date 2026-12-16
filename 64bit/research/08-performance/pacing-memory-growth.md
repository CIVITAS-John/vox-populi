# Memory growth with the AI pacing options on (ticket 5417)

Ticket 5417 (2026-12-10, impl-5417, account A, branch `task-5417-pacing-memory-growth`): the +3.3 MB per turn of
memory growth that 0563 measured with the D165 pacing options 2 + 3 + 4 on, and 0437 before it with option 4
(`turn-time-study.md`, sections "Options 2 + 3 + 4 on pin batch 4 (ticket 0563)" and "Result of the laptop pair (D178)"
of option 4), left open there as "not explained". Memory only: no timing claim (`docs/briefs/PERFORMANCE.md`). Marks:
`[L]` measured, `[C]` read in code or a recorded file, `[I]` inferred.

**In brief.** The extra growth is **option 4 alone (`[Performance] AiDrainUnordered`), and it is the EXE's private
bytes alone**: options 2 (`AiSkipVisualDrain`) and 3 (`AiUpdateTickMs`) change no memory, and the server's private
bytes do not move with any of them. It is **a level, not a leak**: on M (Standard, turn 149 loaded) the EXE climbs
about 33 MB more than without option 4 over the first eight turns after the load, then grows at nearly the rate
without it. 0563's window (151-160) sat on the climb, so its slope read as +3.3 MB per turn. Section 1 is the archive's
evidence (batch-2 builds, VP 5.4.8, laptop); section 2 the live check on the current release (0.1b8, VP 5.5.1, Large
21-major save, 40 turns, n = 2 per arm): the same shape, **+47 MB** of EXE level with option 4 by the eighth turn
after the load, no further widening over 40 turns (late slopes 0.94 against 1.11 MB per turn), the server not
resolved. Not a leak: no fix ticket.

## 1. The archived series, read again `[C, the recorded per-turn files]`

**Data.** Epic 0437's laptop jobs kept every run's `per-turn.tsv` (the runner's memory sample of each role, EXE and
server, when the turn's `AutoSave_Post_N` first appears) under `F:/c5-64bit-work/0437/<job>/out/runs/<run>/`; 0563's
own fetch (`C:/c5-64bit-work/0563/fetch-b273`) was deleted at its merge, so only its sealed records remain
(`perf/evidence/0563/records/`: `exe.private_slope@3` 6.90 MB/turn and `server.private_slope@3` 0.93 in run r01-p2
with the options on: the EXE carries the difference there too). Script:
`python -I -X utf8 perf/evidence/5417/reanalyze_5417.py F:/c5-64bit-work/0437` (read only, 2026-12-10); output
`perf/evidence/5417/reanalysis-0437.txt`. All four series: scenario M (TS0438-M-T150, Standard Communitu, loaded at
turn 149, both quick modes on, the autoplay observer), the S4 client (thin product path, the batch-2 x64 DLL), the
laptop (i7-7700HQ, Intel HD 630 / Quadro P3000), quiet testbed jobs of 2026-11-17/18, D178 pairs interleaved within
each job. Windows: early = turns 150-157, late = 160-165 (turns 158 and 159 carry a transient rise of 35-50 MB in every
arm, options on or off, and are in neither slope).

| job (ticket) | arm | options | n | EXE +MB load -> 157 | EXE slope 150-157 | EXE slope 160-165 | EXE slope 150-160 (0563's window) | EXE MB, mean of 160-165 | server slope 150-165 |
|---|---|---|---|---|---|---|---|---|---|
| 4662-laptop (option 3) | tick_off | none | 6 | 40.5 (sd 3.0) | 1.22 | 0.30 | 2.57 | 1625 | 0.66 |
| | tick0 | 3 | 6 | 43.8 (sd 1.7) | 1.65 | 0.66 | 2.89 | 1630 | 0.79 |
| 4665-laptop-d178 (option 2) | skip_off | none | 3 | 58.6 (sd 28.8) | 1.21 | 0.64 | 2.21 | 1636 | 0.74 |
| | skip0_tick0 | 3 | 3 | 39.8 (sd 1.3) | 1.08 | 0.51 | 2.12 | 1622 | 0.71 |
| | skip1_tick0 | 2 + 3 | 3 | 42.1 (sd 2.8) | 1.42 | 0.43 | 2.44 | 1621 | 0.72 |
| 4675-M-drain (option 4) | drain0 | 2 + 3 | 3 | 41.3 (sd 3.0) | 1.48 | 0.93 | 2.52 | 1619 | 0.81 |
| | **drain1** | **2 + 3 + 4** | 3 | **74.1 (sd 5.0)** | **5.93** | 1.84 | **6.47** | **1656** | 0.74 |
| 0437-M-min (option 4, window state) | **drain1** | **2 + 3 + 4** | 3 | **72.7 (sd 1.5)** | **5.75** | 1.87 | **6.99** | **1652** | 0.68 |
| | drain1_minimised | 2 + 3 + 4, window minimised | 3 | 174.4 (sd 4.1) | 8.36 | 1.45 | 10.40 | 1803 | 0.71 |

(Slopes in MB per turn, least squares per run, mean over runs. The skip_off arm's sd of 28.8 is one run whose EXE
jumped 89 MB at the first turn and stayed there.)

What the table shows:

- **Option 4 alone.** Options 2 and 3, alone or together, leave the EXE where the stock pacing puts it (+40-44 MB from
  the load to turn 157, 1621-1636 MB at 160-165). Adding option 4 to 2 + 3 (4675's pair, the same job, interleaved)
  adds **+32.8 MB** to the climb from the load to turn 157 (74.1 against 41.3) and **+37.5 MB** to the level at 160-165
  (1656.5 against 1619.0). 0437-M-min's three option-4 runs repeat it within 2 MB (72.7, 1652). `[C]`
- **The EXE alone.** The server's private bytes grow 0.66-0.81 MB per turn in every arm; option 4 does not move them.
  `[C]`
- **A level that settles.** With option 4 the EXE grows 5.8-5.9 MB per turn over 150-157 and 1.8-1.9 MB per turn over
  160-165; without it 1.1-1.7 and 0.3-0.9. The late difference (+0.9 MB per turn, 4675's pair, sd 1.1 per arm over six
  turns) is not resolved by these runs; most of the option's memory arrives in the first eight turns after the load.
  `[C]` for the numbers, `[I]` for "settles": the windows end at turn 165, so a slow second component is not excluded
  by section 1 alone (section 2 measures 20 turns on the current release).
- **0563's +3.3 MB per turn** (6.24 against 2.90 over 151-160, n=3, batch 4) is the same effect: its window begins two
  turns after the load and ends on the plateau's edge, so the climb is fitted as a slope. 4675's batch-2 pair over the
  same window gives 6.47 against 2.52 (+3.95). `[C]`
- **A minimised window makes the level higher, not the growth endless**: with the game window minimised the same option
  climbs +174 MB and then grows 1.45 MB per turn. 0437's S4 minimised arm without option 4 grows 3.78 MB per turn
  over 149-175 against 1.02 for the visible window (the `runs` folder, n=3 each). `[C]`

**Why option 4 raises the EXE's level** `[I]`. Option 4 clears queue B's ordering byte for the AI turn's end-of-phase
drain, so the backlog that option 2 leaves dispatches in about 2 pumps instead of about 180 frames (4675;
`turn-time-study.md` "Option 4 built"). The EXE then builds the visual state of the whole backlog (unit entities' moves,
fortify, visibility and the like, several hundred records per M turn, 4672's census) inside one or two frames instead
of spreading it over 180, so its transient working set for those records peaks higher. The EXE's heap keeps committed
what it once needed (the process heap does not decommit freed blocks below its threshold), so private bytes record the
highest backlog seen so far: it rises while later turns bring larger backlogs and stops rising once the backlog's size
stops setting records. A minimised window draws no frames, so with option 4 the backlog is larger still (and without
option 4 the drain's frames do less), the same mechanism at a higher level. What would confirm it: a heap summary of
the EXE (committed and free bytes per heap, `!heap -s` on a full dump, runbook 4.8) at turn 157 in both arms, the
difference in the process heap's free committed bytes; not done here.

**Consequence.** The extra is a one-off high-water mark of about 35 MB of the 32-bit EXE's address space on a Standard
map (about 47 MB on a Large map, section 2), not a per-turn cost that accumulates over a long game. It is not a leak to fix; no fix
ticket is filed (sections 1 and 2).

## 2. The live check on the current release (0.1b8, VP 5.5.1) `[L, 2026-12-10 20:53-21:46 EST, workstation]`

**Result.** On the release players run (0.1b8 for VP 5.5.1, all of options 2 + 3 + 4 on as shipped) on a Large map,
option 4 again raises **only the EXE's level, once**: above its value at the load, the EXE stands **+107 to +115 MB**
with `AiDrainUnordered = 1` and **+53 to +74 MB** with 0, so **about +47 MB** on this Large 21-major game (section 1:
+33-37 MB on Standard M). The gap is complete by about the eighth turn after the load and does not widen over the next
32 turns: from the 21st turn on the EXE grows 0.94 MB per turn with option 4 and 1.11 without it. The server shows no
resolved difference (+17 to +23 MB above its load level in the option-4 runs, but the two runs without it differ by 16
MB between themselves; n = 2). So 0563's open question is closed: it is a bounded high-water level, not growth that
goes on. No fix ticket.

**Set-up as run** `[L]`: copy `c5h-551-a` (mods551, C:, EXE build 26577625, Goldberg), claimed 20:53-21:46 (SLOT
START #39564, END on desk 0136); the 0.1b8 installer for VP 5.5.1 (`VP64-Patch-0.1b8-for-VP5.5.1.exe`, exit 0) over VP
5.5.1's own release DLL `68737006...`; the installed layout's binaries in every run: proxy `38ddfd9a...`, x64 DLL
`9dc38795...`, server `da4ba8db...`, composite `07ba3837...`; the installed `VP64Options.ini` gives `AiUpdateTickMs = 0`,
`AiSkipVisualDrain = 1`, `AiDrainUnordered = 1`; the D0 arm changed only the last key (each proxy log: "option 4 on"
in R, "option 4 off ([Performance] AiDrainUnordered = 0)" in D0). The save copy `C5417-LC21B55-T200` (of
`HI-0771-LC21B55-T200`, `3a660ea8...`; Large Communitu 87 x 59, 21 majors (20 alive), 19 city states, turn 200 (turn-time-now.md));
`Game.IsOption` read both quick modes on in game, so options 2 and 4 act (D246). `perf/profilekit/acceptance.py run
--config inc2 --no-ledger --turns N`: autoplay from turn 200, the frame cap lifted (30 fps before), one sample of the
EXE (`private_mb`) and of the server (`server_private_mb`) at each new turn the 5 s Lua poll sees (a fast turn can be
missed: r1-R has 17 rows for 20 turns), one picture per turn in Visual Checks (issue 5417, result info; diagnostics,
not release acceptance pictures despite the tool's caption). The workstation was shared (GAPs and another SLOT ran
beside it); no number here is a time claim, and a byte count does not depend on the load.

| run (order) | arm | turns | load s | EXE MB at load | EXE above load, mean t+11..20 | EXE above load, mean t+21..39 | EXE slope t+21..40 MB/turn | server above load, t+11..20 / t+21..39 | s per turn (indication) |
|---|---|---|---|---|---|---|---|---|---|
| r1-R | R (option 4 on) | 200-220 | 108 | 1530.1 | +109.2 | - | - | +167.6 / - | 12.3 |
| r2-D0 | D0 (option 4 off) | 200-240 | 107 | 1537.0 | +69.8 | +73.5 | 1.27 | +152.9 / +179.1 | 16.3 |
| r3-R | R | 200-240 | 107 | 1527.5 | +107.4 | +114.9 | 0.94 | +168.9 / +188.2 | 11.7 |
| r4-D0 | D0 | 200-240 | 141 | 1558.0 | +52.8 | +59.3 | 0.95 | +137.3 / +163.3 | 21.0 |
| **R - D0** (means) | | | | | **+47.0** | **+48.5** | -0.17 | +23.2 / +17.0 (not resolved) | |

Per-run series and the windowed slopes: `perf/evidence/5417/live-runs.txt` (`analyze_live_5417.py`); run folders
(per-turn.csv, memory.csv every 5 s, acceptance-run.json, the pictures, the proxy, server and composite logs) in
`C:/c5-64bit-work/5417/runs/` and `C:/c5-64bit-work/5417/live/` (not committed). The EXE's absolute level at the
load differs by up to 30 MB between runs (r4-D0 loaded at 1558 MB), so the table compares each run with its own load;
the highest absolute EXE value of a run differs less (R 1647 / 1663, D0 1641 / 1637 MB). Each run ended with "autoplay
handed back", rc 0, no box. The autoplay turn times are indications only (workstation, shared): with option 4 off a
turn took 16-21 s against 12 s with it, the direction 4675 measured on the laptop.

**Not verified.** n = 2 per arm on one save; Huge maps and the 43-civ build (the level should scale with the
end-of-phase backlog [I]); a human seat instead of the autoplay observer (a human turn between AI phases drains queue B
in the stock way); the mechanism of section 1 (no heap summary taken); more than 40 turns after a load; a second load
in one session (whether the level is kept or rebuilt).

Plan, written before the run (2026-12-10 20:2x EST; as run except: 20 turns in r1, then 40, and the order R, D0, R,
D0): the workstation copy `c5h-551-a` (mods551, C:, EXE 26577625),
the 0.1b8 installer for VP 5.5.1 (`F:/c5-64bit-work/5381/deliverables/0.1b8-release/VP64-Patch-0.1b8-for-VP5.5.1.exe`)
laid by `server/evidence/0860/drv_0860.sh install` over VP 5.5.1's own release DLL (`68737006...`); a copy of
`HI-0771-LC21B55-T200` (Large Communitu, 21 majors, turn 200, both quick modes in its header; SHA-256 `3a660ea8...`)
under the name `C5417-LC21B55-T200`; `perf/profilekit/acceptance.py run --no-ledger --turns 20` (the ledger runs'
method: autoplay, the EXE's and the server's private bytes at each new turn, one picture per turn); the arms differ
only in `VP64Options.ini` `[Performance] AiDrainUnordered` (R = the release's 1, D0 = 0), order R, D0, D0, R as the
slot allows. Driver: `perf/evidence/5417/run_5417.sh`. Expected from section 1: the D0 arm's EXE climbs less in the
first eight turns and reaches a lower level; the server equal in both arms.

## 3. Commands (for the runbook, section 5.4; `runbook.md` is outside this ticket's touches: for the MC to add)

```
# the archive read again (read only, seconds)
python -I -X utf8 perf/evidence/5417/reanalyze_5417.py F:/c5-64bit-work/0437
# a memory-per-turn A/B of one [Performance] key on an installed release, as the ledger runs measure (desk GO, SLOT)
D=perf/evidence/5417/run_5417.sh; I=c5h-551-a
bash $D $I claim ; bash $D $I rest ; bash $D $I install                    # 0.1b8 for VP 5.5.1 by drv_0860, ~10 s
bash $D $I run R r1-R 40 ; bash $D $I run D0 r2-D0 40 ; ...                 # run_in_background; ~9-15 min a 40-turn run
bash $D $I remove ; bash $D $I final ; bash $D $I release                  # remover, hashes, verify --quick
python -I -X utf8 perf/evidence/5417/analyze_live_5417.py C:/c5-64bit-work/5417/runs --out <file>
```
The arm keys are in the driver's `opts` phase (R as installed, D0 `AiDrainUnordered = 0`, OFF all three pacing keys
off). `acceptance.py --no-ledger` keeps the release ledger clean; its pictures still go into Visual Checks under the
caption "Acceptance picture". TRAP (2026-12-10): `sha256sum` on Windows writes `HASH *./name`; a match on
`"  ./name"` never hits (the driver's first `final` moved the at-rest autosaves aside; fixed, they went back by hash).
`[L]` 2026-12-10, ticket 5417.
