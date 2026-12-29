# Increment 4 "Extras": premises and findings (epic 0454)

Epic 0454 (Extras A: the flags, the messages, the road generator and its subtasks) of the Architect's proposal
`research/07-architecture-decisions/architect-2026-11-16-increment-4-extras-epic.md` (sections 4.4, 5 and 8). This file
holds what the epic's packages establish about stock and about the extras; the design stays in the proposal.

## X0 premises (ticket 4930, 2026-11-19)

Package X0 checks each defect and each stock display the proposal names before any work on it (proposal section 8:
"no project record shows them"). **Stock** here is the stock EXE (`CivilizationV_DX11.exe` build 4390913, SHA-256
`04cfdc71...`, the c5h-* test copies made before Firaxis' update of 2026-11-19) with the pinned 32-bit DLL
`i0ship-26234371-ia` (SHA-256 `3c2f47da...`) and **without** the patch's proxy or server; the two Extras category
switches do not exist there and play no part. Every picture is DIAGNOSTIC, never ACCEPTANCE (D112); popups were closed
by Lua before each one (D114).

### X0.0 Verdicts

| # | Premise (proposal 4.4 / 8) | Verdict | Mark | Where |
|---|---|---|---|---|
| 1 | Stock roads and railroads show loops and odd curves | **holds**: closed rings of track, pretzels, sharp kinks, dead ends that run on to the plot's far edge, tracks crossing off any junction; in every one of 14 recorded sessions of the huge save | [L] | X0.1 |
| 2 | Stock draws no bridge where a road or railroad crosses a river; with the crossing technology a bridge would be new | **fails** with the technology: stock draws the `Bridges.gr2` model at a crossing once the active team has bridge building (VP `TECH_ENGINEERING`); **holds** without it (nothing at the crossing) | [L] | X0.2 |
| 3 | City buildings and trees stand on roads | **partly**: models stand on the track (a coastal city's lighthouse, an improvement's hut, resource animals, the Great Wall across rails); trees are kept off the track's centre but their crowns overhang its edges | [L] | X0.3 |
| 4 | Units stand inside mountains and wonder models | **partly**: a unit on a mountain plot stands on the slope with the horse's legs inside the rock; no unit by a wonder model was seen (none stood on or next to one in view) | [L] one case | X0.4 |
| 5a | Stock does not show based aircraft beside a city or on a deck | **fails** for a loaded save: stock draws based and carried aircraft (4980 masks, extras-units.md 4980); **holds** once anything changes the aircraft's plot: an aircraft rebased in live, or left on a plot whose units changed, is not drawn, and the same state after a reload is (4985 re-scope, extras-units.md; stock and the server alike) (corrected 2026-11-20 by 4980 and the 4985 re-scope; was: holds, drawn by neither) | [L] 0442, 4980 | X0.5 |
| 5b | Stock does not show a city's garrison | **holds**: removing the garrisoned unit of a city changed nothing in the picture | [L] | X0.5 |
| 5c | Stock draws ships in a city on top of the city centre | **fails**: stock does not draw a ship that stands in a city at all (removing it changed nothing); ships next to the city are drawn on their own water plot | [L] | X0.5 |
| 5d | The stock interface does not show enemy aircraft orders (patrols for the own team only, E7) | **holds**: the interface shows a count and the names of the aircraft on any plot the active team sees (any owner), and the attack preview counts the visible interceptors in range, but no mission, activity or range of another player's aircraft | [C] | X0.6 |

Instance, saves, pins and visual-check ids per premise are in its section. The session log of the live run is in
`tracker/issues/4930-extras-a-x0-premises.md`.

### X0.1 Roads: the gallery (premise 1)

**Sources.** The road layout is the EXE's own in stock and in the joined product alike: the product copies the EXE's
route-curve decal records (`terrain-decals.md` 0.2, 2.2), so a recorded image of those records shows the stock layout
of that session. The layout is random per session (P6, `terrain-decals.md` 3.1), so the defects were counted over 14
sessions of one save, the huge save `C5H-VP8P-HUGE_0350` (SHA-256 `c499d3c6cf83b8baacb57eb950302b68e0aff80510acd5cdbdbdfdd0535188c3`,
turn 350, 128 x 80, cp+vp+eui, Vibrant Textures present), under its copies `C5H-0301-HUGE_0350`, `C5H-0166-HUGE_0350`
and `C5H-4930-HUGE_0350`:

| Sessions | What | Configuration |
|---|---|---|
| 11 | the `decals/load0003.dtap` member of every huge bundle of the scene library (`F:/c5-64bit-work/scene-library/`: `bundles/`, `archive-*`, `retired/`, `staging-v7-trees`), recorded 2026-11-15 to 2026-11-19 on the workstation, instance c5h-a | the joined product (`render_decals=1`); x64 DLL pins `04b1211b8` (9 sessions), `4f4daac70`, `1fd51353e`; i0 pins `26234371e`, `39f17f754`, `5d18d3d6c` (each bundle's `scene.json` `pins`) |
| 1 | 4101's stock census `census_huge_stock.json` with its vertex dump (`F:/c5-64bit-work/0166/4101/`, 2026-11-15 01:12) | stock, DLL `i0ship-26234371-ia` |
| 2 | this ticket's live sessions **L1** (in game 21:32) and **L2** (in game about 21:55, a reload of the same copy), census by `shell/tools/decal_probe.py` (read only) and the active team's revealed routes by `lua/revealed.lua` | stock on c5h-b (C:), DLL `i0ship-26234371-ia`, 2026-11-19 |

The EXE draws the **revealed** route of the active team, not the plot's route: the save's getter dump has 1,017 route
plots, the revealed table 790 (feed) / 784 (live); with the revealed table 770 of the 789 plots under a route curve are
route plots and 20 revealed route plots carry no curve, mostly routes under construction (route state 4/5) or
pillaged. Analyses use the revealed table of the same session (the bundle's `feed.bin` PLOTS table, or `revealed.lua`).

**How a route curve is built [C from the records, L].** One route-curve decal per route plot and direction of travel
(1,354-1,358 per session for 784-790 plots); each is a strip of three vertex rows (two edges and the centre: the texture's
v row in the middle) running from a plot's edge midpoint, 32 samples from its centre, through the plot to another edge
or towards the centre; u runs along the strip within one of four texture regions (road and railroad bands). Centre
lines joined where two strips meet give a graph of 1,518-1,536 nodes per session.

**Kinds and counts** (`render/evidence/0454/4930/gallery.py`; one row per session in `huge_loads.tsv`):

| Kind | Rule (sample frame: a plot is 64 samples wide) | Per session (14) |
|---|---|---|
| loop | a cycle of at most 4 strips that encloses no plot centre: a closed ring of track | 17-30 |
| kink | one centre-line vertex (about 5 samples apart) turns by more than 60 degrees | 31-58 |
| hairpin | a strip's net turn exceeds 150 degrees (the track doubles back in one plot) | 0-3 |
| overshoot | a dead end not on a city plot (roads end at the city ring) more than 10 samples from every revealed-route plot centre: the track runs on to the far edge of its last plot, or towards a plot without a route | 156-181 |
| odd junction (cross) | two strips cross away from any node (an X where no junction is) | 80-122 |
| odd junction (node) | four or more strips meet more than 12 samples from a plot centre | 7-16 |

**P6, what recurs [L].** Of the 334 cases of session L1, 204 recur in L2 within 40 samples. By kind: the **overshoots
are deterministic** (131 of 159 in at least 13 of the 14 sessions); the **loops are random per session** (6 of L1's 25
recur in L2), yet some corners carry a ring in almost every session (69,35 and 75,27 in 12 of 14, 104,40 in 11); of
the 345 corners where three revealed-route plots meet pairwise, 174 show a ring in at least one of 13 sessions and 3
in 11 of them (`pick.py`, 2026-11-19). So rings belong to such corners: the EXE joins each pair of the three plots with
its own curve, and when the curves miss the plot centres they close a ring of track around the corner [I: the rule
behind the random choice was not decoded]. Kinks and crossings recur in a part of the sessions (`huge_cases.tsv`,
column `recur_of_14`, which counts L1 itself).

**The gallery: 27 cases of session L1**, each found in L1's own census and pictured in L1 (stock, c5h-b, zoom default
+3 wheel ticks, interface hidden by Lua, units of the active player asleep, `live_4930.py shots --cams cams_live_L1.json`,
2026-11-19 21:40-21:46). Diagrams of the records per case: `drawplots.py` (`F:/c5-64bit-work/0454/4930/analysis/diagL1/`; every session's case files in `analysis/loads/`).
The second picture is the same camera in session L2 (21:56-22:01), for P6.

| Case | Kind | Plot | Figure | Sessions with it (of 14) | In L2 | Visual check L1 | Visual check L2 |
|---|---|---|---|---|---|---|---|
| lg01 | loop (an oval ring of track in a field) | 69,35 | perimeter 174 | 12 | yes | vc-20261119-214102-workstation-c232 | vc-20261119-215653-workstation-6801 |
| lg02 | loop | 75,27 | 151 | 12 | yes | vc-20261119-214113-workstation-a214 | vc-20261119-215707-workstation-d11f |
| lg03 | loop (teardrop by a trading post) | 104,40 | 132 | 11 | no | vc-20261119-214126-workstation-8aa7 | vc-20261119-215719-workstation-5b95 |
| lg04 | loop (interlaced rings, a pretzel) | 87,29 | 220 | 4 | no | vc-20261119-214137-workstation-b720 | vc-20261119-215732-workstation-816b |
| lg05 | loop | 59,20 | 208 | 8 | no | vc-20261119-214149-workstation-7320 | vc-20261119-215744-workstation-2e96 |
| lg06 | loop | 48,31 | 142 | 8 | yes | vc-20261119-214200-workstation-441f | vc-20261119-215755-workstation-e984 |
| lg07 | loop | 49,34 | 140 | 8 | yes | vc-20261119-214212-workstation-5ea2 | vc-20261119-215807-workstation-eb86 |
| lg08 | loop | 50,47 | 136 | 7 | no | vc-20261119-214225-workstation-ffc4 | vc-20261119-215824-workstation-3b89 |
| lg09 | overshoot (railroad through farms to the coast; a lighthouse stands on it) | 78,25 | 35.5 from a centre | 14 | yes | vc-20261119-214236-workstation-4a6c | vc-20261119-215847-workstation-4a76 |
| lg10 | overshoot | 81,26 | 31.9 | 14 | yes | vc-20261119-214249-workstation-b497 | vc-20261119-215859-workstation-063e |
| lg11 | overshoot | 82,21 | 21.0 | 13 | no | vc-20261119-214301-workstation-2251 | vc-20261119-215910-workstation-b543 |
| lg12 | overshoot | 84,33 | 35.5 | 14 | yes | vc-20261119-214315-workstation-0b90 | vc-20261119-215921-workstation-2409 |
| lg13 | kink | 93,38 | 66.5 deg | 4 | no | vc-20261119-214327-workstation-3fdb | vc-20261119-215931-workstation-c302 |
| lg14 | kink (sharp S-bends through farms) | 109,22 | 87.3 deg | 4 | yes | vc-20261119-214337-workstation-c6e4 | vc-20261119-215941-workstation-7f97 |
| lg15 | kink | 95,36 | 68.9 deg | 3 | no | vc-20261119-214350-workstation-b220 | vc-20261119-215952-workstation-97f8 |
| lg16 | kink | 95,34 | 70.2 deg | 2 | no | vc-20261119-214401-workstation-24c0 | vc-20261119-220002-workstation-83a6 |
| lg17 | kink | 84,50 | 63.6 deg | 7 | yes | vc-20261119-214412-workstation-3cff | vc-20261119-220014-workstation-45d7 |
| lg18 | kink | 47,37 | 97.0 deg | 6 | yes | vc-20261119-214424-workstation-fa84 | vc-20261119-220024-workstation-dcaf |
| lg19 | odd junction (cross; rails crossing under the Great Wall) | 98,36 | 6.0 from the centre | 9 | no | vc-20261119-214435-workstation-0d9a | vc-20261119-220034-workstation-2bfe |
| lg20 | odd junction (cross) | 53,33 | 20.1 | 13 | yes | vc-20261119-214447-workstation-784b | vc-20261119-220046-workstation-a888 |
| lg21 | odd junction (cross) | 97,34 | 10.6 | 8 | no | vc-20261119-214458-workstation-7f8a | vc-20261119-220058-workstation-f66e |
| lg22 | odd junction (cross) | 52,28 | 11.0 | 12 | yes | vc-20261119-214510-workstation-4808 | vc-20261119-220109-workstation-5947 |
| lg23 | odd junction (cross) | 85,35 | 12.9 | 7 | no | vc-20261119-214521-workstation-3d3b | vc-20261119-220120-workstation-2385 |
| lg24 | hairpin (a tangle of track) | 48,25 | net 156 deg | 2 | no | vc-20261119-214533-workstation-9315 | vc-20261119-220135-workstation-c36f |
| lg25 | hairpin | 93,48 | net 150 deg | 1 | no | vc-20261119-214547-workstation-1541 | vc-20261119-220151-workstation-f749 |
| lg26 | odd junction (4 strips meet off the centre) | 97,32 | 4 strips | 3 | no | vc-20261119-214558-workstation-96c6 | vc-20261119-220205-workstation-3f5a |
| lg27 | odd junction (node) | 72,40 | 4 strips | 2 | no | vc-20261119-214610-workstation-d4ac | vc-20261119-220215-workstation-339d |

P6 by eye [L]: lg01's oval ring is there in both sessions with a slightly different outline (L1 / L2 pictures of the
table); at lg03 L1 draws a teardrop ring and L2 a near-triangle of straighter tracks joining the same three plots (the
triangle is not a "loop" by the rule above). Plots east of x = 77 are visible to the active team; the others are revealed under fog (the track is drawn there too,
under the fog's grey). Looked at by eye [L]: lg01 is a closed oval of track with nothing inside, lg04 two interlaced
rings, lg09 a railroad running through farm fields to the shore with the lighthouse model standing on it, lg14 S-bends
of near right angles, lg19 rails crossing beside a fort and under the Great Wall, lg24 a tangle of crossing tracks.
**The test set for 4933** is `render/evidence/0454/4930/huge_cases.tsv`: every case of L1 (334: kind, plot, point in the
sample frame, figure, recurrence, in L2, gallery id). An earlier picture series (`cams_huge.json`, 24 cases picked from
the 2026-11-19 bundle before the live census, the same session L1, 21:34-21:40, from vc-20261119-213428-workstation-b2f5
to vc-20261119-214037-workstation-4aca, at the same zoom) shows the same kinds; since the layout is random it pictures
only the cases L1 happened to share with that bundle.

### X0.2 Bridges (premise 2)

Answered by 4871 (epic 0561, c5h-b, stock with `i0ship-e96457fd-ia`, catalogue save `C5H-0301-4871_0009` of
`C5H-0301-CAT2_0009`, 2026-11-18; `landmark-renderer.md` 8, `city-renderer.md` P6) and cited, not re-run (lead-0454): a
road or railroad across a river gets **no** geometry while the active team lacks bridge building, and the
`Bridges.gr2` model (three IND pieces bent along the crossing) once it has it (VP `TECH_ENGINEERING`); road and railroad
get the same bridge. Visual checks of 4871: without bridge building vc-20261118-172402-workstation-cade and
vc-20261118-173928-workstation-5063 (`P6_road_nobb`), the control vc-20261118-173907-workstation-30e3 (`P6_none`), with
it vc-20261118-173211-workstation-49d5, vc-20261118-173953-workstation-c666 (`P6_road`),
vc-20261118-174014-workstation-f86a (`P6_rail`) and vc-20261118-174242-workstation-f1db.
Seen again on the huge save in this ticket's L1 [L]: bridge decks over the river at the railroad crossings by
(85,34) (vc-20261119-214013-workstation-e7d8), (79,26) (vc-20261119-214025-workstation-fb74) and (84,35)
(vc-20261119-214037-workstation-4aca); the active team has Engineering at turn 350. One deck at (85,34) lies beside the
track's curve rather than under it [L, by eye; not measured]. So `FixRoadBridges` adds nothing stock lacks with the
technology; what is open for X4 is whether the generator's own bridges must follow its own curves.

*The whole chain from the technology to the drawn deck, with every condition that can drop one, is in **X4d** (ticket 5762, fork
#112, 2026-12-18): the active player's own team must have the technology **and the EXE must have been told**, which it is not after a change of
seat; the EXE lays the decks of one plot per frame, and
`FixRoadBridges` was never built (its place is taken by `RoadLayout`, 0808).*

*Answered live by ticket 0806 (2026-11-26, a beta 4 report "bridges are displaced and don't connect to roads";
city-renderer.md 13.11) [L]:* with `RoadLayout = 1` they must: the server's routes replace the EXE's route decals, but
each bridge stays the EXE's CPU-built mesh bent along the EXE's curve of that session, so on the huge save (c5h-new-a,
beta 4 hotfix 1 build, 7 crossings) decks lie with no road at one or both ends or slanted across our straight track. With
`RoadLayout = 0` every server-drawn bridge joins the server-drawn route (the EXE's own layout and bridge). Two stock
sessions of the same save differ at the same crossings as much as stock and product (route curves and bridge bends random
per session; at one crossing session 1 drew no bridge over two route crossings, session 2 drew two). Beta 5 carries a
`RoadLayout` help line and an OPTIONS.md note that bridges keep the game's placement; moving them onto our roads is ticket
0808 (`FixRoadBridges`' place). *(That help line and note were replaced by ticket 0808 the same day, below.)*

*Closed by ticket 0808 (impl-0808, account B, 2026-11-26, branch `task-0808-roadlayout-bridges`; design
`docs/extras/roads.md` 4h):* with `RoadLayout` 1 or 2 the server now turns and moves each of the EXE's CPU-built bridges
onto our road's crossing of the same hex edge and leaves out a bridge whose edge our layout does not join. No option of
its own (it is part of `RoadLayout`); `RoadLayout = 0` makes no producer and so no placer: nothing changes.

- **What the EXE's bridge holds [C, 4871's P6_road export re-read, `server/evidence/0808/bridges0808.py`'s decode]:** the
  instance rows (VS cb0) are the identity rotation and a translation with z = 0 (P6_road: (768.9, -448.5, 0)); the heading
  and the deck height are in the vertices (model x -5.8..5.8 along the span, y -1.85..1.85 across, z 9.52..13.45). So a
  re-placement is a turn about z and a move in x / y, the height kept.
- **The frame [C, roads.h / cut.h]:** iso = world + (ox, oy), with the height field's ox / oy (the cut grid's rule); a plot is
  64 iso samples. **[L]** on the VP55 huge reference: every EXE bridge's centre lay 2.9-9.7 iso samples from a hex edge's
  middle (the EXE's curves cross at the edge middles, X0.1), so the nearest edge middle within 20 names its crossing.
- **Live run [L, 2026-11-26 18:24-18:54 EST]:** c5h-55-c (mods55, the EXE build of 2026-11-19, C:), a copy `C5H-0808-HUGE_0350` of the VP55
  huge reference `VP55-HUGE_0350-B` (87fbdfec..., turn 350, the active team has bridge building), removed after; the
  branch's own server.exe (`e35e8330...`) and shell_composite.dll (`505dc985...`) laid by lay.py, restored by SHA-256,
  verify clean, released; `[Renderer]` ServerRenderer, ServerUnits, ServerCities, ServerLandmarks, ServerFarmFields,
  ServerCombat = 1. Driver `server/evidence/0808/b0808.sh` (0806's, with 0806's `bridge_look.lua`): arm **base**
  (RoadLayout 0, 7 crossings) and arm **roads** (`EnableVisualAdditions = 1`, `RoadLayout = 1`, 10 crossings: NE x3, E x4,
  SE x3, so every hex-edge axis). Pictures in Visual Checks (issue 0808, DIAGNOSTIC, every entry described,
  vc-20261126-182856-workstation-30e1 .. vc-20261126-185010-workstation-272e); local copies `F:/c5-64bit-work/0808/live/shots`,
  logs `.../live/logs`, not committed.
  - base: no `roadlayout:` and no `models: bridge` line; the game's bridges join the game's roads at every crossing in view.
  - roads: `roadlayout: bridges: placer 1 in force (... 825 route plots, frame 4096.0 2327.8)`; the models line at the end
    ` bridges seen=180410 moved=99657 dropped=80753 kept=0 dup=0 fitfail=0 nobuf=0 max_shift=9.7 max_turn=20.7` (counts per
    drawn frame and bridge; `cpu ... resolved=17 nogeom=0`); no LOUD, no failure. By eye at the 8 crossings not under a
    city: every bridge lies on our road or rail, along it, and joins both banks, on the E axis (crossings 4-7), the NE axis
    (1-3) and the SE axis (8); the game's bridges on roads our tidy layout does not draw (crossing 1's second bridge,
    crossing 2's NE road) are gone. Crossings 9 and 10 lie under a city (not judged).
  - The residual: the mesh keeps the EXE's bend along its own curve (a slight S visible on the E bridge of crossing 5).
- **First attempt, a wrong instance [L]:** on c5h-new-a (mods548) the branch's pins-5.5 build stopped in 10 s on the x64
  DLL's check `CvDatabaseUtility.cpp:350` (server.log): main's server build carries the VP 5.5 DLL, so its live runs need a
  mods55 instance (c5h-55-*), and the 5.4.8 huge save `VP8P-HUGE_0350` does not load there; use `VP55-HUGE_0350-B`.
- **Rule A (MC #17980):** satisfied by the existing `render_roadlayout` keys: a bundle recorded with the layout on carries
  its input, the model tap's rows and the bridge buffers (modelgeom), so the player re-places the bridges the same way; no
  bundle recorded here (no library bundle holds a bridge buffer: only HUGE_0350 has a modelgeom member, with no 20-byte
  buffer). `server/tests/extras/test_roads_scenes.py` 12/12 (rule A E2 off-unchanged and E9, 2026-11-26, 30 min).
- *(Ticket 5241, 2026-12-05, X4c: stock's route curve runs through the river bed under its bridge too; under RoadLayout
  1/2 our roads now stop on both banks and two lanes close into one track onto the deck. The server reads the river edges
  from the feed since ticket 0631, so "no river data on the server" below is out of date for the layout's input.)*
- **Not covered:** a crossing our layout draws where the EXE drew no bridge this session (no river data on the server);
  `ServerCities = 0` (the EXE draws its bridges itself); `RoadLayout = 2` live (offline tests only, the jitter included);
  the ANC (earlier era) pieces; the reflection pass (target 1 only was seen in the detail lines).

### X0.3 Buildings and trees on roads (premise 3)

Session L1 [L, by eye]: the lighthouse model of a coastal city stands on the railroad that runs through the farms at
(78,25) (vc-20261119-214236-workstation-4a6c; also vc-20261119-213555-workstation-d581); an improvement's hut
stands on the track by (85,34) and the mine's conveyor spans it (vc-20261119-214013-workstation-e7d8); resource animals
(bison) stand on the rails by (98,33) (vc-20261119-214001-workstation-3a7f); the Great Wall crosses railroads near
(101,25) and (98,36) (vc-20261119-213938-workstation-a076, vc-20261119-214435-workstation-0d9a). Trees: on route plots
with forest or jungle the trees are kept off the track's centre, but palm fronds and crowns overhang its edges
(98,33 and 85,34, same pictures; forest roads 90,20 vc-20261119-213949-workstation-36c1). Units standing on the
track (workers) are units, not part of this premise. So the premise holds for models of cities, improvements, resources
and the Great Wall, and only weakly for trees.

### X0.4 Units inside mountains and wonder models (premise 4)

The huge save has two units on mountain plots (feed of the 2026-11-19 bundle; `feedunits.py`); one is visible to the
active team: player 2's `UNIT_SPANISH_CONQUISTADOR` (id 11196) on (87,41). Session L1, per-unit mask (0442's method:
picture, remove the unit by Lua on the save copy, picture): the unit is one mounted figure on the mountain's flank whose
horse's legs are inside the rock (vc-20261119-215118-workstation-417a before, vc-20261119-215133-workstation-6355 after)
[L]. Whether the unit's other figures, if it has any, are wholly inside the mountain was not checked [I]. No unit stood
on or next to a wonder model in view (Kilimanjaro at (82,22): the nearest unit is a worker on (82,21),
vc-20261119-213852-workstation-07ef; the one unit on a natural-wonder plot, (94,46) Crater, is not visible to the
active team). Premise 4 for wonders stays open; a staged case (a unit set next to a wonder by Lua) is the cheap next
check for X5.

### X0.5 Based aircraft, garrisons and ships in a city (premise 5a-c)

- **Based aircraft and cargo** [L, 0442, 2026-11-16, c5h-g, stock `i0ship-26234371-ia`]: fighters based in a city and
  fighters carried by a carrier are drawn by neither stock nor the server (vc-20261116-211305-workstation-9d7c,
  vc-20261116-211303-workstation-6a4e; `unit-server-scene.md` 12.3). *(Corrected 2026-11-20, ticket 4980 [L]: that holds for
  aircraft created or based live in the session; after a load, stock draws based aircraft among a city's buildings, an
  intercepting fighter as its parked formation and carried aircraft beside the carrier, and so does the server (mask pairs
  vc-20261120-040312-workstation-511e/-040319-...-e53b, -040416-...-283f/-040423-...-acdd, -040520-...-c396/-040527-...-f571;
  `extras-units.md` 4980). Civilians in a city (worker, settler, great general) are drawn too (-040738/-040744,
  -040842/-040849); a ship in a city is not. Stock's drawing of aircraft was not the same in every session: *(cause named 2026-11-20 by the 4985 re-scope [L], `extras-units.md`: the DLL's `updateCenterUnit` hides every aircraft on a plot whenever that plot's units change; after a load they show until then; a live rebase is never drawn where it arrives, the reload of that state is; the server follows the same messages)*.)* The huge save has no aircraft (853 units, land and
  sea only), so none was pictured here.
- **Garrison and ships in a city** [L, session L1, per-unit mask]: Giza (97,21), the active player's city, holds a
  `UNIT_DESTROYER`, a garrisoned `UNIT_MACHINE_GUN` and a `UNIT_ARCHAEOLOGIST` (`near_units.lua`). Removing them one by
  one changed only the same animated spots in every pair of pictures (two 50-px cells with 1,382 and 894-949 changed
  pixels in each step), never a unit-shaped area: stock draws none of the three
  (vc-20261119-214955-workstation-596d, -215009-...-540e, -215023-...-52de, -215036-...-0758). Akhetaten (94,16): a
  workboat and a garrisoned machine gun, the same steps at a far zoom (vc-20261119-214831-workstation-0f64, -214845-...-ac59,
  -214859-...-ba69): nothing visible changed. Ships on the water plots next to a city are drawn there (the destroyer on
  (93,17) beside Akhetaten, vc-20261119-213904-workstation-f9c9).
- So `GarrisonVisible` and `ShipsMoored` add what stock does not show at all; the proposal's wording "on top of the city
  centre" for ships does not describe stock.

### X0.6 What the interface shows of enemy aircraft (premise 5d) [C]

Read in the installed mods of c5h-a (2026-11-19) and the DLL fork (Community-Patch-DLL, `CvLuaPlot.cpp`, `CvPlot.cpp`,
`CvUnit.cpp`):
- EUI's `UnitFlagManager.lua` (VP - EUI Compatibility Files) puts one airbase flag on every plot with air units that
  the active team sees (`plot:IsVisible(activeTeam, true)`), whatever their owner; the flag's text is the count and its
  tooltip `plot:GetAirUnitsTooltip()`, which lists the aircraft's names under `TXT_KEY_STATIONED_AIRCRAFT`
  (`CvLuaPlot::lGetAirUnitsTooltip`: every unit of the plot with `DOMAIN_AIR`). No activity or mission is read.
- CP's `EnemyUnitPanel.lua` (the attack preview of the player's own air attack) shows
  `TXT_KEY_EUPANEL_VISIBLE_AA_UNITS` with `pMyUnit:GetInterceptorCount(pToPlot, pTheirUnit, false, true)`:
  `CvPlot::GetBestInterceptor` with visible-only counts the enemy units on plots the attacker's team sees whose
  `canInterceptNow()` holds and whose `GetAirInterceptRange()` reaches the target; for an air unit `canIntercept()`
  requires `ACTIVITY_INTERCEPT`. So the count does include enemy aircraft on patrol, lumped with anti-air land units,
  as one number for that target only.
- The activity text `TXT_KEY_MISSION_INTERCEPT_HELP` appears only in `UnitPanel.lua` and `MilitaryOverview.lua`, both
  for the active player's own units.
So the interface never shows which enemy aircraft patrol or where their range lies; E7 (patrols drawn for the own team
only) matches stock. Not checked live: whether some other VP screen (e.g. the city's info panel) mentions enemy air
units.

### X0.7 Tools and files

`render/evidence/0454/4930/` (2026-11-19): `dtap.py` (a `.dtap` image or a stock census as records), `routes.py`
(centre lines), `gallery.py` (kinds), `feedplots.py` / `liveplots.py` (the revealed route table of a session),
`allloads.py` (every recorded session of a save), `pick.py` (choice, recurrence, the corner rule), `summary.py` (the
TSVs), `drawplots.py` (diagrams of the records), `feedunits.py` (units on mountains and wonders from a bundle),
`live_4930.py` (the stock arm: prep, launch, census, shots, near, mask, stop, restore), `lua/` (`revealed.lua`,
`near_units.lua`, `kill_one.lua`), camera lists `cams_huge.json` and `cams_live_L1.json`, tables `huge_loads.tsv` and
`huge_cases.tsv`. Pictures, censuses and vertex dumps stay on `F:/c5-64bit-work/0454/4930/live/` (not committed, D83).

## X3 FixRoadLayout: the generator and the candidates (ticket 4933, 2026-11-19/20)

Written by W4 (team-0454, account B), branch `w4-4933`. Design: `docs/extras/roads.md`. Code: `render/src/extras/`
(`c5r::extras::roads`), tests `render/tests/extras/roads_test.cpp`, tool `c5r_roadgen`, evidence scripts
`render/evidence/0454/4933/`. Not wired into server.exe (that is X3b, ticket 4934): nothing draws differently by default.

### X3.1 What the generator is

Our own design from the feed's revealed route table (no decode of the EXE's route builder, D83): which neighbours a road
joins (every adjacent pair of route plots, less the edges that would close a ring around no plot without a route,
decided per triangle cluster in a fixed rank order: city edges, railroad pairs, straight continuations, fewer
triangles, a hash), then per plot a through piece, spurs and dead ends that stop at the plot's centre, drawn as strips
in the recorded route curves' texture bands (priority 0.7, `RoadsandRails_new_*`), one decal per piece. A pure function
of the table: the same save gives the same bytes on every load.

**The look taken from stock's records [C, `stockbands.py` on the huge bundle 140930, 1,376 route curves]:** the band
(v rows) per route state (0 road, 1 railroad, 6 / 7 with a trade route: wider bands), the u span of a texture repeat,
13-20 samples per repeat, half widths 2.2-4.3 samples (iso); the table is in `docs/extras/roads.md` 1. Pillaged routes
(states 2/3) use other u regions (rubble pieces): drawn with the plain band for now [C that they differ; the look not
reproduced]. *Corrected 2026-11-29 (ticket 0892, X3.15): measured and reproduced, a broken strip plus rubble stamps;
replaced "drawn with the plain band for now".*

### X3.2 Results on the huge save (4930's gallery rules) [C, 2026-11-19 23:40-23:55]

Input: the revealed route table of bundle `C5H-0301-HUGE_0350_20261119-140930_workstation` (`feed.bin`; moved to
`F:/c5-64bit-work/scene-library/archive-huge-before-4888/` by 4888's swap), city marks from 4930's plots dump of the
same session (`plots_20261119-140930_workstation.json`: the feed has no city mark). 784 route plots (790 revealed route
plots less 6 under construction), 1,109 candidate edges, 358 on no route triangle, 76 triangle clusters (the largest 75
edges), **345 edges left out by the ring rule, 0 empty faces**. 1,033 pieces (decals), 263,700 vertices (stock: 1,376
decals, 227,640 vertices). `routes.py` + `gallery.py` (4930) on the composed image, the same rules and plots file as
for stock; `check334.py` looks up the 334 cases of `huge_cases.tsv`:

| Layout | loop | kink | hairpin | overshoot | cross | node | 334 cases with a defect within 48 samples |
|---|---|---|---|---|---|---|---|
| stock, this session (gal_20261119-140930) | 22 | 41 | 1 | 167 | 93 | 9 | (the cases themselves) |
| stock, 14 sessions (huge_loads.tsv) | 17-30 | 31-58 | 0-3 | 156-181 | 80-122 | 7-16 | |
| (a) straight | 0 | 0 | 0 | 0 | 0 | 0 | 0, PASS |
| (b) spline | 0 | 0 | 0 | 0 | 0 | 0 | 0, PASS |
| (c) spline + jitter | 0 | 0 | 0 | 0 | 0 | 0 | 0, PASS (final build 2026-11-20 01:05; the picture run's image still had 2 overshoots: the two isolated route plots' stubs, centred on the jittered pass point, 10.1 and 12.3 samples from the centre against the rule's 10; stubs are now centred on the centre) |

Final run [C, 2026-11-20 01:06, `render/evidence/0454/4933/sweep.sh`]: all three styles 0 gallery cases on the whole map,
check334 PASS (0 of 334), 0 empty faces, 0 crossings, 0 loose ends.

Earlier runs of the same day, for the record: a first version with one decal per plot (the pieces of a plot in one
decal) gave the gallery 19 kinks of 63-64 degrees in style (a): its junction corners were not rounded (60 degrees in the
iso frame read as 63-64 in the sample frame), and one hairpin in (b) at a city (a U-turn through a city plot); since then
a junction's through piece is rounded too, its spurs end on the arc, and a city has no through piece (all spokes).

Our own checks (`checkLines`, `countEmptyFaces`) on the same layouts: 0 crossings between pieces, 0 loose ends, largest
turn between centre-line steps 12.4 (a), 6.4 (b), 6.7 (c) degrees; 0 empty faces.

### X3.3 Tests [C]

`c5r_extras_roads` (14 cases at the time, plain clang-cl Release, 2026-11-19 23:25, all pass; 15 with round 2): band rule; grid neighbours (every
direction and its opposite, 64 iso samples apart, wrap); a triangle is not a ring (2 of 3 edges); the ring around a
plot without route is kept, the flower around a route plot becomes a tree, a city in the middle gets a star; filled discs
of radius 1-5 give spanning trees; **negatives**: a hand-made closed triangle and a rhombus rim are each found as one
empty face, a hand-made crossing and loose ends are found by `checkLines`; 12 random maps (60 x 40, half wrapped, 30
random walks and railroad blobs): 0 empty faces, every route plot with a route neighbour joined, every route plot owns a
decal and only route plots do, 0 crossings, 0 overshoots, all three styles; dead ends stop at the centre (no strip past
it); determinism (two productions byte-equal, all styles); local re-lay (366 one-plot changes on a 70 x 46 random map:
the changed decals lie within 2 plots of the change wherever no route triangle is within 3 plots, at most 7 plots away
inside triangle clusters); empty input draws nothing and composing nothing keeps the tap's set (E6), invalid inputs
(size, band, map size, a network of another map, half an edge, options out of range) are refused with the output empty;
compose with a tap set (route curves out, ours in, walk and area blocks kept and valid, tile queries list ours;
negatives for a rectangle outside the world, a bad vertex run, a texture index, the owner table, a bad world); the
strip's v values are the band's rows and u inside its span.
ASan: X3.6.

### X3.4 Cost [L indication, workstation, not under the quiet lock; PERFORMANCE.md: no claim]

Whole huge map (784 route plots), `c5r_roadgen --repeat 9`, single thread: produce (network + layout) median 17.6-34.6 ms
by style and run (min 16.8, max 39.1; the network alone 5.5 ms median), compose with the tap's 17,633 decals 28.0 ms.
A one-plot change today re-runs the whole map and diffs by content (`roadChange`). **Sweep** (`sweep.sh`, 2026-11-20
01:06, quiet check exit 1: a busy machine): 200 one-plot changes spread over the map (every k-th plot on or beside a
route: a route removed or a road added), per style: the farthest plot whose decals changed **median 1-2 plots, p95 3,
max 4-5** (172-190 of 200 within 2 plots; the rest inside triangle clusters); plots re-laid median 2-3, max 11-14;
produce + diff median 25.5-44.2 ms, p95 46-48 ms; whole-map produce median 16.2 (a), 25.6 (b), 17.7 (c) ms (n 21).
So the re-bake a change causes is local (a few plots' rectangles); the computing is whole-map and cheap enough for a
worker thread, or an incremental re-lay per cluster later (X3.6).

### X3.5 The candidate pictures (A1) [L offline, DIAGNOSTIC, 2026-11-19 23:53 - 2026-11-20 00:49]

`render/evidence/0454/4933/candidates.py` (with `bundlecams.py`, `plotsbin.py`, `tinyplots.py`, `check334.py`):
offline player `sceneshot` built from this branch (`C:/c5-64bit-work/4933/ss`), install c5h-d (test copy, EXE
04cfdc71..., PE stamp 0x546CD0A8, build 4390913; VT present as the bundle's asset set), the four VP mod folders copied
from the recording instance's MODS (the instance's mods database lists none active now, so the player found no mod folder
and refused `Corn_Random_D.dds`; a copy without the database makes it take every folder). RTX 4080. **Contact sheets
in `F:/c5-64bit-work/0454/4933/candidates/` (`index.html`, `index.json`), one per case: stock's recorded route curves,
(a), (b), (c), the same camera.** Visual Checks `--issue 4933`, 17 entries vc-20261120-004258-workstation-dfcd ..
vc-20261120-004925-workstation-cc90, each with its stock picture as reference.

- Cases: 15 on the huge bundle 140930 (4930's choice from this bundle's own curves, `cases_huge.json`): loops rc01-04
  (75,27; 104,40; 97,39; 99,32), overshoots rc05-07 (78,25; 82,21; 90,37), kinks rc08-10 (93,34; 104,34; 54,38),
  crossings rc11-13 (96,35; 109,22; 52,28), the hairpin rc14 (48,25), a four-strip node rc15 (94,32); and two views
  of a hand-placed network on the Tiny bundle 123934 (no library bundle has a road network: every Tiny bundle is turn 9
  with one route plot; `tinyplots.py`: a road with a railroad branch, a three-plot corner, a two-wide railroad strip, a
  railroad yard around a city, a ring of road around a plot without route, a dead end, an isolated plot).
- **What the working copies change, the same in every arm [C, `bundlecams.py`]:** the camera is the bundle's last
  recorded block moved so its axis meets the ground at the case (rotation and projection kept; distance x 0.6, Tiny wide
  x 1.7); the fog's mask shares the overlay pair's window (srv_fow_scene.cpp), recorded around the EXE's camera, so a
  moved camera saw only clouds (L, 2026-11-19 23:50): the window is moved with the camera in `frames.bin` and the
  overlay's texture replaced by a transparent one (no borders or highlights); every plot record of `feed.bin` revealed
  and visible (no fog); bake-ahead radius 6 (`--set render_bake_radius=6`: the same picture as the whole map on rc13,
  byte-equal, 53 s against 95 s a shot). `render_fow=0` refuses to replay (the fog's plot read is part of the feed's
  order) and `render_fow_level=1` alone still draws the clouds outside the window.
- By eye [L]: stock's rings, teardrops, S-bends, tracks running on to the coast and crossings off any junction are gone
  in all three styles; (a) reads as straight track with small rounded turns; (b) and (c) as smooth curves, (c) slightly
  irregular. **Trees** stand on our roads where stock had none and stock's cleared lanes stay (X3.6). Units, cities and
  improvements are as recorded.

### X3.5a Round 2: straight first (the maintainer's review, MC #7497 / D209, 2026-11-20)

The maintainer on sheet `huge_rc14_hairpin_48_25`, no style picked: a straight sequence with a sudden interruption is a bug; the
break should sit in the curved pieces, a train wants to go straight as much as possible; curved pieces shorter; another
set of choices.

**What the abrupt ends on rc14 were [C, `c5r_roadgen --dump 43,20,52,28`, round-1 network].** The diagonal railroad
(route state 7, railroad with a trade route) from the city at (49,23) through (49,24) stopped at **(48,25), a route plot
whose other four route neighbours ((49,25), (49,26), (48,26) roads with trade routes, (48,24) a pillaged road) were all
left out by the ring rule**: the rank put a railroad pair and mixed pairs below same-kind pairs, so in this dense
cluster the tree took the road links and the rail line was cut into a two-plot stub, its single piece running straight
into the centre of (48,25). The road stub top left is the same kind of fault ((48,26): one link kept, three road
neighbours left out). So all three styles showed it: **a generator fault (the rank), not a missing route, not a road /
rail change.** In the 784-plot network such runs (a plot with one edge and a route neighbour left out, ending straight)
numbered **115** under round 1's geometry. Band changes along a straight run (a road plot between railroad plots) remain
where the route type changes, as the game's state is; they are not abrupt ends.

**The fix and the variants [C].** Design: `docs/extras/roads.md` 4a (rank: the straight run first; style `line`; the
checker's `abruptEnds` and `longCurves`). Under the new rank (48,25) keeps its NW-SE link and the rail runs on straight
(the same dump). Huge save, the whole map [C, 2026-11-20 01:40, `candidates.py --round 2`]:

| Variant | abrupt ends | curves > 40 | longest curve | straight share | gallery cases (loop, kink, hairpin, overshoot, cross, node) | check334 |
|---|---|---|---|---|---|---|
| round 1 (a) straight, new rank | 115 | 0 | 33.3 | 0.942 | 0 | PASS |
| round 1 (b) spline, new rank | 115 | 10 | 47.9 | 0.890 | 0 | PASS |
| (d) tight curves 10, merging branches 16 | 0 | 0 | 27.5 | 0.866 | 0 | PASS |
| (e) wider curves 22, merging branches 22 | 0 | 0 | 38.5 | 0.818 | 0 | PASS |
| (f) tight curves 10, square joins | 0 | 0 | 23.6 | 0.919 | 0 | PASS |

All three: 0 empty faces, 0 crossings, 0 loose ends. A first build of the merges gave 10 crossings (two branches on one
side of a through-line merging towards each other, and merges into a bent through-line); both are now square joins.
Tests: `straight_first_rule` (round 1's straight style counts 2 abrupt ends on a corner of three plots, the Line style
0; a zig-zag drawn as a spline with tension 1.6 has 20 long curves, the Line style none and a straight share above 0.6;
two parallel rows keep the lower row whole), the random maps also require 0 abrupt ends and 0 long curves for the
Line style; 15 cases pass.
**Pictures [L offline, DIAGNOSTIC, 2026-11-20 01:43-02:23]:** `F:/c5-64bit-work/0454/4933/candidates2/` (`index.html`),
the same 17 cases and treatment as X3.5 (stock's pictures reused: the same cameras and recorded records), one sheet per
case: stock, (d), (e), (f); Visual Checks `--issue 4933` vc-20261120-021750-workstation-ee3d ..
vc-20261120-022301-workstation-a1f5 (17). By eye [L]: on rc14 the rail line runs on straight through the junction, the
branches merge with short curves in (d) and (e) and meet square in (f); no straight stop in view.
Local re-lay under the new rank (the rank looks up to 4 plots along an axis): the unit
test's largest reach 10 plots inside triangle clusters, still 2 away from them.

### X3.6 Findings for X3b (4934) and X4, open

- **Trees follow stock's roads, not ours [C code, L in the pictures].** The server's forest clears its trees by the
  EXE's cut mask (`srv_cut_tap.*`, trees.md 13.9; recorded in the bundle as `forest.bin`), which the EXE stamps along
  its own route curves; the EXE goes on laying out its roads under `FixRoadLayout`. So our roads run under tree crowns
  where stock had no road, and stock's cleared lanes stay empty (candidate pictures, e.g. rc01). Fix: our pieces
  stamped into the forest's cut source in place of the EXE's route stamps (X3b, or X4 `FixRoadClearance`).
- **The feed has no city mark [C].** `PlotRecord` flags bit 4 is never set (srv_feed.h, 3303), so the product has no
  city plots for the hub rule (cities get spokes, no through road). The candidates took the marks from 4930's plots
  dump of the same session. Without marks the generator works and only loses that rule; a source is open (a DLL
  message kind of X2, or a pure getter). *Corrected 2026-12-03 (ticket 5173, X3.19): the feed sets bit 4 from `ICvPlot1::IsCity` under RoadLayout 1/2
  on revealed plots; replaced "a source is open".*
- Pillaged routes (states 2/3) are drawn with the plain band; stock's rubble look (other u regions) is not reproduced.
  *Done 2026-11-29 by ticket 0892 (X3.15).*
- A one-plot change re-runs the whole map (tens of ms on huge) and diffs by content; an incremental re-lay of the
  affected triangle cluster and its two-plot ring is possible if the cost matters (E8, X3b).
- Not wired: option id 18, the scene producer (the farm producer's pattern), the `render_config` record, the live
  smoke (X3b). *Wired by 4934 (X3.7) except server.exe's switch and the live smoke.*

### X3.7 X3b as built (ticket 4934, 2026-11-20)

Design and files: `docs/extras/roads.md` 4c. Summary: style (e) (D212), option row 18 `FixRoadLayout` (bugfix, default 0
for now), `srvextras::RoadLayoutProducer` behind `SceneRoads` (factory in `srv_extras.cpp`), the scene's compose order
roads -> farm -> forest, the bundle's `render_roadlayout` / `render_roadlayout_state`, the player's `--option
FixRoadLayout`, the trees' cut by MC #7664 option (A) after premise P1 (trees.md 14.1 [L]: the route stamp is bit 0x02,
shared, about 12 samples wide, no reference count).

- **Tests [C, 2026-11-20 04:3x]:** `run_extras_test.py`: test_extras 83/83, the injected failure fails, test_roads_producer
  121/121, plain and under MSVC ASan with no report (the product style; the band rule with revealed / headless / pillaged / trade / under construction; the span text
  round trip and 7 refusals; plot-at-sample; the producer threaded and not: first production, its change with the tap's
  route curves, live re-lay on a changed band, no production on an unchanged band, railroad -> road, the table taken away
  and a wrong-sized table (E6: the roads in force kept, LOUD once), the footprint's bits, a new load; determinism across
  two producers; the restored span input reads no table; `StockRouteClear`: cells cleared on bare plots, none past the band,
  **the named risk: a route plot with an improvement and one with a city keep every cell** (cleared 0, kept = the bare
  count), a half-and-half case, no route curve gives nothing, two refusals; the producer publishes the clear mask only
  after its first production and once per tap set; the cut overlay in a `CutTapReader`; the factory). Options 681/681 in
  both trees.
- **Rule A / E2 [L offline, 2026-11-20 05:02-05:18, workstation, this branch's player]:** every bundle of
  `F:/c5-64bit-work/scene-library/bundles/` (16: FOG_0008, HUGE_0350, SCNB_0009 x4, TINY_0009 and 4980's nine C1-C7 bundles) replays
  **0:0** (`--dumped --compare --tolerance 0:0`, no `--option`: FixRoadLayout at its default 0), and no `roadlayout:`
  line (no producer is made). `test_roads_scenes.py` 5/5 (TINY and HUGE off at 1:1 with `FixRoadLayout=0`; on; the refusal).
  Game files read from c5h-e's test copy (read-only). Script `render/evidence/0454/4934/scenes.sh`.
- **E9, on [L offline, DIAGNOSTIC]:** HUGE_0350 with `--option FixRoadLayout=1`: 784 route plots -> 953 decals (273,684
  vertices), 345 edges left out by the ring rule, 1,376 tap route curves dropped; the frames differ (exit 10). TINY_0009:
  one route plot (no route neighbour: our 16-sample stub; stock draws no curve there), 262 pixels differ. *Finding: a lone
  route plot gets a stub where stock draws nothing; on Tiny at turn 9 that plot is a city's (the feed has no city mark),
  so the stub lies under the city [I: hidden by the city models in the live picture; not checked].*
- **The on/off pair of a forested road** (4933's camera rc01_loop_75_27 on its working copy of the huge bundle, fog lifted,
  bake radius 6; `F:/c5-64bit-work/0454/4934/pics/rc01_roads{0,1}/`, not committed, DIAGNOSTIC): off shows stock's ring
  of road around a stand of trees; on shows our two straight branches and no ring. **The trees do not follow our roads
  in the player**: the offline forest takes its cut from the recorded `forest.bin` (`ForestScene`'s restored `DenseCut`),
  not through `CutTapReader`, so neither the farm's nor the roads' overlay reaches it offline; our roads run under tree
  crowns and stock's old lane stays empty there. The clearance is pictured only on the product path (live check, waiting
  on 0600), or after the player's forest takes `CutOverlaySlot()` too (a change in `server/src/forest/`, not this ticket's).
- **For the next extra that needs the plot table in the player [C, 2026-11-20]:** the fog's table cannot be wrapped
  before `Scene::init`: sceneshot's `RestartFowWithOverlay` (srv_scene_sources) gives the fog a new table after init, so a
  wrapper set before it never sees a copy (4934 lost about 20 min to this). The forest's table slot
  (`ForestPlotTableSlot`) is made once and read at every snapshot; 4934's player takes its copies there (a bundle needs
  `render_forest=1` for `--option FixRoadLayout=1` without a recorded state).
- **Cost, indication [L offline, the player, not threaded, NOT under the quiet lock, PERFORMANCE.md: no claim]:** on
  HUGE_0350: production 29.1 ms, footprint 25.2 ms, the stock clear mask 143.6 ms (81,482 cells on 345 plots cleared,
  146,425 cells on 469 plots kept for an improvement or a city), compose 14.2 ms. The clear mask was first built inside
  `composeDecals` on the render thread; it now runs on the producer's worker like the production (threaded in
  server.exe), so the render thread pays only the compose (once per tap set and road version: cached).
- **Waiting:** server.exe's switch (`srv_render_host.cpp`, held by 0600: the patch is on thread 0600 #7702, with the
  recorder's `setRoads` line) and so E1 (statscmp on and off), the live check on the product path (the trees' clearance
  in a real picture) and E8 per PERFORMANCE.md. *Done by W7 (X3.8), 2026-11-20 08:03-09:01.*

### X3.8 X3b live on the product path (ticket 4934, W7, 2026-11-20)

**Setup [L].** Branch `w7-4934` (team head 7e513c57e + main 729a7c482 with 0600 + the held v2 hunk, commit 11546a72d):
server.exe's `render_roadlayout` now follows `FixRoadLayout`'s effective state from `VP64Options.ini` unless server.cfg
names it (`ParseHostConfig`; a value other than 0 or 1 is a refusal). Release build of server.exe and the proxy (DLL pin
1fd51353e, `src copy`, logs say `repo 11546a72d dirty=0`), this branch's composite. Instance **c5h-b** (C:, build
4390913, EXE stamp 0x546CD0A8 checked before every launch), windowed through the harness (no focus, the D155 watcher per
launch), claimed 08:03-09:01 (MC-B grant). Layout by `server/evidence/0600/lay.py` (prep with SHA-256 backup, set-proxy,
the composite, a TEST pack with `pack=1` as the installer writes it, `vp64helper on`: `ServerRenderer = 1`), CP's
`SQLITE_LOGGING` set to 1 (backed up by hash), `[Extras] FixRoadLayout = 0|1` appended per arm. Driver
`render/evidence/0454/4934/w7_live.py` (prep / arm / bad / restore), pictures `w7_smoke.py`, frame reader `w7_frames.py`.
Save: a copy of `C5H-VP8P-HUGE_0350` (c499d3c6..., huge, turn 350, 784 route plots revealed to the active team).
Workstation busy throughout: `quietlock.py check` listed 3-6 other teams' heavy jobs (builds, a Ghidra pass, another game
instance, sceneshot plays) at each arm.

- **E1 PASS [L, 08:05-08:23].** `perf/profilekit/acceptance.py run --config inc2 --no-ledger`, autoplay T350 -> T360,
  FixRoadLayout 1 (08:05-08:13, 510 s) then 0 (08:14-08:23, 498 s), both windowed on c5h-b (D164: like with like).
  `tools/d10/statscmp.py ON OFF --from-turn 350 --expect-turns 350 360`: **IDENTICAL, 14 tables, 130,227 rows**, every
  per-turn table with rows for 351..360 on both sides. The option does not change the game's state.
- **The producer runs on the product path [L, server's render.log of the on arm].** `terrain scene: render_roadlayout=1:
  the server lays out the roads and railroads (FixRoadLayout, style (e)); the tap's route curves dropped`; at the load:
  784 route plots -> 953 decals (273,708 vertices), 345 edges left out by the ring rule, 19.0 ms on the worker; footprint
  192,858 cells of 2 x 2 samples (13.6 ms); first tap set: 1,376 route curves dropped, 953 road decals added; the EXE's
  route cells to clear: 82,032 cells on 346 plots, 147,678 cells on 468 plots kept (an improvement or a city). Over the 10
  turns: **52 productions** (the observer's revealed set grows under autoplay: 784 -> 1,044 route plots, 953 -> 1,318
  decals), 112 clear masks, 163 composes, **0 LOUD roadlayout lines** *(corrected 2026-11-20 by W7: were 104 / 224 / 326, counted twice because render.log and server.log carry the same lines)*. The off arm made no producer (no `roadlayout`
  line; rule A live). The server's `roadlayout totals:` line is not written on the product path: server.exe ends on the
  EXE's exit (`FAILED: the engine is gone`, as every run) before the render thread's end, where the totals are printed [C,
  srv_render_host.cpp ThreadProc; L].
- **The trees follow our roads live [L, DIAGNOSTIC pictures, 08:38 and 08:42].** The same save, camera on (75,27), (99,32)
  and (100,30) moved in 3 steps, popups closed through the popup queue (D114), on then off: Visual Checks
  vc-20261120-083809-workstation-a183, vc-20261120-083815-workstation-d078, vc-20261120-083822-workstation-286e (on, each with its off picture as reference:
  vc-20261120-084256-workstation-5308, vc-20261120-084304-workstation-c836, vc-20261120-084312-workstation-673f); files in `F:/c5-64bit-work/0454/4934/w7/smoke-{on2,off2}/`
  (not committed). At (75,27) off shows stock's teardrop loop of railroad around a stand of trees with its cleared lane; on
  shows our two straight branches in a V, **each with a cleared lane through the forest, and stock's loop lane filled with
  trees again** (the EXE's route cells cleared on bare plots, MC #7664 option (A)). At (99,32) the railroads run straight
  with short fillets through the jungle with a lane. Pictures are DIAGNOSTIC (D112): a test build and a test pack, not the
  shipped system. A first take (08:29) ran the popup close in the wrong Lua state (`ContextPtr` nil outside `InGame`):
  its three entries are marked SUPERSEDED.
- **A bad value ends the game with the report and popup (D213) [L, 08:45-08:46].** `render_roadlayout=2` through
  vpproxy.ini `server_cfg_extra` (TEST ONLY), a new Tiny game: `render: LOUD: not started: server.cfg render_roadlayout=2:
  0 or 1`, `FAILED: the server's renderer could not start: ...`, server exit code 5 at 0.8 s; D119 report
  `20261120-084620` (stage handshake, code boot-call, the server's reason), the patch's popup (Visual Checks
  vc-20261120-085400-workstation-866b, the watcher's capture), the game ended, no grey map. Closed by the claim's owner
  with Close after the game had ended (COMMON 29).
- **Observed, not this extra's:** 200 `remote: LOUD: stale Unit instance ... Unit.GetTransportUnit / GetPlot` lines in
  server.log, the same count in both arms (the Lua side's, present with the option off).
- **Restore [L, 08:54-09:01].** `lay.py restore` (every backed-up file `equal` by SHA-256; set-proxy --original), the XML by
  hash, the user `VP64` folder that held an earlier ticket's reports put back, `frontend.py restore`, `provision.py verify
  c5h-b --quick` ok (the verify inside lay.py's restore said rc 1 while that folder was moved out; rerun ok); the arms'
  `stats.db` moved out of the instance's cache (it had none). Released 09:01.
- **Offline reruns on the merged head [C, 2026-11-20 09:03-09:57, w7-4934 with main 7cb3e57f8]:** run_all render-host
  163 passed + 1 failed (`test_resize_request`: "fake_consumer did not open the texture" under load; alone three times
  after the suite: 3/3 passed), forest-scene 3/3, scenebundle-py 21/21; `scenes.sh`: test_roads_scenes 5/5 and rule A
  **16 of 16 library bundles 0:0 with no `roadlayout:` line** (FixRoadLayout at its default 0). Before main's FrameEye fix
  (55fe87d38) render-host, forest-scene and scenebundle-py could not build on any branch with 0598's line (main's break,
  not this extra's).
- The E1 arms' 22 per-turn pictures (acceptance.py's own wording called them acceptance pictures) are relabelled
  DIAGNOSTIC in Visual Checks (`--issue 4934`).

### X3.9 E8: what FixRoadLayout costs, and where (ticket 4934, W7, 2026-11-20) [indication only; PERFORMANCE.md: no claim]

**What was measured, with what.** (a) Offline: the player `sceneshot` of this branch (`--option FixRoadLayout=1`,
`--dumped --compare --no-pictures`) on the library's huge bundle, five plays one after another through `quietlock.py run`;
the producer's own `roadlayout:` lines (each step times itself with `steady_clock`). The player runs the producer NOT
threaded (every step on the player's one thread). (b) Live: the E1 arms of X3.8 (one run per arm, 10 autoplay turns,
the huge save at T350, windowed, c5h-b), the server's render.log 1 s lines (`terrain 1s` gpu_ms / cpu_ms, `host 1s`
submit_ms = Scene::draw to the sink's end) and the producer's lines, read by `render/evidence/0454/4934/w7_frames.py`;
turn times = acceptance.py's `turn.autoplay_wall_s` per turn. **Workstation, not a quiet machine, indication only**
(COMMON 23, D106): no quiet lock, 3-6 other teams' heavy jobs registered during each arm (quietlock.py check at the arm
starts), one run per arm (grade C of PERFORMANCE.md 2.6), statistics logging on in both arms (D35 pragmas).

**Each cost, its thread and when it runs [C, `srv_extra_roads.cpp`, `srv_render_scene.cpp` roadsDecalPoll; L numbers]:**

| Step | Thread (server.exe) | Runs | Live huge T350-360, n / median / p95 / max ms |
|---|---|---|---|
| production (`roadsx::produce`: network + layout of the whole map) | producer's worker | once per change of a revealed plot's route band (and once per load) | 52 / 28.7 / 46.1 / 47.7 |
| footprint (`RoadFootprint::build`, our pieces' cut cells) | producer's worker, right after the production | with each production whose footprint differs | 51 / 17.6 / 34.1 / 34.3 |
| clear mask (`StockRouteClear::build`, the EXE's route cells on bare plots) | producer's worker | once per new tap set (decal generation) and load | 112 / 164.3 / 210.6 / 239.2 |
| compose (`composeRoadSet`: the tap's route curves out, ours in) | producer's worker since 4934 W1 (2026-12-01, X3.9a); the render thread's polls queue it (about 13 µs), wait (about 7 µs each) and take the set (about 0.1 ms) [L offline]. *Was: **render thread**, in the poll between frames (`roadsDecalPoll`, `decalPoll`); the live numbers to the right were taken then.* | once per (tap set, road version); cached otherwise | 163 / 24.2 / 32.3 / 34.5 (before W1) |
| per frame | render thread | every frame | a pointer compare (the compose cache); no per-frame road work |

Offline, the same four steps on the library's huge bundle (HUGE_0350 214920: 784 route plots -> 953 decals, 1,376 route
curves, the final tap set 17,743 decals), five plays 09:52-09:56, one of each step per play, all on the player's one
thread, median (min - max, sd): production 23.9 ms (16.1 - 29.1, 5.3), footprint 17.1 (12.4 - 25.3, 6.3), clear mask
123.2 (85.5 - 144.5, 24.7), compose 12.2 (11.4 - 18.2, 3.4). Each play exit 10 (the frames differ from the recording,
E9's expected result), 7 `roadlayout:` lines and its totals line. W6's single play (X3.7: 29.1 / 25.2 / 143.6 / 14.2)
lies inside these ranges. The live compose (median 24.2 ms) is about twice the offline one on similar tap sets: the
live render thread shares the machine with the game and the other teams' jobs [I: not separated].

**Frame and turn, on against off (one run each, live):** frame GPU time median 0.246 / 0.234 ms (p95 2.70 / 1.27,
mean weighted by frames 0.446 / 0.326); scene CPU 0.913 / 0.921 ms; submission median 4.70 / 4.68 ms (max 266.6 /
66.7); frames drawn per second, median of 288 / 282 seconds, 53 / 55; seconds per autoplay turn, sum of 10 turns 261.2 /
258.8 s (median 24.6 / 23.0, mean 26.1 / 25.9); server private bytes after turn 360: 2,047 / 1,990 MB.

**Why the numbers are what they are [I from the code and the counts].** Production and footprint scale with the
revealed route plots (784 -> 1,044 over the run, every whole-map re-lay), and they ran 52 times because autoplay's
observer reveals new route plots every turn; a human player's view changes far less often. The clear mask is the largest
step (rasterising 1,376 route-curve records against the cut grid of 4,096 x 2,688 cells) and runs per tap set, which the
EXE republishes whenever its decals change (112 times in ten AI turns); it is off the render thread. The compose is the
one step on the render thread: about 24 ms each time a tap set or our roads change, which in a turn with many changes is
one or two late frames per change; the submission's max (266.6 against 66.7 ms) and the GPU p95 point the same way but
one busy-machine run cannot separate them from the other teams' load. The turn-time difference (+0.9 %) is far inside
the workstation's 5-15 % spread: no turn cost is shown and none is expected (the producer reads the feed only; E1 shows
the game unchanged). The ~57 MB of private bytes is in line with the producer's copies (the decal set of ~300k vertices
twice: ours and the composed set, the footprint and clear-mask bit grids) [I: not itemised].

**How often the compose runs in play (lead #8097 point 3, MC #8097) [L counts, C triggers, I for a human player].** From
the on arm's render.log alone (every `roadlayout:` line is also in server.log; `w7_frames.py` read both and doubled the
counts first given here, corrected above), per turn window = from the turn's first sighting to the next one
(acceptance.py's per-turn.csv; `C:/c5-64bit-work/0454/4934/w7/compose_turns.py`, scratch):

| Window | tap sets | productions | composes (after a tap set / after a production) | route plots revealed |
|---|---|---|---|---|
| the load (before T350) | 4 | 3 | 6 (3 / 3) | 784 |
| T350 (autoplay armed) | 10 | 8 | 18 (10 / 8) | 845 -> 1,019 |
| T351 - T358, per turn | 8 - 15 (median 11) | 2 - 7 (median 4) | 12 - 19 (median 15) | +1 to +5 a turn |
| T359 (autoplay ends) | 10 | 7 | 17 (10 / 7) | 825 - 1,044 |
| in all | 112 | 52 | 163 (111 / 52) | 784 -> 1,044 |

So in the steady turns about 15 composes a turn (0.6-0.8 a second of a 20-25 s AI turn), each about 24 ms on the render
thread. **Triggers [C, `RoadLayoutProducer::composeDecals` and `Scene::roadsDecalPoll` / `decalPoll`]:** (1) a new tap set,
111 of 163: the EXE republishes its whole decal set whenever any decal in it changes (an improvement, a route, a farm, a
pillage, anywhere in the revealed area), and the composed set depends on the tap set, so every republish is composed
again even when our roads did not change; (2) a production, 52 of 163: a revealed plot's route band changed (a road or
railroad built, removed, pillaged or repaired, a trade route on or off) or the revealed set grew. The two jumps in the
route plots (T350's arming, where `Game.SetAIAutoPlay` makes the observer follow a player's view, and T359's end, when
the view goes back) are autoplay's, not a player's [I: matches 4676's note in clientarm.py on the observer's visibility;
not separated in the log]. **What a normal player sees [I]:** no observer jumps; productions only when a route band
changes in their revealed area (their own workers, the AIs' roads in sight, pillage in a war), a few a turn late in a
game; tap-set republishes on the same events plus every other decal change in sight, so on a huge late game probably
several a turn, mostly during the AI turn while the player watches the map. Each is one 24 ms render-thread stall: at 60
fps one or two frames late, a visible hitch if the camera moves at that moment.

**Can the compose move to the worker? [C for the code read; I for the effort.]** `composeRoadSet`
(`render/src/extras/roads.cpp`) is CPU only: it checks the road decals, copies the tap's decals except its route curves,
appends ours with their vertices and maps texture names into one `decal::DecalSet`; no D3D11 call, no device or context
(it also builds a `std::string` per road decal for its error text before any check fails, about a thousand allocations a
compose: a cheap saving). `Scene::composedDecals` then runs the farm's and the forest's composes (render thread, also CPU)
and `ResidencySource::setDecals` resolves texture names against the install and swaps the set in use (CPU). The D3D11 work a change causes is later and stays where it is: the residency's re-bake of the changed rectangles'
tiles (render targets, draws and copies on the device context [I: the bake pipeline's thread not re-read here]),
driven by `takeDecalChanges`. The
DecalSet is immutable once published (`shared_ptr<const ...>`), so the worker can own a compose. **Sketch:** a third job
kind on the producer's worker, beside the production and the clear mask, which already run once per tap set: a
`ComposeJob {tap shared_ptr, road decals version}` queued in `composeDecals` when (tap, version) differs from the cache;
the worker runs `composeRoadSet` and posts the set; `composeDecals` returns the newest finished set (the previous one until
then: one or two frames with the previous tap set's decals, as with any tap set read late) and `roadsDecalPoll` hands it
to the residency when it arrives; a result whose tap generation or road version is stale is dropped; the unthreaded path
(the player, tests) stays as it is. What stays on the render thread: the poll, the farm and forest composes (unless they
move the same way), `setDecals`, and the re-bakes. **Effort [I]:** about 3-5 h with tests (threaded and unthreaded give the
same set, stale results dropped, the cache kept), rule A unchanged (the player is unthreaded), one live smoke.

**Open (written into ticket 4934):** the quiet-machine E8 is owed before the default can ever be proposed as 1. It needs
a testbed job on oldpc that runs the product path with the flag on and off (interleaved, >= 6 runs per arm),
which does not exist yet; nothing was submitted to any testbed. Cheap improvements if E8 asks: compose only the changed
decals or move the compose to the worker (the render thread would then only swap a pointer), and re-lay a cluster
instead of the whole map (X3.4). *Correction 2026-12-01 (W1): the compose now runs on the worker (X3.9a); the "about 24
ms render-thread stall" per compose above describes the build before W1. The quiet-machine E8 was run on oldpc with the
compose on the worker (X3.9a, 12 jobs ABBA): no measurable cost of RoadLayout 1.*

### X3.9a The compose on the producer's worker (ticket 4934, W1, 2026-12-01)

**Why the sketch above changed [C, `srv_residency_source.cpp` decalChanges / decalTileBaked; agreed with lead-0454
2026-12-01].** The residency bakes a raised tile with whatever set is in force *when it bakes it*, and the tap's
changes are raised right after `setDecals` (Scene::decalPoll; the roads' and the farm's the same way). Before W1 the
roads' compose ran inside `setDecals(composedDecals(cur))`, so every raise met the set it belongs to. With the compose
on the worker and "the newest finished set until then", the tap's change rectangles (and a production's, and the first
production's tap route curves) would be raised while the previous composed set is in force: a tile baked in that window
keeps the old picture until some later change raises it again. That is not "one or two frames late" but a stale tile
for an unbounded time. So the scene holds what must bake with the new set until the compose is in.

**As built.**
- `SceneRoads::composeReady(tap)` (srv_extras.h; default true) and the guard `RoadsHoldTap(roads, cur)`. Threaded, the
  producer answers false while the compose of (this tap set, the road decals in force) is queued or running, and queues
  it when needed. Unthreaded (the player, the tests), before the first production and for a null tap it is always true.
- `RoadLayoutProducer`: a third job kind on the worker, `ComposeJob {tap shared_ptr, road decals shared_ptr, version,
  load}`. The road decals in force are now a `shared_ptr<const RoadDecals>` (moved in from the production, never
  copied). The worker takes the compose before a production or a clear mask, because only the compose holds the scene.
  `refresh()` takes the result. A result whose tap set, road version or load is no longer the one asked for is dropped
  (`composeStale`). A failed compose is LOUD and answered with the tap's set as it is, as on the render thread, and
  cached for that pair, so the scene goes on. `composeDecals` hands back the newest finished set (or the tap's set when
  this load has none yet) and queues the pair.
- The bound (lead-0454's condition): `SceneRoadsOptions::composeHoldMs`, 500 ms by default. When a hold lasts that long,
  `composeReady` composes on the calling thread (one LOUD line: generation, road version, ms, polls) and answers true.
  Why 500: the worst wait seen is a clear mask in progress (239 ms max live, X3.9) plus the compose (35 ms max live).
- `Scene::decalPoll`: a new tap set that the roads hold is not handed to the residency (`m_decalRoadsHeld`), and its
  changes stay in the reader's queue (bounded: past 256 generations they collapse into one change of every tile, as
  before). `Scene::roadsDecalPoll` returns before `takeDecalChanges` while the hold lasts. When the compose arrives it
  hands the residency the new set and then the road changes, and decalPoll drains the tap's changes on the next poll.
- Counters (the producer's totals line and its lines): `compose_jobs`, `compose_taken`, `compose_stale`,
  `compose_fallbacks`, `holds`, `hold_polls_max`, `hold_polls_sum`, `hold_ms_max`. The arrival line ends with "; the
  changes held N polls, X ms" (polls = `refresh()` calls, one per loop iteration).
- The cheap saving named in X3.9: `composeRoadSet` builds its error text only when a check fails (it was one
  `std::string` per road decal per compose).
- The farm's and the forest's composes, `setDecals` and the re-bakes stay on the render thread (out of scope).

**Method of the before/after numbers [offline, workstation, indication only (COMMON 23, D106): busy machine, no quiet
lock].** `server/evidence/0454/4934/composebench.cpp` (built by `build_bench.py` with run_extras_test's toolchain,
clang-cl /O2). The calling thread stands for the render thread. It loads the library bundle's decal tap image (C: copy:
HUGE_0350 `load0003.dtap`, 17,701 decals, 788,385 vertices; TINY_0009 `load0003.dtap`) and the route bands of the same
bundle (`render/evidence/0454/4933/plotsbin.py`: huge 784 route plots, Tiny 1). It restores them into a
`RoadLayoutProducer` (`restoreSpanInput`: no plot table, so no clear mask) and lets it lay out the roads (huge: 953 road
decals, 280,440 vertices). Then it hands the producer 3 warm-up + 30 timed fresh copies of the tap set (a new pointer and
generation each, so the cache never hits) and times, on the calling thread: BEFORE (this branch before the change,
`--mode unthreaded` and `threaded`, which ran the same inline compose) `compose_ms` = one `composeDecals(tap)`. AFTER,
threaded: `queue_ms` = `composeReady` + `composeDecals` of the poll that finds the pair not ready; `take_ms` =
`refresh` + `composeReady` + `composeDecals` of the poll that takes the result; `worker_ms` = the wait between them (the
worker's compose and hand-over, not the render thread's cost). `inner_ms` = the producer's own `composeRoadSet` time.
`run_bench.sh` interleaves the arms (huge unthreaded, huge threaded, Tiny unthreaded, Tiny threaded) over 3 reps, one
process each. `bench_stats.py` pools every timed iteration per arm (n = 90) and checks that the composed set's hash is
the same in every run and mode. The live part of X3.9 (the render thread inside server.exe) is the live smoke's.

**BEFORE [L offline, 2026-12-01 02:23-02:25, branch w1-4934 = team head 82a3ee289 plus the bench (committed as 6a7785fb6), 5 other teams' heavy jobs
registered (quietlock check): two release takes' long games with a game instance, two scene-bundle test builds]:**
`server/evidence/0454/4934/before_stats.txt`.

| Bundle | Arm | n | median ms | p95 | sd | min - max | run medians |
|---|---|---|---|---|---|---|---|
| HUGE_0350 | `compose_ms` unthreaded | 90 | 12.62 | 16.00 | 1.72 | 11.63 - 21.67 | 12.93, 12.87, 12.40 |
| HUGE_0350 | `compose_ms` threaded (inline then) | 90 | 12.68 | 20.71 | 3.57 | 11.66 - 22.12 | 13.01, 19.26, 12.25 |
| HUGE_0350 | `inner_ms` (composeRoadSet alone) | 90 + 90 | 11.49 / 11.54 | 14.62 / 18.89 | | | |
| TINY_0009 | `compose_ms` unthreaded / threaded | 90 / 90 | 0.309 / 0.318 | 0.443 / 0.385 | 0.047 / 0.029 | 0.267 - 0.510 | |

About 1.1 ms of each huge call lies outside `composeRoadSet` [I: freeing the previous cached set (17k decals, 1.07 M
vertices) when the cache is replaced, the log line and the shared_ptr]. Composed-set hashes equal in every run and both
modes (huge 9fa20838bd78a870, Tiny d5bf3e3958dc5dc2).

**AFTER [L offline, 2026-12-01 02:50-02:51, the code committed as 6380b4a78, 5 other teams' heavy jobs registered: two game
instances of a release take, a third team's game instance, run_all's offline-equals-live, an x64 DLL build]:**
`server/evidence/0454/4934/after_stats.txt`. The same bench with the threaded arm polling as the scene does
(`refresh` + `composeReady` about every 0.2 ms of sleep, which Windows rounds up to its timer granularity).

| Bundle | Arm (calling thread) | n | median ms | p95 | sd | min - max | run medians |
|---|---|---|---|---|---|---|---|
| HUGE_0350 | `queue_ms`: the poll that queues (pair not ready) | 90 | 0.0130 | 0.0228 | 0.0066 | 0.0069 - 0.0509 | 0.0114, 0.0129, 0.0154 |
| HUGE_0350 | `poll_ms`: a poll that waits | 62 (3 runs) | 0.0071 - 0.0079 (run medians) | 0.010 - 0.031 | | 0.0034 - 0.0314 | |
| HUGE_0350 | `take_ms`: the poll that takes the set | 90 | 0.102 | 0.179 | 0.051 | 0.063 - 0.477 | 0.103, 0.103, 0.097 |
| HUGE_0350 | `compose_ms` unthreaded (the player's path, same run) | 90 | 16.31 | 25.38 | 3.75 | 12.45 - 31.89 | 15.95, 16.88, 16.43 |
| HUGE_0350 | `inner_ms` on the worker / unthreaded | 90 / 90 | 14.54 / 14.56 | 22.36 / 22.71 | | | |
| HUGE_0350 | `worker_ms`: queue to taking poll | 90 | 26.9 | 31.8 | 7.2 | 12.7 - 32.9 | |
| TINY_0009 | `queue_ms` / `take_ms` | 90 / 90 | 0.0077 / 0.104 | 0.0116 / 0.156 | | | |
| TINY_0009 | `compose_ms` unthreaded | 90 | 0.367 | 0.624 | 0.115 | 0.280 - 0.823 | |

Composed-set hashes again 9fa20838bd78a870 (huge) and d5bf3e3958dc5dc2 (Tiny) in every run and both modes: the
threaded set is byte for byte the unthreaded one, and the BEFORE one.

**Why the numbers moved [C for the code paths, L for the sizes].** On the calling thread the huge compose (median
12.6 ms BEFORE, 16.3 ms in the busier AFTER run's unthreaded arm) becomes three small steps:
- The poll that queues: about 13 µs (two `shared_ptr` copies into a `ComposeJob`, a mutex and a notify).
- The polls that wait: about 7 µs (pointer compares).
- The poll that takes the set: about 0.10 ms median, 0.18 ms p95 (the result moved out under the mutex, the log line
  formatted, the cache's pointers swapped).
The `composeRoadSet` work itself (14.5 ms here, the same on either thread) moved to the worker. The first AFTER run
(02:46-02:47, the code of c88c9daa7, without the change committed in 6380b4a78) took 1.26 ms median at the taking poll (huge, n = 90, p95 1.96; its folder was replaced by the rerun, the numbers are
from its bench_stats output): the old cached composed set (17.7k decals,
1.07 M vertices, about 8.5 MB of vertices) was freed there when the cache was replaced. It now goes to the worker in
`m_retire` and is let go after the compose. The same ~1.1 ms was inside the BEFORE call (compose_ms 12.6 against
inner_ms 11.5). `worker_ms` (27 ms) is not render-thread time: the compose plus the wait for the next poll, which the
bench's 0.2 ms sleep rounds up to about 13-15 ms (Tiny's 14.4 ms is that granularity alone). In server.exe the next poll
is the next loop iteration. The machine was busy in both runs (`inner_ms` 11.5 BEFORE, 14.5 AFTER for the same work):
indication only, PERFORMANCE.md grade C. The claim rests on the step's nature (the compose no longer runs on the
calling thread), not on these medians.

**What still runs on the render thread at a compose [C]:** the residency's `setDecals` of the new set (names resolved
and checked, a copy of the set when a farm reference is resolved), the farm's and the forest's composes over it, and
the re-bakes the changes raise. In server.exe the residency, the farm and the forest hold their own references, so
the previous set is freed on the render thread wherever its last owner lets it go [I: not measured live]. Not part of
this ticket. The live share and the hold's polls per compose come from the live smoke (open).

**Tests and builders [C, 2026-12-01, w1-4934 @75d9f039f; the workstation busy].**
- `run_extras_test.py`, plain and ASan: test_extras 176, test_roads_producer 622, no ASan report. The new checks:
  - threaded and unthreaded give byte-equal sets on three tap sets;
  - the cache is kept and an older set is not taken for the new one;
  - a stale tap set is dropped, and so is a result composed with the old roads while a production ran;
  - a hold bound of 0 falls back on the calling thread with the same set (LOUD), and the default bound does not;
  - a compose that fails on the worker is LOUD, hands on the tap's set and is not composed again;
  - 20 shutdowns with a compose queued or running end cleanly;
  - over a real `DecalTapReader`, the guard holds and then drains: normally, after a failed compose, after a stale
    result, and with the reader's queue at its 256-generation bound (300 sets held: 44 changes, the first "every tile").
- Every builder of the changed files (`tools/exebuild/compiled_by.py`), each exit 0:
  - run_all's 10 library-free suites: render-host 313, cut-tap 1, decal-tap 13, fow-scene 3, overlay-scene 3,
    shadow-ice-scene 6, water-scene 29, forest-scene 3, scenebundle-programs 4, scenebundle-py 42;
  - test_farmfields_build (18 cases pass), build_units_tests (113/113), build_units_extras_tests (14/14),
    build_unitfeed, build_sceneshot;
  - build_server release;
  - render/build.py: all 450 targets built, ctest `c5r_extras_roads` passed.
  - Scripts: `C:/c5-64bit-work/0454/w1/builders.sh` and `unit_tests.sh` (scratch); logs in `C:/c5-64bit-work/0454/w1/b/`.
- **Rule A [L offline, 2026-12-01 04:04-04:37, MC-B's slot #25310, w1-4934 @75d9f039f's player]:**
  `server/evidence/0454/4934/rulea_w1.sh` on the checked C: library copy (17 bundles, scenelib check OK) with the
  mods548-vt asset root and the pure_vp 4390913 install. `run_all --only offline-equals-live`: 18 passed, 0 failed,
  0 skipped (772 s). `test_roads_scenes.py`: 18 passed (944 s; E2 off byte-equal, E9 on lays out and differs, the
  refusals). Unchanged, as expected: the player is unthreaded, so `composeReady` is always true there.
- **Live smoke on the product path [L, 2026-12-01 04:38-04:45, c5h-55-c (mods55, EXE build 26577625, the instance's DLL
  fd2fc01f), MC-B's GO #25344].** `server/evidence/0454/4934/live_w1.sh` check / prep / arm / end. Layout: this branch's
  server.exe, proxy and composite (`live_w1.sh build` from the source copy of 75d9f039f on a copy of the x64 pin
  126d6de1a). One Tiny arm: a copy of REL55-TINY_0008 autoplayed 8 -> 18 by `acceptance.py` (240 s), `[Extras]
  RoadLayout = 1`, `EnableVisualAdditions = 1`. From render.log (`live_w1.py lines`, w7_frames.py):
  - 24 composes, all on the worker, 0 on the render thread; 4 productions, 22 clear masks.
  - Every compose held the changes 2 polls. The hold lasted 5.1 ms at the median and 213.5 ms at most. The 213.5 ms
    hold spans two productions 0.1 s apart (each a new road version, so a new compose) while the server's loop idled
    at about 100 ms a poll with no frame to draw; the compose itself took 0.6 ms.
  - 0 fallbacks, 0 LOUD roadlayout lines, no dialog box.
  - 106 seconds drawn, 112.5 fps median, submission median 1.27 ms, max 20.9 ms.
  - End: lay.py restore ok, saves restored by hash, provision verify 0, the DLL back on fd2fc01f.
  - The instance held a leftover user `VP64` folder (6 failure reports of 11-28/29 runs). It was moved aside for the run
    and put back unchanged afterwards.
  - Folders: `F:/c5-64bit-work/0454/w1/live2/arm/` (render.log, lines.txt, frames.txt, the acceptance pictures,
    DIAGNOSTIC, not committed).
- **The quiet E8 on oldpc [L, 2026-12-01 04:11-05:28, MC-B's GO #25320; PERFORMANCE.md: quiet testbed, interleaved
  ABBA, n = 6 per arm].** `series_e8w1.sh` with `job_e8w1.py` (job_0959's quiet headed job: a fresh load of
  VP55-HUGE_0350-B on tb1-55, VP 5.5, EXE build 26577625, visible window, VSync off, uncapped; the view at rest 60 s with
  the EXE's Lua frame hook; one AI turn timed). Arms: `[Extras] RoadLayout` 0 or 1, `EnableVisualAdditions = 1` in both.
  Ship (`mkship_e8w1.sh`): the 0.1b6 release's x64 DLL, libraries, purity.tsv and composite ini (checked by SHA-256
  against its build record) with this branch's server.exe, proxy and composite (head 75d9f039f, pin 126d6de1a). Table by
  `an_e8w1.py` (`server/evidence/0454/4934/e8_oldpc.txt`). The AI-turn columns are read from the server's render.log
  1 s lines from the select window's end for the turn's seconds + 2 s. Every job was quiet and alone, with foreign
  cores of about 0.18 (the testbed's own Python and Defender).
  - The first submit stopped at prep: tb1-55 held a leftover `VP64/reports/20261130-051442` of another run. A granted
    `product_path.py --phase clean` job moved it into its own out/ (kept in
    `F:/c5-64bit-work/0454/w1/e8/clean-20261201-040921-18f9`), and the series restarted.

| Measure (n = 6 per arm) | R0 median / mean [t95] / sd | R1 median / mean [t95] / sd | R1 - R0 (Welch, 95 %) |
|---|---|---|---|
| idle fps (EXE frame hook) | 146.3 / 145.4 [6.4] / 6.1 | 144.0 / 144.3 [1.7] / 1.6 | -1.1 +- 6.6 |
| idle longest frame, ms | 15.0 / 15.2 [2.4] / 2.3 | 14.5 / 16.2 [4.0] / 3.8 | +1.0 +- 4.2 |
| AI turn, s | 20.00 / 19.96 [0.88] / 0.84 | 19.72 / 19.75 [0.33] / 0.32 | -0.21 +- 0.90 |
| server frames drawn per s in the AI turn (median) | 134.8 / 133.8 [4.9] | 132.3 / 132.2 [3.0] | -1.6 +- 5.1 |
| server submission, longest frame in the AI turn, ms | 11.23 / 11.77 [1.31] / 1.25 | 10.70 / 10.94 [0.99] / 0.95 | -0.84 +- 1.45 |
| server submission, median of the per-second max in the AI turn, ms | 6.74 / 6.76 [0.36] | 6.60 / 6.64 [0.21] | -0.12 +- 0.37 |
| GPU, longest frame in the AI turn, ms | 0.61 / 0.60 | 0.62 / 0.63 | +0.03 +- 0.07 |
| composes a run (in the AI turn) | 0 | 12 / 11.7 (8.5 / 8.3) | |
| longest hold a run, ms (polls) | - | 41.7 median, 147.3 max (5.5 polls mean of the max) | |
| LOUD roadlayout lines, fallbacks | 0, 0 | 0, 0 | |

  **What it shows.** With the compose on the worker, RoadLayout 1 costs nothing measurable on the quiet machine.
  - Every R1 - R0 interval contains 0.
  - The submission's longest frame in the AI turn is no higher with the extra on: 10.9 against 11.8 ms. Before W1 a
    compose cost the render thread 24 ms median on the busy workstation (X3.9), which would have shown here as a
    longest frame of at least that.
  - The AI turn's length does not move: the producer reads the feed only.
  - A hold costs no frame. The render thread goes on drawing with the set in force; only the changed tiles show their
    change a few polls later.
  - The holds are usually the compose plus one or two polls (11-20 ms). They are longer when the worker is in a clear
    mask, which runs 85-240 ms and is not interrupted: 101 ms at 04:29:32 in job 20261201-042410-e064, where tap set 5
    waited for tap set 4's clear mask (123.9 ms). The longest, 147.3 ms, is the load's first compose.
  - The 500 ms bound was never reached.
  - [I] If those holds ever matter, a clear mask that yields to a queued compose, or a second worker, would cut them;
    nothing asks for it now.

### X3.10 All connections, part 1: the generator and the offline previews (ticket 4940, 2026-11-22)

The owner's request D215 (a third road layout where every link between neighbouring road plots is drawn, as in Civilization
III, laid out by variant (e)'s rules); part 1 on the owner's word of 2026-11-21 about 23:50 [reworded for privacy] (limited to generating about 10
previews in the render harness); the option key, the producer and the live checks after the first beta. Design:
`docs/extras/roads.md` 4e. Code: `Connect::All` in `buildNetwork`, `LayoutOptions::junction` (`Through`, `Cross`,
`Ring`, `Rosette`) in `layOut`, `c5r_roadgen --connect --junction` (branch `task-4940-road-grid-civ3`).

**The networks [C, `c5r_roadgen`, 2026-11-22 00:03, render build of this branch, style line fillet 22 merge 22]:**

| Scene | route plots | edges, tidy (e) | edges, all connections | plots with 4-6 links (not a city) | decals (e) / cross / ring / rosette |
|---|---|---|---|---|---|
| huge (`C5H-0301-HUGE_0350_20261119-140930_workstation`, cities from 4930's plots dump) | 784 | 764 of 1,109 (345 cut by the ring rule) | 1,109 | 205 (134 with 4, 57 with 5, 14 with 6) | 1,025 / 1,506 / 2,018 / 1,813 |
| tiny design (4933's hand-placed network, `tinyplots.py`) | 41 | 38 of 57 | 57 | 6 | 51 / 79 / 92 / 86 |
| dense (`denseplots.py`: every land plot of x 36-48, y 7-17 on the Tiny bundle a route, a railroad along row 12, two cities) | 118 | 120 of 290 | 290 | 96 (56 with 6) | 162 / 330 / 658 / 562 |

Every treatment on every scene: 0 crossings between plots, 0 loose ends, 0 abrupt ends, the largest turn between
centre-line steps 12.4 degrees (as (e)). Straight share of the centre lines on huge: (e) 0.818, cross 0.872, ring 0.730,
rosette 0.667; the checker's "curves longer than 40" counts each ring once (205 on huge: a ring is 56.5 iso samples
round), the other treatments 0.

**Variant (e) unchanged [C]:** with the defaults the generator's output did not move: the (e) images this branch writes
for the huge and the tiny scene are byte-identical to 4933's `line_wide_merge.dtap` (`cmp`, 2026-11-22), and so is the
stock image; the previews therefore reuse 4933's stock and (e) pictures of those cases (same bundle, camera, sceneshot
build).

**Cost [L indication only, workstation, not under the quiet lock, sceneshot of another job possibly on the GPU;
PERFORMANCE.md: no claim]:** produce (network + layout) median of 9 on huge: (e) 16.95 ms, cross 23.9 ms, ring 21.8 ms,
rosette 25.8 ms. The decal count rises by 47 % (cross) to 97 % (ring) over (e) on huge; E8 against value 1 on the dense
scene is part 2's.

**Tests [C, 2026-11-22]:** `render/tests/extras/roads_test.cpp` 22 tests (16 before), all pass: every candidate kept
under all connections (triangle, disc, six random maps plain and wrapped: each edge bit equals "both plots are routes";
the tidy network a subset), the centre plot of a radius-3 disc per treatment (decals 5 / 3 / 7 / 6; the cross passes
through the centre, the rosette stays more than 4 iso samples off it, the ring's nearest point is its radius; a city
stays a six-spoke hub), no change below `junctionMin` (and a three-link plot under `junctionMin` 3), random maps clean
(0 crossings, overshoots, abrupt ends) and deterministic for every treatment, the option checks.

**Other suites [C, 2026-11-22]:** the render suite (`render/build.py --config Release --test`) 108/108, 0 skipped;
`server/tests/extras/run_extras_test.py` test_extras 83, test_roads_producer 121 (as 4934's), the injected failure fails;
`build_sceneshot.py` and `server/build_server.py --config release --no-proxy` link (the callers of `roads.h`, runbook
2.10's `server/src/extras/*.cpp` row).

**Pictures [L offline, DIAGNOSTIC, 2026-11-22 00:05-00:34]:** Visual Checks `--issue 4940`, ten sheets:
dense vc-20261122-003404-workstation-1840, dense_wide -003406-workstation-b6e0, tiny_design -003409-workstation-fc48,
huge rc01 -003430-workstation-59ef, rc03 -003441-workstation-8588, rc08 -003442-workstation-fff1, rc11
-003444-workstation-0826, rc13 -003446-workstation-ddcb, rc14 -003447-workstation-356c, rc15 -003458-workstation-0181.
On rc01 the three treatments give the same picture (no plot with four or more links in view; the difference to (e) is
the loop's cut link drawn again). By eye [L]: on rc14 the junction west of the city shows the three treatments clearly
(lines crossing in a point; a roundabout; curved corners round an empty centre); the dense scene reads as Civilization
III's lattice under cross. Tool: `render/evidence/0454/4940/shots.sh` (runs
`previews.py` per scene through `quietlock.py run`; a huge shot about 0.8-2.5 min, a Tiny one about 40 s); sheets in `F:/c5-64bit-work/4940/previews/` (never in git):
per case stock, (e), cross, ring, rosette and a legend. Cases: huge rc01, rc03 (loops), rc08 (kink), rc11, rc13
(crossings), rc14 (the hairpin of round 2), rc15 (node) from 4933's second candidate set; the tiny design; the dense
scene close and wide. A centre-line diagram of the dense scene (`linesdiagram.py`): cross reads as a triangular lattice
of straight lines, ring as a lattice of small roundabouts, rosette as rounded triangles with the plot centres left empty.

### X3.11 All connections with jitter, part 1b (ticket 4940, 2026-11-22)

The owner, 2026-11-22 about 00:40, after X3.10's sheets [reworded for privacy]: wanted slightly more jitter in the lines, closer to the original screenshot. Design:
`docs/extras/roads.md` 4f (`LayoutOptions::lineJitter`, `c5r_roadgen --jitter N`, 0 .. 7 iso samples; branch
`task-4940-road-jitter`).

**The checks per amount [C, `c5r_roadgen`, 2026-11-22 00:44-00:46, style line fillet 22 merge 22, all connections]:**

| Jitter (iso samples) | huge: crossings / loose ends / largest turn per step (cross; rosette) | dense: the same |
|---|---|---|
| 0 | 0 / 0 / 12.4; 12.4 | 0 / 0 / 12.4; 12.4 |
| 3 | 0 / 0 / 6.6; 7.0 | 0 / 0 / 6.6; 7.0 |
| 5 | 0 / 0 / 6.8; 7.6 | 0 / 0 / 6.9; 7.6 |
| 7 | 0 / 0 / 7.2; 8.3 | (tiny: 0 / 0 / 7.4; 7.4) |
| 8 (refused now) | 1 / 0 / 7.4; 8.6 | 0 / 0 / 7.4; 8.5 |

0 abrupt ends everywhere; the ring's largest turn is 7.5 (its own 48-point circle). The largest turn falls with the
jitter on because short curves then get 32 points instead of 16 (16 keeps jitter 0 byte for byte). Before the two fixes
of roads.md 4f (merges ending on the bent line, the cross rounded through its centre) the same sweep on huge gave 55-61
crossings and 4-36 loose ends at jitter 3-12, and the largest turn rose to 13-20 degrees: those are the first build's
numbers, replaced. **Jitter 0 is byte for byte part 1:** the images of cross, ring, rosette and (e) on huge and dense
rebuilt with this branch equal X3.10's (`cmp`).

**Tests [C, 2026-11-22]:** `roads_test` 25/25 (3 new: jitter 0 and an explicit 0 give the same bytes under both networks
and every treatment, a jitter moves them, style (c) ignores it; amounts 2, 3, 5, 6, 7 on four random maps (two wrapped,
one with a filled disc) for every treatment: 0 crossings, loose ends and abrupt ends, the turn per step no larger than
without jitter, every route plot drawn, deterministic; the jittered cross still meets in one point off the plot centre
within 7; lineJitter 8 and -1 refused).

**Pictures [L offline, DIAGNOSTIC]:** per case the cross at jitter 0 (X3.10's picture), 3 and 7, the ring and the
rosette at 5, and a legend (`render/evidence/0454/4940/shots.sh --part 1b`); sheets in
`F:/c5-64bit-work/4940/previews1b/` (never in git). Visual Checks `--issue 4940`, ten sheets [2026-11-22 00:47-01:15]:
dense vc-20261122-005121-workstation-3db0, dense_wide -005123-workstation-543d, tiny_design -005410-workstation-787b,
huge rc01 -011533-workstation-e194, rc03 -011534-workstation-5851, rc08 -011536-workstation-a3b8, rc11
-011537-workstation-25f1, rc13 -011539-workstation-2494, rc14 -011540-workstation-505f, rc15 -011541-workstation-ce59.
By eye [L]: at 3 the runs wobble just visibly, at 7 the dense lattice reads hand-drawn while every link stays joined;
the cross's lines still meet in one point.

**Other suites [C, 2026-11-22 00:53-01:01]:** render suite 108/108, 0 skipped; `run_extras_test.py` test_extras 83,
test_roads_producer 121; `build_sceneshot.py` and `server/build_server.py --config release --no-proxy` link.

### X3.12 Part 2: the options and the product path, offline (ticket 4940, 2026-11-22 20:50-)

Terms (MC-B, MC #10671/#10673/#10677/#10685): headless and offline only; the centre treatment and the jitter become
option values; default stock; ids 30 and 31 confirmed; RoadJunction and RoadJitter default 0 (a non-zero default is the
owner's pick from the sheets); `srv_render_scene.{h,cpp}` held by 0674, not edited. Design: `docs/extras/roads.md` 4g.

**The options [C, `options/tests/test_options.cpp`, 905 checks in both trees, 2026-11-22 21:05 and 21:22]:**
- Row 18 renamed `FixRoadLayout` -> `RoadLayout` (never shipped, MC #8258), range 0..2: 0 stock, 1 the tidy layout
  (variant (e), a bugfix), 2 all connections (a visual addition). MC #8261's "a category per value" needed a new member:
  `Def::valueCategory` (one entry per value, value 0 `kCatNone`; NULL on every other row) and `CategoryOf(d, v)`.
  `ExtraOf` takes the switch of the value's category: `RoadLayout = 2` with `EnableVisualAdditions = 0` is off
  (`kExtraCategoryOff`, decided by `EnableVisualAdditions`, value 0: stock, never 1); `EnableBugfixes = 0` does not touch
  value 2. The start-log line names the value: "RoadLayout: off: EnableVisualAdditions = 0 (default) switches off every
  visual addition (RoadLayout = 2 is one)".
- Rows 30 `RoadJunction` (0..3: 0 through, 1 cross, 2 ring, 3 rosette, the values of `c5r::extras::roads::Junction`) and
  31 `RoadJitter` (0..7, `LayoutOptions::lineJitter`): visual additions, default 0, no `needsKey`. Why no `needsKey`
  [C, `tools/installer/options_schema.py`]: the installer's page puts an extra under the extra it needs only when that one
  is a checkbox ("would sit under RoadLayout, which is no checkbox"); they sit under `EnableVisualAdditions`, and the
  consumer reads them only while `RoadLayout = 2` is in effect.
- The table rules (`ExtrasRuleViolations`): a per-value row is exempt from the Fix prefix but may start with neither Fix,
  Enable nor Experiment, runs 0..N, has value 0 = `kCatNone`, every other value a bugfix or a visual addition, and its row
  category is its first non-zero value's (7 new broken-table cases, one control).
- The installer's page [C, `test_options_schema.py` 22/22 on the real table, 2026-11-22 21:22]: RoadLayout shows as a
  radio 0, 1, 2 under `EnableBugfixes` (captions "0 = as the game lays them out (default for now)", "1 = tidy", "2 = all
  connections"); RoadJunction and RoadJitter as radios under `EnableVisualAdditions`. Help text rule found: the extra's
  help must name exactly one category switch in the form "needs <Switch> = 1" (`NEEDS_RE`), so RoadLayout's value 2 says
  "used only while EnableVisualAdditions is 1" (no "needs"), and the two new rows use the house form "(also needs
  EnableVisualAdditions = 1)" (the schema test's switch swap replaces exactly that text).

**The product path [C]:** the scene (`srv_render_scene.cpp`, held) passes `render_roadlayout` on as "on" only, so the
whole choice goes through a process-wide slot, `srvextras::RoadLayoutChoiceSlot()` (header only, `srv_extras.h`: an
inline function's static, so a program without `server/src/extras/` needs no symbol). `ParseHostConfig`
(`srv_render_host.cpp`) fills it from `RoadLayout`/`RoadJunction`/`RoadJitter`'s effective values, or server.cfg's
`render_roadlayout` 0..2, `render_roadlayout_junction` 0..3, `render_roadlayout_jitter` 0..7; the recorder writes the
two shape keys only with layout 2 (a layout-1 bundle keeps the keys it had); `CheckBundle` refuses another value, or a
shape key without layout 2; sceneshot takes the bundle's keys or `--option RoadLayout/RoadJunction/RoadJitter`. The
producer reads the slot once, when made (`RoadStyleFor`: layout 1 = `ProductRoadStyle()`, layout 2 = the same with
`Connect::All`, the junction and `lineJitter`), and names it in its load line ("roadlayout: field of load ...; layout 2
(all connections), junction cross, jitter 3").

**Tests [C, 2026-11-22 21:15]:** `run_extras_test.py`: test_extras 136 (83 before; the choice's style for every junction
x jitter, the clamps, the ranges with six refusals, the text, the slot read once, a dense 8 x 8 production: tidy leaves
edges out, all connections none and more decals, the same choice twice the same decals), test_roads_producer 121.

**The product's layout offline [L offline, 2026-11-22 21:41-21:56, sceneshot built from this branch (release, F:),
`server/tests/extras/test_roads_scenes.py` 10/10 in 857 s; the C: library copy `C5H-0301-TINY_0009_20261119-123934` and
`C5H-0301-HUGE_0350_20261122-124422`; game copy `pure_vp` (4390913, Vibrant Textures), MODS of the asset root
`mods548-vt`]:** E2 equal to the recording at 1:1 with `RoadLayout=0` and with `RoadLayout=2` while
`EnableVisualAdditions` is 0 (no producer: stock, never 1), on both scenes; E9 with `RoadLayout=1` and with `RoadLayout=2,
EnableVisualAdditions=1, RoadJunction=1, RoadJitter=3`: the producer names its layout, the same route plots, all
connections leaves no edge out and draws more decals than the tidy layout on the huge save, the frames differ from the
recording (exit 10); `--option RoadLayout=3`, `RoadJunction=4`, `RoadJitter=8` and the old `FixRoadLayout=1` refused
(exit 2). The script: `C:/c5-64bit-work/4940-p2/scenes.sh` (scratch; the command is in the hand-back for the runbook).

**The installer's page from the built server.exe [C, 2026-11-22 21:35]:** `server.exe --write-options ...
--write-options-schema ...` of this branch's release build, read by `options_schema.build_page`: `RoadLayout = 0 (radio
0, 1, 2)` under `EnableBugfixes`; `RoadJunction = 0 (radio 0, 1, 2, 3)` and `RoadJitter = 0 (radio 0, 1..7)` under
`EnableVisualAdditions`, no refusal.

**Sheets for the owner's pick [L offline, DIAGNOSTIC, 2026-11-22 21:58-22:22]:** the three treatments (rows: RoadJunction
1 cross, 2 ring, 3 rosette) at RoadJitter 0, 3, 7 (columns), as `RoadStyleFor` makes them under `RoadLayout = 2`
(`sh render/evidence/0454/4940/shots.sh --part 2 --record`; the generator `c5r_roadgen` and sceneshot of part 1b, whose
layout code this part does not change; the jitter-0 column and the cross at 3 and 7 are X3.10's and X3.11's images,
reused; 4 new shots per case). Sheets in `F:/c5-64bit-work/4940/previews2/` (never in git); Visual Checks `--issue 4940`:
dense vc-20261122-220335-workstation-6db6, dense_wide -220338-workstation-6334, tiny_design -220658-workstation-a1fd,
huge rc11 -222201-workstation-3204, rc13 -222206-workstation-c1ed, rc14 -222212-workstation-7dad. By eye [L]: the ring's
roundabouts and the rosette's curved triangles keep their shape at jitter 7; every link stays joined.

**Other suites and links [C, 2026-11-22 21:35-23:10]:** `server/build_server.py --config release --no-proxy` OK (117 s),
`proxy/build_proxy.py --config release` OK, `build_sceneshot.py --smoke` OK; `run_all.py --only render-host --only
scenebundle-programs --only scenebundle-py`: 185, 4 (sceneshot_test 256) and 22 passed; `test_installer.py -k
test_options_page` 2/2 (the test installer built with Inno Setup); `test_safety_static.py` 55 passed. Not linked here:
the other builders of `vp64_options.cpp` and `srv_render_host.cpp` (acceptance file
`render/evidence/0454/4940/acceptance_part2.txt`). Not done: anything live (re-lay on a route change, E1, E8, the video).

### X3.13 City connections drawn wider or as two lanes (ticket 0807, 2026-11-27)

Design: `docs/extras/roads.md` 4i. Account B, implementer a63bdec8, branch `task-0807-road-width`.

**The connection set reaches the server already [C, the DLL source at the pin a2627c8ac,
`C:/c5-64bit-work/keep/pins-5.5/src-x64-a2627c8ac`]:** `CvPlot::updateLayout` (CvPlot.cpp 14144-14261) sends route state 6
(`ROAD_TRADE_ROUTE`) / 7 (`RR_TRADE_ROUTE`) when `IsCityConnection()` holds (CvPlot.cpp 5644-5654: the plot's OWNER's
`CvCityConnections::IsPlotCityConnection(plot, false)`, never for an unowned plot). The set (CvCityConnections.cpp
540-625) is the land, non-city plots of the shortest `PT_CITY_CONNECTION_LAND` route (roads; a railroad counts as a road;
a second search with `bUseRivers` when there is none) between every two of the owner's cities that the mixed search
(`PT_CITY_CONNECTION_MIXED`, harbours included, CONNECTION_HARBOR 437/525) finds connected to the capital: a harbour makes a
city count, but only land routes put plots in the set. A change of the set marks the visible plots layout-dirty
(`CheckPlotRouteStateChanges`, 688-725, called at the end of `UpdateRouteInfo`, 287), so the feed follows it as the EXE does; fogged plots keep their last state.
`ICvPlot1::IsTradeRoute(player)` (CvDllPlot.cpp 144-147) and Lua's `Plot:IsTradeRoute` / `IsCityConnection(player,
industrial)` read the same function. **The rail-only gap:** the industrial set (`m_plotsWithIndustrialConnectionToCapital`,
railroad-only routes between cities connected by railroad, from `ERA_INDUSTRIAL`, 566-620) is never sent: `updateLayout`
asks the plain set for railroads too; a rail-only rule needs a DLL change (roads.md 4i), not done (MC #19434).

**Counts on the 5.4.8 huge bundle [C, its recorded revealed table, `F:/c5-64bit-work/4940/huge/plots.bin` (from
`C5H-0301-HUGE_0350_20261119-140930_workstation`), `C:/c5-64bit-work/0807/bands.py`, 2026-11-27]:** of 784 drawn route
plots, 167 road and 168 railroad plots are connections (bands 3 / 4), 223 plain roads, 173 plain railroads, 53 pillaged.

**What was built [C, unit tests 2026-11-27]:** `LayoutOptions::connectionWidth[2]` / `connectionLanes[2]`, `drawnHalfWidth`,
two-lane strips (lanes 0.4 x the half width, centred 0.6 x it either side), the footprint at the drawn width; options
`RoadConnectionLook` (44) and `RailConnectionLook` (45), 0..6 (MC #19459); server.cfg / bundle key
`render_roadlayout_connection`; sceneshot `--option`. Tests: `c5r_extras_roads` `connection_width_and_lanes` (every
scale with and without lanes on a straight connection road and railroad: the vertices' largest distance from the centre
line = the band's half width times the scale within 0.06 iso samples, the lanes' inner edge at 0.2 x it; a plain railroad
byte for byte unchanged; the centre lines and every `edgeCrossing` (the bridges' input) identical at 1.75x with lanes; the
cut footprint wider by the drawn width; widths 0.99, 2.01, NaN, -1 refused per kind); `test_options` 1302 checks in each
tree; `run_extras_test.py` (test_extras 176, test_roads_producer 138); `bundle_format_test`
`TestRoadConnectionConfig` (3 accepted, 7 refused bundles).

**Offline sheets [L offline, DIAGNOSTIC, 2026-11-27 16:00-16:35]:** `render/evidence/0807/previews.py --record` (c5r_roadgen
writes each look into a copy of the bundle's decal image, sceneshot draws it; 27 shots, about 75 s each) on the 5.4.8 huge
bundle at three cameras: stock, no connection look (the connection plots in the plain bands), values 0-6. Visual Checks
`--issue 0807`: railroad case (104,25) vc-20261127-161145-workstation-4ec6, road case (46,28; it shows mostly railroads, the
bundle's road connections there are short) -162427-workstation-eb4b, mixed (98,33) -163534-workstation-f441; sheets in
`F:/c5-64bit-work/0807/previews/`. By eye [L]: the widths step up visibly; two lanes read as a double track on railroads
and as two thin parallel roads on roads; each lane carries the band's whole texture squeezed.

**Live run [L, 2026-11-27 16:52-17:45 EST, MC-B #19643's window]:** c5h-55-c (mods55, EXE build 26577625, C:), a copy
`C5H-0807-HUGE_0350` of `VP55-HUGE_0350-B` (87fbdfec..., turn 350), removed after; this branch's server.exe (`7577b554...`)
and shell_composite.dll (`acbf9c62...`) laid by lay.py with the beta's `[Renderer]` set (ServerRenderer, ServerUnits,
ServerCities, ServerLandmarks, ServerFarmFields, ServerCombat = 1), restored by SHA-256, `provision.py verify --quick`
clean, released. Driver `render/evidence/0807/live0807.sh` / `c0807.sh` (0808's), `conn_look.lua`: arm **base**
(`RoadLayout = 0`) and arms **look0 .. look6** (`EnableVisualAdditions = 1, RoadLayout = 1, RoadConnectionLook =
RailConnectionLook = v`), about 6 min each; three cameras, 0 failed cases, every stop exit 0. Pictures DIAGNOSTIC (MC #19497),
Visual Checks `--issue 0807` 16:58-17:42 per arm and camera, contact sheets (`render/evidence/0807/livesheet.py --record`)
railroads vc-20261127-174609-workstation-b707, roads -174611-workstation-8b20, both -174614-workstation-cbc8; local
copies `F:/c5-64bit-work/0807/live/shots`, `F:/c5-64bit-work/0807/livesheets`, run folders `.../live/pp-c5h-55-c/<arm>`.
- **Counts of the save [L, conn_look.lua 0, base arm]:** the active team's revealed land routes (pillaged left out):
  road connection 65, plain road 227, railroad connection 306, plain railroad 191; of the railroads, 267 are in the
  industrial set: 40 railroad connection plots are not (the rail-only rule would draw them plain), 1 industrial plot is not
  a connection; 3 route plots unowned. Cameras: railroads (88,60), roads (91,47), both (87,57).
- **The producer [L, render.log]:** every look arm lays out 825 route plots into 1036 decals with 439 edges left out
  (the network the same at every look); the vertices 293,844 with one strip and 444,504 with two lanes (+51 %); production
  22-46 ms on the worker (an indication, busy machine; PERFORMANCE.md: no claim). The load line names the look
  ("city connections: roads 1.25x, railroads 1.25x", "... 1.00x two lanes"); look0 adds nothing (value 0).
- **Bridges [L]:** placed at every look (look0 `bridges seen=45640 moved=24651 dropped=20543 kept=446 fitfail=0`, look6
  `seen=46625 moved=25025 dropped=21600 kept=0 fitfail=0`; per drawn frame, random per session). By eye at the river
  crossing of camera 3: the deck lies along our centre line and joins both banks at every look, **but keeps the EXE's
  width**: at 1x it covers the track, at two lanes the tracks run past both sides of the deck. Fixed after the run (below);
  the fix wants one more live look.
- **LOUD:** none from the roads; one `models: the scene pass's store drew 466 instance(s) the drawn tap should have held`
  (ticket 0789's R3 check) in base and in look1, so not 0807's.
- **A grey capture:** look4 at the road camera came back flat grey (runbook 4.27's artefact; its Visual Checks entry
  vc-20261127-173013-workstation-00fd is marked fail); to be retaken.

**The deck follows the look [C, `c5r_extras_roads` `bridge_deck_follows_the_connection_width`, 2026-11-27]:** `placeBridge`
now scales the moved mesh across our heading, about our crossing, by the larger of the edge's two plots'
`drawnHalfWidth / bandLook.halfWidth` (`BridgePlacement::deckScale`; 1 for a plain band and for the defaults, the rows bit
for bit as before): at 1.75x the deck's normal step is 1.75 long, its long step and centre and height unchanged; a plain
railroad's bridge is not scaled.

**Live recheck [L, 2026-11-27 18:12-19:00 EST, MC-B #19729]:** c5h-55-a (mods55, F:, EXE build 26577625), the same save copy
(87fbdfec..., removed after), this branch's server.exe `aa6feba6...` (with `deckScale`), the same composite; arms look3,
look4, look6 (`W807=F:/c5-64bit-work/0807/live2 LOOKS="3 4 6" SUFFIX=-r2 live0807.sh`), 0 failed cases, restore exit 0,
VP64Options.ini by hash, verify clean, released. The counts and the three camera centres were the same as on c5h-55-c.
By eye [L] at the river crossing of camera 3: the deck now spans the 1.75x railroad (look3) and both tracks of the 1.75x
double track (look6); Visual Checks vc-20261127-190147-workstation-e27a (look6 crop, the first run's as its reference).
look4's road picture retaken (not grey). Each arm took about 12 min on F: (the front end alone up to 10 min in one arm),
against about 6 min on C:.

### X3.14 Why RoadJitter barely shows, and three ways to make it show (ticket 0890, 2026-11-29)

The owner's report of 0.1b5h1 (2026-11-28): little difference in the roads' bendiness between RoadJitter's lowest and
highest values. Main at e9549f886; design `docs/extras/roads.md` 4f and 4j; scripts `server/evidence/0890/`.

**What the option does [C, `server/src/extras/srv_extra_roads.cpp` `RoadStyleFor`, `render/src/extras/roads.cpp`
`passPoint`]:**
- It is read **only while `RoadLayout = 2`** (all connections) is in effect. Under `RoadLayout = 1` (the tidy layout)
  and `0` it changes nothing, byte for byte. The installer's page lists `RoadJitter` under `EnableVisualAdditions`, not
  under `RoadLayout` (X3.12), so a player can set 1-7 with layout 1 and see no change at all.
- Under layout 2 each route plot's pass point (where its road pieces meet) moves by a fixed offset from a hash of the
  plot: a point uniform in a disc of radius N iso samples (angle and radius from the hash, radius `N * sqrt(u)`). Plot
  centres are 64 iso samples apart. The road between two plots is straight from pass point to pass point (both plots
  compute the shared edge alike), and a bend at a pass point is rounded by the fillet of radius 22.

**How far it moves things [C, computed from the generator's rule over all 10,240 plots of a 128 x 80 map,
`python -I server/evidence/0890/jitterstats.py`, 2026-11-29]:**

| RoadJitter | pass point offset: mean / p95 / max (share of a plot at max) | across a straight run: mean / max | segment angle off the run: mean / p95 / max | bend at a plot: mean / p95 |
|---|---|---|---|---|
| 3 | 2.00 / 2.93 / 3.00 (4.7 %) | 1.27 / 3.00 | 1.6 / 3.6 / 5.2 deg | 2.7 / 6.2 deg |
| 7 (the maximum) | 4.66 / 6.84 / 7.00 (10.9 %) | 2.96 / 6.99 | 3.6 / 8.5 / 12.3 deg | 6.3 / 14.4 deg |
| 10 (not offered) | 6.66 / 9.77 / 10.00 (15.6 %) | 4.23 / 9.99 | 5.2 / 12.2 / 17.7 deg | 9.1 / 20.7 deg |
| 14 (not offered) | 9.32 / 13.67 / 14.00 (21.9 %) | 5.92 / 13.98 | 7.3 / 17.2 / 25.0 deg | 12.7 / 29.0 deg |
| meander 16, 4 plots (scratch) | 8.20 / 14.96 / 20.18 (31.5 %) | 5.27 / 14.99 | 5.0 / 11.2 / 14.7 deg | 6.3 / 13.9 deg |
| meander 24, 5 plots (scratch) | 12.38 / 22.46 / 30.42 (47.5 %) | 7.92 / 22.49 | 6.1 / 14.0 / 18.5 deg | 6.4 / 14.4 deg |

**Why the effect is small:** at the maximum, 7, a pass point moves at most 10.9 % of a plot and on average 7.3 %; only
the part across the road shows, on average 2.96 iso samples (4.6 % of a plot); a straight run then leans by 3.6 degrees
on average and bends by 6.3 degrees at a plot, and the 22-sample fillet rounds that bend. Between 3 and 7 the mean
sideways shift grows from 2 % to 4.6 % of a plot. The range stops at 7 because at 8 the generator's own checks start to
fail (below), so the knob was capped where the effect is still hard to see.

**Screen size:** in the offline pictures below (huge, case rc11, 2554 x 1411, the camera at half the recorded distance)
the through-junctions of RoadJitter 0 on the row through the picture's centre stand 595, 590 and 580 px apart, so a
plot is about 588 px wide there, 9.2 px per iso sample [L offline, measured on the picture]. RoadJitter 7 then moves a
pass point at most 64 px, 43 px on average, 27 px sideways on average; RoadJitter 3 at most 28 px, 12 px sideways on
average. At the zoom of the owner's own report pictures (`C:/c5-64bit-work/reports/owner-2026-11-28-h1/`, a city's
worked-tile icons about 95-100 px apart, so about 97 px per plot if the crop was not scaled [I]) the same amounts are
1.5 px per iso sample: RoadJitter 7 at most about 11 px, about 4.5 px sideways on average; RoadJitter 3 at most about
4.5 px, about 2 px sideways. At a player's zoom the whole range is a wobble of a few pixels.

**The generator's checks past 7 [C, `c5r_roadgen` scratch build, `python -I server/evidence/0890/sweep.py`, table
`server/evidence/0890/sweep-2026-11-29.txt`, 2026-11-29 17:40-17:46; huge = `C5H-0301-HUGE_0350_20261119-140930`'s route
plots, dense = 4940's every-plot-a-route Tiny scene; style line, fillet 22, merge 22, all connections]:**

| Case | huge, through: crossings / long curves / max turn | huge, cross: the same | dense, through | dense, cross |
|---|---|---|---|---|
| jitter 7 | 0 / 0 / 7.2 | 0 / 0 / 7.2 | 0 / 0 / 7.3 | 0 / 0 / 7.3 |
| jitter 8 | 1 / 4 / 7.4 | 1 / 1 / 7.4 | 0 / 0 / 7.4 | 0 / 0 / 7.4 |
| jitter 10 | 9 / 11 / 7.8 | 3 / 7 / 7.8 | 0 / 1 / 7.8 | 0 / 0 / 7.8 |
| jitter 12 | 16 / 10 / 8.1 | 7 / 6 / 8.1 | 0 / 1 / 8.1 | 0 / 0 / 8.1 |
| jitter 14 | 25 / 13 / 8.7 | 9 / 8 / 8.7 | 1 / 0 / 8.5 | 0 / 0 / 8.5 |
| meander 12, 4 | 0 / 4 / 7.5 | 0 / 3 / 7.5 | 0 / 0 / 6.0 | 0 / 0 / 6.0 |
| meander 16, 4 | 0 / 8 / 8.0 | 0 / 4 / 8.0 | 0 / 0 / 6.0 | 0 / 0 / 6.0 |
| meander 20, 4 | 2 / 10 / 8.7 | 0 / 5 / 8.7 | 0 / 0 / 5.9 | 0 / 0 / 5.9 |
| meander 24, 5 | 0 (1 overshoot) / 10 / 8.5 | 0 (1 overshoot) / 8 / 8.5 | 0 / 1 / 6.7 | 0 / 0 / 6.7 |
| meander 32, 6 | 2 (12 overshoots) / 10 / 9.2 | 0 (12) / 5 / 9.2 | 1 / 1 / 6.5 | 0 / 0 / 6.5 |
| meander 16, 4 + jitter 3 | 0 / 10 / 7.9 | 0 / 5 / 7.9 | 0 / 0 / 6.3 | 0 / 0 / 6.3 |

Abrupt ends 0 in every case. "Long curves" are curved stretches longer than 40 iso samples (roads.md 4a): D209's
"curved pieces are short" rule. A crossing is a merging branch crossing its bent through-line (the case 4f fixed up to
7). The overshoot check allows a piece's end within 23 samples of its plot centre, so meanders of 24 and more trip it by
construction [I]. Jitter 17 and more did not run: `c5r_roadgen --jitter` also sets style (c)'s `jitter`, capped at 16.

**The scratch meander [C, `server/evidence/0890/proposal-scratch.diff`, never merged]:** the pass point moves by a smooth
offset field instead of (or on top of) the per-plot hash: per axis the mean of three plane waves of wavelength L plots
in different directions, times the amplitude A, sampled at the wrapped plot's centre (both plots of an edge agree).
Neighbouring plots move nearly alike, so a run swings over several plots: at 16 / 4 plots the pass points move twice as
far sideways as at RoadJitter 7 (mean 5.3 against 3.0 iso samples, max 23 % against 11 % of a plot) while the bend at a
plot stays the same (mean 6.3 degrees). Not periodic across a wrapped map's seam (a product version would fit the
wavelength to the map width). The scratch build lifts lineJitter's cap from 7 to 32 too. By eye [L offline]: the
junctions shift visibly and the lines lean at varied angles, but every leg between two pass points stays straight (the
line style), so the meander reads as a skewed, hand-drawn lattice rather than as roads that curve; RoadJitter 7 next to
0 is a small wobble, 3 next to 0 hard to tell apart; per-plot 14 shows kinks at each plot.

**Pictures [L offline, DIAGNOSTIC, 2026-11-29 17:41-19:06]:** per case one sheet: stock, RoadLayout 1, RoadLayout 2 at
RoadJitter 0 / 3 / 7, per-plot 10 and 14, meander 16 / 4 and 24 / 5 (junction through), same camera; sceneshot built
from main e9549f886 (F:), the generator `F:/c5-64bit-work/0890/bin/c5r_roadgen.exe` (sha256 92a35ff3...) and the scratch
one `c5r_roadgen_proposal.exe` (81c298f1...), install `pure_vp` (4390913), MODS of the asset root `mods548-vt`; sheets in
`F:/c5-64bit-work/0890/previews/` (never in git); Visual Checks `--issue 0890`: huge rc11 vc-20261129-180510-workstation-4909,
rc14 -182220-workstation-8d79, road_46_28 -183752-workstation-1950, dense -185348-workstation-da58, dense_wide
-190544-workstation-87c3 (the dense network is placed by hand: its stock picture has no roads). The command:
`python -I server/evidence/0890/previews.py --roadgen <roadgen> --roadgen-proposal <scratch roadgen> --sceneshot
<sceneshot> --install <pure_vp install> --mods <asset root MODS> --work F:/c5-64bit-work/0890 --record [--resume]`
through `quietlock.py run`; about 2.5 min per huge shot and 1-2 min per dense shot on a busy workstation (45 shots, about 85 min).
The scratch generator: `git apply server/evidence/0890/proposal-scratch.diff`, `render/build.py --config Release --target
c5r_roadgen`, copy the binary, `git checkout -- render/src/extras/roads.cpp`.

**The proposal to the MC (the owner picks; no product code before the pick):** `docs/extras/roads.md` 4j.

### X3.15 Pillaged roads and railroads (ticket 0892, impl-0892, account B, 2026-11-29)

The report (players of 0.1b5h1, relayed by the owner; no picture, save or options): a pillaged road looks the same as an
intact one, where stock draws it differently. Branch `task-0892-pillaged-road-look`. Design and options:
`docs/extras/roads.md` 1 and 4k.

**Stock's pillaged look, from its records [C, 2026-11-29 03:50-04:20 EST]:** the huge bundle
`C5H-0301-HUGE_0350_20261119-140930_workstation` (5.4.8, the same one roads.md 1 was measured on) holds 89 route curves
on 53 pillaged plots (feed route state 2 / 3; 21 plots with one curve, 28 with two, 4 with three).
`server/evidence/0892/pillagebands.py` (dissection per decal) and `pillagefit.py` (fits) on its `.dtap` and `feed.bin`:
- A pillaged plot's curves are not three-row strips (the intact ones are): each holds **a short strip on two v rows**
  (road 0.2896 / 0.4177, u 0.2854 rising to at most 0.6597 in steps of 0.062; railroad 0.8633 / 0.9971, u 0.0103 to
  0.3843), at most one texture repeat per curve (whole-repeat arc median 17.6 road, 18.4 railroad; full width median 2.40
  and 3.29 iso samples, about half an intact strip's) **plus a rubble patch**: 36 triangles (one patch) or 72 (two) on
  one texture region (road u 0.6162-0.9854, v 0.5645-0.9971; railroad u 0.2715-0.6406, v 0.4299-0.8721), laid as an
  image: an affine fit uv -> iso has a residual of 0.3-0.9 samples on single patches, the u and v axes at 81-98 degrees,
  never mirrored; scale median 56.5 x 21.6 (road, 23 patches) and 60.0 x 25.0 (railroad, 14), so a patch about 20.9 x 9.3
  and 22.1 x 11.0 iso samples, its u axis along the strip (median 2.6-12.7 degrees off), its centre a median 21.5 iso
  samples from the plot's centre (two of 37 at 0.2-1.2). Unused quads are collapsed to a point (degenerate: 40 road, 316
  railroad triangles).
- The texture regions (the player's `RoadsandRails_new_D.dds`, read from the install for a look, not kept): the strip
  region is a broken road (a broken track), the patch region a broken piece of road (track) with a dark scorch.
  `server/evidence/0892/drawroutes.py` draws a recorded session's route decals top-down with that texture (DIAGNOSTIC, F:
  only): the stock pillaged plot reads as a narrow broken trail with scorched rubble, with gaps between its pieces.

**Which option the reporters most likely had [I]:** the default, `RoadLayout` 0 (a visual addition, off unless chosen in
the installer; options unknown, thread 0893). Under it the server draws the EXE's own route decals through the decal tap,
and 0893's base arm [L, city-renderer.md 13.13] already shows the EXE's narrow dark pillaged trail at once, where stock
keeps the intact curve on screen until the tile is baked again. So with the default the product does draw a pillaged
road differently from an intact one; the report matches `RoadLayout` 1 or 2 exactly (0893's roads arm [L]: the pillaged
road drawn as the intact band, roads-2 b/c). The live arms of this ticket: below.

**Root cause [C]:** under `RoadLayout` 1 / 2, `render/src/extras/roads.cpp` `kLooks` gave `kBandRoadPillaged` and
`kBandRailPillaged` the intact bands (a known gap since 4933, roads.md 1 and 5). Under `RoadLayout` 0 no product fault
was found offline: the tap copies what the EXE lays (terrain-decals.md 5.1: every add and remove passes the tile
invalidation; 0893's live run shows the EXE's pillaged decals drawn).

**The fix [C, tests]:** the pillaged bands take stock's strip (`kLooks`, roads.md 1) and a rubble stamp per piece end at a
hex edge (`RubbleLook`, roads.md 4k); the network, the centre lines, the bridges, the other plots' decals and the trees'
cut (`intactBand`) are unchanged by a pillage. `[Extras] FixPillageAtOnce` (0891's key, id 46, D328 default 1) is read
for our layout: 0 holds each route plot's pillaged state at the load's first read (`RoadLayoutProducer::latchPillage`);
under `RoadLayout` 0 the key has no effect on roads (the MC's ruling, MC-B #22304). Tests (2026-11-29, workstation):
`c5r_extras_roads` 33 run, 0 failed (`pillaged_look` new: only the pillaged band's rows and rubble region on a pillaged
plot, the trail as wide as the band, the stamps as wide as the stamp, two stamps on a through piece and none within 5
samples of its centre, the lines, the network, the other decals and the cut mask unchanged, deterministic; negative: an
intact plot has none of them); `run_extras_test.py`: test_extras 176, test_roads_producer 160 passed (`TestPillageLatch`:
on, a pillage and a repair at once; off, all held and nothing produced, another change read through, a route removed and
rebuilt made afresh, a new load takes the table's state).

**The live arms [L, 2026-11-29 04:24-05:38 EST, impl-0892 (account B); read 2026-11-30 by impl0892a (account A)]:**
workstation instance c5h-55-c (EXE 26577625, VP 5.5, the Lua-channel DLL 63e997c1281765e1), a copy of the huge
save HUGE_0350 named C5H-0892-HUGE_0350 (87fbdfecc920f89d), the product path built from this branch at fec47c48b (the
stamps before the keep-outs below). Driver `server/evidence/0892/live_0892.sh` (picker `pillage.lua`: targets by kind and
distance to the camera; pillage by `Plot:SetRoutePillaged`), arms stock1 (no patch), rl0, rl1, rl1off (`RoadLayout = 1`,
`FixPillageAtOnce = 0`), rl2 (`RoadLayout = 2`, no reload); targets 1 = road (87,55) E/W, 3 = railroad (94,62) SE/NW
(stock1 also 2 and 4). Pictures per target: a intact, b 8 s after the pillage, c after a 4-s look away and back, r after a
save and reload (centre of the screen = the plot, checked by the hex-highlight picture m of rl0). Crop sheets:
`crops_0892.py` (F:/c5-64bit-work/impl-0892/crops-all, Visual Checks vc-20261130-085353-workstation-d436 and
-085354-workstation-f9e2). Restore: VP64 put back by hash (35 files), config.ini restored by hash, the five save copies
removed by hash, `provision.py verify` clean, instance released. By eye:
- stock1: b and c keep the intact curve (road) on screen; r shows the narrow broken trail with faint scorch patches. On
  target 3's tile the stock pictures before the reload show neither the railroad nor the farms (that tile's improvement
  and route decals absent until the reload; not investigated here).
- rl0 (the default): b, c and r all show the EXE's broken trail at once: under the default the patch does draw a pillaged
  road differently from an intact one, sooner than stock. The report matches `RoadLayout` 1 / 2 before this fix.
- rl1, rl2: b, c, r show the new narrow broken strip with rubble at once (road and railroad).
- rl1off: a, b, c keep the intact band; r (after the reload) shows the pillaged look: stock's rule, as designed.
- Fault seen in rl1 / rl2 (road and railroad): beside each rubble stamp a thin rectangular lattice of lines and a small
  bluish bit of track; offline (`drawroutes.py`) small stray bits at the stamps' ends. Cause [C]: the stamp was a full
  rectangle over the rubble region's uv box, and the box also holds pieces of the neighbouring pictures; stock's stamp is a
  cut-out mesh of 36 triangles with irregular uv vertices (the same mesh on every pillaged plot of the bundle; read with
  the bundle's tap records, not copied) that misses them.

**The keep-outs [C, tests, 2026-11-30 impl0892a]:** `server/evidence/0892/keepout.py` on the workstation VP install's
`RoadsandRails_new_D.dds` (512 x 256): road box, the picture (8120 texels, the largest component) plus a bit of track at
x 315-327 y 152-181 (356 texels) and the picture's own right end (1161 texels, kept); railroad box, the picture (9384)
plus a dark bar x 139-141 y 110-129 (60), a dark bar x 321-327 y 112-140 (195) and a bit of road x 313-327 y 186-214 (392).
The two boxes overlap at texels x 315-327, y 144-223: the "bit of track" in the road box is the railroad picture's right
end and the "bit of road" in the railroad box the road picture's left end. The stamp is now a grid of cells with every
keep-out edge a grid line, and the cells inside a keep-out are not drawn (`RubbleLook::keepOut`, `rubblePatch()`; roads.md
4k): road 2 rectangles (the clear top rows 144-147, the bit of track with a margin to x 331, y 184), railroad 5 (the top
rows 110-113, the bottom rows 220-223 where two rows of the light band below lie inside the box, the left column 139-141,
the dark bar to x 318 / y 142, the bit of road from x 309, y 183-216). They remove none of the road picture and 204 texels
of the railroad picture (its dark 3-texel left column), and every large stray. Tests: `c5r_extras_roads` 33 run, 0
failed (`pillaged_look` adds: no rubble triangle's uv centroid inside a keep-out, on both bands; with the keep-outs
ignored it fails, 2 checks; the railroad stamp now reaches 0.94 of its half width); offline top-down before/after on the
huge bundle (`c5r_roadgen --style line`, `drawroutes.py --pillaged 8`): the strays are gone (Visual Checks
vc-20261130-085337-workstation-cbfb, DIAGNOSTIC).

**Offline scene harness [C offline, DIAGNOSTIC, 2026-11-30 08:55-09:08 EST impl0892a]:** `sceneshot` (a copy of 0978's build)
on a copy of bundle 140930 with cameras aimed at the pillaged road (47,24), railroads (95,26) and (93,26) (zoom 0.5,
fog revealed; `render/evidence/0454/4933/bundlecams.py prep/aim/use`), the decal member swapped for stock's recording or
for `c5r_roadgen --style line` layouts (before the keep-outs: impl-0892's; after with 1-texel margins; after2 with the
margins above; after3 with the railroad's bottom rows), install pure_vp (EXE 04cfdc71 = the bundle's pin). Sheets and
zooms: F:/c5-64bit-work/impl-0892/harness (Visual Checks vc-20261130-090950-workstation-4bb3, -090951-...-e35d,
-090952-...-fd42). Result: the bit of track, the dark bars and the lattice's top line are gone from after on; the wider
margins and the bottom rows change nothing more that shows at this zoom. (93,26) is covered by a stack of units: no use.
**Left open:** on the railroad stamp a faint light patch with a thin outline stays in every variant. The route height
texture (`roadsandrails_new_h.dds`, the red channel) carries a noisy height pattern over the whole box, also where the
albedo is clear, with an inner rectangle of its own; a stamp drawn over the whole box takes it with it, where stock's
cut-out mesh covers only the picture. The likely fix is a silhouette: draw only the cells whose albedo is not clear,
read from the player's texture at load (a CPU decode of the albedo's alpha; no texture data in the repository, D83),
not done here [I]. *Closed 2026-11-30 by ticket 0979 (below, "The silhouette"): the cause confirmed and fixed; the road's
faint end lines were the same pattern.*
**Live smoke with the keep-outs [L, 2026-11-30 09:17-09:26 EST, impl0892a, MC-B's grant of c5h-55-c]:** server.exe
3f9e4b9c... and the proxy built from this branch (`build_server.py --config release --offline` at the pin 79e4e8100, a copy
of 0968's source and 0939's build_all output, 109 s), composite from `shell\build.cmd` of the same checkout; one arm rl1k
(`RoadLayout = 1`, `EnableVisualAdditions = 1`; `WHO=impl0892a ADDR=dispatcher-A TARGETS="1 3" SKIP_RELOAD=1
live_0892.sh run rl1k`), the same save copy, targets and camera as the 2026-11-29 arms. The producer re-laid the pillaged
plot at once ("2 decals changed on 1 plots", 20 ms on the worker). Against rl1 of 2026-11-29: the road's bluish bit of
track and the lattice's top line are gone, the railroad's dark bars beside the broken track are gone; faint short lines at
the road stamp's ends stay (the open item above). Visual Checks vc-20261130-092738-workstation-6b2e (road) and -b9a1
(railroad); the arm's own pictures under F:/c5-64bit-work/impl0892a/live/rl1k. TRAP: picture 1-b came out flat grey after
4 retakes (the capture, not the game: 1-c a few seconds later is normal). Restore: lay restore ok, VP64 back by hash (35
files), the save copy removed by hash, `provision.py verify` clean, released; the instance's DLL fd2fc01f and config.ini
3f8363be as before. Also linked from this branch: `build_sceneshot.py --smoke` OK.

**The silhouette (ticket 0979, impl-0979, account A, 2026-11-30, branch `task-0979-railroad-light-patch`).** Design and
code: `docs/extras/roads.md` 4k ("The stamp's silhouette"); `roads.h` `RubbleSilhouettes`, `rubbleSilhouettesFromDds`,
`rubblePatch()`; the producer's `loadRubbleFrom` (`srv_extra_roads.cpp`), called by the terrain scene with a reader over
the install and the mods' folders (`srv_render_scene.cpp`).
- **Cause [C, texture read 2026-11-30 on copies of the workstation VP install's `RoadsandRails_new_D.dds` (512 x 256,
  DXT3, 9 mips) and `_H.dds` (DXT5)]:** the decal's height target is weighted by the height texture's green channel
  (terrain-decals.md 4.1), never by the albedo's alpha. Inside the railroad box the height weight |2 g - 1| averages 0.97
  where the albedo's alpha is 0 and 0.71 where it is not; so a stamp over the whole box moves the height everywhere in it,
  and the picture's faint fringe (alpha 17-51 in BC2's steps of 17) moves it at full weight under an albedo drawn at under
  20 %. That is the light patch and its outline (the height's own inner rectangle).
- **Fix [C, tests]:** at load the producer reads the albedo on its worker (one `GameFiles` open with the mods' folders,
  as the decal pass's view), decodes the top mip's alpha on the CPU (BC1, BC2, BC3, 32-bit RGBA, DX10 BC1-3/RGBA8/BGRA8)
  and keeps one bit per cell of `kRubbleCellTexels` (2) texels square on the texture's own grid: drawn when a texel inside
  the box has alpha >= `kRubbleAlphaMin` (68). Only these bits are kept (D83). The stamp draws the drawn cells outside the
  keep-outs; its grid takes the silhouette's change lines (road 82 u + 46 v, railroad 79 + 46 on this texture). Each
  resampled segment is a bilinear patch (point and normal interpolated linearly between the two resampled points), so a
  row's touching cells merge into one quad and equal runs of the rows below join it, without T-junctions; a quad never
  crosses a resampled point. No production is made before the read; a failed read is one LOUD line and the stamps keep
  the keep-outs alone (`rubble_err` in the totals line).
- **The study that set 2 texels and 68 [C offline, DIAGNOSTIC, 2026-11-30 10:05-10:18 EST]:** `c5r_roadgen --rubble-cell N
  --rubble-alpha A --albedo <copy>` images of the huge bundle's plots, swapped into a copy of 0892's camera working copy of
  bundle 140930 (`render/evidence/0454/4933/bundlecams.py`), sceneshot of this branch, install pure_vp (EXE 04cfdc71),
  cameras road_47_24 and rail_95_26. By eye on 3x-6x crops: the keep-outs alone (plain) show the railroad's light patch with
  its outline and the road's light end bars; 4-texel cells at alpha >= 9 remove the outlines but keep a light corner; >= 34
  and >= 68 at 4 texels, and 2 texels at >= 9, keep short line bits; 2 texels at >= 68 show none. Per variant on the
  texture (railroad box; road within 1 point): alpha mass not drawn 0 % (c4 a9), 2.1 % (c4 a34), 6.4 % (c4 a68), 0 % (c2 a9),
  3.7 % (c2 a34), 9.2 % (c2 a68); height weight drawn under alpha < 34, summed over texels: 7057, 3358, 1798, 5447, 1512,
  679. Visual Checks vc-20261130-101935-workstation-5898 (railroad), -101936-...-ae9c (its stamp ends), -101936-...-17dc
  (road).
- **Cost [C, `c5r_roadgen --repeat 9` on the huge map's plots, 784 route plots, 53 pillaged, workstation busy with a
  build]:** vertices of all road decals 280,440 (keep-outs alone) -> 421,830 (the silhouette, +50 %); produce median
  31.4 -> 51.9 ms (single thread, on the producer's worker; noisy). The read is one `GameFiles` open (1.3-1.5 s on an
  install, terrain-surface.md 6) and a 175 KB decode, before the load's first production [I: not timed live].
- **Tests [C, 2026-11-30]:** `c5r_extras_roads` 34 run, 0 failed (`rubble_silhouette`: cells and lines of a synthetic
  alpha, the defaults' threshold edges, the same bits from DXT1/DXT3/DXT5/A8R8G8B8 files, truncated / wrong magic /
  unknown FourCC refused; an opaque albedo draws byte for byte what no silhouette draws, a clear one draws no rubble, a
  rectangle's silhouette gives every rubble triangle inside it and the rectangle's uv area per stamp; negative: with the
  silhouette ignored in `emitPiece` 6 checks fail); `run_extras_test.py`: test_extras 176, test_roads_producer 206 passed
  (`TestRubbleSilhouette`, plain and threaded: the read asked for `RoadsandRails_new_D.dds`, the first production waited
  for it, the totals line, a failed read LOUD with rubble over clear texels, a null reader nothing pending).
- **Offline harness pictures [C offline, DIAGNOSTIC, 2026-11-30 10:20-10:28 EST]:** `server/evidence/0979/shots_0979.sh`
  (stock / plain / sil with the defaults, cameras road_47_24, rail_95_26, rail_93_26) and `sheets_0979.py`: rail_95_26
  plain shows the light patch and outline, sil none (vc-20261130-102837-workstation-5911); road_47_24 plain the faint end
  bars, sil none (-102838-...-3584); rail_93_26 covered by units (-102838-...-cac1). Acceptance record
  `server/evidence/0979/acceptance.txt`.
- Not verified: a live run of server.exe with the read (the log line, the time of the read, the look in the game).

### X3.16 A connection across land nobody owns is drawn plain, by stock too (ticket 5082, impl-5082, account B, 2026-12-02)

The owner, playing 0.1b6 with `RoadConnectionLook` on: the road between Carthage and Hippo Regius had the connection look
inside the borders and the plain look across the unowned land between. Answer: **this is stock's own rule with VP, not a
gap of the patch's source**; the patch draws exactly the tiles stock draws in the connection band.

- **The route state asks the owner only [C, the DLL at the pin a2627c8ac,
  `C:/c5-64bit-work/keep/pins-5.5/src-x64-a2627c8ac`]:** `CvPlot::IsCityConnection(NO_PLAYER)` (CvPlot.cpp 5644-5654)
  takes the plot's owner and returns false for an unowned plot (the source's own comment: "hack: for unowned plots,
  pretend there is no connection"); `updateLayout` (14240-14262) hands the EXE state 6 / 7 only through that call. A plot
  owned by someone else asks that player's set, so a plot of another civilization or a city-state on your connection is
  plain too.
- **The connection set does hold those plots [C]:** `CityConnectionLandValid` (CvAStar.cpp 2446-2493) accepts a route plot
  that nobody owns, one of a major with open borders (`IsFriendlyTerritory`) and one of a minor at peace; every land,
  non-city plot of the path goes into `m_plotsWithConnectionToCapital` without an owner test (CvCityConnections.cpp
  586-600). So the connection (its gold, its yields asked with an explicit player) runs through the plot; only the drawn
  state drops it. `Plot:IsCityConnection(player)` / `ICvPlot1::IsTradeRoute(player)` with an explicit player read the set
  and do answer true there (same function, the `NO_PLAYER` branch skipped).
- **Since when [C, read-only `git log` in the fork clone `C:/c5-64bit-work/0765/fork`]:** the Firaxis base (commit
  84de31bf17, 2014-06-10) kept a bit per player on every plot of a path (`SetTradeRoute`, set for each plot the land route
  finder walked, owned or not) and `IsTradeRoute(NO_PLAYER)` was true when any player's bit was set, so the unmodded
  game drew such plots in the connection band [I from the source; not seen live]. VP's commit d300df0ef2 (2020-07-31,
  "7-31 merge up") replaced it with the owner's set and the unowned test. Every VP since, 5.4.8 and 5.5 included, draws
  them plain.
- **Stock's drawing follows the route state, and unowned plots are plain [C offline, `server/evidence/5082/unowned_bands.py`,
  output `unowned_bands.txt`, 2026-12-02]:** on the 5.4.8 huge bundles `C5H-0301-HUGE_0350_20261119-140930_workstation`
  and `...20261122-124422_workstation` (the EXE's own recorded route curves against the feed's plot table of the same
  session): every curve in a connection band lies on a plot of state 6 / 7 and every curve in a plain band on 0 / 1 (as
  4933 found); 9 revealed route plots are unowned (2 road state 0, 7 railroad state 1), none of state 6 / 7, and stock's curves on them are
  11 in the plain bands (2 road, 9 railroad; plus, in 140930 only, 1 railroad curve of an odd row count), none in a
  connection band. Three unowned plain stretches lie between connection plots
  of one owner, the owner's case: (90,25), (91,23), (91,24) between player 0's (90,26) and (91,22); (82,35) between player
  1's (81,35) and (83,35); (34,60) between player 26's (33,59) and (35,60). That they are on the owner's connection path is
  [I] (one road on both sides; not read live with `Plot:IsCityConnection(owner)`). 0807's live count on the 5.5 save
  `VP55-HUGE_0350-B`: 3 revealed unowned route plots (X3.13).
- **docs/OPTIONS.md** said "A road on a tile that nobody owns never counts (the game's rule)": half wrong (it counts for
  the connection, it is only drawn plain) and silent on plots of other players; corrected 2026-12-02 to say what is drawn
  and that stock does the same.

**The fix, proposed (built by ticket 5146 on 2026-12-02 as its own key, `RoadConnectionAnyOwner`, not under the look keys' 1-6: section X3.17; this paragraph is the proposal as written):** draw a connection's whole path
in the connection look while `RoadConnectionLook` (or `RailConnectionLook`) is 1-6; at 0 the look stays stock's. No DLL
change: (1) in `SrvRemoteFeed::OnPlotStateChange` (`server/src/remote/srv_remote_feed.cpp`), for a plot with route state
0 / 1, ask `ICvPlot1::IsTradeRoute(p)` for each player slot (a const `binary_search` per call:
CvDllPlot.cpp 144-147 -> CvPlot.cpp 5644-5654 -> CvCityConnections.cpp 251-257; an entry in
`proxy/model/pure-methods.tsv` after the usual audit) and keep the answer in a free `PlotRecord::flags` bit (bits 5-7 are
unused; a bundle recorded before has 0, i.e. stock's look); the DLL marks every visible plot that enters or leaves any
player's set layout-dirty (`CheckPlotRouteStateChanges`, CvCityConnections.cpp 688-725) and `updateLayout` always calls
`GameplayPlotStateChange`, so the bit follows a road built, cut or pillaged, and a fogged plot keeps its last state as
the route state does. (2) `RoadMapFromTable` (`server/src/extras/srv_extra_roads.cpp`) takes the connection band for such
a plot when the kind's look is 1-6. Whose set: any player's (the Firaxis rule, and the same as inside borders, where the
owner's set is drawn whoever is watching) is the recommendation; the active team's alone is the other choice. Tests: the
producer on a table with the bit at look 0 and 1, the feed bit on a scripted change, a live check on `VP55-HUGE_0350-B`
listing the unowned and foreign plots with `Plot:IsCityConnection(p)` true. Estimate 3-4 h plus a live smoke.

### X3.17 RoadConnectionAnyOwner: the connection look on unowned and foreign plots (ticket 5146, impl-5146, account B, 2026-12-02)

X3.16's fix, built as its own key. `[Extras] RoadConnectionAnyOwner` (option id 52, 0/1, a visual addition under
`EnableVisualAdditions`, default 0 by D169/D170, no `needsKey`; offered on the installer's page as the last road option,
"City connection look on unowned land"). Drawn only under `RoadLayout` 1 or 2 (the server's own roads); with the look keys
at 0 the plots take stock's connection band, at 1-6 the chosen look.

- **Where the bit comes from [C unit test; L not yet]:** `SrvRemoteFeed::OnPlotStateChange` (`server/src/remote/srv_remote_feed.cpp`),
  for a route state 0 or 1 (plain road / railroad, not pillaged) and only while the key is in effect, calls
  `ICvPlot1::IsTradeRoute(p)` for p = 0 .. 63 until one is true and then sets `PlotRecord::flags` bit 5
  (`SrvFeed::kPlotFlagConnectionAnyOwner`, mask `kFConnectionAnyOwner` in `kFLayoutAll`, so every layout change sets or
  clears it and no getter read touches it). Off: no `IsTradeRoute` call at all and the record as before (the feed unit test
  checks both, and that the existing tests make no unmodelled call). The call is audited in the file's header, server-only
  (the proxy's `pure-methods.tsv` not changed, as 5062's `GetX` / `GetY`): `CvDllPlot::IsTradeRoute` ->
  `CvPlot::IsCityConnection(p)` (an explicit player skips the owner test) -> `CvCityConnections::IsPlotCityConnection`, a
  const `binary_search`; the same at the pin a2627c8ac and at `deps/dll.lock`'s d351d20b3 (CvPlot.cpp 5647-5657). Cost: at
  most 64 virtual calls and binary searches per plain route plot laid out (a plot on a connection stops at its player);
  nothing per frame. The key is read once (`SrvRoadConnectionAnyOwner()`, `server/src/srv_options.cpp`). The first three
  marked plots are logged: `feed: RoadConnectionAnyOwner: plot N (route state S) lies on a city connection the DLL hands
  over as plain ...`.
- **Why the bit follows play [C, the DLL source]:** `CheckPlotRouteStateChanges` (CvCityConnections.cpp 688-725) marks every
  visible plot entering or leaving a player's set layout-dirty, and `updateLayout` always calls `GameplayPlotStateChange`,
  so a road built, cut or pillaged re-lays the plot with the new answer; a fogged plot keeps its last record (as the route
  state).
- **Whose set:** any player's (the recommendation of X3.16; the Firaxis base's rule; inside borders the owner's set is drawn
  whoever watches). So a foreign civilization's connection across nobody's land is drawn too, as its plots inside its
  borders already are.
- **The producer [C unit test]:** `RoadMapFromTable` (`server/src/extras/srv_extra_roads.cpp`) turns `kBandRoad` /
  `kBandRail` with the bit into `kBandRoadTrade` / `kBandRailTrade`; a pillaged band keeps its pillaged look.
- **No render-host read, rule A by the data:** the key is read only by the feed; the bit itself records it, so a scene
  bundle recorded with the key on carries it in `feed.bin`'s plot records and replays the look (sceneshot needs no
  option), and every bundle recorded without it has 0 there. `srv_render_host.cpp` (5106's) is not touched; no
  `render_config` key.
- **Offline proof [C, 2026-12-02]:** `server/tests/extras/test_extras.cpp` `TestConnectionAnyOwner`, the owner's case in
  `unowned_bands.py`'s shape on a 12 x 10 table (player 0's road connection with three unowned plots and one of player 1
  between state-6 plots; player 2's railroad connection across one unowned plot; a plain road on no connection; a pillaged
  plot): off, every plot's band is `bandFromFeed`'s (today's, the five plain); on, the five take the connection band, the
  rest unchanged; on equals byte for byte the production of the same table with those plots at state 6 / 7 (what the
  Firaxis rule would have handed the EXE), at the stock look and at road 5 / railroad 4; off differs from it. Failing first:
  the test against main's `srv_extra_roads.cpp` failed 8 checks (the five plots "band 1 on, want 3" / "band 2 on, want
  4"), with the change 193 of 193 passed (plain and ASan). The feed: `server/tests/feed/test_remote_feed.cpp`
  `TestConnectionAnyOwner` (off no call no bit; on the bit for nobody's plot, another player's plot and player 63's slot,
  none for a plain road, 6 / 1 / 64 / 64 reads, nothing asked at states 2, 3, 6, 7, 8, the bit cleared when the road is
  cut, the river bit kept both ways, the log's first three lines): against main's capture 8 checks failed, with it 364 of
  364 passed (plain and ASan). `test_options` x86/x64 1480/1480, the installer's schema test OK.
- **Live smoke [L, 2026-12-02 19:54-20:04, MC-B's GO #28163]:** `server/evidence/5146/live_5146.sh` on c5h-55-c (mods55,
  EXE 26577625, the branch's server build on d351d20b3 and shell build laid by lay.py, the beta's [Renderer] set,
  `EnableVisualAdditions = 1`, `RoadLayout = 1`, `RoadConnectionLook = RailConnectionLook = 5`), a copy of
  `keep/vp55-saves/HI-KIT-MEDIEVAL-LARGE-55-T200` (turn 200). `conn_any.lua` counted 107 revealed route plots on their
  owner's connection, 3 plain plots on a connection (all on nobody's land: (28,7) and (29,9) on player 13's, (16,21) on
  player 12's) and 115 plain on none. Arm off (key 0): no feed line; at (29,9) the road is two-lane inside both borders and
  a plain single road across the unowned stretch between them (the owner's 0.1b6 picture). Arm on (key 1): server.log
  `feed: RoadConnectionAnyOwner: plot 637 / 812 ... (3 so far)`, and the unowned stretch is drawn two-lane like the owned
  plots on either side. No box, safe stops, autosaves identical by hash. Pictures DIAGNOSTIC, outside git
  (`F:/c5-64bit-work/5146/live/shots/off1.png`, `on1.png`). TRAP met: `lay.py prep` refused ("VP64 exists: not a clean
  start", old failure reports in the instance's VP64 folder); moved aside by a SHA-256 list and put back after `end`
  (runbook 4934's cure).
- **Not done:** a bundle with the bit (one recorded live with the key on); whether stock's 32-bit game shows the same plots
  plain on that save (X3.16 showed it on the 5.4.8 bundles).

### X3.18 A branch off a city connection drawn plain (ticket 5169, impl-5169, account B, 2026-12-03)

Fork #41's second report (an outside player, 2026-12-03, one screenshot, RoadLayout 1 with a two-lane road look): a road
that branches off a connection's two-lane road and is not part of the connection was drawn two-lane from the junction
to the middle of its first edge, then single. The screenshot (read 2026-12-03, kept outside git in
`C:/c5-64bit-work/5169/dl/`) shows exactly that: the doubled stretch is about half a plot long and ends where the plain
plot's own half begins.

- **The rule that gave the branch the look [C, `render/src/extras/roads.cpp` at main 1f2299b7e]:** not in
  `srv_extra_roads.cpp`. That file only turns the feed's record into a band per plot (`RoadMapFromTable`: route state 6 / 7,
  or 0 / 1 with flags bit 5 under `RoadConnectionAnyOwner`, gives `kBandRoadTrade` / `kBandRailTrade`). The generator then
  draws **every piece of a plot in the plot's own band** (`layOut`: `emitPiece(pc, band, ...)` for each piece of
  `piecesOf`). A plot's pieces end on the middles of its edges, so an edge is drawn half in each plot's band: the
  connection plot's half of a branch edge took the look, the branch plot's half was plain. This is also stock's rule (one
  band per plot, X3.16: every curve of a plot in its state's band), and it is right for a connection's end (the look stops
  at the middle of the edge). Second cause: `throughPair` picks the two edges farthest apart, so where a connection turns
  and a road goes straight on, the straight pair (connection edge + branch edge) became the through piece and the
  connection's own continuation a spur.
- **The fix [C, unit tests below]:** only where the plot's kind is drawn in a look of its own (`RoadConnectionLook` /
  `RailConnectionLook` 1-6: `connectionWidth != 1` or `connectionLanes`; new `connectionLookSplits`). On such a plot an
  edge is **along the connection** when its neighbour is in a connection band (road or railroad) or is a city (the DLL's
  set holds no city plot, CvCityConnections.cpp 586-600, so a connection's last edge always ends on one;
  `connectionEdges`). (1) `throughPair` takes a pair of edges along the connection first when the plot has two or more;
  otherwise the old order (separation, railroad tie, hash). (2) Each piece now carries the edges it ends on
  (`Piece::dirs`); `pieceBand` draws a piece that ends only on edges leaving the connection in the plain band of its kind
  (`kBandRoad` / `kBandRail`), a piece that ends on an edge along it in the look (so a connection's end keeps the look up
  to the edge's middle, as before). A plot with no edge along the connection (a lone connection plot between plain ones)
  and stubs and rings are drawn in the look as before. Junction treatments of layout 2 follow the same per-piece rule
  (cross lines, spokes and rosette curves carry their edges; a rosette curve from a connection edge to a branch edge
  keeps the look). (3) A bridge's deck width follows the band its edge is drawn in (`edgeBand`; 0807's `deckScale`), so a
  bridge on the branch's edge keeps the plain deck. (4) `ClearanceMemo`'s key takes the neighbours' city mark (the rule
  reads it).
- **Not changed:** at the defaults (both looks 0, stock's connection band) every piece keeps its plot's band and the
  through pair is the old one, so the output is byte for byte as before (checked below). The trees' cut
  (`RoadFootprint::build`) still reaches the plot band's drawn width for every piece of a connection plot, so it clears a
  little more around a branch's first half than the plain strip needs (it reads only the decals and the map, not the
  pieces' edges; a per-decal band in `RoadDecals` would close it).
- **Failing-first offline cases [C, 2026-12-03]:**
  - `render/tests/extras/roads_test.cpp` `connection_branch_drawn_plain`: per kind (road, railroad) five maps (A a
    straight connection with a three-plot branch, B a connection turning with a road going straight on, C a connection
    ending where a plain road crosses, D a connection into a city with a branch, E a lone connection plot) at each look 1-6:
    every piece of a connection plot measured from its vertices (largest / smallest distance from its own centre line:
    the look's width or the lanes' gap against the plain half width) against the rule above, the through piece following
    the connection, the plain pieces counted (A-D one, E none), and the other kind's look changing nothing.
    `connection_branch_bridge_deck_plain`: map B at road 1.75x, a bridge over the branch's edge keeps deck scale 1, one
    over the connection's edge 1.75. Against main's `roads.cpp`: 46 run, **97 failed checks** (`plot (5,4) piece 4 (edges
    0x02, along the connection 0x09) drawn in the look, want plain`; map B `has 2 edges along the connection and no piece
    joining two`; `bridge over (5,4)-(6,4): deck scale 1.750, want 1.000`); with the fix `c5r_extras_roads` passes
    (`render/build.py --test -R c5r_extras_roads`, every earlier case of the file unchanged).
  - `server/tests/extras/test_extras.cpp` `TestConnectionBranch`: the producer's path from feed records
    (`RoadMapFromTable` + `RoadStyleFor`): a road connection with two plots on nobody's land and branches off one of them
    and off an owned plot, every look 0-6, `RoadConnectionAnyOwner` off and on: on equals byte for byte the table with
    state 6 on those plots; the branch pieces on connection plots plain (off: 1, the branch off the unowned plot leaves a
    plain plot; on: 2). Against main's `roads.cpp`: 217 passed, **12 failed** (`look 1 key off: 0 plain pieces on
    connection plots (want 1), 7 in the look`, each look and key); with the fix 229 / 229 (`run_extras_test.py`;
    `test_roads_producer` 738 / 738 both ways).
- **Byte for byte at the defaults [C, 2026-12-03]:** `server/evidence/5169/build_sameout.py` builds `sameout.cpp` against
  main's (e0a52eff3) and this branch's `roads.cpp` and lays out the 5.4.8 huge bundle's plot table
  (`F:/c5-64bit-work/4940/huge/plots.bin`, 128 x 80) under 14 looks: **the default (1025 decals, 277,728 vertices, hash
  `d4b53c84d5f85791`) and layout 2's four junction treatments at the defaults are identical**; the looks change only
  branch pieces, the decal count never: road looks 1 / 3 / 4 / 6 19 decals on 11 plots, railroad 2 / 5 36 decals on 23
  plots, both at 6 55 on 34, layout 2 ring at 6 132 on 84, rosette at 6 65 on 56. So on that late game 11 of its 167
  road and 23 of its 168 railroad connection plots (X3.13's counts) have a piece that is now drawn plain.
- **Picture [L offline, DIAGNOSTIC, untextured]:** `sameout --demo` + `drawdemo.py` (maps A and B at RoadConnectionLook 6,
  main against the fix, top-down): Visual Checks vc-20261203-161237-workstation-6078, file
  `F:/c5-64bit-work/5169/pictures/branch_before_after.png` (outside git).
- **Builders and rule A [C, 2026-12-03, `server/evidence/5169/allb_5169.sh`]:** server build, `c5r_extras_roads` plain and
  ASan, `run_extras_test.py` plain and ASan, the R13 builders that link the render library (units + runner, unit extras,
  unitfeed, sceneshot --smoke, render tests, forest, fow, overlay, scene shadow, scene bundle, farm fields): all OK.
  Rule A (MC-B's GO #29040): render-host 317, scenebundle-programs 5, scenebundle-py 42, offline-equals-live 18 passed,
  none failed or skipped. Record: `server/evidence/5169/acceptance.txt`.
- **Not verified:** no live run; a bundle recorded with a connection look (none in the library).
- **TRAP met:** editing a bash script while bash is running it breaks the running copy after its current compound command
  (bash reads the file as it goes): phase 1's step finished but its wrapper died with "unexpected EOF". Edit a copy, or
  wait until the run ends.

### X3.19 Tidy roads next to a city join it: the feed's city mark and city edges first (ticket 5173, impl-5173, account B, 2026-12-03)

Fork #44 (an outside player, 2026-12-03, one screenshot, RoadLayout 1 "Tidy"): roads built on the plots around a city
"for mobility" end on their own plots instead of joining the city; the player proposed that a road next to a city always
connects to it, and the MC agreed (D359). The screenshot (read 2026-12-03, outside git in `C:/c5-64bit-work/5173/dl/`)
shows a road plot next to the city whose road stops at the plot's centre.

- **Why [C, main 393e97956]:** two causes, the first the one players saw.
  1. **The product never marked a city.** `PlotRecord` flags bit 4 was never set by the feed (3303 had no pure getter
     for it; srv_feed.h's field comment, X3.6), so `RoadMapFromTable` gave every plot `city = 0` and the generator's hub
     rule (roads.md 2: city edges first, no through piece in a city) never acted on the product path. The city plot (it
     carries a road, X3.7's Tiny note) was an ordinary route plot: with roads on its neighbours the triangles of the
     cluster are "a flower around a route plot", which the ring rule turns into a tree (`ring_around_a_plot_without_route_is_kept`):
     one or two lines through the city's plot and the other neighbours hanging off them, several ending at their centres.
  2. **The rank put straight runs above city edges.** `buildNetwork`'s key had the straight run length in bits 46+ and
     the city bit at 44 (round 2's "straight first", X3.5a). In a triangle (city, n1, n2) with both neighbours on a
     straight road along the city's side, the link n1-n2 sorts first and the spoke that closes the triangle is the edge
     the ring rule drops ("which neighbour test drops it": `faceIsEmpty` on the face the spoke closes, all three plots
     routes). Even with the marks of 4930's dump the huge table (`F:/c5-64bit-work/4940/huge/plots.bin`, 119 cities)
     had **53 of 270** city neighbours with a route without a spoke.
- **The fix [C, unit tests and the huge table]:**
  - `render/src/extras/roads.cpp` `buildNetwork`: the city bit moved above the straight run (`city << 50`). A city's
    edges are tried first in their cluster, so every route plot next to a city keeps its spoke and the link between two
    of the city's neighbours gives way (the triangle with the city in it is empty). No extra ring: the ring rule is
    unchanged (`countEmptyFaces` 0 on every test map and the huge table). A road passing along a city's side now dips
    into the city (it goes n1 -> city -> n2), which is the hub rule's intent. Without a city mark every key is the old one.
  - `server/src/remote/srv_remote_feed.cpp` `ReadPlot` / `GetterMask`: flags bit 4 from `ICvPlot1::IsCity` (audited
    server-only: `CvDllPlot::IsCity` -> `CvPlot::isCity`, `return m_bIsCity;`), with every getter read of a plot
    (snapshot, dirty refresh, the turn change's full refresh, the rolling refresh), **only while `SrvRoadCityMarks()`**
    (`server/src/extras/srv_extra_roads.cpp`: true once a `RoadLayoutProducer` is made, i.e. RoadLayout 1 or 2) and
    **only on a plot the active team has revealed** (the MC's rule on #29174: no information leak). A visible plot's read
    sets or clears the mark; a fogged (revealed, not visible) plot keeps the mark it had (a city founded or razed out of
    sight shows nothing until seen, as the EXE shows the last seen state); a snapshot has no earlier record and takes the
    revealed plot's city as it stands [I: the one leak left: a city founded unseen on a revealed road plot before a save
    shows as a hub after loading that save]. With RoadLayout 0 no producer exists: no `IsCity` call, the records as
    before. Cost: one virtual call per revealed visible plot read (nothing per frame). One line per snapshot:
    `feed: city marks for the road layout's hub rule (ticket 5173): N of M revealed plots read are cities`.
  - The producer re-lays on a change of the mark (`RoadMapFromTable` reads bit 4; its "same table" test compares it).
    Readers of bit 4 besides the generator: `StockRouteClear` keeps the EXE's route stamp on a city plot (its design), and
    the clearance leaves city plots alone (X4b.2's `skippedCity`, now acting). 5169's connection rule already counts a
    city as along the connection.
- **RoadLayout 2 (all connections)** keeps every candidate edge, so the rank changes nothing there (byte for byte below);
  with the mark a city plot under layout 2 becomes a hub (spokes to the centre, no junction treatment), as roads.md
  designed it. **RoadLayout 0** (stock's roads) is untouched: no producer, no mark, no call (the feed test's off arm).
- **Failing-first offline cases [C, 2026-12-03]:**
  - `render/tests/extras/roads_test.cpp` `city_neighbours_join_the_city`: seven hand maps around a city at (8,8) (ring 1;
    the filled disc of radius 2; the disc with six straight roads out; "tangent": the city on a west-east road with a
    second road along its north side; a half ring under a road; a railroad ring 1 with a road ring 2; ring 1 with a road
    along ring 2) plus 12 random maps with six cities each: every route plot next to a city has its spoke, no empty face,
    no group split, every route plot joined; the filled disc a spanning tree; layout 2 has every spoke; the same plots in
    the connection bands (a connection, or `RoadConnectionAnyOwner`'s plots) give the same network and lay out at every
    look 1-6. Against main's `roads.cpp` (`server/evidence/5173/failfirst.sh`): 47 run, **11 failed checks** ("tidy
    tangent: plot (8,9) next to the city (8,8) has no spoke (edges 0x09)", "city edges 0x0D, want 0x0F", and neighbours
    without a spoke on 9 of the 12 random maps); with the fix 47 / 47.
  - `server/tests/feed/test_remote_feed.cpp` `TestCityMarks`: off no `IsCity` call and no bit; on, the snapshot marks the
    visible and the fogged city and not the unexplored one (never asked), 34 reads for 34 revealed plots and the log
    line; in play a visible razed city loses the mark, a fogged razed one keeps it and a city founded on a fogged plot is
    not marked (neither asked); the turn change's full refresh the same; seen, both change; the river bit kept; a layout
    change leaves the mark; no active team: no call, no mark. Against main's `srv_remote_feed.cpp`
    (`server/evidence/5173/failfirst_feed.sh`): 374 passed, **11 failed**; with the change 385 / 385.
- **The huge table [C, `server/evidence/5173/build_sameout.py` on `F:/c5-64bit-work/4940/huge/plots.bin`, main against
  this branch]:** without marks (what the product had) the tidy layout, tidy at looks 6/6, layout 2 and layout 2 ring are
  **byte for byte the same** (tidy hash `dac0c91399025f7e`, 953 decals); with 4930's 119 marks every layout 2 case
  (through, cross, ring, rosette, ring at 6/6) is the same; tidy with marks: neighbours without a spoke 53 / 270 ->
  **0 / 270**, 0 empty faces, 1025 -> 1036 decals, 131 plots whose decals differ (the same at looks 4/4 and 6/6).
- **Picture [L offline, DIAGNOSTIC, untextured]:** `sameout --demo` + `drawdemo.py` (two cities: ring 1 with a road along
  ring 2, and "tangent"; before = main unmarked as the product drew it, after = this branch marked): Visual Checks
  vc-20261203-183821-workstation-15be, file `F:/c5-64bit-work/5173/pictures/city_spokes_before_after.png` (outside git).
  Before: three of the six ring plots end at their centres and one line crosses the city; after: a six-spoke star.
- **Live smoke [L, 2026-12-03 19:01-19:08, MC-B's GO 29199]:** `server/evidence/5173/live_all.sh` (begin, prep, one arm,
  end) on c5h-55-d (mods55, EXE 26577625; this branch's server build on d351d20b3 and its shell build laid by lay.py, the
  beta's [Renderer] set, `EnableVisualAdditions = 1`, `RoadLayout = 1`, looks 0), a copy of
  `keep/vp55-saves/HI-KIT-MEDIEVAL-LARGE-55-T200` (turn 200) by hash. server.log: the producer made at 9.7 s, the load's
  snapshot at 59.2 s (so the marks were on for the first snapshot: the order [I] above holds here) with
  `feed: city marks ... 54 of 1549 revealed plots read are cities`; `city_ring.lua` counted 54 revealed cities, 86
  revealed route neighbours of them. roadlayout: 239 route plots -> 311 decals, 94 edges left out by the ring rule. Shot
  of Barcelona (27,10) (5 route neighbours; Visual Checks vc-20261203-190621-workstation-23a7, DIAGNOSTIC,
  `F:/c5-64bit-work/5173/live2/shots/on.png`, outside git): the roads seen on its neighbouring plots run into the city. No
  box; safe stop; autosaves unchanged by hash; two LOUD lines of the model tap's R3 check (ticket 0789, not the roads).
  TRAP met: the first attempt's `lay.py prep` refused ("VP64 exists: not a clean start": earlier runs' failure reports in
  c5h-55-d's user VP64), and the script's `end` (`lay.py collect`) moved that folder into the work folder; it was put
  back by its SHA-256 list after the second attempt (`server/evidence/5173/putback_vp64.sh`), the instance verified clean.
- **Builders and rule A [C, 2026-12-03, `server/evidence/5173/allb_5173.sh`]:** server build, `c5r_extras_roads` plain and
  ASan, `run_extras_test.py` and `run_remote_feed_test.py` plain and ASan, the R13 builders that link the render library:
  all OK. Rule A (MC-B's GO 29199, head 16572614e): render-host 319, scenebundle-programs 5, scenebundle-py 42,
  offline-equals-live 18 passed, none failed or skipped. Record: `server/evidence/5173/acceptance.txt`.
- **Forts and citadels (the owner's question to the player on #44, 2026-12-03 18:18, no answer by this section):**
  not built. *(2026-12-04: built by ticket 5192, X3.21, as a hub mark of its own on route plots only.)* They would take the same rule by marking their plots as hubs in `RoadMapFromTable` from the plot's
  revealed improvement (`PlotRecord::improvement`, the type ids of `IMPROVEMENT_FORT` / `IMPROVEMENT_CITADEL` read by
  name from the database as `srv_farm_ids.h` does for the farm), either in `PlotIn::city` (spokes, no through piece) or a
  second mark with spokes only; no DLL call needed.
- **Not changed:** `server/src/feed/srv_feed.h`'s field comment ("flags bit 4 (city): never set in 3303") and
  `srv_extra_roads.h`'s ("never set by the feed today") are outside this ticket's files and now out of date: bit 4 is set
  under RoadLayout 1/2 since 5173.

### X3.20 FixFieldsOverRoads: roads over the rice farms' fields (ticket 5175, impl-5175, account B, 2026-12-03)

Fork #45: a road or railroad that crosses a rice farm disappears under its fields. 5174 found it is Vox Populi's own
picture (farm-fields-layout.md 19, `server/evidence/5174/results.txt` [L]: stock VP, the patch with ServerFarmFields 0 and
1, RoadLayout 0 and 1 all the same). The MC chose an [Extras] bugfix key (D255, 5174's option (b)).

- **Cause [C, 5174]:** decals draw in ascending priority. Route curves (Main_Road) 0.7, farm tracks 0.6, fields their
  farm_types.xml variant's own priority (0891): 0.5, Crops_Damage 0.51, and VP's Crops_Asia (`crops_rice_d.dds`, the rice
  paddies; VP's DLL gives a farm on rice Asian art) 0.8. The game's own farm_types.xml has Crops_Asia at 0.5.
- **The key:** `[Extras] FixFieldsOverRoads`, id 54, kCatBugfix, default 1 (D169; kApprovedDefaults), 0 = stock VP byte for
  byte. Installer: a ticked checkbox under EnableBugfixes, the last bugfix row. docs/OPTIONS.md has the player's text.
- **How [C]:** `srvrender::CapFieldPriorities` (`server/src/render/srv_farmfields.{h,cpp}`): every decal that
  `c5r::farmfields::tapClass` calls a field (pass 0, an `@farm_types.xml` albedo) with priority >= 0.7 is set to 0.65 in a
  copy of the set, and the copy's grid is built again (`c5r::decal::buildIndex`). TRAP [C, 2026-12-03, the first run of
  the case below]: a set without a walk draws each tile in the order its grid cell lists, and `buildIndex` writes that
  list already sorted by priority (`DecalGrid`: "in draw order"), so changing a priority in a copy without rebuilding the
  grid changes nothing on screen. A walk's lists are by rank and `decalsForTile` sorts its selection by priority per call
  (0366), so the walk, the points and the area block are carried as they are. 0.65 keeps the rice fields over the
  tracks (0.6) and over a pillaged farm's damage copies (0.51), under every road and railroad. No set is copied when no
  field reaches 0.7 (the game's own farm_types.xml, or a map without rice farms). `FieldPriorityCap` caches one output per
  input set. The scene applies it in `composedDecals` after the roads' and the farms' composes and before the forest's
  (`srv_render_scene.h`), so it covers both ServerFarmFields paths (0: the EXE's tapped fields, 1: the server's own, whose
  producer keeps the file's priorities so `checkDecals`' kPriority invariant is unchanged) and every RoadLayout (the
  server's own route curves are 0.7 too). The EXE's own decal records are never touched (D228: no code write; the EXE
  draws nothing of the world while ServerRenderer = 1, so its order does not matter).
  The EXE's draw sort is not stable above 32 entries (terrain-decals.md 18.3): in a tile with a capped field, equal-priority
  decals of other kinds may come out in another order than stock's. Only tiles with rice fields are affected, and only with
  the key on [I].
- **Plumbing (rule A):** `render_farm_fields_under_routes` (0|1) in server.cfg is a TEST key that wins over the option;
  server.exe writes the value in force into each bundle's render_config; `sceneshot` reads it, absent = 0 (every bundle
  recorded before 5175 drew the game's priorities). Log lines: `render host: farm fields under routes on|off (as the game):
  <why>` at host start, `terrain scene: render_farm_fields_under_routes=N: ...` at scene init, and the totals line
  `field cap totals: sets=.. sets_capped=.. fields_capped=.. last_fields=..` while on.
- **Failing-first offline case [C, 2026-12-03]:** `server/tests/render/farmfields/test_farmfields_producer.cpp`
  `fields_under_routes`: (1) a tap set (ServerFarmFields 0) with a road at 0.7, a Crops_Asia field at 0.8 and one at 0.7,
  a Europe field 0.5, a damage copy 0.51, a track 0.6, a pass-1 decal at 0.8 and another decal at 0.9: key off, the
  scene hands on the tap's set itself; key on, the two fields at 0.65, nothing else moved, in the tile's draw list
  (`decalsForTile`) the rice fields before the road and after the track and the damage copy, one copy per tap set
  (cached), a set with nothing to cap not copied; (2) the server's own fields (ServerFarmFields 1) of 64 Asian-art farms
  with Crops_Asia at 0.8: 1212 rice-field decals at 0.8 with the key off, 0.65 on, the producer's own decals unchanged.
  With the cap off: `FAIL key on: no capped copy`; with the first cap (no grid rebuild): `FAIL key on: a rice field
  still draws after the road`; then 19 / 19, plain and ASan (`server/evidence/5175/failing-first.txt`, `b5175.sh f|fa`).
- **Builders [C, 2026-12-03]:** options x86 / x64 1514 / 1514 and ASan; installer schema 33 passed; server.exe on the
  d351d20b3 pin; shell; 2b 29 / 29; rule A (2026-12-03 22:37-23:26, MC-B's GO #29286): render-host 321, scenebundle-
  programs 5, scenebundle-py 42, offline-equals-live 18 passed, none failed or skipped
  (`server/evidence/5175/b5175.sh`, `acceptance.txt`).
- **Live [L, 2026-12-03 20:40-22:05, c5h-55-c, VP 5.5 mods form, EXE 26577625; 0.1b6h2 laid + the branch's server.exe]:**
  5174's site on four fresh Tiny games: with the key at 1 the road runs over the rice paddies on both ServerFarmFields 1
  and 0; at 0 it disappears under them as in stock VP (5174's arms). Pictures DIAGNOSTIC, Visual Checks issue 5175.
  Driver: `server/evidence/5175/live5175.sh <instance> setup|arms|teardown` (over `drv5175.sh`).
- **TRAP met (live) [L]:** 5174's site reveals plots near the start, which can meet an AI: its first-contact leader screen
  holds CvGame::update, so a main-thread Lua step (the site's pick) never runs, the Lua channel is silent, and the
  harness's `stop` refuses for 300 s (it never forces). Close it by its Goodbye button (0.9448, 0.954 of the window at
  2554 x 1411); `drv5175.sh arm` does so when the pick's result does not come.
- **Not verified:** the totals line `field cap totals` in a live log (the scene writes its totals where the run's stop does
  not reach); a bundle recorded with the key on (rule A runs on the library recorded before it, key absent = 0).

### X3.21 Roads join forts and citadels as cities (ticket 5192, impl-5192, account A, 2026-12-04)

Fork #44, the follow-up of X3.19: the owner asked the player (2026-12-03 18:18) whether a road next to a fort or citadel
should join it as one next to a city does; the player answered "Yes, probably" (2026-12-04 04:43). Design accepted by the
MC on the ticket's thread (#29705, v3 of 5192).

- **The mark [C, this branch]:** `PlotIn::city` is now a hub mark with three values (`roads.h` `kHubNone` 0, `kHubCity` 1,
  `kHubFort` 2). Both hub values take the whole hub rule of the generator: the rank's hub bit (bit 50 since 5173: every
  route plot next to the hub keeps its spoke in its triangle cluster; *corrected 2026-12-19, ticket 5852, X3.28: since then
  two levels, a city's edges above a fort's, so a plot next to a fort and to a city beside that fort keeps the city's spoke
  and loses the fort's; with one bit the straight run decided there and the city's spoke could be dropped*), no through piece (`throughPair`), no junction
  treatment under RoadLayout 2, no leaf curve, not counted as a dead end. Only a city (1) also:
  - ends a city connection (`connectionEdges`, ticket 5169): the DLL's connection set holds no city plot, while a fort on a
    connection is in the set with its own connection band; under the connection looks 1-6 a spoke from a connection plot
    into a fort beside the connection is drawn plain (a branch), into a city in the look. Under Tidy a fort next to two
    plots of a connection takes the connection through it, as a city does (the rank; failing-first case (3) below);
  - takes `cityStop` (a ring around city blocks; 0 in the product);
  - is skipped by the clearance rule (`skippedCity`: city blocks are never a reason to move); a fort's or citadel's model
    is an improvement footprint and is kept clear of as before 5192.
  `checkMap` refuses a mark above 2. The clearance memo key carries the hub kind of each neighbour (`0x40`), so a city and
  a fort neighbour do not share a memo entry; for marks 0 and 1 the key is the old one.
- **Where the mark comes from [C]:** `server/src/extras/srv_extra_roads.cpp` `RoadMapFromTable` sets `kHubFort` on a
  plot whose `PlotRecord::improvement` is a fort or citadel type, **only on a route plot** (band not none) that is not a
  city. A route comes only from `GameplayPlotStateChange` and the same event carries the improvement (srv_feed.h's field
  notes), so the improvement read there is the one the active team has revealed (no information leak; pillaged or not). A
  fort or citadel without a road of its own is **not** joined: the game has no route there, and a road drawn into it would
  show one. Unrevealed plots are skipped as before (`fow` bit 0).
- **The type ids by art define [C]:** `ICvImprovementInfo1` has two pure getters (`proxy/model/pure-methods.tsv`):
  `GetArtDefineTag` and `IsGoody`, so the types are found by their art defines, as the farm's (srv_farm_ids.h):
  `ART_DEF_IMPROVEMENT_FORT` and `ART_DEF_IMPROVEMENT_CITADEL`, read 2026-12-04 from the game's
  `Assets/Gameplay/XML/Terrain/CIV5Improvements.xml` and both expansions' copies (IMPROVEMENT_FORT and IMPROVEMENT_CITADEL
  rows, `<ArtDefineTag>`) [C]. Every type with either tag counts (a mod's improvement drawn as a citadel is a hub too).
  The feed's snapshot loop (`srv_remote_feed.cpp`, the farm's loop) hands each type's tag to
  `SrvRoadHubImprovementTagSeen` (srv_extra_roads.cpp; declared `extern` in the feed, a stub in `test_remote_feed.cpp`):
  **no new DLL call**, one string compare per type and snapshot. The table is only added to [I: one game database per
  server; a mod set change restarts the EXE]; it is published before `SrvFeed::EndSnapshot`, so the producer's first table
  read of a load has it.
- **Only under RoadLayout 1 or 2:** `RoadMapFromTable` runs only in the road layout's producer, which exists only then;
  RoadLayout 0 (the default) draws the EXE's own roads, untouched.
- **Bundles:** `render_roadlayout_state` ("rl1 W H WRAP N i:band:city ...") carries the mark as recorded, now 0, 1 or 2;
  `ParseRoadSpanText` takes 2. Every bundle recorded before 5192 holds only 0 and 1, and for those marks every rule of the
  generator is the old one, so their replay is byte for byte the same (rule A, below). The producer's plot-table line gains
  `; N forts and citadels on roads as hubs (ticket 5192)` only when there is one.
- **Failing-first [C, 2026-12-04]:** `render/tests/extras/roads_test.cpp` `fort_and_citadel_neighbours_join_it` (5173's
  seven maps with the hub a fort: the same spokes, network and decals as with a city; 12 random maps with six forts each;
  map B of 5169 with a hub east of the connection's turn, next to two connection plots: under Tidy the hub's edges rank
  first and the ring rule drops the connection's own edge between those two, so the connection runs through the hub with
  either mark (as a road along a city's side has since 5173) and no piece is plain; under all connections every edge stays,
  and the two spokes into a fort are drawn plain (branches) while a city takes them into the connection (0 plain); a fort
  on the connection itself; cityStop for cities only; the clearance skip for cities only; mark 3 refused). Against main's roads.cpp / roads.h
  (`server/evidence/5192/failfirst.sh`, main's two sources with only the three constant names added to its header, the
  record in `C:/c5-64bit-work/5192/failfirst2`, outside git): base **23 failed checks** (main's `checkMap` refuses the mark:
  "buildNetwork: plot 152 has band 1, city 2" on the seven maps, the same on 9 of the 12 random maps (the other three
  have no hub on a route), 4 in case 3 and one each in cases 4-6), branch passed. TRAP met: the first base run crashed (SEGFAULT) on the empty network of a refused build and lost its buffered
  output; the case now skips a refused build's checks. `server/tests/extras/test_extras.cpp` `TestFortHubs` (the
  table's marks before and after the types are published: the fort and the citadel and a pillaged fort on roads marked, a
  citadel without a road, a farm, a city and an unrevealed fort not; three plots change and nothing else; the fort's six
  spokes; the span text with `:2` round trip, an old text byte for byte, mark 3 refused): against main it does not link
  (no `SrvRoadHubImprovementTagSeen`).
- **Old bundles byte for byte [C, 2026-12-04, `server/evidence/5173/build_sameout.py --base main` on
  `F:/c5-64bit-work/4940/huge/plots.bin`, main's generator against this branch's, log `C:/c5-64bit-work/5192/sameout.log`]:**
  the huge table's marks are 0 / 1 (4930's cities), as in every bundle before 5192: all 12 cases (marked and unmarked;
  tidy at looks 0, 4/4, 6/6; all connections through, cross, ring, rosette, ring at 6/6) **SAME**, 0 plots whose decals
  differ.
- **Builders and rule A [C, 2026-12-04, `server/evidence/5192/allb_5192.sh`, `allb2b_5192.sh`, work folder
  `C:/c5-64bit-work/5192/allb`]:** phase 1: server.exe on d351d20b3 OK (164 s), proxy OK, shell OK. Phase 2a:
  `c5r_extras_roads` plain and ASan (0 ASan reports); `run_extras_test.py` plain and ASan (test_extras 250 / 250,
  test_roads_producer 738 / 738; first run 1 failed check, my own span index, 60 for 64, fixed); `run_remote_feed_test.py`
  plain and ASan OK. Phase 2b (the R13 builders, the render game copy read only): units + runner 7 passed, unit extras
  14 / 14, unitfeed, sceneshot `--smoke`, render tests, forest, fow, overlay, scene shadow, scene bundle, farm fields: all
  OK. TRAP met: a builder chain that must hold "while a rule A is registered" matches the job text of `quietlock.py
  check` ("<ticket> run_all <step>"); the command line it lists is the step's child (`build_render_tests.py`), not
  `run_all.py`, so a match on "run_all.py" misses it (two steps ran beside another ticket's rule A, MC-B #29833). Rule A
  (MC-B's GO #29881, alone, 08:45-09:31, head 08a207319 = this branch with main merged, `--sb-timeout-scale 2`, the C:
  library and mods548-vt): render-host 321 passed, scenebundle-programs 5, scenebundle-py 42, offline-equals-live 17
  passed and 1 xfailed (main's own: 5176's gap note); none failed or skipped.
- **Live smoke [L, 2026-12-04 06:18-06:29, MC-B's GOs #29744 and #29783]:** `server/evidence/5192/live3.sh` (over
  `live_all.sh` / `live_5192.sh`, after 5173's) on c5h-55-c (mods55, EXE 26577625; this branch's server build on
  d351d20b3 and its shell build laid by lay.py, the beta's [Renderer] set, `EnableVisualAdditions = 1`, looks 0), a copy
  of `keep/vp55-saves/HI-KIT-MEDIEVAL-LARGE-55-T200` by hash; arm tidy (`RoadLayout = 1`) and arm all (`RoadLayout = 2`,
  `RoadJunction = 0`). At the load's first table read both arms logged `roadlayout: plot table read (a new load): 87x59
  generation 1, 239 route plots (changed); 7 forts and citadels on roads as hubs (ticket 5192)`, and `fort_site.lua`
  counted the save's own revealed forts and citadels on revealed routes (not cities) by Lua: **7, the same**. So the types
  reached the producer by art define from the snapshot loop, before its first read. In play the script built two sites by
  Lua (site A a fort on a road at (29,11) with roads on its six neighbours; site B a citadel on a road at (29,17) with
  roads W, E and NE; a third site, a fort without a road, found no room within 12 plots of the capital): the next read
  logged 248 route plots and **9** hubs. Shots (DIAGNOSTIC, outside git, `C:/c5-64bit-work/5192/live3/shots/`): Visual
  Checks vc-20261204-062238-workstation-ed4a (tidy, the fort: a six-spoke star into its centre),
  vc-20261204-062256-workstation-1a92 (tidy, the citadel: the three roads run into it),
  vc-20261204-062720-workstation-8301 and vc-20261204-062739-workstation-36ac (all connections, the same sites: the
  spokes and the ring links). No box; per arm only the two LOUD lines of the model tap's R3 check (ticket 0789, not the
  roads). Restore: lay.py restore exit 0, the 72 autosaves unchanged by hash, none new, the save copy out by hash,
  `provision.py verify --quick` clean, claim released.
  TRAPs met: (1) the first attempt's `lay.py prep` refused ("VP64 exists: not a clean start": earlier runs' failure
  reports in c5h-55-c's user VP64), the same as 5173's on c5h-55-d, which I had not read first; the attempt's `end` (`lay.py
  collect`) moved that folder into the work folder, it was listed by SHA-256 (124 files), moved aside again by hash for the
  third attempt and put back by hash at the end (`server/evidence/5192/putback_vp64.sh list|aside|back`). Before a live
  smoke on a c5h-55-* instance, check for a user VP64 folder first. (2) A site search on own land with no feature,
  improvement or resource found 0 sites on this turn-200 save; any visible land plot (an improvement replaced) within
  12 plots, 3 apart, found 2.
- **Reply for the player:** `server/evidence/5192/reply-fork44.md` (D295 form, name-free signature).

### X3.22 Two-lane junctions and rungs between parallel connections (ticket 5244, fork #58, impl-5244, account B, 2026-12-05)

**The report.** Fork #58 (2026-12-05 09:44, 0.1b7, `RoadLayout = 2` with junction Through and the two-lane connection
look; follow-ups 11:24 / 11:28): many intersections "don't merge, or they draw over each other and end too late so they
stick out", "incorrect two lane connections between the upper and lower roads", the overlap shows on Tidy too, and a
connection road stops "in the middle of nowhere" where the connection goes on by river (it should run up to the river and
stop). A trusted player: connection roads should always be drawn as a whole. The screenshots were not read (D308: an
attachment other than VP64's own zips needs the owner's yes; MC-B #31777); reproduced from the words.

**Causes [C, code at main a570d0661; reproduced by the failing-first cases and the count below].**
- **Spurs into the gap.** In junction Through (both layouts) a plot's other edges are spurs that run straight to the hub
  on the through-line's centre line, or (style Line, alone on their side of a straight line) merge into it tangentially.
  With one strip that end lies inside the through strip. With two lanes (0807: lanes 0.4 x the half width, centred 0.6 x
  it either side) the centre line is the gap between the lanes: the spur's square end shows in the gap and its strip
  crosses the near lane; a merging spur's lanes land on the through's lanes, its far lane crossing the near lane and the
  gap. Same on Tidy.
- **Rungs in the look.** 5169's `connectionEdges` counted every drawn edge to a connection plot or a city as along the
  connection. Where two connections run on neighbouring rows, every edge between them is drawn under all connections (some
  under tidy), and each was drawn in the look.

**The fix [C, unit tests below] (render/src/extras/roads.cpp; only where a connection look is on).**
- `connectionEdges` keeps 5169's candidates (now `connectionCandidates`) less the rungs: an edge between two connection
  plots is along the connection only where one of its plots carries the connection on along it (`keepsConnectionEdge`: a
  hub, a plot with two or fewer candidates, or the edge one of the pair its through-line follows, `bestPairIn` over the
  candidates in throughPair's own order) or it ends on a city. Decided from both plots, so both halves of an edge agree. A
  hairpin's turn, a connection's branch (its next plot has two candidates) and a connection's end stay along; a rung
  between two plots that both run on along their rows is drawn plain. Every connection plot keeps its own pair, so a
  connection is drawn as a whole. (Since ticket 5840, 2026-12-19, X3.27: a piece no shortest way between two cities takes is
  no candidate; until then one lying straight ahead of a connection was drawn in the look.) `throughPair` is now `bestPairIn` over the along edges (two or more) or over all edges,
  the same choice as its old loop. `ClearanceMemo`'s key adds the plot's along mask (it reads the neighbours' edges now).
- A through-line drawn with two lanes (styles Straight and Line): its spurs do not merge and stop in its near lane
  (`nearLaneEnd`): cut where the centre line first comes within kLaneCentre x the through's drawn half width of the
  through's centre line, and that end's rows laid along the through-line there (`Piece::backCut`, a mitre in `strip`), so
  every vertex of the spur stays on its own side, out of the gap. A plain spur (a branch, a rung) and a two-lane spur (a
  connection's branch) alike. Through-lines with one strip, the junction treatments Cross / Ring / Rosette and cities:
  unchanged.
- **Not changed: the seams of spurs at bent through-lines (MC-B's note on X4b.3).** A plot with three edges and none
  opposite has its spur on the bend's bisector, where the hub moves along the spur; so without jitter a two-lane spur
  leaves its seam along the edge's line. Measured: every seam between two two-lane pieces turns at most 0.03 degree on the
  junction maps and 0.50 degree on the random maps (lineJitter 3), main and branch alike; X4b.3's table already had 0 lane
  jumps without RoadClearance. Its 17 / 47 older jumps are on plain plots (at most 0.8 samples); their cause is still [I].
  A guard case keeps two-lane seams within 1 degree.
- **The road up to the river (part 3, done 2026-12-06 after 5241's merge; was "open, waits for 5241" until then).**
  **Corrected 2026-12-18 (ticket 5763, X3.26): this rule never acted in a game.** `RoadMapFromTable` marked a river edge
  only between two route plots, and the rule needs one towards a plot without a route; only its unit tests, which set the
  bits by hand, passed. Since 5763 the producer marks every river edge of a route plot, and the rule is wider. (Until then
  this entry read as working.) The
  DLL's connection search also goes by river (X3.13: `bUseRivers`), and only route plots are drawn, so such a connection's
  last route plot is a dead end next to the river and its road stopped at that plot's centre. Under a connection look
  (`connectionLookSplits`), a connection plot that is not a hub, has one drawn edge, no other route neighbour (a run the
  ring rule cut short keeps its hook) and a river on another of its edges (`riverOn`, 5241's `PlotIn::river`) now runs on
  through its pass point to the river edge most nearly ahead and stops `riverGap` short of that edge's middle, the bank
  where 5241's crossings stop (`riverDeadEnd`, `roundedLegs`: straight legs, the turn rounded as a through piece's; the
  piece keeps only its drawn edge in `dirs`). No bridge is placed (the river edge is not a drawn edge); two lanes stay
  open to the bank. Looks 0, plain roads, plots without river data (every bundle recorded before 5241) and styles Spline:
  unchanged.

**Failing-first offline cases [C, 2026-12-05].**
- `render/tests/extras/roads_test.cpp` (a block at the end): `two_lane_spur_ends_in_the_near_lane` (two junction maps:
  a connection with a connection branch, a merging plain branch and a plain crossing road; three connections meeting at
  120 degrees; road and railroad, tidy and all + Through, looks 4-6, lineJitter 0 and 3: on every plot whose through piece
  has two lanes, no spur vertex nearer its centre line than the gap's edge or on the far side, the junction end no farther
  out than the outer edge, no overshoot); `connection_rungs_drawn_plain` (a hairpin and two city-to-city connections on
  neighbouring rows, looks 1-6, tidy and all: the rungs between inner plots plain, rows and city edges in the look, the
  hairpin's turn and a connection branch in the look); `two_lane_spurs_meet_on_the_seams` (the guard above);
  `two_lane_junctions_on_random_maps` (8 random maps, all or a third of the plots connections, tidy and all, looks 4 and
  6, jitter 0 and 3: 4,808 spurs, 5,800 two-lane seams, 0 overshoots). Against main's roads.cpp: 53 run, **158 failed
  checks** (`plot (6,4) spur 13: nearest vertex -3.19 from the through's centre (gap edge 0.64)`, `rung (5,4)-(5,5) half
  on (5,4) drawn in the look`); with the fix 53 run, 0 failed.
- `server/tests/extras/test_extras.cpp` `TestConnectionRungs`: the producer's path (RoadMapFromTable + RoadStyleFor), two
  road connections on rows 4 and 5, layouts 1 and 2, looks 1-6. Against main's roads.cpp: 275 passed, **6 failed**
  (`layout 2 look 1: 22 of 22 rung pieces in the look (want 0)`, each look); with the fix 281 / 281
  (`run_extras_test.py`), `test_roads_producer` 738 / 738 both ways.

**Counts on the 5.4.8 huge bundle [C, 2026-12-05 22:2x, `server/evidence/5244/build_count5244.py --base origin/main
--plots F:/c5-64bit-work/4940/huge/plots.bin`; 784 route plots, product style Line, fillet and merge 22].** Whole-output
hashes **identical** for the defaults (tidy, and all connections with each junction treatment, jitter 0 and 3) and for a
wider look without lanes on tidy (road 1.75x); the counts (spurs on two-lane through-lines / of them into the gap, worst
depth; edges between two connection plots of one kind, in the look / plain, mixed always 0):

| Look | main | branch |
|---|---|---|
| tidy, both two lanes 1x | 48 / 48, 5.16 samples; 233 / 0 | 48 / 0; 233 / 0 |
| tidy, both two lanes 1.75x | 48 / 48, 9.03; 233 / 0 | 48 / 0; 233 / 0 |
| all + Through, both 1.75x wide (no lanes) | -; 280 / 0 | -; 257 / 23 |
| all + Through, both two lanes 1x or 1.75x | 279 / 279, up to 9.03; 280 / 0 | 279 / 0; 257 / 23 |

So on that late game every two-lane T junction drew into the gap, and under all connections 23 of its 280 connection edges
were rungs. (With lineJitter the edge middles move, so the tool finds only 26 edges there: the jitter row is not counted.)

**Commands (2026-12-05, workstation, each through `quietlock.py run`):**
```
python -I render/build.py --config Release --target c5r_extras_roads --build-dir <F: dir>; <F: dir>/tests/extras/c5r_extras_roads.exe
python -I render/build.py --asan --build-dir <F: dir> --test -R c5r_extras_roads
python -I server/tests/extras/run_extras_test.py --out <dir> [--asan]
python -I server/evidence/5244/build_count5244.py --base <rev> --plots <PLOTS.bin> --out <dir>
```
- **Not verified:** no live run and no picture (a connection look on a recorded bundle does not exist; looks 0 are
  byte-equal, so no rule A); the reporter's own map shapes (screenshots not read).

**After 5241's merge and part 3 [C, 2026-12-06 00:5x-02:xx, main 59a63d9bb merged; work on C: while F: was full].**
- `connection_road_runs_on_to_the_river` (roads_test.cpp, the 5244 block): a road or railroad connection from a city
  along row 4 ending at (6,4), river edges east, north-east, both, or none; tidy and all; looks 0-6; a plain road with the
  same rivers. Against the merged roads.cpp: 55 run, **72 failed checks** (`the free end 32.00 from the river edge's
  middle (want riverGap 5.00)`); with part 3: 55 run, 0 failed. Looks 0, the plain road and no river: byte-equal to the
  layout without the river bit; every other decal unchanged; 0 overshoots (5241's bank ends).
- `run_extras_test.py` plain and `--asan`: OK. `c5r_extras_roads` under MSVC ASan (`render/build.py --asan --test -R
  c5r_extras_roads`): passed, 0 ASan reports, 1,618 s (the file's existing cases take nearly all of it: the Release run
  is 65 s with or without the 5244 block).
- The gate again, base main 9711c2baa (5241 in; the road files as at its merge 59a63d9bb): on the huge table (C5RP v1) and on 5241's `huge_rivers.bin` (C5RP v2,
  copied to `C:/c5-64bit-work/5244/`), every look 0 **SAME** (tidy; all with each junction; jitter 3) and tidy road 1.75x
  SAME. On the rivers table: two-lane spurs into the gap 35 / 35 -> 0 (tidy) and 186 / 186 -> 0 (all; fewer found than on
  v1 because 5241's bank cuts break the seam match the tool finds through-lines by), rungs in the look 17 -> 0 of 251.
  **No connection dead end next to a river on that save** (riverEnds 0), so part 3 is shown by the unit test only. The
  tool's "mixed" 37 / 39 there, base and branch alike, are 5241's bank ends: their two lanes close into one track, so the
  tool's lane test reads that half as plain (a measuring artefact, not a mixed edge).

### X3.23 A city's own plot: its spokes in the connection look (ticket 5354, fork #58's follow-up, impl-5354, account B, 2026-12-07)

**The report.** Fork #58 (2026-12-07 15:42, after 5244's merge on 2026-12-06): with the two-lane connection look the
road pieces on a city's own plot are still drawn single lane, and some of them can be seen under or beside the city. A
connection that reaches a city should either merge into the city's road (end inside its footprint, no single-lane stub
visible) or go on in two lanes up to the centre. The screenshot on the issue was not read (D308: an attachment other than
VP64's own zips needs the owner's yes); worked from the words.

**Cause [C, code at main 0542220973; reproduced by the failing-first cases below].** A city plot's band is the plain one:
the DLL's connection set holds no city plot (`CvCityConnections.cpp` 586-600, `!pPlot->isCity()`) and
`CvPlot::updateLayout` (CvPlot.cpp 14231-14261, pin a2627c8ac) sends `ROAD_TRADE_ROUTE` / `RR_TRADE_ROUTE` only where
`IsCityConnection()` holds, so a city plot with a road arrives as route state `ROAD_REGULAR` / `RR_REGULAR` (`kBandRoad` /
`kBandRail`). `layOut` draws every piece in `pieceBand`, which returned the plot's own band wherever the plot's band has no
look (`connectionLookSplits` false), so each spoke of a city (a hub since 5173: one spoke per drawn edge, from the edge's
middle to the pass point; `cityStop` 0 in the product) was a plain single strip: where a two-lane connection arrived it
ran on as one strip in the gap's place between the lanes, and where the city's blocks do not cover the plot's edge region
that stub showed.

**The stock reference (D66) [C for the DLL side, I for the picture].** Stock draws the same plain band on the city plot:
the connection's last plot in the connection band, the city's own half of the edge and its road to the centre in the
plain band (route states as above), the route curves running into the city plot under its blocks (X4b.1: 13-14 of 15
city plots in view). At stock's width the two bands are the same width, so in stock the connection reads as one road
that runs on unbroken to the city's centre. The rule chosen follows that picture: **the connection goes on in its look up
to the centre** (the ticket's second option), not "ends at the city's footprint", which stock never does.

**The fix [C, unit tests below] (`render/src/extras/roads.cpp`; only where a connection look is on).**
- `cityConnectionEdges(c, x, y)`: on a city plot (hub mark 1) whose kind's look is on (`cityLookBand`: a plain road city
  takes the road look, a plain railroad city the railroad look), the drawn edges to a connection plot whose look is on and
  whose edge back to the city is along its connection (`connectionEdges` of that plot: a connection's last edge always
  is, the city ending it). 0 on every other plot.
- `pieceBand`: a piece of a plain road or railroad plot ending on such an edge is drawn in `cityLookBand` (wider, or two
  lanes, up to the centre as before). Every other spoke keeps the plain band: a plain road into the same city, a spoke
  to a connection whose look is off, every spoke of a city whose kind's look is off.
- `edgeBand` (the bridge deck's band) reads the same rule; `memoKey` adds the city edges to its along byte (0 elsewhere;
  the clearance rule leaves city plots alone).
- Not changed: the trees' cut (`RoadFootprint::build`) keeps the plot's band, so on a city plot it is cut at the plain
  width [I: no trees stand under a city's blocks]; a city plot that itself carries a connection band (only in hand-made
  maps; the DLL never sends one) keeps 5169's rule; pillaged city plots keep their band; styles and junction treatments
  are unchanged (a city never takes one).
- **A road connection into a railroad city** (the city plot's route is a railroad) takes the railroad look, and stays
  plain when only the road look is on: the city's own kind decides, as stock's route state on that plot does. Stock
  shows the same change of kind at that seam (road connection band, then the city's railroad).

**Failing-first offline cases [C, 2026-12-07 18:2x, `server/evidence/5354/failfirst.sh`, main's roads.cpp swapped in
and restored by SHA-256].** `render/tests/extras/roads_test.cpp`, the 5354 block at the end:
- `city_tile_spokes_continue_the_connection_look`: a city at (7,5) on a 16 x 12 map with one connection (west), two (west
  and east), four (east, north-west, west, south-east), and a connection from the west with a plain road from the
  north-west beside it; road and railroad; tidy and all; lineJitter 0 and 3; looks 0-6. Every drawn edge of the city has
  one spoke from its middle to the centre (within 0.5 + lineJitter); a spoke to a connection plot whose own piece there
  is in its look is in the look of the city's kind; every other spoke plain and byte for byte the spoke of looks 0; at
  looks 1-6 exactly one spoke per connection in the look (1, 2, 4, 1); looks 0 byte-equal; 0 overshoots.
- `city_tile_spokes_on_random_maps`: the 8 random maps of 5244 (six cities each; all or a third of the plots
  connections), tidy and all, jitter 0 and 3, looks 1/1, 3/3, 4/4, 6/6, 6/0, 0/6: the same rule; 1,020 city spokes, 416
  in the look.
- Against main's roads.cpp: 57 run, **509 failed checks** (`kind 0 map 0 tidy jitter 0 look 1: city (7,5) spoke 3 to
  (6,5) (band 3): found, inner end 0.00 from the centre, drawn plain, want in the look`; 0 of 504 and 0 of 1,020 spokes in
  the look); with the fix 57 run, 0 failed (504 spokes, 384 in the look). The other 55 cases pass both ways.
- `run_extras_test.py` (the producer's path, 5244's `TestConnectionRungs` with its city ends among them): test_extras
  418 / 418, test_roads_producer 738 / 738, OK.
- `c5r_extras_roads` under MSVC ASan (`render/build.py --asan --test -R c5r_extras_roads`): passed, 0 ASan reports,
  1,270 s, peak commit 406 MB (2026-12-07 18:33-18:55). Record: `server/evidence/5354/acceptance.txt`.

**Counts on the 5.4.8 huge bundle [C, 2026-12-07 18:2x, `server/evidence/5354/counts.sh` = `build_count5354.py --base
08eecca4a` on `F:/c5-64bit-work/4940/huge/plots.bin` (C5RP v1) and 5241's `F:/c5-64bit-work/5241/stock/huge_rivers.bin`
(C5RP v2); product style Line, fillet and merge 22; 107 city plots with a plain route band and a drawn edge].**
Whole-output hashes **SAME** for every look 0 (tidy; all with Through, Cross, Ring, Rosette; all with jitter 3) on both
tables. City spokes on which a connection in its look arrives (`conn`), drawn plain on main ("stubs") and on the branch:

| Look (road / rail) | huge v1: spokes 270 | rivers v2: spokes 224 |
|---|---|---|
| tidy 3 / 0 (road 1.75x) | 54 stubs -> 0 (14 road connections into railroad cities stay plain: rail look off) | 43 -> 0 (13) |
| tidy 0 / 6 (rail two lanes 1.75x) | 76 -> 0 | 62 -> 0 |
| tidy 3/3, 4/4, 6/6 | 144 -> 0 | 118 -> 0 |
| all + Through 3/3, 4/4, 6/6 | 144 -> 0 | 118 -> 0 |

So on that late game every connection that reached a city ended in a plain single strip on the city's plot (144 spokes
with both looks on); none does now, and no spoke without an arriving connection is drawn in a look (plainLook 0). The
rivers table has fewer spokes counted because 5241's bank cuts move the ends of the river-crossing spokes off the edge's
middle. TRAP met (the tool, not the layout): a neighbour's piece whose far end is cut at a river bank closes its two lanes
into one track there (5241), and a lane test over the whole piece reads it as plain (12 such on the rivers table); the
tool reads the look within 8 iso samples of the edge's middle.

**Commands (2026-12-07, workstation, MC's plain GAP #35475, each through `quietlock.py run`):**
```
bash server/evidence/5354/failfirst.sh C:/c5-64bit-work/5354/ff      # BASE=<rev> BUILD=<tree>; restores roads.cpp by hash
bash server/evidence/5354/counts.sh                                  # BASE=<rev>; outputs C:/c5-64bit-work/5354/count-*.txt
python -I server/tests/extras/run_extras_test.py --out <dir>
python -I render/build.py --asan --build-dir <dir> --test -R c5r_extras_roads
```
- **Not verified:** no live run and no picture (a connection look on a recorded bundle does not exist; looks 0 are
  byte-equal, so no rule A); the reporter's screenshot not read; whether the city's blocks hide the two-lane spokes'
  meeting at the centre [I: they meet where the blocks stand, as stock's plain spokes do].

### X3.24 Two lanes into a one-lane road, and a connection's turn inside a fort (ticket 5698, fork #103, impl-5698, account A, 2026-12-17)

**The report.** Fork #103 (2026-12-17 12:06 EST, a trusted reporter, VP 5.5.1 with EUI, 0.1b9, `RoadLayout = 1` (Tidy)
with the two-lane connection look; a screenshot, no save): (1) "the 2-lane to 1-lane connection does not yet merge and
just ends", while over bridges the lanes merge correctly (5241's close at a river bank, X4c); (2) "the sudden turn inside
the fort is not correctly joined (looks a bit like #54, but there isn't RoadClearance enabled)". The screenshot was not
opened (D323: a player's attachment needs the owner's yes); worked from the words.

**Causes [C, code at main 782e615ff].**
- (1) A connection piece drawn with two lanes (looks 4-6) runs in its look up to the edge's middle wherever the edge is
  along its connection or the piece's other end is (`pieceBand`, 5169), and `strip` draws both lanes to the end with the
  end cut square. Where the neighbour draws its half of that edge as one strip, the two lanes stop square on the seam
  beside the one strip: a plain road the connection goes on as, above all a connection's plots on land nobody owns or
  another player's land (the DLL hands them the plain route state, X3.16; with `RoadConnectionAnyOwner = 0`, the default),
  a city spoke whose kind has no look on (X3.23), a pillaged route, the other kind's connection with its look off. Only a
  river bank end (`Piece::bank`, 5241) closed the lanes into one track.
- (2) A fort or citadel on a route is a hub (5192, X3.21): its edges rank first (every route neighbour keeps its spoke) and
  it has no through piece (`throughPair` returns none for any hub mark), so each edge is a straight spoke ending square at
  its centre. A fort on a connection is in the DLL's set (its own connection band). Where the connection turns by 120
  degrees through the fort (its two edges next to each other) the two neighbours are neighbours too; the hub rank keeps
  both of the fort's edges and the ring rule drops the corner's own edge, so the connection must turn inside the fort:
  two square spoke ends at one point (four lane ends with two lanes; at 60 degrees too, less), the notch on the outside
  of the turn. Why the player sees a "sudden turn inside the fort" that a road plot would not show: a road plot at the
  same corner keeps the corner edge by the straight-run rank instead and has a fillet anyway [I: from the rank's order,
  section 4a of docs/extras/roads.md; not counted on a map].

**The fix [C, code; unit tests below] (`render/src/extras/roads.cpp`; RoadLayout 1/2 only).**
- (1) `laneSeams` (called by `layOut` for each piece, with its `pieceBand`): a piece drawn with two lanes whose end lies on
  the middle of a drawn edge (as `halfEdge` ends it) where the neighbour's half is one strip (`edgeBand` of the neighbour
  for the opposite edge has no lanes) gets `Piece::narrow` for that end and `narrowHalf` = the neighbour's drawn half
  width. `strip` closes the lanes towards such an end exactly as towards a bank (lane centres' share of kLaneCentre by the
  same smoothstep, one track over the last kLaneMergeHold = 2, open after kLaneMergeLength = 12 more), and the track's
  half width goes from kLaneHalf x the drawn half width to the neighbour's (kept within kLaneHalf .. 1 x the drawn half
  width), so the one track at the seam is exactly as wide as the one-lane road it runs into. Seams where both halves have
  lanes, pieces without lanes and bank ends: unchanged (the per-point half width is kLaneHalf x the half width there, bit
  for bit as before).
- (2) `throughPair`: a fort or citadel (hub mark 2) whose own band is a connection drawn in a look of its own
  (`connectionLookSplits`: RoadConnectionLook / RailConnectionLook not 0 for its kind) is drawn as any road plot: one
  through piece from edge to edge with the turn rounded (filletRadius, legs shortened to 85 % of the shorter), its other
  edges spurs (a plain road off it ends in a two-lane through's near lane, 5244). The network (the hub rank), the
  connection rules (a fort's every connection edge is along) and the clearance rule are unchanged; no junction treatment
  (as 5192). A plain fort, and every fort at looks 0, stays a hub with its spokes: 5192's case (1) (fort = city at the
  defaults, byte for byte) stands. Not changed: a plain road's 120-degree turn inside a plain fort keeps its two spokes
  (one strip of 2.27; the notch is about 3.9 iso samples wide) [I: whether it shows inside the fort's walls not looked at].

**Tests [C, run 2026-12-17 16:17-16:31 EST by impl-5698b, account B, desk SLOT 70 of #46202; results below the
list].** `render/tests/extras/roads_test.cpp`, the 5698 block at the end:
- `two_lane_connection_narrows_into_a_one_lane_road`: five merge maps (a connection going on straight as a plain road;
  turning into a plain road; ending at a plain crossing road; one connection plot between plain roads; a connection into a
  city of the other kind with that kind's look off), road and railroad, tidy and all, lineJitter 0 and 3, looks 0-6: at
  looks 4-6 every seam of a two-lane piece with a one-strip half has an end row on the centre line and as wide as the
  neighbour's strip, every two-lane seam keeps the gap, the pieces longer than 40 are two lanes in the middle; looks 0-3
  keep the full drawn width at the end; 0 overshoots. Against main's roads.cpp it must fail (the end row there is the two
  lanes: 0.2 to 1 x the half width).
- `two_lane_merges_on_random_maps`: 5244's 8 random maps (cities among them), tidy and all, jitter 0 and 3, looks 4/4,
  6/6, 6/0, 0/5.
- `connection_turns_inside_a_fort_joined`: a connection through a fort at (6,4) turning by 120 (out north-west), 60 or 0
  degrees, with and without a plain road off the fort, road and railroad, tidy and all, jitter 0 and 3, looks 0-6: at
  looks 1-6 one fort piece ends on both of the connection's edges, in the connection band, turning at most 20 degrees per
  step of its line, 5244's spur rule holds, no lanes narrowed; at looks 0 byte for byte the layout with a city's mark; the
  same roads all plain through a fort byte for byte a city's. Against main it must fail (no fort piece joins two edges).
- **Two shared classifiers changed (MC #46138 widened the touches):** `inConnectionLook` in roads_test.cpp (5169's, used
  by 5244's and 5354's cases) and `PieceSpread` in `server/tests/extras/test_extras.cpp` (TestConnectionBranch and
  TestConnectionRungs) read a two-lane piece as plain when any vertex lies near its centre line, so a narrowed end read
  plain. `PieceSpread` skips the vertices within kLaneMergeHold + kLaneMergeLength + 0.5 of either end of a piece longer
  than twice that plus 5 (TestConnectionBranch's "off" case is fork #103's shape: (3,4) and (6,4) end the connection at
  unowned plots). `inConnectionLook` **(corrected 2026-12-17 16:2x, impl-5698b; it first had the same rule as
  PieceSpread)** skips the vertices within that distance of a CLOSED end only (an end where a vertex within one sample of
  it lies nearer the line than the classifier's own limit, 0.5 x (kLaneCentre - kLaneHalf) x the drawn half width), on
  any piece where a vertex is left, else it reads the whole piece as before. Why: with the first rule, 5244's
  `connection_rungs_drawn_plain` failed on the branch (map P of railroads, all, looks 4-6: the halves (3,4) edge 1,
  (4,4) edge 2, (10,4) edge 1, (11,4) edge 2 "drawn 0"): there the railroad connection turns sharply into a city whose
  band is a road (the test's map), the fix closes the two lanes into the road's one track (as intended), and those
  turn pieces are shorter than 34, so the narrowed end was read. Reading a subset of the vertices can only raise the
  smallest distance, so a piece in the look stays in it, and a one-strip piece (both ends "closed") keeps its centre row
  in the middle or is read whole.

**Results [C, 2026-12-17, workstation, Release, branch task-5698 at 619de7163 with main 1c8f27efd merged].**
- `server/evidence/5698/failfirst.sh`: the base 782e615ff's roads.cpp with the branch's tests: 57 passed, the three 5698
  cases FAILED (537 failed checks: end rows "0.64 .. 3.19 across, want one track of 2.27" at look 4, 1.12 .. 5.58 at look
  6; "fort turns joined: 0"); the branch: **60 run, 0 failed**; "seams checked: 912, narrowed into one strip: 144",
  random maps "18812 seams checked, 1680 narrowed into one strip", "fort turns joined: 288". roads.cpp put back by
  SHA-256 (23e1e5f4...).
- **No older test's count moves:** main's own roads_test.cpp with the base roads.cpp (07270e186's test file, built into
  its own tree) printed every line of the 57 older cases exactly as the branch's run does (diff of the two outputs: only
  the 5698 block); `run_extras_test.py` on the branch and on main's test_extras.cpp with the base roads.cpp: the same
  lines, test_extras 418 passed, test_roads_producer 738 passed. 5169's, 5192's, 5244's and 5354's cases are unchanged
  in the file (only the shared helper above changed).
- Count tool on `F:/c5-64bit-work/4940/huge/plots.bin` against 782e615ff: every look without lanes SAME (default,
  all-default, all-cross, all-ring, all-rosette, all-default-j3, tidy-road3, tidy-both3, all-both3); two-lane ends at
  one-strip seams open -> merged: tidy-both4 22, tidy-both6 22, tidy-road6 40, tidy-rail6 30, all-both4 12, all-both6
  12 (open 0 left); forts on connections in the table: 0. `build_count5698: OK`.
- ASan (desk SLOT 71, 16:31-16:58): `c5r_extras_roads` under MSVC ASan passed, 0 ASan reports, 1,229 s, peak commit
  401 MB; `run_extras_test.py --asan` OK. TRAP [L]: the full `--asan` render tree on main 1c8f27efd stops at
  `render/src/bakeresidency/residency.cpp(424)` C4456 under cl /WX (5612's nested `k`; clang-cl does not warn): build
  with `CL=-wd4456` (runbook 1.6 has the same flag for 5677's test). Renamed in 5643's efa3892ca (2026-12-18): not needed once that is merged.
- Builds (desk SLOT 72, 16:58-17:01): `VP64Server.exe` of beta 9's repository cut 33d1bd37b with the branch's
  `render/src/extras` diff, against a copy of the x64 source at cd49e5a20 (the cut's own lock, fingerprint `965bd0ba...`
  matches) and `F:/c5-64bit-work/keep/pin-cd49e5a20-release-pgo`, `--no-proxy`: `build_server: OK in 99 s`, SHA-256
  `f5a5aee3ebc98a6d...`; the branch's shell build: `BUILD OK`.

**Live look [L, 2026-12-17 17:02-17:29 EST, desk SLOT 73, impl-5698b].** c5h-551-a (VP 5.5.1 in the mods form, cp, vp,
eui; EXE build 26577625, stamp 0x6AF3837D; C:; hidden, D63), the 0.1b9 installer (`8d452f03...`) laid over VP 5.5.1's own
release DLL (`68737006...`, put in by `provision.py set-dll` and back to the copy's -ia DLL `5b131612...` at the end),
`EnableVisualAdditions = 1`, `RoadLayout = 1` (Tidy), `RoadConnectionLook = RailConnectionLook = 6` (two lanes at 1.75x),
`RoadClearance` and `RoadConnectionAnyOwner` 0 (the defaults; the reporter had clearance off). Asset set: the copy's own
install (no Vibrant Textures choice made; both arms the same). A new Tiny Continents game (1 AI), the scene built by
Lua (`server/evidence/5698/site5698.lua`, a test game): capital (9,22), a road east three plots to a fort at (12,22),
a 60-degree turn there, on north-east to a second city at (14,27); one turn forced so the DLL fills the connection set
(`IsCityConnection` true on every road plot but the cities); (13,25) and the plots next to it nobody's (handed over plain,
X3.16), so the two-lane connection meets one-strip road halves at two seams. Saved as a test copy, then the same save
in both arms:
- **0.1b9 as shipped** (its own `VP64Server.exe` `b293b7df...`): the fort's two edges end as two-lane spokes square at
  its centre, four loose lane ends inside the walls (the "sudden turn not joined", case 2); at both seams the two lanes
  stop square beside the one-strip road (case 1). Visual Checks vc-20261217-172351-workstation-2d4e (fort),
  vc-20261217-172421-workstation-1825 (seams).
- **The branch's server** (swapped in by hash): one rounded two-lane piece turns through the fort; at both seams the
  two lanes close into one track as wide as the plain road. vc-20261217-172716-workstation-8d69 (fort),
  vc-20261217-172739-workstation-4786 (seams). Pictures DIAGNOSTIC (a scene built by Lua; the full shipped system
  otherwise, with one binary swapped).
- Both arms show a grey checker patch in the bottom-right corner of the seam picture (sea at the map's edge, the same
  in both; not from the roads) [I: a not yet baked or unrevealed tile; not looked into].
- Back by SHA-256: VP64Server.exe, VP64Options.ini, the CP DLL (= rest), 40 autosaves (snapshot equal); the two scene
  saves moved out into the run folder; remover exit 0 (differences only under Logs and cache); `verify --quick` ok (its
  two warnings, the user VP64 folder of 2026-12-10 and a stats.db journal of 2026-12-09, were there before); claim
  released, `leftovers` clean. Run folder (outside git): `C:/c5-64bit-work/5698/run/inst-c5h-551-a/` (shots, logs of
  each arm, lua.txt).
- TRAPS met [L]: (1) `cli.py launch` from a worktree needs `C5_HARNESS_BIN` (the main checkout's
  `tools/harness/native/bin`); (2) the 0.1b9 installer refuses the copy's -ia DLL ("not one of a Vox Populi release",
  exit 7): lay VP's own DLL first (5523's form); (3) revealing plots with `ChangeVisibilityCount` met the AI and its
  greeting held CvGame::update (the Lua channel silent): arm `tools/harness/diplo.py arm --instance` after every load,
  and Goodbye on EUI's leader screen is a posted click at (0.945, 0.954); (4) the connection set is filled only at a
  turn's start, and `turns.py end` stayed on ENDTURN_BLOCKING_PRODUCTION after the cities' orders were pushed by Lua:
  `Game.DoControl(GameInfoTypes.CONTROL_FORCEENDTURN)` on the main thread ended it.
- Count tool: `server/evidence/5698/build_count5698.py` (count5698.cpp: whole-output hashes per look against a base
  revision, and the two-lane ends at one-strip seams still open or merged) on the huge tables; the looks without lanes
  must be SAME where the table has no fort on a connection (the 5.4.8 huge bundle's marks are 0/1).

**Commands (each step through the quiet lock's gate):** `bash <copy of server/evidence/5698/b5698.sh> ff|asan|prep|rel`
(ff: failfirst.sh, run_extras_test.py, the count tool; asan: `render/build.py --asan -R c5r_extras_roads` and
`run_extras_test.py --asan`; prep: beta 9's cut 33d1bd37b with the branch's `render/src/extras` diff and a copy of the
x64 source at cd49e5a20; rel: that tree's server.exe against `F:/c5-64bit-work/keep/pin-cd49e5a20-release-pgo`, the
cut's own lock, `--no-proxy`, then the shell build). TRAP [L]: `git diff <base> HEAD -- render/src` on a branch with
main merged also carries main's newer render changes (here 5677's terrain files) into a release tree: limit the diff to
the files of the fix. A comparison build of main's test file: swap the file in the worktree, build into its own tree,
`git checkout HEAD --` it back (`git archive` of `render/` alone fails at the EXE header: the catalogue is outside it).
The live look: `server/evidence/5698/live5698.sh <instance> <dir of the built VP64Server.exe>` over `drv5698.sh`.
- **Not verified:** the reporter's own map (no save; the screenshot not opened, D323); a 120-degree turn through a fort
  live (the unit case covers it; the game's connection path does not make that shape by itself); a citadel live.

### X3.25 Tidy never ends a city connection mid-way: two equally long ways round (ticket 5759, fork #103, impl-5759, account B, 2026-12-18)

**The report.** Fork #103 (2026-12-18, the trusted reporter of X3.24, 0.1b9h1, `RoadLayout = 1`): a city connection stops at
a tile; "the two tiles are equidistant, and both get city-connection status, but only 1 route is drawn due to Tidy"; "when
the connection is completed to the east it corrects". Two pictures, not opened (D323); worked from the words.

**Cause [C, code at main b400ad413; unit test].** `render/src/extras/roads.cpp`, `buildNetwork`: an edge of a triangle
cluster is refused when the face it closes holds no plot without a route (lines 754-768, `faceIsEmpty`), so a region of
route plots is always a tree; the rank (lines 626-659) reads the city mark, the straight run, road or railroad, the
triangles and a hash, never the connection band. Four plots A, X1, X2, B with X1 and X2 next to each other and both next to
A and B hold a ring of four edges round nothing: three are drawn, and X1 or X2 keeps one edge. Which one falls to the hash
(both edges have no straight run behind them, one triangle each).
- Both tiles are in the set because the DLL marks one shortest path per PAIR of cities (`CvCityConnections::UpdateRouteInfo`,
  `GetPath` for every i < j, `m_plotsWithConnectionToCapital`) [C, read in the x64 source at 1ce8dcba5]: two pairs, or the
  two directions of search, may take different ones of two equally long ways.
- Not the drawing: with the edge in the network, pieces, seams and looks of 5169-5698 are right without a change.
- "Completed to the east it corrects" [C for the generator's side]: a road led on from the tile where it ended lengthens the
  straight run through X1-X2, so the tree becomes A, X1, X2, B in one line with the branch leaving from it, and no plot
  ends. This holds for the rhombus only (two tiles); with two rows of three or more the other row's end stays open. So
  the reported case is most likely the rhombus [I: the pictures were not opened].

**The fix [C, code].** After the ring rule, in Tidy only: `connectionEnd` names for a connection plot (bands 3 and 4, not a
city) with fewer than two drawn edges to plots carrying a connection (connection plots and hubs) the left-out edge to draw
again, when two such neighbours are not neighbours of each other (a shortest path can only run through a plot between two
such plots), or when the plot has one drawn edge in all (then also over a plain route plot not next to the drawn one: a
connection plot on unowned land arrives plain, X3.16). Choice: farthest direction from the drawn edge, a connection plot
before a plain one, one that ends too, the rank. Then neighbouring connection plots whose drawn groups (edges between
carrying plots) differ are joined by the best left-out edge. `Network::reopened` counts them; `rejected` goes down by as
many. The rule only adds edges, and only at such plots. Considered and not taken: ranking connection edges higher (moves
other pictures, and a tree still has an end in the rhombus); breaking the tie so that one line runs A, X1, X2, B (a zigzag
for a connection that has two straight ways; the reporter asks for Tidy to be overridden here).
- **Limits [C].** A connection plot with a row of the same connection beside it that goes on over a plain (unowned) plot
  gets one link to that row: the map cannot tell the unowned stretch from a plain side road; `RoadConnectionAnyOwner = 1`
  marks such plots and the link goes away. A connection that goes on by river from a plot inside a cluster gets its
  left-out edge too (since ticket 5763, X3.26, only at looks 0 and in Spline: under a look its road goes to the river).
- One older assertion moved: `city_neighbours_join_the_city` (5173) asked for an equal network when every plot of a disc
  round a city is marked as a connection; such a disc is full of connection plots that end beside another. It now asks that
  no edge is gone and that the new ones are `reopened`.

**Tests (`render/tests/extras/roads_test.cpp`, the 5759 block).**
- `connection_by_two_equal_ways_never_ends_midway`: two ways of 1 to 4 steps (1 = the rhombus), six directions, road and
  railroad, four kinds of ends (cities beyond both ends, a city at B, a city at A, plain unowned plots from B on): on the
  network of before exactly one plot ends mid-way; now none, the whole ring drawn, one edge added, no rung; layouts clean at
  looks 0, 1, 6; 5169's piece rule at looks 1-6; all connections unchanged.
- `connection_completed_at_the_end_is_as_before`: the second picture: no end before or after, the networks equal, X1-X2 drawn.
- `tidy_never_breaks_a_connection_on_random_maps`: 120 random maps with one shortest path per pair of cities marked, ties
  broken differently per pair, and 48 with a third or all of the plots marked: every path plot has two drawn edges of the
  connection, every step of a path is joined, no edge of before is gone, every new edge mends an end or a split.

**Results [C, 2026-12-18 11:32-12:07 EST, workstation, desk GAP #47853, Release, branch task-5759 on main b400ad413].**
- `server/evidence/5759/failfirst.sh`: main's roads.cpp with the branch's tests: 63 run, 6,087 failed checks, two cases
  FAIL (the two ways: "the connection ends mid-way at (13,13) (edges 0x02)", 0 edges drawn again; the random maps: 2,095
  mid-way ends, 524 split pairs); `connection_completed_at_the_end_is_as_before` passes there, as the report says. The
  branch: **63 run, 0 failed**; 220 left-out edges drawn again for the two ways; random maps: 168, of them 123 changed and
  45 equal, 2,095 ends and 524 split pairs -> 0, 1,621 edges (759 on the 120 maps of shortest paths), 38,983 path plots.
- All 60 older cases pass (5698's three unchanged in the file); only the random-map cases that mark plots as connections
  without a path print other counts (river ends 1,804 -> 1,982, spurs 4,808 -> 5,196, seams 18,812 -> 20,036).
- `run_extras_test.py`: test_extras 418 passed, test_roads_producer 738 passed (as X3.24's).
- **On a real map** (`build_count5759.py`, the 5.4.8 huge save's table, 784 route plots, 335 of them connections): **23
  connection plots ended mid-way before, 0 now**; 4 split pairs -> 0; 19 edges drawn again, each at such an end, none gone;
  Tidy 1,036 -> 1,059 decals; every look of all connections the same bytes. The dense and tiny tables (no connection plot):
  every look the same bytes.
- ASan (`b5759.sh asan`): `c5r_extras_roads` passed in 1,420 s (was 1,229 in X3.24), no ASan report; `run_extras_test.py --asan` OK.
  TRAP [L]: 5698's `pieceSpread` hides a local (`roads_test.cpp` 2572, C4456), so `render/build.py --asan` (cl, /WX) stops on
  main too; the script builds with `CL=-wd4456`. (Renamed 2026-12-18 by ticket 5763; no flag is needed since.)

**Commands.** `bash <copy of server/evidence/5759/b5759.sh> plain|asan` from the worktree root inside a desk GAP (plain about
4 min cold, asan about 28 min, 24 of them one single-threaded test program).

**Not verified.** The reporter's own map (the pictures not opened, D323; no save) and the look in the game: no launch was
made for this ticket. The reporter's second picture could show one line through all four tiles (what the generator draws
there) while the fix draws both ways round; whether that is the look they expect is theirs to say. `docs/OPTIONS.md`'s row
for `RoadLayout = 1` still says "no ring of road unless it goes around something" (outside the ticket's touches).

### X3.26 A connection that goes on by river: two road ends side by side at one river (ticket 5763, fork #103, impl-5763, account B, 2026-12-18)

**The report.** Fork #103 (2026-12-18, the trusted reporter of X3.24 and X3.25, 0.1b9h1, `RoadLayout = 1`): (1) roads still
stop short next to rivers and lakes; (2) a triangle of connections near a city does not join; (3) connection links below
another city run into nothing. The pictures were opened (D431) and read plot by plot; none is in the repository.

**What the pictures hold [I, read off two screenshots], rebuilt as plot tables [C].**
- (1) A road leaves a city; its second plot K has two neighbours E1 and E2 on the connection, next to each other, both at
  the same river. Both ended in a hook. The lake in the picture has no part in it.
- (2) and (3) are one picture. The edges it shows between 25 named plots come out of 0.1b9h1's ring rule exactly, with the
  roads outside the picture searched for (`connection_ends_between_three_cities_stay_mended` holds the table). 5759 mends
  both: H-S1 and S1-T2 (the triangle), N-Z1 and L-C (the links) are drawn again, and no connection plot ends mid-way. Nothing was
  changed for them here.

**How a connection comes to a river [C, read in the x64 source at a2627c8ac].** `CvCityConnections.cpp` 586-606: one shortest
land path per pair of cities, and only where there is none a second search with rivers; in it a route plot on a river steps
to any other route plot on the same river two or more plots away (`CvAStar.cpp` 2243-2310,
`AddCityConnectionRiverConnections`). So two plots at the river, equally near to the city, can both be in the set, for two
pairs of cities. **The sea never does this**: no land plot enters the set because of a sea shore, and a harbour
connection starts in the city. *(Corrected 2026-12-19 by ticket 5851, X3.29: a lake does. The DLL's river network takes
every lake in as a node, so a route plot on a lake's shore steps on like one on a river, [C] and [L]. Replaced: "A lake
or the sea never does this".)*

**Cause [C, code at main e3c923344; unit tests].** Two faults, either one enough:
1. `server/src/extras/srv_extra_roads.cpp`, `RoadMapFromTable`: the river bit was set only where both plots of the edge have
   a route. The rule of 2026-12-06 (X3.22 part 3) needs a river edge towards a plot without one, so it never acted.
2. `render/src/extras/roads.cpp`, `riverDeadEnd`: one other route neighbour, joined or not, kept the road at the plot's centre.
   Since 5759 `connectionEnd` then joins E1 to E2: a closed triangle with nothing in it, and still no road to the river.

**The fix [C, code].** The producer marks the bit on each route plot of a river edge, whatever lies across (its log line now
counts the marked sides, "N river sides of route plots", an edge between two route plots twice; until then half the sides as
"river edges between route plots"). `goesOnByRiver`
names the plots: a connection plot, not a hub, none of whose neighbours on the connection is apart from another route
neighbour (with no such neighbour: no two route neighbours apart), with a river on an edge to a plot without a route. A path
over land runs through a plot between two neighbours that are apart, so such a plot is in the set because of the river.
`riverDeadEnd` uses it and leads the road to the bank from a plot with one drawn edge (as before), from one with two beside each
other (a spur) and from one with none (a short road); `connectionEnd` leaves such a plot alone for the kinds
(`riverEndKinds`) drawn in a look in styles Line and Straight. `buildNetwork`'s new argument is 0 by default, so the network
of every other caller is as it was (`roadgen_cli.cpp` builds its own network and does not pass it: at such plots it draws
5759's link as well). `checkLines` no longer counts a road that stops at the bank as an abrupt end.

**Where else a drawn connection can end, and whether that is right.**

| End | Right as it is? |
|---|---|
| At a river, goes on by river | Now led to the bank under a look; at looks 0 the plain end stays (stock's picture) |
| At a river whose only edge lies towards a route plot | Yes: 5759 draws that edge, a crossing, and its bridge comes with it |
| At a lake | Occurs (corrected by 5851, X3.29): a lake is a node of the river network; now led to the shore under a look, as at a river |
| At the sea | Does not occur: the game puts no land plot into a connection at a sea shore |
| Harbour | Yes: the connection is in the city, its road ends there |
| Plots not revealed | Yes: they have no band, the road ends at the last one seen |
| Unowned or foreign plots | Arrive plain; 5759 goes on over them, `RoadConnectionAnyOwner = 1` draws them in the look |
| Pillaged plot | Yes: a pillaged route breaks the path, the whole connection leaves the set |
| Route under construction | Yes: no band before it is finished; a railroad being built over a road keeps the road |
| Road changing to railroad | No end: both carry the connection, the edge is drawn |
| Woodland that counts as road (Iroquois) | Known limit: the path runs on over plots without a route, nothing is drawn there; beside a river such an end is led to the bank too |

**Tests.** `render/tests/extras/roads_test.cpp`, the 5763 block: `connection_by_river_with_another_route_beside_it_reaches_the_river`
(shape 1 in six directions, both sides, road and railroad, five cases, looks 0, 1, 4, 6; looks 0 and Spline as before),
`connections_by_river_on_random_maps` (240 maps with two rivers and the set filled as the DLL does, river steps included:
every connection plot is drawn through, or its road reaches the bank; a road is led to the bank only where a path does step
along the river), `connection_ends_between_three_cities_stay_mended`. `server/tests/extras/test_extras.cpp` `TestRiverEnds`:
the same from the feed's records through `RoadMapFromTable` and `produce`; `TestRiverEdges` asks for the new marks.

**Results [C, 2026-12-18 13:20-13:53 EST, workstation, desk GAP #47981, Release, branch task-5763 on main e3c923344].**
- `server/evidence/5763/failfirst.sh`: main's generator with the branch's tests: 66 run, 445 failed checks, two cases FAIL
  (shape 1: 0 roads where a river is marked beside another route reach it; the random maps); the three-city table passes
  there, since 5759 is in. The branch: **66 run, 0 failed**; 288 of 288 roads reach the bank in shape 1's cases; random maps:
  4,025 connection plots, 644 where a path steps along a river, 107 led to the bank (73 on main's generator with the bits
  set by hand), 34 of them beside another route; no other connection plot ends mid-way.
- `serverff5763.py`: the branch's test_extras with main's producer fails: no road reaches the river, 5244's lone end included
  (32.00 iso samples from the edge's middle, the plot's centre). `run_extras_test.py` on the branch: test_extras 455
  passed, test_roads_producer 738 passed.
- **On real tables** (`build_count5763.py`, 48 layouts each: looks, all connections, Spline, the same roads with no
  connection): the huge, dense and tiny tables and the huge save with the river edges as main's producer gives them: every
  layout the same bytes. With every river edge (`rivers5763.py`: 247 edges with a route on one side, 144 between two route
  plots): 5 of the 335 connection plots go on by river, (78,29), (28,30), (18,37), (50,38), (39,52); in the game none of
  them reached it before, and main's generator alone would reach 3 of them with the bits set. 38 of 48 layouts the same bytes
  (looks 0, Spline, plain roads all of them); the 10 others differ at (78,29) and (28,30) only; no edge of the network
  changes.
- ASan (`b5763.sh asan`, with no extra compiler flag since the rename in `pieceSpread`): `c5r_extras_roads` passed in
  1,417 s, no ASan report; `run_extras_test.py --asan` OK (455 and 738 passed).

**Commands.** `bash <copy of server/evidence/5763/b5763.sh> plain|asan` from the worktree root inside a desk GAP (plain
5 min cold, asan 28 min, most of it one single-threaded test program).

**Not verified.** No launch was made: the road at the bank and 5759's links are not seen in the game. The reporter's save is
not at hand; that E1 and E2 lie on one river, and the roads outside the picture of the three cities, are read and searched,
not known. `roadgen_cli.cpp` does not pass `riverKinds`, and its `rivers:`
line still halves the sides (outside the ticket's touches).

### X3.27 A piece of road between two connections that no connection takes (ticket 5840, fork #117, impl-5840, account B, 2026-12-19)

**The report.** Fork #117 (2026-12-19, a trusted reporter; VP 5.5.1 with EUI, `RoadLayout = 2`, `RoadConnectionLook = 4`): a
short road just east of the capital (Moscow), between the road from St. Petersburg and the road to Rostov, is drawn with two
lanes although it joins no pair of cities; a like piece beside Rostov is drawn plain, rightly. Picture opened (D431).

**What the DLL says [C, read from the reporter's save, 80 x 52, turn 156; source at the pin b44ba16e5].** Both ends of the
piece are rightly marked; the flag is not at fault.
- The set holds **plots, not steps**: `CvCityConnections::UpdateRouteInfo` takes one shortest land path (`GetPath`,
  `PT_CITY_CONNECTION_LAND`, every step costs the same, roads and railroads alike) per pair of the player's cities connected to
  the capital and adds its land plots without a city to `m_plotsWithConnectionToCapital`. `IsCityConnection(NO_PLAYER)` asks
  the plot owner's set (`CvPlot.cpp` 5652-5662). An OLD mark does not stay: the set is cleared and filled anew on every
  `Update` (the plots that left it are marked layout-dirty).
- (43,11), north-east of Moscow (43,10), is in player 0's set for St. Petersburg (43,14) - (42,13) - (43,12) - (43,11) -
  Moscow; (44,10), east of it, for Moscow - (44,10) - (45,10) - (46,10) - Rostov (47,10). St. Petersburg and Rostov are
  joined by a road of their own in the east, 6 steps against 7 over the piece. So no pair's path takes (43,11)-(44,10).
- Of the steps between two of the player's 33 marked plots exactly three lie on no shortest path: the reported one,
  (46,10)-(46,11) beside Rostov and (42,12)-(43,12) on the road from St. Petersburg. The last two were drawn plain.

**Cause [C, code and the failing-first cases].** `connectionEdges` (5169, 5244) has to guess from the plots which edges a
connection runs along: an edge between two connection plots counts where it is one of the pair a plot's through-line follows,
the two directions farthest apart. At (43,11) the piece lies straight ahead of the road from St. Petersburg (opposite
directions), the connection itself turns into the city (two apart): the piece won, and (43,11) was drawn as if the connection
ran on to (44,10). Beside Rostov both plots run straight on past the piece, so 5244's rung rule drew it plain.

**The fix [C, code] (`render/src/extras/roads.cpp` `findAside`, `Network::aside`; no DLL change).** `buildNetwork` works the
shortest ways between the revealed cities out again and names the drawn edges between two connection plots, or one and a city,
that lie on none; `connectionCandidates` leaves them out, so they are drawn plain, as a branch is, and the through-line follows
the connection. The server does not know a plot's owner there, nor which of several equal paths the DLL took, so a way counts
between ANY two cities, over all routes not pillaged or over the connection plots and cities alone, and every equally short one.
That keeps too many pieces in the look rather than too few. And a piece is only left out where both its plots are accounted
for without it: a city, or two or more drawn steps of a shortest way to connection plots or cities.
- **A city on a pillaged road is a city** (review of 2026-12-19). `FixPillageAtOnce` 0 holds the band a road had at the load
  (`srv_extra_roads.cpp` `latchPillage`), also after a city is founded on it, and the DLL's path ends there all the same: such a
  city ends and passes ways, and the spoke to it keeps the look. The pillaged test leaves out other plots only, a fort among
  them. The first version (`df22cb1fa`, never merged) gave such a city no number in the search and read one place before a table:
  a possible crash of the server.
- The network, looks 0 and maps without a connection: byte for byte as before.
- **Limits.** (1) A connection that goes on **by river** is not worked out (the route table has no river numbers): a step only
  such a path takes, between two plots other connections account for, is drawn plain (9 of 72,234 steps on random maps, all on the 40 with rivers; whether one occurs on the saves below was not looked at). (2) A
  piece on a shortest way between two cities of different players, which no connection takes, stays in the look. (3) The
  route of a connection over plots not revealed, as (1).

**Tests (`render/tests/extras/roads_test.cpp`, the 5840 block).** `spur_between_two_connections_is_drawn_plain` (the
reporter's map round Moscow, 16 x 14 plots, tidy and all connections, looks 0, 1, 4, 6: the three pieces plain, both connections
in the look over every half, the cities' spokes by 5354's check, looks 0 as without the rule);
`spur_is_plain_only_where_no_connection_can_take_it` (the shape in six directions, both sides, road and railroad: plain; in
the look where a city further on makes it the short way; as before where the first road ends unrevealed or comes over unowned
land); `no_step_of_a_connection_is_drawn_plain_for_the_spur_rule` (120 random maps with the set filled as the DLL does, the
rule checked against a second computation by path lengths);
`connections_of_every_kind_stay_whole_under_the_spur_rule` (two equally long ways, a way through a third city, a road that
ends at the coast, railroad over part of a way, two connections crossing on one plot, a marked way longer than a plain road:
all whole, the same decals as without the rule); `spur_rule_does_not_depend_on_where_the_map_begins` (a wrapped map turned by
1, 7 and 13 columns gives the same pieces; the same map twice the same bytes). These two guard the rule, they are not
failing-first cases. `a_city_on_a_pillaged_road_is_a_city_for_the_spur_rule` (six directions, a pillaged city, a pillaged fort or
both beside a connection) and `spur_rule_holds_on_maps_with_any_band_and_mark` (60 random maps, any band on cities, forts and
other plots) fail on `df22cb1fa` under ASan with a heap-buffer-overflow in `findAside`.

**Results [C, 2026-12-19 13:03-13:23 EST, workstation, desk GAP, Release, branch task-5840 on main bb69076dd].**
- `server/evidence/5840/failfirst.sh`: main's roads.cpp with the branch's tests: 69 run, 2,209 failed checks, the three new
  cases FAIL; on the reporter's map the only piece drawn wrongly there is the reported one (all connections, looks 1, 4 and
  6; tidy does not draw it). The branch: **71 run, 0 failed** (13:29, with the two guards added after
  the base run), every older case unchanged. Random maps (240 networks): 1,621 halves
  of pieces no connection takes, 505 of them in the look before, 0 now; of 72,234 steps of connections none over land is left
  out (9 on maps with rivers, limit 1).
- `run_extras_test.py`: test_extras 455 passed, test_roads_producer 738 passed, as before.
- **Four real maps** (`count_5840.py`, the branch against main, 48 layouts each; the bands as the feed gives them, the whole
  map taken as revealed; "left out" = pieces on no shortest way, most of them already plain by 5244's rule):

| Map | route / connection plots | pieces to connection plots or cities | left out, all connections | plots drawn otherwise (style Line: all / tidy) | steps of a player's own shortest paths left out |
|---|---|---|---|---|---|
| the reporter's, turn 156 | 251 / 100 | 143 | 6 | 2 / 2 | 0 |
| `HI-KIT-MEDIEVAL-LARGE-55-T200` | 483 / 204 | 299 | 15 | 0 / 0 | 0 |
| `HI-0771-LC21B55-T200` | 476 / 129 | 181 | 12 | 5 / 0 | 0 |
| `VP55-HUGE_0350-B` | 894 / 377 | 576 | 47 | 28 / 0 | 0 |

  The network never changes; looks 0 and the maps with no connection are the same bytes; every plot drawn otherwise lies at
  such a piece or beside one.
- **Cost** (`count_5840.py time`, median of 21, loaded workstation, one run, so the size only; the network is worked out when
  the roads change, not per frame): `buildNetwork` main -> branch 0.08 -> 0.37 ms on the reporter's map, 0.46 -> 5.1 ms on
  the huge one (894 route plots, 118 cities), 2.5 -> 127 ms on the huge one filled with roads (6,923 route plots). The layout after
  it takes 16 to 83 ms on the real maps and over 1 s on the filled one.
- ASan (13:32-14:18): `c5r_extras_roads` passed, 0 reports, 2,014 s (1,420 s in X3.25; the new cases add to it); `run_extras_test.py --asan` OK, 0 reports.
- **After the review's mend (14:28-14:46, desk override #51687):** Release 73 run, 0 failed (the same numbers on the random maps); under ASan
  (`asan_5840.py`, named cases only, a few minutes with the build) the two new cases end with the overflow on `df22cb1fa` and pass with
  0 reports on the branch; the other four 5840 cases it was given pass too. Any band and mark: 906 halves left out, 283 spokes to a
  city on a pillaged road, 68 edges to a pillaged fort. Not run again: the whole file under ASan, the real maps, the cost.
  With `render/build.py --asan --target c5r_extras_roads --test` in a new build folder the targets `c5r_asan_canary` and
  `c5r_test_launcher` must be built first, or the run ends with "ASan canary missing" or "Not Run".

**Reading a save made with other mods [L, 2026-12-19].** The reporter's save does not load headless on our data (the game data
hash differs, the DLL stops in the first player's cities; `save-mod-mismatch.md`). The map and the connection sets do not depend
on the mods: `server/evidence/5840/readsave_5840.py` reads every plot (route, owner, pillaged, river edges, city) and every
player's connection set from the unpacked body in about 15 s, checked on four saves of VP 5.5 and 5.5.1 (the plots end where
the next section starts, each set's plots lie on one owner's routes). `paths_5840.py` names the steps on no shortest path.

**Commands.**
```
python -I server/tools/civ5save.py unpack SAVE OUT ; python -I server/evidence/5840/readsave_5840.py OUT.body.bin --out plots.tsv
python -I server/evidence/5840/paths_5840.py plots.tsv 0          # player 0; "count": the rule on the whole map
python -I server/evidence/5840/asan_5840.py --out DIR [--rev REV] CASE ...   # named cases of roads_test.cpp under ASan
bash <copy of server/evidence/5840/failfirst.sh> OUT              # through quietlock.py run, inside a desk GAP
python -I server/evidence/5840/count_5840.py table plots.tsv T.bin ; ... count_5840.py [time] --base <rev> --out DIR --plots T.bin
```

**Not verified.** No launch was made: the fixed picture is not seen in the game. `probe_5840.lua` / `load_5840.sh` (the same
facts through the DLL's own Lua) are ready for a save that loads; on this one the load stops before the probe.

### X3.28 A road plot next to a city and to a fort beside the city: a city's edges rank above a fort's (ticket 5852, fork #103, impl-5852, account A, 2026-12-19)

**The report.** Fork #103 (2026-12-19 16:36 EST, a trusted reporter, 0.1b9h2, `RoadLayout = 1` (Tidy), a two-lane
connection look; one screenshot, no save; opened under D431, kept outside git in `C:/c5-64bit-work/5852/dl/`): Marseille on
a coast; north-east of it a fort with two roads crossing in it; east of the city, on a cattle pasture, a road that comes
out of the fort south-east and ends on the pasture's centre beside the city instead of running into it as a spoke (X3.19's
rule, fork #44).

**The case 5173's rule misses [C: the failing-first run below; the geometry read from the picture, I].** The pasture plot P
is next to the city C (P = C + E) and to the fort F (F = C + NE), and F is next to C: C, P and F are one triangle of route
plots, so the ring rule drops one of its three edges. Since 5192 (X3.21) a fort or citadel on a route is a hub, and
`buildNetwork`'s rank had **one** hub bit (`city << 50`, set when either end is any hub): all three edges carried it, and
the next field, the straight run, decided. The fort's crossing puts C-F (on along the crossing's south-west to north-east
line) and F-P (on along its north-west to south-east line) on straight runs; C-P has none (the sea west of the city,
nothing east of the pasture). So C-P was the edge dropped, and P kept only its edge into the fort: "P edges 0x04"
(north-west only) on the hand map of the picture, as drawn in the game. The city's road plot south-east of C is next to P
too; that triangle's link P-S gives way to the two city spokes as 5173 designed, so P had nothing else. Before 5192 the fort
was a plain road plot and C-P won by the hub bit: the case is new with 5192 (2026-12-04).

**The fix [C] (`render/src/extras/roads.cpp` `buildNetwork`; RoadLayout 1 only in effect).** The hub field of the key is two
levels, bits 50-51: 2 when either end is a city (`kHubCity`), 1 when either end is a fort or citadel (`kHubFort`) and
neither a city, 0 otherwise (the straight run is at most 2 x `kRunLook` = 8, bits 46-49, so nothing overlaps). In the
triangle C-P (2) and C-F (2) stay and F-P (1) gives way: P is a spoke of the city, the fort keeps its spoke into the city
and reaches P through it. This is the one place where a fort's route neighbour loses its edge to the fort (5192's "every
route neighbour keeps its spoke" now holds except where a city is next to both; `roads.h`'s note on `kHub*` says so). A
map with one hub kind only, or none, keeps the order of every candidate (cities: 2 for 1, forts: 1 as before), so its
network, and every bundle recorded before (marks 0/1 only, or 0/2 only), is byte for byte the same. RoadLayout 2 keeps
every candidate (no rank). RoadLayout 0: no producer, untouched. The other users of the key (`connectionEnd`'s tie-break,
5759's mend between connection groups) compare keys only by order.

**Tests [C, 2026-12-19, workstation, desk GAP under DESK OVERRIDE #51855].** `render/tests/extras/roads_test.cpp`
`road_next_to_a_city_and_its_fort_joins_the_city`:
- the picture's map (`marseilleMap`): C at (8,8), P on C's neighbour r, F on r + 1 (mirrored r + 5), the fort's crossing (3
  plots on along C -> F and along P -> F), the city's road 4 plots in r + 5 (mirrored r + 1) to a second fort; all six
  rotations, both mirrors, plain roads / the crossing's line and the city's road a city connection / railroads, and each
  bare (only C, P, F): 72 cases. Each: P's spoke into C, F's spoke into C, F-P left out, exactly one fort edge given way, no
  empty face, no group split (`cityFirstFailures`); all connections has the three edges; at looks 0 (the product style) and
  4/4 P's piece ends on the middle of its edge to the city and the city's spoke runs from there to its centre (within 0.5).
- a ring of six roads around a city with one of them a fort, all six places: city edges 0x3F, the fort only its spoke, the
  two ring plots beside the fort without their edge to it (2 given way).
- 24 random maps (six cities each) with a fort put on one road neighbour of each city (no two forts side by side): every
  route plot next to a city (forts included) has its spoke, a fort's edge is missing only where a city is next to both
  (37 such), no empty face, nothing split.
- one hub kind only: 12 random maps, the network with every hub a city equals the one with every hub a fort.
- **Failing-first** (`server/evidence/5852/failfirst.sh`: the case alone under MSVC ASan via `server/evidence/5840/asan_5840.py`,
  main's roads.cpp of b772572df against the branch's): base **409 failed checks** (54 of the 72 picture cases with wrong
  edges, among them every non-bare base orientation: "marseille r0 band 0: plot (9,8) next to the city (8,8) has no spoke
  (edges 0x04)"; 16 of the 24 random maps; 14 fort edges given way instead of 37); the branch 1 run, 0 failed, no ASan
  report.
- The whole `roads_test.cpp` plain (`render/build.py --target c5r_extras_roads`, the exe run directly): **74 run, 0
  failed** (5192's fort cases and 5840's mixed city and fort maps included). `server/tests/extras/run_extras_test.py` plain
  and `--asan`: OK, 0 parts failed.
- **Byte for byte on the huge table [C]** (`server/evidence/5173/build_sameout.py --base b772572df` on
  `F:/c5-64bit-work/4940/huge/plots.bin`, 119 cities, no forts): all **12 cases SAME** as main (tidy with and without marks,
  looks 4/4 and 6/6, all connections through, cross, ring, rosette), 0 plots whose decals differ. TRAP: the tool's own exit
  is 1 on main too: its "tidy leaves no empty face" rule is 5173's, and since 5759's mends (X3.25) main's tidy cases there
  have 25 (no marks) / 19 (marks) empty faces; read the SAME lines, not the exit. Second TRAP: `render/build.py --target T
  --test` cannot run ctest (`c5r_test_launcher` is not built with `--target`); run the test exe. Record:
  `server/evidence/5852/acceptance.txt`.

**Commands.**
```
C5_JOB_OWNER=<you> python -I perf/quietlock/quietlock.py run --who <you> --what "5852 failfirst" -- bash server/evidence/5852/failfirst.sh OUTDIR
bash <copy of server/evidence/5852/b5852.sh>    # the plain roads suite, run_extras_test.py plain and ASan, sameout on the huge table
```

**Not verified.** No game was run: the fixed picture is not seen in the game (no save of the turn). The rank is the
offline generator's, on the same code path as the product's producer (X3.8); no other file changed.

### X3.29 Lakes in city connections: a lake is a node of the river network (ticket 5851, fork #103, impl-5851, account A, 2026-12-19)

**The report.** The 0.1b9h2 notes said "Roads do not run to lakes: the game does not connect cities across a lake" (from
X3.26's table). The owner (2026-12-19 about 15:55 EST, a screenshot of a Babylon game at turn 1: Akkad and Dur-Kurigalzu on one
lake) said "This is incorrect". Hokath on fork #103 (15:55): lakes act as nodes of the river network, as if a river ran round
the whole shore. **Hokath is right.**

**The rule [C, the DLL at export/x64-51ff1e4 (0.1b9h2), the pin b44ba16e5 and upstream Release-5.5.1: the functions below are
the same text in all three].**
- `CvMap::CalculateRivers` (CvMap.cpp, run by `recalculateAreas` at every map load, only with `BALANCE_RIVER_CITY_CONNECTIONS`,
  which Vox Populi turns on: `CustomModOptionChanges.sql`; the owner's `custommods.log` reads `= 1`): for each lake plot whose
  NE side has no id yet, a new river; `CreateRiverFrom` gives the side its id, then the next sides clockwise and
  anticlockwise. On a lake plot it goes to **every side** (`bIsLake`); on a land plot only along sides that are a river side or a
  lake side (`IsLakeSide`: the neighbour `isLake()`). Each side also passes to the plot across it. So every side of a lake's
  plots, and the shore side of each land plot next to it, get one id. A river reaches that id where it ends in the lake on a
  land plot's side next to the lake side. Lake plots with no land neighbour are skipped. They are inside the lake, and the shore
  ring stays joined round them.
- A lake is `CvLandmass::isLake`: a body of water plots joined over hex edges (`calculateLandmasses`, `LandmassValid`: the same
  `isWater()`) of fewer than `MIN_WATER_SIZE_FOR_OCEAN` plots. That is 10 in the game's GlobalDefines.xml; VP 5.5.1's SQL only
  reads it. A land plot next to a lake is fresh water (`updateWaterFlags`).
- `AddCityConnectionRiverConnections` (CvAStar.cpp), for road searches only (`ROUTE_ROAD` / `ROUTE_ANY`, never railroads):
  from a fresh-water plot with a route (a city counts; Iroquois woodland too), for each of its six sides' river ids, every
  plot of that river two or more plots away. A lake plot itself is never a step: it has no route (`CityConnectionLandValid`).
  Searches that use it: each city's direct connections (`PT_CITY_CONNECTION_LAND` with `bUseRivers` true), the capital's
  reach (`PT_CITY_CONNECTION_MIXED`, always with rivers) and the plot set per pair (rivers only where no land path).
- **So two route plots (cities included) on the shore of one lake, two or more plots apart, are joined across the lake**,
  and so are route plots on the lake and on any river that runs into it. The sea is never a node: a harbour connection is
  another rule.

**Live [L, 2026-12-19 18:08-18:20 EST, laptop tb1-551, VP 5.5.1 with the instance's -ia DLL `Release-5.5.1-0-g7b6fd9864+ia0766`
(VP's 5.5.1 source with the harness's Lua channel), no VP64, TB_GRANT #51900, job `20261219-180755-ec0c`, the test save
REL55-TINY_0008, copy restored and verified by hash].** `server/evidence/5851/setup_tiny.lua` put two cities on the shore of
the one-plot lake at plot 577 (Samoa (17,9), Tonga (16,11), two apart, neither on a river) and one inland city with no fresh
water (Nuku Hiva (4,3)). `query.lua`: Samoa - Tonga `IsPlotConnectedToPlot` land only **false**, land and rivers **true**,
`City:IsConnectedTo` **true**. Every pair with Nuku Hiva is false both ways. `road_on_shore.lua`: a road on the shore plot
(18,10), next to Samoa and two from Tonga, with no river: land false, land and rivers **true**. Lua note:
`Player:IsPlotConnectedToPlot(a, b, harbours, x)` passes its 5th argument into the C++ function's `bUseRivers` place (the
binding names it bAssumeOpenBorders), so `(a, b, false, true)` asks with rivers.

**The owner's turn-1 save [C from the save's bytes, the rule above; not loaded live].** A copy
(`C:/c5-64bit-work/5850/owner-files/Nebuchadnezzar II_0001 BC-3960.Civ5Save`, SHA-256 6201c985...) read by
`server/evidence/5851/lakes_5851.py` (readsave_5840's plot reader): Boreal, 66 x 42, wrap. Lakes (first plot: plots): (39,29):
3, (42,32): 2 and seven others. The player's cities: Babylon (45,32, capital), Akkad (41,32) and Dur-Kurigalzu (39,28). The
names come from the screenshot, where north is up: y + 1. One route plot outside cities: the hill (44,32) between Akkad and
Babylon. Akkad lies on both lakes ((40,31) of the 3-plot lake, (42,32) of the 2-plot one); Dur-Kurigalzu lies on the 3-plot
lake; the hill (44,32) lies on the 2-plot lake ((43,32)). Babylon lies on no lake. So at turn 1, with one road:
Babylon - (44,32) over land, (44,32) - Akkad across the 2-plot lake (3 apart), Akkad - Dur-Kurigalzu across the 3-plot lake.
**All three cities are connected, and the connection's only land plot outside the cities is (44,32).** The plot sets are
searched with rivers only where no land path exists, and here none does, so (44,32) is in the set. Its road came from
Babylon and stopped at the hill's centre under 0.1b9h2. That is the picture the owner reported.
- TRAP [L]: the owner's save does not load on the laptop's tb1-551 (the stock 5.5.1 -ia game, without the owner's five
  other mods: Squads for VP, InGame Editor+, Quick Turns, Route Planner, VernsTweaks). In job `20261219-175605-df1a` the EXE showed a
  fatal box about 100 s into the load (unhandled C++ exception 0xe06d7363, `KERNELBASE.dll`, `CivilizationV_DX11.exe+0x42b4e5` in
  the stack, minidump `CvMiniDump_20261219_180025_5.5.1-0-g7b6fd9864+ia0766_Release.dmp` on the copy, not kept). Its root
  cause is not taken here. A save made with other mods does not load on our data (as X3.27's reporter's save): read the
  bytes instead. Closed with `server/evidence/0738/fatal0738.py` (job `-180205-7258`), restored by
  `live_session.py --phase restore` (job `-180455-a821`, provision verify rc 0).

**The fix [C, code].** `PlotIn::lake` (roads.h): bit d where the neighbour in direction d is a lake. The producer sets it
(`MarkLakeShores` in `srv_extra_roads.cpp`, the last step of `RoadMapFromTable`) because the feed has no lake bit. It finds
the bodies of plot type 3 over hex edges with wrap, fog not read, and calls a body of fewer than `kMinWaterSizeForOcean` (10)
plots a lake. It marks route plots only, and a table with no route plot is skipped. In the generator `waterwayOn` = `riverOn`
or `lakeOn`, used where a connection goes on by river: `goesOnByRiver`, `riverDeadEnd`'s choice of edge, and `checkLines`'
two bank tests. River crossings (`riverCuts`), bridges and the rest read `riverOn` alone, so a lake never cuts a road or
moves a bridge. The memo key takes the lake bits only where there are some. The span text gets a fifth field
(`i:band:city:river:lake`, only where there is a lake mark), and the producer's same-input compare reads it. **At looks 0
nothing changes**: `riverDeadEnd` acts only under a connection look.

**Tests [C, 2026-12-19 18:03-18:11 EST, workstation, DESK OVERRIDE #51901, branch task-5851-lake-connections].**
- `render/tests/extras/roads_test.cpp`, the 5851 block. `connection_along_a_lake_reaches_the_shore`: a road from a city, two
  plots, its end at a lake in six directions, road and railroad, looks 0/1/4/6. Case 0: one end. Case 1: two ends side by side
  at the lake. Case 2: the sea, no marks, the layout byte for byte as without them. Looks 0 give the network and layout of the
  map without lake marks. The test also runs checkLines and the splines. `lake_marks_are_checked` covers a seventh edge.
  `server/evidence/5851/failfirst.sh` (asan_5840.py, the named cases under MSVC ASan): main 194881605's roads.cpp with the
  branch's header and test **fails** (rc 1; the ends stay 27 iso samples from the shore); the branch **passes** (rc 0,
  72 ends reach the shore).
- `server/tests/extras/test_extras.cpp` `TestLakeShores`: TestRiverEnds' shapes with a 5-plot lake, or the sea (50 plots),
  west of both ends, fog on a lake plot or not, through `RoadMapFromTable` and `produce`. Lake: marks and road at the shore
  under looks 1/4/6. Sea: no mark, no road to the shore. Looks 0: none. Also the span text both ways and its refusals.
- `server/evidence/5851/b5851.sh`: `c5r_extras_roads` 76 run, 0 failed; `run_extras_test.py` OK plain and under ASan.

**Not verified.** The fixed picture in a game: no VP64 launch was made. A lake of a mod that changes
`MIN_WATER_SIZE_FOR_OCEAN` would be misjudged [I]. The 5.5.1 -ia DLL's fatal box on the owner's save has no root cause yet.
The owner's map's connection set is read from the rule, not from the save's set (readsave_5840 finds sets of 4 or more
plots only).

**Commands.**
```
python -I server/tools/civ5save.py unpack SAVE OUT ; python -I server/evidence/5851/lakes_5851.py OUT.body.bin [detail OUT.body.bin X,Y ...]
C5_JOB_OWNER=<you> python -I perf/quietlock/quietlock.py run --who <you> --what "5851 failfirst" -- bash server/evidence/5851/failfirst.sh OUT
bash <copy of server/evidence/5851/b5851.sh>        # inside a desk GAP
python tools/testbed/live.py --host H lua JOB "$(grep -v '^--' server/evidence/5851/query.lua)" --state InGame   # setup_tiny.lua, road_on_shore.lua the same
```

### X3.30 Look 7: two lanes as wide as look 5's with look 4's gap (ticket 5853, fork #119, impl-5853, account A, 2026-12-19)

The request (Hokath, fork #119, VP 5.5.1 with EUI): look 4 (two lanes at 1x) too thin, 6 (1.75x) takes too much of the
tile, 5 (1.5x) reads best but its gap is about as wide as a lane; lanes as wide as 5's with a gap like 4's, roads and
railroads. Built as a new value 7 of `RoadConnectionLook` and `RailConnectionLook`; 0..6 and the default 0 unchanged.

**The geometry [C, render/src/extras/roads.cpp `strip`].** 0807's lanes are fixed shares of the drawn half width `w`
(`drawnHalfWidth` = the band's half width `h` x `connectionWidth`): each lane's half width `kLaneHalf` 0.4 w, its centre
`kLaneCentre` 0.6 w from the centre line, so the outer edge is at w and the gap is 2 x 0.2 w. Lane width and gap are
therefore tied to one number per look, and no width of 0807's gives 5's lanes with 4's gap. In units of h:

| look | w | lane width | gap | outer edge | road (h 3.19) lane / gap / edge | railroad (h 4.30) lane / gap / edge |
|---|---|---|---|---|---|---|
| 4 | 1.0 h | 0.8 h | 0.4 h | 1.0 h | 2.55 / 1.28 / 3.19 | 3.44 / 1.72 / 4.30 |
| 5 | 1.5 h | 1.2 h | 0.6 h | 1.5 h | 3.83 / 1.91 / 4.79 | 5.16 / 2.58 / 6.45 |
| 7 | 1.4 h | 1.2 h | 0.4 h | 1.4 h | 3.83 / 1.28 / 4.47 | 5.16 / 1.72 / 6.02 |
| 6 | 1.75 h | 1.4 h | 0.7 h | 1.75 h | 4.47 / 2.23 / 5.58 | 6.02 / 3.01 / 7.53 |

(iso samples, half widths h from `kLooks`, the huge bundle's median of stock's curves, X3.1.) Look 7 is exactly the ask
(lane 0.6 h half width as 5's, gap half 0.2 h as 4's) and lies inside look 6's footprint, so both lanes stay on the tile.

**What changed.** `LayoutOptions::connectionLaneHalf[2]` and `connectionLaneCentre[2]` (per kind, shares of w; defaults
`kLaneHalf` / `kLaneCentre`, so every look 0..6 is the same arithmetic on the same floats: byte for byte main's output),
read through `drawnLaneHalf` / `drawnLaneCentre` by `strip` (the lanes) and by 5244's near-lane end (`laneOff`); in the
clearance memo's key; `layOut` refuses a shape with half <= 0, half > centre or centre + half > 1.0001 (`BadLayout`).
`srvextras::ConnectionLookOf` (five-value form; the three-value form kept) maps 7 to width 1.4, half 3/7, centre 4/7; the
ranges 0..7 in the options table (ids 44-45: help line, installer radio, the in-game screen's text come from it),
`ValidRoadLayoutChoice`, server.cfg's `render_roadlayout_connection` (refuses 8) and `CheckBundle` (refuses 8). The river
crossing's merge (5241) and the one-strip seam (5698) close the lanes to one track of the lane's half width (0.6 h at 7,
under the scaled deck's 1.85 x 1.4 = 2.59). `c5r_roadgen --conn-road-look N / --conn-rail-look N` takes a whole value.

**Results.** [L, workstation, 2026-12-19 20:01-20:3x EST, branch task-5853-connection-look-7 against main 87a36e790]
- `build_same5853.py` on the huge (784 route plots, 335 connection plots), dense, tiny and huge-with-rivers tables: every one
  of 46 layouts of the values 0..6 (each kind alone, both, the kinds apart, tidy and all connections, junctions, jitter)
  the same bytes as main on all four tables. Look 7 on huge: as many decals as look 5 in every layout (tidy 1059, all 1608),
  another output than 4 and 5; the shapes printed: road w 4.466, lane 3.828, gap 1.276; railroad w 6.020, lane 5.160, gap
  1.720 (= 5's lanes, 4's gaps).
- `run_extras_test.py`: test_extras 667, test_roads_producer 738, test_map_margin_5850 64 passed (the server's look table
  with 7, 8 refused, the producer's branch and rung rules at look 7). test_options x86 and x64 1922 passed each (7 read, 8
  refused). The installer's schema test 41 OK (radio 0..7). bundle_format_test 1344 passed (render_roadlayout_connection
  77 and 70 taken, 80, 08, 90 refused).
- `c5r_extras_roads` (render/build.py --test): the new case `connection_lanes_narrow_gap_5853` (look 7's lane width within
  0.08 of 5's, its gap within 0.06 of 4's, outer edge 1.4 h, explicit defaults equal to look 5 byte for byte, five bad
  shapes refused) and look 7 added to 5244's spur ends (240 spurs), 5236's two-lane seams, the random junction maps, 5241's
  river crossings (72 maps), 5698's narrowing (1216 seams, 192 narrowed) and the random merges (30516 seams): all 77 cases
  passed (87 s) once the river test's map count was raised from 60 to 72 (its first run failed on that count alone).
- Pictures [L offline, DIAGNOSTIC]: `previews5853.py` on 0807's huge bundle (5.4.8, C5H-0301-HUGE_0350_20261119-140930),
  sheets of stock, 4, 5 and 7 at railroad plot (104,25) and road plot (46,28), Visual Checks vc-20261219-202957-workstation-9bc6
  and vc-20261219-203425-workstation-497e, files `F:/c5-64bit-work/5853/previews/huge_rail_104_25.png`, `huge_road_46_28.png`.
  7 reads as 5's lanes pulled together: the double track and the two-lane road no wider than 5 and a narrow gap like 4's.
- `c5r_roadgen` failed (exit 1, "19 empty faces") on the huge table under Tidy since ticket 5759, whose reopened edges
  may close a face (`countEmptyFaces`: at most `Network::reopened`); 0807's `previews.py` would have failed the same way.
  It now fails only above the reopened count (5853, `roadgen_cli.cpp`).

**Not verified.** No live game run with look 7 (the offline harness draws with the product's generator and the player's
assets, but not through the compositor); the owner's and Hokath's pick of a default is not made (D170: 0 stays).

**Commands.**
```
bash <copy of server/evidence/5853/b5853.sh> tests|retest|pictures   # inside a desk GAP; work C:/c5-64bit-work/5853
python -I server/evidence/5853/build_same5853.py --base <rev> --out DIR --plots PLOTS.bin ...   # main against the branch
```

## X4b FixRoadClearance (ticket 4936)

### X4b.1 FixRoadClearance step 1: the offline count (W2, team-0454, 2026-12-01 02:15-02:45 EST)

**Answer.** RoadLayout = 1 does **not** clear the models off the track: on the route plots that carry an improvement model
it crosses as many or more of them than stock does (deep crossings 18 of 21 plots against stock's 14 in the widest view),
because our pieces run straight through the plot centre where several improvement models stand. It does remove lg09's
overshoot (the lighthouse case). **(B): 18 remain in class improvement (of 21 route plots with an improvement model in
view): the rule in layOut() is worth building; its footprint source is the model tap only** (anchors are the EXE's
layout, repeatable per save but not derivable from the feed; the hulls need the library's meshes). Offline only; no game
instance; [C] for every count (computed by the scripts below on recorded data), [I] where marked.

**Inputs** (all recordings of the huge save `C5H-VP8P-HUGE_0350`, `c499d3c6...`, 128 x 80, 784 revealed route plots in
every feed; read from private copies on `F:/c5-64bit-work/0454/w2/`, the library only read):

| Label | Bundle | feed.bin | decal tap | Tap frames | View |
|---|---|---|---|---|---|
| s124422 | library `bundles/C5H-0301-HUGE_0350_20261122-124422_workstation` (scene.json `4796f421...`) | `fb2d3f3f...` | `c6d26eea...` | 8 | the library's fixed camera |
| s214920 | `retired/C5H-0301-HUGE_0350_20261119-214920_workstation` | `360e2104...` | `861f3357...` | 8 | the same |
| s111456 | `retired/C5H-0301-HUGE_0350_20261122-111456_workstation` | `9714cad8...` | `127b37fd...` | 8 | the same |
| s140930 | `archive-huge-before-4888/C5H-0301-HUGE_0350_20261119-140930_workstation` | `71c63ad8...` | `4e878224...` | 8 | the same |
| keep0 | 0709's `F:/c5-64bit-work/0673/rec0709/keep0` (pan-coherence.md 5.14.1, 208 s of fast drags) | `03ef5fa8...` | `b64957d9...` | 150 | wider: plots x 63..113, y 20..40 |

Models resolved against the frozen asset root `mods548-vt` (its install, EXE `04cfdc71...`, and its three MODS folders)
with the 4980 C1 bundle's units database (`units/gen0000000001.db`, `dfa5d0de...`): library 624 files (621 ok), every
tap frame 98-99 % of its draws resolved (2-5 unknown per frame, material 5, listed by anchor only).

**Method [C].**
- `render/evidence/0454/4936/fp4936.cpp` (built by `build.sh` into the render tree as a tool): per tap frame `readTap` ->
  `resolve` (the model layer's path: `ModelLibrary`, `WireIndex`) -> per resolved draw on the scene target and per
  instance, the part's vertices (the file's resident buffer, the draw's index range) through the instance rows (row
  vectors, translation in row 3; skinned: each vertex through the bone of its largest weight, 3 rows per bone) -> the
  anchor and the convex hull of the vertices' x / y, i.e. the model's ground footprint as drawn, overhangs included.
  Frame: the decal tap's sample frame = (world x + ox, (world y + oy) / 0.866), ox / oy the cut grid's origin from
  `forest.bin` (4096, 2327.81 in all five; `c5r/extras/roads.h` frames, `roads.cpp` `placeBridge`). Check of the frame:
  the single models made at the plot centre (embassy, holy site, lumber mill) lie 0.2 samples from it, and the feed has an
  improvement on the anchor plot of nearly every mine, monolith and citadel instance (keep0: mines 137 of 140,
  monoliths 150 of 150, citadels 26 of 26).
- `count4936.py`: the strips of three layouts on the same session: **0** = the session's own route-curve decals (stock's
  layout, `RoadLayout = 0`), **1** = `c5r_roadgen --style line --fillet 22 --merge 22` (= `ProductRoadStyle`, variant
  (e)), **2** = the same with `--connect all --junction through` (`RoadStyleFor` with junction 0, jitter 0), both from the
  feed's revealed table with the product's city rule (flags bit 4) and composed into the session's decal tap. A model
  instance is "on a route plot" when its anchor's nearest plot centre is a revealed route plot; it is **crossed** when the
  area of its hull inside the route strips' triangles is >= 1 sample^2, **deep** at >= 20 sample^2 (a 5-9-sample strip
  running 3+ samples into the model), and the strip lies **over the anchor** when the anchor point is inside a strip.
  Counts are of route plots (a plot counts once per class). Classes: city block (`CityBlock` files), city piece
  (wonders, display buildings: the lighthouse, harbour, castle), improvement (files of landmark rows with an improvement
  only), resource (files of a row with a resource and no improvement: animals, stone, aluminium, antiquity sites).
- `anchors4936.py`: per model file and plot present in two sessions, the share of static anchors repeated within 1 sample.

**Counts (route plots crossed; columns stock 0 / RoadLayout 1 / RoadLayout 2):**

| Session | Class | Route plots with such a model | Crossed (>= 1) | Deep (>= 20) | Strip over the anchor |
|---|---|---|---|---|---|
| keep0 (widest view) | city block | 15 | 14 / 13 / 13 | 3 / 5 / 5 | 13 / 12 / 12 |
| keep0 | city piece | 10 | 2 / 2 / 2 | 1 / 2 / 2 | 0 / 1 / 1 |
| keep0 | improvement | 21 | 16 / 21 / 20 | **14 / 18 / 18** | 15 / 18 / 18 |
| keep0 | resource | 1 | 1 / 1 / 1 | 1 / 1 / 1 | 1 / 1 / 1 |
| keep0 | all (30 plots; 3 with unresolved draws only) | 30 | 25 / 29 / 28 | 19 / 24 / 24 | 23 / 26 / 26 |
| s124422 | all (city block 4, city piece 2, improvement 9) | 12 | 9 / 12 / 11 | 6 / 7 / 8 | 6 / 9 / 9 |
| s214920 | all | 12 | 7 / 10 / 9 | 4 / 4 / 4 | 5 / 6 / 6 |
| s111456 | all | 12 | 8 / 10 / 10 | 5 / 5 / 5 | 6 / 7 / 8 |
| s140930 | all | 12 | 9 / 12 / 11 | 5 / 7 / 7 | 5 / 8 / 8 |

Stock varies by session (its layout is random, X0.1); ours is the same in every session (a pure function of the table):
in the four same-view sessions improvement plots crossed 3-6 (stock) against 7-9 (layout 1) of 9. Models anchored off
route plots (2,909 in keep0): **0** crossed in every layout and session (strips stay on route plots; stock's overshoots
in view hit no model). Per class:
- **Improvements** carry the excess: our through pieces and spurs meet at the plot centre, and the farm building
  (`modern_farm2`, at the centre in keep0), embassy, holy site and lumber mill stand at the centre (0.2 samples), while
  citadels, trading posts, customs houses, monoliths and cotton plantations stand 9-28 samples out, where a straight
  piece also passes. Crossed plots per layout: `render/evidence/0454/4936/out_keep0/count.txt`, "## crossed plots".
- **City blocks**: roads enter the city plot under its blocks in every layout (13-14 of 15); the feed has no city mark
  (flags bit 4 set on 0 plots in all five feeds, X3.6), so the generator's hub rule never acts. *(2026-12-03: set under RoadLayout 1/2
  since ticket 5173, X3.19.)* Stock does the same; a
  rule should leave city plots alone [I: a design choice, not measured as a defect].
- **City pieces**: 2 of 10 plots crossed in every layout (the castle at 100,30 and the palace / Sistine Chapel at 101,25,
  plots with city blocks). Of the 3 lighthouses in view (38.4 samples from their plot centre, on the coast edge) one
  stands on a route plot (110,26): crossed in no layout; the 3 harbours stand on plots without a route.
- **Resources**: one route plot in view carries one (sheep at 100,29), crossed in every layout; animals and stone mostly
  stand on plots without a route in this region.

**Anchors [C].** Across the five sessions every static model's anchor repeats within 1 sample (city blocks 132 / 132,
city pieces 10 / 10, resources 38 / 38, improvements 112-113 / 126 per pair), except the farm building `modern_farm2`
(0-1 of 14): its place differs between recordings (median offset from the centre 7.6-11.3 samples in the four library
sessions, 0.2 in keep0, which was recorded on a later product build [I: the farm buildings' route of tickets 0653 / 0655
places them; not checked]). Offsets from the plot centre run 0.2 to 39 samples, several instances per plot for mines,
monoliths and manufactories (median 24 out). So the anchors are a function of the save and the EXE's landmark layout,
**not of the feed alone**: the feed says which plot has an improvement or resource (it does, on every anchor plot of
improvement models), not where on the plot its models stand or how large they are. A rule from the feed alone could only
assume a model at the centre (right for 4 of the 20 improvement files in keep0's view); the tap's instance rows and the library's meshes give
both. `render/evidence/0454/4936/anchors.txt`.

**The named cases (X0.1, X0.3).** No tap frame of the five holds (78,25), (85,34) or (98,33) (all outside the recorded
views), so their models are not checked; the strips are [C]:
- **lg09 (78,25), the lighthouse on the railroad's overshoot:** strip area within 16 samples of the overshoot's tip
  (4930's point (5038.1, 1697.3), in 14 of 14 sessions): stock 73-78 sample^2 in all five sessions, **0** under layout 1
  and 2: the track no longer runs to the coast. Strip area on the plot's cell: stock 338-341, layout 1 and 2: 168. That
  the lighthouse model is then clear is [I] (in-view lighthouses stand 38.4 samples from their plot centre, and our
  pieces stop at route-plot centres).
- **(85,34), the mine's hut and conveyor:** a route plot (band 2, road with a trade route in this table); strip area on
  the cell stock 517-647, layout 1: 330, layout 2: 589. Whether the hut is crossed: open (model not in view).
- **(98,33), the bison on the rails:** band 1; stock 400-687, layout 1: 337, layout 2: 863. Open as above.

**What a rule in layOut() would need (for the C1 design):** per route plot the footprints of the improvement (and
resource) models the tap holds there, in the sample frame (this ticket's transform), and a pass point or piece shape
that keeps the strip's half width off them; the tap covers only the drawn view, so the layout would change as the view
moves unless the footprints are kept per plot once seen (a cache per load). City plots out (above); the Great Wall out
(X0.3, MC C1).

**Limits.** One region of one save (keep0's 30 route plots with a model; 12 in the library's camera); the convex hull
overstates L-shaped models (a mine with its conveyor, fenced yards), so ">= 1" counts edge contacts too, hence the deep
column; animated animals (skinned) move between frames and are counted once per anchor seen; 2-5 unresolved draws per
frame are not footprinted; the strip test uses the decal triangles (the drawn band, not the texture's opaque part).

**Commands** (2026-12-01, workstation, each through `quietlock.py run`, no game):
```
sh render/evidence/0454/4936/build.sh C:/c5-64bit-work/0454/w2/render-build        # fp4936 + c5r_roadgen
fp4936.exe --game <install> --mod "<MODS>/(2) Vox Populi" --mod "<MODS>/(1) Community Patch" \
  --mod "<MODS>/(3a) VP - EUI Compatibility Files" --db <units db copy> --ox 4096 --oy 2327.80810546875 \
  --out fp.tsv <bundle copy>/modeltap/frame*.mtap                                   # under 1 min for 150 frames
python -I render/evidence/0454/4936/count4936.py <bundle copy> fp.tsv <c5r_roadgen.exe> <work> render/evidence/0454/4936/out_<label>
python -I render/evidence/0454/4936/anchors4936.py s124422=<work>/instances.json keep0=... > render/evidence/0454/4936/anchors.txt
```
Results (text only): `render/evidence/0454/4936/out_<label>/count.txt` (labels s124422, r214920, r111456, a140930, keep0), `anchors.txt`; the footprint TSVs and the instance
lists stay on `F:/c5-64bit-work/0454/w2/` (coordinates and file names of the game's models, not committed, D83).

### X4b.2 RoadClearance step 2: the rule as built (W8, team-0454, branch `w8-4936`, 2026-12-01 20:41-)

**The option.** `[Extras] RoadClearance`, id 20, a visual addition (`kCatVisual`, under `EnableVisualAdditions`), range
0-1, default 0. It was reserved and planned as `FixRoadClearance` (MC C1 #25154 / #25622); the options' naming rule 1.6
forbids a visual addition whose key starts with `Fix` (as `RoadLayout`, once `FixRoadLayout`), so lead-0454 #26733
confirmed the name `RoadClearance` (not released under the old name). No `needsKey` (as `RoadJunction`: `RoadLayout` has
three values); it acts only while `RoadLayout` 1 or 2 is in effect, and **only with `ServerLandmarks = 1`**: the
footprints come from the model tap, which taps the landmark class (improvements, resources) only while the server wants
that bit (`shell_model_tap.h` `wantBits`). `docs/OPTIONS.md` "[Extras] RoadClearance". Server.cfg key
`render_roadlayout_clearance` (0 | 1, last parse wins), the bundle's `render_config` records it only when 1 (rule A: a
bundle without it keeps its keys), `CheckBundle` takes it only with `render_roadlayout` 1 or 2, sceneshot reads it (or
`--option RoadClearance=1`).

**The rule [C, code; tests below].** `c5r::extras::roads::layOut` with `LayoutOptions::clearance` (a `Clearance`: per plot
convex hulls in the iso frame, two kinds):
- `kHullModel` (improvements; resources without an improvement): on a route plot (not a city, style Line or Straight, the
  product's) whose pieces, laid as without the rule, come within the drawn half width + `clearanceMargin` (1 iso sample)
  of such a hull on the plot or reaching in from a neighbour, the plot's **pass point** moves: rings of 2, 4, ... 22 iso
  samples (`clearanceMaxShift`), 24 directions each (odd rings turned half a step). The first ring with a point that
  clears every model hull wins (the one with the most room); otherwise the point of least reach (sum over hulls of the
  deepest reach). A point is taken only when the plot's pieces stay inside its hexagon (no farther out than unmoved),
  cross each other no more than unmoved, and reach no farther into **any** city hull.
- `kHullCity` (city blocks and city pieces): never a reason to move (the feed has no city mark; city plots are left
  alone), but no move may take a strip deeper into one. Without this kind the first count (below, superseded) pushed
  roads into city blocks on 6 plots of keep0 and onto two wonders anchored on neighbouring plots.
- The edges' middles never move (`halfEdge` reads the unmoved pass points), so a move changes that plot's decals only:
  bridges (`edgeCrossing`), the neighbours' pieces and the re-bake stay local. A branch merging into a moved
  through-line ends on the line itself (as with `lineJitter`). Null or empty table, or every strip clear: byte-equal.
- The Great Wall, bridges and walls are CPU-built meshes: never posted, so never footprints (roads pass under the Great
  Wall, as stock).
- `ClearanceMemo` (per load, the producer's worker only): a plot's move keyed by everything its pieces and the search
  read (its index, band, city mark and edges, the neighbours' bands, the shaping options, the hulls near it); a re-lay
  searches only plots whose neighbourhood changed, the output byte-equal to a search.

**The product path [C, code].** The model layer (`srv_model_layer_c5r.cpp` `accept()`, render thread, every resolved tap)
posts each instance on the scene target of a landmark file whose landmark rows name an improvement (or a resource), and
of every city block / city piece file, once per epoch (key: file, part, the anchor in quarter units; a skinned animal in
steps of 8), into the header-only `ClearanceSlot` (`srv_extras.h`): the part's vertices in model space (read once per
part from the file's buffers, at most 2 ms of reads per tap, the copy released again when the renderer had let it go) and
the instance rows. Only while a producer with the rule armed the slot: otherwise nothing is read or copied. The roads
producer (`srv_extra_roads.cpp`) takes the posts in `refresh()`, turns them into hulls on its worker (iso = world + the
cut grid's ox / oy; plot by the anchor, x wrapped on a wrapped map; one hull per rigid model and anchor, one hull per
skinned model and plot joined from its first 4 poses, later poses ignored), keeps them per plot for the load (bound
65,536), drops a plot's footprints when the feed's
improvement, resource or their state on it changes (then a new epoch: the layer posts what stands there again), and asks
for a production through the existing path when the footprints on or beside route plots change (a hash). The compose
stays on the worker (X3.9a). Lines: the producer's start line ends "; RoadClearance 1 (...)"; once, when 30 s after the
load's roads were first in force no tap frame has come, "roadlayout: RoadClearance 1: no model tap frame N s after the
roads (the model tap runs only with ServerLandmarks = 1) ..." (the one line without a model tap; the rule then does
nothing); "roadlayout: clearance: N model footprints on P plots ... (K re-lays since the last line)" when the route-plot
footprints change, at most one line per 10 s; "roadlayout: clearance: R route plots with model footprints, H crossed
..., M pass points moved ..." when the rule's figures change (none while all are 0); totals `clear_*`; the layer's
models line ends " clearance taps=...".

**Recount of step 1's five recordings [C, 2026-12-01 21:4x, `render/evidence/0454/4936/recount_4936.sh` over step 1's
copies on F: (read only) and fp TSVs; this branch's c5r_roadgen].** Layouts: 0 stock, 1 and 2 as X4b.1, **1c / 2c** = 1 / 2
with the rule (`--clearance`: every improvement, resource and city model of the recording's tap frames, as the product
keeps them per load). Route plots crossed (overlap >= 1 sample^2) / deep (>= 20) / the strip over the anchor:

| Session | Class | Plots | Crossed 0 / 1 / 2 / 1c / 2c | Deep 0 / 1 / 2 / 1c / 2c | Over the anchor 0 / 1 / 2 / 1c / 2c |
|---|---|---|---|---|---|
| keep0 | improvement | 21 | 16 / 21 / 20 / 9 / 11 | **14 / 18 / 18 / 5 / 8** | 15 / 18 / 18 / 6 / 8 |
| keep0 | resource | 1 | 1 / 1 / 1 / 1 / 1 | 1 / 1 / 1 / 1 / 1 | 1 / 1 / 1 / 1 / 1 |
| keep0 | city block | 15 | 14 / 13 / 13 / 11 / 11 | 3 / 5 / 5 / 5 / 5 | 13 / 12 / 12 / 11 / 11 |
| keep0 | city piece | 10 | 2 / 2 / 2 / 2 / 2 | 1 / 2 / 2 / 2 / 2 | 0 / 1 / 1 / 1 / 1 |
| keep0 | all | 30 | 25 / 29 / 28 / 17 / 19 | 19 / 24 / 24 / 11 / 14 | 23 / 26 / 26 / 14 / 16 |
| s124422 | improvement (all) | 9 (12) | 6 / 9 / 8 / 2 / 2 (9 / 12 / 11 / 5 / 5) | 5 / 6 / 7 / **0 / 0** (6 / 7 / 8 / 1 / 1) | 4 / 5 / 5 / 0 / 0 |
| r214920 | improvement (all) | 9 (12) | 3 / 7 / 6 / 2 / 2 (7 / 10 / 9 / 5 / 5) | 2 / 2 / 2 / **0 / 0** (4 / 4 / 4 / 2 / 2) | 1 / 2 / 2 / 0 / 0 |
| r111456 | improvement (all) | 9 (12) | 5 / 7 / 7 / 2 / 2 (8 / 10 / 10 / 5 / 5) | 4 / 4 / 4 / **1 / 1** (5 / 5 / 5 / 2 / 2) | 4 / 4 / 5 / 1 / 1 |
| a140930 | improvement (all) | 9 (12) | 6 / 9 / 8 / 2 / 3 (9 / 12 / 11 / 5 / 6) | 4 / 6 / 6 / **1 / 1** (5 / 7 / 7 / 2 / 2) | 2 / 5 / 5 / 1 / 1 |

Models anchored off route plots crossed: 0 in every layout and session (1c and 2c included). City pieces: one grows by 1
sample^2 (the castle at 100,30 in keep0, 92.1 -> 93.4); every other city model's reach is the same or less.
- **keep0's 18 deep improvement crossings under RoadLayout 1 drop to 5, not to near 0 as the brief expected.** The five:
  (100,27) a citadel whose fortress covers most of the tile (680 sample^2 inside the strips); (99,31) a cluster of 12
  customs-house pieces across the tile; (101,24) a cotton plantation's rows, (101,26) a pair of monoliths and (105,26) a
  farm building, where every pass point that clears the model takes the road deeper into the city blocks on the same or
  the next tile, which the rule refuses. Under 2c, 8 (the denser all-connections network leaves less room).
- The rule's figures (keep0, 1c; c5r_roadgen's line): 38 route plots with model footprints, 22 hit, 21 moved (at most 22
  iso samples), 9 cleared outright, 13 still within the half width + margin of a model (the least reach kept; how many
  of them only graze is in the table's crossed / deep columns, not counted per plot); 4,752 pass points tried.
- The named cases (X0.1, X0.3) are not in any tap view (as X4b.1): their strips are those of layout 1 / 2.
- [Superseded the same evening, kept as a trace: a first count without the city kind gave keep0 deep improvement 4 / 7
  (1c / 2c) but pushed roads into city blocks on 6 plots and onto two wonders anchored off route plots (crossed 2 / 2).]

**E8 indication [L offline, 2026-12-01 22:04, workstation busy (another team's run_all and my own builds), PERFORMANCE.md:
no claim].** `render/evidence/0454/4936/e8_4936.sh`: the whole huge map's production (network + layout, c5r_roadgen
`--repeat 9`, one thread), 5 interleaved runs per arm, median of the run medians: keep0 (3,414 footprints on 109 plots)
plain 17.7 ms, with the footprints and no memo 91.9 ms, with the memo (every production after the first) 19.3 ms;
s124422 (452 footprints on 47 plots) 17.2 / 30.2 / 17.7 ms. So the first production after a batch of new footprints costs up to about
75 ms more on the producer's worker on a busy region of the huge map; the render thread does none of it (the compose
and the production run on the worker, X3.9a), and the memo brings a re-lay back to within 2 ms of the plain one. A
production does not hold the scene (X3.9a), but a compose queued behind it waits for it (the 500 ms bound stands).

**Live smoke and E1 on the product path [L, 2026-12-01 22:12-22:57 EST, W8, workstation; MC-B GO #26752].**
- Set-up: c5h-55-a (VP 5.5 mods form, EXE build 26577625, on F:, read latency max 1.1 ms), `smoke_4936.sh` (a copy of W3's
  `smoke_4938.sh`): lay.py prep of this branch's build (server.exe, proxy, composite; the DLL from deps/dll.lock's
  126d6de1a), helper on, SQLITE_LOGGING 1; save: a copy `C5H-4936-E1L_0200` of `keep/vp55-saves/HI-KIT-MEDIEVAL-LARGE-55-T200`
  (`699e9bde...`: Large, 21 majors, Netherlands medieval, turn 200: roads and improvements in view at the load); each arm
  `perf/profilekit/acceptance.py run --config inc2 --no-ledger`, autoplay 200 -> 204, hidden. Both arms ServerRenderer 1,
  ServerLandmarks 1, EnableVisualAdditions 1, RoadLayout 1; ON RoadClearance 1, OFF 0.
- **E1: `statscmp` IDENTICAL, 15 tables, 32,400 rows, turns 200-204, exit 0** (build 70d816f24: server `f036a67d...`).
- **Smoke, part 1 (the same build), ON arm:** acceptance exit 0, no box; server.log `extras: RoadClearance: in effect`;
  the start line with "RoadClearance 1"; the layer's line (438 improvement, 78 resource, 108 city files of 624); 3,639
  footprints by the end; at the last production 219 route plots with model footprints, 140 crossed as
  laid, 126 pass points moved, 97 still within reach; 0 "LOUD: roadlayout" lines (the run's 30 LOUD lines are the model
  store's R3 note and the remote layer's "Unit instance no longer live" notes, as in the OFF arm). **Finding:** every new
  pose of an animal grew its joined hull, changed the route-plot hash and asked for a re-lay, about every 70 ms (1,584
  footprint lines in 12 min); the "no model tap frame" line was written at the first production, 6 s before the first
  tap frame; an all-zero rule line at the load. Fixed in c67f931f7 (an animal's footprint from its first 4 poses, the
  footprint line at most every 10 s with a re-lay count, the no-tap line only 30 s after the roads, no all-zero line).
- **Smoke, part 2 (the fixed build c67f931f7, server `a4034cde...`), ON arm on the same save copy:** acceptance exit 0, no box,
  the same lines; footprint lines 30; the no-tap line not written (the first tap frame came 18 s after the roads); 0
  "LOUD: roadlayout". At the last production 214 route plots with model footprints, 124 crossed as laid, 107 moved, 89
  still within reach, 211 of them from the memo. `server/evidence/0454/4936/relays_4936.py` on the arm's render.log lines
  (after the rule's first footprints, about 8 min): **119 re-lays** asked for by new footprints (new views and animals'
  first poses); **45 productions put in force** (decals changed median 5 on 2 plots; the first 434 on 313), worker ms
  median 28.1, p95 154, max 180 (the first productions' searches, up to 13,272 pass points; later ones mostly from the
  memo); **94 composes on the worker**, median 11.0 ms, p95 16.3, max 16.7; **the scene's hold per compose** median 21 ms,
  p95 133, max 219 (the 500 ms bound never reached; X3.9a's Tiny smoke: max 213.5). A re-lay is asked for only when the
  hash of the footprints on or beside route plots changes, and a production that changes no decal puts nothing in force
  (no compose, no re-bake). Nothing of it runs on the render thread. Indication only (one run, the machine shared).
- End, both parts: lay.py restore ok, saves auto and auto/prev back by hash, CP XML by hash, DLL on `dll.original_sha256`
  (fd2fc01f, SAME), provision verify ok with no warning; the copy's leftover `<user>/VP64` (27 report files of earlier
  runs) moved aside by SHA-256 before and back after (MC-B #26766); the runs' `cache/stats.db` (the copy had none) moved to
  the out folder. Logs and lines: `F:/c5-64bit-work/0454/w8/out1/` (E1 arms), `out2/` (part 2); DIAGNOSTIC, not committed.

**Tests [C, 2026-12-01].**
- `c5r_extras_roads` 44 cases, 0 failed (`render/build.py --test -R c5r_extras_roads`): 9 new: the hull and the table
  (order-free, duplicates once, thinned past 64 points, refusals); a footprint on the through curve (-4.0 -> 3.87 iso,
  half width + margin 3.27), on a spur (-2.83 -> 4.12), on a dead end (-2.0 -> 3.54), on an edge's middle (unresolved,
  no worse, deterministic); byte-equal for an empty table, footprints off route plots, a clear footprint, a city plot,
  a spline style; city hulls alone never move, a farm with city blocks above moves down and the blocks are not
  approached (6.0 -> 10.2), below moves up; 16 random maps (half wrapped, tidy and all connections) with footprints on a
  third of the route plots: 0 crossings, 0 loose ends, only plots with a footprint on or beside them change, every moved
  plot's lines inside its hexagon, the same bytes for the reverse order and with the memo (all memo hits the second
  time; one footprint moved: at most 7 plots searched again); refusals (another map's table, a non-finite point, a hull
  of two points, a bad kind, kinds missing, options out of range).
- `run_extras_test.py`: test_extras 176, test_roads_producer 738 passed (TestClearance plain and threaded: the slot armed
  only with the rule, the "no model tap" line not before its delay and then once, no all-zero rule line, a post -> a
  footprint -> one re-lay with the pass point moved, the same model again and an off-route model: no production, bad
  posts counted, an animal's poses joined and its 5th-7th poses no re-lay, the throttled line's re-lay count, a city post kept
  as kHullCity without a production, the feed's improvement change drops the footprint and starts a new epoch, an old
  epoch's post refused, a new load starts afresh, the memo used on the next production, the totals; FootprintOfPost on
  a wrapped map, in the field's frame).
- bundle_format_test `TestRoadClearanceConfig` (4 taken, 5 refused naming the key); test_options 1464 / 0 in the x86
  and x64 trees (RoadClearance's row, its state under the switches); the installer's `test_options_schema.py` (31 OK;
  its pin of the page's road rows now has RoadClearance after RoadLayout).
- **Every builder [C, 2026-12-01 23:04 - 2026-12-02 01:06, head f95c1c345 = this branch with origin/main merged;
  `server/evidence/0454/4936/allb_4936.sh` phases 1-3]:** build_server release (126d6de1a pins) OK; run_all's 10
  library-free suites OK (render-host 313, cut-tap 1, decal-tap 13, fow-scene 3, overlay-scene 3, shadow-ice-scene 6,
  water-scene 29, forest-scene 3, scenebundle-programs 5, scenebundle-py 42; 0 skipped); test_farmfields_build OK (18 cases);
  build_units_tests OK and the units runner 7 passed; test_units_extras 14/14; build_unitfeed OK; build_sceneshot
  --smoke OK; run_extras_test plain and ASan (test_extras 176, test_roads_producer 738, no ASan report); render ctest
  112/112 (all 459 targets built); test_options x86 and x64 1464 / 0 and options ASan OK; options_boot 13/13;
  test_proxy_rt 241/241; test_safety_static 55 passed. After the second merge of origin/main (5102, 5109, the schema pin):
  build_server release OK, run_extras_test (176 + 738) and the schema test (31 OK) again, 2026-12-02 01:09-01:14 on 45d293dfc.
- **Rule A [L offline, MC-B's slot #26870, 2026-12-01 23:59 - 2026-12-02 00:34, head f95c1c345]:** scenelib check OK (the
  C: copy equals the master, 17 bundles); `run_all --only offline-equals-live` on the library with mods548-vt: 18 passed,
  0 failed, 0 skipped (731.9 s); `test_roads_scenes.py`: 18 passed (898.6 s; E2 off byte-equal, E9 on lays out and
  differs, the refusals). The default (RoadClearance 0) draws as before.

**Commands.**
```
ROADGEN=<c5r_roadgen.exe> SRC=F:/c5-64bit-work/0454/w2 WORK=<C: scratch> bash render/evidence/0454/4936/recount_4936.sh
ROADGEN=<c5r_roadgen.exe> WORK=<the same> [LABEL=keep0] bash render/evidence/0454/4936/e8_4936.sh
bash server/evidence/0454/4936/allb_4936.sh 1|2|3|4|5          # every builder; 4 and 5 (rule A, roads scenes) in MC-B's slot only
bash server/evidence/0454/4936/smoke_4936.sh build|dry|check|prep|e1|statscmp|end [INST] [e1on|e1off]
```

### X4b.3 Bent roads meet their neighbours on the hex seams (ticket 5236, fork #54, impl-5236, account B, 2026-12-05)

**The report.** Fork #54 (2026-12-05, 0.1b7): with `RoadClearance = 1` and the two-lane city-connection look, roads that
bend around an improvement "no longer join on the hex seams" (a screenshot on the issue; not downloaded, D308).

**Cause [C, code; reproduced offline below].** The rule moves only the plot's own pass point; the edges' middles stay
(`halfEdge` reads the unmoved pass points), so the centre lines still meet. But in style Line (the product's) the moved
plot's legs run straight from each edge middle to the moved pass point, so they leave the seam at a new angle, while the
neighbour's leg keeps the old one (the line between the two unmoved pass points). `strip()` cuts each strip's end square to
its own piece's last step (`nrm = unit(next - prev)`), so on the seam the two strips' ends are turned against each other
by that angle: a wedge (gap on one side, overlap on the other) at the outer edges, and with two lanes (`kLaneCentre` 0.6 x
the drawn half width either side) each lane's end jumps sideways by about 2 x sin(angle / 2) x 0.6 x the half width. One
strip of a plain road shows little of it (half width 2.27); two lanes at 1.75x (half width 5.6 road, 7.5 railroad) show
the jog. Junction legs and spurs of a moved plot had the same fault.

**Reproduced offline [C, 2026-12-05 15:0x, `server/evidence/5236/seams_5236.py`, c5r_roadgen of main dfbb1abf8].** Step 1's
keep0 recording (read only, `F:/c5-64bit-work/0454/w2/keep0` and `fp_keep0.tsv`: 128 x 80, wrap, 784 route plots, of them
167 road and 168 railroad connection plots; 3,414 footprints), the connection look at 1.75x, one strip or two lanes,
layouts 1 (tidy) and 2 (all connections, junction through), each with and without the rule (`c`). A seam = two piece ends
of different plots within 0.5 iso samples; a jump = the two ends' directions (over the strip's first subStep, 2.5)
turned by more than 0.5 degree:

| Layout | Seams | Jumps | of them both sides a connection, two lanes | Worst angle | Worst outer-edge jump | Worst lane jump |
|---|---|---|---|---|---|---|
| 1 | 764 | 17 | 0 | 20.21 deg | 0.80 | - |
| 1c | 764 | 43 | 17 (lanes) | 73.65 deg | 9.02 | 5.41 |
| 2 | 1,109 | 47 | 0 | 20.21 deg | 0.80 | - |
| 2c | 1,109 | 78 | 18 (lanes) | 63.07 deg | 7.87 | 4.72 |

(Samples; the edge and lane jumps from each side's drawn half width.) Worst seams under 1c: (99,31)|(100,32), (103,26)|(104,26),
(104,26)|(105,26), the customs-house and citadel plots of X4b.2.
- **The 17 / 47 jumps without the rule have another, older cause** (the count [C]; the cause [I], from the code): a branch
  (spur) of a plot whose through-line bends runs from its edge's middle to the hub on the through-line's arc, not to the
  pass point, so it leaves the seam up to about 20 degrees off the line its neighbour arrives on. On plain plots only in
  keep0 (half width 2.27: at most 0.8 samples at the edge). Not this ticket's (unmoved output stays byte-equal); noted for
  the two-lane merges ticket 5244.

**The fix [C, code; tests below].** `roads.cpp` `piecesOf`: for a moved plot only (shift != 0), every piece end on an edge's
middle (`seamLeads`, matched by position against the edges in the piece's `dirs`) gets a straight lead along the edge's
line (`seamLines`: the direction `halfEdge` draws between the two unmoved pass points, the line the neighbour's leg and the
bridge placer's `edgeCrossing` use), as long as the plot's drawn half width and at least `subStep` (so the strip's first
step lies on it and its end is cut square to the seam exactly), then a cubic Hermite blend (`seamLeadFront`, 12 steps)
into the moved leg, joining it `reach` = lead + max(8, 3 x half width) along the original piece, capped at 0.8 of the way
to the piece's point nearest the pass point (so a through-line's turn and the hub its branches end on are left alone) and at
0.45 (two seam ends) or 0.6 of the piece's length. The through piece gets its leads before the branches read it
(`alongFrom`), so a merging branch still ends on the line. The clearance search calls `piecesOf`, so it judges the led
pieces (hexagon, own crossings, city models). An unmoved plot, and `RoadClearance = 0`, are byte for byte as before;
`ClearanceMemo`'s key now includes `subStep`. RoadClearance stays a visual addition, default 0 (D169).
- **A second fault the random maps found [C, test]:** with the leads alone, 227 of 6,261 seam ends of moved plots still
  left off their edge's line. All were branches merging into a through-line (style Line, `alongFrom`): with the hub moved
  near an edge, the merge's end, `mergeLength` (22) along the line from the hub, ran off the line's end and landed on the
  seam, over the neighbour's strip, at the branch's own angle. For a moved plot the merge now ends at most half the way from
  the hub to the line's end (`alongRoom`); unmoved plots and lineJitter's merges as before.

**Results [C, 2026-12-05].**
- `c5r_extras_roads` 49 cases, 0 failed (`F:/c5-64bit-work/5236/rb-base`, branch with main merged at d32339abb, 5192's
  fort case included).
  The new case `clearance_bent_roads_meet_on_the_seams` **failed on main first** (commit 622495380 on main dfbb1abf8's roads.cpp: 33 failed checks;
  the moved plot's two seams turned 21.86 deg (road) / 29.02 deg (railroad) on a straight connection and 30.00 / 38.21 deg
  on a 60-degree bend, lane centres 1.27-2.96 samples apart; random maps 6,104 of 6,261 seam ends off the line, worst
  44.72 deg) and passes now: 32 maps (straight / bent, road / railroad connection, one strip / two lanes at 1.75x, tidy /
  all connections), every seam of the moved plot within 0.5 deg (0.00), the other plots' decals byte-equal to the layout
  without the rule; random maps 5,842 seam ends of moved plots, 0 off, worst 0.02 deg. The existing clearance cases
  unchanged in result; their random maps: 1,833 plots hit, 1,822 moved, 233 left within reach (main: 1,824 / 240).
- keep0 again with this branch's c5r_roadgen (`F:/c5-64bit-work/5236/count/out_fix_keep0/seams.txt`): **1c and 2c now have
  exactly the jumps of 1 and 2** (17 / 47, the older spur cause, max 20.21 deg, edge 0.80), lane jumps 0 (were 17 / 18),
  worst 20.21 deg (was 73.65 / 63.07).
- `run_extras_test.py --out F:/c5-64bit-work/5236/extras-test` (the server's producer, TestClearance included): OK,
  test_extras 250 passed, test_roads_producer 738 passed, the injected failure caught.
- Not run: a live look in the game (MC-B #31389: only if the numbers left a doubt); rule A (`RoadClearance` defaults to 0
  and the unmoved layout is byte-equal, so the recorded scenes do not change).

**Commands.**
```
python -I perf/quietlock/quietlock.py run --who <t> --what "roads" -- python render/build.py --config Release --target c5r_extras_roads --build-dir <F: dir>
<F: dir>/tests/extras/c5r_extras_roads.exe          # ctest needs c5r_test_launcher (all targets); the exe alone runs every case
python -I server/evidence/5236/seams_5236.py <bundle copy> <fp_<label>.tsv> <c5r_roadgen.exe> <work dir> <out dir>
```

### X4b.4 Proposal: bend around pastures, go through villages and towns (fork #54's idea, 2026-12-05; not built) [I]

The reporter's refinement: the clearance should bend roads around pastures and the like, but let them run straight
through villages and towns, where a road belongs. For the owner to decide later; nothing of it is built.
- **Which improvements count as "through"** (proposed): the settlements a road runs into in life. In VP: the Village
  (`IMPROVEMENT_TRADING_POST`, VP's name for the trading post) and the Town (`IMPROVEMENT_CUSTOMS_HOUSE`, the Great
  Merchant's improvement, VP's name for the customs house) [I: names to be confirmed against the DLL's text table], and
  the civ-unique settlements of the same kind (`IMPROVEMENT_FEITORIA`, `IMPROVEMENT_KASBAH`, `IMPROVEMENT_MOUNTAIN_CITY`
  [I: whether each stands for a settlement in VP's data]). Forts and citadels are hubs since 5192 (X3.21) and keep their
  clearance (5192 kept it). **Around** (as now): farm buildings, pastures and camps with their animals, plantations,
  mines and quarries, lumber mills, the Great People's academy, manufactory, holy site and landmark, monoliths and
  every other improvement or resource model.
- **Why it fits the measurements:** of X4b.2's five deep crossings left in keep0 under 1c, (99,31) is a cluster of 12
  customs-house (Town) pieces across the tile: no pass point clears it, and the road would rather run through the town.
- **How it could be built:** the model layer already posts each footprint with its landmark row (the improvement it
  draws); a "through" improvement's footprint would be posted as `kHullCity`-like "never a reason to move" (or not
  posted), so the road keeps its straight line through it while still not being pushed deeper into it by a neighbour's
  move. One more key or a fixed list: the owner's choice (a list key costs an installer row, D255).

## X4c River crossings: no road through the river bed under a bridge (ticket 5241, fork #57, impl-5241, account B, 2026-12-05)

**The report.** Fork #57 (2026-12-05, 0.1b7, a trusted reporter): where a road or railroad crosses a river the bridge
model appears, but the road is also drawn below it through the water; most visible with the two-lane city-connection
look, whose lanes straddle the bridge (a railroad screenshot on the issue; not downloaded, D308). The reporter suggested
two bridges, a wider bridge, or merging the lanes across it.

**What stock draws (D66: the reference) [C, offline, read only, 2026-12-05].** Script `server/evidence/5241/stock_river_5241.py`
on the huge bundle `F:/c5-64bit-work/0454/w2/huge` (`C5H-0301-HUGE_0350`, c499d3c6..., turn 350; its decal tap is the EXE's
own route curves; the active team has Engineering, so the EXE draws its bridges), river edges from the plots dump of the
same save (`F:/c5-64bit-work/0454/4930/analysis/loads/plots_live-L1.json`: the bundle predates ticket 0631, its feed has
no river edges):
- 144 hex edges between two revealed route plots carry a river (965 do not). **Stock's route curve runs through the river
  bed at every one of them:** each of the 144 has route-decal vertices closer than 4.85 iso samples to the edge's middle
  (along the crossing, within 16 across it); the nearest centre line is a median 2.69 iso samples from the middle, the
  same as on plain edges (2.52). This agrees with terrain-decals.md P9 (a road across a river is the ordinary route curve,
  priority 0.7, drawn over the riverbank decal, 0.4) and with landmark-renderer.md 8.3 (without the bridge technology the
  curves end short of the river and there is no bridge).
- So stock also draws its road under its bridge. Stock's own connection railroad strip (half width 4.30) is already wider
  than the bridge's deck (+-1.85 across, +-5.8 along, X0.2), so a stock railroad connection shows beside the deck too [I:
  not looked at live in this ticket].
- **The river bed** (`server/evidence/5241/river_profile_5241.py`, the same bundle's height field `load0003.c5hf`): along
  the line between the two plots' centres the ground dips a median 0.83 world units below the banks at the edge's middle;
  ground 0.5 below the banks reaches a median 5.0 iso samples from the middle (p10 2.5, p90 8.5), 1.0 below a median 0
  (p90 2.5). The riverbank decal is about +-13.7 iso samples wide (texture, not water). So the bed is about +-5 iso samples
  and the deck (+-5.8) spans it.

**Why ours shows it [C, code].** Under `RoadLayout` 1/2 our pieces end on the edge's middle as stock's do, so the strip
runs through the bed; the bridge placer (0808) puts the deck on that middle. The two-lane looks (`RoadConnectionLook` /
`RailConnectionLook` 4-6) draw two strips of 0.4 x the drawn half width centred 0.6 x it either side (roads.h kLaneHalf,
kLaneCentre): a railroad connection at look 4 has lanes from 0.86 to 4.30 iso samples off the centre line, against a
deck of +-1.85 (deckScale 1); at look 6 lanes 1.5-7.5 against a deck of +-3.24. Both lanes run past both sides of the deck,
through the bed. The deck's width already follows the one-strip looks (0807's deckScale), not the lanes.

**The fix (`render/src/extras/roads.cpp`, `roads.h`; RoadLayout 1/2 only) [C, code].**
- **Input:** `PlotIn::river` (bit d = a river on the plot's edge in direction d; `riverOn` reads both plots of the edge).
  `srv_extra_roads.cpp` `RoadMapFromTable` fills it from the feed's `riverEdges` (only with `PlotRecord` known bit 2; bit
  0 W of river = east edge (direction 0), bit 1 NW of river = south-east (5), bit 2 NE of river = south-west (4); set on
  both route plots of the edge). The producer re-lays when only the river bits change; its table line names "N river edges
  between route plots (ticket 5241)" when there are any. `render_roadlayout_state` (RoadSpanText) writes a fourth field
  `i:band:city:river` only where the mask is non-zero; texts of three fields read as before.
- **The cut (`riverCuts`, the end of `piecesOf`):** every piece end on the middle of a drawn river edge is cut back
  `LayoutOptions::riverGap` = 5.0 iso samples along the piece (`Piece::bank` marks it); a remainder under one iso sample
  is dropped. The strip so ends on the bank, 0.8 under the deck's end; the bed is clear on both sides. Without the bridge
  technology (no bridge) the road ends at the bank, as stock's curve does then. A crossing our layout joins where the EXE
  drew no bridge this session (X0.2 "Not covered") now shows the two banks' ends with no bridge between them, where
  before 5241 the road ran on through the water [I: the server cannot make a bridge the EXE did not build].
- **Two lanes close onto the deck (`strip`):** towards a bank end the lane centres' share of kLaneCentre goes from 1 to 0
  by a smoothstep over kLaneMergeLength = 12 iso samples, ending kLaneMergeHold = 2 before the cut; there the two lanes
  are one track (the second lane is not drawn where both lie on the centre line). The merged track's half width 0.4 x the
  drawn half width (road connection 1.28 x the look's scale, railroad 1.72 x it) is inside the deck's 1.85 x deckScale at
  every look, so the track runs onto the deck.
- Unchanged: the bridge placer (`edgeCrossing` reads `halfEdge`, not the pieces), every piece not ending on a river edge,
  the network. `checkLines` counts a cut end as `riverEnds`, not an overshoot. The clearance rule's memo key takes the
  plot's river mask and riverGap (its search judges the cut pieces).
- **No new key (MC-B #31709):** it corrects `RoadLayout`'s own look, an extra that is off by default; stock is untouched
  (RoadLayout 0 makes no producer). `riverGap` 0 gives the old layout byte for byte (a test value, no option).
- **Rule A:** no library bundle changes: of the scene library's 17 bundles only `C5H-0742-OVERTAKE` (2026-12-04) has river
  edges in its feed, and it has no `render_roadlayout`; `test_roads_scenes.py` plays TINY and HUGE, both recorded before
  ticket 0631 (river edges 0: byte-equal by the unit test's (a)).

**Results [C, 2026-12-05 21:1x-21:5x, workstation, Release builds in `F:/c5-64bit-work/5241/rb`, logs `.../5241/logs`].**
- `c5r_extras_roads`: the new case `river_crossing_leaves_the_bed_clear` **failed first** (commit e4bd29c51: the input,
  the lane merge and the checks without the cut; 205 failed checks, every crossing "the river changed nothing", 36-72
  vertices in the bed, lanes up to 7.53 off the line at the bank against a deck of 3.24; the other 49 cases passed) and
  **passes with the fix** (50 cases, 0 failed): 60 crossings (three edge axes, straight and bent, road and railroad,
  plain and looks 0 / 3 / 4 / 6), 0 vertices in the bed, both banks reached, merged lanes within the deck's half width at
  the bank and open again 21-24 along, only the crossing's two plots changed, `edgeCrossing` identical, riverGap 0 and
  no river byte for byte as before; random maps (8, a river on a third of the drawn edges, two lanes at 1.75x) 1,804 bank
  ends, deterministic, no new crossing or overshoot.
- `run_extras_test.py --out F:/c5-64bit-work/5241/extras-test`: OK, test_extras 387 passed (`TestRiverEdges`: the
  feed's bits onto both route plots, none without known bit 2 or off the routes, the span text's fourth field, its
  refusals; against main it does not compile: no `PlotIn::river`), test_roads_producer 738 passed.
- **Offline count on the huge bundle** (`c5r_roadgen --plots huge_rivers.bin` = `plotsbin.py --rivers` with the plots
  dump, style line, fillet and merge 22, into copies of the bundle's decal image under `F:/c5-64bit-work/5241/count/`;
  `stock_river_5241.py --dtap`): our tidy layout joins 92 of the 144 river edges between route plots. River edges with a
  route vertex in the bed: **stock 144, ours before 92 (every joined one), ours now 0** with plain looks, **1** with two
  lanes (looks 4 and 6: (52,27)-(52,28), one lane corner 4.80 along where the bed test's line is 4.85, under the deck:
  the leg meets the edge a few degrees off the axis). 184 bank ends, 0 crossings, 0 overshoots in every variant. The 965
  plain edges unchanged (672 with a vertex in their middle, as before).
- Not run: a live look in the game, pictures (sceneshot) of a crossing. A live picture of a two-lane crossing with the
  bridge is the remaining check of the look.

**Commands.**
```
python -I perf/quietlock/quietlock.py run --who <t> --what "roads" -- python render/build.py --config Release --target c5r_extras_roads --build-dir <F: dir>
python -I perf/quietlock/quietlock.py run --who <t> --what "roadgen" -- python render/build.py --config Release --target c5r_roadgen --build-dir <F: dir>
    # build.py takes one --target: give two and only the last is built (seen 2026-12-05)
python -I render/evidence/0454/4933/plotsbin.py <bundle> <out>.bin --cities <plots.json> --rivers [<plots.json>]   # C5RP v2
<F: dir>/tests/extras/c5r_roadgen.exe --plots <out>.bin --style line --fillet 22 --merge 22 [--river-gap G] [--conn-rail-lanes ...] --dtap <bundle>/decals/load0003.dtap --out <copy>.dtap
python -I server/evidence/5241/stock_river_5241.py <bundle> <out>.tsv <plots.json> [--dtap <copy>.dtap] [--each]
python -I server/evidence/5241/river_profile_5241.py <bundle> <plots.json>
```

**Not built (a proposal for the owner) [I].** A wider bridge for the two-lane looks (the deck scaled to the lanes' outer
edge: 7.5 / 1.85 = about 4x for a railroad connection at look 6, 2.3x at look 4; the mesh's railings and piers stretch
with it), or a second bridge per lane (the EXE builds one mesh per crossing, so the second would be a copy of its buffer
placed by the server on the other lane's line).
Either keeps two lanes over the water; the merge keeps one track over it, as a real double track narrows onto a
single-track bridge.

## X4d Why there can be no bridge on a river: the EXE must have been told (ticket 5762, fork #112, impl-5762, account B, 2026-12-18)

The report: "on the latest 0.1b9h1 I am not seeing bridges across rivers" (VP 5.5.1 with EUI; no save, no options file yet).
**The picture** (looked at 2026-12-18 12:2x under D431, not committed): Rome, size 18, with railroads and stations, fields and
a river loop south of it. At four crossings or more our road ends on both banks, its two lanes closed into one track at
the water, and there is no deck on any of them. So the team has Engineering, and *"the technology is missing", this
section's first answer of 12:10, is wrong for this report (corrected the same day)*.

**What the picture rules out.** The two lanes close into one at a river only on an edge that our layout draws
(`riverCuts`) [C, 0.1b9h1's roads.cpp], so `placeBridge` could only have moved a deck there, never dropped it: row 9 below (Tidy
leaves an edge out and its deck with it) explains none of these crossings. impl-5763 found the same on its own. The decks
were missing before our road code. Not the era either: the same reporter's #57 picture shows the older, arched decks in
the Industrial era on 0.1b8h1, and a #103 picture a grey industrial one on 0.1b9 [L, by eye].

**Cause [L for the fault, I that the reporter's game met it this way]: the EXE is not told when the active player changes.** The DLL
reports bridge building only when the active team learns it or enters the Modern era (rows 1 to 3), the EXE asks only when a view
is made (row 4), and `CvGame::setActivePlayer` (CvGame.cpp 6445) sends nothing about it. So the decks stay away, with the technology
known, until the game is loaded again. The first way below is proved live, the other two are read from the code [C]:
- **observer mode left as another civilization** (`CONTROL_TOGGLE_OBSERVER_MODE`: the seat goes to the civilization whose turn it is; live
  in `observer-switch-minimap.md` and ticket 0716), when the first seat's team had no Engineering at the last load;
- **the AI takeover key** (`CONTROL_TOGGLE_AI_TAKEOVER`): the player gets the same civilization back, but while the AI plays the
  observer's team is the active one, so Engineering (or the Modern era's style) reached in that time is never reported;
- **hot seat**, for a player whose team has it when the first one's had not.
Told correctly: a new game in a later era and every load (the EXE asks, and the call waits for our side's answer); every way of
gaining the technology while active (research, trade, spies, free ones, team merge: all through `CvTeam::setHasTech`) [C].
A hint, no proof: on one morning the reporter showed Istanbul, Marrakech, Persepolis and Rome with full growth and
production figures, which EUI's banners give only for the own cities, in debug mode or to an observer [C,
CityBannerManager.lua 974-987].

**Live proof:** `server/evidence/5762/live5762.sh`, its predictions written before the launch. Run
2026-12-18 13:00-13:18 EST [L]: 0.1b9h1 from its installer, VP 5.5.1 as mods, `RoadLayout` 1, looks 5/5, a T350 save, each
state three crossings of 8 s. "Handed over": the most EXE-built draws in one frame (decks and city walls); "met": decks at our placer.

| state | active team has it | handed over | met | moved | dropped | pictures |
|---|---|---|---|---|---|---|
| a: save loaded, Egypt | yes | 29 | 21,581 | 12,472 | 9,109 | decks |
| b0: its copy without Engineering, loaded | no | 6 | **0** | 0 | 0 | none |
| **b1: the same process, observer, then seated as America** (37 crossings) | **yes** | 6 | **0** | 0 | 0 | **none: lanes closed on both banks, water between** |
| b2: the same process, America loses and learns Engineering again | yes | 30 | 21,654 | 13,176 | 8,478 | decks, the first within 10 s |
| c: the seat of b1 saved and loaded in a new process | yes | 27 | 19,888 | 12,266 | 7,622 | a deck at each crossing looked at |

b1 and c show the same civilization, turn and camera: only the load lies between them, and b1 is the look of the reporter's
picture. b2 shows that the DLL's message alone brings the decks, without a load. The server's log prints its bridges part
only once a first deck was met; b0 and b1 have no such part, which the counter first read as "not judged" and now as 0.
The 6 draws left in b0 and b1 are taken to be walls [I], so the model layer loses no deck. Dropped decks: row 9.
**Not shown:** that the reporter changed seats; AI takeover and hot seat; a game without the patch, where the same must
happen, since only the EXE and the DLL make it [I].

**For a player without the fix:** save and load; the decks come back. *(This paragraph said "the fix, not written here" until part two, below.)*

### X4d.1 The fix in the server (ticket 5762 part two, impl-5762, 2026-12-18)

`RemoteEngineUtility::PublishActivePlayer` (`server/src/remote/srv_remote_objects.cpp`) forwards the call and then, through
`SrvRemote::ForwardActivePlayer` (`srv_active_team.h`), asks the DLL's own interfaces for the new active team; if it has bridge
building it forwards `GameplayBridgeChanged(true, style)`, the style by the DLL's own expression (`LAST_BRIDGE_ART_ERA`). One line in
server.log. It is to be taken out when the DLL sends it itself (ticket 5766, `CvGame::setActivePlayer`).

- **When it is called [C, DLL cd49e5a20]:** the DLL has one caller, `CvGame::setActivePlayer`, only on a real change and only with
  graphics initialized; the new player and its team are stored before. So never at the first call of a new game or at a load, and not each
  turn of an autoplay: observer mode on and off, the AI takeover key on and off, the next-player key, Lua's
  `Game.ChangeActivePlayer`, and each hand-over of a hot seat. Nothing is sent for -1, no team, no game, a team
  without the technology, or when the game names another player than the call.
- **The game's lock:** `GetGame()` takes the game-core lock until `Destroy`. The query runs inside `setActivePlayer`, which reads the same
  values without it, so the query runs with the thread's lock switch off (as `Canon` in the same file), waits for nobody,
  and has destroyed both objects before the second call crosses. Getters only: no state, no random number, nothing a multiplayer
  game could differ by.
- **Order [C]:** both calls cross synchronously (policy `sync`), and the EXE's two entry points (0x4E1FF0, 0x62DED0) append to one message queue,
  worked off in the order of the calls.
- **Plots that become visible only afterwards [C, decompile of build 4390913, behaviour only]:** the message goes out before the DLL's fog
  update. Not a loss: the message sets the flag and queues the plots that have a route then; a route the EXE learns later makes
  it build that plot's route curve (0x583CE0), and that queues the plot and its six neighbours while the flag is set (0x5AA910).
- **Cost:** the EXE ignores a repeat with the same flag and style (0x5FD600) [C], so a hot seat pays once; when two
  players stand on different sides of the Modern era, each hand-over changes the style and lays all decks again, one plot per frame.
- **Since 2026-12-19 the DLL has its own message (X4d.3, waiting for the next pin batch); this forward stays beside it.**
- **Not covered, as in stock:** "no bridge building" is never sent (the DLL never does), so after a change to a team without the technology
  decks that were laid stay until the next load.
- **Test:** `server/tests/remote/run_active_team_test.py` (stand-in DLL objects, a recording EXE side, a second thread holding a real
  critical section); the behaviour before the ticket is built beside it and must fail in the named cases. GAP of 2026-12-18 13:53 EST:
  126 checks passed, 0 failed; the old behaviour 117 passed, 9 failed, in the six named cases only. The remote feed tests:
  422 passed, 0 failed. Server built from 0.1b9h1's cut 8bc96ff34 plus the change (cherry-pick without a conflict) and from main.

**Live proof of the fix [L], 2026-12-18 13:57-14:17 EST:** `live5762.sh`, predictions committed before the launch; 0.1b9h1 from its
installer, VP 5.5.1 as mods, VP64Server.exe 4f6c5ac5... (the cut plus the fix) over the installed one by hash, everything back by hash
(final check exit 0). Three crossings of 8 s per state (`n`: one); "line" = the new line in server.log in that process.

| state | line | handed over | met | moved | dropped | pictures |
|---|---|---|---|---|---|---|
| b0: Egypt without Engineering, loaded | 0 | 6 | **0** | 0 | 0 | no deck |
| **b1: the same process, observer, then America** (before the fix: 6 / 0) | 1, style 1 | 28 | **18,972** | 11,703 | 7,269 | decks at every crossing looked at, as in c |
| **n: new process, Egypt straight to America** (next-player key) | 1, style 1 | 6 | **1,700** | 1,700 | 0 | the crossing is hidden by a city |
| **t: new process, AI takeover key twice, Egypt learns Engineering meanwhile** | 1, style 1, at the return | 23 | **14,225** | 6,857 | 7,368 | decks |
| c: b1's seat saved and loaded | 0 | 31 | 18,899 | 11,668 | 7,231 | decks |

b1 and c lay decks on the same 18 moved and 10 dropped crossings (count of render.log's lines). **The fog order, live:** Egypt had not
revealed the route of one of America's 37 crossings, (114,14)-(114,15), and the message went out before the DLL's fog update; its deck was
laid and placed 37 s after the message (render.log of `n`: edge plot 1906 dir 1, moved 3.2). One crossing, by the log, not by
eye: Philadelphia covers it. **Not shown:** hot seat, a game without the patch, and that the reporter changed seats.

### X4d.2 What else a seat change leaves stale (by reading, 2026-12-18; none of it fixed here)

After `PublishActivePlayer` the DLL sends the fog of every plot, marks every plot's layout dirty, refreshes units with visibility rules and the
trade routes, and sets the interface's dirty bits (`CvGame.cpp` 6492-6520). Against the pictures b1-3 (after the change) and c-3 (same
seat, turn and camera, loaded):

| fact of the active team | after a seat change | why |
|---|---|---|
| bridge building and its style | **stale until a load** (X4d.1) | sent only when the active team learns it |
| **resource icons over the map** | **stale: all gone until a load** for a civilization not seated before; for the old one, those found since are missing [C; L in b1-3] | the game's own `ResourceIconManager.lua`: at the change it drops every icon and rebuilds from a table per player that (except in hot seat) was filled only while that player was seated; the EXE raises "icon created" only when a plot's resource changes. Not an observer setting, not our code; the key that shows resources only hides and shows the same list |
| resource models | resent, with a fault: raw stone and ore lie on two improvements (fort, manufactory) in b1-3 and not in c-3 [L by eye]; the EXE gets "resource appeared" on a plot whose improvement did not change [I] | the plot message carries the new team's resource; the EXE acts on differences |
| improvements, routes, ruins | correct: the new team's revealed ones are resent for every plot [C] | layout dirty |
| farm buildings, field patterns, animals' places | not a fact of the team: random per load [I] | the same in any two loads |
| fog, units hidden by visibility rules, trade routes, yield icons | correct [C] | resent, or the interface file rebuilds itself |
| city banners, unit flags, world anchors | rebuilt by their own handlers of the change [C] | `GameplaySetActivePlayer` |
| minimap edges | stale texels, stock (`observer-switch-minimap.md`) [L] | the EXE's minimap |
| national borders | not resent (the line is commented out, `CvGame.cpp` 6515), but sent by plot, not by team; same in b1-3 and c-3 [L by eye] | - |
| era, technology, war, first contact messages | sent for every team when they happen, so nothing is missed [C] | not tied to the active team |
| **EUI's grid of unit types** (lower left) | **stale: the old seat's units and numbers**, 16 types against 21 [L in b1-3, C] | EUI's `UnitPanel.lua`: its handler rebuilds the unit and city ribbons, the grid only when its hide option changes |

The second live run (X4d.1) shows both interface lists stale again: b1 without resource icons and with Egypt's unit grid (the same numbers
as b0), c with both right; after the AI takeover (t) the old seat's icons are there [L]. They are ticket 5767 (MC, 2026-12-18).
**2026-12-19 (ticket 5767):** both are fixed for VP 5.5.1 by own fixes of VP's Lua files, checked live, waiting for the owner's yes before the
merge: `../03-dll-engine-boundary/upstream-lua-fixes.md` section 23. The raw stone
on an improvement: no ticket until a player reports it.

### X4d.3 The DLL sends it itself (ticket 5766, impl-5766, account B, 2026-12-18 and 19)

`CvGame::setActivePlayer` sends `GameplayBridgeChanged(true, style)` right behind `PublishActivePlayer`, when the active **team** is another one
and has bridge building; style by the era test of `CvTeam::changeBridgeBuildingCount`. Seven added lines, the same patch on both lines: x64
`fae2d37c5` on pin f3ecf56a4, i0 `35060782c` on pin 3892d6efc; not pushed (the next pin batch), saved in `server/evidence/5766/`. The DLL had
three calls, all in `CvTeam.cpp` (3826, 3830 at the technology, 9193 at the Modern era), none with "false" [C]. Upstream's function is the same
at Release-5.5 and at master 1301e9ec5, so the fault is upstream's too [C].

**Builds and headless checks (2026-12-19 01:21-01:34 EST, [L]; server 01a5ccaf of the 0.1b9h1 take, VP 5.5.1; `server/evidence/5766/acceptance.txt`).** The
check on stand-ins: both commits 22 of 22, both parents fail exactly the 17 checks that need the message. Nine seat changes in a one-turn headless
Tiny game (`seat5766.lua`): `GameplayBridgeChanged` **0 times with the pin's DLL, 3 times with the commit** (to a team with the technology twice, back from
the observer as that team once), `PublishActivePlayer` 9 in both. D24 Tiny (x64 cc8bb6f2 against x86 9817c25f) PASS; the direct 100-turn x64 play equals the
pin's: 36,853 rows of 16 tables identical, final summary equal.

**Live (2026-12-19 04:08-04:34 EST, [L]): 0.1b9h1 for VP 5.5.1 with only its x64 DLL changed (cd49e5a20 plus the commit, fast build eb593481) and its own
server 01a5ccaf, which has no forward** (so the DLL also differs from the shipped one by the build: fast, not release-pgo), one hidden test copy, 5762's save B (Egypt without Engineering, turn 350). 5762's first run had the same save, steps
and server without the commit: no deck in b1.

| state | handed over by the EXE | met by our placer | picture |
|---|---|---|---|
| b0 Egypt, without the technology | 6 (walls) | 0 | no deck |
| **b1 the same process: observer, then America** | 27 | **21,337** | decks |
| **t new process: AI takeover key twice, Egypt gets Engineering meanwhile** | 25 | **15,911** | decks |
| **n new process: next-player key, to America** | 6 | **1,876** | the crossing is hidden by a city, as in X4d.1 |
| c b1's seat saved and loaded (control: the EXE asks by itself) | 29 | 20,110 | decks |
| h b1's process, back to Egypt | 25 | 17,377 | **proves nothing**, see the limit |

The forward's log line never came (0 in every state). b1 and c show the same decks in the same style wherever a technology popup (b1) leaves the view free. America was
already in era 5 at turn 350 (state n), so b1's decks are not the message of a new era.

- **Hot seat [C]:** each hand-over that changes the team sends one message; the EXE drops a repeat with the same flag and style (X4d.1, Cost).
- **Observer [C]:** the observer's team has no technology, so going there sends nothing; coming back is a change of team, so the message goes
  out, also when the AI learned the technology meanwhile.
- **During a load [C]:** the save reader calls `setActivePlayer` too (`CvGame.cpp` ~11227). The send sits inside the function's test for
  `GC.IsGraphicsInitialized()`, behind `PublishActivePlayer`, which goes to the same EXE queue: there is no moment at which it is
  sent and the old message was not. Before that the EXE needs none: it asks when the view is made (step 4 below).
- **The limit: a change to a team WITHOUT the technology sends nothing,** as in stock. The bridges that are laid stay, and crossings whose routes the EXE
  learns from then on get one too, until a load, which shows none. Sending "false" would not mend it [C, decompile of build 4390913,
  behaviour only; no caller has ever sent it, so nothing is proved live]: the EXE's handler (0x5FD600) stores the new flag and style and offers
  every route plot to the deck queue, but the queue (0x5AA910) takes nothing while the flag is off, and laid decks are released only when a
  queued plot is worked off (0x5AB0C0) or its route goes. So "false" only stops new decks. Taking them away needs a load or code in the EXE.
  **Not shown live:** state h of the run was meant for it, but Egypt had learned Engineering by itself before the look (`bridge=true`, turn 352), so its decks are right ones.
- **Beside the server's forward (X4d.1):** both send the same values one after the other; the second is a repeat, which the EXE drops. With an older DLL
  and no forward the fault is back (no bridges until a load), nothing worse. So the forward stays while any server is built for a pin without the commit (MC, 2026-12-18), as
  `deps/vp-5.4.8/dll.lock` (40f92d7b6), which does not get it; the removal waits on branch `task-5766-forward`.

**What else is sent when the active team learns or changes something, and not at a seat change** (by reading the DLL [C]; effects [I]; not
changed, beside X4d.2's table):

| call | sent when | at a seat change |
|---|---|---|
| `Soundtrack_DIRTY_BIT` | the active team enters an era (`CvTeam.cpp` 9198), the end of the game | not set: the music may stay the old seat's era or civilization until the next change |
| `Score_DIRTY_BIT` | war, peace, open borders, pacts and other states of the active team (`CvTeam.cpp`, eight places) | not set: the score list may keep the old seat's marks until the next change |
| `MiscButtons_DIRTY_BIT`, `SelectionButtons_DIRTY_BIT` | the active team gets a technology (7621) | not set; the selection is cleared, so no buttons are shown |
| `GameplayNaturalWonderRevealed` | a wonder is revealed to the active team | not sent: the new seat's known wonders came without it |
| `GameplayGoldenAgeStarted` / `Ended` | any player's golden age, without naming the player (`CvPlayer.cpp` 25534, 25645) | not sent |
| the plots' layout at an era change (9162-9177) | the active team's revealed improvements | not needed: the fog update marks every plot (X4d.2) |
| `CvPreGame::setActivePlayer` called by the EXE (`ICvPreGame1`) | setting up a game | passes by `CvGame::setActivePlayer`: no message at all, the view is not made yet |

**The chain, from the DLL to the drawn deck** (DLL lines: pin cd49e5a20, the DLL of 0.1b9 and 0.1b9h1; EXE: decompile of
build 4390913, behaviour only).

| step | where | when it stops the deck | in a normal game |
|---|---|---|---|
| 1 the technology | `CvTeam.cpp` processTech -> `changeBridgeBuildingCount` (~3812-3832) [C] | the team has no technology with `BridgeBuilding`; in VP 5.5.1 only `TECH_ENGINEERING` (Classical) has it [C, the game's database] | **every game until Engineering** |
| 2 whose technology | the same function: the EXE is told only when the team is the **active** one; not the plot's owner, not the road's builder, nobody else's [C] | a foreign civilization's bridges show only once *you* have the technology; a foreign road crosses a river without one | often, early on |
| 3 learned in play | `GameplayBridgeChanged(true, style)`, forwarded by our proxy; the EXE queues every route plot again (0x5FD600) [C] | no: decks also appear at crossings built before | - |
| 4 a loaded save | the EXE asks the active team's `IsBridgeBuilding` once, when the view loads (0x42FCC0) [C] | the active team lacks the technology; no active team (-1) | as step 1 |
| 5 observer, hot seat | only steps 3 and 4 send it; nothing sends it again when the active player changes [C] | the first view's team decides, also for a civilization taken over later: **the cause above** | after observer mode, AI takeover, hot seat; **sent by the server since X4d.1** |
| 6 the style | `LAST_BRIDGE_ART_ERA` = 5 (Modern): the ANC pieces before it, the IND pieces from it on [C] | no: both are the same material and texture, so our code treats both alike | - |
| 7 the crossing | the EXE (0x5AB0C0): a river on the edge, both plots with a route the active team has revealed, neither under construction, and a route curve of each plot running through that edge [C] | the two plots' random curves do not meet there, or the deck's curve cannot be laid: single crossings without a deck, different after each load (seen by 0806 in stock) [L] | now and then, one crossing |
| 8 the pace | the EXE lays the decks of **one plot per frame** [C] | after a load, or after learning the technology, the decks come one after the other: 800 route plots at 30 frames/s are about 27 s [I, not timed] | the first seconds |
| 9 the server's picture | `srv_model_layer_c5r.cpp` `placeBridges` (1128-1263): `RoadLayout` 0 has no placer, every deck as the EXE lays it. 1 and 2: moved onto our road, or **dropped when our layout draws no road across that edge** (`roads.cpp` `placeBridge`) [C] | only where there is no road of ours either | Tidy leaves out 52 of the 144 crossings of a late, dense network (below) |
| 10 the road's end | 5241: our road stops on both banks of every river, deck or not (`riverCuts`) [C] | no, but **without the technology a road now visibly ends on both banks with a gap** (stock's ends short of the river as well, `landmark-renderer.md` 8.3) | every game until Engineering |

- **No ownership rule** anywhere: own, foreign and unowned roads alike, as long as the active team has revealed the route.
- **`FixRoadBridges` was never built:** it is a reserved id (19, `options/include/vp64_options.h:99`); ticket 0808 put its
  job into `RoadLayout`. So there are no two ways of it to test.
- **Which release:** `0.1b9 -> 0.1b9h1` changes the farm fields' coast, the unit filter, the crash report and the installer; nothing in
  `roads.cpp`, `srv_extra_roads.cpp` or the model layer, and the DLL is the same [C, git diff]. The same reporter wrote on
  #103 about 0.1b9 that the two lanes are "correctly merging over bridges", so decks were drawn for them one day earlier
  with the same road code.

**Offline: is a deck drawn wherever the EXE lays one?** `server/evidence/5762/decks5762.cpp` puts a deck on every river
crossing of the huge late game, in six poses (up to 7.8 off the middle and 33 degrees off the line, the spread the live
log of 5530 shows), and has the product's own `placeBridge` place it under all 49 pairs of `RoadConnectionLook` and
`RailConnectionLook` (0-6 each). The decks are three that the EXE built, from a recorded bundle. HIDDEN: dropped though a road of
ours ends at that edge. SHORT: moved, but not reaching both road ends.

Result [C, 2026-12-18 12:09, workstation, decks5762.py run, exit 0; 144 crossings x 3 decks x 6 poses x 49 looks = 127,008 per row]:

| RoadLayout | crossings | our road crosses | decks moved onto it | decks dropped | HIDDEN | SHORT | left at the EXE's place |
|---|---|---|---|---|---|---|---|
| 0 stock | 144 | - | every deck as the EXE lays it (no placer; not a run of this tool) | - | - | - | - |
| 1 tidy | 144 | 92 | 81,144 (all of the 92) | 45,864 (all of the other 52) | **0** | **0** | 0 |
| 2 all, junctions through / cross / ring / rosette | 144 | 144 | 127,008 each | 0 | **0** | **0** | 0 |
| 2 all, jitter 7, through / cross | 144 | 144 | 127,008 each | 0 | **0** | **0** | 0 |

The road ends lie at most 81 % of half a deck's length from its centre. The negative (`--break`: the placer is given the
network without one joined crossing, the road stays) counts 882 hidden decks in every row and exits 1. The result does not
change with the connection look. The first run of the tool failed (every deck SHORT): its own edge middles lacked the iso
factor in y; corrected, with a check that every joined crossing has a road end on both sides.

**Live, with the technology known (ticket 5530's logs, 0.1b8h1, T350, `decks5762.py live`) [L]:** `RoadLayout` 1: decks with a
log line on 19 crossings, 11 moved, 8 dropped because our layout draws no road there; with looks 5/5: 32 crossings, 17 moved, 15
dropped; never both for one crossing, none kept, over 92,330 and 49,960 deck draws. Every moved deck looked at was there
(10 crossings by eye). `RoadLayout` 0: no placer, no line, the EXE's decks as they are.

**What our code cannot do [C]:** it moves the EXE's decks and makes none. Where the EXE lays none (step 7) and our layout
joins the two plots, our road ends on both banks without a deck although the technology is there. It is one crossing at a
time, not "no bridges", and it goes away or moves with the next load. Closing it needs a deck of the server's own (a
copy of another crossing's buffer); not proposed as a ticket of its own unless a player shows one.

**Ticket 5759 (Tidy, branch `task-5759` at 1898b42fe, read only):** it draws some left-out edges again where a city
connection would end mid-way, in `buildNetwork`; `placeBridge` and the road strips read the same network, so a deck on
such an edge changes from dropped to moved. It can only add decks, and it needs no change for bridges.

**Corrections to older text:** `landmark-renderer.md` 8 left open which pieces are used when, and how a long deck is made:
the ANC pieces are used before the Modern era, the IND pieces from it on, the middle piece is repeated to the crossing's
length and the deck is bent along the route's curve [C, 2026-12-18].

**Commands.**
```
python -I perf/quietlock/quietlock.py run --who <t> --what "5762 decks" -- python -I server/evidence/5762/decks5762.py run --out <dir> --plots F:/c5-64bit-work/5241/stock/huge_rivers.bin --bundle F:/c5-64bit-work/0673/rec0709/keep0
python -I server/evidence/5762/decks5762.py live <render.log>...     # counts only, no build
START5762=<SLOT START id> bash server/evidence/5762/live5762.sh      # the live proof of the fix, about 22 min, with a SLOT
python -I server/tests/remote/run_active_team_test.py --out <dir> --src <DLL source tree>     # X4d.1's unit test, with a GAP
python -I server/evidence/5762/count5762.py window <render.log> <byte offset> <tag>   # one state's counts
```

## X9 ExperimentSharperTerrain, step 1: the one-hour offline test (ticket 4937, 2026-11-20)

By W4, `server/evidence/0454/4937/sharp.py`, 2026-11-20 00:45-00:58, workstation RTX 4080, the offline player of 4933
(same build, install c5h-d, the same working-copy treatment: camera moved with its overlay window, fog lifted).

**What "512 per tile" already is [C, terrain-bake-passes.md 3.5].** The bake's blend targets are 512 x 512; the cache
every tile is drawn from by default is BC1 256 x 256 (6 mips, 43,680 B; t0 and t8). Stock and the server (0371,
`render_bake_near=1`, the default) then up-res visible tiles to an **RGBA8 near pair at the wanted size, 512 when the
tile's projected size exceeds 256 px**, drawn by the same CacheBake at that size: the full blend detail, uncompressed.
The 512 pool holds 64 textures (32 tiles with t0 and t8); the up-res takes the farthest visible tiles first, two per
settled frame, and an empty 512 pool gives a tile no near pair at all (array mode), so at stock cameras the closest
tiles can stay BC1 256 (3.5.1: 26 at camera 2). So the proposal's experiment (bake near tiles at 512, 4.4) exists in
stock's and the server's design; what is open is whether it reaches the tiles near the camera.

**The test [L offline, DIAGNOSTIC].** Arms `--set render_bake_near=0` (every tile from BC1 256) and `=1`, four
cameras: Tiny `near_city` (the recorded camera's point, distance x 0.45) and `near_coast` (x 0.30), huge `near_farms`
(5035.8, 1698.8; x 0.45) and `near_hills` (6200.5, 2359.5; x 0.30). Pairs with 2x centre crops:
`F:/c5-64bit-work/0454/4937/pair_*.png`, Visual Checks `--issue 4937` vc-20261120-005105-workstation-1fdc,
-005236-...-23f4, -005453-...-f4e4, -005644-...-9d56. Results:
- Three of the four pairs are **byte-identical**; `near_city` differs in 59,640 pixels (1.7 %), all in the top 72
  rows (the far tiles), by at most 24; the 2x crops show no visible difference. Centre-crop sharpness (mean absolute
  Laplacian) equal in both arms at every camera (14.659, 11.687, 8.670, 3.936).
- **Why: the offline player does not up-res.** It replays the near pairs the recording held at its first frame
  (`near.bin`: Tiny 50 pairs, huge 40), placed by the live up-res for the recorded camera, farthest tiles first; a
  moved or zoomed camera gets no new near pair in a one-shot replay. So the offline harness cannot show a 512 bake at a
  chosen near camera today [C from the player's log lines, L].
- **Bake time and memory [L, the player's lines]:** the whole huge map at BC1 256, 4,922 tiles, **410.1 MB of
  caches** (415.9 MB of arrays), 1.18-2.12 s of baker GPU time over 4 runs (0.24-0.43 ms a tile); Tiny 1,352 tiles,
  109.4 MB, 0.33-0.54 s. The near pools hold 179.3 MB when full. **At BC1 512** (7 mips, 174,752 B a cache [C
  arithmetic], t0 and t8) the same 4,922 tiles would hold 1,720,258,688 B = 1,640.6 MiB, 4.0 x the 410.1 (the log's "MB"
  are MiB: 4,922 x 87,360 B = 410.06 MiB): the proposal's [I] "about 1.6 GB against 413 MB" holds. Not baked at 512: the size class of the cache is fixed at 256 (`kCacheSizeDefault`); no
  `render_config` key sets it.

**Recommendation (for the MC and the maintainer): close the experiment.** Do not build a whole-map or radius BC1 512 cache (4x
the video memory of the caches) on this evidence: 512 near the camera is already stock's own design (the RGBA8 near
pairs), and nothing measured here shows a sharper picture to gain. **Proposal: close `ExperimentSharperTerrain`
(ticket 4937) after step 1; option id 21 stays reserved, no code** (MC #7475, 2026-11-20, to be closed at 0454's next
milestone). Should the question come back, the open part is narrower than the proposal's: whether the tiles nearest the
camera get their 512 near pair in play (pool full, farthest first), and if not, a larger 512 near pool or a
nearest-first up-res order; it needs a live A/B on an instance or an up-res step at the shot camera in `sceneshot`.

## X10 the contribution guide's worked example: VisibleAreaOutline (ticket 4938, 2026-11-19)

The contribution guide for extras (public text; the maintainer's yes 2026-11-19 23:14, MC #7372) walks through one real extra end to
end. This section records what was built and measured for it. Marks: `[C]` read in code, `[L]` run here.

### X10.1 What it is

`[Extras] VisibleAreaOutline` (id 22, MC #7345; visual addition, `needsKey` none, range 0-1, **default 0, not approved**):
a thin ribbon on the ground along every hex edge between a plot the active team sees now and a neighbour it has revealed
but does not see now (`PlotState::Seen`). An unexplored neighbour gets no edge: it lies under the fog's clouds, and the
approved guide text says "revealed but out of sight". Display only: its input is the fog scene's per-plot states
(`FowScene::states()`, kept from the feed's kind 3 `kFowChanged` and the fog's own table reads, caller 3) and the scene's
height field; no new DLL send, no fork change, no new `copyPlots` caller and no bundle format change [C].

### X10.2 How it is built [C]

- `server/src/extras/srv_extras.h/.cpp`: the scene's extras module (`SceneExtras`), made through a factory registered with
  `srv_render_scene.cpp` (the model module's pattern): a program that does not link `server/src/extras/` gets null.
  `Scene::init` takes the options once per Scene (`configureExtras(SrvOptions(), o.fow != 0)`): no extra **of this module**
  in effect (`srvextras::SceneExtrasWanted`, the ids `Extras::configure` reads) = no module, so no extras code runs and the
  picture is the build before. (Corrected 2026-11-22, mc-red: the gate was "any `[Extras]` row on", which the unit extra
  FixAirBases' default 1 (D235) tripped in every Scene and made the scene tests LOUD; fog-of-war.md 7.7.) `Scene::fowFeed` hands each batch to it after the
  fog; `Scene::extrasDraw` draws after the ranged-attack arc and before the trees, cities and units; `totalsLine` at the
  end. server.exe links the folder (`build_server.py` render units), so does the player (`build_sceneshot.py`); the
  scene tests do not.
- `server/src/extras/srv_extra_visible_outline.h/.cpp`: `BuildOutline` (CPU: axial neighbours in cyclic order, an edge's
  ends = the centroid of three plot centres, so no hex size is assumed; 4 segments per edge with the ground's height at
  each point + 0.75 lift; ribbon half width 1.2 world units); `OutlineRenderer` (own HLSL by D3DCompile, blend
  SRC_ALPHA / INV_SRC_ALPHA with the destination's alpha kept, depth LESS_EQUAL without writes, three copies one world
  width apart on a wrapping map, the context's state put back); `VisibleOutline` (rebuild on a new fog generation or a
  new height field; E6: no fog / no field / a table that does not fit = nothing drawn with one line at each change; the
  fog off in this server, a shader or draw failure = off for the session with one line).
- `server/tools/sceneshot`: `--option KEY=VALUE` (repeatable, `[Extras]` keys only, any loader warning = exit 2) sets the
  player's `SrvOptions()`; every extra's E9 pictures go through it.

### X10.3 Results [L, 2026-11-19 23:10-23:56 EST, workstation, RTX 4080, busy machine]

Player `build_sceneshot.py` of w5-4938 (with `server/src/extras/`); game files read-only from the test copy c5h-e
(EXE `04cfdc71...`, its MODS database with Community Patch, Vox Populi and the EUI files active). c5h-a, the library's
recording instance, read "0 mods activated" at 23:30 and the unit pre-check failed there (exit 8): not the extra's fault.

- **E2 (off is unchanged):** `--dumped --compare --tolerance 1:1 --option VisibleAreaOutline=0` on the four library
  bundles TINY_0009, HUGE_0350, SCNB_0009 (12:52) and FOG_0008: 8 of 8 frames byte-equal each, no extras line (no
  module is made with the extra off).
- **E9 (on):** HUGE_0350 (128x80 plots: 774 visible, 9,034 seen, 432 unexplored at fog generation 1): 380 edges, 9,120
  vertices, heights 0.75-31.61; 14,600-14,655 of 3,603,694 pixels changed per frame, all in x >= 1251 (the side of the
  map where the sight edge lies in this camera); `--compare` exits 10 (Differs) as it must. Diagnostic pair:
  visualcheck `vc-20261119-234430-workstation-7d14` (pictures in `C:/c5-64bit-work/0454/4938/shots/pairs/`, not committed).
  The Tiny-based bundles (TINY, SCNB, FOG; turn 8-9) have 28 visible, 0 seen and 1,988 unexplored plots: nothing to
  outline, on equals off, logged "first draw: 0 edges". So early-game scenes show nothing; the line appears once plots
  have been seen and left.
- **E8:** the player's settle+draw+readback per frame on HUGE, 5 runs per arm alternating, 35 later frames each: off
  median 52.4 ms (39.7-67.7), on 50.9 ms (40.3-696.0, one outlier). No difference beyond the noise; `quietlock check`
  was NOT QUIET (five other heavy jobs), so this is an indication, not a PERFORMANCE.md figure. The edge rebuild on a fog
  change: 0.205-0.384 ms (n 5, 380 edges, CPU, QueryPerformanceCounter). GPU memory: one dynamic vertex buffer of 16,384
  x 16 B = 256 KiB at this size. Seconds per turn: none added on the DLL's thread by construction [I: not measured].
- **Unit tests:** `run_extras_test.py` 83 passed (clang-cl /W4 /WX, WARP device) and 83 under MSVC ASan (canary caught,
  no report); the injected failure fails. Options: `test_options` 673 passed x86 and x64.
- **Not run here:** E1 (statscmp on vs off from one save) needed a game instance with the product path; by construction the
  extra reads only the fog's states on the render thread and the render units compile without the DLL's headers [C].
  (Corrected 2026-12-01: E1 was run live, X10.4.)

### X10.4 E1 live on the product path [L, 2026-12-01 05:27-05:38 EST, W3 of team-0454, workstation]

- **Set-up.** c5h-55-c (VP 5.5 mods form, EXE 26577625, MC-B GO #25430), layout laid by `server/evidence/0600/lay.py`
  with the build of w3-4938 d76b5da52 (server.exe `a81b1aac...`, x64 DLL `9500fa55...` built from deps/dll.lock's 126d6de1a,
  proxy `ec04f4bc...`, composite `f89195ad...`), helper on (the installer's config form), SQLITE_LOGGING 1. Save: a copy
  of `keep/vp55-saves/REL55-TINY_0008` (`6d1f3a10...`, Tiny Continents, Polynesia, turn 8). Each arm
  `perf/profilekit/acceptance.py run --config inc2 --no-ledger`, autoplay 8 -> 18, both windowed through the same launch.
  ON = `EnableVisualAdditions = 1`, `VisibleAreaOutline = 1`; OFF = both 0 (their defaults). Driver:
  `server/evidence/0454/4938/smoke_4938.sh`.
- **Result: `statscmp` IDENTICAL, 15 tables, 1,574 rows, every per-turn table covering turns 9-18, exit 0.**
- ON arm: server.log `options: extras: VisibleAreaOutline: in effect (... from the file)`; render.log `extras:
  VisibleAreaOutline: in effect`, then `first draw: 0 edges ... at fog generation 1, 56x36 plots (30 visible, 0 seen, 1986
  unexplored)`. As the Tiny bundles of X10.3: at turn 8 the active player has seen nothing out of sight, so there is
  nothing to outline at the load. The fog changed during the autoplay (render.log `fog 1s` gen 2: revealed 2016, gen 4:
  revealed 163), and the extra rebuilds on each new generation, but it logs no line per rebuild and its `totalsLine`
  is not written when the harness stops the game, so **whether it drew an edge after the load is not shown [I]**.
  OFF arm: `VisibleAreaOutline: off: EnableVisualAdditions = 0 (from the file) switches off every visual addition`; no draw line.
- **Limit of this E1:** the extra was in effect and fed every fog batch, but its drawing path with edges was not shown to run
  in the ON game. A pair on a save with seen plots at the load (for example `keep/vp55-saves/HI-KIT-MEDIEVAL-LARGE-55-T200`)
  would cover it; not run (the instance's window).
- Instance: the copy's leftover `<user>/VP64` (earlier runs' reports, which make lay.py prep refuse "not a clean start") was
  moved aside and back by its SHA-256 list (48 files, MC-B #25433, `vp64aside_4938.sh`); everything else restored by hash,
  the CP DLL ends on instance.json's `dll.original_sha256` (fd2fc01f), provision verify 0, released 05:38.
