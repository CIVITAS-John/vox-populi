# Beta 8's flash case drag0300l_r1: the edge-clipped EXE tooltip and the drag start (ticket 5402)

Written 2026-12-10 from 05:35 EST by impl-5402 (account A, branch `task-5402-flash-drag-lag-tooltip-mask`). Sources: beta 8's
take (ticket 5381; its flash stage on the laptop tb1-551, VP 5.5.1, VP55-HUGE_0350-B, cut2d 5a3327e9f, 2026-12-09; MC
0136 #37952, #37964), the kept frames `F:/c5-64bit-work/impl-5381c/flash/Release-5.5.1/{stock-rest0790-20261209-202746-7e11,
product-rest0790-20261209-204802-56da}/drag0300l_r1/`, the product job's lockstep log fetched to
`F:/c5-64bit-work/5402/b8-product-56da/`, and the recorded capture jobs listed in section 3. Scorer:
`tools/release/tiers/stages/flashscore.py` (the intermediate tier's `flash` stage, validation-tiers-m2.md 9;
pan-coherence.md 5.25).

## 1. Result

- **The fail was the EXE's plot tooltip clipped by the capture crop's right edge, and the scorer's tooltip mask could
  not see it** [C: rescore and frames read]. Product t2 8.29 at f20-f21 with `tip 0`; stock t2 4.03 at f18-f19 (its one
  faint tooltip picture f19). The mask's text windows never reached the strip (section 2).
- **Fixed in the scorer by an edge pass** (`edge_tip_mask`, section 2.2) [C]: the product case now scores t2 0.02 with
  `tip 2` (f20, f21 masked) and passes the gate against stock's 4.03; stock's scores are unchanged.
- **No false fire in 18,302 recorded pictures** (165 cases of 17 jobs, both arms, 2026-11-22 to 2026-12-09) [C]: the edge
  pass fired on exactly two pictures, beta 8's product f20 and f21 (section 3).
- **"The product's drag started 2 frames after stock's" is a frame-numbering artifact** [C: frames.csv and inputs.json].
  Frame numbers count from each recording's start, and the drag's input came 3 frames later into the product's
  recording (t0 between f8 and f9) than into stock's (between f5 and f6). Measured from the drag's input mark t0 the
  product's picture moved at **461.9 ms**, stock's at **477.9 ms**; the product's EXE camera changed at 424.5 ms and
  its picture followed one displayed frame later (37.4 ms; the compositor's lockstep log).
- **The live series on beta 8 finds no drag-start lag** [L, laptop, 2026-12-10, 40 drags an arm in 4 interleaved jobs]:
  from the button to the first moved picture, product - stock = **+9.0 ms [-22.5, +40.5]** (0.27 displayed frames;
  drag0300l +24.4 [-11.3, +60.0]), section 4.4. Nothing to fix.

## 2. The tooltip mask and the edge pass

### 2.1 Why 0832's mask missed it [C: `exp1.py`/`exp2.py` reads of the kept frames, 2026-12-10]

- The case: a 300-ms left drag from x 2486 (65 % of the 3825-px client), y 1147. The capture crop is 1400 x 900 at
  (1220, 658), reduced to 560 x 360 grey. The cursor rests 134 crop px inside the crop's right edge, and the EXE opens
  the plot tooltip to the cursor's right and down: only its first 20-28 px (x >= 532 of 560, y >= 216) are in the picture.
  Before the drag the tooltip fades in: product f18 faint, f19, f20 and f21 full; at f22 the camera moves and the EXE hides
  it. In stock: f19 faint, f20 moves.
- `text_windows` (0832) scores 64 x 128-px windows on a 32-px grid. Its last column starts at x 480 and ends at 544, so
  the outer 16 px are never in a window; the window at 480-544 holds 12 px of text and 52 px of world. Its best score in
  f20 was 0.27 (TIP_RHO is 1.5). No window, no mask: `tip 0` in every picture.
- The PANEL_* rule (an opaque dark panel tile: median below 45 and 30 darker than its matches) missed it as well. At the
  scorer's 320 px the strip is the outer 11 px of the last tile column (x 304-320). Those tiles' medians were 49-77 (part
  world, part bright text). The t2 8.29 is the third-highest of four such tiles (14.50, 13.00, 8.29, 6.74; rows 8-11 of
  column 19).
- Narrow windows flush with the edge do see the text. 32 x 128 px at x 528, in f20: 1.46, 1.74 and 1.77 at pitch 21
  (y 192, 224, 232); in f20 minus f18: 1.60 and 1.75. In stock f19 the faint picture reached at most 0.98.

### 2.2 The edge pass (`flashscore.edge_tip_mask`, joined with `tip_mask` in `tip_masks`) [C: the code]

- One column of windows TIP_EW = 32 px wide and TIP_BH = 128 tall at each of the picture's left and right edges, at
  TIP_STEP (32) px steps down plus one flush with the bottom. Each window gets text_windows' measure (the row profile of
  the horizontal gradient, c(p) - c(p // 2) at the best pitch of 17-26).
- A place counts when its window scores TIP_RHO (1.5) or more in the picture itself AND, at the same pitch +-1, in the
  picture minus one of its neighbours (the pictures before and after, warped onto it as for 0832). So the place shows
  text, and the text is new against a neighbour.
- TIP_EDGE_MIN = 2 places at one pitch (+-1) make the mask. Its rows: from the top place's row to the bottom place's
  row + TIP_BH, padded by TIP_PAD pitches. Its columns: TIP_EW + TIP_PAD pitches from a left edge. From a right edge it
  is TIP_EW + (TIP_PAD + TIP_LEFT) pitches inwards: the panel's visible part, and a leader tooltip's portrait would sit
  left of its panel, as 0832's rule pads. Beta 8's f20: x 297-560, y 203-360, 50 of the 240 scoring tiles.
- The pass only ever adds a mask, so the gate's scores can only fall. `--no-edge-tip` (and `scan_case(...,
  edgetip=False)`) scores the old way, for comparisons only. 0832's grid pass and its constants are unchanged.

### 2.3 Scores, old against new rule [C: `flashscore.py`, 2026-12-10]

| case | rule | t2 (frames) | t3 | tip pictures | gate vs stock |
|---|---|---|---|---|---|
| product drag0300l_r1 | before 5402 | 8.29 (f20-f21) | 2.76 | 0 | FAIL (8.29 > 6.00) |
| product drag0300l_r1 | edge pass | 0.02 | 0.03 | 2 (f20, f21) | PASS |
| stock drag0300l_r1 | both | 4.03 (f18-f19) | 0.27 | 0 | (the threshold: max(4.03, 6.0)) |

Masked f20-f21 run: t2 -0.40. The take's own check, with a black strip painted over x >= 0.95 w, y >= 0.60 h
(`tools/release/evidence/5381/take/fcmp.py --mask`, `F:/c5-64bit-work/5381/take/fmask/scores.json`), gave 0.02 (product)
and 0.03 (stock).

## 3. Calibration: where the edge pass fires [C: `server/evidence/5402/edgecal5402.py`, 2026-12-10 05:50-06:00]

Every case of these fetched capture jobs (laptop recordings, 560 x 360 grey, both arms): 0673's stock-r1, product-r1,
stock-r23, product-r23, acc0691b (drag and keys, 2026-11-22/23); 0736's b4-keys (beta 4); 0753's laptop smoke; 0788's
pic2 (drag, fastdrag, keys, still, zoom3x4); 0685's w0685b and o0685 walk pairs (units walking, flags); 0736's three zoom
jobs (7bcb, d5cb, 5a4c, the seam zoom flash); beta 8's two kept cases. In all, 165 cases and 18,302 pictures (after
duplicates).

The pass fired on 2 pictures: beta 8's product drag0300l_r1 f20 and f21, at the right edge. It fired on no other picture.
Not covered: a tooltip clipped by the top or the bottom edge alone (the pass looks at the left and right edges); a panel
clipped to fewer than 2 places (under about 136 px high); a text panel that appears in one picture only and is unchanged
in both neighbours (no difference). None of these was seen in the recordings above [I: by the numbers, not by eye on
every picture].

## 4. The drag start: product against stock

### 4.1 What the records hold [C: `tools/capture/capture_job.py`, `tools/hi/actions.py`, `tools/hi/deny.py`]

- A `drag` case's mark `t0` is taken before `actions.drag`. That call first sets up the window, then runs the deny check
  (it moves the cursor to the start point and reads the deny list over the Lua channel), then posts the first move, waits
  30 ms and posts the button down. So t0 is not the input time: the set-up and the Lua read come between, and they need
  not take the same time in both arms.
- The EXE opens the plot tooltip some time after the cursor arrives. Here that was the deny check's move, before the
  button. In beta 8's pair the tooltip began 327 ms after t0 in the product and about 443 ms in stock. The camera began
  135 ms after the tooltip in the product and about 35 ms after it in stock. A full-opacity tooltip in the product and a
  faint one in stock follow from that.
- Since this ticket `capture_job.py`'s drag mark also records `t_first_move` (as fastdrag's does since 0738), so the
  button time is known: t_first_move + 30 ms.
- `server/evidence/5402/dragstart5402.py` reads, per drag case:
  - the first displayed frame that moves (phase correlation at 320 px, a shift of 1 px or more in two frames running),
    after t0 and after the button;
  - for product jobs, the first EXE frame whose camera changed, from `out/shell_composite.lockstep.csv` (cam_x/y/z,
    present_qpc).

### 4.2 Beta 8's pair, offline [C]

| arm | t0 in the recording | first moved frame | t0 -> moved picture | EXE camera after t0 | camera -> picture |
|---|---|---|---|---|---|
| stock | after f5 | f20 | 477.9 ms | - | - |
| product | after f8 | f22 | 461.9 ms | 424.5 ms | 37.4 ms |

Frame interval 33.8-34.6 ms (the laptop at its 60 Hz vsync, a 30-fps cadence). In this run the product did not start
later than stock.

The take's other drag cases, read from the same two jobs: their reduced frames were fetched again from the laptop to
`F:/c5-64bit-work/5402/b8-{stock-7e11,product-56da}` (2026-12-10 06:2x); TSVs `ds-b8-*.tsv` there. One repeat each:

- `drag`, t0 to the moved picture, stock / product:
  - drag0300l 477.9 / 461.9 ms
  - drag0300r 632.6 / 635.2 ms
  - drag1000l 431.5 / 425.4 ms
  - drag1000r 437.1 / 521.2 ms
  - all four: +16.2 ms [-144.8, +177.1].
- `fastdrag` (its mark has the button's time since 0738), button to the moved picture, stock / product:
  - 380.7 / 281.2 ms
  - 408.2 / 409.3 ms
  - 283.5 / 335.6 ms
  - 339.6 / 418.6 ms
  - all four: +8.2 ms [-96.3, +112.7].
- The product's EXE camera to its moved picture (cam_to_move), in all 8 product cases: **35.1-50.5 ms**, about one
  displayed frame.
  - It is measured from the present_qpc of the EXE frame whose camera changed (the composed frame: under exact lockstep,
    D242, that frame waits for the server's picture of its own camera) to the desktop update dupcap records.
  - So it holds the desktop compositor's latency and the capture's sampling, which stock's picture has as well. Stock
    has no per-present record, so the product-only part cannot be split out of it [I].
- The product's button to its EXE camera (down_to_cam, fastdrag): 233.9-383.4 ms. This is the EXE's own drag
  threshold and input handling, the same code as stock's.

### 4.3 Older recordings, offline [C: the numbers; I: what they say about beta 8]

0673's paired jobs of 2026-11-22/23 (stock-r1 with product-r1, stock-r23 with product-r23; laptop tb1, TB-HUGE_0350,
the product builds of that week, not beta 8), t0 to the first moved picture, n = 12 per arm:

- Product - stock: **+86.3 ms [-1.9, +174.5]** (Welch 95 %), +2.6 frames; per kind +63 to +106 ms.
- The product's EXE camera changed 49-200 ms before its picture moved (cam_to_move). This was the lockstep pipeline of
  that week; 0691's later job acc0691b shows 10-40 ms.
- 0738's beta 4 series (pan-coherence.md 5.18) measured from the button and found +10.1 ms [-51.7, +71.9] for fastdrag.

These are older builds and t0-based, so they bound nothing for beta 8. Section 4.4 is the measurement.

### 4.4 The live series on beta 8 [L: the runs; C: the reading] (laptop, MC-B's grants #38510 and #38571)

**Set-up.**
- Four headed `--quiet` capture_job jobs on the laptop (i7-7700HQ, 60 Hz panel at vsync: a 30-fps cadence), 2026-12-10,
  run in turn, stock first: 20261210-055831-f9b3 (stock), -062315-31aa (product), -063601-0c15 (stock), -064631-e9b0
  (product). The first product submit, -061309-d21d, stopped at capture_job's shipped check before any prep (the pack
  names the x64 DLL `_x64`; `lap5402.sh` now ships it under both names).
- Instance tb1-551 (VP 5.5.1), VP55-HUGE_0350-B, `--cases drag --drag-ms 300,1000 --repeats 5 --uncapped --quick on`,
  as the flash stage runs its rest set. Each job: 20 drags, drag0300r, drag0300l, drag1000r, drag1000l per repeat.
- Product: beta 8's shipped payload (`F:/c5-64bit-work/5381/deliverables/0.1b8/payload/std`; x64 DLL 9dc38795...ceee,
  VP64Server.exe da4ba8db..., proxy 38ddfd9a..., compositor 07ba3837...), `purity: loaded`, [Renderer] the release's set
  plus ServerRenderer = 1. Stock: the instance's VP 32-bit DLL.
- Every job: exit 0, 20 of 20 cases recorded, none void, restore ok, provision verify 0.
- The testbed's quiet record says `undisturbed=False`, foreign cores 0.20-0.46 in every job (the owner's logged-on
  session, D64), both arms alike.
- Fetched to `F:/c5-64bit-work/5402/j{1..4}-*`; read with `dragstart5402.py` into `ds-j{1..4}.tsv` there and with
  `stats5402.py`.

**Results, product - stock (Welch 95 %, n = 10 per kind and arm, 40 in all)**:

| measure | drag0300l | drag0300r | drag1000l | drag1000r | all |
|---|---|---|---|---|---|
| button -> first moved picture (ms) | +24.4 [-11.3, +60.0] | +24.3 [-31.2, +79.8] | -12.9 [-39.2, +13.4] | +0.3 [-45.1, +45.7] | **+9.0 [-22.5, +40.5]** |
| same, in displayed frames | +0.72 [-0.34, +1.78] | +0.72 [-0.93, +2.37] | -0.38 [-1.16, +0.40] | +0.01 [-1.34, +1.35] | **+0.27 [-0.67, +1.20]** |
| t0 -> first moved picture (ms) | +33.5 [-5.2, +72.2] | +44.3 [-29.3, +117.9] | -1.4 [-31.0, +28.2] | +3.3 [-44.9, +51.5] | +19.9 [-15.6, +55.4] |
| t0 -> button: the harness's set-up and deny check (ms) | +9.1 [-1.9, +20.1] | +20.0 [-13.8, +53.8] | +11.6 [+2.2, +20.9] | +3.0 [-3.1, +9.1] | +10.9 [+2.0, +19.9] |

Means, button to the first moved picture: stock 408.1 ms (sd 66.0), product 417.1 ms (sd 74.7). Without each job's
first drag (the product's first drag after a load can hitch, pan-coherence.md 5.18, 5.24): +10.0 ms [-19.1, +39.1].

**Product only** (the compositor's lockstep log):
- Button to the EXE's camera: 378.0 ms (sd 74.5). This is the EXE's own drag handling: it moves the camera only once
  the cursor has moved far enough from the press. Per kind: 333 (0300l), 456 (0300r), 316 (1000l), 407 (1000r) ms.
- The EXE's camera to the moved picture: 39.0 ms (sd 7.4).

**Reading.**
- On beta 8 the product's camera drag does not start later than stock's, measured from the button [L]. The difference is
  +9 ms, about a quarter of a displayed frame, and the 95 % interval [-22.5, +40.5] ms excludes the 2 frames (about 67 ms)
  that the flash report suggested. No kind differs significantly. drag0300l's +24 ms [-11, +60] is the largest and
  stays inside one frame by its mean.
- So nothing is lost to fix:
  - Most of the button-to-picture time is the EXE's drag threshold, the same in both arms.
  - The product's EXE camera to its picture (39 ms) includes the desktop compositor and the capture's sampling, which
    stock pays too (4.2).
- The one significant difference is the harness's own: t0 to the button is 10.9 ms [+2.0, +19.9] longer in the product.
  That is the deny check's Lua read, slower through the product's channel [I: by where it falls in the span].
  - It moves the drag later against the recording's start and against the plot tooltip's fade-in timer. Together with
    the recordings' different start offsets, that is how one run could show the tooltip at full opacity in the product
    and only faint in stock.
  - The edge pass (section 2) removes that tooltip from the score either way.
- Not measured: stock's own EXE camera time (no per-present record without the compositor), so the 39 ms cannot be split
  into the product-only part and the part both arms share; and machines other than the laptop.

## 5. Commands

See the runbook (research/06-tooling-and-workflows/runbook.md, the flash stage paragraph, 5402's lines).
