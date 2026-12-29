# Wonder placement: where the game puts a wonder's model, and an Extras option to move it (ticket 5485, fork #78)

Written 2026-12-12 02:34-02:45 EST by impl-5485 (account A), branch `task-5485-wonder-placement`. Research only, no
product code. Input: fork issue VoxPopuliTeam/VP64 #78 (NeyNey, 2026-12-11: the Pyramids drawn in the ocean beside a
coastal city, base half under water; "not a high-priority but a nice to have", a toggle like the road options asked
for). No game was run: the one new measurement (section 1.3) is read offline from 3910's six stock wonder exports.
Marks: `[C]` read in code, data or a capture record; `[L]` seen live; `[I]` inferred. Addresses are DX11 EXE VAs at
ImageBase 0x400000, build 4390913, as cited from the files named. This file describes behaviour in its own words (D83).

## 0. In short

- **Data and call [C].** A building has a wonder model in the world only when `Buildings.DisplayPosition > 0` (58 rows:
  46 world wonders, 12 others such as the Palace and Harbor; `cities-and-landmarks.md` 1.6). The DLL tells the EXE only
  *which* building and *which city*: `GameplayWonderCreated(player, plot, building, state)` with the **city's own plot**
  (`CvCity::setupWonderGraphics`, `CvBuildingClasses.cpp` 6064). Nothing in the DLL or the database names a tile.
- **The EXE picks the spot from a fixed pattern around the city centre, by the building's `DisplayPosition` class
  [C for the positions, from the captures].** Class 1 sits inside the city tile; class 2 on a corner of the city tile;
  class 4 on a corner **two hex radii out, where two first-ring tiles and one second-ring tile meet**. Which of the six
  corners a city gets is the same for every wonder of that class in that city and the same in two game processes, but
  differs between cities (the rule that picks it was not read, section 1.4). The spot is not a tile: nothing checks
  that the tiles under the model are land.
- **Why the Pyramids stand in the sea [C for the geometry, I for the issue's picture].** The Pyramids are class 4: the
  model's centre is on the point where three tiles outside the city tile meet, and the model covers part of all three.
  For a coastal city one or more of them is often water. The same can happen to the other ten class-4 wonders
  (Stonehenge, Oracle, Chichen Itza, Cristo Redentor, Mausoleum, Temple of Artemis, Statue of Zeus, Red Fort,
  Borobudur, Prora) and, half as far out, to class-2 wonders on a coastal city's corner.
- **The server draws wonders today, at the EXE's spot [C].** With `[Renderer] ServerCities = 1` (on in the release set;
  `research/07-architecture-decisions/options-file.md` table row "Cities by the server") the compositor drops the EXE's
  wonder draws and taps them, and the server draws its own copy of the model **with the EXE's world matrix**
  (`city-renderer.md` 0, route A). So the server already has every wonder's mesh, matrix and draw path; it only takes
  the position as the EXE gives it.
- **An Extras key could move it [I, design].** The server's model layer already rewrites the matrices of one tapped
  model class before drawing: `RoadLayout`'s bridge placer (`placeBridges` in
  `server/src/render/landmarks/srv_model_layer_c5r.cpp`, ticket 0808) turns and moves each EXE bridge onto the
  patch's own road. A wonder placer is the same pattern: recognise the wonder's draws (material 3, identity key of
  source `Wonder`), find its city and class, choose a better corner from the static terrain, and draw it there.
- **Size: 14-22 h raw** for a first version (section 4). **Recommendation (section 5):** take it as one implementation
  ticket at a low priority (p2-p3), visual addition `WonderPlacement`, default 0, scoped to the corner classes 2 and 4,
  choosing only among the same class's six stock corners and from terrain that cannot change (water, mountain), so a
  wonder never jumps and the picture stays as stock wherever stock is already on land.

## 1. The stock rule

### 1.1 The data [C]

- `Buildings.DisplayPosition` (read by the DLL as `CvBuildingEntry::GetPreferredDisplayPosition`, served to the EXE
  through the building-info interface): one bit value per building. On the 3910 database copy: 1 (12 rows), 2 (26),
  4 (11), 8 (4), 16 (2), 32 (1), 64 (2) (`cities-and-landmarks.md` 1.6). World wonders by class
  (`shell/evidence/0301/3910/wonders_plan.csv`):
  - **1**: Big Ben, Broadway, Eiffel Tower, Forbidden Palace, Great Library, Kremlin, Notre Dame, Sistine Chapel,
    Uffizi, United Nations;
  - **2**: Alhambra, Angkor Wat, Brandenburg Gate, CN Tower, Globe Theater, Great Wall, Hagia Sophia, Hanging Gardens,
    Himeji Castle, Hubble, ISS, Leaning Tower, Louvre, Mosque of Djenne, Pentagon, Petra, Porcelain Tower, Statue of
    Liberty, Taj Mahal, Terracotta Army;
  - **4**: Borobudur, Chichen Itza, Cristo Redentor, Mausoleum of Halicarnassus, Oracle, Prora, Pyramids, Red Fort,
    Statue of Zeus, Stonehenge, Temple of Artemis;
  - **8**: Colossus, Great Lighthouse; **16**: Sydney Opera House; **64**: Machu Picchu, Neuschwanstein.
  - The 30 world wonders with 0 have no model in the world (`scene-catalogue.md` 11).
- The model: `Buildings.ArtDefineTag` -> `<WonderArtInfo><Type>` in `civ5artdefines_wonders.xml` and five DLC files,
  `fScale`, one `.fxsxml`; cultural, era and random forms by name (`landmark-renderer.md` 2.3). A wonder file holds the
  building, its half-built variant, sometimes hex ground decals, and a tree-cut mesh (`landmarks-and-models.md` 3,
  Stonehenge and Pyramids rows).
- A mod can change a wonder's class with one SQL update of `DisplayPosition`; that moves it to another stock class
  pattern, never to a chosen tile.

### 1.2 The call [C, DLL source]

`CvCity::setupWonderGraphics` (at load) and the building's completion (`CvBuildingClasses.cpp` 6064, a deferred
`WONDER_CREATED` command) send the building with the **city's plot**; state 0 (half built) is sent for a world wonder in
production and, in the capital only, for a league project the player contributes to. The EXE's handler is 0x4BFDB0
(`proxy-design.md` borrowing table). The server's feed does not carry this call yet (`city-renderer.md` 2, the
proposed kind 34 `kWonderCreated` was never built: no such kind in `server/src/feed/srv_feed.h`).

### 1.3 Where the model stands: measured offline (2026-12-12) [C]

Method: 3910's six wonder exports (`F:/c5-64bit-work/0301/3910/exports/wonders/W01..W06`; save `C5H-0301-CAT2_0009`,
Tiny 56 x 36, turn 9; instance c5h-d; DLL `i0ship-26234371-ia`; EXE build 4390913; one city of the active player
(Polynesia) per wonder, population 3, eight cities per frame on the city studio plots (37|40|43|46, 12) and
(37|40|43|46, 9) of `tools/scenario/layouts/tiny_cat_0009.json`; W01-W04 from one game process, W05-W06 from a second).
For every non-instanced BuildingShader draw (VS `c4bb25da` / `0a3f2230`, material 3: wonders and display buildings,
`city-renderer.md` 0) the world matrix is VS cb0 rows 0-3 (row 3 the translation), exactly as
`render/evidence/0561/4870/objects.py` reads it; the offset is that translation minus the city plot's centre by
objects.py's `plot_world` formula. Light reads only (state.json and 64 bytes of cb0 per draw), run 2026-12-12 02:37
under `quietlock.py run --light`; the script stayed in the session scratch (this ticket touches no evidence folder): to
redo it, run objects.py on the six exports and keep the rows with VS `c4bb25da` / `0a3f2230` within 128 units of a
wonder city.

Plot geometry (pointy-top hexes, plot pitch 64): a tile's corner radius is R = 64 / sqrt 3 = **36.95**; corners lie at
90, 30, -30, -90, -150, 150 degrees (x east, y north).

| Class | Offset from the city centre (all wonders of the class) | Meaning | n |
|---|---|---|---|
| 1 | (15.9, -15.9), distance 22.4-22.6, -45 degrees, in every city | a fixed point inside the city tile | 9 |
| 2 | distance 36.9-37.0 (= R), at -90, 150 or -150 degrees by city | a corner of the city tile: the model spans the city tile and two first-ring tiles | 19 |
| 4 | distance 73.7-74.1 (= 2R), at 90, 150 or -150 degrees by city | the corner two radii out: the meeting point of two first-ring tiles and one second-ring tile; the city tile is not under it | 11 |
| 8 | Colossus at city (37, 9): distance 37.0, 150 degrees | a city-tile corner, like class 2 (one case) | 1 |
| 64 | Machu Picchu at city (46, 12): (64.6, 110.1), distance 127.6, height 42.6, no turn | at the centre of the second-ring plot (47, 14) [I: one case; whether it seeks a mountain was not checked] | 1 |

The corner each city got, by class (the same in both game processes wherever a city was measured in both):

| City | Class 1 | Class 2 | Class 4 |
|---|---|---|---|
| (37, 12) | -45 (Kremlin, Eiffel Tower, Broadway) | -90 (Angkor Wat, Hubble) | - |
| (40, 12) | -45 (Forbidden Palace) | -90 (Hagia Sophia, Pentagon, Leaning Tower) | 90 (Stonehenge, Red Fort) |
| (43, 12) | -45 (Great Library) | -150 (Taj Mahal, Mosque of Djenne) | -150 (Chichen Itza, Prora) |
| (46, 12) | -45 (Big Ben) | - | 90 (Pyramids, Statue of Zeus, Borobudur) |
| (37, 9) | -45 (Notre Dame) | 150 (Louvre, Petra, ISS; Colossus, class 8) | 150 (Temple of Artemis) |
| (40, 9) | - | 150 (Porcelain Tower, Brandenburg Gate, Terracotta Army) | -150 (Oracle, Mausoleum) |
| (43, 9) | -45 (Uffizi) | 150 (Hanging Gardens, Himeji, Statue of Liberty, Alhambra) | - |
| (46, 9) | -45 (Sistine Chapel) | -150 (CN Tower, Globe Theater) | -150 (Cristo Redentor) |

- **Height** is the terrain height at the point (12.0 on the flat studio, 10.55 at one corner of (37, 9) for every model
  placed there) [C].
- **Facing** is a turn about z of 16.8-58.0 degrees that depends on the point, not on the wonder: every model at the same
  city and corner has the same turn (for example 38.5 degrees at (40, 12) class 2 in both processes). This fits
  `farm-fields-layout.md` 7: the EXE's list-object placer 0x760DF0 evaluates the map's noise direction field 0x44DA00
  (through 0x454DC0) at a point [C for the calls, I that the wonder's turn is that field's value]. The server already
  has that field (`render/src/farmfields/layout.cpp`).
- **Scale** in the matrix is 1.0 for these draws: the `fScale` is baked into the vertices (`landmark-renderer.md` 2, "S is ... the `fScale`
  of the wonder art entry") [C].
- Not in the table: the Great Lighthouse (drawn instanced, material 4), the Great Wall (CPU-built mesh), the United
  Nations (skinned, material 6), the Sydney Opera House and Neuschwanstein (no family draw found by 4870); one more
  material-3 draw 103 units from city (43, 9) in W01 (no turn, height 0) is not the Hanging Gardens [I: a CPU-built
  mesh, as bridges are].

### 1.4 What is not known

- **The rule that picks a city's corner** within a class [open]. It is deterministic for a city (two processes agree)
  and differs between cities whose surroundings differ; the studio's east corners (30 and -30 degrees) were never
  chosen. Candidates for the input: the city's coast-shape mask (the 6-bit hex-edge mask of `cities-and-landmarks.md`
  1.12 stage 4, which also picks the density layout), the direction field, or the free space left by blocks and other
  display objects. The city record's display slots (+0x53C, +0x544..+0x58C, four at +0x6D8, a list at +0x598 with its
  count at +0x694; `cities-and-landmarks.md` 1.6) and 0x760DF0 are where to read it. Not needed for the option of
  section 3, which picks its own corner.
- Whether several wonders of one class in one city take different corners, and in what order [open; 3910 placed one
  wonder per city]. With Vox Populi's many wonders per city this decides how crowded a capital looks.
- Whether the EXE avoids water for the coastal classes 8 and 16 [open; one case].
- The issue's own case (a live picture of the Pyramids over water) was not reproduced; the fork issue's screenshot is
  the evidence.

### 1.5 What else depends on the stock spot [C unless marked]

- **City blocks** are cleared inside every display object's footprint (`cities-and-landmarks.md` 1.12 stage 3), at
  the EXE's spot. Moving a class-1 or class-2 wonder leaves an empty patch inside the city; class 4 at 2R lies at or
  outside the block window's edge (+-64 units), so its patch is small or none [I].
- **Trees**: the wonder file's tree-cut mesh clears the EXE's forest at the EXE's spot (`trees.md` section on the cut
  mask). The EXE still draws the trees, so a moved wonder leaves a clearing at the old spot and stands in trees at a new
  forest or jungle spot unless the rule avoids those tiles.
- **Units** are placed by plot, not around wonders; a unit near a wonder stands inside it in stock too
  (`extras.md` X0.4; the wonder half of `FixUnitPlacement` was dropped, epic 0455 log 2026-11-20).
- Nothing in the game state, picking or saves refers to the model's position: moving it is display only.

## 2. Does the server draw wonders today

Yes, under `[Renderer] ServerCities = 1` with `ServerRenderer = 1` (`docs/OPTIONS.md`), which the release set turns on
[C, options-file.md]. Route A (`city-renderer.md` 0): the EXE's City system still lays out the city and its wonders;
the compositor drops each material-3 wonder draw whose mesh is in the identity set (`KeySource::Wonder`,
`server/src/render/landmarks/srv_model_tap.h`) and taps its matrix; the server draws the same model from its library
with that matrix. `ModelStore` keeps it across frames. So today the server reproduces the stock spot exactly (D66),
including the Pyramids over water. With `ServerCities = 0` the EXE draws the wonders and no option of the server can
move them.

## 3. What an Extras key would change (design sketch, no code) [I]

- **Category and default (D169-D173, D255).** A visual addition: `[Extras] WonderPlacement`, `0` default, in effect
  only with `EnableVisualAdditions = 1` (the installer's visual-additions prompt), and only with `ServerRenderer = 1`
  and `ServerCities = 1` (otherwise one log line, nothing changes). Its line off gives exactly today's picture (rule
  E2). One could argue the water case is a bug the EXE makes ("what the system is trying to do is wrong", the Bugfixes
  class); the ticket and the reporter frame it as an option, and moving a model the owner has always seen is a change
  of stock graphics, which D255 puts behind a key with the installer: so visual addition, and the default is the
  owner's to approve from picture pairs.
- **Where it hooks.** In the model layer, beside `placeBridges`: for each frame's material-3 draws of source `Wonder`,
  group the draws that share one matrix (a wonder is one draw per mesh, all with the same matrix); find the city by the
  nearest city plot within 2R + a margin (kinds 4-6 carry the city's x, y since ticket 5203); derive the class and the
  corner from the offset (1.3's table: distance R or 2R, angle to the nearest corner direction); replace the
  translation (x, y), take z from the server's height field at the new point, and the turn from the direction field
  at the new point (or keep the EXE's turn: a choice for the picture review). The model library already knows each
  wonder file; a table `wonder art type -> DisplayPosition` from the database the server reads is the one new input.
- **The rule (proposed).** Classes 2 and 4 only (class 1 is inside the city tile and always on land; classes 8 and 16
  are the harbour wonders and belong by the water; class 64 needs its own look). Keep the EXE's corner when every tile
  under it is land and not a mountain. Otherwise take, among the same class's other five corners, the first by a fixed
  order whose tiles are all land, no mountain, and none outside the owner's territory (the plot owner is in
  `SrvFeed::PlotRecord`); prefer corners without forest or jungle (trees, 1.5); with none, keep the EXE's spot. Read
  only plot type, terrain and owner at the wonder's creation (terrain and the first ring do not change in normal play),
  and keep the chosen corner for the session, so a wonder never jumps when an improvement or a road is built. Two
  wonders of the city never share a corner (needs the order of 1.4's open item, or the placer's own bookkeeping).
- **A wider version** ("any sensible tile inside the borders", the reporter's words) would put a wonder on a tile
  centre of its choosing, away from the stock pattern. It looks less like stock, collides with improvements, farm
  fields and roads on that tile, and needs a rule for which tile; not recommended for a first version.
- **Tests (CONTRIBUTING-extras.md E2-E9).** Off: today's picture byte for byte. Unit tests of the corner choice on
  synthetic maps (all water, all land, one land corner, mountains, territory edge, two wonders). Offline: a scene
  bundle with a coastal city and class-2/4 wonders, picture pairs on and off. Live: one save copy with the Pyramids on a
  coast (staged by Lua `city:SetNumRealBuilding`), Visual Checks.

## 4. Size [I]

| Part | Hours (raw) |
|---|---|
| The `DisplayPosition` table from the server's database copy, the wonder recogniser and city match in the model layer | 3-5 |
| The corner choice (static terrain, owner, forest), per-session memory, two-wonder bookkeeping, logging and counters as `placeBridges` | 4-6 |
| Height and turn at the new point (height field, the farm layout's direction field) | 1-2 |
| The option row, `docs/OPTIONS.md` text, installer list, the options test (E3/E4) | 2-3 |
| Unit tests; an offline scene bundle and picture pairs; one live check on a save copy | 4-6 |
| **Total** | **14-22** |

Not in it: reading the EXE's corner rule (1.4; 2-4 h more, only if the review wants stock corners for the multi-wonder
case), moving the city-block clearing or the tree cut with the wonder (they stay at the EXE's spot; making them follow
would mean the server laying out the city blocks itself, the parked `own` layout 4880, 14-25 h).

## 5. Recommendation to the MC

1. File one implementation ticket for `WonderPlacement` as in section 3 (classes 2 and 4, corner choice only, static
   terrain, default 0, visual addition), at p2-p3: a nice-to-have by the reporter's own words, behind user bugs and the
   frame-rate work (D303, D327). It needs no DLL change and no EXE write (D228): it lives in the server's model layer.
2. First step of that ticket: the owner's call on the category (visual addition, recommended, or a `Fix...` bugfix on
   by default for the water case only) and, from picture pairs, on whether the moved wonder keeps the EXE's turn.
3. Tell fork #78 nothing new until that ticket is scheduled (the MC's reply of 2026-12-11 already says "an option, off
   unless switched on ... no date").

## 6. Not verified

- The rule of 1.4 and the multi-wonder order; the class-8, 16 and 64 positions beyond one case each.
- The design of section 3 is unbuilt: the costs and the city-block and tree side effects are inferences from the files
  cited, not measured.
- No live picture was taken for this ticket; section 1.3 rests on 3910's captures of 2026-11-15 (EXE build 4390913).
  The build of 2026-11-19 (26577625) was not checked, though nothing suggests its city code changed.

## 7. The implementation (ticket 5512, 2026-12-12)

Written 2026-12-12 by impl-5512 (account B), branch `task-5512-wonder-placement`. Sections 0-6 above are 5485's research
and stay as they were; this section describes the code as built. Marks as above; `[T]` = checked by a unit test of this
ticket (`server/tests/render/wonderplace/`).

### 7.1 Geometry `[C, T]`

- The world centre of the DLL's plot (x, y) on a w x h map: `X = 64 x + 32 (y & 1) + 32 - 32 w`,
  `Y = 0.866 (64 y - 32 h)` (objects.py's `plot_world` simplified). The same with or without the terrain grid's margin
  (2 columns each side on a map that does not wrap, 2 rows above and below; `heightfield.h` `marginLeft`): the grid's
  `ox = 32 gridW` and `oy = 32 gridH 0.866` absorb the margin, and the row parity is kept because the margin is 2 rows.
- Corner k of ring r (r = 1 for class 2, 2 for class 4) is the centre plus `r R (cos a, sin a)`, R = 64 / sqrt 3 =
  36.950417, a = 90, 30, -30, -90, -150, 150 degrees for k = 0..5 (the order of 1.3's table).
- The three plots under a corner are the three plot centres within 1.25 R of the corner point (they lie at R; the next at
  2R); x wraps by the map's width when the map wraps, else a plot off the map makes the corner unusable. Checked against
  hand-worked plots on Tiny 56 x 36: ring 1 north of (40, 12) = (40, 12), (39, 13), (40, 13); ring 2 north = (39, 13),
  (40, 13), (40, 14); ring 1 at -150 of (0, 12) on a wrapping map = (0, 12), (55, 12), (55, 11).
- Code: `server/src/render/landmarks/srv_wonder_place.h` (the geometry inline: `srv_render_scene.cpp` uses it and is also
  built without `landmarks/*.cpp`, the render host tests) and `.cpp`.

### 7.2 The data flow `[C]`

1. Option: `[Extras] WonderPlacement` (id 61, `kCatVisual`, default 0, range 0-1, no `needsKey`; `options/`). The server's
   host config (`srv_render_host.cpp`, `ParseHostConfig`): `ModelsOptions::wonderPlacement = Extra(SrvOptions(),
   kWonderPlacement).on`, overridden by the server.cfg test key `render_wonder_placement` (0 | 1). A scene bundle's
   `render_config` records `render_wonder_placement=1` only when it and `render_cities` are on (rule A); the offline player
   (`server/tools/sceneshot/sceneshot.cpp`, outside this ticket) does not read it yet, so such a bundle replays with the
   wonders at the EXE's spot (a follow-up item).
2. `Scene::configureModels`: acting only with `render_cities=1` and `render_models_source=exe` (else one line: "the
   wonders stand where the game puts them").
3. `Scene::modelsFeed` (every drained batch): with the extra acting, the cities by plot from kinds 4-6 (`a[3]`,
   `UnpackCityXY`, ticket 5203; the minimap's rule: a kind 6 changes the owner, a kind 5 removes, `kLoadBegin` clears and
   moves the world's `loadSeq` on); a new snapshot generation or changed plots mark the world dirty.
4. `Scene::wonderWorldPoll` (each poll, before the model module's poll; nothing when off or clean): the feed's plot table
   (`MakeFeedPlotTable`), the terrain field (`gridFitsMap` must hold, else it waits with one line), each city's 12 corner
   heights (bilinear over the field's samples, `h / 255 x sz`, the bake's rule) -> a `srvwonders::World` -> 
   `ModelsScene::setWonderWorld` -> `ModelLayer::setWonderWorld` (kept by the module and handed to a layer made later).
   A new field marks it dirty too.
5. `C5rLayer::placeWonders` (in `accept()`, right after `placeBridges`, before the store, the R5 hand-over and
   `checkMissed` read the scene): for each resolved record of a wonder file of class 2 or 4, its instance rows are copied
   and appended with the origin moved, and the record points at the copy; every part of the wonder (one matrix) moves
   alike, in both passes; the store keys the moved origin from the first frame on. Without a world: an early return before
   any count.
6. The wonder file's class (`buildWonderTables`, at the layer's open): `ArtCatalogue::displayBuildings()` gives each
   WonderArtInfo Type (each form) its building's `DisplayPosition`; a library file of source Wonder takes the class of its
   models' `wonderTypes`. Never moved: a file another source uses too (`m_fileSources` not exactly {Wonder}), a file whose
   types disagree on the class, the Great Wall (source GreatWall, CPU-built), and every class other than 2 and 4. The
   wooded features are `Features.ID` of `FEATURE_FOREST` and `FEATURE_JUNGLE` from the database copy.

### 7.3 The rule `[C, T]`

- Match: the tapped origin (row 3 x, y) is a city's corner of the file's ring when it lies within 3.0 units of it (x by the
  map's period on a wrapping map); exactly one city must match (two: counted `ambiguous`, kept), none: `nocity`, kept.
- A corner is usable when its three plots are on the map, land (`plotType` 1 or 2: not water 3, not mountain 0, not
  unknown), carry no natural wonder (`flags` bit 3) and no other city's plot (the city's own plot is under every ring-1
  corner and counts as land).
- The stock corner usable: kept ("kept (the stock corner is on land)"). This is the rule that keeps the picture as stock
  wherever stock is already on land.
- Else, among the other five corners that are usable and not taken: most of the three plots owned by the city's owner,
  then fewest forest or jungle plots, then nearest to the stock corner (steps round the six), then the lower index. None:
  kept ("kept (no free land corner of its class)").
- Taken: a corner the placer already gave another wonder of the same city and ring, or the stock corner of another wonder
  of that city and ring seen this session whose stock corner is usable (the EXE keeps it there). The layer notes every
  wonder of the frame before it places any, so the order of the frame's records does not matter `[T]`.
- One decision per (city plot, ring, stock corner) for the session; a world with a new `loadSeq` clears them. Plots that
  change later in play (a forest cut, an owner change, a terrain change) never move a wonder already placed `[T]`.
- The move: origin + (new corner point - stock corner point) in x, y; z + (terrain height at the new corner - at the stock
  corner) from the world's corner heights (0 when they could not be read). The rotation and scale rows stay as the EXE
  gave them (the EXE's turn: 1.3 says the turn depends on the point, so a moved wonder keeps the stock spot's turn; a
  choice for the picture review).

### 7.4 What the log shows `[C]`

- Once per session at the first world: `models: wonders: WonderPlacement (ticket 5512): wonder files of class 2: N, class
  4: N, never moved ...: N; wooded features N`.
- Per load: `models: wonders: world G for load L: WxH plots (wrap W), N cities (N without corner heights, N city events
  without x, y)`.
- Per decision (at most 64 per load): `models: wonder <gr2> (class C) of the city at (x, y), on its corner at A deg (one
  radius | two radii out) at (x, y, z): <why>`, and for a moved one ` to the corner at A deg, by (dx, dy, dz)` after it
  (corrected 2026-12-12 after the live run: the first form printed "moved (0, 0, 0)" after every kept wonder).
- On the models line (`geometryLine`), only once a world was handed over: ` wonders seen= moved= kept_land= kept_noland=
  nocity= ambiguous= notready= decisions= noclass= max_shift=` (seen and the kept/moved counts are per record instance per
  accepted tap; decisions per session).

### 7.5 Off is the stock picture `[C]`

With the extra off (or `render_cities=0`) `m_wonderOn` is false: `modelsFeed` returns before the city list,
`wonderWorldPoll` returns at once, no `World` is made or handed over, and `placeWonders` returns before it reads or counts
anything; no log line and no bundle key is added. The scene's rows and records are then exactly as before this ticket.

- Rule A `[L]` (2026-12-12 06:49-07:3x EST, impl-5512, MC GO #41436, branch @c4a144552): render-host 353 passed,
  scenebundle-programs 5, scenebundle-py 42, offline-equals-live 18 passed 0 xfailed on the checked C: library copy:
  every recorded bundle replays as before with the extra at its default 0.

### 7.6 Limits and what is not verified

- **The wonder's shadow on the terrain stays at the EXE's spot [I, from the shadow tap's design].** The model shadow mask
  is the EXE's own pass (city-renderer.md 5.3: "the mask draws stay ... they make the buildings' shadows on terrain and
  water"), tapped and sampled by the server's terrain and water (`srv_shadow_tap.h`); the server draws no shadow of its own
  for the models. A moved wonder therefore casts its shadow where the game put it and none where it stands. Making it
  follow needs the server to draw the moved wonder into the shadow mask (or its own mask pass); not in this ticket.
  *(Confirmed live in 7.7; why the server cannot take it away today, and the two routes that would move it with their
  hours: 7.9, ticket 5527, 2026-12-12.)*
- The city blocks' clearing and the tree cut stay at the EXE's spot (section 1.5): a moved class-2 wonder can leave an
  empty patch in the city, and a wonder moved onto forest stands in trees (the rule prefers corners without forest or
  jungle).
- The EXE's own corner rule (1.4) is still not read; the placer moves only wonders whose stock corner is not usable, so a
  wonder on land is never touched whatever that rule is.
- The offline player does not replay the option (7.2 point 1).
- The plot-to-world formula on a map that does not wrap is `[I]`: the unit test covers the formula and the wrap case;
  the margin argument of 7.1 is read from `heightfield.h`, not measured on a non-wrapping map. If it were off by a
  column, no city would match within 3 units (`nocity=` in the geometry line rises) and nothing moves: the safe side.
- The live behaviour is in 7.7.

### 7.7 Live `[L]` (2026-12-12 05:20-05:39 EST, impl-5512, MC GO #41424)

Setup: c5h-551-mpk2 (VP 5.5.1 modpack, EXE 26577625, 2560 x 1440 windowed and hidden), the 0.1b8 release installer, its
VP64Server.exe swapped by SHA-256 for one of beta 8's cut fa640f42e + this branch's `server/src` (`build_5512.sh`;
pass 2's server sha256 98b88072...), save copy of MPK55-STD-T0019 (80 x 52, wraps). `wonders.lua` founds 8 coastal cities
round the first unit and gives each one class 2 or 4 wonder; the camera on each city; one game per arm (the option is
read at server start). Pictures in the Visual Checks feed (issue 5512), not in git.

- Off (`WonderPlacement = 0`): server.log says `extras: WonderPlacement: off`, and no `models: wonder` line at all, as 7.5.
- On, pass 2: `world 1 for load 1: 80x52 plots (wrap 1)`; 8 decisions, all matched to their city (`nocity=0
  ambiguous=0 notready=0`), at the first frame after the grants, never changed afterwards:

  | City | Wonder (class) | Stock corner | Decision | Offset (x, y, z) |
  |---|---|---|---|---|
  | (61, 37) | Pyramids (4) | -150 deg, over the lake | moved to 90 deg | 64.0, 110.9, 3.7 |
  | (61, 40) | Petra (2) | 90 deg, over water | moved to -30 deg | 32.0, -55.4, 8.4 |
  | (57, 40) | Stonehenge (4) | 150 deg, over water | moved to -150 deg | 0.0, -73.9, -0.3 |
  | (54, 41) | Taj Mahal (2) | -90 deg | kept: no free land corner | - |
  | (55, 38), (57, 37), (57, 34), (59, 35) | Zeus (4), Hagia Sophia (2), Artemis (4), Alhambra (2) | on land | kept | - |

  The models line at the end: `wonders seen=17797 moved=7049 kept_land=8769 kept_noland=1979 nocity=0 ambiguous=0
  notready=0 decisions=8 noclass=0 max_shift=128.0` (128 = the 2R-to-2R corner jump of the Pyramids). The model files:
  class 2: 28, class 4: 11, none excluded; wooded features 2 (forest, jungle).
- The pictures: the Pyramids stand on the lake shore with the option off and on open land north of the city with it on;
  Petra and Stonehenge the same way. **The terrain shadow stays at the stock spot `[L]`** (7.6's first point confirmed; since ticket 5547, 2026-12-20, it goes along: 7.10.9):
  a faint dark outline of the Pyramids and a faint ring of Stonehenge remain where the EXE put them.
- Pass 1 (05:20-05:27, the Pyramids in a city whose stock corner was on land, so kept) gave the same decisions per city
  for the same wonders (Zeus at (61, 37) moved by the same offset), i.e. the EXE's corner depends on the city and the
  class, not on the building `[L, two wonders of class 4 in one city slot]`. Its off-arm pictures had wonder popups
  over the map (the Lua grants open one per wonder): close them first (`liveterrain_kit/probe.py -i <inst> popups`,
  which closes WonderPopup, GoodyHutPopup, NaturalWonderPopup and others) `[L]`.
- Trap `[L]`: a fresh worktree needs `tools/harness/native/build.bat` before the first launch (runbook 0.x); the
  first try failed in `helper_launch` with `bg_helper32.exe is missing`, before any game started.

### 7.8 Commands `[L]` (2026-12-12)

- Unit tests (plain clang-cl, then MSVC ASan), each through quietlock on a desk GAP:
  `C5_JOB_OWNER=<who> python -I perf/quietlock/quietlock.py run --who <who> --what "..." -- python -I
  server/tests/render/wonderplace/build_wonderplace_tests.py --out <dir> [--asan] --run` (96 checks, under a minute).
- Builders after a change to `srv_wonder_place.h` or `srv_models_scene.h`: runbook's R13 + `cities/build_models_tests.py`
  (the header reaches every render unit through `srv_render_scene.h`); `srv_wonder_place.cpp` is built only by
  `server/build_server.py`, `build_wonderplace_tests.py` and the builders that take `landmarks/*.cpp`.
- A live server for an installed beta: `bash server/evidence/5512/build_5512.sh prep` (beta 8's cut fa640f42e + this
  branch's `server/src` diff + the option row as cut-local id 60, `cut_options.py`; the 0.1b8 pin 22a12e2bc as a git
  archive from a `--shared` clone, fingerprint-checked, because 4989's `src-22a12e2bc` copy was gone on 2026-12-12),
  then `bash server/evidence/5512/build_5512.sh b8` (73 s, `--no-proxy`, the kept release-pgo deps). The live driver:
  `DESK5512_SINCE=<SLOT START id> bash server/evidence/5512/run5512live.sh [instance] [from step]`.

### 7.9 Why the moved wonder's shadow stays, and what would move it (ticket 5527, 2026-12-12)

Written 2026-12-12 11:36-11:45 EST by impl-5527 (account B), branch `task-5527-wonder-shadow`. Static reading of this
repository's code and knowledge base only; no build, no game, no capture was run for it. Marks as above.

**Result: with `WonderPlacement = 1` as built (5512), the server cannot move the wonder's ground shadow, because that
shadow is drawn by the EXE into its own shadow map, and the server can only add to that map, never take a caster out of
it. Moving it is possible, but it is a second piece of work of 10-16 h (route S below, server only) or 14-20 h (route
C, with a compositor change), not a change inside the model layer's placer.** The ticket's acceptance takes this finding
(its "or a dated finding ... why the shadow is drawn by the EXE and cannot follow"); the follow-up is the MC's call (7.9.5).

#### 7.9.1 Where the wonder's ground shadow comes from [C]

1. The EXE's shadow pass clears ShadowRaw (the back buffer's size, R16G16B16A16_FLOAT) and lets each caster system draw
   into it: Unit first, then City (blocks and the material-3 models, wonders among them), then Landmark; at shadow
   quality 2 and 3 it resamples ShadowRaw's alpha into ShadowBlur (R16_UNORM 1024 or 2048 square), at quality 1 the
   terrain reads ShadowRaw itself (`unit-combat-server.md` 9.1 point 1).
2. A wonder's mask draws are material 3 pass 1: VS `0a3f2230` / PS `e12e9eaf` (`city-renderer.md` 3.1; their SHA-256 in
   `shell/common/shell_model_scene.h` `kVPModelPrograms[7]`, `[8]`), one per mesh with the wonder's world matrix in VS
   cb0 rows 0-3 and the light's ShadowMatrix0 in VS cb1 rows 0-3 (`city-renderer.md` 5.6).
3. The compositor drops only the **colour-pass** draws of a model it hands to the server: its drop rule's first test is
   "a depth view is bound", and the shadow mask target has none, so every mask draw passes and is counted `keep`
   (`city-renderer.md` 10.3 rule 1; 3.2: "the mask draws stay ... they make the buildings' shadows on terrain and
   water"). The model tap records colour-pass draws only (`shell/common/shell_model_tap.h`, head comment).
4. The shadow tap copies the finished ShadowBlur (or ShadowRaw at quality 1) with the frame's ShadowMatrix0 and strength
   (`shell/composite/shadow_tap.cpp`); the server's terrain samples it as t3 and its water as t13
   (`server/src/render/srv_shadow_tap.h`, `srv_render_scene.cpp` "issue 4308").
5. The server's model layer has the BuildingShader **pass-0** programs only (`render/src/landmarks/draw.cpp`
   `BuildingPrograms::openFromBlobs` loads `kVPModelPrograms[0..4]`, `VPMODEL_DROP_PROGRAMS = 5`); it has no mask pass.

So the picture under `WonderPlacement = 1` is: the wonder's body drawn by the server at the new corner (5512), its shadow
drawn by the EXE at the stock corner and carried in by the tap; 7.7 saw exactly that `[L]`. `placeWonders` changes the
server's own instance rows; nothing in it reaches the EXE's mask draws, which happen in the EXE's frame before the tap
copies the map. No setting of the server's placer can move them.

#### 7.9.2 What the server can and cannot do to the tapped map [C, from 4784's established rules]

- **Add** a caster: yes, exactly as the units' shadows are added since ticket 4785 (`server/src/render/srv_unit_shadow.h`):
  draw a mask into a ShadowRaw-sized float target with the slot's ShadowMatrix0, resample it with the EXE's own
  ShadowShader programs (found by digest in the install at run time), and add it ONE / ONE onto a copy of the tapped map.
- **Take a caster away**: not in general, and not today. The units' route works only because the compositor first drops
  the EXE's unit mask draws while a mode bit says the server casts them (`VPMODE_UNIT_SHADOWS`, slot flag
  `VPSHD_SLOT_UNIT_MASK_DROPPED`; `unit-combat-server.md` 9.0: "Neither half alone works ... (b) without a drop ...
  doubles every shadow"). No such drop exists for material-3 mask draws.
- **Subtracting** the stock wonder's mask from the tapped map is exact under one condition. The PS `e12e9eaf` mask draws
  blend alpha ONE / ONE (added), and the resample is linear in alpha (`unit-combat-server.md` 9.2 M2 and R1; M2 counted
  `e12e9eaf` with its three vertex programs together, the material-3 share not separately). So at quality 2 and 3,
  `tap - R(stock wonder mask)` is the map without the wonder **wherever the tapped texel was not saturated at 1 and no
  city block (blend off, last writer) wrote over the wonder's texels**. At the stock spot of a wonder 5512 moves, the
  plots under it are water, mountain, a natural wonder or another city's (7.3), the city blocks are cleared inside the
  wonder's footprint by the EXE (1.5), and a class-4 corner lies outside the block window. The texels that break the
  condition are where another caster's mask overlaps the wonder's and the sum reached 1 (a fishing boat or a ship on the
  water under the stock spot, another wonder): there the subtraction leaves a lighter patch (a hole in the other
  caster's shadow) [I, not measured]. At quality 1 the terrain reads `saturate(r)` and the colour channel blends
  SRC_ALPHA / INV_SRC_ALPHA (an over-blend, not linear in the casters): subtraction is not exact there; erasing the
  footprint to 0 is the nearest form [I].

#### 7.9.3 Route S: server only (moved wonders' shadows subtracted and added) [I, design]

1. `BuildingPrograms` also loads the material-3 mask pair (`kVPModelPrograms[8]` VS `0a3f2230`, `[7]` PS `e12e9eaf`)
   from the install EXE's `.shader` section by digest (D83: digests only in the repository), and the model layer gets a
   mask pass for material-3 instances: the instance's world matrix in VS cb0, ShadowMatrix0 (per wrap copy) in VS cb1
   rows 0-3, the file's t0 (the PS's alpha test reads the texture's alpha), and PS cb1 row 20 (read by the mask PS, its
   meaning not read: `city-renderer.md` 5.8; to be taken from the same frame's colour-pass cb1 if the rows agree between
   passes, which 5.6 does not settle).
2. `placeWonders` keeps, per moved record, the stock and the moved matrix (it has both: the tapped origin and the copy).
3. A merge step after the unit shadow's (both edit the same copy of the tapped map): at quality 2 / 3, draw the moved
   wonders' masks at their **stock** matrices into the raw target, resample with a REV_SUBTRACT blend onto the copy;
   clear; draw them at their **moved** matrices, resample ONE / ONE (two resamples, because a UNORM target clamps a
   negative source before it blends). At quality 1, erase the stock footprint and draw the moved one onto the float copy.
   Nothing when no wonder moved this frame, or with the extra off (7.5 keeps: off = today's map bound bit for bit).
4. Exact where 7.9.2's condition holds; the hole on overlaps is its named difference. Both matrices are applied with the
   ShadowMatrix0 of the very triple the terrain binds, so no lag or shift (as the units', `unit-combat-server.md` 9.3).
5. Open risks: the 33-34 material-3 **colour-program** draws seen in the mask target (`city-renderer.md` 5.1, one mesh of
   Broadway in W06, a class-1 wonder): if a class-2 or class-4 wonder also has such a mesh, its part of the stock shadow
   is not taken away by a subtraction drawn with the mask programs (a residual outline); PS cb1 row 20's source (point 1).
6. Files: `render/src/landmarks/draw.{h,cpp}` (outside 5527's touches), `server/src/render/landmarks/` (the mask pass,
   the matrices), `server/src/render/srv_unit_shadow.{h,cpp}` or a sibling (the subtract resample),
   `server/src/render/srv_render_scene.cpp` (the order with the units' merge), the scene bundle's `render_config` (rule
   A), tests in `server/tests/render/wonderplace/` and `server/tests/render/shadow/`.
7. Hours: programs and the mask pass 2-3, the matrices and the merge step with the units' 3-4, offline tests (synthetic
   masks: subtract then add equals the map drawn with the wonder at the new spot where unsaturated; off bit-equal; q 0-3;
   plain and ASan) 2-3, live picture pairs of 7.7's three wonders on a slot 2-3, risk 5 checked live 1-3: **10-16 h**.

#### 7.9.4 Route C: the compositor drops the wonders' mask draws (the units' pattern) [I, design]

As 4784/4785 for units: a mode bit (for example `VPMODE_WONDER_SHADOWS`) set by the server only with a working mask pass
and `WonderPlacement` acting; the compositor drops the material-3 mask draws (VS `0a3f2230` / PS `e12e9eaf`, and the
colour-program draws into the mask target of 5.1) of keys the server marks in its identity set; a slot flag in
`shell_shadow_tap.h` so the server knows per tapped frame that they were dropped; the server draws the mask of **every**
wonder it draws (moved and kept) and adds it with 4785's merge. Exact except the block edge ring (as the units', 9.2).
It touches `shell/common/shell_shared.h`, `shell_model_scene.h` or the identity set's entry flags,
`shell/composite/unit_filter.cpp` (the model filter lives there), `shadow_tap.cpp`, plus everything of route S's points
1, 3 and 6 on the server side, and the shell suites and a compositor rule A. **14-20 h.** A wonder the server cannot
draw keeps the EXE's mask draw (not in the set), as for the colour pass.

#### 7.9.5 Recommendation

- Route S first, if the shadow is wanted: server only, behind the same key, no compositor or shell change, and its one
  named difference lies over water or mountains at a spot the player no longer looks at for the wonder. Route C only if
  the live pictures show the overlap holes or risk 5's residual outline.
- Either is a new ticket of its own size (10-16 h or 14-20 h), not 5527's 4 h; 5527 closes on this finding. The ghost
  shadow is faint (7.7: "a faint dark outline of the Pyramids and a faint ring of Stonehenge"), the extra is off by
  default and a visual addition, so p2-p3 fits (D303, D327).

#### 7.9.6 Not verified

- Nothing of 7.9.2-7.9.4 was built or measured; the exactness condition, the overlap holes and risk 5 are inferences from
  4784's static reading of 3907 and from 4870's.
- Whether PS cb1 row 20 of the mask pass equals the colour pass's row 20 for material 3. *(Answered 2026-12-12 by 5529,
  7.10.1: the mask PS reads only row 20.x, the water height 10.116731, equal in both passes in 64 of 64 pairs [C].)*
- Whether any class-2 or class-4 wonder draws a mesh into the mask with the colour programs. *(Answered 2026-12-12 by
  5529, 7.10.1: none in the 3910 and 3907 exports [C]; the one wonder mesh that does is Broadway's, class 1.)*

### 7.10 Route S designed: the moved wonder's shadow (ticket 5529, 2026-12-12)

Written 2026-12-12 17:3x-18:xx EST by impl-5529 (account A), branch `task-5529-wonder-shadow`. Offline reads of the 3910 and
3907 RenderDoc exports in place (`F:/c5-64bit-work/0301/3910/exports/wonders/W01-W06`, `.../3907/exports/units_land/*`) and
of this repository's code; no build, no game. Marks as above.

#### 7.10.1 5527's open points, answered [C]

- **What the material-3 mask programs do** [C, D3DDisassemble of the W01 export's `shaders/991_0a3f2230.dxbc` and
  `1013_e12e9eaf.dxbc` on 2026-12-12, output not kept (D83)]. VS `0a3f2230`: world = (x, y, z, 1) x cb0 rows 0-3, clip =
  world x cb1 rows 0-3, passes uv and world z on. PS `e12e9eaf`: a = t0's alpha at uv (sampler s0); `a <= 0.1` -> 0; else
  `a / 2` when world z < cb1[20].x, else a; output (1, 1, 1, a). **cb1 row 20 is read for its x only.** Draw state of the
  mask draws (W01 draw 89, `state.json`): no depth view, depth off, cull FRONT with FrontCounterClockwise, viewport = the
  ShadowRaw size (2554 x 1411 there), sampler 0 MIN_MAG_MIP_LINEAR / WRAP, blend colour SRC_ALPHA / INV_SRC_ALPHA and
  alpha ONE / ONE.
- **Row 20 in both passes** [C, `server/evidence/5529/mask_constants.py` over W01-W06 and 3907 `units_land` L01-L16,
  2026-12-12]: 64 material-3 mask draws, each paired with its colour-pass draw of the same mesh and the same VS cb0 rows
  0-3: row 20.x is 10.116731 in all 64 pairs, in both passes (the water height of `live-terrain.md` and
  `path-models.md`); row 20.yzw differ in 54 of 64 pairs (other values the PS never reads). So the tapped colour-pass cb1's
  row 20.x is the mask's, and the constant would do too.
- **The mask's view-projection is the slot's ShadowMatrix0** [C, `server/evidence/5529/mask_matrix.py` on W01]: the 16
  floats of the material-3 mask draws' VS cb1 rows 0-3 are, in the same frame, rows 0-3 of every building mask pair's cb1
  (`88c2b7d4` / `73daa800`, `88c2b7d4` / `e12e9eaf`, `34b98e63` / `e12e9eaf`), rows 4-7 of the units' mask cb1 (`8cb52b96`
  / `72c27aea`, whose rows are ShadowMatrix0 byte for byte, `unit-combat-server.md` 9.1) and row 31 of the terrain draws'
  cb1 (`83e8deaa`). The server's unit mask pass already draws with the slot's `matrices[0]`.
- **Colour-program draws into the mask** [C, the same script]: 34 in the 83 exports, as 4870 counted. One (W06 draw 153)
  is a wonder mesh: Broadway's (class 1, never moved, 7.2 point 6). The other 33 (3907 L07, L08, L10, L12) are meshes
  that no W01-W06 wonder draws: the bridge (270 indices, P6 of `city-renderer.md` 4) and two small meshes of 39 and 48
  indices. **No class-2 or class-4 wonder mesh is drawn into the mask with the colour programs**, so 7.9.3's risk 5 (a
  residual outline the mask programs cannot subtract) does not arise for any wonder the placer moves [C for the 46
  wonders of 3910's database copy; a mod's wonder is not covered].
- **Pass order** [C, W01 draw numbers]: the blocks' mask draws (44-88) come before the wonders' (89-97) in the City pass.

#### 7.10.2 The faint outline: what will remain after route S [I unless marked]

With 7.10.1 the server can draw the stock wonder's mask exactly as the EXE did: the same programs (by digest from the
install), the same vertex and index bytes (the library's repack equals the EXE's buffers byte for byte, `city-renderer.md`
5.5 P3b), the tapped cb0 rows (the EXE's own floats), ShadowMatrix0 from the very slot the terrain binds, row 20.x, the
file's t0, the state above. What can remain at the stock spot:

1. **Rounding**: the float16 alpha sums in a different order, then the 16-bit resample; at most a few of 65,535 [I].
2. **Overlap with a saturated texel** (7.9.2): where the stock wonder's mask and another caster's sum to 1 or more in
   ShadowBlur, `tap - R(wonder)` leaves a lighter patch (a hole in the other caster's shadow). At a moved wonder's stock
   spot the other casters are ships and sea resources on the water and, **for a class-2 wonder, its own city's blocks**:
   the blocks write alpha 1 with the blend off before the wonders (7.10.1), so wherever a block and the stock wonder line up
   along the light the tap is 1 and the subtraction would cut a wonder-shaped hole into the block shadow. Remedy, if the
   live pairs show it (route S+): draw the same city's block masks into the subtraction's raw target first (blend off,
   alpha 1, as the EXE), and subtract `min(1, R(blocks + wonder)) - min(1, R(blocks))` instead of `R(wonder)`; exact where
   no third caster saturates. It needs the block mask pair (`88c2b7d4` / `73daa800`) and the blocks' instance rows: one
   more access to the model renderer.
3. **A stock spot outside the camera's view whose mask the EXE drew** (its shadow reaching into view): the model tap holds
   colour-pass draws only, so the server has no record of that wonder in that frame and subtracts nothing: the ghost stays
   along the screen edge while the wonder's body is off screen, and the moved shadow is missing there too. Whether the
   EXE culls its mask pass by the light's frustum or the camera's was not read; a live pan settles it. Remedy if seen:
   keep the moved wonders' jobs for the session (the placer's decisions already are) and draw them while their stock
   plot is revealed. *(Built so in 7.10.6: session jobs, drawn whenever they reach the slot's map; the remaining case is a
   wonder never yet seen in a tap this session.)*
4. **Quality 1** (the terrain reads `saturate(t3.r)` of ShadowRaw itself): the wonders' r is an over-blend toward 1,
   `1 - (1 - r) x prod(1 - a)`, so removal is `1 - (1 - r) / (1 - r_w)` with `r_w` the wonder's own over-blend, exact while
   `r_w < 1`; where the wonder's alpha was 1, r carries nothing of the other casters and the step falls back to
   `saturate(alpha - alpha_w)` [I].

#### 7.10.3 The design

1. **Jobs (the placer, `srv_model_layer_c5r.cpp` `placeWonders`).** For each record it moves, one job per instance:
   file, part, the stock rows (the EXE's cb0, as tapped), the moved rows (the copy), the record's PS cb1 row 20.x
   (10.116731 when the record has no cb1), the map's period. No job while the extra is off or nothing moved (7.5 stays:
   off adds nothing). *(Built as session jobs, 7.10.6: kept from the first tap that shows the wonder until a load or its
   city's end, which also answers point 3 of 7.10.2; was "jobs belong to the accepted tap and are replaced by the next".)*
2. **The mask draw.** Per job and per wrap copy k in {-1, 0, 1} (k = 0 only on a map that does not wrap): cb0 = the rows
   with x + k W, VS cb1 rows 0-3 = the slot's `matrices[0]`, PS cb1 row 20 = (row 20.x, 0, 0, 0), t0 = the part's t0, the
   part's VB / IB / range from the model renderer, the mask programs found by SHA-256 in the install's `.shader` section,
   7.10.1's state. Into a ShadowRaw-sized R16G16B16A16_FLOAT target cleared to 0.
3. **The merge (after the units' merge, before the terrain; its input is whatever map the terrain would bind).**
   q 3 / 2: copy the map; clear raw, draw the jobs at their stock rows, resample (the EXE's ShadowShader programs, as
   `srv_unit_shadow.cpp`) onto the copy with blend REV_SUBTRACT ONE / ONE (UNORM clamps at 0); clear raw, draw the jobs at
   their moved rows, resample ONE / ONE (clamps at 1). q 1: the stock jobs into raw, then a combine pass of the server's
   own (HLSL compiled at run time, as `srv_extra_visible_outline.cpp`) writes 7.10.2 point 4 onto the float copy, then the
   moved jobs drawn straight onto it with the EXE's blend. q 0: nothing. The result is bound as terrain t3 and water t13
   (`WaterSceneShadow`) as the units' merged map is.
4. **Record ahead (0753).** `raPredictShadow` must predict the step's output: the step acts exactly when the jobs of the
   accepted tap are not empty and the slot's quality is 1-3, both known before the record point; else the terrain and
   trees lists are dropped every such frame (`mispredicted`).
5. **Failure.** Programs not found or a target not made: one LOUD line, the step stays off for the session (the stock
   ghost, today's picture); not the D118 path, because the extra is a visual addition and the picture without it is the
   shipped one.
6. **Counters and log.** One line at the first act (`models: wonder shadow (ticket 5529): on ...`), and on the models
   line ` wshadow jobs= frames= q1= refused=`; nothing with the extra off.
7. **Cost [I].** Only in frames whose tap holds a moved wonder: two clears of a ShadowRaw-sized float target (29.5 MB at
   2560 x 1440), about 2 x 3 x (meshes) draws, two resamples of 2048 x 2048 at q 3, one 8 MB copy: under 0.2 ms on the
   workstation's GPU by the units' measurement of the same steps (`unit-combat-server.md` 9.3); 29.5 + 8 MB of video
   memory, made at the first act.

#### 7.10.4 Files: what lies outside the ticket's touches

| Part | File | In 5529's touches |
|---|---|---|
| Jobs, the mask draw, the merge, q 1's combine, counters | `server/src/render/landmarks/` (`srv_model_layer_c5r.cpp`, a new `srv_wonder_shadow.{h,cpp}`, `srv_models_scene.{h,cpp}`: a `ModelsScene` virtual with a default that returns null, so the render host tests that build without `landmarks/*.cpp` still link) | yes |
| The part's GPU buffers and t0 for a file and part | `render/include/c5r/landmarks/draw.h`, `render/src/landmarks/draw.cpp`: a read-only accessor on `ModelRenderer` (its `FileGpu` and `partTextures` are private), about 25 lines | **no** |
| The call after `unitShadowStep`, the water's t13, the record-ahead prediction | `server/src/render/srv_render_scene.cpp` (about 40 lines) | **no** |
| Offline tests | `server/tests/render/wonderplace/` (jobs, pure) and a GPU case (the merge against a directly drawn map; needs the install's programs as `server/tests/render/shadow/` does) | yes |

So route S does not fit the touches as filed: two small changes outside them are needed. Asked of the MC on the ticket's
thread (2026-12-12, #42138). *MC's answer (#42140, 17:43 EST): the accessor joins 5529's touches; the
`srv_render_scene.cpp` hook, the live picture pairs and RULE A are ticket 5547 (after 5529).*

#### 7.10.6 As built in 5529 `[C]` (2026-12-12)

- **`render/include/c5r/landmarks/draw.h`, `render/src/landmarks/draw.cpp`**: `ModelRenderer::partGpu(file, part, &PartGpu)`:
  a rigid part's VB, IB, index format, stride, range and t0 as the colour pass binds them (the file's buffers made on first
  use as `drawItems` makes them); a skinned part is refused (Unsupported).
- **`server/src/render/landmarks/srv_wonder_shadow.{h,cpp}`** (new): `ShadowJobs` (one job per (file, part, stock origin
  to 1/16 unit); `prune` by the world's cities; `clear`), `JobReachesMap` (a job is drawn only when its stock or moved
  origin, or a wrap copy, lies within the slot's ShadowMatrix0 view plus `kJobRadius` = 192 world units: no work in frames
  without a moved wonder near the view), `WonderShadowWanted`, and `WonderShadow` (7.10.3 points 2-3: the EXE's mask pair
  and ShadowShader pair by SHA-256 from the install, the mask state of 7.10.1, a 352-byte cb1 with ShadowMatrix0 in rows
  0-3 and (waterZ, 0, 0, 0) in row 20, one draw per job and wrap copy; q 2-3 copy, subtract resample, add resample; q 1 the
  combine pass of the file's own HLSL (D3DCompile at init) and the moved masks onto the float copy; `predict` for record
  ahead). A failed init is one LOUD line and the step off for the session (not D118: the shipped picture remains).
- **`srv_model_layer_c5r.cpp`**: `placeWonders(s, f)` adds a job for each moved instance of a record the server draws
  (`ServerDrawsRecord`: the compositor dropped or held the EXE's colour draw; every record in draw-all tests), with the
  EXE's rows, the placer's rows, `waterZ` = the record's tapped PS cb1 row 20.x (else 10.116731, counted), and the city's
  plot. Jobs are kept for the session, so an off-screen stock spot whose mask the EXE draws is still subtracted (7.10.2
  point 3 is covered as long as the wonder was seen once); a new load clears them, a city gone from the world prunes its
  jobs. `wonderShadow` / `wonderShadowPredict` (overrides of the new `ModelLayer` virtuals) find the reaching jobs, make
  the module on the layer's device at the first act, and draw the parts through `partGpu`. The models line gains
  ` wshadow jobs= added= pruned= applied= q1= refused= notwanted= parts_missing= water_default= water_other= off= max_ms=`
  once a job was made (never with the extra off).
- **`srv_models_scene.{h,cpp}`**: `ModelsScene::wonderShadow` / `wonderShadowPredict` with defaults that hand no map, so
  every builder that compiles `srv_render_scene.cpp` without this folder still links; `ModelsSceneImpl` forwards to the
  layer while it is open on a device.
- **Off is main byte for byte** `[C]`: with `WonderPlacement = 0` no world is handed over (7.5), `placeWonders` returns
  before any job, `wonderShadow` returns null at its first test, `wonderShadowPredict` returns (true, null); the models line
  is unchanged (the wshadow part prints only after a job).
- **For 5547** (`server/evidence/5529/hunk-5547.diff`, applies to `srv_render_scene.{h,cpp}` at this branch; checked with
  `git apply --check` and a clang-cl syntax pass on a patched copy): `wonderShadowStep(ctx, f, op)` right after
  `unitShadowStep` (binds the returned map as t3 and `WaterSceneShadow` as the units' step does), and `raPredictShadow`
  split into the units' part (`raPredictUnitShadow`, the old body) and the wonder step's prediction on its result (a new
  `wrapPeriod` argument from `recordStep2`'s frame).

#### 7.10.7 Tests `[C, T]` (2026-12-12 18:00-18:03 EST, workstation, desk GAP #42161)

`server/tests/render/wonderplace/test_wonder_shadow.cpp` (built by `build_wonder_shadow.py`, runbook 2.5): a WARP device,
the four programs from the install EXE (build 4390913, read-only), synthetic squares (half size 40) in the material-3
vertex form with a t0 of one alpha (0.8, 1.0, 0.25), an orthographic ShadowMatrix0 over +-256 world units, ShadowRaw
256 x 256, ShadowBlur 128 x 128; each map made the EXE's way (masks into a cleared raw target, resampled). Results
(`server/evidence/5529/tests-plain.txt`, `tests-asan-wp-models.txt`):

- **14 of 14 pass, plain (clang-cl) and under MSVC ASan.** `moved_q3`: the stock spot 52,415 -> 0, the moved spot 0 ->
  52,415, equal to the map drawn with the wonder at the moved spot everywhere (max difference 0 on WARP); `other_caster`
  and `overlap` (sums below 1) exact; `moved_q1` and `q1_full_alpha` exact (max 0.00000 in r and alpha); `water_half`
  (alpha halved below the job's waterZ, so cb1[20].x is bound per job); `saturated_hole` measures 7.10.2 point 2: with
  two casters of alpha 1, 236 texels lighter than the reference, all inside the overlap, none darker; `wrap`, `refusals`
  (6 refusals counted, a missing part counted and the others drawn), `predict`, `jobs`, `reach`, `wanted`,
  `init_refused`.
- **Failing-first** (`failing-first.txt`): the same program with `C5_WS_TEST_BEFORE=1` takes the input map as the result
  (the picture before 5529): the six merge cases fail (moved_q3 max 52,415 on all 968 shaded texels) and the rest pass.
- **Saturation is easy to reach** `[T]`: the first run's `overlap` pair (0.25 over 0.8) summed to 1.05 and the clamp cost
  up to 3,328 of 65,535 on 195 texels; the test's pair was changed, the code not. In the game a wonder's mask alpha is the
  texture's (often near 1), so 7.10.2 point 2's hole is the case to look at in 5547's live pairs.
- Unchanged suites over the touched shared files: `wonderplace_test` 96 checks, 0 failed; `models_test` (the module with
  the new `ModelsScene` methods) 37 cases, exit 0.
- Not run here (5547's RULE A): R13's builders and suites (`server/build_server.py`, the render host tests, scenebundle,
  offline-equals-live) and any live picture.

#### 7.10.8 The hook as rebased for 5547 `[C]` (2026-12-17, impl-5547, reading of main 5049f5d2e; no build yet)

- **5529's `hunk-5547.diff` no longer applies** on main of 2026-12-17: `srv_render_scene.h` moved (about 190 lines) and
  tickets 5553/5554 (record ahead on deferred contexts, then as frame jobs) took the shadow prediction out of
  `recordStep2` into `recordTerrain`, which runs on the render thread at the record point before `unitShadowStep`.
- **The rebased hunk** (`server/evidence/5547/hunk-5547-v2.diff`): `srv_render_scene.cpp` only, no header change, 34 added
  lines and none changed. (1) In `draw()`, right after `unitShadowStep` and before the `terrain` pass mark:
  `m_models->wonderShadow(ctx, op.shadow.srv, quality, rawW, rawH, matrices[0], f.cam.wrapPeriod, why)`; a returned map is
  bound as the units' merged map is (`op.shadow.srv`, `m_lastShadow.srv`, `WaterSceneShadow`). (2) In `recordTerrain`,
  right after the `raPredictShadow` block: `wonderShadowPredict` on the units' predicted map with `m_raIn.f.cam.wrapPeriod`;
  false counts `noPrediction` and leaves T to be drawn inline, as an unpredictable units step does.
- **Threads** `[C, reading]`: both calls run on the render thread; the wonder step uses the immediate context before T's
  join. The record-ahead jobs own the terrain renderer (T), the fog and path models (E), the arc, extras, forest and terrain
  (M), and the units' job draws no model, so no frame job enters `m_models` meanwhile. **No longer true since ticket 5708
  (corrected 2026-12-20): the module's poll is a frame job itself; 7.10.9.**
- **A gate the design lacked: `m_wonderOn`** `[C, reading of srv_model_layer_c5r.cpp and srv_render_host.cpp]`.
  WonderPlacement became a live option with ticket 5670 (`kRenderLiveIds`, `ch.models`). A live switch-off reaches
  `Scene::configureModels`, which calls `setWonderWorld(nullptr)`; the layer's `placeWonders` then returns at `if(!w)`
  without clearing `m_wsJobs` or `m_wonderWorld`, so `wonderShadow` would go on subtracting the shadow at the stock spot
  and adding it at the moved spot while the wonder is drawn back at the stock spot. The hook therefore acts only while
  `m_wonderOn` is true (the Scene's own "extra in effect" flag), in both the step and the prediction. Switching it back on
  in the same load reuses the jobs; they match because the placer's decisions are kept per city for the load.

#### 7.10.9 The shadow ends with its wonder, and the hook joins the model poll `[C, L]` (2026-12-20, impl-5547)

- **The poll is a frame job since ticket 5708** (2026-12-18): the hook of 7.10.8 merged without a conflict, but read the list
  of moved wonders while the job could be adding to it. Both places now take the module through
  `modelsJoined(ModelsPollJob::kAtBegin)`, the module's first use in the drawing pass; with the extra off the join stays at
  `beginFrame`. `server/evidence/5547/test_hook_5547.py` demands it and fails on the old hook and on main.
- **A fault of 7.10.6 that the hook would have switched on** `[C, reading; T]`: a shadow job lived until a load or until its
  **city** was gone. The game shows a world wonder in production as a half-built model, a part of its own (1.1, 1.2), and takes
  it away when the production is changed or a rival finishes the wonder (`WONDER_REMOVED`, `CvCity.cpp` 31723), and when
  the wonder is finished. So (a) a cancelled or lost wonder left its shadow on the ground at the moved spot for the rest of
  the session with nothing standing there, and (b) a finished wonder had the half-built part's shadow added to its own.
- **The rule now** (`ShadowJobs::beginTap`, `add` / `see`, `endTap`; `endWonderTap` in the model layer): a job goes once
  `kJobAbsentTaps` = 3 whole taps in a row lack its part while its stock origin is on screen (clip x, y within 0.98 of the view
  and z between the planes, in any wrap copy). This is the model store's rule R3 with a narrower test of the place: the
  store asks for the camera's ground box, which is wider than the screen, the job for the screen itself, because a job lost
  by mistake would leave the game's own shadow at the stock spot until the part is seen again. A cut tap, a tap with a family
  draw passed without a record, a tap that did not hold the class, a tap without a camera and a spot off screen say nothing:
  the count neither grows nor is cleared. A world without its plot table (the placer moves nothing then) is not read either.
- **No gap at the change from half built to finished**: the first tap with the finished part adds its job; the old one goes two
  taps later, so for two frames both shadows lie on the ground and never none. In fog the game goes on drawing a wonder
  once seen `[I]`, so the tap holds its part and the shadow stays; a part that the EXE drew itself counts as held too.
- The models line has ` gone=` (jobs dropped by the rule) beside ` pruned=`.

**The live pair `[L]`** (2026-12-20 09:15-11:06 EST, SLOT #53076, c5h-551-b, VP 5.5.1, EXE 26577625, save copy S5547LIVE at turn 0; two servers
from 927256972, B as it is, A with main's `srv_render_scene.cpp`; 11 coastal cities with 19 wonders, 4 of them moved: Stonehenge and the Taj
Mahal of (9, 11), the Red Fort of (18, 4), Prora of (21, 3)). Numbers: `server/evidence/5547/slot-results.txt`; pictures on the Visual Checks feed.

- **On open ground the arms differ only by the shadows**: without the hook the shadows of Stonehenge, the Taj Mahal and the Red Fort lie at the
  stock spots and none under the moved models; with it the other way round. B's step: refused 0, off 0, mispredicted 0, at most 0.43 ms over
  the whole run, no LOUD line; switched off in the running game it stops at once (`applied` stands still), on again it goes on.
- **The shadow ends with its wonder, live**: wonders taken away, jobs 4 to 0 (`gone` 1 to 5), each when its place comes on screen; `applied`
  then stood at 15142 for 20 minutes. Given back, the jobs are there again. **Not shown live**: a half-built wonder. The kit's step put it into
  production, but no part of it was drawn (`added` did not move), so that case rests on the unit tests (`taken_away`, `finished`).
- **The automatic rule written before the run FAILED on both views** (`view5547.py judge`). Its baseline was "the wonders taken away", and that also
  takes away the painted ground and brings back the cleared trees; besides, the trees differ between two loads and one camera was still settling.
  The measure `view5547.py ab` was **chosen after the run**: only ground on which both sessions agree without the wonders. Red Fort, stock spot: 5172
  pixels darker without the hook, 0 with it; Stonehenge, new spot: 337 darker with the hook, 0 without.
- **The judge's "A SHADOW IS LEFT" was taken after the jobs had gone** `[L]` (arm B's render.log against the shot times, 2026-12-20): the
  wonders were taken away with the camera on the Red Fort; jobs 4 to 2 (`gone` 1 to 3) at 09:57:04.8, 2 to 0 (`gone` 3 to 5) at 09:57:26.0, one
  second after the camera came to (9, 11) at 09:57:25 (which job was which is `[I]`, from the camera). Every "wonder gone" picture is later:
  B-0-N dumps from 09:57:26.5 (a 1.5 s wait before each) to 09:57:37, B-1-N 09:57:39 to 09:57:59, B-x-N2 09:59:53 to 10:04. `applied` stood
  at 15142 from 09:57:26.0 to 10:16:59, so the step drew no shadow into any of them: the darker pixels are the two loads' trees (B minus A
  differs only on trees), not a shadow left behind. A wonder's shadow that stayed after its jobs went would be a fault; this run shows none.
- **Two faults of main (5512) found beside it**, for a ticket of their own. (a) The painted ground (Stonehenge's rings, the Red Fort's yard, Prora's base)
  and the clearing stay at the old spot, in both arms. (b) In the first frames after a freeze the compositor lets the EXE draw the models itself,
  at the stock spot, while the server's picture has the moved one: the wonder stands at both spots for a frame or a few. In main this is read from
  the logs (arm A, 10:48:19: 27 models seen, 0 dropped), not shown by a picture of main; one picture of arm B shows it, and 5547 alters no draw record.
  *(Ticket 5878, 2026-12-20: (a) where they come from and a design, 7.10.10; (b) accepted, its cause in the compositor, 7.10.11.)*
- **The checks `[C]`** (2026-12-20): the suites on 927256972 + main (GAP #53245: five scene suites 44 tests, the wonder shadow test 18 cases plain and ASan,
  failing first exactly `taken_away` and `finished`, models_test, units 268, units extras 19, three builders) and RULE A on c27876f3f, main with 5676
  merged (#53525: render-host 418, scenebundle-programs 5, scenebundle-py 42, offline-equals-live 19; 0 failed), all with 0.
- **Trap: a screenshot can cause what it shows.** Writing a back-buffer dump to a loaded disk froze the game for 4 to 36 s, dumps of over 5 s are thrown
  away, and so most of the kept dumps of one picture came from the frames right after a freeze. The kit now waits 1.5 s before each dump.

#### 7.10.10 The moved wonder's painted ground and tree clearing: where they come from and a design (ticket 5878 part 1, 2026-12-20)

Written 2026-12-20 15:55-16:30 EST by impl-5878 (account B), branch `task-5878`. Reading of code and knowledge base only: no
build, no game. A design for the MC; no product code yet. The same text with the estimate table: `server/evidence/5878/DESIGN.md`.
The fault itself is 7.10.9's (a) `[L]`.

**Where they come from.**
- The wonder's file carries both: meshes of shader set `LandmarkShader` (Stonehenge: `decal`, BaseTextureMap
  `Stonehenge_Decal_D.dds`, and the half-built `HB decal`, `HB_Stonehenge_Decal_D.dds`) and one of `LandmarkShader_Stencil`
  (Stonehenge's `TreeCut`: 28 vertices, 26 flat triangles) `[C, landmarks-and-models.md 4.7, evidence/9012/gr2summary.out.txt]`.
  The model library lists them as not packed (`c5r/landmarks/library.h` `packedMesh`); the model tap never sees them.
- cvWonderVis `0x65A150` (from `0x76EBA0`) makes a TerrainDecalSystem record of each decal mesh at the wonder's spot
  (AddDecal, priority 0, pass 0) and stamps the tree-cut polygon into the plot mask grid `0xBA392C` through `0x62AE50`
  `[C for the calls: terrain-decals.md 2.2, 14.6; trees.md 2.3, 14.1]`, bit 0x02 `[I: cities-and-landmarks.md 2.7's row; only
  the route stamp's 0x02 was read live]`. When the wonder goes, both go (the ground clean, the trees back) `[L, 7.10.9]`.
- **Both reach the picture through the server already** `[C]`: the ground through the decal tap (`srv_decal_tap.h`), whose set
  `Scene::composedDecals` (`srv_render_scene.h`) passes through roads, farm, field cap and forest to
  `ResidencySource::setDecals` and the server's tile bake; the clearing through the cut tap (`srv_cut_tap.h`), whose
  `CutTapReader::bitsAt` = `(exe & ~CutOverlay::clearAt) | CutOverlay::bitsAt` hides the server's trees (`render_forest = 1`).
  5512 and 5547 move only the model rows and the shadow. So the ticket's "[I] the server could move or drop the decal in the set
  it gets from the EXE" holds for the decal tap's set (not the model set), and the clearing can be moved in the cut overlay, as
  4853 (farm fields) and 4934 (roads: clear and add) already do. Neither needs the EXE or the compositor.

**Design A, recommended: the ground and the clearing go with the wonder** `[I, design]`.
1. At the layer's open, per wonder file of class 2 or 4: the albedo names of its `LandmarkShader` meshes and the flat triangles
   of its `LandmarkShader_Stencil` meshes (through `c5m`).
2. The model layer publishes, after `placeWonders` and `endWonderTap`, a snapshot of the moves (file, stock origin, moved origin,
   city, ring; one per (file, stock origin), taken from 5547's session jobs, so the lifetime rule of 7.10.9 applies) with a
   version; `ModelsScene::wonderMoves()` defaults to null.
3. A synchronous decal stage after the field cap and before the forest (as `FieldPriorityCap`): a record whose albedo name is one
   of the file's and whose rectangle centre lies within the file's ground radius of the stock origin has its rectangle moved by
   (dx, dy x 1.1547344) samples (`c5r/forest/cut.h`'s frame); vertices (normalised to the rectangle), priority, pass and names
   stay; a new content hash; its walk entry in its new cell at rank 0, as the forest's merge adds decals
   (`render/src/forest/shadows.cpp`). A rectangle moved past the world rectangle (the seam) is left out and counted. No moves:
   the set it was given, the same pointer.
4. `Scene::wonderGroundPoll()` beside the farm's and roads' polls: on a new version, `setDecals(composed)` and `decalChanges` with
   the old and new rectangles; with the extra switched off in a running game one more pass without moves.
5. The clearing: the stencil triangles at the stock and at the moved rows, rasterised by 4853's rule (`c5r/farmfields/footprint.h`);
   clear = the stock cells grown by one cell, on plots without a route and an improvement (4934's rule; `srvwonders::Cell` gains
   both fields); add = the moved cells, bit 0x02; `CutOverlay::setWonders(add, clear)`, `bitsAt` = `(exe & ~(clearRoads |
   clearWonders)) | farm | roads | addWonders`; the forest rebuilds and its Tree_Shadow decals follow.
6. Counters on the models line and one line per load with the tapped cells of each bit under the stock footprints (settles the
   0x02 `[I]` live).

What the player sees: the old spot plain, with its trees; the moved wonder on its own ground with its trees cleared, at the
model's turn. **Off = main byte for byte**: no snapshot while `m_wonderOn` is false (7.5), the stage returns its input pointer and
the overlay's wonder sources are null; one scene test and RULE A. **Named risks** `[I]`: (a) on the first sight of a moved wonder
after a load its ground can stand at the old spot until the decision's poll and the tile re-bake (about 0.6 s,
`city-renderer.md`'s bridges note); remedy if the pair shows it: decide from the decal tap at the load (2-3 h, wonders with a ground
only); (b) the tie order with the city's ground at priority 0 on a class-2 corner (rank 0 draws first, under); (c) that the tap's
albedo name is the file's BaseTextureMap name (8.2's pattern; the first step checks one recorded `.dtap`); (2026-12-21, ticket 5885: as built, (a) measured, (b) not met, (c) confirmed: 7.10.12 is current for all three); (d) our raster against
the EXE's `0x6287A0` differs by a cell at the edges (hence the grown clear). **Tests first** (failing on main as 5529's
`C5_WS_TEST_BEFORE`): the decal stage on a synthetic set with a walk (only the wonder's ground moves; cell, rank, hash; the seam; two
wonders at one stock corner; no moves = the same pointer); the cut raster, the clear and add and `bitsAt`'s order; the scene's off and
live-switch cases; plain and ASan, R13's builders, RULE A. **Live**: the 5547 kit on a copy of S5547LIVE (Stonehenge of (9, 11), the
Red Fort of (18, 4)), arms B (5878) and A (main) with `WonderPlacement = 1`, the rule fixed before the run and read within one
session, because trees differ between loads (7.10.9): at the stock spot the picture with the wonders equals the one with them taken
away in B and differs by ground and clearing in A; at the new spot B shows the ground under the model. **Estimate: 12-17 h** (the
ticket's 4 h does not cover it); files outside 5878's touches: `srv_model_layer_c5r.cpp`, `srv_models_scene.{h,cpp}`,
`srv_wonder_place.{h,cpp}`, `srv_render_scene.{h,cpp}`, `srv_cut_tap.{h,cpp}`, a new `srv_wonder_ground.{h,cpp}`, the wonderplace tests.

**Alternative B: left out on purpose**: the moved wonder's ground records are dropped (at both spots), the clearing as in A. The old
spot is clean; the moved Stonehenge loses little, the moved Red Fort stands without its yard. Off as A. **10-14 h**; only if A's pair
shows (a) or (b) as worse than no ground.

#### 7.10.11 The wonder at both spots for a moment after a freeze: accepted (ticket 5878 part 2, 2026-12-20)

**Correction (ticket 5886, 2026-12-20, `[L]` from 5547's kept compositor log):** the cause is not the heartbeat rule below but the
control thread's 1-s clear of the latch (`UnitFilter_ControlTick`, "no Present of the target for 1 s: the latch is cleared", logged at
10:48:10.880 during the dump that held Present D 10.6 s; `ignored_stale=0` throughout). The frame after the freeze is drawn by both
sides, then one frame by the EXE alone (the 0788 hold). Cause, classes and a design: `shared-texture-and-compositor.md` section 19.
Replaced: "the cause is the compositor's shared liveness rule ... (the latch, about line 4540) sets the mode word to 0 when the server's
heartbeat is older than `stale_ms`". The text below is kept as written; its cause is superseded.

Accepted as it is (the MC, 2026-12-20; the ticket's recommendation), and **not small to fix** `[C, reading]`: the cause is the
compositor's shared liveness rule. `shell/composite/unit_filter.cpp` (the latch, about line 4540) sets the mode word to 0 when the
server's heartbeat is older than `stale_ms` (1000 ms by default: `shell_composite.ini`, `Config::staleMs` in `shell_composite.cpp`;
`unit-draw-filter.md` 0); with the word 0 the filter drops nothing, so at the first Present after a freeze of more than a second the
EXE draws its own models, and the wonder at its stock spot appears over the server's picture with the moved one, for that frame or a
few, until the heartbeat is fresh again. That 7.10.9's logged frames are this case is `[I]` (arm A 10:48:19.360: one frame after 10.65 s,
27 models seen, 0 dropped, 0 held; the hold of `lategame-model-flash.md` is ruled out by held 0). The rule exists so that a stopped
server never leaves the world without models, and it is the same for every class: in such a frame everything the server draws other
than the EXE shows the EXE's form (RoadLayout's moved bridges too). A wonder-only exception would need the compositor to know the moved
wonders' keys and would weaken the rule; a fix, if ever wanted, belongs to that shared rule, not to WonderPlacement. The player sees a
second wonder for a frame or a few right after a stall of over a second, which is itself far more visible. How short a freeze is
enough was not measured; by the rule, any over `stale_ms`.

#### 7.10.12 The painted ground goes with its wonder: 7.10.10's design A, the decals, as built (ticket 5885, 2026-12-21)

Written 2026-12-21 by impl-5885 (account A), branch `task-5885-wonder-ground-decals`. The clearing (design A's point 5) is
ticket 5887; this section is the decals only. Marks as above; `[T]` = checked by this ticket's unit test.

**Risk (c) settled first `[C]`** (2026-12-21, offline, no game): the decal tap's albedo name of a wonder's ground is the
file name of its `.gr2` material's BaseTextureMap, as written there. The recorded bundle
`C:/c5-64bit-work/scene-library/bundles/C5H-0301-HUGE_0350_20261211-122643_workstation/decals/load0003.dtap` lists
`Stonehenge_Decal_D.dds`, `Red_Fort_Ground_Diff.dds`, `petra_grnd_DIFF.dds`, `Alhambra_grnd.dds`, `Artemis_Ground_DIFF.dds`,
`Chichen_Itza_Decal_D.dds`, `Machu_Picchu_Decal_D.dds`, `Terracotta_Army_grnd.dds`, `borobudur_ground.dds` (and their
`_H` height maps); Stonehenge's `.gr2` names `BaseTextureMap=Stonehenge_Decal_D.dds` for its `decal` material
(`evidence/9012/gr2summary.out.txt`). On that load the Red Fort's record is 51.6 x 59.7 samples at priority 0.0, Petra's 35.3 x 42.4
at priority **0.0717** (not 0: the stage does not look at the priority), both pass 0, with 32 and 72 vertices (more than the
mesh's two triangles: the EXE's record carries its own triangle list). The match is made on the name without folder, case
or extension (`GroundNameKey`).

**What runs** `[C]`:
- `server/src/render/landmarks/srv_wonder_ground.h` (header only: `srv_render_scene.cpp` includes it and is also built without
  `landmarks/*.cpp`): `MoveWonderGrounds` and its one-entry cache `WonderGroundStage`, the frame conversion `GroundMovesFor`, the
  name key. A record of pass 0 whose albedo key is one of a moved wonder's ground names, and whose rectangle reaches the wonder's
  stock origin (the origin within the rectangle's half diagonal + `kGroundSlack` = 8 samples of its centre, x by the map's period on
  a wrapping map; the nearest such move when two qualify), moves by the wonder's move in samples (x: dx / sx, y: dy / sy, sy = 0.866).
  Vertices, priority, pass, names and list order stay; the hash is mixed with the move; the walk entry goes to the cell of its moved
  point, first in that cell (moved records in index order), every cell's ranks numbered again from 0; a large record keeps its place
  in the large list; the tiles under the moved rectangle are marked in the area block. A moved rectangle outside the set's world
  rectangle is left out of the set (counted `left`). No record matched: the input pointer.
- `srv_wonder_ground.cpp` (built with the model layer only): `ReadWonderGroundNames` reads each class 2 or 4 wonder file's `.gr2`
  (the install's string databases loaded once) and keeps the BaseTextureMap keys of its `LandmarkShader` materials, not
  `LandmarkShader_Stencil` (the tree cut) and never a shared name (`CityBase_*`, `Generic_*`, `blank*`, `FX_Blk*`, `Tree_Shadow*`).
  The model layer does it once, at the first moved wonder of the layer's life; with the extra off it never runs.
- The model layer (`srv_model_layer_c5r.cpp` `publishWonderMoves`, after `endWonderTap` and at `clearScene`): one `WonderMove` per
  (file, stock origin) of 5547's session shadow jobs, so 7.10.9's lifetime rule is the ground's too (a wonder the game took away, or
  one the EXE draws itself, has no job and no move); a new `WonderMoves` snapshot with a new version whenever the list changes, read
  through `ModelsScene::wonderMoves()` (defaults return null).
- The scene: the stage runs in `composedDecals` between the fields' priority cap and the forest; `Scene::wonderGroundPoll` (in
  `poll()` right after `wonderWorldPoll`, the model job joined) turns a new snapshot into moves with the height field's frame,
  hands the residency the composed set again, and raises the tiles of every moved rectangle, old and new spot, of the stage's
  current and previous lists in a band of its own (`kWonderGroundGenBase` 0xC0000000 + n). It also raises when only the tap's set
  changed what the stage moves (a wonder's ground appearing in a later set: the tap's own change names the stock rectangle only).
  WonderPlacement switched off in a running game: the snapshot is no longer read, the stage loses its moves and the same step puts
  the grounds back. One log line per snapshot (`models: wonder ground (ticket 5885): snapshot N: ...`), one per layer for the
  names (`... ground names of N wonder files read ...`), a totals line `wonder ground totals: ...`.
- **Off is main byte for byte** `[C]`: no shadow job, so no snapshot (`wonderMoves()` null), `wonderGroundPoll` returns at its first
  test, the stage has no moves and returns its input pointer; no name is read and no line is written.

**Tests** `[T]` (2026-12-21 12:3x EST, workstation, desk GAP #54248): `server/tests/render/wonderplace/test_wonder_ground.cpp`
(`build_wonder_ground.py`, runbook 2.5): 12 cases (name key, same pointer, moves only, walk, area, seam, two wonders, wrap, no
walk, the stage's cache, the frame conversion, the names of a synthetic `.gr2`), **12 of 12 pass plain (clang-cl) and under MSVC
ASan**; with `C5_WG_TEST_BEFORE=1` (the stage as the identity: the picture before this ticket) exactly the eight failing-first
cases fail and the four others pass (`build_wonder_ground.py --before` checks the set).

**GAP and RULE A** `[L]` (2026-12-21, workstation, `server/evidence/5885/gap5885.sh`, servers B = HEAD 9c4997f9a and A = its merge base
with main eeab00745 on DLL pin 90095357a): `check build suites` exit 0, 12:48-13:40 EST (the five scene suites, the wonder ground's
12 cases and its failing-first set, wonderplace, models, units, units extras 19/19, unitfeed, farm, sceneshot); the arms differ in
`VP64Server.exe` only. A first run stopped at server B's `/WX`: clang-cl refuses a braced list of a `T*` and a `const T*` in a
range-for (`deduced conflicting types ... for initializer list element type`); a plain array fixed it. RULE A 0:0 (render-host
428, scenebundle-programs 5, scenebundle-py 42, offline-equals-live 19; `--no-window`; 13:42-14:40).

**The live pair `[L]`** (2026-12-21 14:43-15:24 EST, desk SLOT #54318/#54319, copy c5h-551-b, VP 5.5.1, EXE 26577625, save S5670LIVE
`f758c757` as S5885LIVE with 5547's `wonders5547.lua`; `server/evidence/5885/slots5885.sh` setup, B, A, B2, judge, end; arms differ in
`VP64Server.exe` only, both WonderPlacement 1; records in `C:/c5-64bit-work/5885/slot`, out of git). Four wonders moved (Stonehenge
and the Taj Mahal of (9, 11), the Red Fort of (18, 4), Prora of (21, 3)); 39 wonder files read, 20 with a painted ground, 35 names; three
of the three moved wonders with a ground matched a record, none left out, no LOUD line of the ground; main's server writes no line of it.
- **The ground leaves the stock spot.** Main (A) leaves the moved Stonehenge's ring and the Red Fort's walled yard on the ground at the
  stock spot, without their models; with this ticket that spot is plain (Red Fort window: 10645 px differ from the wonder-less
  picture in main, 811 here). Visual Checks `vc-20261221-145918-workstation-8860` (A, Stonehenge) against `vc-20261221-144717-workstation-4133` (B),
  `vc-20261221-145938-workstation-ada2` against `vc-20261221-144737-workstation-e6de` (the Red Fort).
- **At the new spot it is drawn, under the trees.** Both new spots of this save are in forest, which the game clears only at the stock
  spot (the clearing at the new spot is ticket 5887): there the two arms' pictures differ by 9 to 38 px. A diagnostic written before it
  ran (phase B2: forest and jungle taken off within 3 plots of the cities by Lua, `clear5885.lua`) shows the Red Fort's yard with its
  paths and green halo, and Stonehenge's pale ring, under the moved models, as they are at the stock spot with the extra switched off
  (`vc-20261221-151728-workstation-ef5e` / `...151908-workstation-e5a9`, `vc-20261221-151707-workstation-8546` / `...151846-workstation-b557`).
- **Switched off in the running game** the ground goes back to the stock spot with the model (B W0 against A W0: 14 to 65 px for the
  two named wonders).
- **The rule written before the run does not hold**, for reasons of the measure: "ground at the new spot" needs a visible ground there,
  which the trees prevent in this save; Stonehenge's windows hold idle-animating Warriors (W1b against W1: 59826 px; drift 4.2 px), and B2
  against B compares two loads whose trees differ. The pictures were judged by eye: never worse than no ground (main shows a yard
  without a wonder at the stock spot; this ticket shows none there, and the same trees at the new spot), so design B was not asked for.
- **A frame held 457 ms, fixed** (2026-12-21): reading the ground names on the model poll held that poll once per layer for 454 ms
  (`max_copy_ms=456.94` in B; main 4.15). Since commit 48ec28464 the read runs on a thread of its own (`std::async`, the future
  declared after `m_files`), the moves go out without names until it ends: B2 read them in 602 ms "off the model poll", its longest
  copy at most 50 ms (gate), models suite and `test_left_out.py` pass, the server builds under `/WX`.

**The named risks:**
- (a) **First sight** `[L]`: the ground follows 5547's session job in the same poll (B: shadow on 14:46:23.625, snapshot and the band's
  raise 14:46:23.635). The job itself comes 1.1 to 1.2 s after the model's decision in both arms (5547's own lifetime, unchanged).
  Left: the first moved wonder of a layer's life waits for the name read, 0.45 to 0.6 s on the workstation, its yard at the stock spot
  meanwhile (the ticket's "about 0.6 s"); later wonders follow in the same poll.
- (b) **Tie order with the city's ground** `[C]`, not seen: a moved record goes first in its new cell, so a decal already listed there (a
  city's ground, a road, a farm field) draws over it. No new spot of this save meets a city's ground (both are two radii out); left.
- (c) **Texture-name match** `[C]` offline (above) and `[L]`: 3 of 3 moved wonders with a ground matched a record.

**Not verified here:** a new spot without forest in an unchanged save (the trees' clearing is 5887); the tie with a city's ground (b);
other wonders' grounds than the Red Fort's and Stonehenge's by eye (Prora's moved too, by its lines).

#### 7.10.13 The tree clearing goes with its wonder: 7.10.10's design A, the clearing, as built (ticket 5887, 2026-12-21)

Written 2026-12-21 by impl-5887 (account A), branch `task-5887-wonder-clearing-moves`. The decals are 7.10.12 (5885); this
section is design A's point 5 (the clearing) and point 6 (the census). Marks as above; `[T]` = checked by this ticket's unit test.

**The frame the stencil is read in** `[C, reading of code]`: a wonder file is laid out by the model library as a landmark of vertex
form Half20 (`render/src/landmarks/layout.cpp` `layoutFile`: Float32 only for city blocks), whose vertices are the file's basis at the
art define's scale (`c5m::unit_basis(fi, scale)`; `repackFile`), and the tapped colour-pass rows put them into the world with row
vectors (`world = x row0 + y row1 + z row2 + row3`, as `srv_wonder_shadow.cpp` reads `ShadowJob::stock`). So the tree cut's triangles
are read with the same basis and scale (`srvwonders::StencilTrianglesOf`, beside 5885's ground names in the same thread, the scale
from `ModelLibrary::files()[f].scale`) and put through the session job's stock rows and moved rows (`StencilToWorld`). That the
EXE's own stamp (`0x65A150` -> `0x62AE50`) uses the same rows is `[I]`; the census below measures it.

**What runs** `[C]`:
- `server/src/render/landmarks/srv_wonder_cut.h` (header only, as the ground stage): `RasterCut` (4853's rule, per triangle: a
  cell of 2 x 2 samples is set when its low corner (2 col, 2 row) lies inside, even-odd, in `c5r::forest::cutCell`'s frame;
  x wraps by `samplesX / 2` cells on a wrapping map; a triangle with a corner not finite or a span over 4096 cells is refused and
  counted), `CellMask` (a sorted cell list as a `CutSource`), `BuildWonderCut`: **add** = the moved triangles' cells, bit 0x02;
  **clear** = the stock triangles' cells grown by one cell (3 x 3), each kept to the EXE when its sample point (2 col, 2 row)
  lies on a plot with a route, an improvement or a city (`PlotAtWorld`, the nearest plot centre in the world frame), bit 0x02;
  no plot table: nothing cleared (`noWorld`); a hash over both lists and the frame.
- `CutOverlay::setWonders(add, clear)` (`srv_cut_tap.h`): `bitsAt` ORs the add in beside the farm's and the roads', `clearAt` ORs
  the clear in beside the roads'; the reader's rule stays `(exe & ~clearAt) | bitsAt`, so an EXE bit 0x01 under a stock spot
  (a river, a farm curve) is never cleared. `CutTapReader::exeBitsAt` gives the EXE's own grid without the overlays (the census).
- `srvwonders::Cell` gains `route` and `improvement` (the feed's `PlotRecord`, filled in `Scene::wonderWorldPoll`);
  `WonderMove` gains `cutStock` and `cutMoved` (world x, y, six floats per triangle), filled in `publishWonderMoves` once the
  stencils are read (until then the moves go out without them and nothing is cut).
- `Scene::wonderCutPoll` (in `poll()` after `wonderGroundPoll`): on a new snapshot version or a new plot table builds the masks,
  hands the overlay a new pair only when the hash moved (the forest rebuilds its trees on the overlay's generation, so an
  unchanged clearing rebuilds no tree), logs `models: wonder cut (ticket 5887): snapshot ...` and, a few times per session,
  `models: wonder cut census (ticket 5887): the EXE's grid ... under the N stock cells: bit 0x01 on, 0x02 on, ...; the one-cell
  ring around them: 0x02 on K of M`. A snapshot of an earlier load (its `loadSeq` not the scene's), no moves, or none with a
  stencil drop the pair (`... the tree clearing is the game's again`); a load drops it at once. A totals line
  `wonder cut totals: ...` beside the ground's.
- **Off is main byte for byte** `[C]`: with WonderPlacement never on there is no snapshot and no plot table in the scene, so
  `wonderCutPoll` returns at its first test, `setWonders` is never called and the overlay's wonder sources stay null: `bitsAt`
  and `clearAt` return main's values (`x | 0`), its generation is main's; the stencil is read only beside the ground names, which
  are read only at the first moved wonder.

**Tests** `[T]`: `server/tests/render/wonderplace/test_wonder_cut.cpp` (`build_wonder_cut.py`): 12 cases (the raster against 15
hand-counted cells in two frames, the cell mask, `PlotAtWorld`, `StencilToWorld`, `StencilTrianglesOf` on a synthetic file, no
masks without a stencil, the grown clear, the plot rule for a route, an improvement and a city, the add, the seam of a wrapping map,
the hash, and `CutOverlay` with the farm's, the roads' and the wonders' sources under the reader's rule); with
`C5_WC_TEST_BEFORE=1` (no masks, no wonder sources: the state before this ticket) the six failing-first cases (`clear_grown`,
`plot_rule`, `add_moved`, `wrap`, `hash`, `overlay`) must fail and only they. **12 of 12 pass plain (clang-cl) and under MSVC
ASan, and `--before` fails exactly the six** (2026-12-21 17:11 EST, workstation, desk GAP #54476, `F:/c5-64bit-work/5887/gap2`);
5885's ground tests still 12 of 12 and their failing-first 8/4 (`srv_wonder_ground.cpp` changed), the cut tap reader's test passes
(`srv_cut_tap.cpp` changed). The first run found a fault in `PlotAtWorld` that reading had missed: the nearest centre among the
map's own plots gives an edge plot for a point beyond its hexagon (34 units east of the last column is inside the corner radius
36.95 but outside the hexagon, whose side lies 32 out); the nearest centre of the whole lattice, off the map included, is the rule.

**GAP** `[L]` (2026-12-21 17:02-18:19 EST, workstation, desk GAP START #54476 under DESK OVERRIDE #54495, END #54673;
`server/evidence/5887/gap5887.sh check unit build suites` into `F:/c5-64bit-work/5887/gap2`, C: being at 43 GB free): every step 0.
Servers B (this ticket, 951c49d0) and A (main's merge base 5e1c9b919, 75514678) build under `/WX` in 178 and 196 s; the five scene
suites (forest's included, `srv_forest_scene.h` changed), wonderplace, models, units 268/268, units extras 19/19, unitfeed, farm,
sceneshot and `run_extras_test.py` (a builder of `srv_cut_tap.cpp`: roads producer 738, map margin 64) pass.

**RULE A** `[L]` (2026-12-22 09:17-10:34 EST, workstation, desk RULE A START #55749 under DESK OVERRIDE #55743, END #55862;
`NOWINDOW=1 G=F:/c5-64bit-work/5887/rulea2 bash server/evidence/5887/gap5887.sh rulea` on 39ccd2de0, the branch with main cc14c4b90
merged, through `tools/queue/desk_turn.py`): rc 0, 76 min. render-host 441 passed, scenebundle-programs 6, scenebundle-py 42,
offline-equals-live 18 passed and 1 xfailed, the xfail being main's own KNOWN_GAPS entry of 5576 (the RIDERKILL bundle from
frame 1509), so every library bundle is byte-equal offline and live with 5887's server; 0 failed, 0 skipped in every suite.

**Live, arm B** `[L]` (2026-12-21 18:39-18:57 EST, desk SLOT START #54693 under DESK OVERRIDE #54687, copy c5h-551-b, VP 5.5.1,
EXE 26577625, save S5670LIVE `f758c757` as S5887LIVE with 5547's `wonders5547.lua`, server 951c49d0; records
`C:/c5-64bit-work/5887/slot`, out of git): 39 wonder files read beside the ground names, **31 with a tree cut, 336 triangles**, 536 ms off
the model poll; four wonders moved (Stonehenge and the Taj Mahal of (9, 11), the Red Fort of (18, 4), Prora of (21, 3)); the snapshot
with all four: 919 stock cells, 1148 cleared, 72 kept (a route, an improvement or a city on the plot), 925 added, 0 triangles refused.
- **The census settles bit 0x02 and the frame** `[L]`: on every grid generation that carries the wonders' stamps the EXE's bit 0x02
  lies under **all** our stock cells (818 of 818, 919 of 919 twice, 444 of 444), and the one-cell ring round them holds 0x02 on 9 of
  241 / 301 cells (3-4 %; 0 of 151 for the Red Fort and Prora): our raster of the stencil through the tapped rows is the EXE's stamp
  to within a cell, on the inside. So the tree cut writes bit 0x02 (cities-and-landmarks.md 2.7's `[I]` row is now `[L]` for
  `0x65A150`), the file's basis at the art define's scale and the colour-pass rows are its frame, and the clear's growth by one cell
  covers the edge. The EXE's bit 0x01/0x08 (the river) lies under 72-169 of the cells, as expected never cleared.
- Three census lines ran on a grid without the stamp and read 0x02 on 0-2.5 %: generation 4, before the EXE stamped the wonders
  at the load, and generation 6, after the Lua had taken the wonders away (the EXE removes its stamp at once, while 5547's job
  lifetime keeps the moves until three taps without the part: for that time the server still clears the stock cells, where the
  trees have come back anyway, and keeps the new spot cleared). The census is logged when the masks change, not when the EXE's
  grid does, so it can meet such a grid; the gate written before the run ("every census line at least 80 %") therefore misses
  (3 of 7), for the measure's timing, not the geometry.
- Switched off in the running game: `no moves (WonderPlacement off): the tree clearing is the game's again`; on again, the same
  masks (snapshot 4, the same cells).
- **Pictures** `[L]` (arm A: main 5e1c9b919's server 75514678, the same copy and save, 18:58-19:16; sheets
  `F:/c5-64bit-work/5887/pair-stonehenge.png` and `pair-red_fort.png`, Visual Checks vc-20261221-192432-workstation-4423 and -4640,
  out of git): at Stonehenge's stock spot main leaves the bare patch of the game's clearing, 5887 has the trees back as in the picture
  without the wonder; at the Red Fort's new spot (a forest) main draws the fort with trees standing through its walls, 5887 clears
  its footprint and the whole fort shows; at the Red Fort's stock spot 5887 gives back the trees that main leaves bare. Stonehenge's
  new spot is on plains, so nothing to clear there. Arm A logs no wonder-cut line.
- **The picture rule written before the run judged no view** `[L]` (negative result about the measure): `view5887.py`'s pixels
  count only where A N and B N agree, and swaying trees never agree between two sessions, so the mask (grown by 6 px) takes out the
  tree crowns and leaves the static ground, the same in both arms: cA = cB to the pixel (684/683 for the Red Fort, 112/112 for the
  Taj Mahal), and "B W1 against A W1" at the Red Fort's new spot reads 9 px for a footprint the pictures show cleared. A share of
  textured pixels (7x7 luma deviation above 6) does not separate the arms either: grass is textured too (80-98 % in every picture).
  A tree measure needs the server's own instance list (how many trees the forest draws in the ellipse), not pixels; not built.
  The live acceptance of 5887 rests on the server's gates and the census above and on the pictures as looked at.

**Named differences and limits** `[I unless marked]`:
- The one-cell edge: our raster against the EXE's `0x6287A0` (not read) may differ by a cell at a footprint's edge; the clear is
  grown by one cell for it, the add is not (a moved footprint may be a cell smaller or larger than the EXE's would be there).
  *Measured 2026-12-21 `[L]` (census above): ours lies inside the EXE's, 0-9 ring cells per wonder short of it (3-4 % of the ring);
  left as is.*
- A stock cell on a plot with a route, an improvement or a city keeps the EXE's clearing (4934's rule; the bit cannot be told
  apart from the road's or the improvement's stamp).
- Two wonders of one city whose stock footprints touch: the grown clear of a moved one can reach a cell of a kept one's
  clearing (that cell's trees come back). Not met in the 5547 save; left.
- The trees follow only with the server's forest (`render_forest = 1`, the default); the EXE's own trees (forest off) are the EXE's.

#### 7.10.5 Rejected

- **Moving the EXE's mask draw by data** (the DLL names another plot in `GameplayWonderCreated`): the EXE would place the
  whole wonder and its shadow around that plot, but the difference between two corners of one ring is never a plot step
  (ring-2 corners 90 deg and 30 deg differ by (64, -36.95); plot steps have y in multiples of 55.4), the EXE's corner rule
  is unknown (1.4), and the city blocks' clearing would move too. Not a data-only route to the same spot.
- **Suppressing the EXE's mask draw**: only the compositor can drop a draw (route C, 7.9.4); not this ticket.
