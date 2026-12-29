# Effects drawn and timed by the server (epic 0042, route S): projectiles (4792)

Ticket 4792 (epic 0042, I3-C, route S by the owner's D210), worker W15 of team-0042 (account B), branch `w15-4792` from
`epic-0042-combat-movement`, 2026-11-20 from 07:11 EST. The Architect's route S note
(`../07-architecture-decisions/architect-2026-11-20-route-s-combat.md`) 2.3 item 1: projectile models and their flight are
the server's from the start; the trail is a stage A effect that the server moves (`effects-formats.md` 8.1). Marks:
`[C]` read by this worker in the EXE's machine code (a read-only headless Ghidra 12.1.4 pass over a scratch copy of the
analysis project of `../06-tooling-and-workflows/reverse-engineering-setup.md` 2, old build 4390913, PE time stamp
0x546CD0A8; addresses and behaviour only, the decompiler text stays in scratch outside git, D83) or checked in this
repository's code and tests (each names the check); `[I]` this file's reading or a choice made without a read. Nothing
of build 26577625 was read (D200, D202). EXE addresses are the old build's, at ImageBase 0x400000.

## 1. How the EXE flies a projectile (static read, 2026-11-20 07:20-08:35 EST) `[C]`

`effects-formats.md` 7 had the trajectory as "the EXE's code, not read". It is read here. Three parts: the combat
simulation's launcher, a record on the 4 MB queue that carries a whole flight, and the projectile system that moves
the effect along it each frame.

### 1.1 The launcher (0x759110, in the combat simulation)

Called when a figure's Transfer trigger fires in a fight. Inputs: the figure, the Transfer's tangent (three floats, in
the figure's local frame), the figure's world matrix, and the start record of the effect that the Transfer's `refid`
row started (the 0x28 record of `effects-formats.md` 8.1: its world matrix, owner key, name hash, scale).

1. **The weapon** (0x5BA1C0): the member's weapon record whose `ID` hash equals the effect's name hash; else the one
   whose `ID` is the hash 0xC89BA0AD; else the first weapon of the figure's index. A weapon record is 0x40 bytes
   (`ArtDefine_UnitMemberCombatWeapons`, read by 0x6EDF90; offsets from the record: + 0x04 `ID` hash, + 0x10
   `ProjectileSpeed` (a value below 0 becomes 2.0), + 0x14 / + 0x18 `ProjectileTurnRateMin` / `Max` (below 0: 3.0 /
   5.0), + 0x1C `HitEffect`, + 0x20 `HitEffectScale` (0 or below, or NULL: the member's own value at + 0x140), + 0x24
   `HitRadius` (below 0: 0), + 0x28 `MissTargetSlopRadius` (below 0: 0), + 0x2C `ProjectileChildEffectScale` (0 or
   below: 0.14), + 0x30 `AreaDamageDelay` (below 0: -1.0), bytes + 0x34 `ContinuousFire`, + 0x35
   `WaitForEffectCompletion`, + 0x36 `TargetGround`, + 0x37 `IsDropped`, + 0x38 / + 0x3C the two tags). A NULL column
   keeps the record's constructor value: **1.1.1** (found 2026-12-01 by 5095; was "which was not found", open item 1).
2. **Hit or miss.** The shot is a miss when the target participant needs no more hits (its deaths in flight or done
   reach its planned deaths, or its hits in flight reach its hits owed: the counts at + 0x34 / + 0x2D30 and + 0x2B84 /
   + 0x2B88 of `combat-choreography.md` 5.1); if then the simulation's counter at + 0xC14F4 is above 0, **no projectile
   is launched at all** (the function returns). Otherwise the shot is aimed at the target figure as a hit.
3. **Speed** (`ProjectileSpeed`, in plots per second): the effect definition's `fMovementSpeed` (+ 0xB4 of the
   definition found by the name hash) when it is not 0, else the weapon's + 0x10; at least 0.001. Against a flying
   target (the target figure's flag bit 15) at least the target member's `MoveRate` x 1.1.
4. **The target point** (world units):
   - *Not dropped* (`IsDropped` 0), a target figure: the figure's position (figure + 0x10..0x18), moved in the ground
     plane by a random offset (0x736B20: angle uniform in 0..2 pi, distance uniform in 0..r; the simulation's own LCG
     214013 / 2531011) and set on the terrain height (0x530A10), or on the water level when the figure's flag bit 16
     is set, or offset in 3D (0x65B640) for a flying figure. r = `HitRadius` when above 0, else the target member's
     `TargetRadius` (member combat record + 0x40, default 3.0) for a hit and `MissTargetSlopRadius` + `TargetRadius`
     for a miss; 0 against a flying target.
   - *Not dropped*, no target figure (a participant without one): the participant's centre (+ 0x24 / + 0x28) with r =
     `HitRadius`, else `MissTargetSlopRadius` + 5.0 (0 when the participant's byte + 0x2D41 is set; then a target figure
     is looked up near the shooter instead, 0x4371C0).
   - *Dropped* (`IsDropped` 1, bombs): straight below the figure's path ahead: from the attacker's plot base (+ 0x40 +
     side x 8) plus the figure's x, y, the point `lead` along the figure's heading (sin h, -cos h), lead = altitude x
     `MoveRate` / speed (altitude = the figure's z above the water level; `MoveRate` of the attacker's member through
     0x67CF40), at most 16.0; z = the terrain height there.
   - Then **z += the target member's `TargetHeight`** (+ 0x44, default 0) unless the weapon's `TargetGround` is set (and
     the participant's byte + 0x2D43 is clear).
5. **Flight time** T = |target - launch| / 64 / speed, clamped to 0.001 .. 5.0 s (constants 0x9F23E0 = 1/64, 0x9EC9B8 =
   0.001, 0xA0B0B4 = 5.0). The launch point is the translation of the effect's start matrix: **the bone's world position
   at the moment the Effect trigger of the Transfer's `refid` fired**, not at the Transfer.
6. **The path** is four control points and a kind (1.3). Against a target that is not flying: kind 1 (the record's
   default), points from the arc builder 0x688B70 (1.2) with the launch direction = the Transfer's tangent turned by
   the figure's world matrix (`D3DXVec3TransformNormal`) and normalised. Against a flying target: kind 2 (straight),
   P0 = launch, P3 = target.
7. It posts the flight as one 0x100-byte record of type **0x33** (allocator 0x63C0E0) and, at once, a 0x28 one-shot
   start of the same effect key and name at the path's start (0x611E00 at t = 0), so the effect jumps from the bone to
   the path. It then fills the simulation's hit entry (0x41ABC0: launch, target, speed, flight time, the weapon, the
   target figure, the count of hits this shot carries) whose landing the simulation counts at the arrival.

The 0x33 payload (offsets from the payload, = record + 0x10): + 0x00 the start matrix (16 floats), + 0x40 the owner key
of the effect (16 bytes), + 0x50 the name hash, + 0x54 the scale, + 0x58 the flight time, + 0x5C a byte (1), + 0x60 /
+ 0x64 the simulation's ids of the hit entry, + 0x68 .. + 0x97 the four control points, + 0x98 the kind, + 0x9C a byte
(1; 0 for kind 2). (The 0x60-byte allocator 0x87ED90 also writes type 0x33 on another channel; not read.)

### 1.1.1 The weapon record's constructor values: a NULL column (5095, W221, 2026-12-01) `[C]`

Read-only headless Ghidra 12.1.4 on a scratch copy of the `civ5` project (old build 4390913, PE stamp 0x546CD0A8
checked on the project's input copy); behaviour only, the decompiler text stays in scratch (D83); nothing of build
26577625 read (D202).

- The reader 0x6EDF90 writes a column only when SQLite does not report it NULL (column type 5): for a NULL column the
  record keeps what it held before the read.
- The records are not built one by one: each unit member's combat block holds **12 weapon records** (6 `Index` values x
  2 `SubIndex` values, 0x40 bytes each, the record for (i, s) at (2 i + s) x 0x40 from the first), and the block's
  constructor 0x65CEE0 (called by the member record's constructor 0x4D1520 right after it sets the member's `Scale` to
  1.0) fills every record with the same fixed values before any database read: `ProjectileSpeed` **2.0**,
  `ProjectileTurnRateMin` / `Max` **3.0 / 5.0**, `HitEffect` none, `HitEffectScale` 1.0 (the reader then puts the
  member's own scale in for a NULL or 0-or-below value, 1.1 item 1), `HitRadius` 0, `MissTargetSlopRadius` 0,
  **`ProjectileChildEffectScale` 0.14** (the very constant the reader uses for 0 or below), `AreaDamageDelay` -1.0, the
  four flags 0, the two tags none.
- Cross-checks of the alignment: the 2.0 matches the live capture of 2.4 (a NULL `ProjectileSpeed` flies at 2.0 plots
  per second `[L]`); in the same constructor two member fields sit at the member reader's own defaults at the offsets
  that reader (0x4B8BF0) writes (`AttackAltitude` 90, `AltitudeDecelerationDistance` 10).
- So **a NULL `ProjectileChildEffectScale` is 0.14, the same as 0 or below**: an absolute value, not the firing member's
  `Scale`. VP's database leaves the column NULL in 376 of its 377 weapon rows (ticket 5095), so stock starts nearly
  every `ProjectileEnd` child at 0.14.
- **The `ProjectileEnd` child takes the field unchanged** `[C]` (the 0x36 path, closes 1.5 item 3 for the children):
  the flight's end (0x707840) posts the 0x36 record with the projectile effect's name hash, its definition, the slot,
  the hit entry's two ids and the last frame matrix (no scale). Its reader is 0x658890 (it reads that layout field for
  field: the definition, the first id, the matrix's translation; its registration was not traced): it looks the hit
  entry up,
  takes the weapon of the entry's shooter (the picker 0x5BA1C0) and reads + 0x2C as the scale (0.14 when the entry has
  no weapon); it finds the projectile effect's `ProjectileEnd` event (the name hash is the EXE's CRC of the text
  `ProjectileEnd`, the same hash form as `PROJECTILE`'s 0xC89BA0AD) and 0x4BE9D0 picks **one** of the event's entries (at
  random when there are several) and starts it through 0x5A45F0 as a 0x28 one-shot whose scale field (+ 0x54) is that
  value, unchanged, with the `$(TERRAIN)` style substitutions of the target participant; the start matrix is the
  identity with the end point (the last frame's translation) as its translation. One start per landing: with several
  hits the loop starts it for the first hit only. All of it only while the EXE's effects switch (the global at
  0xDA9460) is set.
- 4779's live pictures (W216, 2026-12-01, a Heavy Bomber, DIAGNOSTIC) have stock's bursts about 1/6 of route S's at 1.0:
  this fits 0.14 (1 / 0.14 = 7.1), not the bomber member's 0.08 (12.5).
- *(Closed 2026-12-02 by 5106, section 4.1: route S now starts one entry at the identity rotation, key
  `render_units_projectile_end_one`; and the count is made: no VisEffect of the 5.4.8 install has more than one
  `ProjectileEnd` entry, 40 have one. Replaced: "Differences of route S left open by 5095: route S starts every child
  of the event where the EXE picks one, and orients the children by the flight's last frame where the EXE uses the
  identity rotation; how many of VP's projectile effects have more than one `ProjectileEnd` entry was not counted.")*

### 1.2 The arc (0x688B70)

Inputs L (launch), T (target), D (launch direction, unit). With V = (T - L) / 2 and Z = (0, 0, 1):

    w = ((D.V)(D.Z) - (V.Z)(D.D)) / ((D.D) - (D.Z)^2)     (denominator |V| when it is below 1e-4)
    Q = L + w D
    a = (Q - L) / 2,  b = (Q - T) / 2
    P0 = L - a,  P1 = L + a,  P2 = T + b,  P3 = T - b

w is the parameter of the vertical line through the chord's midpoint at its closest approach to the launch line, used
along D (the exact arithmetic of the code, 0x688D45-0x688D6C) `[C]`. With kind 1 the path starts at L heading along D
and ends at T heading from Q to T: an arc through about (L / 2 + T / 2 + Q) / 2 at the middle.

### 1.3 The path and its kinds (0x600720; position and tangent at u = 2 t, t = elapsed / T)

The four points P0..P3, two segments, i = floor(u), s = u - i (u = 2 exactly: segment 1 with s = 1). Coefficient tables
at 0xB978E8..0xB97998 `[C, the table bytes]`:

| Kind | Position | Tangent (normalised) | Start / end |
|---|---|---|---|
| 0 (0x751FC0, 0x78EC40) | clamped quadratic B-spline: segment 0 `(1-s)^2 P0 + (2s - 1.5 s^2) P1 + 0.5 s^2 P2`; segment 1 `0.5(1-s)^2 P1 + (0.5 + s - 1.5 s^2) P2 + s^2 P3` | the derivatives `(2s-2, 2-3s, s)` and `(s-1, 1-3s, 2s)` | P0 / P3; not used by the launcher (an exact u = 2 returns P2 there, a quirk) |
| 1 (0x66F520, 0x4BBBF0) | uniform quadratic B-spline, both segments `0.5(1-s)^2 P_i + (0.5 + s - s^2) P_i+1 + 0.5 s^2 P_i+2` | `(s-1, 1-2s, s)` | (P0+P1)/2 = L, (P2+P3)/2 = T |
| 2 (inline) | P0 + normalise(P3 - P0) |P3 - P0| t | normalise(P3 - P0) | P0 / P3 |

### 1.4 The flight each frame and its end

- The projectile system listens to 0x33 (handler 0x49F9D0, registered by 0x7B4170; slot pair (handler, list) at
  `0x1A0E400 + 0x10 + 8 x type` of the machine's block, the 0x34 slot at 0x1A0E5A8 checks the rule) `[C]`. It takes a
  slot of 0x100 bytes (0x469AB0), initialises it (0x7449C0: start time = now minus the last two frame times) and
  0x706200 posts **0x2B** (hand the effect from the trigger's owner key to the key (slot, its sign, + 0x48, + 0x4C)),
  copies the payload into the slot (0x5F20D0, which also stores the inverse of the effect instance's matrix at + 0xB0)
  and, for kind 2 or a cleared + 0x9C byte, posts a **0x35** record (slot, the two ids). `[C]`
- Every frame (0x7454E0, from 0x765200): elapsed = now - start; while elapsed <= T, the position and tangent at
  t = elapsed / T (1.3) give a frame whose second row is the tangent (the model's +y is the flight direction), the others
  from the tangent and the vertical; times the stored + 0xB0 matrix; posted as a **0x29** start-or-move with the slot's
  key, hash and scale: the move of `effects-formats.md` 8.1 (B2) `[C for the row of the tangent and the post; I for
  the exact cross products, which the decompile garbles]`.
- When elapsed > T (0x707840): a **0x36** record (hash, the effect, the slot, the two ids, the last matrix): read as the
  start of the `ProjectileEnd` child at the end point (1.1.1, `[C]` since 2026-12-01: one child, scale
  `ProjectileChildEffectScale`, identity rotation; was "at the end transform [I]"); and, when the + 0x5C byte is set (always, from the
  launcher), a **0x34** record (slot, the two ids): the simulation's landing `[I: its listener at 0x6EC7FC's list]`. The
  slot is marked done. No 0x2A stop is posted: the trail effect ends by its own duration `[C for the absence in
  0x707840]`.

### 1.5 What was not read (open items)

1. *(Answered 2026-11-20 by the capture of 2.4 `[L]`: a NULL `ProjectileSpeed` flies at **2.0 plots per second**;
   replaced "the server takes 2.0 [I] until a capture measures it".)* *(The other NULL columns answered 2026-12-01 by
   5095, 1.1.1 `[C]`: the record's constructor values, `ProjectileChildEffectScale` 0.14; replaced "the weapon record's
   constructor values for the other NULL columns were not read".)*
2. The exact frame rows of 0x7454E0 beyond the tangent row; how the + 0xB0 inverse interacts with the definition's
   transform (the server takes world = the definition's transform x the path frame) `[I]`.
3. *(The children's part answered 2026-12-01 by 5095, 1.1.1 `[C]`: 0x658890 starts one `ProjectileEnd` child at
   `ProjectileChildEffectScale`; replaced "0x36's handler (children's scale `ProjectileChildEffectScale` [I])".)* Where
   `HitEffect` starts (at the landing, with `HitEffectScale` [I]) is still not read.
4. The Transfer row's `speed` attribute: not used by 0x759110 (the tangent is normalised) `[C for this function]`;
   whether another reader uses it is not read.
5. `ProjectileTurnRateMin/Max`: used for the hit entry's + 0x4C (1 / TurnRateMax x speed x 64 / pi / 2, at least
   `HitRadius`), not for the path `[C]`; its meaning (a homing radius) `[I]`.
6. The effect between the Effect trigger and the Transfer (the arrow in the hand): one 0x28 start at the bone, not
   moved with the bone `[I]`.

## 2. As built (render/, `c5r::effects`, 2026-11-20)

Code: `render/include/c5r/effects/projectile.h`, `projectile_model.h`, `render/src/effects/projectile.cpp`,
`projectile_model.cpp` (a globbed module folder, `render/src/effects/CMakeLists.txt`; 4722's emitter keeps its own files).
Written from section 1 only (D83).

- **Weapon rows** (`loadProjectileWeapons`, `pickWeapon`): `ArtDefine_UnitMemberCombatWeapons` with the reader's rules
  of 1.1 item 1; the pick of the EXE (the row whose `ID` is the effect, else `PROJECTILE`, else the first of the index).
  NULL `ProjectileSpeed` takes `kNullSpeed` = 2.0 (`[L]` since 2.4; written as `[I]` first, 1.5 item 1).
- **The flight** (`arcPoints`, `evalPath`, `pathFrame`, `flightTime`): the arc of 1.2, the three kinds of 1.3 with their
  tangents and a velocity in world units per second (the derivative x 2 / T), the frame with the tangent as row 1, the
  time rule. The clamped kind is continuous at its end (P3), where the EXE's exact u = 2 returns P2 (named; the launcher
  never uses that kind).
- **The launch** (`planLaunch`): 1.1 items 3-6 (speed sources and floors, the target point for a hit, a miss, a city, a
  flying target and a dropped bomb, `TargetHeight` / `TargetGround`, the flight time, the arc or the straight path).
  The random offset uses its own generator (`FlightRandom`), not the EXE's LCG draws (0320's P3: not frame-exact).
- **The flights** (`ProjectileSet`): per frame an `EffectStart` at the path's start (once; or none when the trigger route
  of 4793 has started the effect on the bone and the flight takes its handle), then an `EffectMove` with the frame and a
  velocity; at the end the `ProjectileEnd` children (scale `ProjectileChildEffectScale`; since 5106 one entry at the
  identity rotation, `setEndAsExe`, section 4.1) and the weapon's `HitEffect` start at the end point, and **no stop** is sent (1.4: the EXE posts none); a forced end (the Architect's note 1.5 item
  4) sends `EffectStop` for every flight of the owner in the air and drops its impact.
- **Model modes** (lead-0042 #7986): `EffectOnly` (B, the product default): the VisEffect (model + trail + children) is
  the EXE's to draw, started and moved by the server's records; `ServerModel` (A, off by default, for stage B and the
  offline harness): the set also gives each live flight's model instance, which `appendProjectileDraws` turns into
  material 87 draws of the unit renderer (rigid meshes only, cb0 world rows, `units::ModelCache`; the EXE's own
  projectile shader is SimpleShader, material 71: a named difference until a capture). C (model, no trail) is not built.
- **Records to the emitter (4722, W16 #8010):** `ProjectileRecord` maps 1:1 onto `srveffects` `startEffect` / `moveEffect`
  / `stopEffect` (translation -> pos, `rotationQuaternion(world)` -> orient, velocity, `follows = true`; the children and
  the hit effect as one-shot starts with `follows = false`). The emitter stops every live effect of an owner at its
  OwnerEnd by itself, which is the forced end of the set. The server's adapter (`server/src/effects/`) is written after
  4722 reaches the team branch. W16's form stops a projectile before its impact; the EXE sends no stop at the end
  (1.4): the adapter keeps the EXE's behaviour unless the shell needs the stop (to settle with 4723's executor).
- **Dependencies of B's live run:** the shell's executor (4723 / 4793) and the root cause of 4798's spike crashes
  (4720) before any live run with records; the old-build captures per weapon class against stock come after that, on
  a grant (DIAGNOSTIC, D112).

### 2.1 Tests

`render/tests/effects/test_projectile.cpp` (globbed `render/tests/effects/CMakeLists.txt`; 20 tests): the arc (start,
end, launch direction, the worked w, a vertical launch direction), the three kinds (partition of unity, continuity at
the joint, velocity = finite difference, start / end points, clamping), the frame and its quaternion (round trip over 64
frames), the time rule with its clamps, the launch (hit within `TargetRadius` at `TargetHeight`, misses within slop +
radius, `HitRadius`, `TargetGround`, speed sources and floors, the tangent turned by the figure, a flying target, a city,
a dropped bomb and its 16-unit cap), the flights (start, moves forward with a velocity, the end's child and hit effect
without a stop, the forced end's stop and dropped impact per owner and for all, the trigger-route flight, the model
mode, handles), the weapon rows with every reader rule and `pickWeapon`, the effect's own transform; negatives for every
refusal (paths, launches, flights, tables, a missing model file through `ModelCache`) checking the outputs after the
failure. Install part (`C5R_GAME_DIR`, the pure-VP install of `render_game_dir`): 538 VisEffects loaded from 38 files
(4786's census), the archer's arrow resolved and planned as one material 87 draw of **48 vertices** (0320's count) at
the flight's matrix, all **101** VisEffects with a model resolved to their parts, an unknown and a model-less effect
refused. `render/build.py --test -R c5r_effects` (clang-cl, /W4 /WX): plain 20 of 20 passed, 0 skipped (2026-11-20
08:55 EST); `--asan --mem-cap-mb 4096` (MSVC cl /fsanitize=address): passed, 0 skipped, **0 ASan reports**, peak 258 MB
(09:01 EST) [C: these runs; `render/evidence/0042/4792/test_projectile.{plain,asan}.out.txt`].

### 2.2 Offline on 0557's recorded fights (D137)

Tool `c5r_effects_projscene` (`render/tools/effects/projscene.cpp`) on a `c5r_unitanim_combat_scene --positions` folder:
every projectile hit of the core (hits.csv) -> the striker's member -> its Transfer row (trigger id and ec) -> the Effect
row of its `refid` (the effect name and the moment it started) -> the weapon row (`pickWeapon`) -> `planLaunch` (the
striker's position at the Effect's moment from motion.csv at a stand-in height of 10 units above the flat field `[I]`:
the bone is not posed offline; the target figure's position at the launch; `TargetRadius` / `TargetHeight` / `MoveRate`
of the target's member; a city's plot centre) -> a `ProjectileSet` stepped at 1/30 s to the combat's end, then a forced
end of anything still flying. Driver `render/evidence/0042/4792/proj_scenes.py` (runs 4776's scene driver with
`--positions`, then the tool per case). Run 2026-11-20 08:51-09:00 EST, workstation, `w15-4792` after the team-branch
merge (827fc63d5 + the tool fix), Release, seed 1, the pure-VP install and 4872's database copy:
**`RESULT PASS 19/19`** (`render/evidence/0042/4792/scenes-default.csv`, the flights in `projectiles-default.csv`) [C:
this run]. Pass = both tools exit 0 and every projectile hit became a flight that landed (none at the forced end).

| Case | Recorded (s) | Core end (s) | Flights (class) | Mean flight (s) | Last landing (s) |
|---|---|---|---|---|---|
| s-n1 Trireme vs Galley | 3.01 | 3.83 | 10 (ARROW, the galley's) | 0.098 | 3.30 |
| s-n3 Trireme vs embarked Warrior | 5.87 | 5.80 | 10 (ARROW) | 0.105 | 4.89 |
| s-c1 Swordsman vs city | 2.97 | 3.60 | 1 (METAL: the thrown torch) | 0.289 | 3.23 |
| s-c2 Knight vs city | 3.50 | 5.67 | 1 (METAL: the torch) | 0.287 | 4.37 |
| s-a1 Warrior vs Archer | 8.07 | 5.37 | 2 (ARROW, the archer's answer) | 0.573 | 1.81 |
| s-k1 Swordsman vs Catapult | 6.97 | 4.37 | 1 (BOULDER) | 0.306 | 1.63 |
| s-m2 Longswordsman vs Crossbowman | 5.70 | 4.73 | 3 (ARROW) | 0.575 | 2.09 |
| the other 12 (melee only) | | | 0 | | |

Over all: ARROW 25 flights, mean 0.196 s; BOULDER 1, 0.306 s; METAL 2, 0.288 s; 28 children started
(`PROJ_ARROW_IMPACT` and the torch's and rock's impacts), no `HitEffect` (none of these weapons has one); **no landing
after the core's end** (late 0.000 s in every case). The records of each flight (start, moves along the arc rising to its
apex, the end) are in each case's `projectile_records.txt` (scratch, not committed).

**Named differences found offline:**
1. **The core's hit lands at the Transfer trigger.** `CombatWeapon::flight` is 0 in the combat tables (4775: "the
   caller's"), so the choreography counts a projectile's death or owed hit at its launch, 0.08-0.58 s before the flight
   lands here. The EXE counts it at the arrival (the 0x34 record, 1.4). *(Fixed 2026-11-20, section 2.5: the core now
   lands a placed Transfer hit after its flight; replaced "a hunk ... posted to lead-0042, not made here".)*
2. **The figures stand close in the ship cases** (n1, n3: 10-13 units between launch and target): 4776's approach moves
   the ships' figures into melee reach; the EXE keeps ranged naval figures apart (`unit-combat-server.md` 5.4 names the
   naval approach as unchecked). The flights are therefore short (0.1 s).

**A dropped bomb (0477's AI turn: Heavy Bombers on a submarine).** The core refuses air fights (4777's), so the flight is
computed from the rule alone `[I: inputs]`: the bomber's member `MoveRate` 5.4 (VP's `ART_DEF_UNIT_MEMBER_BOMBER`), bomb
speed 0.9, `IsDropped` and `TargetGround` 1, altitude 90 (`AttackAltitude`'s default, M1 of `unit-combat-server.md`):
lead = min(16, 90 x 5.4 / 0.9 = 540) = **16** units, distance sqrt(90^2 + 16^2) = 91.41, flight 91.41 / 64 / 0.9 =
**1.587 s**, inside 0477's fixed fight of 2.00 s (stock's 20.05 s is the submarine loop, `combat-choreography.md` 13).

### 2.3 Numbers handed on and what checked them (E6)

- Checked against recorded data: the arrow's 48 vertices (0320); the census 538 / 101 (0320, 4786); the 64-unit plot
  (`camera-and-picking.md`, 4776's M2 multiplier 64.0).
- **Checked against stock by the capture of 2.4 `[L]`:** the flight time rule (T = distance / 64 / speed, every flight
  to 4 decimals), the speed sources (`fMovementSpeed` 3.3 over the catapult's NULL row; NULL = 2.0), the path kind 1
  for ground targets, the arc rule of 1.2 (62 control-point sets within 1e-4 units), the flight's scale (the member's
  `Scale`).
- **Still not checked:** the 0.001 / 5 s clamps (no flight near them), the target radii and heights in use (the target
  point is not separable from the random offset in a dump), the straight path against a flying target, the dropped
  bomb's lead, the frame's side and up rows, the forced end.

### 2.4 Capture against stock (c5h-b, 2026-11-20 09:19-09:40 EST) [L]

MC-B's grant (09:17, on lead-0042's START-REQUEST #8038). Instance c5h-b (C:, old build: PE stamp
0x546CD0A8 checked before the launch, profile mods548 with CP / VP / EUI), **stock arm**: the instance's 32-bit DLL as
found (SHA-256 3c2f47da..., the batch-2 instance-aware pin `i0ship-26234371-ia`, a comparison arm older than today's
pins, COMMON 18), no proxy, no server; Combat, Projectile and Particle on as stock; frame cap 30 fps. Save: 0557's
Tiny save copy (SHA-256 b2ceb663..., as `C5H-4792-TINY_0008`, removed after), Quick Combat switched off in game (0557's
`m.py opts off`). Human turn 9. Four attacks from the Lua channel near the capital: an Archer, a Catapult and a Cannon
each on a fresh barbarian Warrior two plots away (`MISSION_RANGE_ATTACK`), and a Swordsman on a barbarian city (0557's
`case ... city`, the thrown torch). After each, one full process dump (`cli.py dump`, 2.1 GB each, on F:, outside git,
D83). Offline, read-only, the dumps were searched for the flight payloads the EXE leaves in its queue buffers and
projectile slots (the effect's name hash, then scale, flight time, the control points and the kind; 1.1 item 7, 1.4)
with scratch scripts (`scan_dump.py`, `check_arc.py` in the worker's scratch folder).

| Attack | Effect (flights found) | Speed from distance / 64 / T | Flight times (s) | Launch-target distance | Scale | Kind |
|---|---|---|---|---|---|---|
| Archer (NULL `ProjectileSpeed`) | `PROJ_ARROW_ARCHER` (12) | **2.0000** every flight | 0.660-1.002 | 84.5-128.2 | 0.14 | 1 |
| Catapult (NULL speed, effect `fMovementSpeed` 3.3) | `CATAPULT_ROCK_PROJECTILE` (2) | **3.3000** | 0.583, 0.656 | 123.2, 138.6 | 0.12 | 1 |
| Swordsman on a city (the torch) | `MELEE_TORCH_PROJECTILE` (11) | **2.0000** | 0.206-0.662 | 26.4-84.7 | 0.14 | 1 |
| Cannon | none | - | - | - | - | - |

- **The time rule and the speed sources hold exactly.** 25 flights, the speed recovered as distance / 64 / T is 2.0000 or
  3.3000 to four decimals; the archer's NULL row flies at 2.0 (1.5 item 1 answered), the catapult takes its effect's
  `fMovementSpeed` over its NULL row (1.1 item 3).
- **The arc rule holds exactly** (`check_arc.py`): from each flight's own launch and end points and its launch direction
  (P1 - P0, up to its sign), 1.2's rule rebuilds all four control points within 1e-4 world units, 62 sets over the
  three effects (the same flight is found more than once: queue buffer and slot copies). For the torch the rule's w is
  negative (its launch direction and Q point backwards), which the rule covers as written.
- **The flight's scale is the firing member's `Scale`** (0.14 archer and swordsman, 0.12 catapult in
  `ArtDefine_UnitMemberInfos`); `ProjectileSpec::scale` takes it (the server's tool now sets it).
- **The cannon fires no projectile**: its trigger file (`FX_Triggers_Cannon.ftsxml`) has no Transfer row; its shot is
  Action-timed with ignite and smoke effects on the gun and the `HitEffect` at the target [C: the file]. So weapon
  classes without a Transfer (the cannon, and the hit-scan weapons) are not 4792's flights; their impact is 4793's
  hit-effect route.
- Launch heights 37-42 above the field near the archers (z of the launch; the target ends 22-29), 20-25 for the torch.
- Not captured: pictures (nothing to see after the flight; the dumps are the measurement), a flying target, a dropped
  bomb, the forced end. The run: claim 09:19, launch 09:26, in game 09:31, attacks 09:31-09:37, stop 09:39 (newest
  autosave settled 12 s, human turn), front end restored and `provision.py verify c5h-b --quick` ok (no errors, no
  changed mutable files), claim released 09:40; no box.

### 2.5 The core counts the hit at the arrival (lead-0042 #8036 / #8037, on top of 4777)

`render/src/unitanim/combat.cpp` `Sim::flightOf` (W14's 4777 function, merged from `w14-4777` first, no second speed
field): besides 4777's cases (an aircraft's weapon, a dropped bomb, a shot at an air figure), **every Transfer hit with
both sides placed** now lands `effects::flightTime(ground distance striker -> target figure or city centre, speed)` after
its launch, speed = `CombatWeapon::speed` (`ProjectileSpeed`) or 2.0 when NULL (2.4 `[L]`), clamped 0.001-5 s. Without
positions the caller's `CombatWeapon::flight` stays (4775's rule; 4777's cases unchanged). Test
`render/tests/effects/test_core_flight.cpp` (2 tests: landings after the flight for NULL and 4.0 speeds, a Death never
before its flight; the 5 s clamp; the unplaced rule unchanged). `render/build.py --test -R
"c5r_unitanim|c5r_units|c5r_effects"`: 41 of 41 passed, 0 skipped (2026-11-20 09:58 EST); `--asan --mem-cap-mb 4096`: 41 of 41, 0 ASan reports, peak 751 MB (10:13 EST) [C: these runs].

0557's 19 fights with positions (`proj_scenes.py`, run 09:59 EST, `scenes-hit-at-arrival.csv`): **RESULT PASS 19/19**;
the 12 melee-only fights unchanged; in the 7 with flights the hits move by the flight:

| Case | Projectile hits | Flight in the core (s) | Core end before -> after (s) | Recorded (s) |
|---|---|---|---|---|
| s-n1 Trireme vs Galley | 10 | 0.027 each | 3.833 -> 3.833 | 3.01 |
| s-n3 Trireme vs embarked Warrior | 10 | 0.027 each | 5.800 -> 5.833 | 5.87 |
| s-c1 Swordsman vs city | 1 | 0.250 | 3.600 -> 3.833 | 2.97 |
| s-c2 Knight vs city | 1 | 0.250 | 5.667 -> 5.900 | 3.50 |
| s-a1 Warrior vs Archer | 2 | 0.567-0.575 | 5.367 -> 5.367 | 8.07 |
| s-k1 Swordsman vs Catapult | 1 | 0.499 | 4.367 -> 4.367 | 6.97 |
| s-m2 Longswordsman vs Crossbowman | 3 | 0.529-0.608 | 4.733 -> 4.733 | 5.70 |

Core / recorded median 1.03 (0.63-1.69), was 1.03 (0.63-1.62); core - recorded median +0.17 s (-2.70 to +2.40), was
(-2.70 to +2.17). Named: (1) the core measures the ground distance between figure roots, so the ships of n1 / n3 (10-13
world units apart in 3D in 2.2, 3.5 on the ground) fly 0.027 s; (2) the catapult (k1) flies at the NULL 2.0 in the core
where the EXE takes the effect's `fMovementSpeed` 3.3 (0.499 s against 2.2's 0.306 s): `loadCombatTables` reads
`ProjectileSpeed` only; the effect's speed is the caller's to set (4774's wiring or the combat tables with the effect
library), open; (3) the city distance is the core's 32-unit stop (4776's `city_reach`), not the torch's aim point.
*(Item (2) closed in server.exe 2026-11-20 by 4728: section 3.2, projectile speeds.)*

## 3. Wired into server.exe (ticket 4728, 2026-11-20)

W25 of team-0042 (account B), branch `w25-4728` from `epic-0042-combat-movement` with `w22-4793` (4793's routes) and
`w20-4726` (4726's adapter) merged in. Closes 4793's four open items (`effects-formats.md` 15.6): the trigger stream of
server.exe creates the effect routes, the server plans each projectile's flight with the core's target, the host gives
the trigger's bone, and the projectile effects' speeds reach the core. Marks as above; `[C]` here = checked in this
repository's code and the tests named in 3.6. Nothing of the EXE or the game's files is committed (D83): the effect
library, the .gr2 skeletons and clips and the trigger files are read from the player's install at run time.

### 3.1 What runs in server.exe

- **`TriggerStream::open`** (`server/src/effects/srv_trigger_stream.cpp`) builds, besides 4722's emitter and sinks: the
  fight geometry (`FightGeometry`, 3.2; always: it is now the emitter's positions), and, when `TriggerStreamConfig::effects`
  (default true) and the host gave its `GameFiles` and provider: the install's effect library (`loadInstallEffects`),
  `EffectNames`, 4793's `EffectRoutes` (the stream's substitutions and scripts, positions = the geometry, the trigger files
  from the runner's controller, the flight planner = the geometry's `plan`) and `AnimTriggerTap::setRoutes`. A library
  that does not load leaves the stream as 4722 built it (sounds, unresolved effect names) and `effectsWhy()` says why;
  UnitsHost logs it LOUD. The stream itself stays off by default (`render_units_triggers`, 4722).
- **UnitsHost** (`server/src/units/srv_units_scene.cpp`, one hunk in the stream's set-up, 0455's seam file): `tc.files =
  &m_env->gf`, `tc.provider = m_provider.get()`, `tc.strings = r->strings()`, and the LOUD line when `routes()` is null.
- **AnimRunner** (`server/src/units/srv_units_anim.{h,cpp}`, three one-line hunks): `strings()` (the .gr2 string
  databases for the bone poser); in `ControllerFightPlayer::start`, before the controller's `combatFigures` copies the
  members' weapons: `tap->fightArt(f, ctl, art, combatTables)`; in `advance`, W22's `fightHits` line becomes
  `tap->fightRun(f.seq, run.result(), run.motion, f.elapsed)` (which calls `fightHits` first).
- **The tap** (`srv_trigger_tap.h`): `fightArt`, `fightRun` and `afterFrame`, hooks the stream sets (unset: no call).

### 3.2 The fight geometry (`server/src/effects/srv_fight_geometry.{h,cpp}`)

- **Figures.** A figure of a running fight stands where the fight's `FightMotion` (4776, with 4726's aircraft height)
  puts it at the fight's clock `f.elapsed` (the step the drawing takes): x, y, yaw; z = max(height field at (x, y),
  water level) + its member's `ZOffset` + the motion's z [C: `placement.h`'s rule]. A figure of a fight without motion (a
  side not placed the frame before) has no figure position: the emitter takes the unit's root, as 4722 did.
- **Bones** (`render/include/c5r/effects/bone_pose.h`, `render/src/effects/bone_pose.cpp`, in `c5render`): the trigger's
  bone (ASCII case ignored; the first skeleton of the member's .gr2 that has it) posed on the figure's pose program of the
  frame, sampled as the unit module's pose step samples (`pose.cpp` `sampleWorld`: the clip's basis brought to the stock
  unit basis, world = parent x local), then placed as the palette rows place a figure: point = s Rz(yaw) p + T,
  orientation = Rz(yaw) R with R's columns normalised, in the quaternion form of 4722's `StartSpec::orient`. A blended
  program is posed with its heavier side at each blend [I], counted. The poser keeps its own `PoseModel` / `ClipCache`
  (the fighting members' only). `figureScale` = the member's `Scale` [I: the hook's intent; the EXE's scale of a trigger
  effect is the live check's].
- **The unit art** of each fight's attacker and defender: at the fight's start the controller's `UnitInput` resolved
  through the runner's `ArtSource` with the owner's `PlayerInput` from `UnitsCore::playerArt` (the controller's rule).
  The interceptor and the area members (4726's `others`) are not resolved: their triggers start at roots [I].
- **The flight planner** (`FightGeometry::plan`, an `EffectRoutes::FlightPlanner`): 4792's `planLaunch` with the core's
  target = the target the striking figure's last `FigureStep` names (`CombatResult::steps`, read as the run grows), at
  its pose now (`TargetKind::Figure`; `FlyingFigure` for an `Air` member); a city target (`target_id` -1) at the fight
  plot's centre (`Participant`); no step target yet: the other side's root, counted `planOpponent`. The weapon row by
  `pickWeapon` (the firing member, the held effect's name); the Transfer's tangent from its trigger row
  (`tangent.x/y/z`; (0, -1, 0) when not written, counted); the firing figure's yaw; `TargetRadius` / `TargetHeight` /
  `MoveRate` of the target's member (`ArtDefine_UnitMemberCombats`); the effect's `fMovementSpeed`; ground heights from
  the frame's grid. **Hit or miss is not known at the launch** (the core picks the victim at the landing, `Sim::land`):
  every flight is planned as a hit [I]. The flight's scale = the firing member's `Scale` (2.4 [L]); the children and the
  hit effect take the target plot's `$(TERRAIN)` (CITY for a city).
- **Projectile speeds** (`TriggerStream::fightArt`; 2.5 item (2)): for each member of the fight's units not seen
  before, the first of its trigger files with a Transfer row goes to 4793's `applyEffectSpeeds` on the runner's
  `CombatArtTables` before `combatFigures` copies the weapons; once per member per stream.

### 3.3 Offline: `trigger_scene --geometry` on 0557's 19 fights

`trigger_scene` (4722's tool) takes `--geometry`: the server's `FightGeometry` replaces the tool's stand-in positions
and planner (the figures on 4776's motion over the flat stand-in field, the bones on the controller's programs with the
install's .gr2, a city's centre from the record's plot); `run_trigger_scenes.py --geometry` passes it and prints a
`geometry:` line per case. A case also fails on a planner refusal, a firing member without art or weapon row, or a
model the poser cannot read. Commands (workstation, through `quietlock.py run`): `build_trigger_scene.py --out DIR
--c5render RBUILD [--asan]`, then `run_trigger_scenes.py --exe ... --game <render_game_dir> --db <4872's db copy>
--work ... --geometry --effects-csv ...`. Results: 3.6.

### 3.4 A repeated frame id is a redraw (the emitter's refusal on the product path)

W24's oldpc run (4778, `unit-combat-server.md` 14.4 on `w24-4778`, ServerUnits 1, `render_units_triggers=1`, a huge
save) logged at least 300 `the trigger stream refused frame N: frame id N not above the last (N)` per arm [L, W24].
**Cause [C, code read 2026-11-20]:** `UnitsHost` steps the controller once per frame the server draws
(`animFrame(t, cam.frameId)` in the scene's prepare), and the server draws one frame id more than once when its feed
changed before the next EXE frame (`AnimFeed::close` counts these `redraws`, `srv_units_anim.cpp`); the tap passes
`AnimFeed::lastFrameId()` to `TriggerEmitter::beginFrame`, which refused any id not above the last. Each such step's
crossed triggers **and its fights' OwnerEnds** were dropped, so a loop owned by a fight that ended in a redraw step could
keep sounding. **Fix (4728):** an id equal to the last is accepted as a redraw, its records stamped with that id
(`vp_trigger.h` R1 allows equal ids; the shell executes them at its next insertion, R2), counted `redraws`; an id below
the last (AnimFeed's "new composite") is stamped with the last id (R1: never decreasing), counted `framesBack`; only a
negative id is refused. Regression case in `server/tests/effects/test_trigger_emitter.cpp`. Not yet seen live.

### 3.5 Not verified, open

- Live: only the smoke of 3.7 (counts, no picture, no shell player of the records: 4727's).
- Hit or miss at the launch (above); the interceptor's and area members' bones; the trigger effect's scale *(2026-12-07,
  W288: stock scales a figure's trigger particle effect by the member Scale `[I, by a frame's size]`, 5.13.1 "The
  third look's causes")*.
- The bone points are checked for plausibility only (3.6: 0-19.6 world units above the figure's origin, mean distance
  0.4-17 per case), not against the drawn palette rows of the same frame; the blend rule (heavier side) is [I].
- In `trigger_scene` the core's combat tables are not given `applyEffectSpeeds` (server.exe's `fightArt` does it): the
  scene's core flies the catapult's rock at 2.0 while the planner flies it at 3.3; the impact and the core's death can
  differ by about 0.2 s there (2.5 item (2)'s numbers).
- Records: with bones a lasting effect on a moving bone sends an EffectMove each frame: 0557's 19 fights went from 355
  EffectMove (roots, W22's stand-ins) to 2,468 (3.6); the ring's budget was not re-checked against it.

### 3.6 Tests (2026-11-20, workstation, `w25-4728`) [C: these runs]

Build trees on C: (`C:/c5-64bit-work/0042/w25/build/rel`, `.../asan`), the install of `render_game_dir` (pure VP 5.4.7
as DLC) and 4872's database copy, every build and run through `quietlock.py run`, one job at a time.

| What | Result |
|---|---|
| `trigger_scene --geometry` on 0557's 19 fights (`run_trigger_scenes.py --geometry`) | **`RESULT PASS 19/19`**; EffectStart 450 (241 following), EffectMove 2,468, EffectStop 241, 0 undefined names; held 28, taken 25, expired 3; **25 flights planned by the server's planner with the core's step target, 0 refused, 2 at a city's centre**, 0 tangents missing; 25 `ProjectileEnd` children; figures posed 5,718 of 5,728 asks (10 without motion); **bones 3,278 asked, 3,278 given** (3,250 starts / moves placed by `boneTransform`), 57 models prepared, 698 blended programs posed by their heavier side, 0 bone names missing, 0 model or clip refusals |
| `trigger_scene --effects` (W22's stand-ins, unchanged) | `RESULT PASS 19/19`, W22's counts (EffectStart 450) |
| `run_effect_routes_test.py`, `run_trigger_emitter_test.py` (with the redraw regression case) | OK (0 failing) |
| `test_scene_units` (build_units_tests.py) | 69 of 69 cases passed |
| `test_unitfeed.py -k "aiturn or special_fights or controller_timeline"` (unitfeed opens the routes as UnitsHost) | 4 passed (0477's AI turn with `--trigger-log`: 2 fights, EffectStart 12, OwnerEnd 210, no position 0) |
| `unitfeed --trigger-log` on the fixture's bundles (the server's AnimRunner + TriggerStream path, D137 rule A) | aiturn (0477's AI turn): 2 fights, 12 effect triggers, 0 refused, arts 4; special (4777's special fights): 4 fights, EffectStart 153, **12 Transfers, 12 flights planned with the core's step target**, 0 refused. Figure poses 0 there: unitfeed's fights run without start positions (no placement before the fight), so no motion and no bones (the server had both live, 3.7) |
| links: `build_units_extras_tests.py`, `build_scenebundle_tests.py` (build only, no rule A run: MC #8300), `build_server.py --config release --offline` | OK (server.exe in 434 s) |

Per case the bone points lie 0.0-19.6 world units above the figure's origin (max distance 24.1; the ships' cases 0.4-1.1
mean, the foot units 11-17 mean): plausible for figures at member scale 0.12-0.14 [I].

**ASan** (MSVC `/fsanitize=address`, 16:22-16:48 EST, the code of the final head): `c5r_effects_test_effect_routes`
passed, 0 ASan reports; `trigger_scene --geometry` ASan build **`RESULT PASS 19/19`**, totals identical to the plain run
(EffectStart 450, EffectMove 2,468, bones 3,278 / 3,278, 25 plans), 0 ASan reports; `run_effect_routes_test --asan` and
`run_trigger_emitter_test --asan` OK (canary caught); `test_scene_units` ASan 69 of 69, 0 reports, peak 1,194 MB;
`test_unitfeed.py` (ASan unitfeed) 4 passed. A second plain pass on the final code: `--geometry` and `--effects` 19/19
again, routes / emitter OK, test_scene_units 69/69, unitfeed 4 passed, server.exe relinked (160 s).

### 3.7 Live smoke (c5h-b, 2026-11-20 16:00-16:18 EST) [L]

Lead-0042's grant #8496 (MC-B 15:51). Instance c5h-b (C:, old build 4390913, profile mods548), arm u1 of
W20's driver (`VP64Options.ini` ServerRenderer = 1, ServerUnits = 1, the product's config.ini) plus the extra key
`render_units_triggers=1`; layout on C: = W20's 4726 layout (x64 DLL b35ad670, proxy 9bd86094, composite 4a2ad069) with
this branch's server.exe; a copy of `C5H-3000-TINY-T0018` (turn 18), Quick Combat off; driver
`server/evidence/0042/4728/run_4728.py`. Cases from the Lua channel near the capital: an Archer and a Catapult each
shooting a barbarian Warrior two plots away, a Swordsman attacking one on the next plot (the city strike did not fire:
`CanRangeStrikeAt` false).
- **s1** (16:00-16:05, server.exe 04985c59): the three fights played (defender damage 34, 41, 92), 0 crash (the EXE's exit
  0x0F is the launcher's stop; no exe-crash record, no server dump), 0 box; the stream's counts were not in the log (the
  totals line printed only at an orderly end, which a launcher stop never reaches).
- **s2** (16:14-16:18, server.exe 0526d825 = `w25-4728` @aa7a45480, with the `units trigger 1s` line): the same fights;
  the last line `fights=3 ss=601 es=144 em=1229 est=112 oe=320 redraws=2 back=0 routes=1 planned=11 bones=1115/1115`:
  the routes open in server.exe, **11 projectile flights planned by the server with the core's target**, every bone asked
  given, 2 redraw frames accepted and **0 "refused frame" lines** (3.4); 0 crash, 0 box. Restore by hash ok and
  `provision.py verify` 0 after each launch; claim 15:57, release 16:20.
- Not checked live: what the shell draws from the records (4727's player is not in this layout), the planner's flight
  times against stock's, a city volley.

## 4. ProjectileEnd children at the EXE's scale (ticket 5095, W221, branch `task-5095-projectile-child-scale`, 2026-12-01)

Found by 4779's live acceptance (W216, 2026-12-01, DIAGNOSTIC pictures outside git): with ServerUnits = 1 a Heavy
Bomber's impact was one burst about 750 px across at a 2554 px client width where stock drew bursts of about 120 px.
Cause: `loadProjectileWeapons` read a NULL `ProjectileChildEffectScale` as 1.0 and `FightGeometry::plan()` passed it on,
so every dropped bomb's `ProjectileEnd` child (`ART_DEF_VEFFECT_TANK_IMPACT_DIRT`) started at 1.0, 12.5 x the bomber
member's 0.08. The EXE's rule is 1.1.1 `[C]`: 0.14, once per landing, unchanged.

**As built** `[C, code]`: `c5r::effects::childScaleOf(weapon, exe_null)` (`render/include/c5r/effects/projectile.h`): a
NULL column gives `kChildScaleFloor` 0.14 when `exe_null`, else the weapon's `child_scale` as read (a written value keeps
the reader's rules; the loader itself is unchanged, NULL still 1.0 in `ProjectileWeapon::child_scale`). Used by
`FightGeometry::plan()` (`srv_fight_geometry.cpp`) and trigger_scene's stand-in planner. The switch (D255):
`RouteParams::projectileChildScale` (`srv_effect_routes.h`) -> `FightGeometry::setProjectileChildScale`
(`srv_trigger_stream.cpp`), from `UnitsOptions::triggerProjectileChildScale` (`srv_units_scene.h/.cpp`), host key
**`render_units_projectile_child_scale`** (`srv_render_host.cpp`; default 1, 0 = the rule before 5095; written into every
bundle's `render_config`; sceneshot and unitfeed take the default: the children are the EXE's effects, no bundle pixel
depends on it). trigger_scene: `--no-projectile-child-scale`, or the environment variable `C5_TRIGGER_SCENE_NO_5095=1`.

**Offline** `[L, workstation, 2026-12-01 12:47-12:56 EST]`: `server/tests/effects/run_child_scale_scenes.py` (cases b1
bomber, r1 artillery, f1 field gun, c1 catapult, k1 cannon, q1 rocket artillery, n2 dreadnought, a1 archer, g1 Gatling;
seed 1, `--ranged --geometry`; script `server/evidence/5095/allb5095.sh` phases t and c), trigger_scene built from main
3eb7cad74 and from the branch (6fdf268d2), the render_game_dir install, a units.db copy:
- main: b1's 12 `TANK_IMPACT_DIRT` starts at scale 1: RESULT FAIL 0/1 (the failing case; `--expect-fail` PASS).
- the branch: RESULT PASS 9/9; against main only landing one-shots move, each from 1 to 0.14: b1 12 x
  `TANK_IMPACT_DIRT`, c1 2 x `CATAPULT_ROCK_IMPACT_DIRT`, q1 2 x `TANK_IMPACT_DIRT`, a1 4 x `PROJ_ARROW_IMPACT`; r1, f1,
  k1, n2 and g1 have no landing one-shot on trigger_scene's flat field (nothing to move); the weapons' `HitEffect` starts
  (e.g. b1's 12 x `FIGHTER_MACHINE_GUN_HIT_DIRT` at the member's 0.08) are unchanged.
- the branch with the key off (`--off`) against main: `trigger_scene:` line and `triggers.log` byte-identical, 9/9.
- the whole logs, not only the pins: `server/evidence/5095/diff_landing.py <main work> <branch work>` finds every
  differing line is such a move (a1 4, b1 12, c1 2, q1 2; RESULT PASS).
- every trigger_scene runner (`server/evidence/5095/runners_5095.sh`: trigger, city, names, ready, phase, charge, reform,
  turn, defend, walk_home, end, entry, type2, gun_strike; A main, B branch, C branch with `C5_TRIGGER_SCENE_NO_5095=1`;
  12:55-13:48): all PASS on every side; A-C 0 files differ for all fourteen; A-B 0 files differ except `names` (8 logs,
  each one landing one-shot 1 -> 0.14, diff_landing PASS).
- suites and builders (allb5095.sh phases 2 and x, 12:52-14:04): render ctest 111/111 (`c5r_effects_test_projectile` with
  the `childScaleOf` checks), `test_scene_units` 115/115, units extras 14/14, unitfeed build and 25 tests, units fights,
  effect routes, trigger emitter and walk effects tests OK; links OK: farm fields, forest, fow, overlay scene, scene
  shadow, render tests, scene bundle tests, sceneshot `--smoke`, and `server/build_server.py` (the live layout).
- rule A (14:04-15:39, on 080cc8499 with origin/main merged; MC-B's grant): `server/tests/render/run_all.py --only
  render-host --only scenebundle-programs --only scenebundle-py --only offline-equals-live`: 4 suites PASS (313, 5, 42,
  18; 0 failed, 0 skipped).

**Live air pair** `[L, DIAGNOSTIC pictures outside git, 2026-12-01 13:08-13:26 EST]` (MC-B's grant #26108): driver
`server/evidence/5095/run_5095.py` through `live_5095.sh` / `chain_5095.sh` (W216's 4779 b7 kit; the air case alone: a
human Bomber from the capital on a barbarian Infantry, Tiny save `C5H-3000-TINY-T0018` copy, Quick Combat off, the option
set of beta 6's descriptor), layout from `build_5095.sh` (server.exe 8910a56e built `--unlocked --offline` from the D293
fork tree at 1b87dd185, VP 5.4.8; purity test skipped on that unlocked source; x64 DLL b84aa3e9, proxy d8a01242,
composite f1dcf597; branch head 7e452960a), both instances build 4390913 (stamp 0x546CD0A8 checked), each run ended with
the instance's DLL by hash (3c2f47da = start), restore by SHA-256 and provision verify 0.
- C5P (c5h-a, route S with 5095, ServerUnits 1): verdict pass, 0 problems; the impact is several bursts on and just
  above the defender's figures, the largest smoke cloud about 180 px across at the 2554 px client width (by eye on
  `air_burst_004`).
- C5U (c5h-b, stock, ServerUnits 0, the same case and order): verdict pass; 2-3 bursts of about 140-160 px
  (`air_burst_005`, `010`, `012`).
- Before 5095 (W216's B7P, 4779): one cloud about 750 px across, over the city banner. Route S's bursts are now of
  stock's size; they come closer together in time than stock's (route S's in burst frames 003-007, stock's in 005-012,
  frames 0.5 s apart), which is the fight's timing (4779's known shorter air fight), not the scale `[I]`.

*(Closed 2026-12-02 by 5106, section 4.1. Replaced: "Open after 5095: route S starts every entry of a `ProjectileEnd`
event where the EXE starts one at random, and orients the children by the flight's last frame where the EXE uses the
identity rotation.")*

### 4.1 One ProjectileEnd entry at the identity rotation (ticket 5106, impl-5106, 2026-12-02)

The EXE's rule is 1.1.1 `[C, 5095's read]`: per landing 0x4BE9D0 picks **one** entry of the projectile effect's
`ProjectileEnd` event (at random when there are several) and starts it with the identity rotation and the end point as
its translation. Route S before 5106 started every entry (`EffectNames::children`) at the flight's last frame
(`pathFrame` at the end: row 1 the tangent), so each landing's child was tilted along the flight, and an event with
several entries started all of them.

**Census** `[C, 2026-12-02, server/evidence/5106/census_end.py]`: the definition file `civ5artdefines_viseffects.xml` of
`Resource/Common/EffectData.fpk` (fpkscan extract into scratch) and the 10 loose `Civ5ArtDefines_VisEffects*.xml` under
`Assets/` of the render_game_dir install (5.4.8 with Vibrant Textures; no `MODS` folder of VP carries a VisEffects
file): 538 VisEffects, **498 with no `ProjectileEnd` entry, 40 with one, none with more**. So on VP's own art the pick
never has a choice and only the rotation changes what the player sees; the pick serves art with several entries (a mod).
This answers 1.1.1's "how many of VP's projectile effects have more than one entry was not counted" (0, matching 0320's
40 effects with children in `effects-formats.md` 1).

**As built** `[C, code]`: `c5r::effects::ProjectileSet::setEndAsExe(bool)` (`render/include/c5r/effects/projectile.h`,
`render/src/effects/projectile.cpp`): on, a landing sends one `ChildStart` (the entry picked by the set's own generator
`FlightRandom` seeded 0x5106 when there are several, uniform, not the EXE's draws: not frame-exact, as 0320's P3 for the
flight's offset; a one-entry event takes its entry with no draw), at `M4()` with the end point in row 3, scale
`child_scale` as before; counters `child_picks` / `children_left`. Off (the library's default, so projscene and the
render tests stay as they were): the rule before 5106. The weapon's `HitEffect` keeps the last frame either way (where
the EXE starts it was not read, 1.5 item 3). The switch (D255): `RouteParams::projectileEndOne`
(`server/src/effects/srv_effect_routes.h`; the `EffectRoutes` constructor sets its ProjectileSet, so it covers a unit's
flights and a city volley's), from `UnitsOptions::triggerProjectileEndOne` (`srv_units_scene.h/.cpp`), host key
**`render_units_projectile_end_one`** (`srv_render_host.cpp`; default 1, 0 = the rule before 5106; written into every
bundle's `render_config`; sceneshot and unitfeed take the default: the children are the EXE's effects, no bundle pixel
depends on it). trigger_scene: `--no-projectile-end-one`, or the environment variable `C5_TRIGGER_SCENE_NO_5106=1`.
`server/tests/render/test_render_host.py` refuses `2` and `on` for this key and for 5095's
`render_units_projectile_child_scale` (5095's gap 2).

**Offline** `[L, workstation, 2026-12-02 19:05-19:08 EST, repeated 2026-12-03 00:33-00:35 with the same counts]`:
`server/tests/effects/run_end_one_scenes.py` (5095's nine cases, seed 1, `--ranged --geometry`; script
`server/evidence/5106/allb5106.sh` phase c), trigger_scene built from the branch base (first fe890afc6, then
origin/main 79b497f0c, each a `git archive` copy) and from the branch (b89dad3f8, then 9480a0583 with that main
merged), the render_game_dir install, a units.db copy (sha256 27fc81c6...):
- the base: RESULT FAIL 5/9, the failing case: every pinned child off the identity (b1 12 x `TANK_IMPACT_DIRT`, c1 2 x
  `CATAPULT_ROCK_IMPACT_DIRT`, q1 2 x `TANK_IMPACT_DIRT`, a1 4 x `PROJ_ARROW_IMPACT`); its `--expect-fail` arm PASS 9/9.
- the branch against the base: RESULT PASS 9/9; every landing child at orient (0,0,0,1) at the base start's position and
  scale (moved 12 / 2 / 2 / 4, dropped 0: no event has two entries); the hit effects (b1's 12 x
  `FIGHTER_MACHINE_GUN_HIT_DIRT` at 0.08) unchanged; r1, f1, k1, n2 and g1 have no landing one-shot on the flat field.
- the branch with `--off` against the base: `trigger_scene:` line and `triggers.log` byte-identical, 9/9; its
  `--expect-fail` arm PASS 9/9.
- the pick itself (several entries) is checked only by `render/tests/effects/test_projectile.cpp`
  (`end_as_exe_starts_one_child_at_the_identity_rotation`: one of three, identity, end point, the hit at the last frame,
  counters, deterministic per fresh set and after `clear()`, all three entries taken over 60 landings), since the
  install has no such event.
- the whole logs, not only the pins: `server/evidence/5106/diff_orient.py <base dir> <branch dir>` finds every differing
  line is a landing one-shot whose only change is `orient=` to 0,0,0,1 (the four pinned cases: 20 lines; RESULT PASS).
- every trigger_scene runner (`server/evidence/5106/runners_5106.sh`: trigger, city, names, ready, phase, charge, reform,
  turn, defend, walk_home, end, entry, type2, gun_strike; A base, B branch, C branch with `C5_TRIGGER_SCENE_NO_5106=1`;
  2026-12-03 00:35-01:06): all 42 runs rc 0 and PASS; A-C 0 files differ for all fourteen; A-B 0 files differ except
  `names` (10 logs: 32 landing one-shots turned to the identity, diff_orient PASS; its city volley cases ca0-ca3 and
  cs1/cs3 included, so the city volley's children take the rule too).
- suites and builders (allb5106.sh phases 2, x, asan, srv; 2026-12-03 00:26-01:45): render ctest 113/113 (the new
  `end_as_exe_starts_one_child_at_the_identity_rotation` in `c5r_effects_test_projectile`, 21 tests there) and the
  projectile test under ASan (0 reports), `test_scene_units` 125/125, units extras 14/14, unitfeed build and 25 tests,
  units fights, effect routes, trigger emitter and walk effects tests OK; links OK: farm fields, forest, fow, overlay
  scene, scene shadow, render tests, scene bundle tests, sceneshot `--smoke`, and `server/build_server.py` release
  `--no-proxy` on the lock d351d20b3's source copy with its release deps (one link, `build_server: OK in 119 s`).
- rule A (2026-12-03 01:47-02:34, alone, MC-B #28404): `server/tests/render/run_all.py --only render-host --only
  scenebundle-programs --only scenebundle-py --only offline-equals-live` on 4b9f31504: 4 suites PASS (317 with the four new
  bad-value rows, 5, 42, 18; 0 failed, 0 skipped).

## 5. The particle tap and the emitter-parameter fit: design and split (ticket 4788a, 2026-12-05)

Ticket 4788 (epic 0042, route S stage B, the Architect's note 2.2), first part 4788a: the offline design and the split.
Worker W252 of epic 0042 (account B), branch `task-4788-particle-tap` from main fa8029b28, 2026-12-05 22:37-23:4x EST. No
live game, no product code, no read of the EXE. Inputs: the shell compositor's code on main (`shell/composite/`,
`shell/common/`), 4870's program tally (`render/evidence/0561/4870/programs.csv`, `pairs.csv`), 2903's material table
(`evidence/2900/2903/material_table.txt`), sections 8.1, 15.7 and 16 of `effects-formats.md`, and the 83 RenderDoc
exports of tasks 3907 and 3910 (`F:/c5-64bit-work/0301/{3907,3910}/exports/`, captured 2026-11-15 on old-build test
instances with the EXE drawing the whole picture, Particle on), read by a scratch script
(`C:/c5-64bit-work/0042/w252/fork_draws.py`, outside git: game data, D83). Marks: `[C]` read in those files or in the
code named; `[I]` this design's reading or choice. Nothing of build 26577625 was read (D202). "This file" was meant to be
new by the brief; it already held 4792's sections, so the design is this section 5.

### 5.1 P2': Fork's quads as the compositor can see them

**What a Fork draw is** `[C, the 83 exports, 2026-11-15 captures, read 2026-12-05]`:

- 79 of 83 exports carry Fork draws, 18 per frame at the median (0 to 42), 1,346 in all: 1,342 bind the shared Fork
  vertex shader (SHA-256 prefix `ec8fba0f`, materials 45-48) with the ForkDefaultShader pass-0 pixel shader (`70ed01e8`);
  4 bind the FakeVolume pair (`121efb79`, `b82dfd25`, material 49 pass 0). No Glow, Brightness or Mask draw and no pass-1
  draw occurs in these scenes. They lie between 57 % and 98 % of the frame's draw list, into the scene target with its
  depth view (4870's pairs: target 2419, depth 2429). The exports' `sha256` of a shader file is the SHA-256 of the DXBC
  container, the digest the compositor's tables use (`ec8fba0f66e4...` in full).
- Every one is `DrawIndexedInstanced`, InstanceCount 1, triangle list. All read **one** dynamic index buffer (R16,
  196,608 bytes: 98,304 indices, 16,384 quads) and **one** dynamic vertex buffer at slot 0 (4,456,384 bytes, stride 68),
  each draw a consecutive index range with BaseVertex 0. Index counts are multiples of 6 (one quad per particle): 6 in
  507 draws, 12 in 149, 42 in 127, 72 in 122, up to 78 and more.
- **The 68-byte vertex** (the input layout as RenderDoc recorded it): `POSITION` float3 at 0, `COLOR` 0 and 1 RGBA8 at 12
  and 16, `TEXCOORD0` float2 at 20, `TANGENT` float4 at 28, `BINORMAL` float3 at 44, `NORMAL` float3 at 56.
- **The quad is expanded on the GPU, not on the CPU.** Decoded on four particles of one export: the four vertices of a
  quad carry the same `POSITION` (the particle's centre in world units, z up), the same two colours (there white with
  alpha 0x14-0x26, and opaque white), `TEXCOORD0` = the four corners (0,0), (0,1), (1,0), (1,1), `BINORMAL` = a corner
  direction (+-0.707, +-0.707, 0), `NORMAL` = (0, 0, 1), and `TANGENT` = (s, 1.571, a, 1.0) with s from 23 to 28 and a
  from -259 to +115 differing per particle. `[I]`: s is the size in world units, a the rotation in degrees, 1.571 a
  constant pi/2 of the facing rule, `NORMAL` the facing axis, `COLOR1` a second colour (glow or tint), the texture frame
  the UV rectangle the corners carry (whole texture here). So **the vertex buffer is the particle state itself**: centre,
  size, rotation, colours and texture frame per particle per frame, which is exactly what note 2.2 wants recorded.
- VS and PS both bind one dynamic 128-byte constant buffer at slot 1: rows 0-3 a view matrix (pitched 45 degrees in
  that export), rows 4-7 a perspective projection `[C for the values, I for the reading]`. PS t0 is the particle
  texture (BC3 or BC1, 32 to 256 pixels, mostly 128), t1 an 8 x 8 RGBA texture in 1,342 draws (`AuxSampler0`; `[I]` a
  default), a 256 x 4 BC3 or a 128 BC1 in two; samplers linear, wrap.
- Output state: blend on, colour SRC_ALPHA / INV_SRC_ALPHA in 765 draws, ONE / ONE in 365, SRC_ALPHA / ONE in 216, alpha
  ONE / ZERO in all; depth test LESS_EQUAL **without depth write** in all 1,346; no culling.
- RenderDoc flags both buffers "not written in the captured frame" `[C for the flag; I: the particle job writes them
  before the frame boundary RenderDoc uses, or through a path it does not count]`. The tap below does not depend on it.

So **P2' holds** `[C, capture]`: Fork's particles reach Direct3D as a CPU-written dynamic vertex buffer that the
compositor can read, recognisable by the two Fork vertex shaders and their pixel shaders. (Replaces the `[I]` of the
note's premise P2' and of `effects-formats.md` 10 P2, "CPU-built quads"; the CPU builds the particle states, the vertex
shader the quads.) For 4790 it means that the server can feed the EXE's own Fork programs, read from the install at
run time, the same 68-byte stream and cb1 `[I]`.

**What the compositor does with a Fork draw today** `[C, code on main fa8029b28]`: every Draw entry, `VSSetShader`,
`PSSetShader`, `Map`/`Unmap`, the copies and `Finish`/`ExecuteCommandList` are hooked (`vtable_index.c`, bodies in
`unit_filter.cpp`). A Fork draw reaches `UnitFilter_DrawII`, its bound shaders carry no mark, so it is counted and passed
at once: nothing recognises it and nothing copies its buffers. The marks come from path 1 (digests at
`CreateVertexShader`/`CreatePixelShader`, which never sees the EXE's own shaders: they exist before the composite loads)
or from path 2 (each program's object read from the EXE's renderer through its create site: the push of its blob, the
create call, the 16-bit handle store; three rows per program in `exebuild/symbols/shell.tsv`). The Fork programs have no
digest in any table and no row.

**What the tap adds** `[I, the design]`:

1. **Recognition.** A third program group beside the units' 12 and the models' 10 in `unit_filter.cpp`: the 12 Fork
   programs (2 VS: the shared one of sets 45-48 and FakeVolume's; 10 PS: two passes of each set, 2903's table), digests
   in a new `shell/common/fork_programs.h` (SHA-256 only, D83: four from the exports' shader files, eight hashed from the
   old build's blobs at the VAs of 2902's index), create sites from `render/src/shaders/create_sites_table.inc` as 4874
   found the models' (`render/evidence/0561/4874/p5_sites.txt`). Path 2 runs for the group only while the key is on,
   all or nothing; a refusal turns off the tap alone, never the unit or model filter.
2. **Route G: a GPU copy at the draw.** At a draw whose bound PS is a Fork program and VS its pair: `IAGetVertexBuffers`,
   `IAGetIndexBuffer`, `VSGetConstantBuffers(1)`, `PSGetShaderResources(0, 2)`, `OMGetBlendState` (each reference
   released), then three `CopySubresourceRegion` on the same context into the tap's own STAGING ring (three frames deep,
   each sized at first use to the buffers): the draw's index range, its vertex range (the quads' range with one quad
   more on each side) and cb1. *(Corrected 2026-12-06, 4788 a3 J1, 5.10: a frame's quad run can begin 2 vertices after
   startIndex / 6 * 4, so the range is padded and a reader finds each quad from its indices; replaced "min to max index
   of the range; Fork's quads are consecutive". Extended 2026-12-06, J2, 5.10.2: it can also begin 4 vertices (one whole
   quad) late, a second class; the one-quad padding covers both; was "2 vertices" only.)* The draw itself is always passed unchanged. The record per draw: frame,
   immediate or deferred, its place in the frame, the draw's arguments, stride and offsets, the ranges in the staging,
   the program indices (set and pass), the blend (source, destination), the identity of t0 and t1 (the model tap's
   `VPModelTextureHash` from its creation hook where the texture has one, else the view's size and format) and the QPC.
   Deferred contexts: records go with their command list at `FinishCommandList` and take their place at
   `ExecuteCommandList`, as the model tap's do. At the Present: `Map(READ)` of the staging two frames back (no stall),
   the frame image published into a ring section `Local\VPShellParticleTap.<pid>` (control block and slots, the model
   tap's seqlock protocol of `shell_model_tap.h`), with the camera block's `presentCount` and the Present's QPC.
   Why not the model tap's Unmap copy: route G is exact by construction (the GPU copies the bytes the draw reads, in
   command order) whatever context or frame Fork writes in, and needs no interest table and no reads of write-combined
   memory (`frame-cost-exe-side.md` 1.6). The Unmap copy is the fallback if a driver refuses a copy on a deferred
   context (4788a's tests and a2 decide).
3. **Off costs nothing.** Key `particle_tap` in `shell_composite.ini` `[composite]` (or `VPSHELL_PARTICLE_TAP`), default
   0, TEST ONLY and logged when on (D255: a key, default off). Off: no Fork path 2, no mark, no staging, no section, so a
   Fork draw takes exactly today's path (unmarked, passed at once) and every other draw is untouched. Proof in 4788a: the
   unit and model filter suites unchanged, and a case in the stand-in host where the key off gives the same counters as
   main and no section.

### 5.2 One emitter alone: what the driver can start

- **Stage A's entry on main** is the shell's effect player (`effects-formats.md` 15.7, `proxy/src/proxy_effect_player.*`,
  TEST ONLY `VP64_TEST_EFFECT_PLAYER=1`), which posts the records 4798 found (8.1: 0x29 lasting, 0x28 one-shot, 0x2A
  stop) through the EXE's own allocators. A driver plays the server's part of the `.Trig` section, as
  `proxy/evidence/0042/4727/run_4727.py` does; 4798's spike proxy was never merged.
- **It starts a VisEffect, not an emitter**: one start brings every emitter of the VisEffect's `.psb` files and its
  models. So "alone" means one VisEffect at a time, at a known matrix and scale, in a view with no other Fork draw: the
  exports show Fork draws in 79 of 83 ordinary scenes, so the camera stands over open sea far from cities and each start
  is preceded by frames with zero Fork draws. Inside one VisEffect the emitters are told apart by t0's identity, the
  shader set, the blend and the draw order `[I: whether Fork makes one draw per emitter or several, as the four
  neighbouring draws of 1, 1 and 2 particles in the decoded export suggest, is a2's first question, on a .psb with one
  emitter]`.
- **Coverage**: an emitter can be drawn only if a VisEffect reaches its `.psb` (232 of the 360 distinct `.psb` names, which
  are 253 of the 384 archive entries; corrected 2026-12-06 by 4788 a0 (5.8), was "232 of the 384 files", which mixed the
  two units). a0 counts their emitters and builds the cover set of VisEffects (each reached `.psb` once, particle-only
  VisEffects and one-emitter files first, `$(TERRAIN)` resolved to an existing variant by 4786's library). The other files'
  emitters get field meanings from 4788b's table only; nothing in the game draws them.
- Each start: a lasting 0x29 at scale 1.0 (the definition's own size), recorded until 2 s without its draws or 12 s,
  then the stop and 5 s of die-out (which also answers 8.1's open "the stop's look"); a subset again at scale 0.1 (how
  the scale applies) and as a one-shot 0x28 (the duration's end); every start twice, for stock's spread (note 2.5).

### 5.3 The split

| Part | Steps | Hours `[I]` |
|---|---|---|
| **4788a the tap** | a0 offline: the 12 Fork programs' digests and create sites, 36 rows in `shell.tsv`, `gen_table` on both builds (the carry to 26577625 generated locally, never committed); the census of reachable emitters and the cover set (4786's and 4787's readers) | 2-3 |
| | a1 code: `fork_programs.h`, `shell_particle_tap.h`, `particle_tap.{h,cpp}` (route G, ring, stats line), the hunks of 5.6; failing-first tests in the stand-in host (a Fork-like draw from a dynamic buffer on the immediate and on a deferred context: the record equals the bytes written; key off = no mark and no section; the refusal turns off the tap alone), ASan `/WX` first, then plain; the unit and model filter suites unchanged | 8-12 |
| | a2 live P2' check: one launch, a baseline view, then three known VisEffects (a one-emitter `.psb`, a multi-emitter one, a FakeVolume one); answers which frame Fork writes, immediate or deferred, one draw per emitter or more, the copy accepted on deferred contexts | 2-3 |
| | a3 the sweep: `run_4788.py` (the driver of 5.2, resume index) and the recorder (reads the section, writes one file per start on F:), then the run | 3-5 |
| | **4788a total** | **15-23** |
| **4788b the fit** | b1 static read of Fork's `.psb` loader and of where each emitter field goes in the running emitter (old build, behaviour only, 5.5) | 5-9 |
| | b2 the fit offline: particle tracks from the recordings (birth, death, velocity, acceleration, size, colour, alpha, rotation and frame over life), per-emitter features, the field-to-feature match across the recorded emitters | 6-10 |
| | b3 the field table in this knowledge base, `c5models::psb` decoding typed parameters beside the raw bytes, tests | 4-7 |
| | **4788b total** | **15-26** |

Together 30-49 h, against the ticket's 16-32 h: the tap is a compositor feature of its own (recognition, staging,
deferred lists, a section, tests), which the old estimate did not carry. a2 is a gate: if a Fork draw cannot be copied
or attributed, a3 waits for a changed design.

**What 4789 (and 4790) need from 4788b**: (1) the field table per block layout (offset in the emitter block, type,
unit, meaning, curve or key format, mark); (2) `c5models::psb` giving typed `EmitterParams` with the raw bytes kept;
(3) the rules the fit established: emission (rate, bursts, spawn shape), life, initial velocity and its spread, forces,
size, colour, alpha and rotation over life and their interpolation, texture frames (sheet grid, rate), the facing mode
(`NORMAL`, `BINORMAL`, `TANGENT`.y), how the record's scale and matrix apply, and the time step rule; (4) the recordings
on F: and the per-emitter statistics of note 2.5 (particle count over time, bounding box, mean colour, coverage) with
stock's spread from the repeats, as 4789's oracle, computed from the records rather than from pixels; (5) the 68-byte
vertex and the cb1 layout of 5.1 as 4790's drawing contract.

### 5.4 Live needs (4788a, a2 and a3)

- **Instance** c5h-a (old build 4390913, test copy, workstation), where the effect player drew live (15.7.8) and path 2
  resolves today; nothing of 26577625 is needed for a recording. **Save**: a copy of `C5H-3000-TINY-T0018` (turn 18)
  under the ticket's own name `C5H-4788-TINY_0018`, as 4727's driver makes; the auto-only snapshot before the first
  game and its restore after (the saves rule).
- **Arm**: 4727's h5 (Particle on, Combat and Projectile off, the EXE's FOW off) with `ServerUnits = 0` so that no server
  owns `.Trig` `[I: the driver checks magic 0 and refuses otherwise, as run_4727.py does]`, `VP64_TEST_EFFECT_PLAYER=1`,
  `particle_tap=1`. The camera at a fixed zoom over open sea, the effect at the screen's centre on a visible plot.
- **Driver** `run_4788.py` on run_4727.py's prep, arm, run and restore; vp64helper calls, if any, with `--config`,
  `--options` and `--vp64-options` explicitly.
- **Time**: a2 one launch, about 40 min with prep and restore. a3 about 2-2.5 h of game time (cover set about 230 starts
  at about 8 s, twice, plus the subsets), as 3-4 launches of about 40 min with a resume index.
- **Functional, not timed**: every frame carries its QPC and `presentCount`, so the fit uses the measured step; no quiet
  slot is needed, but nothing heavy of 4788 runs beside a rule A or a live arm; each launch has its own START-REQUEST to
  MC-B on desk 0136.

### 5.5 Legal (D83, D202, D228)

- The tap reads: `Get*` calls and copies into the composite's own staging on the EXE's contexts, and path 2's reads of
  the EXE's data. No byte of the EXE's code or data is written (D228); the player's records are data on the EXE's queue
  through its own allocators (15.7, approved means).
- Recordings are game data at run time: written on F: under the ticket's folder only, never in git; git gets counts,
  statistics and scripts. The Fork programs enter code as SHA-256 digests only (no bytecode, reflection dump or
  disassembly).
- The loader read (4788b): the old build's analysis copy (4390913), read only; listings and decompiler text stay in
  scratch outside git and are removed at the hand-back; the knowledge base gets each field's role in our own words
  (offset in the emitter block, type, unit, meaning), as 0320 described the chain layout; EXE addresses only of the old
  build, none of 26577625 (D202). No `psb-editor` (#7576 R4); reading it needs the owner's decision in the form of D34
  (note 2.2), and only if the fit stalls.
- The 36 build-table rows hold old-build VAs, as the units' and models' rows do; the carried table is local.

### 5.6 Touches of 4788a (for MC-B and the MC; nothing written in `shell/composite/` before the answer)

- New: `shell/composite/particle_tap.h`, `shell/composite/particle_tap.cpp`, `shell/common/shell_particle_tap.h` (the
  section layout, x86 writer and x64 or Python reader), `shell/common/fork_programs.h` (digests), `shell/tests/
  test_particle_tap.py`, `proxy/evidence/0042/4788/` (driver and recorder), `render/evidence/0042/4788/` (census, counts).
- Changed: `shell/composite/unit_filter.cpp` (the Fork group in the program tables and path 2 behind the key; the Fork
  draw's call into the tap; the list hooks forwarded; the test-table key's indices), `shell/composite/unit_filter.h` (the
  env's `particleTap`), `shell/composite/shell_composite.cpp` (the key, the Present call, the stats tick, the close),
  `shell/composite/shell_composite.ini` (the key, default 0, TEST ONLY), `shell/build.cmd` (one source file),
  `shell/tests/unit_filter_host.cpp` (a Fork-like program pair and draw for the stand-in host),
  `exebuild/symbols/shell.tsv` (36 rows), this file and the README row.
- **Overlap with open tickets** (queue read 2026-12-05 23:0x): **5234** (fork #52, claimed, impl-5234v4 active) names
  `shell/composite/unit_filter.cpp`, `shell/tests/unit_filter_host.cpp` and `shell/tests/test_model_filter.py`; 4788a's
  hunks lie in other regions (the program tables, path 2, the draw's slow path) but must wait for 5234's merge or be
  agreed on its thread. Epic 0042 names `shell/common/vp_trigger.h`, which 4788a does not change. No other open ticket
  names a file above.

### 5.7 Not verified, open

- Every `[I]` above and every hour. Which frame and which context write the Fork buffers; whether Fork culls emitters
  out of view or thins particles with distance (one fixed camera for all starts); one draw per emitter or several; that
  every driver accepts the copies on a deferred context; whether the composite is loaded with `ServerRenderer = 0` (the
  arm keeps `ServerRenderer = 1`); the meaning of `TANGENT`.y, `COLOR1`, `NORMAL` and `AuxSampler0`; the moment of the
  start against the first recorded frame (one frame of uncertainty, read from the first particles' ages).
- 4791 (model effects) is not served by this tap: its FX draws are not Fork programs; its open R1 items need its own
  capture.

### 5.8 4788 a0 and a1 as built (W256, account B, branch `task-4788-particle-tap`, 2026-12-06)

Offline only: no game launch (MC-B #31982). Nothing of build 26577625 is written here (D202).

**a0, the Fork programs** `[C, 2026-12-06 00:3x EST, render/evidence/0042/4788/fork_sites.py on the old build's golden EXE
(PE stamp 0x546CD0A8), render/src/shaders/create_sites_table.inc and 2903's llvm-objdump listing]`. The twelve programs
of materials 45-49 (2903's material table) are, by digest prefix: VS `ec8fba0f` (45-48, both passes), VS `121efb79` (49,
both passes), PS `70ed01e8` / `cb0568e5` (45 pass 0 / 1), `882ced9f` / `7e0f7c34` (46), `74bba6fd` / `668a37ef` (47),
`8bd9a0b1` / `aead7544` (48), `b82dfd25` / `e1475ac2` (49). Each blob has exactly one create site among the 1,417, all in
the 5_0 set of the shader init, of the units' and models' form: push of the blob, `E8` to the renderer's create function at
push + 0x0B, the 16-bit handle store `66 A3` at push + 0x20 (VS `ec8fba0f` 0x25, PS `e1475ac2` 0x22). No other create
site of any set holds a blob with one of these digests. The four the 3907 exports drew equal the exports' shader files
(the other eight are hashed from the blobs). Digests (and the ten pairs) in `shell/common/fork_programs.h`; the 36 rows
(blob, push, handle) in `exebuild/symbols/shell.tsv`, old-build VAs only. `gen_table.py` (runbook 1.14) into a local
table folder: `--identity` on 4390913 and the carry to 26577625 both complete, patterns 312 of 312 OK on each (the twelve
new site patterns included), symbols 498 of 498, unresolved 0 (the carried table stays local, D202).

**a0, the census** `[C, 2026-12-06 00:4x EST, render/evidence/0042/4788/census.py, 12.8 s, the pure-VP install of the
setting render_game_dir read at run time; outputs under the ticket's folder outside git, counts only here]`. It reproduces
all twelve numbers 4786's and 4787's tests assert (538 VisEffects, 232 distinct `.psb` used, 384 entries parsed, 1,232
emitters, ...). `.psb`: 360 distinct names (384 archive entries; 22 names held by several entries, all byte-identical);
reached by some VisEffect 232 names (253 entries), not reached 128 (131). Emitters: 941 of 1,162 over distinct names
reached (1,001 of 1,232 over entries). One-emitter files reached: 59 (reached files by emitter count 1:59, 2:32, 3:31,
4:33, 5:19, 6:13, 7:9, 8:13, 9:6, 10:8, 11:2, 12:3, 13:2, 17:1, 18:1). `$(TERRAIN)` changes nothing: no defined VisEffect
name holds a variable, they occur only in the 9 child references (46 variants, all in force), and no `.psb` is reached
only through a child. **Cover set: 222 VisEffects** reach all 232 names (208 particle-only, 14 with models; 58 whose
`.psb` all have one emitter; 13 with children), 968 emitter starts in all `[I: the tie-break order, particle-only first,
then all-one-emitter, then most newly covered]`. 4786's VisEffect library is C++ only (`models/src/effect_xml_reader.cpp`,
no command-line tool): the script follows its lookup rules in Python and checks itself against those twelve numbers.

**a1, the tap as built** `[C: code; tests as stated]`. Files: `shell/composite/particle_tap.{h,cpp}`,
`shell/common/shell_particle_tap.h` (the section's layout), `shell/common/fork_programs.h`, hunks in `unit_filter.cpp`
(top tables, path 2's third group `RunForkPath2`, the top of `DrawSlow`, the two list hooks, the Present and the stats
line; nothing in the model tap's palette or `ModelDraw` code, 5234's regions), `unit_filter.h` (`UnitFilterEnv::particleTap`),
`shell_composite.cpp` and `.ini` (key `particle_tap`, default 0, logged), `build.cmd`, the stand-in host.
- Recognition: the Fork programs are indices 22..33 of the recogniser's tables but are marked **only by path 2**, and path 2
  runs their group only while the key is 1; a creation's hash (path 1) never marks them. So with the key off no Fork object
  is ever marked and every Fork draw is what it is on main: unrecognised, counted only as a draw of its entry. They never
  enter the units' or models' per-program counters (sized 22). The binds and draws are tracked while the tap is active even
  if both filters are off (`TrackOff`; key off it equals main's `BothOff`).
- The draw: the bound shaders are read back and compared with the track (a mismatch is recorded and flagged; the tap never
  drops); non-pairs (a Fork VS with a PS of another set) are counted per frame (`notPair`). Only indexed draws are recorded
  (the EXE draws Fork with `DrawIndexedInstanced` only, 5.1). Vertex range: `firstVertex = startIndex / 6 * 4`,
  `vertexCount = indexCount / 6 * 4` (flag `QUADS`); at the Map every copied index is checked to fall inside it
  (`VTX_OUTSIDE` otherwise) `[I: that Fork's quads are consecutive is 5.1's reading of four particles; a2 checks it on
  every live draw through this flag]`. *(Corrected 2026-12-06, 4788 a3, 5.10: J1 flagged 1,073 of 225,962 live draws,
  each with its quad run 2 vertices after `startIndex / 6 * 4`; since a3 the range is `startIndex / 6 * 4 - 4` (0 at
  least) for up to `indexCount / 6 * 4 + 8` vertices, clamped to the buffer. Was: the unpadded range above. J2 (5.10.2,
  still unpadded) flagged 2,470 of 401,914: 2,341 shifted by 2 and **129 by 4 vertices, one whole quad**, a class of its
  own in orders 136 and 214; both lie inside the padded range.)*
- Staging: one STAGING buffer per tap frame k in slot k % 3, created at a Present once a draw asked for one (2 x (IB + VB)
  + 64 KB, at least 1 MB, at most 32 MB), so the first frame with Fork draws has no bytes (`NOBYTES`, counted `no_stage`).
  Copies are allocated by an interlocked add under a shared lock; the Present takes it exclusively to map slot F - 2 and
  hand it to frame F + 1. A deferred list's records keep their record frame: a list that runs more than two frames after
  it was recorded has its records flagged `STALE` without bytes (its slot was already read and reused).
- Section `Local\VPShellParticleTap.<pid>`: 64 KB control region and three 8 MB slots, frame images written through a
  short-lived view, the model tap's seqlock; 192-byte records (arguments, IB format and offset, VB stride and offset,
  buffer sizes, the copied ranges, the blend state of RT 0, t0 and t1 identity: size, format, mips and the model tap's
  content hash where the texture was created with data after the hooks), FNV-1a 64 of the image.
- Stand-in tests (2026-12-06 01:2x EST, ASan build, workstation, `shell/tests/test_particle_tap.py`, 5 passed in 28 s, no
  ASan report): the host's `--fork` draws per frame A, B, C on the immediate context (one `DrawIndexed`, one with additive
  blend), a non-pair D, and E, F on a deferred context, from dynamic buffers whose bytes name the frame; its reader finds
  every published frame from the fourth on whole: 5 records in execution order (3 immediate, then the 2 deferred at their
  `ExecuteCommandList`), every index, vertex and cb1 byte equal to what host frame f - 2 wrote (published two frames
  late), `notPair` 1, stale 0, vtx_outside 0, mismatch 0, map_fail 0; tap totals over 12 frames: draws 66, recorded 55,
  deferred 22, no_stage 5 (the first frame), 36.8 KB copied, about 0.1 ms of Present work per published frame. Key off:
  no section, no tap line, the units' cells and per-program counters equal those of the same host without the Fork draws.
  A broken Fork blob (`--fake-bad fblob`): `particle_tap: LOUD: path 2 REFUSED` once, the tap off, the units resolved and
  dropped as before. A test table with a partial Fork part is refused whole. The copy on a deferred context was accepted
  by this workstation's driver; other drivers are a2's question (5.7).
- Failing-first (2026-12-06 02:19 EST, ASan, main 66e1082d0's composite sources with this branch's host and tests): 4 of 5
  failed (no Fork path 2 line, no refusal line, no "22..33" message; the key-off case only because main refuses a test
  table of 34 digests), the counters-equal case passed (it holds on main by construction).
- The unit and model suites caught one fault of the first a1 commit (2026-12-06 02:30, ASan: 142 failed): the new
  test-table note line had been put between `if (g_testTable)` and its `else`, so every table WITHOUT a Fork part (the
  units' 12, the models' 22 digests) was taken as refused and both filters went off. Fixed (braces) in the next commit, with
  a sixth tap test that loads such a table with the key on. Lesson: a key-off proof must run the existing suites, not only
  the new ones.
- After the fix (2026-12-06, workstation): plain build, `test_model_filter.py`, `test_unit_filter.py`,
  `test_particle_tap.py` (6), `test_config_defaults.py` (the ini's `particle_tap=0` read and logged) and
  `test_build_cmd.py`: 181 passed (605 s). ASan: `test_model_filter.py`, `test_unit_filter.py`, `test_particle_tap.py`: 165 passed (701 s), no ASan report. Build trees on C: 122 MB (failing-first), 127 MB (ASan), 227 MB
  (plain).

### 5.9 4788 a2, the P2' gate live (W260, account B, branch `task-4788-w260`, 2026-12-06) `[L]`

One headed testbed job on **oldpc, instance tb1** (VP 5.4.8, oldpc's own Steam EXE, **build 4390913**; oldpc has no
26577625), MC-B's TB_GRANT #32324: job `20261206-034846-8030`, submitted 03:48:46, in game 03:52, ended 03:54:04 EST.
Driver `proxy/evidence/0042/4788/job_4788a2.py` (product_path.py's prep, stop and restore by hash, plus 4727's arm h5:
config.ini [DisableSystems] = the D33 list with Overlay on + Combat + Projectile, so Particle on and the EXE's FOW off;
VP64Options.ini `ServerRenderer = 1`, `ServerUnits = 0`; shell_composite.ini `particle_tap=1`; `VP64_TEST_EFFECT_PLAYER=1`).
Builds: release 0.1b7-vp548-r2's server.exe (1962ffc6), x64 DLL (287b189e) and proxy (20e4cb11), each equal to its
build record; the composite (4c63a4a8) built 03:36-03:41 from this branch (main 4b31aeef1 merged; runbook 1.5, the local
table folder). Save: `C5H-4788-TINY_0018`, a copy of `C5H-3000-TINY-T0018` (e337244c, Tiny, turn 18). The camera was put
on a visible sea plot (6, 24), the plot 3 from the nearest unit, by `UI.LookAt`. Reader: `ptap_read.py` (FRead's
protocol in Python 3.8, polled every 2 ms with a 1 ms timer for the job's process; self test passes on the workstation),
reading `an_4788a2.py`; the frame bytes stay in `C:/c5-64bit-work/0042/w260/a2/` (outside git, D83).

**Item 1, recognition.** `particle_tap: path 2: 12 of 12 Fork programs resolved from the EXE's renderer (image
0x00090000, shader level 10, ...)` at 03:52:15.5, 3 ms after the key's TEST ONLY line. No refusal, no LOUD tap line.

**Item 2, the counters** (the composite's 84 `particletap 1s:` lines, the whole session from the load; state `on` in all):
draws 4,039 = recorded 4,039; **deferred 4,039 (every Fork draw)**; stale 0; vtx_outside 0; no_args 0; mismatch 0;
not_pair 0; map_fail 0; slot_full 0; truncated 0; no_stage 3 (the first Fork frame, as designed); published 2,447 frames,
maps 1,223, lists 1,226 (command lists that carried Fork records); 11.1 MB copied; the cost per second at most 194 us of
`Map` and 5.7 ms of Present work (`present_us`, the tap's publish included) in the busiest second. The reader took 904
consecutive frames whole (frameSeq 772-1675: 0 torn, 0 missed, 2 from an older slot); frames presented every 33.4 ms
(median; the harness's frame cap).

**Which context records Fork (item 4, and the design's open point of 5.7).** On this build every Fork draw is recorded on a
**deferred context** and reaches the GPU through `ExecuteCommandList` (flags DEFERRED, never an immediate-context Fork
draw), and the list runs **in the same tap frame it was recorded in** (frameSeq - recordFrame = 0 for all 1,500 records
the reader kept): stale 0 holds with margin, and the record-frame rule of 5.1 needs no change. **The copies on the
deferred context were accepted by oldpc's driver**: all 1,500 deferred records carry their index, vertex and cb1 bytes
(0 NOBYTES after the first frame), no map failure, no device removal, the game ran on. (The workstation's driver accepted
them in a1's stand-in test, 5.8; oldpc is the second driver.)

**What those draws were.** No effect of the driver's was started in this job (below), so every recorded draw is **the
EXE's own**: a cluster of emitters about 50-60 world units from the plot's centre (mean particle positions x -1,330 to
-1,360, y 270-290, z 10-30, against the plot's HexToWorld point (-1,376, 333, 0)), 1 to 9 Fork draws in a frame, in
bursts (frames with Fork draws 460 of 904). All bind the shared Fork VS with the ForkDefaultShader pass-0 PS (material 45),
t0 128 x 128 format 76 with 8 mips and no content hash (created before the hooks), blend SRC_ALPHA / INV_SRC_ALPHA; index
counts multiples of 6 (6 to 282). **The quads are the 5.1 reading on every one**: 14,716 of 14,716 quads have 4 vertices
with one POSITION and the four corner UVs, and every index lies inside the quads' range *(true in both a2 jobs; not
always: corrected 2026-12-06, 4788 a3 J1, 5.10: 1,073 of 225,962 Fork 45 draws had their quad run 2 vertices after
`startIndex / 6 * 4`, the cause `[I]`; was "the quads are the 5.1 reading on every one" as a general rule; J2, 5.10.2:
129 more had it 4 vertices, one whole quad, late)*. Differences from 5.1's four
decoded particles (an export of another scene): `TANGENT`.y is 0.0 here (1.571 there), `TANGENT`.w 1.0, the third
component (5.1's "rotation") from -2.94 to +3.46 (radians in this range, against -259 to +115 there), the size
(`TANGENT`.x) 0 to 14.6; `NORMAL` (0, 0, 1) in 12,198 quads and (0, -0.707, 0.707) in 2,518; `BINORMAL` a corner
direction in 7,685 and **NaN in 4,569**; `COLOR1` opaque white in 14,406 and (195, 195, 195, 255) in 310; cb1 the same
128 bytes in every draw (the camera held still). `[I]`: the facing mode varies by emitter (`NORMAL` and `BINORMAL` as the
facing axis and corner, NaN where the mode does not use it), and `TANGENT`.y is a per-emitter value, not a constant.

**Item 3 is not answered by this job**: the effect player armed and attached (vpproxy.log "armed on Steam build 4390913",
"attached" at 41.8 s), but the driver waited for the sound executor's `readerPid` as 4727's did, and the arm lacked
`VP64_TEST_SOUND_EXEC=1` (4723's switch, which arms the sound executor that writes `readerPid`; 4727's chain set both):
after 30 s it wrote no record. Fixed in the driver (the wait is a warning; the submit carries both switches); the second
job is granted (#32334) and its result is 5.9.1.

**LOUD lines** (product_path's exit 5): the proxy's `LOUD: TEST ONLY: VP64_TEST_EFFECT_PLAYER=1` line (expected), and two
composite `lockstep: held_skip` lines at frames 25 and 26 (reasons 0x18, fog-no-pair and fog-install: the server held its
first frames for the fog's EXE inputs at the load, the EXE drew those two frames without a server world, 92 ms in all;
the known load-time fog hold of pan-coherence.md, nothing of the tap).

**Restore** `[L]`: product restore ok, provision verify ok; the auto-only snapshot (tb1's ModdedSaves/single/auto and
auto/prev, 120 files COPIED by backup.py before the prep) equal after the restore, 0 files created by the run.

#### 5.9.1 The second job: the driver's own starts, one emitter alone (item 3) `[L]`

Job `20261206-040644-f34f` (MC-B's TB_GRANT #32334), oldpc tb1, the same builds, save and arm as 5.9 plus
`VP64_TEST_SOUND_EXEC=1`; submitted 04:06:44, in game 04:09:3x, ended 04:12:37 EST (exit 5: the same four LOUD lines,
TEST ONLY and the load-time fog held_skip). The camera on the same plot (6, 24) (visible, no resource or feature, 3 from
the nearest unit). The sound executor attached at once; the driver wrote **20 records, the sound executor executed 20**
(9 lasting starts of 0x29 at the plot at scale 1.0, 5 s each, their 9 stops and 4 s of die-out, 1 one-shot 0x28, the
owner end); the effect player: starts 9, stops 9, posted lasting 9, post failed 0, unknown name 0. Tap (155 `1s` lines):
draws 26,916 = recorded, **all deferred**, stale 0, vtx_outside 0, no_args 0, mismatch 0, map_fail 0, slot_full 0,
truncated 0, no_stage 3; at most 84 us of `Map` and 12.3 ms of Present work in the busiest second (start 6's 70 draws a
frame). Reader: 2,793 frames whole, 0 torn, 0 missed. Restore ok, provision verify ok, auto snapshot equal (120 files,
0 created).

Reading (`an_4788a2.py`): a draw is **the driver's** when its particles' mean x, y lie within 45 world units of the
start point (job 1's own EXE emitters lay 50-60 units away; the baseline's 79 frames had none within 45). The marks of
this driver version were time.perf_counter values, which on oldpc's Python 3.8 are not the raw QPC (213 s at the 4th
start); they were placed on the frames' clock by the first frame with a driver draw, one frame before it `[I: +-1 frame;
the driver now records the raw QPC with each mark]`. Per start (VisEffect class from the cover set; names stay outside
git, D83), frames of the 5 s hold, the driver's Fork draws per frame:

| Start | `.psb` files : emitters | Draws per frame (hold) | Program | t0 | Blend (src/dst) | TANGENT.y | Quads per frame |
|---|---|---|---|---|---|---|---|
| 0 | 1 : 1 (a torch) | **1 in 150 of 150** | Fork 45 pass 0 | 64 x 64 BC3 (format 76), 7 mips | ONE/ONE | 4.316 | 1, 3, 4, 6, 7, 9, 10, 12, ... up to 32 |
| 1 | 1 : 1 (mist) | **1 in 145 of 145** | Fork 45 | 128 x 128, 8 mips | SRC_ALPHA/INV_SRC_ALPHA | 0.0 | 1-14 |
| 2 | 1 : 1 (glitter) | **1 in 135 of 135** | Fork 45 | 256 x 256, 9 mips | ONE/ONE | 0.0 | 1-9 |
| 3 | 1 : 1 (smoke) | 1 in 92, 2 in 58 | FakeVolume 49 (141) and Fork 45 (67) | 256 x 256 | SRC_ALPHA/INV_SRC_ALPHA and ONE/ONE | 0.0 | 3-15 |
| 4 | 1 : 1 (a lamp glow) | 1 in 149 of 150 | Fork 45 | 128 x 128 BC1 (format 70), 8 mips | ONE/ONE | 0.0 | 1-4 |
| 5 | 1 : 1 (ship smoke) | **1 in 131 of 131** | FakeVolume 49 | 256 x 256 | SRC_ALPHA/INV_SRC_ALPHA | 5.236 | 1-6 |
| 6 | 1 : 1 (build dust) | **65 to 75** | FakeVolume 49 | 128 x 128 | SRC_ALPHA/INV_SRC_ALPHA | 0.0 | 7-119 |
| 7 | 1 : 2 (a lighthouse) | **2 in 146 of 148** | Fork 45 | 128 x 128 and 64 x 64 | SRC_ALPHA/ONE | 0.0 | 1-38 |
| 8 | start 0 again | **1 in 149 of 149** | Fork 45 | 64 x 64 | ONE/ONE | 4.316 | 1, 3, 4, 6, 7, 9, 10, 12, ... up to 32 |
| one-shot | 2 : 9 (an impact) | 1 to 9 | Fork 45 and FakeVolume 49 | 32, 128, 256 | SRC_ALPHA/INV_SRC_ALPHA | 0.0 | 172 falling to 0 |

So **one Fork (material 45) emitter is one draw per frame** (starts 0, 1, 2, 4, 8 and the two emitters of start 7, two
draws with two textures), the answer 5.2 asked for; 4788b can attribute a draw to an emitter by its place in the list,
its texture and blend. **A FakeVolume (material 49) emitter is not always one draw**: start 5 is one draw, start 6 (one
emitter) 65 to 75 draws a frame of about one to two quads each, and start 3 (one emitter) one or two draws with two
programs `[I: FakeVolume sorts or splits its particles (by depth or volume slice) into several draws; the split is a
4788b question, and a3's recorder must group the draws of one start by position and texture, not count them]`. The
repeat (start 8 = start 0) drew the same: the same texture, blend and TANGENT.y, and the same quad counts frame by frame
for the first 8 frames (1, 3, 4, 6, 7, 9, 10, 12; sizes 0-13.9 against 0-14.1): the spawn is deterministic in its count
`[I: from one repeat]`.

**The particle fields** (all 30,000+ quads of the driver's draws: 4 vertices with one POSITION and the four corner UVs,
indices inside the quads' range): `TANGENT`.w 1.0 everywhere; `TANGENT`.y a per-emitter constant (4.316, 5.236 or 0.0;
1.571 in 5.1's export) `[I: a facing or stretch parameter of the emitter]`; `TANGENT`.x the size, growing over a
particle's life (start 6: 35 to 84; the one-shot up to 216); `TANGENT`.z a rotation in radians (within -4.4 to +3.8);
`NORMAL` (0, -0.707, 0.707) in most emitters, (0, 0, 1) in some particles of starts 1 and 7, (0, -1, 0) in start 4
`[I: the facing axis: camera-facing particles carry the camera's 45-degree back vector, ground-flat ones z up, upright
ones -y]`; `BINORMAL` a unit direction or NaN (start 0 carries NaN in part) `[I: unused in that facing mode]`; `COLOR1`
a per-emitter tint (opaque white in most, (247, 208, 94) for the glitter, (174, 174, 174) for the ship smoke, (207,
188, 158) for the dust) `[I: the emitter's colour, the vertex COLOR 0 alpha its fade over life]`; cb1 one value per run
(the camera held still).

**t0's identity**: every texture's content hash is 0 (all were created before the composite's hooks, at the game's
start), so t0 is known only by size, format and mips here; three different emitters share "128 x 128, format 76, 8 mips".
`[I]`: a3's recorder needs another key for t0 (the shader-resource view's object, stable for a session, with its first
use) to tell emitters with equal sizes apart; the content hash works only for textures created after the hooks. *(Done in
a3, 5.10: a session key per texture object in the record, and the offline match by size, block format and mips.)*

### 5.10 4788 a3, the sweep (W261, account B, branch `task-4788-sweep`, 2026-12-06)

From `task-4788-w260` @5d54b270c (main 3e3c8ceab in it). Lead-0042's OK of the plan: thread 4788 #32392.

**The cover set again, on C:** (F: closed even to reads, MC #32259) `[C, 2026-12-06 04:29 EST]`: `census.py --game <the
default render_game_dir copy> --out C:/c5-64bit-work/4788/census`: exit 0, 12 of 12 checks equal to 4786's and 4787's,
cover set 222 VisEffects, 968 emitter starts, 232 `.psb` names covered: the numbers of 5.8. `make_cover.py` turns
`cover_set.tsv` into the driver's cover file (`C:/c5-64bit-work/4788/sweep/cover.json`, outside git, D83): the 222 starts
in the cover set's order and a subset of 12 (orders 1, 5, 9, ..., 45: evenly over the 55 particle-only VisEffects whose
`.psb` all have one emitter and that have no child) for the scale-0.1 and one-shot starts of 5.2.

**The texture key: both (a) in the tap and (b) offline** `[C: code and stand-in tests; I: the choice]`.
- (a) **A session key per texture object, in the record** (`VPPTAP_VERSION` 2; the draw's `reserved[2]` at 184 became
  `texKey[2]`, t0 and t1; the record stays 192 bytes, the control block 160 with `texKeys`, `keyReuse`, `keyFull` from its
  reserved words; version-1 images still read with keys 0). Key = (the tap frame of the object's first use by a Fork draw
  << 8) | n, n = 1..255 its order among the textures first used in that frame; 0 = no texture bound; `0xFFFFFFFF` =
  table full or more than 255 new textures in one frame (`key_full`). The object is the resource behind the view (one
  texture can have several views); the table (1,024 entries, open addressing, at most three quarters full; a shared SRW
  lock to read, exclusive to insert) holds no reference, so the EXE's lifetimes are untouched. A seen object that shows
  another size, format, mips or content hash gets a new key (`key_reuse`, counted in the `1s` line); **a reused address
  with all four equal keeps the old key** `[I: the game's effect textures are made at its start and live for the session,
  so this should not occur; the jobs count key_reuse]`. Why not the raw pointer: it carries nothing a reader can use beyond
  identity and is not reuse-safe; the key is unique for the session, stable over frames and carries its first-use frame.
  Cost: two table look-ups per Fork draw beside the five `Get` calls and three GPU copies the draw already costs.
- (b) **Offline, no cost in the tap** (`resolve_tex.py`): per start, the emitters of its VisEffect's `.psb` files (4787's
  reader as census.py uses it: the texture and shader names in each block) and the `.dds` headers of `Resource/DX9`'s
  archives by bare name (16.3); a near group's t0 (width, height, DXGI format, mips) matches the emitters whose texture has
  the same size, block family (BC1, BC2, BC3, 32-bit) and the file's mip count or the full chain. A smoke on synthetic
  files whose t0 came from the first 29 cover starts' own textures: 27 resolved to one emitter, 2 ambiguous. (b) alone
  cannot keep apart two emitters with equal-sized textures in one start, nor follow a group over frames; (a) alone does
  not give the name. Joining the two runs of a start: the same key (one launch); across launches: (b)'s name.
- Option (c), hashing t0's mip 0 at its first use against the `.dds` bytes, would name the texture exactly but needs a
  texture staging path in the tap and an answer on whether the loader converts formats; not built (open for 5265,
  STATE-4788.md).

**The stand-in test** (`shell/tests/unit_filter_host.cpp --fork`: draws B and F bind a second t0 equal to the first in
size, format, mips and content; `test_texture_session_keys_tell_equal_textures_apart`): failing first (2026-12-06 04:38
EST, ASan, the new host and header with a1's `particle_tap.cpp`: the new test and the bytes test failed on "keys 0x0
0x0"); with the change (04:44, ASan) the two objects get keys `(first << 8) | 1` and `| 2` with `first` the record frame of
the first published Fork records, the same in every later frame, `tex_keys` 2, `key_reuse` 0, `key_full` 0; the host's
reader checks every record's key (set, stable, first-use frame at most the record's, t1 0). The reader `ptap_read.py`'s
self test reads three version-2 frames (key `0x101`, the control block's `texKeys`) and a version-1 frame (keys 0).
Suites (2026-12-06, workstation, trees `C:/c5-64bit-work/4788/a3-build-asan` and `a3-build`): ASan `test_model_filter.py`,
`test_unit_filter.py`, `test_particle_tap.py`: **166 passed** (460 s), no ASan report; plain, with `test_config_defaults.py`
and `test_build_cmd.py`: **182 passed** (497 s). The composite of the plain tree (SHA-256 prefix `893e6bcd`) replaces a2's
in the ship `C:/c5-64bit-work/4788/a3-ship` (server, x64 DLL and proxy unchanged by hash).

**The recorder and the driver** `[C: code and self tests, no game]`. `sweep_rec.py` (on `ptap_read.Reader`'s thread) keeps
1 s of frames before a start and writes ONE FILE PER START, `s<order>_r<run>[_s01|_os].ptz`: magic, a JSON header (no
VisEffect name), then every frame image whole (zlib), from 1 s before the start's mark to the end of its die-out. The
header groups the draws whose particles' mean x, y lie within 45 world units of the start point by (t0 key, t1 key,
material, pass, blend), never by draw count; per group draws, frames, draws and quads per frame, mean position, first
and last frame and the draws before the start's mark; farther draws are summed per group as `far`. `run_4788.py`
(job_4788a2.py's prep with the saves rule, arm h5, trigger stream, Lua and SEA plot, imported): from `--from ORDER`, each
VisEffect twice back to back; per start: wait until no near draw for 1.2 s (more than the 1 s kept before; at most 6 s,
else `dirty`), 0x29 at scale 1.0 with a fight of its own (fightSeq = the start's serial, so the player's 22 s silent-fight
watchdog never fires over a long sweep), hold 5 s, 0x2A, die-out until 1.2 s without a near draw (at least 4 s, at most 12
s, else `capped`), the fight's OwnerEnd; a VisEffect is begun only while the budget (`--budget-s` from the in-game start)
holds 50 s more, and `out/resume.json` names the next order. `--subsets` adds the subset at scale 0.1 and as one-shots.
Self tests: `sweep_rec.py selftest` (groups, the pre-window, `before`, far, quiet), `run_4788.py selftest` (three starts
on a stand-in stream: the records 3/5/6 per lasting start and 3/6 per one-shot, three files, no dirty or capped start).

#### 5.10.1 J1: cover orders 1-107, each twice `[L]`

Job `20261206-050640-2be0`, **oldpc tb1** (VP 5.4.8, oldpc's Steam EXE, **build 4390913**), MC-B's TB_GRANT #32414;
submitted 05:06:40, ran 05:28-06:03 EST, exit 5 (only the TEST ONLY and the load-time `held_skip` LOUD lines, as 5.9).
Builds: release 0.1b7-vp548-r2's server.exe (1962ffc6), x64 DLL (287b189e) and proxy (20e4cb11), the composite of
`task-4788-sweep` @68155b422 (893e6bcd); save `C5H-4788-TINY_0018` (e337244c); arm h5 as 5.9; `run_4788.py --from 1
--budget-s 2100`; the camera on the SEA plot (6, 24) as in a2. Fetched to `C:/c5-64bit-work/4788/sweep/oldpc-20261206-050640-2be0`
(outside git; 214 `.ptz` files, 183 MB).
- **Sweep**: 214 starts = cover orders 1-107 twice (2,062 s in game, about 19 s per VisEffect); budget stop, `resume.json`
  next = 108. Effect player: 214 lasting starts posted, 214 stops, 214 owner ends, post failed 0, stale 0, watchdog 0;
  the stream's reader executed 642 of 642 records.
- **Tap** (the `1s` lines summed): draws 228,152 = recorded, all deferred; stale 0, mismatch 0, map_fail 0, slot_full 0,
  truncated 0, no_args 0, not_pair 0; **tex_keys 89, key_reuse 0, key_full 0**; at most 146 us of `Map` and 29.4 ms of
  Present work in the busiest second (a test recording's cost, as 5.9). Reader: 61,844 frames whole, 4 missed, 5 torn,
  57 from an older slot; every frame version 2, every t0 keyed.
- **vtx_outside 1,073** (of the reader's 225,962 draws) `[C, the fetched files]`: all Fork 45 pass 0 (none of the 84,529
  FakeVolume draws), in 9 files (orders 41, 49, 52, 54, 90, 103; 720 near draws of the sweep, 353 the EXE's own), every
  one with its quad run **2 vertices after** `startIndex / 6 * 4` (indices 2, 3, 4, 4, 3, 5, ... from the range's start)
  `[I: the cause, something in the frame took an odd number of vertex pairs from the dynamic buffer first]`. The copy
  missed those draws' last 2 vertices: the last particle's state is still in its first two vertices (a quad's four share
  POSITION, colours, TANGENT, NORMAL), only its last two UV corners are lost. Readers find quads from the indices
  (`ptap_read.quad_starts`, `particles`; `sweep_rec.draw_center` since then). The tap copies one quad more on each side
  after J1 (5.8's correction). J1 is not rerun (lead-0042 #32547).
- **Grouping**: near groups per start 1 in 108 starts, 2 in 45, 3 in 29, up to 21; the most near draws in one frame 29;
  both runs of a VisEffect gave the same group count in 97 of 107. Dirty 0. Capped (12 s without quiet) 4: orders 81 and
  104, both runs. **No near draw** in 5 starts: orders 23, 47 and 87 (23 in one run) `[I: particles more than 45 units
  from the start point, or none drawn at this camera; open for 5265, STATE-4788.md]`.
- Restore ok, provision verify ok, the auto-only snapshot equal.
- **Texture key (b) on J1** `[C, 2026-12-06 06:1x EST, resolve_tex.py on the 214 headers, the default render_game_dir
  copy's Resource/DX9 archives: 7,783 .dds headers]`: 551 near groups; **204 resolved** to one emitter of the start's
  `.psb` files, **338 ambiguous** (several emitters' textures share size, block family and mips; the session key still
  keeps the groups apart, the tie is 5265's: draw order, blend, the FakeVolume shader slot), **9 none** (a child
  VisEffect's `.psb`, or a texture the archives lack, 16.3). Output outside git: `C:/c5-64bit-work/4788/sweep/tex-j1`.

#### 5.10.2 J2: cover orders 108-216, each twice `[L]` (W263 from W261's submit)

Job `20261206-074235-d82e`, **oldpc tb1** (VP 5.4.8, oldpc's Steam EXE, **build 4390913**), MC-B's TB_GRANT #32617;
submitted 07:42:35, ended about 08:21 EST, exit 5 (only the TEST ONLY and `held_skip` LOUD lines; the testbed lists exit 5
as failed). Builds as J1 (5.10.1): server 1962ffc6, x64 DLL 287b189e, proxy 20e4cb11, the **unpadded** composite 893e6bcd
(the padding of 5.8's correction came after this submit); save `C5H-4788-TINY_0018` (e337244c); `run_4788.py --from 108
--budget-s 2100`; SEA plot (6, 24). Fetched to `C:/c5-64bit-work/4788/sweep/oldpc-20261206-074235-d82e` (outside git;
218 `.ptz`, 233 MB). END on 0136 #32745; lead-0042's reading #32747. Not rerun.
- **Sweep**: 218 starts = orders 108-216 twice (2,064 s in game); `resume.json` next = 217 (budget). Effect player: 218
  lasting starts, 218 stops, 218 owner ends, post failed 0, stale 0, watchdog 0; the stream's reader executed 654 of 654.
- **Tap** (`1s` lines summed): draws 442,331 = recorded, all deferred; stale 0, mismatch 0, map_fail 0, slot_full 0,
  truncated 0, no_args 0, not_pair 0; **tex_keys 95, key_reuse 0, key_full 0**; at most 134 us of `Map` and **57.1 ms of
  Present work in the busiest second** (J1 29.4 ms; up to 65 Fork draws in one frame here against 29). Reader: 61,671
  frames whole (401,914 draws, every t0 keyed, every frame version 2), **missed 148, torn 153**, 391 from an older slot
  (J1: 4, 5, 57) `[I: the heavier orders; the recorder missed 229]`.
- **vtx_outside 2,470** (all Fork 45 pass 0; none of FakeVolume 49's 45,813 draws; near 2,328, far 142) `[C, the fetched
  files, 61,114 frames]`, in **two classes**: **2,341 with J1's 2-vertex shift** (indices from the range's start 2, 3, 4,
  3, 4, 5; the last 2 vertices past the copy), most in orders 113, 136, 201, 202 and 214, both runs alike; and **129 with
  a 4-vertex shift**: the quad run begins one WHOLE quad after `startIndex / 6 * 4` (indices 4, 5, 6, 6, 5, 7, ...; e.g.
  startIndex 12, first 8, 40 vertices, indices 12-51) and ends 4 vertices past the copy, only in orders 136 (r1 38, r2 2)
  and 214 (r1 83, r2 6). In those 129 draws **the last particle is wholly missing** from J2's copy (all 4 vertices), not
  just 2 UV corners `[I: the cause of either class]`. Every flagged draw has (min index - first) and (max index + 1 -
  (first + count)) in {2, 4}, so all lie inside the padded range (first - 4, count + 8) that J3 runs.
- **Grouping**: near groups per start 1 in 20 starts, 3 in 50, 4 in 34, up to 19; both runs gave the same group count in
  103 of 109. **No start without a near draw.** Dirty 1 (order 197 r1); capped 4 (orders 196 and 197, both runs).
- Restore ok, the auto-only snapshot equal.
- **Texture key (b) on J2** `[C, 2026-12-06 08:26 EST, resolve_tex.py on the 218 headers, the same archives: 7,783 .dds
  headers]`: 1,149 near groups; **209 resolved**, **940 ambiguous**, 0 none. Output outside git:
  `C:/c5-64bit-work/4788/sweep/tex-j2`.

#### 5.10.3 The padded tap (fix (1) after J1), offline `[C]`

`task-4788-sweep` @819f5f1a0 (main 1a8ab2457 merged), workstation, 2026-12-06 09:56-10:21 EST, every step through
`quietlock run` beside impl-5324's builds (MC-B #32851 (b)), NEW trees `C:/c5-64bit-work/4788/a3m-build` and
`a3m-build-asan`. The tap copies one quad more on each side (`first = startIndex / 6 * 4 - 4`, at least 0; count + 8,
clamped to the buffer); the host's draw C has its quads 2 vertices late (`test_quad_run_shifted_by_two_vertices_is_copied_whole`).
Failing first (ASan, the new host with 68155b422's unpadded `particle_tap.cpp`): 3 failed, 5 passed (the shifted-draw
test and the two tests that check every record of draw C's frames). With the padding: ASan `test_model_filter.py`,
`test_unit_filter.py`, `test_particle_tap.py` **167 passed**, no ASan report (481 s); plain, with `test_config_defaults.py`
and `test_build_cmd.py`, **183 passed** (518 s). The plain tree's composite (SHA-256 prefix **3f7d960d**) replaces 893e6bcd
in `C:/c5-64bit-work/4788/a3-ship` (SHA256.txt refreshed; server, x64 DLL and proxy unchanged). The host has no
4-vertex-shifted draw; J3 (5.10.4) checks that class live.

#### 5.10.4 J3: orders 217-222, orders 136 and 214 again, the subset `[L]` (W263)

Job `20261206-102315-a451`, **oldpc tb1** (VP 5.4.8, oldpc's Steam EXE, **build 4390913**), MC-B's TB_GRANT #32949;
submitted 10:23:15, ended 10:34 EST, exit 5 (only TEST ONLY and `held_skip` LOUD lines). Builds: server 1962ffc6, x64
DLL 287b189e, proxy 20e4cb11 as J1, the **padded** composite **3f7d960d** (5.10.3); save `C5H-4788-TINY_0018` (e337244c);
`run_4788.py --from 217 --budget-s 2100 --again 136,214 --subsets` @819f5f1a0 (`--again`: the listed orders RUNS times
more after the cover range, files `_ag`); SEA plot (6, 24). Fetched to `C:/c5-64bit-work/4788/sweep/oldpc-20261206-102315-a451`
(outside git; 40 `.ptz`, 35 MB). END on 0136 #32961. **PASS on every item.**
- **Sweep**: 40 starts in 368 s: orders 217-222 twice (the cover set is done: `resume.json` next none), orders 136 and
  214 twice more, the subset of 12 (orders 1, 5, ..., 45) once at scale 0.1 (`_s01`) and once as a one-shot 0x28 (`_os`).
  Effect player: 28 lasting and 12 one-shot posts, 28 stops, 40 owner ends, post failed 0, stale 0, watchdog 0.
- **Tap**: draws 33,700 = recorded, all deferred; **vtx_outside 0**, stale 0, mismatch 0, map_fail 0, slot_full 0,
  truncated 0; tex_keys 29, key_reuse 0, key_full 0; at most 109 us of `Map` and 16.3 ms of Present work in a second.
  Reader: 11,042 frames whole, **missed 0, torn 0**, 2 from an older slot.
- **The 4-vertex class with the padding** `[C, the fetched files, proxy/evidence/0042/4788/check_again.py]`: order 214
  r1 (`s214_r1_ag`) had **63 draws whose quad run began 4 vertices late, all 63 with their whole last particle (4
  vertices) inside the copy**; 214 r2 and both runs of 136 had none this time (the class is not tied to the order:
  J2's 136 r1 had 38, r2 2); the 2-vertex class (154-164 draws per file) is inside the copy too; no draw of any of the 40
  files has an index outside its copied range. The padding closes both classes J1 and J2 found.
- **Subset**: every scale-0.1 start drew (1 near group, 224-317 near draws). **Six one-shots drew no near draw**: orders
  13, 17, 21, 25, 29 and 41 (`_os`; die-out ended at the 4 s minimum) while the other six one-shots drew `[I: the
  one-shot 0x28 path places or lives otherwise for those VisEffects; not read; open for 5265, STATE-4788.md]`.
- Restore ok, the auto-only snapshot equal.
- **Texture key (b) on J3** `[C, 2026-12-06 10:35 EST, resolve_tex.py, the same 7,783 .dds headers]`: 68 near groups;
  **28 resolved**, **40 ambiguous**, 0 none. Output outside git: `C:/c5-64bit-work/4788/sweep/tex-j3`.
- **The a3 sweep in sum** (J1-J3): the whole cover set, 222 VisEffects, each twice at scale 1.0 (448 lasting starts with
  J3's repeats of 136 and 214), plus the subset of 12 at scale 0.1 and as one-shots: 448 + 24 = 472 `.ptz` files (J1 214,
  J2 218, J3 40) under `C:/c5-64bit-work/4788/sweep/oldpc-*/out/sweep/`.

### 5.11 The emitter fit (ticket 5265, E3b; W264, account B, branch `task-5265-emitter-fit`, 2026-12-06)

The fit half of 4788 (5.3's 4788b, split as 5265): each Fork emitter's behaviour fitted from 4788 a3's records so that
4789 (the particle simulation) can be written from this section and the table. Offline only, workstation, no game, no
EXE read. Inputs: the 472 `.ptz` files of J1 `20261206-050640-2be0`, J2 `20261206-074235-d82e` and J3
`20261206-102315-a451` (5.10; orders 136 and 214 from J3's `_ag` files, STATE-4788.md), resolve_tex's candidates
(`tex-j1..j3`), census.py's cover set, and the `.psb` and art-define files read at run time from the `render_game_dir`
install (nothing of them in git, D83: the table names emitters by digests only). Code `render/evidence/0042/5265/`:
`fit_core.py` (model, tracker, fitter, error), `fit_records.py` (the records), `make_table.py` (table, field match),
`test_fit_core.py`; state `STATE-5265.md`. Marks: `[C]` measured on the records named (job ids above), `[I]` inferred.

#### 5.11.1 What the records show `[C, the records; read 2026-12-06]`

- **One quad is one particle** (5.1, 5.9): its first vertex gives centre (POSITION, world units, z up), size
  (`TANGENT`.x), angle (`TANGENT`.z, radians, not wrapped: values to +-60 seen on a spinning blade), COLOR0 (rgba 0-255:
  the colour and alpha over life), COLOR1 (the emitter's tint, constant per emitter), `NORMAL`, `BINORMAL` and
  `TANGENT`.y (per emitter); its four UV corners give the texture cell: the whole texture in most quads, quarter cells of
  a 4 x 4 sheet in some emitters (0.25 steps; J1 orders 1-19 and 50-59: 177,353 whole-texture quads, about 250 sheet cells).
- **Particles do not keep their place in the draw.** Many emitters put births at the head of the list and lose the
  oldest at the tail (order 1), others reuse free slots (order 8). Tracks are therefore built from the particles' state,
  never from their order.
- **A particle moves from its first update, position first** (pos += v dt, then v += acceleration dt, once per frame;
  5.11.2 point 4): a launched particle moves at its first step; a particle born with **zero start velocity** shows equal
  positions in its first two frames (the first update adds v = 0, then gravity to v) and then steps of 1, 2, 3 ... x
  a dt^2. Order 2 (dirt falling, no start velocity: xy never moves) steps 0, -1.04, -2.08, -3.16 world units on z, an
  acceleration of about -920 to -1,015 world units/s^2; order 1 (+5 /s^2) the same pattern. The angle already turns in
  the first frame. *(Corrected 2026-12-10 by 5404, 5.25's note: replaced "A particle stands still in the first two
  frames that show it, then moves by semi-implicit Euler (velocity first, then position)", which holds only for
  particles without a start velocity; over J1 and J2 the steady births still at step 0 are static or start from rest
  in all 85 such groups, and launched ones move at step 0 in 198 groups.)*
- **Several emitters can share one draw.** Order 99 draws two emitters with the same texture and blend in one Fork draw;
  their particles differ in COLOR1 and `BINORMAL`. The fit splits a draw group by the emitter constants COLOR1, `NORMAL`
  and `TANGENT`.y when its particles fall into 2 to 4 classes each holding at least 5 % of them.
- **Persistent particles die with the stop.** Order 9 (a propeller blade): one quad for the whole hold, spinning at a
  constant -10 rad/s, gone within 0.6 s after the stop, at an age far beyond any life the emitter shows otherwise.
- **Starts**: steady emitters, bursts (orders 3, 4, 63: all particles in the first frame, none after) and **prewarmed**
  emitters (order 8, ship smoke: 39 particles of every age in the first frame, then steady births).
- **The first particles appear about 0.12-0.2 s after the start's mark** (the EXE's posting and the particle job;
  `t_on` in the table), and emission ends at about the same delay after the stop's mark.
- **The record's scale (subset, `_s01` against `r1`, 9-12 groups per quantity) scales lengths, not times** `[C, run1]`:
  spawn box width x 0.09-0.10, size x 0.100, velocity spread and mean x 0.08-0.10, acceleration z x 0.100; life x 1.00,
  rate x 1.00, spin x 1.07 (quartiles 0.98-1.21).

#### 5.11.2 The model (what 4789 simulates)

**Final model (W267, 2026-12-06 18:1x; Fork's own behaviour as the reads of build 4390913 describe it, 5.11.6, `[C]`
unless marked).** 4789 implements this from the emitter's block, read from the `.psb` at run time; the fitted table
(5.11.5) is the check against stock and the fallback only where a part below is marked not read. Offsets are block
offsets (the parameter set starts at +0x110, 5.11.6). Keyframed parameters (5.11.6: rate, life, spin, +0x194, the rows
+0x198..+0x1B0, COLOR1, +0x1E0, +0x1E4..+0x1F4) are interpolated over the effect's time before each tick.
1. **Clock.** The emitter's step is dt_e = dt x **+0x220** (its time scale); every time below is in the emitter's
   time, so in world time lives are / +0x220 and rates and spins x +0x220.
2. **Births per tick** = +0x1DC x dt_e x the owner's multipliers `[I: 1 for the game's effects, not read]`, through a
   fractional accumulator; plus a term proportional to the distance the emitter moved (distance emission); bursts when
   +0x214 > 0: an interval U(+0x2F8, +0x2FC) drawn per tick, and when the burst timer passes it the live count is
   topped up to the cap; **cap: live count <= +0x1F4** (table: no emitter above it, 82 of 82 `[C, run2]`); flag
   0x40000000 of +0x178: at most one birth a tick. Births of one tick are spread along the emitter's path since the
   last tick and start with sub-tick ages.
3. **Birth** (every random number `rand() % 100` x 0.01 of the range, per particle and quantity): life
   U(+0x168, +0x16C); start point and direction from the shape (low byte of +0x1F8; the shapes themselves are not
   read: use the table's box and velocity where the shape is not the box `[I]`), speed U(+0x170, +0x174), both turned
   by the placed effect's matrix; spin U(+0x18C, +0x190) with the sign rules of +0x178; **start angle = the signed
   spin draw** (flag 2 of +0x308: spin 0, angle kept); **three size keys** U(+0x1C8, +0x17C), U(+0x1CC, +0x180),
   U(+0x1D0, +0x184) x the system's scale (flag 1 of +0x308: one draw for all three); colour = key 0; frame as 5.11.6.
4. **Update per tick**, u = age / life: rgba = linear in the four keys +0x120, +0x130, +0x140, +0x150 at u = 0,
   **+0x160**, **+0x164**, 1; size = linear in the particle's three keys at u = 0, **+0x188**, 1; angle += spin x dt_e;
   when the emitter's motion flag is set: v += (F + **+0x194** x v) dt_e (F: the force objects of +0x224/+0x228, the
   8 owner forces `[I: none in the game's effects]`), **pos += v dt_e**, then **v += G x +0x1E0 x dt_e** (G: Fork's
   fixed vector times the system scale; its direction and size not read; the table gives acceleration z = +0x1E0 x the
   VisEffect Scale x +0x220^2 x about 1.17 within 25 % in 52 % of 109 emitters without force objects `[C, run2;
   I for the constant]`); age += dt_e with the age flags of 5.11.6 (frozen, held below the life: persistent, looping).
5. **Draw**: rgba x COLOR1 (+0x1B8..+0x1C4); size x the row +0x198..+0x1A0; angle + the row +0x1A8..+0x1B0 x a
   constant; the quad's `TANGENT`.x is half the size: the table's size / the keys' mean is the VisEffect Scale x 0.517
   (median over 157 emitters, quartiles 0.46-0.68) `[C, run2]`.
Not read, open for 4789: the shapes of +0x1F8, the direction and size of G, the owner multipliers, +0x1D8, and how
the keyframes of the effect's time are laid out per block (5.11.6). The re-test of the fields with this model against
run2's table is in 5.11.6 ("Re-test").
*(Correction 2026-12-06 20:5x, impl-5280b, ticket 5280, `[C]`: the shapes of +0x1F8 and G are now read, 5.11.8. Point 3:
the start point and direction come from the 12-entry shape table (box, ellipsoid, cone, cylinder, disc, point, cap;
inputs +0x1E4..+0x1F0), not from the table's box. Point 4: G = (0, 0, 1), world up, set by every particle system's
init, times the emitter scale +0x330 (the placement's uniform scale); the read gives factor 1.0 where the fit gives
1.17, which stays open. Replaced "the shapes themselves are not read" and "its direction and size not read".)*

*The fit's form, kept as the check (W264, 2026-12-06):* every random draw is **uniform** over the stated range and made **once per particle at its birth** (the synthetic tests
check that the fitter returns these parameters). *(Settled 2026-12-06 13:4x by the loader read, 5.11.6 `[C]`: Fork
draws `rand() % 100` x 0.01, a discrete uniform in 100 steps from min to min + 0.99 (max - min), per particle and per
quantity; replaced "whether Fork draws uniform or otherwise is [I]". Over run2's fitted groups with 60 or more lives the
kurtosis of life is 1.83-2.1 in the middle half (uniform: 1.8), but above 2.6 in 37 % of them (spin 40 %), which the
emitter keyframes of 5.11.6 and shared draws explain `[I]`.)* Times are seconds from the start's mark, lengths world units at record scale
1.0 (scale them by the record's scale, 5.11.1), angles radians.

| Parameter | Meaning |
|---|---|
| `rate` | births per second while emitting, through a fractional accumulator (no random count; 5.9.1's repeat showed the counts repeat exactly) |
| `t_on`, `t_off` | the emission window (first and last birth) |
| `burst` | particles born at `t_on` |
| `prewarm` | 1: at `t_on` the emitter holds round(rate x mean life) particles whose ages are uniform over their own lives |
| `kill_t` | when set, every particle still alive dies then (persistent particles, 5.11.1) |
| `life` [min, max] | life L ~ U(min, max) |
| `box` | spawn point p0 ~ U per axis, relative to the start point |
| `vel` mean, half range | v0 = mean + U(-half, +half) per axis |
| `acc` | constant acceleration (gravity, rise, wind) |
| `drag` k | dv/dt = acc - k v; with k = 0 the Euler form below |
| `size` lo/hi, `alpha` lo/hi, `rgb` lo/hi | curves on 9 knots u = 0, 1/8, ..., 1 of normalised age u = age / L, piecewise linear; per particle value = lo(u) + r (hi(u) - lo(u)), one r ~ U(0, 1) per quantity per particle (one for the three rgb channels) |
| `spin` [min, max], `angle0` [min, max] | angle = a0 + w age, a0 ~ U(angle0), w ~ U(spin); `spin.vs_angle0` gives w = k a0 + b where the two are drawn together (order 1: k about 1, one draw for both) |
| `uv` | grid g (cells of 1/g), mode single, random (one cell per particle) or animated (fps) |
| `c1`, `nrm`, `bin`, `tany`, the group's material, pass, blend and t0 | constants of the emitter, as recorded |

Motion: tau = max(0, t - the time of the particle's second frame), pos = p0 + v0 f1 + acc f2 with f1 = tau,
f2 = tau (tau + dt) / 2 without drag (dt the frame step) and f1 = (1 - e^(-k tau)) / k, f2 = (tau - f1) / k with drag k.
Where no track is long enough (particles of 1 to 3 frames) `vel` is 0 and the box comes from the first positions.
Curves of emitters whose particles never complete a life in the record fall back to the medians over all rows.

#### 5.11.3 How the fit reads the records

- **Groups**: the recorder's near groups (5.10: within 45 units of the start point, by t0 key, t1 key, material, pass,
  blend), all near draws of a group in one frame concatenated (a FakeVolume emitter is many draws), split by the
  emitter constants (5.11.1). Times from the draws' QPC, positions relative to the start point.
- **Tracker** (`fit_core.track`): per frame a Hungarian assignment of each open track's prediction (position plus
  velocity and acceleration, angle plus spin, size and alpha plus their rates) to the frame's particles, with a 'no
  partner' choice at half the gate for every track and particle (a plain rectangular assignment forces wrong partners,
  found on the synthetic tests); position is the identity, the angle, size and alpha terms are capped so that a curve's
  knee does not break a track; a two-sample track may take its launch (the third frame) at a small extra cost; three
  passes, each learning the first-step motion and the acceleration that gate the next (robust: medians and the 90th
  percentile of the launch, so that a pass's wrong links do not widen the next).
- **Fit** (`fit_core.fit_group`): births = tracks that begin after the group's first frame; burst or prewarm from the
  first frame's count against one frame of steady births and its particles' remaining life against the later lives;
  life from tracks born and dead inside the record (birth and death at the midpoints of the frames around them), the
  uniform range from mean and variance, kept inside the observed lives; drag by a grid (0 to 32 /s, a drag must cut
  the residual by 2 %), acceleration as the median of the per-track fits, then p0 and v0 per track; spin and angle0 per
  track; the curves by interpolating each complete track at the 9 knots; constants as the modal values.
- **Error** (`fit_core.evaluate`): the fitted model simulated 4 times at each run's own frame times (its mean), and
  compared with each run of the start by five relative L1 terms over the frames: particle count, mean position and
  spread (in units of the record's spread), mean size, mean alpha. **err** = the model against the runs (mean);
  **spread** = run 1 against run 2 (stock's own spread); **ratio** = err / max(spread, 0.03). A group with ratio <= 2 is
  `fitted`, above 2 `not_yet_fitted` (lead-0042: no endless tuning), `no_model` where the fit has no life, `single_run`
  for the subset's runs.

#### 5.11.4 Coverage and error

**run2** (2026-12-06 12:04:54-12:07:54 EST, 222 orders, 178 s with 16 processes at below-normal priority, fitter at
545c36751, W265; GAP START/END on 0136 #33111/#33119; the table in git is generated from it) `[C]`: of **1,925 near groups
of the lasting runs, 1,475 fitted** (err/spread <= 2; 77 %), 356 not yet fitted, 37 without a model (18 of them groups of
one or two particles), 57 single run (a group that only one of the two runs shows, 16 of them a split by emitter
constants that the other run did not make). Over the lasting groups err/spread has the quartiles 0.79, 1.03, 1.73 (90th
percentile 4.0); the fitted groups' median err is 0.19. 194 of the 220 orders with lasting groups have at least one
fitted group. By assignment the fitted groups are 313 `texture`, 113 `shader`, 1,049 `ambiguous` (5.11.5). Examples:
order 1 (dust trail, FakeVolume): rate 98.7/s, life 0.82-0.91 s, acceleration +5.1 z, no drag, spawn box +-64 x and y,
err 0.052 against stock's spread 0.048; order 2 (thrown dirt): rate 298/s, life 0.33-0.37 s, acceleration -1,022 z, err
0.081 against 0.075; order 9 (the propeller blade, persistent): err 0.0007 against 0.0009; order 161 (particles of a
frame or two): now fitted, ratio 0.62. Known weak classes: emitters whose particles fly out and stop (order 99, ratio 8.9
with a fitted drag of 6 /s; tracking breaks at the launch), long-lived smoke whose particles outlive the record (order 8,
ratio 4.6, lives 0.1-11.7 s).
*Against run1 (2026-12-06 11:09-11:13, fitter ba30ed3bd, #33049/#33056: 1,219 of 1,731 fitted, 282 without a model,
277 of them groups of one or two particles; replaced by the above, 2026-12-06 12:1x):* the new rules for small groups'
lives took the groups without a model from 282 to 37; 11 orders that had a fitted group in run1 have none in run2 (24, 51,
53, 55, 74, 91, 102, 110, 117, 198, 222): in 24, 55 and 117 the split by emitter constants differs between the two runs
(single run), in 51 and 53 the ratio moved from 1.6 to 2.02 (just over the line), in 102 and 222 one group's ratio grew
to 17-19 `[I: the kill-at-stop rule or the life range kept inside the observed lives; not investigated, no endless
tuning]`.

#### 5.11.5 The table: `C:/c5-64bit-work/5265/table/fit_table.jsonl` (outside git, D83)

(MC, 2026-12-06 18:3x: held out of git at the merge, replacing the path `render/evidence/0042/5265/fit_table.jsonl`. The table is per-effect values measured from the game's own effect files, keyed by their digests: shipping it, or committing it, would carry the game's data (D83). 4789 takes the parameters from the `.psb` fields at run time (5.11.6 is that map); the table stays the offline check of that map, regenerated by `make_table.py table`.)

One JSON line per near group of every start (lasting runs `''`/`_ag`, the subset's `_s01` and `_os`), generated by
`make_table.py table`: `order`, `file`, `kind`, `scale`, `group` (material, pass, blend and the split's sub key),
`emitter` (the first 16 hex digits of the SHA-256 of the emitter's block in its `.psb`; several when the assignment is
ambiguous), `psb` (the same of the `.psb`'s bare name), `assign` (`texture`: resolve_tex found one candidate; `shader`:
the material told FakeVolume blocks from the others; `only_emitter`; `ambiguous`; `none`), `status` and `eval` (5.11.3),
and every fitted parameter of 5.11.2 with the fit's own measures (`tracks`, `tracks_one_frame`, `pos_residual_rms`,
kurtosis, `first_count`, `births_after_stop`, `lost_quads`). Not for 4789 to ship (see the note above); offline, a row is found by digesting a block
and taking the row of that digest with status `fitted`, both runs agreeing; the parameters are the model of 5.11.2 at record
scale 1.0 in the effect's placed frame (the VisEffect's own transform included, as the records were drawn).

#### 5.11.6 The block's fields against the fit (the field-to-feature match) `[C for the counts, I for the meanings]`

Run on run1's 198 resolved, fitted emitters (one per digest) with `make_table.py fields` and two scratch searches
(constant ratio of a fitted number to one field or to a product or quotient of two fields; outputs outside git):
- **COLOR1 = the floats at block +0x1B8, +0x1BC, +0x1C0** (r, g, b in 0..1; equal to the recorded COLOR1 / 255 in 195,
  196 and 195 of the emitters) `[C]`; +0x1C4 is 1.0 in all (its alpha `[I]`).
- **+0x220 is a time multiplier** `[C for the ratios, I for the name]`: life min = +0x168 / +0x220 and life max = +0x16C /
  +0x220 (within 5 % in 35 % and 40 % of the emitters; order 1: 0.8 and 0.9 s against the fitted 0.82-0.91), rate =
  +0x1DC x +0x220 (40 %), spin = +-(+0x190 x +0x220) (the fitted spin is symmetric about 0; 20-28 %). Values of +0x220:
  1.0 (73), 2.0 (37), 1.5 (21), 3.0 (16), 0.2, 0.5, 0.7, 6.0. The other emitters' misses are not explained yet `[I: a
  second multiplier, curves, or the fit]`. *(2026-12-06 22:3x, W277, ticket 5281: explained mostly by the fit's
  estimators, not a second multiplier: 75 % / 86 % / the live count, "Why the time-scale relations miss" below.)*
- **Colour and alpha over life**: four rgba keys at +0x120..+0x15C (order 1: alpha 0.4, 0.25, 0.125, 0 against the fitted
  alpha 0.40 at birth, 0.26 at half life, 0.01 at death); the fitted peak alpha / 255 equals +0x12C (the first key's
  alpha) divided by +0x120 (its red, 1.0 in most) in 64 % `[C]`; the key times are not found (+0x188 holds 0.5 or 0.62 in 100 of 198, a middle key time `[I]`). *(Found 2026-12-06 18:0x by W267's update read: the colour keys sit at u = 0, +0x160, +0x164 and 1; +0x188 is the size curve's middle key time `[C]`.)*
- *(2026-12-06: W265's loader read (13:5x) took +0x1C8..+0x1D0 and +0x17C..+0x184 for x, y, z sizes at birth; W267's
  update read (18:0x) shows they are the minimum and maximum of three size keys over life at u = 0, +0x188 and 1, so
  W264's reading that follows stands, with +0x188 as the middle key time `[C]`.)*
  **Size over life**: two three-key rows +0x17C..+0x184 and +0x1C8..+0x1D0 (order 1: 30, 44, 16 and 30, 40, 10) match the
  fitted per-particle range (lo and hi) at birth and at half life up to one factor 1.17-1.20 in order 1 `[I]`; over all
  emitters the birth size is +0x1C8 x the VisEffect's Transform Scale x 0.50 in 33 % (TANGENT.x is half the size `[I]`).
- **Spawn and space**: +0x1FC..+0x210 hold a box (min x, y, z, max x, y, z) in the file's frame: order 1's +-37.5 x the
  VisEffect's Scale 1.7 = +-64, the fitted spawn box; the file is y-up and the VisEffect's Transform Rotation (x 90 in 121
  of the 222 cover VisEffects) turns it to the world's z-up `[C for order 1, I in general]`. The record's scale and the
  VisEffect's Scale multiply lengths (5.11.1).
- +0x1D8/+0x1DC (100, 100 in order 1; 0, 200 in order 2) and +0x1E0 (3; -250), +0x1E4/+0x1E8 (75, 80; 7.6, 7.6), +0x1EC,
  +0x1F0, +0x1F4 (1000; 250; 27 values) are not explained; +0x2A0 is 10.0 in every block. *(Corrected 2026-12-06 18:1x
  by W267's reads below: +0x1DC is the rate, +0x1E0 the gravity factor, +0x1F4 the particle cap; +0x1D8, +0x1E4..+0x1F0
  stay open.)*
So the block holds the parameters of 5.11.2 in its own units and frame; the multipliers (+0x220, the VisEffect's Scale
and Rotation, the record's scale) explain part. *(Counts above are run1's 198 emitters; run2's `fields` has 219, with
the same leading offsets, and adds: the fitted velocity half range ranks with +0x174 (rank correlation 0.76-0.81 on the
three axes), acceleration z with +0x1E0 (0.47) `[C, run2, 2026-12-06 12:1x]`.)*

**The loader read** (W265, 2026-12-06 13:21-13:46 EST, lead-0042's decision, MC-B #33080/#33269; headless Ghidra on a
copy of build 4390913's analysed project, read only; `[C]` = read in that decompile; described here in our own words, no
code or listing kept, D83) `[C unless marked]`:
- **The file is used in place.** Fork's loader takes the whole `.psb` in memory and walks the blocks from the header's
  size field (+0x0C): +0x100 is the block's size (the step to the next), **+0x104 the offset of the block's data (0x110 in
  every block, 4.)**, +0x108 a word whose low byte is the block's kind (0 = an emitter; only kind 0 has its data fixed
  up) and whose bit 0x100 marks the last block. So **an emitter's parameter set starts at block +0x110**: every field
  this section names at block +X is the parameter at X - 0x110 of the running emitter.
- **Keyframes of the emitter over the effect's time.** The running emitter points at one parameter set of 0x1FC bytes
  (+0x110..+0x30B of the block for the first key). When the emitter's track flags (a word in the emitter's track
  header, not yet tied to a block offset) say so, the parameters are interpolated each update between key i and key
  i+1 at a fraction, linearly or by a cubic with tangents. The animated parameters, by their block offset in the first
  key: +0x1DC (the rate), +0x168/+0x16C (life min/max), +0x18C/+0x190 (spin min/max), +0x194, +0x198..+0x1A0,
  +0x1A8..+0x1B0, +0x1B8..+0x1C4 (COLOR1 rgba), +0x1E0, +0x1E4..+0x1EC (a 3-vector), +0x1F0, +0x1F4. **This is the
  likeliest reason why the life, rate and spin relations of the table above hold in only 20-40 % of the emitters**
  `[I]`: the blocks larger than 1,488 bytes carry further keys, and the fit sees the parameters as they moved.
  *(Corrected 2026-12-07 15:0x by W277's read, ticket 5281, `[C]`: the track header is tied to the block: +0x248
  gives the offset of the emitter's key track inside the block, and only 27 of the 1,232 blocks carry one, none of
  them among the 219 fitted emitters; longer blocks hold other data, not further keys. So the keys are not the
  reason for the misses; "The key track" below.)*
- **The per-particle birth** (one function, called per new particle) `[C]`, with block offsets:
  - every random number is `rand() % 100` times 0.01: **a discrete uniform draw in 100 steps from min to
    min + 0.99 (max - min), made per particle and per quantity** (life, speed, spin, its sign, each size axis, one
    more pair below), so `max` itself is never drawn;
  - **life** = U(+0x168, +0x16C); a negative draw falls back to +0x16C times a constant;
  - **start point and direction** come from an emission shape chosen by the low byte of +0x1F8 (a table of nine
    shapes, kind 9 a callback of the owner; *corrected 2026-12-06 20:5x by impl-5280b: twelve entries 0-11, kind 9
    the emitter's shape slot, default the box; each shape in 5.11.8*); the direction times a **speed U(+0x170, +0x174)** is turned by the placed
    effect's 3 x 3 matrix (the VisEffect's rotation and scale, 5.11.6 above), the start point too, then offset by
    the effect's position;
  - **spin** = U(+0x18C, +0x190) with a random sign (one more draw), or always positive when flag 0x400000 of the flags
    word +0x178 is set, or always negative (drawn from -(+0x18C) down) when flag 0x200000 of +0x178 is set; flag 2 of
    the second flags word +0x308 sets the particle's running spin to 0 while keeping the draw in another slot;
  - **three size keys** = U(+0x1C8, +0x17C), U(+0x1CC, +0x180), U(+0x1D0, +0x184) times the system's scale: the size
    at birth, at the middle key and at death (the update below reads them so; flag 1 of +0x308 draws the first once
    and copies it to the other two, a constant size). *(Corrected 2026-12-06 18:0x by W267's update read: W265 read
    them as x, y and z sizes at birth; W264's first reading, a lo row +0x1C8..+0x1D0 and a hi row +0x17C..+0x184 of
    three keys, was right.)* A second pair U(+0x300, +0x304) times the same scale is drawn into the particle as well
    (its use is not read);
  - **the angle starts at the spin's own draw**: the start angle (radians) is the signed spin drawn (rad/s); flag 2 of
    +0x308 then sets the spin to 0, which leaves a random fixed angle (the "other slot" of the spin bullet below is
    this angle); this is the fit's `spin.vs_angle0` (order 1: k about 1, one draw for both);
  - **colour at birth** = the first rgba key +0x120..+0x12C;
  - **texture frame**: when flag 2 of +0x178 is set and the frame count +0x234 is not 0, the frame = round(+0x218 x
    a time value of the emitter) plus a random offset (flag 4, at time 0 only), modulo the count, or held at the last
    frame (flag 0x40000); flag 1 of +0x178 adds a random frame offset per particle;
  - flag 0x100 of +0x178: a ring offset: angle U(0, 2 pi), radius U(+0x298, +0x29C) with a random sign, on the
    file's horizontal plane (x and z), optionally along a path object (+0x28C, flags 1-2 of +0x280).
- **The tick** (W267, 2026-12-06 15:16-15:24 EST, same project, read only) `[C]`:
  - each running emitter carries a table of 13 behaviour slots (emitter update, birth, emission shape, per-particle
    hooks for drawing, a trail variant and others), filled with Fork's defaults when the emitter is made and set one
    by one through a setter by index; the game sets one slot of its own (not the update or the birth);
  - per system tick, for every running emitter, **births come first**: the birth count of the tick is made one by one;
    when the emitter moved since the last tick (and its flags allow it) the births are spread along the straight path
    from the old to the new position in up to 8 equal steps, each birth with its own fraction of the tick, and the
    birth function starts the particle's clock at that fraction times the step (so particles born in one tick do not
    share one age, and a moving emitter leaves a line, not a clump);
  - then the **emitter update**: it walks the live list, moves every particle whose age has passed its life to a free
    list (at most 8,192 a tick) and frees them, and writes one draw record per live particle: position, the particle's
    colour times the parameters at block +0x1B8..+0x1C4 (COLOR1, 5.11.6 above), its angle plus the row
    +0x1A8..+0x1B0 times a constant (a fixed angle offset per axis), its current size times the row +0x198..+0x1A0
    (a size factor per axis), its velocity, and the texture cell of its frame;
  - the keyframe step of the emitter's parameters (above) runs for every emitter of a system before this, with the
    tick's time step.
- **The per-particle update** (W267, 2026-12-06 17:47-17:50 EST, same project, read only; one function run over the
  system's particle pool once per tick with the emitter's time step `dt`) `[C]`; u = age / life:
  - **colour and alpha over life: four rgba keys** +0x120, +0x130, +0x140, +0x150 at the times u = 0, **+0x160**,
    **+0x164** and 1, linear between neighbouring keys (so +0x160 and +0x164 are the two middle key times, fractions of
    the life);
  - **size over life: three keys** per particle (the three draws of the birth above) at u = 0, **+0x188** and 1, linear
    between (so +0x188 is the size curve's middle key time, as guessed: 0.5 or 0.62 in 100 of 198 emitters);
  - **angle** += spin x dt; the texture frame from the age as at birth (frame rate +0x218, count +0x234, the flags of
    +0x178 as above);
  - **motion** (only when the emitter's motion flag is set): velocity += (F + k v) dt, where k is the parameter at
    **+0x194 (a drag coefficient, negative for drag)** and F the sum of force objects (a list in the file: count
    +0x224, list +0x228, 32 bytes each: a point, a strength, a radius and a kind: attraction or repulsion falling with
    the square of the distance inside the radius, or a random push; plus up to 8 forces the owner can put on the
    emitter); then **position += velocity x dt** with the velocity after forces and drag but **before gravity**; then
    **velocity += G x (+0x1E0) x dt**, where G is one fixed vector of Fork's, set again every tick and multiplied by
    the system's scale (the same scale as the size keys) (+0x1E0 is -250 in order 2, whose fitted acceleration is
    -1,022 world units/s^2 on z; its direction and the scale that makes up the factor 4.1 are not read `[I]`);
    flag 0x20000 of +0x178 carries the live particles along with the emitter when it moves (emitter-local particles);
    a path variant (flag 0x100 of +0x178, the ring and path of the birth) moves particles along the path object;
  - **age** += dt after the step, except: flag 0x20000000 of +0x178 freezes the age; flag 0x10000000 holds it just
    below the life (the particle never dies: the persistent particles of 5.11.1, which die only with the effect's
    stop); flag 0x100000 sets it back to 0 at the end of the life (a looping particle). A particle whose next step
    would pass its life only ages, and the emitter update frees it.
- **The emitter's time step and birth count** (W267, 2026-12-06 18:02-18:06 EST, same project, read only) `[C]`:
  - **+0x220 is the emitter's time scale**: each tick the emitter's step is dt = the system's step x +0x220, and every
    clock of the emitter (particle ages, spin, motion, the emitter's own time) runs on it; so life, rate and spin seen
    in world time are life / +0x220, rate x +0x220 and spin x +0x220, as the ratios of the table showed;
  - **steady births** = +0x1DC (the rate) x dt x two multipliers held on the running emitter (`[I]`: the owner's rate
    and detail scales), through a fractional accumulator (the whole part is born, the rest carried); when the emitter
    moved more than a set distance since the last tick, a further term proportional to the distance (times the rate
    and +0x220) is added (distance emission);
  - **bursts**: when the count at +0x214 is above 0, an interval U(+0x2F8, +0x2FC) is drawn every tick, and when the
    emitter's burst timer passes it, the births are topped up to the cap below;
  - **cap**: births never take the live count above +0x1F4 times the first multiplier (so +0x1F4 is the maximum
    particle count); flag 0x40000000 of +0x178 allows at most one birth a tick;
  - the emitter's own time advances by dt, and when it passes the emitter's end time (a field of the running emitter)
    the stop slot is called.
- Not found: **+0x1D8** (100 in order 1, 0 in order 2) is read by none of the birth, the particle update, the time
  step, the birth count and the draw records `[C for those five]`; its use is open. Also not read: the meaning of
  +0x1E4..+0x1EC and +0x1F0 (keyframed, 5.11.6 above).
  *(2026-12-07 15:0x, W277, ticket 5281: +0x1D8 is read by no Fork function at all, so the run time does not use it;
  +0x1E4..+0x1F0 are the shape inputs A-D (5.11.8). Both are in "The key track" below.)*

**Re-test** of the fields with the reads (W267, 2026-12-06 18:1x, run2's `fit_table.jsonl`, the 219 resolved fitted
emitters, one per digest; scratch `retest.py` and `gravity.py` in `C:/c5-64bit-work/0042/w267`, light, offline)
`[C, run2]`:
- time scale: life min / life max / rate / spin = field / or x +0x220 within 5 % in 38-39 % / 31-47 % / 26-30 % /
  22-25 %, the same for blocks with one key (1,488 bytes) as for blocks with more, so **extra keys alone do not
  explain the misses** (W265's lead `[I]` is weakened; the fit, shared draws and keyframes inside one key's track
  remain);
- colour keys: +0x160 and +0x164 lie in [0, 1] with +0x160 <= +0x164 in 170 of 170 emitters (most common 0.3 and 0.6,
  48); the alpha from the four keys at (0, +0x160, +0x164, 1) is within 0.10 of the fitted alpha (0..1) at every knot
  before death in 55 % (within 0.05 in 34 %);
- size keys: the fitted size / the keys' mean (rows +0x1C8.. and +0x17C.. at 0, +0x188, 1) is constant over the knots
  within 20 % in 52 % of 157 emitters, at the VisEffect Scale x 0.517 (median); +0x188 is 0.62 (48), 0.5 (46) or
  0.01 (35);
- gravity: as in 5.11.2 point 4 (acceleration grows with +0x220 squared, as a time scale must make it);
- drag: the fitted k and -(+0x194) x +0x220 agree within 25 % in 11 % of 85 emitters (72 have one of the two only): the
  fit's drag grid (0-32 /s) does not resolve Fork's linear drag `[I]`; 4789 takes +0x194;
- cap: no emitter's recorded live count exceeds +0x1F4 by more than 15 % (82 emitters with a rate and a life).
So 5.11.2's form holds with these corrections for 4789: draws are discrete in 100 steps (not continuous); size and
colour are key curves (three size keys drawn per particle, four colour keys of the emitter) at key times stored in the
block, not 9 free knots; the start angle is the spin's draw; gravity enters the position one step late; drag is
linear in the velocity `[C]`.

**Why the time-scale relations miss: the fit's estimators, not Fork** (ticket 5281, W277, account B, branch
`task-5281-time-scale`, 2026-12-06 22:2x-22:3x EST; run2's `fit_table.jsonl`, the same 219 resolved fitted emitters,
one per digest; scripts `render/evidence/0042/5281/diag_relations.py` and `retest_relations.py`, light, offline, one
process; counts only) `[C for the counts, I for the cause where marked]`. The 22-47 % above tests the fit's `min`/`max`
against the field within 5 %; that test is unfair to the fit in three ways, and with each estimator modelled the
relations hold for most emitters:
- **Life: the fit's range is clipped to the lives it saw.** `fit_core` takes the uniform range from the lives' mean and
  variance and then clips it to the observed lives plus one frame, so with few completed lives (bursts of under 20
  particles are 121 of the 208) the fitted max lies below the field's: life max is within 5 % in 10 % of the emitters
  whose field max / +0x220 lies above the observed max, against 66 % where it lies inside; the misses sit in small
  samples and bursts (hit 24 % under 20 lives, 57 % for steady emitters), not in a class of +0x220 or of block
  length. A sample-aware test (the mean life within 3 standard errors of Fork's 100-step uniform's mean plus 3 %, and
  every observed life inside [+0x168, +0x16C] / +0x220 within 3 % and 1.5 frames) holds in **157 of 208 (75 %)**
  with a frame step of 1/30 s and 147 of 208 (71 %) with 1/60 s (one emitter left out: age flags of +0x178).
- **Spin: the fit's range is the moment range of the signed spins.** Fork draws U(+0x18C, +0x190) and then a random
  sign (5.11.6), so the signed spins are two bands, +-[a, b]; their moment range is +-sqrt(a^2 + ab + b^2), which is b
  only when +0x18C = 0 (with a = b / 2 it is 1.32 b): the fit's spin is high (median ratio 1.06, 1.15 at +0x220 = 2).
  The same estimator run over Fork's draw (the 100 steps, the sign flags 0x400000 / 0x200000 of +0x178, spin 0 under
  flag 2 of +0x308, times +0x220) matches the fitted max within 5 % in **112 of 197 (57 %)** and within 5 % or 2.5
  standard errors of a uniform's spread (0.45 / sqrt(n) each) in **169 of 197 (86 %)**; of the 28 misses, 24 are
  above (4 have a spin where Fork's draw gives none).
- **Rate: the fit loses births, the field's rate stands.** The fitted rate is low (quartiles 0.83, 0.94, 0.99 of
  +0x1DC x +0x220; 20 of 65 steady emitters within 5 %). The live count tells which side is right: over 40 steady
  emitters with a record window above 1.5 lives and more than 10 particles, the maximum live count / (rate x mean life)
  has the quartiles **0.99, 1.04, 1.07 with the field's rate and life** (a maximum is at or a little above the mean),
  but 1.06, 1.10, 1.13 with the fitted rate and life. So Fork births at +0x1DC x +0x220 (the owner multipliers 1, as
  5.11.2 point 2 assumed `[I]`); the tracker misses about 6 % of the births (merged or broken tracks `[I]`).
- **The 51 life emitters the sample-aware test still rejects** (scratch `resid.py`): mostly steady emitters (34 of
  the 80 steady ones, against 17 of the 128 bursts), with the observed lives above the field's max in 22 and below its
  min in 19; their fitted mean / Fork's mean has the quartiles 0.50, 0.76, 1.04 (lives shorter than the field says in
  most). Broken tracks shorten lives and merged tracks lengthen them, both in long steady records `[I]`; a life keyed
  over the effect's time would do the same, but none of these emitters has keys ("The key track" below).
So the time scale +0x220 (5.11.2 point 1) stands for life, rate and spin; **4789 needs no second multiplier**. What
the 51 life and 28 spin emitters left over do differently is open (5.11.7).
*(Replaces, 2026-12-06 22:3x, W277: "the other emitters' misses are not explained yet" in the +0x220 bullet and the
re-test's "the fit, shared draws and keyframes inside one key's track remain"; the old shares stay above as the
naive test's.)*

**The key track, +0x300/+0x304 and +0x1D8** (ticket 5281, W277, 2026-12-07 15:00-15:04 EST: four short headless
Ghidra calls, about 4 min in all, on the read-only copy of build 4390913's project, plus W265's and W267's earlier
decompiles; nothing of the output kept, D83; block counts from the install's 1,232 blocks by
`render/evidence/0042/5281/track_counts.py`, which reads them as `make_table.py` does) `[C unless marked]`:
- **Where an emitter's keys come from.** The emitter's key track is found through its parameter set: the lookup
  (0x897420) returns the word at block +0x24C when the word at **block +0x248** is not 0. In the files +0x248 is the
  **offset of the emitter's track inside its own block**: 0 in 1,205 of the 1,232 blocks; 27 blocks (3,584 to 34,064
  bytes long) carry a track at the offset it gives. +0x24C is not 0 in every block (filled or replaced at load `[I]`).
- **How the track runs.** When the system is built (0x898140: one emitter per block, blocks with flag 0x10000 of
  +0x178 left out), an emitter with a track gets a controller (made by 0x8A82C0, the track attached by 0x8A8030) that
  holds its own copy of the 0x1FC-byte parameter set; the emitter's parameter pointer (emitter +0x164) is turned to
  that copy, and the keyframe step (0x8A56D0, 5.11.6 above) rewrites it every tick from two keys. A second route
  (0x89EBE0) attaches a track handed over by an owner callback (emitter +0x2B4) when it has keys, and a system can carry
  one track of its own (a slot of the loaded file's table) whose source is not read. The track header holds flags
  (+0x20: the value 1 loops; one bit per animated parameter from 0x100 up: linear between the keys; bit 0x1000000: cubic with
  per-key tangents where the parameter's entry in the list +0x34 asks for it), a rate (+0x24), the key count (+0x28)
  and the keys' addresses (+0x2C); **a key is a 4-byte time followed by a whole parameter set** (so a block's +0x10C
  word, 0 in every block, is key 0's time). The track clock (0x8A7D00) advances by the tick's step times the rate
  and two factors of 1.0 set at attach (not by +0x220), is held in [0, the last key's time] or wraps when looping,
  finds the key pair by the rounded clock against the keys' times and interpolates linearly in the clock between them.
- **So the keys do not explain the misses**: **none of the 219 fitted emitters has a track** (+0x248 = 0 in all of
  them); their parameters are the block's own +0x110..+0x30B all the time. For 4789 the keys matter in the 27 blocks
  only; the layout of the track data inside those blocks (the header's fields at file offsets, the tangents) is not
  decoded offline (5.11.7).
- **+0x300/+0x304**: 0 in 1,219 of the 1,232 blocks (the 13 others have +0x300 < +0x304). Only the birth (0x894970)
  reads them (no other displacement 0x300/0x304 on the block nor 0x1F0/0x1F4 on the live set in Fork's code,
  0x880000-0x8B0000): it stores one draw U(+0x300, +0x304) x +0x330 in the particle record (+0x60). No Fork function
  was found reading that slot with that displacement (the other 0x60 hits are the track, the path shape's speed and
  the emitter's property getter) `[C for the scan]`; its use stays open `[I: a draw-side value through a behaviour
  slot]`. With 0 in 1,219 blocks it cannot explain the fit.
- **+0x1D8**: no Fork function reads it (no displacement 0x1D8 on the block nor 0xC8 on the live set in
  0x880000-0x8B0000; the one 0xC8 hit, in the property getter 0x896D30, is the emitter object's own field) `[C for the
  scan]`. It is 0 in 741 blocks and equal to +0x1DC in 224: an authoring value the run time ignores `[I]`; 4789
  ignores it.

#### 5.11.7 Not verified, open

- The 11 orders that lost their fitted group between run1 and run2 (5.11.4).
- The ambiguous assignments (several emitters with equal textures in a start; 1,049 fitted groups in run2): to be decided by
  the fitted parameters against the fields above once they are settled.
- The fits are in the placed effect's world frame at record scale 1.0; 4789 needs them in the `.psb`'s frame or applies
  the VisEffect's transform as the records did (5.11.6).
- Not fitted at all: the starts without near draws (orders 23, 47, 87 of J1; the one-shots of orders 13-41 of J3) and the
  capped ones (81, 104, 196, 197: particles outlive the 12 s die-out).
- Every `[I]` above. *(Uniform draws: read in Fork since 13:4x, discrete in 100 steps, 5.11.6.)*
- Not read in Fork (W267, 2026-12-06 18:1x): the emission shapes of +0x1F8 (nine kinds), gravity's fixed vector
  (direction, size), the owner multipliers on rate and cap, +0x1D8, +0x1E4..+0x1F0, the second size pair
  +0x300/+0x304, the layout of the effect-time keys per block; and why the time-scale relations hold in only 22-47 %
  of the emitters (not the extra keys, 5.11.6 re-test).
  *(2026-12-06 19:1x, impl-5280: the shape dispatch, the second byte of +0x1F8 and where G lives are now described in
  5.11.8; each shape's body and G's values stay open there.)*
  *(2026-12-06 20:5x, impl-5280b: each shape's body and G = (0, 0, 1) are read, 5.11.8; open there: the second byte's
  reader, the per-axis scale +0x338..+0x340, and the fit's 1.17 gravity factor.)*
  *(2026-12-07 15:0x, W277, ticket 5281: the time-scale question is answered (the fit's estimators, 5.11.6 "Why the
  time-scale relations miss"); +0x1D8 is unused by the run time; +0x1E4..+0x1F0 are the shapes' A-D (5.11.8); the
  key layout per block is read (+0x248, 5.11.6 "The key track"). Left open from this item, below.)*
- Open after ticket 5281 (W277, 2026-12-07):
  - the 51 life and 28 spin emitters the sample-aware tests still reject (5.11.6): broken or merged tracks are the
    candidate `[I]`; a check would rerun the tracker on a few of them, not a further EXE read;
  - the fit's lost births (about 6 %, the live-count test of 5.11.6): which tracker step loses them `[I]`;
  - the 27 blocks with a key track: the track data's own layout inside the block (header words and key list at file
    offsets, tangents) is not decoded, and the source of a system's own track (the loaded file's slot) is not read;
    no fitted emitter has a track, so the check of 4789's keys against stock needs records of those effects;
  - the reader of the particle slot that holds the draw U(+0x300, +0x304) (13 blocks with a non-zero pair);
  - the owner multipliers on rate and cap stay `[I: 1]`; the live-count test agrees with 1 within its spread.

#### 5.11.8 The emission shapes (+0x1F8) and gravity's fixed vector (ticket 5280, impl-5280, account B, branch `task-5280-shapes-gravity`, 2026-12-06)

**Status 2026-12-06 20:5x EST: complete (impl-5280b, successor of impl-5280).** Read from build 4390913 by four short
headless Ghidra calls on the project copy `C:/c5-64bit-work/5265/ghidra` (read-only, no analysis; 2026-12-06
20:42-20:46 EST, about 4 min in all; outputs in scratch, never committed, D83), plus W265's and W267's earlier decompiles.
Marked `[C, decompile]` where the function was read. Addresses are build 4390913's (D202: no address of build 26577625
here). Part 1 (impl-5280, 19:14, from the earlier decompiles only) is folded in; its `[I]` guesses about the fields are
replaced below (trace at the end).

Notation. The shapes read the emitter's live parameter set (a pointer at emitter +0x164; its offsets are block offsets
less 0x110, so its +0xD4..+0xE0 are the block's **A = +0x1E4, B = +0x1E8, C = +0x1EC, D = +0x1F0**; that the
keyframes of 5.11.6 act on these four is `[I]`). Every random number is `rand() % 100` x 0.01 (u in 0, 0.01, ..., 0.99,
5.11.6), drawn in the order given. phi = 2 pi u. k = (kx, ky, kz) is a per-axis scale of the emitter (+0x338, +0x33C,
+0x340): 1.0 from the emitter's creation; its setter (0x896C30) has no direct caller, so k stays 1 for the game's
effects `[C for the default, I that nothing else sets it]`. The shape writes a start point p (relative to the emitter)
and a unit direction d into two 3-vectors it is given; the birth then multiplies d by the speed U(+0x170, +0x174) and
turns p and the velocity by the placed effect's matrix (5.11.6). All coordinates below are **Fork's file frame, y up**:
the ring of 5.11.6 lies in x and z; under the usual VisEffect Rotation (90, 0, 0) file y becomes world z.

**The cone direction** (shapes 0, 2, 4, 6, 8) `[C, decompile]`: draw phi, then r = u x D; d = (r cos phi, **10**,
r sin phi) normalised. So a cone about file +y whose edge leans atan(D / 10) from the axis; r is uniform in radius
(not in area), so directions crowd toward the axis. D = 0 gives straight up. **The radial direction** (shapes 1, 3, 5,
7, 10, 11): d = p normalised (outward from the emitter; p = 0 leaves d = 0).

| +0x1F8 low byte | Function | Start point p (draw order) | Direction | Blocks (of 1,162) / fitted groups |
|---|---|---|---|---|
| 0 | 0x8A1A00 | **box**, centred: x = (u1 - 0.5) A kx, z = (u2 - 0.5) B ky, y = (u3 - 0.5) C kz (A wide in x, B in z, C high) | cone | 424 / 142 |
| 1 | 0x8A1C50 | **ellipsoid surface**: t = pi u1, s = 2 pi u2; x = A kx sin s cos t, z = B ky sin s sin t, y = C kz cos s (not area-uniform) | radial | 38 / 19 |
| 2 | 0x8A1E20 | **cone surface**: h = u1 B ky (height on y), phi = 2 pi u2; x = A kx (1 - h / (B ky)) cos phi, z = C kz (1 - h / (B ky)) sin phi; base ellipse A x C at y = 0, apex at y = B; with abs(B ky) <= 1e-4 the point is (0, h, 0) | cone | 96 / 35 |
| 3 | 0x8A2080 | **cylinder surface**: y = u1 B ky, phi = 2 pi u2; x = A kx cos phi, z = C kz sin phi | radial | 116 / 57 |
| 4 | 0x8A2220 | the box of shape 0 (the same code) | cone | 10 / 0 |
| 5 | 0x8A2470 | **ellipsoid fill**, one radius draw per axis: x = u1 A kx sin s cos t, z = u2 B ky sin s sin t, y = u3 C kz cos s, with t = pi u4, s = 2 pi u5 | radial | 1 / 0 |
| 6 | 0x8A2690 | **solid cone**: rx = u1 A kx, rz = u2 C kz, H = u3 B ky + 1e-5, h = u4 H, phi = 2 pi u5; x = rx (1 - h / H) cos phi, z = rz (1 - h / H) sin phi, y = h (H near 0: x = z = 0) | cone | 1 / 0 |
| 7 | 0x8A2940 | **disc x height**: x = u1 A kx cos phi, z = u2 C kz sin phi, y = u4 u3 B ky (product of two draws: crowded at the base), phi = 2 pi u5 | radial | 9 / 6 |
| 8 | 0x8A2B30 | **point**: p = 0 | cone | 389 / 149 |
| 9 | none (table entry 0) | the emitter's own shape slot (+0x284, 5.11.6): default 0x8A1A00, the box of shape 0 | (the slot's) | 10 / 0 |
| 10 | 0x8A2C80 | **spherical cap surface**, radius R = A kx: a = u1 B ky x pi/180 (B in degrees, the azimuth's range: 360 = full turn), b = u2 C kz x pi/180 (C in degrees, the cap's half angle from +y); x = R sin b cos a, z = R sin b sin a, y = R cos b | radial | 67 / 18 |
| 11 | 0x8A2E60 | **spherical cap fill**: as 10 with one radius draw per axis, all from A: x = u1 A kx sin b cos a, z = u2 A kx sin b sin a, y = u3 A kx cos b (draw order: u1, u2, u3, a, b) | radial | 1 / 0 |

- **The table** at **0xC9ECBC** has 12 entries (0-11) `[C, the data]`: entry 9 is 0 (a null), entries 0 and 4 hold
  the same function, and the words after entry 11 are text (the table ends there). Values above 11 do not occur in the
  files.
- **The dispatch** (the birth 0x894970; and a second copy of it at 0x895630, which has no direct caller, so it sits in a
  slot table `[I]`) `[C, decompile]`: flag 0x8000 of +0x178 calls the path shape 0x89F780 (below); else kind 9 goes to
  the emitter's shape slot and every other kind to its table entry, with (emitter, start point out, direction out).
  The birth also routes to the slot when the running emitter's flag 0x80 (emitter +0x100) is set. *(Correction
  2026-12-06 20:5x, impl-5280b: part 1 said the table's shapes return the direction in a way the decompiler did not
  show; they take it as their third argument like kind 9.)*
- **The path shape (flag 0x8000 of +0x178; 0x89F780)** `[C, decompile]`: driven by the word +0x280 and a point list of
  the file (+0x28C, two 3-vector lists): +0x280 = 0 gives p = 0 and d = 0 (no velocity); value 2 (without 1): a random
  entry i of the first list plus u times the second list's entry i + 1 (a point along a segment); value 1: the same
  point plus a ring offset of radius U(+0x298, +0x29C) with a random sign, at an angle u x 6.282 rad, turned by the
  three angles stored in the second list's entry (5.11.6's ring and path); other non-zero values write nothing. In
  both drawing cases the "direction" is (0, 0.1 x +0x170 + u (+0x174 - +0x170), 0), not normalised `[C]`; the birth
  then multiplies it by the speed draw as for every shape, so the speed enters twice; whether that is intended is not
  read `[I]`. No fitted group uses flag 0x8000.
- **The second byte of +0x1F8 (bits 0x100 and 0x200; 450 blocks)** `[C]`: not read by any shape or by the birth.
  The emitter's draw-header writer (0x8939A0, once per emitter per tick) copies it, shifted down to 0-3, into the
  header beside +0x178, +0x21C, +0x23C and the emitter's matrix: a **draw-side mode of the emitter** (by its place a
  billboard or orientation choice `[I]`; the header's reader is not read). A scan of the whole program for the
  scalar 0xE9 (a byte read of +0x1F9 through the parameter set) finds none in Fork's code (0x880000-0x8B0000) `[C]`.
  Among fitted emitters: second byte 1 in 124, 0 in 94, 2 in 1 (219 distinct).
- **Gravity's fixed vector G** `[C, decompile and data]`: three floats at **0xC9EC9C..0xC9ECA4** hold (0, 1, 0) in the
  file's data, but the particle system's init (0x8F7F20, the `ParticleSystem` set-up of `FForkPSystem.cpp`) overwrites
  them through their only writer (0x893860) with **(0, 0, 1.0)** (1.0 = the constant at 0x9F72F4) every time a system
  is made. So for every effect of the game **G = (0, 0, 1)**: +z of the particle frame, which is the frame after the
  placed effect's matrix (the start point and the velocity are turned at birth, G is not), so **world up**. Each tick
  the emitter copies G and multiplies it by **+0x330** (0x896130 and 0x89B2D0); the particle update adds
  G x +0x330 x (+0x1E0) x dt_e to the velocity after the position step (5.11.2 point 4). Sign: +0x1E0 < 0 falls
  (order 2: -250).
- **+0x330, the emitter's scale** `[C, decompile]`: 1.0 at creation; the system's placement (0x903A00, called with a
  placement record and its uniform scale, the record's field +0x40) builds a scaling matrix of that scale times the
  placement matrix for the system and writes the same scale into +0x330 of every emitter of the system (through
  0x89A930 and 0x896C10). The size keys are multiplied by it at birth (five multiplications in 0x894970: the three
  size keys and the second pair). That this scale is the VisEffect's `Scale` is `[I]` (both scale the sizes alike).
  +0x334 and +0x344 have their own setters (0x896C60, 0x896C80), used by the emission and the update (5.11.6), not by
  G; +0x334 is 1.0 at creation, **+0x344 is 0.0** (the moved-births and distance-emission threshold, 5.24 item 6).
  *(Corrected 2026-12-08 by W301, ticket 5374, from the init 0x89AB50; replaced "1.0 at creation" for both.)*
- **So the acceleration in world time** is az = +0x1E0 x s x +0x220^2 (s the placement scale; +0x220 enters twice
  through dt_e, 5.11.2 point 1) `[C for the form]`: the read gives **factor 1.0** where the fit's median is 1.17.

**The offline check** (impl-5280b, 2026-12-06 20:5x, `check.py` in scratch over impl-5280's `tally.jsonl`: run2's
fitted single-assigned emitters, 5.11.5; light, one process) `[C, the table]`:
- Box (shapes 0 and 4 predicted, only placements with Rotation (90, 0, 0), widths x S): shape 0 matches the fitted
  box within 0.6-1.4 on every axis in **40 of 44** emitters (median width ratio 0.99). Shape 8 (a point): the fitted box
  stays below 2 units plus the first frame's travel in **37 of 41**.
- Direction: the fitted mean velocity points mainly along world +z (the cone about file +y) in 19 of 24 (shape 0),
  7 of 9 (shape 2) and 22 of 27 (shape 8) of the emitters with a speed and five or more tracks.
- Radial shapes 1, 3 and 10 (radial speeds 80-1,000 at large): the fitted box is set by the first frames' travel, not
  by the shape (median ratios 23, 3.6, 3.0), so no clean test; among the slow ones (speed x S x 0.1 s under a quarter of
  the shape's size) shape 3 matches in 2 of 3 (ratios 1.1-1.5). Shape 2's slow emitters fit a per-axis box of 0.3-0.9
  of the base width (4 of 10 within 0.6-1.4), as a cone surface's points, crowded toward the apex, give; shape 7:
  1 of 3. Shapes 4, 5, 6, 9, 11: no fitted group.
- Gravity: over 116 emitters without force objects, az / (+0x1E0 x S x +0x220^2) has quartiles 0.88, **1.17**, 1.47;
  within 25 % of 1.0 in 39, of 1.17 in 58. G itself is exactly 1, so the remaining 1.17 is not G: candidates are the
  effect-time keys of +0x1E0 (5.11.6), the placement scale against the VisEffect Scale, and drag (+0x194) in the fit's
  form `[I]`. 4789 should use G = (0, 0, 1) x +0x330 x +0x1E0 (the read) and keep the table's acceleration as the check.

Open: the reader of the draw header (the second byte's meaning), what sets k (+0x338..+0x340) if anything, the path
shape's non-normalised "direction" (flag 0x8000, unused by fitted groups), whether the keyframes act on A-D, and the
1.17 (above).

*(Trace 2026-12-06 20:5x, impl-5280b: replaced part 1's `[I]` reading of the fields: "+0x1E4..+0x1EC and +0x1F0 look
like the shapes' dimensions" is now `[C]` (A, B, C, D above); "the box +0x1FC..+0x210 looks like a bounding box, not a
shape input" holds: no shape reads it. Part 1's "G = three floats in Fork's data, values not read" is replaced by
G = (0, 0, 1) set by the system's init.)*

### 5.12 The particle simulation as built (ticket 4789, E4; W269 and W272, account B, branch `task-4789-particle-simulation`, 2026-12-06)

The per-emitter simulation of 5.11.2's final model, written only from this file's description (5.11.2 and the reads of
5.11.6; D83): `render/include/c5r/effects/particles.h`, `render/src/effects/particles.cpp` (in `c5render`), tests
`render/tests/effects/test_particles.cpp`, the offline tool `render/tools/effects/particles_tool.cpp`
(`c5r_effects_particles`) and the offline check `render/tools/effects/particle_check.py`. Every parameter comes from the
emitter's block of the `.psb`, read at run time; no value of 5265's table or of 4788's records is in the code, the
tests or the repository (MC #33852, lead-0042 #33866: the table and the records are the offline check only, and the
check's per-emitter output stays in `C:/c5-64bit-work/4789/check/`). Marks: `[C]` as read in 5.11.6 (W265's and W267's
marks, carried over), `[L]` measured here (named run), `[I]` a choice of the code where the read is silent.

#### 5.12.1 How the code maps the description

- **Decode** (`decodeEmitter`): the block offsets of 5.11.6's field table (`psbf::` in the header), the first key of
  the parameter set only (the layout of further effect-time keys is not read: one key, 5.11.7). Refused with a code
  (`BadLayout`, the field named): any decoded float not finite, a negative rate or cap, a time scale of 0 or below,
  colour key times or the size key time outside [0, 1], a cap above 65,536, more than 64 force objects or a force list
  outside the block, more than 4,096 frames; `Truncated` below +0x30C. Kept as written, because the install holds
  them `[L, 2026-12-06 survey and the install test]`: ranges with max below min (burst intervals 180 .. 123: Fork's draw
  min + u (max - min) is defined for them) and colour key time 1 after key time 2 (11 blocks: 0.5 / 0.4 and
  0.747 / 0.727; the middle segment is then empty `[I]`). The force list's offset is counted from the parameter set's
  start, +0x110 (`[I]`: +0x228 = 0x3A0 + 0x120 x slots in 854 blocks, effects-formats.md 16.2, which with +0x110 is
  the end of the slot array); a force object's field order (point, strength, radius, kind) is `[I]`.
- **Random numbers**: our own stream per emitter (splitmix64-seeded xorshift64*, seeded by the caller), not the CRT's
  `rand()`; every draw is Fork's discrete form `(next % 100) x 0.01` of the range `[C]`. Same seed, same block, same
  placement and the same dt sequence give bit-identical draw records (test `simulation_is_deterministic_for_a_seed`).
- **Tick** (`ParticleEmitter::tick(dt)`, world seconds): dt_e = dt x +0x220 `[C]`; births; the per-particle update over
  the pool; the emitter update (free particles whose age reached their life, one draw record per live particle) `[C
  for each part; I for the update's place between births and records, which the read does not order]`. dt 0 is a
  redraw (no birth, no motion). A refused dt (NaN, infinite, negative) changes nothing.
- **Births** `[C]`: +0x1DC x dt_e x the owner's rate multiplier (1 `[I]`) through a fractional accumulator (with a
  1e-6 tolerance so that k ticks of 1/k s reach a whole birth `[I]`); distance emission as a seam (constant not read,
  off unless set); bursts by one of two rules (5.12.3); the cap floor(+0x1F4 x the cap multiplier); flag 0x40000000
  one a tick; at most 8,192 a tick `[I]`. A moved emitter spreads the tick's births along its straight path in up to 8
  equal steps, the birth at fraction f of the path with age (1 - f) dt_e (`[C]` for the spread and the sub-tick ages;
  `[I]` that the old position's birth is the oldest; the read says "the fraction times the step").
- **Birth draws** in the read's order `[C for each draw; I for the order of shape, ring and frame draws]`: life
  U(+0x168, +0x16C) (a negative draw: +0x16C, the read's constant taken as 1 `[I]`); the shape's point and direction
  (5.12.6 since 5285; 4789's seam: 5.12.2); speed U(+0x170, +0x174); spin U(+0x18C, +0x190) with the sign rules of +0x178 (a random sign split at one
  half `[I]`); start angle = the signed spin; +0x308 flag 2: spin 0; three size keys U(+0x1C8.., +0x17C..) x the
  system scale, +0x308 flag 1 one draw for all; the second pair +0x300/+0x304 drawn and unused; the ring (flag 0x100:
  angle U(0, 2 pi), radius U(+0x298, +0x29C) with a random sign, on the file's x and z; a ring along a path object
  (+0x280 flags 1-2) is counted and not applied); frame offsets (flags 4 and 1). Point and direction x speed are turned
  by the placement's 3 x 3 and offset by the effect's position (or the point on the emitter's path).
- **Update** `[C]`: a particle whose step would pass its life only ages; otherwise angle += spin dt_e; motion (the
  emitter's motion flag, whose field is not read: on by default `[I]`): v += (+0x194) v dt_e (force objects not applied,
  counted), pos += v dt_e, v += G x system scale x (+0x1E0) dt_e; then age += dt_e with flag 0x20000000 frozen,
  0x10000000 held just below the life (dies at `stop()`), 0x100000 looping. Colour: linear in the four keys at
  0, +0x160, +0x164, 1; size: linear in the particle's three keys at 0, +0x188, 1, both at u = age / life after the
  step `[I: the age used]`. Flag 0x20000: particles move with the emitter by its translation `[I]`.
- **Draw record** (`ParticleDraw`, for E5 / 4790): world position and velocity, size x the row +0x198..+0x1A0 per axis
  (the quad's TANGENT.x is half of x, 5.11.2), the particle's own angle (TANGENT.z), the row +0x1A8..+0x1B0 in radians
  per axis (the row holds degrees on the install: 90, 270, -45; x pi / 180; its x is TANGENT.y, 5.13), rgba of the keys
  and the tint COLOR1 separately (the read multiplies them), the frame (an index into the block's texture slots), age,
  life and a birth serial. *(Corrected 2026-12-06 22:4x, ticket 4790, W276, at the source in particles.cpp with
  test_particles' draw_record_rows failing first: the angle no longer adds the row. Replaced: "angle + the row
  +0x1A8's x in radians `[I]`". Evidence 5.13: TANGENT.y = the row in 223 of 223 emitters, and the captured start
  angle (fit table `angle0`) holds no row in 22 of 22 rows with the row non-zero.)*
- **Frames** `[C for the flags; I for the time]`: with flag 2 and +0x234 above 0, round(+0x218 x the particle's age)
  plus the offsets, modulo the count, or held at the last with flag 0x40000.

#### 5.12.2 The seams for what is not read (follow-up 5280)

**Current state (ticket 5285, W274, 2026-12-06 21:5x EST): the shapes and G are wired from 5.11.8; see 5.12.6.** The
two bullets "Shapes" and "Gravity's vector G" below describe 4789 as merged (f2158eda3) and are kept as its record.
*(2026-12-06, 5285: 4789's +0x1FC box fallback and its `SimCounters::boxEmpty` are gone, because no shape reads +0x1FC
(5.11.8); a block with the files' empty box (min above max) now births at its shape's point, tested in
`box_ring_and_placement`. `Placement::gravityKnown` and `SimCounters::gravityUnknown` are gone too: G is (0, 0, 1) by
default.)*

- **Shapes** (4789, replaced by 5.12.6): the low byte of +0x1F8 takes 12 values on the install, not 9 (1,162 distinct blocks of 360 `.psb`,
  2026-12-06 `[L]`): 0 420-424, 8 389, 3 116, 2 96, 10 60-67, 1 38, 9 10 (the owner callback `[C]`), 4 10, 7 9, 5, 6
  and 11 one each (the two counts are the scratch survey's and the install test's, which reads the archives through
  `GameFiles` with its override order); bits 0x100 and 0x200 of the word are set in 450 blocks (meaning not read).
  `shapeIsRead()` is false for every kind; a birth then takes the box +0x1FC..+0x210 per axis and the file's +y as its
  direction, counted (`SimCounters::shapeFallback`) and logged once; `SimOptions::strict` refuses the emitter
  (`Unsupported`). A read shape replaces one function. An axis whose box is empty (min above max: the files' 100000 ..
  -100000, 5.11.8) gives the point 0 on that axis, counted (`SimCounters::boxEmpty`) `[I]`; the draw is still made, so
  the order of draws is unchanged (W272, 2026-12-06 21:0x: before this, such emitters, many of the burst ones, were
  scattered 1e5 units and the check's position terms ran into the thousands, 5.12.5).
- **Gravity's vector G** (4789, replaced by 5.12.6): a required input (`Placement::gravityKnown`, `gravity`); unset,
  the emitter runs with G = 0, logs "gravity unknown until 5280" once and counts the ticks; strict refuses.
- **Follow-up**: 5280 has since read the shapes' bodies and G (5.11.8: G = (0, 0, 1) x +0x330, then x +0x1E0 in the
  update). Filling the shape functions and the gravity input from 5.11.8 is a follow-up of its own (lead-0042, 21:0x);
  in 4789 both stay seams. The check's arm with `--gravity 0,0,1` (5.12.5) is the only use of 5.11.8 here.
- Also open: the owner's rate and cap multipliers (1), distance emission's constant, the force objects' layout and
  forces, the path object, +0x1D8, the effect-time keys, prewarm (the tool's `--preroll` stands in `[I]`).

#### 5.12.3 Bursts: two readings

The read says that with +0x214 above 0 an interval U(+0x2F8, +0x2FC) is drawn every tick and, when the burst timer
passes it, the live count is topped up to the cap. On the install 738 of 1,162 blocks have +0x214 above 0, 718 of them
with the interval 0 .. 0 and 525 with rate 0 `[L, survey]`: read literally they hold the cap every tick. Both readings
are built (`BurstRule::TopUpToCap`, as read; `TopUpToCount`: up to +0x214, once at the start when the interval's max
is 0, else every interval). **The default is `TopUpToCount`** (W272, 2026-12-06 21:0x, by the offline check 5.12.5:
with it the burst classes' peak live count equals the records' in the median and the count term is about 0.01; read
as `TopUpToCap` the medians of the peak are 14 and 31 times the records' and of the count term 12 and 20, for the
FakeVolume and the other burst emitters) `[I: the check decides, the read
is not re-done]`. *(Replaced: "TopUpToCap, as read, the default".)* The tool's and the check's `--burst` default to
`count`; `--burst cap` keeps the literal reading.

#### 5.12.4 Tests

`render/tests/effects/test_particles.cpp`, 23 tests (30 since 5285: the shape and gravity tests of 5.12.6 replace
gravity_unknown_is_counted_logged_and_refused_under_strict): decode of every field and of force objects; every refusal with
the output reset; every truncated length; the discrete draws (all 100 steps, max never drawn); determinism; births by
the accumulator, time scale and rate multiplier; cap, cap multiplier, one a tick, the per-tick budget; both burst
rules; stop and held particles; life on the draw grid and in world time; spin signs and start angle; the size keys
(exact and with the system scale and size row) and the one-draw flag; the colour keys at their times and with inverted
key times; motion against the closed recurrence with drag and gravity, motion off, the motion delay; gravity unknown
and strict; box, ring and placement; births along a moving path and emitter-local particles; age freeze and loop;
frames (animated, held, random); the draw record's rows; force objects counted; every init and tick refusal; and the
install test (every `.psb` of `C5R_GAME_DIR` decoded and each emitter run 1 s; without the variable the test skips,
which fails the run). Failing-first: `render/evidence/0042/4789/failing-first.txt` (the stub: 23 run, 1,893 failed
checks, exit 1). Results `[L, 2026-12-06, workstation]`: plain 23 run, 0 failed, 0 skipped, `render/build.py` exit 0
(19:0x), install: 360 `.psb`, 1,162 blocks, 0 refused, 1,162 ran; ASan (MSVC `/fsanitize=address`, the whole render
tree, 19:13): the canary reported its overflow, test_particles passed, 0 ASan reports, exit 0. Again at 0485ea399
(W272, with the empty-box case in `box_ring_and_placement` and the burst default in `bursts_by_both_readings`): plain
21:0x, 23 run, 0 failed, 0 skipped, install 1,162 blocks 0 refused, exit 0; ASan 21:2x, canary reported, 0 ASan
reports, exit 0. The error paths of the check script: `render/tools/effects/test_particle_check.py`, 5 passed, exit 0
(W272, 20:0x).

#### 5.12.5 The offline check `[L, 2026-12-06 20:58-21:16 EST, workstation, W272]`

`particle_check.py` at 0485ea399 with `c5r_effects_particles` of the same commit (plain build), 4 seeds per run,
`--jobs 8` below normal, one plain GAP 4789 on 0136; inputs: run2's table and the three sweep jobs of 5.11 (read
outside git); outputs in `C:/c5-64bit-work/4789/check/{a2_read,b2_grav,c2_cap,d2_delay2}` (summary.json and the
per-row sim_check.jsonl, about 4 min an arm). Every arm: **426 rows selected (the fitted lasting groups with one
assigned emitter), 426 checked, 0 skipped, 0 errors, exit 0.** ratio = err / max(stock's spread, 0.03) as in 5.11.3;
"fit" is 5265's own ratio for the same rows; "<= 2" counts the rows within the fit's own limit.

Arm a2 (the code's defaults: burst `TopUpToCount`, gravity unknown, so G = 0, no motion delay), ratio quartiles:

| Class (shader / start) | n | ratio q1, median, q3 | fit q1, median, q3 | <= 2 |
|---|---|---|---|---|
| all | 426 | 1.80, 2.95, 5.58 | 0.80, 0.96, 1.18 | 124 |
| FakeVolume / burst | 63 | 1.88, 2.42, 3.38 | 0.76, 0.89, 0.99 | 19 |
| FakeVolume / steady | 49 | 3.18, 4.17, 8.85 | 1.00, 1.10, 1.53 | 5 |
| FakeVolume / prewarm | 3 | 2.57, 2.57, 4.57 | 0.84, 0.84, 1.36 | 0 |
| other / burst | 189 | 1.60, 2.79, 4.18 | 0.76, 0.91, 1.22 | 68 |
| other / steady | 88 | 1.52, 4.15, 15.9 | 0.87, 0.99, 1.17 | 27 |
| other / prewarm | 15 | 2.95, 4.48, 8.42 | 0.83, 0.87, 0.96 | 3 |
| other / persistent | 19 | 2.86, 2.94, 5.04 | 0.05, 0.96, 1.28 | 2 |

The five terms' medians over all rows: count 0.015, mean position 1.15, spread 0.49, size 0.26, alpha 0.12. The peak
live count equals the records' in the median of every class but persistent (count term 0.43 there: not looked into).
The error is mostly where the particles are: the shapes and G are seams (5.12.2), and the position terms carry it.

- **b2, `--gravity 0,0,1`** (5.11.8's G; the tool multiplies it by the system scale, then x +0x1E0): all 1.65, 2.87,
  5.28, 136 within 2; FakeVolume / steady 2.47, 3.66, 7.09 (spread term 0.54 -> 0.07), FakeVolume / burst 1.32, 2.25,
  2.90 (27 within 2); other / steady unchanged (median 4.15), other / prewarm worse (median 4.48 -> 5.23). Gravity
  helps the rising FakeVolume smoke; the rest waits for the shapes.
- **c2, `--burst cap`** (the literal reading): all 5.04, 16.0, 27.5, 35 within 2; FakeVolume / burst median 16.0 and
  other / burst 22.0 (peak count 14 and 31 times the records', count term 12.3 and 19.6). This chose the default (5.12.3).
- **d2, `--motion-delay 2`** (5.11.1's two still frames): all 1.87, 2.89, 5.77, 119 within 2: no clear change; the code
  keeps the read's order (delay 0) `[I]`. *(2026-12-10, 5404: stock has no motion delay; its "two still frames" are
  zero start velocity under position-first integration, which delay 0 reproduces, 5.25's 5404 note.)*
- *Before the two fixes of W272 (first set, 20:39-20:56, same arms with the cap rule as default and the 1.17 factor for
  gravity): 226 of 426 rows checked, 200 skipped as "group key ambiguous" (the table's group names material, pass and
  blend but not the texture; the check now also compares the row's texture size, format and mips), and the burst
  classes' ratios in the thousands from the empty spawn box (5.12.2). Replaced by the above.*

Not verified here: the shapes and G in the code (follow-up of 5280), prewarm (the tool's pre-roll of one mean life
`[I]`), the persistent class's count term, the effect-time keys (one key only). *(2026-12-06, 5285: the shapes and G
are now in the code and checked, 5.12.6.)*

#### 5.12.6 The shapes and G wired (ticket 5285, W274, account B, branch `task-5285-particle-seams`, 2026-12-06)

**The code** (from 5.11.8 only, D83; `ParticleEmitter::shapeOf` in `render/src/effects/particles.cpp`):
- **Decode**: A, B, C, D = +0x1E4, +0x1E8, +0x1EC, +0x1F0 (`EmitterParams::shapeA..shapeD`; not finite: refused, the
  field named). +0x1FC..+0x210 is still decoded and read by nothing.
- **The twelve kinds** of +0x1F8's low byte, each as 5.11.8's table, its draws in the table's order `[C]`; the cone
  direction (kinds 0, 2, 4, 6, 8) draws phi and r after the point's draws `[I: the read gives no order between them]`;
  the radial direction (1, 3, 5, 7, 10, 11) is p normalised (p = 0: d = 0). Kinds 0 and 4 are one function; kind 9 is
  the emitter's shape slot with its default, the box of kind 0 (no other slot value is modelled). Kind 2 draws phi also
  when abs(B) <= 1e-4 `[I]`; kind 6's "H near 0" is abs(H) < 1e-6 `[I]`. k (+0x338..+0x340) is 1 and not an input.
  Kinds above 11 (not in the files): point 0, direction +y, counted (`SimCounters::shapeFallback`), logged once;
  Strict refuses them. The direction is multiplied by the speed draw and turned by the placement as before.
- **Flag 0x8000 of +0x178** (the path shape, replacing the kind): +0x280 = 0: p = 0, d = 0 `[C]`; values with bit 1
  or 2: the point list (+0x28C) is not read, so p = 0 and d = (0, 0.1 x +0x170 + u (+0x174 - +0x170), 0) as read
  (one draw `[I]`), counted (`SimCounters::pathShapeNotApplied`), logged once, refused under Strict; other values
  write nothing (p = d = 0) `[C]`. No fitted group and no checked row uses it.
- **G**: `Placement::gravity` defaults to (0, 0, 1), world up, not turned by the placement; the update adds
  G x `systemScale` (+0x330) x +0x1E0 x dt_e after the position step `[C]`. The caller may override G (other world
  frames, the check's arms); `gravityKnown`, `gravityUnknown` and Strict's gravity refusal are gone. The tool's
  `--gravity` overrides the default; `--gravity 0,0,0` switches it off.
- **Tests** (`render/tests/effects/test_particles.cpp`, 30): new gravity_is_world_up_by_default and one test per shape
  pair (box kinds 0/4/9 with the cone direction and D = 0; ellipsoid 1/5; cone 2/6 with B about 0; cylinder 3 and disc
  7; point 8 and caps 10/11), each against Fork's discrete draws replayed from the seed in the read's order, plus
  property checks (on the surface, inside, within the cone's edge, within the cap); kinds above 11 and Strict; the path
  shape. box_ring_and_placement now places kind 0's box and checks that the files' empty +0x1FC box (100000 ..
  -100000) births at the shape's point. Failing first: `render/evidence/0042/5285/failing-first.txt` (the final header
  and tests on a stub with the old box fallback and no gravity: 30 run, 12 failed, 524 failed checks, exit 1).

**Results** `[L, 2026-12-06 21:40-22:13 EST, workstation, W274; plain build C:/c5-64bit-work/5285/rb]`: plain
test_particles 30 run, 0 failed checks, 0 skipped, `render/build.py` exit 0; install: 360 `.psb`, 1,162 blocks,
0 refused, 1,162 ran 1 s (kinds 0 424, 1 38, 2 96, 3 116, 4 10, 5 1, 6 1, 7 9, 8 389, 9 10, 10 67, 11 1).
ASan (MSVC `/fsanitize=address`, the whole render tree in a new tree C:/c5-64bit-work/5285/ra, 22:0x-22:13): the
canary reported its overflow, test_particles passed, 0 ASan reports, exit 0. `test_particle_check.py` 5 passed, exit 0
(the check script is unchanged).

**The offline check** `[L, 2026-12-06 21:45-22:1x EST, workstation, W274]`: `particle_check.py` (unchanged) with
`c5r_effects_particles` of the branch, 4 seeds, `--jobs 8` below normal, one plain GAP 5285 on 0136; inputs as in 5.12.5
(read outside git); outputs in `C:/c5-64bit-work/5285/check/<arm>`. Every arm: **426 rows selected, 426 checked,
0 skipped, 0 errors, exit 0**; in every row `shape_fallback` and `path_shape_not_applied` are 0.

Arm a3 (the code's defaults: the shapes, G = (0, 0, 1), burst `TopUpToCount`, no motion delay), ratio quartiles:

| Class (shader / start) | n | ratio q1, median, q3 (4789's a2) | fit q1, median, q3 | <= 2 (a2) |
|---|---|---|---|---|
| all | 426 | **1.19, 1.91, 3.34** (1.80, 2.95, 5.58) | 0.80, 0.96, 1.18 | **227** (124) |
| FakeVolume / burst | 63 | 1.12, 1.38, 2.25 (1.88, 2.42, 3.38) | 0.76, 0.89, 0.99 | 43 (19) |
| FakeVolume / steady | 49 | 1.46, 1.94, 3.35 (3.18, 4.17, 8.85) | 0.99, 1.10, 1.53 | 25 (5) |
| FakeVolume / prewarm | 3 | 1.71, 1.71, 3.01 (2.57, 2.57, 4.57) | 0.84, 0.84, 1.36 | 2 (0) |
| other / burst | 189 | 1.18, 1.86, 3.10 (1.60, 2.79, 4.18) | 0.76, 0.91, 1.22 | 104 (68) |
| other / steady | 88 | 1.16, 2.02, 3.77 (1.52, 4.15, 15.9) | 0.87, 0.99, 1.17 | 43 (27) |
| other / prewarm | 15 | 1.25, 2.92, 8.03 (2.95, 4.48, 8.42) | 0.83, 0.87, 0.96 | 7 (3) |
| other / persistent | 19 | 2.83, 2.94, 5.04 (2.86, 2.94, 5.04) | 0.05, 0.96, 1.28 | 3 (2) |

The five terms' medians over all rows (a2 in brackets): count 0.014 (0.015), mean position 0.73 (1.15), spread 0.14
(0.49), size 0.26 (0.26), alpha 0.12 (0.12). Paired by row against a2: 306 rows better, 63 worse, 57 within 1 %.
By shape (a3; ratio median and rows within 2, a2's in brackets): point (8) 149 rows, 2.13, 72 (2.40, 60); box (0)
142, 2.48, 60 (3.52, 28); cylinder surface (3) 57, 1.38, 47 (3.22, 12); cone surface (2) 35, 1.23, 22 (2.77, 14);
ellipsoid surface (1) 19, 1.37, 11 (3.92, 4); spherical cap surface (10) 18, 1.98, 9 (3.56, 0); disc x height (7) 6,
1.50, 6 (1.37, 6). 15 rows have force objects (not applied).

- **b3, `--gravity 0,0,0`** (the shapes alone): all 1.26, 2.25, 4.23, 193 within 2; FakeVolume / steady 1.94, 2.62,
  5.43 (13 within 2). Against b3, G (a3) makes 146 rows better and 34 worse (the median ratio 2.25 -> 1.91); the
  shapes alone take the median from a2's 2.95 to 2.25.
- **e3, `--gravity 0,0,1.17`** (the fit's 1.17 factor of 5.11.8, on the command line only): all 1.20, 1.88, 3.23,
  232 within 2; FakeVolume / steady 1.47, 1.93, 2.69 (27). Paired against a3: 69 rows better, 53 worse, 304 within
  1 %, the changed rows' median ratio change 0.986. So the 1.17 is a small and mixed effect on this check: it neither
  confirms nor rules out a factor above the read's 1.0 `[I]`; the read stays the default.
- **c3, `--burst cap`** (the literal reading): all 2.87, 13.98, 23.98, 78 within 2; FakeVolume / burst median 15.2,
  other / burst 22.2 (count term median 8.3): `TopUpToCount` stays the default (5.12.3).
- **d3, `--motion-delay 2`**: all 1.29, 2.05, 3.57, 208 within 2; paired against a3: 66 rows better, 231 worse, 129
  within 1 %. With the shapes in, the two still frames of 5.11.1 make it worse: the read's order (delay 0) stays.
  *(2026-12-10, 5404: stock has no motion delay; 5.11.1 is corrected and 5.25's 5404 note says why.)*

**What still separates the simulation from the fit** (a3 median 1.91 against 0.96) `[I, from the terms and classes]`:
the mean position term (median 0.73) is still the largest, highest for the spherical cap (1.5), the cone surface
(0.94) and the box (0.85); the size term (0.26) is unchanged by the shapes and gravity (the effect-time keys and the
size row's use are candidates, 5.11.7); persistent rows are unchanged (count term 0.43, 5.12.5); prewarm rows keep
the tool's pre-roll stand-in (other / prewarm q3 8.0); 15 rows carry force objects that are not applied; the box rows
have the widest tail (q3 7.25). Not tested here: the order of the cone's draws against the point's, kind 9's slot
values other than the default, the path shape's point list.

### 5.13 Particle drawing: the design and the draw-side fields (ticket 4790, E5; W275, account B, branch `task-4790-particle-drawing`, 2026-12-06)

Design accepted by lead-0042 (#34279 PLAN, #34280 answers on thread 4790, 2026-12-06 22:1x EST). Marks: `[C]` counted
here (named script, run), `[I]` inferred. Nothing of the game's files is in the repository (D83): the scripts below read
the install's `.psb` blocks at run time and print offsets and counts only.

**What the server feeds the EXE's Fork programs** (5.1, 5.9, carried over `[C capture]`): the 68-byte vertex, four
vertices per particle with one centre (the VS expands the quad), an R16 index list of 6 per quad, cb1 (VS and PS, 128
bytes) = view rows 0-3 and projection rows 4-7, t0 the particle texture, t1 `AuxSampler0`; blend on with alpha ONE / ZERO;
depth LESS_EQUAL without depth write; no culling; pass 0 only. Programs from the player's EXE by the SHA-256 digests of
`shell/common/fork_programs.h`.

**The draw-side fields** `[C, 2026-12-06 22:15-22:19 EST, W275 scratch scripts corr.py and corr2.py in
C:/c5-64bit-work/0042/w275 (outside git), over 5265's fit table C:/c5-64bit-work/5265/table/fit_table.jsonl and the 1,162
distinct blocks of the workstation's render_game_dir install read through render/evidence/0042/4788/census.py]`; "rows"
are fit-table rows whose candidate emitters agree on the field, "emitters" the 223 single-assigned emitters with one
consistent label set (of 278):

| Draw constant | Block field | Rule found | Agreement |
|---|---|---|---|
| Blend (colour src / dst) | **u32 +0x21C** | 0 = SRC_ALPHA / INV_SRC_ALPHA; 1 = ONE / ONE; 2 and 6 = SRC_ALPHA / ONE; 5 = ONE / INV_SRC_COLOR | 223 of 223 emitters; rows 741 / 441 / 6 + 270 / 22, no exception |
| Material 49 (FakeVolume) or 45 | **u32 +0x290** | 1 = FakeVolume, 0 = Default | 223 of 223 emitters; over all 1,162 blocks +0x290 = 1 exactly in the 342 blocks with a `.txt` shader slot (fakevolume 338, brightness 3, mask 1), 0 in the 820 without |
| TANGENT.y | **float +0x1A8** (the angle row's x) | TANGENT.y = +0x1A8 (degrees) x pi / 180: 90 -> 1.571, 300 -> 5.236, -45 -> -0.785, 0 -> 0 | 223 of 223 emitters (58 blocks of 1,162 have it non-zero) |
| NORMAL (facing) | **bits 0x10, 0x20, 0x40 of +0x178** | none: the camera's back vector ((0, -0.707, 0.707) under the sweep's camera); 0x20: (0, 0, 1) (flat on the ground); 0x10: (0, 1, 0); 0x40: varies per emitter ((0, 1, 0), (0.43, 0.9, 0), (-1, 0, 0), ...) `[I: an axis of the emitter's placed matrix or its velocity]` | 218 of 223; the 5 others are 0x40 emitters |
| BINORMAL | **byte +0x1F9** (5.11.8's draw-side mode) | with the facing "none": 1F9 = 0 gives the camera's up (0, 0.707, 0.707), 1F9 = 1 gives (-0.707, 0.5, 0.5) = (-right + up) / sqrt 2, a quad corner in the camera plane; with 0x20: 1F9 = 0 gives (0, 1, 0), 1 gives (-0.707, 0.707, 0), the same corner in the ground plane `[I: 1F9 = 1 corner-aligned, 0 axis-aligned]` | 129 of 223 as one field; consistent within each facing mode in the cross-table |

Census over the 1,162 blocks: +0x21C = 0 in 525, 1 in 363, 6 in 238, 5 in 22, 2 in 10, **7 in 4 (no recorded draw: its
blend is not known)**; facing bits 0 in 972, 0x20 in 108, 0x40 in 51, 0x10 in 31; +0x1F9 = 1 in 650, 0 in 496, 2 in
15, 3 in 1. The fit table's groups also hold ONE / INV_SRC_ALPHA (b2/6, 30 rows), only in rows whose emitter is
ambiguous: which +0x21C value gives it is not found (3 or 4 or 7 `[I]`).

**A correction for 4789's draw record** `[C, the TANGENT.y row above, and W276's check below]`: `ParticleDraw::angle`
added the angle row's x (`[I]` of 5.12.1); the captures put that row into TANGENT.y, a per-emitter constant, and
TANGENT.z is the particle's own angle: over the fit table's single-assigned rows whose block has +0x1A8 non-zero, the
captured start angle (`angle0`, min .. max) is centred on the spin draw's centre without the row in **22 of 22 rows**
(13 distinct; rows 90, 114.5, 180, 247.3, 270, 300, -45, -45.5 degrees; W276 scratch C:/c5-64bit-work/0042/w276/angchk.py,
outside git, 2026-12-06 22:3x). Fixed at the source by 4790 (5.12.1, 2026-12-06): `angle` is the particle's own;
the draw takes TANGENT.y = `EmitterStyle::tangentY` (+0x1A8 in radians) and TANGENT.z = `angle`. *(Replaced: "4790
builds TANGENT.z = `angle` - `angleRow[0]`".)*

**Still open (needs a static read of the Fork vertex program or of the draw-header reader, not 4790's: lead-0042 asks
MC-B):** whether BINORMAL and NORMAL are per vertex or per quad (5.1 saw per-vertex corners under a ground facing), what
the 0x40 facing takes, the source of t1 (an 8 x 8 RGBA in 1,342 of 1,346 draws), whether COLOR0 carries the tint
already, whether stock sorts particles inside a draw, +0x21C = 7, and pass 1.

**Stages** (lead-0042 #34280): stage 1 = the library (`render/include/c5r/effects/particle_draw.h`,
`particle_effects.h` and their sources), the tests, the offline picture tool (`render/tools/particle_draw/`) and
`server/src/effects/srv_particle_scene.{h,cpp}`, with no hook and no feed; stage 2 after 4791's merge and MC-B's widening
of the touches: the divert beside 4791's `ModelDivert` (particle-only VisEffects, particle and model ones only with both
keys on; VisEffects with children or sounds stay stage A, D211), `render_particles` (server.cfg, default 0, D255) and
the hook after the units' scene pass and before the cloud planes in `srv_render_scene.cpp` (agreed hunk on thread 4790).
FOWMask `[C 8.1's fog test; I the mapping]`: server PlotState Visible -> bit 2, Seen -> bit 1, Unexplored -> 0, ANDed
with the VisEffect's FOWMask at the start (0: the effect is not made) and at each move (a drawn flag); no test with the
server's fog off.

#### 5.13.1 Stage 1 as built (W276, account B, branch `task-4790-particle-drawing`, 2026-12-06 22:3x-23:0x EST)

No hook and no feed: nothing in server.exe makes or calls any of this yet (lead-0042 #34280 Q1). Marks as in 5.13.

- **`c5r/effects/particle_draw.h`** (`render/src/effects/particle_draw.cpp`): `decodeStyle` (5.13's table: blend
  +0x21C with 7 and other values as `blendKnown` false and the default SRC_ALPHA / INV_SRC_ALPHA; set by +0x290 and the
  `.txt` slot: fakevolume 49, brightness 47, mask 48, +0x290 = 1 without a slot 49, +0x290 = 0 always 45, a
  disagreement counted in `volumeAgrees`; facing by bits 0x10 / 0x20 / 0x40 of +0x178, the lowest bit winning `[I]`;
  BINORMAL mode byte +0x1F9 (1 corner, 0 axis, 2 and 3 taken as axis and counted `[I]`); TANGENT.y = +0x1A8 x pi / 180;
  the texture slots by bare name); the D3D11 states of 5.1 (blend per mode with alpha ONE / ZERO, depth LESS_EQUAL with
  no write, no culling, linear wrap samplers); the 68-byte `ForkVertex` (static_asserts on every offset); `forkView`
  (eye, right, up and back from the EXE's row-vector view); `buildQuad` (4 vertices with one centre; COLOR0 = the keys,
  COLOR1 = the tint, RGBA8 rounded; TEXCOORD0 = the cell's corners (0,0), (0,1), (1,0), (1,1); TANGENT = (size[0] / 2,
  TANGENT.y, angle, 1); BINORMAL per vertex ((2u - 1) right + (1 - 2v) up) / sqrt 2 in corner mode, the plane's up in
  axis mode; NORMAL the plane's normal: camera back, (0, 0, 1), (0, 1, 0), or the emitter's placed +y `[I]` for 0x40);
  `frameCell` (a slot per frame when the block has as many texture slots as frames, else slot 0 as an n x n sheet,
  n = ceil(sqrt(frames)) `[I]`); `fowShows`; `sortBackToFront` (one item per emitter and wrap copy, by the view depth of
  its particles' centroid, ties in collection order); `particleOrder` (list order by default); `ParticleRenderer`
  (the twelve programs by `fork_programs.h`'s digests from the EXE's shader section, pass 0 of each set; one input
  layout per vertex program; a dynamic vertex buffer grown by powers of two; one immutable R16 index buffer of 16,384
  quads, larger items split into draws with a base vertex; cb1 at slot 1 for VS and PS = view rows 0-3, projection rows
  4-7 as the EXE stores them; t0 the particle texture through `units::ModelCache` (D85), t1 an 8 x 8 RGBA default;
  missing texture or program = the item not drawn, counted).
- **The open items as seams** (`DrawOptions`, defaults first; each `[I]`, for MC-B's static read): `colour0TimesTint`
  false; `binormalPerQuad` false (per-vertex corners as 5.1 saw); `sortInsideDraw` false (list order); `cbTransposed`
  false; t1's value `setAuxDefault` (opaque white); the 0x40 facing = the emitter's placed +y; +0x21C = 7 = default blend,
  counted; pass 1 not drawn. *(2026-12-07, W283: settled by 5.14 and applied in "Stage 3 as built" below: the builders,
  the axes, the blend table and set 49's gradient replace this bullet's BINORMAL, facing, blend and t1 rules; the four
  booleans and pass 1 stay.)*
- **`c5r/effects/particle_effects.h`**: `isParticleOnlyEffect` (particles, no model, no child, no sound: D211);
  `resolveParticleEffect` (the effect's .psb files through the provider, every block decoded with 4789's
  `decodeEmitter` and `decodeStyle`, refusals listed per block); `particlePlacement` (world = the VisEffect's Transform x
  the record's matrix, systemScale = the record's scale `[I]`, G (0, 0, 1)); `ParticleEffectSet` (start / re-post /
  move / stop / tick by handle with 4791's instance rules; past its end or at a stop an instance stops emitting and is
  dropped at the first tick without a live particle `[I]`; FOWMask at the start (hidden: not made, counted) and at each
  move (shown flag, simulation runs on); `collect` one `DrawItem` per emitter with particles per wrap offset).
- **`server/src/effects/srv_particle_scene.{h,cpp}`** (`srveffects::SrvParticleScene`): owns the set and the renderer;
  `open(exe)` (false = the route stays off, the caller logs it LOUD once), art resolved once per effect at its first
  start (not particle-only or failed: counted, start refused), `draw` with three wrap copies (-period, 0, +period) when
  the camera has a wrap period. Compiled only with server.exe; **not compiled in stage 1** (no server build was run; the
  render tests cover everything it calls).
- **`render/tools/particle_draw/` `c5r_particle_shot`**: one VisEffect (`--any` takes the particle parts of a mixed one)
  simulated at 30 Hz and drawn into an offscreen target (hardware, else WARP) at given times, PNGs outside git;
  `--list` prints every VisEffect with particles, particle-only or mixed, and each emitter's set / blend / facing.

**Stage 2 as built** (W279, account B, same branch, 2026-12-06 23:0x-23:1x EST; wiring agreed by lead-0042 #34444 on
W279's #34442; marks `[C]` for the code as written, nothing live yet). *(Replaced the plan's "m_particles made in
Scene::init()": the scene object lives where 4791's feed lives, in the trigger stream.)*
- **Key**: `render_particles` (server.cfg, `0` / `1`, default 0, D255) in `srv_render_host.cpp` in 4791's three-hunk
  pattern (into a bundle's render_config only when 1) -> `UnitsOptions::particles` -> `TriggerStreamConfig::particles`.
  Off: no divert, no scene object, no tick, no draw call; the frame and the bundle are main's byte for byte
  (`server/tests/effects/test_particles_key.py` checks the chain from the sources).
- **Divert** (`server/src/effects/srv_particle_divert.{h,cpp}`, `ParticleDivert`): a `TriggerSink` in front of 4791's
  `ModelDivert` (emitter -> ParticleDivert -> ModelDivert -> section; the offline log keeps every record; with no
  section it observes: records go on and instances are kept). It takes EffectStart / Move / Stop of the particle-only
  VisEffects (`particleOnlyEffects`, particle_effects.h: particles, no model, no child, no sound, so no sound is ever
  diverted, D211) while route S is taken; else the record goes on (`notTaken`). FOLLOWS or LOOP = lasting; OwnerEnd goes
  on and also stops the owner's lasting instances; the shell's 25 s lasting cap after each tick, as 4791. Mixed particle
  and model VisEffects go on to the EXE and are counted (`mixedStageA`): stage A until particle-only passes its live look
  (#34444). A start the FOWMask hides makes no instance (as the EXE) but stays owned, so its moves and stop do not reach
  the section: until its stop or owner end, a one-shot until its duration + 1 s, a fight's lasting one until the cap.
- **FOWMask sight** (`PlotSightAt`): the plot of the record's position = the nearest plot centre by
  `c5r::units::plotCentre` on the frame's grid (x modulo the map when it wraps), its state in the fog table the units
  host already holds (`setPlotStates`, handed on by `TriggerStream::setParticleFog`): 0 Visible, 1 Seen, 2 Unexplored;
  no fog known (no grid, no table, a table of another size) = Visible; off a map that does not wrap = Unexplored `[I]`.
- **Owner and draw**: the trigger stream owns the `SrvParticleScene` (the divert's `ParticleTarget`) and ticks it with
  the frame clock in the units host's `beginBody` (`particlesFrame`, beside 4791's `modelEffectsFrame`).
  `SceneUnits::drawParticles` (a default no-op; `UnitsHost` overrides it) opens the twelve Fork programs from the EXE
  once at the first frame with an instance, draws the three wrap copies sorted together, and on any failure says one
  LOUD line and turns the route off for the load. `srv_render_scene.cpp` calls it after the units' `drawScene` and
  before the cloud planes, only under `m_opt.unitsOpt.particles`. Lines in the server log: `units: particles (4790): on,
  ...` once per load, or `LOUD: units: render_particles=1 but no particle is drawn: <why>`.
- **Tests**: `server/tests/effects/test_particle_divert.cpp` (runner `run_particle_divert_test.py`, plain + injected
  negative + `--asan`): PlotAtWorld over every plot of an 8 x 6 map with offsets and wrap, the seam, refusals;
  PlotSightAt; the divert's start / move / stop, lasting flags, other and mixed VisEffects, OwnerEnd, the 25 s cap (fight
  and prop), hidden starts, observe, route S not taken. `test_particle_effects.cpp`'s install test checks
  `particleOnlyEffects` against the resolved set. Failing-first: the key chain against origin/main's sources
  (`render/evidence/0042/4790/failing-first-stage2-key.txt`: 10 of 12 checks FAIL, exit 1).
- **Stage 2 compiled and tested** (W281, account B, 2026-12-07 14:58-15:2x EST, workstation, one plain GAP on the MC's
  GO #35191, branch head 24c0abde1 + the two fixes below, every step through `quietlock run`; `[L]` for the runs):
  render plain `-R c5r_effects_test_particle` 3 of 3 passed, 0 skipped; ASan the same 3 of 3, 0 ASan reports;
  `run_particle_divert_test.py` plain 62 passed / 0 failed, the injected negative exit 1, `--asan` canary caught and
  62 / 0 with no ASan report; `test_particles_key.py` 12 of 12; the 4791 server suites on this branch: build_units_tests
  OK + `test_scene_units` 183 of 183, `run_effect_routes_test` OK, `run_trigger_emitter_test` OK,
  `run_walk_effects_test` OK, build_trigger_scene OK + `test_product_switches` PASS, build_render_tests OK. Those suites
  run with the key at its default 0; none of them reads `render_particles`, so ON is covered only by the divert test
  and the key test until the live look. `build_server` NOT run: main had moved `deps/dll.lock` to b2690b0e1 and no
  build_all deps folder exists at that commit, so it needs the DLL's LTO link (lead-0042 #35206: in the live look's
  build, LTO lane). Failing-first of the divert against a stubbed copy: 40 passed, 22 failed
  (`render/evidence/0042/4790/failing-first-stage2-divert.txt`); of the render part on the stub commit 352de309d:
  `c5r_effects_test_particle_effects` 1 of 1 failed, `particleOnlyEffects 0`
  (`render/evidence/0042/4790/failing-first-stage2-render.txt`). After the fixes the divert runner (plain and ASan) and
  build_units_tests + `test_scene_units` (183 of 183) ran again on the final source.
  Two defects the first build found, fixed: (1) `ParticleDivert::divert` returned on a zero handle before its switch,
  and an OwnerEnd record has no handle, so OwnerEnd stopped nothing and the 25 s cap took the fight's loops instead
  (3 of 62 checks failed); the handle test now spares `VPTRIG_OWNER_END`. (2) MSVC C4701 under the ASan `/WX` build
  on `PlotAtWorld`'s six lattice floats: initialised.

**Tests** (`render/tests/effects/test_particle_draw.cpp` 17 tests, `test_particle_effects.cpp` 8, and
`test_particles.cpp`'s `draw_record_rows` for the angle): vertex layout; blend by field (every known value, 7, 3,
0xFFFFFFFF); set, facing, binormal and TANGENT.y; refusals (short block, NaN and infinite row; out reset); the states;
view axes and depth; the quad's fields under each facing, per quad, COLOR0 x tint, wrap offset, clamped colours; frame
cells; FOWMask table; item and particle order; pass 0 programs and digests; renderer refusals; the particle-only rule;
placement; art rules; start / re-post / move / stop / drop; tick refusals and redraws; FOWMask at start and move; draw
items and wrap copies; install parts (every block's style; every particle-only VisEffect resolved and run 1 s); the
EXE part (all twelve programs found in C5R_EXE by digest); the GPU part (one ONE / ONE Default emitter of the install
drawn with the EXE's programs on a hardware device: pixels written, none with the depth cleared to the near plane; a
missing texture draws nothing and is counted; 16,394 quads split into 2 draws). Failing-first:
`render/evidence/0042/4790/failing-first.txt` (stub 69a171ed4: 3 run, 3 failed, 191 failed checks, exit 1).

**Results** `[L, 2026-12-06 22:4x-22:5x EST, workstation, W276, plain GAP 4790 on 0136 (#34370 / #34415)]`: plain
(C:/c5-64bit-work/4790/rb) 3 of 3 passed, 0 skipped, exit 0; ASan (C:/c5-64bit-work/4790/rb-asan, MSVC
`/fsanitize=address`, /WX) the canary reported its overflow, 3 of 3 passed, 0 ASan reports, exit 0. Install counts
(1,162 blocks of 360 `.psb`): blends SRC_ALPHA / INV_SRC_ALPHA 529 (525 + the 4 unknown), ONE / ONE 363, SRC_ALPHA / ONE
248, ONE / INV_SRC_COLOR 22; facings camera 972, ground 108, emitter 51, upright 31; sets 45 820, 49 338, 47 3, 48 1;
+0x290 disagrees 0; blocks without a texture slot 3. VisEffects: 538, of which 477 have particles and **360 are
particle-only** (1,574 emitters, 0 blocks refused; all 360 run 1 s, 682 draw items). GPU part: 800 pixels written,
0 with the near-plane depth (hardware device). *(Two build fixes on the way: `near` is a windows.h macro, so the tests
use `approx`; constant CHECKs are C4127 under the ASan build's /WX, so the layout checks are static_asserts.)*

**Offline pictures** `[L, DIAGNOSTIC, C:/c5-64bit-work/4790/shots, outside git; camera from the south pitched 45
degrees]`: the Default (45) emitters draw with every blend (a boat cannon smoke, a torch, an atomic dust cloud); the
quads show **hard square edges** (the textures' soft falloff does not reach the picture: t1's default, COLOR0's role or
the texture cell are candidates `[I]`); **every FakeVolume (49) emitter tried drew no pixel** (ASKIA_SMOKE_F_01,
ARTILLERY_IGNITESMOKE_01: draws made, 0 pixels changed) and a SRC_ALPHA / ONE lighthouse drew none either: the 49
programs need an input stage 1 does not give (a scene depth or another slot `[I]`). Both go to the static-read list
below; not settled here (#34280 Q4).

**For MC-B's static read (lead-0042 to ask)**, in addition to 5.13's list: the FakeVolume programs' inputs (slots,
cb rows) and why they write nothing offline; what makes the quads' edges soft in stock (t1, COLOR0, the cell).

**Stage 3 as built: 5.14.2 applied** (W283, account B, same branch, 2026-12-07 15:3x-16:2x EST; PLAN #35259 accepted
by lead-0042 #35260; stub 58fbeea77, code 5ba984e17). `[C 5.14]` for what 5.14.1 read, `[C]` for the counts below,
`[I]` marked.
- **The 4789 size check** `[C, 2026-12-07 15:4x EST, W283 scratch C:/c5-64bit-work/0042/w283/sizechk.py, outside git:
  5265's fit table, 4788's cover set and the workstation install's 1,162 blocks]`: over the 411 single-emitter fitted
  rows with a non-zero size key and row (19 more skipped), the records' first-vertex TANGENT.x at birth divided by
  5.14.1's prediction (axis v0 = h = 0.5 x size x row y; corner (w + h) x 0.7071; strip w) with size = the birth key's
  mean (+0x1C8, +0x17C) x the VisEffect's Transform Scale x the record's scale: builder 0 median **1.000** (q1 0.988,
  q3 1.011; 130 of 147 within 15 %), builder 1 **1.000** (0.983 / 1.055; 196 of 255), builder 2 **1.000** (7 of 9).
  So 5.14.1's 0.7071 holds (the corner quad's corners are 1.41 x w from the centre). Stage 2 as built (TANGENT.x =
  size[0] / 2, the system scale without the Transform Scale) gave medians 0.906 / 1.511 / 4.999 (22, 47 and 0 within
  15 %): **a second defect**, in `particlePlacement` (systemScale was the record's scale only), so the server drew every
  particle at 1 / Scale of its size (order 1: Scale 1.7). **4789's merged code and tests are not affected**: its check
  tool (`render/tools/effects/particles_tool.cpp`) already sets the system scale to the VisEffect Scale x the record
  scale, so 5.12.5's numbers stand; only 4790's `particle_effects.cpp` path lacked it. Fixed:
  `ParticleEffectArt::visScale` (the def's Transform Scale, 1 without a Transform; a scale not above 0 refuses the
  effect) and `particlePlacement(local, record, scale, visScale)`: systemScale = visScale x scale.
- **Builders** (`ForkBuilder`, byte +0x1F9; bit 0x8000000 of +0x178 forces 1, else 0x40000000 forces 2 `[I: the order
  of the two; no block sets 0x8000000]`): 0 and any value above 4 = the axis quad (v0 BINORMAL +A with TANGENT.x h,
  v1 -R w, v2 +R w, v3 -A h; A and R as they come), 1 = the corner quad (the unit directions of A h - R w,
  -(A h + R w), A h + R w, -A h + R w; TANGENT.x = (w + h) x 0.7071), w = size[0] / 2, h = size[1] / 2 (4789's size[]
  already carries the size row). 2 (strip), 3 (triangle) and 4: **not drawn, counted** (`ForkDrawStats::
  builderNotDrawn`; lead-0042 #35260 Q1; the strip's UVs and joins are not read: follow-up draft
  `render/evidence/0042/4790/followup-draft.txt`). *(2026-12-08: the strip is drawn since 5359, 5.15; 3 and 4 stay.)*
- **The emitter's axes** (`ForkFacing`, first match in 5.14.1's order): Side 0x08, Upright 0x10, Ground 0x20,
  Emitter 0x40 (A = the emitter's placed x, R = its z, N = its y, each normalised), LockX / LockY / LockZ (A = that
  axis normalised, N = the camera's back, R = A x N not normalised), else the camera's. `DrawItem::emitter` now carries
  the three placed axes (`EmitterAxes`, transformNormal of the world's x, y, z by the placement, normalised; replaced
  `emitterUp`). Per particle: 0x4000000 without 0x80000 = **the velocity streak** (A = the velocity normalised,
  N = the camera's back, R = A x N); a particle at rest is not drawn (stock's NaN quad, which the GPU drops), counted
  `restDropped`. **0x80000 is counted, not built** (`facesEmitter`, drawn with the emitter-level axes; #35260 Q2; the
  look-at's column order is not read; in the follow-up draft). *(2026-12-08: built since 5359, 5.15.)*
- **Blend**: `ForkBlend` = the value of +0x21C, the eight states of 5.14.1's table (2 = SRC_ALPHA / ONE REV_SUBTRACT,
  3 ZERO / SRC_ALPHA, 4 ZERO / SRC_COLOR, 6 SRC_ALPHA / ONE, 7 ONE / INV_SRC_ALPHA). Above 7: the state bound before
  the item stays (the first command of a draw call binds 0), counted `blendUnknown`. *(Replaced: "2 and 6 = SRC_ALPHA /
  ONE; 7 and others not known, the default AlphaInvAlpha".)*
- **Set 49's t1** `[C 5.14.2 item 3; I the rule]`: when +0x290 = 1, the texture slot named `fx_gradient_*` leaves the
  frame list (`EmitterStyle::textures`) and becomes `EmitterStyle::aux`, bound as t1 for set 49; 45-48 and a 49 block
  without one keep the 8 x 8 white (`auxBound`, `auxMissing` counted). The rule is by name: the +0x294 list's structure
  is not read; in all 338 gradient blocks it is the **first texture slot** (texture index 0; 284 blocks are exactly
  [gradient, smoke]) `[C, W283 scratch slotchk.py and offchk.py]`, and the install test asserts that, so a block that
  breaks the pattern fails loudly. **Before stage 3 frame 0 bound the gradient (256 x 4) as t0** in those blocks: with
  the collapsed axis quad, the cause of "FakeVolume draws 0 pixels" (5.13.1's offline pictures; 5.14.2 item 8 named
  only the quad).
- **Kept** `[C 5.14.2]`: `colour0TimesTint`, `binormalPerQuad`, `sortInsideDraw`, `cbTransposed` false; pass 1 not
  drawn.
- **Diagnostics**: `ParticleRenderer::describeTexture` (name, size, mips, DXGI format as loaded through
  `units::ModelCache`); `c5r_particle_shot` prints the VisEffect Scale, each emitter's builder / streak / t1 and t0 /
  t1 as bound, and the new counts per time. `SrvParticleScene`'s counters carry builderNotDrawn, restDropped,
  facesEmitter, auxMissing.
- **Tests** (failing first on the stub 58fbeea77, which has the new API over stage 2's behaviour): test_particle_draw
  `style_blend_by_field` (0-7 known, 8 not), `style_set_facing_binormal_tangent` (the gradient split, every facing and
  lock, streak and face-emitter, the builder by byte and forcing bits), `states_are_the_capture` (the eight states),
  `quad_fields_camera_facing` (corner TANGENT.x), the new `quad_builders_axis_corner_and_not_drawn` (axis and corner
  with w != h, 2 / 3 / 4 not built, the streak and at rest), `quad_fields_other_facings` (every facing's axes, the 0x40
  emitter quad), `install_every_style_decodes` (blend unknown 0, builder counts, the gradient at index 0), the GPU part
  (a strip item not drawn, a blend above 7 drawn and counted, **a FakeVolume emitter draws pixels with its gradient as
  t1**, a missing gradient counted); test_particle_effects `placement_is_local_then_record` (Scale 1.7), the new
  `art_scale_sizes_the_particles`, the collect test's placed axes, the install test's Transform Scale on every art.
- **Results** `[L, 2026-12-07 15:47-16:2x EST, workstation, W283, one plain GAP 4790 on 0136 (MC #35267 / END #35309),
  every heavy step through quietlock run]`: render failing-first on the whole stub commit 58fbeea77 (git archive +
  local settings, runbook 1.6a): `c5r_effects_test_particle_draw` 18 run, 73 failed checks, and
  `c5r_effects_test_particle_effects` 9 run, 4 failed checks, exit 1 (`render/evidence/0042/4790/
  failing-first-stage3.txt`); on 3e4759d44 plain 3 of 3 passed, 0 skipped; ASan canary reported, 3 of 3, 0 ASan
  reports; `run_particle_divert_test.py` plain 62 / 0 and the injected negative exit 1; `test_particles_key.py` PASS;
  build_units_tests OK + `test_scene_units` 183 of 183 (694 s). Install counts (1,162 blocks of 360 `.psb`), equal to
  5.14.1's: builders axis 479, corner 650, strip 32, triangle 1; facings camera 953 (of which 265 streak and 6
  face-emitter blocks: 682 without them, 5.14.1's figure), ground 108, emitter 51, upright 31, lock-y 16, side 1,
  lock-x 1, lock-z 1; blends SRC_ALPHA / INV_SRC_ALPHA 525, ONE / ONE 363, SRC_ALPHA / ONE 238, ONE / INV_SRC_COLOR
  22, REV_SUBTRACT 10, ONE / INV_SRC_ALPHA 4, unknown 0; set-49 gradients 338, all at texture index 0, none left in a
  frame list; +0x290 = 1 without one 4. Particle-only VisEffects: 328 of 360 have a Transform Scale other than 1, every
  art carries it. GPU part (hardware): the ONE / ONE corner emitter 1,460 pixels (800 before, at 1 / Scale size and
  the old TANGENT.x), 0 with the near-plane depth; **a FakeVolume emitter (t0 fx_steamcloud01, t1 its gradient) 698
  pixels**, gradient bound 1, missing 0.
- **Offline pictures** `[L, DIAGNOSTIC, C:/c5-64bit-work/0042/w283/shots, outside git; the camera of 5.13.1, times
  0.25 and 1 s]`: ASKIA_SMOKE_F_01 (49) 5,921 pixels at 1 s, ARTILLERY_IGNITESMOKE_01 (49) 6,239 at 0.25 s (its burst is
  dead by 1 s), ANCIENT_LIGHTHOUSE (45, SRC_ALPHA / ONE, axis quads) 46,502 at 1 s: **all three drew 0 pixels before stage 3**
  (W276's run); BOAT_CANNON_SMOKE_SM 4,797 / 7,784 at 0.25 / 1 s (5,071 / 11,432 before; its Scale is 0.85),
  ATILLA_TORCH_FLAME 132 / 148 (2 / 8 before). **The quad edges are
  soft now** (t0's own falloff shows). t0 as bound against the files (5.14.2 item 9): every t0 is the `.dds` as stored,
  BC3 (interpolated alpha) or BC1 (1-bit alpha), full mips (`describeTexture`); no alpha is lost on load. So the hard
  square edges came from the builders and the cell texture, not from the texture path: the collapsed axis quad and
  set 49's gradient as t0. Not compared with stock pictures (the live look will).
- **Not verified**: the server's draw with the key on (the live look), the strip / triangle / 0x80000 paths (counted,
  follow-up draft), the order of the two forcing bits, the 128 x 128 t1 (below), pass 1.
- **A gradient of 128 x 128** `[C, the shot tool's t1 line]`: ASKIA_SMOKE_F_01's gradient `fx_gradient_wtdkgrywt.dds`
  loads as 128 x 128, BC1, 8 mips, not 256 x 4: not every `fx_gradient_*` is a 256 x 4 strip; such a file may be
  the "128 x 128 t1" of 5.14.2 item 3's 211 m49 draws `[I]`.

**Live look, first attempt (stage 4, W284, account B, 2026-12-07 17:53-18:07 EST) `[L]`: the divert takes the fights'
particle-only effects, the server draws NONE of them (not passed).**
- **Build** (runbook 1.1, shared pin folder): `build_all --config release-pgo` at main's lock b2690b0e1 into
  `F:/c5-64bit-work/keep/pin-b2690b0e1-release-pgo` (393 s, x64 DLL `4822a2b2...`), `build_server --deps` that `--config
  release` (108 s; VP64Server.exe `ff199da5...`, proxy `c5a1a8d6...`) and the composite (`9868...`), branch at 0ece9376b.
- **The cases** (`render/evidence/0042/4790/look_4790.py`, 0799's fights in 4791's saves wrapper): a spawned
  UNIT_CANNON and a UNIT_ARTILLERY shooting a barbarian Warrior two plots away, ServerCombat = 1, QuickCombatAnimations
  = 0. Every Effect trigger of both units names a particle-only VisEffect `[C, the install's fx_triggers_cannon /
  fx_triggers_artillery .ftsxml and the VisEffect definitions, names only, scratch fxpick.py]`: cannon CANNON_SMOKE,
  CANNON_IGNITE (attack ecs 1100-1180, 2100), FIRE_QTIP (the fuse, in every state incl. idle 1000), CANNON_DUST_TRAIL_SM,
  the deaths; artillery ARTILLERY_IGNITESMOKE_01 (FakeVolume), ARTILLERY_MUZBLAST_01, TANK_DUST_RING_MD, DUST_TRAIL_SM.
  The install has 358 particle-only VisEffect names (no model, no child, no sound) of 538.
- **oldpc tb1-55** (VP 5.5 copy, EXE build 4390913, stamp 0x546CD0A8), save REL55-TINY_0008: product job
  20261207-175348-e884 (render_particles=1) and stock job 20261207-180202-71b5, both exit 0, both fights fought (5117's
  fight-end lines: cannon 4.5 s, artillery 6.1 s), autosaves equal to the snapshot. LOUD: product one line, models' 0789
  store line at 79.5 s (27 instances absent from the drawn tap at a still camera, before the fights); stock 0.
- **server.log** (the counters line added in this stage, `units particles (4790): ...`, every 10 s at most, only on a
  change, only with the key): `units: particles (4790): on`; at the end **diverted 50, moved 18, stopped 2, owner stops
  10, not taken 0, mixed stage A 0; scene starts 50, not particle-only 0, art failed 0, draws 0, quads 0**, no 4790
  LOUD line (so the Fork programs never failed to open, or were never asked for). The 50 starts reach
  `SrvParticleScene::start` and none becomes a draw. (Corrected 2026-12-07 by W286: the step is the host's frame gate,
  "The cause" below; the candidates W284 listed were:) `[I candidates: the FOWMask
  test at the start (PlotSightAt's plot of the record position: Unexplored hides the instance; the instance is then
  not made, counted only in the set's own counters, which the line did not carry); emitters refused at init; no
  particle born before the instance ends; drawParticles returning before the scene's draw]`.
- **Next** (f24b2eed0, not yet compiled): the line also carries the set's counters (started, extended, dropped,
  unknown, hidden by FOWMask, no art, emitters refused, live) and the host's draw calls / skipped / opened; then one
  server build and one product rerun say which step it is.
- **The cause** (W286, account B, 2026-12-07 18:1x EST) `[C, the code at e3d43a21a, read offline from the product
  job's server.log and the sources; no rerun needed to find it]`: `Scene::draw` (srv_render_scene.cpp) calls
  `UnitsHost::drawScene` and then `UnitsHost::drawParticles`; drawScene clears `m_frameBegun` right after its begin check
  ("the frame's plans are used once"), and drawParticles returned at `if(!m_dev || !m_frameBegun)` on every frame, so
  `SrvParticleScene::draw` was never reached: the Fork programs were never opened (hence no 4790 LOUD line) and
  draws stayed 0 whatever the effects were. The divert and the set worked as logged (their tick runs in beginBody).
  No stage 1-3 test drove drawScene then drawParticles through UnitsHost. **Fix**: drawScene sets `m_particleFrame` on a
  frame it began; drawParticles takes (clears) that flag instead of reading m_frameBegun. Failing-first case
  `particles_after_units` in test_scene_units (server/tests/units/test_scene_units_particles.inc: render_particles on
  the install, one particle-only VisEffect started in the scene, frames of drawScene + drawParticles; draws > 0 and
  quads > 0 required, and the Fork programs' open LOUD line fails it too). Stub FAIL (1 instance live, 63 frames,
  draws 0, host draw calls 0), fix PASS (draws 4, quads 81); test_scene_units 184/184 (render/evidence/0042/4790/
  failing-first-stage4-draw.txt). The case needs `TestEnvCombat`'s geometry tables: without the fight geometry's
  columns the effect routes do not open and the stream says "render_particles=1 but no particle is drawn".

**Live look, second attempt (W286, account B, 2026-12-07 18:46-18:52 EST) `[L]`: the server now draws, but not as
stock (not passed).** Builds at 0de91b1a1 (VP64Server.exe `b08e0fa0...`, x64 DLL `4822a2b2...` from the shared pin
folder, proxy `6e236eb8...`, composite `43395dc5...`); the quiet testbed's tb1-55, EXE build 4390913, REL55-TINY_0008, the same
look_4790.py product arm (job 20261207-184621-7af6, exit 0, autosaves equal); the stock control is W284's job
20261207-180202-71b5.
- **server.log** at the end: diverted 49, scene starts 49, set started 49 / dropped 49, hidden by FOWMask 0, emitters
  refused 0, host draw calls 265, skipped 0, opened 1, **draws 7461, quads 95646**, draw failed 0, no program 0, no
  texture 0, aux missing 0; LOUD only the known 0789 store line. The first two starts (86 s, before the fights; owner
  stops 2) were dropped before any frame drew them.
- **By eye, same times** (frames compared by capture time, product about 18.8 ms per frame, stock 16.7 ms; pictures
  in scratch only): **artillery**: the hit effects at the defender ARE drawn by the server at the right place, but
  (1) cut by hard straight edges (a horizontal bottom edge through the glow, a rectangular smoke block), (2) brighter
  and yellower than stock's explosion (stock: a white-orange burst and a dark smoke column beside it). **Cannon**:
  stock's white smoke at the gun (left screen edge, stock frames 220-265) is not seen in the product frames; the
  server's cannon figure also stands at another place than stock's at that time (a units difference, not 4790's).
  *(Corrected 2026-12-07 19:0x EST by W287, next bullet: the edges and the bright glow are not 4790's; replaced "`[I:
  the straight edges look like a scissor rectangle or a depth view left by an earlier pass, or depth against the wrong
  buffer; the brightness a blend or colour-scale difference]`. Next: the edges first, then the blend".)*
- **The edges and the glow are not drawn by 4790** (W287, 2026-12-07 19:0x EST, offline from the fetched frames and
  the install; no run) `[L for the frames, C for the effect kinds, I for who draws them]`:
  - W284's first product job 20261207-175348-e884 drew **no** server particle in the whole run (draws 0, quads 0, host
    draw calls 0), and its particle-only effects were diverted (so the EXE drew none of them either). Its artillery
    frames 209-215 show the **same** artefacts at the same place as W286's job 214-218: the yellow glow with a
    horizontal bottom edge, an orange strip with a vertical edge, the fire and the smoke.
  - The defender's impact effects are `ART_DEF_VEFFECT_ARTILLERY_IMPACT_*` (SAND, DIRT, ...), not particle-only, so the
    particle divert never takes them. *(Corrected 2026-12-07 20:0x EST by W287 on lead-0042 #35554, from impl-5358's
    trace #35551: ARTILLERY_IMPACT_DIRT is 2 particle effects and 1 SoundEffect with NO model, so not "mixed" (that
    needs a model) and not particle-only (the sound); the divert counts it nowhere and the EXE's Fork path draws it.
    The edges' cause is a OneShot hit placed at world z = 0, under the server's terrain depth; ticket 5358 fixes it in
    EffectRoutes. Replaced: "mixed VisEffects (models and 15 to 17 emitters; `c5r_particle_shot --list`, whose 'mixed'
    means only 'not particle-only') ... `[I: the EXE's own Fork draws, against a depth that is not the server's
    terrain]`".)*
  - The drawing code inherits no state that could cut a quad `[C, particle_draw.cpp at a525ee211]`:
    `ParticleRenderer::draw` binds the target and depth view, a full w x h viewport, its own rasterizer state (no
    scissor, no culling), depth LESS_EQUAL without write, the blend per command, the input layout, VS / PS, cb1, t0 /
    t1 and both samplers; 5.14.2 item 8 found that the programs read nothing else.
  - Stock cuts its own glow at the ground too: stock job 20261207-180202-71b5 frame 246 shows the flash with a
    horizontal bottom edge, and stock's flash in frames 244-248 is as bright as the product's or brighter
    (white-yellow). W286's pair compared stock frame 243 (between two flashes) with product frame 216 (a flash's peak).
  - The cannon smoke cannot be judged from these frames. Both cases crop `[320, 26, 1280, 880]` of a 1914 x 1051 view.
    Plot A's centre lands at (166, 312) of the 800 x 550 frames and B's at (398, 312). The shooters stand at or beyond the
    crop's left edge in both arms, and the product's cannon enters the crop only at about frame 245, at another place than
    stock's (a units difference). The cannon's window drew 3,744 draws and 46,452 quads in 106 host calls, so some of its
    effects were drawn; where is not logged.

**Live look, third attempt (W287, account B, 2026-12-07 19:57-20:11 EST) `[L]`: every shooter effect is drawn at the
right place, but far fainter and shorter than stock's; the defender's hit effects never draw (not passed).**
- **What changed**: a TEST ONLY line per ended instance (`SrvParticleScene`, said by `UnitsHost::drawParticles`; at most
  64 per load): `units: particles (4790) TEST ONLY: instance <handle> <effect>: started | not made (FOWMask), at (x, y,
  z), sight S, pixel (px, py) of w x h, frames F, peak quads P, quads T` (pixel under the last camera that drew it, in
  the server's target; -1 and 0 x 0 when never drawn). Failing-first: `render/evidence/0042/4790/failing-first-stage4-line.txt`.
  `look_4790.py --crop-max 1500x880` keeps capture_job's whole box (crop [218, 26, 1484, 880], frames 928 x 550).
- **Builds** at 86e50426f: VP64Server.exe `ee76c228...`, x64 DLL `4822a2b2...` (shared pin folder), proxy
  `1fed17ba...`, composite `1a6dc121...`. Quiet testbed tb1-55, EXE build 4390913, REL55-TINY_0008; stock job
  20261207-195723-f1ba and product job 20261207-200527-f745 (render_particles=1), both exit 0, autosaves equal.
- **Counters**: diverted 49, scene starts 49, draws 7443, quads 96369, draw failed 0, aux missing 0, host skipped 0;
  LOUD only the known 0789 store line.
- **The lines** (49): drawn, at the shooters (client px; frame px = (px - 218) / 1.6, (py - 26) / 1.6): CANNON_SMOKE x 3
  (one per cannon figure; 72-74 frames, peak 81 quads, about 3,500 quads each; pixels (234, 418), (269, 498), (192,
  566)), CANNON_IGNITE x 3 (73-80 frames, peak 31), ARTILLERY_MUZBLAST_01 x 4 (72-73 frames, peak 75, z 28),
  ARTILLERY_IGNITESMOKE_01 x 4 (56-65 frames, peak 10), TANK_DUST_RING_MD x 4 (51-56 frames, peak 20). **Never drawn**
  (frames 0, while started and not hidden): FIRE_QTIP x 6 (the fuse, at the cannons), BLUNT_HIT_MD / _SM x 24 (the
  Warriors' hits, z 21.5; BLUNT_HIT_MD's duration is 0.010 s, and offline with 1/30 s ticks it draws 15 quads at
  0.034 s), ARTILLERY_DUST_TRAIL_SM x 2.
- **By eye** (scratch only): stock's artillery (frames 210-290) shows a white muzzle flash and white smoke plumes
  drifting up and right for about 1.3 s; the product's (frames 200-220) only a faint orange glow and a faint haze at
  the guns. Stock's cannon smoke (frames 240-285, left of the frame) is clear; the product's cannons stand at the
  lines' pixels but no smoke is seen in frames 0-330. `[I: the particles are born but leave the view (the emitter's
  direction from the record's orientation, e.g. into the ground under the server's terrain depth), or are far smaller
  / shorter-lived than stock's; the never-drawn one-shots end before the first tick that would birth them]`.
  *(Answered 2026-12-07 by W288, next paragraph: the one-shots `[C code]`; faint, because of the record's scale in the
  sizes only `[C code, I effect]`; the start heights are not the cause.)*

**The third look's causes** (W288, account B, 2026-12-07 20:2x-20:3x EST, offline: f745's server.log, the sources at
0ea01614d, W287's frames and shots; PLAN #35589 accepted by lead-0042 #35590; code stub b4e2da369, fix 8ae76b5fe).
- **The start heights are not the cause** `[C: the 49 lines of job 20261207-200527-f745; I: the ground there is flat
  land at z 12.0 (terrain-surface.md), the save's plot heights not read]`. The shooters' effects start at bones above
  the ground: CANNON_SMOKE z 20.0-20.4, CANNON_IGNITE 19.9-20.4, FIRE_QTIP 16.6-21.6, ARTILLERY_MUZBLAST_01 28.1-28.2,
  ARTILLERY_IGNITESMOKE_01 19.2-19.3, TANK_DUST_RING_MD 15.4-15.5, ARTILLERY_DUST_TRAIL_SM 12.0 (on the ground), and
  the Warriors' BLUNT_HIT_* 20.8-21.5. None is at z = 0: they are clip triggers placed at bones (4793), not the core's
  OneShot `CombatHit` route whose hits start at z = 0 (ticket 5358, impl-5358 #35551 on 5358). 5358's z = 0 is the
  cause of the **impacts'** straight edges only, never of the shooters' faint smoke.
- **Faint glow, no cannon plume: the record's scale sized the particles but did not move them** `[C code; I for the
  effect]`. `particlePlacement` put the record's scale only into `systemScale` (sizes, gravity); the placed matrix
  (birth offsets, the spawn shapes, the velocities: `transformNormal(point / dir x speed, pl.world)` in
  `ParticleEmitter::birth`) was `local x record` without it. Live, the record's scale is the figure's member `Scale`
  (`TriggerEmitter::effect`: `figureScale`, 0.12-0.14 for these units), so every particle was drawn at about 0.13 x its
  size but flew at full speed from a full-size spawn: about 7.7 x too far for its size, a thin spread haze. W287's
  offline shots ran at record scale 1 and could not show it. Stock `[C, 5.11's read of 0x903A00 above]` puts its ONE
  placement scale into the system's scaling matrix and into every emitter's +0x330 alike, so lengths, speeds and sizes
  scale together. Size check by eye `[I]`: stock job 20261207-195723-f1ba's cannon frame 262 shows a plume of about
  22 x 8 world units (3.6 frame px per world unit from the job's plot spacing, 64 units = 371 client px); W287's
  offline CANNON_SMOKE at scale 1 (dist 200, about 2.2 px per unit) is about 50-65 units: stock is about 0.13 x the
  scale-1 shot, so stock does scale trigger effects by the member Scale (3.5's open item "the trigger effect's scale",
  answered `[I]`), and the sizes were right; only the motion was not.
  **Fix**: `particlePlacement` world = (local with its linear part and translation x the record's scale) x record, as
  4789's `particles_tool` already builds it; `systemScale` = visScale x scale unchanged. At record scale 1 the matrix is
  unchanged. This replaces W276's rule `[I]` (5.13.1 stage 1: "systemScale = the record's scale", the matrix without
  it). Tests: `placement_is_local_then_record` now asserts the stock rule; `record_scale_moves_and_sizes_alike` (two
  instances, one seed, scale 1 and 0.5: offsets and sizes halve alike). Callers: only `ParticleEffectSet::placementOf`
  (the server's `SrvParticleScene`, `c5r_particle_shot`, the render and units tests); 4789's tool and the stage A
  counts do not call it.
- **Short one-shots never drawn: the end stopped them before their first tick** `[C code]`. `ParticleEffectSet::tick`
  did age += dt, then `age >= end` stopped the emitters, then ticked them: BLUNT_HIT_MD (duration 0.010 s) at the first
  live tick (about 1/50-1/30 s) was stopped before any birth, had 0 live particles and was erased in that same tick
  (the line: started, frames 0). `c5r_particle_shot` starts its instance lasting, so it drew offline. Not the draw
  order, the watchdog or OwnerEnd. **Fix**: an end inside a tick splits it: the emitters run emitting up to the end
  (bursts fire, rate births for that share), stop, then run the rest of the tick. How stock treats a one-shot shorter
  than a frame is `[I]`: effects-formats.md 2 reads the one-shot flag (+0x70 = 1: "free the instance when its duration
  ends", itself `[I]`) and leaves open whether live particles die out or vanish; neither 5.11 nor 5.14 reads Fork's
  first update after a start. Tests: `one_shot_shorter_than_a_tick_births` (rate 300 / s for 0.010 s: 3 births in a
  1/30 s tick; a burst of 5: 5) and the units case `particles_one_shot` (a 0.010 s particle-only one-shot through
  UnitsHost must draw and its line say frames > 0).
- **The line** (TEST ONLY) now ends with `; scale S, record x (x, y, z), up (x, y, z), peak centre offset (dx, dy, dz),
  duration D[ lasting], end: its duration | a stop at age A | lasting, no stop seen, moves N (hidden after H), last
  move at (x, y, z)`: the record matrix's rows 0 and 2
  (where the effect's x and up point after the bone's turn) and the particles' mean offset from the start at the peak
  frame, so the next look says the plume's direction (stock's goes along the barrel, toward the target) and whether
  FIRE_QTIP / ARTILLERY_DUST_TRAIL_SM end by a stop before their first tick. No direction fix without that evidence.
- `c5r_particle_shot --scale S --duration D`: offline shots at the live member scale and as a one-shot of D seconds (0:
  the effect's own duration).
- **The GAP** (plain GAP 4790 [W288], MC #35605 on 0136, 2026-12-07 20:53-21:13 EST; workstation, Release) `[C: these
  runs; render/evidence/0042/4790/failing-first-stage4-thirdlook.txt]`: on the stub the render particle tests failed 3 of
  11 cases (9 checks) and the units case `particles_one_shot` failed with the live look's very line (BLUNT_HIT_MD
  started, frames 0); on the fix the render tests 3 of 3, `particles_one_shot` 1 of 1 (BLUNT_HIT_MD drawn 33 frames,
  peak 15 quads), test_scene_units 186 of 186, `test_particles_key.py` PASS, the divert runner OK. Builds at c1425ea79:
  VP64Server.exe `1dede905...`, x64 DLL `4822a2b2...` (the shared pin folder), proxy `3e41b46c...`, composite
  `52d2ec1c...`.
- **Offline shots** `[L, DIAGNOSTIC, scratch C:/c5-64bit-work/0042/w288/shots, outside git]`: CANNON_SMOKE at record
  scale 0.13 (dist 40) is a compact plume of about 23 x 11 world units at 0.5 s, the scale-1 shape at 0.13 x its size
  (about stock's 22 x 8 `[I]`). The one-shots as one-shots at scale 0.13 all draw from the first 1/30 s tick:
  BLUNT_HIT_MD and _SM (duration 0.010 s) 15 quads, FIRE_QTIP (**0.100 s**) 3 then 12, ARTILLERY_DUST_TRAIL_SM
  (**0.100 s**) 3 then 10. So FIRE_QTIP and DUST_TRAIL_SM last at least three live ticks and the split tick does not
  explain their 'frames 0' live `[C for the durations]`; both follow bones (lasting, moved), so the candidates are a
  stop before their first tick or a move whose FOWMask test hides them (`in.shown` false) `[I]`. The line now also says
  `moves N (hidden after H), last move at (x, y, z)`; the fourth look decides, no fix before it.

**Live look, fourth attempt (W288, account B, 2026-12-07 21:30-21:48 EST) `[L]`: the plumes and the hits are drawn;
the cannon's plume points the wrong way; the fuse and the dust trail are stopped before their first tick (not passed).**
- **Jobs**: quiet testbed tb1-55 (EXE build 4390913), REL55-TINY_0008, look_4790.py cannon + artillery, crop-max
  1500x880, MC grant #35620. Stock 20261207-213018-95c7: both cases recorded (601 frames each), but the harness stop
  failed (`os.replace` of `run/harness_state.json`: PermissionError WinError 5), exit 6, the game left running; on the
  MC's word (#35640) job 20261207-214011-406a (scratch `recover_95c7.py`: the newest autosave unchanged over 30 s, the
  harness's safe stop rc 0, capture_job's `stock_restore` over 95c7's work/cap, provision verify rc 0, every autosave
  equal by hash) cleared it. Product 20261207-214228-8a49 (builds at c1425ea79), exit 0, autosaves equal.
- **Counters** (product): diverted 49, scene starts 49, draws 13,761, quads 125,697 (third look 7,443 / 96,369), draw
  failed 0, aux missing 0, host skipped 0; LOUD only the known 0789 store line.
- **Fixed** `[L, the lines and the frames]`: every BLUNT_HIT_MD / _SM (24) drawn 52-68 frames, peak 15 quads, at the
  Warriors' pixels (third look: frames 0). CANNON_SMOKE x 3 (72-74 frames, peak 81) and the artillery's MUZBLAST_01 /
  IGNITESMOKE_01 now show compact **white plumes** at the muzzles, about stock's size; the artillery's muzzle flash
  (product frames 198-201) and plumes (202-244) look like stock's (frames 220-260) by eye. The record scale is 0.12 for
  the cannon and artillery figures and 0.14 for the Warriors (the member Scale).
- **Not fixed (1): the cannon's plume points 90 degrees off** `[L]`: stock's cannon plumes run right, along the
  barrels toward the target (stock frames 240-330); the product's rise up the screen (world +y) from the muzzles
  (frames 214-232). The lines say why: the cannons' record x axis is (-0.02, 1.00, 0.00) / (0.11, 0.99, 0.00) /
  (-0.24, 0.97, 0.00), world +y, while the barrels point +x (the defender at +x); CANNON_SMOKE runs along the effect's
  +x (offline, identity record: peak centre offset (15.8, -7.3, 0.7) in test_scene_units). The artillery's record
  (x (0.20, 0.98, 0), up (-0.46, 0.09, 0.89)) has its barrel along the bone's -y `[I: z x x = (-0.87, 0.18, -0.47)]`.
  `[I: the bone's orientation from 4793's poser (bone_pose.cpp, "orientation = Rz(yaw) R") lacks a quarter turn about
  z against the frame stock gives a trigger effect; or the effects expect the bone's -y as their +x. Not 4790's
  files.]` *(Corrected 2026-12-07 by W290, ticket 5361, the paragraph after the fifth attempt: neither; stock's
  CANNON_SMOKE runs along its local -y at an identity record, ours along +x, so the poser's record gives stock's look.)*
- **Not fixed (2): FIRE_QTIP x 6 and ARTILLERY_DUST_TRAIL_SM x 2 are stopped before their first tick** `[L]`: their
  lines say `duration 0.100 lasting, end: a stop at age 0.000, moves 0`: lasting (bone-following) starts whose stop
  arrives before the set's next tick, so they never emit (frames 0). Not FOWMask (hidden after 0 moves). How stock
  treats a stop that comes before Fork's first update is `[I]` (not read). **Fixed by W289 (next item)**; (1) went to
  lead-0042 as the third follow-up draft (`render/evidence/0042/4790/followup-draft.txt`; lead-0042 #35660: it does not
  block 4790's READY, the particle route being TEST ONLY under `render_particles`).

**The deferred stop (W289, account B, 2026-12-07 22:00-22:42 EST): a stop before an instance's first tick takes effect
after that tick.**
- **The rule** (`ParticleEffectSet::stop` / `tick`, `render/src/effects/particle_effects.cpp`, fix 0a976696e): a stop that
  comes before the instance's first tick with dt above 0 is only marked (`stopDeferred`); the first tick emits as if no
  stop had come (the burst fires, the rate births for that tick) and its particles are drawn; the stop is taken at the
  start of the next tick, before that tick's births (held particles, `kAgeHold`, die then: drawn once). A re-post before
  then takes the stop back. Counted in `ParticleSetCounters::stopsDeferred`, said as `stops deferred N` in the counters
  line (before `live N`). A stop after the first tick is taken at once, as before. Stock's own order (whether the EXE's
  Fork system makes its first update before a stop that arrives in the start's frame) is `[I]`: 5.11 and 5.14 do not
  read it; the rule is W288's PLAN as lead-0042 accepted it (#35660): under the old rule a lasting effect stopped in its
  start's frame never had a particle.
- **Tests** `[C: the GAP's runs, render/evidence/0042/4790/failing-first-stage4-stopdefer.txt]`: render
  `stop_before_first_tick_emits` (rate 300 / s: 10 births in the first 1/30 s tick; a burst of 5: 5; held: 10, then
  dropped at the second tick; the others drop within 26-39 ticks; a re-post takes the stop back) and the units case
  `particles_stop_before_tick` (FIRE_QTIP, lasting, stopped before any tick, through UnitsHost). On the stub 50216df1e
  both FAIL, the units case with the fourth look's very line (FIRE_QTIP, frames 0, `a stop at age 0.000`); on the fix
  both pass (FIRE_QTIP drawn 11 frames, 30 quads, `stops deferred 1`), test_scene_units 187 of 187, the key test and the
  divert runner pass.
- **Builds** at 65fa81d59 (shared pin folder, no LTO link): VP64Server.exe `0dddbeaf...`, x64 DLL `4822a2b2...` (pin),
  proxy `d2b91033...`, composite `5b4b3da0...`.

**Live look, fifth attempt (W289, account B, 2026-12-07 23:08-23:15 EST) `[L]`: every diverted effect draws; 4790's
own defects are closed (passed, with the plume direction left to the third follow-up draft).**
- **Job**: quiet testbed tb1-55 (EXE build 4390913, stamp 0x546CD0A8), REL55-TINY_0008, look_4790.py --arm product,
  cannon + artillery, crop-max 1500x880, `render_particles = 1` (TEST ONLY), builds at 65fa81d59, MC grant #35703.
  Product 20261207-230852-2fb7 exit 0, autosaves equal, frontend restore rc 0. The stock control stays
  20261207-213018-95c7 (fourth attempt).
- **Counters** (the last line of server.log): diverted 49, scene starts 49, draws 14,547, quads 127,155, draw failed 0,
  aux missing 0, set dropped 49, **stops deferred 8**, live 0, host skipped 0; LOUD only the known 0789 store line.
- **Every one of the 49 TEST ONLY instance lines says frames > 0**: FIRE_QTIP x 6 16-23 frames (peak 1 quad at record
  scale 0.12), ARTILLERY_DUST_TRAIL_SM x 2 52-53 frames (fourth look: 0 for both; each line still `lasting, end: a stop
  at age 0.000`), BLUNT_HIT_MD x 12 54-67, BLUNT_HIT_SM x 11 44-65, CANNON_SMOKE x 3 72-74, CANNON_IGNITE x 3 78-80,
  ARTILLERY_MUZBLAST_01 x 4 71-73, ARTILLERY_IGNITESMOKE_01 x 4 60-67, TANK_DUST_RING_MD x 4 53-56.
- **By eye** `[L, coarse; frames in scratch only]`: the cannons' small orange fuse flames are now seen (product frames
  196-231; stock shows small orange flames at its cannons in frames 226-231; their exact place against stock's was not
  judged); the white plumes and the artillery's flash and plumes look as in the fourth look. The two dust trails' lines
  put them left of the crop at their last camera (pixel x below 0): drawn, not judged by eye. The cannon's plume still
  rises up the screen (defect (1), third follow-up draft).

**Ticket 5361: the plume's quarter turn is in the particle route's effect-local frame, not in the bone poser** (W290,
account B, branch `task-5361-bone-effect-frame`, 2026-12-07 23:0x-23:5x EST; offline: no build, no game; the
scripts and the game data they read stay in scratch `C:/c5-64bit-work/0042/w290`, outside git, D83). Replaces the fourth
look's `[I]` "the bone's orientation from 4793's poser ... lacks a quarter turn about z against the frame stock gives a
trigger effect; or the effects expect the bone's -y as their +x" (both candidates of the third follow-up draft).
- **Stock at an identity record** `[L: 4788's sweep, 5.10.2's J2, starts s127_r1 and s127_r2 = ART_DEF_VEFFECT_CANNON_SMOKE
  started by the driver as a 0x29 at orient (0, 0, 0, 1), scale 1; values from 5265's fit table, 5.11.5]`: the plume runs
  along **world -y**. The Fork group's fitted velocity is (-1.1, -58.2, 3.4) and (-3.8, -87.9, 3.0) per s, the
  FakeVolume groups' first rows move at about -312 per s along y, and the spawn lies at y -9 to -30 (the Transform's
  Translation y is -8.5).
- **Ours at an identity record** `[C: c5r_effects_particles (4789's tool) of 5358's Release tree, --effect
  ART_DEF_VEFFECT_CANNON_SMOKE, 8 seeds, the pure_vp install]`: emitters 1-3 of `fx_cannonfiring_smoke.psb` (box, the cone
  about file +y) run along **world +x** (mean x 50, 84, 107 at 0.1, 0.2, 0.3 s for emitter 1). `effectLocal` takes the
  base definition's Rotation (0, 0, -90) (`civ5artdefines_viseffects.xml` of EffectData.fpk; no DLC file redefines it),
  which turns file +y to +x.
- **The live record** `[L: the fourth look's TEST ONLY lines]`: record x = world +y, up about +z, so its y row
  (up x x) = (-1, -0.02, 0). Stock's local -y turned by that record runs along **+x, along the barrels** (stock's frames
  240-330); our local +x turned by it runs along +y, up the screen (the product's frames 214-232). So the poser's record,
  unchanged, gives stock's look once the local direction is stock's `[I, strong: the record's y axis is the one checked;
  x and up follow for a right-handed frame whose up is near +z]`.
- **Not only CANNON_SMOKE** `[L: the sweep's fitted directions; C: our tool's early motion, 0-0.1 s, with --effect]`:
  BOAT_CANNON_SMOKE_MD (Rotation (0, 0, -90)) stock -y, ours +x; BOAT_CANNON_SMOKE_SM, IRONCLAD_CANNON_SMOKE_REAR,
  SHIP_OF_THE_LINE_01 / _04, ANTI_TANK_MUZBLAST_01, ARTILLERY_MUZBLAST_01 ((-90, 0, 0)) stock -y, ours -z (checked by the
  tool for BOAT_CANNON_SMOKE_SM); DESTROYER_CANNON_SMOKE_SM ((90, 0, 0)) stock +y, ours +z; CARRIER_CANNON ((110, 0, 0))
  stock (-0.1, 0.94, 0.33), ours (0, 0.33, -0.94); ARTILLERY_IGNITESMOKE_01 ((0, 180, 0)) stock -x, ours -y. CANNON_IGNITE
  ((90, -20, -20); the same four emitter kinds as CANNON_SMOKE, the same +0x1F8 bytes 00 01) agrees, +z, as do most
  (90, 0, 0) effects (5.11.8). The mismatches are the guns' smokes and muzzle blasts.
- **No change of `effectLocal` alone explains them** `[C, arithmetic]`: a cone about file +y turned by one quarter turn
  about z can never run along -y, and the (90, 0, 0) / (-90, 0, 0) pairs fit no fixed axis swap, Euler order or angle
  sign. (Written 2026-12-07 with "the rule is not read"; the read below, 2026-12-08, names the missing step.)
- **The read: each emitter has its own matrix** `[C: headless Ghidra, -readOnly -noanalysis, build 4390913, the copy of
  5265, W290's GAP of 2026-12-08 01:09-01:12 EST, #35866 / #35874; nothing of the listing kept, D83]`: Fork's per-emitter
  update builds the emitter's world as **the emitter definition's own 4 x 4 matrix x the system's matrix** (row vectors)
  and stores it in the emitter; the birth turns the shape's start point and direction by that product. The definition's
  matrix is the parameter set's +0x1A8, which is the block's **+0x2B8** (the parameter set starts at block +0x110, 5.11.2);
  every `.psb` emitter block holds a full 4 x 4 there (the same 64 bytes again at +0x46C or +0x5A8) `[C: the block bytes of
  the install, scratch script]`. A second flag of the emitter definition (+0x178 bit 0x200) also multiplies in the
  emitter's previous matrix; its use is not read (counted, not applied, in 5361's code). *(Read and applied
  2026-12-08 by ticket 5374, section 5.24: each placement makes the stored world x A x S.)* On the install `[L: test_particles' install_every_block_decodes,
  2026-12-08, the pure_vp install]` **766 of 1,162 blocks** carry a matrix other than the identity and **none** carries
  flag 0x200. Examples: `fx_cannonfiring_smoke`
  rows x (0, -1, 0), y (1, 0, 0), z (0, 0, 1) (file +y to +x); `fx_cannon_ignite` identity (one emitter with a translation
  (-3, -10.5, 0)); the boat and modern boat cannon smokes and `fx_carrier_cannon` x (1, 0, 0), y (0, 0, -1), z (0, 1, 0)
  (file +y to -z); `fxp_howitzerignitesmoke_01` file +y to +x; some carry a translation (one (0, 0, -17.3)).
- **The read: the VisEffect's matrix** `[C, the same GAP]`: the loader turns Transform Rotation (degrees) into D3DX's
  yaw-pitch-roll matrix with **yaw = Rotation y, pitch = Rotation x, roll = Rotation z** (row vectors: about z first, then
  x, then y), then multiplies the Translation; the Scale is kept apart (1 when 0 or below). The instance's matrix is that
  matrix x the record, its scale the Transform Scale x the record's scale, and Fork's system places itself at a scaling
  matrix of that scale **before** the instance's matrix: so the scale scales the emitters' matrices and the births, and
  not the Translation. `effectLocal` had x, then y, then z (the two agree when at most one angle is not 0, so CANNON_IGNITE's
  (90, -20, -20) was 20 degrees off), and W288's `particlePlacement` scaled the Translation by the record's scale.
- **The chain explains every mismatch above** `[C, arithmetic; L for the stock side]`: CANNON_SMOKE: file +y, x the
  emitter's matrix -> +x, x Rotation (0, 0, -90) -> **-y**; the boat smokes: +y -> -z, x (-90, 0, 0) -> -y; the destroyer:
  +y -> -z, x (90, 0, 0) -> +y; CANNON_IGNITE: identity, x (90, -20, -20) in yaw-pitch-roll order -> +z exactly.
- **The fix (ticket 5361)**: `decodeEmitter` reads the matrix (`psbf::kEmitterMatrix`, `EmitterParams::matrix`; 16 zeros
  read as the identity, a non-finite entry refused); `ParticleEmitter` places itself at `emitterWorld` = its matrix x the
  system's placement (init and move), and the draw's emitter axes read the same product; `effectLocal` turns z, then x,
  then y; `particlePlacement` scales the linear part only. `effectLocal` also serves `model_effect_draw`
  (`render_model_effects`, 0) and the test-only `resolveProjectileModel`: nothing shipped. The tests and the sweep's
  before / after table are in the ticket's READY (`render/evidence/0042/5361/`).
- **The fix checked** `[L: W290's GAP 2026-12-08 02:50-03:22 EST, #35933 / #35960, branch task-5361-bone-effect-frame]`:
  failing-first at the tests-first commit c260f5810 (test_particles 14 failed checks, test_particle_effects 9,
  test_projectile 2), all pass at the fix, render ctest 122 of 122. Offline sweep (`render/evidence/0042/5361/sweep_dirs.py`,
  4788's sweep vs 4789's tool before / after, table in `render/evidence/0042/5361/sweep-gate.txt`): **511 -> 629 of 716**
  stock groups agree within 45 degrees; of the 17 gun smokes and muzzle blasts in the gate's list, 15 now agree in every
  stock group (CANNON_SMOKE 0/2 -> 2/2, SHIP_OF_THE_LINE_04 0/12 -> 12/12, BOAT_CANNON_SMOKE_MD 0/8 -> 8/8; CANNON_IGNITE
  stays 5/5) and two only in part: AIRSHIP_MUZBLAST_1 0/4 -> 2/4, ANTI_AIR_MUZBLAST_01 2/7 -> 5/7 *(corrected 2026-12-08
  by W292 on lead-0042 #36007; replaced "every gun smoke and muzzle blast of the list above now agrees")*. The script's compare
  reported 3 groups lost, all on the ring-out dusts MECH_FOOT_DUST_DIRT / _SAND; at 64 seeds instead of 4 their drift is
  the same before and after within one standard error, the rings lie in world y-z both times, the SAND group agrees before
  and after, the DIRT group disagrees before and after (and stock's two runs of it disagree with each other, cos 0.62):
  0 lost `[L, offline; I that 4 seeds were the cause]`. Lesson: one mean direction per emitter is noise for a ring (per-seed
  sd 20-32 units/s against drifts of 7-42); use many seeds, or another measure, for radial emitters.
- **The fix seen live** `[L: W292, 2026-12-08 04:17-04:33 EST, quiet testbed tb1-55 (VP 5.5 copy, EXE Steam build
  4390913), save REL55-TINY_0008, spawned UNIT_CANNON and UNIT_ARTILLERY shots on a barbarian Warrior, ServerCombat = 1,
  QuickCombatAnimations = 0, look_4790.py --crop-max 1500x880; branch task-5361-bone-effect-frame @c81091282, server
  VP64Server.exe 3e53c19d with the pin DLL 4822a2b2 (pin-b2690b0e1-release-pgo), composite fd6a44e5; GAP #35986 /
  #35989 (test_scene_units 187 of 187, test_particles_key and run_particle_divert_test pass); stock control
  20261207-213018-95c7]`. Arm 1, `render_particles=1` (TEST ONLY, job 20261208-041732-46e1): the three CANNON_SMOKE
  instances' peak centre offset is (9.4, -1.0, 0.4), (9.2, 2.3, 0.5), (9.3, 0.2, 0.3), along world +x, the barrels
  (before the fix, job 20261207-230852-2fb7: (1.1, 0.9, 0.0) and the plume up the screen); by eye the plume runs along
  the barrels as in stock's frames 240-330, and the artillery's muzzle smoke leaves along its barrels as stock's; counters
  draws 14,658, draw failed 0, aux missing 0; one LOUD line, the known 0789 store line. Arm 2, `render_particles` absent
  (= 0, the shipped path, job 20261208-042703-63f4): no `particles (4790)` line and no TEST ONLY line in server.log, the
  plume along the barrels as stock's. Both: fights exit 0, autosaves equal by hash.
- **What ships is not affected** `[I; L for the cannon, arm 2 above]`: the route S trigger starts at bones (`[Renderer] ServerCombat` = 1, default ->
  `render_units_triggers=1`; `TriggerEmitter::transform` -> `FightGeometry::boneTransform` -> `BonePoser`) and the held
  projectile starts (`render_units_projectile_pose` = 1, default; 5064) carry the poser's frame to the EXE, whose own
  Fork and model code turn the effect: by the item above that frame is stock's. Only the TEST ONLY server routes
  (`render_particles`, `render_model_effects`, both 0, D255) use our effect-local frame; `render_units_props` (0,
  internal) uses the poser as well.

### 5.14 Fork's particle draw read statically: the nine open seams of 4790 (ticket 5289, W280, account B, branch `task-5289-particle-draw-read`, 2026-12-06/07)

This section settles the nine draw-side items that 4790 (5.13 and 5.13.1, on `task-4790-particle-drawing`) keeps as
counted seams in `DrawOptions`. Everything was read on EXE build 4390913 only (D202). Reading times: 2026-12-06
23:0x-23:2x EST (P, R) and 2026-12-07 14:44-14:50 EST (G), on the workstation. All outputs stay outside git (D83): no
program text, no decompiler text and no per-emitter values appear here. Behaviour is described in our own words, and
the addresses are old-build VAs.

- **P** `[C programs]`: the twelve Fork programs, taken from the old build's EXE at the VAs in
  `shell/common/fork_programs.h` (12 of 12 SHA-256 digests equal) and disassembled with the system's
  `d3dcompiler_47.dll` (runbook 4.7a's method; scratch script `C:/c5-64bit-work/5289/scripts/forkdis.py`).
- **R** `[C records]`: 4788 a3's tap records (5.10; J1 `20261206-050640-2be0`, J2 `20261206-074235-d82e`, J3
  `20261206-102315-a451`). Every twelfth `.ptz` file was read (40 files, every fourth frame: 124,377 quads, all four
  vertices of each). The fit table's 223 single-assigned emitters were joined to their draws in 60 files and to the
  install's 1,162 distinct blocks. Scripts `recstats.py`, `joinstats.py`, `c0tint.py`, `c1f9.py`, `flagbits.py`,
  `blendops.py`, `slotnames.py`, `find256x4.py` in `C:/c5-64bit-work/5289/scripts/`.
- **G** `[C decompile]`: six short headless Ghidra calls on the copy `C:/c5-64bit-work/5265/ghidra` (read only,
  `-noanalysis`), in the plain GAP 5289 on 0136 (MC #35168 to #35184). Float constants were read from the old build's
  file with `consts.py`.

#### 5.14.1 How stock builds a Fork vertex `[C G, P]`

- **The per-particle loop** (0x8F5AC0, once per emitter per frame) walks the emitter's **live list in its own order**
  (no sort; item 5). For each particle it calls one **quad builder**, picked per emitter by a table (0x8FA030). Each
  particle passes in: its position (particle +0x20), TANGENT.y = the angle row's x (block +0x1A8) x pi / 180, TANGENT.z =
  the particle's own angle (particle +0x58), the size row's x and y (block +0x198, +0x19C), the particle's size
  (particle +0x54), the particle's colour (four floats, particle +0x40) and the UV rectangle of its frame cell. The
  frame cell also names the texture (t0). When t0 changes from one particle to the next, the batch is closed and a new
  draw begins, which is why one emitter can take several draws (5.9.1).
- **The builder** (block byte +0x1F9, read through 0x897760) `[C G; counts C over the 1,162 blocks]`:
  - **0 = the "axis" quad** (0x8F8DD0; any value other than 1-4 also lands here; 479 blocks, 124 of them
    FakeVolume). v0 gets BINORMAL = +A with TANGENT.x = h; v1 gets -R with w; v2 gets +R with w; v3 gets -A with h.
    TEXCOORD0 is (u0, v0), (u0, v1), (u1, v0), (u1, v1), with indices 0,1,2,2,1,3. The result is a diamond whose tips
    carry the texture's corners. TANGENT.y (for example 45 degrees) turns it back into an upright rectangle.
  - **1 = the "corner" quad** (0x8F9730; 650 blocks; also forced by bit 0x8000000 of +0x178). The BINORMALs are the
    unit directions of (A h - R w), -(A h + R w), (A h + R w) and (-A h + R w), in that vertex order. All four vertices
    get TANGENT.x = (w + h) x 0.7071. The corners therefore lie on the w x h rectangle's diagonals: a rectangle, a
    square when w = h. This is the source of the 90-180 degree BINORMAL angles in R.
  - **2 = the "strip"** (0x8F9140; 32 blocks; also forced by bit 0x40000000). Each particle adds two vertices, -R and
    +R with TANGENT.x = w. From the second particle on, each also joins the previous pair with two triangles. This is
    R's second index kind, 0,1,2,1,2,3: a trail along the live list. *(2026-12-08, W294, 5.15 `[C records]`: the
    buffer holds one 4-vertex segment per particle after the first, the newer pair then the older; UVs and order there.)*
  - **3 = a triangle** (0x8F9BC0, 3 vertices, 1 block). **4 = not drawn**.
  - Here w = size row x x size x 0.5, h = size row y x size x 0.5 (the 0.5 is the float at 0x9FCF90, the 0.7071 the one
    at 0xA9B74C). A and R are the emitter's "up" and "right" vectors below. In the axis and strip builders they are
    used as they come, not normalised.
- **The emitter's axes (A up, R right, N = NORMAL)**, set once per emitter (0x8FA070), with the first match winning
  in this order. Bits are those of +0x178; the constants come from the old build's data at 0xCA0010..0xCA0033.
  - 0x08: A (0, 0, 1), R (0, 1, 0), N (1, 0, 0). 1 block.
  - 0x10: A (0, 0, 1), R (1, 0, 0), N (0, 1, 0). 31 blocks.
  - 0x20: A (0, 1, 0), R (1, 0, 0), N (0, 0, 1). 108 blocks.
  - 0x40: A = the emitter's placed x axis, R = its z axis, N = its y axis (rows 0, 2 and 1 of the emitter's matrix at
    +0x110, each normalised). 51 blocks.
  - 0x800000, 0x1000000, 0x2000000: A = the emitter's x, y or z axis (normalised), N = the camera's back vector,
    R = A x N (not normalised). 1, 16 and 1 blocks.
  - Otherwise the camera's axes: A = the view's up, R = its right, N = its back. 682 blocks.
- **Per particle**, two bits replace the emitter's axes:
  - 0x80000 (6 blocks): the particle faces the emitter's origin (a right-handed look-at from the particle to the
    emitter's translation, with world x as the up hint) `[C; the column order I]`. *(Settled 2026-12-08 by 5.15 `[C
    records]`: N = unit(p - origin), R = unit(world x x N), A = N x R.)*
  - 0x4000000 (265 blocks, only without 0x80000): A = the particle's velocity, normalised; N = the camera's back;
    R = A x N, not normalised. These are velocity-stretched streaks. A particle at rest gives a NaN A, hence R's
    NaN BINORMALs; the GPU drops those quads.
- **Colours** `[C G]`: COLOR0 = the particle's colour (the keys), x 255, rounded. COLOR1 = the emitter's tint (block
  +0x1B8..+0x1C4, x 255), set once per emitter (0x8FABB0). TANGENT.w = 1. NORMAL = N on all four vertices.
- **The blend** `[C G; R for the counts]`: +0x21C picks one of eight blend states made at start-up (0x8F8BD0).
  Every one has alpha ONE / ZERO, ADD and all four channels written. Colour by value:

  | Value | Colour blend |
  |---|---|
  | 0 | SRC_ALPHA / INV_SRC_ALPHA, ADD |
  | 1 | ONE / ONE, ADD |
  | 2 | SRC_ALPHA / ONE, **REV_SUBTRACT** (darkens; 312 such draws in R) |
  | 3 | ZERO / SRC_ALPHA |
  | 4 | ZERO / SRC_COLOR |
  | 5 | ONE / INV_SRC_COLOR |
  | 6 | SRC_ALPHA / ONE, ADD |
  | 7 | **ONE / INV_SRC_ALPHA**, ADD (2,870 such draws in R) |

  Values above 7 leave the previous emitter's state bound.

#### 5.14.2 The nine items, each with the change for 4790

1. **BINORMAL / NORMAL** `[C G, P, R]`: BINORMAL is **per vertex**, NORMAL per quad (the rotation axis). The vertex
   program builds each corner as POSITION + TANGENT.x x (BINORMAL turned about NORMAL by TANGENT.y + TANGENT.z, in
   radians). TANGENT.x is per vertex in the axis builder. **4790:** keep `binormalPerQuad = false`. Mode 0 (+0x1F9 = 0,
   now "the plane's up on all four vertices") is **wrong**: build the axis quad of 5.14.1. Add the strip (2) and
   triangle (3) builders, or count them as not drawn (33 blocks). For the corner quad, TANGENT.x = (w + h) x 0.7071 with
   w and h from the size row's **x and y**, and the BINORMALs normalised from A h and R w. 4790 now uses size[0] / 2 and
   unit corners. That is right only for a square **if** 4789's size[0] equals 2 x 0.7071 x w: a check for W279 against
   the records' TANGENT.x (`[I]`: a factor of 1.41 in size is possible; 5.12.5's size term 0.26 may hold it).
2. **The 0x40 facing** `[C G]`: N = the emitter's placed y axis (4790 has this right), A (up) = its x axis, R (right) =
   its z axis. 4790 builds up and right from the world axes and must use the emitter's x and z instead. **4790 also
   lacks** the facings 0x08 (1 block), the axis locks 0x800000 / 0x1000000 / 0x2000000 (18 blocks), the per-particle
   velocity streak 0x4000000 (265 blocks) and "face the emitter" 0x80000 (6 blocks). The velocity streak is the
   largest of these: with the camera's axes instead, those emitters draw upright squares where stock draws streaks.
3. **t1 AuxSampler0** `[C P; C counts; I the binding]`: sets 45-48 do not sample t1 in either pass, so **4790's
   8 x 8 white default is harmless** for them. Set 49 samples t1 as a shading gradient. 338 of the 342 FakeVolume blocks
   (and no other block) name one `fx_gradient_*.dds` of the install (256 x 4, BC3, 3 mips: the t1 that R holds in 2,174
   of 2,385 m49 draws). The per-emitter set-up keeps a handle from the block's second name list (count +0x290, entries
   from +0x294) beside t0 in each draw batch `[I: that handle is t1]`. **4790:** for set 49, bind that block's gradient
   `.dds` as t1. The 128 x 128 t1 of the other 211 m49 draws is not placed.
   *(Trace 2026-12-07, W283, 5.13.1 stage 3: not every gradient is 256 x 4; `fx_gradient_wtdkgrywt.dds` loads as
   128 x 128, BC1, 8 mips.)*
4. **COLOR0's tint** `[C G, P, R]`: COLOR0 = the keys only, COLOR1 = the tint, and the vertex program multiplies them
   (R: COLOR0 = key x 255 within 4 in 245 of 276 joined rows with a non-white tint; key x tint in none).
   **Keep `colour0TimesTint = false`.** (The draw record of 0x8939A0, 5.11.6, holds keys x tint, but the quad writer
   does not read that record. It reads the particle.)
5. **Sort inside a draw** `[C G, R]`: none. Quads follow the emitter's live list; R's depth-vs-order rank correlation
   spreads over -1..+1. **Keep `sortInsideDraw = false`.** The live list's order is 4789's particle order. The order
   of emitters against each other was not read. *(Corrected 2026-12-08 by 5.15 `[C records]`: the live list is newest
   first, 4789's draws() backwards; was "4789's particle order".)*
6. **+0x21C = 7** `[C G, R]`: **ONE / INV_SRC_ALPHA**. Also **2 is REV_SUBTRACT**, not an additive SRC_ALPHA / ONE.
   3 and 4 are multiplicative (no block uses them). **4790:** take the table of 5.14.1. `blendKnown` is then true for
   0-7, and above 7 the previous state stays bound (count it).
7. **Pass 1** `[C P]`: every set's pass 1 is pass 0 with rgb raised to the power 2.2 (a linear-light variant). R holds no
   pass-1 draw among 1,346 (5.1) and none in the 40 files read here. What selects it was **not read** (the batch's draw
   call was not reached within the GAP). **Keep "pass 1 not drawn".**
8. **FakeVolume (49) draws nothing offline** `[C P, G; I until 4790 re-runs]`: the programs need only what 4790 binds.
   An unbound or white t1 still gives a shade of 1, so t1 cannot zero the output. The cause is item 1: 124 of the
   342 FakeVolume blocks (and 355 Default blocks) use builder 0. 4790 writes one BINORMAL on all four vertices for
   those, so every corner lands on the centre. **Change:** the axis quad (item 1); then re-check the 0-pixel emitters
   and the SRC_ALPHA / ONE lighthouse.
9. **Soft edges** `[C P]`: in stock the only per-pixel factor of a 45-48 quad is t0 (rgb x COLOR0 x COLOR1, alpha t0.a x
   COLOR0.a x COLOR1.a), and t1 plays no part. The falloff is t0's own: its alpha under the SRC_ALPHA blends, its rgb
   under ONE / ONE. Hard square edges offline therefore mean t0 arrives without its falloff. Candidates: alpha lost
   on load (BC1 / BC3 read as opaque), a cell UV wider than the cell, or a texture other than the frame cell's (stock
   takes t0 per particle from its cell). **Change:** compare t0 as bound against the `.dds` file. Not t1.

#### 5.14.3 Corrections to 5.13 / 5.13.1 (2026-12-07, W280; those sections live on `task-4790-particle-drawing`)

- 5.13's BINORMAL row: "+0x1F9 = 0 gives the camera's up ... `[I: 1F9 = 1 corner-aligned, 0 axis-aligned]`" is
  **replaced** by 5.14.1's builders. The camera's up was vertex 0 of the axis quad: v0 = +A. 5.13 read only vertex 0.
- 5.13's blend row: values **2 (REV_SUBTRACT) and 7 (ONE / INV_SRC_ALPHA)** are now known (5.14.1's table). It was "2
  and 6 = SRC_ALPHA / ONE; 7 not known".
- 5.13's NORMAL row, 0x40 = "varies per emitter `[I: an axis of the emitter's placed matrix]`": **[C] the emitter's y
  axis**, with up = its x axis and right = its z axis.
- 5.13.1 "The open items as seams": `colour0TimesTint` false, `binormalPerQuad` false, `sortInsideDraw` false,
  `cbTransposed` false and "pass 1 not drawn" are **confirmed** (they stop being `[I]`). t1's white default is
  confirmed for 45-48 only. "The 0x40 facing = the emitter's placed +y" holds for NORMAL only. "+0x21C = 7 = default
  blend" is replaced by ONE / INV_SRC_ALPHA.

Not read (open): what selects pass 1; the order of emitters against each other; the 128 x 128 t1 of 211 m49 draws.
*(2026-12-08, W294: the look-at's axes for bit 0x80000 are settled by 5.15 from the records; it was listed here.)*

### 5.15 The strip, face the emitter and the list order, from stock's own draws (ticket 5359, W294, account B, branch `task-5359-strip-triangle-face`, 2026-12-08)

The three draw paths 4790 counted and left out (5.13.1 stage 3), settled **without a static read**: 4788 a3's sweep tap
(5.10; J1 `20261206-050640-2be0`, J2 `20261206-074235-d82e`, J3 `20261206-102315-a451`; oldpc, EXE 4390913) holds the
EXE's own vertex and index buffers of every Fork draw, and 10 of the 23 effects that wait on 5359 (section 7.1) have
sweep orders. Scratch scripts in `C:/c5-64bit-work/0042/w294` (outside git, D83): `blocks5359.py` (the install's blocks),
`stripcheck.py`, `firstseg.py`, `listorder.py`, `facefit.py`, `facecheck.py`, `zerobin.py`. Marks: `[C records]` every
draw of the named files checked by a script, no exception unless said; `[C census]` the workstation install's 1,162
distinct blocks (2026-12-08 08:2x EST); `[I]` a choice.

**Which blocks** `[C census]`: builder 2 (byte +0x1F9 = 2, or bit 0x40000000 of +0x178) **32 blocks**: 15 by the byte,
17 by the bit, all of those 17 also with bit 0x80000000 (meaning not read; nothing here uses it); every strip block has
**one texture frame**. Facings among them: camera 10, velocity streak 7 (the wake, fish, submarine and tank-tread
trails), emitter 0x40 8 (the sword, axe, club and pike trails among them), lock-y 4 (railgun, mech rocket), ground 2,
side 1. Builder 3 (the
triangle): **1 block, in `emitter_shape_test.psb`, which no VisEffect names**: it is never drawn in the game; it stays
counted, not drawn. Builder 4: no block. Bit 0x80000: **6 blocks** (3 wood-shard blocks no VisEffect names; the plane
death trail; the catapult's fiery rock trail; the dromon flame trail, a strip).

**The strip** `[C records: 16 sweep files (orders 34, 41, 49, 51-54, 90, 103, 113, 136, 201, 202, 211, 214, 222; run 1
each), 3,315 strip draws, 37,070 segments, 0 exceptions to any rule below]`:
- One draw per strip emitter per frame (two strip emitters: two draws). The live list gives the strip's order.
- Per particle after the first one **segment of 4 vertices**: v0 / v1 = the previous (newer) particle's pair, v2 / v3 =
  this particle's pair, so n particles give n - 1 segments and a lone particle draws nothing. The indices are
  **0,1,2,1,2,3** per segment, segments 4 vertices apart (R's second index kind, 5.14.1). *(This corrects 5.14.1's "each
  particle adds two vertices ... from the second particle on, each also joins the previous pair": the buffer holds every
  particle's pair twice, once as a segment's older pair and once as the next one's newer pair.)*
- In a pair: BINORMAL **-R then +R**; POSITION, TANGENT, COLOR0, COLOR1 and NORMAL its own particle's; TANGENT.x = its
  w (size row x x size x 0.5), TANGENT.y the block's angle row, TANGENT.z its own angle.
- TEXCOORD0 **(0, 1), (1, 1), (0, 0), (1, 0)** in every segment: u across the strip, v = 1 at the newer pair, 0 at the
  older (the whole texture each segment; every strip block has one frame).
- R and N are the facing's (camera, 0x40 emitter, a lock's R = A x N not normalised, per particle for the streak). |R|
  was 1 in every segment of these files (no lock-facing strip has a sweep order).
- A velocity-streak particle at rest gives BINORMAL **0** in a strip (order 49: 147 pairs, never NaN); quads drop it
  (5.14.1's NaN). Each segment's first pair repeats the previous segment's second (`prev = previous segment cur` in
  every one); the first segment's newer pair is the list's first particle.

**The list order: newest first** `[C records, listorder.py: consecutive frames whose count grew by b, list(N+1)[b:]
against list(N) and list(N+1)[:n] against list(N) by the particles' mean distance]`: strips (orders 90, 41, 49, 34, 51)
81 frame pairs clearly newest-first, **0** oldest-first, 104 unclear (deaths and moves); quads (order 1, a dust trail) 27
newest-first, 0 oldest-first, 23 unclear. Fork puts each birth at the head of the emitter's live list. 4789's `draws()` are oldest
first (births appended), so the draw walks them backwards. *(This corrects 5.14.2 item 5's "The live list's order is
4789's particle order": the order is the same list, reversed. 4790's quads were drawn oldest first until 5359.)*

**Face the emitter (0x80000)** `[C records, facefit.py: orders 116 (TRAIL_PLANE_DEATH_01) and 221 (CATAPULT_FIERY_ROCK_
PROJECTILE), every quad whose NORMAL is not the camera's: 5,198 + 12,212 quads; the point O nearest to all the lines
(particle centre, NORMAL) per frame]`: per particle **N = unit(p - O)** (from the emitter towards the particle), **R =
unit(world x x N)**, **A = N x R**; cos = 1.0000 between each and the rule in every quad (min 1.0000). O is constant over
the frames: the sweep's start point + (0, 2, 0) for 116 (156 frames) and + (0, -1, 3) for 221 (161 frames), i.e. the
emitter's placed origin (its own matrix's row 3 after the Transform and the record, 5.13.1 "Ticket 5361") `[I: the
offsets match the emitters' matrices; the shot tool's origin line checks it, below]`. Both blocks use the axis builder.
A particle **at** O (order 201, the dromon strip: its particles sit at the origin; all 5,100 pairs) gets N = R = 0:
BINORMAL and NORMAL zero, a segment of no area. This settles 5.14.1's "the column order `[I]`".

**As built** (commits: tests first 5359 stub, then the fix; `render/src/effects/particle_draw.cpp`,
`render/include/c5r/effects/particle_draw.h`; nothing in server/):
- `particleOrder`: newest first (draws() backwards) for every builder; `sortInsideDraw` (off, 5.14.2) sorts from that.
  **This changes 4790's draw order inside an emitter** (alpha order of overlapping particles); `render_particles` stays
  TEST ONLY, default 0.
- `particleAxes` (new): the facing's axes, the streak's (false at rest) or the look-at's (at the origin or along world
  x: zero axes, written as they are, a quad of no area). `buildQuad` takes its axes from it.
- `buildStrip` (new): the segments above over the newest-first order, appended to the item's vertices; the renderer
  draws them in one command per item with a second immutable index buffer of `kForkStripIndices` (0,1,2,1,2,3), the
  texture of the newest particle's cell `[I for several frames: no strip block has them; the install test fails if one
  appears]`. Counters `ForkDrawStats::strips`, `segments`; `builderNotDrawn` now counts only the triangle and 4.
- `EmitterAxes::origin`: the emitter's placed origin, filled by `ParticleEffectSet::collect` (one line in
  `particle_effects.cpp`, lead-0042's split #36195 / #36200) from the same `emitterWorld` as the axes.
- `c5r_particle_shot --move VX,VY,VZ` (the record moves, so a strip shows its trail offline) and per time the strips,
  segments and each face-the-emitter item's origin.
- Tests (`render/tests/effects/test_particle_draw.cpp`, synthetic values): `strip_segments_from_the_records`,
  `face_emitter_look_at`, `collect_carries_the_emitter_origin`, the newest-first `particles_in_list_or_depth_order`,
  the streak / face-emitter case of `quad_builders_axis_corner_and_not_drawn`, the install's strip blocks with more than
  one frame (0 required), and the GPU part (a strip of 5 particles: 4 segments, one draw, pixels; the triangle counted;
  a face-the-emitter item drawn).
- **The GAP** `[L: W294, workstation, plain GAP 5359 on MC #36211, 2026-12-08 08:44-09:15 EST, every heavy step
  through quietlock run; logs in scratch C:/c5-64bit-work/0042/w294/gap]`: on the stub 245abbe97 (git archive + local
  settings) `-R c5r_effects_test_particle` FAILS as intended: test_particle_draw 21 run, **6 cases, 29 failed checks**
  (`render/evidence/0042/5359/failing-first.txt`), the other two pass; at the fix 2f99665de plain 3 of 3 passed, ASan 3
  of 3 with 0 ASan reports; `test_scene_units` 188 of 188 (its particles_* cases draw through this code);
  `test_particles_key` PASS; `run_particle_divert_test` OK. test_particle_draw's own lines: install strip blocks with
  more than one frame 0, streaks 265, faces the emitter 6; GPU (hardware) the corner emitter 1,460 pixels as before, **a
  strip of 5 particles 509 pixels, 1 draw, 4 segments**, a face-the-emitter item 1,068 pixels.
- **Offline shots** `[L, DIAGNOSTIC, c5r_particle_shot of the fix, scratch C:/c5-64bit-work/0042/w294/shots, outside
  git]`: **the face-the-emitter origins equal stock's records**: TRAIL_PLANE_DEATH_01 origin (0, 2, 0), CATAPULT_FIERY_ROCK_
  PROJECTILE (0, -1, 3), DROMON_FLAME_TRAIL (0, 0, 0) (its particles at the origin, as the records' zero axes say), at an
  identity record. Strips drawn: WAKE_TRAIL_SM_01 moving 60 / s along x, 2 strips, 16 segments, 19,345 pixels at 2 s (a
  soft wake by eye); WATER_DRIPPING_01 59 segments, 7,557 pixels at 1 s; UNIT_SWORD_TRAIL_01 moving (120, 0, 40) / s, 3
  segments, 637 pixels (a thin tapering ribbon); JET_WINGTIP_TRAIL_01 moving along x **0 pixels**, along y 1,700: a
  camera-facing strip whose trail runs along the camera's right has R along the trail and no width (the rule's own
  consequence, `[I]` the same in stock). builder not drawn 0 and at rest 0 in every shot.
- **Builds for the live look**: VP64Server.exe `32eda0e3...`, x64 DLL `4822a2b2...` (the pin folder
  pin-b2690b0e1-release-pgo), proxy DLL `6d0ec82c...`, shell_composite.dll `218f9615...`.
- **The live look** `[L: W294, quiet testbed tb1-55 (VP 5.5 copy, EXE 4390913), save REL55-TINY_0008, look_4790.py
  --fights melee (a spawned UNIT_SWORDSMAN on a barbarian swordsman; ServerCombat = 1, QuickCombatAnimations = 0),
  --crop-max 1500x880, MC grant #36211; stock 20261208-091822-ca04 and product 20261208-092320-e271
  (render_particles=1, the GAP's builds), both exit 0, "fights exit 0, autosaves equal"; frames in scratch only]`:
  **the live look by eye did NOT match stock.** The strips draw (0 draw failures), but stock's swoosh arcs are absent
  in the product because the trigger emitter stops every sword trail 0.016-0.050 s after its start, while the triggers
  ask 0.11-0.37 s (below). That stop is outside 5359; the follow-up's ticket id goes here once the MC files it.
  - server.log (product), the last counters line: `diverted 13, moved 10, stopped 1, owner stops 6 ... scene starts 13
    ... draws 1818, quads 14058, no texture 0, no program 0, blend unknown 0, draw failed 0, builder not drawn 0, rest
    dropped 0, faces emitter 0, aux missing 0; set started 13 ... dropped 13 ... live 0`; LOUD only the known 0789 store
    line. The 13 TEST ONLY lines: **UNIT_SWORD_TRAIL_01 x 7, every one drawn (frames 2-11, peak quads 1-3, quads
    2-26)**, scale 0.12-0.14; ARMOR_DEATH_SM_METAL x 6 (frames 36-39, peak 35).
  - Every sword trail line ends `duration 0.100 lasting, end: a stop at age 0.016-0.050, moves 0-3`: the records stop
    each trail one to three frames after its start, so it holds one to four particles (one to three segments). The
    swordsman's trigger file gives these triggers durations of **0.11-0.37 s** (ec 1140 0.11, 1100 0.26, 1800 0.30, 2100
    0.37) `[C, fx_triggers_swordsman.ftsxml of 4786's extract, names and numbers only]`.
  - By eye: stock (frames 124-140 of 545) shows large translucent white-lavender **swoosh arcs** along the swings, about
    a figure high, for about 16 frames; the product (frames 112-156) shows none visible at this crop: its trails are
    one to three segments for one to eleven frames. The strip itself is drawn (counters, lines, the offline shots);
    the difference is the trail's life, which the stops decide `[I: the stop is the trigger emitter's (route S, 4793),
    a duration taken shorter than the trigger's or the clip's owner end; not read]`. Follow-up draft:
    `render/evidence/0042/5359/followup-draft.txt`. *(2026-12-08, ticket 5378, 5.17: six of the seven were stopped by
    the divert's any-OwnerEnd rule, 5375's cause 1; the stage-B-only part. The follow-up is 5378.)*

### 5.17 Lasting trails stopped early: which stop, on which path (ticket 5378, W296, account B, branch `task-5378-trail-stops-early`, 2026-12-08)

Offline first, from 5359's product job e271 (`C:/c5-64bit-work/0042/w294/look`), 5375's jobs b6 / a6
(`C:/c5-64bit-work/0042/w295/jobs`) and the code; scratch `C:/c5-64bit-work/0042/w296` (outside git). The install's
trigger files are read for names and numbers only (4786's extract `F:/c5-64bit-work/0042/w7/extract/UnitModels`, D83).

**The sword (5359's look)** `[C: e271 server.log]`: the counters line says `stopped 1, owner stops 6` for the 7
UNIT_SWORD_TRAIL_01 instances: six were ended by the particle divert's any-OwnerEnd rule (`srv_particle_divert.cpp`
before 5375: every owned lasting instance of the fight stopped at ANY OwnerEnd, another figure's ClipEnded included;
5375's cause 1, fixed by its commit 1d007f6fd), one by an explicit EffectStop at age <= 0.05 s. That rule exists only
with `render_particles=1`: the shell's player stops an effect only on its EffectStop, its own clip instance's ClipEnded or
the fight's end (`proxy_effect_player.cpp` `DoStop` / `EndOwned`) `[C]`. With 5375, b6's melee fight (another fight than
5359's look) ends its three sword trails at age 0.116 s, peak quads 7: the trigger 1140's duration 0.11 to the frame
(ageEffects) `[C: b6 server.log lines 702-704; I: which trigger]`. The swordsman's sword-trail triggers (bone
Point_SWORD): ec 1140 time 0.148 duration 0.11, 1100 0.370 / 0.26, 1800 0.244 / 0.30, 2100 0.319 / 0.367.

**The tanks (4794's tankkill)** `[C: b6 pstats_4794.tsv, the panzer trigger file]`: the 12 trail instances are 6 pairs
PANZER_DIRT_TRAIL_MD + PANZER_DUST_TRAIL_SM, i.e. clip 1400 (the only clip with DUST_TRAIL_SM; both triggers at time 0,
duration 0.667, bone TRACKS_ctrl; 1120 and 1140 carry DIRT / DUST_TRAIL_MD for 0.667 / 1 s); pairs start at +0 (two
tanks), +0.17, +2.96, +3.52, +3.69 s. With d = 0.667 s and the lateness under a frame, ageEffects cannot stop them after
0.05-0.16 s: the stop is `TriggerEmitter::endOwner`'s EffectStop at the clip instance's ClipEnded (the 1400 instance ends
and the same clip is re-entered about 0.17 s later) `[C code; I the attribution: effectsEnded / effectsOwnerEnd are not
logged]`. **The shipped path receives the same stops**: in that fight a6 (`render_particles=0`) posts 12 stops (effect
player `stops 47 -> 59`) as b6's divert stops 12 (`stopped 48 -> 60`) `[C: a6 vpproxy.log, b6 server.log]`.

**Stock's rule** `[C: farm-builder-guard.md 15.1, the trigger walk 0x5D65B0 and the poster 0x4CE510; I: which time word
is "now"]`: the walk re-posts a type-0x28 record every frame a trigger's [time, time + duration] overlaps the playing
clip, under the key (model id, trigger index); a re-entered clip re-fires the same trigger to the SAME key, which moves the
one live instance (8.1: one live effect per key); once the posts stop the instance ends by its own duration. So stock
keeps one trail across clip instances and ends it a hold after the last post; the server gives every clip instance's
trigger a new handle and stops the old one at once at its ClipEnded (unit-combat-server.md 11.6 item 4 changed this for
loops, `loopsByFight`, and kept it for lasting effects).

**Step (1), the shipped path against stock**: jobs J2 (stock) and J1 (`render_particles` unset, builds of main a1b9c62d3)
on oldpc tb1-55, `render/evidence/0042/5378/look_5378.py --fights melee,tankkill` (look_4790 with 4794's tankkill case).
`[L, W296, 2026-12-08 10:28-10:39 EST, MC grant #36341, oldpc tb1-55 (VP 5.5 copy, EXE 4390913), REL55-TINY_0008,
QuickCombatAnimations=0; J2 stock 20261208-102843-4af5, J1 20261208-103357-e02c with VP64Server.exe ee4e3dca..., proxy DLL
da613f58..., shell_composite.dll a8c2e7ca..., x64 DLL 4822a2b2...; both "fights exit 0, autosaves equal"; frames in
scratch only, feed vc-20261208-104039-workstation-f14a, DIAGNOSTIC]`: **the shipped trails are not visibly short
against stock.** Melee: stock draws lavender swoosh arcs along the swings for about 12 frames (122-134 of 544); the
shipped path draws arcs of the same size on its own swings (frames 146, 158, 161; route S's choreography differs), not
the one-to-three-segment stubs of 5359's `render_particles=1` look. Tankkill: the tanks' dust trails are faint in both
arms at this crop (the advance: stock frames 320-400, shipped 255-330); no difference seen. J1's effect player: 17
lasting starts, 17 stops, orphan / watchdog / cap stops 0. So 5378 stays p7 (its rule); the ClipEnded stops still reach
the shipped path (a6), and the fix is a parity change behind `EmitterParams::effectsByTrigger`.

**The fix** (W297, 2026-12-08, commit 46a9cddc2; design W296 #36334, accepted by lead-0042 #36335; the default is
lead-0042's decision of 2026-12-08 after step (1)) `[C code]`:
- `EmitterParams::effectsByTrigger`, **default false**: off, `TriggerEmitter` is main's rule byte for byte (test (4) of
  `testEffectsByTrigger5378`). `TriggerStream` (`srv_trigger_stream.cpp`) turns it on only while the server draws the
  particles (`render_particles=1`, TEST ONLY: `cfg.params.effectsByTrigger || particles`), and only then passes every
  VisEffect's own duration (`EffectLibrary::duration(def, -1)`: fBaseDuration x fBaseDurationScale) as its hold
  (`TriggerEmitter::setEffectHolds`, which copies the map). The shipped path (`render_particles` unset) is unchanged:
  step (1) showed no visible gain there.
- On: a lasting trigger effect (any trigger with a duration) is started with `left = d - late + hold` (stock's posts stop
  at the interval's end, then the instance lives its own duration) *(Corrected 2026-12-10 by W310, ticket 5406, 5.28: an
  effect that no ClipEnded released is now stopped at its interval's end, `d - late`, with no hold after it: pure stock's
  sword trail shows no births after the interval, and the hold's EffectMoves on the bone drifted the server's emitter.
  The hold and its renewal window stay for a ClipEnded release only. Was: the hold after every interval's end.)* and its
  records carry **instance 0** (the fight's, as
  `loopsByFight`'s loops; the figure is kept), so no ClipEnded of the shell's player (`EndOwned` matches a clip end on
  player, unit, figure AND instance) or of 5375's divert (the same rule) stops it.
- The same trigger again (same fight seq, player, unit, figure, trigger id, trigger file and effect name) while the effect
  lives or is held **renews** it under its handle: one EffectMove to the new bone transform, `left = d - late + hold`, no
  new start (counter `effectsRenewed`); the posting clip instance becomes its owner for the next release.
- The ClipEnded of that clip instance **releases** it: `left = min(left, hold)`, no stop (counter `effectsReleased`); the
  OwnerEnd record itself is written as before. A fight's end stops it at once (EffectStop before the OwnerEnd, same
  frame), as before.
- The hold when the definitions give none (or a duration not above 0): `EmitterParams::effectHold` = 0.1 s `[I]` (the
  duration on every lasting effect line of 5359's and 5375's TEST ONLY logs).
- Tests `server/tests/effects/test_trigger_emitter.cpp` `testEffectsByTrigger5378` (stub 00a87a122 W296, extended by
  W297): (1) clip 1400 re-entered one frame after its ClipEnded: one start, renewed, stopped d + hold after the renewing
  trigger (24 frames at 30 fps); (2) a clip end without re-entry: stopped a hold later, 0.1 s fallback and 0.3 s from
  `setEffectHolds`; (3) two figures, one released and one renewed: no ClipEnded stops either, every effect record names
  instance 0 while both ClipEnded OwnerEnds name theirs (the shell's `EndOwned` clip rule on the records); the fight's end
  writes the two stops, then the OwnerEnd, in one frame; (4) off: the ClipEnded stops at once, the re-entry starts a
  second effect, the interval ends without a hold.
- `[L, W297, 2026-12-08 12:45-13:01 EST, plain GAP MC #36371]`: on the stub 13 checks fail (every behaviour check; (4)
  only on the stream check, so off was already main's rule); with the fix 4900/0 plain and under ASan (canary caught),
  the routes, walk effects and particle divert runners (5375 merged) and the particles key pass, test_scene_units
  188/188. The stub's stream checks were themselves wrong for clip 1400 (a Movement clip, `checkStream(recs, true)`;
  fixed in 9db2090b3).
- 5375's divert (merged 2026-12-08) keys an owned instance on its START record's instance and stops it on a ClipEnded only
  when (player, unit, figure, instance) match; so the instance-0 records are ended only by the fight's end there too, as
  in the shell's `EndOwned` `[C srv_particle_divert.cpp]`; the check is test (3) on the records (lead-0042 #36369).

**J4, the fix live with `render_particles=1`** `[L, W297, 2026-12-08 13:03-13:08 EST, MC grant #36514, oldpc tb1-55 (VP 5.5
copy, EXE 4390913), REL55-TINY_0008, QuickCombatAnimations=0, look_5378.py --fights melee,tankkill; job
20261208-130319-cb1b, rc 0, "fights exit 0, autosaves equal"; builds of 9db2090b3 (main with 5375): VP64Server.exe
e13afb17..., proxy DLL 1f8366e8..., shell_composite.dll 259cfafb..., x64 DLL 4822a2b2...; frames in scratch only,
DIAGNOSTIC; against W296's J2 stock 20261208-102843-4af5]`, the server.log instance lines (TEST ONLY):
- Sword (melee, fight seq 396, end at 74.811 s): all 7 `ART_DEF_VEFFECT_UNIT_SWORD_TRAIL_01` instances end at `a stop at
  age 0.200`-`0.217` (definition `duration 0.100 lasting`), peak quads 6-9, quads 58-113, moves 7-12; that is trigger
  1140's 0.11 s plus the definition's 0.1 s hold. Before: 0.016-0.050 (5359's e271, the divert's any-OwnerEnd stops) and
  0.116 (5375's b6, ageEffects at the interval's end). The divert's counters for the fight: `stopped 7, owner stops 0`:
  each by the emitter's own stop, none by a ClipEnded; all ended before the fight's end. *(Note 2026-12-10, W310, ticket
  5406, 5.28: since 5406 these unreleased sword instances stop at the interval's end, about 0.1 s, as the 0.116 of b6;
  the 0.2 s here was the hold, which pure stock does not show for the sword.)*
- Tanks (tankkill, fight seq 509, end at 111.827 s): 10 trail instances. `PANZER_DIRT_TRAIL_MD` (definition `duration
  0.000`, so the 0.1 s fallback hold): stops at age 0.183, 0.183, 0.184, 0.251, 0.033; `PANZER_DUST_TRAIL_SM` (0.100):
  0.283, 0.283, 0.267, 0.351, 0.033 (b6: 0.05-0.16). The two 0.033 ones (one move each) started in the fight's last
  frames and were stopped by its end. Both fights: `diverted 30, moved 170, stopped 17, owner stops 0, capped 0`,
  `live 0` at 118.095 s: no trail outlives its fight.
- Still short of stock's tank trail (births for about 1.6 s): the 1400 clip instance ends after about 0.08 s and is
  re-entered about 0.17 s later (5.17 above), longer than the 0.1 s hold, so each re-entry starts a new instance instead
  of renewing one `[I: the emitter's renew / release counters are not logged]`. Stock's own hold after the last post for a
  definition duration of 0 is not read `[I]`.
- By eye (frames in scratch): melee: no large lavender arcs like stock's (J2 frames 122-131); the server's sword trails are
  small pale streaks at the blades (peak 9 quads at scale 0.14), so the remaining difference is the strip's size and
  colour, not its stop. Tankkill: faint dust behind the moving tanks in both arms; no difference seen.

### 5.16 Steady trails on moving units: the divert's OwnerEnd and the distance emission (ticket 5375, W295, account B, branch `task-5375-trail-emit-rate`, 2026-12-08)

4794's preview (7.5 on `task-4794-effect-checks`) found the server's steady trails on moving units (DUST_TRAIL_MD / _SM
of the mounted charge, PANZER_DUST_TRAIL_SM / PANZER_DIRT_TRAIL_MD of the tank) at about 0.4x the EXE's quads. Two
causes, found offline on 4794's control (`render_particles=1`, `VP64_TEST_PARTICLE_NODRAW=1`, its stats file) and its
three stage A runs (oldpc tb1-55, EXE 4390913, REL55-TINY_0008, 2026-12-08 02:54-03:41 EST; files in
`C:/c5-64bit-work/0042/w291/jobs`, scratch analyses in `C:/c5-64bit-work/0042/w295`, outside git, D83). Marks: `[C]`
code or counted, `[L]` the live captures, `[I]` inferred.

**Cause 1: the particle divert ended every lasting instance of a fight at any OwnerEnd** `[C code; L captures]`.
`srv_particle_divert.cpp` (4790) stopped every owned lasting instance whose owner (or fight seq) matched an OwnerEnd. The
trigger emitter writes an OwnerEnd for every clip instance that ends (`TriggerEmitter::endOwner`, reason CLIP_ENDED, with
the figure and clip instance), after the EffectStops of that clip's own lasting effects. The shell's player acts on a
clip end only for that clip instance's effects and on a fight end (figure -1, instance 0) for the fight's lasting
effects (`proxy_effect_player.cpp` `DoOwnerEnd` / `EndOwned`); so in stage A the EXE's trails ran their full trigger
interval, and in stage B one figure's clip end cut every figure's trail.
- The horseman's run loop starts DUST_TRAIL_MD at clip time 0.0074 for 0.533 s (`fx_triggers_horseman.ftsxml`, ec 1120,
  bone Horse; the loop is 0.533 s), so each figure's trail should be nearly continuous while it runs `[C, the install's
  trigger file]`.
- Control stats, mounted fight `[L]`: 20 DUST_TRAIL_MD instances (5 figures x 4 waves) and 12 _SM; per wave all five end
  at the same instant (waves 2 and 3: absolute 0.72 s and 1.57 s after the first start), lasting 0.05-0.52 s; the divert's
  counters over the fight: diverted 36, moved 386, stopped 9, **owner stops 22**. Tankkill: all 12 PANZER trail instances
  end at age 0 although their triggers ask 0.67-1 s (`fx_triggers_u_german_panzer.ftsxml`, ec 1120 / 1140 / 1400).
- Stage A, the same fight (A1's tap, key m49|b5/6|128x128.BC3; nothing else draws that key there, the control's tap has
  none of it) `[L]`: the trail's particles are born at the ground height (the emitters' shape has no height and they
  rise), so a particle at z = ground is born in that frame. The EXE births every frame from 0.53 s to 2.28 s after the
  first quad, at the moving figures' positions (x 1075 -> 1160), with no gap between the waves; at rest (wave 1, 0-0.167
  s) every instance births about 10, the one the divert stopped at age 0 too.
- **Fix** (commit 1d007f6fd): the divert keeps the starting record's player, unit, figure and clip instance and ends as
  the shell does: a fight end stops the fight's lasting instances (the shell's SameFight: owner ids when either side has
  one, else the seq); CLIP_ENDED only that clip instance's; any other OwnerEnd nothing; a unit-owned "fight end" nothing.
  Failing-first: `test_particle_divert` `testClipEndStopsOnlyItsInstance` (stub 11c0142ba); `testOwnerEndAndCap`'s
  OwnerEnd is now a real fight end (figure -1; it had figure 0, which the shell counts as bad).
- The model divert in front of the section (4791's `ModelDivert`, `render_model_effects`, TEST ONLY, default 0) had the
  same any-OwnerEnd rule in its code `[C]`. *Correction (ticket 5376, impl-5376, branch
  `task-5376-model-divert-owner-end`, 2026-12-08; this line replaced "has the same any-OwnerEnd rule; not changed here
  (named to lead-0042 for a ticket)")*: that code never ran. The divert refused every record with handle 0 before its
  switch (`if(durations_.empty() || !r.handle) return false;`), and the emitter's OwnerEnd records have handle 0 (zeroed
  in `TriggerEmitter::base`, `endOwner` sets no handle) `[C]`; so on main no OwnerEnd stopped a lasting model effect at
  all: they ended only by their own EffectStop or the 25 s cap (the particle divert's guard already let OwnerEnd
  through: `!r.handle && r.kind != VPTRIG_OWNER_END`). 5376 lets OwnerEnd through the same way, and the rule is now one header-only
  function, `OwnerEndStops` in `server/src/effects/srv_owner_end.h` (with `EffectClip`, the start record's owner, fight
  seq, player, unit, figure and clip instance), used by both diverts; the model divert's class moved verbatim out of
  `srv_trigger_stream.cpp` into `server/src/effects/srv_model_divert.h` (now `srveffects::ModelDivert`, no longer nested
  in `TriggerStream`) so that `test_particle_divert.cpp` drives it (`testModelDivertClipEnd`: two figures of one fight,
  one clip end stops only its own lasting instance; a NATURAL OwnerEnd with a figure, another fight's end and a
  unit-owned owner's OwnerEnd with handle 0 stop nothing, a unit-owned lasting prop included; the fight's end the rest of
  that fight). **So 5376 ADDS stopping** (a fight end: the fight's lasting model effects; a clip end: that clip
  instance's own): a behaviour change under `render_model_effects=1` only (TEST ONLY, default 0). With
  `render_model_effects=0` no ModelDivert is made (`TriggerStream::open` unchanged), so the shipped path does not change
  `[C]`.

**Cause 2: Fork's distance emission was off** `[C for the term (5.11.6); I for the constant]`. A steady emitter that moved
since its last tick births a further k x distance x rate x +0x220 (5.11.6 read the term; neither the constant nor the
"set distance" threshold was read). 4789 left it as a seam, `SimOptions::distanceFactor` 0.
- The fit (the route lead-0042 chose, #36203: offline, `[I]`): births per tapped frame of DUST_TRAIL_MD (rate 80, life
  0.7-0.9 s, time scale 1) in the moving window 0.62-2.0 s, five figures: **12.24 / 12.20 / 12.48** (A1 / A2 / A3), the
  figures' speed from the births' mean x **45.7 / 45.9 / 45.5 units a second**; so 147.4 births a second per figure, k =
  (147.4 / 80 - 1) / 45.7 = **0.0184 per world unit**. At rest (wave 1) 5.8 / 6.7 / 5.8 a frame (1.2 per figure, rate 80
  at 60 Hz gives 1.33). DUST_TRAIL_SM of the same fight (rate 40.4, speed 0, so its births are the particles new in a
  frame that stay put in the next) on the way back at about 44 units a second: 68 a second per figure, k = 0.0155; at rest
  one figure births one every second frame (30 a second, not 40.4) `[L; the reason is not read]`.
- The tank does not give a clean second speed: its trail keys share draws with the muzzle smoke, the dust ring and the
  dirt and rocks, and the tanks' motion is not in the logs; DirtKicked's counts allow k 0.022-0.035, wide `[L]`. The
  static read of the constant and threshold (build 4390913, through the desk) stays open; lead-0042 asks for it only if
  the speeds disagree.
- **Fix** (commit 1d007f6fd): `particle_effects.cpp` `kDistanceEmission` = 0.018, used by the set whenever
  `SimOptions::distanceFactor` is 0 (its default); no threshold. One constant for both fits (0.0184 and 0.0155 differ by
  15 %) because 5.11.6 read one term, the same for every emitter (the distance times the emitter's own rate and time
  scale), so a per-emitter constant would have no basis in the read; 0.018 follows _MD's fit, the one with three runs,
  five figures and about twice the births of _SM's `[I]`. Failing-first: `render/tests/effects/test_particle_trail.cpp`
  (a trail moved at 45 units a second births 80 x (1 + 0.018 x 45) a second against 80 standing; one move of 45 units in
  a 1 s tick the same; the time scale multiplies it; a stopped trail births nothing when moved).

**The offline check** `[I: a model]`: DUST_TRAIL_MD with the fixed windows (wave 1 ends at its clip end, 0.155 s; later
waves at the figure's next start, the last 0.526 s after its start), 60 Hz ticks, Fork's draws, against A1-A3's n(t) by
4794's count distance (each aligned on its first quad): current server (the control's stats) **1.15** (peak 211 against
546-554); fix 1 alone 0.31 (peak 329); fix 1 + k 0.0155 0.17 (561); **+ k 0.018 0.19 (604)**; k 0.022 0.24 (660). A-A
by the same alignment 0.03-0.06 (4794's band for the unit, by its method: 0.23). The rise (0.6-1.3 s) lies between k
0.0155 and 0.018; the model's plateau runs longer than A's (A falls from 1.9 s), which is the model's guess of the last
window, not k.

**The shipped path is unchanged**: the divert exists only with `render_particles=1` (TEST ONLY, default 0):
`srv_trigger_stream.cpp` `front()` returns the section's sink untouched when particles are off, and the set
(`particle_effects.cpp`) is made only by `SrvParticleScene`, which is made only then.

**The GAP** `[C, plain GAP 5375, MC #36216, workstation, 2026-12-08 08:44-09:11 EST]`: on the stub (11c0142ba) the new
render test fails 3 checks ("moving 80 (want 144.8)", "one move 40 (want 72.4)") and the divert runner 8; on the fix
render particle tests 4 of 4, divert 76 / 0, `test_particles_key.py` PASS, test_scene_units 188 of 188 and the four
particles cases; ASan clean on the render particle tests, the divert and the four cases. The job's server came from a
scratch tree (this branch + 4794's TEST ONLY stats files of `task-4794-effect-checks@c6f1f6ca8`, not committed):
VP64Server.exe `731b802a...`, x64 DLL `4822a2b2...` (shared pin folder), proxy `58a078b4...`, composite W291's
`336d4cc6...`.

**The live check** `[L, oldpc tb1-55, EXE 4390913, REL55-TINY_0008, MC #36255, 2026-12-08 09:28-09:50 EST]`: two jobs
with only mounted + tankkill (b1, a1) are not comparable with 4794's runs: the fights then stand on other plots (mounted
A = 48,8 against 44,13), because each fight changes the save's board for the next (a trap for any per-place comparison:
run all six fights). Job b6 `20261208-092853-e635` (`render_particles=1` + stats, six fights) and a6
`20261208-094024-e203` (`render_particles=0`), both "fights exit 0, autosaves equal". b6's line: `units particles
(4790): diverted 131, moved 884, stopped 60, owner stops 0, ... draws 37524, quads 464979, ... draw failed 0`.
`an_4794.py fights` A1-A3 against b6 (median B-A / A-A band):
- **mounted, DUST_TRAIL_MD / _SM: PASS**: count 0.08 / 0.23 (before: 0.96), bbox 0.04 / 0.15, colour 0.03 / 0.04; peak
  582 against A's 546-554.
- **tankkill, still failing on count, nearer**: the trail key shared with the dirt, the dust ring and the muzzle smoke
  0.20 / 0.15 (before 0.58), colour 0.09 / 0.06; DirtKicked 0.25 / 0.19 (before 0.46). The tank trails are now ended by
  explicit EffectStops (owner stops 0) after 0.05-0.16 s while A's EXE births at the moving tanks for about 1.6 s: a
  third cause, in the stops the trigger emitter writes for the tank's clips, not in k (DirtKicked peak 54 against about
  60) `[I]`; ticket 5378 takes it.
- Units passing over the six fights 6 of 42 (4794's preview 3). The artillery's m49|b5/6|128 unit moved the other way
  (count 1.25, was 0.17). Attributed `[C, the two stats files; I for the measure]`: its one-shot members (MUZBLAST_01,
  IGNITESMOKE_01, TANK_DUST_RING_MD; each "its duration, moves 0") are untouched by both fixes: per instance the same
  peaks in the control and b6 (75 / 10 / 20, four each) and summed quads within 1.5 % (11,975 / 1,457 / 3,420 against
  11,798 / 1,458 / 3,336). What changed is its trail, ARTILLERY_DUST_TRAIL_SM: the control drew 102 quads (both
  instances stopped at age 0), b6 1,900 (a pre-shot instance, peak 30, moved 9 times, ended by its own stop at 0.166 s).
  On the case clock (0.2 s bins, tap + stats) b6 is nearer A1 than the control is: A1 56 quads at 9.6-10.6 s (the
  pre-shot trail), 390 at each shot, 39 at 15.6-16.4 s; b6 30 / about 410 / 8; the control 0 / about 410 / 2. So the
  1.25 comes from how the measure aligns a series that now starts at the pre-shot trail, not from fewer or misplaced
  quads `[I]`. Settled `[L, 2026-12-08]`: W293's stage-B runs on main + 5361 WITHOUT 5375
  (oldpc jobs 20261208-095129-4037 and 20261208-100317-5896; section 7.6 on `task-4794-effect-checks`) give the same unit
  count 1.33 against band 0.21, so the artillery miss is not caused by 5375.
- **`render_particles=0` unchanged** `[L, a6]`: a6's server.log has no `particles (4790)` line at all (b6: the counters
  every 10 s), and a6 taken as the third A run in place of A3 leaves the A-A bands where they were (median count band
  0.066 against 0.070, colour 0.147 against 0.147, 42 units).

Open: the tank trails' early EffectStops (ticket 5378, the sword and tank trails); Fork's distance constant and threshold (static read, not needed while the
mounted fit holds); why Fork's rest rates come out below the block's rate (1.2 of 1.33 a frame for _MD, 0.5 of 0.67 for
_SM).

### 5.18 A particle's first frame: newborns drawn at their birth age (ticket 5379, W298, account B, branch `task-5379-particle-first-frame`, 2026-12-08)

4794's stage-B verdict (section 7.6 on `task-4794-effect-checks`, cause 1) `[L, oldpc tb1-55, EXE 4390913, B1
20261208-095129-4037 against A1]`: the server drew every particle one step into its life. TANK_DEATH_01 /
PANZER_MUZBLAST_01's flash (key m45|b2/2|128x128.BC3), alpha per 60 Hz frame: stock-path A1 255, 180, 104, 86, 69; B1
178, 104, 86, 69, 52, the EXE's series one frame later. Marks: `[C]` code or counted, `[L]` the live job, `[I]` inferred.

**Cause** `[C code]`: `ParticleEmitter::tick` (render/src/effects/particles.cpp) ran (1) the births at age 0 (or a
sub-tick age along a moved path), then (2) the per-particle update over every particle, the tick's newborns included,
then (3) the emitter update and the draw records. A newborn's first record was therefore one step on: colour and size at
age dt_e, position moved, angle turned once. 5.12.1 had marked the update's place between births and records `[I]` ("the
read does not order"); the live series settle it: the EXE draws a particle first at its birth age `[L]`.

**Fix** (commit 07ecc752e; tests first ed5276e14): step 2 runs over the particles alive before the tick's births
(births are appended, so they are the list's tail). A newborn's first record carries its birth age (0, or its sub-tick
age on a moved path), key 0 of the colour and size curves, its birth point, its start velocity and its start angle (the
signed spin draw, 5.11.2). From its next tick it takes the update as before. What it changes per path `[C code; I for
the consequences unless a run is named]`:
- **One-shot bursts** (flashes, muzzle blasts, death bursts): the first frame is key 0 (the flash's 255); a particle of
  life L shows ceil(L / dt) frames, one more than before (ages 0, dt, ... instead of dt, 2 dt, ...).
- **Steady emitters**: the same one frame more per particle, so the live count rises by about rate x dt (about 1.7 % for
  a 1 s life at 60 Hz). Measured over the six fights: the server's quads 273,579 against B1 272,457 and B2 268,953
  (+0.4 % / +1.7 %) `[L]`.
- **Moved emitters** (5375's distance emission, births spread along the path): each birth is drawn at its sub-tick age
  in [0, dt_e), the newest (at the new position) at 0; before, each carried a further dt_e.
- **Strips** (5359, newest first): order, segments and builder unchanged; the newest particle now sits at the emitter,
  so the strip's head reaches it.
- **The set's split tick** (W288: a one-shot ending inside a tick runs tick(before), stop, tick(rest)): births of the
  `before` part take the `rest` step before their first record.
- **Motion**: the birth record is at the birth point and the first update moves the particle by its start velocity
  (position first, then gravity into the velocity), as stock does: a launched particle moves from its second frame, a
  particle born at rest shows two equal positions, as 5.11.1's records show. `SimOptions::motionDelayTicks` stays 0
  `[C, the records; 5404, 5.25]`. *(Corrected 2026-12-10 by 5404: replaced "the birth frame is now still; 5.11.1's records
  show two still frames, so `SimOptions::motionDelayTicks` 1 would now give stock's two [I]. The default stays 0
  (lead-0042 #36415): a candidate for a later ticket", and 5395's measured note under it (delay 1: 11 rows better,
  284 worse of 426, 5.25).)*
- **`render_particles=0` (the shipped path)**: unchanged `[C]`: the set and its emitters exist only under
  `render_particles=1` (TEST ONLY, default 0; `SrvParticleScene`, 5.16).

The header comment of `render/include/c5r/effects/particles.h` (its step 2, "the per-particle update over the pool [C
for each step; I for its place between births and the draw records]") is stale since this fix; the file was not in
5379's touches (lead-0042 asks the MC in the merge request). The corrected wording: "2. the per-particle update over the
particles born before this tick [C for each step; L for its place (5379, effects-server.md 5.18): a newborn's first draw
record is at its birth age, as the EXE draws it]".

**Tests** (`render/tests/effects/test_particles.cpp`): the new case `first_draw_is_at_the_birth_age` (a two-key colour
ramp, key 0 (1, 0.5, 0.25, 1) to 0 over a life of 5.5 steps at 60 Hz: the first record has age 0, key 0, the birth
point, the start velocity (30 along +y, no gravity yet) and the start angle 2; the second is one step on; alphas 1,
0.818, 0.636, 0.455, 0.273, 0.091, six frames; a moved emitter's eight births have ages below one step, the newest 0 at
x 80, the older particles one step). `spin_sign_flags_and_the_start_angle`, `motion_drag_and_gravity_order` (with the
motion delay), `gravity_is_world_up_by_default` and `life_is_drawn_on_the_grid_and_scaled_by_the_time_scale` move by
the one step (their expectations encoded the old order).

**The GAP** `[C: these runs; plain GAP 5379, MC GO #36858, workstation, 2026-12-08 16:27-17:4x EST; scripts
render/evidence/0042/5379/gap5379.sh, gate.py; trees F:/c5-64bit-work/0042/w298/b]`: on the stub ed5276e14 (git
archive + local settings) `test_particles` FAILS as intended: 32 run, 5 cases, 185 failed checks; the new case prints
`first draw: age 0.0166667 (want 0), rgba 0.818182 0.409091 0.204545 0.818182` and `5 frames, alpha 0.8182 0.6364 0.4545
0.2727 0.0909`: the live symptom (`render/evidence/0042/5379/failing-first.txt`). At the fix, on the head with main
f7b85edda merged (c371864c7, 17:33-18:36): the four render particle tests (particles, particle_draw, particle_effects,
particle_trail) pass; `run_particle_divert_test` OK (0 failing); `test_particles_key` PASS; test_scene_units the four
particles cases and 188 of 188; ASan: the four render particle tests with 0 ASan reports, the divert runner OK,
test_scene_units' four particles cases. (The same plain steps had passed at 73b90cafc, 17:04-17:13. A first ASan pass
failed to link test_scene_units because main was merged into the worktree while that phase read it: mixed sources, not
a code fault; the run was repeated on the merged head. Merge before a GAP, never during it.)
The job's server: build_server (184 s) on the shared pin folder `pin-b2690b0e1-release-pgo` from a scratch tree = the
fix 07ecc752e (main 7f6f3dbcb: 5359 in, 5375 not) with 4794's TEST ONLY stats files (`srv_particle_scene.{h,cpp}` of
`origin/task-4794-effect-checks`), not committed: VP64Server.exe `ed4abd73...`, proxy `352268e0...`, x64 DLL
`4822a2b2...` (pin), composite `336d4cc6...` (W291's, as 7.6).

**The job** `[L, oldpc tb1-55, EXE 4390913, REL55-TINY_0008, grant MC #36866; 20261208-165751-cfd5 "5379 b3",
16:58-17:08 EST, rc 0, "fights exit 0, autosaves equal"; render/evidence/0042/5379/job.sh = main's
render/evidence/0042/5375/job_4794.py --arm4794 b, six fights]`. server.log: `units: particles (4790): on, the server
draws the particle-only VisEffects`, `particle stats (4794): writing ...\pstats_4794.tsv` (12,971 lines); the last
counters `diverted 129, moved 329, stopped 7, owner stops 51, ... draws 34569, quads 273579, ... draw failed 0, builder
not drawn 0, ...`; one LOUD line, the known 0789 store line. Comparable with B1 / B2 (also without 5375); since them the
server also has 5359 (strips drawn, newest first). One B run against B1 + B2's two: its medians are over 3 B-A distances,
theirs over 6.

The first frames, per 60 Hz frame (dbgcol of W293, `rgb-max / alpha` per frame, B3 against A1-A3 and the server before,
the control's stats) `[L]`:

| Unit (case, key) | A (EXE) | before (server) | B3 (fix) |
|---|---|---|---|
| TANK_DEATH_01 / PANZER_MUZBLAST_01 (tankkill m45\|b2/2\|128x128.BC3) | 255/255, 255/180, 255/104, 216/86, 174/69 (A1; A2, A3 the same within 3) | 255/178, 255/104, 213/85, 170/68, 131/52 | 255/255, 255/179, 254/103, 212/85, 169/67, 132/53 |
| ARTILLERY_MUZBLAST_01 FireFlash (artillery m45\|b2/2\|128x128.BC3) | 97/204, 97/134, 84/88 (A1-A3) | 97/122, 78/82, 51/53 | 97/204, 97/141, 89/93 |
| MACHINEGUN_MUZBLAST_01 (gunmelee m45\|b2/2\|32x32.BC3) | 148/102, 148/141, 148/204, 148/228, 113/194 | 148/135, 148/184, 146/242, 80/138, 28/47 | 148/102, 148/134, 148/176, 148/237, 97/168, 26/45 |
| muzzle blasts (gunmelee m45\|b5/2\|128x128.BC1) | 136/102, 186/123, 236/144, 255/180 (A1; A2 194/126, 252/152) | 187/124, 236/149, 255/184 | 136/102, 201/130, 255/161, 255/216 |

**The first frame matches A on all four** (alpha 255, 204, 102, 102). Mean rgba per unit: the tank flash 219/197/122/134
(A 236-238/220-224/144-152/146-152, before 207-209/185-188/96-98/109-110); FireFlash 84/80/51/121 (A 90-92/87-91/59-64/
132-140, before 80/74/36/94); machine gun 124/121/86/148 (A 141-144/137-140/96-99/160-166, before 118/115/90/161);
muzzle blasts 140/70/48/144 (A 158-161/83/55-58/158-160, before 147/59/28/152). Still open `[L; cause I]`: the tank
flash and the machine gun show one frame more than A at the tail (a particle drawn at age 5 steps; A's end after 4-5
frames), and the machine gun's and the muzzle blasts' rise differs from A in the middle frames (slower and faster): the
lives or the clock of the middle frames, not the first frame.

**The units and classes, before (B1 + B2, 7.6) against after (B3)** `[L, an_4794.py fights --a A1 A2 A3 --b B3 --ref
control, then summary; out in C:/c5-64bit-work/0042/w298/an/b3, outside git]`:
- Units passing (the 42 units of tap and stats measures; the 6 per-fight frame units apart, below): **15 of 42**
  against 5 (W293's units.jsonl read the same way; 7.6's text says 6). Median B-A / A-A over the units: count 0.90 ->
  0.84, bbox 0.92 -> 0.86, **colour 1.25 -> 0.99** (units above 2: colour 8 -> 6, count 7 -> 5, bbox 3 -> 6).
- Named units: FireFlash fails -> **passes** (colour 0.375 -> 0.117, band 0.262); the tank flash colour 0.295 -> 0.234
  (band 0.209, still fails, by its tail frame and mean); the machine gun 0.287 -> 0.133 (band 0.053, fails); the muzzle
  blasts 0.553 -> 0.462 (band 0.331, fails).
- Classes: 45/burst/camera/b0/6 fails -> **passes**; no other class changes status (17 fail, 1 waiting for 5359's
  unit), but 9 classes gain passing units (e.g. 45/burst/camera/b1/0 1 -> 3 of 4, 49/burst/camera/b1/0 0 -> 2 of 5).
- **Count, class by class** (lead-0042 #36415 (2): the one frame more per particle must not drift a class on count; the
  class's largest unit median B-A against its largest A-A band): no class whose count passed fails now; two go from
  failing to passing on count (45/burst/camera+streak/b1/1 0.209 -> 0.131, band 0.163; b1/6 0.071 -> 0.046, band
  0.059); 13 of 18 fall; four rise and stay inside their band (45/steady/emitter/b2/1 0.099 -> 0.131 of 0.133,
  45/burst/camera/b0/1 and b1/1 0.091 -> 0.099 of 0.117, 45/burst/ground/b1/1 0.032 -> 0.037 of 0.048); one rises and
  stays failing, the mounted trail's 49/steady/camera/b0/0 0.974 -> 1.060 (band 0.234: 5375's cause, not in this
  server). One unit loses its count pass by a hair: mounted m45|b5/6|128x128.BC3 0.039 -> 0.051 (band 0.047).
- **Cannon smoke's extra quads (98 against 58-73) are not this cause** `[L]`: cannon m49|b5/6 (CANNON_IGNITE,
  CANNON_SMOKE) mean 95.3 quads against B1 / B2 97.8 / 104.8 and A 57.9-73.3; the stats' summed quads 12,732 against
  12,730 / 12,564. The unit now passes on count (0.152 -> 0.082, band 0.097: its peak 405 against A's 397-427, before
  465), but the mean surplus stays; the burst sizes or lives are the remaining suspects.
- **The frame units are not usable in this run** `[L]`: a Windows Defender Firewall box ("has blocked some features of
  Sid Meier's Civilization V", the tb1-551 instance's EXE, laid on oldpc by 5384 at 16:1x) stood over the game in every
  captured frame (B3's frame difference to the control 19-54 against 4-10 for every other run); coverage and pixel colour
  are therefore not judged here. Reported to the MC (#36953); the MC holds frame-capture jobs on oldpc until the owner
  decides (#36957). The tap and the stats (all measures above) do not read the screen.

Open: the tail frame and the middle frames of the short flashes above; cannon smoke's surplus; `motionDelayTicks` 1
*(closed 2026-12-10: 5395 measured it worse, 5404 showed stock has no motion delay, 5.25)*; the header comment.

### 5.19 Explicit drag on a long frame: stock freezes and flips too (ticket 5383, W300, account B, branch `task-5383-particle-drag`, 2026-12-08)

(Numbered 5.19 because ticket 5379's branch already holds a 5.18.) The question of 5373 (W299's PLAN #36626, lead-0042
#36629 item 3): `ParticleEmitter::update` (`render/src/effects/particles.cpp`) makes one explicit step per particle per
tick, v += k v dt_e with k = +0x194 and dt_e = dt x +0x220, so one tick multiplies v by f = 1 + k x +0x220 x dt; with
f <= 0 (a frame of 1 / (|k| x +0x220) or longer, k < 0) the velocity stops (f = 0) or reverses (f < 0) `[C, arithmetic]`.
**Stock does exactly the same; nothing to fix** `[C, the read below]`.
*Corrected 2026-12-18 by 5786 `[C]`: links 6 and 7 below are the **leader scene's** path, not the world's. In the world the particles get
the world timer's step (`QueryPerformanceCounter`, **at most 0.2 s a frame**: `../02-exe-internals/frame-time.md`), through the particle
job 0x6882A0. The rule per step and the results up to 100 ms stay; for a frame over 0.2 s ours is not like stock.*

- **Which emitters** `[C: the parsed .psb of the pure_vp install, first key, the 232 .psb that 4788's census reaches, 941
  emitter blocks; scratch script drag_list.py, W300, 2026-12-08 17:2x EST]`: drag below 0 in 402 blocks, above 0 in 229,
  0 in 310. f <= 0 (all f < 0) in **0** emitters at a 33.3 ms frame, **1** at 48 ms (fx_mechinfantrymuzblast01 #5
  FXP_SmokeBarrel, +0x220 9, +0x194 -2.333, freezes at 47.6 ms; started by AIRSHIP_MUZBLAST_1 and the INFANTRY, MARINE,
  MECHINFANTRY, PRACINHA and WW2_INFANTRY muzzle blasts), **12** at 72 ms (also fx_antiairmuzblast01's SmokeBarrel,
  60.1 ms, and ten FXP_SmokeLong* of +0x220 7.5, +0x194 -2, 66.7 ms: the anti-air, boat anti-air, boat cannon (small),
  ship of the line 01 and 04 and infantry muzzle blasts), **21 in 15 .psb** at 100 ms (also the rocket impact's
  BlastSmoke_dark 80.5 ms, the artillery blast and howitzer ignite smokes 83.3 ms, the DustRingout_Bright of the
  artillery, tank and plasma impacts 85.4 ms, the ironclad's SmokeLong 95.7 ms). No positive drag doubles v in one 100 ms
  step. The 27 blocks with a key track (5.11.6, "The key track") are counted on their first key only.
- **Stock's chain, bottom up** `[C: headless Ghidra, -readOnly -noanalysis, build 4390913, W300's own copy of the
  analysed project, GAP 2026-12-08 17:47-17:57 EST, #37010 / #37039; links (1)-(3) also in W267's outputs of 2026-12-06;
  the constants read from the 4390913 golden copy's bytes; described in our own words, nothing of the listing kept, D83]`:
  1. the per-particle update (0x89BC60): velocity += (forces + k v) x step, position += velocity x step, velocity +=
     gravity x step; no clamp of k x step, no test of the step's size;
  2. the pool walks (0x89D730; 0x89D100 on the pre-roll path) call that update once per live particle with the step the
     emitter stored; no loop over sub-steps;
  3. the emitter step (0x89B2D0) stores step = its dt x +0x220, with no bound;
  4. Fork's system tick (0x8934B0): the emitter steps (0x89DE70, dt unchanged), the pool walk, the draw records
     (0x89E300);
  5. the EXE's particle-system wrapper (0x8F6D50) adds dt to its clock and calls the system tick with dt unchanged; the
     effect manager's frame update (0x717210) and the small gate before it (0x60EAF0) pass dt unchanged;
  6. the leader scene's update (corrected 2026-12-18, was "the world view's"; 0x6A36A0, slot +0xC of its class's table at 0xA1DAE0) passes its float argument unchanged
     to the effect manager (and to the camera and the other per-frame updates beside it);
  7. **the application's frame (0x4B3EA0)**: dt = (GetTickCount now - the last frame's count) x 0.001, the raw frame
     time in whole milliseconds (a count that wrapped restarts from 0), **with no minimum, maximum or fixed step**, then
     the current state's slot +0xC with that dt.
  Fork's own fixed-step advance (0x8962F0: steps of a given size up to a given time, then the rest) has no reference in
  the analysed EXE `[C: no code or data reference]`. Side paths: two self-timed scenes (0x4A4C20, 0x7800D0) take a
  performance-counter difference times a scale, no clamp; one state's update (0x72C230) passes either its dt or a fixed
  1/31 s (0.0322581, at 0xA1D3F4).
- **So**: on a long frame stock's particles freeze and reverse as ours do; on a fight start's first drawn frame of
  72 ms (5347) the 12 emitters above flip in stock as well `[C for the arithmetic and the chain; not seen live]`. Our
  route's dt (`srv_trigger_stream.cpp`, the server clock's difference, a float) is also unclamped; stock's is whole
  milliseconds at GetTickCount's resolution (typically 15.6 ms steps) `[C for the call; I for the resolution on the
  players' machines]`, ours is not: an exact frame-by-frame compare needs the same dt sequence, not only the same rule.
- **What 5383 changed**: no product code. `test_particles` gains the pin `drag_on_a_long_frame_is_one_explicit_step`
  (synthetic SmokeBarrel-like block: dt 0.1 s gives v 50 -> -55 and pos -49.5; 1/21 s gives v 0; two ticks of 0.05 s
  give +0.125; 1/30 s gives +15). It passes on main by construction: a pin of stock's rule, not a failing-first case.
  5361's sweep gate is unchanged by construction (no code that the particles tool runs changed). 5373's sweep tool
  ticks only at its listed times (a 0.0667 s step), which flips SmokeBarrel and freezes SmokeLong there: that is the
  tool's step (5373 fixes the step), and stock would do the same at that step.
- **Found in passing, open (not modelled by our simulation)** `[C for what is described, I for the names]`: a running
  emitter can carry a start delay (flag 0x40 of the running emitter's word +0x100, the time left at +0x304): the system
  tick counts it down by dt and draws no records for it meanwhile; when it reaches 0 the flag is cleared and a pre-roll
  (0x8963E0) runs once: the burst count (+0x214, at most the cap +0x1F4) is born, then a number of steps of a fixed 1/60 s
  (0.0166667, at 0xA0A2F0) are run (the number comes from a float the decompile does not show; not read), then the
  normal step. Where +0x304 is set, and the number of pre-roll steps, are not read. Our `ParticleEmitter` has neither
  the delay nor the pre-roll.

### 5.20 The muzzle blasts that 5361 left off, the drag flip, and a ring measure for radial emitters (ticket 5373, W299, account B, branch `task-5373-particle-directions`, 2026-12-08)

*(Numbered 5.20 because W300's 5383 takes 5.19 (lead-0042 #37052) and 5.18 may be held by another open branch; renumber
at the merge if it is free.)* Offline read 14:00-14:10 EST (the `.psb` fields of the pure_vp install, 5.11.8, 5361's chain
in 5.13.1 "Ticket 5361", 5361's sweep CSVs); one GAP 18:01-18:34 EST (#37058 / #37059 / #37113: the particles tool built
at b74c67424 = main 9a1de87a1, the sweeps). No render/src change (lead-0042 #36629, route A). Evidence:
`render/evidence/0042/5373/` (`sweep_dirs.py`, `sweep-gate.txt`, `ring-table.txt`); the CSVs with direction values stay in
scratch `C:/c5-64bit-work/0042/w299/gap` (D83).

- **Neither a shape of 5.11.8 nor a link of the emitter matrix chain** left these two off `[C, arithmetic on the .psb
  fields and the tool's rows]`:
  - AIRSHIP_MUZBLAST_1 (Rotation (90, 0, 0), Scale 1.2, `fx_mechinfantrymuzblast01.psb`): stock's two failing groups
    (m49, along -y, 4 tracks, life about 0.55 s) are emitter 5 SmokeBarrel (shape 10, the spherical cap, burst 4, life
    4.5-6 at time scale 9). The chain sends its cap axis to -y like stock's (file +y, x the emitter's row y (0, 0, 1),
    x pitch 90 -> -y). 5361's sweep listed only t0 = 0.0333 and t1 = 0.1 s, and the tool ticks once per listed time, so
    its second tick was 0.0667 s: dt_e = 0.6 and the velocity step v += +0x194 x v x dt_e (5.11.2 point 4) with
    +0x194 = -2.33 multiplies v by -0.4. The particles ran back toward +y: start y about -0.8, -7.9 at 0.033 s, -2.6 at
    0.1 s in the tool's rows, as the arithmetic gives. At 1/30 s steps the emitter leaves along -y (cos 0.974 with both
    stock groups).
  - ANTI_AIR_MUZBLAST_01 (Rotation (180, 0, 180), Scale 2, `fx_antiairmuzblast01.psb`): both failing groups (6 tracks,
    life about 0.6 s) are emitter 6 SmokeBarrel, shape 1 (ellipsoid surface, A 7.7, B 9.1, C 0.5: a flat ring), thrown
    outward. Stock's two runs disagree with each other (cos -0.27): the mean of 6 ring particles is noise. Stock's
    per-axis velocity half ranges are smallest in z (51 of 175 and 44 of 159), so its ring lies in world x-y; ours by
    the chain: file x-z -> the emitter's x-y -> (180, 0, 180) keeps x-y, normal z, centre z -58.6 against stock's spawn
    box z -62 to -52. The coarse tick also hit this emitter (v x -0.11) and froze emitter 4 SmokeLong (drag -2 x ts 7.5
    x 0.0667 = -1.0: v = 0 exactly, "no motion").
- **The drag flip is stock behaviour** `[C, arithmetic; stock's side from 5383, 5.19]`: a particle step is one explicit
  Euler step, so whenever |+0x194| x +0x220 x dt > 1 the velocity changes sign (at = 1 it stops). 5383's read (W300,
  #37043; 5.19) found no clamp in stock's step and the raw frame time passed in, so stock flips the same particles on a
  long frame exactly as ours does; it is not a defect of 4789's simulation. Thresholds (frame time above which the
  velocity reverses): SmokeBarrel of `fx_mechinfantrymuzblast01` 47.6 ms (2.333 x 9 = 21.0 per s), SmokeBarrel of
  `fx_antiairmuzblast01` 60.1 ms (1.848 x 9), SmokeLong (both files, and `fx_ship_of_the_line_01/04`, `fx_boat_cannon_sm`,
  `fx_boat_antiair(_single)`) 66.7 ms (2 x 7.5), SmokeShort 104.4 ms (1.596 x 6). Over the install `[C, scratch
  flipscan.py over every .psb: 1,162 blocks, 488 with +0x194 < 0]`: no emitter flips within a 16.7 or a 33.3 ms frame,
  1 within 50 ms, 12 within 72 ms (5347's first drawn frame of a fight), 21 within 100 ms. The follow-up (read stock's
  tick, then the fix) is lead-0042's draft to the MC; not changed in 5373.
- **The sweep at frame steps** (`--step`, default 1/30 s: stock's capture ran at about 30 frames per s, the fit's
  one-frame lives 0.033-0.034 s `[L]`): over the whole cover set the direction verdicts move only at the 45-degree line:
  same 618 of 705 keys; gained AIRSHIP x2, ANTI_AIR r1 (a ring group, noise) and GUNSHIP_AIRWAKE_DIRT r2; lost three
  CITY_BUILD_DUST_01 groups (cos 0.72-0.74 -> 0.67-0.69). Our CITY_BUILD_DUST_01 emitter leans about 45 degrees toward +y
  from stock's ten groups (which rise along +z) before and after: a lean to look at, not a loss by the step.
- **The ring measure** (for stock groups with a radial candidate (5.11.8 shapes 1, 3, 5, 7, 10, 11; the fit table's
  `emitter` digests = SHA-256 of the block, first 16 hex) whose velocity half range exceeds their mean, and whose
  candidate of ours is ring-like too). Ours: 64 seeds, per seed the drift between t0 and t1; the plane normal is the
  least-variance eigenvector of the drifts' covariance; the growth is the in-plane per-particle velocity spread
  sqrt(lambda x n). Stock: the normal is the axis of the smallest half range (only when it is under 0.6 of the middle
  one; else "not planar", growth only); the growth is the two largest half ranges' sd (h / sqrt 3) averaged over the
  window with the fitted drag. Agrees at |cos| > 0.7071 and a ratio 0.5-2 ("tight": 0.9 and 0.75-1.33).
  A first form (v1, growth = d(spread)/dt of positions) failed 29 groups that agree in direction, many in plane with
  ratios 0.2-0.5: the shape's start extent sits in the RMS spread and damps its growth. v2 uses velocities; it was
  designed after seeing v1's results. **v3 (committed, the gate; lead-0042 #37116, set after seeing v2)**: only stock
  groups that are planar by the measure's own test (smallest half range under 0.6 of the middle one, the threshold of
  v1 and v2, unchanged) are ring-judged; every other group keeps 5361's direction judgment.
- **Results** `[C: GAP #37058, the tool at b74c67424; v2 and v3 rescored offline from the same rows with --reuse]`:
  failing first on orders 157 and 172: 5361's script 2/4 and 5/7, 5373's 4/4 and 7/7 (ANTI_AIR's ring groups |cos|
  1.000, ratio 1.50 / 1.47, loose; 1.01 / 0.99 under v1). Whole cover set: before (5361's script, the same tool) 629 of
  716, as 5361; **after (v3) 658 of 716** (131 judged by the ring measure, 122 agree, 39 of them only in the loose
  bands); gained 37, **lost 8: the gate "no group lost" FAILS on 8 named groups**, each an open finding below. (v1: 625,
  gained 18, lost 41; v2: 657, gained 49, lost 21, of which 13 on stock groups that are not planar, 6 of them FakeVolume
  draws.) The lists by name: `sweep-gate.txt`; per ring group: `ring-table.txt`.
- **Open findings: the 8 groups v3 loses** (lead-0042 #37116 item 2; follow-up drafted for the MC by lead-0042).
  *(Settled 2026-12-08 by 5390, section 5.22: all eight are artifacts of the measure, none a fault of render/src: the
  CITY_BUILD_DUST_01 "lean" is the births' sampling noise of 4 seeds (no lean in ours); s064_r2 is the BlastFire cap,
  not a ring (block blend); s203_r1 and s208_r1 have two tracks (no plane); the GUNSHIP_AIRWAKE_MUD ratios are diluted
  by the births inside the window. The `[I]` readings below are kept as written then.)*
  - CITY_BUILD_DUST_01 (order 15), three m49 groups (s015_r1 x2, s015_r2), direction: cos 0.72-0.74 -> 0.67-0.69. Our
    one emitter (`fx_city_building.psb/0`, box with a cone, rate and a burst of 6) leaves about 45 degrees from stock's
    ten groups, leaning toward +y where stock's rise along +z, before and after; the step moved it 3-4 degrees across
    the line `[C for the numbers; I that the lean is ours to fix]`.
  - TANK_IMPACT_SAND (64) s064_r2 m49.p0|b2/2: ring, |cos| 0.030, ratio 5.63 `[C]`; the candidate `fx_sand_impact.psb/5`
    (cylinder) may be the wrong one of two emitters with one texture `[I]`.
  - GUNSHIP_AIRWAKE_MUD (151) s151_r2, two m49 groups: ring, in stock's plane (|cos| 1.000), ratio 0.44 and 0.40 `[C]`;
    over the effect's 11 ring groups the ratio runs 0.40-1.25 (7 pass, 4 of them loose; one more at 0.48 disagreed in
    5361 as well): our airwake ring is at the slow end of stock's spread, or the fit's ring-to-half-range mapping
    (below) is off `[I]`.
  - CATAPULT_ROCK_IMPACT_WATER (203) s203_r1 m45: ring, |cos| 0.038, ratio 1.45 `[C]`; candidate
    `fx_exp_catrockhit_01.psb/1` (cylinder, burst 2: two particles per run) `[I: too few to fix a plane]`.
  - CATAPULT_ROCK_IMPACT_MUD (208) s208_r1 m49: ring, |cos| 0.074, ratio 0.70 `[C]`; candidate `fx_mud_impact.psb/5`,
    which lies in stock's plane (|cos| 0.992) for three other groups of the effect, while `fx_mud_impact.psb/6` passes
    tight for six: this group's stock plane is another emitter's `[I: a group the fit split from another emitter's]`.
- **Open** `[I]`: FakeVolume groups and stock groups that are not planar have no ring measure (they keep the direction);
  the ambiguous `emitter` lists of the fit (5.22: filtered by the block's blend and material in v4).
  *(Corrected 2026-12-08 by 5390, 5.22 `[C, code]`: there is no ring-to-uniform factor. `fit_core.py` sets
  `half_range` = sqrt 3 x the per-axis standard deviation of the tracks' start velocities, so h / sqrt 3 is that sd for
  any distribution, a ring's included. Replaced: "how 5265's fit maps a ring's per-axis velocity (v_r cos a, sd
  v_r / sqrt 2) to its uniform half range (sd h / sqrt 3): up to a factor 1.22 in every ring ratio (ANTI_AIR's 1.5
  would be 1.22)".)*

### 5.21 The sword trail strip: the server's inputs match stock's, the picture does not (ticket 5385, W302, account B, branch `task-5385-sword-strip`, 2026-12-08)

5378's J4 look (5.17) left the swordsman's trail as "small pale streaks" where stock draws large lavender arcs. 5385 was
filed to find which strip parameter the server reads differently. **None does**: every input the ticket names matches
stock's, and the gap lies after the vertices. Scratch scripts in `C:/c5-64bit-work/0042/w302` (outside git, D83;
copies in `render/evidence/0042/5385/`): `block51.py`, `visdef.py` (the install's definitions, names and numbers
only), `tapstrips.py`, `stripdraw.py`, `footprint.py` (4794's taps and frames), `stock51.py` (4788's sweep). Marks:
`[C records]` counted from a tap, `[C]` code or the install, `[L]` a run, `[I]` inferred.

**The definitions** `[C, the workstation install, read 2026-12-08 18:5x EST]`: `ART_DEF_VEFFECT_UNIT_SWORD_TRAIL_01` has
Transform Scale **1.3**, Translation (5.5, 0, 0), Rotation (0, 90, 90), fBaseDuration 0.1, and one particle effect: block
`FXs_SwordTrail_01` of `fxs_swordtrail_01.psb`. Six more VisEffects name that block (the berserker's two and the
huscarl's axe trails, the hakkapeliitta's, the maori warrior's, the short sword's); 4788's sweep order 51 is
`UNIT_BERSERKER_AXE_TRAIL_01` (Scale 0.6, Translation (3.7, 0, 1.0)), not the sword. The block: strip (bit 0x40000000),
facing 0x40, set 45, blend 1 (ONE / ONE add), size keys 40 then 20 (middle time 1, row 1), life 0.15 s, rate 100,
speed 0, spin 0, colour keys (0.753, a 0.4), (0.502, a 0.6), (0.118, a 1.0), (0, a 0) at 0.3 and 0.6, tint COLOR1
(0.345, 0.353, 0.478, 1), one texture `fx_trailwhite_01.dds` (32 x 32, 6 mips). Gunmelee draws no strip in 4794's A1 tap.

**Stock, reused (no new look)** `[C records: 4794's A1 tap, oldpc tb1-55, EXE 4390913, REL55-TINY_0008, 2026-12-08
03:09-03:19 EST, the kill fight, the EXE drawing the server's own records (stage A); 40 strip draws of material 45]`:
- TANGENT.x at birth **3.640 = 0.5 x 40 x Scale 1.3 x record scale 0.14**, falling with the size curve (2.43 at the
  oldest); segments median 4, max 6; path length median 28.2, max 43.3 world units; |R| 1.
- R = the record's x axis: the last particle of instance 154 lies 5.52 units from the record's origin along R (the
  Translation's 5.5), and stock's R there is that direction.
- COLOR0 (192, 192, 192, 102) for the newest, (25, 25, 25, 212) for the oldest; COLOR1 (88, 90, 122, 255); blend
  ONE / ONE; the constant buffer only the view and projection rows.
- The sweep (order 51, the berserker, record scale 1, emitter at rest): TANGENT.x 12 = 0.5 x 40 x 0.6, the same rule.

**The server, the same fight** `[C: 5375's b6 stage-B stats file, oldpc 2026-12-08 09:28 EST; the code]`: instances
154 / 156 / 15b hold 1-7 particles on **the same path** as stock's (bounds x 1355-1377, z 17-33; the last particle at
(1374.84, -557.84, 16.91) in both arms); the mean of keys x tint at birth fits the keys. By the code w = 0.5 x size x
visScale x scale, R = the emitter's z = the record's x (5361's yaw-pitch-roll order), COLOR1 from +0x1B8, TANGENT.z 0.

**The chain test** `sword_strip_chain_as_stock` (`render/tests/effects/test_particle_draw.cpp`) `[L: W302, plain GAP
5385 on MC GO #37243, workstation, 2026-12-08 20:01-20:12 EST, branch head 4ae3961c0 (before 5379 was merged), log
C:/c5-64bit-work/0042/w302/gap/logs]`: the install's sword trail through resolve, the set, a record swinging about a
hand at 20 rad/s at scale 0.14, collect, buildStrip and the GPU draw: 8 particles, 7 segments, |R . record x| 1.0000,
**w, COLOR1, COLOR0 and BINORMAL equal to stock's rules in every particle**, and the drawn pixels fill the projected
triangles' bounds (drawn (39, 55)-(87, 64), triangles (38.1, 54.6)-(88.0, 64.5) of 128 x 128). PASS, all 4 render
particle tests pass. It is not a failing-first case: it guards the chain. It showed one difference: the newest particle
had age 1/60 s, so w 3.44 and COLOR0 (168, 168, 168, 121) where stock's newest has age 0. That is 5379's cause (5.18),
merged since; it is worth 5 % of the width and does not explain the gap.

**The picture** `[C records + frames; I: by eye on 500 x 350 jpg frames]`: stock's tapped strip at tap frame 15831,
projected with its own constant buffer onto A1's capture frame 131, outlines a band across the figures that holds a
white-lavender glow. Nothing glows outside the triangles, so there is no sign of a pass after the Fork draws (such as a
glow or bloom pass). The same world triangles projected with b6's camera (b6's tap, 4 ms away) onto b6's frames 121-125
(the same instance, +0.01 to +0.09 s): **nothing is drawn there** in stage B. Most of the band lies over figures.

**Where the gap is now** `[I, ranked]`:
1. The in-game draw: the strip is depth-tested against the server's units in its own pass. Stock's stage-A Fork draws
   test against the depth the composite writes (`depth_write=1`). The vertices are equal, and a band through the
   figures' bodies is hidden by any depth that holds them.
2. Something else in the in-game pass (target, wrap copies, view) that the GPU test's plain target does not have.
- Not the parameters, the facing or the texture (above), and not a post pass (the frames).

Next, only after beta 8's cut and on the MC's GO (lead-0042 #37195): one stage-B testbed arm (`render_particles=1`) with
an env-gated TEST ONLY dump of the strip vertices the server uploads and one look with the strip's depth test off,
against A1's tap. Stock's arm is A1.

### 5.22 The eight groups 5373 lost: artifacts of the measure, and the sweep's v4 (ticket 5390, W303, account B, branch `task-5390-unmatched-groups`, 2026-12-08)

Offline read 19:00-19:10 EST (5373's kept tool rows in `C:/c5-64bit-work/0042/w299/gap/sw73`, read only; the `.psb`
fields of the pure_vp install read at run time; 5265's fit table and `fit_core.py`); one plain GAP 20:48-21:33 EST (MC
GO #37284, START #37325, END #37366: the particles tool built at fe1b7fe4d = main d1bc87fbd + scripts, the two sweeps).
**No render/src, render/tests or render/tools change**; `render_particles` untouched. Evidence `render/evidence/0042/5390/`
(`rescore.py`, `sweep_v4.py`, `sweep-gate.txt`); CSVs with direction values stay in scratch
`F:/c5-64bit-work/0042/w303/gap` (D83). Marks: `[C]` arithmetic on the rows, fields or code named; `[L]` the GAP's tool
runs; `[I]` inferred.

**The eight, one by one** (5.20's list):
- **CITY_BUILD_DUST_01 x3: no lean in ours** `[C, fields and 5373's rows]`. `fx_city_building.psb/0` is a box with a
  cone (D 13.3), an identity emitter matrix, under Rotation (90, 0, 0) and Scale 5: the cone's axis is file +y -> world
  +z, symmetric in x and y. The "lean" is 5361's measure (the displacement of the mean position of the whole
  population, 4 seeds) on a steady emitter: 5 births per 1/30 s land in a +-50 box and sit in the t1 mean with little
  travel. Per seed the drift was y +2.2, +13.4, +11.7, -8.9 and z +12.6, +8.6, -0.9, +0.4 (mean (1.0, 4.6, 5.2), about
  5 standard error per axis). With the fixed set below all ten stock groups agree, cos 0.988-0.995 `[L]`.
- **TANK_IMPACT_SAND s064_r2 m49|b2/2 is FXP_BlastFire_01 (`fx_exp_tank_impact_01.psb/7`), not a ring** `[C, fields; I
  strong for the identity]`: 24 tracks, burst 25, rising, life from 0; of the fit's five candidates it is the only block
  that draws FakeVolume with ONE / ONE (+0x290 = 1, +0x21C = 1; 5.13's draw-side fields). The fit's `emitter` list is
  by texture and ignores the blend, so the ring judge took `fx_sand_impact.psb/5` (blend 0). The cap (50 degrees about
  +z) is not planar: the group's 0.596 sits at the 0.6 line by noise (its r1 twin 0.98). Its direction agrees (0.981).
- **CATAPULT_ROCK_IMPACT_WATER s203_r1 m45 and _MUD s208_r1 m49 have two tracks each** `[C]`: two start velocities span
  one difference, so "the axis of the smallest half range" is any axis across it: no plane exists. s203_r1 is
  `fx_exp_catrockhit_01.psb/1` (cylinder, burst 2; life and fall match); s208_r1's candidates are three debris emitters
  of which ForestDebris is split by the fit into groups of 2-7 tracks `[I]`.
- **GUNSHIP_AIRWAKE_MUD s151_r2 x2: not the fit's mapping** `[C, code]`: `fit_core.py` sets `half_range` = sqrt 3 x the
  per-axis sd of the tracks' v0, so h / sqrt 3 is the sd for any distribution (5.20's "up to x1.22" is corrected there).
  Stock splits the one emitter (`fx_gunship_air_wake_mud.psb/1`, rate 66.6 per s) into 5 groups a run; their growths
  run 497-1058 (median about 750), the two failing groups being the fits with drag 32 (the grid's top) and 24 `[C]`. By
  the fields ours throws about 677 in-plane per axis over the window (ratio 0.9 to stock's median), but the measure gave
  422: the per-seed mean drift of a steady emitter mixes in the particles born inside the window, which dilutes the
  spread `[I then; C after the run: with the fixed set all 11 groups agree, ratios 0.58-1.24]`.

**v4** (`sweep_v4.py`, fixed at fe1b7fe4d before the GAP; set AFTER seeing 5373's eight losses, lead-0042 #37225; each
with a reason independent of the result): (a) ring candidates must draw the group's material and blend; (b) a stock
plane needs 3 tracks; (c) every emitter is also run as a **fixed set**: 64 seeds with the tool's `--stop` at t0, so the
particles between t0 and t1 are those alive at t0 (no births), direction and ring statistics from these rows, and v3's
rows where fewer than 8 seeds hold particles at both times (33 emitters, all with no particle at t0: fires and
lighthouses that start late, point wakes; listed in the GAP's `fallback_v4.tsv`). **(d2)**, set at 21:08 DURING the GAP
after seeing order 208's failing-first rows (lead-0042 #37352; threshold 3 fixed, no tuning after): a stock group of
fewer than 3 tracks is "not judgeable" (counted apart), in both tables alike. Offline first, (a) + (b) on 5373's own
rows: 661 of 716, 0 lost `[C]`. The selftest (synthetic steady ring at 66.6 per s): births in the window read 0.36 of
the particles' spread, the fixed set 1.05 `[C]`.

**Results** `[L: GAP 5390, one tool for every row; sweep-gate.txt has every group by name]`:
- **(A) 5379's birth-age first frame moves the old gate**: 5373's v3 on this tool gives **630 of 716, not 658**: 28
  groups lost, 26 of them gunship airwake rings (76 x2, 108 x3, 109 x4, 131 x9, 151 x7), plus 65 and 172 x2; none
  gained `[C, the compare]`. Newborns are now drawn at the shape (5.18), so in a steady emitter the t1 population holds
  more particles with no travel: the dilution above grows `[I, the mechanism; the fixed set takes those groups back]`.
  Whether 5379 is right by stock: its first frame is `[L]` (5.18: stock's first frame is key 0 at the birth point), but
  5.11.1 `[C]` shows stock's particle standing still in its first TWO frames while ours moves from its second
  (`SimOptions::motionDelayTicks` 0; 5.18 leaves 1 open). The two ring groups each of 109 (ratios 0.41 / 0.46 against
  5373's table) and 172 ANTI_AIR (3.38 / 3.30, was 1.50 / 1.47) are lost by 5379 already on v3 and stay lost under v4:
  a first-motion timing against the fit's tau, which starts at the particle's second frame `[I]`. *(2026-12-10, 5404:
  stock's two still frames are zero start velocity only; launched particles move at their first update, as ours do;
  5.11.1 corrected, 5.25's 5404 note.)* **Open**: the motion
  delay (draft (ii) below). *(2026-12-10, 5395, 5.25: delay 1 scales these ratios by exactly the window arithmetic
  (172 to 2.34 / 2.28, 109 to 0.22 / 0.24) and makes the offline check worse; not the cause, the default stays 0.)*
- **(B) v4 + d2 against v3, the same tool: the gate as fixed FAILS by 10.** 705 keys: 82 not judgeable (v3 agreed in
  70 of them; per order 11 x2, 56, 58 x2, 101 x2, 122 x2, 126 x2, 143 x3, 144 x2, 147 x3, 156 x2, 160 x2, 165 x2,
  168 x3, 172 x2, 173, 175-179 x2 each, 181 x2, 189 x2, 190 x2, 192 x2, 194 x2, 195 x4, 199, 203 x4, 204 x4, 205 x8,
  207 x6, 208 x4: mostly muzzle blasts and smokes of 1-2 tracks); judgeable 623: **544 -> 574 agree, gained 40, lost
  10**. Against 5373's table (d2 on both): 572 -> 574, gained 16, lost 14 (the 10 plus 109 x2 and 172 x2 of (A)).
  - Gained, by cause `[C the rows; I the cause where marked]`: CITY_BUILD_DUST_01 x4 and steady emitters 65, 158 x2
    (0.02 -> 0.997), 164 x2, 176 (births in the window); 64 s064_r2 (rule a); 26 airwake ring groups of 76, 108, 109, 131,
    151 (ratios 0.50-1.24; the fixed set); 192 x3 (sphere emitters: chance, the other side of the losses `[I]`).
  - Lost (10, all direction-judged): 57 s057_r2, 63 s063_r1, 131 s131_r2, 143 s143_r1 and s143_r2, 148 s148_r1, 183
    s183_r2, 189 s189_r1, 192 s192_r2, 208 s208_r1 (4 tracks). One class by the fields `[C]`: each emitter throws over
    a sphere (shape 1: `fx_minigun_hit_air_01/2`, `fx_exp_air_flak_01/1`, `fx_exp_airdeath_01/3`), a ring (shape 3:
    `fx_leaves_impact/6`, `fx_gunship_air_wake_leaves/3`, `fx_exp_artillery_death_01/7`, `fx_exp_catrockhit_01/1`) or
    a very wide cone (`fx_blunthit_md/2` D 60, `fx_exp_woodboatdeath_01/1` D 20; `/0` D 8.9 sits at the 45 degree line
    on both sides). 64 seeds give such an emitter's true mean (up); v3's 4-seed mean was noise, and one seed of the same
    rows runs -y while the next runs (-x, -y, +z) (`fx_minigun_hit_air_01/2`). That the v3 agreements and the 192
    gains are chance on both sides is `[I]`; the class was named AFTER seeing the losses (lead-0042 #37368). **Not a
    pass.** *(Corrected 2026-12-08 by 5394, 5.23 `[C, fields]`: 7 of the 10 have only wide candidates; 63 r1, 148 r1
    and 208 r1 each have a narrow one, so they are outside the class.)*
- **The reading** (lead-0042 #37368, e1): the eight of 5373 are measure artifacts and v4's gains are the fixed set's;
  the 10 losses are a class the mean-direction measure cannot judge. Follow-ups drafted in 5390's READY: (i) a
  per-seed distribution test for stock groups whose every candidate is radial or a cone over 60 degrees (an offline
  rescore of the kept 64-seed rows; p1 idea under D275); (ii) `motionDelayTicks` 1 against stock's two still frames,
  swept with the tool's `--motion-delay 1` and looked at live. *(Done as 5395 (worse) and 5404 (stock has no motion
  delay), 5.25, 2026-12-10.)*

### 5.23 A distribution test for wide emitters: the sweep's 10 losses rescored (ticket 5394, W305, account B, branch `task-5394-wide-emitter-test`, 2026-12-08)

Offline rescore 2026-12-08 21:42-21:5x EST (the rescore itself 21:51): no tool run, no build, no desk item (MC-B's OFFLINE ONLY grant #37381). Inputs
read only: 5390's kept rows (`F:/c5-64bit-work/0042/w303/gap`, copied once to `C:/c5-64bit-work/0042/w305/gap`; one tool
for every row, main d1bc87fbd + 5390's scripts, 5379 in), the pure_vp install's `.psb` fields at run time, 4788's cover set,
5265's fit table. Evidence `render/evidence/0042/5394/` (`rescore_dist.py`, `rescore-gate.txt`: every group by name);
CSVs with direction values stay in scratch (D83). Marks: `[C]` arithmetic on the rows and fields; `[I]` inferred.

**Why** (5.22 (B)): 5390's v4 judges a non-ring group by the best cosine between stock's mean start direction (the mean
of K tracks) and our emitter's mean over 64 seeds. For an emitter that throws over a sphere, a ring or a wide cone, the
mean of a few stock particles is noise and 64 seeds give our emitter's true mean, so the comparison is unlike with
unlike. The test compares the mean of K stock particles with our means of K particles.

**The rule**, fixed in `rescore_dist.py` at d43fb0778 (5394's PLAN #37395) before any verdict; the class and the 5 % /
45 degree line are lead-0042's draft (M) (#37371, written after seeing 5390's 10 losses):
1. The class: judgeable under d2 (K = stock tracks >= 3), direction-judged by v4 (ring-judged groups keep the ring
   verdict), and EVERY candidate (the fit's `emitter` digests after 5390's rule (a), matched to the effect's blocks) is
   wide: shape (+0x1F8 low byte, 5.11.8) radial (1, 3, 5, 7, 10, 11), or a cone shape (0, 2, 4, 6, 8) with |D| (+0x1F0)
   over 17.3, the cone's edge leaning atan(D / 10) = 60 degrees. Shape 9, a candidate not among the effect's blocks, or
   no candidate after (a): not in the class.
2. Our means of K particles `[I]`: the kept rows are the tool's per-seed summaries (count, mean position, spread), not
   single particles, so K particles cannot be drawn literally. Per seed of a candidate's fixed set, d = mean(t1) -
   mean(t0) of n particles (n the smaller count); with mu the per-particle mean over the seeds, the seed's K-mean is
   taken as mu + (d - mu) x sqrt(n / K), its own deviation rescaled from a mean of n to a mean of K (variance 1 / n for
   independent particles). A seed with fewer particles than K stays (the factor is under 1). No random numbers on the
   data. Checked on synthetic emitters against exact K-particle means (the selftest): the null chance below matches
   within 0.03 (cone D 20 at K 3: 0.38 exact, 0.37 rescaled; K 10: 0.26, 0.26; ring with lift at K 3: 0.52, 0.55;
   K 8: 0.42, 0.42; cone D 60 at K 4: 0.50, 0.52).
3. A candidate agrees when at least 5 % of its seeds (4 of 64) lie within 45 degrees of stock's mean direction (fewer
   than 8 seeds with particles: the candidate is left out); the group agrees when one candidate does.
4. **The null chance** p_null: the share of all directions (2,000 evenly spread) the rule would accept with the same
   candidates and K. A group with p_null over 0.5 is "not informative" and counted apart like d2's groups: set by
   lead-0042 at 21:50 (#37397) after an outcome-blind class list (candidates, K and p_null; no stock direction, no
   verdict) and before any verdict, in the code at b3a0f5948.

**The null chance is the rule's weakness** `[C, synthetic, random.Random(5394), 64 seeds]`: for a sphere emitter
(shape 1) the K-means point anywhere, a 45 degree cap holds 0.146 of the sphere, and P(at least 4 of 64 in it) = 0.989:
the rule passes noise at EVERY K (0.96-1.00 synthetic). A flat ring: 0.69 at every K. A ring with a lift of half its
speed: 0.53 (K 3) to 0.33 (K 24). Cones of 60, 63 and 80 degrees: 0.38 / 0.38 / 0.56 at K 3, 0.22 / 0.22 / 0.32 at
K 24. v4's plain direction test accepts 0.146 for any emitter. On the install's class (184 groups) p_null runs 0.17-1.00,
median 0.33; the groups with shape-1 candidates sit at 0.85-1.00 and **carry no test**.

**Results** `[C, the rescore]`:
- The class: 184 groups; 1 keeps v4 (42 RAKING_DIRT s042_r2, no fixed set); 24 not informative; **159 judged, and all
  159 agree**. A random stock direction would pass about 51 of them (sum of p_null 50.6): each pass is weak (p_null 0.17
  to 0.48), the set as a whole is far beyond chance.
- **The gate as fixed FAILS by 3.** Same tool, v3 -> v4 + d2 + the test: 705 keys, 82 not judgeable (d2), 24 not
  informative, 599 judgeable: v3 530, v4 562, **v4 + test 571**; against v4 gained 9, lost 0; against v3 gained 44,
  **lost 3: 63 s063_r1 m45|b5/6, 148 s148_r1 m45|b2/2, 208 s208_r1 m49|b5/6 (4 tracks)**. All three are outside the
  class **by structure**, whatever the rows say: each has a narrow candidate among the fit's candidates after rule (a)
  (63: its one candidate is `fx_leaves_impact/2`, a point with a cone of 55 degrees (D 14.2); 148: `fx_minigun_hit_air_01/0`
  is a point with D 0 beside two shape-1 candidates; 208: `fx_mud_impact/0` (D 10) and `fx_exp_catrockhit_01/0` (D 8)
  beside the ring `fx_mud_impact/5`). The PLAN named 63 and 148 before the run; the third is the lost one of two
  4-track twins, whose candidates differ from the one-candidate twin in the class list. No rule was changed after the run.
- **5390's 10 losses, by name** (v3 / v4 / now): 143 s143_r1 (K 3) and s143_r2 (K 4) and 189 s189_r1 (K 12) agree
  again (26, 25 and 19 seeds of 64; p_null 0.43, 0.39, 0.38); 57 s057_r2, 131 s131_r2, 183 s183_r2 and 192 s192_r2
  are not informative (p_null 0.97, 0.56, 0.99, 1.00: three shape-1 emitters and one ring); 63, 148 and 208 are
  outside the class (above). **192's 3 gains**: s192_r1 and s192_r2 m45|b5/6 stay agreed (18 and 17 of 64, p_null 0.48,
  just under the line), s192_r1 m45|b5/2 is not informative (0.92).
- New agreements neither v3 nor v4 had (6): 57 s057_r1, 63 s063_r1 m49, 174 s174_r2, 186 s186_r1, 193 s193_r1 (4 of 64,
  exactly at the line), 194 s194_r2; the 24 not-informative groups held 14 of v3's and 12 of v4's agreements.

**Correction to 5.22** (2026-12-08, W305): 5.22 (B) calls the 10 losses "one class by the fields" and names one emitter
each. By the fit's candidates after rule (a), 7 of the 10 have only wide candidates, but 63 s063_r1 (`fx_leaves_impact/2`,
a 55 degree cone; 5.22 named `/6`), 148 s148_r1 (with the straight point `fx_minigun_hit_air_01/0`) and 208 s208_r1 (with
two narrow points) do not `[C, fields]`. The emitters 5.22 names are where those groups' particles may come from; the
class as a rule over all candidates does not hold them.

**Reading** `[I]`: the test takes back the wide-cone and ring losses that are informative (143 x2, 189) and says plainly
that sphere emitters and flat rings cannot be judged by a mean direction at any K; the three that remain are groups the
fit could not tie to one emitter, so neither the mean-direction measure nor this test judges them fairly. The sweep's
gate is not passed. Not tried (each would be a new rule after seeing, and named so): a test over the wide candidates
only for mixed groups; a per-particle dump from the tool, which would make rule 2's rescaling unnecessary (needs a run).

### 5.24 Ticket 5374: the emitter flag 0x200, a chained emitter world (W301, account B, branch `task-5374-flag-0x200`, 2026-12-08)

*(Numbered 5.24: 5.18-5.23 are on main.)* 5361 (5.13.1, "The read: each emitter has
its own matrix") found that flag 0x200 of the emitter definition's +0x178 also multiplies in "the emitter's previous
matrix" and counted it without applying it. This section is the rule and its port. Marks: `[C]` read in the decompile
named, `[L]` measured, `[I]` inferred.

**How many blocks carry it** `[C: scratch flag200_count.py over 4788's census.Provider, the pure_vp install, W301,
2026-12-08 18:4x EST]`: none. 360 `.psb` (the first holder of each name, as GameFiles reads them), 1,162 blocks, 1,162
distinct: flag 0x200 of +0x178 in 0; over every holder (1,232 blocks, shadowed archive entries and loose files too): 0.
(Bit 0x200 of the shape word +0x1F8, a different field, 5.11.8: 16 blocks.) So the rule only matters for mods' `.psb`
files; it changes nothing the install draws.

**The read** `[C: build 4390913 only (D202), headless Ghidra -readOnly -noanalysis on W301's own copy of the analysed
project, GAP 5374 2026-12-08 18:58-19:03 EST (GO #37171, START #37176, END #37189), four Dec.java calls; plus W290's
decompile text of 0x898DA0 / 0x8967E0 / 0x894970 from 5361's GAP (his scratch, read by W301); nothing of either listing
kept, described in our own words, D83]`. The emitter object's fields below are offsets in Fork's running emitter (not in
the block): its stored world is a 4 x 4 at +0x110 (translation at +0x140), its previous world a 4 x 4 at +0x2C4
(translation at +0x2F4).
1. **Creation** (0x898140, one emitter per block, called by the system build 0x8F86F0 with no system matrix): the
   emitter's init (0x89AB50, through 0x894230) is handed the definition's own matrix A (block +0x2B8) as its first
   world, and copies it to the previous world. So every emitter starts at A, not at the identity. (With a system matrix
   handed in, the creation would combine it with A; the game's create passes none.)
2. **Placement** (0x903A00, from the create 0x8F86F0 once, after the system is built, and from the move 0x8F63B0, which
   the effect manager's same-name re-post 0x5DB2B0 calls, effects-formats.md 14.1): for each emitter of the system,
   0x898DA0 makes W = A x S (S the system's placement matrix, the identity when none; row vectors). **With flag 0x200 it
   then makes W = stored x A x S**, the stored world being the one the emitter holds now (written by its creation or its
   last placement). 0x8967E0 stores W; **without** the flag it first copies the old stored world into the previous
   world, **with** the flag it does not. So a chained emitter's world compounds per placement call, and its first
   world is A x A x S (the creation's A, then the start's placement). The emitter's own list neighbours never enter:
   "previous" is the same emitter's earlier world, not the previous emitter's.
3. **Start** (0x89A3D0 -> 0x896540 for each emitter, after the create's placement): clocks reset, the previous world
   := the stored world, and the start delay drawn (ticket 5383's "found in passing").
4. **Frame end** (0x894640, the emitter's slot +0x270): after the particle update and the draw header, the previous
   world := the stored world **only without** flag 0x200. So a chained emitter's previous world stays the one copied at
   its start for its whole life.
5. **Who reads the previous world**: the emission step 0x89B2D0 (distance emission: the distance between the stored and
   the previous translation, when above +0x344) and the birth loop 0x89DF70 (for an emitter without 0x20000 whose
   running word has 0x100, which it has from creation (+0x100 = 0x306): when that distance is above +0x344 the births
   are spread along the line from the previous to the stored translation in up to 8 steps, 5.11.6; at or below it they
   are born at the stored translation). The emitter-local carry in the particle update 0x89BC60 (flag 0x20000) moves each particle by the
   inverse of the previous world times the stored world. With flag 0x200 all three measure from the start world, every
   tick.
6. **+0x344 is 0.0 at creation** (0x89AB50 clears it; the neighbours +0x330 and +0x334..+0x340 are 1.0): any motion
   counts. *(Correction of 5.11.8, which said 1.0; that line now points here.)*
7. **Two more uses of the flag in the init 0x89AB50**: with flag 0x200 the particle-update slot (+0x288) is 0x89F300,
   which, with the flag, first runs the path motion 0x89FEE0, then the normal update 0x895B00 (the same slot is used
   for the ring flag 0x100 without 0x8000, where it only runs 0x895B00); and the path shape (0x89F780 for flag 0x8000)
   is installed only **without** flag 0x200: a chained emitter with 0x8000 sends its births to the shape slot, which
   keeps its default, the box of kind 0 (0x8A1A00). The path motion 0x89FEE0 acts only when +0x280 & 3 (the path
   object of +0x28C, layout not read, 5.11.8): it refreshes the previous world, then moves the emitter's stored world
   to a point along the path (its rotation reset to the identity; the path clock advancing by dt x +0x2A0; with flags
   0x400-0x4000 of +0x178 an orbit of radius +0x29C about that point, in a plane the flag picks, its angle advancing by
   dt x +0x2A0 too). The birth 0x894970 adds a vector of that path object to the start point when +0x280 &
   3 and flag 0x200 are both set. Other tests of 0x200 in Fork's code (0x880000-0x8B0000, an operand scan): the pool
   walks 0x89D100 / 0x89D730 test the running word's 0x200 (not +0x178), 0x8977E0 sets bit 0x200 of the shape word
   (+0x1F8), and the keyframe step 0x8A56D0 tests bit 0x200 of another word (a track's per-parameter bit, 5.11.6
   `[I]`); none is this flag.

So "the emitter's matrix chained to its previous one" is: **each placement multiplies the emitter's held world by its
own matrix and the new placement**, the first one included. A chained emitter at rest under a placement that does not
change still turns and moves by A at every placement call; how often the EXE calls the placement for a given effect
(once at the create, then once per same-name re-post) is the caller's cadence, not the flag's `[C for the two callers;
I that nothing else re-places a system]`. What it was made for is not read `[I: a path-driven emitter, given the path
motion and the shape choice it switches]`.

**The port** (`render/src/effects/particles.cpp`, `render/include/c5r/effects/particles.h`,
`render/src/effects/particle_effects.cpp`; the MC widened 5374's touches by the header, #37155):
- `ParticleEmitter::init`: a chained emitter's world is A x (A x S) (`emitterWorld` then the matrix again); one log line;
  `SimCounters::matrixChained` counts chained placements (the init and each move; was "inits, not applied").
- `move`: chained: world := held world x A x S, the previous world untouched; a product that is no longer finite keeps
  the last world (one log line).
- `start`: a chained emitter's previous world := its world (Fork's start, item 3). Unchained emitters keep the previous
  behaviour (their previous world is refreshed at every tick's end, item 4) `[I: whether a re-post of a stopped effect
  runs Fork's start is not read]`.
- `tick`: a chained emitter spreads its births (and adds distance emission) from its previous world every tick, not only
  after a move; its previous world is not refreshed at the tick's end.
- `shapeOf`: chained with flag 0x8000 births from the box of kind 0 (A-C) and the cone direction, not the path shape.
- Not modelled, logged once each: the path motion and the births' path offset (flag 0x200 with +0x280 & 3; Strict
  refuses it, `Err::Unsupported`); the per-tick emitter-local carry from the start world (flag 0x200 with 0x20000: ours
  carries once per move, by the translation, as before).
- `ParticleEmitter::world()` (new accessor): `ParticleEffectSet::collect` takes the draw's emitter axes from it instead of
  recomputing A x S, so a chained emitter's quads face its chained world.
- The header's stale comments are corrected, also the one 5379 left (5.18: step 2 is "the per-particle update over the
  particles born before this tick").

**Tests** (`render/tests/effects/test_particles.cpp` `chained_matrix_compounds_per_placement`; tests first 5350243be):
a synthetic block with A = a quarter turn about z and a lift (0, 0, 5), burst by rate, motion off. Plain: the births sit
at A x S1 = (100, 0, 5) with file +y turned to -x, after a move to S2 = (200, 0, 0) at (200, 0, 5), -x, again after the
same move. Chained: A x A x S1 = (100, 0, 10), -y; after the move W1 x A x S2 = (200, 100, 15), +x; a tick without a
move spreads its births over 8 positions from (100, 0, 10) (the plain one: 1); the same move again (100, 200, 20), +y;
`matrixChained` 3. Flag 0x200 with 0x8000 and +0x280 = 1: births from the box, `pathShapeNotApplied` 0, Strict refuses.
`render/tests/effects/test_particle_effects.cpp` `chained_emitter_draw_axes_follow_its_world` (tests first 72fd8a1c2):
the draw item's emitter y axis is -y at the start and +x after one move.

**The build GAP** `[C: these runs; plain GAP 5374, MC GO #37388, START #37393, workstation, 2026-12-08 21:48 EST on;
render/evidence/0042/5374/gap.sh, tree F:/c5-64bit-work/0042/w301/build, every step through desk_slots and quietlock
run below normal; logs in F:/c5-64bit-work/0042/w301/gap (scratch)]`:
- **Failing first**: at 5350243be `c5r_effects_test_particles` FAILS as intended, the new case only (32 run, 9 failed
  checks): `chained, placement 1: newest birth at (100 0 5) want (100 0 10), direction (-1 0 0) want (0 -1 0)`, the
  same for placements 2 and 3, `a tick without a move put its births at 1 x positions, want 8`, `matrixChained` 1 not 3,
  and the path-shape births (the stub ran Fork's path shape). At 72fd8a1c2 (the rule in, the draw axes not yet)
  `c5r_effects_test_particle_effects` FAILS as intended (15 run, 2 failed): `start: emitter y axis (-1 0 0), want (0 -1
  0)`, `one move: emitter y axis (-1 0 0), want (1 0 0)`. (The path-shape check had no births at 5350243be and so passed
  there; the head's version births 5, ccf87660d.)
- **At the head** (ccf87660d, main db670c673 merged): `chained_matrix_compounds_per_placement` PASS;
  `c5r_effects_test_particle_effects` and `c5r_effects_test_projectile` pass. `c5r_effects_test_particles` has 4 failed
  checks, all in 5383's pin `drag_on_a_long_frame_is_one_explicit_step` (5.19), and **the same 4 fail on main
  db670c673 itself** (built and run in this GAP): the pin expects the velocity after one tick, but since 5379 (5.18) a
  newborn's first record is at its birth age, so it needs a second tick. Not this ticket's; reported to lead-0042
  (#37400) and fixed on its own branch `task-5383-pin-birth-tick` (c196a9ca9: one birth tick before each measured
  tick, expected values unchanged; main 82f11d31d FAIL 4 checks, the fix PASS, the effects set 10 of 10).
- **The sweep gate** `[C: 5373's measure v3, render/evidence/0042/5373/sweep_dirs.py, runbook 1.6c; the whole cover set,
  the pure_vp install, 4788's cover_set.tsv, 5265's fit_table.jsonl; 2026-12-08 21:5x-22:2x EST]`: before = the particles
  tool built at main db670c673, after = the head's: **630 of 716 stock groups agree on both sides** (131 judged by the
  ring measure, 95 agree, 24 only in the loose bands); `--compare`: 619 of 705 keys before and after, **gained 0, lost
  0**, GATE PASS. As expected: no install block carries the flag, and the code paths of unchained emitters are unchanged.
  (5373's own v3 count was 658 of 716 on its tree; 630 is the same measure on main db670c673, which has gained 5379's
  first-frame order and other changes since; both sides here use the same main.)
- **The synthetic chained block** `[C: render/evidence/0042/5374/make_fake.py and synth.py; a scratch fake install
  holding fx_cannonfiring_smoke.psb with flag 0x200 set in its four blocks, never in git (D83); the particles tool
  without --effect (identity placement), 8 seeds, ticks of 1/30 s, mean motion between 0.0333 and 0.1 s]`: on the
  chained copy the head's tool moves all four emitters' particles at **90 degrees** to main's tool, and at 90 degrees to
  the head's own run of the unflagged block: the block's matrix turns file +y to +x, applied twice (the creation's A and
  the start's placement) it turns +y to -y, as the rule says. The log carries the 5374 line once per emitter. 5361's
  `sweep_dirs.py --compare` has no stock group for a synthetic block (the ticket's "a synthetic block if none"), so this
  before / after angle is the comparison.
- **Render ctest at the head** (3c803df84, 22:2x-22:38 EST, 667 s of tests): 122 of 123 pass; the one failure is
  `c5r_effects_test_particles` with only 5383's pin's 4 checks (above; main's own). `render_particles` stays TEST ONLY,
  default 0: no server code changed, nothing shipped is affected `[C]`. Counts: `render/evidence/0042/5374/sweep-gate.txt`.
- **Lessons**: (1) `build.py --test` (the whole ctest) rebuilds every target, the particles tool included, at whatever
  commit the tree is on: a later "after" run needs the tool rebuilt at the head (this GAP's first synthetic run read a
  tool rebuilt at main and showed 0 degrees; caught by the tool's log line, rerun). (2) Never edit a bash script while it
  runs: bash reads it as it goes (an edit made during the sweep broke the script's tail; nothing harmful ran).

### 5.25 motionDelayTicks 1 against stock's two still frames (ticket 5395, W307, account B, branch `task-5395-motion-delay`, 2026-12-09)

**Verdict: a measured negative. Delay 1 makes particle_check worse (11 rows better, 284 worse of 426) and loses 54 ring
groups of the v4 + d2 gate; the default stays 0 and no code changed** (lead-0042's decision rule, #37678 / #37679).
Offline read 2026-12-09 12:10-12:15 EST; PLAN #37678, accepted by lead-0042 #37679. The GAP in two parts on the
workstation: GO #37684, START #37700, stopped at a step end for beta 8's take, END #37724 (2026-12-09 12:33-12:53 EST:
the tool, G1, G2's v3); GO #38040, START #38061, END #38083 (2026-12-10 00:30-00:49 EST: G2's v4, G3). The particles
tool built at `task-5395-motion-delay` (main 351f7757f's render code; no code change). Evidence
`render/evidence/0042/5395/` (`sweep_md.py`, `compare_5395.py`, `gap5395.sh`, `sweep-gate-v3.txt`, `rings-v3.txt`,
`sweep-gate-v4d2.txt`, `rings-v4.txt`, `check-compare.txt`); the
sweep CSVs with direction values stay in scratch `C:/c5-64bit-work/0042/w307/gap` (D83). Marks: `[C]` code, fields or
arithmetic on the rows; `[L]` the GAP's runs; `[I]` inferred. `render_particles` untouched (TEST ONLY, default 0).

**What delay 1 does** `[C, code]`: `SimOptions::motionDelayTicks` (`render/include/c5r/effects/particles.h`, default 0)
is read only in `ParticleEmitter::update`: the motion block (drag, position, gravity) runs once the particle's update count
exceeds the delay. Since 5379 (5.18) a newborn's first draw record is at its birth point and its first update comes on
its next tick, so delay 0 shows one still frame and delay 1 two, as 5.11.1's records show stock. *(2026-12-10, 5404:
for a launched particle; a particle born at rest shows two at delay 0 already, as stock does; the 5404 note below.)* The product path
(`ParticleEffectSet::start`, `render/src/effects/particle_effects.cpp`) copies the set's options, which nothing in
`server/` sets, and fills only the distance factor: delay 0 under `render_particles=1` today. The tool and
`particle_check.py` take `--motion-delay`; 5373's `sweep_dirs.py` and 5390's `sweep_v4.py` do not, so `sweep_md.py` adds it
to every tool call of the unchanged scripts (selftest: a fake tool receives the option once; other commands untouched).

**Why the sweep sees the delay only through its window** `[C, sweep_dirs.py stock_ring and ring_stats; I for the
consequence]`: 5373's ring measure (and 5390's v4 on its fixed set) compares velocities, not times. Stock's side is the
fitted start velocity spread integrated with the fitted drag over the window t1 - t0 = two frames from tau 0, which the
fit puts at the stock particle's second frame: two motion steps, the first undamped. Ours is the particles' drift between
the tool's first tick (t0 = 1/30 s, a newborn's first record since 5379) and its third (t1 = 0.1 s). At delay 0 ours moves
at ticks 2 and 3, the same two steps as stock's model; at delay 1 only at tick 3. So delay 1 scales a ratio of particles
born at the first tick by about 1 / (1 + q), q = 1 + k ts dt the emitter's velocity factor per step (k = +0x194,
ts = +0x220, dt = 1/30; drag-free 0.5), whatever stock does. A window shifted by one frame (t0 2/30, t1 4/30) gives such
particles the same two steps back. The sweep therefore cannot tell the delays apart; it can only show its anchor. The judge
of a start delay is a measure of positions over time: `particle_check.py` (5.12.5: each fitted group simulated at its
run's own frame times from t_on and compared with 4788's records).

**Predictions** (fixed before the run, #37683; `[C]` the fields, `[I]` the factor): 172 ANTI_AIR's two ring groups via
`fx_antiairmuzblast01.psb/6` (k -1.848, ts 9, burst 6: x 0.692): 3.38 -> 2.34, 3.30 -> 2.28; 109 SNOW's m49 groups via
`/1` (k -3.6, ts 1: x 0.532): 0.41 -> 0.22, 0.46 -> 0.24; its m45 groups via `/0` (k -2.97, ts 2: x 0.555): 0.98 -> 0.54,
0.97 -> 0.54; the other airwake ring emitters `fx_gunship_air_wake_{mud,leaves,sand}.psb/1` x 0.526, `_dirt.psb/1`
x 0.544 (the 109 and airwake values are v4's fixed-set ratios). Prior for particle_check: 5285's d3 (`--motion-delay 2`
before 5379, the same two still frames as delay 1 now) made 66 rows better and 231 worse of 426 (5.12.6).

**The before** `[L, G1, 12:40-12:43]`: v3 and v4 at delay 0 with this GAP's tool on orders 109, 151 and 172 equal 5390's
kept tables (`F:/c5-64bit-work/0042/w303/gap/sweep_v{3,4}.csv`, tool at main d1bc87fbd, 5374 between) row for row, 22 of
22 in each (`compare_5395.py ident`). Those tables are the before (630 of 716 under v3; 574 of 623 judgeable under v4 +
d2, 5.22); copied by hash to `C:/c5-64bit-work/0042/w307/kept` (sweep_v3.csv a5da3f8f..., sweep_v4.csv 2baf38bd...).

**v3 at delay 1** `[L, G2, 12:43-12:53; sweep-gate-v3.txt, rings-v3.txt]`:
- 172's ring groups **3.38 -> 2.34 and 3.30 -> 2.28**: the prediction to the second digit; toward 1, still outside the
  loose band (0.5-2).
- The whole cover set **630 -> 423 of 716**; on the 705 keys of both tables 619 -> 414, **gained 1, lost 206**. 181 of
  the losses are direction-judged groups of steady emitters (CITY_BUILD_DUST_01, RELIGION_ACTIVATE_FOLLOWERS,
  SPACESHIP_LAUNCH_SMOKE, ...: cos 0.72-0.87 -> 0.51-0.65): with two still frames the t1 mean holds two ticks of
  newborns at the shape, not one, so 5390's births-in-the-window dilution (5.22) doubles `[I, the mechanism]`. 25 are ring
  groups. Ring groups judged on both sides (100): tight 49 -> 8, loose 17 -> 33, fail 34 -> 59; median |ln ratio|
  0.29 -> 0.77; 13 toward 1, 83 away. The 31 airwake ring groups (v3's diluted form): median |ln ratio| 1.08 -> 1.20,
  agree 3 -> 1; 109's m49 0.34 / 0.38 -> 0.33 / 0.37 and m45 0.47 / 0.46 -> 0.46 / 0.46 (v3 mixes the window's births
  into these steady emitters, so v3 is not where the 109 prediction is read).
- v3 is the measure 5390 replaced for exactly this dilution; v4's fixed set (no births after t0) and particle_check are the
  readings that decide.

**v4 + d2 at delay 1** `[L, G2, 2026-12-10 00:30-00:43; sweep-gate-v4d2.txt, rings-v4.txt]`: emitters 563 by the fixed
set, 33 by v3's rows (as 5390). The whole cover set 584 -> 530 of 716; judgeable (d2) **574 -> 520 of 623, gained 0,
lost 54, all 54 ring-judged** (growth ratios that fell under the loose band). Ring groups judged on both sides (125):
tight 84 -> 11, loose 34 -> 53, fail 7 -> 61; median |ln ratio| 0.19 -> 0.69; 15 toward 1, 110 away. The 31 airwake
rings: median |ln ratio| 0.29 -> 0.87, agree 29 -> 12. **The six named ratios equal the predictions to the second digit**:
172 3.38 -> 2.34, 3.30 -> 2.28 (toward 1, still fail); 109 m49 0.41 -> 0.22, 0.46 -> 0.24 and m45 0.98 -> 0.54,
0.97 -> 0.54 (tight -> loose). The sweep moved exactly as its window arithmetic says, so G4 (the shifted window) was not
run: lead-0042's condition (#37679 (b): a miss of more than 10 %, or step 2 earned by particle_check) was not met.

**particle_check at delay 0 (a) and 1 (d)** `[L, G3, 2026-12-10 00:43-00:49; check-compare.txt; 4 seeds, --jobs 8;
inputs 5265's fit table and 4788's three sweep jobs as 5.12.5; outputs in scratch gap/check_{a,d}]`: 426 rows selected
and checked in each arm, 0 skipped, 0 errors, exit 0.

| Arm | ratio q1, median, q3 | within 2 | term medians: mean position, spread, size, alpha, count |
|---|---|---|---|
| a, delay 0 (today's code) | 0.94, 1.24, 1.75 | 345 | 0.384, 0.166, 0.271, 0.082, 0.017 |
| d, delay 1 | 1.04, 1.34, 1.95 | 327 | 0.433, 0.199, 0.271, 0.082, 0.017 |

Paired by row: **11 better, 284 worse**, 131 within 1 %. By class (median a -> d): FakeVolume / burst 1.15 -> 1.26,
FakeVolume / steady 1.53 -> 1.55, other / burst 1.31 -> 1.53, other / steady 1.13 -> 1.19, other / prewarm 1.23 -> 1.24,
FakeVolume / prewarm 0.86 -> 0.89, other / persistent 2.89 = 2.89. Only the position terms move (mean position and
spread), as a start delay would. (Arm a's median 1.24 against 5285's a3 1.91, 5.12.6: the code has gained 5361, 5374,
5375, 5379 and 5383 since; one tool for both arms here.)

**Reading: stock has no motion delay (ticket 5404, W312, account B, branch `task-5404-delay0-still-frames`, 2026-12-10)**.
Offline read 04:1x EST, no game, no build, no desk item; PLAN #38410, accepted by lead-0042 #38412. Script
`render/evidence/0042/5404/still_frames.py` (`frames`, `steps`, `survey`, `summary`, `tool`; paths from arguments,
numbers only); the survey's rows in scratch `C:/c5-64bit-work/0042/w312/survey_j1j2_r1.jsonl` (outside git, D83). Marks:
`[C]` the records of 4788 a3 (J1 `20261206-050640-2be0`, J2 `20261206-074235-d82e`; run r1 unless named), read with
5265's reader and tracker, and 5395's kept tool rows; `[I]` inferred.

**Verdict: neither named cause.** Stock's two still frames are **particles born with zero start velocity under
position-first integration** (pos += v dt, then the acceleration into v; 5.11.2 point 4, `ParticleEmitter::update`),
which delay 0 already reproduces. Delay 1 adds a still step stock does not have (three still frames for a particle at
rest, one for a launched one): hence 5395's 11 rows better and 284 worse. `motionDelayTicks` stays 0, now on the records.
- **Frame spacing is not it** `[C, still_frames.py frames and steps]`: every present is in the records (presentCount
  +1 between all consecutive frames of s001 and s002, r1 and r2, 300-301 frames each), spacing median 33.3-33.4 ms
  (31.1-36.8). Per frame exactly the previous frame's newborns sit at a position of the previous frame (order 2 r1:
  median 10, max 11, at about 10 births a frame); every older particle moves every frame: one update per present, no
  repeated or skipped step.
- **Order 2's tracks** `[C, steps]`: r1 1,479 tracks of 7+ frames (r2 1,478): xy never moves (no start velocity); the
  z steps are 0, -1.04, -2.08, -3.16, -4.26, -5.39 world units (exactly still at step 0: 1,471 of 1,479; r2 1,451 of
  1,478), that is 0, 1, 2, 3, 4, 5 x a dt^2: the first update adds v = 0 to the position and the acceleration to v.
  Delay 0 gives this sequence from the birth record, delay 1 gives 0, 0, 1, 2 ... Order 1 the same at +5 /s^2 (491 of
  491 still at step 0, then 0.006, 0.011, 0.017 ...). For particles at rest 5.11.1's old reading (velocity first, after
  two still frames) and position first without a delay coincide; launched particles tell them apart:
- **The survey** `[C, survey and summary over the 216 r1 files of J1 and J2: 585 group x class rows with 5+ tracks of
  4+ frames]`: steady births (`later`, 297 rows) are still at step 0 in 85 rows, every one static (65: no motion at
  steps 1 and 2) or starting from rest under an acceleration (20: speed ratio of steps 2 and 1, v2/v1, median 2.00, q10
  1.89, q90 2.02); they move at step 0 in 198 rows, all launched (v2/v1 median 0.97, q10 0.79, q90 1.09; v1 median
  12.6 /s); 14 rows mixed. First-frame particles
  (bursts, prewarm; 288 rows) move at step 0 in 269 rows; 13 are still (11 static, order 2, and one group of order 116
  with 6 tracks, not looked into), 6 mixed.
- **Why delay 0 fits** `[C, tool on 5395's kept rows: order 2 r1, check_a against check_d]`: mean z per frame (frame 1
  the group's first), records / delay 0 / delay 1: frame 4 -0.43 / -0.52 / 0.02, frame 7 -4.97 / -4.27 / -2.28,
  frame 10 -12.38 / -11.19 / -7.60; mean-position term 0.053 against 0.296, spread 0.040 against 0.184, the other terms
  equal.
- **The tool's clock is not a frame off** `[C, code and rows]`: the tool ticks at the records' own present times from
  t_on, which 5265's fit puts half a frame before the group's first frame (the midpoint, `fit_core.fit_group`): order
  2's first frames hold 4, 14, 24 particles in the tool against 9, 19, 29 in the records, a half-frame lag of the first
  births (count term 0.016), not a frame.

Open `[I]`:
- (a) **Steady births' curves start a step late in stock, often.** In about half the groups a steady birth's size and
  alpha do not change at its first update while its position and angle do: of the rows with 20+ tracks whose curve
  moves at steps 1 and 2, size is unchanged at step 0 in 74 of 146 (35 changed, 37 mixed), alpha in 80 of 132 (16
  changed, 36 mixed); order 1: 491 of 491 for both, the size rate of step 1 equal to step 2's (median ratio 1.000, q10
  0.91, q90 1.10: a whole step late, not a curve knot). First-frame particles always change (size 85 of 87, alpha 83 of
  85), as 5.18's flash shows. Our code advances every older particle's age at its first update (`particles.cpp`
  `ParticleEmitter::update`, `q.age += dte`) and the draw record takes size and colour at the new age (`tick`, step 3):
  a possible one-step curve lead for steady births; stock's cause not read. Drafted for the MC by lead-0042 from 5404.
  *(2026-12-10, 5422, W313, 5.30 `[C, the records]`: one rule: stock draws size and colour at the age before the latest
  update, position after it; most steady births are not updated before their first draw (ages 0, 0, 1, 2), first-frame
  bursts are (moved one step, ages 0, 1, 2); mixed groups hold both kinds per track. Ours ran the steady curves one step
  ahead and the burst positions one step behind; `SimOptions::curveBeforeStep` and `burstBirthUpdate` (on for
  render_particles=1) model it. Which steady births take the early update stays open (5.30 Open (a)).)*
- (b) 5265's fit model starts motion at a particle's second frame (tau, `fit_core.simulate`), which holds launched
  particles still one step: the offline fit's motion only, no product effect.
- (c) Order 2's per-step z acceleration grows over steps 1-5 (median -920, -944, -968, -990, -1,015 /s^2): a velocity
  term (+0x194) or the open 1.17 factor of G (5.11.2), not looked into.

*(Replaced 2026-12-10 by the above: the Reading `[I]` "a particle that moves from its second frame fits better ...
although 5.11.1 reads two still frames; possible reasons, none checked: the records' frame spacing against the EXE's
step, or the tool's first tick and the records' t_on a frame apart".)* The sweep's ring measure is still no judge of a
start delay (above), and its 172 / 109 groups stay open as 5.22 left them.

### 5.26 The sword trail strip live: the server's depth test hides it (ticket 5385, W306, account B, branch `task-5385-sword-strip-live`, 2026-12-09/10)

5.21 left the gap after the vertices. Two points it had not settled `[C, read 2026-12-09 12:1x EST]`: b6, its stage-B
reference, was taken 2026-12-08 09:28, before 5378 (13:18) and 5379 (18:49) were merged; and the chain test checked w,
COLOR0/1 and BINORMAL, not TANGENT.y/z (the vertex program turns BINORMAL about NORMAL by TANGENT.y + TANGENT.z, 5.14.2
item 1), NORMAL or TEXCOORD0. PLAN #37680, accepted by lead-0042 #37681. Marks: `[C]` code, the install or a record
read by the named script; `[L]` this run; `[I]` inferred.

**Where the strip's depth comes from** `[C code, main d6c7dedc0]`: `ParticleRenderer::draw` binds the Fork depth state
(test on, LESS_EQUAL, no write; 5.1) with `OMSetRenderTargets(pass.rtv, pass.dsv)`; the dsv is the scene pass's depth
right after the units' `drawScene` (`srv_render_scene.cpp`, `m_units->drawParticles(ctx, rtv, dsv, ...)`). The composite
blends the server frame opaque (`shell/composite/shell_composite.ini` `blend=opaque`), so the Fork blends' alpha (ONE /
ZERO) never reaches the picture. The server publishes its whole depth texture at the frame's end (`srv_v3_sink.cpp`
`CopyResource(m_depthShared, m_depthTex)`), and stage A's composite writes it into the EXE's cleared depth view
(`depth_write=1`, A1's `shell_composite.log` config line) `[C]`.

**The TEST ONLY switches** (`render/src/effects/particle_draw.cpp`): read from the environment at each
`ParticleRenderer::create`; unset, nothing else runs. *(Corrected 2026-12-10, 5424: this said "only where
`render_particles=1` made the renderer"; since 4989 the unit extras' scene has a renderer without that key, and it reads
them too; 7.3, known limit.)*
- `VP64_TEST_STRIP_DUMP=1` with `VP64_TEST_PARTICLE_STATS=<path>`: every strip command into `<path>.strips`: magic
  `C5SD5385`, then records {u32 kind, u32 bytes}: 1 a JSON line (the switches; the target's and depth's DXGI format,
  size and samples whenever they change), 2 a strip command (QPC and its frequency, draw call, depth flag, set, +0x21C,
  segments, wrap offset, viewport, cb1's 32 floats, t0's name, then the 68-byte vertices as uploaded), 3 the end at 64 MB.
- `VP64_TEST_STRIP_DEPTH_OFF=1`: every strip drawn with no depth view bound; `=alt`: only in draw calls whose QPC time is
  in an odd whole second, so one run holds depth-on and depth-off strips. Quads are not affected.
- Test `strip_dump_and_depth_off_test_only` (`render/tests/effects/test_particle_draw.cpp`) `[L: GAP 5385, workstation,
  2026-12-10 00:31-00:42 EST, MC GO #38040, Release and ASan, 4 of 4 particle tests each, 0 ASan reports]`: unset, a
  4-segment strip draws 509 pixels at depth 1 and 0 at depth 0 and no file appears; with the dump the same 509 pixels and
  one strip record equal to `buildStrip`'s vertices byte for byte, cb1 and viewport as bound; with depth off 509 pixels
  through a depth of 0 while corner quads stay hidden; alt: each call off exactly when its record says so.
- Driver `render/evidence/0042/5385/job_5385.py` (5375's `job_4794.py` arm b plus the switches, alt by default); reader
  `render/evidence/0042/5385/dumpstrips.py` (`fields`, `swings`, `frames`, `selftest`).

**The arm** `[L: oldpc tb1-55 (VP 5.5), job 20261210-004930-c576, 2026-12-10 00:49-00:56 EST, MC GO #38077, MC-B grant
#38080; REL55-TINY_0008, fights kill and melee, render_particles=1, QuickCombatAnimations=0, uncapped; server.exe
7b43e969... built at this branch (head 7202f3230) on the 5.5 pin b2690b0e1 with --unlocked from a git-init copy of the pin
source (TEST build, never shipped, MC #37690), x64 DLL 4822a2b2... (the pin's), proxy 5bd5eadd..., composite 86ff0201...;
fetched to C:/c5-64bit-work/0042/w306/jobs/b1, outside git]`: the server's target is DXGI 87 (B8G8R8A8_UNORM) 1914 x
1051, 1 sample; its depth DXGI 39 (R32_TYPELESS), the same size, 1 sample. 1,032 strip commands; the sword's (texture
`fx_trailwhite_01.dds`, set 45, +0x21C 1, wrap copy 0): 36 in the kill fight, 308 in the melee fight.

**The vertices against stock's** (`dumpstrips.py fields`, kill; stock = 4794's A1 tap, 40 strips) `[C records]`:

| Field | Server (36) | Stock A1 (40) |
|---|---|---|
| w (TANGENT.x) newest | 3.640 | 3.640 |
| TANGENT.y, .z, .w | 0, 0, 1 (all) | 0, 0, 1 (all) |
| COLOR1 | (88, 90, 122, 255) | (88, 90, 122, 255) |
| COLOR0 newest (mode) | (192, 192, 192, 102) in 21 | (192, 192, 192, 102) in 21 |
| TEXCOORD0 of a segment | (0,1) (1,1) (0,0) (1,0) | the same |
| BINORMAL length | 1.000 | 1.000 |
| segments median (max) | 5 (9) | 4 (6) |
| path length median (max), world units | 12.63 (45.19) | 28.21 (43.29) |
| NORMAL z (all draws) | -0.945 | -0.820 |

So everything the vertex program reads per vertex matches, with TANGENT.y + z = 0 (no turn about NORMAL, so NORMAL does
not move a corner). Two differences remain in the records: the server's strips are shorter at the median (12.6 against
28.2 units, with more, closer particles) and its emitter y axis is tilted differently (NORMAL z -0.945 against -0.820,
constant within each run). The fights are not one-to-one (A1 is another run of the kill fight), so both are leads, not
findings `[I]`.

**The depth test hides the strip** `[L, this arm]` *(Corrected 2026-12-10 by W309, 5.27's live pair: with the depth view bound for every strip on one build, the server's strip glows as stage A's (kill arc median 14.9 against 14.2, melee 9.9 against 11.3); the medians below are from this alt run and are not reproduced. Kept as measured.)*:
- Kill, `swings` (two swings): the depth-on swing (16 commands, peak 8 segments) changes its projected triangles' mean
  RGB by (+0.6, +3.6, +10.2) against the frame 0.3 s before, its ring around by (-2.0, -1.7, +8.4): nothing drawn. The
  depth-off swing (20 commands, 9 segments, 0.62 s later) gives (+17.5, +11.2, +26.2) inside against (-4.9, -3.8, -2.3)
  in the ring: a pale streak at the newest end, visible on the frame (crop in scratch, `swings/kill`).
- Per frame, `frames` (glow = inside minus ring luminance, minus the same on the frame 0.3 s before): melee depth on 22
  frames, median -2.2 (share above 5: 0.36); depth off 57 frames, median **12.1** (0.72). Kill: on 15 frames, median 6.3
  (0.60); off 19 frames, median 10.6 (0.68).
- Stock (A1 frame 131 with the tapped triangles, 5.21) shows the glow across the figures' bodies.

**Why stock's strip is not hidden is NOT settled.** Stage A's Fork draws use the same projection as the server's (cb1
rows 4-7 equal to 4 decimals, `C:/c5-64bit-work/0042/w306/projcmp.py`) and, by the code above, test against the server's
whole published depth. The tap records no depth state or depth view per draw, so it cannot say what A1's Fork draws were
tested against. Ranked `[I]`: (1) the EXE's Fork pass is bound to a depth view other than the one the composite writes
(the composite writes the view the scene clear cleared; 5.1's pairs name target 2419 / depth 2429, not checked against
it), so in stage A it tests against depth without the server's figures; (2) the EXE clears or replaces that depth between
the composite's insertion and its Fork pass; (3) pure stock (the EXE drawing its own units) also lets the trail cross the
figures because the trail is drawn before the units or against another depth. No fix is made (lead-0042 #37681: no
guessed fix).

**Next** (one of these settles it): a TEST ONLY line in the composite's particle tap naming the depth view bound at each
Fork draw against the one `depth_write` wrote (shell/composite, outside 5385's touches); or a pure-stock look of the kill
fight (render_particles 0, the server's units off) to see whether stock's own figures hide the trail. If stock's Fork pass
does not test against the figures, the server's strip (and every Fork draw) wants a depth without the units, e.g. a copy
of the depth taken before `drawScene` (server/src, outside 5385's touches). The shorter path and the tilted NORMAL are
separate leads for the same follow-up.

*(Corrected 2026-12-10 by W309, ticket 5405, 5.27: causes (1)-(3) above are refuted: stock's Fork draws bind the scene-clear depth that `depth_write` fills, after the figures' pass-0 draws, with one clear per frame and no copy (87 captures), and stage A shows the EXE's strip against the server's figures. The server's arc equals stock's; its strip differs after the arc. Was: the three ranked causes as the current reading.)*

### 5.27 The Fork pass's depth view: stock tests against the figures too; the server's sword strip differs after the arc (ticket 5405, W309, account B, branch `task-5405-fork-depth-view`, 2026-12-10)

5.26 (5385, W306) found the server's sword strip hidden by
its own depth test and ranked three causes for stock's strip not being hidden: (1) the EXE's Fork pass binds a depth view
other than the one the composite's `depth_write=1` fills; (2) the EXE clears or replaces that depth between the
composite's insertion and its Fork pass; (3) stock draws the trail before the units or against another depth. **All three
are refuted** (F1, F2 below), offline, with no run (PLAN #38115, accepted by lead-0042 #38116). The difference lies in the
strip, not in the depth view (F3). Scripts: `render/evidence/0042/5405/fork_depth_5405.py` and `strips_5405.py` (own
code; they print ids and numbers only, D83). Marks: `[C]` read from the named files by those scripts; `[I]` inferred.

**F1, stock's Fork draws test against the scene depth that holds the figures** `[C, the RenderDoc exports and XML
conversions of tasks 3907 and 3910 (F:/c5-64bit-work/0301/{3907,3910}/exports, captured 2026-11-15 on c5h-c, EXE build
4390913, the EXE drawing the whole picture with Particle on), read 2026-12-10 01:1x-01:3x EST]`:
- `fork_depth_5405.py exports`: 77 of the 81 export folders the walk finds hold Fork draws (VS `ec8fba0f` / `121efb79`),
  1,336 draws (5.1's walk counted 83 / 79 / 1,346; the four folders this walk does not reach are not resolved here),
  **every one** on render target resource 2419 with depth resource 2429 (D24_UNORM_S8_UINT, view 2430). Other
  draws share that depth in all 77.
- The units' pass-0 draws (PS `60d270e1`, `5def4f99`, `0e7a3566`, `shell/common/unit_programs.h`) in the 74 exports
  that hold both: all lie before the first Fork draw (74 of 74); on 2429 they test LESS_EQUAL **with depth write** in
  1,117 draws (3 without write: 2 GREATER, 1 LESS_EQUAL); 1,118 more draw on another depth (832).
- `fork_depth_5405.py xml` over the 87 captures: view 2430 (resource 2429) is cleared **exactly once per frame** in every
  capture, in the deferred list that also clears the scene's colour view 2428 (resource 2419, the grey clear): that is
  the list the composite's `tag_rule=after`, `tag_match=clear_bb` insertion follows and whose depth clear `depth_write`
  writes into (`OnExecAfter` -> `g_insDsv = t.clearDsv`, `shell/composite/shell_composite.cpp`). The other clears are of
  830 (2 or 3 times) and 832 (once); no `CopyResource`, `CopySubresourceRegion` or `ResolveSubresource` writes 2429.
- So stock's Fork pass tests against the scene-clear depth after the figures were drawn into it, with nothing clearing or
  replacing it in between: the server's choice (`ParticleRenderer::draw` against the scene pass's depth after the units'
  `drawScene`, 5.26) is stock's.

**F2, stage A tests the EXE's strip against the server's figures and still shows it** `[C, 4794's A1 job,
C:/c5-64bit-work/0042/w291/jobs/a1, its shell_composite.log of 2026-12-08 03:11-03:20 EST]`: `lockstep: depth target:
the scene-clear DSV ... (format 45, 1914x1051, 1 samples) is written with the server's depth`, and the 1 s lines count
`depth=60` / `61` per second with `depth_nodsv=0 depth_refused=0 depth_nosrc=0`; `unit_filter` drops the EXE's units'
pass-0 draws (word 0x11 / 0x17) while the server draws them (`ServerUnits = 1`). Stage A's arcs are seen (5.21, A1 frame
131; W296's J1 on the shipped path, 5.17: "arcs of the same size"), as are pure stock's (W294's `091822-ca04`, W296's J2
`102843-4af5`, 5.15 and 5.17). So the same depth (the server's figures) passes the EXE's strip and hides the server's:
**the server's strip itself differs** `[I, from F1 and F2]`. No depth-view change in `server/src` is wanted (a depth
without the units would depart from stock) and no composite tap line is needed.

**F3, the strips over a swing, server against stock** `[C records: the server's strip dump of 5385's b1 job
20261210-004930-c576 (C:/c5-64bit-work/0042/w306/jobs/b1) against stock's tap of A1, the kill fight; strips_5405.py
geom / swings, read 2026-12-10 01:2x EST]`:
- Over the fight: server 36 strips (210 particles), stock 40 (193). Particle z p10 **14.59 against 17.11**, median 16.54
  against 26.80, the newest particle's z median **14.78 against 17.11**; distance from the newest particle median 1.95
  against 8.34. The x range (1354.6-1377.1) and the top (z 33.6) are the same.
- **The arc is the same.** The server's depth-off swing (swing 1) against stock's swings, by time from the first strip:
  newest z 33.61 / 33.11 / 26.80 / 21.15 / 18.33 / 17.13 (server, t + 0 to 0.083 s) against 33.42 / 32.83 / 26.39 /
  20.91 / 18.09 / 16.90 (stock), path length 6.69 / 15.04 / 27.39 / 35.65 / 41.67 / 43.25 against 6.80 / 15.20 / 27.61 /
  35.66 / 41.66 / 43.20: within 0.25 units at every step.
- **After the arc they part.** Stock's newest particle stays where the arc ended (z 16.90 or 17.11) and its w falls from
  t + 0.116 s (no birth after about 0.1 s); the strip ages out by about 0.18 s. The server's emitter keeps moving down to
  z 14.5-14.8 (newest 2.3 units lower; at the 45-degree camera that is about 2.7 units lower on screen at the same camera
  depth) and keeps giving birth until about 0.18-0.2 s (`end: a stop at age 0.217` in its TEST ONLY lines), so its strip
  lives 0.25-0.32 s, and from 0.15 s on it is a short pile at the low point (17 of 36 strips at t >= 0.15 s, path length
  median 2.1-6.3). That is 5.26's "shorter path, more and closer particles" (median 12.6 against 28.2): the median mixes
  the long low tail, not a shorter arc. NORMAL (5.26's other lead) moves no corner (TANGENT.y + z = 0) and the positions
  match during the arc.
- The kill fight's only depth-on swing (swing 0) began late: its first strip already has 2 particles 24.2 units apart
  (z 30.93 to 21.32), so b1 holds no depth-on arc drawn as finely as stock's; W306's "pale streak at the newest end" with
  depth off is this low tail.
- Stock's strip at rest gives birth for the whole lasting interval `[C, 4788's sweep file s051_r1.ptz (order 51, the
  berserker's axe trail, scale 1, emitter at rest, oldpc 2026-12-06), strips_5405.py rest]`: 152 strip draws over
  5.03 s, the newest w at its birth value (12.00) in 98.7 % of them, until the stop. So stock does not end a lasting strip
  at the VisEffect's fBaseDuration (0.1 s); A1's end of births at about 0.1 s comes from its records' stop `[I]`.
- **Caveat:** A1 (2026-12-08 03:09) predates 5378's stop change (5.17, merged 13:18), which lets the trails run their
  trigger interval; so A1's stop time is not stock's own, and pure stock has no tap. Which of the two stop times stock
  has, and whether the server's arc frames (t < 0.1 s) are hidden by depth at all, is not settled by these files.

*(Superseded 2026-12-10 02:1x by the live pair below; it was: "Not settled, next ranked step: (1) the server's tail ...
where depth hides it ...; (2) whether depth hides the server's arc frames: one pair of arms on one build".)*

**The live pair: stage A against stage B on one build** `[L: W309, MC GO #38129, GAP #38130-#38135, MC-B TB_GRANT
#38138; oldpc tb1-55 (VP 5.5, EXE 4390913), REL55-TINY_0008, fights kill and melee, QuickCombatAnimations=0, uncapped;
TEST server VP64Server.exe 59701c1d... built --unlocked at the 5.5 pin b2690b0e1 from branch head 7473cb786 (main with
5385, so with 5378's and 5379's changes), proxy DLL e57398f5..., x64 DLL 4822a2b2..., composite 688f83dd...; job a
20261210-014922-cc7f (render/evidence/0042/5375/job_4794.py --arm4794 a: stage A, the EXE draws the strips, particle
tap), 01:49-01:54 EST, rc 0; job b 20261210-015644-b06a (render/evidence/0042/5385/job_5385.py --depth-off 0: stage B,
render_particles=1, strip dump, the depth view bound for every strip), 01:57-02:02 EST, rc 0; fetched to
C:/c5-64bit-work/0042/w309/jobs/{a,b}, outside git (note 2026-12-12: removed 2026-12-11 with w309; job a was recorded
again on 2026-12-12 as 20261212-032447-035f, kept at D:/c5-64bit-evidence/0042/5421/job-a-20261212-032447-035f, 5.31);
analysis 02:0x EST]`:
- **The same records give the same arc** (`strips_5405.py swings`, kill, by time from each swing's first strip):
  stage A's newest z 33.39 / 32.89 / 26.56 / 20.95 / 18.10 / 16.91 (t + 0 to 0.083 s), path length 6.75 / 15.10 / 27.45 /
  35.66 / 41.72 / 43.29; stage B's swings follow the same values within 0.25 units, as against A1 above.
- **After the arc the EXE stops giving birth, the server does not.** Stage A (today's records, 5378's stop rule in
  force): the newest particle stays at z 16.91 / 17.12 from t + 0.083 s, its w falls from t + 0.117 s, each swing's strip
  ends at t + 0.200 s (13 strips per swing in the kill). Stage B: births go on to about 0.2 s while the emitter drifts to
  z 14.4-14.8, the strip lives 0.27-0.32 s (17 and 20 strips per swing). By time bin, kill, t in [0.10, 0.15): stage A
  newest z median 16.91, path 43.29; stage B 14.59, 12.16. Melee: stage A 138 sword strips, stage B 310.
  *(Corrected 2026-12-10 by W311, ticket 5420, 5.29: stage A's 138 is what the reader kept, not what the EXE drew: the
  readers drop every tap draw flagged VPPTAP_F_VTX_OUTSIDE; counted from the indices, stage A drew 213 melee sword strips.
  The kill's counts are whole (no such draw).)*
  *(Corrected 2026-12-10 by W310, ticket 5406, 5.28: the two arms did NOT get the same stop records. Job a had no
  `render_particles` (main's rule: the sword's EffectStop at the trigger interval's end, d 0.11 s, about 6 moves); job b
  had `render_particles=1`, which turns on 5378's `effectsByTrigger`: the stop at d + the 0.1 s hold (`a stop at age
  0.216`), with EffectMoves on the bone during the hold. So "the EXE stops giving birth, the server does not" is the
  records' difference, not the EXE's or the divert's rule; and "5378's stop rule in force" in stage A was wrong.)*
- **Depth does not hide the server's strip on this build.** The glow measure of 5385's `frames` (inside minus ring
  luminance against the frame 0.3 s before), per capture frame and per class of strip by the newest particle's z
  (`strips_5405.py glow`, arc >= 16.0, tail below), with the depth view bound in stage B:
  | Fight | Stage A arc | Stage B arc | Stage B tail |
  |---|---|---|---|
  | kill | 28 frames, median 14.2, share > 5: 0.79 | 11 frames, 14.9, 0.82 | 23 frames, 11.5, 0.70 |
  | melee | 59 frames, 11.3, 0.66 | 50 frames, 9.9, 0.66 | 67 frames, 7.2, 0.57 |
  *(Caveat added 2026-12-10 by W311, ticket 5420, 5.29: stage A's melee column masks only the 138 sword draws whose
  vertices the tap copied whole; 75 more were drawn in those frames and left out of the masks.)*
  5385's own `dumpstrips.py frames` on job b (depth on throughout): melee 81 frames, median 9.6, share above 5 0.58; kill
  34 frames, 11.6, 0.74. By eye (crop of kill swing 1, scratch only): a pale streak at the strip's newest end, as 5.26 saw
  with the depth off.
- **So 5.26's "the server's own depth test hides the strip" does not hold for today's code.** Its depth-on medians
  (melee -2.2 over 22 frames, kill 6.3 over 15) came from job b1's `alt` run, where depth was on only in even QPC seconds;
  why those frames measured low is not settled `[I: b1's reference frame 0.3 s earlier may have held a depth-off strip
  of the previous second, or b1 (head 7202f3230) drew differently; not checked]`.

**What remains** `[I]`: the server's sword strip draws, and its arc equals stock's; the difference against stage A is that
the server keeps emitting after the arc until the record's stop (about 0.2 s), with the emitter drifting to the rest
point, where the EXE gives no birth after about 0.1 s (the VisEffect's fBaseDuration is 0.1 s for the sword trail and
the berserker's axe trail, the install's definitions). The sweep's berserker start (above) gave birth for 5 s, so the
EXE's rule is not "fBaseDuration ends every lasting start"; which record field or flag makes the fight's start end its
births at 0.1 s is the next read (the shell player's 0x29 posts, `proxy/src/proxy_effect_player.cpp`, and the divert's
`lasting` rule, `server/src/effects/srv_particle_divert.cpp`: FOLLOWS or LOOP means lasting until the stop). A fix would
live there or in `render/src/effects` (outside this ticket's touches; lead-0042 decides). The export roots named in F1
are being copied to `F:/c5-64bit-work/keep/5401-test-inputs` (ticket 5401, 2026-12-10) before 0301's clean-up.
*(Answered 2026-12-10 by W310, ticket 5406, 5.28: no record field or flag: the stop records themselves differed between
the arms (5378's hold under `render_particles=1` only). The shell's posts and the divert's lasting rule are right; the
fix is in the trigger emitter.)*

### 5.28 The sword trail's birth stop: the arms' stop records differed; an unreleased trigger effect stops at its interval's end (ticket 5406, W310, account B, branch `task-5406-sword-birth-stop`, 2026-12-10)

5.27's pair found the EXE ending the sword's births at about 0.1 s and the server going on to about 0.2 s with its
emitter drifting 2.3 units down. Read offline from 5405's jobs a and b (C:/c5-64bit-work/0042/w309/jobs, outside git;
note 2026-12-12: removed 2026-12-11; job a's new record D:/c5-64bit-evidence/0042/5421/job-a-20261212-032447-035f, 5.31) and
the code (PLAN #38223, lead-0042 #38224, #38227, #38230). Marks: `[C]` code or records, `[I]` inferred.

**The cause: the arms got different stop records** `[C]`. Job a's `server.cfg` has no `render_particles` key; job b's has
`render_particles=1` (its TEST ONLY extra). `TriggerStream` turns on `EmitterParams::effectsByTrigger` whenever the
particles are the server's (`srv_trigger_stream.cpp`, `ep.effectsByTrigger || particles`, 5378), so:
- job a: the sword (trigger 1140, d 0.11 s) is stopped by `ageEffects` at `d - late`: about 6 EffectMoves each (the
  shell's counters over the kill fight: 2 lasting starts, 12 moves, 2 stops; melee 96 moves over 16);
- job b: `left = d - late + hold` with the definition's 0.1 s as the hold: every sword instance ends at `a stop at age
  0.216`-`0.218` (18 of 18), moves 9-12; during the hold `ageEffects` goes on posting EffectMoves on the bone, which keeps
  swinging down: the 2.3-unit drift and the births to about 0.2 s of 5.27.
The EXE's rule is the same in both arms (a 0x29 start gives births until its 0x2A; the sweep's berserker start, 5 s, is
the same rule). The shell's player (`proxy_effect_player.cpp`: FOLLOWS -> 0x29 lasting, a stop -> 0x2A) and the particle
divert (`srv_particle_divert.cpp`: FOLLOWS or LOOP -> lasting until the stop) treat the records alike; neither changes.

**Which window is stock's** `[I, by eye; frames read only, scratch contact sheets C:/c5-64bit-work/0042/w310/j2_*.png,
never in git]`. Effects-formats.md 17.3 `[C static]` reads a re-post as setting the instance's end to age + duration,
which would give stock births to about d + 0.1 s at the last post's point. W296's pure-stock J2 (20261208-102843-4af5,
oldpc tb1-55, melee, 60 Hz capture, 500 x 350 jpg of the 800 x 560 crop) does not show that: one arc (crop 260-380 x
90-190) is faint at frame 124, a full arc 126-128, fading 129-130, faint 131, gone 132: about 8 frames (0.13 s) from
first sight, with no pale blob left at its end; another (crop 140-280 x 120-220) shows for about 4 frames (partly out of
the crop). Stage A's tapped particle alpha (born 102, peak about 240 at age 0.08 s, about 1 by 0.15 s) predicts for births
ending at about 0.09 s a strip bright to about +0.2 s and nothing after, and for births to about 0.21 s at a fixed point a
bright short blob at the arc's end from about +0.15 to +0.3 s (frames +9 to +18). J2 shows the first. Caveats: one fight,
two arcs, a downscaled jpg, overlapping figures; it tells births to 0.1 s from births to 0.2 s, not 0.09 from 0.11.
Either a re-post does not extend a particle emitter's emission, or the emitter's own time ends it; not read (a static read
on the desk would settle it; not needed for the fix).

**Renewals in the hold** `[C records, I the reading]`: the emitter's renew and release counters are not logged. The sword's
instance lines (5405 b 18, 5385 b1 17, 5378 J4 7) all stop at d + hold (0.200-0.218): no renewal. 5378's J4 tanks
(tankkill): PANZER_DIRT_TRAIL_MD 0.183 x 3 (clip end about 0.083 + hold 0.1), 0.251, 0.033 (fight end);
PANZER_DUST_TRAIL_SM 0.283, 0.283, 0.267, 0.351, 0.033: the 0.25-0.35 ones are a later ClipEnded or a renewal inside the
hold after a release; the logs cannot tell. Hence the narrow fix below.

**The fix** (commit 697748cac; failing-first stub c8ba6bdc0; lead-0042 #38230) `[C code]`:
`TriggerEmitter::ageEffects` (`server/src/effects/srv_trigger_emitter.cpp`): under `effectsByTrigger`, an effect that no
ClipEnded released is stopped when its interval ends (`left` down to its hold: `d - late` after its start or renewal), as
main's rule stops it; a ClipEnded release keeps 5378's `left = min(left, hold)` and its renewal window exactly (the tanks).
`effectsByTrigger` off (`render_particles` unset, the shipped path): unchanged, byte for byte. Tests
(`server/tests/effects/test_trigger_emitter.cpp`): new `testIntervalEndStops5406` (d 0.11, hold 0.1, a bone moving every
frame at 30 fps: no ClipEnded -> stopped on the 3rd-4th frame, at most one EffectMove after d; a ClipEnded after one frame
-> stopped a hold later, 3-5 frames); `testEffectsByTrigger5378` case (1)'s tail after the renewal (no release after it)
now stops at d, 20-21 frames, where it asserted d + hold, 23-24; its instance-0, renewal, release, fight-end and off
checks are unchanged.

**The GAP** `[L, workstation, MC GO #38237, START #38242 / END #38278, 2026-12-10 02:55-03:06 EST,
C:/c5-64bit-work/0042/w310/gap5406.sh, trees on F:/c5-64bit-work/5406]`: on the stub c8ba6bdc0 the emitter runner fails on
exactly the two new checks (frames 3-4, moves after d); on 697748cac 4915 / 0 plain and under ASan (canary caught,
negative PASS); the particle divert, effect routes and walk effects runners plain and ASan OK; `test_particles_key.py`
PASS. TEST server (`--unlocked`, the 5.5 pin source, never shipped) VP64Server.exe 396ed6ac..., proxy DLL 026baddc...,
x64 DLL 4822a2b2... (the pin's), the composite of 5405 688f83dd... (shell/ unchanged).

**The live stage-B arm against 5405's stage A** `[L: oldpc tb1-55 (VP 5.5, EXE 4390913), MC-B TB_GRANT #38263, job
20261210-032637-0ed1, 03:26-03:32 EST, rc 0; render/evidence/0042/5385/job_5385.py --depth-off 0, REL55-TINY_0008, kill
and melee, QuickCombatAnimations=0, uncapped; fetched to C:/c5-64bit-work/0042/w310/jobs/b, outside git (gone by
2026-12-12, 5.31); against 5405's
job a 20261210-014922-cc7f; strips_5405.py swings and render/evidence/0042/5406/melee_sum.py]`:
- server.log: all 18 sword instances end at `a stop at age 0.116`-`0.118` (was 0.216-0.218), moves 6 (one 3); no LOUD
  line about effects; the EXE ended with code 15 (the driver's exit), no crash.
- Kill, swing 1 (the swing both arms hold whole): newest z 33.61 / 33.11 / 26.75 / 21.17 / 18.32 / 17.12 at t + 0 to
  0.083 s (stage A 33.61 / 33.10 / 26.72 / 21.16 / 18.32 / 17.12), then held at 17.12 to the end as stage A's; the newest
  w falls from t + 0.100 s (stage A t + 0.117: one frame earlier); 14 strips over 0.217 s (stage A 13 over 0.200).
  Swing 0 began late as in 5405 (its first strip already 24 units long). Kill strips 25 against 26 (5405's b: 37).
- Melee: swing 0 (alone) 13 strips over 0.200 s against stage A's 14 over 0.217. The whole fight: strip draws 210 against
  stage A's 138 (5405's b: 310), frames with strips 68 against 70 (82), span 1.233 s against 1.268 (1.350). So the birth
  window and the strip's life now match stage A. What remains is more strips at once in the overlapping swings: up to 7
  draws in one frame against stage A's 3, particles summed 1,013 against 673, with 16 melee sword starts in both (the
  shell's lasting starts in job a, the instance lines here) `[I: stage A draws fewer sword strips at once, by merging
  instances into one draw, skipping some, or the EXE's own limit; not read]`.
  *(Corrected 2026-12-10 by W311, ticket 5420, 5.29: nothing remains. Stage A's 138 strips, 673 particles and "3 a frame"
  are what 5385's and 5405's readers kept: they drop the 75 tap draws flagged VPPTAP_F_VTX_OUTSIDE. Counted from the
  indices, stage A drew 213 melee sword strips, 1,030 particles, up to 7 a frame, 16 instances, each paired with one of
  stage B's 16. So after 5406's fix the melee matches stage A too.)*
- `render_particles=0` is untouched: `effectsByTrigger` is off there and the change is inside its branch (test (4) of
  `testEffectsByTrigger5378`, main's rule, passes unchanged) `[C]`.

**Open** `[I]`: (1) the melee's concurrent sword strips (7 against 3 per frame) *(closed 2026-12-10 by W311, ticket 5420,
5.29: a reader artifact; stage A also draws up to 7 a frame)*; (2) why a re-post does not extend the
sword's emission in stock (17.3), a static read; (3) whether the tanks' 0.25-0.35 s stops were renewals in the hold
(the emitter's renew / release counters are not logged).

### 5.29 The melee's "more sword strips at once": the tap readers dropped stage A's draws (ticket 5420, W311, account B, branch `task-5420-melee-strip-overlap`, 2026-12-10)

5.28 left the melee with 210 sword strip draws on the server against stage A's 138, up to 7 a frame against 3, and
particles 1,013 against 673, with 16 starts in both. Read offline from 5405's job a (stage A, 20261210-014922-cc7f,
C:/c5-64bit-work/0042/w309/jobs/a) and 5406's job (stage B, 20261210-032637-0ed1, C:/c5-64bit-work/0042/w310/jobs/b),
both outside git (note 2026-12-12: both folders gone, w309 removed 2026-12-11; job a's new record
D:/c5-64bit-evidence/0042/5421/job-a-20261212-032447-035f; the readers now count by indices, 5.31); PLAN #38369, accepted by lead-0042 #38370. No code changed, no run. Script
`render/evidence/0042/5420/overlap_5420.py` (own code, numbers only; paths from its arguments). Marks: `[C]` read from
those records by that script, `[I]` inferred.

**The cause: the readers, not the EXE or the server** `[C, 2026-12-10 03:5x EST]`. 5385's `dumpstrips.py` and 5405's
`strips_5405.py` (and `melee_sum.py` through it) skip every tap draw whose indices point outside the tap's copied
vertex range (`starts.max() + 4 > len(V)`): the draws the tap flags `VPPTAP_F_VTX_OUTSIDE`
(`shell/common/shell_particle_tap.h`: the tap copies the vertex range of the quad rule, first = startIndex / 6 x 4 - 4,
count = indexCount / 6 x 4 + 8, one quad more on each side, 4788 a3). In job a's melee 75 of the 213 sword strip draws
carry that flag. They occur only in frames with two or more sword strips (flagged of all, by the frame's strip count:
1: 0 of 24, 2: 2 of 34, 3: 2 of 12, 4: 6 of 20, 5: 21 of 45, 6: 20 of 36, 7: 24 of 42), which is why the kill (one strip at a time) was whole and the melee was not. Why the strips'
vertices lie outside the copied range when several are drawn is not read `[I: each strip's vertices sit elsewhere in
the shared dynamic vertex buffer]`.

**Counted from the indices** (a draw's segments are its index count / 6; no vertex needed), melee, the sword's draw key
(t0 32 x 32, ONE / ONE, material 45) `[C]`:

| | Strip draws | VTX_OUTSIDE | Particles summed | Frames with strips | Most draws a frame | Draws per frame (frames) |
|---|---|---|---|---|---|---|
| Stage A (tap) | 213 | 75 | 1,030 | 71 | 7 | 1: 24, 2: 17, 3: 4, 4: 5, 5: 9, 6: 6, 7: 6 |
| Stage B (dump) | 210 | 0 | 1,013 | 68 | 7 | 1: 23, 2: 17, 4: 6, 5: 7, 6: 11, 7: 4 |
| Stage A, complete draws only (5.28's reading) | 138 | - | 673 | 70 | 3 | 1: 26, 2: 20, 3: 24 |

**Per instance** `[C]`: draws of consecutive frames are one instance when they share a particle position (a strip's
particles keep their world position). Keeping the in-range segments of the flagged draws (`--partial`), stage A has 16
instances and stage B 16; each B instance pairs with one A instance by its oldest or newest particle (within 1.5 units)
and its first draw (within -0.05 to +0.1 s). Lives: B 0.200-0.216 s (13-14 draws each); A 0.151-0.218 s (10-14 draws;
the shorter ones lack draws with no segment in the copied range, 17 such draws). Both arms have up to 7 instances live
at once. Complete draws only, the same reading gives stage A 15 instances, 7 of them "cut" and one "never drawn", with
at most 3 live: the shape of an instance cap, which the flagged draws disprove.

**So** the melee matches stage A after 5406's fix: births, life and count per start, and the number of strips at once.
The residue (3 draws, 17 particles, frames 71 against 68) is within the arms' one-frame start offsets. Stage A's first
draw of an instance comes 0 to 0.05 s after stage B's on the two clocks aligned at the fight's first strip `[C]`.
Kill (unchanged): A 26 draws, 128 particles; B 25, 100 (5.28: its swing 0 began late).

**What this changes** `[C]`: 5.28's "What remains" and Open (1) are closed (corrected in place); 5.27's melee stage-A
count of 138 and its melee glow column (masks from the complete draws only) carry a note. No server or renderer change
is wanted for the melee count. Any later count of stage A strips in frames with several strips must count by indices or
keep the in-range segments, as this script does.

**Follow-up (an idea, lead-0042 files it with the MC; outside this ticket's touches)** `[I]`: (1) the tap readers
(`dumpstrips.py`, `tapstrips.py`, `strips_5405.py`) count VTX_OUTSIDE draws by their indices or keep the in-range
segments *(done 2026-12-12 by ticket 5421, 5.31: they count by indices and keep the in-range segments)*; (2) the tap
copies the indices' minimum-to-maximum vertex range for strip draws, so the records are whole.

Command (workstation, 2026-12-10, about 20 s a fight):
`python -I render/evidence/0042/5420/overlap_5420.py <worktree> <stage A out> <stage B out> --fight melee [--partial]
[--frames]`.

### 5.30 Size and colour are drawn at the age before the latest update; first-frame bursts are drawn one update out (ticket 5422, W313, account B, branch `task-5422-first-update-curves`, 2026-12-10)

5.25's Open (a): in about half the steady-birth groups of 4788's records a particle's size and alpha do not change at its
first update while its position and angle do; ours always change. Offline read 2026-12-10 04:57-05:13 EST (no game, no
build, no desk item); PLAN #38469, accepted by lead-0042 #38470 (A, with conditions); touches granted MC #38477. Script
`render/evidence/0042/5422/first_update.py` (`survey`, `fields`, `report`, `spawn`; paths from arguments, numbers only);
its rows stay in scratch `C:/c5-64bit-work/0042/w313` (`tracks_j1j2_r1.jsonl`, `fields_j1j2_r1.jsonl`; outside git,
D83). Inputs: 4788 a3's J1 `20261206-050640-2be0` and J2 `20261206-074235-d82e`, run r1 (216 files), read with 5265's
reader and tracker; the emitter blocks by the fit table's digest from the install's `.psb` files (read at run time).
Marks: `[C]` the records (and the blocks' fields), `[I]` inferred.

**The rule** `[C, the records]`: stock draws a particle's size and colour at the age it had **before its latest update**,
its position and angle after it. What splits the halves of 5404's count is only whether a newborn takes an update before
its first draw:
- **Most steady births do not.** Their first record is at the spawn point at age 0; the next is moved one step and still
  at age 0; then age 1, 2 ... one step behind for the whole life, not only at the first update. The alpha read back
  through the block's colour keys (first segment, `implied_alpha_ages`) gives ages 0.00, 0.00, 1.00, 2.00 steps at frames
  0-3 over 4,987 tracks of 37 late rows. On launched point-shape emitters (+0x1F8 kind 8, every birth at the emitter's
  point) these tracks' first records sit exactly on one point: orders 41, 45, 96, 97, 98 and 111, 399 of 399 tracks, curve
  change at step 0 in 0 of them.
- **First-frame bursts do.** In 25 of 25 launched point-shape burst groups the first records are already one update out:
  one step back by quadratic extrapolation (3 P0 - 3 P1 + P2) shrinks their spread to 0.5-16 % of P0's (order 189 7.62 ->
  0.04; order 61 4.79 -> 0.06; order 3 6.30 -> 0.66), and their curve is at age 0, then 1, 2 (order 3 0.00, 1.04, 2.07;
  order 121 0.00, 0.98, 1.99; order 145 0.00, 1.03, 2.02). One update before the first draw with the curve read before the
  step gives exactly 5.18's flash (key 0 first) with the position one step out.
- **Mixed rows hold both kinds, per track**: order 12 (`m45.p0|b2/2`): 162 tracks at the spawn point (size changes at
  step 0 in 1 %, alpha 0 %) and 62 moved (100 %, 89 %); order 139 (`m45.p0|b5/6`): 63 at the spawn point (6 %, 2 %; ages
  0, 0, 0.97, 1.97) and 171 moved (100 %, 99 %; ages 0, 1.08, 2.15, 3.30; one step back shrinks their spread 1.22 ->
  0.48). The moved newborns are not at the head of the draw list (slot / count median 0.14 and 0.03 against 0.000 for
  the ones at the spawn point; in order 12's frames with two births the head one is at the spawn point and the other
  moved).

5404's counts reproduce exactly with this script (size 146 rows: late 74, advancing 35, mixed 37; alpha 132: 80, 16, 36).

**Ours (main before this ticket)** `[C, code]`: `ParticleEmitter::tick` draws size and colour at the age after the step
and never updates a newborn in its birth tick (5379). So a steady birth's curve runs one step **ahead** of stock's for
its whole life (0, 1, 2, 3 against 0, 0, 1, 2), its position right; a burst's curve is right and its position one step
**behind** stock's for its whole life.

**The change** (render_particles=1 only) `[C, code]`: `SimOptions::curveBeforeStep` (the draw record's size and colour
at `Particle::curveAge`, the age before the latest update, the birth age before the first; the frame, the position and
the record's age stay on the age `[I for the frame]`) and `SimOptions::burstBirthUpdate` (the births of a tick in which
the burst fired take that tick's update `[I: steady births of the same tick with them]`). Both default **off**, because
4989's extras scene (`xscene_` in `srv_trigger_stream.cpp`, the aircraft damage smoke, open while render_particles = 0)
also runs emitters; `TriggerStream::open` turns both on for `pscene_` only (`SrvParticleScene::setSimOptions`), as 5378
did with effectsByTrigger; `server/tests/effects/test_particles_key.py` checks the chain from the sources. The tool's
`--curve-lag 0|1`, `--burst-update 0|1` and `particle_check.py`'s same flags run the arms. A consequence `[C, test]`: a
burst particle is shown one frame fewer (its first frame is one update out), which 5.18's open "one frame more than A at
the tail" of the tank flash and the machine gun would match `[I, not run live]`.

**Tests**: `render/tests/effects/test_particles.cpp` case `curves_lag_the_age_step_and_bursts_take_their_first_update`
(both off: today's sequence; steady with the lag: alpha 1, 1, 1 - 1/10.5 ..., size 10, 10, 10 + 10/10.5 ..., positions
and ages unchanged; burst with both: frame k moved k + 1 steps, curve of age k, 10 frames instead of 11). No existing
case moves (both options default off). Failing first: the stub 65b4d72d8 (header, tests, tool, check and server hunks;
main's particles.cpp); the fix 035457226.

**The GAP** `[C: these runs; plain GAP 5422, MC GO #38488, START #38490, END #38514, workstation, 2026-12-10
05:24-05:58 EST; script render/evidence/0042/5422/gap5422.sh with gate.py; trees C:/c5-64bit-work/0042/w313/b]`, on the
branch with 4989 merged (main ff1e77057):
- Stub 65b4d72d8: `c5r_effects_test_particles` FAILS as intended: 35 run, 1 case (the new one), 42 failed checks, exit 1
  (`render/evidence/0042/5422/failing-first.txt`).
- Fix: the four render particle tests (particles, particle_draw, particle_effects, particle_trail) 4 of 4, 0 skipped;
  `test_particles_key.py` PASS; `run_particle_divert_test` OK; `test_aircraft_damage_smoke` 5 of 5, `test_units_extras`
  18 of 18, `test_scene_units` 190 of 190 (all on the branch's c5render); ASan: the four render particle tests, 0 ASan
  reports (the canary reported its overflow); `test_particles_unchanged.py` 2 passed (test_fow_scene from main's tree and
  main's c5render against the branch's: 24 frames equal).
- **particle_check** (4 seeds, `--jobs 8`, inputs as 5.12.5; outputs in scratch `gap/check_{a,b,c}`; aggregates in
  `render/evidence/0042/5422/check-compare.txt`, `compare_5422.py`): every arm 426 rows selected and checked, 0 skipped,
  0 errors. **Arm a (both off) equals 5395's check_a row for row** (426 rows, 0 differ): the before.

| Arm (against a) | ratio q-median a -> arm | paired better / worse | within 2 | term medians that move |
|---|---|---|---|---|
| b, curve lag only | 1.240 -> 1.375 | 96 / 232 | 345 -> 332 | size 0.271 -> 0.297, alpha 0.082 -> 0.107 |
| **c, both (render_particles=1)** | **1.240 -> 1.203** | **199 / 141** | **345 -> 352** | mean position 0.384 -> 0.368, spread 0.166 -> 0.140, size 0.271 -> 0.295, alpha 0.082 -> 0.084 |

By class, arm c against a (median ratio; better / worse; the terms that move): FakeVolume / burst 1.148 -> 1.133 (32 / 26;
mean position 0.536 -> 0.483); other / burst 1.313 -> 1.244 (110 / 60; mean position 0.471 -> 0.441, spread 0.220 ->
0.185); FakeVolume / steady 1.525 -> 1.492 (18 / 24; alpha 0.069 -> 0.031, size 0.226 -> 0.290); other / steady 1.114
-> 1.084 (26 / 24; alpha 0.092 -> 0.085, size 0.163 -> 0.171); other / prewarm 1.234 -> 1.197; other / persistent
2.886 -> 2.831; FakeVolume / prewarm (3 rows) 0.864 -> 0.869, the worst class change, +0.6 %. **lead-0042's decision
rule (#38470 (5)) is met** (paired better on the whole set, no class median worse by more than 5 %): both options on for
render_particles=1. Arm b alone fails it (other / burst +19.5 %): the curve lag without the bursts' first update makes
the bursts' curves one step late.

Predictions fixed before the run (#38469, `compare_5422.py`): c lowers the steady classes' alpha term (yes: 0.069 ->
0.031, 0.092 -> 0.085) and the burst classes' mean-position term (yes: 0.536 -> 0.483, 0.471 -> 0.441); b raises the
burst classes' size and alpha terms (yes). **Missed: the steady classes' size term rises** (0.226 -> 0.290, 0.163 ->
0.171), and the bursts' too (0.283 -> 0.307, 0.350 -> 0.395). Why `[C for the ratios, I for the cause]`
(`render/evidence/0042/5422/size_sign.py`, 2026-12-10 05:59, offline): our simulated mean size is already **below** the
records' before this change, median sim / records 0.734 over 407 rows (FakeVolume / steady 0.777, other / steady 0.872,
other / burst 0.680) in arm a, 0.707 in arm c. Sizes mostly grow over a life, so a curve one step later, and a burst
shown one frame less at its end, make the too-small sizes smaller still. The size term therefore measures that older
bias (5.12.6: the size term unchanged by the shapes and G; candidates the effect-time keys and the size row), not the
step; the alpha term, with no such bias, moves as the records say.

**Open** `[I]`:
- (a) **Which steady births take an update before their first draw.** Head-of-list births do not; the moved ones sit
  deeper in the list; why is not read. The share is large in some groups (order 139: 171 of 234 after its first 14
  frames). Ranked next step: a desk Ghidra read of Fork's tick order (where a birth enters the list against the update
  loop), then the rule into `ParticleEmitter::tick`; not done now (lead-0042 #38470 (6)).
- (b) **A static ground-decal emitter design** (orders 76, 79, 108, 109, 131: flags 0x20, +0x308 2, speed 0, point shape,
  FakeVolume) shows its first record at age 0.85-1.00 steps, and order 201's `m45.p0|b2/2` group with flag 0x80000 at
  0.75: they do not move, so the position cannot say whether they took one update before the first draw with the curve
  after the step, or were not drawn in their birth frame.
- (c) Size keys with the middle key at 0 (+0x188 = 0: orders 74, 105, 106): the size changes at step 0 while the alpha
  does not, consistent with a birth record at size key 0 and the first update at the curve's value at u = 0 (key 1); ours
  draws key 1 from the birth.
- (d) Live: not run (render_particles=1 only, no product effect).
- (e) Our sizes run at about 0.73 of stock's in the median (above): a size scale or curve item of its own, older than
  this ticket.

Commands (workstation, 2026-12-10): the read, about 45 s for the survey with 4 processes:
`python -I -X utf8 render/evidence/0042/5422/first_update.py survey --jobs 4 --out <scratch>/tracks.jsonl <J1 and J2
r1 .ptz>`, then `fields --survey <tracks> --out <scratch>/fields.jsonl`, `report` and `spawn --survey <tracks> --fields
<fields>` (seconds each); the arms: `WT=<worktree> bash render/evidence/0042/5422/gap5422.sh prep|ff|fix|srv|asan|fow|check`
(34 min in all on 2026-12-10); `python -I render/evidence/0042/5422/compare_5422.py ident|check A B`; the size sign:
`python -I -X utf8 render/evidence/0042/5422/size_sign.py <check dir> [...]` (about 1 min).

### 5.31 The tap readers count VTX_OUTSIDE strip draws by their indices (ticket 5421, W336, account B, branch `task-5421-tap-readers-vtx-outside`, 2026-12-12)

5.29 found that 5385's and 5405's readers dropped every strip draw the particle tap flags `VPPTAP_F_VTX_OUTSIDE` (75 of
213 stage A melee sword strips of 5405's job a). 2026-12-12 02:56-03:5x EST: the readers changed offline, then 5405's job a
recorded again on oldpc (its old tap was gone) and the readers gated on it; no shell, server or renderer source changed.
Marks: `[C]` read by the scripts named, `[L]` live, `[I]` inferred.

**The reader route** `[C, code]`: one helper, `render/evidence/0042/5421/tapidx.py` (`strip_draw(img, d, VTX)`), turns a tap
draw record into a strip draw counted by its indices: segments = index count / 6, particles = segments + 1, whether or not
the tap copied the vertices those indices reach; `outside` when a segment's four vertices are not all in the copied range
(the readers' old skip test `starts.max() + 4 > len(V)`, plus `starts.min() < 0`), `starts_in` the segments the tap did
copy. The index test (0,1,2,1,2,3 in steps of 4, 16-bit indices, vertex bytes present) is the readers' own, unchanged.
Every tap reader now goes through it:
- `render/evidence/0042/5405/strips_5405.py` `tap_strips`: every strip draw is a row; rows are `TapRow` tuples (the same
  `(t, particles, cb[, V])` shape) with `n` (particles by the indices), `segs`, `outside`, `copied`; a draw's particles
  and vertices are those of its copied segments, an empty list when none was copied. `swings`, `geom`, `glow` and
  `rest` count every draw and read positions, w and masks from the copied segments (a draw with none prints as
  "no segment in the tap's vertex copy" and is left out of the glow masks, which says so).
- `render/evidence/0042/5385/dumpstrips.py` `tap_strips` / `summary`: `segs` by the indices, `outside`, `segs_copied`;
  the vertex fields from the copied segments (None when none); `summary` counts every draw and adds a "by indices" line.
- `render/evidence/0042/5385/tapstrips.py`: every strip draw counted per key, a `particles` column, and the number
  outside the copy.
- 5406's `melee_sum.py` (particles = `row.n`) and `swing_frames.py` (a swing's first position from a draw with copied
  segments).
`overlap_5420.py` already counted by indices (`BYIDX`) and is unchanged. `render/evidence/0042/5385/stock51.py` (a
sample printer of one sweep start, one strip at a time) is not changed `[I: it has no range test and would raise on a
flagged draw; sweeps hold none, 5.29]`.

**Draws without the flag are read exactly as before** `[C, 2026-12-12]`: on a synthetic job with complete strip draws
only, every mode of main's readers and of the fixed ones prints the same lines (`strips_5405.py swings`, `geom`, `rest`,
`dumpstrips.py fields`, `melee_sum.py`); `tapstrips.py` adds only its `| particles N` column. The per-frame diff of
`count_5421.py` (below) checks it on recorded taps: in every frame, the fixed count minus the draws outside the copy
equals main's count, and the fixed count equals the index count.

**Self-test** `[C]`: `render/evidence/0042/5421/selftest_5421.py WORKTREE` writes a synthetic tap (two frames, material
45: two complete strips, one flagged strip with 2 of its 4 segments copied, one flagged strip with none copied; by the
indices 4 draws, 17 particles) and runs every reader. On main's readers (`git archive origin/main` of the reader folders,
2026-12-12) it fails: `strips_5405.tap_strips`, `dumpstrips.tap_strips`, `tapstrips.py` and `melee_sum.py` count 2 draws,
8 particles; on the branch all pass with 4 and 17 (`render/evidence/0042/5421/selftest_on_main.txt`,
`selftest_on_branch.txt`).

**5405's job a is gone** `[C, 2026-12-12 03:0x EST]`: its tap (`tap4794.ptz` of 20261210-014922-cc7f), which 5.27-5.29
read from C:/c5-64bit-work/0042/w309/jobs/a, was removed with the w309 work folder in lead-0042's disk clean-up of
2026-12-11 (it was not moved to D:); the oldpc testbed still lists the job (done) but its out/ no longer holds the .ptz
(`tb.py fetch --include "*.ptz"` returns the logs, marks and capture frames only, 1,146 files). 5406's stage-B job
(C:/c5-64bit-work/0042/w310/jobs/b) is gone the same way. The only tap files left on the workstation's disks are W291's
A1 (`D:/c5-64bit-evidence/0042/w291/jobs/a1/out/tap4794.ptz`, 2026-12-08, stage A, fights cannon, artillery, kill,
mounted, gunmelee, tankkill; no melee) and W295's b6 (`D:/c5-64bit-evidence/0042/w295/jobs/b6/out/`). So the acceptance
"re-reading 5405 job a gives 213 draws, 1,030 particles" could not be run on the old record; the MC chose a re-record
(#41357; MC-B's grant #41358; builds on MC #41365, MC-B #41366).

**The re-record of job a** `[L, oldpc tb1-55 (VP 5.5, EXE 4390913), MC-B TB_GRANT #41358, job 20261212-032447-035f,
03:24-03:31 EST, rc 0 ("fights exit 0, autosaves equal"); 5405's own command: render/evidence/0042/5375/job_4794.py
--arm4794 a --arm product --instance tb1-55 --save REL55-TINY_0008 --fights kill,melee --extras QuickCombatAnimations=0
--uncapped --crop-max 1500x880; builds as 5405's (two plain GAPs on desk 0136, #41368-#41371, C:/c5-64bit-work/0042/w336/b):
TEST server VP64Server.exe aa090874... (`build_server.py --unlocked --offline` at the 5.5 pin b2690b0e1, a git copy of
C:/c5-64bit-work/5277/src-b2690b0e, deps F:/c5-64bit-work/keep/pin-b2690b0e1-release-pgo; repo d670e4fc6, which differs
from main only in the readers), x64 DLL 4822a2b2... (the pin's, = job a's), proxy DLL b00eda2c..., shell_composite.dll
bb5570cf...; the tap, marks, server.cfg and queue record kept at
D:/c5-64bit-evidence/0042/5421/job-a-20261212-032447-035f with SHA256.txt (tap 834135ea..., 44,203,153 B)]`.
The gate `[C, 2026-12-12 03:4x EST, count_5421.py on main's readers and on the branch's, through quietlock.py run;
records render/evidence/0042/5421/a2/]`:

| Melee, sword strips (material 45) | Strip draws | Particles | Frames |
|---|---|---|---|
| By the indices (tapidx) | 214, of them 83 flagged VPPTAP_F_VTX_OUTSIDE (16 with no copied segment) | 1,025 | 67 |
| Main's readers (strips_5405, dumpstrips, tapstrips) | 131 | 623 | 66 |
| The branch's readers | 214 | 1,025 | 67 |

- 0 dropped: every reader equals the index count; the per-frame diff is OK in every frame (the branch's count minus the
  draws outside the copy equals main's count). Kill: 26 draws, 126 particles, none flagged, the same in both.
- Against 5.29's counts of the old record (213 draws, 75 flagged, 1,030 particles, 71 frames): one draw more, 5 particles
  fewer, 4 frames fewer. A new live run of the same fights, not the same frames: the swings start a frame earlier or later
  and the uncapped frame rate differs, so an instance's draw count moves by about one `[I]`. The shape is the same: up to 7
  draws a frame (frames by draws: 1: 23, 2: 15, 4: 7, 5: 5, 6: 11, 7: 6), and flagged draws only in frames with two or more
  (by draws in the frame, flagged of all: 1: 0 of 23, 2: 3 of 30, 4: 10 of 28, 5: 11 of 25, 6: 35 of 66, 7: 24 of 42),
  as 5.29 found.
- The glow of stage A's melee on this record (`strips_5405.py glow` without `--dump`, stage A alone, a 5421 option):
  the branch's reader, arc 56 frames, median 13.5, share above 5 0.68; tail 41 frames, median 2.7, 0.41. Main's reader
  (complete draws only) on the same record: arc 56 frames, 15.5, 0.71; tail 32 frames, -1.4, 0.28
  (render/evidence/0042/5421/a2/glow-melee.txt).

**On W291's A1** `[C, 2026-12-12 03:1x-03:2x EST; count_5421.py on main's readers and on the branch's, read in place from
D:, through quietlock.py run]`: the kill holds 40 sword strip draws, 193 particles over 35 frames in every reader on
both trees, the per-frame diff OK (mounted and gunmelee: no material-45 strip draw). A survey of every strip draw of
both remaining taps (A1: 23,135 frames; b6: 23,669) finds no record flagged VPPTAP_F_VTX_OUTSIDE (the frame headers'
`vtxOutside` sum 0 in both) and none outside by the reader's own test: these records exercise only the unchanged path
(the re-record above exercises the flagged one). Records: `render/evidence/0042/5421/a1/`.

**What 5405's and 5406's conclusions become** `[C: 5.29's index counts of the old record and this re-record's; I where
marked]`: with the fixed readers stage A's melee is 213 sword strip draws, 1,030 particles, up to 7 a frame on the old
record (5.29) and 214, 1,025, up to 7 on the re-record. 5405 (5.27): "melee: stage A 138 sword strips, stage B 310"
becomes about 213 against 310; the conclusion that 5405's stage B sword outlived stage A's (births to about 0.2 s against
about 0.1 s) stands, since it rests on the kill, which has no flagged draw (26 draws whole in every reading, the
re-record too). 5.27's melee glow table: its stage A arc column (59 frames, median 11.3, share 0.66) was measured with
masks of the complete draws only; on the re-record the full masks give arc 56 frames, median 13.5, share 0.68 (main's
reader on the same record: 15.5, 0.71), so stage A's arc still glows at least as much as stage B's (50 frames, 9.9,
0.66): "depth does not hide the server's strip" stands. The stage B columns cannot be re-read (job b is gone; the server
dump has no flagged draws anyway). 5406 (5.28): "strip draws 210 against stage A's 138, frames 68 against 70, up to 7 a
frame against 3, particles 1,013 against 673" becomes 210 against 213 (214 on the re-record), 68 against 71 (67), 7
against 7, 1,013 against 1,030 (1,025): the "more strips at once" that 5.28 left open was the readers' (closed by 5.29),
and after 5406's fix the melee matches stage A within one draw a start. Its kill comparison (swing 1, 14 strips against
13) is unchanged. No conclusion of 5405 or 5406 turns over; only their melee stage A counts change.

**Commands** (workstation; seconds to about a minute per fight of a 250 MB tap; `strips_5405.py glow . --tap <A out>
--fight melee` without `--dump` measures stage A alone):
`python -I render/evidence/0042/5421/selftest_5421.py <tree>` (exit 1 when a reader fails);
`python -I render/evidence/0042/5421/count_5421.py count <tree> <job out> --fight melee --json <file> [--readers DIR]
[--b-out <B out>]`, once with main's tree (`git archive -o <tar> origin/main render/evidence/0042/5385
render/evidence/0042/5405 render/evidence/0042/5406 proxy/evidence/0042/4788`, extracted to scratch) and once with the
branch, then `count_5421.py diff <main json> <branch json>` (exit 1 when a frame differs).

**Trace (MC, 2026-12-12):** the build trees C:/c5-64bit-work/0042/w336/b and the job folder w336/jobs/a named above were removed after 5421's merge, as allowed. The record a reader needs is at D:/c5-64bit-evidence/0042/5421/job-a-20261212-032447-035f (with its SHA256.txt); the builds are reproducible from the 5.5 pin b2690b0e1 by runbook 1.2.

## 6. Route S's hit effects start under the ground: the artillery and cannon impacts' hard edges (ticket 5358, impl-5358, account B, branch `task-5358-impact-hard-edges`, 2026-12-07)

The symptom (4790's second live look, 5.13.1 on `task-4790-particle-drawing`; draft
`render/evidence/0042/4790/followup-draft.txt` (A)) `[L, by eye, DIAGNOSTIC frames outside git]`: on the artillery's hit
at the barbarian Warrior in route S, glows with a straight horizontal bottom edge, an orange strip and a smoke block cut
at the bottom, in product job 20261207-175348-e884 (the server drew no particle) and 20261207-184621-7af6 (it drew); the
stock control 20261207-180202-71b5 shows its flash cut by the ground only in frame 246. Zoomed (4 x, frames 212-218 of
7af6's `cap/artillery`, 800 x 550): the brightest part of each glow lies ON the cut line, i.e. the effect's centre is at
or below the ground; stock's flash lies mostly above it.

Traced offline (2026-12-07 19:40-19:55 EST; no run, no read of the EXE):

1. **No projectile flies in these fights** `[L, both product jobs' server.log]`: the last `units trigger 1s` line has
   `planned=0` in e884 and in 7af6 (3.7's counter of flights planned by the server). Neither the cannon's nor the
   artillery's trigger file has a Transfer row (`fx_triggers_artillery.ftsxml`: 4 Action, 15 Effect, 65 Sound triggers,
   0 Transfer `[C, 4786's extract F:/c5-64bit-work/0042/w7/extract/UnitModels, counted 2026-12-07]`; the cannon's: 2.4
   `[C]`), so no `ProjectileSet` flight, no `HitStart` and no `ProjectileEnd` child exist here. **Stock flies no
   projectile for them either**: the EXE's launcher runs only at a Transfer trigger (1.1); their hit is Action-timed
   with the `HitEffect` at the target (2.4's cannon `[C]`; the artillery the same by its file `[C]`, where stock starts
   that HitEffect `[I]`, 1.5 item 3). So route S's `planned=0` is not a gap. *(So the first candidate of this
   ticket, the flight-ended `HitStart` started at the flight's last frame, tilted along the landing tangent
   (`projectile.cpp`, `pathFrame`), is not this symptom; that tilt is real for unit projectiles that do fly, and where
   the EXE starts a weapon's `HitEffect` is still 1.5 item 3's open item. Two read-only Ghidra calls for it were refused
   by the permission classifier on 2026-12-07 without a desk GO; not retried, not needed for this route.)*
2. **The impact is the weapon's `HitEffect`, a one-shot** `[C, the install's art defines, read at run time, names
   only]`: `ART_DEF_VEFFECT_ARTILLERY_IMPACT_$(TERRAIN)` (7 rows of `Civ5ArtDefines_UnitMembers.xml`) and
   `ART_DEF_VEFFECT_CANNON_IMPACT_$(TERRAIN)` (7 rows). Each `..._IMPACT_DIRT` (and CITY, SNOW, SAND) is **two particle
   effects and one SoundEffect, no model** (`civ5artdefines_viseffects.xml` of `EffectData.fpk`), with the definition's
   Transform translation (0, 0, 5) and rotation x = 90. **Correction** to 5.13.1 on `task-4790-particle-drawing` (W287,
   "mixed VisEffects (models and 15 to 17 emitters)"): they have no model. So 4790's divert counts them nowhere: not
   particle-only (they have a sound, D211) and not "mixed" (`particleOnlyEffects` lists as mixed only a VisEffect with
   particles AND models); "mixed stage A 0" says nothing about them.
3. **The route** `[C, code on main 2e6c03fcc; L for the counts]`: the core's `CombatHit` (no flight) goes
   `planHitEffect`'s `OneShot` route (`render/src/effects/effect_routes.cpp`) -> `EffectRoutes::applyHit`
   (`server/src/effects/srv_effect_routes.cpp`) -> the emitter's one-shot EffectStart at the hit's position, identity
   orientation, the striking member's scale -> the shell's effect player -> the EXE's 0x28 one-shot -> the EXE's own
   Fork draws (stage A), depth test LESS_EQUAL without write (5.1) against the scene's D24S8, into which the composite
   has written the server's depth (`shell/composite/shell_composite.ini` `depth_write=1`). Counts of e884: effect starts
   `es=57` in the stream, 50 diverted (particle-only), and the effect player `posted one-shot 7` (vpproxy.log): the 7
   that went on are these hits `[I for which 7]`.
4. **The cause** `[C, code]`: `applyHit` starts the one-shot at `CombatHit::pos` as it is, and the core fills only x and
   y for a figure on the ground (`render/src/unitanim/combat.cpp`, the hit's position block after "4777: what it shows
   and sounds": z only for a flying figure that is away; the struct's default z is 0). So **every OneShot hit effect on a
   ground target in route S starts at world z = 0**, while flat land lies at about z 12 (water level 10.117;
   `terrain-surface.md`, flat land 12.02 there). With the record scale about 0.1 the definition's +5 lifts it by about
   0.5. The impact's emitters are then some 11 units under the server's terrain: the terrain depth cuts their
   camera-facing quads along the ground line, which is a straight, nearly horizontal line on the screen, through their
   bright centres. Stock puts the landing on the terrain height (0x530A10) plus the target member's `TargetHeight`
   (1.1 item 4) `[C, 1.1]`; in the install only one member writes `fTargetHeight` (12.0), all others take 0.
   `[I: that stock starts the HitEffect at that landing point, 1.5 item 3; the flight-ended HitStart of route S
   already does, through FightGeometry's planner.]`
5. **Not the depth** `[I]`: the ground cut itself is right (stock shows one at its own ground line); what is wrong is
   the height the effect starts at. The depth the Fork draws test against was therefore not captured.

### 6.1 The fix as built (PLAN #35551, accepted by lead-0042 #35552; commit f2c991f4f) `[C, code]`

D228: server only, no EXE code write. Files: `server/src/effects/` only, none of 4790's.
- **`FigurePositions::hitHeight(player, unit, figure, x, y, z)`** (`srv_trigger_emitter.h`, additive virtual; the base
  answers false): the height a hit lands at, aimed at the target.
- **`FightGeometry::hitHeight`** (`srv_fight_geometry.{h,cpp}`): `ground(x, y)` (the height field, the water level as
  floor: an embarked target's hit lands on the water surface, never the seabed) plus the `TargetHeight` of the target
  figure's member (`ArtDefine_UnitMemberCombats`; figure 0 when the hit names none; 0 for a NULL column and for a
  target without art or member, a city included `[I: what stock adds for a city's landing is not read; 1.1 item 4 names
  only a figure's TargetHeight]`). False without a height grid, for a non-finite point, and for a target whose member's
  domain is `Air` (the core's z, the altitude of a flying target, stands). Counters `hitHeights`, `hitHeightRow`,
  `hitHeightAir`, `hitHeightNoGrid` (`GeometryCounters`).
- **`EffectRoutes::applyHit`** (`srv_effect_routes.{h,cpp}`): for a `OneShot` hit, with **`RouteParams::hitOnGround`**
  (default true), the landing point's z = `hitHeight` when the positions answer, else the core's z (counted
  `hitHeightKept`; `hitOnGround` counts the moved ones). The hit's sound (a city-script sound of a one-shot) takes the
  same point. The x, y, the identity orientation and the scale are unchanged; a city volley and a flight's `HitStart`
  are untouched (the flight's landing already lies on `FightGeometry`'s ground through the planner). False: the rule
  before 5358.
- **No host key** (lead-0042 #35552): the change restores stock's placement, so a key would only be a TEST ONLY switch,
  and the keys live in 4790's files (`srv_render_host.cpp`, `srv_units_scene.*`). The switch is the `RouteParams` field
  (the tests use it).
- **The server.log counter: `hh=A/B`** (ticket 5364, impl-5364, 2026-12-08; corrected in place, it read "No server.log
  counter yet ... a two-line follow-up once 4790 has merged (lead-0042 #35564)") `[C, code]`: `trigLine` in
  `srv_units_scene.cpp` (the lines `units trigger 1s` and `units trigger totals`) ends with ` hh=A/B`, A =
  `RouteCounters::hitOnGround`, B = `hitHeightKept`, while the effect routes are open (`routes=1`; absent with
  `routes=0`). It counts **applied** one-shot hits, not planned ones: `hitOneShot` is counted when `EffectRoutes::hits`
  plans the hit, A and B in `applyHit`, which returns earlier for a hit of no running fight (`hitNoFight`), and an
  ended fight's pending hits are dropped; so A + B <= `hitOneShot` always (lead-0042 #35823). The line buffer grew from
  640 to 768 bytes. Test: `trig_line_hit_heights` in `server/tests/units/test_scene_units.cpp` (melee warriors whose
  weapon names `ART_DEF_VEFFECT_ARTILLERY_IMPACT_$(TERRAIN)`, routes open, the test grid) `[C: GAP #35862, 2026-12-08
  00:58-01:08, workstation, `server/evidence/0042/5364/allb5364.sh`, `acceptance_5364.txt` there]`: main's trigLine
  (47f9817b0) FAILS only at the line check (hits 7, one-shot 7, no-fight 0, on ground 7, kept 0); the branch prints
  `... pp=0/0/0/0 yaw=0/0 hh=7/0` on both lines and passes, routes closed: no `hh=`; all 188 unit scene cases and the 16
  units extras cases pass; under ASan the new case and `fight_owner_zero_log` pass (0 reports, peak 979 MB).

Tests (`server/tests/effects/test_effect_routes.cpp`, built by `run_effect_routes_test.py`, which now also compiles
`srv_fight_geometry.cpp`): `testHitOnGround` (a stub `Pos::hitHeight`: three one-shots at (50 | 51 | 52, 60, 0): ground
12 -> z 12, the TargetHeight-3 figure -> 15, the `Air` unit with the core's z 90 -> 90; the switch off -> 0, 0, 90; no
height known -> 0, 0, 90, counted kept) and `testGeometryHitHeight` (the real `FightGeometry` on an 8 x 8 grid: land
12.0, seabed 2.0 under water 10.117, members with TargetHeight 3 / NULL / an `Air` one: land 12, + 3, no figure ->
figure 0, water 10.117, a city 12, a unit without art -> the ground, the aircraft and a NaN point refused, no grid
refused). Runs: 6.2.

### 6.2 Runs (workstation, GAP #35606, 2026-12-07 20:53 on) `[C: these runs]`

`server/evidence/0042/5358/allb5358.sh` from a copy, branch head 186c5b4e7, every step through `quietlock.py run`
(below normal), trees in `C:/c5-64bit-work/5358/b`, summary `C:/c5-64bit-work/5358/allb/summary.txt` (outside git):
- rl: `render/build.py` Release (73 s) and `--asan --target c5render` (45 s): OK.
- **ff (failing-first)**: a git-archive copy of the branch with main 2e6c03fcc's `srv_effect_routes.cpp` put back
  (applyHit before 5358, the branch's header, geometry and test): `run_effect_routes_test.py` **FAILED, 466 passed, 5
  failed**: the product case's `za == 12` and `zb == 15` (printed `z 0.000 0.000 90.000`: both ground hits at z 0,
  the flyer's 90 kept) and the counter check in all three cases; `testGeometryHitHeight` passed (the branch's
  geometry). The same copy with `--asan` failed the same 5 checks (its canary step also failed, exit 2: the copy
  lacked `shell/tools/memcap.py`; not needed for the failing case).
- rt: the branch's `run_effect_routes_test.py` **471 passed, 0 failed**, the injected negative exit 1 (PASS); with
  `--asan` (MSVC `/fsanitize=address` against the ASan c5render) 471 / 0, canary caught (heap-buffer-overflow), 0
  reports; `run_trigger_emitter_test.py` OK (0 failing); `run_walk_effects_test.py` OK (0 failing).
- u6 (21:04-21:16): `test_scene_units` **183 of 183** (the trigger stream with `FightGeometry` and the new default),
  units extras 14 of 14, scene bundle tests built, `sceneshot --smoke` OK, `trigger_scene` built; `test_unitfeed.py`
  **25 passed** with the 0327 database (`F:/c5-64bit-work/0327/db/Civ5DebugDatabase.db`, sha256 27fc81c6..., copied;
  the file the test's docstring names). With the Release-5.5 test database (d27ffe6b...) 4 of 25 failed
  (`test_good_replay`: the fixture's unit type `UNIT_WARRIOR` read as an `UNIT_AZTEC_...` row; `test_special_fights`,
  `test_nuke_long_frames` x 2): the fixtures are bound to 0327's database, not a fault of the change `[C: the same
  build passes on 0327's]`.
- srv (21:19-21:21): `server/build_server.py --src <a copy of the lock's fork source b2690b0e1, src_fingerprint
  matches> --deps F:/c5-64bit-work/keep/pin-b2690b0e1-release-pgo --config release`: OK in 105 s, VP64Server.exe
  6644c437..., proxy DLL b34a7d89...; `shell/build.cmd` OK (shell_composite.dll 1dc9e564..., main's code); dupcap built.
  Without `--src` the build refuses: the default fork clone's HEAD (e9d0c4837) is not the lock's commit.

### 6.3 The product look (oldpc tb1-55, 2026-12-07 21:52-21:58 EST) `[L]`

MC grant #35624 (after W288's 4790 rerun). Job **20261207-215220-0bed** (`server/evidence/0042/5358/look_5358.py --arm
product`, the testbed's tb1-55: VP 5.5 copy, EXE build 4390913, save REL55-TINY_0008, the cannon and the artillery on
a barbarian Warrior two plots away, ServerCombat = 1, QuickCombatAnimations = 0, uncapped, crop 1500 x 880), exit 0,
"fights exit 0, autosaves equal", restore by hash OK, `provision_verify_rc` 0, no VP64 report, no box. Layout: this
branch's VP64Server.exe (server.log: `build: repo 003a09446 ... dll_pin b2690b0e1 ... sha256 6644c437...`), the pin's
x64 DLL, main's proxy DLL and composite. Main has no 4790, so every particle effect is the EXE's (stage A).
- **Lines** (real, from the fetched logs): server.log `units trigger 1s: fights=2 ss=268 es=57 em=249 est=12 oe=212
  ... routes=1 planned=0 ...` (no flight, as in 4790's jobs); vpproxy.log `effect player: records 808 (starts 57, ...),
  posted one-shot 45, lasting 261 (moves 249), stop 12, post failed 0; ... unknown name 0, unknown handle 0`. One LOUD
  line, the known 0789 models store line at 60.1 s (before the fights). No server.log counter says how many hits were
  moved (6.1: `trigLine` is 4790's file).
- **The look** (DIAGNOSTIC pictures in the Visual Checks feed, issue 5358: vc-20261207-220230-oldpc-4b37 / -9f3d,
  vc-20261207-220231-oldpc-8adc; frames in `C:/c5-64bit-work/5358/look/j1`, outside git), against W287's stock job
  **20261207-195723-f1ba** (same save, cases and crop) and W287's route S job before 5358, **20261207-200527-f745**,
  frames aligned by the time since the order (`capture.json`: the order's t0, the recording's start, dupcap's mean
  interval):
  - **artillery**: with 5358 the two impacts show a white-yellow flash, a debris ring, then fire and a smoke column, all
    above the ground, as stock's (stock f1ba +3.25 s: one flash, fire and smoke among the figures). Zoomed 2 x over
    frames 216-250: **no straight horizontal or vertical edge** through the glow, the fire or the smoke. Before 5358
    (f745) the same impacts showed only smoke and fire stubs cut at the ground, no flash.
  - **cannon**: small bursts above the figures with 5358, no hard edge; their timing (about +3.5 s) differs from stock's
    (about +4.0 s), which is route S's fight clock, not this ticket.
  - The impacts stand where the core's victims stand, not where stock's do (route S's own hit positions; not 5358's).
- So acceptance (3) holds for these frames `[L, by eye]`. Not measured: a pixel difference against stock (the hit
  positions and times differ by design); a hit on water or a city live (offline only, 6.1).

Open: the product vs stock look at the same frames (the ticket's acceptance (3)); whether other OneShot hits (gunpowder
bullet hits, melee hit sparks) looked buried too (they share the route: `[I]` yes).

## 7. Stage B against stage A, class by class (ticket 4794, W291, account B, branch `task-4794-effect-checks`, 2026-12-08)

The gate of the Architect's note 2.5 for every effect class the server draws under `render_particles` (4790, TEST ONLY):
per emitter, on identical trigger records in the same scene, particle count over time, bounding box, mean colour and
coverage, within the spread that two EXE runs of the same emitter show against each other. A class moves to the server
only when it passes; stage A stays its fallback. PLAN #35846, accepted by lead-0042 #35847 (with #35855). Marks: `[C]`
counted by the named script, `[L]` measured live (job named), `[I]` a choice or a reading. Nothing of the game's files is
in git (D83): the scripts read the install at run time; per-name tables stay in `C:/c5-64bit-work/0042/w291` (outside
git); effect names appear here only as earlier sections name them.

### 7.1 The classes `[C, render/evidence/0042/4794/classes_4794.py, 2026-12-08 00:3x EST, 2 s]`

Inputs: the 666 unit trigger files (`*.ftsxml`) of 4786's extract (`F:/c5-64bit-work/0042/w7/extract`) and the
workstation's render_game_dir install through census.py's library (4788 a0). They name **404 VisEffects in force**
(`$(VAR)` names expanded to the names in force); **319 are particle-only** (particles, no model, no child, no sound:
what 4790's divert takes; the install has 358), with **1,239 emitter blocks in 80 draw classes** (set 45 / 49 x start
burst / steady / persistent x facing camera / velocity streak / ground / emitter / upright / lock x builder x blend).
Largest: 49 / burst / camera / corner quad / blend 0 (135 blocks), 45 / burst / camera / corner / 0 (122), 49 / steady /
camera / axis / 0 (66), 45 / burst / streak (62 + 57 + 37 over three blends). By the trigger files that name them: 201
effects are named by one file, 13 by 20 or more (the melee hits BLUNT_HIT_MD / _SM by 50 and 43).
- **Wait on 5359**: 23 of the 319 effects have an emitter with a strip (+0x1F9 = 2, or bit 0x40000000), triangle (3)
  or kind-4 builder, or bit 0x80000 (face the emitter), which 4790 counts and does not draw (the wake trails, the sword
  trail, the jet wingtip trail, a plane's death trail among them).
- **Wait on 5361**: every trigger effect is placed at its bone with the bone's turn, and 292 of the 319 have an emitter
  that moves its particles or spreads them by a shape other than a point (`[I]`: a quarter turn can show). W290's PLAN
  (#35758 on 5361) places the quarter turn in the server's particle route (the effect-local emission frame,
  render/src/effects/), not in the records, so stage A is right and stage B will show it: the stage B jobs run after
  5361's merge (lead-0042 #35847). *(My PLAN's premise "both arms get the same wrong records" was wrong.)*

### 7.2 The measures and the pass rule `[I: the design; accepted #35847]`

An emitter's run is a series, one row per frame, aligned on that emitter's first frame with a particle (one rule on both
sides; its jitter is inside the A-A spread): **n(t)** the quads (one quad is one particle, 5.1); **bounds(t)** the
particle centres' minimum and maximum per world axis, relative to the instance's start point; **colour(t)** the mean
over the quads of COLOR0 x COLOR1 / 255 (rgba; the vertex program multiplies them, 5.14.2 item 4); and from the frames
**coverage(t)**, the share of the instance's screen box whose pixels differ from the control arm's frame at the same time
by more than 12 in a channel, with those pixels' mean RGB. Distances (`render/evidence/0042/4794/an_4794.py`, 5265's
relative L1 form, symmetric): count = mean |n_a - n_b| / max(1, mean n_b over its drawn frames); bbox = mean over the six
bounds of |a - b| / max(1, b's mean extent); colour = mean over rgba of mean |a - b| / max(16, b's mean). **Pass of an
emitter**: for each measure the median of its B-A distances is at most the largest A-A distance (floor 0.03, 5.11.3's).
A class passes when every tested emitter of it passes, then by eye; a class whose A-A band is too wide to judge is
"not judged", never "pass" (lead-0042 #35847). Runs: 3 stage A, 2 stage B (6 B-A pairs, 3 A-A pairs).

### 7.3 The arms and the control `[C: code; I: the choice, accepted #35855]`

All arms are route S product jobs (look_4790.py's fights on oldpc tb1-55, EXE 4390913) with the particle tap on
(`particle_tap=1`, TEST ONLY, 4788), read through the whole fight series by `render/evidence/0042/4794/job_4794.py`:
- **A**: `render_particles` 0: the server's records start the EXE's own Fork particles through the shell's effect
  player; the tap gives their quads.
- **B**: `render_particles=1`: the divert takes the particle-only VisEffects and the server draws them; the server writes
  the TEST ONLY stats file below.
- **Control**: the B arm with `VP64_TEST_PARTICLE_NODRAW=1`: the records, the set and the stats run, nothing is drawn, so
  the diverted effects are absent from the frames while the figures and every effect the EXE still draws (sounds' and
  models' VisEffects) are as in A and B. It is the frames' background for coverage. Chosen over `Particle` in
  `[DisableSystems]` because the effect player would then post into a disabled system (a crash risk not ruled out
  offline); it does not depend on 5361's fix (nothing drawn), so it runs with the A jobs.
- **The server's stats** (`server/src/effects/srv_particle_scene.{h,cpp}`, TEST ONLY, only in 4790's scene, which
  `render_particles=1` makes (since 5424 by the constructor's `testSwitches`, next bullet), and where
  `VP64_TEST_PARTICLE_STATS` names a file; unset, the constructor's environment read is the only difference): tab-separated lines `I` (an instance's start: steady-clock seconds, handle, effect, start point, record
  scale, emitters), `E` (per emitter: index, set, +0x21C, +0x1F9, +0x178, frame-0 texture, .psb, block name, live), `F`
  (a drawn frame's time), `S` (per emitter with particles: quads, the centres' bounds, the mean of keys x tint x 255);
  at most 200,000 lines, then one LOUD trace line. MSVC's steady clock counts the QPC, so its seconds are comparable
  with the job's raw QPC marks `[I]`. Case: `particles_instance_line` runs `CaseParticlesStats4794` (unset: no file,
  no line; set: the lines, drawing equal to the unset run; a cap of 6; NODRAW: the same S lines, nothing drawn).
- **Only 4790's scene reads the two switches** (ticket 5424, W314, 2026-12-10, branch `task-5424-extras-scene-flag2`)
  `[C: code, and the GAP below]`. Since 4989 the trigger stream can hold a second `SrvParticleScene` (`xscene_`, the unit
  extras' smoke, also with `render_particles=0`), and until 5424 every scene read both variables. Now the constructor takes
  `testSwitches` (default false: it reads no environment variable), and `TriggerStream::open` passes true for `pscene_` only.
  - Tests: two source checks in `server/tests/effects/test_particles_key.py`, and `CaseExtrasSwitches5424`
    (`server/tests/units/test_scene_units_smoke.inc`, run by the case `extras_smoke`): one smoking unit, 60 frames, with
    both variables unset, both set at `render_particles` 0, and both set at 1 beside one effect in 4790's scene.
  - Failing first (7c0930852, the case without the fix), `extras_smoke` exit 1: unset, the smoke has 180 draws and 7,522
    quads; both set at key 0, the extras' scene opens the file (246 lines) and draws 0; at key 1 both scenes write one
    file, which ends with 249 lines of the 246 + 139 written.
  - With the fix (7c3e80693): the smoke has 180 draws and 7,522 quads in all three runs and no file at key 0; at key 1
    4790's scene still honours both (139 lines, all its own; 0 draws). `test_scene_units` 190 of 190, among them 4794's
    unchanged `particles_instance_line`; the divert, key and product-switches tests pass; the six `extras_smoke*` and
    `particles_*` cases pass under ASan with 0 reports (no canary was run with that build).
  - GAP 5424 (MC GO #38752, workstation, 2026-12-10 13:53-14:30 EST): `WT=<worktree> CASE=7c0930852 bash
    server/evidence/0042/5424/gap5424.sh`; results in `server/evidence/0042/5424/results.txt`. Not run live.
  - **Known limit, left as it is** `[C: code]`: 5385's strip switches (5.26) are read by the renderer, not by the scene, so
    the extras' renderer still reads `VP64_TEST_STRIP_DUMP` (which takes its path from `VP64_TEST_PARTICLE_STATS`) and
    `VP64_TEST_STRIP_DEPTH_OFF`. Without those two variables nothing happens there.

### 7.4 G1: the EXE's own spread, from 4788 a3's sweep `[C, 2026-12-08 02:27-02:28 EST, workstation, GAP 4794 #35914]`

`an_4794.py sweep-spread` over the 472 `.ptz` files of J1-J3 (5.10; every cover-set VisEffect twice at scale 1.0 over
open sea, oldpc, EXE 4390913; pairs only inside one launch, r1 with r2 and the two `_ag` repeats; 53 s): **222 orders,
860 pairs of near groups** (a group = sweep_rec's key: one emitter, or several sharing a draw). Distances of the two
EXE runs of one group, quartiles (q10, q25, median, q75, q90) and how many fall under the 0.03 floor:

| Measure | q10 | q25 | median | q75 | q90 | under 0.03 |
|---|---|---|---|---|---|---|
| count | 0.000 | 0.004 | 0.014 | 0.045 | 0.110 | 577 of 860 |
| bbox | 0.002 | 0.053 | 0.172 | 0.409 | 1.018 | 161 |
| colour | 0.001 | 0.010 | 0.029 | 0.072 | 0.137 | 442 |

By group size (the smaller run's peak quads per frame) `[C, the same file]`: bbox median / q90 **0.455 / 5.06 for peak <= 2
(194 pairs)**, 0.299 / 0.75 for 3-10 (319), **0.088 / 0.22 above 10 (347)**; count and colour stay below 0.17 / 0.18
at q90 in every size, set and blend class (one exception: blend ONE / INV_SRC_ALPHA, 15 pairs, count and colour median
0.16-0.17). Set 45 and 49 differ little (bbox median 0.177 / 0.158). Reading `[I]`: count and colour give narrow, usable
bands; the bounds of a group of one or two particles move with every random draw (the extent it is divided by is about
one unit), so **bbox is "not judged" for emitters whose peak is 2 quads or less**, and any class whose A-A bbox band
from the live runs exceeds 0.5 is "not judged" on bbox (lead-0042 #35847: never "pass"). Three stage A runs are kept:
the narrow measures need no more, and more runs do not narrow the small groups' bounds. The per-pair file
(`C:/c5-64bit-work/0042/w291/g1/spread.jsonl`, orders and keys only) stays outside git with the records it reads.

### 7.5 Results of the live jobs

**G2, the stats code** `[C, GAP 4794 2026-12-08 02:33-02:45 EST, branch @41321b4a9]`: on a stub (the stats file never
opened) `test_scene_units particles_instance_line` FAILS (`on.on && on.existed`); on the fix it passes: CANNON_SMOKE, 45
frames, 139 lines (1 header, 1 I, 4 E, 36 F, 97 S, S quads 1,711 = the drawn quads), draws and quads equal with the stats
off, the 6-line cap gives 6 lines and one LOUD line, NODRAW gives draws 0 with the same 97 S lines. test_scene_units 187
of 187, test_particles_key, run_particle_divert_test OK; ASan clean on the four particles cases.

**The jobs** `[L, oldpc tb1-55, EXE 4390913, REL55-TINY_0008, 2026-12-08 02:54-03:41 EST, GO #35939]`: control c16b,
stage A 59b0 / 5bbd / 4464 (job ids `20261208-...`), six fights each (cannon, artillery, kill, mounted, gunmelee,
tankkill), about 10.5 min a job, every one "fights exit 0, autosaves equal", tap error none (22,469-23,135 frames; the
reader missed about 6 % of frames, which only thins the series), one LOUD line each (the known store line). Control:
`particle stats (4794): writing ...`, `VP64_TEST_PARTICLE_NODRAW=1: the set runs, nothing is drawn`, counters
`diverted 129 ... draws 0, quads 0, draw failed 0`. Fetch about 590 MB a job (frames in scratch only).

**Two corrections to 7.2's method, found on these runs** `[L]`:
1. *Timing.* The same fight starts its effects up to **0.6 s** apart between runs (cannon: A1 -0.63 s, A2 -0.17 s
   against the control; A1-to-A2 +0.47 s, so the shifts add up within 0.07 s). 7.2's per-run windows of 0.3 s missed
   effects. Each run is now shifted per case against the control: the shift is where small grey copies of the frames
   differ least over the 7 s after the order. The units move on the server's clock in every arm, so the frames line them
   up. The keyed quads cannot do this: they are the quantity that differs between A and B (a correlation tried first
   gave -1.8 s, r 0.32, for the cannon).
2. *Units.* Waves of one draw key overlap in time and place: a mounted unit's dust trail starts a new instance every
   0.5 s. A per-wave unit took the next wave's draws on the A side only (count distances of 4-10). A unit is now
   **(fight, draw key) over the whole fight**. The A side's draws are taken within 45 units of the start points *and of
   the server's particle centres along the path* (thinned to one per 15-unit cell). The B side is the B run's stats
   PLUS its own tap's draws of the same keys, because EXE draws the server does not take (a model effect's particles)
   share keys and places. Both sides then hold the same draws, whoever draws them.

**Preview before 5361: the A runs against the control's stats** `[L, an_4794.py fights --b control, 2026-12-08 03:49-03:53
EST (prev4's file times); 42 units, 18 classes; per-unit pass needs both count and colour judged]`. *(Time corrected
2026-12-08 by W293: it said "04:1x EST", which is after W291's hand-over at 03:54.)* The control's stats are the server's
particles as stage B would draw them before 5361's fix. This preview is **not** the verdict: one B "run" only, no
coverage, and 5361 changes the emission frame. Every class fails at least one unit, mostly by small margins. The clear
cases:
- **Steady trails on moving units** (DUST_TRAIL_MD / _SM of the mounted charge, PANZER_DUST_TRAIL / DIRT_TRAIL of the
  tank; class 49 / steady / camera): the server makes **about 0.4x the EXE's quads**. Mounted peak 211 against 546-554
  in all three A runs; the same shape over time; x extent and colour match (count distance 0.96 against an A-A band of
  0.23). The A runs agree within 3 %, so this is the server's emission, not noise. `[I]` A steady emitter's rate on a
  moving instance (distance-driven emission, or the moves the server applies) is the suspect. For 4790 / 5361, not 4794.
- **bbox** misses on the burst classes (artillery's smoke, tank death, gun muzzle flashes; B-A 0.11-1.0 against bands
  0.09-0.32). These are what 5361's quarter turn of the emission frame predicts. Judge them on the stage B runs.
- **colour** of the small additive draws (blend ONE / ONE, 32 x 32 and 256 x 256 BC1/BC3, peaks of 2-12 quads): B-A
  0.37-0.74 against bands 0.25-0.64. These are near-empty series where one quad moves the mean.
The A-A bands per unit came out: count 0.03-0.27, bbox 0.05-1.93, colour 0.03-0.64. Bands are widest for peaks of 2-4
quads, as G1 predicted. The commands: `an_4794.py fights --a A1 A2 A3 --b <B...> --ref <control> --out <dir>`, then
`an_4794.py summary --units <dir>/units.jsonl --classes <classes.jsonl>` (7.1's census). Outputs stay in scratch
(`C:/c5-64bit-work/0042/w291/an/prev4/`).

*(Done in 7.6: the two stage B jobs after 5361's merge. Still to come: 5359's classes; then model effects, frame
measures only, with `render_model_effects=1`.)*

### 7.6 The verdict after 5361: no class passes; stage A stays for every class (W293, 2026-12-08)

**Builds** `[C, GAP 4794 stage B, 2026-12-08 09:18-09:30 EST, workstation, branch @c6f1f6ca8 = main 17d300229 with
5361 merged in]`: c5render Release; the four particles_* cases PASS (the stats case: CANNON_SMOKE, 139 lines, S quads
1,711 = the drawn quads; cap 6 and one LOUD line; NODRAW draws 0); test_scene_units 188 of 188; test_particles_key and
run_particle_divert_test OK; build_server on the pin folder `pin-b2690b0e1-release-pgo`: VP64Server.exe `9d8e1465...`,
proxy `f8858a3d...`, x64 DLL `4822a2b2...` (pin); composite `336d4cc6...` (7.5's, no shell change since).

**The jobs** `[L, oldpc tb1-55, EXE 4390913, REL55-TINY_0008, the six fights as 7.5, arm b, GO #36198]`: B1
`20261208-095129-4037` (09:51-10:03 EST) and B2 `20261208-100317-5896` (10:03-10:13), both exit 0, "fights exit 0,
autosaves equal", six cases, tap error none (23,584 and 22,993 frames). server.log: `units: particles (4790): on, the
server draws the particle-only VisEffects`, `particle stats (4794): writing ...\pstats_4794.tsv`; last counters B1
`diverted 131, moved 412, stopped 12, owner stops 49, ... draws 33714, quads 272457, ... draw failed 0, builder not
drawn 78, ...` (78: the 5359 builders), B2 `diverted 131 ... draws 33405, quads 268953`; one LOUD line each, the known store
line. Stats B1: 12,708 lines (131 I, 408 E, 1,181 F, 10,987 S).

**The analysis** `[L, an_4794.py fights --a A1 A2 A3 --b B1 B2 --ref control, then summary; 10:2x EST; out in
C:/c5-64bit-work/0042/w293/an/final, outside git]`: 6 cases, 42 units (fight x draw key), 18 census classes.
- **Per class: 0 pass, 17 fail, 1 waiting (5359)** (`45/steady/emitter/b2/1`, the sword trail's class). Units: 6 of 42
  pass. Every class has at least one failing unit; most fail by margins of 1.1x-2x the A-A band.
- **Coverage from the frames** (per fight against the control's frames): artillery, gunmelee, kill and mounted pass
  (coverage B-A 0.20 / 0.10 / 0.12 / 0.20 against bands 0.52 / 0.16 / 0.14 / 0.23; the frames' colour inside too);
  cannon (0.42 against 0.31; colour 0.057 against 0.036) and tankkill (0.37 against 0.32; 0.076 against 0.063) fail.
- **How far B is from A, all 42 units** (the median of the 6 B-A distances over the median of the 3 A-A distances;
  1.0 is "B is like another EXE run"): **bbox 1.07** (q25 0.85, q75 1.37): after 5361 the emission frame agrees, bbox is
  no longer the cause; **count 1.39** (q75 2.27, 12 units above 2); **colour 1.71** (q75 2.22, 16 units above 2).

**The causes** (each is the server's, none the method's: the A runs agree with each other within the bands):
1. **The first frame of each particle's life is never drawn** `[L: the series; C: the code]`. Short flashes show it
   best: TANK_DEATH_01 / PANZER_MUZBLAST_01's flash (key m45|b2/2|128x128.BC3), alpha per frame at 60 fps, A1 255, 180,
   104, 86, 69 and B1 178, 104, 86, 69, 52: B is the EXE's series one frame later in life, so the brightest frame is
   missing. The same on MACHINEGUN_MUZBLAST_01 (mean rgba A 144/140/99/166, B 119/116/90/160), ARTILLERY_MUZBLAST_01's
   FireFlash (A 90-92/87-91/59-64/132-140, B 80/74/36/94) and the muzzle blasts of key m45|b5/2|128x128.BC1 (A
   158-161/83/55-58, B 147/59/28). In `render/src/effects/particles.cpp` `ParticleEmitter::tick` births a particle at
   age 0 (step 1) and then runs the per-particle update over all particles, the newborn included (step 2), before the
   draw records (step 3), so its first draw is at age dt `[C]`; the EXE's first draw is at age 0 `[L]`. This explains
   most colour failures of the burst classes (colour 1.71). **Proposed as its own ticket** (render/src/effects/, not
   4794's touches): newborns skip the update of their birth tick (or are drawn before it), with a failing-first case on
   a two-key colour ramp; then 4794's B jobs again.
2. **Steady trails on moving units: about 0.4x the EXE's quads** (7.5's preview, unchanged by 5361): mounted
   DUST_TRAIL_MD / _SM peak 211-214 against 546-554, count 0.97 against 0.23; tankkill's PANZER trails count 0.47 /
   0.44 against 0.15 / 0.19; artillery's m49|b5/6 unit (ARTILLERY_DUST_TRAIL_SM, TANK_DUST_RING_MD with the smoke)
   1.33 against 0.21. Classes `49/steady/camera/*` and every unit that holds a trail: **fail, cause filed** (5375, W295,
   in work), not judged again here.
3. **More quads than the EXE on the cannon's smoke** `[L; cause I]`: cannon m49|b5/6 (CANNON_IGNITE, CANNON_SMOKE)
   mean 98 quads against 58-73, count 0.15 against 0.10; m45|b5/6 (with the blunt hits) 37 against 22-28. A one-frame
   longer life (cause 1's order also kills at age >= life one tick later relative to the draw) or the burst sizes are
   the suspects; judge after cause 1's fix.
4. **Not usable as units** `[I]`: cannon m45|b2/2|128x128.BC1 (FIRE_QTIP, the server's peak 2) takes on the A side every
   FIRE_QTIP draw near the path (A mean 150 quads, mostly fires the EXE draws in every arm); its count failure is the
   method's reach, not the server's.

**What it means for the product**: `render_particles` stays a TEST ONLY switch; stage A (the EXE's own Fork draw) stays
every class's path. The next B run is worth doing after causes 1 and 2 are fixed; bbox needs nothing more. The commands
are 7.5's (`an_4794.py fights ... --b B1 B2`, then `summary`); `C:/c5-64bit-work/0042/w293/dbgcol.py` (scratch) prints
per unit the quad-weighted mean rgba per run, the per-frame series of named units and the B-A / A-A ratios.
