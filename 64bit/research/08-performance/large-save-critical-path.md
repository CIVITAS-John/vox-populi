# The Large save's critical path while the camera moves, re-split from 5612's logs (ticket 6006)

Written 2026-12-23 by impl-6006 (account B, branch `task-6006-large-critical-path`). No new run, no build, no speed claim.
Marks: `[L]` measured in the recorded launches, `[C]` read in the code, `[I]` inferred or counterfactual.

## 1. Answer

- **The units job is the Large save's critical path on the server** `[L]`: the render thread stands at the units' join in
  98 % of the moving presents, 4.9 of S's 15.6 ms (31 %).
- **So work before that join is nearly free there, and 5612's gain went into the wait** `[L]`: the predraw fell by
  0.54 ms, the units stage grew by 0.50 ms, S did not move (+0.06 [-0.30, +0.41]). A cut before the join (predraw, bakes, fog, the
  recording of terrain, draw and forest) is worth about 0.04 ms of frame a millisecond `[I]`.
- **The server can give at most 2.5 ms of the 20.0 ms frame** (max(E, S) - E) `[L]`; the other 17.5 ms are the EXE's
  E, head and tail. Of the 2.5 ms, 5708's poll job (on main since 2026-12-19, not in these builds) may already take up to
  about 1.6 `[I]`.
- **Next Large cuts, in order** (section 4): the units job's serial part, the models stage, the water's model
  reflection, the hand-over; and on the EXE's side first a split of head and E on this save.

## 2. Data and check

5612's Large series: laptop tb1-551 (4 cores), 2026-12-17 00:05-02:00 EST, C5522-LARGE-T200 (`699e9bde...`, 21 civs), 6 jobs, arms
main = 90e1b5027 and index = 7d32f9df7 (5612's change, on main since), 0.1b8h1 for VP 5.5.1 laid under them, 1920 x 1080, vsync off,
exact lockstep, `render_pass_long_ms=8` (TEST ONLY). Quiet, alone, foreign cores 0.342-0.386 (auto-cycle-pan-cost.md 22.1).
**Raw logs, kept: `D:/c5-64bit-evidence/6006/5612-large/`** (242 MB, `SHA256SUMS.txt`; fetched again from the laptop on
2026-12-23 on TB_GRANT #56974, because the first copy had gone with its work folder).

Checks `[L]`: split5532.py over 5522's Large jobs gives the published `0686/c2/tables/split-large.tsv` again (all 86 lines; eleven
`ra_*` lines were added to the tool later); split5537.py over these six jobs gives `0686/walkcut/tables/split5537-large.tsv`
byte for byte. Tables: `perf/evidence/6006/tables/`; tool `perf/evidence/6006/path6006.py` (`--self-test`).

## 3. The shares `[L]` (mean of 6 launches, 95 % t interval; arm index)

**The frame** = head + max(E, S) + tail, every exact present in the pans (1,261 a launch):

| part | ms | share of the frame |
|---|---|---|
| head (present to the next camera publish; the EXE) | 3.97 [3.80, 4.14] | 19.8 % |
| E (publish to the insertion; the EXE beside the server) | 12.97 [12.42, 13.51] | 64.8 % |
| **max(E, S) - E: what the server adds** | **2.50 [2.17, 2.83]** | **12.5 % [10.7, 14.3]** |
| tail | 0.58 [0.55, 0.60] | 2.9 % |
| frame | 20.01 [19.54, 20.48] | |

S is 15.15 [14.82, 15.48] ms and over E in 81 % of the presents.

**S by stage**, in the presents with a `pass long:` line (38 %; their S is 0.40 ms longer, a bias to long passes), in pass order:

| stage | ms | share of S |
|---|---|---|
| wake (the pass waits for the model accept, 16) | 2.04 [1.75, 2.33] | 13.1 % |
| predraw (split5537: up-res 0.76, cull 0.23 of 1.06 a moving frame) | 0.97 [0.80, 1.15] | 6.2 % |
| fog | 0.09 | 0.6 % |
| terrain + draw + forest (recording) | 3.02 (1.10 + 1.30 + 0.63) | 19.4 % |
| **units: at the join** | **4.88 [4.74, 5.01]** | **31.4 % [30.5, 32.2]** |
| units: own work (taken as 0.55, split5532) | 0.55 | 3.5 % |
| models | 2.06 [1.98, 2.13] | 13.2 % |
| water (the models' reflection 0.61 in it) | 1.24 [1.21, 1.28] | 8.0 % |
| handover | 0.66 [0.62, 0.70] | 4.3 % |

**The units job** (`units 1s`, the seconds at least half inside the pans, weighted by jobs): 7.21 [7.02, 7.41] ms for 37 drawn of 867
listed units = build and fog filter **1.43 [1.41, 1.44]** + controller **2.44 [2.37, 2.51]** + prepare **3.34 [3.21, 3.48]**. At the
join the render thread sleeps 2.69 ms and evaluates units itself for 1.56 ms (`help join`, 4 cores). These seconds hold still frames too,
so their 4.25 ms is less than the 4.88 above.

**The models stage** (split5538): draw calls 1.13 +-0.04, store commit 0.63 +-0.03, camera 0.11, kept 0.11 of 2.05 ms.

**Index against main** (Welch 95 %, n = 6): predraw -0.54 [-0.74, -0.35], units +0.50 [+0.33, +0.68], wake -0.07 n.s., S +0.06 [-0.30, +0.41],
E +0.28 [-0.27, +0.82], head +0.20 [+0.02, +0.37].

**Why.** The units job is forked just before the predraw (`srv_render_scene.cpp` 1608, 1638 `[C]`) and did not get shorter (7.03 and 7.21 ms), so a shorter predraw only brings the render
thread to the join sooner. The opposite case agrees: 5555 cut the models stage, which lies **after** the join, by 0.82 ms and S fell by
0.73 ms (18.3). So the path is known from both sides. On the huge save the job does not hold the render thread (15.2), so
5586 and 5612 paid there and not here. **This completes 21.3 and 22.3** of auto-cycle-pan-cost.md: the Large frame stood still not only
because the gain was under the detectable difference; S itself did not fall.

## 4. The ranked cuts `[I: counterfactual per present; each needs its own A/B]`

Gain = mean max(E, S) before and after the cut, over the matched presents. "Recorded" = these builds. "After 5708" = the whole wake
taken away first, the most the poll job can do; its true effect on this save and machine is not measured (6007's series will show it).
A cut of the units job counts up to the present's time at the join, a cut before the join only beyond it.

| # | cut | measured size | frame gain, recorded | after 5708 | files |
|---|---|---|---|---|---|
| 1 | **The units job's serial part**: build and controller walk or index for 867 listed units to draw 37. First: `fillFigures` builds its program index once a frame, not once a wrap copy (0909's cut 2, still open `[C]`); then split the build's 1.43 ms (0.75 in beta 5) by part | 3.87 of the job's 7.21 ms; at the join 31 % of S | 1 ms off: **0.72 [0.65, 0.79]**; 2 ms: 1.25; no wait at all: 2.01 | 0.39 [0.33, 0.45]; 0.59; 0.79 | `server/src/units/srv_units_anim.cpp`, `srv_units_scene.cpp`, `srv_units_core.cpp`; `render/src/unitanim/controller.cpp` |
| 2 | **The models stage**: the draw calls (1.13), then the store's commit (0.63) | 2.06 ms, 13 % of S | halved: **0.79 [0.74, 0.83]** | 0.49 [0.44, 0.53] | `server/src/render/landmarks/srv_model_layer_c5r.cpp`, `srv_models_scene.h` |
| 3 | **The water stage**, first the models' reflection in it (0.61 ms, the second draw of the same models) | 1.24 ms, 8 % | halved: **0.48 [0.43, 0.52]** | 0.32 [0.27, 0.36] | `srv_model_layer_c5r.cpp` (`drawReflection`), `srv_water_scene.cpp` |
| 4 | **The hand-over**: not split yet; counters first | 0.66 ms, 4 % | halved: 0.26 [0.23, 0.28] | 0.18 [0.16, 0.21] | `server/src/render/srv_render_host.cpp` |
| 5 | **The EXE's side**: split head and E on this save first (what is ours in them is not measured here) | head 3.97 + E 12.97 = 85 % of the frame | 1 ms off E: 0.12 [0.08, 0.17]; 1 ms off head: 1.0 (head is never beside S) | 0.33 [0.29, 0.38]; 1.0 | `shell/composite/unit_filter.cpp`, `shell_composite.cpp`; 6013 measures the capture's identity share |

Cuts 2 and 3 share a file: one ticket. Cut 5's E part grows as the server's cuts land; its head part counts in full at any time, so
the split of head (frame-cost-exe-side.md 10 has it for oldpc at rest: about half is the EXE's own) is the cheapest open question.

**Not worth building for the Large frame** (they may still pay on the huge save): anything before the join. 1 ms off the predraw, the
bakes (5925, 6014), the fog or the recording gives 0.04 [0.03, 0.06] ms; 3 ms give 0.19. That changes only once the units job is
shorter than the work beside it (4.1 ms).

**Not proposed, already done or tested**: 5586 and 5612 (rings, walks: section 3); 5555 (the store's index); 5708 (the wake: on by
default; gain on oldpc's Large, none shown on the laptop's huge); 5622's keys (drawing the models in the EXE is a player's choice);
5901 (the capture's bookkeeping: no gain); 5588 (recording as frame jobs: off, E rose); 5925 (near hints, open); 5933 (the redraw after a
live option change, not a cost of each frame).

**The limit**: with every server cut above done the frame is still about 17.5 ms here; stock had 16.15 ms on this save and machine
in 5522's series of 2026-12-12 (another series: an indication). Parity on the Large save needs the EXE's side too.

## 5. Not verified

- Main has moved since these builds (5708, 5591 and others); no Large laptop series on today's main exists (6007).
- No cut is built; every gain is counterfactual and assumes that E, head and tail stay as they are. In earlier series they rose as S
  fell (17.4, 18.3, 23.3), so real gains may be smaller.
- The matched presents are 38 % of all and lean to long passes. The time at the join is the units stage less 0.55 ms, a value from the huge save.
- The units job's parts by function (build, controller) on this machine; 0909's split is oldpc's, of 0.1b5h2.
- One machine; oldpc's Large logs (5622, 5708b) are not mixed in.

## 6. Commands

```
J=D:/c5-64bit-evidence/6006/5612-large; T=perf/evidence/6006/tables     # each 5 to 10 s, one process; <wt> = the worktree's full path
python -E -P -X utf8 <wt>/perf/evidence/0686/c2/split5532.py $J/2026* --arms main,index --base main --tsv $T/split5532-large.tsv
python -E -P -X utf8 <wt>/perf/evidence/0686/c2b/split5537.py $J/2026* --arms main,index --tsv $T/split5537-large.tsv
python -E -P -X utf8 <wt>/perf/evidence/0686/c2c/split5538.py $J/2026* --arms main,index --base main --tsv $T/split5538-large.tsv
python -E -P -X utf8 <wt>/perf/evidence/6006/path6006.py $J/2026* --arm index --tsv $T/path6006-large-index.tsv     # and --arm main
```
