# Live options in the game: our own screen and the ways into it

The patch's options are to be changeable in a running game from a screen of our own (decision D426, the design in
`research/07-architecture-decisions/architect-2026-12-16-launcher-and-live-options.md` section 4.2). This file holds what
was measured for it. Section 1 is the probe of ticket 5666 (D426 step 1): can a screen of ours, one Lua and one XML file
inside the pack, be opened at run time without a mod, and can buttons for it be attached to the game's own menus.

Marks: `[C]` read in the files of a test copy or in our source, `[L]` seen in a running game, `[I]` inferred.

## 1. The probe (ticket 5666, 2026-12-17)

### 1.1 What was tried, and how

- **The stub screen**: `server/evidence/5666/stub/VP64OptionsProbe.xml` and `.lua` (evidence only, never shipped).
  For each run they are copied into the test copy's `(1) Community Patch\VP64\ui\` (the pack's own folder, which the
  installer lays: mods form `<My Games>\MODS\(1) Community Patch\`, modpack form
  `<game>\Assets\DLC\VP_MODPACK\Mods\(1) Community Patch\`) and removed by SHA-256 after.
- **Opened from the proxy's Lua bridge.** The harness's Lua channel is served by the x86 proxy itself
  (`proxy/src/proxy_luaexec.cpp`, ticket 2505; `research/03-dll-engine-boundary/proxy-design.md`) against the engine's
  Lua VM, so `tools/harness/lua.py --state InGame` runs a chunk in the InGame context's environment through the
  proxy [C]. The chunk `server/evidence/5666/open5666.lua` registers a one-shot `Events.LocalMachineAppUpdate`
  handler, so that the call runs on the main thread (the channel's own thread deadlocked a resolution change in 5400),
  and that handler calls `ContextPtr:LoadNewContext(<absolute path without extension>)`, the form Vox Populi's
  `InGame.lua` uses for its add-ins [C: both copies of VP 5.5.1's `InGame.lua`, CP's override in the mods form and
  `VP_MODPACK\UI\InGame.lua`, lines 1338-1356: `Modding.GetEvaluatedFilePath(...).EvaluatedPath` minus the extension,
  then `ContextPtr:LoadNewContext(value)`; the modpack form adds bare file names from line 1361 on]. In the product the
  proxy knows the pack folder from its own module path, so the path needs no lookup in Lua [I].
- **The Esc menu** is the base game's `GameMenu` (`Assets/UI/InGame/Menus/GameMenu.lua` with Expansion2's
  `GameMenu.xml`) in every form: neither EUI (`UI_bc1`) nor VP's mods replace it [C, file search of c5h-551-a and
  c5h-551-mpk]. Its context is `/InGame/GameMenu` (`InGame.xml`); its buttons sit in the Stack `MainStack` (Restart,
  Quick save, Save, Load, Options, Retire; 320x45 each, padding 0) inside `MainContainer` (C,T offset 0,54) of a
  484x651 grid at C,C offset 0,36 [C]. The stub builds one instance of its own `VP64GameMenuEntry` (a 320x40
  `ZoomButton`, as the menu's own) into `MainStack` with `ContextPtr:BuildInstanceForControl` and
  `ContextPtr:LookUpControl("/InGame/GameMenu/MainStack")`.
- **The Options screen** is `/InGame/GameMenu/OptionsMenu_InGame` (`GameMenu.xml` line 277), base
  `Assets/UI/Options/OptionsMenu.*` without EUI and `UI_bc1/Options/OptionsMenu.*` with EUI [C]. Its controls
  have no ID on the tab stack or on the Cancel button's box, and no control offers its screen position to Lua (no
  `GetScreenOffset` in any shipped or VP Lua [C]); both layouts have the same 960x658 grid at C,C offset 0,36 and
  Cancel 150x32 at x -441..-291, y +279..+311 from the screen centre [C]. The stub builds its `VP64OptionsEntry` (a
  170x32 `SmallButton` at C,C offset -191,295, between Cancel and Defaults) on the screen's context control itself.
- **The "Additional Information" list** (the fallback of D426 4.2): `DiploCorner.lua` (base, CP's no-EUI copy and the
  EUI compatibility mod's copy) gathers its entries through `LuaEvents.AdditionalInformationDropdownGatherEntries` and
  rebuilds on `LuaEvents.RequestRefreshAdditionalInformationDropdownEntries` [C]; the stub can add one entry.
- **Clicks** are the harness's posted input (`cli.py key ESC`, `cli.py click X Y` with X, Y fractions computed in Lua
  from `UIManager:GetScreenSizeVal()` and the layouts above), on a cloaked window, one at a time; each step is read
  back through the stub's `LuaEvents.VP64ProbeCmd` (which button opened it: `sources`).
- **No mod added**: a save (`UI.SaveGame`) before the screen is opened and one after everything, compared by
  `server/evidence/5666/savemods5666.py` (the length-prefixed strings of the save's uncompressed header: the DLC and
  the mods by GUID and name), plus `Modding.GetActivatedMods()` before and after.
- **EUI off**: mods form: `UI_bc1` moved aside, the EUI compatibility mod (3a) unticked, and VP's no-EUI `LUA`
  folders of (1) and (2) laid from the upstream tag Release-5.5.1 (VP's FullNoEUI component); modpack form: `UI_bc1`
  moved aside only. That does not work (1.2, 2026-12-18): the pack's own (3a) files need the folder's pictures.
- Driver: `server/evidence/5666/drv5666.sh` (phases in its header); the in-game sequence `probe5666.py`; logs in
  `server/evidence/5666/live/`.

### 1.2 Results (2026-12-18) [L]

**The route works in the three arms that could run: mods form with and without EUI, modpack form with EUI.** The
modpack form without EUI is **not tested**: the probe's way of switching EUI off is not a state that pack supports (below).
Build: release 0.1b9 for VP 5.5.1 laid by its own installer (SHA-256 `8d452f03...`, DLL pin `cd49e5a20`), EXE build
26577625, cloaked at 2554x1411; mods form on c5h-551-a with a new Tiny game (turn 0), modpack form on c5h-551-mpk with a copy of the save `MPK55-STD-T0019` (turn 20). Every click and key is
posted input; every verdict is the stub's own record of which button opened it, and was looked at in a back-buffer picture.

| Form, EUI | Stub opens (`LoadNewContext`) | Esc menu entry opens it | Options button opens it | Esc closes back to the map | Activated mods before / after | Save made after |
|---|---|---|---|---|---|---|
| mods, EUI on | yes [L] | yes [L] | yes [L] | yes [L] | the same three | same mods, no probe name [L] |
| mods, EUI off | yes [L] | yes [L] | yes [L] | yes [L] | the same two | same mods, no probe name [L] |
| modpack, EUI on | yes [L] | yes [L] | yes [L] | yes [L] | none / none | same, no probe name [L] |
| modpack, EUI off | not tested | not tested | not tested | not tested | - | - |

**The exact calls** (all on the main thread, in a one-shot `Events.LocalMachineAppUpdate` handler, in the InGame state):

```lua
local ctx = ContextPtr:LoadNewContext([[<pack>\VP64\ui\VP64OptionsProbe]])  -- absolute, backslashes, no extension
-- in the screen's own Lua:
local stack = ContextPtr:LookUpControl("/InGame/GameMenu/MainStack")
ContextPtr:BuildInstanceForControl("VP64GameMenuEntry", t, stack)           -- t.Button:RegisterCallback(Mouse.eLClick, f)
stack:CalculateSize(); stack:ReprocessAnchoring()
ContextPtr:BuildInstanceForControl("VP64OptionsEntry", t2, ContextPtr:LookUpControl("/InGame/GameMenu/OptionsMenu_InGame"))
UIManager:QueuePopup(ContextPtr, PopupPriority.InGameUtmost)                -- show; UIManager:DequeuePopup(ContextPtr) hides
```

`<pack>` is the folder of 1.1 for each form; the first path form tried worked, so forward slashes and the bare name were
not tried. The call returns the context; its `GetID()` is the empty string, so keep the returned object or talk through
`LuaEvents`, not through a path. The screen's Lua has run when the call returns. The screen must hide itself
(`ContextPtr:SetHide(true)`): a loaded context starts visible.

**The modpack form without EUI.** Moving `UI_bc1` aside is not a state the modpack form supports: the pack carries the
EUI compatibility files (3a), and these name 89 of the 105 pictures of `UI_bc1` [C]. At the load the EXE raises one
`Texture Load Error` box after another (`DC45_DiplomacyOverview.dds` first) and stands still in each [L]; the probe never
started. After 6 boxes the folder was put back with the game still running; 3 more boxes came (pictures of the top panel),
then the load went on, and the game was stopped [L]. An artefact of the probe's method, not a fault of the patch. A
player gets there only by removing `UI_bc1` from under a modpack that was made with EUI, and then with or without the
patch [I]. A pack made without EUI has no (3a) files and should not raise them [I]; none is at hand, so the arm needs one
made with VP's Modpack Maker from a no-EUI install. Added 2026-12-18 (5737, `make_modpack55.py textures`, VP 5.5.1) [C]: what
counts is the pictures that only `UI_bc1` has. The pack made with EUI names 93 of the 105, and 18 of them are nowhere else; VP without
EUI names 76, and none is missing. That pack was made on 2026-12-19 [L] (5737, drv5669.py `slot2`, c5h-551-b): 2749 files, 282,992,984 bytes, manifest SHA-256
`fd532385...`, in `C:/c5-64bit-work/5737/VP_MODPACK-noeui`; `textures` on it names 0 missing. That it loads without a box is not proven yet (sequence slot2b). That install is (1) and (2) with their `LUA` folders from the tag (47 files), no (3a), no `UI_bc1`. What speaks for it working there [I]: the same calls work in the
modpack form with EUI and in the mods form without it, and the Esc menu's files are the same in every form (1.1).

**What the product's screen has to take over:**

- **The Esc menu has no room for a further 45 px row.** `MainStack` shows five rows ("Restart" only on the start turn,
  "Retire" only after it), 225 px, and "Exit to main menu" begins at 235 px (it hangs at the bottom of `MainContainer`,
  not in the stack). An entry of 45 px is built and visible but lies under "Exit to main menu", which takes the click and
  asks whether to leave the game [L, first two tries]. Fix used in the three arms: at the attach, every row of the menu
  (the six of the stack, "Exit to main menu", "Exit to Windows") gets `SetSizeVal(320, 40)`, the entry is 40 px high,
  and `MainMenuButton:SetOffsetVal(0, 10)`. Then six rows end 5 px above it [L] (`MakeRoom` in the stub's Lua).
- **Load it once per game.** A second `LoadNewContext` of the same file makes a second screen with second buttons, and
  both answer the same `LuaEvents` [L]. Guard it.
- **Closing.** From the Options button the popups stack as Options over the Esc menu: Esc closes our screen, then Options,
  then the menu, and `UI.IsPopupUp()` is false again [L]. Dequeuing Options and the menu from Lua in one step leaves
  `IsPopupUp()` true with nothing on screen until the next Esc menu is opened and closed [L]: let the player's Esc do it.
- **The "Additional Information" route was not needed.** Its entry was registered and gathered in the three arms (1 call, in
  the list's own next update, not inside `RequestRefreshAdditionalInformationDropdownEntries`) [L]; the list was not
  opened and the entry not clicked.

**The save check and its limit.** Before and after name the same GUIDs and the same 349 header strings in the mods form
(no GUID and 347 strings in the modpack form), and the probe's names appear nowhere, not in the inflated part either. A save in the mods form names only (1) and (2): the active (3a) EUI mod is not in it at all, so the file alone would not show every mod. `Modding.GetActivatedMods()`, equal before
and after, closes that gap.

**Not shown by this probe:** the call came from the harness through the proxy's Lua channel, not yet from the proxy on
its own at a game's start (ticket 5665's later steps); the screen after a load from within the game, a multiplayer
game, other resolutions and interface scales; a modpack made without EUI.

TRAP: `cli.py shot` (PrintWindow) gives the world without the interface here; the pictures are the composite's
back-buffer dumps (runbook 4.10). Run it again: the ticket's brief, or `drv5666.sh <inst> probe <arm>`; about 4 min an arm.

Sources: ticket 5666; `server/evidence/5666/` (logs in `live/`; the `-try` logs are the runs before the 40 px rows); the
test copies' files read on 2026-12-17.

## 2. The sorting of the options (ticket 5667, D426 step 2, 2026-12-17)

Every option of `options/src/vp64_options.cpp` (59 whole-number rows and the text option `WindowTitlePrefix`: 60) now
carries two fields, set from reading where the code takes the value, at main `c62d3fb86`:

- `Def::live` / `TextDef::live`, a `Vp64Opt::LiveGroup`: the groups A-E of the design note's 4.3
  (`kLiveAtOnce` A, `kLiveRedraw` B, `kLiveHandOver` C, `kLiveNextLoad` D, `kLiveNextStart` E). The rule for each: after a
  change in a running game, the picture and the game equal a fresh start with that value. The group says when a change
  takes effect once the options are live; today every option is read once at the start.
- `Def::multiplayer` / `TextDef::multiplayer`, a `Vp64Opt::Multiplayer`: `kMpMustMatch` (one value on every machine of a
  network game), `kMpPictureOnly` (this machine's picture, sound, input, logs or speed only), `kMpUnknown` (not known until
  ticket 5434; the safe side is to lock it like must match, since the note's 4.4 keeps only picture-only options free).
- 0 in either field means "not sorted"; only a reserved row may have it. `test_options` (`TestLiveAndMultiplayer`) fails
  for a row with a key that lacks either field, checks the note's 4.4 list is must match, every gameplay change is must
  match, `ServerRenderer` is E and group C holds the eight `Server*` drawing switches, and pins the counts below (a
  change of a group changes them, and this section with it). `TestDocs` checks that docs/OPTIONS.md's table "When a
  change takes effect" has the row `` | `[Section] Key` | <group> | <multiplayer> | `` for every option.
  `Vp64Opt::LiveGroupLetter` and `Vp64Opt::MultiplayerName` give the letters and words the document shows.

### 2.1 Counts

| | A | B | C | D | E | total |
|---|---|---|---|---|---|---|
| ticket 6046 (2026-12-23): the new `[Multiplayer] SyncCheck` (id 75) in E, must match; a `mp_sync_send` line in `server.cfg` wins over it | 32 | 14 | 7 | 7 | 13 | 73 |
| ticket 5645 (2026-12-23): five new `[Performance]` keys of the multithreaded AI port (ids 70-74): `EndTurnQuickTick` in A, the other four in E; all picture only; a test's environment variable, when set, wins over the option | 32 | 14 | 7 | 7 | 12 | 72 |
| ticket 5739 (2026-12-23): SaveStreamReadAhead E -> D again; the row also counts ticket 5605's `LeanLuaCrossing` (E, must match), which had none here | 31 | 14 | 7 | 7 | 8 | 67 |
| ticket 5980 (2026-12-22): AircraftDamageSmoke D -> A (5.4) | 31 | 14 | 7 | 6 | 8 | 66 |
| ticket 5924 (2026-12-21): LeaderWarThemeAtWar and FixMusicKeptSound E -> A (5.2) | 30 | 14 | 7 | 7 | 8 | 66 |
| ticket 5701 (2026-12-21): the new `[Renderer] TerrainFactor2Grid` (id 68) in A (the server's `SceneLiveChange::grid`; a switch on warms the grid before the next frame, terrain-surface.md 16.7) | 28 | 14 | 7 | 7 | 10 | 66 |
| ticket 5874 (2026-12-20): the new `[Extras] FixMusicKeptSound` (id 67) in E (read at the music's first poll) | 27 | 14 | 7 | 7 | 10 | 65 |
| ticket 5872 (2026-12-20): the new `[Extras] FixWallBuffers` (id 66) in D | 27 | 14 | 7 | 7 | 9 | 64 |
| ticket 5549 (2026-12-20): the new `[Extras] LeaderWarThemeAtWar` (id 65) in E (2.3) | 27 | 14 | 7 | 6 | 9 | 63 |
| tickets 5780 and 5822 (2026-12-19): `[Memory] PackTerrain` and `[Memory] LeaderScenesKept` new, D | 27 | 14 | 7 | 6 | 8 | 62 |
| ticket 5732 (2026-12-18): ServerFarmFields C -> D, SaveStreamReadAhead and LeaderScenes D -> E (6.5) | 27 | 14 | 7 | 4 | 8 | 60 |
| ticket 5670's proof (2026-12-17): FixUnknownWonderBase B -> D, WhiteFogMask B -> E, AircraftDamageSmoke A -> D (5.2, 5.4, 5.5) | 27 | 14 | 8 | 5 | 6 | 60 |
| this sorting (5667) | 28 | 16 | 8 | 3 | 5 | 60 |
| the note's first sorting (4.3) | 30 | 14 | 8 | 3 | 5 | 60 |

Network game: must match 9 (7 before ticket 5605, 8 before 6046), picture only 54, unknown 10 (picture only 49 before 5645, 43 before tickets 5780 and 5822, 45 before 5549, 46 before 5872, 47 before 5874, 48 before 5701).

### 2.2 How the values reach the code today [C]

- The proxy reads the file once, in `OptionsBoot` (`proxy/src/proxy_options.cpp`), into the values every proxy feature
  asks through `ProxyRtInt::ProxyOptions()`. The server reads it once, in `SrvOptionsLoad` (`server/src/srv_options.cpp`),
  into `SrvOptions()`.
- **Two more readers in the proxy read the file themselves**, both before `OptionsBoot`: `GuardsWhenOffOption`
  (`proxy/src/proxy_rt.cpp`, called by `BootOff`, the patch-off path; it also gives that path the title prefix) and
  `ResolveKeepRuns` (`proxy_rt.cpp`, before the log exists). Both options are E, so step 3's rule "only the proxy reads the
  file after the start" (note 4.1) holds as long as these two stay start-only. A third reader,
  `shell/server/shell_server.cpp` `ResolveRadius`, belongs to the compositor prototype, not the product.
- The server's drawing options are taken in `ParseHostConfig` (`server/src/render/srv_render_host.cpp`) at the render
  host's start, into file-level globals (`g_roadLayout`, `g_models.store`, `g_unitsQuickCombat` ...) and from there into
  the scene's options (`SceneOpts`, same file). A live change of any of them needs a new way in to the scene, which is
  group B's work (step 5) and, for the fight options, group A's.
- **Six consumers keep the value in a static, read once per process**, and need a read of the values in force (or of the
  revision) for any live change: `FarmFieldsProducer::pillageAtOnce` (FixPillageAtOnce), `LiveNeutralWonders`
  (FixUnknownWonderBase), `SrvRoadConnectionAnyOwner` (RoadConnectionAnyOwner), `OneCrossing` in `srv_remote_lua.cpp`
  (GameEventsOneCrossing), `SweepOn` in `proxy_lua.cpp` (PlotYieldsOneCrossing) and `ProxyMusicState::OnAtWarPoll`
  (WarSongsOnly); `ProxyPacing::OnUpdate` takes the three AI pacing options at its first call (`g_configured`).
- **Two ask for their value at every use**: `SaveStreamReadAhead` (`proxy_rt.cpp` `StreamInArg`, at each stream open of a
  load) and `FreeTerrainReserve` (`proxy/src/proxy_terrainpool.cpp` `Before`, before each new game and load). What they asked was
  the boot's values. Corrected 2026-12-18 (5732): this point said that both read the values in force and follow a new value by
  themselves; neither did. FreeTerrainReserve takes the newest value since 5732, SaveStreamReadAhead was group E
  until ticket 5739 (2026-12-23) and takes the values in force since, through `LiveOptionsValues`.
- The proxy's drawing switches become `server.cfg` lines and compositor environment variables at the boot
  (`proxy/src/proxy_shell.cpp` `UnitLines`, `ArcLines`, `PathLines`, `FarmLines`, `MinimapLines`, `ModelLines`,
  `OnBoot`), which the server and `shell_composite.dll` read at their own start.
- The category switches have no reader of their own: each extra's reader asks `Vp64Opt::Extra` (or
  `QuickCombatAnimationsState`, `AirAnimationMaxSecondsState`), which reads the switch of the value's category.

### 2.3 Option by option

Files are under `proxy/src/` (proxy), `server/src/` (server) unless written out. "Once" = read once per process or
boot; "each use" = read at every use. Mark on the place: `[C]` read in the source; on the group: `[I]` unless said.

| Option | Group | Network | Where the value is taken (file, function) | When | Note |
|---|---|---|---|---|---|
| `[Renderer] BakedTileCameraRadius` | B | picture only | server `render/srv_render_host.cpp` `HostStart` through `render/srv_render_options.cpp` `RenderOptionBakedTileCameraRadius` [C] | once, host start | the bake's residency radius; a change re-runs the residency |
| `[Renderer] ServerRenderer` | E | unknown | proxy `proxy_shell.cpp` `ConfigureRender`; `proxy_options.cpp` `OptionsGuard`, `CompositeGuard` [C] | once, boot | the game reads its half from `config.ini` at its start (note 4.3); shown, not changeable. Network: it gates ServerUnits and so the server's fight timing |
| `[Renderer] WhiteFogMask` | **E** (5670; was B) | picture only | proxy `proxy_shell.cpp` `OnBoot` -> `White::Boot` -> `Install` [C] | once, boot | **not a server redraw**: one white texture loaded with the EXE's loader and written as the fog mask of the EXE's models; with the compositor's model fog also its cloud base. B kept as the careful group for the compositor's part; A may do if the compositor takes a mask change per frame |
| `[Renderer] ServerUnits` | C | unknown | proxy `proxy_shell.cpp` `UnitLines` (server.cfg `render_units*`), `OnBoot` (`VPSHELL_TREAD_FILTER`); server `units/srv_units_scene.cpp` `MakeLive` (unit extras) [C] | once, boot | arranged once at the start (note 4.3); network: with ServerCombat 1 the server times the fights the game waits for |
| `[Renderer] ServerCombat` | C | unknown | proxy `proxy_shell.cpp` `UnitLines` (`render_units_triggers=1`) [C] | once, boot | route S arms once per game start at the server's question |
| `[Renderer] ServerArc` | C | picture only | proxy `proxy_shell.cpp` `ArcLines`; the view-mask bit in `OnBoot` [C] | once, boot | |
| `[Renderer] ServerPath` | C | picture only | proxy `proxy_shell.cpp` `PathLines`; the view-mask bit in `OnBoot` [C] | once, boot | |
| `[Renderer] ServerFarmFields` | **D** (5732; was C) | picture only | proxy `proxy_shell.cpp` `FarmLines`, `OnBoot` (`VPSHELL_FARM_BUILDER=0`), `FarmBeforeLoad`; server `Scene::farmInit` [C] | boot, then each new game and load (6.5) | the EXE's farm builder is skipped by the farm guard while the key says so; live 2026-12-19 (6.11): 0 -> 1 right, **1 -> 0 keeps the server's fields on the screen, repair open** |
| `[Renderer] ServerMinimap` | C | picture only | proxy `proxy_shell.cpp` `MinimapLines`, `OnBoot` (`Mask::g_bMinimap`) [C] | once, boot | |
| `[Renderer] ServerCities` | C | picture only | proxy `proxy_shell.cpp` `ModelLines` (`OneModelLine`, `render_cities`) [C] | once, boot | the compositor's mode word already switches per frame (note 4.3) |
| `[Renderer] ServerLandmarks` | C | picture only | proxy `proxy_shell.cpp` `ModelLines` (`render_landmarks`) [C] | once, boot | as ServerCities |
| `[Renderer] ModelStore` | B | picture only | server `render/srv_render_host.cpp` `ParseHostConfig` (`g_models.store`) [C] | once, host start | switched on live, the store holds only what is seen from then on |
| `[Renderer] TerrainFactor2Grid` (5701) | A | picture only | server `render/srv_render_host.cpp` `ParseHostConfig` (`g_factor2Grid`, server.cfg `render_factor2_grid` wins) -> `SceneOptions::factor2Grid` -> `Scene::applyLiveOptions` (`ch.grid`) [C] | each frame | on: `Scene::warmFactor2Grid` before the frame that takes the revision (about 50 ms once); off needs nothing; host tests `test_live_options_factor2_grid_*`; not yet switched in a live game |
| `[Performance] AiUpdateTickMs` | A | unknown | proxy `proxy_pacing.cpp` `ProxyPacing::OnUpdate` (first call) [C] | once, first update | -1 installs nothing: a change from -1 needs the install. Network: the EXE's update tick in AI turns |
| `[Performance] AiSkipVisualDrain` | A | must match | proxy `proxy_pacing.cpp` `ProxyPacing::OnUpdate` [C] | once, first update | note 4.4 |
| `[Performance] AiDrainUnordered` | A | must match | proxy `proxy_pacing.cpp` `ProxyPacing::OnUpdate` [C] | once, first update | note 4.4 |
| `[Performance] GameEventsOneCrossing` | A | must match | server `remote/srv_remote_lua.cpp` `OneCrossing` (`s_iOneCrossing`) [C] | once, first raise | change between raises only; note 4.4 |
| `[Performance] HiddenEmbarks` | A | must match | server `srv_hidden_embark.cpp` `Apply`, called at the DLL's load (`remote/srv_remote_main.cpp`) -> the DLL export `VP64HiddenEmbarkControl` [C] | once, DLL load | the export can be called again with the new value (note 4.3); note 4.4 |
| `[Performance] RenderFrameJobs` | A | picture only | proxy `proxy_rt.cpp` `RenderFrameJobsLine` (server.cfg `render_frame_jobs`); server `render/srv_render_host.cpp` `ParseHostConfig` (`ParseFrameJobsKey`) [C] | once, host start | the pool's size; a resize from the next frame [I] |
| `[Performance] ModelCaptureStaging` | A | picture only | proxy `proxy_shell.cpp` `OnBoot` (`VPSHELL_MODEL_CAPTURE_STAGING`, read by the compositor at its load) [C] | once, boot | needs a setter in the compositor |
| `[Performance] MaxFrameRate` | A | picture only | proxy `proxy_shell.cpp` `OnBoot` (`VPSHELL_MAX_FPS`, the compositor's `FrameCapWait`) [C] | once, boot | needs a setter in the compositor |
| `[Performance] PlotYieldsOneCrossing` | A | must match | proxy `proxy_lua.cpp` `SweepOn` (`g_sweepState`) [C] | once, first sweep | the lean cache follows the UI-Lua epoch rule; switching on starts from an empty cache; note 4.4 |
| `[Performance] LeanLuaCrossing` (5605) | E | must match | proxy `proxy_lua.cpp` `LeanOn` (`g_leanState`) [C] | once, first Lua call | row added by 5739 (2026-12-23) |
| `[Performance] SaveWriteBlocks` (5645) | E | picture only | server `srv_dll_keys.cpp` `Apply` sets `VP64_SAVE_WRITE_BLOCKS` before the DLL is loaded; the DLL's `VP64SaveBlocks::KeyOn` [C] | once, the first save section | the DLL keeps its first answer for the process; same bytes, stock in multiplayer (mt-ai-c8.md) |
| `[Performance] BackgroundAutosave` (5645) | E | picture only | proxy `proxy_bgsave_hook.cpp` -> `ProxyBgSave::SetOption`, the boot's value [C] | each post-turn autosave | a change between two saves was not tested, so E; stock in multiplayer (mt-ai-c9.md) |
| `[Performance] AutosaveBufferReuse` (5645) | E | picture only | server `remote/srv_rt.cpp` `SaveBufferReuseKey` [C] | once, first autosave | stock in multiplayer (mt-ai-c9.md) |
| `[Performance] EndTurnQuickTick` (5645) | A | picture only | proxy `proxy_pacing.cpp` `EndTurnKey`; live `SinkEndTurnQuickTick` -> `LiveEndTurn` -> `EndTurnDecide` [C] | first Update, each live change | an open window ends when it goes off; off in multiplayer by the DLL's pregame (mt-ai-c10.md) |
| `[Performance] BakeFreshFirst` (5645) | E | picture only | server `render/srv_render_options.cpp` `RenderBakeFreshFirst`, the start's `SrvOptions()` [C] | when the scene is made | the residency takes the order in its init (`residency.cpp`), so a load in the running game does not change it; `run_dll_keys_test` checks that a live revision leaves it (mt-ai-c11.md) |
| `[Performance] SaveStreamReadAhead` | D (5739; E from 5732 on) | picture only | proxy `proxy_rt.cpp` `StreamInArg` (`kRt_StreamOpenPull`'s flags) [C] | each stream open, the value in force; it counts once per load | since 5739 (2026-12-23); before it the boot's value, though this row said "follows the values in force" until 2026-12-18. The step before `ICvGame1::Read` looks at the file, then the load's first stream open sends the flag. The server has no reader of the key: it keeps the flag of the session `ICvGame1::Read` reads for the whole load (`srv_rt.cpp` `BeginLoadReadAhead`), so a change during a load acts at the next one (`[L]` in hutest, scenario `readahead-live`, `server/evidence/5739/`; not yet seen in the real game). The DLL reads the same bytes either way |
| `[Memory] FreeTerrainReserve` | D | picture only | proxy `proxy_terrainpool.cpp` `Before` (each new game and load) [C] | each use | the file's newest value since 5732 (2026-12-18); before it the boot's, though this row said "follows the values in force" |
| `[Memory] PackTerrain` (5780) | D | picture only | proxy `proxy_terrainpool.cpp` `Before`, kept for the hook after the map build [C] | each use | the file's newest value, as FreeTerrainReserve; a change in play acts at the next new game or load (`terrainpack: packed`), seen live 2026-12-19 (6.11) |
| `[Memory] LeaderScenesKept` | D | picture only | proxy `proxy_terrainpool.cpp` `Before` -> `proxy_scenes_kept.h` `BeforeGame` (each new game and load; ticket 5822) [C] | each use | the file's newest value, as FreeTerrainReserve; can not act in a running game: the EXE frees one scene per scene loaded or shown |
| `[Multiplayer] SyncCheck` (6046) | E | must match | server `remote/srv_remote_sync.cpp` `On` (server.cfg `mp_sync_send`, else `SrvMpPeers::OptionOn`, the start's `SrvOptions()`) [C] | once, first use | a change inside a network game would split the players: every machine has to announce its build first (sync-archives-multiplayer.md 11) |
| `[Proxy] GuardsWhenOff` | E | picture only | proxy `proxy_rt.cpp` `GuardsWhenOffOption` (reads the file itself), from `BootOff` [C] | once, off-mode boot | acts only with the patch off, where there is no menu |
| `[Proxy] KeyboardHookThread` | E | picture only | proxy `proxy_rt.cpp` `DllGetGameContext` -> `ProxyKbHook::SetThreadOption`; the hook moved in `OnBoot` [C] | once, boot | |
| `[Proxy] LeaderScenes` | **E** (5732; was D) | picture only | proxy `proxy_leaderscene.cpp` `DecideOnce` [C] | once per process, so a later load does not ask again | value 2 loads all scenes at a load |
| `[Logs] KeepRuns` | E | picture only | proxy `proxy_rt.cpp` `ResolveKeepRuns` (reads the file itself) [C] | once, boot | counts the run folders at a start |
| `[Compatibility] ProtonDescriptorHeapOff` | E | picture only | proxy `proxy_rt.cpp` `Boot` (server.exe's `DXVK_CONFIG` at its spawn) [C] | once, server spawn | before the graphics device exists |
| `[Shell] WindowTitlePrefix` | A | picture only | proxy `proxy_rt.cpp` `DllGetGameContext` -> `ProxyPack::StartTitleKeeper`; `GuardsWhenOffOption` for the off path [C] | once, boot | the keeper thread needs a new prefix |
| `[Extras] EnableBugfixes` | **B** (note: A) | unknown | no reader of its own: `Vp64Opt::Extra` in each fix's reader [C] | as its members | takes effect as its slowest member: FixPillageAtOnce, FixFieldsOverRoads, FixUnknownWonderBase are B; network: FixHitlessCityStrike is unknown |
| `[Extras] EnableVisualAdditions` | **B** (note: A) | unknown | as EnableBugfixes [C] | as its members | the road options and WonderPlacement are B; network: QuickCombatAnimations, AirAnimationMaxSeconds, ExperimentBriefMovement are unknown |
| `[Extras] EnableGameplayChanges` | A | must match | as EnableBugfixes; its one member is DeferAIDiplomacy [C] | as its member | note 4.4 |
| `[Extras] VisibleAreaOutline` | A | picture only | server `extras/srv_extras.cpp` `Extras::configure`; `render/srv_render_scene.cpp` `SceneExtrasWanted` [C] | once, scene start | `SceneExtrasWanted` decides at the start whether the extras module is made: switching on when no scene extra was on needs the module made |
| `[Extras] FixUnitPlacement` | A | picture only | server `units/srv_units_scene.cpp` `MakeLive` -> `attachExtras(MakeUnitsExtras(), SrvOptions(), ...)` -> each extra's `configure` (`extras/units/srv_units_extras.cpp` `UnitExtraMakers`) [C] | once, units scene start | units already standing must be placed again for the fresh-start rule |
| `[Extras] GarrisonVisible` | A | picture only | as FixUnitPlacement (`extras/units/srv_unit_garrison.cpp`) [C] | once | a test value (not offered) |
| `[Extras] ShipsMoored` | A | picture only | as FixUnitPlacement (`srv_unit_moored.cpp`) [C] | once | ships in cities laid out again |
| `[Extras] FixAirBases` | A | picture only | as FixUnitPlacement (`srv_unit_airbases.cpp`) [C] | once | |
| `[Extras] FixUnknownWonderBase` | **D** (5670; was B) | picture only | server `render/srv_liveterrain_scene.cpp` `LiveNeutralWonders` (static) [C] | once per process | "a load-time pass per load": the pass runs again |
| `[Extras] FixMinimapUnexplored` | A | picture only | proxy `proxy_minimap_fog.cpp` `Init` -> `SetEnabled` [C] | once, boot | switched on live, plots re-hidden before stay on the minimap: the fresh-start rule needs one re-mark of every cell |
| `[Extras] FixSmoothWheel` | A | picture only | proxy `proxy_rt.cpp` `DllGetGameContext` -> `ProxyWheel::Install` [C] | once, boot | input only |
| `[Extras] FixPillageAtOnce` | B | picture only | server `render/srv_farmfields.cpp` `FarmFieldsProducer::pillageAtOnce` (static); `render/srv_render_host.cpp` `ParseHostConfig` (`rc.pillageAtOnce`, the roads) [C] | once | |
| `[Extras] FixHitlessCityStrike` | A | unknown | server `render/srv_render_host.cpp` `ParseHostConfig` -> `SceneOpts` (`unitsOpt.hitlessCityStrike`) [C] | once, host start | from the next fight; network: the fight's length |
| `[Extras] FixFieldsOverRoads` | B | picture only | server `render/srv_render_host.cpp` `ParseHostConfig` (`g_farmFieldsUnderRoutes`) [C] | once, host start | |
| `[Extras] FixWallBuffers` (5872) | D | picture only | proxy `proxy_wall_release_hook.cpp` (`setGameStarted(false)`: the end of a game) [C] | each use | the file's newest value (`LiveOptionsValues`); nothing to undo, so it could be called at once: the next end of a game takes it |
| `[Extras] AirInterceptPatrol` | A | picture only | as FixUnitPlacement (`srv_unit_intercept.cpp`) [C]; inert unless `EnableVisualAdditions = 1` (and ServerUnits = 1): the release's file has 0, so there a change is taken and draws nothing (5707, 2026-12-20 [L]) | once | |
| `[Extras] AirRebaseFlight` | A | picture only | as FixUnitPlacement (`srv_unit_rebase.cpp`) [C] | once | |
| `[Extras] AircraftDamageSmoke` | **A** (5980; D by 5670) | picture only | as FixUnitPlacement (`srv_unit_damage_smoke.cpp`), its scene `UnitsHost::openExtraParticles` [C] | at each change | needs `ServerCombat = 1` |
| `[Extras] WonderPlacement` | B | picture only | server `render/srv_render_host.cpp` `ParseHostConfig` (`g_models.wonderPlacement`) [C] | once, host start | the corner is chosen once per city per session: a change chooses again |
| `[Extras] WarSongsOnly` | A | picture only | proxy `proxy_music_state.cpp` `ProxyMusicState::OnAtWarPoll` (armed once) [C] | once, first poll | switching off must put the dropped songs back into the playlist |
| `[Extras] LeaderWarThemeAtWar` (ticket 5549) | **A** (5924; was E) | picture only | proxy `proxy_music_state.cpp` `ProxyMusicState::OnLeaderThemePoll` [C] | the boot's value at the first poll, then each live change at the next poll (5.2) | nothing to undo: the byte +0x40 is the EXE's own "theme next" request; a war that runs at the switch-on plays nothing |
| `[Extras] FixMusicKeptSound` (ticket 5874) | **A** (5924; was E) | picture only | proxy `proxy_music_state.cpp` `ProxyMusicState::OnKeptSoundPoll` [C] | the boot's value at the first poll, then each live change at the next poll (5.2) | nothing to undo: the write only clears a name the player can no longer resume |
| `[Extras] PerimeterGarrisons` | A | picture only | as FixUnitPlacement (`srv_unit_garrison.cpp`) [C] | once | |
| `[Extras] QuickCombatAnimations` | A | unknown | server `render/srv_render_host.cpp` `ParseHostConfig` (`QuickCombatAnimationsState`) -> `SceneOpts` (`unitsOpt.quickCombat`) [C] | once, host start | from the next fight; network: the fight's length |
| `[Extras] AirAnimationMaxSeconds` | A | unknown | server `render/srv_render_host.cpp` `ParseHostConfig` (`AirAnimationMaxSecondsState`) -> `SceneOpts` (`unitsOpt.airAnimMax`) [C] | once, host start | as QuickCombatAnimations |
| `[Extras] RoadLayout` | B | picture only | server `render/srv_render_host.cpp` `ParseHostConfig` (`g_roadLayout`) [C] | once, host start | |
| `[Extras] RoadJunction` | B | picture only | as RoadLayout (`g_roadJunction`, only with RoadLayout 2) [C] | once | |
| `[Extras] RoadJitter` | B | picture only | as RoadLayout (`g_roadJitter`) [C] | once | |
| `[Extras] RoadClearance` | B | picture only | as RoadLayout (`g_roadClearance`) [C] | once | |
| `[Extras] RoadConnectionLook` | B | picture only | as RoadLayout (`g_roadConn[0]`) [C] | once | |
| `[Extras] RailConnectionLook` | B | picture only | as RoadLayout (`g_roadConn[1]`) [C] | once | |
| `[Extras] RoadConnectionAnyOwner` | B | picture only | server `srv_options.cpp` `SrvRoadConnectionAnyOwner` (static), asked by `remote/srv_remote_feed.cpp` `OnPlotStateChange` on the DLL's thread [C] | once, then each plot change | the plot records carry the look: a change needs every plot's route state taken again, not only a redraw. Network: a read-only ask of the DLL (`IsTradeRoute`) [I] |
| `[Extras] ExperimentBriefMovement` | A | unknown | proxy `proxy_rt.cpp` `DllGetGameContext` -> `ProxyBriefMovement::Configure` [C] | once, boot | from the next walk; network: the walk's length (the DLL never reads the rate, its row says; whether the game waits on the walk is 5434's question) |
| `[Extras] DeferAIDiplomacy` | A | must match | server `srv_defer_ai_diplomacy.cpp` `Apply`, called at the DLL's load -> the DLL export `VP64DeferAIDiplomacyControl` [C] | once, DLL load | from the next AI turn; switched off with contacts waiting, those must be handed out; note 4.4 |

### 2.4 The note's first sorting, checked

Option by option against the note's 4.3 table: 58 of the 60 as the note has them. The differences:

1. **`EnableBugfixes`: A -> B.** A switch has no reader of its own; each extra's reader asks `Vp64Opt::Extra`, which reads
   the switch [C]. So switching it changes what FixPillageAtOnce, FixFieldsOverRoads and FixUnknownWonderBase draw: those
   are B, and the switch takes effect no sooner than they do [I].
2. **`EnableVisualAdditions`: A -> B**, for the same reason: the road options and WonderPlacement are B [I].
   `EnableGameplayChanges` stays A (its one member, DeferAIDiplomacy, is A).

Where the note's group holds but needs more than "the value handed over again" (each [I], for steps 5 and 6):
`WhiteFogMask` is a texture the proxy writes into the EXE's texture pool, not a server redraw (kept B for the
compositor's model fog); `FixMinimapUnexplored` needs one re-mark of the whole minimap when switched on;
`VisibleAreaOutline` may need the extras module made when no scene extra was on at the start; the unit extras need
standing units placed again; `RoadConnectionAnyOwner` needs every plot's route state taken again from the DLL;
`WarSongsOnly` needs the dropped songs put back when switched off; `DeferAIDiplomacy` needs waiting contacts handed out
when switched off; `ModelCaptureStaging` and `MaxFrameRate` need a setter in the compositor (today environment
variables read at its load); `RenderFrameJobs` needs the server's pool resized.

### 2.5 The network field

- **must match (7)**: exactly the options the note's 4.4 names until 5434 is done: HiddenEmbarks, AiSkipVisualDrain,
  AiDrainUnordered, GameEventsOneCrossing, PlotYieldsOneCrossing, and the gameplay changes (EnableGameplayChanges,
  DeferAIDiplomacy). GameEventsOneCrossing and PlotYieldsOneCrossing give the same answers either way by their design,
  but change the order of the crossings; 5434 decides.
- **unknown (10)**: options that change the length of something the game may wait on, read in the code above but not
  tested in a network game: the server's fights (ServerUnits, ServerCombat, QuickCombatAnimations,
  AirAnimationMaxSeconds, FixHitlessCityStrike), the walks (ExperimentBriefMovement), the AI turns' update tick
  (AiUpdateTickMs), the main switch that gates them (ServerRenderer), and the two switches whose members include them
  (EnableBugfixes, EnableVisualAdditions). docs/OPTIONS.md's Extras section says bugfixes and visual additions never
  change "what is sent to other players"; that is about content, and these ten are about timing.
- **picture only (46)**: the rest: the server's or the compositor's drawing, the EXE's picture, the music, input, the
  logs, the window title, memory and loading speed.
- When 5434 ends, it sets each unknown to must match or picture only (its `mp-options-audit.md`), and the counts in
  `TestLiveAndMultiplayer` and 2.1 change with it.

### 2.6 Tests

`python -I ipc/build.py --arch both --target test_options`, then `test_options.exe <repo>/docs/OPTIONS.md <scratch>` in
`build/x86/Release/options/` and `build/x64/Release/options/` (the runbook's "options (both trees)" row). Results of
this ticket: see its log in `tracker/issues/5667-live-options-sorting.md`.

Sources: ticket 5667; the design note 4.3 and 4.4; the source at main `c62d3fb86`, read on 2026-12-17.

## 3. The one path of a live change (ticket 5668, D426 step 3, 2026-12-17)

The design note's 4.1, built: the file is the source of truth, only the proxy reads it after the start, the server takes
values only from one message, each side takes a new revision at a point where nothing runs on the old values. Nothing
acts on a live value yet: `ProxyRtInt::ProxyOptions()` and `SrvOptions()` stay the values of the start until tickets
5670 (groups A, B, D) and 5671 (group C) move each consumer of section 2.3 to the values in force below. Marks: `[C]`
read in the code written here and checked by its offline tests; `[L]` seen in a run (3.6).

### 3.1 Pieces and where they are

| Piece | Where | What |
|---|---|---|
| Writer | `options/src/vp64_ini_writer.cpp` `EditText`, `WriteOption` | one option's line changed, everything else byte for byte |
| Live read | same file, `LiveCompare`, `KeysPresent`, `ReadText`, `StampOf` | the file against the values in force |
| Message | same file, `EncodeLive`, `DecodeLive`, `DescribeChanges` | every value of one revision, by key |
| Wire | `proxy/include/vp_wire.h` `kRt_Options = 0xFFF00060` (a post), `kWireProtocol` 2 -> 3 | proxy -> server, core channel |
| Proxy watch | `proxy/src/proxy_options.cpp` `LiveOptionsPoll` (from `proxy_update.cpp` `BeforeUpdate`), `LiveOptionsSet`, `LiveOptionsValues`; post in `proxy_update.cpp` `PostLiveOptions` | once a second, revisions, the post |
| Server, DLL side | `server/src/srv_options.cpp` `SrvLiveOptions::OnMessage`, `AtDllSafePoint` (from `remote/srv_rt.cpp` `EnterUpdate`; direct mode `srv_main.cpp` `CoreThread`), `Dll` | stored, taken before the next `ICvGame1::Update` |
| Server, render side | `server/src/render/srv_render_options.cpp` `SrvLiveOptions::RenderOffer`, `AtRenderFrame` (from `srv_render_host.cpp` `DrawFrame`), `Render` | taken before a new frame id is drawn |
| Test hook | server.cfg `options_live_test=<turn>:<Key>=<value>[,...]`, `run_server.py --options-live-test` (direct mode, TEST ONLY) | a revision made in the server as a message |

### 3.2 The proxy: watch, revisions, post [C]

- `OptionsBoot` takes the file's stamp (last write time and size, one `GetFileAttributesExW`) **before** its read, and
  after the read makes the values it read revision 0 (`options: live: revision 0 = the values above ...`). A boot without
  a path (no Documents folder, `VP64_OPTIONS` too long) watches nothing and `LiveOptionsSet` refuses.
- `LiveOptionsPoll` runs at the top of `BeforeUpdate` on the thread that calls `ICvGame1::Update`. First call: posts
  revision 0. Then once a second (`GetTickCount`, `kLiveCheckMs` 1000): an unchanged stamp ends the look; a changed one
  reads the whole file (`ReadText`, shared read/write/delete, UTF-16LE converted); when that text counts is 3.7 (ticket 5912,
  2026-12-21; until then the first look's text counted unless the stamp moved during the read). `LiveCompare` against the
  values in force:
  - an option with no line of its own takes its default (a line commented out by hand is a change to the default, as a
    fresh start with that file would give);
  - an option whose **last** line cannot be used (Parse's rule: the last line decides) keeps the value in force, LOUD
    `options: LOUD: live: [S] K: the file's value cannot be used: the value in force N is kept (revision R ...)`, and
    Parse's warning line above it says why;
  - a changed value makes the next revision: `options: live: revision R: n change(s) read from <file>: [S] K a -> b (A),
    ...` and per option `options: live: revision R: [S] K = v takes effect <when> (group X; network game: <field>)`
    (the groups of section 2; group E says "from the next start of the game").
- A file that cannot be read (UTF-16 big-endian, locked, too large) or cannot be found keeps every value in force, with
  one LOUD line per episode; it is read again when it changes or comes back.
- Every new revision is posted whole (`kRt_Options`, on the calling thread's channel, flushed). A failed post (ring full,
  no connection) stays due and is sent at the next `Update`; a newer revision made meanwhile replaces it. Measured size:
  1,329 bytes for the 63 table rows and the text option (`test_ini_writer`, 2026-12-17), a post may carry 16 KiB
  (ipc/PROTOCOL.md 4); `kLiveMsgMax` 8 KiB.
- The order: the post is made before the Update's CALL on the same channel, and the server drains a channel's ring before
  it serves a call there (PROTOCOL.md 4, rule 1), so the server holds the revision before that Update is served.
- `LiveOptionsSet(key, value)` (any thread; for the menu of 5669) writes one line (3.3) and has the next poll put that
  value in force at once, without waiting for the second: the menu waits for the revision (`LiveOptionsValues`). Since 5912
  the value is the one given, not read back from the file (3.7). Refused (unknown option, unusable value, no file, read-only or locked
  file): false, the reason, LOUD `... NOT written ...; the value in force is kept (revision R)`.
- Not built here: the multiplayer lock of the note's 4.4 (a must-match option locked in a network game, a file edit of
  it waiting until the game ends). The message carries every option; 5669 (the menu) and 5434 decide where the lock sits.

### 3.3 The writer [C]

`EditText(text, key, value)` picks the line Parse would take for that option, in this order: its last active
`Key = value` line in any section (only the value span is replaced: the key's spelling, the spaces and an inline comment
stay; a value in quotes too; an empty value gets one); else its last commented line (`; Key = ...`, `#Key=...`) in its
home section, which becomes `Key = value` (the shipped file has one for every option); else a new line after the last
line of its home section; else the section added at the end. A commented line in another section is used only when the
home section does not exist. A text option is written in double quotes; a value with `"` is refused (Parse could not
read it back). Line ends follow the file's first line end (CRLF when it has none); a UTF-8 BOM stays; a UTF-16LE file is
written back as UTF-16LE. Before it gives the text, it parses old and new: the option must come from the file with that
value and every other option must give exactly what it gave before (value and from-the-file mark); else
`kEditCheckFailed` and nothing is written.
`WriteOption` reads the file, edits, writes `<file>.<pid>-<n>.tmp` beside it (`CREATE_NEW`, flushed), checks the stamp is
the one before the read (else once more from the read, then `kWriteRaced`), and moves it over the file
(`MoveFileExW` replace + write through). A read-only or locked file: `kWriteFailed` "cannot be swapped in (error 5: the
file is read-only or locked)", the file unchanged, the temporary file removed. The value the file already gives:
`kWriteSame`, nothing written (the file's time stays).

**A file another program holds open (ticket 5935, 2026-12-22) `[C]`.** Until then the first failed swap refused the change
(seen in 5674's SLOT 1). Windows refuses to replace a file that somebody holds without `FILE_SHARE_DELETE`: error 5, the same
number as for a read-only file or missing rights. Now:

- The swap is tried again every 50 ms for at most 500 ms; the stamp is checked before every try. Past the bound: the
  refusal and its sentence as before, the file untouched, the temporary file removed.
- **Refused at once, as before:** a read-only file (its attribute) and one this user may not replace. The latter is told from
  a held one by opening the file for `DELETE`: error 32 = held, error 5 = no rights. A full disk ends earlier, at the
  temporary file; any other error of the swap is not waited for (these two read in the code, no test).
- **Who was seen to hold the file:** one program, once: 5674's own test driver (2026-12-21, one refusal at 1010.02 s of its
  `vpproxy.log`), reading the file to watch it. How long was not logged; the same kind of read of a copy (Python,
  whole file) held it 0.06 ms (median of 2,000), 0.27 ms at most. No virus scanner or cloud-sync client was seen or timed `[I]`. So 500 ms is
  not a measured hold time: it is the longest standstill accepted for one click, and it covers such a reader many times over.
- **What the player sees** `[I: from the code, not seen in a game]`: the options page is open; after the click the whole picture
  stands still until the file is free, at most about half a second, then the box shows the new value. Past the bound the box
  goes back and the row gives the reason as before.
- **Why 500 ms, and for a run of changes.** The menu's `Set` runs `WriteOption` on the EXE's main thread (a Lua callback, 4.2), so the
  picture stands still meanwhile; the line set back to 0 after a refused switch (`proxy_live_apply.cpp` `SetBack`) runs it on
  the game-core thread, and the main thread can then wait for the live lock. "All options back to the shipped values" makes one
  call per option in a row: 500 ms each could freeze the game for half a minute. So waits less than 1000 ms apart
  share one bound; once it is used up, a held file is refused at the first try until 1000 ms pass without such a refusal.
  The bound is of the clock, so only the last `Sleep` and the last try come on top.
- A file changed during the wait goes the way of any changed file: read again once, our value put on top of the other
  program's text; changed a second time: `kWriteRaced`.
- Not covered: a program that lets nobody read the file (no `FILE_SHARE_READ`): the read before the swap fails,
  `kWriteNoFile`, at once.

Cases: `TestHeldFile` in `options/tests/test_ini_writer.cpp`, on a clock of its own (`g_swapNow`, `g_swapWait`), so none hangs
on the machine's speed. Main's writer fails 13 of its checks (`server/evidence/5935/before-main.txt`).
With the change 605/605 in x86 (clang-cl, VC9), x64, ASan x64 and ASan x86, `options_boot` 281/281 plain and ASan (GAP 5935,
2026-12-22, `server/evidence/5935/gap-results.txt`). On the real clock, a file held all the while was refused after 516 to 578 ms
beside two other jobs. Not seen in a game yet.

### 3.4 The server [C]

- `OnMessage` (the post handler, core channel; never the DLL) decodes onto the newest revision received (an option the
  message lacks, an unknown key, a value out of range or a refused text keeps the value before, one warning each; a
  truncated or foreign message is refused whole, LOUD), ignores a revision not newer than the last (revision 0, a
  proxy's boot, is always taken: a second boot in one session counts from 0 again; since 5732 the newest revision sent a second
  time is the word that a load begins, 6.5), and logs
  `options: live: revision R received from the proxy (n bytes): <changes>`. Revision 0 is compared with the server's own
  start read: equal, one line; different (the file changed between the two reads), LOUD and the proxy's are taken.
- The DLL's side takes the newest revision at its safe point: in remote mode `SrvRt::EnterUpdate` (the generated
  dispatcher of `ICvGame1::Update`, depth 0 -> 1, before the DLL's Update runs), in direct mode the core thread before
  `CallUpdate`: `options: live: revision R in force on the DLL's thread from turn T (the safe point before
  ICvGame1::Update): <changes>`. One load (`DllDue`) when nothing waits.
- The render side takes it in `DrawFrame` before anything of the frame, only for a frame id other than the last one
  drawn (a redraw keeps the revision its frame was drawn with): `options: live: revision R in force for the renderer from
  frame F: <changes>` (RNote: render.log and server.log). F is the EXE's camera frame id, so the interface (which knows
  the revision it asked for) and the picture can be matched frame by frame (D242). Two revisions between two frames:
  the frame takes the newer, and its line names every change against the revision it had.
- Revision -1 in `Dll()` / `Render()` = the server's start read (`SrvOptions()`).

### 3.5 Tests (offline) [C]

| Test | Command | Result 2026-12-17 |
|---|---|---|
| Writer, live read, message: `options/tests/test_ini_writer.cpp` (shipped file: every option set and set back, one line each; 17 hand-edited cases byte for byte; refusals; files: read-only, locked, missing, too large, UTF-16LE, big-endian; `LiveCompare`; the message's round trip, truncation, trailing bytes, magic, format, out of range, unknown key, revisions 0 to 2^32-1) | `python -I ipc/build.py --arch both --target test_ini_writer`, then `test_ini_writer.exe <scratch>` in `build/<arch>/Release/options/`; ASan: `options/test_asan.py` | MSVC x64 /W4 /WX: 513 passed, 0 failed (59 options set and set back: 58 on their commented line, 1 test value added as a line); clang-cl x64 /W4 /WX syntax clean; trees and ASan: 3.6 |
| The proxy's watch: `proxy/tests/options_boot/options_boot_test.cpp` `TestLive` (revision 0 posted once and equal to the boot's values; the one-second look; a hand edit of a group A option = revision 1 with its log lines; comments only = no revision; an unusable value kept; an unreadable and a deleted file kept with one LOUD line each; `LiveOptionsSet` and the read at the next poll; refusals incl. read-only; a refused post sent again once; a group E line; no path = no watch) | `python -I -X utf8 proxy/tests/options_boot/test_options_boot.py --scratch <dir>` | proxy toolchain (clang-cl -m32, VC9): 88/88, the negative `--expect-fail` run as expected; ASan: 3.6 |
| The wire number | `python -I proxy/tests/wire_protocol/test_wire_pin.py` | PASS, kWireProtocol 3 pinned |

### 3.6 Builds and the headless run

GAP 5668 on desk 0136, 2026-12-17 14:46-14:52 EST (#46142-#46149), `server/evidence/5668/gap.sh`, branch task-5668
41ad0360d, every step rc=0 `[L]`:
- `ipc/build.py --arch both` (x86 clang-cl -m32 with the VC9 headers, x64): `test_options` 1870/1870 and
  `test_ini_writer` 513/513 in each tree; the `--expect-fail` run of `test_ini_writer` exits 1 with one FAIL line.
- `options/test_asan.py` (MSVC /fsanitize=address, canary caught): `test_ini_writer_asan.exe` 513/513, no report.
- `proxy/tests/options_boot/test_options_boot.py` with ASan: 13/13 checks of the script; the unit 88/88 in the proxy
  toolchain and under ASan.
- `test_wire_pin.py` PASS (kWireProtocol 3).
- `server/build_server.py --config release --offline` with a copy of 5643-pin's `src-1ce8dcba5` (fingerprint matches
  `deps/dll.lock`) and a copy of 5686's release-pgo deps at cd49e5a20: OK in 123 s, the proxy too (38 s). A compile
  check: the bin carries the cd49e5a20 DLL.
- `server/tests/render/build_render_tests.py`: OK (render_host_test.exe links the render half).

SLOT 5668, 2026-12-17 14:52 EST (#46150-#46151), `server/evidence/5668/slot.sh C:/c5-64bit-work/5668/srv/bin`
(that bin: server.log `build: repo 41ad0360d dirty=0`, VP64Server.exe sha256 9d6c716b...), VP 5.5.1 test data, Continents Tiny fixed seed, direct mode, 4 turns, about 3 s each, every arm exit 0 `[L]`:
- live (`--options-live-test 2:FixSmoothWheel=0`): at turn 2 the hook made revision 1 (1,332 bytes: 3 more than the
  test's 1,329, the text option's default "[VP64] " against "x;y "), `revision 1 received ... [Extras] FixSmoothWheel
  1 -> 0 (A)`, then `revision 1 in force on the DLL's thread from turn 2 (the safe point before ICvGame1::Update)` at
  the same millisecond, before turn 2's Updates; turns 2 and 3 ran normally.
- bad (`MaxFrameRate=5000,FixSmoothWheel=0`): LOUD `[Performance] MaxFrameRate = 5000 is outside 0 to 1000: the value
  before (0) is kept`; revision 1 carries FixSmoothWheel alone.
- control (no hook): no `options: live` line.

Not verified live: the proxy's post over the real channel and the server's remote-mode safe point (`EnterUpdate`) in a
game with the proxy (needs a game place); the render thread's take at a new frame (direct mode has no renderer;
`render_host_test.exe` builds with it). Both run once 5669's menu or 5670's first consumer is tested in a game.

Sources: ticket 5668; the design note 4.1 and 4.3; the code at branch task-5668, 2026-12-17.

### 3.7 An unfinished file (ticket 5912, 2026-12-21) [C]

Before 5912 one look decided: an empty file or one cut off while an editor wrote it was taken as complete, every option
without a line went to its default for a second, and 6 of 60 was applied. The rules now, all in `LiveCheckLocked`:

1. **Two looks, by content.** A text that would change a value (or keep an unusable one, or change a from-the-file mark)
   is held and counts only when a look at least 1000 ms later finds the same text, word for word. Not by time and size: two
   contents may share both. So a finished edit acts 1 to 2 s after the save. A text that changes nothing is done with at the
   first look. After each text that is done with, one more look a second later compares its content once: a write of the
   same size within the same tick of the file system's clock leaves the stamp as it was (seen in 8 of 30 test runs before
   this rule). Limit: an editor that pauses for more than a second in the middle of a file is taken at its word, and on a
   file system whose times are coarser than a second (FAT: 2 s) a same-size write after that extra look can be missed.
2. **Empty is unfinished, for as long as it stays**: no byte but white space, control characters and a UTF-8 byte order
   mark (`BlankText`). The values stay. Anything else is a file: the promise of `docs/OPTIONS.md` (a line commented out, or
   no line, is the default) holds, also for a file of comments only, because the default file is exactly that. The format has
   no closing part, so a cut file cannot be told by its content, only by rule 1.
3. **Missing or locked: the values stay**, as before; the look after it starts the two looks anew. Deleting the file is the
   documented way back to the first settings, at the next start with the game closed.
4. **The menu's value** is put in force at the next poll as given to `LiveOptionsSet`, alone; whatever else the file holds
   follows rule 1. While the file is empty and a value in force came from it, a menu change is refused (one
   line in an empty file would become the whole file); the player reads: try again in a moment, or close the game and delete
   the file, the next start writes a new one (`OptionsBoot`: the release's set in a patch session, else the defaults). Limit: an editor that saves its older text after the click wins, as
   the last save always does.
5. **Every option alike**: must-match options and those of the next load or start pass the same place before the network
   game's hold (5.1) and the server see them. Before a load no poll runs, so `LiveOptionsBeforeLoad` waits one second and
   looks again, only when a hand edit is held; still changing then: one LOUD line, and this load takes the values in force.
6. **One LOUD line per event** (empty, missing, unreadable), not one per look.

Not changed: the start's own read (`OptionsBoot`, one read). Tests: `TestUnfinished` in
`proxy/tests/options_boot/options_boot_test.cpp`; on main a91e787e3 27 of the 275 checks failed
(`server/evidence/5912/before-main.txt`), with the change 275/275, 25 runs in a row; `test_ini_writer` 562/562 (x86,
clang-cl). GAP 5912, 2026-12-21 (`server/evidence/5912/gap-results.txt`): options_boot 275/275 and test_ini_writer 562/562 also
under ASan, the menu suite 49/49 with ASan, test_ini_writer in both ipc trees. The proxy build against
pin 90095357a: OK, 2026-12-22. Not seen in a real game yet.

## 4. The menu (ticket 5669, D426 step 4)

### 4.1 Read for the plan (lead-5669, 2026-12-18, main 92f1cf5be; nothing run)

- `[C]` **Where the proxy can open the screen by itself:** the bridge's frame Lua hook (`proxy/src/proxy_ui_bridge.cpp`
  `g_frameLuaHook`, today `ProxyLiveReload::OnFrame`): once per frame on the EXE's main thread, with the listener's state,
  whose environment is the InGame context's. `OnLuaEntry` installs the drain whenever a frame hook is set, so also with
  `ui_bridge=0`. It does not run in the front end or on the load screen.
- `[C]` The bridge's generation is not a mark for "once per game": `OnLuaEntry` also makes a new generation in the same
  InGame environment when the drain was silent. A mark in the environment itself is.
- `[C]` **The pack folder `VP64\` is flat for our delivery:** `tools/installer/build_installer.py` `stage_variant` copies the
  pack's entries as files, `check_pack` refuses an entry the pack's manifest does not name, and the removal in
  `tools/installer/install.iss` deletes the files of `VP64\` but leaves a subfolder ("left as it is"), so `VP64\ui\` would need a change
  in each; two files directly in `VP64\` need `tools/release/pack.py` only. What the launcher does with a subfolder
  was not read.
- Not known: whether the EXE goes on calling `ICvGame1::Update` while the Esc menu is open. `LiveOptionsPoll` runs there
  (3.2), so without it a menu change is taken only when the menu is closed.

### 4.2 The contract between the proxy and the screen (lead-5669, 2026-12-18)

The design both sides are written to (5734 the proxy, 5735 the screen); a change is made here first. `[I]` until built.

**Files.** `proxy/ui/VP64OptionsMenu.lua` and `.xml`, laid directly in the pack's `VP64\` folder (MC #46943), beside the server.

**Opening.** In the frame hook (4.1), on the main thread, in protected calls only:
1. The InGame environment has no mark `VP64MenuOpened`: set it, set `VP64` (below) in that environment, then
   `ContextPtr:LoadNewContext([[<pack>\VP64\VP64OptionsMenu]])` (absolute, backslashes, no extension). No file there: one
   log line, nothing more in that game.
2. The screen's Lua has run when the call returns (1.2 [L]). At load it only hides itself and registers
   `LuaEvents.VP64MenuAttach.Add(function(vp64, rec) ... end)`.
3. The proxy raises `LuaEvents.VP64MenuAttach(VP64, rec)` with `rec = { try = n }`. Tables cross `LuaEvents` by reference
   (1.1 [L]), so this is the way the table reaches the screen. The screen attaches its
   two buttons and fills `rec.ok` (true: both attached), `rec.gamemenu`, `rec.options` (booleans), `rec.retry` (true: a parent
   control is not there yet), `rec.err` (text).
4. `rec.retry`: raised again every 60 frames, at most 10 times; the screen attaches only what is missing. Anything else but
   `rec.ok` after the last try: one LOUD line. The game goes on: the options file still works.

**`VP64`**, a table of C functions and two fields. Every function answers on the main thread only; elsewhere `nil, "not_ui_thread"`.

| Name | Answer |
|---|---|
| `VP64.Contract` | 1 |
| `VP64.File` | the options file's path, for the texts |
| `VP64.GetList()` | an array of option records in the order of the installer's page, made from the option table (never a list of its own); test values (`testOnly`) and reserved rows are left out |
| `VP64.GetRevision()` | the number of the revision in force, and a second number that changes when an entry of `ineffect` may have come or gone (5834) |
| `VP64.GetState()` | `{ revision, network, values, running, off, waits, refused, ineffect }` |
| `VP64.Set(key, value)` | `true`, or `false, reason` (a sentence for the player) |

**A record** (constant while the process runs):
`key`, `section`, `title`, `help` (the help text without its value lines, paragraphs joined by a newline), `kind` (`"check"` 0 or 1,
`"choice"`, `"text"`), `default`, `shipped` (the release's option set, else the default; ServerRenderer 1), `min`, `max`, `maxbytes` (text), `choices`
(for `check` and `choice`: an array of `{ from, to, text, full }` in the help's order; `from == to` for one value, else a range that takes any whole
number in it; `text` the short caption of the installer's page, `full` the value's whole text, which `help` leaves out; a text option has none), `category` (`"switch"`, `"bugfix"`,
`"visual"`, `"gameplay"` or nil), `parent` (the key of the row it hangs under, or nil), `depth` (0, 1, 2), `group` (`"A"` to `"E"`, from `Def::live`), `mp` (`"match"`,
`"picture"`, `"unknown"`, from `Def::multiplayer`), `changeable` (false for ServerRenderer).
The rules for kind, choices, parent and order are those of `tools/installer/options_schema.py`; a test compares the two.

**The state** (asked when the screen opens, when one of `GetRevision`'s two numbers changes and while a change is waited for):
- `values[key]`: the player's value: the file's, as the proxy last took it (`LiveOptionsValues`), a number, or a string for a text
  option. The row's control shows this one.
- `off[key] = { why = "switch" | "needs", by = key }`: the option has no effect now although its own value is not 0
  or could be set: its row is greyed and says which option switches it off. It can still be changed. From `Vp64Opt::Extra` first,
  then, outside [Extras] too, from each option the row's own help names as "needs <Key> = 1" (the installer page's rule) that
  is 0, followed up the chain. `why` is "switch" when `by` is a category switch.
- `waits[key] = "load" | "start"` and `running[key]`: only for an option whose value is not yet the one the running game uses:
  group D since the last game started or loaded, group E since the process started. `running[key]` is the value the game
  still uses. This is a change that worked, not a failed one: the row shows the new value, its mark, and "this game still uses
  <the running value's caption>". (2026-12-18, on lead-5671's note #46975 for ServerFarmFields; before it, `waits` alone.)
- `refused[key] = { value, why, report }`: the running game refused this value after the file had it (2026-12-18, MC #47003: ServerUnits
  switched to 1 in the game and the server finds a fault in the unit art before the hand-over). `why` is a sentence for
  the player, `report` the report file's name or nil. The proxy writes the file's line back, so `values[key]` returns to the old value by
  itself. The entry stays until the process ends, and `Set` refuses that value with the same reason. The row says that the game refused the
  change, why, and the report's name. Source: a reader that 5731 brings; until it is merged `refused` is an empty table.
- `ineffect[key] = { running, ends, why }` (ticket 5834, 2026-12-20): the file gives the value, and the game does not use it, because the function was given
  up earlier in this process or could not take the value. `running`: the value whose behaviour the game has now (a string for a text option, 5936). `ends`: `"start"` (not before the
  next start of the game) or `"itself"` (it can end at any moment, without a change of the file). `why`: one sentence for the player. `values[key]` stays the player's value and
  nothing is written. Not there for a row that is in `off` (that says more), nor for the value that `refused` names. (The ticket called `ends` `until`, which is a word of
  the Lua language.) Source: `ProxyLive::NotInEffect` (4.7), from the proxy's memory alone: no question to the server.
- `network`: a network or hot seat game runs, or that could not be told (`ProxyLive::NetworkGame`, the question 5670's hold in the
  proxy asks: the proxy holds a value in a hot seat game too, the server does not, 5.3). Then every record whose `mp` is not `"picture"` is locked.

**`Set`** checks again and refuses: an unknown or left-out key, `changeable` false, a locked option in a network game, a value of
the wrong kind or outside the range. Then it calls `LiveOptionsSet` and nothing else. `true` means the file gives the value, not that it
is in force: the screen shows the change as taken when `GetState().values[key]` equals it. It does not wait for a higher
revision, because a value the file already gave makes none. Not there after 3 s: the row says that the game takes the change as soon as
it goes on (4.1, the open point).

**Answered by the first game run** (SLOT 5737, 2026-12-19, c5h-551-a, mods with EUI, window 1914x1051, server and proxy of 162a15638, DLL pin b44ba16e5) `[L]`:
- `ICvGame1::Update` runs while the Esc menu and our screen are open: the file had the line 0.25 to 0.41 s after the click, the proxy's revision and the applied line
  came 0.25 to 0.52 s after it (four changes of AiDrainUnordered). So the text "as soon as it goes on" is not needed in a normal game.
- The path's encoding: `LoadNewContext` takes UTF-8. With the Documents folder `Docs Tést 5737` the first form the proxy tries (UTF-8, `c3 a9` for the letter) opened the screen at try 1; the
  forms behind it (the code page, the 8.3 name) were not needed and stay unproven (slot1b).

### 4.3 The screen (impl-5735, 2026-12-18)

`proxy/ui/VP64OptionsMenu.lua`, `.xml`: the list on the left in the installer page's order and depth, the chosen option on the right with
its help, values, number or text field and "Back to the shipped value". Other than on the installer's page a choice's values
are not under its row; the row says "Set to: ...". Tests: `proxy/tests/vp64_menu_ui/` (stand-in controls made from the XML; records from
the option table through `options_schema.py` and a made-up set with every kind, group and lock): 3111 of 3111 checks in a
ready-built stock Lua 5.1.4, 16 of 16 planted faults found, 2026-12-18; the same in a Lua built from source (43 of 43, GAP 5734). First seen in a game on 2026-12-19 (below).

- `[C]` (the game's scripts and XML, read by impl-5735) No script calls `SetDisabled` on an EditBox, so the screen hides the field of a locked option.
- `[C]` One script names the third argument of an EditBox callback `enterPressedOrLostFocus`: the callback alone is no confirmation, so
  only the "Set" button writes.
- `[C]` No script calls `SetAlpha` on a Container; Button, GridButton and CheckBox have it.
- `[I]` Square brackets are markup in a label's text; option texts are shown with round ones.
- Lua tests run without a compile in the `lua51_x64.dll` of any server build: `proxy/tests/vp64_menu_ui/luarun.py`.
  `control_methods.py --assets <game>/Assets` lists which methods the game calls per kind of control (names and counts only).
- The list has each option's mark alone; the right side says more, from one table (`MORE` in the .lua, 2026-12-19, lead-5669, after the first pictures: three lines under every row were too many).
  B (roads, tiles): it can stop the picture for up to three seconds (5.6: 1.9 to 3.1 s). C: it waits while a path, an arc or a fight is shown. C says nothing of a standstill: with ticket 5801 the
  longest time between two pictures at a first switch to 1 is 86 ms (its SLOT, Tiny save, worst of three; 222 to 666 ms before; a Huge map and a slow disk not measured). D says "from the next
  game you start or load", E "from the next start of the game".
- Not said in the menu: that an option of the renderer changed in the strategic view acts when the view is closed (nothing it changes is visible there). That ServerCombat needs
  ServerUnits = 1 is said by its help and by the row: it is greyed and names ServerUnits while that is 0.

Answered by the first game run (SLOT 5737, 2026-12-19, as in 4.2) `[L]`:
- A greyed row's text dims with its button (ServerRenderer, VisibleAreaOutline, ShipsMoored); the row and the right side name the switch that is off.
- A label's height is there straight after its text is set, but it is about 9 px less than its lines take (12 px for one line, 33 for two, 74 for four, lines 21 px apart). The
  list's rows have room for that and nothing overlaps; the right side had none at its end, so the last line of the note lost the tails of its letters.
- The number field does not keep the first Esc: it closes the screen back to the Esc menu, and what was typed is not written. Digits arrive, "Set" writes the number (file, revision and
  applied line as for a click), and the row says "Set to: 5".
- The engine shows only the topmost menu screen: the Esc menu and the Options screen count as hidden while ours lies over them, and each comes back when the one above closes. Esc goes down
  one level at a time on both ways (screen, Options, Esc menu, map).
- The screen's Lua state is named by its whole path without the drive, not by its file name; over 100 characters, so the harness's Lua channel refuses it. Read the controls from InGame:
  `ContextPtr.LookUpControl(VP64MenuOpened, "DetailNote")` (the context itself has no `LookUpControl`).
- A change of BakedTileCameraRadius in play (group B, 5.5) makes the server's device objects anew, so the units' readiness is lost for 1.3 to 1.5 s, the EXE draws the units meanwhile,
  and the log has two LOUD lines (`the unit readiness was lost`, `is back`). Two of two recovered; the designed path, not a fault.
- Seen in the pictures: nothing overlaps and nothing is cut in the list; six rows of 40 px in the Esc menu, ours the last, nothing over "Exit to main menu", without the thin line that the
  game's rows have between them; our button between Cancel and Defaults, none covered. Blemishes: the title lay on the frame's upper line, the bottom buttons touched its lower
  line, the number field was black on black without a border, the question's text and buttons sat tight under its lines. Repaired in the XML the same day (the drawn lines of
  `Grid9DetailFive140` lie 42 px under the top and 40 px over the bottom); screen tests 38 of 38; seen right in a game the same day (slot3a). `SetUpdate` hands over seconds (the
  game's own `OptionsMenu.lua` [C], 5737).

Entry 4 (SLOT 5737, #51634 to #51741, 2026-12-19, the test installer a006ed77 of commit 9b6e75e0c, DLL pin b44ba16e5) `[L]`:
- *An option of the next load* (slot3a, mods with EUI): ServerFarmFields 1 to 0 by mouse. The row says "Takes effect from the next game you start or load. This game still uses: on"; after a save
  and a load by mouse from within the game the second sentence is gone, and the log has `ServerFarmFields = 0 acts from this load on`.
- *A load from within the game:* the proxy attaches the screen once more, one Lua state, one VP64 row, one button. The old screen's listener is gone `[I]`: the log has one
  `attached (try 1)` per game, and a listener that still answered would have built a second pair of buttons. Its count cannot be read (`LuaEvents.VP64MenuAttach.Count()` says 0 for the live one too).
- *The patch switched off:* five rows in the Esc menu, no button on the Options screen, no line of the menu in the log.
- *Mods without EUI* (slot3b, the stock interface): six rows, both buttons, one option by mouse and back (file, revision and applied line 0.16 to 0.27 s after the click).
- *The modpack made without EUI* by VP's Modpack Maker (slot2b) loads with no box, without the patch.
- The patch switched off and the test's way back: `vp64helper off` uses up its side files beside config.ini (`vp64-config-side.ini`, `vp64-options-side.ini`). A test that puts config.ini and
  VP64Options.ini back but not those two makes the installer's later removal leave both files as they are ("changed since the install") and keep its record in `VP64\install`. Put all of them back.
- With the patch off a new game waits at "Begin Your Journey"; its first autosave comes only after that button.

Entry 5 (START #51771 on 2026-12-19, rest #52181 on 2026-12-20, the same installer) `[L]`:
- *Modpack with EUI at 1024x768* (slot3c): the screen and the Options screen fit, our button between Cancel and Defaults, one option by mouse and back.
- *Modpack made without EUI, with the patch* (slot3d, 2554x1411): the same, and the option of the next load before and after a load from within the game, as in slot3a.
- *A refused switch* (slot3r, 4.6): ServerUnits 0 to 1 by mouse in a game started with 0, one late unit's model list moved aside. 23.5 s after the click the server refused, the file's line went back to 0 by
  itself, and the row says in red "The game refused the change to: on (default)", the reason with the unit's art name, and the report's name. A second click writes nothing. The game goes on and draws its units.

Entry 6 (ticket 5861, SLOT #52776, 2026-12-20 06:11 to 06:29 EST; proxy, server and composite of 3b29ff20e, DLL pin e90b3913f, laid over the installed release 0.1b9h2; EXE build
26577625, new Tiny games, turn 0; logs `server/evidence/5861/ui-mpkoff.txt`, `ui-m43.txt`) `[L]`:
- *Modpack with EUI, the patch switched off* as a player does it (`vp64helper off` beside VP's DLL): the proxy's log says `mode=off` and `no server is started`; mapped are the proxy and VP's own 32-bit DLL,
  no composite; no server process, no run folder, no line of the menu in the proxy's log, no word of VP64 in Lua.log; the Esc menu has the game's own rows, the Options screen no button of ours.
  config.ini, UserSettings.ini and GraphicsSettingsDX11.ini are byte for byte as before the install. Still at work: the proxy's crash guards (`GuardsWhenOff = 1`, the default); not run with 0.
- *VP's 43-civ variant, mods with EUI* (the installer chose its 43-civ pack; the 64-bit DLL is a build in the configuration `fast`): `MAX_MAJOR_CIVS` 43, one screen, six rows, all 61 options met by walking the list,
  ModelCaptureStaging 1 to 0 and back by mouse (file, revision and applied line 0.12 to 0.27 s after the click), the same screen from the Options screen.
  Not proven: a game with more than 22 civilizations in play, the 43-civ variant as a modpack, a 43-civ release whose installer lays the screen itself.

### 4.4 The proxy's side (impl-5734, 2026-12-18; compiled at pin 5e3ed4743 and tested offline; in a game since 2026-12-19, 4.3; its two suites, `test_vp64_menu` and `test_vp64_menu_ui`, run in the tiers' stage `proxytests` since 2026-12-20)

`proxy/src/proxy_vp64_menu.cpp`, entered only through `ProxyLiveReload::SetNextFrame`: with the patch off the bridge is never armed, so
nothing of it runs but one pointer store while the DLL loads `[C]`.

- The mark `VP64MenuOpened` is first `true`, then the context `LoadNewContext` returned, so the context is kept. The environment is looked
  at when its address changes and every 60 frames. Before the first `OptionsBoot` nothing is marked, so a later boot still opens the screen.
- Path encoding `[I]`: UTF-8 first; if the screen does not answer, the system's code page, then the folder's 8.3 name. An ASCII path has
  one form. The log has a line `menu: LoadNewContext(...)` for each.
- Tests (GAP 5734, 2026-12-18 07:21-07:26, 39df31108, all steps rc 0): `proxy/tests/vp64_menu` 134 of 134 checks plain and with ASan, GetList equal to
  the installer page's tree for all 59 options, 7 changed lists found; livereload 40 of 40; options_boot 133 of 133; the proxy's build with its purity
  test 98 of 98. The whole `gap_5734.sh` takes 4 min.
- `off` follows the words "needs <Key> = 1", as the installer's page. Help that says "Used only with RoadLayout = 1 or 2" does not match,
  so RoadJunction and its like are not greyed with RoadLayout 0, on either page.
- `running` for group D is our copy from the first frame of a new InGame environment: a file changed by hand during a load can count
  as already taken. For the options that the proxy's own step before a load owns (6.5, today ServerFarmFields) `RunningGame` takes
  `ProxyLive::RunningGameValue` instead, and `RefusedByGame` takes `ProxyLive::RefusedInProcess` (6.6). Connected by lead-5669 on
  2026-12-18, taken with epic 5671's merge on 2026-12-19, compiled and tested in GAP 5737 that day (143 of 143 checks plain and with ASan; GetList 61 options).

### 4.5 Delivery by both installers (impl-5736, 2026-12-18; tested in GAP 5736, 2026-12-19; installed, seen and removed in test copies in 5737's slots, 4.3)

- **The pack `[C]`.** `tools/release/pack.py` takes `VP64OptionsMenu.lua` and `.xml` from git (`proxy/ui/`) at the commit the manifest names
  as `built.tools_commit`, not from the working tree or a `bin/`, writes them with CRLF (the form of the game's own files) and names them with
  SHA-256 in the manifest's `files`. A commit without them packs as before with one line `pack: no in-game options screen: <why>`. Refused:
  one file without the other, an empty file, a commit the repository does not have, uncommitted changes in the two files.
- **Our installer `[C, by reading]`.** They lie flat in `VP64\`. `install.iss` lays every payload file, and its removal deletes every file directly
  in `VP64\`, so neither it nor `build_installer.py` changed. 5686's two packs made again are the old ones byte for byte plus the two files.
- **Shown in GAP 5736 `[C, tests]`** (2026-12-19 11:08 to 11:53 EST, commit 3bb6e0145, `tools/release/evidence/5736/gap_5736.sh`, five steps
  rc 0, no test skipped; it replaces "the install and removal test waits for the GAP"): the test installers, run silently in made-up game
  trees, lay both files in `VP64\` byte for byte as in the pack, in both forms (mods, modpack) and both variants (std, m43), and their
  removal leaves the game folder and My Games with the files they had before. Pack tests 71, `test_installer.py` 73, both forms and thin 20 passed.
  A test installer (`--test-build`) from 5686's two real takes compiles and lists both files for std and m43 with the manifests'
  SHA-256 (`.lua` 56809dee..., `.xml` 18345091...). Not shown: that installer was never run, no real game or Vox Populi folder was
  used, and the launcher is read in its source only.
- **The launcher `[C, source of Alpakinator/civ5vp-installer at aac461238, read only]`.** No change needed: it takes the file list from our
  installer's own SHA-256 rows (`crates/sources/src/patch64.rs`, `payload_file_lists`), and `crates/core/src/patch64/layer.rs` `place` copies every
  listed file beside the DLL with no filter on name or extension. A self-compiled DLL replaces only the DLL, its manifest entries and the purity
  file, so the screen stays. Its next Sync replaces `(1) Community Patch` whole, which is its removal.
- An options file that was edited, by hand or in the menu, differs from what the installer wrote even after the value is set back (a
  commented line became a live one), so the removal treats it as the player's file and leaves it `[I, by reading; 5737]`. The same rule as for a
  hand edit today; not changed here.
- A test that calls `pack.py` with a made-up 40-digit hex `--tools-commit` is now refused; one with a non-hex placeholder packs without the screen.

### 4.6 How a refused switch of ServerUnits is provoked in a test copy (impl-5737, 2026-12-18; run in a game 2026-12-20, 4.3)

Read on the branch joined with epic 5671 (a4c494315; its section 6.6 has the refusal itself). Needs no test key and no change of the product:

- `[C]` The game must have been started with ServerUnits = 0. The server reads the units' files at the first switch on and keeps the result
  (`UnitsHost::unpark`: "the database of before, checked already"), so after a start with 1 a fault laid later is never seen.
- `[C]` The check opens the game's files anew, the mods' folders first. A model list (`.fxsxml`) that is neither loose nor in a pack makes the art row
  fail (`ModelNotFound`), and one failed art row fails the opening (`evaluate`), which before the first unit bit is a refusal. A missing
  texture or clip does not: those are warnings. Nor does a unit without art rows (5080).
- So: with the map shown, the model list of one late unit that lies loose in the mods alone is moved aside, ServerUnits is switched on, and the
  file goes back as soon as the refusal is there. VP 5.5.1 has such files; `pick_unit_file` in `server/evidence/5669/inst5669.py` chooses one in 3 s
  from the copy's `cache/Civ5DebugDatabase.db` and the pack's name lists `[L: the choice, read only]`.
- `[I]` The game does not miss the file meanwhile: no unit of the last eras is on a map of turn 0.

The run is `slot3r` of `server/evidence/5669/drv5669.py`. Epic 5671's own SLOT scripts do not provoke a refusal.

### 4.7 An option that is on and not in effect (ticket 5834, 2026-12-20)

Before: a function the proxy gave up in a session said so in `vpproxy.log` alone, and the menu went on showing the chosen value as if it acted.
Now the row keeps the chosen value and its note says `Not in effect until the next start of the game. In use now: ...` (or `Not in effect at
the moment. ...`) and one sentence why, in place of the line that says when a change acts. The contract is in 4.2 (`ineffect`).

**The reader** `[C]`: `ProxyLive::NotInEffect` (`proxy_live_apply.h`), on the main thread, from the proxy's memory alone. Nothing is asked of the
server, logged, or written to the options file. `NotInEffectMark` is the second number of `VP64.GetRevision()`; it changes with the answers, without a revision.

| source | options | ends | when |
|---|---|---|---|
| route S is NOT ARMED or DISARMED: `ProxyRouteS::GivenUp()` (a part or the Combat bit refuses; no answer in time; the server did not take it; the second fight let go, or a stalled queue; a part or the server's process stopped) | ServerCombat | `start` | the state is for the EXE's process. One fight let go (5783) is not it |
| `UiBridge::OverlayOwner::NotInEffect`: the option is on, the server's pass is not ready, and the LOUD line has been said (10 s after the switch or the start; a loss longer than 2 s) | ServerPath, ServerArc | `itself` | gone in the frame in which the pass is ready, also while the overlay is still shown: then it is an ordinary wait |
| a value that a feature refused in the running game (`NOT applied`; a copy of `g_refusedAt` and the value in force, under the refusals' lock, because the apply step runs on the thread of `ICvGame1::Update`) | every option of `ProxyLive::kOptions` | `start` | until the file gives another value |
| (5936) `kWhyHeld`: a value `held` because a network or hot seat game ran, or that could not be asked (a copy of `g_heldAt`, kept with the refused ones). The menu itself locks these rows, so it takes a line changed in the file | the options of `kOptions` that are not picture only | `itself` | until the option is taken: at the next change of an option of the proxy made outside such a game, or at the next start; the end of that game alone does not end it |
| (5936) `kWhyNoPicture`: `ProxyShellOverlay::CanHandOver` is false (the composite refused or not loaded, no view mask) | ServerRenderer and the 34 rows that do nothing without the server's picture (`kGivenUpOptions`) | `start` | the boot's state; not said when the file has ServerRenderer = 0, because the next start would not bring it either |
| (5936) `kWhyMinimap`: `ProxyMinimapFog::ReaderState()` is refused | ServerMinimap | `start` | from the failed check on |
| (5936) `kWhyCannotRun`: `ProxyWheel::RefusedAtStart()`, `ProxyMinimapFog::CurrentState()` refused, `ProxyMusicState::WarSongsGivenUp()` | FixSmoothWheel, FixMinimapUnexplored, WarSongsOnly | `start` | from the failed check on |
| (5936) `kWhySweep`: `ProxyLiveEntry::LuaSweepGivenUp()` | PlotYieldsOneCrossing | `start` | from the first failed sweep on |
| (5936) `kWhyFightOption`: route S has one of the causes of the first row | QuickCombatAnimations, AirAnimationMaxSeconds, FixHitlessCityStrike, AircraftDamageSmoke | `start` | as the first row; not said when the file has ServerCombat = 0 |

**A refused title** (5936): `ProxyLive::TextNotInEffect` answers for `WindowTitlePrefix`, the one text option; `running` is then a string, the text in use.

**The mark** (5936): `NotInEffectMark` mixes the answers with an odd factor. 5834's factor was `kWhyNotCount` (8, so 3 bits an option), right for its three options
(9 bits; the refusals' count kept the other 23), but with an even factor an answer more than 10 options back would be shifted out of the 32 bits, and the screen would not be told.
No build that had 5834's factor could lose a change: none had more than three options in the list.

A chosen 0 of the functions given up is in effect, so nothing is said. Nothing is said either for a row in `off`, or for the value that `refused` names (6.6).
A new source is one row of `kGivenUpOptions`, a case in `GivenUpNow` (`proxy_live_sinks.cpp`) and one sentence in `kWhyNot` (`proxy_live_apply.cpp`,
read by `tools/export/player_texts.py`).

**Not covered** `[C: read in the code, 2026-12-20; the proxy's part again 2026-12-22]`. For these the log alone says it, as before.

The proxy knows (ticket 5936, 2026-12-22, took over the cases that stood here: a held value, a refused title, `ServerMinimap`, `FixSmoothWheel`, `FixMinimapUnexplored`,
`PlotYieldsOneCrossing`, `WarSongsOnly`, a start without the server's picture, the options of the server's fights):
- `LeaderWarThemeAtWar` and `FixMusicKeptSound` refused by the music's thread (`proxy_music_state.cpp`): no getter yet; `WarSongsOnly` = 0 whose dropped songs
  could not be put back (they stay out until the next load);
- `MaxFrameRate` and `ModelCaptureStaging` in a start without the composite. They need the composite alone, and `CanHandOver` is false also with a composite whose view
  mask cannot be written, where they do act: its answer would be wrong for them;
- the four options of the server's fights while the player has ServerCombat = 0, and the renderer's rows while the file has ServerRenderer = 0: a choice, not a failure.
  Rows whose help says "needs ServerCombat = 1" are in `off` then.

The server alone knows (a message to the proxy would be needed; none was built):
- `HiddenEmbarks`, `DeferAIDiplomacy`, `GameEventsOneCrossing`, `RoadConnectionAnyOwner`: `held` in a network game, `not yet`, `cannot be applied`
  (`srv_live_apply.cpp`);
- a group C option `held: the renderer keeps ... until the next start` and one whose server.cfg has a test's line (`srv_render_host.cpp` `NoteHandOvers`);
  the renderer's options that could not be derived again (every renderer option of that revision); `RenderFrameJobs` with a value the pool does not take;
- `FixUnknownWonderBase`: it acts from the next load (`AircraftDamageSmoke` acts at once since 5980);
- a drawing that failed and is off for this load: model effects (4791), particles (4790), the land and water step;
- `ServerCombat` switched to 1 in a running game whose trigger data could not be read (ticket 5801: `ServerCombat = 1 is not in effect, the game goes on
  playing its fights; the next switch tries again`). The proxy cannot tell it from an ordinary wait: in both route S was never asked for.

**Tests.** `proxy/tests/vp64_menu`, part 4 (`real_sources.h`): the menu's `GetState` with the product's `proxy_live_apply.cpp`, `proxy_live_sinks.cpp`,
`proxy_route_s.cpp` and `proxy_ui_bridge.cpp`, every cause made and ended, the options file compared byte by byte; nine changed sources, each must be
found. `proxy/tests/options_boot` `TestNotInEffect`, `route_s`, `ui_bridge` ("5834 owner"), and `vp64_menu_ui` ("on, but not in effect"). Evidence:
`server/evidence/5834/`.

**Tests of 5936** (2026-12-22): part 4 again, `TestGivenUpFeatures`, `TestHeld`, `TestTitle`, `TestFightOptions`, `TestNoPicture`: every cause made and ended, 78 of
the 418 checks fail on main's sources (`server/evidence/5936/red-main.txt`). `TestNoPicture` fails when a new row of [Renderer] is neither in `kGivenUpOptions` nor
known to work without the picture. Seven more changed sources, 5834's mark among them, each found. The menu's two programs pass 157 and 418 checks,
`options_boot` 281, `wheel` 143, `music_state` 294, `livereload` 40, plain and under ASan (`server/evidence/5936/gap.txt`). No game was started: nothing of 5936 is `[L]`.

**How to provoke it in a test copy.** A test proxy built with `CL=-DVP64_ROUTE_S_TEST_REFUSE_BUILD` before `proxy/build_proxy.py` (clang-cl reads `CL`; `-D`, because Git Bash makes a path of `/D...`), and
`cli.py launch --env VP64_TEST_ROUTE_S_REFUSE=effect`: route S is NOT ARMED from the start. `server/evidence/5834/gap5834.sh` builds it, `drv5834.py` runs it.
The refusal also opens the patch's own report box (VP64HelperPopup); while the game runs only a coordinator's word closes it (COMMON rule 29): ask for it with the SLOT.

**Result** `[C]` GAP 5834 (2026-12-20, 04:52 to 04:56 EST): the proxy with the purity test; `vp64_menu` 154 + 159, `options_boot` 239, `route_s` 338, `ui_bridge` 249, `livereload`
40 checks, plain and under ASan. `[L]` SLOT 5834 (04:57 to 05:09 EST, test copy with VP 5.5.1 and EUI, EXE build 26577625, 64-bit DLL and server of the pin e90b3913f, test proxy of
3f058e633, a new Tiny game): with ServerCombat = 1 in the file, the row reads in red `Not in effect until the next start of the game. In use now: off`, below it `A part of
the patch that plays the fights cannot work on this game, so the game plays every fight itself.` GetState names ServerCombat alone, and the options file's bytes stay.
Switched off by mouse: the sentence is gone within the same second; on again: it is back. The row of ServerUnits says nothing of it. Log: `server/evidence/5834/ui-slot5834.txt`.
Not seen in a game: the overlays' sentence and a refused value (offline only).

Seen beside it, not changed: the report box opens with "The 64-bit part of the patch could not run. This game goes on as the normal (32-bit) game.", which is not so for a
refusal of route S alone: the server goes on and draws (its second paragraph says it right).
Corrected 2026-12-20 by ticket 5869: that box now names only the part that stopped (`../03-dll-engine-boundary/error-report-exe-crash.md` 14).

## 5. Groups A and B take a live change (ticket 5670, D426 step 5, 2026-12-17)

The rule for every option (the ticket's acceptance): after a live change both ways, the picture (renderer: a like-for-like
capture, D164) and the game (statscmp or the feature's own state) equal a fresh start with that value. An option that
cannot be proven moves to group D with the reason written here. Marks as above.

### 5.1 The apply steps and the rules every consumer follows

- **One apply step per side, at the side's point of 5668** (section 3): the proxy right after `LiveOptionsPoll` makes a
  revision, on the thread that calls `ICvGame1::Update` (`proxy/src/proxy_live_apply.cpp`, ticket 5670 part P); the DLL's
  thread right after `SrvLiveOptions::AtDllSafePoint` takes one (`server/src/srv_live_apply.cpp`, part S); the render
  thread right after `SrvLiveOptions::AtRenderFrame` takes one, before anything of that frame is drawn (part R). Each
  step compares the revision with the one before it and calls only the changed options' consumers.
- `ProxyRtInt::ProxyOptions()` and `SrvOptions()` keep their meaning (the values of the start). A consumer that acts on
  a live value reads the values in force of its own side (`LiveOptionsValues`, `SrvLiveOptions::Dll`,
  `SrvLiveOptions::Render`) or is handed the value by its side's apply step; a value kept in a static once per process
  is replaced by one of these.
- Each consumer logs one line when it acts: `options: live: [Section] Key = v applied: <what it did> (ticket 5670)`, and
  a LOUD line when it cannot (the value in force for that feature stays, and the line says until when).
- The fresh-start rule decides what "applied" means: the feature's state after the step is the state a start with that
  value would have reached at that point (songs put back, minimap cells marked again, standing units placed again ...).
- Network game (note 4.4; the menu's lock is ticket 5669's, the sorting 5434's): until that lock exists, an option whose
  `multiplayer` field is not `kMpPictureOnly` is not applied live while a network game runs; it is held with one LOUD
  line and takes effect from the next start (the file stays the source of truth).
- Where the hold sits (ticket 5670 part S, 2026-12-17): once, in the server's `SrvLiveOptions::OnMessage`
  (`server/src/srv_options.cpp`), so the DLL's side and the renderer both see only the allowed changes; details in 5.3.

### 5.2 The proxy's group A options (part P)

Code: branch `task-5670-p` (w-5670p, 2026-12-17). Marks: `[C]` read in the code written here; `[L]` run offline (the
feature's unit test against its fake EXE image, which is the proof named below); live proof in a game: see 5.6.

**The step [C].** `LiveCheckLocked` (`proxy_options.cpp`) notes, for each new revision, the values before it (the first
pending revision's) and after it; `LiveOptionsPollAt` leaves the live lock and calls `ProxyLiveApply(before, after,
revision)` (`proxy_live_apply.cpp`) before the post, on the thread that calls `ICvGame1::Update`, at the top of
`BeforeUpdate` (before `ProxyPacing::OnUpdate`). The step keeps its own "in force" copy per option (taken from `before`
at its first call) and compares the **effective** value (`ProxyLive::EffectiveValue`: an extra's value through its
category switch, `Vp64Opt::Extra(o, id).value`, so `EnableBugfixes` or `EnableVisualAdditions` changes reach their
members), so a category switch calls exactly the members whose effective value moved. Only the changed options' sinks
run (`proxy_live_sinks.cpp`). Results: applied (`options: live: [S] K = v applied: <what> (revision R) (ticket 5670)`,
with ` (in effect X: ...)` when the switch gives another value than the key's line), handed over (a sink that hands the
value to another thread: that thread logs the applied line), refused (LOUD `... NOT applied: <why>; the feature keeps N
until the next start of the game (revision R)`). A refused value is not tried again by later revisions; the file
returning to the value in force clears that, so the next change is tried anew. `LiveStop` (a new boot) forgets all of it.

**Network hold [C].** For an option whose `multiplayer` field is not `kMpPictureOnly` (here AiUpdateTickMs,
AiSkipVisualDrain, AiDrainUnordered, PlotYieldsOneCrossing, ExperimentBriefMovement) the step asks
`ProxyPacing::LiveNetworkGame()` once per revision (the glue's `GlueMultiplayer`: a network or hot seat game; -1 when it
cannot tell, counted as a network game) and holds the change: LOUD `... held: a network or hot seat game runs (network
game: <field>; the options lock of tickets 5669 and 5434 is not built yet): the feature keeps N until the next start of
the game or a later change made outside such a game`. The next revision outside such a game applies what was held.

**Option by option [C]** (thread = the Update thread unless said):

| Option | Live entry point | What a change does (the fresh-start equivalent) |
|---|---|---|
| `[Performance] AiUpdateTickMs` (pacing option 3) | `ProxyPacing::LiveTick` -> `TickLive` | active -> another tick: the replacement answers the new seconds-per-turn from its next call (interlocked store); active -> -1: the engine utility's vptr put back, the copy's slot given the EXE's function, state off (as a start with -1); off -> on: pending, installed at the next Update with every start check; pending -> -1: off before the install. Refused when the option stopped in this load (a failed check). |
| `[Performance] AiSkipVisualDrain` (option 2), `AiDrainUnordered` (option 4) | `ProxyPacing::LiveSkip` -> `SkipLive` (both values: 4 needs 2) | decided again at the next Update as at a start (its checks, its on or off line); a queue-B ordering byte held cleared by option 4 is set back to 1 first; option 4 stopped earlier stays stopped (LOUD). Refused when option 2 stopped in this load. End-turn gate decided again (`EndTurnDecide`). |
| `[Performance] PlotYieldsOneCrossing` | `ProxyLiveEntry::LuaSweep` (`proxy_lua.cpp`) | off: the sweep's state 0 from the next call; on: a new generation, so every thread's lean cache (`t_lean`) starts empty at its next sweep, the lo/hi window reset (a start's state). Refused when a sweep failed in this load. |
| `[Performance] MaxFrameRate` | `ProxyShell::CompositeLive("max_fps")` -> composite export `VPShell_SetLive` | `VPSHELL_MAX_FPS` set (a later config reload reads the same value; put back when the composite refuses; marked in `VP64_PROXY_SET` as the proxy's own, so a later proxy load in the process passes its own option again: before 5670 a second load kept the first load's value as if a test had set it, and a value a test set, unmarked, is still kept and a live change of it refused); `g_cfg.maxFps` and the shared copy set; the target's next Present starts the new schedule (`frame cap: max_fps=N in force`) or ends it. No composite loaded: applied, nothing to do. |
| `[Performance] ModelCaptureStaging` | same, `"model_capture_staging"` -> `UnitFilter_SetCaptureStaging` | `VPSHELL_MODEL_CAPTURE_STAGING` set (a later config reload reads the same value); the render thread takes it at its next `UnitFilter_OnPresent`, between two frames (a map open in a frame keeps the record it made). |
| `[Extras] FixSmoothWheel` | `ProxyWheel::SetLive` | off: the PeekMessageW import slot given back (the thunk, if a caller kept it, passes messages on unchanged); on: the slot rewritten to the thunk if it still holds what it held before, or installed with every start check if it was off by the option; the remainder of a partial notch dropped (a start has none). Refused if another module hooked the slot since, or if the install was refused at the start. |
| `[Extras] WarSongsOnly` | `ProxyMusicState::SetWarSongsLive` (handed to the music's thread) | taken at that thread's next `GetAtWarCount` poll: off = this session's dropped songs appended after the kept ones (list count and end updated, the index and the song playing kept): the list holds the fill's songs again; a list built again since (a load) needs nothing; on = armed and the current list filtered at that poll. Refused (LOUD) when the list's vector moved or changed since the filter, when it has no room, or after a layout failure. |
| `[Extras] LeaderWarThemeAtWar` (5924, 2026-12-21) | `ProxyMusicState::SetLeaderThemeLive` (handed to the music's thread) | taken at that thread's next `GetAtWarCount(false)` poll: on = armed with the start's checks, the remembered at-war answers forgotten, so that poll is a first sight as at a start: a war that runs already plays nothing, the next one that begins does; off = disarmed, nothing written: a theme that is due (+0x40 = 1, the EXE's own request) still plays once, and the log line says so. Refused (LOUD) when a check of the image fails. |
| `[Extras] FixMusicKeptSound` (5924, 2026-12-21) | `ProxyMusicState::SetKeptSoundLive` (handed to the music's thread) | taken at the same poll: on = armed with the start's checks, a sound that is orphaned then is forgotten at that poll; off = disarmed, nothing written: what was forgotten stays forgotten (it could not be resumed), a sound kept now is left as the game leaves it, and the player's lock is never held between polls. Refused (LOUD) after the lock's layout check failed in the session, or when a check of the image fails. |
| `[Extras] ExperimentBriefMovement` | `ProxyBriefMovement::Configure` | read at every `GetMoveRate` answer: from the next walk (a walk already timed keeps its time). |
| `[Extras] FixMinimapUnexplored` | `ProxyMinimapFog::SetLive` | while off (not refused) the fog events that re-hide a plot are noted (proxy memory only, per map: `ProxyLocal::PlotGeneration`, bumped by the plot-generation calls of a load); on = `Arm` with the start's checks, then every noted plot is marked at the next 8 frames, as the fix would have marked it; off = `Disarm` (cells marked stay unexplored, as a load with the fix off also shows them). Refused when refused at the start or when the checks refuse. |
| `[Shell] WindowTitlePrefix` | `ProxyPack::SetTitlePrefixLive` | handed to the title keeper thread (under its lock): at its next tick the old prefix is taken off and the new one put on (`the game window's title "a" -> "b"`); no keeper running: one is started. |
| `[Renderer] WhiteFogMask` (proxy half) | none: **not live** | The mask texture is loaded once on the main thread with the device at boot, and the composite's model fog (`fow_models.cpp`) reads `VP64SHELL_WHITE` once at its load; switching off would have to undo the draw-object pool's mask slots and the composite's fog. Moves to group E (from the next start), reason as here (2026-12-17, `[C]`). |

**How a value crosses to the music's thread `[C]` (read 2026-12-21, 5924).** The sinks run on the thread that calls
`ICvGame1::Update`; the polls run on the thread of the music's own tick (the main thread), inside the EXE's call of
`GetAtWarCount(false)`, about once a second in a game and not during a leader screen. Everything the three music options read, write
and remember belongs to that second thread. A sink stores the value in one aligned LONG per option with `InterlockedExchange`; the
poll takes it with `InterlockedExchange(.., -1)`, before its own work. So no lock is needed, a value is taken once, and of two
changes between two polls the newest wins. Outside a game no poll runs: the value waits for the first one, which arms from the
boot's value and takes the live one right after. A refusal is known only to the music's thread: the log says it, the menu does not (4.7).
The menu's value (`LiveTakeAskedLocked`, at the next poll) and a hand edit (`LiveCheckLocked`, after two equal looks a second
apart, 3.7) both end in `LiveTakeLocked` and the one `ProxyLiveApply`, so every sink is reached the same way `[C]` (5912's code read
2026-12-22) `[L]` (options_boot, the two music options edited by hand).

**5924's offline runs `[L]`** (GAP 5924 of 2026-12-22 02:33 to 02:40 EST, branch at 2be860d69 with main ef86957e5, 4 jobs, 293 s in all;
`server/evidence/5924/gap5924.sh`): against main's source music_state, options_boot (274 of 281) and test_options (2020 of 2025) fail in
this ticket's checks only; with the change music_state 286/286 and options_boot 281/281, plain and under ASan; test_options 2025 passed on
x86 and x64, options ASan 562, the installer schema OK, vp64_menu 22/22, the fail-first runs of 5549 and 5874 OK, the whole proxy builds.
No live game check was made (not required: 5549 and 5874 proved the keys live at 1).

**Offline proof `[L]` (2026-12-17, branch task-5670-p, proxy toolchain clang-cl -m32 VC9 and MSVC x86 ASan):**
`proxy/tests/options_boot` (TestApply: every option both ways reaches its sink with the effective value; companions of
options 2/4; extras through their switches; the handed line; other parts' options call nothing; the title; refusals,
no retry, retry after the file returns; network hold, -1, the later apply; a new boot forgets) 133/133, script 13/13
with ASan; `pacing_unit` 846/846 (TestTickLive, TestSkipLive: both ways and the refusals, on both build layouts);
`wheel_test` (TestLive) 9/9 script; `music_state_test` (TestWarSongsLive: the put-back holds the fill's song set, kept
first, index kept; the refusals) 10/10 script; `minimap_fog_test` (CaseLive: off, re-hide, switch on equals the fix on
from the start in every cell byte and the box; generations; refusals) 15/15 script. Commands: runbook 2 (the scripts'
own `--scratch <dir>` lines). The composite's export: `shell/tests/test_max_fps.py`
`test_live_set_by_the_proxy_entry_point`, `test_live_model_capture_staging_is_taken` (test_host `--set-live
KEY=VALUE@S`): 10 passed with the rest of test_max_fps (plain shell build), and `test_proxy_rt.py --asan` 359/359 incl. shell_unit 624/624 (CompositeLive against a stand-in), GAP 5670 of w-5670p 2026-12-17 16:09-16:15 (#46199-#46203), proxy build sha256 e8f2088c..., composite 3a1b7cfb... of task-5670-p eb9be5d91.

**Live proof** `[L]` (2026-12-17, lead-5670's SLOT on c5h-551-b, save S5670LIVE, VP 5.5.1, Steam EXE 26577625, the proxy of
repo 549be03fe plus part P (dirty), dll_pin 1ce8dcba5, release build of 18:05 EST, ServerRenderer = 1): `drv_p.sh live`
(game started 18:14, every part P option changed to its other value one at a time while the game ran, then back) and `drv_p.sh
fresh` (a new load at 18:27 with the B values in the file), then `an_p.py`: **11/11 PASS**. Each check:
- AiUpdateTickMs 0 -> -1 -> 20 -> 0: the vptr is put back at -1. The start's own install line for 20 appears live and at the fresh load.
- AiSkipVisualDrain and AiDrainUnordered (1/1 -> 0/1 -> 0/0 -> 1/0 -> 1/1): every live decision block is the block a start prints
  with the values then in force:
  - 0/1 gives "option 2 off" plus option 4's "not used" warning; 0/0 gives "option 2 off" alone; 1/0 gives "option 2 on" plus "option 4 off".
  - 0/0 equals the fresh load; 1/1 equals the first load.
- MaxFrameRate 0 -> 30: "max_fps=30 in force" live and fresh, with median rates of 30.0/s live (59 one-second samples) and 30.0/s fresh (46).
  Going back to 0 logs "frame cap off".
- ModelCaptureStaging 1 -> 0: the render thread logs "model_capture_staging=0 from this frame". The fresh load has the proxy's
  `VPSHELL_MODEL_CAPTURE_STAGING=0` line and no staging line from the model filter (that line is printed only at 1).
- FixSmoothWheel and FixMinimapUnexplored 1 -> 0 -> 1: the slot is given back and re-pointed, the fix goes off and on again, the same
  as the fresh load and the first load.
- WindowTitlePrefix: the live title and the fresh title are both "[T5670] Sid Meier's Civilization V (DX11)".
- PlotYieldsOneCrossing and ExperimentBriefMovement: the applied lines only. Their state equality is the offline proof above.
- WarSongsOnly 0 -> 1 (EnableVisualAdditions = 1): equal only in a weak sense. The 5548 filter's own guard switched the extra off
  for the session, live and at the fresh load, for the same reason: "the peace list's entry N: its script id is not in the
  registry's script map; nothing written". N was 28 live and 43 fresh, because the list is shuffled at each start. The edit back
  logged "nothing to put back". The filter and its put-back are therefore proven offline only (`../02-exe-internals/exe-audio.md` 15.8.6).

The first `an_p` pass gave 7/11. All four failures were in the checker or the driver, none in the product:
- `drv_p` copied the composite log from `Logs/VP64`, but the running game's log is `Logs/shell_composite.log`. The log is renamed
  `shell_composite.<date-time of the close>.log` when the game exits. The p-* snapshots were rebuilt from the rotated live log,
  cut at each copy's time (a note file in each folder).
- `an_p` expected an option-4 line when option 2 is off.
- `an_p` expected a staging key in the composite's config line. Staging is an environment value, not in that line.
- `an_p` had no case for the filter's own refusal.

All four are fixed (2026-12-17). The summary is `proxy/evidence/5670/live-2026-12-17.txt`. Not run since: a second live pass with
the corrected driver.

### 5.3 The DLL thread's options (part S)

Built 2026-12-17 on branch `task-5670-s` (worker w-5670s). Marks: `[C]` read in the code and checked by the offline tests
named; `[L]` seen in a run (the SLOT below); `[I]` inferred.

**The apply step** `[C]`. `SrvLiveOptions::AtDllSafePoint(turn, ctx)` (`server/src/srv_options.cpp`; callers
`remote/srv_rt.cpp` `EnterUpdate` and direct mode's `srv_main.cpp` `CoreThread`, both now pass the DLL's game context)
takes a revision and calls `SrvLiveApplyDll(before, after, revision, turn, ctx)` (`server/src/srv_live_apply.cpp`, DLL
free; the DLL-facing half is `srv_live_apply_dll.cpp`). It keeps the value each consumer acts on (the first call takes
the start values, `before`), and calls only the consumers whose value differs (`SrvLiveApply::Choose`). The value of an
extra is its `Extra()` state, so a change of its category switch (EnableGameplayChanges, EnableVisualAdditions) reaches
it too. Lines: `options: live: [S] K = v applied: <what>; revision R from turn T (ticket 5670)`; LOUD `... not yet:`
(retried at every safe point), LOUD `... cannot be applied:` (never possible in this process, not tried again);
`... waits for the first safe point of the next game turn` (DeferAIDiplomacy); `... the waiting change is withdrawn`.
While a consumer waits, `DllDue()` stays true so the next safe points call the step again.

**The network hold** `[C]` (lead-5670's form, 2026-12-17): `SrvLiveOptions::NoteNetworkGame(ctx)` runs on the DLL's
thread before every top-level `ICvGame1::Update` (before `DllDue`), and asks `ICvPreGame1::isNetworkMultiplayerGame` at
most once a second and at once when a revision waits; `SrvLiveOptions::NetworkGame()` reads the answer (any thread).
Hot seat is one machine and is not held. While a network game runs, `OnMessage` gives every option (text options too)
whose `multiplayer` field is not `kMpPictureOnly` the value of the revision before it (`SrvLiveApply::HoldNetworkChanges`),
with one LOUD line `revision R from <via>: n option(s) held while a network game runs: from the next start (or as soon as
no network game runs): [S] K a -> b, ...`; so the DLL's side and the renderer (`RenderOffer`) see only picture-only
changes. Revision 0 with the game type not asked yet counts as no network game (it equals the start read); any other
revision with the type unknown is held. When the network game has ended, `NoteNetworkGame` puts the held values in force
as a revision of their own (same number; `the options held while a network game ran take effect now`): the DLL's next
safe point and the renderer's next frame take them. The apply step keeps a second guard (its own hold, the same rule)
for a revision decoded before the game type changed.

| Option | Consumer, what "applied" does | Fresh-start rule |
|---|---|---|
| `[Performance] HiddenEmbarks` | `SrvHiddenEmbark::ApplyLive`: the export `VP64HiddenEmbarkControl` called again with 0/1 (the DLL asks `s_bOn` at every embark call); the line names the switch read back and the side table's size | On: from the next embark, as a start with 1 (the side table is empty while off). Off: every embark posted as stock; entries held back before stay until their unit comes into view and are then posted with the true state (the DLL's flushes ask `s_pending`, not the switch: `VP64HiddenEmbark.inl` `OnMove`, `OnPlotVisible`, `Sweep`) `[C]`, so a watching human sees the stock picture; the side table is never game state. A DLL without the export: 1 cannot be applied (LOUD), 0 has nothing to do. |
| `[Extras] DeferAIDiplomacy` (and `EnableGameplayChanges`, its switch) | `SrvDeferAIDiplomacy::ApplyLive`: `VP64DeferAIDiplomacyControl` called again with the `Extra()` state, at the first safe point of the game turn after the one the change was seen in (a game starts or loads only at a turn's start: every AI turn of one turn sees one value) | Off with contacts queued: they open at the human's next turn start, since the drain runs whatever the switch (deferred-ai-deals-spec.md 7.2 item 7), as after a load of a save holding them; on: from the next AI turn `[C]`. |
| `[Performance] GameEventsOneCrossing` | `SrvRemoteLua::OneCrossingLive` (`remote/srv_remote_lua.cpp`): `s_iOneCrossing` switched only while no args object of either way is alive (new counters: `LocalArgs` constructed/destroyed, the old way's `CreateArgs`/`DestroyArgs`), else retried at the next safe point; on with a proxy that sent no Lua bridge version: cannot (LOUD; a start with 1 would stop with `lua_bridge_version`) | Every args object is raised and destroyed the way it was made; from the next `CreateArgs` every raise goes the new way, as in a start with that value `[C]`. |
| `[Extras] RoadConnectionAnyOwner` (and `EnableVisualAdditions`) | `SrvSetRoadConnectionAnyOwner` (the feed's value, was a static read once) and `SrvRemoteFeed::RetakeConnectionAnyOwner(ctx, on, &changed)`: every plot of the table with a layout seen and a plain route (state 0/1) gets flags bit 5 as `OnPlotStateChange` gives it now (on: `IsTradeRoute(p)` for p 0..63; off: cleared, no DLL call); a changed record is marked | The records equal those a layout with the new value gives (test below). **What the render side receives:** the changed plots in the next `SrvFeed::Drain` batch's `changedPlots`, each record's `flags` bit 5 (`kPlotFlagConnectionAnyOwner`) flipped and nothing else; the road producer (`srv_extra_roads.cpp RoadMapFromTable`) reads that bit. No table yet: nothing to retake (the first snapshot's layouts carry the bit); no map with the value on: retried. Picture-only: never held. |

**Offline tests** (2026-12-17, branch `task-5670-s`, workstation, clang-cl x64; the ASan runs in the GAP below):

| Test | Command | Result |
|---|---|---|
| The apply step: `server/tests/live_apply/test_live_apply.cpp` (Choose and the values of extras; only changed consumers called, the line; the first call's start values and a revision 0 that differs; network hold, one LOUD line, applied when the game type is 0, the type unknown held, withdrawn, held again; a retry until applied; a refusal not tried again; DeferAIDiplomacy at the next turn, withdrawn and seen again, held then applied; `HoldNetworkChanges` with every option changed at once: must-match and unknown held with value and mark, picture-only passed, the text option by its field, names, a short buffer) and its negative run (`-DLIVE_APPLY_TEST_INJECT_FAIL` must exit 1) | `python -I server/tests/live_apply/run_live_apply_test.py [--asan] --out <dir>` | 49 passed, 0 failed; negative exits 1 `[C]` |
| `server/tests/hidden_embark` (+ a fake `VP64HiddenEmbarkControl` in the test EXE: ApplyLive without the export, 1 refused and 0 nothing to tell; with it, called again with 1 and 0, the switch read back, 5 held back named) | `python -I server/tests/hidden_embark/run_hidden_embark_test.py [--asan] --out <dir>` | 34 passed, 0 failed `[C]` |
| `server/tests/defer_ai_diplomacy` (ApplyLive without the export; with the fake, off then on, the queue counters and the drain sentence) | `python -I server/tests/defer_ai_diplomacy/run_defer_ai_diplomacy_test.py [--asan] --out <dir>` | 36 passed, 0 failed `[C]` |
| `server/tests/feed/test_remote_feed.cpp` `TestRetakeConnectionAnyOwner` (laid out off, retaken on: the bits of the connection plots, none on a plain road, a pillaged road and a plot without a layout not asked, the river bit kept, marked for Drain; the records then equal `OnPlotStateChange` with the value on (the fresh-start rule); again: nothing changed; off: cleared with no DLL call; no map on: -3; wrappers balanced, no unmodelled DLL call) | `python -I server/tests/feed/run_remote_feed_test.py --src <fork tree> [--asan] --out <dir>` | 422 checks passed, 0 failed; negative run exits 1 `[C]` |

**Proofs in a game, direct mode** (`server/evidence/5670/slot_s.sh`): for each option and both ways, L = a start with v0
and `--options-live-test T:Key=v1` to turn M, F = a start with v0 to turn N `--save-out` (written after the loop, when the
turn has just become N: the point where L's change takes effect, the first safe point of turn N) then `--load` with an
options file of v1 to M; `tools/d10/statscmp.py L F --from-turn N+1`. DeferAIDiplomacy's hook is at N-1 (applied at the
first safe point of N). The base arms check the save and load itself: S0 straight to M against F0 = B0's save of N
loaded to M. Two findings about that control `[L]`, 2026-12-17: (1) from turn N the two differ, IDENTICAL from N+1: the
rows the DLL labels turn N are partly written at the end of turn N-1, before the save, so a loaded game lacks them (89
MapPlotsState rows of turn 3 among others); hence `--from-turn N+1`; (2) with M = 15 S0 and F0 differ from turn 14
(MapPlotsState: a city plot owned by Sweden in one, England in the other; MilitarySummary and WorldStateLog at 15), a
save-and-load divergence of this build itself, not of any option: the proofs use M = 12 and add the controls
L = S0 (the options leave the game alone here) and F = F0.

SLOT 5670 part S, 2026-12-17 16:03-16:07 EST (desk 0136 #46188-#46198), bin `C:/c5-64bit-work/5670/s-w/srv/bin` (server.log
`build: repo 0cb12470a dirty=0 dll_pin 1ce8dcba5`, VP64Server.exe sha256 `7e2b574a...`; DLL: 5686's release-pgo deps at
cd49e5a20, which has both exports), VP 5.5.1 test data, Continents Tiny fixed seed, N = 3, M = 12, 35 arms, every arm
exit 0, about 3 s each `[L]`:

| Option | L, the line at its safe point | L = F from turn 4 (both ways) | Controls L = S0, F = F0 | Feature's own state at the end, L vs F |
|---|---|---|---|---|
| base | - | S0 = F0 IDENTICAL (14 tables, 1,273 rows) | - | - |
| HiddenEmbarks | turn 3: `applied: told the DLL on (it reads on) ... held back now: 0`; off: `... the 0 embark(s) held back before stay held ...` | IDENTICAL, IDENTICAL | IDENTICAL x4 | `hidden-embark: on/off (source: the server)` line equal; calls 0 (no graphics in direct mode) |
| DeferAIDiplomacy (+ EnableGameplayChanges) | hook turn 2: `waits for the first safe point of the next game turn`, then turn 3: `applied: ... told the DLL on (it reads on; in effect in this game: yes)`; off likewise | IDENTICAL, IDENTICAL | IDENTICAL x4 | `defer-ai-diplomacy: on, in effect yes; queued 0` equal (autoplay: no human to queue for) |
| GameEventsOneCrossing | turn 3: `applied: a GameEvents raise crosses once (kRtE_LuaRaise) from the next raise (was not read yet; no args object alive)`; off likewise | IDENTICAL, IDENTICAL | IDENTICAL x4 | no remote script system in direct mode |
| RoadConnectionAnyOwner (+ EnableVisualAdditions) | turn 3: `applied: ... nothing to take again: the feed is off (no renderer in this server)` | IDENTICAL, IDENTICAL | IDENTICAL x4 | no feed in direct mode |

GAP 5670 part S, 2026-12-17 15:56-16:02 EST (#46182-#46187), `server/evidence/5670/gap_s.sh`, branch task-5670-s
0cb12470a, every step rc=0 `[L]`: `build_server.py --config release --offline` (107 s); live_apply 49/49 with the
negative run and MSVC ASan (canary caught); hidden_embark 34/34 and defer_ai_diplomacy 36/36 each with ASan;
run_remote_feed_test 422/422 with its negative run and ASan; the other builders of the touched files
(`tools/exebuild/compiled_by.py`): run_rt_ring_test 10/10, test_luacrossing_server 15/15 (ASan included),
run_gamefolder_test 108/108 (ASan included), build_render_tests OK.

What direct mode cannot show `[I]`: all four options leave the game's state alone by design in this setting. Direct mode
has no graphics, so the DLL posts every embark (`posted without graphics`) and HiddenEmbarks holds nothing back; AI
autoplay has no human, so DeferAIDiplomacy queues nothing (`in effect in this game no`); GameEventsOneCrossing acts only on
the remote script system (remote mode); RoadConnectionAnyOwner acts only on the feed (off without a renderer). The direct
runs prove that the change reaches each consumer at the right point with the right line and that the game equals a fresh
start; the feature's own effect after a live change is proven by the offline tests above. Not verified live: the same in
remote mode with the proxy (a game place: an embark held back and flushed after a live switch-off, a queued contact
opened after a live switch-off, a raise counted the new way, a connection plot redrawn).

### 5.4 The renderer's options: one re-derivation, one apply (part R) [C]

Code at branch task-5670-a (2026-12-17): `server/src/render/srv_render_host.cpp` (`ParseHostConfigWith`,
`ApplyRenderLiveOptions`, `HostSceneOpts`, the call in `DrawFrame`), `srv_render_scene.cpp/.h` (`SceneLiveChange`,
`Scene::applyLiveOptions`; the farm producer's pillage rule), `units/srv_units_scene.cpp/.h` (`SceneUnits::liveOptions`).

- **Where.** The render loop calls `LiveOptionsBeforeFrame` before it forks the frame's units job (`forkFrameJobs`) and
  before `DrawFrame`: `SrvLiveOptions::AtRenderFrame` (5668), then, when the renderer's revision differs from the one the
  scene was last brought to, `ApplyRenderLiveOptions`. So nothing forked runs while the options change and the frame is
  begun once, with the new values (re-review finding 1: a join inside `DrawFrame` made the draw begin the units twice).
  A failed re-init returns false and the loop takes the rebuild path. A revision that changes no
  option the renderer derives anything from (`kRenderLiveIds`) does no re-parse. One line per
  revision: `options: live: revision R brought to the renderer before frame F in N ms: <what was done> (ticket 5670)`, and
  one per changed renderer option: `options: live: [S] K = v applied: <the same> (ticket 5670)`.
- **The same values a fresh start derives.** Every option-made value of the host (the road layout and its choice, the
  farm fields under routes, the pillage rule, the fight options, the wonder placement, the model store) comes from
  `ParseHostConfig`, which now reads its options through `ParseOpts()`: `SrvOptions()` at the start, the live values in
  `ParseHostConfigWith`. The live apply runs `ParseHostConfig` again with the server.cfg lookup of the start parse (kept;
  the product's is a capture-free lambda over server.cfg), so a server.cfg test key that overrides an option wins exactly
  as at a start, and the globals then hold what a start with those values holds. The options of groups C and E keep the
  start read's values in that re-parse (C is ticket 5671's hand-over; E acts from the next start), so
  `QuickCombatAnimationsState` still sees the start's `ServerUnits`/`ServerCombat`. `BakedTileCameraRadius` follows the live
  value when the start's came from the option (no `render_bake_radius` line). `RenderFrameJobs` reaches the server as the
  `render_frame_jobs` line the proxy writes from the start's value (`proxy_rt.cpp RenderFrameJobsLine`); while that line
  is the proxy's (absent for -1, else the start's number) the live value takes its place.
- **What is compared.** `SceneOptions` before (the host's `HostSceneOpts` as they stand) and after the re-parse, the road
  choice slot before and after, and the effective states (`Vp64Opt::Extra`) of the unit extras and VisibleAreaOutline,
  give a `SceneLiveChange`; nothing else is touched.
- **A re-parse that fails** keeps the values before (LOUD) and is not a lost device; only a failed re-init of the scene
  returns false from `DrawFrame` (the rebuild path). The re-parse runs on the render thread, the thread that reads the
  `g_*` values it writes (scene options, the recorder's database lambda) [I from the code].
- **Fight options** (QuickCombatAnimations, AirAnimationMaxSeconds, FixHitlessCityStrike; group A "from the next fight"):
  `SceneUnits::liveOptions` stores them and applies them at the first frame begin (`beginHead`) with no fight PLAYING
  (`FightClock::playing()`), exactly as the per-load set-up does (`setQuickCombat`, `setHitlessCityStrike`, `setAirCap`);
  a fight that plays keeps the values it started with (it would have, in a session started before the change). After 60 s
  of waiting one LOUD line says so; the change still waits for a frame with none playing (never applied under a fight).
  Lines:
  `units: live: the fight options wait until the n fight(s) playing now end` and `units: live: fight options in force from
  the next fight: ...`.
- **Unit extras** (FixUnitPlacement, GarrisonVisible, ShipsMoored, FixAirBases, AirInterceptPatrol, AirRebaseFlight,
  PerimeterGarrisons): the extras module of the start is kept even with none in effect (it was dropped before), and every
  extra not in effect is fed each batch through `UnitsExtras::track` (UnitsCore, after `onBatch`), so it keeps the
  history a session started with it on would have: FixAirBases' cargo (`kUnitCarrierChanged`), AirInterceptPatrol's
  patrols (`kUnitActivityChanged`), AirRebaseFlight's rebases (`kUnitRebased`). A live change configures that module again
  (`configure(values, ServerUnits of the start)`) and drops the drawing renderer, so it opens again at the next draw with
  the placement source of the extras in force (as after a device loss). Every other use of the module stays behind
  `anyOn()`, so with none in effect nothing runs and the `units extras totals:` line is not written, as before. Review
  finding R2 of 2026-12-17 (the module made new had no history) is fixed by this. Test: `test_units_extras live_track`.
  At a switch-on the module calls `UnitExtra::settle()` after configure (only on a later configure, not the start's):
  a transition kept while off is not played minutes late. AirInterceptPatrol: an order given while off is on its ring at
  once (a load's setup send gives the same), a stop given while off is parked; AirRebaseFlight: a rebase made while off
  has landed (no flight). FixAirBases' cargo is plain state and needs none. An extra that failed earlier in the session
  stays off when the values are taken again (a configure no longer revives it). Re-review findings 2 and 3 of
  2026-12-17; tests `test_air_intercept_patrol intercept_live_settle`, `test_air_rebase_flight rebase_live_settle`.
- **AircraftDamageSmoke: group A since ticket 5980** (2026-12-22; it was A, then D by 5670). A switch on opens the extras'
  particle scene in the trigger stream that is open (`UnitsHost::openExtraParticles`, `TriggerStream::openExtraParticles`);
  the stream, its tap, route S and running fights are not touched. Off stops the trails at once; on again uses the kept
  scene. With `ServerCombat = 0` a LOUD line says that it needs `ServerCombat = 1`, and that switch opens the smoke with the
  stream. Why D was wrong: extras-units.md 4989.6. *(Replaces 5670's "drawn from the next load": a load inside the game
  opens nothing again while the database is unchanged, so the smoke came only at the next start of the game.)*
- **VisibleAreaOutline**: `Scene::configureExtras(values, fog)` again (made, configured or dropped as at a start).
- **RenderFrameJobs**: the pool is stopped and joined between frames and made again with the new size by the terrain's
  re-init (init decides record ahead by the pool's size, so the re-init goes with it).
- **What hangs on the scene's objects** (the recorder's overlay wrapper `h.recOvl`, `RecorderAfterInit`, the TEST ice file
  source) is let go before the terrain re-init and hooked again after it (`AfterSceneInit`, shared with `CreateDevice`):
  review finding R1 (a use-after-free with the recorder on) fixed. The new overlay wrapper's counters start at 0, so a
  recording's overlayRefused/overlayStale totals leave out the frames before a live re-init (as after a device rebuild;
  TEST ONLY, not changed).
- **Network game**: the hold of 5.1 sits in `SrvLiveOptions::OnMessage` (part S), before the render side is offered a
  revision, so the renderer never sees a held value.

### 5.5 Group B: the scene takes its options again (part R) [C]

- **The path.** A change of what the terrain draws from (the road layout or its choice: RoadLayout, RoadJunction,
  RoadJitter, RoadClearance, RoadConnectionLook, RailConnectionLook, FixPillageAtOnce; FixFieldsOverRoads; the bake radius;
  RenderFrameJobs) takes the device-rebuild path of `Scene::init` without a new device: the road producer and the farm
  producer are dropped when their input changed (`init` makes them again from the new options, and the kept field's
  re-apply hands them the world, as at a load: `applyField` -> `setWorld`, which reads the plot table again), every device
  object of the scene is released (`releaseDevice`) and made again on the same device (`init(dev, ctx, next)`), and the
  kept field is re-applied ("terrain: re-applying the kept field"), so the residency bakes every tile again with the new
  inputs. A failure of that init returns false from `DrawFrame`: the host's lost-device rebuild makes the scene again.
- **The farm's pillage rule** is now taken when the producer is made, from the renderer's values in force
  (`SrvLiveOptions::Render`), not once per process (`FarmFieldsProducer::pillageAtOnce`'s static stays only for a producer
  made without the option, the tests).
- **WonderPlacement, ModelStore**: `Scene::configureModels` again with the new `ModelsOptions` (its wonder switch was built
  to turn on and off; `ModelsScene::configure` sets the keep or store on the layer again). Switched on, the store holds what
  is seen from the change on, as after a load. `Scene::modelsFeed` now keeps the cities table (kinds 4-6) also while
  WonderPlacement is off (it returned before), so switched on live it has the table a load with it on has (review R3).
- **FixUnknownWonderBase -> group D** (2026-12-17, [I] from the code; `LiveNeutralWonders` now reads the renderer's
  values in force at each load, with a line when the value changes, so the change does act at the next load): its load-time pass (`liveterrain` LoadIn::
  neutralWonders, the first job of a load) writes into the kept field; switched off live, the field the EXE gave cannot be
  had back without a load, and switched on, the pass belongs to the load's first job. The renderer logs
  `LOUD: options: live: [Extras] FixUnknownWonderBase = v: acts from the next load (group D ...)`. The option table's group
  and docs/OPTIONS.md change with the hand-back (pinned counts in `test_options`).
- **RoadConnectionAnyOwner** is part S's (the plot records the DLL's thread writes); the roads follow the plots it marks
  changed through the feed (`RoadLayoutProducer::onBatch` reads the whole table again on changed plots).
- **Not done**: the scene recorder's render_config (TEST ONLY) still records the start's option-made values.

### 5.6 Option by option: result and proof

| Option | Group | Part | Applied by | Proof (run, date, result) |
|---|---|---|---|---|
| `[Performance] HiddenEmbarks` | A | S | `SrvHiddenEmbark::ApplyLive` (the export again) | SLOT 5670-S 2026-12-17: L = F both ways IDENTICAL from turn 4, the DLL reads the new value back `[L]`; flush after switch-off: code `[C]`; not seen live in remote mode |
| `[Extras] DeferAIDiplomacy` | A | S | `SrvDeferAIDiplomacy::ApplyLive`, next game turn | same SLOT: IDENTICAL both ways `[L]`; queue drain after switch-off: spec 7.2 item 7 `[C]`; not seen live with a human |
| `[Extras] EnableGameplayChanges` | A | S | through DeferAIDiplomacy's `Extra()` state | same SLOT (the DA arms change both) `[L]` |
| `[Performance] GameEventsOneCrossing` | A | S | `SrvRemoteLua::OneCrossingLive`, between raises | same SLOT: IDENTICAL both ways (inert in direct mode) `[L]`; the remote raise path after a switch: code `[C]`, not seen live |
| `[Extras] RoadConnectionAnyOwner` | B | S | `SrvSetRoadConnectionAnyOwner` + `SrvRemoteFeed::RetakeConnectionAnyOwner` | test_remote_feed `TestRetakeConnectionAnyOwner` (records equal a fresh layout) `[C]`; same SLOT IDENTICAL (feed off) `[L]`; the redraw in a game: part R / not seen live |
| [Performance] AiUpdateTickMs | A | P | `ProxyPacing::LiveTick` (Update thread) | offline 2026-12-17 `[L]`: options_boot TestApply 133/133, pacing_unit TestTickLive (846/846 with ASan script); live 2026-12-17 `[L]` c5h-551-b: 0 -> -1 -> 20 -> 0, the start's install line for 20 live and fresh: PASS (5.2 Live proof) |
| [Performance] AiSkipVisualDrain | A | P | `ProxyPacing::LiveSkip`, decided at the next Update | offline 2026-12-17 `[L]`: options_boot, pacing_unit TestSkipLive; live 2026-12-17 `[L]` c5h-551-b: each decision block as a start's with the pair then in force; 0/0 = fresh, 1/1 = the load: PASS |
| [Performance] AiDrainUnordered | A | P | `ProxyPacing::LiveSkip` (byte set back first) | offline 2026-12-17 `[L]`: options_boot, pacing_unit TestSkipLive; live 2026-12-17 `[L]` c5h-551-b: as AiSkipVisualDrain (same run): PASS |
| [Performance] PlotYieldsOneCrossing | A | P | `ProxyLiveEntry::LuaSweep` (new generation: empty lean caches) | offline 2026-12-17 `[L]`: options_boot; live 2026-12-17 `[L]` c5h-551-b: applied lines 0 -> 1 -> 0 (state equality: offline): PASS |
| [Performance] MaxFrameRate | A | P | `VPShell_SetLive("max_fps")`, the next Present | offline 2026-12-17 `[L]`: options_boot; shell_unit (CompositeLive with the stand-in's VPShell_SetLive: taken, refused out of range with the environment put back, a test's value kept and refused) 624/624 with ASan; test_max_fps live cases passed (GAP 2026-12-17, 10/10 of the file); live 2026-12-17 `[L]` c5h-551-b: 0 -> 30, in force live and fresh, median 30.0/s both, off line back: PASS |
| [Performance] ModelCaptureStaging | A | P | `VPShell_SetLive("model_capture_staging")`, the next Present | offline 2026-12-17 `[L]`: options_boot; shell_unit 624/624; test_max_fps live case passed (GAP 2026-12-17); live 2026-12-17 `[L]` c5h-551-b: 1 -> 0 from the next frame; fresh: the environment line, no staging line: PASS |
| [Extras] FixSmoothWheel | A | P | `ProxyWheel::SetLive` (import slot) | offline 2026-12-17 `[L]`: options_boot, wheel_test TestLive 9/9 script; live 2026-12-17 `[L]` c5h-551-b: 1 -> 0 -> 1, given back / thunk again, as the fresh load and the load: PASS |
| [Extras] WarSongsOnly | A | P | `ProxyMusicState::SetWarSongsLive` -> the music thread's next poll | offline 2026-12-17 `[L]`: options_boot, music_state TestWarSongsLive 10/10 script; live 2026-12-17 `[L]` c5h-551-b: equal to the fresh load only as the 5548 guard's refusal in both (script id not in the script map); the filter path live NOT verified (5615) |
| [Extras] LeaderWarThemeAtWar, FixMusicKeptSound | A | P | `ProxyMusicState::SetLeaderThemeLive`, `SetKeptSoundLive` -> the music thread's next poll (5924) | offline 2026-12-22 `[L]`: music_state "theme live" and "kept live" 286/286, options_boot 281/281, both plain and under ASan, failing first on main; not switched in a live game (5549 and 5874 proved the keys live at 1) |
| [Extras] ExperimentBriefMovement | A | P | `ProxyBriefMovement::Configure` (next walk) | offline 2026-12-17 `[L]`: options_boot; live 2026-12-17 `[L]` c5h-551-b: applied lines 0 -> 1 -> 0 (state equality: offline): PASS |
| [Extras] FixMinimapUnexplored | A | P | `ProxyMinimapFog::SetLive` (off notes, re-mark at switch-on) | offline 2026-12-17 `[L]`: options_boot, minimap_fog CaseLive 15/15 script; live 2026-12-17 `[L]` c5h-551-b: 1 -> 0 -> 1, the fix off and on again as the fresh load and the load: PASS |
| [Shell] WindowTitlePrefix | A | P | `ProxyPack::SetTitlePrefixLive` -> the title keeper thread | offline 2026-12-17 `[L]`: options_boot; live 2026-12-17 `[L]` c5h-551-b: the live title equals the fresh load's "[T5670] ...": PASS |
| [Renderer] WhiteFogMask (proxy half) | E (was B) | P | not live: from the next start | `[C]` 2026-12-17: loaded once at boot on the main thread; the composite reads `VP64SHELL_WHITE` once at its load (5.2). The table move is lead-5670's |
| `[Extras] RoadLayout`, `RoadJunction`, `RoadJitter`, `RoadClearance`, `RoadConnectionLook`, `RailConnectionLook` | B | R | the road producer again + the terrain re-init (5.5) | SLOT 5670-R 2026-12-17 18:14-18:43 on c5h-551-b (0.1b9 with the branch's server and proxy, build 8a86a5f2c; save S5670LIVE, VP 5.5.1, EXE 26577625): each brought to the renderer in 2.0-3.1 s (a visible hitch while the field re-bakes); L1 = F1 by eye (roads and farms), every value back L4 = L0 `[L]` |
| `[Extras] FixFieldsOverRoads`, `FixPillageAtOnce`; `[Memory] BakedTileCameraRadius` | B | R | the farm producer again / the terrain re-init | same SLOT: 2.5-3.1 s each; L2 = F2 by eye `[L]`; the pillage rule itself not exercised (no pillage in the run) |
| `[Extras] WonderPlacement`, `[Memory] ModelStore` | B | R | `Scene::configureModels` (3-6 ms) | same SLOT: L2-c = F2-c by eye `[L]`; the cities table kept while off (5.5) `[C]`, no wonder in the save |
| `[Extras] FixUnitPlacement`, `GarrisonVisible`, `PerimeterGarrisons`, `ShipsMoored`, `FixAirBases`, `AirInterceptPatrol`, `AirRebaseFlight` | A | R | the kept extras module configured again + `settle()` (5.4), 3-10 ms | offline: test_units_extras 19/19 (live_track), intercept 15/15 and rebase 10/10 (live_settle), GAP 2026-12-17 17:30-17:52 `[L]`; same SLOT: applied both ways; L3-c differs from F3-c only on the goody hut north-west of the city, which is **another model** in F3 (the EXE's random pick of a RANDOM landmark row per load, not a live-option fault: 5.7.1, ticket 5707, 2026-12-17) |
| `[Extras] VisibleAreaOutline` | A | R | `Scene::configureExtras` | same SLOT: applied and dropped (0-10 ms) `[L]`; picture part of batch 3 (see above) |
| `[Extras] QuickCombatAnimations`, `[Extras] AirAnimationMaxSeconds`, `[Extras] FixHitlessCityStrike` | A | R | `SceneUnits::liveOptions`, from the next fight with none playing | same SLOT: applied lines `[L]`; with a fight each, live = fresh start: 5.7.2 `[L]` (2026-12-20; until then not verified live) |
| `[Performance] RenderFrameJobs` | A | R | the pool made again + the terrain re-init | same SLOT: 1.9-2.5 s `[L]`; batch 3's picture difference is the load's random goody-hut model (5.7.1); host test frame jobs pool resized (GAP) `[L]` |
| `[Extras] AircraftDamageSmoke` | **A** (5980; D by 5670) | R | at the switch (5.4) | units tests `live_smoke*`, host test LOUD line without the fights |
| `[Extras] FixUnknownWonderBase` | **D** (was B) | R | read at each load (5.5) | host test (GAP) `[L]` |

**Findings of the part R SLOT (2026-12-17):**
- `[L]` A live RoadLayout first ended the game: after the terrain re-init (`releaseDevice` + `init` on the same device) the
  model renderer was made again, its identity set came back with landmarks only (`cities 0`), and the cities' readiness
  stayed lost until the 30 s bound (`render_models_hold_ms`) ended the server (exit code 5, D118 popup). Fixed: the live
  re-init keeps the model renderer (`Scene::m_liveSameDevice`, 8a86a5f2c); the re-run passed 60 revisions. Logs:
  `C:/c5-64bit-work/5670/b/evidence-fatal-1808/` (not in git).
- Root cause of that fault (ticket 5706, 2026-12-17; code `[C]` at main 21e05c713, timings `[L]` from the fatal run's
  render.log): the model layer's `setDevice` (`srv_model_layer_c5r.cpp`) drops every prepared file (`m_prepared` all
  false, `m_next = 0`), and `prepare(budget)` makes the library's 624 files drawable again one by one in library order,
  at least one file per call (the budget is checked after each file), from the render loop's idle step (`Scene::idle`;
  budget 0 while a camera or tap waits). The identity set is built from the prepared files only (`drawableKeys`), and
  the city files come last in that order: at the session's first open the set had 4,550 parts with cities 0 and the
  next one 6,664 parts with cities 633. In play the re-prepare ran at about 1,000 parts a second (40.9 s -> 45.0 s:
  4,258 parts, cities 0), so the cities come back about 6.5 s after a remake. In the SLOT the revisions came about 8 s
  apart and the prepare had only 4.1-5.2 s from a remake to the next revision (renderer made 18:08:08.92, 16.30, 24.80,
  33.10, 40.90; next revisions 14.11, 21.44, 29.84, 38.22, 45.04), each one restarting it at file 0, so the cities bit,
  lost at 18:08:09.08, never came back and the hold bound counted on to 30,006 ms. One remake alone does not end the
  game `[I]`.
- The lost-device rebuild (ticket 5706, 2026-12-17): `Rebuild` -> `ReleaseDevice` (`Scene::releaseDevice`:
  `m_models->setDevice(nullptr)`) -> `CreateDevice` (`Scene::init`: `m_models->setDevice(dev)`) remakes the model
  renderer exactly as the live re-init did before 8a86a5f2c `[C]` (`m_liveSameDevice` is false there, as it must be: the
  old renderer's objects belong to the lost device). So one device loss with ServerCities = 1 drops the cities bit (the
  EXE draws the cities meanwhile) until the re-prepare reaches the city files, and then the bit comes back: **no fatal
  end** `[L]`. Run (SLOT 2026-12-17 19:31-19:42, c5h-551-b, VP 5.5.1 mods, EXE 26577625, the 0.1b9 installer as shipped,
  no swap, 5670's save S5670LIVE as S5706LOSS, server.cfg TEST key `render_test_device_lost=4800` through vpproxy.ini
  `server_cfg_extra`): loss 1 at 19:36:06.7 (still camera), rebuild in 3.9 s, cities lost 19:36:11.3, back after
  6,180 ms of step time, the whole set (6,664 parts, cities 633) at 19:36:18.9; loss 2 at 19:38:51.2 with the camera
  moved every 10 EXE frames (3 a second, `pan5706.lua`) from the rebuild on, cities back after 5,689 ms, whole set at
  19:39:04.0; units back after 304 ms each time; bound 30,000 ms; the city drawn after (Visual Checks shot
  `city-after`, DIAGNOSTIC). `Rebuild` allows at most two rebuilds in 5 minutes (the third is the designed REBUILDS
  end). Margin: about 5x on the workstation; a machine that prepares 5x slower, or two losses inside one re-prepare
  on a slow machine, would come near the bound `[I]` (not measured on oldpc or the laptop). Driver:
  `server/evidence/5706/slot5706.sh setup|run|monitor|end` with `drv5706.sh`; summary `server/evidence/5706/result.txt`;
  logs `C:/c5-64bit-work/5706/run/inst-c5h-551-b/logs-run/` (not in git). No code change: the fault of 5670 needs
  remakes faster than one re-prepare, which only the live re-init produced (fixed by 8a86a5f2c).
- ~~`[L]` Open: the ruins north-west of the city in S5670LIVE are drawn as white untextured walls in every arm but the
  fresh load with batches 1-3 (F3), where they are textured.~~ Corrected 2026-12-17 by ticket 5707 (5.7.1): F3 shows
  another model of the goody hut (other walls, other ground, trees), not the same walls textured; a load's random pick.
  The white walls are that model's own texture (5856, 6.15).
- Driver lessons (runbook): the composite manifest names the proxy too (lay after the swap); the installer writes a short
  `VP64Options.ini`, so a value for an option without a line is added under its section and taken out again.

### 5.7 The open checks of 5670 (ticket 5707, 2026-12-17)

Workers impl-5707 (2026-12-17, branch `task-5707`) and impl-5707b (2026-12-20, branches `task-5707b` and `task-5707c`), account B. Scripts:
`server/evidence/5707/` (`b5707.sh` GAP, with `mut5707.py` for its negative; `slot5707.sh` SLOT, `fights5707.lua`,
`cmp5707.py`; `test_rec_reinit_5707.py` with its `conftest.py`; `pair5707.sh` with `submit5707.sh`, `job5707.py`, `hold5707.py`). State of each check at the time written.

#### 5.7.1 The batch 3 "ruins" difference is the EXE's random model pick, not an option `[L]` pictures, `[C]` KB

- **What differs** `[L]`, 5670's own shots (`C:/c5-64bit-work/5670/run/inst-c5h-551-b/shots/`, VP 5.5.1 mods, EXE
  26577625, 0.1b9 with 5670's server and proxy; side by side `C:/c5-64bit-work/5707/scratch/ruins-variants-5670.png`,
  not in git): the goody hut north-west of the capital is a maze of pale walls on bare ground in L0, L1-L4, F1 and F2;
  in F3 (fresh, batches 1-3) a few broken brown blocks on dark ground with trees; in FJ (fresh, `RenderFrameJobs = 0`
  alone, lead-5670's extra arm at 18:41) a third shape, square pale blocks. Three different **layouts**, not one
  layout with and without its texture. Mean absolute difference on the region (`cmp5707.py ruins`, box 300,220-620,420
  of the city camera): 7-20 between arms with the maze, 40-43 between F3 and any of them.
- **Why** `[C]`, `research/05-graphics-composition/cities-and-landmarks.md` 2.3 and `landmarks-and-models.md` 7: goody
  huts are RANDOM rows of `ArtDefine_Landmarks` (Ruins1-10); the EXE picks one with its own `rand() % n` when the
  instance is made at a load, the pick is not stored in the save, and the server draws the instance the EXE's tap gives it
  (`render_models_source=exe`). Stock picks per session too (0389's atolls: two stock sessions of one save rarely agree).
- **What follows for live options**: no live change can re-pick (only a load makes the instance), so a live arm keeps the
  load's pick; L3 = L0 there is the correct result. A fresh arm that is compared with a live arm must leave RANDOM-row
  plots out (goody huts, barbarian camps, Kasbah, Oppidum, atolls, ford), as the acceptance compare of
  `landmarks-and-models.md` 7.5 already does. No option moves to group D for it; nothing in `server/src/render/` changes.
- **Which value moved the pick** `[I]`: F1, F2 and L0 (three loads at different values, 18:15-18:34) agree, so the pick is
  stable for a given set-up (three agreements of ten equally likely variants by chance: 1 in 100); F3 and FJ, the only
  arms with `RenderFrameJobs = 0`, both differ, and from each other. The likely path: with no frame-jobs workers the
  server's frames are slower, the EXE's frames during the load wait differently in lockstep (D242), and the EXE's
  `rand()` calls before the goody hut is made change in number. Not run (2026-12-20): the live arms planned for
  it are dropped, because 5856 proves the pictures right for whichever model is picked. 5728's two
  runs (`ruins7`, `ruins2`) and 5804's two (`ruins9`, `ruins2`) also picked differently from run to run.
- **The pale maze is drawn with its true texture** `[L]` (ticket 5856, 2026-12-20, section 6.15; `server/evidence/5856/`;
  this line replaces "not verified" of 2026-12-17): the maze is the model `ruins5`, F3's blocks are `ruins8`. Four of the ten
  models (`ruins1`, `2`, `4`, `5`) have nearly grey, bright wall textures of their own `[C]`. Inside one load the game's
  picture and the server's differ by 0 over the whole hex for `ruins2`, `ruins4`, `ruins5` and `ruins7`.

#### 5.7.2 Fight options changed live: equal to a fresh start, all three `[L]` (SLOT #52521, 2026-12-20)

`slot5707.sh` on `c5h-551-b`, VP 5.5.1, EXE 26577625, 5737's test installer (the product with the in-game menu, commit 9b6e75e0c), save
S5670LIVE, turn 0, the game's own Quick Combat off, one hidden game at a time. Exactly three fight options exist today; ServerCombat is group C (6.9).
One session starts at the installed values (arm A0), changes the options one by one through the file (A1, A2, A3) and back (A4); one fresh start has the
changed values (F3). Fights, on the same plots each time: melee (Warrior on a barbarian Warrior), air (Bomber on one), city (Mobile SAM on a barbarian
city, its strength set to the city's, so that the city is not taken). Length by the server's line `units: fight end (5117)`; in brackets the EXE's hold of the
fight ("combat hold: drop id"), which is what the player waits.

| Fight and option | Before (A0) | Changed live (A3) | Fresh start (F3) | Back live (A4) |
|---|---|---|---|---|
| city, `FixHitlessCityStrike` 1 to 0 | 2.27, 2.30 s (2.4) | 12.03 x3 (11.6); alone (A1) 12.03 (12.1) | 12.02, 12.03, 12.03 (11.6) | 2.27 (2.4) |
| air, `AirAnimationMaxSeconds` 0 to 2 | 3.83, 4.33, 4.40 (3.9 to 4.5) | 2.16 x3, end "Limit" (2.1); alone (A2) 2.03 (2.1) | 2.16, 2.20, 2.20, end "Limit" (2.1) | 4.53 (4.6) |
| melee, `QuickCombatAnimations` 0 to 1 | 2.40, 2.40, 3.03 (2.5, 2.5, 3.1) | 2.90, 2.90, 3.30, 3.30 (1.86, 1.88, 2.00, 2.00) | 2.48, 2.50, 3.03, 3.03 (1.69, 1.75, 1.89, 1.91) | 3.27 (3.4) |

`cmp5707.py fights`: 9 of 9 PASS (per fight: live = fresh in the end reason, the kinds of trigger and the length within the fights' spread; changed back = before;
the option acted). Every change gave its line `units: live: fight options in force from the next fight: ...` 1 to 2 s after the file's change.
- The melee's comparison is the weak one: four fights a side, the live ones 0.1 s longer in the hold (mean 1.93 against 1.81 s), the ranges overlap. One
  setting alone spreads wider than that (2.5 to 3.4 s without the option in this session), so it shows no difference and does not exclude one of 0.1 s.
- With quick combat the server's own length is longer than the hold: the fight's clock runs faster than the wall's `[I]`.
- A new barbarian city has strength 5: a Mobile SAM takes it in one blow even at strength 30.
Numbers: `server/evidence/5707/fights-2026-12-20.txt`.

#### 5.7.3 The scene recorder across a live terrain re-init under ASan: no report (host tests, no game; 2026-12-20)

`test_rec_reinit_5707.py` runs `render_host_test.exe` (the render objects of the server) with the recorder
(`render_test_record`) and a live `EnableVisualAdditions=1,RoadLayout=1` revision at 1.5 s (5670's host test hook), on main's
tree of 2026-12-20 built with `build_render_tests.py --asan` (145 s); the render tests' conftest fails a test on any ASan report.

| Check | Result |
|---|---|
| A bundle recorded through the re-init | 100 frames, 2 to 116, the re-init before frame 32; complete, 0 record errors, no overlay refused or stale |
| A 3-frame bundle finished before the re-init | complete, the run ends normally |
| 5670's `live_options` host tests and the still-camera test | 7 passed, 47 s |
| ASan reports over all of them | 0 (build and `live_options` in GAP #52476; there the recorder test stopped on a missing fixture, and its clean pass is the repaired test's rerun at 04:27 on the same build, 2 passed in 15.6 s) |
| The negative: 5670's repair R1 taken out of a copy of the source (`mut5707.py`) | seen: both tests fail, two ASan reports heap-use-after-free in `RecCounters` (`srv_render_host.cpp`), as 5670's review said (GAP #52580, 94 s) |

Commands: `server/evidence/5707/b5707.sh` (steps `src`, then `rtests rec live asanlogs mutbuild mut`, 9 min in all).
Moved 2026-12-21 (ticket 5926): the two cases are in `server/tests/render/test_render_host.py` (`-k live_terrain_reinit`), so
the render-host suite of `server/tests/render/run_all.py` runs them (256 cases in that file, was 254); `test_rec_reinit_5707.py`
is a pointer that imports them, so `b5707.sh` runs the same cases. The re-run from the new place: `server/evidence/5926/b5926.sh`
(plain, ASan, and the negative with `mut5707.py`). Was: "The test sits in the evidence folder (the ticket's
touches); moving it into `server/tests/render/test_render_host.py` is a one-line follow-up."
Re-run from the new place, 2026-12-22 02:38-02:47 EST, GAP #55082, main at 4c05b5f4e `[L]`: plain 2 passed (14.8 s; re-init
before frame 32, 100 frames 2..103, 0 record errors); ASan 2 passed (15.6 s), 0 ASan reports; the negative: 2 failed, two
ASan heap-use-after-free reports in `RecCounters` (`srv_render_host.cpp:1392`, from `Loop`). 521 s in all with both builds
(`server/evidence/5926/acceptance.txt`).

#### 5.7.4 The network hold and the menu's locked rows in a live network game: run 2026-12-20, judged FAIL on one item of the script; in step 12 of 12 turns `[L]`

The hold (5.1, 5.3) is proven offline (`test_live_apply`: held with one LOUD line, applied when the game type is 0, withdrawn, held again), the
menu's locks by its screen tests (4.3). `server/evidence/5707/hold5707.py` proves both in one pair game on oldpc and the laptop (D419, MC-B's
grant; one command, `pair5707.sh all`, with `HANDOVER-pair.txt`; nine offline tests on run_pair's fake game, `test_hold5707.py`, 2026-12-20). On each side at turn 1, by mouse
and by the options file:
- `VP64.GetState().network` is true and the screen's upper line names the network game;
- AiDrainUnordered (must match) and FixHitlessCityStrike (not sorted yet) are locked, the row says why, a click on the box writes nothing;
- FixSmoothWheel (picture only) changes and goes back as in a single game;
- AiDrainUnordered changed in the file: the proxy and the server each write their LOUD hold line, and nothing is applied, there or back.

**Result, 2026-12-20 18:49-19:39 EST** `[L]` (TB_GRANT #53725; oldpc hosts, the laptop joins, LOCAL NETWORK, tiny, 11 turns; 5737's test installer a006ed77, whose menu
and hold code is main's; branch `task-5707-pair` 27088dd8b; verdicts in `server/evidence/5707/pair-20261220/`). By the rule written before the run
(`server/evidence/5707/PASS-pair.txt`): **JUDGE FAIL on one item, every other item PASS** (MC-B accepted it as judged, 2026-12-20):
- **In step, 12 of 12 turns:** from turn 1 to the end the host ran with FixUnitPlacement 1 -> 0, AirInterceptPatrol 4 -> 0 and AiDrainUnordered 1 -> 0 in its options file,
  the joiner with its installed values. The turn digests (players, cities, units, plots, random state) are equal on both machines in turns 0-11; neither machine's logs
  have an out-of-sync, desync, forced resync or random-number difference.
- **Locks and hold, all PASS** (joiner 20 of 20, host 25 of 26): the four points above on both sides; the held AiDrainUnordered still not applied at the last turn;
  FixUnitPlacement changed in the file applied at once with its effect line ("the unit extras made again, every unit placed again").
- **The FAIL:** AirInterceptPatrol was the script's second picture-only option and was **inert**: it also needs `EnableVisualAdditions = 1`, and the installed options file
  has 0 (the menu shows it switched off by that option, `GetState().off`). Its value change was taken ("applied") but draws nothing. So **one picture-only option in
  effect (FixUnitPlacement) differing between the machines is shown; a second one is NOT PROVEN.** The script now takes FixAirBases (in effect in the installed product)
  and refuses an option whose "needs X = v" the product does not give, offline before any run (`test_hold5707.py`) and live (verdict "is in effect").
- First try the same day, 13:37-14:50 EST: no game (the laptop's client died at its start of K81: the main checkout's native helpers of 2026-12-02 were sent, older than
  5687's mend; known-crash-causes.md K81). Since then `natives5707.sh` refuses such helpers, the joiner starts first, and each machine shows its main menu before a
  room opens (a start that hangs costs about 4 min, not 15).

Not part of it: the held value taking effect once no network game runs (offline tests only).

## 6. Group C: the hand-over between the EXE's drawing and the server's (ticket 5671, D426 step 6)

### 6.1 What the code does today, read for the plan (lead-5671, 2026-12-18, main 36156a3be)

Read only: no build and no live run. `[C]` here = read in this repository's source, `[I]` = inferred from it.

- `[C]` **Where group C is stopped:** `RenderLiveValues` (`srv_render_host.cpp`) puts the eight options back to their start
  values. They reach the server as server.cfg lines the proxy writes at its boot (`render_units`, `render_cities`, ...), so a
  live value has to take the place of such a line, as `RenderFrameJobs` does since 5670.
- `[C]` **Cities and landmarks:** the server draws the records of the tap one Present back, so in the frames of a switch a
  model can be drawn twice (6.2, "the two double frames"). Corrected 2026-12-18 by impl-5728: this line said that the server
  draws only records marked as dropped and that a frame can therefore not hold a model twice. `ModelsSceneImpl::setExePid` returns early with both options off, and the CPU-built meshes (walls, Great
  Wall, bridges) are made there only when cities are on: a live start has to make them.
- `[C]` **Units:** `Scene::draw` calls `m_units->drawScene` in every frame while the unit scene exists and only then writes the
  mode bit (`unitsFrameDone`); it does not read `latchedWord`. `[I]` So a frame around a switch can show the units twice (on)
  or not at all (off) unless the draw is gated on the latched bit. Not measured.
- `[C]` **Unit records** are written only while `SrvFeed::UnitsEnabled()`, which the unit scene's factory turns on and which
  stays on; a unit that does nothing sends no record. Off to on in a running game therefore needs the writers on from the
  start or a snapshot on the DLL thread.
- `[C]` **The game-database copy** that units, models and minimap need is made only at a load, and only if one of them was
  wanted then.
- `[C]` **Arc and path:** the EXE's draw is switched by a view-mask bit (Arrows 0x00400000, MovementPath 0x00800000). The proxy
  never sets Arrows back today (`NEVER_RESTORE`), because setting it with the system off crashes; with ServerArc config.ini
  keeps the system on, so it can be set back in that case `[I]`. The bridge installs listeners asked for after its first
  install, so they can be asked for live. (Before ticket 5729; since then Arrows is set back where the system is on: 6.3.)
- `[C]` **Minimap:** route (a) already moves between the EXE's and the server's picture when the server's is lost or returns.
- `[C]` **Combat:** route S has a disengage and engage per server generation; its "disarmed" state is final for the process and
  must not be used for a live off. The EXE reads the Combat bit at a fight's start, so a change belongs between fights.
- `[C]` **Farm fields:** with the option on, the EXE's farm builder is skipped, so the EXE has no fields to show. Turning it off
  live would build every farm again (121-235 ms per farm group, `terrain-rendering-inventory.md`) `[I]`; the option is planned as
  "from the next load".
- `[L, others' runs]` **The server outlives an in-game load** (city-renderer.md 10.9: one server process 74 s after an in-game
  load). So "from the next load" is not given by a proxy or server start: the value has to be taken at the load itself.
- `[C]` The queue's touches check compares whole strings: `server/src/render/ (note)` overlaps neither
  `server/src/render/x.cpp` nor another annotated entry for the same folder. Annotated touches must be compared by hand.

The plan, its children and the measuring method are in `tracker/issues/5671-live-options-group-c.md`.

### 6.2 The core, cities and landmarks (ticket 5728, impl-5728, 2026-12-18)

Written from the code; built and its offline cases run on 2026-12-18 (GAP 5728); first live run the same day (SLOT 5728, 6.7): **not passed**,
the state of the proof is at its end.

**The core: how a group C option is let through** `[C]`

- `server/src/render/srv_live_handover.h` (header only, no renderer header) holds the table `LiveHandOverRows()`: one row per
  option, its `Vp64Opt::Id` and the server.cfg key of its line. **An option is live exactly when it has a row**; the ticket
  that builds its hand-over adds the row. Nothing else of the core has to change for another option.
- `ApplyRenderLiveOptions` re-parses with `LiveHandOverLookup`: for a row's key the live value takes the place of the line
  while the lookup still gives what the proxy wrote for the start's value (`1` for 1, no line for 0). Any other answer is a
  test's own line: it wins, with a line in the log. A test's line equal to the proxy's cannot be told from it and follows the
  live value (the rule of `RenderFrameJobs`, 5.5). A live 0 is given as `0`, not as no line.
- An option of group C without a row keeps the start's value in the renderer, with the line `LOUD: options: live: [Renderer]
  ServerX = n held: the renderer keeps m until the next start of the game`. It is written also when the revision changes
  nothing else.
- A row holds one key and, since ticket 5730, an optional list of follower lines (ServerUnits: `render_units_passes=1`,
  `render_units_positions=exe`). They come and go with the option where the proxy wrote them; a test's own line wins.

**The game-database copy** `[C]`: `HostStart` asks for it always (`SrvFeed::SetModelDatabaseWanted(true)`), and the model
module no longer takes the wish back when its options are off (it did, which also took the copy from the minimap). The copy is
made at a load only (`srv_remote_main.cpp`), so without this a pass switched on live would have no database until the next
load. Side effect: with ServerUnits = 0 and every other reader off, a load now also pushes `kLoadBegin` into the feed
(`PushModelLoadBegin`), as it did with cities, landmarks or the minimap on. The copy's time at a load with the options off is
new cost (D255); not measured yet. It is in the log already: `units: game database copied for the render side: ... N pages, N
busy steps, X ms, longest step Y ms`, beside `feed: models: a load begins ... kLoadBegin pushed`. No new counter was needed.

*What the render side does with that `kLoadBegin` when no units and no models are on* `[C]`: the fog scene marks the load
(`srv_fow_scene.cpp`: the load's own whole-map reset is then not taken for a player's override), which is right at every load;
the arc, the path and the minimap clear themselves if they are on, as at any load; `unitsModeFeed` acts only with a units mode
writer; `modelsFeed` only forgets the cities table, which the load fills again. Nothing draws or writes because of it.

**What a live `configure` of the model module did before this ticket** `[C]`

- `ModelModeWriter::configure` sets the writer's bits to 0 but leaves them in the mode word: with both options off nothing
  would clear the word (the EXE's draws dropped, the server drawing nothing).
- `Scene::configureModels` ends with `setDevice`, which makes the model renderer anew (the fault of 5706).
- `Scene::modelsFeed` returns early without a module, so the cities table (which WonderPlacement needs) is not kept when the
  server started with both options off.

**The two double frames** `[C]` (found by reading; they hold for the product before this ticket as soon as a bit changes while
models are on screen). Server frame F is drawn from the tap of Present F-1, so a record's flags are one frame old:

- *Switch off:* the bit is cleared, the compositor latches the word without it, and the EXE draws the model in that frame;
  the server still holds the last tap's DROPPED records and draws them too.
- *Switch on:* the compositor holds a key in the first frame it could be dropped (ticket 0788: the EXE draws it once more),
  while the server's rule R5 (0789) already draws that key's passed record of the tap before.

**The rule that decides who draws a class in a switch** `[C]` (`ModelHandOver`, `landmarks/srv_model_r5.h`). Let L be the newest
latch older than the server's frame. **The server draws a switched class exactly when the latch L and the latch one Present
before L both have its bit**; in every other frame the EXE draws it.

- L is certain while the frame is drawn: the compositor writes `latchedWord` and `latchedPresent` at Present P-1 on the thread
  that afterwards publishes the camera of frame P, and that latch rules the EXE's draws of P.
- The latch before L is needed because of the hold: in the first frame with the bit the EXE still draws every key.
  `HoldSeenBefore` asks only whether the key was droppable in the frame directly before, and it is asked only for a draw whose
  bit is latched and whose key is in the set. So after one frame without the bit every key is held again, also one known from
  an earlier switch or from a set accepted while the bit was off.
- The rule starts from L, not from the frame's id: ids run ahead of the Presents when a camera is published twice between two
  Presents. A camera drawn twice gets the same answer. Record ahead does not touch this: its lists hold the terrain, forest,
  arc, clouds and path, never the models.
- If the latch before L was not sampled, the tap's header gives it (`latchedBits` = the latch its own frame obeyed).
- It acts only on a class from its switch until it is handed over. Otherwise the mode bits, the DROPPED flag and R5 decide as
  before, record for record. No change of the compositor, the proxy or ticket 5708's poll job was needed.

**How the two options switch** `[C]`

- *Applied as:* rows of both in `LiveHandOverRows()`; `Scene::configureModels(..., live = true)`; `ModelsScene::configureLive`.
  The layer, its library, the model renderer and the reader stay. A module made by the switch starts with both classes off and
  takes the same route.
- *On:* the mode writer's phase is "starting" and its install bound counts from the next drawn frame, so a late start is no
  late module. The bit is set when the set with the class's keys is applied. Until then, and in the held frame, the EXE draws.
- *Off:* the bit is cleared first; the server goes on until the latch lacks it; two Presents later the class leaves the want
  bits, the identity set and the model store. With both classes off the poll returns at once.
- *A switch while the poll runs as a frame job (5708):* `configureModels` joins the job before it enters the module.
- *WonderPlacement* follows ServerCities. The cities table is kept without a module too, so it is there for a switch to on.
- *ModelStore and WonderPlacement changed alone* take the same route now: the mode writer is no longer started again.

**The hand-over checks itself** `[C]` (`ModelHandOver::tap`, `ReadHandTap`; rules of lead-5671 and MC-B #48226, #48229, 2026-12-18, after
SLOT 5728; its offline cases pass, GAP 5728 third run, and `joined_set` with the new rule for `empty` in the fourth, 6.7; not yet seen in a game). Each frame of a switch and 4,000 after it are judged per class by the records of the
tap of the frame's own Present P. The latch in the headers is no longer asked.

| What the tap of P says | Meaning | Name in the line |
|---|---|---|
| a record without DROPPED whose key the server drew in P too | drawn by both, LOUD | `both=` |
| a record with DROPPED, the server drew nothing of the class | drawn by neither, LOUD | `neither=` |
| the same, but the key joined the identity set in P (below) | one frame, older than this ticket; records, not LOUD, not in `both` | `joined_set=` |
| records, none of the class; or no record at all and the server had no model to draw | the tap cannot say it (no city in view; no world yet) | `class_absent=` |
| no record at all, the server drew a model of the class, or the store added any | a fault, LOUD | `empty=` |
| the same with the compositor's mark that 0040's one-second rule cleared the latch | a load's screen; a plain line, first 5 | `latch_cleared=` |
| a record without DROPPED of a model the server did not draw | by its own reason: held for 0788's one frame, no hash yet, key not in the set, latch off, CPU-built without geometry | `other_held= other_unhashed= other_unset= other_unlatched= other_cpu=` |
| the same without any of these reasons | a fault, LOUD | `other_fault=` |

`checked=` counts the class-frames of the first two rows and the good ones; `unchecked=` the taps that did not follow the one before them.

- "The server drew the key" is read from the tap it drew P from by the layer's own choice (`ServerDrewRecord`: DROPPED and HELD records, and by
  R5 passed ones with a key in the set).
- *Why per model, not "any record of the class":* passed records are normal while the server rightly draws the class. In the second of
  SLOT 5728's first landmarks switch there were 230 without a hash (textures not read back yet) and 156 held for the one frame of 0788.
- One dropped record is enough for *neither*, also beside passed ones: the server drew nothing of the class, so that model was missing.
- A class the server does not draw, with an empty tap, is `class_absent`: the first taps after a switch are like that, because the first draws
  pass without a record until their buffers are copied (compositor log 15:02:09.815: 94 of them, two frames of 47).
- *One reason a record does not carry* `[C]`: the compositor found other shaders bound than it had tracked (`mismatch=` in its own line, 0 in every
  second of SLOT 5728 looked at). Such a draw would read as `other_fault`; the LOUD line says so: look at `mismatch=` in `shell_composite.log` at that time first.
- *The mark:* `VPMTAP_LATCH_CLEARED_CITIES` / `_LANDMARKS` (0x100, 0x200) in the tap header's `boxFlags`, set by
  `UnitFilter_ControlTick`, taken at each Present. The version stays 1; an older compositor leaves 0 = no mark.

*The two false causes it had* `[L]` (SLOT 5728, run 20261218-150008-35984-1: 2 at a load, 15 after road options, 9 frames). It took the
latch at the Present for the latch of the draws. After 1 s without a Present the compositor clears the latch (0040), so the header says
0 although the draws before it obeyed the latch:

1. the frame itself, and the one after it (the rule reads the latch of two Presents): the road options' re-init stands still for 1.9 to
   3.1 s (5.5). The compositor had dropped all 297 + 27 = 324 city draws and 2,079 of 2,079 landmark draws of those seconds, passed 0;
2. a load's screen: no model is drawn, the tap has no record, nothing was drawn twice.

*A real double after such a clearing is possible* `[C, by reading]`, not seen in SLOT 5728: if the second passes between Present P - 1
and the EXE's model draws of P, these draws pass while the server draws P from the tap before; in P + 1 the compositor holds every key
while R5 draws the passed records of P. Two frames, the same models at the same places. The check counts both
(`live_check_records`, `live_check_scene`). It is 0040's trade (a wrong double for a second rather than nothing) and is not changed here.

*The same mistake elsewhere* `[C]`: **units (5730), no.** `UnitHandOver` reads the mode block's `latchedWord`, which the compositor writes at
a Present only, so a stall after the draws is judged right. It has the opposite gap: cleared before the EXE's unit draws of a frame, the
units are drawn by both in that frame and the check says nothing; units have no tap records to read. **Combat (5731), no:** its hand-over
follows the trigger stream and holds no such check.

**The one-second rule inside a hand-over: a real hole of one frame, mended 2026-12-18** `[C]` (found by reading, never seen live; lead-5671's word for the fix; its cases
pass, 6.7). For a class in a hand-over `serverDraws` took "the latch the frame before obeyed" from the header of that frame's tap. After a stall behind the EXE's draws the
header says 0, so the server left the next frame to the EXE; the compositor goes by the keys, which were droppable in that frame, and drops them.
Nobody drew the class for one frame:

- *Switch off:* the stall is in the frame just before the one that takes the switch: a road option is changed, the server stands still for 1.9 to
  3.1 s, and a second change (ServerLandmarks to 0) is taken in the very next frame.
- *Switch on:* the stall is in the first frame that has the bit, the one in which every key is held.
- *Harmless before too:* both options in ONE revision, or ServerLandmarks to 0 with RoadClearance 1 (the stall is then in the frame of the switch itself,
  frames 15533 and 15534 of SLOT 5728); a stall before the draws; any stall outside a hand-over.

*Now* (`TapObeyed`, `srv_model_r5.h`): only where the tap carries the compositor's mark, a class of which that tap has a DROPPED or HELD record counts as latched there. Without
the mark nothing is read or changed. `live_handover_stall` expects this of seven places (switch on and off; the stall in the frame before, in the same, in the first latched
one; before and after the draws): no hole in any, and no double that is not there without the fix. The one double is 0040's own (the clearing before the draws of the frame
that takes a switch off), and it is still counted. Not among the seven: a clearing BETWEEN two draws of the class. It then counts as latched, so the models drawn after the
clearing are drawn twice for one frame; without the fix the ones drawn before it were missing for that frame `[C, by reading]`.

*How likely live* `[C, by reading]`: the proxy reads the option file on the thread that calls `ICvGame1::Update`, so a change written in the standstill may reach
the server only after it began the next frame; then the case does not arise. SLOT 5728's phase `roads` tries it three times each way and says from the log
which of them hit the frame (`tworevs`). Second run of the SLOT, 2026-12-18: 5 of 6 did, drawn by neither 0 (6.7.2).

**The store's line at the first live switch of landmarks** (24 and 6 instances at 15:02:10.348; 10 and 11 at 16:38:03.746 in the second run; 2 frames each). Read again from
code and logs on 2026-12-18 (impl-5728d); the pictures of these frames are still not shown (5770's capture).

*Cause* `[C]` for the mechanism, `[L]` for the counts, `[I]` that exactly these instances were in those draws:

- All instanced models of a frame share ONE stream buffer (64 bytes per instance, 131,072 bytes, filled in draw order; city-renderer.md 5.4). The compositor copies of it
  only the part the tapped draws have read so far (the mark) + 25 % + 1 KB. The mark only grows, belongs to the process and starts with the first tapped draw.
- In the live switch the tap starts at the switch. The mark knows the still view alone (94 and 98 draws a frame) when the landmark box starts its sweep 30 Presents later. A strip's
  landmarks make the stream longer than the copy, so the draws at its END pass without a record, with landmarks of the view among them, which the store knows.
- *Why a fresh start does not show it:* with the options on from the start the tap runs 14 to 16 s before the server draws. For about 7 s of it the EXE drew 160 to 200 models a
  frame, the view later has 92. The first three seconds have all the growth (`no_shadow` 126 + 241 + 41; 249 + 128 + 47), while the store is empty. In the sweep the stream then fits.
- *The 6 draws without a record in each fresh sweep* are the animated parts, by the numbers: 3 a frame, first their id stream, a frame later their bone buffer, so 2 frames
  (`incomplete` 2). The store holds no animated parts, hence no line. The live switch has the same 6; that leaves 53 and 47 draws of the shared stream.
- The textures without a hash (230, 220) are not the cause: the fresh sweeps have them too (36, 87), and a model the store knows had its hash already.
- *What would prove the last step:* one line per draw passed for this reason with its key, its end in the stream and the bytes copied; or the two taps of the frame.

*Is the picture whole* `[C]`, with P the frame whose draws passed without a record:

| | Frame P | Frame P + 1 |
|---|---|---|
| scene | whole, those instances drawn twice: the EXE passes them, the server draws the tap of P - 1 | whole: the store draws them. Drawn twice once more if the key had no other recorded draw in P: 0788 then holds it. Corrected: this line said P only |
| shadow | whole and single: the EXE draws the models' shadows in every frame, the filter never drops one | the same |
| reflection | the same rule as the scene, with a store of its own | the same. Not seen: the save has no model in the reflection (`refl_entries` 0) |

`missed` stayed 0 in both runs `[L]`: no model with its origin on the screen was dropped by the compositor and left out by the server.
*Can a player see it* `[I]`: hardly. City blocks are drawn opaque; landmarks (material 4), single models (3) and animated parts (6) are drawn with blending
(SRC_ALPHA, landmark-renderer.md 7.3 `[C]`). Where their texture is partly transparent they are denser for one or two frames, at the same place. Not shown.

*Without this ticket too* `[C]`: whenever the stream outgrows the copy, at a load's sweep, a camera move or a new improvement. 0792's arms logged such lines at a still camera with both options on
from the start (landmark-renderer.md 7.7.2 `[L]`), but nobody read whether each had this cause.
*Can it grow:* in instances yes, up to all landmarks in the view on a big map. In frames hardly: each time needs a stream over 25 % longer than ever before in the process, and from 98
instances to the full buffer that is at most 14 times, of two frames each `[C]`. Not at every switch: the mark stays, and none of the later switches and
loads (first run whole, second run to the end of `loads`) has a draw without a record `[L]`.

*The smallest fix* (proposed, nothing changed): the line is LOUD only if the tap does not carry the compositor's own INCOMPLETE mark, else a count and a plain line. About 4 lines in
`noteStore` (srv_model_layer_c5r.cpp). Risk: the mark also stands for a full byte budget or other shaders, which then show only in the compositor's counters. Removing the doubles of the sweep: copy the whole
stream buffer while the box sweeps, about 13 lines in unit_filter.cpp and landmark_box.cpp; up to 0.15 ms a frame for the 16 strips, by the copy rate in the log (3,195 KB in 3.64 ms). Camera moves keep theirs.

The check cannot see these doubles, since there is no record; `other5728.py` prints the compositor's count (`no_shadow`) beside the result of each phase.

**A key that joins the identity set** `[C, L]` (frame 1228 of the second run, 2 = cities, one frame after the set went from 2 to 637 keys; both fresh starts have it). At P - 1 the draw passes because its key is not
in the set; at P the key is in it, so R5 (0789) draws that record while the compositor holds the key for its first frame (0788). Both draw it for one frame. Older than this
ticket, not changed here. The check counts its records as `joined_set=`, not LOUD and not in `both`, and only if the record at P is HELD with its key in the set and every record the server drew with
that key was outside the set at P - 1. **Open:** parts drawn with blending could be denser for that one frame; not shown; 5770's capture films the first switch of cities and looks
at it. Cities do have blended parts: the single models and the animated ones; their blocks are opaque `[C]` (landmark-renderer.md 7.3).
Since ticket 5774 (2026-12-18, city-renderer.md 10.11) the tap says whose key it is in the next frame and the double is gone: `joined_set=` counts only in frames drawn by
the rules before it (the first one after a start, a load, a new device or a live switch), and a double of a key the tap names as the server's is `both`, LOUD.

**An empty tap without a world** `[L]` (second run, load at 16:42:29, frames 11260 and 11261). 11260 has an empty tap with the mark. 11261 has one without it: the latch was set again at Present 11260, still without a
world. The old rule called that a fault (`empty` 2). The server drew no model there: it drew from the empty tap of 11260, and the store's counts of instances given back (`reentry` 0, `absent` 21, `cut` 0) did not move between 16:38:04 and the end
of the load. Now an empty tap is a fault only if the server had a model to draw: a record of the class in the tap it drew from, or any instance the store added to that frame. The store's number has no class, so it
makes every class the server draws a fault. Limit: a key that joins the set in exactly such a frame is not seen.

**What the check does not ask: the instances the store added to P.** Their keys are not added to "what the server drew", on purpose. A model that comes back into
view is drawn by the store in P while the compositor holds its key in P (0788), so every camera move would give doubles of this old kind, LOUD in
players' logs; and a key is no instance, so another instance of the same model would count too. An exact answer compares instances, as `checkMissed` does with
`m_frameKeptIds`: about 30 to 40 lines in the layer and its interface, an id per passed record, and a count of its own without a LOUD line.

**Known limits**

- **0040's doubles** after a clearing before the draws: above.
- **Hitch:** a class switched off while RoadLayout and RoadClearance are on makes the road producer anew, because the producer
  holds that class's footprints. That brings the terrain's re-init (1.9 to 3.1 s in 5670). Not with RoadClearance = 0.
- **`neither` sees a class the server did not draw, not a key it missed.** A key the compositor drops without its hold (its hold table full, LOUD there; or the
  diagnostic `C5_SHELL_MODEL_HOLD=0`) has a one-frame hole that `neither = 0` does not exclude while the server draws the class.
- **The count can name a double that is no switch's.** In the 4,000 frames after a switch it looks at both classes, so a loss of
  readiness there (last point but one below) is counted and gets the LOUD line too. Read the mode writer's lines beside it.
- **Lockstep only.** Without lockstep the frame shown need not be the frame the latch speaks of; no claim is made there.
- **A sample between the compositor's two stores** (the word, then the Present) can give the new word the old number when that
  Present was not sampled before. With the tap of the Present before at hand (lag 1, the lockstep case) the header corrects it
  (`live_handover_rule`). With an older tap, one double frame is possible.
  In the code `[C, by lead-5671, 2026-12-19]`: `ReadLatch` (`srv_latch_ring.h`) can take the old Present with the new word, because the compositor stores `latchedWord`
  and then `latchedPresent`, and a reader between the two stores reads the same pair twice. Only at a Present at which the word changes; at worst one frame drawn by both sides or by neither; not
  seen in 30,000 checked frames. The mend, if it is ever wanted: the word and the Present's low bits in one 64-bit store, or a sequence count around the two.
- The doubles above also exist outside a switch: at a loss of readiness and at a load's first bit. Not changed here.
- Switched off, the module's memory stays (library, textures, kept buffers), so switching on again is quick. Size not measured.

**State per option** (2026-12-18)

| Option | Expected | Proof so far |
|---|---|---|
| ServerCities | live, both ways | second run `[L]` (6.7.2): neither 0, pictures equal to the pixel, one double frame at the first switch that fresh starts have too. First run: offline cases pass, plain and ASan (GAP 5728). SLOT 5728 `[L]`: switches both ways, alone and with the other; drawn by neither 0; inside the session the server's city equals the EXE's to the pixel. First switch to on: the server draws after 16.5 s (it opens the model layer, as at a start), later ones after 0.03 s |
| ServerLandmarks | live, both ways; hitch with RoadClearance | second run `[L]` (6.7.2): both 0, neither 0, pictures equal to the pixel; the store's line came again. First run: the same `[L]`, with two points: the first switch to on has up to two frames that the store had to fill (cause above; the pictures are not shown); and with RoadClearance 1 the switch to 0 stands still for about 3 s (6.7) |

The cases, in `server/tests/render/cities/models_live_cases.h` (models_test), and what each one would show:

| Case | Shows |
|---|---|
| `live_handover_rule` | fails first: the old rules give 3 doubles in 3 switches on and 3 in 3 switches off; the rule gives 0 and 0 holes, with gaps of 1 to 12 frames, ids ahead by 1 to 3, a camera drawn twice, a missed and a torn sample, lag 0 |
| `live_handover_idle` | without a switch the answers equal the old ones for 20,000 mixed frames |
| `live_scene_switch` | the module: each option alone and both, 0-1-0-1, from all four start values: no frame by both or neither, one layer open, one renderer |
| `live_scene_switch_before` | fails first: the route before this ticket leaves frames drawn by neither |
| `live_scene_quick` | switched again before the hand-over ended (gaps 0 to 6 frames) |
| `live_scene_poll_job` | a switch while 5708's job is in flight, between frames, and with the job off |
| `live_scene_no_switch` | without a switch the layer is told the same and takes each tap once; ModelStore alone does not restart the writer |
| `live_scene_load` | a load in the middle of a hand-over |
| `live_check_records` | fails first: the latch alone calls the frames of SLOT 5728 doubles (all dropped with latch 0, the frame after, a load's empty tap) and does not see a hole in or right after a stalled frame. Every row of the table above: a real double, a real hole, an empty tap with and without the mark, no record of the class, each reason of a kept draw, the one without a reason. Since 2026-12-18 (fourth GAP; fail first by reading, the old rule was not built beside it): the joining key is `joined_set`; without HELD at P, with the key in the set at P - 1 or passed by the latch there it stays `both`; a marked empty tap, then unmarked ones: no fault; an empty tap whose source has records of a class, or with an instance from the store: a fault |
| `live_check_scene` | the same through the module and its lines, with a compositor that clears its latch before the draws, after them, or in a frame without models, with and without the mark; and a load's marked frame followed by one without a world, with and without an instance from the store (fourth GAP) |
| `live_handover_stall`, `live_tap_obeyed` | fails first: from the header alone (a compositor without the mark) one frame by neither in two of seven places; with the mark none, and no new double. The rule by itself |
| `live_mode_switch`, `live_store_forget` | the mode writer's one-bit switch and its bounds; the store's per-class clear |

In `server/tests/render/test_render_host.py`: `live_handover` (held, test key, reaches the parse) and the database copy.
In these cases the EXE, the compositor and the layer are stand-ins written from the rules above, so they prove the server's
side against those rules, not the real compositor: that is the SLOT's part. The mark is tested on the real compositor:
`shell/tests/test_model_filter.py`, `test_one_second_rule_marks_the_tap` (host option `--stall F:before|after`).

**GAP 5728** (2026-12-18 05:26 to 05:39 EST, commit 3c4be5ea5, the tree of tickets 5728 to 5732) `[C]`: the server, the proxy, the
compositor and the test programs compiled without a fix. `test_render_host.py`, the live option, hand-over and database copy cases: 10
of 10. `test_models.py`: ASan 58 of 58 and no ASan report; plain 57 of 58. The twelve `live_*` cases pass in both builds; the two
failing-first ones find the faults of the rules before (3 and 3; frames drawn by neither). The one failure, `scene_full_path`
(`block.word == 0` after 30 loops), was **the test's timing, proved in GAP 5731** (next paragraph). Corrected twice the same day: first
written here as main's known flake without a comparison, then as "cause not proved".

**The timing fault of `scene_full_path`** (2026-12-18, GAP 5731, plain builds, the branch against 2857647c8, the sources before 5728;
`server/evidence/5728/flake5728.sh`) `[C]`: the mode bits go 300 ms (the test's bound) after the last accepted frame, but the test
counted 30 loops, and a loop's `Sleep` calls take 3 to 16 ms by the timer's resolution. In 20 interleaved rounds of four programs
(each side as it is, and with a diagnostic line) the branch failed 1 of 40 runs and the sources before 0 of 40. In the one failure
the loops took 217.7 ms with no frame accepted; in the 39 other diagnostic runs at least 451 ms. With the timer set to 1 ms before
the loops **both sides fail 5 of 5** (88 to 90 ms, bit still set). `scene_poll_job` has the same 30 loops and failed once in a whole plain run
(that run's time was not measured); with the 1 ms timer it fails on both sides too, at 86 to 92 ms inline and 145 to 161 ms with the job.
Both cases now wait 450 ms by the clock, same assertion, and pass 5 of 5 each with the 1 ms timer. What shortened the sleeps in the single
failures is not known `[I]`: another user of the timer.

**How it is run:** `W=<work> bash server/evidence/5728/gap5728.sh prep models asan host srv shell` (a GAP), then
`server/evidence/5728/slot5728.sh` (a SLOT; its phases and gates are in its head). In a game: render.log's `models: live:` lines
and the end of the `models store:` line, ` live switches= ended= ... checked= both= neither= unchecked= latch_cleared= class_absent= empty= other_*=`;
`server/evidence/5728/other5728.py` judges the last ones per phase (tried on the first run's logs with the new names put in by hand).

### 6.3 The minimap, the path's markers and the arc (ticket 5729, impl-5729, 2026-12-18)

Written from the code; built and its offline cases run on 2026-12-18 (GAP 5729); live in both directions on 2026-12-19 (SLOT 5729,
6.10; until then "nothing live yet" stood here); the state of the proof is at its end.
`[C]` = read in this repository's source or in the research file named, `[L]` = an earlier live run, `[I]` = inferred.

**The arc and the path: one owner, changed only while nothing is shown** `[C]`

The two processes need not agree on a frame. Both overlays are short-lived, so the proxy keeps one owner for each, the game or
the server (`UiBridge::OverlayOwner`, `proxy_ui_bridge.h`), and changes it only while the overlay is hidden and no event of it
came for 5 frames. At a change the game's view bit and the posting of the overlay's records to the server change in the same
call of the frame hook (`proxy_ui_bridge_rt.cpp OverlayFrame`), before the game draws. Whatever the frames in flight hold,
they hold no overlay. Two rules follow:

- *An option changed while the overlay is on the screen waits*; the side that drew it draws it until it is gone. The log says
  so once after 1 s and once more after 60 s.
- *The last value wins.* The owner follows the option's newest value, so on and off again before the change was made is no
  change at all.

What "hidden" is: the bridge's listeners note every event of the two overlays in every mode. Arc: `SpawnArrowEvent` shows (also
with arguments the bridge refuses: the game gets them all the same), `RemoveAllArrowsEvent` hides. Path:
`DisplayMovementIndicator(true/false)`. The game makes the arc's record hidden, and its remove event hides it
(arrows-and-path-line.md) `[C]`.

**The ready state** `[C]`. The proxy hands an overlay to the server only while the server's pass can draw it. That state is a
block of its own in the main section, `VPShellOverlay` (`shell/common/shell_shared.h`, offset 592, 32 bytes, between the mode
block and the minimap block; static_asserts against both). Not the mode word: its bits start work in the compositor (unit
table, filters), and a ready bit there would have to be kept out of all of it. The compositor does not know the block. It
holds the bits, the server's pid, a generation, changes, losses and the server's count of frames drawn with each overlay. A
block of zeros (no server yet) reads as not ready, so `VPSHELL_VERSION` stays 3. The proxy takes the bits only while the
process of that pid runs, because the section outlives a server.

**What happens to the ready state**

| Case | What happens |
|---|---|
| The pass fails | after 3 failed draws in a row the bit falls (`Scene::publishOverlays`); the server's log has the LOUD line of the failure. If it stays away for 2 s the proxy writes one LOUD line and gives the overlay back to the game at its next hiding |
| The device is lost | the bit falls in the step that releases the pass and comes back when it is made again; within 2 s nothing changes, after it the same as above, and the server gets the overlay back once it is ready |
| A load | the passes stay, so the bit stays. The server hides both overlays at the load's begin |
| The server ends | not ready from the next frame. A dead server ends the game's picture anyway (D118, D242) |
| A start with the option on whose pass never came | since ticket 5732 (2026-12-18): after 10 s and 120 frames of the game the overlay goes to the game, shown or not, with one LOUD line, and to the server once its pass is ready (6.5). With 5729 alone nobody drew it |
| On, and the pass does not get ready | the game goes on drawing; one LOUD line after 10 s; the change is made by itself when the pass is ready |

**A load and the main menu** `[C, I]`. A new InGame environment (a load) makes both overlays "not known", and a change waits for
the next event that hides one. It does not wait for ever in play: `RemoveAllArrowsEvent` came 122 times in 30 turns `[L]`, and
`DisplayMovementIndicator(false)` comes when a move mode ends and at a unit's selection `[L]` (arrows-and-path-line.md). In the
main menu the frame hook does not run and nothing is drawn; a change waits through it. A session in which nobody selects a unit
keeps the old owner, and then there is also no path to draw.

**The path after a switch to on.** The interface raises a path once and shows it later, so the server must know the newest one.
While a change to on is open the listener keeps the newest path's records; at the change it sends "hidden", then that path (an
empty one when it kept none), and then live records. With the option settled at 0 the listener returns at once and reads nothing.

**The Arrows bit** (replaces "the proxy never sets Arrows back" in 6.1). `Mask::MayRestore` sets it back only when the game's
config mask has it, the same word by which the game decided at its start whether to start the Arrows system
(disable-systems-and-masks.md) `[C]`. Not because of the test switch's `keep=`: that says nothing about the system. River is
never set back. Where the bit stays cleared a line says that the game did not start its arc. Removing the question to the config
mask makes `shell_unit`'s `TestMaskOverlays` fail.

**The server's side** `[C]`. A switch to on makes the pass if it is not there. That opens the install's index (once
per session and only for the path, or for the arc's settings), while the game still draws: a hitch, not a gap (**corrected 2026-12-19:** since 5801 a worker
thread makes it and no frame waits, 6.16; before that, on the render thread:). Its length, the
render thread's time for the whole first switch, in the offline test of GAP 5729 (2026-12-18, the workstation, release build,
a synthetic camera on a 6x6 map; **not a game measurement**, one run each): path 943 ms, arc 616 ms, every later switch 0 ms. Most
of it is the index: 580 to 1,460 ms in the starts of those runs, the pass itself 87 to 126 ms (path) and 28 ms (arc). The
"1.3 to 1.5 s" that stood here was the index at a start in older logs. The player's number is the SLOT's (`hitch5729.py`). A switch to off
keeps the pass, because the server may still have to draw until the overlay is hidden; its memory stays (size not measured).

**A revision is taken only with a newly drawn frame** `[C]` (3.4). While the renderer holds its frames (a load, or an input such
as the plot table that has not come), a switch of any option waits with them and is made with the first frame after. Seen in
GAP 5729: revisions offered and none taken, with `fog: frames held from frame 1: no plot table from the feed` and `draws 0`.

**The minimap: route (a) decides, as before** `[C]`. The route already shows the game's own minimap until the server's first
picture is there and again when it is lost.

- *On:* the reader of the explored area starts, the option bit of the mask is set, and the route goes live when the server's
  picture of the current box is there. If the area cannot be read on this version of the game: one LOUD line, the old value stays.
- *Off:* the route ends, the view bit is set back in the same frame hook, and the box is marked `VPMMBOX_OFF`, which stops the
  compositor's copy. The game redraws its minimap in that frame `[I]`: until it does, the texture holds the server's last picture.
- *With the option off* the proxy keeps the newest texture announcement, and the server keeps its cities, its players and the
  newest dots, because their events come once. Without that a switch to on would show a minimap without cities until the next load.

**Cost with the options off (D255): counters, not numbers yet.**

| Kept with the option off | Counter |
|---|---|
| the minimap's listener (always installed) | proxy log: `minimap: the game draws its own; N announcements of its texture kept ...` |
| cities, players, dots of the minimap | render.log: `minimap: off: the cities and players kept up to date: N drains, ... X ms in all` |
| arc and path listeners, only after the option was on once in the session | proxy log: `arc: drawn by the game; N events seen ...`, the same for the path |
| arc and path never switched on | nothing installed; one flag test per overlay and frame |

**Limits**

- An offline player (sceneshot) has no proxy: `--live-option ServerArc=0` there goes on drawing the fed records.
- The scene recorder takes the minimap's key at its start; a switch while it records is not in the bundle.
- A switch to off of the minimap can count one live loss too many in the route's counters.
- The options' help texts said "nothing takes over if it fails" for the arc and the path; ticket 5732 corrected them
  (2026-12-18): the game draws again.

**State per option** (2026-12-18, the live part 2026-12-19)

| Option | Result | Proof |
|---|---|---|
| ServerMinimap | live, both ways `[L]` | code read; offline cases pass, plain and ASan (GAP 5729); 6.10 |
| ServerPath | live, both ways; held while a path is shown `[L]`; the first path after the first switch to 1 is still the game's (6.10) | the same |
| ServerArc | live, both ways; held while an arc is shown `[L]`; the first arc after the first switch to 1 is still the game's (6.10); back to the game only where it started its Arrows system | the same; no EXE without that system was run |

The cases and what each one would show:

| Case | Shows |
|---|---|
| `ui_bridge_test`, "5729 owner" | 0-1-0-1 and 1-0-1-0 with a showing between; a change while shown, both ways; a busy overlay; on and off again quickly; after a load; a pass lost briefly, for long and back; never ready. Every step checks that no change falls into a showing |
| `ui_bridge_test`, "5729 seen / posting / a load" | what the listeners note; no record while the game draws; the newest path sent at a change; a kept path dropped at a load |
| `shell_unit`, `TestMaskOverlays` | the three view bits 0-1-0-1; Arrows not set back where the game did not start it |
| `options_boot_test` | the three options reach their own sink, both ways |
| `test_render_host.py`, `live_minimap`, `live_path`, `live_arc` | the server's passes from both start values; made once; the ready block |
| `minimap_copy_host`, section 0-1-0-1 | the compositor stops and starts its copy |

The game is a stand-in in these cases. That its arc and path really come and go with the view bits, and that no frame shows two
minimaps, is the SLOT's part. There the proxy's own lines give the numbers: every change to the server says in how many frames
the server drew while the game did (right: 0), every change back how many frames the overlay was shown and the server drew.

**GAP 5729** (2026-12-18 05:40 to 06:00 EST, branch task-5671-build1, the tree of tickets 5728 to 5732, with GAP 5728's server,
proxy, compositor and render host builds) `[C]`: ui_bridge 9/9, options_boot 13/13 and test_proxy_rt `--only-shell` 245/245, each with
ASan; the compositor's minimap copy 6/6, with ASan 152 checks; the scene player 194/194 on the hardware adapter; both red copies
failed by the named check (the Arrows bit: shell_unit lines 1250 and 1252; the change only while hidden: "5729 owner"). No fault
of the product was found. The render host's path and arc cases failed at first by the test: with an install the fog, shadow and
ice scenes start and held every frame, and the run was too short. Now those scenes are off, the run ends when the last revision
was taken (limit 90 s), and every switch must be followed by two seconds with drawn frames. One expectation changed: the ready
block's `losses` is 0 while the server runs and 1 after its end (the test wanted 0 after the end, but the bit is cleared there
and `losses` counts that). Then 6/6 plain and 6/6 with ASan. The ASan build needs a scratch copy with one rename
(`server/evidence/5729/asan_tree.sh`: C4456 in residency.cpp since 5612, corrected by 5643, not on this branch yet).

**How it is run:** `W=<work> bash server/evidence/5729/gap5729.sh prep bridge options shell shellasan srv rt red host hostasan
player` (a GAP; `red` takes one check out of a scratch copy for each of two suites and wants them to fail), then
`server/evidence/5729/slot5729.sh` (a SLOT; its phases and gates are in its head, its stimuli in `live5729.lua`).

### 6.4 The units (ticket 5730, impl-5730, 2026-12-18)

Written from the code; built and its offline cases run (both GAPs 5731, 6.6); live since 2026-12-19 (SLOT 5731, 6.9); the state of the proof is at its end.
`[C]` = read in this repository's source or in the research file named, `[L]` = an earlier live run, `[I]` = inferred.

**With ServerCombat = 1** (the default) the fights' trigger stream goes and comes with the units: 6.6 (ticket 5731, the same day;
until then the switch was held with ServerCombat = 1, by `LiveHandOverRowsOf` and `SinkServerUnits`; both holds are out).

**Who draws in a frame** `[C]`. The compositor drops every unit draw of the game in frame P exactly when the latch of Present
P - 1 has the unit bit: from the first such frame, with no hold per key as for the models. So `UnitHandOver`
(`units/srv_units_mode.h`) has one rule: during a switch the server draws the units' passes (reflection, scene, particles) in a
frame exactly when the newest latch older than the frame has the bit. The latch is sampled by 5728's corrected code, now shared
(`srv_latch_ring.h`). Before this ticket the server drew whenever its unit scene existed: on = units drawn twice, off = frames
without units (the case `live_gate` runs that old rule too and wants both faults).

- *The shadows* need no rule of their own: the server casts its units' shadows into a shadow map only when that map's slot says
  that the game's unit mask was dropped. After a switch off the scene goes on until no bound slot says so.
- *A switch on is over* at the first drawn frame whose latch is newer than the bit by two Presents. The one before may have read
  the word between an off and an on made within one frame.
- *Without a switch* nothing is sampled and the server draws every frame, as before.

**On** `[C]`. The unit scene opens as at a load: after a start with 0 the art pre-check runs first (16 to 24 s in older logs
`[L]`), after a switch off it does not run again. Until the scene is ready it begins its frames and draws nothing, and the game
draws; the log line for the player says so. Ready also needs the units' positions, because they are asked for only then: the wait below. One LOUD line
after 60 s without readiness. **Off** `[C]`. It waits for a moment
without a fight held by the server (a line at once, LOUD after 60 s, and it goes on waiting). Then the bit is cleared, the server
draws until the latch is clear of it, and the scene is *parked*. A second switch at any moment turns the hand-over round; on
again while an off still waits changes nothing. A load during either goes through the load's own rule.

**The wait for the positions at a switch on** (corrected 2026-12-18, commit e9f264821) `[C]`. The Lua bridge sends a frame mark
only in a frame with at least one position (`FlushPositions` returns at 0), and the game gives a position only while a unit moves. The
first rule, "ready after a frame mark", therefore never acted in a game where no unit moved: the game went on drawing the units, with the
LOUD line after 60 s `[L]` (ticket 5770's job 20261218-181059-5d7e: three switches on, `positions=0 exe_frame=0` to the end). Its offline
case fed a mark by hand and passed. The rule now (`UnitsHost::positionWaitStep`): the wait ends at the first mark, or when at least 2 s
**and** at least 30 of the game's frames passed since the first frame after the switch without one. Both, so that a standstill of the
game or a client under one frame a second is not taken for units that stand. render.log says which: `units: live: positions: first
position mark after N ms, M frames` or `... no unit moved in N ms, M frames`; while it waits, `units 1s` ends its position part with
`position_wait_frames=M`.

- *A standing unit without a position is where the game has it:* on its plot's centre, also two units on one plot, embarked stacks and a
  unit in a city (unit-server-scene.md 12.1 `[L]`: no shift of shared plots; 17.7.6: 0.00 from the centre at an arrival). It is the state
  of every unit after a load and of a unit after its arrival record.
- *If a unit does walk and its first mark comes later than the wait:* the server draws it at its plot's centre until that mark. Never
  twice and never by nobody: the latch changes both sides in one frame, as before.
- *When the listeners go in:* after a start with ServerUnits = 0 at the first Lua call into the DLL after the switch, looked at every
  250 ms (`OnLuaEntry`); from the second switch on they are in. With no such call they can go in later than the 2 s: at rest the
  interface made 2 calls in 30 s (proxy-design.md, the idle window). That costs nothing while nothing moves. A walk brings the call
  itself: the stock unit flags ask the DLL at each position; the EUI flags at the start of each plot step, so that a unit which is already
  between two plots at the first switch can stay unseen to the end of that step `[I]`.

**Does another switch wait for something that comes only when something happens?** (read for MC-B, 2026-12-18) `[C]`

| Option | What its switch waits for | At a standstill |
|---|---|---|
| ServerCities, ServerLandmarks | the models prepared, records of the game's own draws, which come with every frame | acts (SLOT 5728 `[L]`, 6.7.2) |
| ServerMinimap | the server's picture of the box; the texture's announcement, cities, players and dots are kept while it is off | acts `[L]` (6.10) |
| ServerPath, ServerArc | the overlay hidden and 5 frames without an event of it; after a load "hidden" is known only with the next event | after a load the change is made at the next event (6.3); until then no overlay is on the screen, so nothing is drawn wrongly |
| ServerFarmFields | the next load | by design (6.5) |
| ServerCombat (route S) | no fight held by the server; the shell's answer, which its frame hook gives without an event | acts |
| ServerUnits off | no fight held; the latch; the next copied shadow map | acts (5770's job `[L]`: 80 to 110 ms, three times) |
| every one | a newly drawn frame (3.4) | waits with a held frame, then acts |

**Parked: what a start with ServerUnits = 0 now pays (D255)** `[C]`. A figure's look comes from a seed that depends on every
unit event since the process began, so it cannot be made up at the switch. With ServerUnits = 0 the
server therefore makes the unit scene at its start and parks it: the DLL side's unit records are written, the table, the seeds
and the civilians' work are kept; no database, no controller, no renderer, no drawing. Since 5731 also with ServerCombat = 1 (6.6).
Nothing is made when a test's own `render_units` line wins. Counters, once a second in render.log: `units parked 1s: table=
table_mb= batches= events= feed_ms= | turn= last_turn_events= last_turn_ms= max_turn_ms=`, and `units parked totals:` at the end.
They cover the render thread; the DLL thread's share and the memory were measured in SLOT 5731 by the same build with and without
the parked scene (2026-12-19, 6.9): no difference above the noise of one run each, at most 14.3 ms of feed in a turn on a Huge save.

**What the player sees at a switch on**

| What | Expected |
|---|---|
| Place | the plot's centre for a standing unit, the game's newest position for a walking one (the wait above) |
| Facing | the same as the game's for a unit that was made, embarked or has walked: the table takes the facing at those events, and keeps it at a teleport, as the game does (unit-server-scene.md 2.2) `[C, L]`. A unit that last turned **in a fight** without moving may turn at the hand-over: the fight sends no facing `[I]` |
| Pose | fortified and working units keep it (record flag, kept work) `[C]`. The idle clips start anew, so a standing figure's movement jumps once, in one frame, at a switch either way `[L]` (6.8.3; was `[I]`) |
| Work in progress | a walk under way at a switch to 1 goes on at the right place, and since ticket 5802 (6.14, 2026-12-19) in its look too: the server's figures run from the take-over to the arrival `[C]`. Before 5802 they jumped into their standing formation in one frame and slid to the goal in their standing pose `[L]` (6.8.3, corrected 2026-12-18; was "goes on from the next position"); a fight of the game's that runs at that moment is not shown to its end by the server `[I]` |
| A hitch | the controller and the databases open on the render thread at the switch; at a load the same work is hidden by the load's screen. Measured 74 to 530 ms; since 5801 a worker thread does it (6.16, corrected 2026-12-19) |

**The proxy's side** `[C]` (`SinkServerUnits`): on asks the Lua bridge for the position listeners, which stay on after an off
(their cost stays too), and sets the farm guard's tread filter through its environment key, read every second. The filter acts up
to a second later, and at a switch on before the server draws: for the opening the landships show no tread effect.

**Limits**

- An art fault found by the pre-check at a switch on refuses the switch, and the game goes on (6.6; until 5731 it ended the game
  with the report, as it still does at a start with 1, D118).
- An off right after an on can wait for a worker that still opens the renderer (a hitch, not measured; 5801 did not change it).
- A scene recording that began while the units were parked has no units in it after a switch.
- In a network game the option stays held, by the proxy and by the server (as any option whose network field is not "picture").

**The hand-over checks itself** `[C]`: over every frame of a switch and 4,000 after it, it compares who drew with the latch that
ruled the game's draws. `units 1s` ends, only after a switch, with `live drawn_by= off_due= checked= both= neither= unchecked=
shadow_checked= shadow_both= shadow_neither=`; a frame drawn by both or by neither is a LOUD line (20 at most).

**State** (2026-12-19): ServerUnits is live both ways `[L]`, with ServerCombat = 0 and 1 (SLOT 5731, 6.9; before, 2026-12-18: nothing live). The offline cases
pass, plain and ASan (GAP 5731, 6.6).

| Case | Shows |
|---|---|
| `test_units_mode`, `live_gate` | the same game with the rule of before and with the gate: doubles at on and gaps at off, then none |
| `live_both_ways`, `live_second_switch`, `live_load`, `live_fight_wait` | 0-1-0-1 and 1-0-1-0; a second switch at each of eight moments of the first, also during the opening; a load during on, off and parked; an off that waits |
| `live_no_switch`, `live_no_compositor`, `live_writer`, `live_rules`, `live_lookup` | ServerUnits = 1 without a switch: one write of the word, no counter; the headless server; no loss counted while off; the double by a latch between two writes; the server.cfg lines (all 16 pairs of the two options since 5731) |
| `test_scene_units`, `live_start_parked`, `live_park_again`, `live_park_precheck`, `live_waits_positions` | a scene parked from the start draws the same figures as one that never was; no second pre-check; off during the pre-check; ready at the first mark; without one after 2 s and 30 frames and not before, twice in one session; a late first mark; a standstill of the game does not end the wait |
| `options_boot_test` | the sink both ways; held in a network game |

**How it is run:** `W=<work> GAME=<an install to read> bash server/evidence/5730/gap5730.sh prep units asan options host srv
shell` (a GAP), then `server/evidence/5730/slot5730.sh` (a SLOT; phases and gates in its head); for both tickets at once 6.6's
two scripts. The moved
latch ring is the models' code too: 5728's GAP covers it, from the same tree.

### 6.5 From the next load: the farm fields and the mechanism; all eight options (ticket 5732, impl-5732, 2026-12-18)

Written from the code; built on 2026-12-18 (GAP 5728) and its offline cases run in part, nothing live yet (Proof, below). `[C]` = read in this repository's source,
`[I]` = inferred.

**The order of a load** `[C]`. The server outlives an in-game load (6.1), so both sides take the value at the load itself:

1. *In play* a change is a revision as any other (section 3). The server says `ServerFarmFields = 1 waits for the next game started
   or loaded; this game keeps 0`; nothing of the picture moves.
2. *Before the proxy forwards `ICvGame1::Init` or `::Read`* `LiveOptionsBeforeLoad` (`proxy_options.cpp`) looks at the file once
   more, sends a revision that was not sent yet, runs the sinks of `ProxyLive::kLoadOptions` (`SinkServerFarmFields` sets or
   takes back the farm guard's key) and sends **the same newest revision a second time: "a load begins"**. The line: `acts from this
   load on (ICvGame1::Read; the game before had 0)`.
3. *The server* arms that revision's values (`OnMessage` -> `LiveNextLoad::loadBegins`). The first height field after it
   (`Scene::tapPoll`) takes them, once, and makes or drops the farm producer (`Scene::farmInit`). Its line says `acts from this load on` too.

A field without the word (the same game's terrain copied again in play) takes nothing. A producer made here is complete: it reads
the whole plot table at the new load's first world. The game's side needs no second step: the farm guard is installed whatever
the start's value is, and its skip follows the key while the game runs.

**The load's decal set comes before its height field** (2026-12-19, SLOT 5732's fault, #50787; repaired the same day). `[L]` In all six in-game
loads of the SLOT the game's last decal set came 0.4 to 1.2 s before the field. So at ServerFarmFields 1 -> 0 the farm producer, still there, joined
the server's fields to the new set; at the field the option acted and the producer went; nothing joined the set again, and the server's fields stayed
on the screen until the next load (pictures of two loads, 76 and 122 s without a new set). 0 -> 1 was right: the new producer hands over a set of its own.
`[C]` Joining the set again would not have been enough: a field of the last one's size keeps every tile whose heights are the same, with its bake (in that
load 1,276 of 1,276 tiles stayed resident and 6 changed). `Scene::farmRejoinStep` pays both, once, when the decal set of the newest load is there and the
roads do not hold it: the set joined as the scene is now, then every tile raised. Its line: `farmfields: the producer went with load N: decal set
generation G joined again without it, every tile baked again`. Nothing at any other load.

- *What it costs (D255):* one bake of the kept tiles, after the load, only at a load where the option went from 1 to 0. `[L]` (6.13, one sample each): Huge, 5,345 tiles: the whole map was right 21.1 s after the
  field, while the load before it, with nothing kept, took 31.2 s; Tiny, 1,276 tiles: 3.7 s, against 1.5 s at the load after it, which kept its bakes. Under the load's
  screen for the most part; the tiles in view come first.
- *The debt is the tiles', not the game's:* a load that is broken off or a way back to the main menu leaves the tiles as they are, so the next load of a
  map of the same size pays. A change back to 1 before it is paid: the same, with the producer's fields joined.
- *The other options:* no other option of this group has its side in the renderer. RoadLayout and FixPillageAtOnce make the terrain's device objects
  again with the producer gone already. FixFieldsOverRoads had a fault of this kind of its own, on main since 5670: `Scene::init` gave the new residency the
  set before it took the option's new value, so a change in the running game waited for the game's next decal set; the value is taken first now.
- *Proof:* `server/evidence/5732/gap5732r.sh`; `test_decal_wiring.py`, the cases `farm_fields_*` and `fields_under_roads_*`: five of the six fail on the
  sources before the repair, the mirror (0 -> 1) passes on both.
- *An older save of the same map at 1 is right* (read as a fault first, 2026-12-19, and taken back): the load's plot table comes about 4 s before the field
  (08:59:49.205 against 08:59:53.842; 09:11:23.933 against 09:11:28.290), so the running map's producer lays the farms out anew and raises the tiles of those that went.

**To add an option of this kind:** a row in `kLoadOptions` with its sink (proxy), a row in `LiveNextLoadRows` with its server.cfg
key (`srv_live_handover.h`), its part in `Scene::setNextLoad`, group D in the option table.

**What can go wrong, and what then happens** `[C]`

| Case | What happens |
|---|---|
| The post before the load fails, or a sink refuses | the game's side is put back before the load goes on; one LOUD line; both sides keep the old value and the next load tries again |
| The server got the value in play, but not the word of the load | the same: without the word it takes nothing |
| A message older than the newest | dropped as stale. There is one counter for play and loads, so a late message cannot bring an old value back |
| The load itself is given up | both sides have the new value armed or taken, and the next field finds them equal |
| The file changes between the proxy's and the server's read at a start | no difference: the server's first value is the proxy's line in server.cfg, not its own read |
| A change of the mods (the proxy boots again in one game process) | each boot starts a server process of its own, and the proxy waits for the old one's end first, so nothing armed is carried over |
| A change while a load's screen is up | that load keeps the value it began with; the change counts from the load after it |
| A test's own `render_farmfields` line in server.cfg | it wins, as at a start |

**Locks** `[C]`. `OnMessage` runs on two channels (the DLL's thread and the main thread's), so it has a lock of its own for the
order (`OrderHold`, `srv_options.cpp`). It is taken before the locks of the stored values, the log, the render side's offer and
`LiveNextLoad`, never after one of them, never held while waiting, and the DLL is never called under it. On the proxy
`g_liveCs` is never held across a wait for the main thread, and the step before a load runs before the terrain pool's lock is
taken.

**Two faults of a second boot in one game process, fixed here** `[C]`, not seen in a game. With ServerFarmFields = 1, then a
change of the mods, then 0 in the file and another change of the mods, `VPSHELL_FARM_BUILDER=0` of the earlier boot stayed and
nobody laid out farm fields. The key is in main since `b6e42612a` (2026-11-18), so by reading the released 0.1b9 has it (its pin was
not checked). The tread filter's key had the same fault with ServerUnits 1 -> 0. `OnBoot` now takes back a key that an earlier
boot had set, and only such a key.

**The arc and the path at a start** `[C]`. With the option on from the start and a pass that does not get ready, nobody drew the
overlay. Now the proxy gives it to the game after 10 s and at least 120 frames of the game (a stall alone does not count):
`options: LOUD: [Renderer] ServerArc = 1 is NOT in effect: 10 s into the game the server is still not able to draw ...`, with the
reason and a count. No overlay is drawn twice by it, since the server had none. The server takes it over once its pass is ready.

**The other options of group D.** AircraftDamageSmoke (group A since 5980) and FixUnknownWonderBase stay with the server alone and go out at once, as in
5.4 and 5.5. FreeTerrainReserve, PackTerrain (5780) and LeaderScenesKept (5822) take the file's newest value in the step before each load; FreeTerrainReserve 1 -> 0 does not set the reserve
aside again, because the pools grow only to the map's need. SaveStreamReadAhead takes it at each load since 5739 (2026-12-23); LeaderScenes is E (section 2).

**What the menu has to show.** For these options there are two values: the file's (what the next game gets) and the running
game's, `ProxyLive::RunningGameValue(id, &value)` (false for an option that is not of this kind). Where they differ: "from the
next game you start or load".

**Limits**

- Cost without a change (D255): one look at the file's time and size per load, no message.
- Only picture-only options may be on the list: the proxy does not ask the network hold here. If ServerUnits or ServerCombat were
  cut to this group, that question has to be added.
- The scene recorder writes the value its game has.

**Proof** (2026-12-18): the first two, the fourth and the fifth row passed in GAP 5729, with ASan; the rest in GAP 5731: the third,
plain and ASan, with its negative build failing as it must; the fourth plain; `test_options` 1,873 checks on both trees, the groups'
counts among them; the three red copies fail by the named checks.

| Case | Shows |
|---|---|
| `options_boot_test`, `TestNextLoad` | 0-1, 1-0, 1-0-1; changed back before the load: nothing sent; a post that fails once and twice; the value received without the word; a sink that refuses; a second boot; AircraftDamageSmoke and MaxFrameRate as before; FreeTerrainReserve |
| `shell_unit` | the key before a load, both ways; the two keys after a second boot (fail without the fix) |
| `server/tests/live_options` | `OnMessage` from two threads, the word of a load, stale messages; its negative build without the lock must fail |
| `test_render_host.py`, `next_load` (3, pass with ASan in GAP 5729) | from both start values: waits in play, taken at the next field, once; a test's key wins |
| `ui_bridge_test`, "5732 owner" | a pass that never comes, with the overlay hidden, shown and not known; a late pass; a long stall; the option off before the wait is over |

**How it is run:** `W=<work> bash server/evidence/5732/gap5732.sh prep table options bridge live host hostasan srv rt red shell` (a
GAP), then `server/evidence/5732/slot5732.sh` (a SLOT: the change, the in-game load, the picture against a fresh start at that
value, both directions; a change under a load's screen; a start with ServerArc = 1 whose pass is kept away by the server.cfg
line `render_arc=0`). Run on 2026-12-19 (6.11): the game does lay its farm fields out again at the load after 1 -> 0, **but the server's fields stay on the screen there: a fault, repair open.**

**All eight options of group C's first list** (2026-12-18; the live proofs so far: ServerCities and ServerLandmarks 6.7.2 and 6.9, ServerUnits and ServerCombat 6.9, ServerMinimap, ServerPath and ServerArc 6.10, ServerFarmFields 6.11, 2026-12-19). "Live" = in a running game, both ways.

| Option | Result | Group now | Ticket | What limits it |
|---|---|---|---|---|
| ServerCities | live `[L]` | C | 5728 (6.2, 6.7.2, 6.9) | nothing |
| ServerLandmarks | live `[L]` | C | 5728 (6.2, 6.7.2, 6.9) | a hitch with RoadClearance |
| ServerMinimap | live `[L]` | C | 5729 (6.3, 6.10) | the server's first picture; the game's stays until then; the picture stands once for 0.3 s at the first on |
| ServerPath | live `[L]` | C | 5729 (6.3, 6.10) | waits while a path is shown; 0.55 s once at the first on (since 5801 on a worker); the light column stays since 5803 (6.17) |
| ServerArc | live `[L]` | C | 5729 (6.3, 6.10) | 0.45 s once at the first on; waits while an arc is shown; back to the game only where it started its Arrows system |
| ServerUnits | live `[L]` | C | 5730 (6.4), 5731 (6.6, 6.9) | the picture stands once at each on (6.9); an off waits for a moment without a fight of the server's; an on that fails before the hand-over is refused until the next start |
| ServerCombat | live `[L]`, only where ServerUnits = 1 | C | 5731 (6.6, 6.9) | the picture stands once at each on (6.9); both ways wait for a moment without a fight; nothing once route S was disarmed in this process |
| ServerFarmFields | from the next load, both ways `[L]` (6.13; the fault of 1 -> 0 in 6.11 is repaired) | **D** | 5732 (here, 6.11, 6.13) | the game would build every farm again in play (6.1) |

### 6.6 The fights: ServerCombat, and a refused switch of ServerUnits (ticket 5731, impl-5731, 2026-12-18)

Written from the code; built and its offline cases run on 2026-12-18 (GAP 5731, below); live since 2026-12-19 (SLOT 5731, 6.9). `[C]` = read in this repository's source, `[I]` =
inferred. The server half was read by lead-0042 (epic 0042's lead) before it was committed; the proxy's route S code is unchanged.

**What is switched** `[C]`. With route S the server plays the fights of its units, and the game's own process (the shell) plays their
sounds and effects from the server's trigger section. The server asks for it there once per stream ("generation"); the shell
engages when the section says *taken*, and disengages, without its final disarm, when it sees an undecided or stopped section or a
new generation. So a switch is the server's alone: **off** takes the tap away from the unit controller first and then stops the
stream; **on** makes a *new* stream and section writer (a stopped one is never started again), asks, and gives the controller the
tap in the same step in which it marks the answer as taken. The armed state of the shell stays through an off, so the next on
engages without a load.

**One wait for both options** `[C]`. Both ways act at the first moment without a fight that the server holds: playing, queued, or
taken from the DLL's feed and not begun yet. One line when the wait begins, one LOUD line after 60 s, and it waits on; the same
rule covers 6.4's off and the last shadow map. The LOUD line's offline case is `live_wait_loud`, which moves the test program's own clock.

**The order when the two options change together** (units, combat) `[C]`. The fights follow the units: the stream exists only while the
server draws the units, and neither is ever on without them.

| From | To | What happens |
|---|---|---|
| 1, 1 | 0, any | one wait, the stream is closed, the units are handed to the game, the scene is parked |
| 0, any | 1, 1 | the units first (6.4); from the frame the server has them the stream is opened and taken at a moment without a fight |
| 0, any | 1, 0 | the units only |
| 1, 1 | 1, 0 | wait, the stream is closed; the server goes on drawing the units, the game plays the fights' sounds and effects |
| 1, 0 | 1, 1 | the stream is opened at once, taken at a moment without a fight |
| 0, 0 | 0, 1 and back | nothing to do; the value counts at the next switch of the units |

**What the player hears and sees**

- *At a switch on:* every fight called from shortly before the moment the server marks the stream as taken until the shell's next
  frame has its hits twice in sound and its effects twice; its figures are drawn once. *At a switch off* the mirror case: such a
  fight has no sound and no effect. No watchdog fires and no report is written. Usually no fight falls into this window; in a
  burst of AI fights several may. The same window exists at every start with ServerCombat = 1 `[C, by lead-0042]`.
- *At a switch off* every sound that the server's fights started and that still rings, and every effect that lasts, stops. The
  proxy may then log one LOUD line that the server could not play a fight; it is harmless.
- *A hitch at a switch on:* opening the stream read the install's effect files on the render thread: 225 to 421 ms on a small save, once 1.7 s on a Huge one `[L]` (6.9). Since 5801 a worker
  thread reads them and they are kept (6.16, corrected 2026-12-19); the server logs
  the milliseconds with the line "the trigger stream is open", and the SLOT quotes them.
- The projectile speeds that the stream's start writes into the fights' tables are put back at an off, so that a ranged fight has
  the same timing as in a session that started with ServerCombat = 0 `[C]`.

**When nothing happens** `[C]`. ServerCombat = 1 with ServerUnits = 0 only stands ready, and the log says so. If route S was disarmed or
could not be armed earlier in this process, a switch on does nothing before the next start of the game: one LOUD line on each
side says so. In a network game the option is held as before.

**What a start with ServerUnits = 0 and ServerCombat = 1 now pays (D255)** `[C]`. Until this ticket such a start made no unit code at all,
because the switch was held. Now the units can be switched on there too, so it keeps the parked unit scene like a start with 0
and 0 (6.4). ServerCombat = 1 is the default: **every** player who turned ServerUnits off pays it. Number: the SLOT's phases
`cost parked` and `cost none` (the server's own test line `render_units=0`).

**A refused switch of ServerUnits (the MC's decision, 2026-12-18)** `[C]`

- *Which failures:* anything that fails at a switch from 0 to 1 before the unit bit was set for the first time after that switch: a
  unit's picture files in the pre-check, the controller, the unit renderer, the units' shadow, a compositor that reports that it
  cannot drop the game's units. Until that bit the game has drawn its units in every frame, so nothing has to be handed back.
  From the bit on, and at a start with 1, the failure is fatal as before (D118).
- *What the server does:* one LOUD line, the units stay the game's, the scene is parked, `live-refused.txt` in the run folder (process
  id, option, value, the sentence, the detail), then one bit in the last word of the overlay block of the shell's section. The word
  is 0 from the moment a server attaches, whatever an earlier server left there.
- *What the proxy does:* only after a switch on it looks at that word, about twice a second. Then one thread writes the report
  (stage `live-refused`, no popup), puts down the entry for the menu, logs one LOUD line and sets the options file's line to 0. A
  file of another process id is not used; the sentence is then "the server could not take the units over".
- *For the options menu:* `ProxyLive::RefusedInProcess(id, &value, &why, &report)` (`proxy_live_apply.h`), from any thread. The entry
  exists before the file is written, the write makes a revision of its own, and the entry stays until the process ends.
- *A later 1 in the same process* reaches neither side's code: it is refused at once with the same sentence, and the line goes back to
  0. If the player had already set 0, nothing is written and no revision is made. If the file cannot be written, a LOUD line says
  that it still gives 1 and that the next start tries it.
- *With ServerCombat = 1:* the state is that of a start with 0 and 1: the game draws the units and plays the fights, and the trigger
  stream is never opened.
- *Headless, without a compositor,* the rule is the same: refused until the first bit.

**Why ServerCombat has no refusal** `[C]`. A stream that does not open was never fatal: the units are drawn, the game plays the fights, the
line "the shell has route S off" or the route S report of the proxy says why, and the next start with 1 does not fail either.

**Tried and not taken**

- Stopping the section writer and starting it again: it is made once, and a second start on the same object is not what the shell's
  side of a new generation was tested with (lead-0042). A new stream object per switch instead.
- A separate hold in the server for ServerUnits with ServerCombat = 1: not needed once the stream follows the units.
- The case "a fight that runs across the switch to on never leads to NO ANSWER" is not in `test_trigger_emitter.cpp`: the rule is not
  in the emitter, which never sees that fight, but in the unit scene's step that gives it the tap. It is in `live_combat` and
  `live_combat_walk`.

**Two traps for the Lua of a SLOT** `[C]`, and seen live before: `Unit:CanMoveOrAttackInto(plot, x, y)` and
`Unit:GetFacingDirection(x)` read *numbers*; a boolean there ends the script with "number expected, got boolean". Write `0, 1`.
`PushMission`'s eighth argument is a mission AI type, not a mission. A fight is shown only with quick combat off.

**Proof** (2026-12-18): all rows pass offline, the last one in GAP 5729, the others in GAP 5731; nothing live. The tree before does not
compile with these cases, so their failing-first arm takes each rule out of a copy of the product (`red5731.py`, below).

| Case | Shows |
|---|---|
| `route_s_test`, switched off and on twice | the shell: engaged, released without the final disarm, engaged again by a new generation, twice |
| `test_units_mode`, `live_lookup` | all 16 pairs of the two options' old and new values; every option of group C has its row |
| `live_combat_pairs`, `live_combat_wait` | the order of the table above; an off and an on that wait for a fight; a second change during the wait |
| `live_refused` | a fault in the pre-check, another one, a compositor that cannot drop: refused once, the word after the reason, no stream, a later 1 ignored; after the hand-over and after a start with 1: fatal |
| `test_scene_units`, `live_combat`, `live_combat_walk` | the real unit scene: 0-1-0-1 without a load, the tap only once taken, a fight across the switch, also one behind an open walk; the tables put back |
| `live_wait_loud` | 59 s of a wait: no LOUD line; 61 s: one, once per wait, each wait from its own start; for ServerCombat on (the shell's answer, a fight held), ServerCombat off, ServerUnits off and on. Not covered: the wait for the last shadow map |
| `options_boot_test` | both sinks; the network hold; `TestRefused`: the entry before the file's write, a later 1, 0 already in the file, a read-only file, another server's file |

**GAP 5731** (2026-12-18 06:04 to 06:53 EST, branch task-5671-build1) `[C]`: no fault of the product was found; four of the tests were wrong
and are corrected. route_s 9/9. `test_units_mode` 38/38, plain and ASan. `test_scene_units` plain 244/244 (the runner 7/7); ASan: 244/244, in parts, no report.
The runner itself cannot pass with ASan: its limit of 900 s is under the whole suite's time there, so the program is run directly. The
server, the proxy and the compositor of the SLOT built (VP64Server.exe 345f57600313332f). Tests corrected: `live_start_parked` read a
unit's seed before any frame, while a creation has none before its group's end (`srv_units_seed.h`); `test_live_options` did not
compile with MSVC, so not with ASan (C3493); `scene_full_path` and `scene_poll_job` counted loops where the rule is a time (6.2). A trap
for a later GAP: build folders copied from another GAP keep that GAP's CMake cache, and building in them again fails. Take an empty work
folder when `reuse` refuses.

**The second GAP 5731** (2026-12-18 19:02 to 19:50 EST, build at 0df061a02, tests at 263204e47, pin f3ecf56a4) `[C]`: the build for SLOTs 5731,
5729 and 5732, folder `C:/c5-64bit-work/5671/gap4` (it replaces gap3: 6.4's wait for the positions is in it). VP64Server.exe 3bd4312d9008ac56,
proxy 173587f9848d65d3, shell_composite.dll 0291c69bc5c352a2; the x64 DLL 4d9ff7cdb6f8e18b unchanged. Units suite whole, plain:
runner 7/7; `test_units_mode` 39/39 and the six switch cases of `test_scene_units` plain and ASan (the rest of `test_scene_units` was not run again with ASan).
The failing-first arm: 14 rules of 5730, 5731 and the new wait, each taken out alone, fail their named cases (two of them one case more);
with none taken out all 45 cases pass; the shell's two route S rules and the refusal of a later 1 fail theirs. The render host's live cases:
17 of 18 at the first run; `test_live_path_on_off_on[0-values0]` failed because the path's first opening took 3.2 s on the loaded machine and
the next revision came before two lines of drawn frames; alone it passed. Three faults of the tests, none of the product: one check
of `live_waits_positions` counted its own line wrong, and twice the red arm handled c5render's folder wrongly (a copied CMake cache refuses; the
mode test wants the two libraries below `--out`). `server/evidence/5731/gap2-2026-12-18.txt`. How: `W=<new folder> GAME=<install> bash
server/evidence/5728/gap5728b.sh check build set units`, then `python -I server/evidence/5731/red5731.py --w <new folder> --game <install> --c5render
<W>/units/c5render` (about 13 min).

**How it is run:** `W=<work> GAME=<an install to read> FROM=<the W of 5728's or 5729's GAP> bash server/evidence/5731/gap5731.sh prep route
units asan rest` is one GAP for what is left of 5730, 5731 and 5732 (about 53 min, a guess). `server/evidence/5731/slot5731.sh` is one
SLOT for 5730 and 5731 (about 110 min, a guess; run through slots.sh, 6.7): melee, ranged, a kill, an air strike and a city's strike; the fights before any
switch are the fresh start that the later ones are compared with. A city strikes once a turn, so the script ends a turn when no
city can any more. Not in it: naval and embarked fights, a fight for a city, an interception; they take the same stream and tap. What only the SLOT can show: that the game plays its fights whole again after an off, and the sound.

**Main's newer fight and wait rules under a live switch** `[C]` (lead-5671, 2026-12-19, read at the merge of main 042a47bcc; the SLOTs of 2026-12-19 ran on a build without them):
- *5778, the hold's bounds do not count a standstill over 1 s.* The opening of the trigger stream holds the main thread for 0.22 to 0.33 s (6.8.3), below that limit: no line and no effect. On a disk on which it takes longer than 1 s the rule now helps: the held fights' bounds move past it.
- *5778 reads the server's waiting messages before a bound is judged.* In a frame in which a bound is due **and** the server closes its stream, the reader can disengage the shell inside that step, while the step goes on with the gate as it read it before. It can then call the stalled queue on a hold that the next frame would have let go.
  That needs a hold that has waited 14 s or more at the very frame of an off, and an off waits until the server holds no fight. Not changed `[I]` that it never shows.
- *5783, one lost fight is let go.* Its memory (one fight, 10 minutes, one fight played since) belongs to the process and stays over a switch off and on, as over a load: switching off and on does not give a broken server a second free loss. A fight that a switch off leaves to the game is released as "not taken", which is no loss.
- *5794, the server is told which fight was let go.* The word belongs to the trigger section's generation, a live switch to 1 makes a new one, and its reader starts at the count it finds, so nothing of before the switch ends a later fight. Ids that wait in the feed go at a switch of ServerUnits (a new feed); at one of ServerCombat alone they stay, which is harmless: the EXE's event ids only rise.
  It shortens an off: a fight that was let go no longer keeps the server's fights "running" until its own limit.
- *5776, the copy of the stream.* The store's line at the first switch of ServerLandmarks (6.2, 6.7.2) has its cause removed: phase `repeat` allows none on a build with it (`STORE_LINES=2` for an older one).
- *5784, the model layer's open counts step time, 300 s.* At the first live switch to 1 the open begins with its count at 0, and the mode's steps begin with the same switch (`setOn`), so time with both options off is not counted.

### 6.7 The live runs of 5728 to 5732: the tree that gets merged, and the files in the test copy (impl-5728, 2026-12-18)

**A fault in the preparation, found before any run** `[C]`: 5670's `swap` puts the server and the proxy into an installed 0.1b9 and nothing
else. After the pin moved (5652: cd49e5a20 to 5e3ed4743) the copy would have run the x64 DLL of the old pin under a proxy built for the new
one, without a word: `dll_pin` in the proxy's first line is the source it was built from, not the DLL it loads (in SLOT 5670 it says
1ce8dcba5 beside the x64 DLL e5a66a05 of cd49e5a20).

**The x64 DLL cannot be swapped alone** `[C]`: `VP64/manifest.json` holds the SHA-256 of the DLL and of `purity.tsv`, and the proxy refuses the
pack when one differs; `purity.tsv` names the DLL it was made for. So the DLL, a purity list derived for it (`derive_purity.py`: 170 of 170
rows kept for 5e3ed4743) and the manifest go together. The libraries `lua51_x64.dll`, `CvGameDatabase_x64.dll` and `CvLocalization_x64.dll`
are the same files in both pins. Outside `CvGameCoreDLL_Expansion2` the two pins do not differ at all (git diff, 6 files, all DLL sources), so
no Lua, SQL or XML of the mods belongs to the old one. What stays the installed release's: `vp64helper.exe`, the mods' files (so the options
screen is 0.1b9's, not 5666's) and the 32-bit DLL.

**The pieces**, all in `server/evidence/5728/`:
- `gap5728b.sh check|build|set|tests|hostasan|units`: the rebuild GAP at the lock's pin; `set` writes `set.tsv`, the 8 files a SLOT lays with
  SHA-256 and source. `asan_tree.sh` is no longer needed: 5643's rename is in (`check` looks).
- `drv5728.sh`: 5670's driver with the x64 files in `swap` and `swapback`, a check of all 8 files, their sources, the manifests and the
  checkout after the swap and before each start (`laid`), and of what the proxy says it loaded after each start (`ran`).
- `slotlib.sh`: what the SLOT scripts share. A box, a crash, a lost server or a wrong hash writes `STOPPED`: nothing is pressed, the game is not
  stopped, later phases are refused until `READ=1`. `end` runs every step that puts something back, collects the failures and does not
  release the copy when there was one. `pathguard.py`: the copy is the pool's, below its root, no link in its path.
- `slots.sh <5728|5729|5731|5732> <phase>`: every path and hash of the four SLOTs; `check` reads them all.
- `floor5728.py`: a live picture against two fresh starts with two pictures each: PASS, LOOK or FAIL per box, and whether the box can tell
  the two sides apart. `hitch5728.py`: the longest frame at the first switch to on of cities, landmarks, units and combat.
- `server/evidence/5731/trig5731.py`: the single triggers of a fight. No log has them (render.log counts per second), but the ring of the
  last 4,096 stays in the trigger section, so one read-only look after the fight has them.

**Tried without a game** `[L]` on the installer's own files in a scratch folder: swap, check, a spoiled file (the start is refused), everything back
equal by hash; the stop and `end` rules with stand-ins for the harness; the picture, hitch and trigger tools on made-up input. Not tried: any
of it on a test copy. TRAP: scripts merged into a worktree here are checked out with CR LF (`core.autocrlf`): the runners copy them without.

**GAP 5728, second run** (2026-12-18 14:35 to 14:56 EST, commit 44c726a47, pin f3ecf56a4) `[C]`: server, proxy, compositor and the set of 8 files
built (server 6418ed3b, proxy 68b6fac2, compositor 827bc97e, x64 DLL 4d9ff7cd kept). Options 13/13, bridge 9/9, live options and live
apply under ASan pass, models 58/58 plain and 58/58 ASan with the twelve `live_*` cases in both, proxy 245/245, host 18 of 18 chosen. Not rerun: the
host and unit suites under ASan (they passed in GAP 5731).

**GAP 5728, third run** (2026-12-18 15:46 to 16:20 EST, commit 5c862e906, pin f3ecf56a4, folder `C:/c5-64bit-work/5671/gap2`) `[C]`: the check by the
records, `TapObeyed` and the compositor's mark, never compiled before, built without a fix: server cb12dfa2, proxy 152e2c3a, compositor 8c6092ba, x64 DLL
4d9ff7cd kept. Options 13/13, bridge 9/9, live options and live apply under ASan pass, proxy 245/245, host 18 of 18 chosen, the compositor's model and unit filter
suites 169 of 169. `live_check_records`, `live_check_scene`, `live_handover_stall` and `live_tap_obeyed` pass with the numbers as they were written. Two faults
of tests, none of the product:
- `live_tap_obeyed` did not compile under MSVC (C3493, a lambda that names a constant without a capture); the plain build (clang) takes it.
- **`scene_set_rule` failed, and it is older than 5728**: the module publishes an identity set at most every 500 ms (`publishIfChanged`), the case waited for the
  next one by a count of loops of 2 to 16 ms each. Interleaved: 9 of 60 with the build of the second GAP against 13 of 60 with this one; later 1 of 50 with the
  sources before 5728 against 1 of 50. It waits 600 ms by the clock now, same assertions: 0 of 25 failed, 3 of 25 of the old one beside it. The same kind of fault as `scene_full_path` (6.2).
With both mended (commit adecce23b, tests only, so the set of files stays): models 62 of 62 plain and 62 of 62 under ASan. Not run: the host cases and the unit
suites under ASan (they passed in GAP 5731).

**GAP 5728, fourth run** (2026-12-18 17:57 to 18:38 EST, commit 61db87b67, pin f3ecf56a4, folder `C:/c5-64bit-work/5671/gap3`) `[C]`: the build meant for SLOTs 5731, 5729 and 5732, replaced the same evening by gap4 (6.6, the second GAP 5731): server b9500844, proxy eb73812c,
compositor 1b7c70c7, x64 DLL 4d9ff7cd kept. The check with its two narrow reasons built without a fix: `live_check_records`, `live_check_scene`, `live_handover_stall` and `live_tap_obeyed` pass with the numbers as they were written, plain and under ASan. Options
13/13, bridge 9/9, live options and live apply under ASan pass, proxy 245/245, host 18 of 18 chosen, `next_load` host cases under ASan pass, the compositor's two suites 169 of 169, units: mode 38 of 38, the runner 7 of 7 (plain; not under ASan, that passed in GAP 5731).
One case failed, and it is older than 5728: `feed_model_load_begin`, once, under ASan. It gave the layer two loops to open on its worker, and only an open layer is cleared at a load. Interleaved, ASan, 225 runs each: the build of the third GAP failed 9, this one 9. It waits for the
open layer by the clock now (10 s at most), same assertion: 0 of 225, the old one beside it 4 of 225. Then models 62 of 62 plain and 62 of 62 under ASan (a test only, so the set of files stays). The same kind of fault as `scene_set_rule` and `scene_full_path`.

**What differs from the present build (5c862e906, third run)**, as MC-B asked (#48386), by `git diff --stat 5c862e906 <commit>` without server/evidence, server/tests, research, tracker and docs:
- the check's three files, +74 -17: `srv_model_r5.h` (`joined_set`; an empty tap is a fault only with something to draw), `srv_models_scene.cpp` (the line's new field, the store's word), `srv_models_scene.h` (a counter). Nothing that draws: what the server
  draws, when it takes over and what the compositor drops are the same lines;
- **main of 2026-12-18 17:56 brings no product file**: nothing in server/src, render, shell or proxy, the pin in `deps/dll.lock` unchanged. 5762 and 5765 were in 5c862e906 already. Only `tools/installer` (5773: eight rows of the version table) and `tools/harness/native/tests` (5715: a unit test), which none of the 8 files is made from.
So proxy and compositor have the sources of the third run; their SHA-256 differ because the commit is built into them.

### 6.7.1 SLOT 5728: cities and landmarks in a running game (2026-12-18 14:57 to 15:26 EST) `[L]`

Copy c5h-551-b, save S5670LIVE (f758c757), the set above by SHA-256, one run on a shared machine. **Not passed: 3 of the phases missed a gate.**
Five launches, 101 to 111 s to the end of the load (69 to 78 s to the DLL): none slow.

| Phase | Ended | What its gates printed |
|---|---|---|
| setup, end | 0, 0 | all 8 files the set's; after `end` the DLL (5b131612) and the saves equal by hash, caches and logs differ, the copy released |
| live | **1** | 19 switches, 9 hand-overs back ended; checked 9888, both 0, neither 0, unchecked 19; one LOUD line after the first switch: the store's (below) |
| loads | **1** | 21 switches, checked 12872, **both 2**, neither 0; the LOUD line of live and one of frame 9829 |
| roads | **1** | 25 switches, checked 23364, **both 17**, neither 0; units' readiness lost 5, back 5 after 0.27 to 0.57 s (expected here) |
| fresh 0 1, 1 1, 0 2, 1 2 | 0 | no LOUD line in any |
| compare | 0 | 29 PASS, 3 LOOK, 0 FAIL: worth little, see the pictures |

**`both` was a false report of our own check in all 9 frames, with two causes.** The check (`ModelHandOver::tap`) asks the tap's header for the latch, and
the compositor fills that word at the Present that ends the frame. Its older safety rule (ticket 0040) clears the latch after 1 s without a Present. So:
- Frame 9829, the last one before a load (4.48 s long): latch 0, but the EXE drew no scene at all. Evidence: 13 frames in that second and exactly 12
  frames' worth of model draws, all dropped, passed 0; `miss_noexec` 1; 12 of 13 composited.
- Four pairs of frames, one per rebuild of the terrain's device objects (14765/14766, 15162/15163, 15533/15534, 16408/16409): the EXE had made its draws and
  they were dropped; then it waited 2.4 to 3.1 s for the server's frame and the latch was cleared in the wait. The header says 0 for a frame whose draws
  were all dropped, and the check uses that word for the next frame too. Evidence: in those seconds every city and landmark draw seen was dropped, passed 0,
  held 0 (both counters do count: 94 held at a switch). The player saw one picture.

**What the check became:** 6.2, "The hand-over checks itself" (written the same day, not built yet), with the answer to the question that stood here, whether a
stall can make a real hole inside a hand-over: it could, for one frame; mended the same day.

**The store's line belongs to the first live switch of landmarks** `[L]`: 15:02:10.348, "the scene pass's store drew 24 instance(s) ...", in all 30 instances in 2 frames within
2.1 s after the first switch to 1; none at the 7 later ones of that phase; none in two fresh starts at 1 (`absent` 0, `still_bridged` 0). The store filled the
frames by its own count, so a hole is not expected, but no picture of those frames exists (5770's capture). Cause: 6.2 (the shared stream
outgrew its copy; the textures without a hash, taken for a trace here at first, are not it). It did not go on the list of expected lines.

**What the player sees** `[L]`:
- **The picture stands still for 2.4 to 3.2 s** at every change that makes the terrain's device objects again. The case of this ticket: ServerLandmarks to 0 while
  RoadClearance is 1 (2914 ms in the terrain, one frame of 3169 ms). With RoadClearance 0 the same switch rebuilds nothing. Also seen at RoadLayout to 2 and RoadClearance to 1 and to 0.
- The first switch of ServerCities to 1: no hitch (longest frame 42.6 ms, 38.4 ms in the 12 s before), but the EXE goes on drawing for 16.5 s. First switch of ServerLandmarks:
  38.5 ms, the server draws after 0.1 s (the layer was open already).

**The pictures.** The ruins and the city's houses are laid out anew at every load, so a fresh start never shows what the live session shows: 57 % of the city's box and 89 % of
the ruins' box differ between two fresh starts of the same value. The floor is then so wide that PASS says nothing. The three LOOKs (both load pictures) are other layouts, whole and in
place, read by eye. What does decide: **inside the session, at the same camera, the picture of the EXE and the one of the server are equal to the pixel** in both boxes (largest
difference 0: L-00-a, L-00-1, L-00-2 against L-11-1, L-11-2, L-11-end, L-C1-2, L-L1-1; the rest of the picture moves, so they are no stale pictures). This pair was chosen after the pictures had been seen.
Who drew is the counters' word, not the picture's. L-C1-1 was taken 1 s before the server had its first city: it shows the EXE's, and proves nothing.

**Open, older than 5728:** 0040's 1 s rule clears the latch in any stall with the world on the screen. Should a frame make its draws after the clearing, they pass while the server draws too: a real double of one frame. Not seen
here. *(Seen since: 5547's arm A, 2026-12-20 10:48:10.880; ticket 5886, `research/05-graphics-composition/shared-texture-and-compositor.md` section 19.)* The stall itself comes without any switch of these options: compositor log of the same copy, 2026-12-18 08:09:26.481 "no Present of the target for 1 s: the latch is cleared", frame of 7577 ms, 13 of 13
composited; the same in 5670's run of 2026-12-17 18:15:30.895.

**Not shown by this SLOT:** single frames around a switch; more than one city; a city without the tooltip over its right half (the save opens the city screen and the mouse rests on it);
the changed check (needs a new build and the phase `loads` again).

**Corrected in the scripts after the run, not run since:** `live` waits 30 s after the first switch of ServerCities to 1; `compare` prints the pairs of one load, named in the
script before the run, as the pictures that decide; `setup` first copies the run folders and compositor logs that stand in the copy to `logs-before`; `collect` takes the compositor's log;
`roads` changes RoadClearance and ServerLandmarks in one revision and in two 1.5 s apart, both ways; every check gates the counts of 6.2 by `other5728.py`. The builds were read from `C:/c5-64bit-work/5671/gap2`, since the fourth GAP from `gap3`.
TRAPS: (1) One phase per call, and its result read before the next: `loads` was started in the step that read `live`'s result, so it ran before the missed gate had been seen. (2) `laid` refuses the
copy once HEAD has a product commit after the set's: do not commit product code during a SLOT. (3) Each phase's check reads the whole log of the session, so a missed line of `live` is missed
again in `loads` and `roads`. (4) `collect` does not take `shell_composite.log`; copy it before `end`. (5) The product keeps 10 run folders and 10 older compositor logs: five launches dropped those that other
sessions had left in the copy at 08:04 to 08:20.

### 6.8 Every displayed frame across a switch, on a test machine (ticket 5770, impl-5770, 2026-12-18)

The judging rule was committed before any real capture (1b10ee66e; the first landmarks switch's longer window 5c182a7f8). What follows here up to 6.8.1 was
written before it and rests on frames drawn by a script; **the real capture of 2026-12-18 18:11 EST is in 6.8.1.**

The logs of 6.2 to 6.6 count frames drawn by both sides or by neither. This run looks at what the player sees: dupcap
(`tools/capture`) records every displayed frame of a visible window, from 30 Presents before a switch to 60 after it, for ServerCities,
ServerLandmarks, ServerUnits, ServerMinimap, ServerPath and ServerArc, 0 to 1 and 1 to 0.

**The rule, short** (in full, with every word's definition: `server/evidence/5770/README.md`)

- *Window:* from the compositor's line `latched word 0x.. at present N`: S = N + 1, judged S - 30 to S + 60 (the first switch of ServerLandmarks
  after a load to S + 96, 3.2 s, as its own case and the first thing written after the load; path and arc to S + 120). Checked on a real log of SLOT 5728 `[L]`:
  the renderer took the switch "before frame 1691" and the latch line says present 1692; off, 2231 and 2231.
- *The first switch of ServerCities* (`cities-first`, since 2026-12-18 17:30 EST the first recording; the game now starts with ServerCities 0 and ServerLandmarks 0): the latch comes only after the server
  has opened its model layer. In kept logs `[L]` ("the model layer is open after"): 15.3 s in SLOT 5728's running game; at loads 17.5 to 23 s on the workstation, 17.5 to 19.0 s on oldpc (9 runs, 2026-11-28),
  23.2 to 23.9 s (4 runs) and 29.5 and 30.6 s on the laptop (0736, 2026-11-27). So the recording starts 4 s after the option, is 44 s long and 720 x 404 (1.1 MB a frame, 1320 frames, under the recorder's 1600 MB), and holds the
  whole window for a latch 8.5 to 43 s after the option. The job compares the recording's ends with the latch line; too short is *not proven*.
- *Sides:* A and B are what the things look like before and after, from quiet frames of the same recording, per pixel lowest to highest
  value, so water, flags and idle figures that move by themselves are inside.
- *Gap:* a place looks like neither side and its pixels are not theirs. *Double:* it looks like neither, but is made of both sides' pixels, or, where a
  picture without the things exists (path, arc), is stronger than both; or the logs say drawn by both.
- *Pass:* every Present of the window has its own displayed frame, none coalesced; A goes to B once; a gap planted in a real frame is found; the
  same recording without a switch is clean; the logs of the same Presents say both 0, neither 0.
- *A capture drop is never a pass and never a gap:* it shows as `accumulated_frames` over 1 in dupcap's row, and as a Present of the compositor's
  per-Present rows (`lockstep_csv=1`) without a row of its own. Repeated twice at most, then "not proven". A Present without a row where nothing was
  coalesced was never on the screen.

- *Two known doubles* (older than these options, the same geometry at the same place; causes in 6.2): **a key that joins the identity set** at `cities-first` (the log's `both` grows by 1, one LOUD line
  with its frame, a larger set applied beside it) and **the sweep's draws without a record** at `landmarks-first` (the store's LOUD line). There and only there the picture decides instead of the
  count: no pixel of the things beyond the noise of the recording without a switch = pass, "known double, not visible"; denser = "known double, visible" with tiles and levels, no pass and no fault of
  the switch, the coordinators decide; something missing = gap, fail, always. The matching of the log's number with the displayed frame: README, "Two known doubles".

**What it can prove.** At 30 frames a second (the harness's cap) with `WaitForVSync = 1` on a 60 Hz screen every Present should be displayed, so the capture then speaks for
every Present and not only for the displayed ones; the script checks that for each Present. A double of opaque things is visible only
where the two sides' pictures differ; for cities, landmarks and units the render log's count is the proof of "not twice".

**The copies.** No copy on a test machine has VP64 in it at rest `[L, from the records of earlier jobs]`: `tb1-551` (laptop, 2026-12-16) and the modpack copies `tb1-551mpk` and
`tb2-551mpk` (2026-12-18) hold no server, compositor or x64 DLL; each job lays the patch with its installer and takes it out again. So "eight files over a
standing copy" alone has nothing to lie on: the manifest, `vp64helper.exe`, `shell_composite.ini`, `vpproxy.ini` and the mods' `VP64` files are missing.
The job refuses such a copy and names what is missing. Its `--install` (the release's installer, as `job5522.py` does it) needs a TB_GRANT with the
words `INSTALL 5770 yes`. Settled 2026-12-18 (#48267; the acceptance said "no installer run"): the documented install on `tb1-551` inside MC-B's TB_GRANT, taken out
again at the end. The job passes no call to the installer whose `--dir`, `--gamedir` and `--procroot` are not the copy's own (`Guarded` in `job5770.py`).

**The tools** (`server/evidence/5770/`): `frames5770.py` judges one recording, `job5770.py` makes all of them in one game (18 recordings, 316 s, then the
capture's own cost: the same still scene with the cap lifted, 10 s without and 10 s with dupcap, three times), `pack5770.py` packs the frames without loss (the
laptop's Python has no numpy, so both machines only record), `cases5770.py` judges the fetched folder on the workstation, `submit5770.sh dry|run` sends it.

**Checked without a game** `[L]`, 2026-12-18: 29 made-up recordings for the general rule, and 21 for the two known doubles (16 of them had another verdict under the rule before). The 29, each with the verdict it must have (`test_frames5770.py --table`): clean, uneven and
late switches pass; one frame without all things, without one 16 x 16 thing, 1.1 s after the switch, a black minimap, a path that does not come back: gap; one frame
with both in each other, a path drawn twice, or a count in the logs: double; a shadow drawn twice under an opaque body: fault (seen, not named);
one thing handed over a frame later: mixed; a frame that dupcap missed, also the very frame with the gap: not proven, never a pass and never a gap. One case
passes although both sides drew: the same opaque drawing twice, with silent logs. No picture can show that one. The job's backup and restore, the refusals
(link, hard link, a path outside the copy, a wrong set) and the order of the recordings are checked with stand-ins (`test_job5770.py`).

**Not shown before the capture** (oldpc's answers: 6.8.1; the laptop's are open): that dupcap keeps up at 30 frames a second on either machine, that every Present is displayed there, how restless real water, flags and
idle units are (tiles left out), whether the boxes from the camera sit on the things, and that the laptop's EXE build gives its camera to the reader.
The logs' counts need a build that judges by the tap's DROPPED mark; 44c726a47 does not (#48217). The set to lay is the one of GAP 5728's
second run (5c862e906, `C:/c5-64bit-work/5671/gap2/set.tsv`, now the default of `SET=`).

**The patterns on SLOT 5728's real logs** (second run, that same set, 2026-12-18 16:35 to 16:52, read only; that run has no per-Present rows, so the Presents were laid between the latch lines) `[L]`:
- The new counts after `unchecked=` do not disturb the reading. `empty=` and `other_fault=` (and `joined_set=` of a later build) are read too: one that grows in the window means *not proven*.
- `cities-first`: S = Present 1213, 16.0 s after the option; `both` 1; the LOUD line's frame 1228 is S + 15 (0.5 s), and the larger set was applied beside it: taken as the known double.
- `landmarks-first`: S = Present 3380; `both` 0; the store's line gives the frames S + 30 to S + 47.
- *Corrected here:* the server writes the counter line only while cities or landmarks are on. A later switch to 1 from both off has no line before it, and counting from 0 laid the first switch's double
  on it. Now the last counts of the earlier recordings are used, and only a 0 is believed. In this job's order one of the two is always on after `cities-first`, so the line goes on `[C]`.
- *Not checked on a real log:* the units' line (`live drawn_by=`); that run has no switch of ServerUnits. Its form was read in the code (`srv_render_scene.cpp`).
In SLOT 5728 the EXE's and the server's picture of the city and the ruins were equal to the pixel at one camera (#48227). Where that holds, a picture still
shows a gap, but neither a double nor the frame of the hand-over: for cities and landmarks "not twice" rests on the logs alone.

#### 6.8.1 The run on oldpc (2026-12-18, TB_GRANT 5770-C1, impl-5770c) `[L]`

**Result.** The recorder held every frame. In the part of the picture that could be seen, the first switch of ServerCities, the first switch of ServerLandmarks and the later switches of both, each way,
show no gap, no double and no flash in any displayed frame. **But only about half of each picture could be seen:** a window of the machine's own (Task Manager, running there since 2026-12-16 12:25, above the
game) covered the game up to the desktop's column 965. So the left half of the capital and the ruins at 10,14 are **not proven**, whatever the rule's script prints. ServerUnits 0 to 1 never took effect
(finding 1). Minimap, path and arc, both ways: not proven.

**The run.** oldpc (60 Hz, client area 1914 x 1051, the harness's cap of 30 frames a second, `WaitForVSync = 1`), test copy tb1-551, save S5670LIVE (f758c757), VP64 0.1b9 for VP 5.5.1 laid by its installer
(8d452f03), then the eight files of `C:/c5-64bit-work/5671/gap2` (product 5c862e906: server cb12dfa2, proxy 152e2c3a, compositor 8c6092ba), dupcap aee2a3ba, job code fd5fd360a. One start of the game, 18 recordings and
two repeats of `units-1`. Job `20261218-181059-5d7e`, 18:11:49 to 18:28:22 EST, exit 4 (a recording failed: `units-1`), no popup, no crash. Frames and logs: `C:/c5-64bit-work/5770/live/f/out`; the three path
recordings only in the job's folder on oldpc. An earlier start (`20261218-175628-3fc8`, 17:57:30 to 18:01:45) ended before any recording: the job called `GetScreenOffset`, which this EXE does not have (human-input-testing.md 4.5).

**Frame times, looked at before any judging** (`times5770.py`): coalesced rows 0 and frames missed by the recorder 0 in all 20 recordings; median 33.3 ms. Every Present was displayed in `still`, `cities-0`, `cities-1`,
`landmarks-first`, `landmarks-0`, `landmarks-1`, `units-0`, `minimap-still`, `minimap-0`, `arc-0`, `arc-1`. A few Presents were never on the screen elsewhere, none of them in a judged window of cities or landmarks: `cities-first` 1 of
1321 (Present 1773, S + 350), `units-1` 1, 3 and 2, `minimap-1` 3, `path-still` 4, `path-0` 2, `path-1` 2, `arc-still` 1. The longest times between two Presents: 41.2 ms (`cities-first`), 69.7 ms (`landmarks-first`), 84.0 ms (`units-1`).
The capture's own cost, the cap lifted: median 16.65 ms without dupcap and 16.68 with it, p99 18.3 and 18.5 ms (three times 10 s each; the screen's 60 Hz is the limit in both).

**The verdicts.** "Printed" is `cases5770.py`, the rule of ba30ff3b8 unchanged. "Holds for" says which part of the judged box showed the game. The last column is `uncovered5770.py --edge 968 --moving 1040,420`, written after
the frames had been seen, **no verdict**: pixels of the uncovered 472 x 540 (`cities-first` 382 x 404) that are more than 4 levels off the look before or after, in the worst frame of the window.

| Recording | S | Printed | Holds for | Logs of the window | Uncovered part |
|---|---|---|---|---|---|
| `still` (no switch) | 4350 | PASS | 13,13 whole; capital 71 of 159 columns | - | 0 pixels, 91 of 91 frames |
| `cities-first` (0 to 1) | 1423 | PASS, "known double, not visible" | capital: the right 71 of 159 columns | checked 91, both 1, neither 0, unchecked 1 | 0 pixels, 91 of 91 frames, at most 1 level |
| `landmarks-first` (0 to 1) | 3180 | PASS | farm 13,13 whole; 10,14 covered | checked 253, both 0, neither 0 | 0 pixels, 127 of 127, 0 levels |
| `landmarks-0` (1 to 0) | 5128 | PASS | the same | checked 215, both 0, neither 0 | 0 pixels, 91 of 91, at most 1 level |
| `landmarks-1` (0 to 1) | 5854 | PASS | the same | checked 244, both 0, neither 0 | 0 pixels, 91 of 91, at most 1 level |
| `cities-0` (1 to 0) | 6583 | PASS | capital: 71 of 159 columns | checked 158, both 0, neither 0 | 0 pixels, 91 of 91, 0 levels |
| `cities-1` (0 to 1) | 7320 | PASS | the same | checked 206, both 0, neither 0 | 0 pixels, 91 of 91, at most 1 level |
| `units-0` (1 to 0) | 8053 | NOT PROVEN (no unit of the job's list in the picture) | - | both 0, neither 0 | 0 pixels outside the planes; two planes at the edge stay whole in every frame and change their pose once (662 pixels at S + 1, else at most 31 a frame) |
| `units-1` (0 to 1), three times | - | NOT PROVEN | - | never latched | finding 1 |
| `minimap-still`, `-0` | - | PASS | **nothing: the minimap is not in the picture** (forest, sea and the desktop's task bar). Counts as not proven | one line of the proxy each | - |
| `minimap-1` | - | NOT PROVEN (1 Present not displayed) | the same | the same | - |
| `path-still`, `-0`, `-1` | - | not judged: the copy of the frames was stopped for the next job on oldpc | the ground's left quarter is covered too | 18 shown, 18 drawn by the server; 0 by the server in the game's turn | - |
| `arc-still` | 16913 | FAIL order: no arc appears | - | - | no arc in 598 frames |
| `arc-0` | 17939 | FAIL fault+gap+mixed | - | finding 2 | no arc before S, the game's arc from S on |
| `arc-1` | 19039 | FAIL order | - | finding 2 | the game's arc to S - 1, no arc after it |

Two more limits of the printed passes. (1) Except in `cities-first`, the bare ground that the rule plants as a gap lay under the other window as well, so "a planted gap is found" was shown with that window's pixels, not with ground. In its place: every
pixel of a 71 x 100 piece of the uncovered capital, and 99.96 % of such a piece of the farm, differ by more than 4 levels from a patch of grass beside them, so a frame without them could not have been missed there. (2) The 5 tiles that "tell the sides" in
`landmarks-0` and `-1` are the other window's changing numbers; the game's own pixels are equal on both sides.

**The two first switches.**
- *Cities* (latch at Present 1423, 17.0 s after the option; 12.96 s recorded before it and 31.04 s after): the seen right part of the capital is whole in each of the 91 displayed frames. The known double is there once: the LOUD line's frame 1439,
  S + 16; in Presents 1437 to 1439 no pixel leaves the noise of `still`, and the noise is 0.
- *Landmarks* (latch at Present 3180, 0.39 s after the option): the farm is whole in each of the 127 displayed frames. The store's LOUD line ("draws without a record") did not come this time, so that known double did not happen here and is not judged.
- *The blended parts:* a second blended draw would make them denser. In the uncovered part nothing got denser or thinner in any frame, also not at the frame the log names. For blended parts in the covered half there is only the log's count (both 1 at
  `cities-first`, 0 elsewhere); the log does not say which draw frame 1439 doubled.
- The EXE's and the server's pictures are equal here to 1 level, as at #48227. So the pictures show "no gap, no flash"; "not twice" for opaque things rests on the logs, as 6.8 says.

**Finding 1: ServerUnits 0 to 1 does not take over while nothing on the map moves** `[L]`, cause `[C]`. After `units-0` the option went back to 1 three times (18:19:05 and two repeats); the server's drawing renderer was open after 0.9 s, but `units 1s` says
`ready=0` from then to the end of the job, 8 minutes, and the LOUD line "has waited 60 s" came at 18:21:02. `UnitsHost::ready()` waits for a frame mark of the Lua bridge that is newer than the switch (6.4), and `FlushPositions`
(`proxy_ui_bridge.cpp`) posts a mark only when a unit's position is held: no unit moves, no mark. The proxy's counters agree: unit-position 0, frame-mark 0. The game draws its units meanwhile, so the picture is right; the
option simply stays without effect, with a false alarm in the log, until a unit moves `[I]` (not seen: nothing moved in the job). A mark at the first drain after the switch, also with 0 positions, would end it.

**Finding 2: with ServerArc = 1 the arc of this job was never on the screen** `[L]`. **Cause: our test's Lua, not the product** `[C]` (settled by reading, impl-5770d, 2026-12-18). The Lua channel runs a chunk
on the game-core thread (13588 in this log); the game's interface runs on the main thread (8040). The proxy's wrapper of `Events.SpawnArrowEvent` (`ArrowWrapperCall`, `proxy_ui_bridge.cpp`) tells the server only of calls on the main
thread; any other call is counted as `wrong-thread`, forwarded to the game and not logged. So the job's raise reached only the game, whose Arrows view bit was cleared. `RemoveAllArrowsEvent` and the path's events do arrive: the proxy *listens* to
those, and the engine calls listeners on the main thread (the log's "2 of its events stayed with the game" are the two removes) `[I]`. The counter itself was not seen: the bridge's statistics line came once, at 477 s, before the arcs.
*Can a player meet it?* No way found `[C]`: the only shipped callers are `DisplayBombardArrow` and `DisplayNukeArrow` in `Bombardment.lua` (the game's and the Community Patch's; VP and EUI have none), included by `InGame.lua`, called by `SerialEventMouseOverHex`,
which the engine raises on the main thread; with a real aim the wrapper was called and the server drew the arc (0199, `arrows-and-path-line.md` 13.5) `[L]`. A live switch does not touch the wrapper: only the posting is switched. Open `[I]`: a third-party mod that raises
the event from a game-core handler (`GameEvents`) would see no arc with the option on. *Corrected:* `live5729.lua` raises both events from a one-shot `Events.LocalMachineAppUpdate` handler (main thread), and `slot5729.sh` now wants the line that proves a
wrapped call: `ui bridge: SpawnArrowEvent call 1: 4 argument(s)`. Without this, SLOT 5729's arc phases and its "held while shown" checks of ServerArc would have failed. Ticket 5560 had met the same trap and explained it wrongly (another event table).

**The copy.** Every file of tb1-551 by SHA-256 before and after: 15,839 files, 8,402,208,339 bytes, digest `a5444f6d98b3fe92b25b7de7379f2676c0b3fddbfe817580626adfc446283e62` both times (the documents' Logs left out by name); the first start's lists
have the same digest, and impl-5664's own list at 18:40 agrees. Patch removed, DLL back (5b131612).

**For a second run** (needs a new grant): (1) look before the first recording whether the game's window is the one on top at every point of the picture, and refuse if not; nothing in the job or in `capture_job.py` asks that today. (2) Find the minimap's place from a picture.
(3) Move a unit after ServerUnits 0 to 1. (4) The arc by a real attack. (5) Boxes for units that are in the picture. TRAP: oldpc's Python 3.8 counts `time.perf_counter()` from its own start, the recorder and the compositor use
the machine's counter: 433,756.37 s apart here. `clock5770.py` puts the job's times right from the latch lines (7 lines within 12.2 ms); the job now writes them right itself (checked offline only). The job's own word that the two first
recordings do "not hold the whole window" was this clock, not the recordings.

### 6.8.2 The second capture (oldpc, 2026-12-18 21:15 to 21:32 EST): what was recorded, and its logs `[L]`

Job `20261218-211423-dbdf` (grant #49083, branch `task-5770-second` f432cd232, copy tb1-551, set gap4: server 3bd4312d, proxy 173587f9, compositor 0291c69b, x64 DLL 4d9ff7cd). Exit 0, 21 recordings, no repeat, no row in which the recorder missed an update.
**The verdicts are in 6.8.3**; the rule is `server/evidence/5770/README.md`, "The second capture". What the logs and the job say, without a verdict on any picture:
- **Nothing foreign in the picture:** 42 of 42 looks passed (before and after each recording): no other window above the game in the crop, 0 to 3 of the (at most 1,980) tiles differ between the desktop's picture and the game's own (3 are allowed: the game moves in between).
  The game's window went to the top with `HWND_TOPMOST`. Giving its old place back failed in the end (`SetWindowPos` error 5, access denied `[I: the window it was to go behind belongs to a process with more rights]`); the game was ended right after, no other window was touched.
- **The save opens with the city screen** (`UI.IsCityScreenUp()` true at the start). That, not a wrong place, hid the minimap in the first capture. `Events.SerialEventExitCityScreen()` raised on the main thread closes it. Outside it the zoom is another one: a hex is 224 pixels wide there, 189 inside.
  So the plot the arc ends on lies 44 pixels left of the picture: the arc's last piece is not in it, and neither is the barbarian.
- **The minimap's place** is right: the panel said "mouse over" inside all four corners and not outside; recorded whole (320 x 190), above the task bar.
- **Units 0 to 1 while nothing moves:** the option at 21:23:50.791, "no unit moved in 2000 ms, 61 frames" at 21:23:52.745, the latch at 21:23:52.747 (Present 10820). With a unit ordered to walk: first position mark after 302 ms, 10 frames; latch 0.78 s after the option (Present 12754).
  Both hand-backs latch within 3 ms. The units' logs: both 0, neither 0.
- **The picture stands still for a moment when ServerUnits goes to 1:** 334 ms between Presents 10821 and 10822, and 246 ms between 12755 and 12756 at the second one (33.3 ms is usual). The render log has the same spans beside them: "the trigger stream is open (ServerCombat = 1) ... (315.7 ms)" and "(221.1 ms)" (ticket 5731's opening of the fights' stream). Cause `[C]` since 6.8.3 (was `[I]`): that opening runs where the frame waits for it. A player sees a hitch; not seen when ServerUnits goes to 0. Open for lead-5671.
- **Cities first:** latch at Present 2115, 16.1 s after the option. `both` and `neither` stay 0; `joined_set` goes from 0 to 12 there and grows nowhere else. `landmarks-first`: latch at Present 4166, 0.07 s after the applied line.
- **Arc and path by a real aim and a real cursor:** `SpawnArrowEvent call 1` came on the main thread with 5 arguments, and the server's `arc: spawn` beside it (both logs write only the first three). Arc: shown in 1,263 frames in the server's turn, 1,263 drawn by it; 0 in the game's turn.
  Path: 1,271 of 1,271, and 0. Both waited while shown and changed when hidden.
- **The copy:** whole list before and after equal, 15,839 files, digest `a5444f6d98b3fe92b25b7de7379f2676c0b3fddbfe817580626adfc446283e62`.

TRAPS for the next job like it: say GRANT END when the machine is free and name the fetch as still running (here 30 minutes were lost for the next user); with live water and trees a recording is 15 to 46 MB, and oldpc gave 0.16 MB/s, so 21 of them take about an hour.

### 6.8.3 The second capture judged (2026-12-18 22:25 to 23:29 EST, impl-5770, a worker who did not record it) `[L]` where nothing else is said

**Result.** No gap, no double and no flash in any displayed frame of any switch. Cities, landmarks and the minimap change hands without anything to see. What a player does see: (1) **the picture stands still for a quarter to a third of a second each time
ServerUnits goes to 1**; (2) a unit that **walks** at that moment jumps together in one frame and slides to its goal without moving its legs; (3) with **ServerPath = 1 the column of light over the selected unit is missing**, so it goes out or comes on at the switch.
(3) is no fault of the switch: the option has it from a start too `[C]`, and its default is 0.

The rule is cc8c58906 with the code of f432cd232, both unchanged. "Printed" is `cases5770.py`'s word. "Seen" is what the frames around the switch show at full size, with `look5770.py`'s numbers (every displayed frame). S = the first Present of the new owner; the units' picture changes at S + 1 in all three still cases
(the count of the latch line is one ahead of the picture there; nothing is missing between).

| Case | S | Printed | Verdict | Seen |
|---|---|---|---|---|
| `still` | 5508 | PASS | - | no switch; the units alone: PASS |
| `cities-first` | 2115 | PASS, "known double, not visible" (joined_set 12) | **good** | the whole capital in each of the 91 frames; no pixel beyond the noise in S to S + 60 |
| `landmarks-first` | 4166 | NOT PROVEN: 1 Present not displayed (4198, S + 32) | **open by the rule**; nothing wrong seen | ruins 10,14 and farm 13,13 whole in all 126 displayed frames; the frame before 4198 stood 67 ms instead of 33 |
| `landmarks-0` | 6410 | PASS | **good** | the same, 91 of 91 |
| `landmarks-1` | 7259 | PASS | **good** | the same, 91 of 91 |
| `cities-0` | 8139 | PASS | **good** | capital whole, 91 of 91 |
| `cities-1` | 9026 | PASS | **good** | capital whole, 91 of 91 |
| `units-0` | 9905 | PASS | **good** | all figures there; their pose jumps once at 9906 (6.4 expects it) |
| `units-0b` | 11886 | PASS | **good** | the same at 11887 |
| `units-1` | 10820 | NOT PROVEN: 1 Present not displayed (10822, S + 2) | **fault: standstill**; the hand-over itself shows no fault | pose jump at 10821, then that frame stays **350 ms** (10 to 11 frames' worth); the next one is 10823 |
| `units-1-walk` | 12754 | FAIL double (12757 to 12759), and 3 Presents not displayed | **fault: standstill, jump, sliding**; the printed double is none | below |
| `minimap-0` | 14629 | PASS | **good** | 164 pixels of the map change a little once, at 14630; the panel is never empty |
| `minimap-1` | 15170 | NOT PROVEN: 1 Present not displayed (15170) | **open by the rule**; nothing wrong seen | the same 164 pixels back, at 15172; never empty, never dark |
| `path-0`, `path-1` | 17265, 18600 | FAIL double+fault+gap | **open** for the markers (nothing wrong seen); **fault: light column** | below |
| `arc-0`, `arc-1` | 21387, 22662 | FAIL double+fault+gap | **open**; nothing wrong seen | below |

**The rule's result and the coordinator's acceptance, side by side** (MC-B, #49358, 2026-12-18).

| Point | The rule | MC-B |
|---|---|---|
| 5728: the first switch of cities whole in every frame | PASS | met |
| 5728: the first switch of landmarks whole in every frame | **NOT PROVEN, open**: Present 4198 was never on the screen | **met**: 126 of 126 displayed frames whole |
| `minimap-1` | **NOT PROVEN, open**: Present 15170 was never on the screen | stays open by the rule; nothing wrong seen |
| The standstill (334 and 246 ms) | the rule has no word for it | a ticket of its own, filed by the MC; named in 5671's merge request; does not stop 5671 |

**In addition for the SLOTs: the third lead of 5671 and the SLOTs' worker read this first** (accepted by MC-B, #49358). It stands here because the hand-over in 5671's issue file is newer on `lead1-5671` than on this branch.
- **5731**, after every ServerUnits or ServerCombat 0 to 1:
  - `python -I -X utf8 server/evidence/5770/look5770.py waits OUT FIRST LAST 100` (OUT holds `logs/shell_composite.lockstep.csv`), and the "(N ms)" in "the trigger stream is open";
  - once as the **first** opening of a game that started with 0 (never measured);
  - no "combat hold: no frame for" in the proxy's log from the standstill (5778);
  - one switch to 1 while a unit walks, pictures close together: the jump and the sliding are known, anything missing or twice is new.
- **5729:** path and arc with a unit **selected**. The column of light goes at ServerPath 0 to 1 and comes at 1 to 0: known, no fault of the switch. The longest wait in the CSV at the first switch of each after a start with 0. The minimap never empty; that also answers `minimap-1`.
- **5732:** with ServerUnits = 1 at a load, the opening lies behind the load screen (log times against the Continue button), and no Present takes over 100 ms in the first minute after it.

**The standstill.** The numbers are the lockstep CSV's (`look5770.py waits`): before Present 10822 the game waited 300.2 ms for the server's frame, and the server took that frame up 300.2 ms after it was asked for and had it ready 1.5 ms later; before 12756 218.7 and 212.2 ms. 10822 and 12756 themselves were never on the screen,
because the game's next Present came 4 and 7 ms later.
- *Why* `[C]` (lead1-5671, 45443cd69): `Scene::poll` (render thread, before the frame is drawn) calls `unitsLiveStep`; in the first step after the units were taken over it calls `setTriggersLive` > `UnitsHost::setTriggers` > `openTriggers(true)` > `TriggerStream::open` (`srv_trigger_stream.cpp:276`). That reads, on this thread, every 3D sound
  script under the install's `Assets` (`loadScriptTable`), the combat tables of the database, and every effect definition of every package (`loadInstallEffects`). The compositor's exact wait (`LkExactWait`, `shell_composite.cpp:3719`) lets the game's Present go only when that frame is there. So the frame really waits. Which of the three
  costs most is not in the log `[not measured]`; the second opening was shorter (221 against 316 ms), as with files still in memory `[I]`. ServerCombat 0 to 1 alone takes the same call, so the same wait `[C]`.
- *A game that starts with the option on has the same wait*, out of sight: `startDatabase` > `openAnim` > `openTriggers(false)`, also on the render thread `[C]`. In this run 21:17:50.535 to 50.891 (0.36 s between the two log lines around it); the load screen stood until 21:17:55, and no two Presents were more than 0.12 s apart in that time `[L]`.
- *A second, small one:* at the option itself `unpark` opens the unit controller on the same thread: 46 and 38 ms of waiting (Presents 10759 and 12729, 78 and 72 ms after the one before; two refreshes more). ServerCities 0 to 1 has one of 87 ms (Present 1628, 54 ms of waiting). Switches to 0 have none.
- **Proposal, built by 5801 (6.16, 2026-12-19).** *Opening it earlier on the same thread only moves the standstill* (to the option's click, or into the walk). So: read the install's part (sound scripts, effect definitions) and the tables on a worker with an environment of its own, as the pre-check (`PrecheckRun`) and the drawing renderer (ticket 0704) already do; start it in `unpark`
  (and at ServerCombat 0 to 1); `unitsLiveStep` calls `setTriggersLive` only when it is done, with the wait that is there (`liveWait(kWaitCombatOn)`: until then the game plays its fights, so nothing is lost); `TriggerStream::open` takes the finished parts. And keep those parts in `UnitsHost` when the stream closes, so that only a game's first
  opening reads files. First step: three times in the log line, to see which part is worth it. Check: the open with given parts reads no file (an offline test), and no Present of a switch over 100 ms in the CSV.

**The walking unit** (`units-1-walk`: a unit ordered to walk right after the option).
- *The jump:* until 12753 the game's twelve figures run one behind the other, strung out over about 260 by 230 pixels; at 12754 all twelve stand in formation around the unit's place (180 by 180). The middle of the figures moves 46 pixels in that frame (9 to 10 is usual), the rear edge of the group 94 to the left and 60 up. Not twice: twelve figures before, twelve after.
- *The sliding:* from 12754 to the goal (12770) the figures keep their standing pose while the unit moves on: statues that glide, about 0.7 s here. 6.4 said "a walk under way goes on from the next position"; that holds for the place, not for the legs (corrected there). Cause `[I]`: the server's new controller has no walk order for a walk that began before it. *(Settled `[C]` and fixed by ticket 5802, 2026-12-19, 6.14: here the kind 12 came after the switch, and the controller dropped its move because it starts only at the take-over.)*
- *The standstill* falls into the walk (233 ms on the screen, 12755 to 12757), and at 12760 unit and flag make up for it with one step of 59 pixels.
- *Why the rule prints "double":* the unit rests in a forest, where trees hide part of the figures (7,121 to 7,216 pixels), and walks over open grass with its shadows (12,691). The game's own drawing has 11,475 in the last frame before the switch. The rule's limit (170 % of the standing unit) is wrong for a walk between two kinds of ground.

**The path.** A patch on a marker's disc reads, over every displayed frame of each recording: nothing, shown, nothing, shown, each one run that stays within one level (56/67/47 shown, 86/78/11 nothing). So no gap, no double, no thinner or denser frame, also while the option waited. When the game draws the markers, their numbers (the interface's) come or go one frame
before the discs; when the server draws them, in the same frame. That is the game's own.
- **The light column.** From 17265 on (ServerPath = 0) a column of pale light stands over the selected unit, 113/100/31 to 152/137/57 on bare ground and slowly breathing about 35 levels more; at 18600 (ServerPath = 1) it is gone in one frame. About 70,000 of the picture's 518,400 pixels change each time. It is the game's, and nothing but `FXM_God_Ray` fits `[I]` (**proven 2026-12-20 `[C]`, and the column stays at 1 since ticket 5803: 6.17**): part of the MovementPath system
  (`arrows-and-movement-path.md` 2.1, 2.4), drawn under the same view bit 0x800000 that the proxy clears while the server draws the markers `[C]`. `unit-draw-filter.md` (O4) has it as stock's selection effect. The server draws no such column, so **every game with ServerPath = 1 lacks it**. Nothing in the knowledge base said so.

**The arc.** The same test on a patch of the arc: nothing, shown, nothing, shown, one run each (server 146/81/54, game 136/71/50, nothing 78/64/33), with one frame between where the arrow's head passes as it grows, also without a switch. No gap, no double. *A difference in the look, not of the switch:* under the server's arc the buildings of the ruins and the figures' parts
are not to be seen, only the ground; through the game's arc they are, in red. *(Cause `[C]` and fix: ticket 5804, 2026-12-19, 6.15: the server drew its arc, depth pre-pass and all, before the trees, the cities and landmarks and the units.)*

**Why path and arc are "open" although the rule prints FAIL.** It fails the recordings *without* a switch as well (`path-still` and `arc-still`: FAIL fault+gap, and 3 and 1 Presents not displayed): the units standing in the boxes move, and with the cursor on another plot the tint under the archers changes, so "nothing" never looks like the earlier "nothing". A FAIL that comes without
a switch says nothing about the switch, and a pass is not to be had. Calling them open is this judge's reading, not the rule's word. For a
next rule: patches as above, without units in them.

**Against the first capture (6.8.1).** Gone: the window over half of the picture (none in any frame looked at); the capital's left half and the ruins, now seen whole; "units 0 to 1 never takes over while nothing moves" (now after 2.0 s); the arc that did not appear; the minimap that was not in the picture. New, because it could not be seen then: the standstill, the walk, the light column.

**Not proven.** (a) `landmarks-first` and `minimap-1` by the rule: one Present each was not displayed. (b) "Not twice" for opaque things: both owners' pictures are equal here, so only the logs say it (both 0, neither 0 in every window). (c) The last 44 pixels of the arc and its target lie left of the picture. (d) A missing third of the figures at 13,12 would have been found in 7 of 10 only
(at 10,13 in 10 of 10). (e) The barbarian's and the planes' boxes: looked at, not measured. (f) A first switch to 1 of units, path and arc after a start with 0 (longer openings: path 943 ms, arc 616 ms on the test rig); fights, sounds, other cameras, more cities, other machines: not recorded. (g) The standstill's length on other machines.

**How to see it again:** `python -I -X utf8 server/evidence/5770/look5770.py` (strips, patches, waits) on the job's `out`. `cases5770.py` took 34 minutes for the twelve class cases and 65 for the nine others (the two recordings without a switch are judged eleven times over), one core each.

### 6.7.2 SLOT 5728 again, with the check by the records (2026-12-18 16:30 to 16:53 EST) `[L]`

Same copy and save, the set of GAP 5728's third run (server cb12dfa2, compositor 8c6092ba), one run on a shared machine. **Not passed: live and loads missed gates with a cause each; the phase roads is clean by its own counts, but its gates read the whole session and repeat those misses.** No popup, no crash,
no lost server; one launch (85 s to the DLL, 121 s to the end of the load). Work folder `C:/c5-64bit-work/5728/slot`, the first run's is `slot-run1`.

| Phase | Ended | What its gates printed (the counts are the phase's own) |
|---|---|---|
| setup | 0 | all 8 files the set's; 10 run folders and 40 compositor logs that stood in the copy kept before the first start |
| live | **1** | 19 switches, 9 hand-overs ended; checked 8868, **both 1**, neither 0, unchecked 19, latch_cleared 0, class_absent 2164, empty 0, held 182, unhashed 214, unset 126, other_fault 0; at rest held and unhashed +0 over 67 s; the store's line |
| loads | **1** | checked 4882, both 0, neither 0, unchecked 4, latch_cleared 2, class_absent 2, **empty 2**, held 58, unhashed 15, other_fault 0; at rest +0 over 33 s; no draw without a record |
| roads | **1**, by the lines of live and loads only | checked 17784, both 0, neither 0, unchecked 0, latch_cleared 0, class_absent 2586, empty 0, held, unhashed, unset and other_fault 0; at rest +0 over 63 s; no draw without a record; units' readiness lost 13, back 13 (expected here) |
| compare | 0 | the 11 pairs named before the run: largest difference 0 in both boxes, each pair (below) |
| end | 0 | DLL (5b131612) and saves equal by hash, 72 other files differ, all caches, logs and run folders; the copy released |

**`both` 1 is a real double of one frame, and it is older than 5728** (cities, frame 1228, 16:36:50.981):
- The model layer had just opened at the first switch. Set 2 had 2 keys; with it the cities bit was set. Set 3 with 637 keys was applied 0.5 s later. In the first frame in which a
  key is droppable the compositor holds it (0788), so the EXE draws it. The server's R5 (0789) draws, in the same frame, the passed record of the tap before, because the key is now in the
  set. Compositor: `held=9`; server: `handover frames=1 recs=9 inst=29`. It is the case "a key that joins the set" of `live_check_records`.
- *No switch is needed for it.* From the first run's logs, per second: the live session 12 records by R5 and 12 held (15:01:15); fresh start 2 at 1/1 105 and 105, in 3 frames (15:24:29); fresh start 1
  102 and 102, in 2 frames, with 96 more held in the second after (15:18:30 to :31). Only frame 1228 is matched by frame, the others by equal counts in one second.
- Same model, same place: opaque parts equal to the pixel, blended parts denser for one frame `[C, by reading]`; no picture of the frame. R5's premise (the compositor drops the key at P) holds no longer for a record with
  NOT_IN_SET since 0788; 0845 took the same step back for CPU-built meshes only. Not changed here.

**The store's line, second sample** (16:38:03.746, first switch of ServerLandmarks to 1): 10 instances in 1 frame (first run: 30 in 2). In the same seconds the compositor passed 98 and 53 draws without a record.
None at the later switches. The finding stays open (6.2).

**`empty` 2 is one frame under a load's screen, a false report by our rule** `[I]` for the server's side: at 16:42:26.596 the compositor cleared its latch (no Present for 1 s, the in-game load). Frame 11260 has an
empty tap with the mark and is counted rightly. Frame 11261, the next one, has an empty tap too, but the latch had been set again at Present 11260, so there is nothing to mark. The EXE drew no model in
those seconds (`seen_inst=0`, dropped 0, passed 0) and the tap the server drew 11261 from was the empty one of 11260. The rule has to ask whether the server had a model of the class to draw.

**The check's new rules on these saved records** (written by impl-5728b, 2026-12-18 17:08 EST; the rules: 6.2, `joined_set` and the empty tap without a world; that build did not write `joined_set`). The run keeps its words: it
did **not** pass by its gates. Every line that missed, and nothing else:

| Missed | By the new rule | Recorded `[L]` | Not recorded |
|---|---|---|---|
| live, `both` 1: cities, frame 1228 | `joined_set` 9, `both` 0 `[I]` | 9 draws of cities a frame (248 + 31 in 31 frames); up to the frame all outside the set (`passed_not_in_set` 315 = 35 taps of 9); the set of 637 keys applied 34 ms before the line; in that second the compositor held 9 and the server's R5 drew 9 records in 1 frame, the only one of the session to 16:42; `other_fault` 0 | the flags of the single records (HELD at P, NOT_IN_SET at P - 1): the rule asks for them one by one, the log has only their sums. The sums leave no tenth record |
| loads, `empty` 2: cities and landmarks, frame 11261 | `class_absent` 2, `empty` 0 | the server drew from the tap of the frame before or of its own (no frame with an older one: `lag2` 9 before and after), and the 3 taps taken from 16:42:25 to :29 have no draw (`accepts` 614354 before and after). The store gave nothing back: `reentry` 0, `absent` 21, `cut` 0 before and after | which of the two taps it was: both are empty. The server's own draw count of the frame |
| live, the store's line at 16:38:03.746 | no matter of this check; expected once or twice between the first switch of landmarks to 1 and their next change (5776) | 1.1 s after the first switch, in that stretch, one line; in the same two seconds 98 and 53 draws without a record; the store's counters in live: 21 instances in 2 frames, in loads and roads 0 | the pictures of the two frames (5770), and which instances were in the unrecorded draws |

Frame 11260 stays `latch_cleared` (2): the new rule does not change it. `neither`, `other_fault`, the hold table and the rest at a still camera missed nowhere. So no missed line is without a reason; that the 9 records of frame 1228 were such
keys one by one, and the pictures, are the two things these records cannot show. SLOT 5731's phase `repeat` has the new check on a running game.

**Each phase by its own records** (the same day): `phase5671.py` takes the lines since the last check of the session for all three logs; gates and LOUD list read only those, the session's totals are printed beside them. A line
after a check belongs to the next phase, one after the last check is printed at the stop. Failing first on this run's logs (`replay5671.sh`, each phase up to the second in which it ended): the check at 3f0a14ea4 says live 1, loads 1, **roads 1**;
now live 1, loads 1, **roads 0**. The roads of this run is clean by its own records: 17,784 checked (17,906 up to its end), all faults 0, 26 LOUD lines, all of the units' readiness, 13 lost and 13 back.
The same cut is in the scripts of 5729, 5730, 5731 and 5732. TRAP: the folders `logs-after-live` and `logs-after-loads` were copied during the next phase and hold its first lines: cut by the time of the phase's end line, not by these copies.

**First switch to on:** cities 39.6 ms longest frame (largest of the 12 s before 39.4), the server draws after 15.9 s; landmarks 35.9 ms (36.2), after 0.1 s.
**The mended hole of one frame, hit live** (6.2, `TapObeyed`): RoadClearance, then ServerLandmarks 1.5 s later, three times each way. In 5 of 6 tries the second change was taken in the very next
frame after a standstill of 2.2 to 3.2 s, the case in which the rule before left the frame to nobody: landmarks to 0 three of three, to 1 two of three (the third one frame later). `neither` 0 and `both` 0 in all. What it does
not show: that the old rule would have failed there live (offline it does, `live_handover_stall`).

**The pictures.** Inside one load, the EXE's picture against the server's: equal to the pixel in the box of the city and in the box of the ruins, in all 11 pairs named in the script before the run, also after an in-game load, after a switch under
a load's screen and with RoadClearance 1 and 0. The whole pictures differ in 0.5 to 1.2 % of the pixels, so they are no stale ones; both boxes looked at. No fresh starts in this run.

**The standstill** at a change that makes the terrain's device objects again: 2.3 to 3.2 s, 14 times; ServerLandmarks to 0 with RoadClearance 1: 3078 ms in the step; with RoadClearance 0 nothing is rebuilt.

**Not shown:** single frames around a switch (5770); more than one city; the picture of frame 1228 and of the store's frame; the server's own draw count in frame 11261.
**Not a fault of the product, 2 min lost:** the first launch was refused by the launch gate, which asks desk 0136 by the name of the copy's claim: the script claimed as impl-5728, the desk's entry named impl-5728b. The claim was
transferred on MC-B's word (#48324). `slots.sh` takes `OWNER=<name of the desk's entry>` with every phase now, and its `check` and `setup` ask the desk first.

### 6.9 SLOT 5731: the units and the fights switched in a running game (2026-12-19 03:11 to 05:27 EST, impl-5731) `[L]` where nothing else is said

**Result.** ServerUnits and ServerCombat change in a running game, both ways, also under a load's screen, while a unit walks and while a fight runs. In 24,829 checked frames of units none was drawn by both and none by neither. Every played kind of fight
(melee, ranged, air, city) is the server's at 1 and the game's at 0. What a player sees: one standstill at a switch to 1, about a quarter to half a second, once 1.8 s on a Huge save. 5728's check is clean (phase `repeat`). Missed gates: all from the test (below).

Copy c5h-551-b (VP 5.5.1, mods form, EXE build 26577625, 30 fps cap, hidden window), the set gap4 (commit 0df061a02: server 3bd4312d9008ac56, proxy 173587f9848d65d3, compositor 0291c69bc5c352a2), so without main's 5776, 5778, 5783, 5784 and 5787. Saves: `save-S5670LIVE` (Tiny, f758c757) and
`C5622-HUGE_0350` (Huge, turn 350, 87fbdfec). Another game and headless runs worked beside it: every time is informative only. Records: `C:/c5-64bit-work/5731/slot`. Scripts at 74ee8e473.

| Phase | Ended | What its gates printed (the phase's own records) |
|---|---|---|
| `setup` | 0 | the 8 files the set's |
| `repeat` (5728) | 0 | checked 3834, both 0, neither 0, empty 0, other_fault 0, **joined_set 10**, held and unhashed +0 over 38 s; the store's line once, where expected (3 instances, 1 frame) |
| `repeatload` (5728) | 0 | checked 262, all faults 0, latch_cleared 2, class_absent 2, joined_set 0, the store 0 frames |
| `units 0` | 0 | start at 0, ServerCombat 0: checked 10,065, both 0, neither 0, shadows 0 and 0, no LOUD line; 9 switches to 1 |
| `loads` | 0 | the same session: checked 4260, all 0; a switch to 0 under a load's screen |
| `units 1` | 0 | start at 1 with ServerCombat 1: checked 7503, all 0, no LOUD line after the first switch; the stream closes (5 to 7 ms) and opens with the units, the shell engaged 3 to 5 ms after each opening |
| `fights 1` | **1** | 7 switches of ServerCombat, 2 of them while a fight ran (each waited for it: 3.0 and 2.0 s), a load; 16 fights played by the server, 16 not held at 0; missed: the kills, the LOUD lists by them, one list by the older trigger rule |
| `fights 0` | **1** | start at 1/0: 10 fights not held at 0, 4 played by the server at 1; missed: the same |
| `cost parked`, `cost none` | 0, 0 | Huge save: units 1-0-1 checked 3001, cities with landmarks 0-1-0-1 checked 2352, all 0, no LOUD line; 637 units listed |
| `fresh` (4) | 0 | 0-1, 1-1, 1-2 and 0-2; `0 2` goes on with the first opening and the kill in two steps; no LOUD line of the renderer |
| `compare` | 0 | box 0.23,0.34,0.58,0.84, read from the first picture before any number: after a load at 1, at 0 and switched to 1 after it: LOOK, PASS, PASS; run by hand afterwards for the four pictures of the first switches at rest: 4 PASS. The 11 FAIL compare two places: the script took those pictures after the walk, with the camera on the unit's new plot. The tool itself says that the figures' idle poses move more than the two owners differ: the counters decide, not this box |
| `end` | 0 | DLL (5b131612), saves and the three ini files back by hash, the copy released and verified |

**The wait for the positions (6.4) holds.** The first switch to 1 with nothing moved since the load acts: `no unit moved in 2029 ms, 56 frames`; the server draws 18.4 s after the switch (the art check is in it; 17.9 s in a second start, 17.5 s on the Huge save). Later switches: 1.9 to 2.1 s.
While a unit walks: `first position mark after` 502 and 82 ms, the server draws 0.9 s after the switch. Plots and facings as the game has them were equal before and after every switch at rest.

**How long the picture stands** (compositor's per-frame records; the longest Present after each switch to 1)

| Switch to 1 | Opening of the trigger stream | Longest Present |
|---|---|---|
| ServerUnits, ServerCombat 0, first after a start with 0 | none | 224.4 ms at the option itself |
| the same, later ones | none | 82, 97, 107, 122 ms |
| ServerUnits with ServerCombat 1, after a start with 1 (openings 2 to 8 of the process) | 296, 322, 367, 390, 262, 406 ms | 299, 324, 370, 393 ms, and about 110 ms at the option itself |
| **ServerUnits with ServerCombat 1, first after a start with both at 0** | 354 ms (number 1) | **two: 530 ms at the option itself, 358 ms when the server takes over, 18 s later** |
| ServerCombat, units at 1 since the start | 312 ms (number 1); 380, 225, 421 ms | 344 ms; 413, 258, 454 ms |
| ServerUnits, Huge save, first and second | none | 427 ms, 125 ms |
| **ServerCombat, Huge save, first** | **1734 ms** (number 1) | **1768 ms** |

Cities and landmarks: no frame above 43 ms. The 1.7 s are one sample. The opening's work does not depend on the save `[C, 6.8.3]`; a log write of two lines took 354 ms in the same second, so files not in memory on a busy disk are the likely cause `[I]`. Ticket 5801 takes this work off the render thread.

**The fights.** Each kind at 1 ends Natural with the fresh start's kinds of trigger; after an in-game load the melee's and the city's records are the same ones. DISARMED 0, no watchdog; this build cannot print the lines of 5778 and 5783. All 16 kept lists were judged again by the rule of
2026-12-19 (`trig5731.py`: same end line, same set of kinds, same first order inside the sounds and inside the effects) and pass. Two ranged lists (F1-1-3, F0-1-1) had missed the older rule, the first order of all kinds together: the effect of the combat ready clip (1620) is played by some figures only and came late there.

**A kill that the server refused: the stimulus, not the product.** `kill` made a barbarian, wounded it to 5 hit points and attacked it in one frame. The server refused each such fight, at 0 and at 1 and also before any switch (`NoFigures: no figure standing`, the hold dropped after 110 ms). In two steps (`killset`, 12 s, `killgo`; in
`fresh 0 2`, ServerCombat 1 in force) the wounded unit stands as one figure and its death is played: held, started by the server after 0.9 s, `Natural after 4.531 s`. *Not shown:* a unit wounded and killed in one frame in real play; lead-5671 found no such line in the kept logs of 131 fights. A later SLOT should use the two steps.

**What parked units cost (D255).** Server's private memory, parked against no unit code at all: 2445.1 and 2439.4 MB after the load, 2604.0 and 2611.0 MB after three turns: +5.7 and -7.0 MB, nothing above the noise of one run each. The table 0.031 MB, the feed 41.5 ms in all, at most 14.3 ms in a turn. Turns: 13, 11, 11 s parked, 28, 21, 11 s
without: the machine's load, no statement about the option.

**The pictures, by eye.** Small save: all figures of the three units at their places in every picture, none missing, none double. The walk: one picture (`L1-walkon-1`) caught it: twelve running figures, each once; from the next one on they stand. The single frames of the hand-over are 6.8.3's. 7 of the 53 pictures of the units' phases have no interface:
the 4 taken at 1 have the figures, the 3 at 0 have only their shadows. That is the capture: PrintWindow reads frames that are not finished (ticket 0401, terrain-surface-verification.md 13; runbook 4.10). No picture with an interface lacks a figure. On the Huge save a technology box covers the middle: only the edges were seen.

**Launch times** (to the DLL / to the end of the load, s): 236/348, 233/340, 218/310, 284/372, 221/326, 163/292, Huge 283/400 and 173/291, 193/290, 217/338, 233/355. All over 200 s, none hung.

**Not proven here.** The sound itself (nobody listened; the triggers are equal). That the game plays a fight whole at 0: no fight was held there, the hit points fell and single pictures show its effects, no more. Naval and embarked fights, a fight for a city, an interception. The facing after a fight without a move (6.4 `[I]`): no such unit was switched. A second opening on the Huge save. The joined build with main's later fixes: SLOT 5671.

### 6.10 SLOT 5729: the minimap, the path's markers and the arc switched in a running game (2026-12-19 07:18 to 08:33 EST, impl-5729) `[L]` where nothing else is said

**Result.** ServerMinimap, ServerPath and ServerArc change in a running game, both ways, also under a load's screen. In 20 changes of path and arc to the server it drew nothing while the game still drew, and while it had the overlay it drew it in every longer showing:
path 2,511 new frames in 2,513 shown, arc 1,823 in 1,816. The minimap was never empty; its panel is pixel for pixel the fresh start's at 0 and at 1. What a player sees: one standstill at each option's **first** switch to 1 in a process, 0.3 to 0.55 s; none later. Missed gates: all from the test or the capture (below).

Copy c5h-551-b (VP 5.5.1, mods form, EXE build 26577625, 30 fps cap, hidden window, pictures of 1914 x 1051), the joined build **gap5** (commit 8cd5c81b8: server c80aba67d824cee2, proxy 9fbc3143b9dd10b8, compositor 331a620f1b6d63fe; it has main's 5776, 5778, 5783, 5784, 5787 and ticket 5774).
Save `save-S5670LIVE` (Tiny, f758c757). Another game and builds worked beside it: every time is informative only. Records: `C:/c5-64bit-work/5729/slot` (deleted by mistake on 2026-12-20, MC-B; the numbers written here are what is left). Scripts at 91f9f1497. A first `setup` with gap4 was put back unused (07:23).

| Phase | Ended | What its gates printed (the phase's own records) |
|---|---|---|
| `setup` | 0 | the 8 files gap5's |
| `live` | **1** | start at 0/0/0; each option 0-1-0-1-0, then all three twice: drawn by the server in the game's turn 0, shown in the server's turn and never drawn 0, no LOUD line; missed: the count of the arrow wrapper's line (below). Its path pictures show no path (below) |
| `paths` | 0 | the path's part again with a path that stays: 0-1-0-1-0 alone and 0-1-0-1-0 with all three: 378, 284, 310, 292 frames shown and as many drawn |
| `hold` | 0 | a change asked for while the arc, then the path is shown, both ways: held (1), not made while shown (0), made once hidden (1), four times; asked for and taken back while held: no change |
| `loads` | 0 | an in-game load at 1/1/1, then 0/0/0 asked for under the next load's screen; all overlays there after both |
| `cost` | 0 | 3 min at rest at 0/0/0 after both values had been in force |
| `fresh` (4) | 0 | two starts at 0/0/0, two at 1/1/1; no LOUD line of the options |
| `compare` | 1 | boxes written down from the first pictures before any number (map 0.833,0.82,0.99,0.992; path 0.60,0.19,0.86,0.53; arc 0.485,0.18,0.81,0.49): 19 PASS, 1 LOOK, 1 FAIL; 20 minimap pictures, 1 "empty": read below |
| `end` | 0 | DLL (5b131612), saves and the ini files back by hash, the copy released and verified |

**How long the picture stands** (compositor's per-frame records: the longest Present after each switch)

| First switch to 1 in a process that started at 0 | Render thread | Longest Present |
|---|---|---|
| ServerMinimap | 295 ms (208 ms of it the seven textures from the install) | **297 ms** |
| ServerPath | 514 ms | **549 ms** |
| ServerArc | 416 ms | **450 ms** |

Every later switch, to 1 or to 0, alone or all three together (31 of them): no Present above 62 ms in the 3 s after it (without a switch: 48 and 54 ms in the 12 s before the first ones); one more lay under a load's screen. The test rig's 943 and 616 ms (6.3) were longer. One sample each. Ticket 5801 names path and arc; the minimap's textures belong there too.

**The first showing after the first switch to 1 is still the game's.** The listeners that tell whether an overlay is hidden are installed at the first switch, so "hidden" is not known yet, and the change waits for the next event that hides one: ServerPath = 1 was made 15 s, ServerArc = 1 30 s after the option, at the end of the first path and the first arc.
After that a change is made within 0.2 s when nothing is shown. The same after a load (6.3). Nothing is missing on the screen meanwhile.

**The light column (ticket 5803; mended 2026-12-20, 6.17)** over the selected unit is there at ServerPath 0 and missing at 1, in every picture, also after a load and at a fresh start; switching ServerArc with a unit selected does not change it. **The arc over buildings (5804):** under the server's arc the houses of the capital are not to be seen, under the game's they shine through in red; the same live and fresh.
Discs, numbers, arrows and the goal's ring of the path are the same from both sides, each once; the ring turns, so its gaps stand elsewhere in each picture.

**Cost with the options at 0 after they had been at 1 (D255).** Minimap: cities, players and 43 dot calls kept up to date, 0.06 ms in all over 26 min. Arc: 33 events seen, 18 kept from the server; path: 504 seen, 276 kept, 107 path updates not read. In 3 min at rest: no event, no line. No frame time was measured.

**The missed gates**
- *The arrow wrapper's line* (`live`): the gate looked for "4 argument(s)", the line counts the event's own table as the first of 5 `[C]`. The line stood once, with the right plots (11 13 to 13 14). Gate corrected.
- *No path in `live`'s path pictures:* the stimulus selected the unit and set the move mode in one call; the selection sets the mode back a moment later, so a path was raised for 6 frames only, before the camera moved (in two of these short showings the server's counter says 5 new frames for 6). Now `sel`, 3 s, `pathmode`, the cursor on a plot two away: the path stays. Phase `paths` repeated all of it.
- *FAIL of `L-load1-path`, "EMPTY" of `L-map1-1`:* pictures without any interface (ticket 0401): no numbers on the discs, no panel. 7 of 94 pictures were so (also `L-111-1-map`, `F1-2-a-arc`, `F1-2-a-map`, `H-ServerPath-0-held`, and `L-load0-path`, which was taken again and shows path and column). At 1 the server's path is in them, at 0 the game's path is not, as with the units in 6.9.
- `F1-2-a-map` made the tool's floor for the minimap at 1 worthless (100 %). By hand without it: floor 0.06 % of the pixels above 32, the live pictures at 1 and at 0 equal to a fresh one (0 pixels), the two values 0.24 % apart, so the box does tell them apart. *LOOK of `L-000-arc`:* 10.12 % against 10.06 %; the houses of the capital stand differently after each start.

**Launch times** (to the DLL / to the end of the load, s): 102/146, 108/154, 101/144, 102/151, 116/157. In-game loads about 40 s.

**Not proven here.** Single frames of a switch (6.8.3 has them for the minimap; "open" for path and arc). An arc raised by the game's own aiming, not by the event from our Lua. A path with embarking or an attack at its end, several cities and players on the minimap, a Huge map, another screen size. Cost in frame time. An EXE without its Arrows system.

### 6.11 SLOT 5732: the farm fields from the next load, the arc given back, the fight clock with a switch, PackTerrain (2026-12-19 08:44 to 10:28 EST, impl-5732) `[L]` where nothing else is said

**Result: one fault of the product.** After an in-game load that takes **ServerFarmFields 1 -> 0 the server's farm fields stay on the screen** (2 of 2 such loads). Everything else asked for holds: 0 -> 1 acts at the next load, nothing moves in play, a change under a load's screen counts from the load after it,
the arc goes back to the game when the server cannot draw it, the fight clock of 5798 works with ServerCombat from the start and after 0 -> 1, PackTerrain acts at the next load. Not shown: a waiting ServerCombat = 0 that acts *inside* the strategic view (two tries, below).

Copy c5h-551-b (VP 5.5.1, mods form, EXE build 26577625, 30 fps cap, hidden window, pictures of 1914 x 1051), the joined build **gap6** (commit 728217db2: server 57c8c496aae85f7c, proxy b2901d6a71e265c9, compositor 3a2a7e15b940d46b, pin f3ecf56a4). Save: `save-S5670LIVE` (Tiny, f758c757) with five farms
side by side added by phase `farms` (S5732LOAD, 3925eb3d; 9 farms on the map). Other games and builds worked beside it: every time is informative only. Records: `C:/c5-64bit-work/5732/slot` (`after/<phase>`: each session's whole logs). Scripts at 6676402e5.

| Phase | Ended | What its gates printed, and what the pictures show |
|---|---|---|
| `setup`, `farms` | 0 | the 8 files gap6's; 5 farms made |
| `next 0` | 0 | start at 0; 0-1, 1-0, and 0-1 asked for under a load's screen: each waits, acts at the right load, once on each side. **Picture after 1 -> 0: the server's layout** |
| `next 1` | 0 | start at 1; 1-0, 0-1: the same. **Picture after 1 -> 0: the server's layout** |
| `fresh` (4) | 0 | two starts at 0: two different layouts of the game's own; two at 1: the same layout as after every load that takes 1 |
| `compare` | **1** | "the picture cannot tell the two sides apart": the tool's floor at 0 is worthless here (below) |
| `arcback` | 0 | one LOUD line, with the reason and a count; the arc is drawn by the game, once (second run; the first run's camera was elsewhere) |
| `fights` | **1** | six fights at 1: held, started by the server, Natural; one at 0: not held; let go 0, DISARMED 0, given up 0; missed: "ServerCombat = 0 did not act in 70 s" and "no revision at the renderer": the change came while the strategic view was open and acted when it was closed (below) |
| `pack` | stopped by hand | all its gates passed; afterwards a helper of the harness hung (below), `end` did what was left |
| `end` | 0 | DLL (5b131612), saves and the ini files back by hash; 497 differences, all in `Logs` and `cache`; released and verified |

**The fault: the fields after 1 -> 0** `[L]`, the cause `[C]`. The new map's decal sets come before its height field, in all in-game loads by about 1.1 s. The farm producer is still there then: it drops the game's farms from the set and adds its own. The field comes, the option acts, `Scene::farmInit`
(`srv_render_scene.cpp`) takes the producer away, and nothing composes the set again. At 0 -> 1 the new producer publishes a set of its own, so that way is right.

| Load 1 -> 0 | Last set composed | Field read | Option acts | Next set | The picture |
|---|---|---|---|---|---|
| `next 0`, load 7 | 08:59:52.380 (generation 6: 215 farm records of the game dropped, 236 of the server's added) | 08:59:53.483 | .485 | 76 s later, at the next load | `N0-load0`: the server's layout |
| `next 1`, load 5 | 09:11:26.683 (generation 4: 211 dropped, 236 added) | 09:11:27.817 | .820 | 122 s later, at the next load | `N1-load0`: the server's layout |

The game does lay its fields out again after 1 -> 0 (the dropped records), so the farm guard's side is right, which 6.5 had left open. On the screen: the fields once, no hole, but not the game's; the farm buildings follow the game's hidden fields, so some stand across the borders of the fields shown.
No line says that something is wrong: the gates on counts all passed, only the pictures showed it. Whether the game's fields would come back in play with a new decal set (a farm built, a wood cleared) was not tried. *A wrong mark:* the number of "farm references resolved" says nothing about the owner (34, 36 and 38 at right loads at 0, 36 at 1, 38 in the fault).
*(Repaired the same day: 6.5 and 6.13.)* Its check: after "ServerFarmFields = 0 acts from this load on" a new decal set without the server's farms, and a picture that is not the server's layout.

**Farm pictures cannot be judged by a floor.** At 0 the game lays its fields out anew, at random, at each load (farm-fields-layout.md), so two right pictures at 0 differ in 49 % of the box and `floor5728.py` gave PASS to both wrong pictures. `server/evidence/5732/pair5732.py` compares each with each
(box 0.34,0.26,0.66,0.90, written down from the first picture before any number; pixels above 32). The two wrong pictures are 2.7 to 3.6 % from the four fresh pictures at 1 (those among each other up to 2.6 %) and 44.5 to 45.9 % from the four fresh ones at 0 (the two starts at 0 between each other: 48.9 to 49.1 %).
So it would have caught the fault, where the floor did not; but it prints numbers and no verdict: at 0 a picture must be far from every picture at 1. Over all phases the eight pictures at 1 and the two wrong ones differ among each other by at most 3.8 %, the pictures with a layout of the game's from all of those by 39.5 % and more.

**The arc given back** (ServerArc = 1, the server's own line `render_arc=0`, test only): `ServerArc = 1 is NOT in effect: 10 s into the game the server is still not able to draw the arc of a ranged attack: ... its drawing pass is not ready ... (count 1, ticket 5732)`, once in each of two starts. The picture has the game's arc, with the houses shining through (5804). For ServerPath the same code was not run live.

**The fight clock (5798) with the switches.** Each of the eight fights at 1 (two of them in `pack`) was held and started by the server 0.8 to 0.9 s later: at a start with 1 a melee (2.4 s) and a kill in two steps (4.7 s); after 0 -> 1 a melee (3.0 s) and a kill (4.5 s); two melees after the strategic view. All Natural, the kinds of trigger those of the fresh start's.
The picture stands at 0 -> 1: 361, 448 and 418 ms, of it the opening of the trigger stream 328, 415 and 385 ms (5801).

**A switch and the strategic view (5806): an option of the renderer changed while the view is open acts when the player leaves it.** Both tries showed this same behaviour; the second phase ended with 0 only because a missed order is no gate there.

| | First try (`fights`) | Second try (`pack`) |
|---|---|---|
| fight held / ended by the server's end, Natural | 292.064 s on the proxy's clock / 09:54:14.215, 10 frames closed in the view | 365.321 s / 10:10:01.180, 75 frames closed in the view |
| ServerCombat = 0 read and sent by the proxy; received by the server and in force on the DLL's thread | 295.364 s; the same moment, 09:54:15.11: 0.9 s after the fight's end | 370.289 s; the same moment, 10:10:01.64: 0.5 s after the fight's end |
| in force for the renderer, the trigger stream closed | 09:56:53.662, 9 ms after the map was back: **158.5 s later** | 10:10:41.652, 2 ms after the map was back: **40.0 s later** |

The gates "did not act in 70 s" and "no revision at the renderer" say just that. The renderer takes a revision only before a new frame of the world (`LiveOptionsBeforeFrame`) `[C]`, and the strategic view has none. It holds for every option that the renderer applies `[C]`, seen for ServerCombat. A player sees nothing of the delay:
the view shows no world, and Quick Combat is on in it (read in both tries), so no fight is held there (5806). No LOUD line, no fight let go; Quick Combat off again afterwards; the units of both fights whole, each figure once; the next fight at 1 held and Natural.
**Not shown:** the order that was wanted: the change at the renderer first, waiting for the fight, then the view, then the fight's end inside it. First the Lua call answered late, then the script's own loop was slow (the file was written 5 s after the hold). A later try needs the trigger inside the game's process: a Lua handler for the view, and a program already running that writes the file.

**PackTerrain (5780).** First load at 0: `terrainpack: off`. Set to 1 in play: nothing. The next load: `terrainpack: packed: 17.2 MiB less ... every texel the same; 171 ms`, private bytes 1125.9 -> 1108.7 MiB. Set to 0, one more load: not packed (the line "off" comes once per process, so there the missing "packed" is the sign). The ground is whole in all three pictures.

**How long a load takes with 0 and with 1.** From the game's read to the finished map build, in-game loads: at 0 5.95, 4.11, 4.92 s; at 1 5.74, 5.73, 5.38 s. Launch to the end of the load at 0 134, 146, 140 s; at 1 141, 163, 139, 126, 127, 135, 130, 189 s (to the DLL 92 to 123 s). No difference above the scatter.
The minute after a load, one sample each: longest Present 46 ms after an in-game load at 1, 52 ms after a start at 0, 133 ms (one frame, the others below 100) after a start at 1.

**The logs.** In all 11 sessions: no line about farm decals not joined (the loads were all of the same map), no FAILED fingerprint, `draw lists: on`, no fight given up, no LOUD line but the known ones (held_skip under a load's screen, the log writer's own, the two of the test's cfg line, the arc's). `0 dropped` is shown for render.log and server.log only: the launcher's stop ends the EXE as a process, so the proxy's and the compositor's writers leave no end line.

**A hang of the harness.** After `pack` a `cli.py status --json` (10:12:46), which only reads, did not return and used 764 s of CPU time until it was stopped at 10:25: an endless loop; cause found and fixed the same day (5833: run-and-drive-the-game.md 17.8, `patch_processes`). The same call answered at once before it and at 10:25. The phase stood still in `opt back`; the game had ended long before.

**Pictures without interface** (ticket 0401): 3 of 34 (`N0-start`, `F1-1-b`, `P0-start`); the fields are whole in them.

**Not proven here.** The order above in the strategic view. The fields after 1 -> 0 with the repair. The same on a Huge map, with roads over farms, with a pillaged farm. A new game (not a load) after a change. The path given back.

### 6.12 SLOT 5671: the build with ticket 5774 in it (2026-12-19 06:30 to 07:15 EST, lead-5671) `[L]` where nothing else is said

**Result.** The joined build passes. Cities, landmarks and units are drawn by one side in every checked frame, the compositor takes its filter's word of each frame (5774), and a fight plays through after another map was loaded in the running game. Pictures of a
game window without the interface are the capture's, measured inside Present at this build. Three gates were missed, none by a switch (below).

Copy c5h-551-b as in 6.9; the set gap5 (commit 8cd5c81b8: epic 5671, ticket 5774, main to bc7596339; server c80aba67d824cee2, proxy 9fbc3143b9dd10b8, compositor 331a620f1b6d63fe, DLL pin f3ecf56a4). Saves: `save-S5670LIVE` (Tiny) and `C5622-HUGE_0350`. One run, other work
beside it. Scripts: `server/evidence/5774/slot5774.sh` through `server/evidence/5728/slots.sh 5774`. Records: `C:/c5-64bit-work/5774/slot` (deleted by mistake on 2026-12-20, MC-B; the numbers written here are what is left).

| Phase | What its gates printed |
|---|---|
| `repeat` (Tiny) | cities and landmarks: checked 3725 before and 510 after the in-game load, both 0, neither 0, joined_set 0 (gap4 had 10 in this phase, 6.9); longest frame at the first switch 43.3 ms (cities), 37.5 ms (landmarks) |
| `tour` (Huge, four places, 1-0-1 in one load) | cities and landmarks: checked 8004; units 2300; both, neither and shadows 0; the units' switch: longest Present 386.3 ms, of it 379.4 ms the trigger stream's opening (5801) |
| the same, 5774's counters | frames with the filter's word 0, 7869, 16,858 (start, middle, end); hold_full 0, joined_set 0; exe_next 120,071, lost 13,953, old_rule 74 |
| the same, the fight after the load of another map | held, started by the server, ended; DISARMED 0, no fight let go |
| `walk` | a switch of the units while one walks: checked 1564, both 0, neither 0; opening 360.7 ms; the first position mark after 154 ms |
| `compare` | 1, 0 and 1 again from the same camera: only units, water, smoke and icons differ (0.016 of the first place's pixels by more than 32). T1-1's camera stands about 5 px off the others |
| `end` | files back by hash, the copy verified and released |

**A picture without the interface is not a frame the player sees.** The question came from 6.9 (7 of its 53 pictures). `pairs5774.py` asks the compositor, inside Present, for the top bar of every frame by its number: 1200 frames at 1, 1200 at 0 and 270 over the walk, none without
it. 36 whole dumps of such frames (9, 9 and 18) have the interface and all figures, each looked at. PrintWindow taken beside them: 1 of 19 without the interface. Use the compositor's dumps where a single frame decides; PrintWindow reads frames that are not finished (ticket 0401,
terrain-surface-verification.md 13).

**The walk from before its order.** 18 dumps in frame order: the unit stands, runs with all its figures, arrives; none missing, none double.

**Missed gates, none by a switch.**
- Two LOUD lines within 10 ms, under the load's screen, when a map smaller than the one before is loaded in a running game: `farmfields: the farm decals were not joined to the tap's set (generation 4): BadLayout: composeFarmSet: farm decal 0 ... outside the tap's world`. The next try, 80 ms
  later, joined them: the old map's 321 farms had met the new map's size. The code is main's and not changed here; no effect for the player was seen. Asked for as a ticket of its own (p2).
  *Ticket 5919 (2026-12-21): the cause confirmed [C, and L for the order from 5872's log]: the new map's plot table is read seconds before its field, and the load's decal set came before the worker had laid anything out, so the last map's farms were joined to the smaller world. The farm producer now holds a table that is not of the field's map (after one that was) until its field, dropping the last load's farm decals at once, with one plain line per held table; a refusal while the table fits stays LOUD (`../05-graphics-composition/farm-fields-layout.md` 21). Not verified live.*
- The gate on the log writer's closing line: a game that is stopped from outside cannot write it. Taken out; `check` looks for the marks of dropped lines instead.
- The walk in the first run: a dump of 8 MB took 10 to 12 s on F:, beyond the limit of 8 s. Repeated as its own phase with the dumps on C: (`shot_dir` in the copy's ini), passed.

Launches 140 to 238 s to the DLL.

**Not proven here.** A fight that the shell lets go (no build can force one in a game). Another EXE build. The left part of the Huge pictures, which a tooltip covers. The fights' clock of ticket 5798, which came with main after this build (SLOT 5732, 6.11).

### 6.13 SLOT 5671, the second: the repair of the farm fields (2026-12-19 10:41 to 11:07 EST, lead-5671) `[L]` where nothing else is said

**Result: passed, every gate.** After a load that takes ServerFarmFields 1 -> 0 the game's own fields stand on the ground, once; a farm pillaged and a farm built after that load are right, once; back to 1 the server's layout is there again.

Copy c5h-551-b as in 6.11, the set **gap7** (commit f174d829b: server f40de95bfe242696, compositor 2bd0d69843bdb4be, pin f3ecf56a4; main of 2026-12-19 10:00 with 5822 in it). Saves: S5732LOAD (Tiny, 3925eb3d, farms side by side) and `C5622-HUGE_0350`. One run, other work beside it.
Scripts: `bash server/evidence/5728/slots.sh 5732r setup | repair | compare | end`. Records: `C:/c5-64bit-work/5732r/slot`.

| Step | What was seen |
|---|---|
| start at 1 | the server's layout |
| 0 asked for, an in-game load | the game's order again: last set 10:52:25.334 (193 of the game's farm records dropped, 236 of the server's added), field and option 10:52:26, `decal set generation 4 joined again without it, every tile baked again` at 10:52:27.147 (1,276 land tiles). The picture: another layout, the farm buildings inside its fields |
| one farm pillaged, one built, at 0 | the pillaged plot has the burnt field's look, its building smokes; the new farm has fields of the game's that fit the neighbours' borders. No field twice, none left over |
| 1 asked for, an in-game load | the server's layout; the set is not joined a second time |
| the Huge save at 1, then at 0 | the line once, 5,345 land tiles; the whole map baked 21.1 s after the field (31.2 s at the load before, with nothing kept); fields, railroads over them and units right in both pictures, the layout another one |

`pair5732.py`, box 0.34,0.26,0.66,0.90 (the plot's tooltip covers a part of it, so the shares are smaller than in 6.11): the two pictures at 1 differ by 1.4 %, those at 0 from them by 25.2 to 26.0 %, the two at 0 (before and after the two farms changed) by 6.4 %.

LOUD lines: none about the option, the farms or the decals. When the Huge map was loaded after the Tiny one, 192 lines `forest: plot N,N: no Tree_Shadow decal made ahead: ... outside the world rectangle`, under the load's screen and 7 s before the field (10:57:29): the trees of the new map met the old map's size, as the farm decals do the other way round (6.12).
The code is main's since 2026-11-16 and not changed here; the pictures after the load have their trees' shadows as far as one can see.
*Ticket 5837 (2026-12-19): only the log was loud (after the field 584 plots and 1667 marks, as at the Huge-after-Huge load's 584 and 1668); the forest's records now wait for a field that fits their table, so the lines are gone (trees.md 12.7).*

**Not proven here.** A new game (not a load) after a change. A load that is given up before its set (offline only).

### 6.14 A unit that walks at a switch of ServerUnits to 1 (ticket 5802, impl-5802, 2026-12-19)

The fault of 6.8.3 (2): at a switch to 1 a walking unit's figures jumped into their standing formation and slid to the goal in their standing pose.

**Cause** `[C]` (read 2026-12-19 on main 2fb28daa2; corrects 6.8.3's `[I]` "the server's new controller has no walk order for a walk that began before it", which was right in its effect, and names the two ways it happens):
- *A kind 12 taken after the switch but before the take-over* (6.8.3's `units-1-walk`: the walk was ordered 0.78 s before the latch). `UnitsHost::unpark` turns the position source exe at once, so the core opens the walk (`posEvent`), but `AnimFeed::take` drops every op until `AnimFeed::start()`, which `UnitsHost::animFrame` calls only at the first drawn frame after the scene is ready. The start's close creates every unit of the table in its standing state; nothing gave the walk's `move` (request 1400), so the figures stood while `buildList` put their root on each EXE position: the slide.
- *A walk under way at the switch* (its kind 12 came while the units were the game's). `park()` sets the core to mode own (`setPositionsExe(false)`), which keeps no walk; at the switch on, the walk's positions arrive as positions of a unit with no open walk (`noWalk`), which move the root and give no `move`.

**The fix** (branch `task-5802-walk-at-switch`; a fault fix, D255: no key; `UnitsCore::setLateWalks(false)` is the tests' off row) `[C]`:
- `AnimFeed::startWalks`: at the controller's start, after the creates, every walk the core holds open gets its `move` with the record's facing (path length 0: the controller does not read it), kept for the walk's first position as ticket 5176 keeps any move (`movesHeld`) when the EXE has not posted one yet; not given (counted) for a unit the start did not create, a walk whose root stands (5237) or a record without a facing.
- `UnitsCore` keeps in every mode the units whose newest place event (11, 12, 13, 14, 30; a load clears all) is a kind 12 with no arrival record since. At the switch to exe those within `kHoldTeleportTurns` (2) game turns of the newest turn taken are candidates; a candidate's first position (not an arrival) within `kLateWalkWindowMs` = 10 s of the switch's first batch, with no place event and no combat naming it since the switch, opens its walk as a kind 12 would, with no plot left and no kind 12 seq (F7 does not apply). The controller gets its `move` from the start's close (above) or, once started, from `AnimFeed::lateMove` (an op as a kind 12 without a path, `dest` the table's plot). The walk ends as any walk: the arrival record, F9 (`kWalkQuietMs`), a place event.
- Lines: `units: positions: mode exe from now: N unit(s) may walk on ...` at the switch, `units: positions: unit (p, id) walks on from before the switch to exe ...` per late walk (the first 20), `units: the controller starts with N walk(s) under way: moves given ..., kept for the walk's first position ..., not given ...` at the start; the units totals line gains ` late=<candidates>/<late walks>/<expired> start_walks=<given>/<kept>/<not given> late_moves=<n>` once there were any (the feed's counters since the last switch on).

**What it does not change.** The server's walking formation is its own (19.13 of unit-server-scene.md: slots about the EXE's root, no strung-out column), so at the take-over the game's column still becomes the server's running group in one frame: a step of the figures that every hand-over of a walking unit has, not a stand. The standstill at the switch is ticket 5801's.

**Offline** (host case `live_walk_at_switch` in `server/tests/units/test_scene_units_live.inc`: the warrior walks one plot in 90 EXE frames; per frame drawn by the server before the arrival, the clips of its figures):

| Variant | With the fix: frames with the run clip / drawn before the arrival (before the first run) | Off row (`setLateWalks(false)`, main's rule) |
|---|---|---|
| `under_way` (kind 12 and 9 positions while parked) | 74 / 80 (6), late walk 1, the move from the start's close | 0 / 80: the figures stand and slide |
| `ordered` (kind 12 right after the switch: 6.8.3's case) | 83 / 89 (6), the move from the start's close | 0 / 89 |
| `late_root` (no position for 2.5 s, then the walk goes on) | 75 / 80 (5), late walk 1, `lateMove` | 0 / 80 |
| `arrived` (walk and arrival while parked, one position after) | no walk, the figures stand | the same |

`[L]` offline, 2026-12-19 21:46 EST, workstation, `C:/c5-64bit-work/5802/gap/units/bin/test_scene_units.exe live_walk_at_switch`, install read: `F:/c5-instances/c5h-551-b/install`. The frames before the first run: 2 of the idle clips, then 4 of the controller's blend into the run (a blended frame lists no clip); after the arrival the arrive's `warrior_stop_run` plays. Beside it `live_start_parked`, `live_park_again`, `live_park_precheck`, `live_waits_positions`, `live_combat`, `live_combat_walk` pass, and `test_units_runner.py` (the whole unit scene suite).
`LIVEWALK_TRACE=1` prints the clips of every frame that does not run and the units totals line.

**Live, by 5770's method** (`server/evidence/5770/submit5770.sh` with `ONLY=units-0,units-1,units-0b,units-1-walk`, INSTALL=1 with `VP64-Patch-0.1b9-for-VP5.5.1.exe`, the set
`C:/c5-64bit-work/5802/set/set.tsv`: commit 1df42fb08 = main before 5845 (e5c067235, x64 pin b44ba16e5) with 5802's code commit; server 6d59accf, proxy e57593be, compositor 338280dc;
built by `W=C:/c5-64bit-work/5802/set bash server/evidence/5728/gap5728b.sh check build set`).
- *The laptop does not fit 5770's job* `[L]` (TB_GRANT #52042, job 20261219-213135-f853, 21:35 to 21:41 EST, exit 10 before any recording; copy tb1-551 back by hash, file lists equal):
  the game's window came up 3825 x 2087 on the laptop's 3840 x 2160 screen (not the asked 1536 x 864), PrintWindow's picture of it was black where dupcap's showed the
  game (window5770's picture check: 1656 foreign tiles), and with a hex 447 pixels wide the walker (13,12) lies at x 2631, outside the job's centred 960 x 540 crop. The job
  is fitted to oldpc's 1920 x 1080 screen only; the laptop needs its own crop and another own-picture source (Visual Checks vc-20261219-220755-laptop-7ca3, -220756-laptop-d1be).
- *oldpc* `[L]` (TB_GRANT #52058, copy **tb2-551** (tb1-551 is kept as another ticket's evidence), job 20261219-220832-f522, 22:09 to 22:39 EST, exit 0; copy back by hash, file lists equal
  (15,553 files, digest dcbf5f13...), patch removed). The four recordings: every Present with its own row in `units-0` and `units-0b`; in `units-1` and `units-1-walk` two each without one,
  the frames of the standstill (313 ms, ticket 5801), so by 5770's rule those two are "not proven", as in 6.8.3. **`units-1-walk`** (S = Present 4440, the latch 0.87 s after the
  option; render.log: `first position mark after 266 ms, 9 frames`, then `the controller starts with 1 walk(s) under way: moves given 1, kept for the walk's first position 0,
  not given 0`): at S - 2 the game's column; from S on the server's twelve figures run in stride and move with the walk (S + 2 to S + 10 looked at, `look5770.py strips`), where
  6.8.3 had statues sliding. The column still becomes the server's group in one frame (above: the server's formation). Units' hand-over over the job: checked 4,519, both 0,
  neither 0; no LOUD line in render.log. Visual Checks vc-20261219-224948-oldpc-c578 (pass), vc-20261219-224949-oldpc-1ba2.
  Frames: `C:/c5-64bit-work/5802/live/out2/20261219-220832-f522/out`; strips: `C:/c5-64bit-work/5802/live/look`.

**Not proven.** A walk under way at the switch live (its kind 12 before the option): offline only (`under_way`, `late_root`); 5770's job orders the walk after the option. The
laptop (above). A Huge save with many AI walks under AiSkipVisualDrain at the switch.

### 6.15 Buildings and figures hidden under the server's arc (ticket 5804, impl-5804, 2026-12-19)

The fault of 6.8.3 ("The arc"): under the server's arc the ruins' buildings and the units' figures were not to be seen, only the ground; through the game's arc they show, tinted red.
It has nothing to do with the switch: the server's arc has it from a start too.

**Cause** `[C]` (read 2026-12-19 on main 44292f6ec): ticket 0199 placed `Scene::arcDraw` after the water and the ice and *before* the trees, the cities and landmarks and the units
(the middle stretch: list M with record ahead, inline otherwise), from the EXE's call order in world pass B (`arrows-and-movement-path.md` 1.7: the arrow render is called before
Forest 0x80, City and Unit). The arc draws twice as stock's does: a pre-pass with depth write on (colour mask alpha only), then the blended pass. Everything drawn after it with the
depth test (`LESS_EQUAL`) that lies behind the arc's ribbon on screen loses to the arc's depth: the trees, the buildings, the figures and the extras vanish there, and the half-transparent arc
shows the terrain under it. 3801's stock capture (`arrows-and-path-line.md` 3, `[C]` capture of frame 2846) has the arc's two draws **after the world's model draws**, before the UI:
the call order of pass B is not the order on the GPU (the model systems' draws come earlier in the submitted frame), so in stock the models are in the colour buffer when the arc
blends over them. The game's arc under the joined picture (ServerArc = 0) is drawn by the EXE over the composited picture: the same look as stock's.
0199's live check (`arrows-and-path-line.md` 13.6) did not see it: its pictures were judged by eye at a camera where only the archer's figures stood at the arc's foot, and those are
*nearer* than the arc (they hide its foot in either order).

**The fix** (branch `task-5804-arc-hides-buildings`, e7e1b641e; a fault fix, D255: no key) `[C]`: the arc is drawn at the start of the draw stage's end (`Scene::drawEnd`), after the trees,
the cities and landmarks, the units and their particles, and before the cloud planes and the path. With record ahead it is the first stage of list E (recorded at the record point,
executed at E's place after the units); E's job owns the arc (`m_ownArc` moved from M's owners to E's); M is now the extras, the path's depth copy and the trees. Unchanged: the arc
before the cloud planes (as 0199 had it; stock's order of the two is not measured), its own states and depth test (nearer models still hide it, as stock's archer hides its foot).
Side effects, named: (1) the path's depth copy (taken in M) no longer holds the arc (arc and path are not shown together in play); (2) with a timed E list the fog's GPU timing brackets
the arc's two small draws as well; (3) the lists' names in the record-ahead lines are now "the extras to the trees" (M) and "the arc, the cloud planes and the path" (E).

**Offline** `[C]`: `server/tests/render/test_render_host.py::test_arc_drawn_after_the_models_and_units` (a source-order check, as 5560's: the render host has no arc, models or units to
draw) failed first on main 44292f6ec ("Scene::draw still draws the arc in the middle stretch") and passes with the fix; the record-ahead and arc cases of the same file (`-k "record_ahead
or live_arc or arc_drawn or frame_id or redraw"`) 38 passed, 2026-12-19 23:36 EST, workstation, `C5_RENDER_TEST_BUILD=C:/c5-64bit-work/5804/rtests/bin` (build of f80975f1b),
install read `F:/c5-instances/c5h-551-b/install` (GAP #52094, DESK OVERRIDE #52093).

**Live, by 5770's method, run 1** `[L]` (TB_GRANT #52092, oldpc copy **tb2-551**, job 20261219-234044-3cca, on the machine 23:41 to 23:48 EST, exit 0; copy back by hash, file
lists equal (15,553 files, digest dcbf5f13...), patch removed; fetch to 00:23). `server/evidence/5770/submit5770.sh` with `ONLY=arc-still,arc-0,arc-1`, INSTALL=1 with
`VP64-Patch-0.1b9-for-VP5.5.1.exe`, the set `C:/c5-64bit-work/5804/set/set.tsv`: commit f80975f1b = 5802's 1df42fb08 (main before 5845, x64 pin b44ba16e5) with 5804's code
commit cherry-picked (main's pin e90b3913f had no lock source on the workstation that night); server 76c260dc, proxy c8ac5ab4, compositor a7127044; built by
`W=C:/c5-64bit-work/5804/set bash server/evidence/5728/gap5728b.sh check build set` (GAP #52094, 23:24 to 23:31). render.log: `render_arc=1: ... drawn after the units, before
the cloud planes (ticket 5804)`, the record-ahead line with the new list names, three spawns (10, 13) -> (9, 14), 0 LOUD lines (server.log 0; the compositor's 2 are the start's
`held_skip` for the fog's install, frames 40 and 41). Every Present has its own row in `arc-0` and `arc-1`; `arc-still` has one without (Present 1861), so the run prints "not proven" (exit 3) for the control.
- **The figures** (the server draws the units: ServerUnits = 1 from the start): at the arc's foot among the archers, the figure behind the ribbon is seen through it in red under the
  server's arc (`arc-1` Present 4838, 4998) as under the game's (4578); in 6.8.3's capture the same crop had only ground under the server's arc (22692, 22752) and that figure in red under
  the game's (22632). `look5770.py strips ... "foot=150,190,300,290@2.5@2@..."`; Visual Checks vc-20261220-002850-oldpc-f648 (after, pass), -002851-oldpc-a152 (before, fail).
- **The ruins could not be judged in run 1:** job5770 starts with ServerLandmarks = 0 and `ONLY=arc-*` runs no landmarks case, so the game drew the ruins (10, 14).
- *Observation, not 5804's fault* `[L]` (run 1, `arc-1` Presents 4578 and 4838, Visual Check vc-20261220-002851-oldpc-2079): ruins **drawn by the game** (ServerLandmarks = 0) are hidden behind
  the ribbon under **both** arcs in the joined frame, the game's own included: the game's arc then shows smooth red over them, as the server's did over the server's ruins before
  this fix. The EXE's call order (arc before City in pass B) and the depth its model draws meet there; stock (no server) was not looked at for it. Under the server's arc the same
  game-drawn ruins look the same (the server's depth, arc included, is the depth the EXE's later model draws test against `[I]`).

**Live, run 2** `[L]` (TB_GRANT #52118, oldpc tb2-551, job 20261220-002848-7c31, on the machine 00:30 to 00:38 EST, exit 0; copy back by hash, file lists equal, patch removed;
the same set; `ONLY=cities-first,landmarks-first,arc-still,arc-0,arc-1`, so that the server draws the cities and the ruins when the arc cases come; every Present of every recording has its own row).
- **The buildings: FIXED.** Over the server-drawn ruins (10, 14) the buildings are seen in red through the server's arc (`arc-1` Presents 8453, 8613) as through the game's (8193). In the box
  95..235 x 85..195 of the 960 x 540 crop, the server's-arc frames against the game's-arc frame: 0.0 % of the pixels differ by more than 12 levels (mean 0.02). The same measure on 6.8.3's
  capture: 8.5 % (mean 3.0). `server/evidence/5804/arcbox5804.py`. The figures as in run 1. Visual Checks vc-20261220-011557-oldpc-ed46, -011558-oldpc-c2bc, -011558-oldpc-6398.
- **Nothing worse at the switch:** an 8 x 8 patch of the ribbon over ground (118..126 x 40..48) reads in `arc-still`, `arc-0` and `arc-1` of both runs: nothing, one frame of the growing head, shown, nothing,
  one frame, shown, one run each, the game's arc and the server's at the same value (170/37/22 run 2, 177/43/25 run 1): no gap, no double, as 6.8.3. cases5770 (run 1) prints FAIL for `arc-still` too
  (boxes with living units, 6.8.3), and `mixed` for `arc-0` at -33..-29: those frames show the server's arc steady and only the figures' idle movement (vc-20261220-003644-oldpc-9280); the figures now show
  through the arc, so the arc's tiles over them no longer tell the two sides apart. Only the arc's draw place changed: the other switches of 6.8.3 run no changed code.
- *Not looked at here; no fault (ticket 5856, below):* in run 2 the server-drawn ruins at `landmarks-first` look nearly white, where 6.8.3's server-drawn ruins (after several landmark switches) are beige; the same under the game's arc and the server's (`arc-1` 8193, 8453), so not the arc's.

**The nearly white ruins of run 2 are no fault** (ticket 5856, impl-5856, 2026-12-20; offline, from frames and logs that existed): it is another goody-hut model, and the game draws it just as white.
- **Which model** `[C]` (`server/evidence/5856/ruins5856.py`: plan views of the ten `ruinsN.gr2` of the install copy c5h-551-b, laid beside the pictures by eye): the game picks one of ten at random per load
  (`cities-and-landmarks.md` 2.3; the same cause as 5670's "untextured walls", ticket 5707). Run 2 shows `ruins2`, run 1 `ruins9`, 6.8.3's capture `ruins10`; 5670's pale maze is `ruins5`, its "textured" F3 `ruins8`.
- **Why white** `[C]`: every wall material names a texture of its own that is in `HutsBarbarianFortTextures.fpk`. Four models have nearly grey, bright walls: `ruins1`, `ruins2` (it names `ruins3_diff.dds`), `ruins4`, `ruins5`
  (90th percentile of `ruins3_diff.dds` 239/243/222, red minus blue 17). The six others are yellow to brown (red minus blue 68 to 77). So a white and a beige picture of "the same ruins" are two loads.
- **The game against the server, same load, same camera** `[L]` (`server/evidence/5856/pairs5856.py`; workstation, c5h-551-b, VT present): `ruins2` (5728's second run, 16:36:32 the game's: the compositor
  dropped no landmark and the server's model layer was not open yet; 16:38:52 the server's: all 2,940 to 3,038 landmark instances a second dropped), `ruins5` (5731), `ruins4` (5774) and `ruins7` (5728's first run):
  **largest difference 0 over the whole hex, four of four.** Lighting, material, texture view and fog are therefore the game's for the white models too. Walls of `ruins2`, the same two towers: the game's on the workstation 206/210/187, 5804's server-drawn
  on oldpc 207/211/189 (other zoom, VT on oldpc not recorded).
- **No white stand-in** `[C]` (read on main 0e6128a81): the model layer makes a file drawable only when all its textures load (`ModelRenderer::prepare`); a file that fails is left out of the set, so the game goes on drawing it. The only white texture
  there is the fog mask's "no fog" value. *For whoever needs it:* such a failure is counted ("N prepare failures" in the models line) and, since ticket 5862, named
  (2026-12-20; this replaces "its name is not logged"): the first failure of each file in the layer's life (a new device prepares every file again; it is not named again) gives
  one line `LOUD: models: the model file '<file>.gr2' is left out (the server does not draw it; the game draws it as before): NotFound: <file>.gr2: texture <name> not drawable
  (said once per file; ticket 5862)`, D377; at most 32 files are named, then one `LOUD: models: more than 32 model files are left out (the install may be broken)` line and
  the rest are counted only. The count is unchanged (every failed prepare). Code: `server/src/render/landmarks/srv_model_left_out.h` (`PrepareModelFile`, what the layer's
  prepare loop in `srv_model_layer_c5r.cpp` calls). Test `[C]`: `server/tests/render/landmarks/test_left_out.py` (cases `one_bad_texture`, `broken_install`; failing first
  against the count-only step, `server/evidence/5862/`). Not run on the real layer with an install and a device (no game, no server build in 5862) `[I]`.
- *How to tell next time:* compare ruins only inside one load (ServerLandmarks 0 and 1), never between two loads. Not compared: `ruins2` at the moment of `landmarks-first` in run 2 itself (its frames were deleted with 5804's folder), and `ruins1`, `3`, `6`, `8`, `9` as pairs.

**Not proven.** Stock (no server) with a building under the arc (the order rests on 3801's capture of the arc over open ground, where no model stood behind it); the arc before or after the cloud planes against stock; other machines.

### 6.16 What a switch reads is read on a worker thread (ticket 5801, impl-5801, 2026-12-19)

**Result.** The standstills of a switch to 1 (6.8.3, 6.9) came from files and the database being read on the server's render thread. One
worker thread reads them now; the render thread takes the result between two frames, and until then the game goes on playing its fights
and drawing its units, path and arc, as it did while a switch waited for anything else.

**Shown live `[L]`, SLOT 5801** (2026-12-19 11:56 to 13:06 EST, copy c5h-551-b, VP 5.5.1 mods form, EXE build 26577625, hidden, 30 fps cap, other work on the machine).
The longest time between two Presents of the game, from the switch until the next one; every start is a process of its own, so every "first" is one. The arms differ
in one file, VP64Server.exe: before = a61036e4f (225e2999c672d573), after = 8d6ac432d (a95a3b40355142ef); the order was A1 B1 A2 B2 A3 B3. Save S5670LIVE (Tiny, turn 0, f758c757).

| Switch to 1 | Before, ms | After, ms | Read on the worker after the ticket, ms |
|---|---|---|---|
| ServerMinimap, first | 498, 404, 464 | 48, 68, 80 | 237, 317, 279 |
| ServerArc, first | 537, 423, 222 | 41, 39, 39 | 223, 263, 229 |
| ServerPath, first | 666, 525, 402 | 77, 42, 36 | 336, 392, 335 |
| ServerUnits, first (ServerCombat 0) | 628, 466, 566 | 86, 79, 77 | 346, 334, 341 |
| ServerCombat, first | 502, 456, 394 | 45, 38, 48 | 470, 335, 330 (tables 25 to 66, sound scripts 147 to 232, effects 155 to 172) |
| ServerCombat, again | 454, 468, 454 | 43, 43, 40 | none, the data is kept |
| ServerUnits, again (ServerCombat 1) | 341, 404, 412 | 38, 51, 37 | 123, 72, 75 (the controller alone) |
| at rest, 15 s | 43, 54, 39 | 38, 38, 36 | |

The rule (`judge5801.py`) was committed before the first start: floor = the longest time at rest, at least 100 ms; GONE = every start after the ticket at the floor or
below and every one before it above. All seven are GONE. **Why the numbers moved:** before, the wait is the read itself (the log of each start before the ticket has the opening of
the stream at 326 to 469 ms inside the one long Present); after, the same reads take as long as before, but on the worker, and the render thread takes the result in 0.0 to 6.2 ms. What is left
at the first ServerUnits is one Present of 77 to 86 ms (42 to 52 ms of it waiting for the server's frame) against 36 to 54 at rest, in every start. It is not the reads': before the ticket
the same Present was there, 80, 91 and 95 ms, right before the long one. What it is made of was not looked into.

*The passes made on the worker draw* (one more start, phase `drawn`, not timed): path shown in 789 frames and drawn in 789, arc shown in 318 and drawn in 319 new ones, each once in the
pictures; units taken over 20 to 23 s after the first switch in both arms (the art check); no LOUD line in seven starts. The private memory of the server at the end of a start: 1,458 to 1,481 MB before,
1,479 to 1,521 after; the kept data is not told apart from the spread.

**Shown offline** `[L]`, 2026-12-19: the new cases fail on the tree before the ticket (728217db2), each at the line meant for it: the switch holds the render thread 3,294 ms
against 0 in `live_trigger_reads` (reads slowed on purpose), frames wait 4.2 to 4.5 s in `test_live_overlays_made_off_the_render_thread` against 5 to 22 ms.

**Not proven here.** A late game, a Huge map, a cold file cache on a slow disk (the 1,734 ms of 6.9 had no second sample; the code path is the same) `[I]`. 60 fps. A fight
under way at the switch, live (offline: `live_combat`).

**What was read there, and how long** `[C]` by reading, the times `[L]` from the logs of SLOT 5731 and the 5729 test rig:

| Switch | Chain on the render thread | Took | Since 5801 |
|---|---|---|---|
| ServerCombat 0 to 1, also as part of ServerUnits | `Scene::unitsLiveStep` > `setTriggersLive` > `UnitsHost::setTriggers` > `TriggerStream::open`: every `*3DScripts.xml` under `Assets`, the rows of the combat and terrain tables, every effect definition of every package | 225 to 421 ms, once 1,734 ms; every switch again, nothing was kept | `TriggerDataJob` > `readTriggerStreamData`; kept until the next database |
| the first ServerUnits 0 to 1 of a game started with 0: **a second standstill, at the option itself, that no ticket had named** | `UnitsHost::poll` > `startDatabase`: the install's index, the database, the lookups, the art resolver, the controller's tables | 224, 427 and 530 ms | `BaseJob` |
| a later ServerUnits 0 to 1 | `unpark` > the controller's tables | 74 to 122 ms between two Presents | `BaseJob` with the controller alone |
| the first ServerPath, ServerArc 0 to 1 | `Scene::overlaysLive`: the index, the settings, 18 models, the textures, the programs, the device objects | 943 and 616 ms, once 3.2 s | `Scene::OverlayJob`; the pass stays, as before |
| the first ServerMinimap 0 to 1 (added on MC-B's word, #50699) | `MinimapPass::tick`: the index and the seven textures | 208 of a 297 ms standstill (lead-5671, #50673) | `TexturesJob`; kept, as before |

The first frame with the server's units needs the second row, not the first: the fights follow later (6.6). So the trigger stream's data
is read last, after the art pre-check.

**How it works.** `server/src/render/srv_live_worker.h`: one thread, started with the first job, below normal priority, jobs in order;
the scene owns it and shares it with the unit scene. A load and a start run the same code on the render thread, behind the load's screen.
A player who never switches has no thread and no memory more.

**The points MC-B asked for (#50424), and where each is answered**

1. *The database from another thread* `[C]`. Every job has a connection of its own: `Env::dbAgain`, `BaseJob::ReadAgain` (`srv_units_scene.cpp`);
   the base's connection goes to the render thread whole, with the result. `SqliteTables::open` opens read-only and immutable (`mode=ro&immutable=1`),
   SQLite is built `SQLITE_THREADSAFE=1` (serialized, `deps/sqlite`). Nobody writes the file meanwhile: `UnitDatabaseAtLoad` (`srv_remote_main.cpp`)
   writes the copy whole before it publishes path and generation, and each generation has a new file name. Other readers at that time: the render
   thread, the pre-check, the model library and the minimap, each on its own connection. The DLL works on the game's own file, of which this is the copy.
2. *The device* `[C]`. No job is given the immediate context, and nothing in `render/src/arc` or `render/src/pathmodels` asks the device for it
   (searched). Both create buffers, textures and states only, the meshes and textures with their data; the arc's buffers are filled at its first draw,
   on the render thread. Proof by run: the overlays' cases under the D3D debug layer, step `debug` of `gap5801.sh`.
3. *The disk.* One worker. The pre-check starts when the base has been read, and the trigger stream's data is read when the pre-check has ended.
   Two reads can still lie beside a running pre-check, on purpose: the controller's tables at a switch back on (one small database), and the path or
   the arc switched on within the 14 to 22 s of the first pre-check (other models than the pre-check's; they would else wait for it).
   What they share with the pre-check `[C]`, by reading: nothing that is written. The pre-check has an environment of its own (`PrecheckRun::run`: index,
   connection, provider, resolver). The controller's read uses the render thread's `GameFiles`, read only after its open (ticket 5105), and a
   connection of its own; `OverlayJob` opens an index of its own and reads the scene's path models, which nobody changes while the scene lives. The
   one thing that was written from two threads was the CRC table of the `.gr2` reader (`models/src/gr2_file.cpp`), filled at first use behind a plain
   flag, since the first pre-check on a thread. Since 5801 it is a local static with a constructor: filled once, at the first model that the program
   reads (server.exe, the render and units tests, the model tools; the proxy, the compositor and the DLL do not link it).
4. *Switching twice.* One job of a kind at a time: `readTriggers` and `overlayOnItsWay` refuse a second one. The last word counts: data read for a
   switch that was taken back is kept and not opened; a base read for a units switch that was taken back is thrown away. Cases `live_reads_twice`,
   `live_units_twice`, and on, off, on, off, on within 0.8 s in `test_live_overlays_made_off_the_render_thread`.
   *Corrected 2026-12-20, a fault of 5801's first form* `[C]`: ServerUnits on, off and on again while the first base was still being read held the render
   thread until the dropped read had ended the step it was in (`endReads` in `startDatabase`; the longest step is the install's index, some tenths of a second).
   `live_units_twice` with ASan found it (line 704, over 1,500 ms); SLOT 5801 never switched that fast. A whole base points into nothing of the scene, so it is
   now only cancelled (`LiveWorker::drop`) and ends on the worker; only the jobs that point into the environment in force (the controller alone, the
   fights' data) are waited for (`endHostReads`). What follows from it: (a) no pile: a dropped base not yet begun goes at once, so beside the newest
   at most one is still ending, and its data is freed before the newest opens its own (`live_units_many`: 41 switches within one open); (b) the
   end of the scene, and another database, off or on: the units wait for it or it ends by itself (`live_dropped_ends`); (c) it never comes into force: the
   render thread takes `m_base` only, the newest job, and nobody but the worker holds a dropped one.
   `[L]` offline, 2026-12-20, workstation, install read `F:/c5-instances/c5h-55-a/install`: with the wait put back (`gap5801.sh redwaits`) the longest step of the render
   thread is 2,579 ms (`live_units_twice`) and 4,234 ms (`live_units_many`), with the mend 0 and 1 ms, with ASan 0 to 1 ms; private memory at the end 186 MB after one switch and after 41.
   *Left:* a base that is read but not yet taken (at most one frame) when the switch off comes is freed on the render thread: 48 ms, as long as a frame at rest took in SLOT 5801.
5. *A failed read.* Nothing stays on its way, one LOUD line. ServerCombat: the game goes on playing the fights and the next switch to 1 reads again.
   ServerUnits: refused as in 6.6, the proxy sets the option back. Path and arc: no ready bit, the game goes on drawing. **Left as it was:** for
   ServerCombat the menu and the file go on saying 1, as with every stream that could not open before 5801; only ServerUnits has a word to the proxy
   for a refusal (`VPREF_UNITS`). Accepted as a known limit by MC-B (#50867). Case `live_reads_fail`.
6. *ServerCombat alone.* The server asks the shell about route S only once the stream is open, so every fight that begins before is the game's to its
   end. Case `live_combat` (a fight across the switch).
7. *Test keys.* The product has none. `LiveReadTestHook` is an empty function in the server; only a test program that links the code sets it
   (`test_live_read_sleep_ms` is parsed by `render_host_test.cpp`).

**With 5802 (6.14) and 5804 (6.15)** `[C]`, merged 2026-12-20. *Who asks for what was read:* the server's render loop, in every pass, not per drawn frame (`Loop` > `TakeInputs` >
`PollScene` > `Scene::poll` > `UnitsHost::poll`): at each Present of the game at least once, and at the latest every 100 ms with none; nothing there looks at a menu, the options screen, a
leader's screen or the strategic view. A test must do the same: 5802's `live_walk_at_switch` only drew, so its controller never came; it polls now. *A unit that walks at the switch:* while the worker
reads, the server draws no unit (`beginHead`), the game goes on drawing the walker, and the core takes the game's positions meanwhile; at the take-over the unit stands at the newest of them (the
case: 0.000 apart over the whole walk, run clips as in 6.14's table), so it does not jump back however late the controller comes. What is seen is 6.14's step into the server's formation. *Limit, older than
5801 (5730's `positionWaitStep`):* a walk from before the switch for which no position comes for 2 s and 30 frames is drawn at its goal and goes back at its first position; the game posts one
each frame of a walk, so it needs a walk that stands that long `[I]`. 5804's new place of the arc's draw and 5801's making of the pass do not meet.

**ASan, what ran and what not.** Of the 265 cases of the whole units suite 107 ran with ASan on 2026-12-19 (cut after 80 min; the rest did not run), no report. By name, 2026-12-20: the 14 live cases that this
ticket or 5802 touch (`gap5801.sh asancases`, `live_units_twice` five times) and the render host's 59 live, arc and record-ahead cases: all pass, no report.

**Two facts for the next change here.** The rows that `TriggerStream::open` asks for are read beforehand by asking the same readers (`RowsKept`);
a query added to `open` and not to `readTriggerStreamData` goes to the database on the render thread and says so in a LOUD line. And a switch that
finds its data open now acts within the call, while one that must read acts in a later `poll`: a test that looks for the stream, the controller or
the pass right after the switch must wait for it.

### 6.17 The column of light over the selected unit stays at ServerPath 1 (ticket 5803, impl-5803, 2026-12-20)

**The fault** `[C]`. View bit 0x800000 switches the game's whole MovementPath system, and that system draws two things: the path's
markers and, after them, the column of light over the selected unit (`FXM_God_Ray`; `arrows-and-movement-path.md` 2.5). The proxy cleared
the bit while the server drew the markers, so the column went with the game's markers, in every game with ServerPath = 1 since ticket 0300.

**The way taken: the game goes on drawing its column; only its markers are emptied** `[C]` (`proxy/src/proxy_path_markers.h`, called from
`proxy_shell.cpp` `Mask::PathHold`, `PathPutBack`, `ProxyShellOverlay::PathFrame`). The bit stays set. In each of the 18 marker models the
number of draw groups is 0 while the server draws the markers; the game's recorder returns at once for such a model. It is a data write in
`.data` (D228). Nothing of the column is copied, timed or handed over, so a switch cannot interrupt or restart it.
*Not taken:* the server draws the column itself. It would have to know the moment of the selection, the column's clock and every event that
ends it, and it would change hands at a switch.

| Rule | How |
|---|---|
| A value is replaced only when it looks as the game's loader leaves it | a model is there, its groups too, 1 to 64 of them; the value found is kept per model, never a constant |
| All 18 or none | one model that looks otherwise: the others are put back, the bit is cleared as before this ticket, one log line names the model and its values |
| The game may load the models again at any time | looked at once per frame on the game's main thread, beside the owner's step (6.3); a model loaded anew is emptied before the next frame. Worst case: one frame with the game's markers and the server's |
| Both directions only while the path is hidden | the owner's rule of 6.3 is unchanged: the same call that set the bit sets the numbers |
| The way back | a kept value is written only into the same model, and only over our 0; also at the unload of the DLL (a change of mods) |
| An EXE that is not the one the table describes | build, 4 symbols, 3 byte patterns and the memory's protection are checked once before the first write; else as the second row |

**Cost (D255).** The look at the 18 models takes 0.26 to 0.35 us per frame with their memory out of the cache and 0.02 to 0.03 us in it
(`shell_unit`, 2,000 frames, workstation, other jobs running, 2026-12-20; informative), and only while the server draws the path. At
ServerPath = 0 nothing is looked at.

**The log.** `view mask: option: the game's path markers are emptied (18 of 18 models), the server draws them; ...`, `... are back (18
models)`, `frame: ... emptied (N of 18 models)` after a load of the models, and `... cannot be emptied: <why>: its path system is switched off as a whole`.

**Shown live `[L]`, SLOT 5803** (2026-12-20 06:05 to 07:01 EST, copy c5h-551-b, VP 5.5.1 mods form, EXE build 26577625, save S5670LIVE, hidden, 30 fps
cap, other work on the machine). Proxy fbe364c69051d4a5 and compositor 6ca2cdbc41b78106 of this ticket's tree with main 6e130e7df in it (commit
672bd172f); the server 55b750d0ed2fd242 and the x64 DLL are the pin layout's, built at d29d6e606, so without 5801, 5802 and 5804.
What the three processes exchange is the same at both commits (`shell/common`, `options`, `proxy/include`: equal git trees).
Rule: `server/evidence/5803/judge5803.py`. Light = how much brighter the column makes the ground above the unit; 1.00 = the mean at ServerPath 0.

| Case | Light of the column |
|---|---|
| **control:** the view bit cleared by the test switch, the code before this ticket | **0.03**; the bit set again 0.81 |
| at 1 after a live switch, the unit selected anew | 0.99 |
| after a change with the unit still selected, nothing selected anew: to 1; to 0 (two) | 0.94; 0.89, 0.90 |
| nothing selected at 1 | 0.00 |
| at 1: ServerUnits 0; ServerUnits 1; ServerArc 1; ServerArc 1 with an arc shown | 1.00; 0.99; 0.99; 0.89 |
| at 1: the interface hidden (at 0 the same) | 0.96 (0.90) |
| at 1: after the strategic view. In it the game shows no column, at 0 and at 1 alike (by eye) | 0.89 |
| at 1 after a load in the running game | 1.02 |
| a fresh start with 1 | 0.89 |
| the path shown at the same time, at 1 (live; after a load; fresh), against the path at 0 | 1.01; 1.00; 0.87 |

The column breathes slowly (within one burst 0.92, 0.98, 0.94). At ServerPath 0 the means lie between 0.89 and 1.00; the lowest mean at 1, 0.81, is the
fresh start right after the control, why it is lower was not looked into. The path's markers are there once: where they change the
ground by 53 levels on average, the server's lie 5 levels from the game's (mean shift -1.4).

*Across a change.* 7 changes to 1 and 7 to 0 were judged, made with the unit selected while pictures were taken: no usable picture without the column (the
lowest has 0.84 of the reference's smallest). How close the pictures lie to the moment itself (`around5803.py`, good to about 0.05 s): in the best
change to 1 at most 4 of the game's frames lie between the last picture before and the first after it, in the best to 0 at most 3; in the worst
(w10) 57, 1.9 s. "No gap" is seen to that length only. For the frames between, the log: the bit was never cleared, so the game went on drawing its
column `[I]`.

*The walk: NOT PROVEN by its rule.* Ordered to walk, the column over the old place goes out and one over the goal comes when the unit is there, at 0 and
at 1, in every one of 8 walks, and the goal is lit at the end in all. Whether the dark time between is the same could not be shown. The first judgement missed
it (1.36 s at 1, 0.51 s at 0): 1.36 s is a hole between two usable captures. The repeat under a rule written before it (3 walks at each value, bursts with a
hole over 0.5 s not judged) had such a hole in all 6. What those bursts give is an upper limit, holes included: 0.99 to 1.29 s at 0, 0.86 to 1.10 s at 1.
Nothing points to a difference. (The repeat's first print said 4 to 8 s: the judge counted the lit pictures, its fault, corrected; the rule was not touched.)

*Loads.* A load in the running game does not load the marker models again: no `frame:` line, the 18 numbers stay 0, so **no frame with
doubled markers was seen**. At a fresh start with 1 the models are there before the proxy looks for the first time (`boot: ... emptied (18 of 18 models)`).

**Found on the way** `[L]`
- *The interface hidden (`BulkHideUI`), then the unit deselected: the column stays*, at ServerPath 0 in 23 of 23 pictures, so it is the
  game's own. At 1 it is in 2 of 6, 1.0 s apart; the other 4 read like the captures without the last passes (next point). That made the rule's
  ground for the hidden interface useless: `o-arc-none` was taken instead, after the pictures had been seen.
- *A third of the harness's captures lack the game's last passes:* no interface and **no column of light** (ticket 0401's fault of the capture). A
  single `cli.py shot` can therefore show a "missing" column that the player has. `burst5803.py still` takes one until the interface's bar is in it.
- The first change to 1 after a start came about 30 s after the option (6.10 has 15 s): the listeners are being installed. Until then the game draws both. So the bursts
  `a01` and `a1-after` and the single picture `a1-sel.png` show the state before the change and prove nothing; the burst `a1-sel` (9 s after it) does.

**Offline** (GAP 5803, 2026-12-20, workstation): `shell_unit` 890 of 890 and `test_proxy_rt` 254 of 254, plain and with ASan, on both EXE layouts; ui_bridge 9 of 9. Each of three
parts taken out fails its own check: the bit kept (842 of 890), the look per frame (876), the way back at the unload (888). `TestPathMarkers` is the
stand-in: 0-1-0 twice, a model loaded anew, released, not loaded yet, five odd states at the switch and while held, a wrong pattern, a symbol not carried, read-only
memory, the unload. `tools/exebuild/tests` ended with 2 failures of 75 (the GAP's exit code 1), neither of this ticket: `test_pilot_values_agree_with_0582_map`
wanted a local CSV that the ticket's own tables folder lacked (passes with it), `test_call_target_pattern_refuses_a_swap` counted 5 rows where there
are 6 since 5791 (the same on main 6612bbde5 without this ticket; mended on main, 53cff34b7).
Again on the head merged with main a84228e76 (5857, 5862 and 5869 in it; 5bb567e2f, GAP 07:27 to 07:45, proxy 727ce7b57389981a): the same numbers, `tools/exebuild/tests` 75 of 75.
That proxy has not been in a game. The live run's pictures in bursts were deleted on 2026-12-20 for room on C: after the judgement; kept are the 18 single
pictures, every burst's times, the logs and the judge's outputs.

**Not proven.** The dark time of a walk against ServerPath 0 (above). The look at a reload of the models (a device reset, a change of mods) live: only offline. Build 4390913 live (both builds offline). An embarked unit,
the seam of the map, other saves. A machine on which the refusal happens: then the column is missing as before, with its log line.

**How to run it:** `server/evidence/5803/gap5803.sh` (a GAP: check, build, suites, red), `slots5803.sh` (a SLOT: sets, check, setup, live, again, others, loads, fresh, hidden, repeat, judge, end).

### 6.18 The two loud lines of a harmless redraw or load, split (ticket 5947, impl-5947, 2026-12-22)

5674's run1 saw two kinds of LOUD line that stood for a harmless moment and for a fault alike: "the server's mask is STOPPED" at every redraw, and one "held_skip"
line for each frame held after a load. The rules are in `shell/composite/lk_quiet.h`; what they do is in `renderer-in-server-design.md` 3.2.1a (holds) and
`fow-models-compile.md` 6.8 (mask). This section holds the numbers behind the bounds.

| moment | measured | LOUD |
| --- | --- | --- |
| mask away in a redraw | Tiny: 88 redraws, median 13 ms, longest 129 ms (kept logs). Huge, turn 400: 16 redraws, 13 to 22 ms, one map frame each `[L]` | after 3 s and 10 map frames |
| mask away over a load inside the game | Huge: 5.2 to 7.7 s by the clock (4 kept logs); 3121 and 3432 ms counted `[L]` | after 15 s |
| picture held over a load, new map's height field | Tiny at most 2601 ms, 128x80 4461, 180x94 5635 (kept logs); Huge 3070 and 3370 ms counted, 5.1 and 5.3 s by the clock `[L]` | after 10 s |
| picture held at a start, fog's install | at most 698 ms in over 400 starts; 211 ms `[L]`. The four known faults: 9086 to 10455 ms | after 3 s |
| picture held in play, or no load known | none in a sound game | at the first frame, then once a second |

Kept logs: 1521 composite logs, each once (`server/evidence/5947/measured.txt`). `[L]`: SLOT START #55534, 08:06 to 08:26 EST, c5h-551-b, VP 5.5.1, 5674's test
installer 8582a4f6 with only `shell_composite.dll` replaced (9361715b, 5947's sources at 9bcd9ffc9), S5674LATE (826e7db4): 16 redraws, 2 loads, **no LOUD line**
(`server/evidence/5947/runs/slot-55534-huge.txt`).

- The server's redraw on this Huge map takes 4.0 to 5.4 s, but the game's frame waits for it, so the mask is away for one frame only.
- 3 s is kept though 1 s would do for the numbers (MC-B, 2026-12-22): a mask that is truly stuck is caught by either, and a slow machine or a held disk may pass 1 s without a fault.
- **RoadJitter and RailConnectionLook make no redraw while the road look is off** `[L]`: the server says "applied: nothing the renderer draws from changed". Their redraw was
  therefore not tested here; a test of either must switch the road look (RoadLayout) on first.
- Not run live: a fault itself (a mask that never comes back, a hold in play). Those are stand-in cases in `shell/tests/test_fow_models.py` and `test_lockstep.py`; two loads in one run: `lk_quiet_test.cpp` only.
- An installer-laid `VP64Options.ini` names only the options the installer sets. A driver that changes an option there adds its line below the section's head; the proxy takes it live `[L]`.

## 8. Acceptance of the live options (ticket 5674, D426 step 8)

State 2026-12-22 (impl-5674): **the single-player part is done; the table of all 57 options is 8.2**, the runs are in 8.1. The multiplayer pair game, a real fight and the re-check of six options are ticket 5982. There is no beta 10 release
candidate: the build is a test copy of main with the pin's kept DLL 0AED11EA (std), so a pass is a pass of that build only.

- The rule, written before any run: `server/evidence/5674/PASS.txt`. Results are PASS (picture), PASS (measured), IN FORCE ONLY (the effect
  can not be seen or measured on the saves; never counted as a picture pass) and FAIL. The noise of two equal fresh starts comes first.
- 58 options are in groups A to D (56 before 5924's two music options, 2026-12-21); `GarrisonVisible` is a test value and not in the menu, so 57 are
  switched by mouse (SLOT 1: 55), in five batches
  (`arms5674.py`), each against one fresh start with the very options file the live session had `[C]`.
- Two saves: S5670LIVE (Tiny, turn 0), and for 19 options a late one, Egypt at turn 400 of the D10 huge game, made headless from 87fbdfec
  (`late5674.sh`). By 5876's database of that game Egypt has at turn 400 eight wonders in Thebes, 66 railroad plots, 4 bombers (52, 83, 85 and
  100 hit points), 3 triplanes, a destroyer in Pi-Ramesses, and a war with Persia with units next to its own `[C]` (read 2026-12-21). The save was made
  headless on 2026-12-21, 171 s, SHA-256 826e7db4, with the 5.5.1 data named by hand: `run_server.py`'s defaults are VP 5.4.8's and end in
  "FAILED: exception in phase database" with this save `[C]`. It loads in the live game (run3a to run3d) `[L]`.
- Heights of the menu's choice rows can not be read from Lua (the game's scripts use no `GetChildren` `[C]`, searched in c5h-551-a); the driver
  works them out from the texts and the stack's height. The harness caps test copies at 30 frames per second, so MaxFrameRate is tested with 20.

- SLOT 1, first try, 2026-12-21 18:00 to 18:13 `[L]`: a check box (FixSmoothWheel) and a choice row (AiSkipVisualDrain) answer to the mouse, there
  and back, in 0.1 to 0.3 s to file, revision and applied line. The number field did not take 20: the driver gave `input.key` both the key and
  `char=`, and the game makes a letter of each, so the field held 2200 and the menu rightly refused it ("Not changed: type a whole number from 1
  to 1000"). Text for an EditBox is now sent as WM_CHAR only and read back from the field before Set is clicked (not yet tried live).
- 5669's walk over the list costs about 18 s for each option; `ui5674.py` finds a row by halves (24 clicks a row on a made-up list).

### 8.1 Results

**run1 whole again, 2026-12-22 09:52 to 11:24 EST: installer 6888f0ff of 22af921ca (main dccb8df39, with 5947; without 5954), copy c5h-551-b (disk F:), S5670LIVE, VP 5.5.1 with EUI**
`[L]`. It replaces the first run1 below as the current result for the batches V and F and the file cases. Batch C (7 options) was judged with the fresh start FC that run2 made first.

| options | result by PASS.txt (amendments 1 to 13) |
| --- | --- |
| MaxFrameRate 20 | PASS (measured): 19.99 to 20.01 frames a second live, 19.98 to 20.02 from a fresh start; processor 22 and 27 %, other games and a compiler beside |
| the other 33 of V and F | IN FORCE ONLY: every click there and back, file, revision, applied line and state agree with the fresh start |
| ServerCities, ServerMinimap, ServerArc, ServerPath, ServerCombat, ServerUnits | IN FORCE ONLY (judged with FC of run2, 2026-12-22 11:52, c5h-551-a) |
| ServerLandmarks | **PASS (picture)** at the edge of the fog, live both ways and by fresh starts (run2's parts); the first FC's FAIL in the box `resource` is a difference between starts. See below |

- **0 FAIL. The nine redraw options that failed in the first run1 pass their clicks now**, each redraw is in the log at v1 and on the way back (RoadLayout on first). Their 20 stops of the fog mask are quiet lines (5947).
- The state of all 57 options, not only of those switched: both starts equal, live equal to fresh for V, every way back equal to the first start. One difference for F: FixUnknownWonderBase and FixWallBuffers, which were not
  switched themselves; they are members of EnableBugfixes and act from the next load, so with it off the live game still runs them and the fresh start does not. That is their design (group D); run2 judges them.
- LOUD lines, all four games read whole: 34 pairs "unit readiness lost / back" (allowed), the two TEST ONLY lines of the test's own key at each start, 5 of the file cases (asked for). No other. No composite module
  reached the line limit of ticket 5949, so none was silent.
- File cases: all pass (hand edit in force after 1.8 and 1.5 s).
- Pictures: a tooltip of EUI came into the sets LF, LF0, FF while F: was slow; they are void. Outside the units (noise 0.06 and 0.14, over the bar) and the drifting clouds the boxes have a noise of 0.000 to 0.002.
- Not proven: any picture effect of an option of V and F on this save. What the 33 "in force only" mean:
  - *17 can still be judged on the late save (run3):* RoadLayout, RoadJunction, RoadJitter, RoadConnectionLook, RailConnectionLook, RoadConnectionAnyOwner, VisibleAreaOutline, ShipsMoored, PerimeterGarrisons, AirInterceptPatrol,
    WonderPlacement, FixAirBases, FixUnitPlacement, TerrainFactor2Grid by picture; QuickCombatAnimations, AirAnimationMaxSeconds, FixHitlessCityStrike by a fight.
  - *16 end here, on any save we have:* EnableVisualAdditions and EnableBugfixes (switches, seen only through their members); WarSongsOnly, LeaderWarThemeAtWar, FixMusicKeptSound (music, nobody listens); AirRebaseFlight and
    ExperimentBriefMovement (only while something moves); FixPillageAtOnce (only when something is pillaged); FixSmoothWheel (the way the wheel zooms); ModelStore, ModelCaptureStaging, RenderFrameJobs, BakedTileCameraRadius (memory and speed, the
    picture must stay the same); RoadClearance and FixFieldsOverRoads (no such road in any view of the two saves); FixMinimapUnexplored (no difference on this minimap; its sets are void too).

**ServerLandmarks: 10 pixels between live and fresh** `[L]`, 2026-12-22. 10 of the box's 962 pixels differ, single ones on the edges of the resource's crystals. The option's own effect shows live and fresh alike, outside the box:
at 0 the crystals at the edge of the fog stand over the fog, at 1 they lie under it. The starts of three runs (this one, run2, the first run1) fall into two groups in this box: 8 starts 0 to 3 pixels from F0, 3 starts 9 or 10
pixels from F0 and 0 to 1 from each other. The second group holds both FC starts (landmarks 0) and the first run1's FV (landmarks 1), so the pattern does come without the option `[L]`; whether the option makes it likelier is open
(at that time 2 of 2 against 1 of 9) `[I]`.

*Decided by two further starts with landmarks 0* (run `rest2b`, 2026-12-22 14:43 to 14:57, same installer, c5h-551-a) `[L]`: FC2 lies 3 pixels from run1's F0, FC3 2; against run1's live pictures 0.0031 and 0.0021, both inside
the limit. By the rule fixed before them (PASS.txt, amendment 15) the FAIL is a difference between starts. Whether the option shifts the odds of the two groups is **not decided**:
there are too few starts. All starts on S5670LIVE, pixels from run1's F0 in the box `resource`:

| run | landmarks 1 | landmarks 0 |
| --- | --- | --- |
| first run1 (8582a4f6, c5h-551-a) | F0 2, F0b 2, FF 1, **FV 9** | **FC 10** |
| run1 (c5h-551-b) | F0 0 (the reference), F0b 2, FF 1, FV 3 | |
| run2 and its parts (c5h-551-a) | F0 3, F0 2, F0b 2, FT 3, FN 3, FR 3 | **FC 10**, FC2 3, FC3 2 |

So 1 of 14 starts at 1 and 2 of 4 at 0 are in the second group.

*The crystal at the edge of the fog* (`crystal5674.py`: clear green pixels in a second box, rule and box fixed before the pictures): FC2 62 to 64 and FC3 61 to 64 (over the fog); in FC2's game, by the mouse, option to 1: 0, 0, 0
(under the fog), back to 0: 63, 63, 63. So the click changes the picture, both ways, at once. The five fresh starts of `rest2a` with landmarks 1 say
"under" (3 to 16), so every condition of amendment 15 is met: PASS (picture).

**run2, first part, 2026-12-22 11:47 to 12:26 EST: same installer, copy c5h-551-a (C:), S5670LIVE** `[L]`. Stopped at 12:22 because the owner played, put back by hash.

- Done: FC and F0, batch T (9 options) and batch N (7, with a save and a load after each way) there and back, batch R (5) there with one turn. All 90 verdicts pass, no loud line that is not allowed. The way back leaves the
  state of all options equal to the first start, for T and for N.
- WindowTitlePrefix by the window itself: "[VP64] Sid Meier's Civilization V (DX11)" became "T5674Sid Meier's ..." within a second, and back (the title keeper's log lines). DeferAIDiplomacy = 1 was applied with the next turn.
- Open: every fresh start of T, N and R, R's way back, the turn digests, the two further FC starts (run `rest2`, PASS.txt amendment 17). Until then T, N and R have no result.
- No tooltip in any picture: the mouse goes over a plot not yet seen (amendment 14).
- **A turn on S5670LIVE does not end by keys**: its city has nothing to build (`ENDTURN_BLOCKING_PRODUCTION`), Enter does nothing, and the game does not see a posted SHIFT+ENTER as such. `tools/harness/turns.py end` does it.

**The rest of run2, run `rest2a`, 2026-12-22 14:58 to 15:28 EST, same installer, c5h-551-a, S5670LIVE** `[L]`: the fresh starts of T, N and R, and R whole. **The Tiny save is complete with it: 57 options, 0 FAIL.**

| batch | result |
| --- | --- |
| T | WindowTitlePrefix PASS (measured): the window's own title changes live within a second, back, and stands so after a fresh start; the other 8 IN FORCE ONLY |
| N | 7 IN FORCE ONLY; ServerFarmFields and FixUnknownWonderBase show no change of picture in three boxes (0.0007 at most, no farm and no unknown wonder in view) |
| R (second try of 5) | all 5 there and back, live equal to fresh in the state of all options; DeferAIDiplomacy applied with the next turn, both ways |

- The state of all options is equal in both first starts, in every way back, and live against fresh.
- Turn digests over three turns: F0b and FT (all 9 options of T at v1) are the same byte for byte, and the first turns of batch R's game agree with both. Weak evidence: the hashes of players, plots and the random numbers
  do not change at all over these turns, only cities and units do. 5670's headless identity stays the stronger proof.
- LOUD: only allowed lines. All pictures looked at, none void.
- RenderFrameJobs on c5h-551-a (this build): 10352 and 9709 ms, after 9702 ms in run2. So three redraws of this build on this copy take about 10 s against 2.3 to 3.3 s on c5h-551-b: not the build; copy or disk `[I]` (for 5933).
- All 57 options: 3 PASS (MaxFrameRate, WindowTitlePrefix measured, ServerLandmarks by picture), 54 IN FORCE ONLY, 0 FAIL. run3 judges on the late save what can be seen there.

**run3a, the late save S5674LATE (Egypt, turn 400, huge map), 2026-12-22 15:39 to 16:30 EST: same installer 6888f0ff, c5h-551-a, VP 5.5.1 with EUI** `[L]`. Batch X, 12 options, there and back by mouse,
a second start (G0b) and a fresh start with the new values (GX). No crash, no box. The save loads on VP 5.5.1; the state of all options is equal to the fresh start's, and to the first start's after the way back.

| result | options |
| --- | --- |
| PASS (picture) | VisibleAreaOutline: the line at the upper left of `ships`, 0.0000 live against fresh and back against G0, 0.0734 with it against without. Its box was drawn after the live picture had been seen (PASS.txt, amendment 23) |
| IN FORCE ONLY | EnableVisualAdditions, RoadConnectionAnyOwner, PerimeterGarrisons, AirInterceptPatrol (the last three: their boxes are too noisy between starts) |
| FAIL, for a LOUD line | RoadLayout, RoadJunction, RoadJitter, RoadConnectionLook, RailConnectionLook, WonderPlacement |
| FAIL, by a wrong box | ShipsMoored: 0.0227, limit 0.0010. The moored ship is the same to the pixel live and fresh; a house of the city behind the banner differs. WonderPlacement misses in `wonder_west` too: soldiers of PerimeterGarrisons stand in it |

- **The LOUD line "models: the ... pass's store drew N instance(s) the drawn tap should have held at a still camera" (ticket 0789) is one or two frames, not old models left standing** `[L]`. Its totals count every such
  frame: 1 or 2 from one switch to the next in either direction, all "absent", none "cut tap", and they stand still in between. It also comes with nothing switched: 5 such frames in G0b and 6 in GX, at the load and beside
  jumps of the camera. Live against fresh with the new roads: 0.0063 and 0.0154 (rails at Thebes), 0.0227 and 0.0079 (at the border), against 0.28 to 0.40 between old and new; after the way back 0.0000.
  These are readings, no verdict (next point). One box, `rail_east`, has 0.1240: by eye
  the tracks are the same and the bushes beside them stand elsewhere, as at every start. Ticket 5976 makes the line quiet at a wanted redraw.
- **The stock road layout, the houses of a city and the silos of a farm are drawn anew at each start**, as trees and ruins are: 0.17 to 0.50 of a box with roads differs between two starts, 0.20 to 0.32 of one with houses.
  With RoadLayout = 2 two starts agree to about 0.02. No comparison between two starts may use such a box with the stock layout.
- A redraw takes 12.6 to 15.3 s on this save and copy.

**run3b, the same save, build and copy, 2026-12-22 16:39 to 17:38 EST** `[L]`. Batches Y and U there and back, G0b, fresh starts GY and GU. Every click, file, revision and applied line passes; no LOUD line at a switch.
12 of the 59 minutes were waits for other work (a RULE A at the desk; a priority window of `quietlock`, which holds a launch without a word in the driver's log: `python -I perf/quietlock/quietlock.py check` names it).

- IN FORCE ONLY: FixAirBases, FixUnitPlacement, ServerLandmarks (its picture pass is from the Tiny save), TerrainFactor2Grid: live equals fresh, the way back equals the start, the change itself is not seen in the boxes.
- FAIL by the box: ServerCities, `wonder_west` 0.0166 (limit 0.0153); 13 of the 14 pixels are the corner of a city house. ServerUnits, `guns` 0.0121 (limit 0.0095), 16 of 18 pixels a few crewmen at the edge; `cargo` after the
  way back 0.0059 (limit 0.0054), gulls and smoke.
- The shell's own mask (`unit_filter: latched word` in `shell_composite.log`) says who draws: 0x17 at the start, 0x13 without landmarks, 0x11 without cities too, 0x6 without units; live and fresh have the same word (0x11, 0x6),
  and after the way back it is 0x17 again.

**run3c, the same, 2026-12-22 17:42 to 18:45 EST** `[L]`. Batch Q (the second look at two options of run3a), Z (with a save and a load after the switch and one more load after the way back), W; fresh starts G0b, GQ, GZ, GW.

- ShipsMoored, second look: PASS (picture), 0.0000 live against fresh and after the way back. WonderPlacement, second look: pictures equal (0.0019 and 0.0000), the LOUD line of 5976 at both switches, so FAIL for the line alone.
- **ServerFarmFields: FAIL by the rule, 0.3561 and 0.3949 live against fresh; there and back 0.0000.** At 0 the EXE draws its own fields, and gives them new random patterns at every load (05 `city-renderer.md`), so two
  starts can never be alike. The change is seen and the way back gives the first picture to the pixel: the switch works. The rule did not fit this option.
- **AircraftDamageSmoke: FAIL, a fault of the product** `[L]` log, `[C]` code. The server says "the smoke is drawn from the next load", but a load inside the running game does not open the smoke's particle scene. The units'
  database and its trigger stream are opened once per server process (`srv_units_scene.cpp` `openTriggers`, called from `openAnim`; "generation 1" in the log, also after two loads). `units: extras particles (4989): on` came in
  the fresh start (18:31:04) and never in the live session after its load (18:00:59); nothing says so. So the smoke comes only after the game has been ended and started again. The extracts: `server/evidence/5674/smoke-live-load.txt`.
  No picture of smoke exists from either start: the damaged bomber is parked, and parked aircraft never smoke (05 `extras-units.md` 4989.2).
- FixUnknownWonderBase, the other option that "acts from the next load", **does** act after an in-game load, both ways, in two sessions on the Tiny save (2026-12-21 19:09 and 19:13, 2026-12-22 12:07 and 12:11): "a live change,
  from this load on", and with 1 "load-time pass requested". No unknown wonder was there, so no picture.
- No fight was made in any of the three arms, by a fault of the test step: the right click for the melee fell on the column of notices at the right edge (x 1851 of 1914), and a bomber strikes by its strike command, not by a
  right click. The next acceptance needs both mended: the camera on the target first, and the strike command (key B) followed by a left click. The server's lines are right: "fight options in force from the next fight: quick
  combat V2, air fight cap 2 s, hitless city strike holds (stock)".

**run3d, the same, 2026-12-22 18:47 to 19:18 EST** `[L]`: batch D, the second look at ServerCities and ServerUnits with boxes free of houses, crew, gulls and smoke. Every click, file, revision and applied line passes, no LOUD line at a switch. ServerUnits:
PASS (picture): `destroyer` 0.0000 live against fresh, 0.0003 after the way back, the change seen; `ship` and `gun` inside their limits. ServerCities: IN FORCE ONLY: 0.0019 and 0.0000 live against fresh, 0.0000 after the way
back, the change not seen in the wonders. The shell's mask agrees: 0x17, 0x15 without cities, 0x4 without units too; live and fresh 0x4; 0x17 after the way back. By the MC-B's word this was the last second look.

**A game that starts from the disk F: can look hung for 18 minutes (K34 again)** `[L]`, 2026-12-22. FC was started at 11:08:06; its window did not answer until about 11:17, no box, almost no processor time. The game's own
logs: `Unit_System::Startup` 197 s, `Particle_System` 71 s, `LandmarkSystem` 66 s, first `SetActiveDLCandMods` 90 s, the second 845 s; in the game at 11:32:25. From the movie window to the patch's start:

| start on c5h-551-b (F:) | 09:55 | 10:49 | 10:55 | 11:01 | 11:08 |
| --- | --- | --- | --- | --- | --- |
| seconds | 52 | 95 | 107 | 125 | 1102 |

On c5h-551-a (C:) the same took 46 to 56 s in the same hours. Another worker cleared trees of many small files on F: from 11:08:04 until before 11:28:30: that fits the 18 minutes in time, not the doubling before it. It does not explain them alone: at 11:38,
with no game on F:, the remaining 21,904 files were removed in under a minute, while the 20 minutes beside the game's start removed only a part of the trees. Two things are possible, neither is proven: the game's many small reads and
the many small deletes held each other up, or F: was in its slow state at that time `[I]`. After it had
stopped, one minute of F: (11:31:49 to 11:32:44): 0.3 to 0.8 ms a request, but 136 to 209 ms at 9 to 13 reads a second for 15 s. So F: falls into this state without that work as well; who asked for those reads is not known. F: is a solid-state drive on USB, healthy, 97 % full (65.6 GB free
of 2 TB), no disk or USB events in 6 h (the MC's look, 2026-12-22); the MC reads the slow phases as the drive's own cleaning up after mass deletes `[I]`. About 2 min of the
845 s are the freeze by our own dump (11:18 to 11:20). The dump shows the main thread closing a file of the game database; it was taken after the longest stage.

**Redraws of the world: 2.3 to 3.3 s here, against 10.8 to 15.4 s in the first run1 (for ticket 5933)** `[L]`. All 20 of this run (18 of the nine options, 2 of RenderFrameJobs). Stages for FixPillageAtOnce and FixFieldsOverRoads:

| | first run1 (8582a4f6 of 95b0cba89, c5h-551-a, C:) | this run (6888f0ff of 22af921ca, c5h-551-b, F:) |
| --- | --- | --- |
| install's index | 1444, 1255 ms | 314, 264 ms |
| index with the mods | 1628, 1763 ms | 321, 323 ms |
| baker's set-up | 2920, 3322 ms | 646, 635 ms |
| water module | 3205, 3201 ms | 753, 697 ms |

Build, copy and disk all differ between these two. run2 (2026-12-22 12:13, this same build on c5h-551-a, C:) gives one more: RenderFrameJobs = 1 re-applied in 9702 ms; index 1170 ms, with the mods 1317 ms, baker's
set-up 2257 ms, water module 2442 ms; another worker's compile may have run beside it. So the build is not the cause; copy or disk is `[I]`, from one redraw. On the late save (c5h-551-a) a redraw took 12.6 to 15.3 s.

### 8.2 The table of all 57 options (2026-12-22, test installer 6888f0ff of 22af921ca, VP 5.5.1 with EUI)

Every option was switched there and back by mouse in the running game. In each case the file, the revision and the applied line came within 1 s, and the state of all options was equal live and in a fresh start with the same file
(one difference by design: EnableBugfixes' members FixUnknownWonderBase and FixWallBuffers act from the next load).
IN FORCE ONLY means exactly that and no more: no picture and no measurement shows the option's effect.

| result | options |
| --- | --- |
| PASS (measured), 2 | MaxFrameRate, WindowTitlePrefix |
| PASS (picture), 2 | ServerLandmarks (Tiny save), VisibleAreaOutline (its box was drawn after the live picture had been seen, amendment 23) |
| FAIL (the box held other things: a city house); second look: PASS (picture), 1 | ShipsMoored |
| FAIL (the boxes held other things: crew, gulls, smoke); second look: PASS (picture), 1 | ServerUnits (seen at the destroyer; also by the shell's mask) |
| FAIL (the box held other things: a city house); second look: IN FORCE ONLY, 1 | ServerCities (live equals fresh, the change is not seen in the picture; the shell's mask shows it) |
| FAIL for a LOUD line alone, 5 | RoadLayout, RoadJunction, RoadJitter, RoadConnectionLook, RailConnectionLook: ticket 0789's line for one or two frames at the switch. Ticket 5976 (merged 2026-12-22, 361906585) makes it plain there; this build is older, so not shown again |
| FAIL (the same LOUD line; and the box held garrisons); second look: FAIL for the line alone, pictures equal, 1 | WonderPlacement (5976 as above) |
| FAIL by a rule that did not fit, 1 | ServerFarmFields: 0.36 and 0.39 live against fresh, because the EXE's own fields are random at every load; **there and back 0.0000**, the switch itself works |
| FAIL, a fault of the product, 1 | AircraftDamageSmoke: switched on live it comes only after a restart of the game, not "from the next load" as the server says. Ticket 5980 |
| IN FORCE ONLY, 42 | EnableVisualAdditions, RoadClearance, RoadConnectionAnyOwner, PerimeterGarrisons, AirInterceptPatrol, AirRebaseFlight, QuickCombatAnimations, AirAnimationMaxSeconds, ExperimentBriefMovement, WarSongsOnly, LeaderWarThemeAtWar, FixUnitPlacement, FixAirBases, FixMinimapUnexplored, FixPillageAtOnce, FixFieldsOverRoads, FixHitlessCityStrike, FixSmoothWheel, ModelStore, ModelCaptureStaging, RenderFrameJobs, TerrainFactor2Grid, BakedTileCameraRadius, FixMusicKeptSound, EnableBugfixes, ServerMinimap, ServerArc, ServerPath, ServerCombat, AiUpdateTickMs, AiSkipVisualDrain, AiDrainUnordered, GameEventsOneCrossing, PlotYieldsOneCrossing, HiddenEmbarks, EnableGameplayChanges, DeferAIDiplomacy, FixUnknownWonderBase, FreeTerrainReserve, PackTerrain, LeaderScenesKept, FixWallBuffers |

**Not proven:** any effect of the options that are IN FORCE ONLY; that the smoke looks right; the three fight options in a fight; anything in multiplayer (ticket 5982); any other build. Sounds were not listened to.
How to run it again: 06 `runbook.md`, "Live options: the acceptance".

---

The first run1, on the older installer (kept as it was judged):

**run1, 2026-12-22 03:44 to 04:47 EST, the right game (S5670LIVE, Tiny, turn 0), test installer 8582a4f6 of 95b0cba89, c5h-551-a, VP 5.5.1 with EUI** `[L]`. The current
result for the batches V, F and C (41 options); no crash, no box, no lost server; My Games identical outside the run's outputs.

| group of options | result by PASS.txt |
| --- | --- |
| ServerMinimap | PASS (picture) |
| MaxFrameRate 20 | PASS (measured): 20.00 frames a second live over 11.2 s and 20.00 from a fresh start over 11.3 s (limit 20.5, within 5 %); another worker's build ran beside |
| the road options RoadLayout, RoadJunction, RoadJitter, RoadClearance, RoadConnectionLook, RailConnectionLook; FixPillageAtOnce, FixFieldsOverRoads, BakedTileCameraRadius | FAIL, for one loud line only: "the server's mask is STOPPED", once at each of 20 redraws. Every click, file, revision and applied line came, every state equals the fresh start's. The mask is back after 9 to 25 ms. A ruling is asked for: by design at a redraw, or a fault |
| RenderFrameJobs | FAIL in the record, the driver's: it typed 0 into the field for 1 to 8, the menu refuses that. Batch R of run2 judges it |
| the other 29, LeaderWarThemeAtWar and FixMusicKeptSound among them | IN FORCE ONLY: mouse there and back and the state agree; no picture verdict |

- **Pictures judge nothing but the minimap in this run.** The mouse rested on open ground: EUI's tooltip and city-limits ring came between picture 1 and 2 of each of the 11
  sets. A reading with picture 1 alone, no verdict: TerrainFactor2Grid live against fresh 0.0074, back against first 0.0000, limit 0.0119. The units' boxes differ by
  0.05 to 0.19 (limits 0.002 and 0.010) for FixUnitPlacement and ServerUnits; side by side it is the same men at the same places in another moment of their idle movement.
- **Each start has its own trees and ruins**: two starts of one save differ in 0.15 to 0.35 of such a box, within one start 0.000. No live against fresh comparison
  may use such a box.
- **The file cases after 5912: all pass.** A hand edit is in force 1.7 to 1.8 s later (second look). A bad value, a UTF-16 file and an empty file keep the values, one loud line
  each. A cut file or a short number that stands for 0.4 s does nothing; one that stands for 5 s counts as finished: the three options without a line go to their defaults and
  come back. A click in the menu while the file is empty writes nothing, and the menu says why in red.
- **LOUD lines of the whole run**: 36 pairs "unit readiness lost / back" (allowed), 20 "mask is STOPPED", 5 of the file cases (asked for), 34 and 32 "held_skip ... no-field" after the two
  loads from within the game, 2 "fog-no-pair fog-install" at every start. The last two kinds are not in PASS.txt's list of allowed lines. (Corrected the same day: a "queue guard
  active" line was counted here too. It is not of this run: it stands in the copy's old `Logs/VP64/vpproxy.log` of 2026-12-20 14:20, a start with the patch off, which the collect step copies.)
- **What the three lines mean** `[C]`: "mask is STOPPED" (`shell/composite/fow_models.cpp:1586`) comes whenever the server lets go of the fog's device objects, in a wanted redraw as on
  a lost device, with the same reason text on the server's side (`srv_fow_scene.cpp:694`); if no mask ever comes back, no further line says so. "held_skip" (`shell_composite.cpp:3935`, ticket 0691)
  is one line for each frame shown without the server's world; a hold of over 30 s has its own line ("HOLD is STUCK") and ends the game, a hold of 1 to 29 s in the middle of play has only this one.
- **One second of a resource drawn over the cloud** (N1-N1-1, new game, 04:38:3x): the crystals of a dye plot at the edge of sight stand in full over the cloud; right in the next picture
  4.5 s later and in every other set. The picture is frame 585; the composite began to drop the game's own landmark draws at frame 587 (unit_filter word 0x11 at 04:38:26.29, 0x15 at
  04:38:30.65, 0x17 at 04:38:31.09), so it shows the game's own copy, up to 16 s after the load screen was dismissed `[L]` for the times, `[I]` for the cause. 0.1b9h3 has the same steps
  4.6 and 4.4 s after the units (03:12:43.16, 03:19:51.11), but no picture of `band` was taken before them.

**Read this first about the older runs. SLOT 1 (2026-12-21, 18:20 to 19:26) ran on the wrong game.** The driver started a new random Tiny game (Polynesia, turn 0, no city)
instead of loading S5670LIVE; found at 19:53 in SLOT 2. Test copy 03ce8e67 (main 6d054138b, DLL 0AED11EA) on c5h-551-a, VP 5.5.1.
- *Stands:* the clicks, the hand edit, the broken and cut files, the save and load by mouse, the log readings (all for that random game).
- *Void:* every picture and every "value in force" as the live side of a comparison with a fresh start. No such comparison has been made.
- *Wrong and withdrawn:* that S5670LIVE has no road, city or farm. That was the random game; S5670LIVE opens with the city of Tenochtitlan.
- SLOT 2 (19:41 to 20:00) was stopped because the owner was playing; its six fresh starts were not made.

**The clicks of SLOT 1** `[L]`: 55 options there and back by mouse. 50 answered both ways, file, revision and applied line as designed. The other five:

| option | SLOT 1 | what is known since |
| --- | --- | --- |
| FixHitlessCityStrike | on: refused, "the new file cannot be swapped in (error 5 ...)"; off: went the wrong way | the driver had the file open to watch it; opening it so gives the same error 5 offline. The page put the box back and named the reason. The driver then clicked a box that had never changed. Repeat to come |
| RenderFrameJobs | not switched | driver: typed 0 into the field, which takes 1 to 8; 0 is a choice of its own. Repeat to come |
| EnableGameplayChanges | file and revision, no applied line | it has no line of its own while its one member is off (rule amended) |
| DeferAIDiplomacy | file and revision, no applied line | by design it waits for the next turn; seen applied after one in the same session |
| ServerCombat | off to on: **FAIL**, no reaction of any kind | unexplained. 3 of 3 clicks later in the session and 20 of 20 in SLOT 2 answered (page, file, revision, menu). A row moving under the mouse was the guess; not seen in two tries |

**Files** `[L]` (the build before ticket 5912; since 5912 a file counts after two equal looks, 3.7, and run1 repeats these cases with four new ones: PASS.txt,
amendment 8): a hand edit is taken live both ways; an unusable value and a UTF-16 file are reported with the values in force kept. A file cut in the
middle of a line and left so for 3 s is read as valid: 5 options without a line went to their defaults and came back with the whole file, one loud
line for the cut one. That is what the code says, and a weakness (a ticket is asked for): "a broken file keeps the values" does not hold for a cut file.

**LOUD lines** (SLOT 1's whole log; the check after each click ended too early and caught one). By PASS.txt they count against 0 LOUD until ruled on:
- 34 pairs "the unit readiness was lost / is back" (4.3 calls them the designed path).
- 18 "fow_models: the server's mask is STOPPED" (`shell/composite/fow_models.cpp`, set by `FowMaskPublisher::stop`), one at the end of each redraw of
  the world: the renderer's device objects are made again and the fog mask goes with them. Back after 11 to 18 ms, once 48 ms.
- 67 "held_skip ... no-field", 34 and 33 frames (1.7 s) after the two loads from within the game: the new ground arrives only after 30 more shown
  frames, so the composite does not wait (ticket 0691). SLOT 2, one more load, 32 frames, 2.6 s: seven dumps between the hold's start and just after its
  end all show the game's load screen over the whole picture. The player sees nothing missing.

**A change that redraws the world stops the game for 11 to 19 s** `[L]` (18 changes in SLOT 1, 15.2 and 15.7 s in SLOT 2; the road options, FixFieldsOverRoads,
FixPillageAtOnce, BakedTileCameraRadius and others), against 2.0 to 3.1 s in SLOT 5670-R on 2026-12-17. The same four stages take the time:

| stage | 5670-R, 18:15 (F:) | SLOT 2, 19:53 (C:) | factor |
| --- | --- | --- | --- |
| install's file index, shaders | 124 ms | 1508 ms | 12 |
| file index with the mods, decals (part of the next) | 150 ms | 1855 ms | 12 |
| baker's set-up | 304 ms | 3623 ms | 12 |
| water module | 700 ms | 4989 ms | 7 |
| fog modules | 694 ms | about 3900 ms | 6 |

The file indexes grow most, which points to the disk or the virus scanner `[I]`. Not shown: the copies are on different disks and the builds differ; in SLOT 2 the
machine was at about 79 %, a game of the owner's used about 6 cores and the scanner almost 2. SLOT 1's own start was slow in the same stages.

**Repeat on a nearly idle machine (run1, 2026-12-22, for ticket 5933): still 11 to 15 s, so load, disk and scanner are not the cause** `[L]`. FixFieldsOverRoads there and back at 11 and
12 % processor load: 11.4 and 11.8 s in the server. Stages: install's index 1444 and 1255 ms, index with the mods 1628 and 1763, set-up in all 2920 and 3322, water 3205 and 3201,
fog and cloud 3067 and 3191. Over one change the server made 1139 reads (241 MB) and 201808 other file calls; the disks gave 2.4 and 0.8 MB, so the reads came from memory; the
scanner used 1.2 and 0.7 s of processor. The driver listed the same folder (13320 files) in 0.23 s. About 15 calls a file, the same number both times: the indexes are built again at
each change `[I]`. (The calls: Windows' own count for the server process, `psutil` io_counters().other_count, before the click and after the applied line; it
counts opens, closes, folder listings and attribute questions together and does not tell which.) The other 18 redraws of the run: 10.8 to 15.4 s to the applied line. Still open: why 5670-R took 2 to 3 s (build or copy).

**The dark curved band on the ground (tickets 5674, 5934): not in the released build, and no river.** `band` on 0.1b9h3 (installer cadfd684), c5h-551-a, VP 5.5.1,
2026-12-22 03:10 to 03:23, no option switched, no timing `[L]`:
- Four picture sets, no band in any: N1 (new Tiny game made with SLOT 1's map seed 141447461), N2 (saved and loaded within the game), K1 (SLOT 1's own saved
  game at a start), K2 (loaded once more). N1 is the map and start place of SLOT 1 (Polynesia, turn 0).
- The game's own answer is the same all four times: 25 visible plots, no river edge on any (W, NW, NE), no route, lakes at (23, 9) and (22, 13); only
  (25, 9), at the right edge of the view, touches a river, and the picture has it there. So SLOT 1's first picture lacked no river; a band there would be a wrong one.
- What it was `[I]`, the code `[C]`: every SLOT 1 picture with the band (LN, LN0) also has yield icons on the plots and a plot's tooltip, none of the nine others
  looked at has them. EUI's `PlotHelpManager.lua` (lines 628-650) draws the ring of the city limits ("CityLimits") and asks for the yields around the plot under the
  mouse while a selected unit could found a city there. The load click had left the mouse on the map; since cea8dabd7 the driver moves it away before each picture.
  **Proven by run1** `[L]` (2026-12-22, test build of 95b0cba89): N1, N2, K1 and K2 show no band there either and the same plots; K2-hover, the same game with the mouse put on the
  plot at (0.57, 0.756), has the band, the yield icons and the tooltip. The band is EUI's ring, not a fault of ours.
- Was: "It looks like a river bed [I], so the first picture may be the wrong one" (2026-12-21).
- The same run on the released build: 32 and 34 "held_skip ... no-field" lines (1.5 and 1.6 s) after its two loads from within the game, and 2 "fog-no-pair
  fog-install" at each start. So the no-field lines above are not new in the test build. No other LOUD line of these two games.

- A number outside the range typed into the field (MaxFrameRate = 2200, limit 1000) and Set by mouse (first try, 18:0x): the menu says in red "Not changed:
  type a whole number from 1 to 1000." under the field and in the option's row, and the value in force stays 0; no line in 45 s.
