# Upstream fixes made only in Vox Populi's mod Lua: #13463, #13467, #13539 (queue ticket 0462, 2026-11-17)

Tracker `tracker/issues/0462-upstream-mod-lua-fixes.md`. Source of the three: `upstream-fix-batch-2.md` section 2
(one-off 9075), which marked them "not applicable (mod files)" because the DLL pin batches cannot carry them. This file
answers, for each: what it fixes, whether the Lua it changes runs on our product path, whether Vox Populi 5.4.8 (our
pinned VP) has it, and how a player gets it. Reading only; no game was run. Marks: [C] confirmed by source or file,
[L] verified live, [I] inferred.

## 1. Result

| Upstream | Fixes | On our product path | In VP 5.4.8 | Recommendation |
|---|---|---|---|---|
| #13463 (475bd4997, merged 2026-11-09) | crash when loading a game from inside a game: UI callbacks registered while another context's Lua runs are released after that context is gone | **yes**, the same as on the stock route: the files are the EXE's UI Lua, which the product leaves in the EXE | **no** | **a known-issue line in the beta notes** (text in section 3.3), removed when the pinned VP has the fix; the fix itself reaches players with VP's next release |
| #13467 (14d16fa3d, merged 2026-11-10) | Lua queries left on their first row keep statements open on the game database; a mod-change rebuild then fails half built | **yes**; already handled by ticket 0184 | **no** | **nothing new**: 0184's known-issue line (`../06-tooling-and-workflows/installer-notes.md` section 8a) already covers it; remove it when the pinned VP has the fix |
| #13539 (aa7a29b38, merged 2026-11-10) | `Events.ClearHexHighlights` on maps wider than 181 plots writes past the EXE's plot highlight grid (crash) | **yes**, the same as on the stock route, but only on a map wider than 181 plots, which no standard map size reaches | **no** | **nothing for players** (waiting for VP's next release); for the project: keep test and stress maps at most 181 plots wide (section 4.4) |

None of the three can be carried by the DLL pin: all are in mod files (`.lua`) that Vox Populi's own installer puts in
place. The patch does not ship Vox Populi's files (MC decision on ticket 0184, 2026-11-14; the installer's shipping list,
`../06-tooling-and-workflows/installer-notes.md` section 3, D171), so a player gets each fix only from VP's next release.

**Changed 2026-11-21 (the owner, D225; ticket 0638):** the patch may ship these three fixes if the override is clean. The
recommendation column above is history from 2026-11-17. Section 7 has the delivery scope: which files, which copy each
install form loads, how to deliver them, what happens when VP is updated, and the verdict. Until 0638's part 2 has
merged, the patch still ships no VP file and the known-issue lines stay.

**Added 2026-11-29 (ticket 0917):** VP 5.5 has these three fixes itself; the same installer route now carries one
change of the patch's own making for 5.5, EUI's unit panel sort (section 9), behind one switch, pending the owner's
decision to ship it.

**Added 2026-12-01 (ticket 5113, D358):** a fourth upstream change by the same route, a speed fix from an OPEN pull
request: #13750 (Alpakinator), AssignStartingPlots.lua's `IsModActive` answers kept per map, taken at its pinned head
commit `cda254e9` for both VP 5.5 and VP 5.4.8 (section 11).

**Added 2026-12-02 (ticket 5116, D358, MC #26832):** a fifth, a map-generation fix from an OPEN pull request: #13748
(Alpakinator), `MapmakerUtilities.lua`'s `IsTropical` reads the rainfall map option by name instead of option 2 (the
temperature on most scripts). Taken at its author's commit `7aa88b73`, not at the pull request's head `d589ef9c6`, whose
two later upstream commits drop the nil guards and break map generation on the four VP map scripts without custom
options (Amazon and Europe [L]; Great Plains and China by the same code [I]); the head is pinned so the build refuses when the pull request moves.
New games only: saves are not affected (section 12).

**Added 2026-12-02 (ticket 5131, D358, MC #27564):** another (after 5120's #13755 and #13756, section 13, and 5124's
#13723 and #13706, section 14), vaderkos's #13759 (six speed changes in the two
map-generation files, same maps), combined with #13750 and #13748 in one version per file: #13750 is now taken at its
upstream merge commit `96d5e4743` (merged 2026-12-02; was the open head `cda254e9`), and #13759's two commits of
`MapmakerUtilities.lua` are made on top of #13748's fix, now at that pull request's moved head `21cb1c0`, by a new
opt-in 3-way merge rule (section 15). Same maps plot by plot [L].

**Added 2026-12-02 (ticket 5149, D358):** vaderkos's #13760, the Communitas map script's (`Communitu_79a.lua`) path
search with a binary heap instead of a scan of every plot per step, one commit at its pinned head `7c07a9a27`, the plain
rule (the file is 5.4.8's and 5.5's own); same results over 32 seeded cases, offline (section 16).

## 2. Method [C]

- Pull requests read on 2026-11-17 with `gh pr view` and `gh pr diff` (LoneGazebo/Community-Patch-DLL).
- Whether VP 5.4.8 has them: GitHub's compare of `Release-5.4.8` (commit 7307aefdf, 2026-10-16) against each merge
  commit gives `ahead` with `behind_by = 0` (475bd4997: 43 ahead, 14d16fa3d: 90, aa7a29b38: 79), so none of the three
  is in 5.4.8. 5.4.8 is still VP's latest release (`gh release list`, 2026-11-17). The 5.4.8 source tarball's Lua
  files (Release-5.4.8, scratch copy outside the repository, not committed, D83) carry every line the three pull
  requests change, in the form before the fix (lines named below).
- The installed copies: a VP 5.4.8 install read only (CP modinfo version 151, EUI from `UI_bc1`, VP's EUI
  compatibility files): the same pre-fix lines [C, file read 2026-11-17].
- Product path: the knowledge base's description of what runs where (sections 3.2, 4.2 and 5).

## 3. #13463: crash when loading a game from inside a game

### 3.1 What it fixes [C, the pull request; mechanism I from its text]

A UI Lua callback (a `LuaEvents`/`Events` handler or a control callback) belongs to the Lua context whose Lua was
running when it was registered. When context A's code runs while context B's Lua is on the stack (B raised a
`LuaEvents` that A listens to), what A registers there belongs to B. When a game is loaded from inside a game, the
contexts are torn down; a callback released after its owning context is gone calls `luaL_unref` on a freed
`lua_State`, and the EXE crashes. Three places do this in 5.4.8:

| File (5.4.8) | Line | What registers in a foreign context | The fix |
|---|---|---|---|
| `(1) Community Patch/LUA/DiploCorner.lua` | 84 | `LuaEvents.RequestRefreshAdditionalInformationDropdownEntries.Add(RefreshAdditionalInformationEntries)`: the refresh builds the dropdown's callbacks on the Lua of whichever context requested it (CP's EventOverview, EspionageOverview, LeagueOverview and ReligionOverview request it) | the event only sets a flag; DiploCorner refreshes in its own `ContextPtr:SetUpdate` |
| `(3a) VP - EUI Compatibility Files/LUA/DiploCorner.lua` | 81 | the same | the same; EUI's diplo corner buttons are built from that refresh |
| `(3a) VP - EUI Compatibility Files/LUA/NotificationPanel.lua` | 1834, 1837 | requests the refresh at start-up (so EUI's buttons were built on NotificationPanel's Lua) | lays out again after the deferred refresh; `GameplayAlertMessage` handler added always and checks the alert button inside |
| `(4a) Squads for VP/UI/SquadNames.lua` | 130-131 | click callbacks on `/InGame/GameMenu/QuickSaveButton` and `SaveGameButton`, which the game menu destroys after Squads is gone | `ContextPtr:SetShutdown` clears them first |
| `(4a) Squads for VP/UI/Squads.lua` | 64, 75, 82 | `Events.SerialEventMouseOverHex` added and removed from `SetSquadsMode`, which can run from WorldView's events (so the handler belonged to WorldView) | added once at file load; the handler returns at once when no squad mode is on |

It is a use after free, so whether a given load crashes depends on what the freed memory holds [I]. Which UI the player
uses decides which file matters: with EUI the `(3a)` copies run; without EUI the `(1)` DiploCorner; Squads only with the
optional `(4a)` component. (On the EUI install read here, CP's `LUA/DiploCorner.lua` is not on disk although CP's modinfo
lists it; the `(3a)` copy is the one present [C, file read].)

### 3.2 On our product path [C for the split, I for the crash]

The product keeps all UI in the EXE (D80): every UI Lua context is the EXE's own, made, run and destroyed by the EXE
as on the stock route; the patch changes no UI Lua file and no context's life cycle. So the defect is on the product
path exactly as on the stock route. Nothing in the server is involved (the DLL's Lua state is not a UI context).

Our own Lua code in the EXE already follows the rule the fix introduces: the proxy's UI bridge registers its `Events`
handlers with `lua_cpcall` on the `InGame` context's own thread (`proxy-design.md` section 24.3), and a load from inside
the game re-installed it in the new `InGame` context with 0 stale calls [L, ticket 0178, 2026-11-14].

A crash that fits this defect was seen before this project began: a `luaL_unref` writing through a bad pointer during
UI teardown after an in-game load (`../sources/memory-notes/civ5-exe-message-queue-overflow.md`, the 12:44 crash; not
analysed then) [I that it is this defect].

### 3.3 Recommendation

The fix reaches players with VP's next release; the patch does not ship VP's files. Because loading a save from the
game menu is a common action and a beta tester would blame the new patch for the crash, add one known-issue line to
the beta notes, beside 0184's (text below); remove it once the pinned VP release contains 475bd4997.
For the project's own testing: a crash in UI teardown during an in-game load, on either route, is this stock defect
until shown otherwise; a human-input journey that loads from the game menu should expect it on VP 5.4.8 [I].

**Proposed known-issue line for #13463** (for the beta notes, beside section 8a; the MC decides; no internal ids, D95):

> With Vox Populi 5.4.8, loading a save from the game menu while a game is running can crash the game, with or
> without the 64-bit patch. Vox Populi has fixed this for its next release. Until then, quit to the main menu and load
> the save from there.

## 4. #13539: `Events.ClearHexHighlights` on maps wider than 181 plots

### 4.1 What it fixes [I from the pull request's text; the EXE side is not decompiled here]

The pull request: `Events.ClearHexHighlights` clears width x width plots of the EXE's plot highlight grid, which holds
32,768 plots; with a width above 181 (182 x 182 = 33,124) it writes past the grid. On a 200 x 100 map it zeroed a
water-wave setting and the game then divided by it. The fix replaces each call with `Events.ClearHexHighlightStyle(...)`
for the styles that call site draws, which writes only to plots holding that style. Tested upstream on 208 x 104.

The 5.4.8 call sites that are live (not commented out) [C, 5.4.8 tarball]:

| File (5.4.8) | Line | When it runs |
|---|---|---|
| `(1) Community Patch/Core Files/Overrides/MiniMapPanel.lua` | 357 | a modular map overlay is chosen |
| `(2) Vox Populi/Core Files/New Lua/GlobalArchaeologistDigSites.lua` | 15 | dig-site highlights cleared |
| `(2) Vox Populi/Core Files/New UI/OverlayAntiquities.lua` | 116 | the antiquities overlay cleared |
| `(2) Vox Populi/Core Files/Overrides/WorldView.lua` | 95 | waypoint path drawn from a waypoint to the mouse |
| `(3a) VP - EUI Compatibility Files/LUA/CityView.lua` | 2750 | leaving the city screen (EUI) |
| `UI_bc1/CityView/CityView.lua` | 2499 | leaving the city screen (EUI itself; the `(3a)` copy replaces it when VP's EUI files are installed) |
| `(4a) Squads for VP/UI/Squads.lua` | 69, 448, 460, 469 | squad modes and highlights |

The base game's own calls (`UI/InGame/InGame.lua`, `UI/InGame/WorldView/WorldView.lua` and their Expansion copies) are
replaced by CP's and VP's overrides, in which every call is commented out [C, file read]. EUI's
`CityBannerManager.lua` has a local function of the same name, not the event.

### 4.2 On our product path [C for the split, I for the write]

The EXE keeps its Overlay system and the highlight handling in the product's configuration: under D33 the Overlay
system still runs and renders every highlight style (`../05-graphics-composition/overlay-system.md` section 1, P1-P2
[C + L]); the `SerialEventHexHighlight` handler and its per-plot table are the EXE's
(`../02-exe-internals/disable-systems-and-masks.md`, bug 0127 [C]). So `Events.ClearHexHighlights` does on the product
path what it does on the stock route [I], and the defect is the same on both.

### 4.3 Whether a player reaches it [C, L from 9073]

- No standard map size is wider than 128 plots; only a map script option or a custom map gets past 181.
- The stock EXE loads maps up to about 20,000 plots whatever their shape: 198 x 101 (19,998 plots) loads
  (`../02-exe-internals/allocations-and-memory-map.md` section 6.1 [L, 9073]). So a width of 182-198 is reachable
  without any EXE change when the height keeps the map under about 20,000 plots, and #13539's defect then fires at the
  first call above (for example, leaving the city screen with EUI) [I: 9073 only loaded the 198 x 101 save, it did not
  play it]. The pull request's own 200 x 100 case agrees.
- Whether the product's client loads the same maps is not measured (section 6.1 says so); the client is the same EXE.

### 4.4 Recommendation

Nothing for players: such maps are rare, the behaviour is VP 5.4.8's on both routes, and VP's next release carries the
fix. For the project: test and stress maps stay at most 181 plots wide while the pinned VP is 5.4.8. The acceptance
stress map of D157/D160 (180 x 112 Tectonic) is 180 wide, under the limit (180 x 180 = 32,400) [C arithmetic]; a
future larger stress map must not be wider than 181 or it measures this defect instead of memory.

## 5. #13467: database statements left open (already handled)

What it fixes and how it behaves on both routes is ticket 0184's finding: `proxy-design.md` section 23.7 [C, L] and
`upstream-drafts/cpk-query-step-to-end.md`. In short: CP's `CPK.Misc.CustomModOptionEnabled.lua` line 26
`return query(name)() ~= nil` (and `CPK.Util.Color.lua` line 134, both present in 5.4.8 [C]) leave one statement per
front-end context on its first row; a mod-change rebuild then cannot change the schema and the database is left half
built. On the product path the server fails and D125's popup and report appear (exit 3) [L, 0184]. The project's fork
branch `fix-cpk-query-step-to-end` holds upstream's commit for tests; the patch does not ship it. The beta notes' known
issue is `../06-tooling-and-workflows/installer-notes.md` section 8a. Nothing new is needed.

## 6. Not verified

- No game was run: neither crash was reproduced on either route for this ticket.
- The EXE-side mechanism of #13539 (grid size, the width x width loop) is the pull request's description, not our
  decompile.
- Whether the product's client loads maps of 182-198 plots wide (section 4.3).

## 7. Shipping the three fixes with the patch: the scope (ticket 0638 part 1, D225, 2026-11-21)

Reading and offline checks only; no game was run and nothing was built. Sources: the project's clone of upstream
(`Community-Patch-DLL`, remote `upstream` = LoneGazebo), read with `git show`, `git log`, `git merge-base` and
`git ls-remote` only; the 5.4.8 modpack's manifest `F:\c5-64bit-work\2600\modpack548\VP_MODPACK.manifest.tsv`
(installer-notes 14.1) and the mods548 instance's manifests `F:\c5-instances\c5h-d\{user,install}.manifest.tsv` (hash
lists, read only). The scratch scripts that made the tables are in `C:\c5-64bit-work\0638\` (not committed). Nothing of
Vox Populi's or the game's files is in this repository (D83).

### 7.1 The installed bytes are the tag's blob with CRLF line ends [C]

VP's `.gitattributes` at `Release-5.4.8` says `*.lua eol=crlf`. VP's installer packs a ModBuddy `Build\` folder made
from a checkout, so an installed `.lua` file is the git blob with every LF turned into CRLF (none of the 18 blobs below
holds a CR). Checked by SHA-256: every fixed file present in the 5.4.8 modpack (14 under `Mods\`, plus the two `UI\`
copies) and in the mods548 instance (the (3a) and (4a) files and `UI_bc1\CityView\CityView.lua`) has exactly the
CRLF form's hash. The `md5` that each `.modinfo` lists for these files is the CRLF form's MD5 too (22 of 22 entries
match). So **a hash table for the installer is computed on the CRLF form**, and the fixed files are placed in the CRLF
form as VP's next installer would place them. (Installer-notes 14.1 says the instance's files are "the tag's byte for
byte": true for `git archive`, which applies `.gitattributes`; not for `git show`'s raw blob.)

### 7.2 The files [C]

18 file changes in 17 files (`Squads.lua` has two fixes). Hashes are of the installed CRLF form, first 16 hex digits
(the part 2 generator writes the full values). "5.4.8 = parent": the file at the fix's parent commit is 5.4.8's, so the
file at the fix commit is 5.4.8 plus that fix and nothing else. "master = fixed": upstream `master` (c434d45da,
2026-11-20) still has the fixed bytes. Release-5.4.8 is still VP's latest release (`git ls-remote --tags upstream`,
2026-11-21 02:40 EST: no `Release-5.4.9`, `5.5*` or `6*`); none of the three commits is an ancestor of the tag.

| File (5.4.8 path) | 5.4.8 installed | Size B | Fix | Fixed | 5.4.8 = parent | master = fixed |
|---|---|---|---|---|---|---|
| `(1) Community Patch/LUA/DiploCorner.lua` | `6148a1a07594af37` | 24,547 | 475bd4997 | `3009940320c1d15f` | yes | no |
| `(3a) VP - EUI Compatibility Files/LUA/DiploCorner.lua` | `4ad27e0410188305` | 24,373 | 475bd4997 | `ba15367676782edd` | yes | no |
| `(3a) VP - EUI Compatibility Files/LUA/NotificationPanel.lua` | `45a075af1158862a` | 79,752 | 475bd4997 | `90e4a03742fdae1e` | yes | no |
| `(4a) Squads for VP/UI/SquadNames.lua` | `e912091955d364df` | 5,636 | 475bd4997 | `f306aa8d763d7aba` | yes | yes |
| `(4a) Squads for VP/UI/Squads.lua` | `8f7727e55b3da57e` | 35,927 | 475bd4997, then aa7a29b38 | `1e0c4fb80cecf64a` | yes (both in a row) | yes |
| `(1) Community Patch/Core Files/Overrides/Includes/InfoTooltipInclude.lua` | `f06b1d81e1f0bb5e` | 242,695 | 14d16fa3d | `042a5bec622926f1` | **no** | no |
| `(1) Community Patch/Core Files/VPUI/VPUI_core.lua` | `67c2d18fed645699` | 6,642 | 14d16fa3d | `5df82c2803e94b29` | yes | yes |
| `(1) Community Patch/Kit/Misc/CPK.Misc.CustomModOptionEnabled.lua` | `4b01919bdb3e5e88` | 1,046 | 14d16fa3d | `2fab11447eba3fd9` | yes | yes |
| `(1) Community Patch/Kit/Util/CPK.Util.Color.lua` | `609dc54ef199e04a` | 3,195 | 14d16fa3d | `9f1a91b3f2ad1305` | yes | yes |
| `(2) Vox Populi/Core Files/Overrides/AssignStartingPlots.lua` | `1dde66859d35a909` | 421,175 | 14d16fa3d | `97a1775668e704b0` | yes | yes |
| `(2) Vox Populi/Core Files/Overrides/PlotMouseoverInclude.lua` | `861d0e15dd3b8218` | 13,730 | 14d16fa3d | `8a9fb0e51f1c2f35` | yes | yes |
| `(3a) VP - EUI Compatibility Files/LUA/PopulateUniques.lua` | `ca51df45795786c3` | 9,253 | 14d16fa3d | `1f194603245c1e37` | yes | yes |
| `(1) Community Patch/Core Files/Overrides/MiniMapPanel.lua` | `09707d3cb34e041e` | 27,643 | aa7a29b38 | `b99c9084f8ba322e` | yes | yes |
| `(2) Vox Populi/Core Files/New Lua/GlobalArchaeologistDigSites.lua` | `e907ac0e47137cfe` | 2,457 | aa7a29b38 | `c5f47f7166540183` | yes | yes |
| `(2) Vox Populi/Core Files/New UI/OverlayAntiquities.lua` | `afc589cdf66075c8` | 4,842 | aa7a29b38 | `a2b1b84e02108eaa` | yes | yes |
| `(2) Vox Populi/Core Files/Overrides/WorldView.lua` | `50f79d0f54445499` | 49,675 | aa7a29b38 | `156324afb56e6580` | yes | no |
| `(3a) VP - EUI Compatibility Files/LUA/CityView.lua` | `29a8668f72619e07` | 116,395 | aa7a29b38 | `43631ae39b2fb48c` | yes | no |
| `UI_bc1/CityView/CityView.lua` (game folder `Assets\DLC\UI_bc1`) | `b53da4b9cce6a19c` | 108,330 | aa7a29b38 | `825ceebc5cd5f571` | yes | yes |

The one exception: `InfoTooltipInclude.lua` was changed between the tag and the fix by 87e3d4ab0 (Full Recon Rework,
one tooltip line reading `kUnitInfo.XPFromExploration` and `TXT_KEY_PRODUCTION_UNIT_XP_FROM_EXPLORATION`, which 5.4.8's
database does not have [I that it lacks them]). Upstream's file at 14d16fa3d therefore carries an unrelated gameplay
change. The fix's own hunk (lines 4-17, eight `GameInfo.Defines{...}()` reads turned into a loop) does not overlap that
line, so a backport would apply, but its bytes would exist in no upstream commit. Upstream's commit text says that
none of the include-time statements in this file was ever seen to block a rebuild: the fix there is a precaution.

Each fix uses only the EXE's UI API (`ContextPtr:SetUpdate`, `SetShutdown`, `LookUpControl`, `ClearCallback`,
`Events.ClearHexHighlightStyle`) and plain Lua; none needs a DLL change, so the fixed files work with VP 5.4.8's DLL
and with the patch's x64 DLL alike [C: the diffs read with `git show -U0`].

### 7.3 Which copy the game loads, by install form [C for what is on disk; I for the VFS order]

What VP 5.4.8's installer puts on disk (`VPSetupData.iss`, section 1 of installer-notes): (1) and (2) are installed
**without** their `LUA\` folders for the EUI components and with them for the no-EUI ones; (3a) and `UI_bc1` only for
EUI; (4a) Squads for every VP component (activated only if the player turns it on); Community Patch only = (1) with
`LUA\`, no (2)/(3a)/(4a). The 43-civ components install what their twins install plus (3b), which holds none of these
files. The modpack form (installer-notes 14.1) copies each activated mod to `<pack>\Mods\<mod>\` and, in addition, copies
`MiniMapPanel.lua` and `CityView.lua` of an activated mod into `<pack>\UI\` (byte copies: same hash, checked on the
5.4.8 modpack).

| File | Mods form, EUI | Mods form, no EUI | Modpack form | Notes |
|---|---|---|---|---|
| (1) `LUA/DiploCorner.lua` | not on disk | loaded | loaded if made from a no-EUI install | |
| (3a) `DiploCorner.lua`, `NotificationPanel.lua` | loaded | not on disk | loaded if EUI | (3a)'s mod files override `UI_bc1`'s and the base game's |
| (4a) `SquadNames.lua`, `Squads.lua` | loaded when (4a) is on | the same | only if (4a) was on when the pack was made | |
| (1) `InfoTooltipInclude`, `VPUI_core`, CPK `CustomModOptionEnabled`, CPK `Color` | loaded | loaded | loaded | the two CPK files are the ones that cause K6 (ticket 0184) |
| (2) `AssignStartingPlots`, `PlotMouseoverInclude`, `GlobalArchaeologistDigSites`, `OverlayAntiquities`, `WorldView` | loaded | loaded | loaded | (2)'s `AssignStartingPlots` and `WorldView` win over (1)'s same-named files, which the fixes do not change |
| (3a) `PopulateUniques.lua` | loaded (front end) | not on disk | loaded if EUI | |
| (1) `MiniMapPanel.lua` | loaded | loaded | `Mods\` copy and `UI\MiniMapPanel.lua` | both modpack copies have 5.4.8's hash |
| (3a) `CityView.lua` | loaded | not on disk | `Mods\` copy and `UI\CityView.lua` if EUI | a no-EUI pack's `UI\CityView.lua` is (1)'s, which no fix changes |
| `UI_bc1/CityView/CityView.lua` | **not loaded** while (3a) is on | not on disk | not loaded (the pack's `UI\CityView.lua` is (3a)'s) | EUI's own file; runs only with EUI present and (3a) off, a set-up the patch does not serve |

The installed hashes of the (1) `LUA\` copy were not seen on disk (no no-EUI instance exists here); they are the tag's
CRLF form [I, from 7.1].

### 7.4 Ways to deliver them

1. **Replace VP's own copies in place** (the recommendation). For each row of a per-release table: a file that holds
   exactly 5.4.8's installed hash is backed up by SHA-256 into the install record's backup folder and replaced by
   upstream's fixed file (temporary name, hash check, rename, as for the DLL); a file that already holds the fixed hash
   is left and logged ("already fixed"); a file with any other hash is left and named on the finished page and in the
   log ("changed by another mod or by hand: not replaced"); a missing file is skipped (component not installed). In the
   modpack form both copies of `MiniMapPanel.lua` and `CityView.lua` are handled. Removal restores each from its
   backup by hash. Cost: one table, a generator, a build step, one new step kind in `install.iss`, tests (part 2 of
   0638, 6-8 h as estimated). Payload: 16 files, about 0.6 MB (without `InfoTooltipInclude` and `UI_bc1`).
2. **Files of the patch's own that take precedence through the game's file system.** Not clean. In the mods form a
   mod's imported file beats a DLC package's, so only another mod could override VP's files; it would have to be
   activated by the player, its precedence over VP's own imports of the same name depends on the mod load order, which
   the patch does not control [I], and an activated mod is written into every save's mod list, so saves made with the
   patch would ask for that mod after the patch is removed and on other players' machines [I, from how Civ V records
   activated mods]. In the modpack form a DLC package with priority above the pack's 300 would work by priority, but
   the mods form has no such way. Two mechanisms for two forms, both untested, against one that the installer already
   does for the DLL.
3. **None** (the known-issue lines). D223 says a known fix goes in before players get a build, so this is the fallback
   only if part 2 fails.

### 7.5 When the player updates Vox Populi, or already has a newer one [C for VP's installer; I for the timing]

- **A newer VP already installed:** the patch's installer refuses it before anything is changed (the DLL's hash is not
  one of the pack's `x86_dlls`, installer-notes 4.3), so no Lua file is touched. A later patch release for a VP
  release that contains the fixes gets no rows: the generator writes a row only when the fix commit is **not** an
  ancestor of the release tag (`git merge-base --is-ancestor`), and the table is keyed by VP release.
- **VP updated over an installed patch:** VP's installer deletes the whole `(1)`, `(2)`, `(3a)`, `(4a)`, `(5)` folders,
  `UI_bc1` and `VPUI`, then copies its own (`[InstallDelete]`, section 1 of installer-notes). Every replaced file is
  then VP's new file and the proxy is gone.
- **The danger found here:** 12 of the 18 fixed files are byte-identical on upstream `master` (table above), so VP's
  next release will very likely place the very bytes the patch placed. Today's removal treats a record as live when any
  `replaced` file still holds what the install placed (`P64RecordLive`, `install.iss` line 933), and restores such a
  file from its backup. Recorded as ordinary `replaced` lines, the Lua files would make a record live after a VP
  update and the removal would **put 5.4.8's buggy files over the newer VP's**: a downgrade. So part 2 needs a step
  kind of its own (`vpfix`) that `P64RecordLive` ignores, and a `vpfix` line is restored only when the record is live
  by its own DLL lines (the proxy still in place over the recorded VP DLL) and the file holds exactly what was placed.
  A stale record restores no Lua file and only deletes its backups. Tests must include this case.
- **VP 5.4.8 reinstalled (repair) over the patch:** the files are 5.4.8's again, the record is stale by its DLL lines,
  nothing is restored; installing the patch again replaces them again.
- **A modpack made after the patch was installed** copies the fixed files (and, already today, the patch's files in
  `(1)`) from `MODS`; that is an existing property of the modpack maker, not new here.

### 7.6 Other mods and packs that replace the same files [I]

The in-place way changes only VP's own copies. A mod that overrides one of these files through the file system (its
own `DiploCorner.lua`, `CityView.lua`, `WorldView.lua`, `InfoTooltipInclude.lua`, `AssignStartingPlots.lua`, ...) wins
as it did before, with or without the patch: the player runs that mod's file, without the fix, as on VP 5.4.8 alone.
A mod or a hand edit that wrote over VP's file on disk leaves a hash that is not 5.4.8's, and the installer leaves it
and says so. A mod that `include`s one of these files gets the same functions (no fix removes or renames one). The
Steam Workshop and other mod sites were not surveyed.

### 7.7 Licence [C]

VP's files are GPL-3.0 (`License.rtf` at the tag: the Community Patch Project's EULA preamble, then GPL version 3), as
this repository (D22). The notice (`tools/installer/notices.py`) today says "no file of Vox Populi" is included; part
2 changes that sentence and adds a section naming each replaced file, its origin
(LoneGazebo/Community-Patch-DLL, the Community Patch Project), the commit and the upstream pull request. The files are
taken at build time from the clone (`git show <commit>:<path>`, CRLF, hash-checked against the table), like the
third-party texts, not committed.

### 7.8 Verdict: CLEAN, by way 1, with two files left out [C for the bytes; I for the VFS order and the md5 point]

- **Ship 16 files** (17 file changes): every one byte-identical to upstream's file at the named fix commit (`Squads.lua`
  at aa7a29b38, which holds both of its fixes), each of which is 5.4.8 plus that fix only.
- **Leave out `InfoTooltipInclude.lua`** (its upstream file carries the unrelated Recon Rework line; its part of #13467
  is a precaution by upstream's own account) and **`UI_bc1/CityView/CityView.lua`** (not loaded in any VP set-up that
  has (3a) on; it lives in the game folder in the mods form, where the installer writes nothing today). Both are
  choices for the MC; a hunk-only backport of `InfoTooltipInclude.lua` is possible but its bytes are in no upstream
  commit.
- **Must hold in part 2:** the `vpfix` step kind (7.5), replacement only on 5.4.8's exact hash, both modpack copies,
  the newer-VP downgrade case tested, the notice and `docs/INSTALL.md` changed.
- **Risk to settle live in part 2:** each `.modinfo` lists an MD5 of each file, which the replaced files no longer
  match. Hand-edited VP files are common and load [I]; whether the game checks these MD5s anywhere (the mods browser,
  multiplayer) is not verified. Part 2's live checks show whether the replaced files load. **Settled 2026-11-21 [L],
  section 8.4:** the game neither refuses nor warns; the mods are listed enabled and the game plays (single player;
  multiplayer not tried).

## 8. As built (ticket 0638 part 2, MC #9044, 2026-11-21)

MC rulings (#9044): `InfoTooltipInclude.lua` and `UI_bc1/CityView/CityView.lua` left out ("upstream's bytes or
nothing"); way 1 with a step kind of its own; conditions (a)-(j). Branch `task-0638-vp-lua-crash-fixes`.

### 8.1 The pieces [C]

| Piece | What it does |
|---|---|
| `tools/installer/vp_lua_fixes.py` | generator (read only on a Community-Patch-DLL clone): for one release tag, `dll` rows (the tag's 22- and 43-civ DLL SHA-256), `file` rows (mod folder, path, SHA-256 installed = CRLF form, SHA-256 fixed, size, commits, pull requests, modpack UI copy name) and `left` rows with the reason. A file is a `file` row only when the release's file is exactly the file at the first fix's parent and each later fix of it follows directly ("upstream's bytes or nothing"), else `left`; `UI_bc1` is in its `LEFT_OUT` list (MC ruling). `--check` compares with the committed table |
| `tools/installer/vp_lua_fixes.tsv` | the committed table for Release-5.4.8: 16 `file` rows, 2 `left` rows (InfoTooltipInclude by the rule, UI_bc1 by the list), DLLs `262aee88...` (22) and `01451bd7...` (43). Hashes only |
| `build_installer.py` | when the table has a release whose DLL a variant accepts: `payload/vpfix/` (shared by both variants; the variant folders and the D162 art-check are unchanged) with upstream's files taken from the clone (`--vp-clone`, default the project's clone) by `git show <last commit>:<path>`, LF to CRLF, each checked against the table (and the release's own file against its installed hash); `vpfix.tsv` for the installer; `payload.iss` gets `P64HasVpFix`, `P64VpFixCount`, `P64VpFixPRs` and the DLL list; `build-record.json` gets `vp_fixes`. `--vp-fix-table` for test builds only. A build for a VP release without rows is as before |
| `install.iss`, install | `P64PlaceVpFixes` (step 2b, right after the proxy's `replaced` line): nothing when `P64VpFixDir` is empty (the box off) or the VP DLL found is not one of `vpfix.tsv`'s `dll` rows (MC (d)); per row: absent = not installed; exactly VP's hash (in the modpack form also the pack's `UI\<name>` copy) = backed up by SHA-256 and replaced, journaled as `vpfix` (H1 VP's = the backup's name, H2 the fixed); exactly the fixed hash = left ("already fixed"); anything else, or the two modpack copies not both VP's = left and named (MC (b), (c)). The summary and every left file are appended as `#` lines to `vpproxy.ini`, which every error report copies whole (`proxy_rt.cpp` `in.copies`), so a report says which VP files the patch replaced (MC (b), D118) |
| `install.iss`, removal | `vpfix` lines are not counted by `P64RecordLive`; a `vpfix` file is put back only while `P64DllLive` (the proxy still holds the recorded place of VP's DLL) and it still holds exactly H2, else it is left and named; a stale record (VP reinstalled) restores no Lua file. The removal checks the backups it will need before anything changes |
| `patch64.iss` | the checks page shows, when the fixes apply, one box "Put in Vox Populi's own fixes for three crashes (recommended)", ticked, with a line saying what it replaces and that removal puts them back (MC (a), D27); `/VPFIXES=0` unticks it in a silent run; the ready page and the finished page say what was (or was not) done; the fixes' folder is extracted only when used and checked by SHA-256 |
| `notices.py` | with fixes: "no file of Vox Populi other than the fixed Lua files named below" and a section listing each file, its upstream commit and pull request, GPL-3.0 (MC (e)) |
| `docs/INSTALL.md` | section 2a (what, which files, both cases of the box); the two known-issue lines replaced by one line for players who untick the box |

### 8.2 Hermetic tests [L, 2026-11-21, through `quietlock.py run`]

- `tools/installer/tests/test_install_removal.py` 37/37 OK (behaviour without fixes unchanged).
- `tools/installer/tests/test_vpfix.py` 20/20 OK: install and removal by hash, foreign hash left and named, already
  fixed, unknown DLL touches nothing, box off, newer VP refused before anything, **VP updated over the patch then the
  removal does not downgrade**, a live record with a changed DLL does not either, a changed file left, damaged backup
  refuses the removal, update over an installed patch, update with the box off, a fault at every step (27 points, each
  rolled back), no-EUI with Squads, modpack both copies, a modpack copy that differs or is missing (neither replaced),
  a no-EUI pack.
- `tools/installer/tests/negative_control.py`: 12 of 12 mutations caught, 5 of them new (no `P64DllLive` check, `vpfix`
  counted as live, no original-hash check, not both copies, no DLL-table check). **Found:** the old mutation
  `no-backup-hash-check` had not run since ticket 0574 added a second line with its text (the script counts that as a
  miss); its text is now the replaced-file check's own line (8 spaces) and it is caught again.
- `tools/installer/tests/test_vpfix_build.py` 8/8 OK: the committed table's rows, the generator's rules on a synthetic
  upstream clone (a file with a later unrelated change becomes `left`, `--check`), the build's staging and its refusals
  (a clone that does not match the table, no clone, `--vp-fix-table` without `--test-build`), a build without matching
  rows unchanged, and the built installer's silent runs with the real `install.iss` (box on: replaced and put back by
  hash; `/VPFIXES=0`: nothing touched, nothing extracted).
- `tools/harness/tests/test_installer.py` 51/51 OK and `test_safety_static.py` 55 passed (the existing installer and
  harness suites with the changed `patch64.iss`, `install_stub.iss` and `build_installer.py`).

### 8.3 The TEST installer of the live checks [C]

Built from a copy of the 0626 rehearsal take's work folders (state.json, pack, proxy bin and build summaries copied to
`C:/c5-64bit-work/0638/take0626/`; nothing written into 0626's folder): layouts **`x64-1b87dd18-pa4c1c84`** (std) and
**`x64-1b87dd18-m43-pf3a6693`** (m43), configuration i3, no stage-5 code (no ServerCombat). `--test-build --release-name
0638-vpfix-on-0626`, the real table and the project's clone: `VP64-Patch-0638-vpfix-on-0626-for-VP5.4.8-TEST.exe`,
SHA-256 `e0fcaa9d34921fe8cbd8a27a526773b6c6a85eb18d179cfaa7f45a4e533e43b8`, 17,684,720 B; `payload/vpfix` 16 files plus
`vpfix.tsv`. ISCC only, no link.

### 8.4 Live checks on test instances [L, 2026-11-21]

| Form | Instance (EXE build), time | Result |
|---|---|---|
| mods, no EUI (VP 5.4.8's FullNoEUI component laid for the test: `(3a)` and `UI_bc1` moved aside, the `(1)`/`(2)` `LUA\` folders written from the tag in the installed form; all undone by hash) | c5h-b (4390913), 03:21-03:45 | box on: **12 of 16 replaced, 4 not installed** (the (3a) files); mods activated in the MODS menu (Squads ticked); game on the 64-bit path; the diplomacy list, the espionage overview (one of the contexts that request the diplo corner's refresh) and the city screen worked; **K5: two loads of a save from the in-game menu, no crash**; removal restored all 12 by hash; verify ok |
| modpack (EUI) | c5h-mpk (4390913, stamp 0x546CD0A8), 10:55-11:04 | box on: **13 of 16 replaced, 3 not installed** ((1) LUA DiploCorner, the (4a) files), **both UI copies replaced** with their Mods copies (15 `vpfix` steps); `server attached`, `kRt_Boot ok`; an autosave loaded from the main menu, a city founded, the EUI city screen opened and left (the fixed `CityView.lua` of the pack's UI copy); no Lua error from a replaced file; removal restored all 15 by hash; verify ok |
| mods, EUI | c5h-new-a (26577625), 03:46-03:52 | box off: "not put in: the box was unticked" in the log and in `vpproxy.ini`, no VP file changed; game in play, exit to the main menu; cut by account B's weekly limit before the mod change; restored by hash at 10:51 |
| mods, EUI, **K6** | c5h-new-b (26577625), 11:36-11:56 | the same flow in both arms (0184's: the Tiny save `C5H-0167-TINY_0008` (a copy) loaded with CP+VP+EUI, Exit to Main Menu, MODS, untick EUI, NEXT, Back; the harness's front end then activates CP+VP+EUI again). **Box off** (VP 5.4.8's Lua): `Database.log` 68 `is locked` / `already in use` lines and `no such column: PrimaryVictoryPursuit`, the server's DLL stopped on a failed check in `CacheGameDatabaseData`, the proxy `FATAL ... exit code 3` (D125, no play), report `VP64\reports\20261121-114413` (copy: `C:/c5-64bit-work/0638/evidence/`); the popup closed on MC-B's word (11:45). **Box on** (15 of 16 replaced: Squads present, (1) `LUA\DiploCorner.lua` not installed): **0 lock lines, no missing column, no FATAL**; after the rebuilds the game was back at the main menu with the mods active (a new proxy run started for the reactivation) and stopped normally; removal restored all 15 by hash; verify ok |

**K6 is fixed by the shipped files on the 64-bit path** [L]: the same flow ends in NO PLAY without them and goes
through with them, on the same instance and build. **K5**: two loads from the in-game menu with the fixes (c5h-b), no
crash; no try without them, so the crash itself was **not reproduced on demand** (a use after free, 3.1).

Changed modinfo MD5s: no refusal and no warning in either form; the mods are listed enabled and the game plays with the
replaced files [L]. `Error loading VPUI_loader.lua` in `Lua.log` (three times per start) is in the logs of instances
without the patch's files too (c5h-a, c5h-c, c5h-new-a) [L]: not related. In the modpack run one `Runtime Error ...
(3a) VP - EUI Compatibility Files\LUA\UnitFlagManager.lua:531: attempt to compare number with nil` followed the
founding of a city: a file the patch does not touch [C]; not followed up here.

K7: no save wider than 181 plots exists on these EXEs: **not reproduced on demand** (MC-B 03:16 accepted that).

### 8.5 For a release take

A release take that builds the installer needs the project's Community-Patch-DLL clone with the three fix commits
(`--vp-clone`, default `~/Documents/GitHub/Community-Patch-DLL`); `build-record.json` names the files and commits under
`vp_fixes`. The installed-layout journeys (D162, `tools/release/stages/hi_journey.py`) then run with the fixes placed
(the box is ticked by default); their layout check reads the proxy, the x64 files, the fallback DLL and `vpproxy.ini`
by hash before and after the run, all unchanged by the fixes during a run [C: `installed_layout`], and the
installer's removal puts VP's files back. `provision.py verify` of an instance with the patch installed would list
the replaced VP files as changed, as it would the patch's own files; the journeys verify only after the removal.
Known-crash rows K5-K7 (`../06-tooling-and-workflows/known-crash-causes.md`) change from "NOT in" to "in, by the
installer, box ticked by default; with the box unticked as before" once this is merged (that file is not 0638's).

## 9. A change of the patch's own making by the same route: EUI's unit panel sort (ticket 0917, 2026-11-29)

Why: the unit panel's sort costs 31.5 ms a selection in the product against 4.7 in stock, because each of its ~5,400
game calls crosses to the server (`../08-performance/auto-cycle-pan-cost.md` 4.3, ticket 0904). VP 5.5 carries 0638's
three upstream fixes itself (475bd4997, 14d16fa3d and aa7a29b38 are ancestors of Release-5.5 `b0bce8c2f` [C: `git
merge-base --is-ancestor`]), so before 0917 a 5.5 installer had no vpfix rows, no box and no vpfix payload.
Owner's decision pending: shipping a VP UI file of the patch's own making is the owner's call before the merge
(ticket NOTE); MC ruling 2026-11-29 08:0x (thread #22430): built like 0638, restored on uninstall only, kept on
"Remove 64bit patch" (vp64helper's off verb restores no file, as for 0638's files). Measured (laptop, 6 launches an
arm, `../08-performance/auto-cycle-pan-cost.md` 8.2): -17.9 ms [-22.5, -13.4] on the auto pan's first frame in the
product, the same order in all 19 launches (0 of 4,761 comparator pairs differ).

### 9.1 The change [C]

`tools/installer/vp_own_fixes.py`, fix `unitpanel-sort`, for `Release-5.5:(3a) VP - EUI Compatibility
Files/LUA/UnitPanel.lua`: two exact text edits, each of whose old text must occur exactly once in the release's file
(`apply()` refuses otherwise):
- `sortUnitsByDistanceToSelectedUnit` (lines 1575-1584 at Release-5.5) becomes a comparator over a table
  `g_sortDistances` (unit ID -> plot distance, `false` for a unit that is gone), filled on first use by
  `unitDistanceToSelectedUnit` (one `GetUnitByID`, `GetX`, `GetY`, `Map.PlotDistance` per unit) from the head unit's plot
  `g_sortX`, `g_sortY`; with no head unit (`g_sortX` nil) it returns nil, as the release's did;
- the call in `UpdateDisplayNow` (line 2015) reads the head unit once (`UI_GetHeadSelectedUnit`), sets the plot and an
  empty table, sorts, and clears all three.
Every comparison returns what the release's returns in the same state (a `<` of the two distances, or nil), so any
deterministic sort gives the same order. Installed SHA-256 (CRLF): VP's `fbf8cab08e0a30c3...` (94,915 B; equal to the
file in the owner's own VP 5.5 install [C, read 2026-11-29]), fixed `806f7cb2b276d61e...` (95,761 B). It compiles under Lua
5.1 and uses 4 more top-level locals. The same edits apply unchanged to EUI's own `UI_bc1/UnitPanel/UnitPanel.lua`
(not loaded while (3a) is on; not shipped, as 0638's `UI_bc1` file). `UnitPanel.lua` is not one of the Modpack Maker's
`UI\` copies, so the modpack form has one copy.

### 9.2 The route [C]

| Piece | Change |
|---|---|
| `vp_lua_fixes.py` / `.tsv` | the table covers several releases (`RELEASES` = Release-5.4.8, Release-5.5; 5.4.8's 16 rows unchanged); for each own fix of a release a `file` row with commits `own:<fix id>` and pull requests `-`, hashes from the clone's release file and `apply()`; refuses an own fix of a file upstream's fixes also change. `read()` gives `own` (the fix id or None) and `prs` `[]` for such a row |
| `build_installer.py` | stages the own fix's file as the clone's release file with `apply()` made, CRLF, checked against the row's hashes like the upstream ones; `vpfix.tsv`'s pull requests column says `own`; the installer's words (checks page report, box caption and text, ready page, finished page) are generated into `payload.iss` (`P64VpFixReport`, `...Caption`, `...Text`, `...MemoOn1-3`, `...MemoOff`, `...Finished`; 0638's words unchanged when only upstream fixes are in); `build-record.json` `vp_own_fixes` (the switch as built) and `own` per file |
| **the switch** | `vp_own_fixes.SHIPPED` (True as built): False leaves every own fix out of every build; `build_installer.py --no-own-vp-fixes` for one build. With it off, a 5.5 build is exactly as before 0917 (no row, `P64HasVpFix 0`, no vpfix payload) [L: test_vp55 `test_switch_off_leaves_the_own_fix_out`] |
| `install.iss` | unchanged placement and removal (0638's `vpfix` step: exact VP hash only, backed up by SHA-256, restored by the removal while the record is live by its DLL lines, a stale record restores nothing); the `own` column is not a pull request: the summary says "replaced by the changed versions" and the vpproxy.ini line "the patch's own Lua changes to Vox Populi: ..." |
| `notices.py` | a section for own changes: the file, "Vox Populi 5.5's file (Release-5.5) changed by this patch", what the change does, GPL-3.0, the change in this patch's source |

The 5.5 checks page then says: "The patch's own change to Vox Populi's interface can be put in place: up to 1 Lua file
of Vox Populi 5.5 (the unit panel's list of units sorted the same way with far fewer game calls; the box below)."
`/VPFIXES=0` unticks the box in a silent run, as for 0638.

### 9.3 Tests [L, 2026-11-29, workstation, through `quietlock.py run`]

- `tools/installer/tests/test_vp_own_fixes.py` (plain python, lupa's Lua 5.1, MC 0146): 7/7. The release's comparator
  (the edits' old text) and the fixed one with its call site (the new text, `SortChildren` as a stand-in that records
  the comparator on every ordered pair, then sorts) give the same value on every ordered pair over 60 random scenes
  (0-70 units, many equal distances, a ribbon entry whose unit is gone, no head unit) and the same order; the fixed
  sort makes at most one `GetUnitByID` per entry, one `PlotDistance` per unit and one head read; for 68 units the
  release's insertion-sort pass costs more than 9 game calls a comparison and the fixed one at most 275 calls; the
  state is cleared after the sort. Negative control in the suite: 4 mutations (`<=`, `false` for a gone unit, state
  not cleared, the head read from the first entry) all caught. The real Release-5.5 file from the clone: the table's
  hashes and size, a Lua 5.1 compile, and the file is the release's except for the edits.
- `test_vpfix.py` `VpOwnFix` (5): laid and put back by hash, a different hash left and named (vpproxy.ini line),
  absent file "not installed", own and upstream rows together, VP updated over the patch then the removal leaves VP's
  new file. `test_vpfix_build.py`: the committed table's rows for both releases. `test_vp55.py`: a 5.5 build stages
  the own fix from the real clone (hash), the checks page names it, the switch off gives the old build.
- The full suites with the change, 2026-11-29 07:58-08:20, no skips: `test_vpfix.py` 25/25, `test_vpfix_build.py`
  8/8, `test_vp55.py` 11/11, `test_install_removal.py` 54/54, `tools/harness/tests/test_installer.py` +
  `test_safety_static.py` 122 passed, `negative_control.py` 12 of 12 mutations caught.

### 9.4 Not verified

- No installer with the row was built from a release take and laid on a game instance: the laptop series laid the
  fixed file by copy over the installer-laid 0.1b5h2 product (`perf/evidence/0917/job0917.py`), so the live checks
  are of the file, and the installer's handling of it is proved by the hermetic suites only. A release take with
  the switch on lays it through `install.iss`.
- The modpack form with this file (one copy, `UnitPanel.lua` is not one of the Modpack Maker's `UI\` names) [C: the
  Modpack Maker's list in 7.3], not run.
- What the EXE's `SortChildren` does with the comparator's answers (its algorithm) is not known; the proof of the same
  order is that every answer is equal [I that equal answers give the same order; true for any deterministic sort].


## 10. A second own change to the same file: the unit panel's actions in one call (ticket 0918, 2026-11-29; shipped by ticket 0981, 2026-11-30, 10.1)

`tools/installer/vp_own_fixes.py` `unitpanel-actions` (impl-0918): EUI's unit panel (`(3a) VP - EUI Compatibility
Files/LUA/UnitPanel.lua`, Release-5.5) tests its actions with `Game.CanHandleActions(plot, bTestVisible [, IDs])`, a Lua
function of the fork branch `x64-0918-canhandleactions` (and its i0 twin), when the DLL has it, and with the release's
one-call-an-action loop otherwise. Measured cost and the DLL change: `../08-performance/auto-cycle-pan-cost.md`
section 9. `[C]` facts of the route:
- (Corrected 2026-11-30, ticket 0981: shipped since; 10.1. Was: "The fix carries `'shipped': False` ... in no fix table
  row and no installer".) Until 0981 the fix carried `'shipped': False`, which `for_release` honours.
- The installer replaces a file by exactly one table row, and `unitpanel-sort` already had this file's row. Its three
  edits do not touch 0917's lines and apply to the release's file with or without them. 0981 made both fixes one row
  inside `vp_own_fixes.py` alone (10.1), so `vp_lua_fixes.py` and `build_installer.py` are unchanged.
- A player whose DLL lacks the function (VP's own 32-bit DLL with the patch removed, or any other) gets exactly the
  release's calls: the panel tests `Game.CanHandleActions` for nil first.
- Tests: `tools/installer/tests/test_vp_own_fixes_actions.py` (plain python, lupa; 6/6 2026-11-29): the release's whole
  `UpdateUnitActions` against the fixed one under Lua 5.1 on 120 random scenes (same buttons, order, enabled state,
  panel state), the batch's call counts, the old path without the function, a wrong batch caught, not shipped,
  compiles, the measured file's hash (release + sort + actions, CRLF, `d7a0f171...`).

### 10.1 Shipped in beta 6, one row with the sort (ticket 0981, D341, 2026-11-30) `[C: code and tests; L: hermetic tests]`

- `unitpanel-actions` is shipped (no `'shipped'` key). `vp_own_fixes.for_release(release)` now returns one fix a file:
  the shipped fixes of one path are joined by `joined()` into a fix whose id is the ids in `OWN_FIXES` order joined by
  `JOIN = '+'` (`unitpanel-sort+unitpanel-actions`), whose edits are each fix's edits in turn (the sort's first; each old
  text must still occur once after the earlier edits, `apply()` refuses otherwise), and whose `what` and `label` are the
  parts' joined by `; `. `by_id()` reads a joined id the same way, so `build_installer.py` (`_own_fix`, `fix_own`) and
  `vp_lua_fixes.py` (`own_row`) needed no change: the row's commits field is `own:unitpanel-sort+unitpanel-actions`.
- `vp_lua_fixes.tsv` regenerated (`python -I tools/installer/vp_lua_fixes.py --fork <Community-Patch-DLL clone> --out
  tools/installer/vp_lua_fixes.tsv`, then the same with `--check`: "up to date (17 files)"): the Release-5.5 row's fixed
  SHA-256 is **`d7a0f1715081425a94c8b52629e23544f969d8c0ce65587c1e40cd1a08ab908f`** (96,500 B installed, CRLF), the
  exact file 0918's laptop series measured as arm b; installed SHA-256 unchanged (`fbf8cab0...`, VP 5.5's file).
- The installer's words: one own row, so "The patch's own change to Vox Populi's interface" with the two labels joined
  by `; ` (`vpfix_texts` reads the joined `label`).
- The fallback where the DLL lacks the function (VP's own DLL with the patch off or removed: the file stays, 9.2's
  ruling) is the release's loop: `test_vp_own_fixes_actions.py` `test_joined_file_same_buttons_and_sort` runs the
  shipped file's `UpdateUnitActions` with and without `Game.CanHandleActions` on 30 scenes: the release's buttons in
  both, no `CanHandleAction` call with it, exactly the release's calls without it. The live check: 10.2.
- Tests 2026-11-30 (plain python, lupa): `test_vp_own_fixes.py` 7/7 (the row found by its part), `test_vp_own_fixes_actions.py`
  7/7 (the joined row: id, parts, edits, labels, its fixed hash; a join across files refused), `test_vpfix_build.py`
  8/8 and `test_vp55.py` 11/11 (their expected own id moved to the joined id, MC #24296), `test_vpfix.py` 25/25.
- The DLL side is in the pins since 0981: x64 `x64-vp55-defer-render-events` 126d6de1a, i0 `i0-vp55` 77812123a (0918's
  commit c41c088bd / 02447ba3a plus the two CvTeam reset fixes, save-determinism.md 2a)
  (`../06-tooling-and-workflows/release-builds.md` section 14).


## 11. A speed fix from an open pull request: #13750, `IsModActive` looked up once per map (ticket 5113, D358, 2026-12-01)

Upstream pull request #13750 (Alpakinator, opened 2026-12-02 01:29 UTC, open when taken): `AssignStartingPlots.lua`'s
`AdjustTiles` asks `ASP:IsModActive` for every plot, and each call walked `Modding.GetActivatedMods()` (and, in the
modpack form, stepped a `DB.CreateQuery` query). The answers are now kept in a file-level table `tModActive`, filled on
first use by the old body (now `local function FindMod`), and cleared in `ASP.Create()`. The PR's own figures (theirs,
not measured here): 17.7 s -> 4.1 s map generation (Continental Drift 140x88, mods form) and 49.8 s -> 4.4 s (180x90,
modpack), identical maps. D358 (the owner, 2026-12-01): a performance PR from a trusted collaborator is taken at once.

**Corrected 2026-12-02 (ticket 5131):** upstream merged #13750 as `96d5e4743` (= the later head `45fa9620`: the cache
is no longer cleared in `ASP.Create()`); the row now takes that commit, followed by #13759's commits, and `OPEN_PRS` no
longer pins #13750 (section 15.3). The text below describes the take of 2026-12-01 (`cda254e9`, fixed file `4d70567d...`).

### 11.1 The change as taken [C: `git show` of the PR head]

- Fetched read only into the project's clone: `git -C <clone> fetch upstream +refs/pull/13750/head:refs/remotes/upstream/pr/13750`
  -> `cda254e919b6353fb95823692ecbc6773fcd9697` (author Alpakinator, 2026-12-02 02:29 +0100, parent `a1a4522ef`), one
  file, `(2) Vox Populi/Core Files/Overrides/AssignStartingPlots.lua`, +20/-6.
- Read line by line: the old `IsModActive` body moves unchanged into `FindMod` (the mods-list walk, then the modpack
  fallback that steps the query to its end, #13467's change); the new `IsModActive` keeps the unsupported-name warning
  and returns the kept answer. Nothing else changes. Behaviour: the answer of a map generation's first call is reused
  for the rest of it; the activated mods and the database do not change during one map generation, so every answer
  is the one the old code gave [I, from what the function reads]; the maps are compared plot by plot in 11.3.
- The release files: Release-5.5's blob `7597c8eea` IS the PR parent's blob (no change to the file between the tag and
  `a1a4522ef`) [C]; Release-5.4.8's is `b2f640895`, and the only upstream change of the file between the two tags is
  #13467 (`14d16fa3d`) [C: `git log Release-5.4.8..Release-5.5 -- <file>`].

### 11.2 The route: one more FIXES row, pinned by hash [C: code; L: hermetic tests]

- `tools/installer/vp_lua_fixes.py`: `FIXES` gains `(cda254e9..., 13750, ...)`; `OPEN_PRS = {13750:
  ('refs/remotes/upstream/pr/13750', 'cda254e9...')}` (MC #26713: the head pinned by hash; the generator exits 2 and
  `build_installer.py` refuses (exit 4) while the clone lacks that ref or it points elsewhere: the pull request moved,
  and the table follows upstream with a new row); `CRASH_PRS`, `PR_WORDS` and `PR_AUTHORS` give the words.
- The generator's own rule ("upstream's bytes or nothing") gives, with no special case: **Release-5.5** one new `file`
  row (VP's `97a17756...` -> `4d70567de7a3ea7747f8008079a3e3c8d987bcee122b20f58211d65ae16ff5d4`, 421,801 B installed,
  commits `cda254e9`, PR 13750); **Release-5.4.8** the existing #13467 row of the same file becomes the chain
  `14d16fa3d,cda254e9` (PRs 13467,13750) ending at the same fixed file `4d70567d...`. The table has 18 `file` rows
  (was 17).
- The installer's words (`build_installer.vpfix_texts`, `vp_lua_fixes.fix_words`): 0638's words stay exactly as they
  were while only #13463/#13467/#13539 are in; with #13750: 5.4.8 "Vox Populi's own fixes for three crashes and slow map
  generation (pull requests #13463, #13467, #13539 and #13750)"; 5.5 "The patch's own change to Vox Populi's interface
  and Vox Populi's own fix for slow map generation (pull request #13750) can be put in place: up to 2 Lua files of Vox
  Populi 5.5 (...)", the box "Put in the patch's own change to Vox Populi's interface and Vox Populi's own fix for slow
  map generation (recommended)". `--no-own-vp-fixes` on 5.5 now keeps the #13750 row (box and payload with that file).
- The notice (`notices.vp_fixes_text`): "(pull request #13750 by Alpakinator)" on the file's line (D346), and "Pull
  request #13750 was not yet merged into Vox Populi when this patch was built; the file is taken at the commit named, as
  its author wrote it." No internal ids.
- A release take's clone needs the ref: run the fetch above before `build_installer.py` (runbook 1.x, "VP Lua fixes").
  When upstream merges the PR, the merge commit differs from `cda254e9` (a squash or a merge); the row stays valid
  (its bytes are pinned by hash) until a release table is regenerated against a new VP release, which then carries the
  change itself (no row).

Tests (2026-12-01, workstation, plain python / through `quietlock.py run`): `test_vpfix_build.py`: the committed table's
rows for both releases (the chain on 5.4.8, the one row on 5.5, both fixed hashes equal) and a new hermetic class
`OpenPullRequestTest` (6): the ref at the pinned head gives the rows; a missing ref and a moved ref each refused with no
table written; `build_installer.stage_vpfix` refuses a moved ref before anything is staged; the words; the notice names
the author and the open PR, and 0638's sentence is unchanged without #13750. `test_vp55.py`: the 5.5 build stages both
rows from the real clone, the checks page's words, the switch off keeps the upstream row, the update path from beta 4
places #13750 over VP 5.5's file and the removal gives back the 5.5 tree. Results: 11.4.

### 11.3 Live: the installer lays it and the maps are identical [L, 2026-12-01]

Instance `c5h-55-d` (VP 5.5 mods form with EUI and Squads, EXE build 26577625, workstation), MC-B's GO #26718, 21:16-21:42
EST. Driver `server/evidence/5113/drv_5113.sh`, series `series_5113.sh`, dump and compare `mapdump.py` (runbook 3.5e).
- **Installer:** a TEST installer of this branch on 0.1b6h1's std take (`F:/c5-64bit-work/5087/std/hot2`, read only;
  `VP64-Patch-5113-on-0.1b6h1-UNTESTED-for-VP5.5-TEST.exe`, SHA-256 `a512b699...`). Its checks page: "The patch's own change
  to Vox Populi's interface and Vox Populi's own fix for slow map generation (pull request #13750) can be put in place: up
  to 2 Lua files of Vox Populi 5.5 ..."; install log "placed ...\MODS\(2) Vox Populi\Core Files\Overrides\
  AssignStartingPlots.lua (4d70567d...)"; `vpproxy.ini` "# Vox Populi's own Lua fixes (pull requests 13750) and the
  patch's own Lua changes: 2 of 2 files replaced". Removal: "restored Vox Populi's own ...AssignStartingPlots.lua from
  its backup" (97a17756...) and UnitPanel.lua (fbf8cab0...); provision verify ok afterwards.
- **Same map with and without the change:** `config.ini` `MapRandSeed = SyncRandSeed = 13750` (restored by hash at the
  end); six new games, Huge, Continents, quick speed, Prince, mods cp+vp+eui, the front end's default players (8 majors,
  the size's city-states), arms interleaved B A B A B A (A = Release-5.5's file, B = the PR's, swapped by SHA-256
  between games). Each map read at turn 0 through the Lua channel, every plot (plot type, terrain, feature, resource and
  quantity, three river edges, area, continent art type, improvement, owner) and every player's start plot: **all six
  dumps identical, 10,240 of 10,240 plots and all start plots equal** (dump SHA-256 `4448f200240ed45c...` in every arm);
  0 Lua runtime errors and no "Unsupported mod" warning in any run's Lua.log. The fixed seeds are effective: two games
  of the same arm are equal too, which they would not be with random seeds.
- **Where the time goes, without a figure (D106: no timing from the workstation; MC-B #26718):** in arm A's Lua.log the
  map script's line "Map Generation - Fix Tile Graphics" (where `AdjustTiles` runs) is followed by a stretch of several
  seconds before the next line; in arm B that stretch is not among the gaps over 0.8 s. That is the cost the PR removes.
  The other long stretches ("Adding Features", "Placing Natural Wonders", "Choosing sites for City States") are the same
  in both arms. The speed itself rests on the PR's own figures (above); an own grade-A series would need a
  `tb.py --quiet` series on oldpc with a VP 5.5 game client (not run).

### 11.4 Hermetic test results [L, 2026-12-01 21:09-21:35, workstation, through `quietlock.py run`]

`test_vpfix_build.py` 14/14 (with `OpenPullRequestTest` 6), `test_vp55.py` 11/11 (with the real clone), `test_vpfix.py`
25/25, `test_install_removal.py` 65/65, `test_vp_own_fixes.py` 7/7 and `test_vp_own_fixes_actions.py` 7/7 (plain
`python`, not `-I`: lupa is in the user site), `tools/harness/tests/test_installer.py` + `test_safety_static.py` 122
passed, `negative_control.py` 12 of 12 mutations caught; no skips. Export check (`tools/export/check.py --rev HEAD
--since 33c3fcb44`): PASS, 0 new findings. `vp_lua_fixes.py --check` against the clone: up to date (18 files).

### 11.5 Not verified

- The modpack form with this file (the PR measured it; the file is not one of the Modpack Maker's `UI\` copies, so one
  copy as in the mods form) [I]; the 5.4.8 installer's chain row live (hermetic only; 5.4.8's DLL path is D355's
  installer, ticket 5097).
- Our own speed numbers (see 11.3).
- If upstream changes the PR, `OPEN_PRS` refuses the build until the row is updated; if upstream merges it, nothing
  changes for VP 5.5 / 5.4.8 builds; a later VP release carries it itself.

## 12. A map-generation fix from an open pull request: #13748, `IsTropical` reads the rainfall option by name (ticket 5116, D358, 2026-12-02)

Upstream pull request #13748 (Alpakinator, opened 2026-12-01 16:23 UTC, open when taken): `IsTropical(y)` in `(1)
Community Patch/Core Files/Overrides/Includes/MapmakerUtilities.lua` chooses the tropical band (latitude <= 0.10 Arid,
0.15 Normal, 0.25 Wet) from `Map.GetCustomOption(2)`, read as the rainfall. On most scripts that build their options with
`GetCoreMapOptions()` (world age, temperature, rainfall, ...) option 2 is the temperature, so a Hot temperature gave the
Wet band and a Cool one the Arid band; on scripts with other options (Communitu: option 2 is "ocean shapes") it read an
unrelated value. The band decides which plots go into the resource lists that are tropical only (rice on grass and
tropical marsh, coconut, maize on wet desert, the start bonus choices, `AttemptToPlaceTreesAtResourcePlot`) or not
tropical (wheat on plains). D358 (the owner): a fix from a trusted collaborator is taken at once. **Saves are not
affected: the file runs only while a new game's map is made** [C: the callers are `AssignStartingPlots.lua`'s
map-generation functions; `IsTropical` has no other caller in VP].

**Corrected 2026-12-02 (ticket 5131, MC #27564):** the pull request's head moved to `21cb1c0` (azum4roll puts a nil
check back), which behaves as 7aa88b73 does [L, 15.4-15.5]; the rows now take the head (its five commits, pinned at
`21cb1c0`), with #13759 on top. The text below describes the take of 2026-12-01 (`7aa88b73`, pin `d589ef9c6`).

### 12.1 The pull request as taken, and why not its head [C: `git show`; L: 12.3]

- Fetched read only: `git -C <clone> fetch upstream +refs/pull/13748/head:refs/remotes/upstream/pr/13748` ->
  head `d589ef9c6f206f01999201b69b73a14b08fa2c6c`, three commits on parent `a1a4522ef`, one file, +19/-1:
  `7aa88b73964b5eba5c62b53d356c512830fd548a` (Alpakinator, 2026-12-01 17:23 +0100, "Read the rainfall option, not
  option 2, in IsTropical"), then `a6208aa35` ("Remove unnecessary nil checks") and `d589ef9c6` ("fix error"), both by
  an upstream collaborator on 2026-12-02.
- Read line by line. `7aa88b73` adds a file-local `GetRainfallOption()`: on its first call it walks
  `GetMapScriptInfo().CustomOptions` for the entry named `TXT_KEY_MAP_OPTION_RAINFALL` and keeps its index (`false` when
  none), guarded (`GetMapScriptInfo and GetMapScriptInfo() or {}`, `tInfo.CustomOptions or {}`); it returns
  `Map.GetCustomOption(index)` or `false`, and `IsTropical` uses it instead of `Map.GetCustomOption(2)`. A script
  without a rainfall option gets the Normal band (the `else` branch). The index is kept for the Lua state, which the
  game makes new for each map generation [I]. The two later commits remove both guards (`ipairs(tMapInfo.CustomOptions)`)
  and use `-1` for "none". Their message says a map cannot work without a `CustomOptions` table; **four VP 5.5 map
  scripts return none** (`(2) Vox Populi/Mapscripts/Amazon_XP.lua`, `Europe.lua`, `Great_Plains_XP.lua`,
  `Script_Random_China.lua`: `GetMapScriptInfo` returns Name, Description and icon fields only) [C], and each calls
  `PlaceResourcesAndCityStates`, so `ipairs(nil)` raises at the first `IsTropical` call [L for Amazon and Europe, 12.3].
- MC #26832 (relayed by MC-B, 2026-12-01): ship `7aa88b73`, the contributor's own commit with the guards, credited to
  that commit and the pull request; the pull request's head stays pinned, so a moved pull request stops the build. No
  upstream comment from the project (upstream threads are the owner's).
- The release files: Release-5.4.8's, Release-5.5's and the parent's blob are all `31a9526d8` (no change between the
  tags) [C], so both releases get the same row. `upstream/master` (`cb315690e`, fetched 2026-12-02) still has
  `31a9526d8`: not merged when taken.

### 12.2 The route: one FIXES row at the author's commit, the head pinned [C: code; L: hermetic tests]

- `tools/installer/vp_lua_fixes.py`: `FIXES` gains `('7aa88b73...', 13748, ...)`; `OPEN_PRS[13748] =
  ('refs/remotes/upstream/pr/13748', 'd589ef9c6...')` (the generator and `build_installer.py` refuse while the clone's
  ref is missing or not at that head, as for #13750; the row's commit and the pinned head may differ: the check reads
  only the ref); `PR_WORDS[13748] = 'misplaced tropical resources'`, `PR_AUTHORS[13748] = 'Alpakinator'`.
- The generated table (20 `file` rows, was 18): a row for each release, `(1) Community Patch` / `Core Files/Overrides/
  Includes/MapmakerUtilities.lua`, as installed `6848ec089e908f2a489301206ae3fe17db2d71f7b9e62845c7929e185df304b7` ->
  fixed `98399f4d34b4ac6eb3f399654f0986192568fb32b009760bd814784c785e7e7e` (35,431 B), commit `7aa88b73`, PR 13748.
  Not a Modpack Maker UI copy (one copy in either form) [C: `MODPACK_UI`].
- The words: 5.5 "The patch's own change to Vox Populi's interface and Vox Populi's own fixes for misplaced tropical
  resources and slow map generation (pull requests #13748 and #13750) can be put in place: up to 3 Lua files of Vox
  Populi 5.5"; 5.4.8 "Vox Populi's own fixes for three crashes, misplaced tropical resources and slow map generation".
  The notice: "(1) Community Patch\...\MapmakerUtilities.lua: upstream commit 7aa88b73... (pull request #13748 by
  Alpakinator)" and, with two open pull requests, "Pull requests #13748 and #13750 were not yet merged into Vox Populi
  when this patch was built; each file is taken at the commit named, as its author wrote it" (`notices.py`: the list
  joined with "and", "each file"; one open pull request keeps 5113's sentence).
- When upstream merges #13748: if it merges the head as it is, upstream's file lacks the guards and the four scripts
  break in VP's own next release (the owner decides whether to tell upstream); our row stays `7aa88b73` for 5.5 and
  5.4.8 until a table is made for a later release.

Tests (2026-12-01 22:5x-23:05, workstation, through `quietlock.py run`): `test_vpfix_build.py` 14/14 (the committed
table's two new rows and the pinned head; the words with #13748; the notice with two open pull requests);
`test_vp55.py` 11/11 with the real clone (the 5.5 build stages three rows, the checks page's words, the switch off
keeps both upstream rows, the update path from beta 4 places two upstream files over 5.5's). Results in 12.4.

### 12.3 Live: the head breaks map generation on option-less scripts; 7aa88b73 keeps Normal maps identical and moves the band on Hot and Cool [L, 2026-12-01/02]

Instance `c5h-55-a` (VP 5.5 mods form with EUI, EXE build 26577625, workstation, MC-B's GO #26836), 23:08-00:44 EST (claimed 23:08, released 00:44; installer removed, files, `config.ini` and the auto saves back
by hash, provision verify ok).
A TEST installer of this branch on 0.1b6h1's std take (`F:/c5-64bit-work/5087/std/hot2`, read only;
`VP64-Patch-5116-on-0.1b6h1-UNTESTED-for-VP5.5-TEST.exe`, SHA-256 `57ebd041...`, built before the notice's "each
file" wording) laid it: install log "placed ...\MODS\(1) Community Patch\Core Files\Overrides\Includes\
MapmakerUtilities.lua (98399f4d...)" after backing up `6848ec08...`. Between games the file was swapped by SHA-256
(`server/evidence/5116/drv_5116.sh mmu`): A = Release-5.5's, H = the pull request's head (`e0305bb1...` installed), G
= `7aa88b73`'s. `config.ini` `MapRandSeed = SyncRandSeed = 5116`; new Standard games, quick speed, Prince, mods
cp+vp+eui, the front end's default players; map options set by name through the front end (`mkassets.py`, `mapopt.lua`)
and read back in game with `Map.GetCustomOption`; every plot dumped at turn 0 (5113's `mapdump.py`, 4,160 plots).
`results.tsv` in `server/evidence/5116/`.

| Arm | Map, options (temp, rain) | File | Map script lines in Lua.log | Map |
|---|---|---|---|---|
| 1H | Amazon_XP (no options) | H | 390: ends after "City State 16 has been started", no "Placing Luxuries" | resources on **1** plot of 4,160 |
| 2A | Amazon_XP | A | 537: luxuries, strategics, ..., "Adding Goodies" | 659 resource plots, `69e9348e...` |
| 3G | Amazon_XP | G | 537 | **= 2A plot by plot** (`69e9348e...`) |
| 4H | Europe (no options) | H | 217: ends at "Food-Poor start ... needs 1 bonus resources" (the start bonus, the first `IsTropical` call) | no dump: the game ended at the first map frame (below) |
| 12G | Europe | G | 618: to the script's last step, "Determining continents for art purposes" | 804 resource plots, 0 Lua errors |
| 7A / 8G | ContinentsPlus, Temperate (2), Normal (2) | A / G | 1125 / 1125 | **identical plot by plot** (`2e164489...`, 0 differing) |
| 5A / 6G | ContinentsPlus, Hot (3), Normal (2) | A / G | 1137 / 1135 | 975 plots differ (resource 614, quantity 582, improvement 68, feature 10, plot type 5) |
| 9A / 10G | ContinentsPlus, Cool (1), Normal (2) | A / G | 1143 / 1141 | 1,333 plots differ |

- **The head's error is silent in Lua.log:** no "Runtime Error" line in any arm (0 matches for runtime error, bad
  argument or attempt to); the map script simply stops, and the game starts on the unfinished map (Amazon: 1 resource
  in the whole map, no goodies). The stop sits exactly where `ipairs(nil)` is first reached.
- **Hot, rows of latitude 0.15-0.25 (rows 19-21 and 30-32 of 52):** with A (the Wet band) these rows count as tropical:
  no wheat there, rice on grass (36,30) and (33,32); with G (the Normal band) they do not: wheat on plains at (60,19),
  (21,30), (62,31) and (31,32), and the rice is gone. Per resource in those rows: wheat 0 -> 4, rice 2 -> 0. Everything
  after the first changed choice also differs (the random numbers drawn shift), which is why most of the map's
  resources move; that is the expected effect of any change to resource placement on a fixed seed, not a second change.
- **Cool, rows of latitude 0.10-0.15 (rows 22 and 29 of 52):** with A (the Arid band) they are not tropical, with G they
  are; one row each side, so the named effect is small (in those rows rice 1 -> 2, maize 2 -> 0, banana 3 -> 1 with
  the shifted draws as above).
- Lua runtime errors: 0 in every A and G arm.
- **Europe with the head: the server ends the game on the unfinished map.** The map script stopped before the start
  plots were final; the game reached the load screen, and after the first drawn frames the 64-bit server ended on
  purpose: `server-fatal.txt` "code: render-fog", "fog of war: no revealed plot in the table (no fog bits: the
  active team below 0?)" after the fog's 10,000 ms wait (ticket 0641's guard), with the player's popup report
  `VP64/reports/20261201-233559/popup-summary.txt` "The 64-bit server could no longer draw the fog of war, so it ended
  the game." (run `Logs/VP64/run/20261201-233408-46940-1` of `c5h-55-a`). Amazon with the head loaded and played.
  The broken map comes from the head's Lua error, which the patch does not ship; how the stock renderer behaves on the
  same map was not tried [I: it has no such guard]. A note for the owner of 0641's guard: a map script that dies before
  the start plots leaves the active team nothing revealed.

### 12.4 Hermetic test results [L, 2026-12-01 22:50 to 2026-12-02 01:05, workstation, through `quietlock.py run`]

`test_vpfix_build.py` 14/14 (again 00:45), `test_vp55.py` 11/11 (real clone with both pull request refs), `test_vpfix.py`
25/25, `test_install_removal.py` 65/65, `test_vp_own_fixes.py` 7/7 and `test_vp_own_fixes_actions.py` 7/7 (plain
`python`: lupa is in the user site), `tools/harness/tests/test_installer.py` + `test_safety_static.py` 122 passed,
`negative_control.py` 12 of 12 mutations caught; no skips (2026-12-02 00:45-01:05). `vp_lua_fixes.py --check` against
the clone: up to date (20 files). Export check: 12.6.

### 12.5 Not verified

- Great_Plains_XP and Script_Random_China with the head [I, same code as Amazon and Europe]; Europe with A (not run:
  the G arm completes, and Amazon shows A = G plot by plot on an option-less script); the modpack form [I]; the 5.4.8
  row live (hermetic only, as 5113's).
- Map scripts that name their rainfall option otherwise (`Ring.lua`, `Skirmish.lua` have "dominant terrain" options)
  now get the Normal band where they got whatever option 2 held [C: a rough scan of the option names]; intended by the
  pull request.

### 12.6 Export check [L, 2026-12-02 01:1x]

origin/main's `tools/export/check.py --root <worktree> --rev HEAD --since 33c3fcb44` on the branch head: PASS, 0 new
findings (product 1564 files, notes 259, repository 23457).

## 13. Two one-line fixes by JohnsterID: #13755 (Lakes.lua's Resources option) and #13756 (the new home list's trade route quest) (ticket 5120, D358, 2026-12-02)

Upstream pull requests #13755 and #13756 (JohnsterID, a trusted collaborator under D358; both opened 2026-12-02 02:10
UTC, open when taken). The same author's DLL pull requests #13757 and #13754 went to fork branches:
[upstream-dll-takes.md](upstream-dll-takes.md). Nothing was sent upstream.

### 13.1 The pull requests as taken [C: `git show` of each head]

- Fetched read only into the project's clone: `git -C <clone> fetch upstream
  +refs/pull/13755/head:refs/remotes/upstream/pr/13755 +refs/pull/13756/head:refs/remotes/upstream/pr/13756` ->
  #13755 `e80ec8a76a8d928e74d131433b586dc18f5dd2a1`, #13756 `535048bf124e1183d160023d5ba1e3675ff041b6`, one commit
  each on upstream master `a1a4522ef`, author JohnsterID (2026-11-30 +1100), one line each.
- **#13755**, `(2) Vox Populi/Mapscripts/Lakes.lua`, `StartPlotSystem`: `local res = Map.GetCustomOption(5)` ->
  `Map.GetCustomOption(4)`. The script's `CustomOptions` are world age, temperature, rainfall, resources (the four of
  `GetCoreMapOptions` it keeps) and its own "bodies of water" (`DefaultValue` 4, Random) [C: the file]; option 5 is
  read correctly a second time for the lakes themselves (line 94). So the Resources choice was ignored and the bodies of
  water value (1 to 4) became the resource setting: with the default Random (4) that was Legendary Start. Only maps
  made after the file is in change; saves are not affected [C: the script runs only while a new game's map is made].
- **#13756**, `(2) Vox Populi/Core Files/Overrides/ChooseTradeUnitNewHome.lua`, `RefreshList`, the tooltip of each
  new home city: `pDestPlayer:IsMinorCivActiveQuestForPlayer(iPlayer, ...)` -> `(Game.GetActivePlayer(), ...)`.
  `iPlayer` is defined nowhere in the file (it has `g_iPlayer = -1` and locals `pPlayer`), so the call got `nil`; the
  binding reads its argument with `lua_tointeger`, which gives 0 for nil (`CvLuaPlayer::lIsMinorCivActiveQuestForPlayer`,
  `Lua/CvLuaPlayer.cpp` 9343 at the i0 pin) [C]. The mark therefore showed player 0's trade route quests to every
  player: no change where the active player is 0 (single player), a wrong mark in hot seat or multiplayer for anyone
  else [C from the code; not run with another active player].
- Both files are byte-identical in Release-5.4.8, Release-5.5, the pull requests' parent and `upstream/master`
  `cb315690e` (2026-12-02): Lakes.lua blob `3ac099e38`, ChooseTradeUnitNewHome.lua `db8fe3447` [C]. Only one copy of
  each in the release tree (no EUI or Modpack Maker `UI\` copy).

### 13.2 The route: two FIXES rows, each at its pinned head [C: code; L: hermetic tests]

- `tools/installer/vp_lua_fixes.py`: `FIXES` gains `(e80ec8a7..., 13755, ...)` and `(535048bf..., 13756, ...)`;
  `OPEN_PRS[13755]`/`[13756]` pin the heads (the generator exits 2 and `build_installer.py` refuses while the clone's
  ref is missing or elsewhere, as for #13750); `PR_WORDS` "the Lakes map's ignored Resources setting" and "the trade
  route quest mark in the new home list"; `PR_AUTHORS` JohnsterID for both.
- The generated table has **24 `file` rows** (was 20): for each of Release-5.4.8 and Release-5.5,
  `(2) Vox Populi` `Mapscripts/Lakes.lua` `fef24164...` -> `49f4da6e56d62950ec527b0f1a457159046b5c759fb55abfb7b9598bab3c81c6`
  (7,777 B) and `Core Files/Overrides/ChooseTradeUnitNewHome.lua` `e8e0dc3e...` ->
  `8ce8fd7c4db469e47df492ba78784f27536f73ec795628256e4a67aee25d0597` (11,664 B), commit the head, one pull request.
- The words: 5.5 "The patch's own change to Vox Populi's interface and Vox Populi's own fixes for misplaced tropical
  resources, slow map generation, the Lakes map's ignored Resources setting and the trade route quest mark in the new
  home list (pull requests #13748, #13750, #13755 and #13756) can be put in place: up to 5 Lua files of Vox Populi 5.5";
  5.4.8 "Vox Populi's own fixes for three crashes, misplaced tropical resources, slow map generation, the Lakes map's
  ignored Resources setting and the trade route quest mark in the new home list". The notice names each file's commit
  "(pull request #13755 by JohnsterID)" / "(... #13756 by JohnsterID)" and "Pull requests #13748, #13750, #13755 and
  #13756 were not yet merged into Vox Populi when this patch was built; each file is taken at the commit named, as its
  author wrote it" (no `notices.py` change: the list form of 5116 covers four).
- A release take's clone needs the two refs (runbook 1.x "VP Lua fixes"). Tests: `test_vpfix_build.py` (the committed
  rows of both releases, the pinned heads, the authors, the words with four pull requests, the notice with four open
  pull requests) and `test_vp55.py` (the 5.5 build stages five rows, the checks page's words, the switch off keeps the
  four upstream rows, the update path from beta 4 places four upstream files over 5.5's). Results 13.4.

### 13.3 Live: the modpack form [L, 2026-12-02]

Instance `c5h-55-mpk2` (VP 5.5 modpack form with EUI, EXE build 26577625 (stamp 0x6AF3837D), F:, workstation), MC-B's
GO #27138, claimed 03:11, released 04:28 EST. Driver `server/evidence/5120/drv_5120.sh` (runbook 3.5e, the 5120
lines). Saves snapped first (`ModdedSaves/single/auto` and `Saves/single/auto`, 8 files), all back by hash at the end
and the two autosaves of these runs removed; `config.ini` back by hash; installer removed; provision verify `--quick`
ok. The server drew in every game run (`render.log` terrain `state=OK`).

- **Installer:** a TEST installer of this branch on 0.1b6h1's std take (`F:/c5-64bit-work/5087/std/hot2`, read only;
  `VP64-Patch-5120-on-0.1b6h1-UNTESTED-for-VP5.5-TEST.exe`, SHA-256 `7a14a531...`). Checks page as in 13.2; install log
  "placed ...\Assets\DLC\VP_MODPACK\Mods\(2) Vox Populi\Mapscripts\Lakes.lua (49f4da6e...)" and "...\Core Files\
  Overrides\ChooseTradeUnitNewHome.lua (8ce8fd7c...)" (each over VP's own hash, backed up first); `vpproxy.ini` "# Vox
  Populi's own Lua fixes (pull requests 13750,13748,13755,13756) and the patch's own Lua changes: 5 of 5 files
  replaced". Removal: "restored Vox Populi's own ...Lakes.lua from its backup (fef24164...)" and the same for
  ChooseTradeUnitNewHome.lua (e8e0dc3e...). **First live run of the VP Lua fixes in the modpack form** for an upstream
  row (5113 and 5116 ran the mods form).
- **Which Lakes.lua runs in the modpack form:** `GameInfo.MapScripts` has one Lakes row, `Assets\Maps\Lakes.lua`, with
  VP's name `TXT_KEY_MAP_LAKES_VP`, and `PreGame.GetMapScript()` is that path; swapping only the pack's
  `Mods\(2) Vox Populi\Mapscripts\Lakes.lua` changed the map (below), so the game's file system serves the pack's file
  for the base game's path [L]. The base game's own `Assets\Maps\Lakes.lua` (`f3db2ae6...`) is not used while the pack
  is on.
- **The Resources option, Lakes Tiny (56 x 36), quick, Prince, the front end's default players, `MapRandSeed =
  SyncRandSeed = 5120`, bodies of water 1 (small lakes); each map read plot by plot at turn 0 (5113's `mapdump.py`):**

| Arm | Lakes.lua | Resources option (4) | Map options read in game | Resource plots (quantity sum) | Map dump |
|---|---|---|---|---|---|
| 1PA | the pull request's | 3 Abundant | (4=3 5=1, set by the front end) | 614 (1,700) | `fea051c9...` |
| 2PS | the pull request's | 1 Sparse | 1=2 2=2 3=2 4=1 5=1 | 336 (454) | `79234718...` |
| 3OA | Release-5.5's | 3 Abundant | 1=2 2=2 3=2 4=3 5=1 | 336 (454) | `79234718...`, **= 2PS plot by plot** |

  Release-5.5's file made the same map for Abundant as the pull request's for Sparse, plot by plot (0 of 2,016 plots
  differ): it read the bodies of water value (1) as the resource setting, so the Resources choice was ignored. The
  pull request's file with Abundant gives 614 resource plots against 336 (1,743 plots differ, the shifted random draws
  included). 0 Lua runtime errors from the map script in every arm.
- **The new home list (`ChooseTradeUnitNewHome.lua`):** in arms 1PA (the pull request's file) and 3OA (Release-5.5's),
  at turn 1 through the Lua channel (`server/evidence/5120/trade.lua`): the active player (0) founded its capital and a
  second city 6 plots away, got the trade techs and a Caravan; city state 26 (8 plots away) was met and given a trade
  route quest for player 0 (`SetMinorCivActiveQuestForPlayer`); `GetPotentialTradeUnitNewHomeCity` gave 1 new home;
  the popup was raised with `BUTTONPOPUP_CHOOSE_TRADE_UNIT_NEW_HOME` for the Caravan. Then inside the popup's own Lua
  state (`tradeui.lua`): both files: `iPlayer` is `nil` there; `IsMinorCivActiveQuestForPlayer(nil / 0 / active)` for
  city state 26 is `true / true / true`; the popup's `RefreshList` ran without error. So in single player (active
  player 0) both files mark the same city states, as the pull request says; the fix matters only where the active
  player is not 0 [C, 13.1]. The popup's call itself could not be wrapped (Player objects there are userdata with a
  protected metatable).
- One `Runtime Error: Invalid instance!` (no stack) in Lua.log at the first turn end of a new game, in both 1PA and 3OA,
  in 3OA before any set-up of this ticket: not from the two files [L]; not chased further.

### 13.4 Hermetic test results [L, 2026-12-02, workstation, through `quietlock.py run`]

`test_vpfix_build.py` 14/14 (03:0x and again 04:4x), `test_vp55.py` 11/11 with the real clone (334 s, 03:0x),
`test_vpfix.py` 25/25, `test_install_removal.py` 65/65, `test_vp_own_fixes.py` 7/7 and `test_vp_own_fixes_actions.py`
7/7 (plain `python`: lupa in the user site), `tools/harness/tests/test_installer.py` + `test_safety_static.py` 122
passed, `negative_control.py` 12 of 12 mutations caught; no skips (04:45-05:11, `server/evidence/5120/suites.sh`).
`vp_lua_fixes.py --check` against the clone: up to date (24 files).

### 13.5 Not verified

- The mods form live (the modpack form was the copy granted; the table's rows and the installer's step are the same
  for both forms, and 5113/5116 ran the mods form); the 5.4.8 rows live (hermetic only).
- The list's tooltip on screen (no picture: the popup stayed queued behind the tech and city popups the set-up raised;
  the check was made in its Lua state instead).
- #13756 with an active player other than 0 (hot seat or multiplayer): the difference is [C] from the code and the
  binding, not run.

## 14. Two merged fixes by JohnsterID: #13723 (the production list's advisor icons) and #13706 (the Force Resync button) (ticket 5124, D358, 2026-12-02)

Upstream merged eleven pull requests on 2026-12-02 03:22-03:56 EST; the same author's six DLL fixes of that batch went to
fork branches ([upstream-dll-takes.md](upstream-dll-takes.md) section 7). These two are VP mod Lua and go through the
installer's fix table. Unlike 13.x they are **merged**: squash commits on upstream master, so no `OPEN_PRS` pin and no
extra fetch beyond upstream master (`git -C <clone> fetch upstream +refs/heads/master:refs/remotes/upstream/master`,
done 2026-12-02 05:2x on the project's clone: `cb315690e..8cbddf877`). Nothing was sent upstream.

### 14.1 The two commits, read line by line [C: `git show` in `C:/c5-64bit-work/5124/fork`]

- **#13723** `37332f26208fd4b5c4c5d9734574a7b799261abe` (author JohnsterID 2026-12-02 19:37 +1100, parent `b765f9d20`),
  `(1) Community Patch/LUA/ProductionPopup.lua` +7 -6: `tAdvisorImages` held `Controls.MilitaryRecommendation` and the
  three others, but those images exist only inside each `ProductionButtonInstance` of `ProductionPopup.xml` (lines
  15-30 at Release-5.5), so every `Controls.*Recommendation` is nil, the table is empty and the loop in
  `AddProductionButton` never ran: no row showed an advisor icon, and no Lua error was raised. Now the table holds the
  control IDs and the loop sets `instance[strImageID]:SetHide(not IsRecommendedFunc(...))` per row. UI only, no game
  state. Title says "(non-EUI)": with EUI on, EUI's own `UI_bc1/CityView/ProductionPopup.lua` in the game folder is the
  production list [I: the VFS order of 7.3], so this file matters for players without EUI.
- **#13706** `8cbddf877f5c9d289cf8d1559005a06d7c197732` (2026-12-02 19:56 +1100, parent `efee820d3`, the revert of
  #13705), `DiploCorner.lua` in `(1) Community Patch/LUA` and `(3a) VP - EUI Compatibility Files/LUA`, one line moved
  in each: `UpdateForceResyncButton` is no longer registered on `GameEvents.PlayerDoTurn` (which runs on the game-core
  thread, where 5.5's `Exe.CanScheduleResync()` answers false, `not_ui_thread`), and is called from
  `OnActivePlayerTurnStart` instead; that function is also called once when the file loads (line 671 at the commit, an
  older line), which is the "and when the panel loads" of the message. `Events.MultiplayerGamePlayerUpdated` stays.
  Fixes upstream issue #13701 (the host never saw the button).

### 14.2 The route and the new INTRODUCED_BY rule [C: code; L: hermetic tests]

- `tools/installer/vp_lua_fixes.py`: `FIXES` gains both commits; `PR_WORDS` "the production list's missing advisor
  icons" and "the multiplayer host's missing Force Resync button"; `PR_AUTHORS` JohnsterID.
- **#13706 is 5.5 only.** The code it changes came with #13379 (`6c80fa02382e233566f1b2d00db050bc296310cc`, "Make EXE
  interop easier", in Release-5.5, not in Release-5.4.8) [C: `server/evidence/5124/lua_parents.sh`]. 5.4.8's
  `DiploCorner.lua` still has the older `Game.IsExeWantForceResyncAvailable()` / `Game.SetExeWantForceResyncValue(1)`
  pair (lines 514-526). Run through the generator unchanged, 5.4.8 would get the chain `475bd4997` (#13463, 0638's row)
  + `8cbddf877`, whose parent is not #13463's file (#13379, #13387 and `d1022016b` lie between), so **both 5.4.8
  DiploCorner rows would have become `left` and 0638's crash fix for them would no longer ship**. New rule
  `INTRODUCED_BY = {13706: ('6c80fa023...', 13379)}`: a fix applies to a release only when that commit is an ancestor of
  the release tag; otherwise it gives no row and no `left` row there (a clone without the commit: exit 2). Hermetic
  test `IntroducedByTest` (5 tests, synthetic clone): no row for the fix on a release without the commit, the other
  fix's row unchanged; rows on a release with it; without the rule the rows would appear (so it is the rule that keeps
  them out); an unknown commit refused; the words.
- **The table** (`vp_lua_fixes.tsv`, 28 `file` rows, was 24; `--check` up to date against the clone, 05:3x):

| Release | File | Installed | Fixed | Size | Commit, PR |
|---|---|---|---|---|---|
| 5.4.8 and 5.5 | `(1) Community Patch/LUA/ProductionPopup.lua` | `2886aaa2...` | `6a0ad21f0fd8a5af5a4ca39b747d87a90a587eae2fe93d1696e1cd051c47a5d7` | 37,290 | `37332f262`, #13723 |
| 5.5 | `(1) Community Patch/LUA/DiploCorner.lua` | `3b4e75af...` | `cbdad104f2771f0d9136df5ee8a071fa764df9fdd6e49cbf8ed7c55f8d37072b` | 26,225 | `8cbddf877`, #13706 |
| 5.5 | `(3a) VP - EUI Compatibility Files/LUA/DiploCorner.lua` | `dc5441ec...` | `143c1da53c7d3ef8cb43a37ea2d23286af9618ae7bcfc9ab1806c21f5fbb6d3c` | 26,051 | `8cbddf877`, #13706 |

  ProductionPopup.lua is the same blob (`54679c801`) in Release-5.4.8, Release-5.5 and the fix's parent; both
  DiploCorner files of Release-5.5 are the fix's parent's (`f63ae6deb`, `9526e924c`) [C]. 0638's two 5.4.8 DiploCorner
  rows are unchanged.
- The words: 5.5 "The patch's own change to Vox Populi's interface and Vox Populi's own fixes for the multiplayer
  host's missing Force Resync button, the production list's missing advisor icons, misplaced tropical resources, slow
  map generation, the Lakes map's ignored Resources setting and the trade route quest mark in the new home list (pull
  requests #13706, #13723, #13748, #13750, #13755 and #13756) can be put in place: up to 8 Lua files of Vox Populi 5.5";
  5.4.8 "... fixes for three crashes, the production list's missing advisor icons, misplaced tropical resources, ...".
  The notice lists each file with "(pull request #13723 by JohnsterID)" / "(... #13706 by JohnsterID)"; neither is
  in the "not yet merged" sentence (that names only `OPEN_PRS`). No `notices.py` change.
- TEST installer of this branch on 0.1b6h1's std take (`F:/c5-64bit-work/5087/std/hot2`, read only), 2026-12-02 05:4x:
  `C:/c5-64bit-work/5124/inst/out/VP64-Patch-5124-on-0.1b6h1-UNTESTED-for-VP5.5-TEST.exe`, SHA-256 `e116ad5c...`,
  `vp_fixes.prs` [13706, 13723, 13748, 13750, 13755, 13756], 8 files.

### 14.3 With the patch ON, #13706 does not show the button: the proxy's `Exe` answers `not_implemented` [C] (until ticket 5125)

*Replaced 2026-12-02 by ticket 5125 (noted here 2026-12-10, ticket 5425): the proxy now answers `Can/TryScheduleResync`,
and the host sees and can use the button with the patch on [L, multiplayer-missing-dlc.md 4.4]; it is in beta 7 (its
merge is an ancestor of the cut f36bffcc2 [C, git]). The text below is the state before 5125.*

On the product route the proxy replaces VP 5.5's `Exe` Lua table (`proxy/src/proxy_lua.cpp`, `ExeCanScheduleResync` ->
`ExeNotImplemented()`: `not_ui_thread` off the EXE's main thread, else `not_implemented`;
[multiplayer-missing-dlc.md](multiplayer-missing-dlc.md) 4). #13706 moves the call onto the UI thread, so with the patch
the answer changes from `not_ui_thread` to `not_implemented` and the button **stays hidden**. #13706 shows the button
only where VP's own `Exe` table answers: the 32-bit game (the patch off, or VP without the patch). Fork issue #10's
Force Resync part (decision log D320's example) therefore needs a proxy port of `Can/TryScheduleResync` (an EXE flag
write, D136 class) as its own ticket; reported to the MC on thread 5124 (#27325), 2026-12-02 05:4x. The MC (#27347):
#13706 stays in 5124 for the 32-bit path; the patch-on resync is ticket **5125** (p5, the proxy answers
Can/TryScheduleResync by the EXE data write, D228).

### 14.4 Hermetic test results [L, 2026-12-02, workstation, through `quietlock.py run`]

`test_vpfix_build.py` 19/19 (with `IntroducedByTest` 5; 05:3x), `test_vpfix.py` 25/25, `test_install_removal.py` 65/65,
`test_vp_own_fixes.py` 7/7 and `test_vp_own_fixes_actions.py` 7/7 (plain `python`), `tools/harness/tests/test_installer.py`
+ `test_safety_static.py` 122 passed, `negative_control.py` every mutation caught, `test_vp55.py` 11/11 with the real
clone (after one fix of the test: with the own fixes switched off, `payload/vpfix/(3a) ...` now exists because of
#13706's DiploCorner.lua; the test now checks that it holds only that file); no skips (`server/evidence/5124/suites.sh`,
05:35-05:57). `vp_lua_fixes.py --check` against the clone: up to date (28 files). Export check
(`tools/export/check.py --rev HEAD --since 33c3fcb44`): PASS, 0 new findings.

### 14.5 Live [L, 2026-12-02 14:03-14:44, c5h-55-c, VP 5.5 mods form, impl-5124b]

One look with the TEST installer of 14.2 laid (its Lua rows in place, install exit 0) and the eight-commit x64 DLL
swapped in; the full record, the setup and the clean-up are in [upstream-dll-takes.md](upstream-dll-takes.md) 7.6.
- **#13706:** in DiploCorner's Lua state of a single-player game, `UpdateForceResyncButton` is a function, the Force
  Resync button is hidden and `Exe.CanScheduleResync()` answered `false, not_ui_thread` through the harness's Lua
  channel (not the EXE's UI thread, so not the `not_implemented` answer that 14.3 reads from the code for the UI
  thread). `Lua.log` 0 error lines with the fixed DiploCorner.lua loaded. The button's appearance in a multiplayer game
  was not looked at (patch on: hidden by design, 14.3; patch off: a 32-bit multiplayer game, not run).
- **#13723:** not looked at live. The instance has EUI's `UI_bc1`, and a `cp,vp` start (no EUI) raises the
  WorkerPlanner box at the load (terrain-bake-slow-first-use.md 7.8; it was pressed under MC-B's override and that game
  stopped), so the look ran with `cp,vp,eui`, where EUI's own production list replaces this file. The fix stands on
  14.1's reading and the hermetic tests of 14.4.

### 14.6 Not verified

- #13723's advisor icons in the no-EUI production list, live (14.5): needs a VP 5.5 instance without `UI_bc1`, or the
  WorkerPlanner box pressed under an override at the start.
- #13706's button in a multiplayer game: on the 32-bit path (patch off) not run. With the patch on it
  is shown and works since ticket **5125** (2026-12-02, [L], multiplayer-missing-dlc.md 4.4; was: "stays hidden until").
- The DLL side ([upstream-dll-takes.md](upstream-dll-takes.md) 7): #13722/#13733's counsel screen as a picture (the
  diagnostic capture of 7.6 showed no interface) and a game in which a city-state dispute exists (both saves had rival
  0); #13725 live on the pin for comparison (the headless server has no `PreGame.SetNumMinorCivs`); #13747 in any run
  (VP has no tech goody and no listener; it needs a test mod with a `GoodyHutCanResearch` listener that refuses every
  tech, in Community Patch alone); the city-state `City:CanBuyPlot` stop of 7.3 is not followed.

## 15. Faster shared map generation: #13759 (vaderkos), combined with #13750 and #13748 in the same two files (ticket 5131, D358, 2026-12-02)

Upstream pull request #13759 (vaderkos, open when taken): six speed changes in the code every VP map script shares,
`(2) Vox Populi/Core Files/Overrides/AssignStartingPlots.lua` (ASP) and `(1) Community Patch/Core Files/Overrides/
Includes/MapmakerUtilities.lua` (MMU), each stated "results unchanged"; the author's estimates (theirs, not measured
here) add up to about 0.3-0.6 s less per 99x66 map. Both files already carried a shipped row: ASP (#13750, section 11)
and MMU (#13748, section 12). D358: a performance pull request from a trusted collaborator is taken at once.

### 15.1 What upstream did on 2026-12-02 [C: `git fetch` of the pull request refs into the owner's clone, 13:2x EST]

- `refs/pull/13759/head` -> `abba5fd55c56caf6789f9c7b461f0326c9d00432`, fetched read only as
  `refs/remotes/upstream/pr/13759`; six commits by vaderkos (2026-12-02 16:00-18:31 +0100) on upstream master
  `8cbddf877`, +128/-58 over the two files.
- **#13750 is merged** upstream as `96d5e4743086f05741654b766489900b02e198e6` (squash, 2026-12-02 09:22 +0100) = the pull
  request's later head `45fa9620` (`cda254e9` plus "IsModActive's cache needs no reset: the file is loaded afresh for each
  map generation": the `tModActive = {}` line in `ASP.Create()` dropped, a comment changed; nothing else). Its ASP blob
  `338a24a09` is the file #13759 starts from (the only ASP change between `Release-5.5` and `8cbddf877`).
- **#13748's head moved** `d589ef9c6` -> `21cb1c0097552fcde89cfc7795128898d7add5e1` (two commits by azum4roll: `ddb8495f3`
  "Readd nil check and make the return value clearer", `21cb1c009` "cleanest version", which also changes `LuaCATS/
  Map.d.lua`, an editor annotation file outside the mods). Section 15.4 reads it; the rows now take it. The owner's
  clone's `refs/remotes/upstream/pr/13748` was left at `d589ef9c6` for builds from the main of before this merge (new
  heads fetched there under `refs/pr-now/*` only, removed at the end); this ticket worked on its own `--shared` clone
  `C:/c5-64bit-work/5131/cpd` (`server/evidence/5131/clone_5131.sh`) with the refs at the pinned heads. After the merge
  a build's clone needs `refs/remotes/upstream/pr/13748` fetched anew (21cb1c0) and `pr/13759` (runbook 1.13), else
  `OPEN_PRS` refuses (exit 4).
- #13759's MMU commits were made on the release's MMU (`31a9526d8`), without #13748, so no upstream commit has both.

### 15.2 The six commits, read line by line [C: `git show`; I for "same results" where marked]

| Commit | File | Change | Why the result is the same |
|---|---|---|---|
| `2711df817` | MMU, ASP | `Plot_GetFertilityInRange(plot, range, yieldID, tPlotFertility)`: an optional cache by plot index; `GenerateCandidatePlotListsForSpecificNW` sets `self.tNaturalWonderPlotFertility = {}` around its scan, `ExaminePlotForNaturalWondersEligibility` passes it | the scan only reads the map; the cached value is the one `Plot_GetFertility(nearPlot, nil)` returns, summed in the same order; outside the scan the field is nil, no cache [C] |
| `8e4946390` | ASP | `break` after the first land plot in the natural wonder land check | the loop only sets `bHasLand = true` [C] |
| `1f3fbb0bf` | MMU | `Plot_GetPlotsOrCoordinatesInCircle`: a plain closure iterator instead of `coroutine.wrap`; grid size and wrap flags read once | the same walk: the release's `ApplyHexAdjustment` is the same `% iMapW` / `% iMapH` on wrap, the parity of the current y before each step is used the same, ring 0 still empty, off-map plots skipped [C]. Differs only when an exhausted iterator is called again (nil instead of a dead-coroutine error); no caller does [I] |
| `3fff10935` | ASP | `CanPlaceCityStateAt`: the city state impact lookup moved first | every check before it is a pure test with `return false` and no output (the only prints come after) [C] |
| `995293a09` | ASP | `PlaceSpecificNumberOfResources`: each placement goes on from the list index after the last one instead of index 1; stops when a pass places nothing | a plot is skipped for impact != 0, a resource already there, or the marble/ivory layer != 0; within one call resources are only added and `PlaceResourceImpact` writes only 99, 1, `max(old, r)+2` or `r >= 1`, never 0, so a skipped plot stays skipped; the random radius is drawn only on a placement, as before [C] |
| `abba5fd55` | ASP | `CanBeThisNaturalWonderType`: the six-neighbour existence test moved last (and first in the custom-method branch) | every other check in it is pure and reads neighbours through `Plot_GetPlotsInCircle`, which skips missing plots; its only `return true` before the end is the custom branch, which keeps the test first [C] |

### 15.3 The route: one combined version per file [C: code; L: hermetic tests]

- **ASP:** the #13750 row now takes the merge commit `96d5e4743` (was `cda254e9`), then #13759's five ASP commits: each
  commit's parent file is the file before it, so 0638's exact rule holds and the fixed file is upstream's blob at
  `abba5fd55` (`4502f83ec`) unchanged. 5.5: `96d5e4743,2711df817,8e4946390,3fff10935,995293a09,abba5fd55` (PRs
  13750,13759); 5.4.8: `14d16fa3d` (#13467) first. Installed `a1c5421557486bf7fc19f29b17cb3adb9b5ae7d6005f9617c1b218f202b9a408`,
  423,131 B, on both releases.
- **MMU:** no upstream commit has #13748 and #13759 together, so `vp_lua_fixes.py` gains an opt-in rule: for a pull
  request in `APPLY_ON_TOP` (only 13759), a commit whose parent file is not the file so far is made with
  `git merge-file -p` (3-way: ours the file so far, base the commit's parent file, theirs the commit's file), only when
  its parent file is a state upstream had on the way (the release's file or upstream's file at an earlier commit of the
  chain), and only without a conflict; otherwise the table is refused (exit 4). Written `apply:<commit>` in the table's
  commits column; `apply_chain` is shared with `build_installer.stage_vpfix`, which makes the file again the same way
  and checks it against the table's SHA-256. Every other fix keeps 0638's rule (an exact chain or a `left` row).
  First result (arm C of 15.5): `7aa88b73,apply:2711df817,apply:1f3fbb0bf` (PRs 13748,13759), both merges clean; the
  file equals #13759's head file plus exactly #13748's lines (`diff`: the 18 lines of `GetRainfallOption` and the one
  call in `IsTropical`), installed `d80347dd...`, 36,458 B. **As shipped** (after 15.4, MC #27564): #13748's five commits
  `7aa88b73,a6208aa35,d589ef9c6,ddb8495f3,21cb1c009` (an exact chain), then `apply:2711df817,apply:1f3fbb0bf`, both
  merges clean; installed `ed6de39a7c2b47f7492a26b8aac084224a674c0c710b662a75b3dc84c06ba7dd`, 36,593 B, on both releases
  (arm C2 of 15.5). `LuaCATS/Map.d.lua`, which 21cb1c0 also changes, is a `left` row of each release (`LEFT_OUT`: an
  editor annotation file, nothing to install).
- `OPEN_PRS`: #13750 removed (merged; the commit comes with #13759's ref), #13759 pinned at `abba5fd55`, #13748 moved
  to `21cb1c0` (was `d589ef9c6`).
  `PR_WORDS[13759]` = "slow map generation", the same as #13750's, said once (`fix_words` drops repeated phrases), so
  the installer's words do not change; the pull request list on the checks page gains #13759. `PR_AUTHORS[13759]` =
  vaderkos. A pull request of several commits is named once in the table's PR column.
- The notice: ASP "upstream commit abba5fd55... (pull requests #13750 by Alpakinator, #13759 by vaderkos)"; MMU
  "upstream commit 21cb1c009... with the changes of upstream commits 2711df81... and 1f3fbb0b... made on top of it in that
  order (pull requests #13748 by Alpakinator, #13759 by vaderkos)", and the sentence "A file with changes made on top of
  a commit is that commit's file with each named commit's own change merged in, in the order named, and nothing else."
- Tests: `test_vpfix_build.py` `ApplyOnTopTest` (7, synthetic clone): the applied row and its bytes; the same chain
  without `APPLY_ON_TOP` is a `left` row (0638's rule unchanged); an exact chain is not marked; a conflict and a commit
  made on a file upstream did not have on the way each refuse the table (exit 4, no table written); the build stages
  the applied file by hash and refuses a row whose `apply:` marks were dropped; the notice. `FixTableRealTest` and
  `test_vp55.py` updated for the rows, the PR list, the `left` row and the checks page's words.

### 15.4 #13748's moved head 21cb1c0 [C: `git show`; L: the probe and 15.5]

- `ddb8495f3` puts back a nil check (`if not tMapInfo.CustomOptions then return nil end`) and returns
  `iRainfallOption ~= -1 and Map.GetCustomOption(iRainfallOption) or nil`. `21cb1c009` ("cleanest version") rewrites it:
  `if iRainfallOption then return Map.GetCustomOption(iRainfallOption) end`, then `iRainfallOption = -1`, then the
  search, returning on the first match. So on a script without a rainfall option (Amazon_XP, Europe, Great_Plains_XP,
  Script_Random_China have no `CustomOptions` at all; Ring and Skirmish have options but none named rainfall) the first
  call returns nil and every later call reads `Map.GetCustomOption(-1)` (-1 is true in Lua); and `GetMapScriptInfo` is
  called without the guard 7aa88b73 had (every VP map script defines it [I]).
- `Map.GetCustomOption` is the EXE's binding. Probe through the Lua channel, InGame state, c5h-new-a, 2026-12-02 14:0x
  (`probe_5131.sh`, `probe5131.txt`): Continents `-1=nil 0=nil 1=2 2=2 3=2 99=nil`, Amazon_XP all nil, each call without
  an error [L]. That the map-generation Lua state gets the same binding is [I]; 15.5 shows the same maps. So
  21cb1c0 gives the Normal band where 7aa88b73 gave it: the same behaviour, as MC #27564 asked to check, and the rows
  take upstream's newest head.
- When upstream merges #13748 the row follows as for #13750; if the pull request moves again, `OPEN_PRS` refuses the
  build until the table is regenerated.

### 15.5 Live: the same maps plot by plot with today's rows, the combined rows and the shipped rows [L, 2026-12-02]

Instance `c5h-new-a` (VP 5.4.8 mods form with EUI, EXE build 26577625, the patch NOT installed: the 5.5 TEST installer
refuses 5.4.8), MC-B's GO #27558 (A), 13:56-14:52 EST; claimed, `ModdedSaves/single/auto` with `prev` and `config.ini`
snapshotted by SHA-256 and put back, provision verify ok (quick and full), front end restored, released. The shipped
bytes are the same for 5.4.8 and 5.5 (both rows end at the same fixed hashes; today's rows too), so the copy tests the
files themselves; the installer's laying of them is covered by `test_vp55.py` (15.6) and the 5.5 pair (15.7).
Driver `server/evidence/5131/drv_5131.sh`, `series_5131.sh` (runbook 3.5e); both files swapped by SHA-256 before each game:
T = today's rows (ASP `4d70567d...` = cda254e9, MMU `98399f4d...` = 7aa88b73), C = the first combined rows (ASP
`a1c54215...`, MMU `d80347dd...`), C2 = the shipped rows (ASP `a1c54215...`, MMU `ed6de39a...`). `config.ini`
`MapRandSeed = SyncRandSeed = 5131`; new Standard games, quick, Prince, cp+vp+eui, default players; every plot dumped at
turn 0 (5113's `mapdump.py`). `results5131.tsv`:

| Map | Arms | Map dump SHA-256 | Map script seconds (Lua.log, indication only, D106) |
|---|---|---|---|
| Continents | T C T C T C, then T C C2 (games 1-4, 11-13) | `d3cd99c92b20ffc0...` in all 7 | T 1.578, 1.641, 1.516; C 1.484, 1.250, 1.375; C2 1.485 |
| Amazon_XP (no options) | T C C2 | `2f51a4300f616c7e...` in all 3 | T 1.282; C 0.906; C2 0.875 |
| Europe (no options) | T C C2 | `1b2c56d15de45586...` in all 3 | T 1.141; C 1.063; C2 1.141 |

- **Every arm of a map gives the same map** (every plot: type, terrain, feature, resource and quantity, rivers, area,
  continent art, improvement, owner; and every start plot). The fixed seeds take: two T games of Continents are equal.
- Each map script ran to its last line (Continents 762 lines, Amazon 539, Europe 601 in every arm); no map-script error.
  Each run's Lua.log has three "Runtime Error: Error loading VPUI_loader.lua" lines from UI contexts (the front end,
  ToolTips at the load screen), the same in every arm on this 5.4.8 copy, not from the map script.
- No timing claim (D106: the workstation; Standard maps make about 1-1.6 s of map script here). The speed rests on the
  pull request's own estimates (15 intro). A grade-A series would be a `tb.py --quiet` series on oldpc with Huge maps.

### 15.6 Hermetic test results [L, 2026-12-02, workstation, through `quietlock.py run`]

`server/evidence/5131/suites_5131.sh` (14:57-15:31, against this ticket's own clone `C5_VP_CLONE=C:/c5-64bit-work/5131/cpd`):
`test_vpfix_build.py` 21/21 (with `ApplyOnTopTest` 7), `test_vp55.py` 11/11 (real clone), `test_vpfix.py` 25/25,
`test_install_removal.py` 65/65, `test_vp_own_fixes.py` 7/7 and `test_vp_own_fixes_actions.py` 7/7 (plain `python`:
lupa in the user site), `tools/harness/tests/test_installer.py` + `test_safety_static.py` 122 passed,
`negative_control.py` every mutation caught; no skips. `vp_lua_fixes.py --check` against the clone: up to date (24
files). TEST installer of the branch on 0.1b6h1's std take (`F:/c5-64bit-work/5087/std/hot2`, read only):
`VP64-Patch-5131b-on-0.1b6h1-UNTESTED-for-VP5.5-TEST.exe`, SHA-256 `c44bf0ba...`; its notice lines are those of 15.3.

### 15.7 VP 5.5 with the installer laid, the modpack form [L, 2026-12-02 15:05-15:47]

Instance `c5h-55-mpk` (VP 5.5 modpack form, EXE build 26577625), MC-B #27668. The TEST installer (15.6) laid both rows
in the pack: "placed ...\Assets\DLC\VP_MODPACK\Mods\(2) Vox Populi\Core Files\Overrides\AssignStartingPlots.lua
(a1c54215...)" and "...(1) Community Patch\Core Files\Overrides\Includes\MapmakerUtilities.lua (ed6de39a...)"; its
removal "restored Vox Populi's own ..." `97a17756...` and `6848ec08...`. Seeds 5131, Tiny Continents (VP's
`Assets\Maps\Continents.lua`), the patch on: T (today's rows, swapped in by hash) and the shipped rows give the same map
plot by plot (`de400faaec2d292f...`, `results5131-mpk55.tsv`), map scripts to their last line, 0 Lua errors. Map script
seconds 4.000 (T) and 2.078 (shipped): one pair, an indication only (D106).
Restore: files, both save trees and the front end back by hash; `config.ini` rebuilt to its pre-install bytes
(`3f8363be...`, the provision manifest's): the driver's seed backup had been taken after the install (5120's order), so
its `seed back` gave the installed file; the helper's six `[DisableSystems]` keys (Decal, Forest, FOW, FluidFOW,
DistanceFog, YieldIcons) set back to 0 give the exact pre-install hash. Provision verify ok. Trap for the next driver:
set the seeds BEFORE the install, or keep the install's own before-listing's copy (runbook 3.5e).

### 15.8 Not verified

- The mods form on VP 5.5 with the installer (the 5.4.8 mods copy ran the files with the patch off, 15.5; 5.5 ran the
  modpack form, 15.7; the installer's step is the same for both forms, as 5113/5116/5120 showed).
- Maps bigger than Standard, and the speed itself (15.5).
- Whether the map-generation Lua state's `Map.GetCustomOption` answers -1 as the InGame state's does [I]; the maps of
  15.5 being equal on the two option-less scripts shows no difference.

### 15.9 After 5124's merge: both rules in one table [C: code; L: hermetic tests, 2026-12-02 16:21-16:40]

5124 (section 14) merged first and took section 14 and INSTALL.md 2g; this section was 14 until 2026-12-02 16:2x
(impl-5131b), INSTALL.md's 2g became 2h. The two changes touch different rules and different files: `FIXES` holds
5124's #13723 and #13706 rows before #13759's six (#13759 sits on upstream master `8cbddf877`, #13706's squash commit),
`INTRODUCED_BY` (5124) and `APPLY_ON_TOP`/`apply_chain` (5131) both run in `table()`, and `PR_WORDS`/`PR_AUTHORS` hold
both. Regenerated from the ticket's own clone (`gen_5131.sh`, upstream master fetched into it, still `8cbddf877`): 28
files; AssignStartingPlots.lua `a1c54215...` and MapmakerUtilities.lua `ed6de39a...` UNCHANGED on both releases, so the
live results of 15.5 and 15.7 hold for the merged table. The 5.5 installer's checks page now names pull requests
#13706, #13723, #13748, #13750, #13755, #13756 and #13759, up to 8 Lua files (#13759 adds no file: its two files are
#13750's and #13748's). Suites (`suites_5131.sh`, workstation, through `quietlock.py run`): `test_vpfix_build.py` 26/26
(with 5124's `IntroducedByTest`), `test_vp55.py` 11/11, `test_vpfix.py` 25/25, `test_install_removal.py` 65/65,
`test_vp_own_fixes.py` 7/7 and `_actions` 7/7, harness `test_installer.py` + `test_safety_static.py` 122 passed,
`negative_control.py` every mutation caught, `--check` up to date (28 files); no skips. Export check
(`tools/export/check.py --rev HEAD --since 33c3fcb44`): PASS, 0 new findings. Nothing ran live after the merge (the
fixed files did not change).

## 16. The Communitas path search in a binary heap: #13760 (vaderkos) (ticket 5149, D358, 2026-12-02)

Upstream pull request #13760 (vaderkos, open when taken, created 2026-12-02 14:05 EST): one commit `7c07a9a27ba9fdb7177ebd9d6f0b83ef83028987`
"Use a binary heap for the path search in Communitu_79a" on upstream master `8cbddf877`, one file,
`(2) Vox Populi/Mapscripts/Communitu_79a.lua` +74/-16. The pull request text (the author's, not measured here): the
search went from 2.7-44 s to 0.4-2.1 s on mock maps, about 3-4 s less per Communitas map. D358: a performance pull
request from a trusted collaborator is taken at once. Head unchanged at the take (own clone fetched 2026-12-02 21:3x).

### 16.1 The change, read line by line [C: `git show 7c07a9a27`; equivalence C by reading, L by 16.3]

`GetPathBetweenAreas(areaMap, areaA, areaB, findLowest, plotMatchFunc)` is a Dijkstra search over every plot (its
`plots` table, keys 0 .. n-1), called by `ConnectSeasToOceans` and `ConnectPolarSeasToOceans` (every map) and
`ConnectTerraContinents` (only with "players start in" = Terra, option 5 = 1). Before: each step took the next plot by
`GetBestFromTable(plots, cmp)` (MapmakerUtilities.lua: a `pairs()` scan that replaces its best only on a strictly better
entry, so on a full tie the entry `pairs()` visits FIRST wins), cmp = lower `sumElevation`, then lower `elevation`.
After:

| Change | Why the result is the same |
|---|---|
| `HeapEntryLess`, `HeapPush`, `HeapPop` (file-local): a binary min-heap of `{sumElevation, elevation, order, plotID}` ordered by the three numbers | the same two keys as cmp, then `order` = the plot's place in one `pairs()` walk of `plots` taken before the loop. The loop only sets keys of `plots` to nil and writes fields of the inner tables; Lua 5.1 does not rehash a table on a nil assignment, so later `pairs()` walks visit the remaining keys in the same relative order, and the lowest `order` among tied entries is the one the old scan found first [I from Lua 5.1's table code: a rehash happens only when a NEW key finds no free slot; L: 16.3, with the negative control] |
| all plots pushed at the start; on a relaxation (`altSumElevation < sumElevation`) the plot is pushed again with its new sum | a plot's `elevation` never changes, its `sumElevation` only decreases strictly, so an entry is current exactly when its sum equals the plot's sum; older entries of the same plot hold a larger sum [C] |
| the pop skips entries whose plot is gone (`plots[id]` nil) or whose sum is not the plot's current one | skipped entries are exactly the removed and the out-of-date ones; what is left is the old scan's candidate set [C] |
| `while attempts < mapW * mapH` -> `while true`; `mapW` dropped from `Map.GetGridSize()` | `attempts` was never incremented: the old loop also ended only by its `break` [C] |
| the loop ends when the heap is empty (`lowest` nil), on a `math.huge` sum, or on reaching `areaB` | the old one on an empty `plots` (`GetBestFromTable` answers nil), the same two tests [C] |

Uses only Lua 5.1 (`math.floor`, `#`, tables); no engine call added. Saves: not affected (map generation only).

### 16.2 The route: one FIXES row, the plain rule [C: code; L: hermetic tests]

The commit's parent file (`8cbddf877`, blob `a455da7f8`) is the file of `Release-5.4.8` and of `Release-5.5` (the same blob
in all three), so 0638's exact rule holds: the fixed file is upstream's blob at `7c07a9a27`
(`4d7a73405`), no `APPLY_ON_TOP`. `tools/installer/vp_lua_fixes.py`: a `FIXES` row (13760), `PR_WORDS[13760]` = 'slow map
generation' (said once with #13750's and #13759's), `PR_AUTHORS[13760]` = 'vaderkos' (the notice names him by
`notices.py`'s existing code, no change there), `OPEN_PRS[13760]` = (`refs/remotes/upstream/pr/13760`, `7c07a9a27`).
Regenerated (`server/evidence/5149/gen_5149.sh`, the ticket's own `--shared` clone `C:/c5-64bit-work/5149/cpd`,
`clone_5149.sh`; the owner's clone read only): 30 files (was 28); one new row per release, `(2) Vox Populi`
`Mapscripts/Communitu_79a.lua`, installed `99b2b406...` -> fixed `79f7f4e4...` (267820 B), commits `7c07a9a27`, pull
request 13760, no modpack UI copy. Every other row unchanged. The 5.5 checks page now names #13706, #13723, #13748,
#13750, #13755, #13756, #13759 and #13760, up to 9 Lua files. A build clone needs `refs/remotes/upstream/pr/13760` at
`7c07a9a27` (runbook 1.13), else exit 4.

### 16.3 Same results, offline: the real script on the release's include tree, 32 seeded cases [L, 2026-12-02 21:47-21:58, workstation]

No game and no place: `server/evidence/5149/mapgen_5149.py` (runbook 3.5e) loads Communitu_79a.lua into a plain Lua 5.1
(`lupa.lua51`, the game's Lua generation) with `include()` answered from the clone's `Release-5.5` tree by file name
(MapGenerator.lua, AssignStartingPlots.lua, CPK and the rest of VP's own files; MapmakerUtilities.lua = the table's
shipped fixed file `ed6de39a`, built by `vp_lua_fixes.apply_chain` and checked by hash; VPUI_core.lua left empty: the
interface's database caches, nothing of this phase) on a stand-in map API (`mock_5149.lua`: the plots, hex
neighbours and distance with the x wrap, landmasses, a fixed `Map.Rand` per seed; the base game's IslandMaker.lua and
TerrainGenerator.lua are not in the tree, so no island groups). Per case it runs `GeneratePlotTypes()` (elevation map,
`ConnectSeasToOceans`, `ConnectTerraContinents` on Terra, rain, rivers, plot types, coasts), marks ice on the polar ocean
rows and runs `ConnectPolarSeasToOceans()`. Arm T = Release-5.5's file (installed `99b2b406`), arm C = #13760's
(`79f7f4e4`, the shipped bytes). Compared: every `GetPathBetweenAreas` call (areas, path plot IDs in order, length, air
distance), the elevation map to 17 digits, every plot's type/terrain/feature, and the script's own print lines.

| Case (Communitu_79a's own sizes) | Seeds | Equal | Path calls (Terra continent calls) | Path plots | Seconds in the path search, median T / C (an indication only, D106) |
|---|---|---|---|---|---|
| Standard 79x53, continents everywhere (option 5 = 2, the default) | 5149, 1-7 | 8 of 8 | 523 (0) | 959 | 1.23 / 0.74 |
| Huge 97x66, default | 5149, 1-7 | 8 of 8 | 694 (0) | 1626 | 4.38 / 1.42 |
| Standard 90x60, Terra (option 5 = 1) | 5149, 1-7 | 8 of 8 | 652 (25) | 1995 | 4.43 / 1.31 |
| Huge 109x74, Terra | 5149, 1-7 | 8 of 8 | 862 (27) | 2706 | 8.79 / 2.24 |

**32 of 32 equal** (`server/evidence/5149/mapgen5149.tsv`; full logs `C:/c5-64bit-work/5149/mapgen/`, not in git), no Lua
error in any arm. **Negative control** (`--mutate`: arm C with the heap's last tie key reversed, `a[3] > b[3]`): 6 of 6
cases DIFFERENT (Standard default and Terra, seeds 5149, 1, 2): full ties occur on every map, so the `order` key is
load-bearing and the harness sees a wrong tie order. The seconds are this stand-in's, not the game's: no timing claim
(the author's estimate in the pull request text stands as his).

### 16.4 Hermetic test results [L, 2026-12-02, workstation, through `quietlock.py run`]

`server/evidence/5149/suites_5149.sh` (C5_VP_CLONE = the ticket's own clone with `pr/13760`), 21:50-22:15:
`test_vpfix_build.py` 26/26 (the committed table's new rows, pin, author and words), `test_vp55.py` 11/11 (first run
1 failure, the expected one: the 5.5 build now places 8 rows over VP 5.5's files, not 7; the count and the PR list
updated, rerun 11/11), `test_vpfix.py` 25/25, `test_install_removal.py` 65/65, `test_vp_own_fixes.py` 7/7 and
`_actions` 7/7, harness `test_installer.py` + `test_safety_static.py` 122 passed, `negative_control.py` every mutation
caught, `vp_lua_fixes.py --check` up to date (30 files); no skips. Export check (`tools/export/check.py --rev HEAD
--since 33c3fcb44`): PASS, 0 new findings.

### 16.5 Not verified

- **No real-engine run** (MC-B #28298: offline only for this take). The proof of 16.3 runs the shipped script and VP's
  own include files in Lua 5.1, but on a stand-in map API: it shows `GetPathBetweenAreas` returns the same on the
  inputs this phase gives it, not that the game's maps are equal; island groups (the base game's IslandMaker.lua) and
  the game's own ice placement are not in it. A headless or live Communitas game, pin against fix, plot by plot, was
  **not run**; beta 7's tier generates maps anyway, and the MC may ask for one there.
- That the game's Lua is a stock 5.1 with the same table code [I]; the equivalence of 16.1 rests on that (a `pairs()`
  order unchanged by nil assignments). The live runs of 5113/5131 on other scripts do not touch this function.
- The speed: no timing claim (D106). The stand-in's seconds of 16.3 (path search median 1.2-8.8 s before, 0.7-2.2 s
  after) are an indication of the order of magnitude only, on the stand-in's maps.
- The modpack form and the 5.4.8 installer laid on a test copy (no installer was built for a live check; the installer
  suites of 16.4 build and lay the 5.4.8 and 5.5 rows hermetically).

## 17. EUI's set-up screen leaves a query open: a crash at the next mod change, fixed by an own fix in the game folder (ticket 5158, D185, 2026-12-03)

**The crash** (known-crash-causes.md K53) [C, two full dumps read with cdb, `F:/c5-64bit-work/5158/cdb-A3/` (installed
0.1b6h2) and `cdb-C1/` (stock: patch removed, VP 5.5's own DLL fd2fc01f), c5h-55-d, mods form with EUI, EXE build
26577625]: 0.14 s and 0.19 s after the LOAD GAME screen's Load Game click, the EXE's main thread reads freed memory in
the game's own database DLL `CvGameDatabaseWin32Final Release.dll` (SQLite inside; the offset is kept local, D202, and is
the same instruction in build 4390913's DLL [C, `cdb -z` on both files]). The code walks an SQLite B-tree cursor
(state CURSOR_VALID) whose page lies in a heap block that is free and decommitted (`!heap -x`). The call chain is the EXE ->
the DLL's exported `Database::BinaryIO::Load` (the stopwatch label "LoadCoreDatabase - Load Database" on the stack) ->
[I, from the code shape: SQLite's backup finish -> a rollback of the destination B-tree -> saving every cursor open on
it] -> the stale cursor. No patch code runs then: the base game's DLL is still loaded, the proxy loads 9 s later in
`Reload GameCore DLL` (cdb's timed module events).

**Whose cursor** [C, both dumps, walked cursor -> VdbeCursor -> the statement's cursor array -> the statement]: an
active statement on the game database connection whose SQL is `SELECT Description, ShortDescription FROM Traits inner
join Leader_Traits ON Traits.Type = Leader_Traits.TraitType WHERE Leader_Traits.LeaderType = ? LIMIT 1`, that is
`g_traitsQuery` of EUI's own copy `Assets/DLC/UI_bc1/GameSetup/PopulateUniques.lua` (in the game folder; Vox Populi's
installer puts EUI there in both forms, and the front end runs it before any mod is active). Its line 162
`trait = g_traitsQuery( civ.LeaderType )();` reads the first row and never steps the statement to its end (the same
pattern as section 5's CPK lines, #13467). Upstream #13467 changed VP's EUI compatibility copy (`(3a) VP - EUI
Compatibility Files/LUA/PopulateUniques.lua`, line 192: `for row in g_traitsQuery( civ.LeaderType ) do trait = row;
end`, "Step to the end so the statement closes; an open one blocks database rebuilds") but not the UI_bc1 copy: the file
is byte-identical in Release-5.4.8, Release-5.5 and upstream `master` (`gh api`, 2026-12-03) [C].

**The route** [L, 2026-12-03, `server/evidence/5158/` drivers]: SINGLE PLAYER, SET UP GAME, Back, LOAD GAME, a modded
save, Load Game (impl-5148's try 1 of 2026-12-03 00:21, whose dwell times were 90-290 s a screen). With those dwells: 2
of 2 tries faulted (A3 installed 0.1b6h2, C1 stock); with 4-20 s dwells: 0 of 2 (A1, A2). [I] the stale cursor is left
on every such route; the walk faults only when the heap has decommitted the freed page-cache block. MODS > NEXT after
SET UP GAME runs the same reload (A2's stopwatch: `ActivateEnabledMods` -> `LoadCoreDatabase`), so it is reachable by any
player who looks at the vanilla set-up screen before activating mods in the same session.

**0153 run 2's open crash** (2026-11-13, c5h-c, the proxy route's Exit to Main Menu, build 4390913, VP 5.4.8;
`proxy-design.md` 20.1, `../06-tooling-and-workflows/crash-ledger-audit.md` 8.1.1) at 0x7C3DA2EA: the same instruction
offset of that build's DB DLL (at a 64 KB-aligned module base; offset local only, D202) in the same step [I, strong]. Its open statement
was not identified; on 5.4.8 section 5's CPK statements were open across that exit's deactivation (0184), the likely one
[I].

**The fix** (own fix `eui-traits-query`, `tools/installer/vp_own_fixes.py`, branch `task-5158-mod-change-av`): line 162
becomes #13467's loop (`-- Step to the end ...`, `for row in g_traitsQuery( civ.LeaderType ) do`, `trait = row;`, `end`).
Rows for Release-5.5 and Release-5.4.8 (the same file, installed SHA-256 2fd31481..., fixed 21096d55..., 7,819 bytes).
The file is in the GAME folder, outside section 7's mod-folder rule: **the MC's narrow exception to #9044 (2), #28561
(2026-12-03)**: the installer may replace exactly this one game-folder file, only when its SHA-256 is VP's shipped one
(else it is left with one log line), backed up and put back by hash at the removal through the record's absolute path
(AB\), in the same vpfix step; no other game-folder file falls under it. As built: `vp_own_fixes.GAME_FILES` holds the
one path; `vp_lua_fixes.own_split` accepts it (row mod folder `UI_bc1`); `install.iss` places that one row under
`<game folder>\Assets\DLC` (the main script passes `P64VpFixGameDir := GameDir`), leaves any other `UI_bc1` row ("a file
of the game folder that the installer does not change") and counts the row "not installed" when the game folder is
unknown; `patch64.iss`'s VPUI text names the one file.

**Tests** [L, 2026-12-03, workstation, through `quietlock.py run`]: `test_vp_own_fixes_eui.py` 6 OK (a stand-in
`DB.CreateQuery` shows the release line leaves the statement open after its row and the fix finishes it with the same
row, for a leader with and without a trait; a `break` mutation is caught; the fixed file is the table's hash for both
releases and compiles under Lua 5.1; the (3a) copy already has the loop); `test_vpfix.py` 37 OK (12 new, both forms:
laid in the game folder and put back by hash, nothing without the game folder, a foreign hash left, another UI_bc1 file
never changed, an absent file, a fault at every step rolled back); `test_vpui.py` 13 OK; `test_vpfix_build.py` 26 OK;
`test_vp55.py` 11 OK (its beta-4 update path lays and reads the UI_bc1 row in the fixture's game folder; the checks
page says "The patch's own changes to Vox Populi's interface ... up to 10 Lua files"); `vp_lua_fixes.py --check` up to
date (32 files). TRAP met: the h2 re-take's installer suite failed on `test_vp55.py`'s fixed expectations (impl-5148r
#28597): a new fix row changes `test_vp55.py`, `test_vpfix_build.py` and `install_stub.iss` too, run all four installer
suites before handing a row over.

**The fix live** [L, 2026-12-03 02:57-03:28, c5h-55-d, stock layout (VP 5.5's DLL fd2fc01f) with the fixed file laid by
hash, `server/evidence/5158/layfix_5158.py`, the same long dwells and cdb form as A3 and C1]: tries F1 and F2 had no
access violation at the Load Game click (no first-chance AV at all); the mod change ran through to Vox Populi's DLL, then
the save's load ended in K52's known stock C++ exception (the CP-only activation of a VP save; `CvGameCore_Expansion2.dll
+0x23eb1e`, the signature of 5148's boxes of 2026-12-02), which the faults of A3 and C1 had come before. 2 of 2 without
the fix faulted, 0 of 2 with it.

### 17.1 Not verified

- The fix laid by a built installer: the hermetic suites build and lay it; no release installer with the row was run on
  a test copy here (the h2 re-take's live checks do).
- Which SQLite call inside `Database::BinaryIO::Load` walks the cursor (the backup-finish chain is read from the code
  shape, not from symbols) [I]; the fault and the cursor's owner are [C].
- Other EUI or VP Lua that leaves a statement open in the plain front end: a grep of the instance's Lua for
  `Query( ... )()` found only this line [C, 2026-12-03]; `GameInfo.X{...}()` single-row reads go through the
  ResultsCache and were not studied.
- An upstream pull request for the UI_bc1 line: not sent (D95, D346: nothing upstream unless asked).

## 18. The interface at the start of network and hot-seat games: #13803 (vaderkos); the % of projected yield modifiers: #13805 (azum4roll), with #13672 and #13735 (ticket 5287, D358, 2026-12-07)

Upstream pull requests #13803 (vaderkos, opened 2026-12-06 22:17 UTC, "Fixes #13802, #13777") and #13805 (azum4roll,
opened 2026-12-07 02:50 UTC, titled "more 5.5 fixes", one commit when taken), both open when taken, both by trusted
authors (D358, D386). Fetched read only into the ticket's own `--shared` clone `C:/c5-64bit-work/5287/cpd`
(`server/evidence/5287/clone_5287.sh`, from VoxPopuliTeam/Vox-Populi, D378; `fork_identity.py set` on it; the owner's
clone read only), 2026-12-07 07:1x EST: upstream master `525c91ea3`; `pr/13803` = `e1297faf3f4ca4301be167341e8d7dd2a325a43d`,
`pr/13805` = `5aa50b6f689d8ca86590fbb184402caf8de5423a`, one commit each on `525c91ea3` (GitHub: 1 commit each, files 2 and 1).
Nothing was sent upstream.

### 18.1 #13803, read line by line [C: `git show e1297faf3`; the DLL lines at Release-5.5]

Both `LoadScreen.lua` files ((2) Vox Populi `LUA/`, the non-EUI form; (3a) VP - EUI Compatibility Files `LUA/`, the EUI
form), +14/-4, the same change in each, in the handler of `Events.SequenceGameInitComplete`:

| Before (Release-5.5) | After (#13803) |
|---|---|
| single player: `Game.SetPausePlayer(active)`; every game: `WhenDeferredLayoutDone(CompleteGameInit)` | network or hot seat: `CompleteGameInit()` at once and return; single player: as before |

`WhenDeferredLayoutDone(fn)` calls `fn` at once when `Game.ContinueDeferredLayout()` answers false; otherwise it shows
"Preparing map: N%" and calls `Game.ContinueDeferredLayout()` from `ContextPtr:SetUpdate` every frame until it answers
false, then `fn`. `CompleteGameInit` in a network or hot-seat game calls `OnActivateButtonClicked()`
(`Events.LoadScreenClose()`): the interface shows only after it. The pull request's text: in network games the wait
sometimes never ended ("likely SetUpdate is hidden which prevents the event"), leaving a player with no interface
(#13802: the second player of a network game had none). `ContinueDeferredLayout` (`CvMap.cpp` 319) answers true while a
deferred layout is pending, the game core is executing or the last batch is not dispatched, and false after 600 s
(`MAX_LOAD_SCREEN_WAIT_MS`); with #13803 the deferred plots are laid out in game instead, through the EXE's own layout
call (`IsMapLayoutHeld`, which also sets `g_bInGameUiLoaded`) and `UpdateDeferredLayout` at the top of `CvGame::update`
(it sets the plot-data dirty bit while a layout is deferred) [C for the code; I that this finishes the layout in the
first frames, as the pull request says].

**The wait came with #13633** (`d1022016b`, vaderkos, 2026-10-03, "Lay out map graphics in budgeted batches so the
engine's event stream cannot overflow", merged 2026-11-23): it is in Release-5.5 and not in Release-5.4.8 [C: `git
merge-base --is-ancestor`]. 5.4.8's two files call `OnActivateButtonClicked()` straight from the handler in network and
hot-seat games [C], so 5.4.8 has no wait to remove.

### 18.2 #13805, and the two merged commits before it [C: `git show` of each; 5.5's database read for every key]

`(1) Community Patch/Core Files/Overrides/Includes/InfoTooltipInclude.lua`, `GetHelpTextForBuilding`, the "projected
yield modifiers when built" line (`TXT_KEY_PRODUCTION_BUILDING_PROJECTED_YIELD_MODIFIER`, shown in a city's building
tooltip when the city's modifier for a building differs from the building's own, for example through a policy's
`Policy_BuildingClassYieldModifiers`): `AddTooltipSimpleYieldBoostTable` (a yield amount, no `%`) ->
`AddTooltipSimpleYieldModifierTable` (the same with `bModifier`, which formats each yield as a modifier with `%`), and a
`;` after `local tProjectedLines = {}`. Release-5.5 and 5.4.8 both have the wrong call (5.5 line 4135, 5.4.8 line 4118).

Its parent file `6c8fbdde1` is not 5.5's (`33bc87d53`): upstream merged two commits on this file after Release-5.5, each
touching only this file:
- `b057c941145438d263bb6869e59a0a7e2454e840` (#13672, Hokath, merged 2026-11-30, "Fix EraUnitPromotions tooltip"): the
  unit tooltip's `TXT_KEY_PRODUCTION_UNIT_PROMOTION_FROM_ERA` gets its second argument, the era (5.5's text has
  `{2_Era:textkey}`, so 5.5 showed the line without its era).
- `e61b7008ae4428eb1d6ba8d096c9d1a347fbc94a` (#13735, azum4roll, merged 2026-12-05, "5.5 fixes"): the inquisitor's partial
  spread line reads `100 - INQUISITOR_CONVERSION_REDUCTION_FACTOR` (was `INQUISITION_EFFECTIVENESS`); the "buildings
  required to purchase/invest" lines only for a unit that can be bought (`HurryCostModifier ~= -1`) and with the unit
  option `MOD_BALANCE_UNIT_INVESTMENTS` (was the building option).
Every define, option and text key the three commits use is in Release-5.5's database (`INQUISITOR_CONVERSION_REDUCTION_FACTOR`
in `CoreDefineChanges.sql` line 62, the option locals in the file itself, the text key with `{2_Era}`) [C, `git grep`
at Release-5.5]. MC #34815 (2026-12-07 07:3x): take all three as an exact chain (option A; options B, a 3-way of #13805
alone, and C, a `left` row, not taken).

### 18.3 The route: four FIXES rows, no generator change [C: code; L: hermetic tests, 18.5]

| Pull request | Release-5.5 | Release-5.4.8 | Rule |
|---|---|---|---|
| #13803 `e1297faf3` | `(2) Vox Populi` `LUA/LoadScreen.lua` installed `f0e7272c...` -> fixed `3c6af670dfaf12d5f5ee187f802563e433b355dce2a013264990c2195a4ad9e9` (7,558 B); `(3a)` `LUA/LoadScreen.lua` `846b2520...` -> `69cb02aa3d0289a098fdd60b55c81e03f58dc1433aa8f14f802fec2897fdbdcd` (6,176 B) | no row and no `left` row: `INTRODUCED_BY[13803]` = (`d1022016b...`, 13633) | plain: the parent's files are 5.5's (`6c82c996a`, `1ef386571`) |
| #13672, #13735, #13805 | `(1) Community Patch` `Core Files/Overrides/Includes/InfoTooltipInclude.lua` installed `be7c49d2...` -> fixed `e6b47bf1c469111cb109d9229c3a0da6b49de4c33a322c325f69548da0db0c94` (243,370 B), commits `b057c9411,e61b7008a,5aa50b6f6`, pull requests `13672,13735,13805` | the existing `left` row (#13467's 14d16fa3d is not on 5.4.8's file), its text unchanged | plain, an exact chain: the fixed file is upstream's blob at `5aa50b6f6` byte for byte |

`tools/installer/vp_lua_fixes.py`: four `FIXES` rows; `INTRODUCED_BY[13803]`; `OPEN_PRS[13803]` and `[13805]` pin the heads
(#13672 and #13735 are merged, no pin); `PR_WORDS` "the missing interface at the start of network and hot-seat games"
(#13803) and "errors in unit and building tooltips" (the three, said once); `PR_AUTHORS` vaderkos, Hokath, azum4roll,
azum4roll (the notice names each by `notices.py`'s existing code: no change there). Regenerated with
`server/evidence/5287/gen_5287.sh`: **35 files** (was 32), every other row unchanged. A build clone needs `pr/13803`,
`pr/13805` and upstream master at or past `e61b7008a` (runbook 1.13, `tools/installer/README.md`), else exit 4 (the pins)
or 2 (a missing commit). In the mods form with EUI the copy has no `(2) Vox Populi/LUA/` folder at all (VP's installer
leaves it out with EUI) [L, c5h-55-d listing]: that row counts "not installed", as (3a)'s does without EUI. The game
folder's `UI_bc1/GameSetup/LoadScreen.lua` and `VPUI/GameSetup/LoadScreen.lua` and `UI_bc1/ToolTips/InfoTooltipInclude.lua`
are older copies the mod files override (no `WhenDeferredLayoutDone` in them) [C]; no row.

### 18.4 For 5295 (#13809, `VPUI/FrontEnd/LoadMenu.lua`) and later takes

The mechanism needed nothing new here: a `FIXES` row per commit in chain order, `OPEN_PRS` for an open head,
`PR_WORDS` and `PR_AUTHORS` per pull request, `INTRODUCED_BY` when an older release lacks the fixed code, regenerate,
`--check`, the four installer suites. Two things to check first for any new row: (1) the parent file against each
release's (`server/evidence/5287/inspect_5287.sh` is the template: blobs per release, the commits on the file since the
release); where upstream merged other commits on the file since the release, read them, check their keys against the
release's database and ask the MC whether to take them as a chain (this ticket's option A) rather than a `left` row; (2)
the file's path: `split()` handles only the four mod folders, `own_split()` the one game-folder file of
`vp_own_fixes.GAME_FILES`. **#13809's `VPUI/FrontEnd/LoadMenu.lua` is outside both** (the repository's `VPUI/` folder,
which VP's installer puts in the game folder under `Assets/DLC/VPUI`). **Done by 5295 (2026-12-07, MC #34915): the
`GAME_ADDED` rule and an added-file row, section 19.** (Was, at 5287: "today the generator refuses it (exit 4); 5295
needs a generator change or a `LEFT_OUT` entry, and the MC's ruling on writing that game-folder file".) The live driver `server/evidence/5287/drv_5287.sh` (a released installer laid, the table's files
swapped by SHA-256 between the release's and the fixed bytes, checked against `vp_lua_fixes.tsv`; no TEST installer
build) is reusable for any row of the mods form: change its `FILES` list.

### 18.5 Hermetic test results [L, 2026-12-07 08:12-08:32, workstation, through testrun + `quietlock.py run`]

`server/evidence/5287/suites_5287.sh` (C5_VP_CLONE = the ticket's own clone): `test_vpfix_build.py` 26 OK (the new
rows, pins, authors, words, the unchanged 5.4.8 `left` row), `test_vp55.py` 11 OK (the checks page names #13672 ...
#13805, "up to 13 Lua files"; the switch off keeps the eleven upstream files), `test_vpfix.py` 37, `test_vpui.py` 13,
`test_install_removal.py` 74, `test_vp_own_fixes*.py` 7 + 7 + 6, `tools/harness/tests/test_installer.py` +
`test_safety_static.py` 122 passed, `negative_control.py` PASS, `vp_lua_fixes.py --check` up to date (35 files); no
skips (`server/evidence/5287/live/suites.txt`). Tests changed: `test_vpfix_build.py` (counts 32 -> 35, the 5.5 row
list, a block per pull request) and `test_vp55.py` (the PR list, the row lists, the two word sentences);
`install_stub.iss` needed nothing.

### 18.6 Live on a test copy [L, 2026-12-07 08:12-09:00, c5h-55-d, VP 5.5 mods form with EUI, EXE 26577625]

MC's placement #34841 (plain GAP). `server/evidence/5287/drv_5287.sh`: 0.1b7h1's own installer (`b28b9ef0...a380`)
laid (`run_installer.py`, exit 0; its own 8 of 10 VP Lua rows placed) and removed at the end; the three files of this
ticket swapped by SHA-256: arm A = Release-5.5's (what the copy and 0.1b7h1 have), arm P = the table's fixed files. In
this form the copy has no `(2) Vox Populi/LUA/` folder: the EUI file `(3a) .../LUA/LoadScreen.lua` is the one in effect.
Four new games, Tiny Continents, quick, Prince, two AIs, no city states, front-end Lua (5093/5116 assets plus
`hotseat.lua` for `hotseat=2`: game type `GAME_HOTSEAT_MULTIPLAYER`, slots 0 and 1 human seats, started by
`Events.SerialEventStartGame` without the staging room; `PreGame.IsHotSeatGame()` true in game). The load screen was
polled every 2 s through `frontend.py ingame` and never clicked in hot seat; `hud.lua` read the state; results in
`server/evidence/5287/live/`.

| Arm | Load screen | After it | `Game.GetDeferredLayoutProgress()` |
|---|---|---|---|
| A-SP (5.5's files) | Continue shown at +98 s, paused by player 0 | click -> in game, unpaused | 0/0 |
| A-HS | closed by itself at +94 s | the hand-over screen ("Next Player's Turn!", Seat 1); Continue -> unpaused, InGame, TopPanel, WorldView, UnitPanel, MiniMapPanel not hidden | 0/0 |
| P-HS (#13803) | closed by itself at +94 s | the same | 0/0 |
| P-SP | Continue shown at +92 s, paused by player 0 | click -> in game, unpaused | 0/0 |

- **#13803:** a hot-seat game shows its interface at the start in both arms; single player is unchanged (it still waits
  for the Continue click). **No difference between the arms on this route [L]:** with the patch on, nothing is deferred
  at the load (0/0 in every arm), so 5.5's `WhenDeferredLayoutDone` calls `CompleteGameInit` at once and the two files
  take the same path. The case the pull request fixes (a pending deferred layout in a network or hot-seat game whose
  load screen's `SetUpdate` never fires, #13802) was not reached; that the fix removes it is [C] from 18.1, not seen
  live. Hot seat on the patch had never been run before (`../06-tooling-and-workflows/idea-0400-hot-seat-hi.md`):
  two hot-seat starts on 0.1b7h1, server drawing (`render.log` terrain HIDDEN -> OK), 0 Lua errors, no box.
- **TRAP [L]:** `cli.py shot` pictures of this run show the world without any interface, in single player after the
  click too: they are not evidence of a missing HUD; the Lua state is.
- **#13805** (single-player arms; `tooltip.lua`: POLICY_MEDIA_CULTURE granted, the capital's BUILDING_STADIUM, its own
  culture modifier 0, the city's 20; `GetHelpTextForBuilding(..., bShowProjectedYields)` read in the WonderPopup and
  CityView Lua states): A "Projected yield modifiers when built: +20 [ICON_CULTURE]", P "... +20% [ICON_CULTURE]". The
  first pick was POLICY_WORKERS_FACULTIES in the ProductionPopup state, then MEDIA_CULTURE in the others: the
  `GameInfo` table's iteration order differed between Lua states of one game [L], so the script now takes the smallest
  key (both arms used the same pick).
- 0 Lua runtime errors in all four games. Restored: installer removed (exit 0), DLL `fd2fc01f`, config.ini,
  VP64Options.ini and vpproxy.ini absent as at rest, the three Lua files at rest by hash, 62 autosaves restored and
  verified (2 new autosaves moved to the work folder), `provision.py verify --quick` ok, claim released.

### 18.7 Not verified

- #13803's own case live on our side: a network or hot-seat game with a pending deferred layout (larger maps, or the stock 32-bit
  route, where `IsMapLayoutHeld` defers; not on this patched Tiny route). Not tried by us: a stock arm, a network game, a
  second human's view. (2026-12-08: upstream's tester covered the network case on stock, see 18.8.)
- Hot seat started through the staging room (`Matchmaking.HostHotSeatGame`), the hand-over to the second seat, and a
  hot-seat load: not run (this run started by front-end Lua and stopped at seat 1's first turn).
- The 5.5 non-EUI form's `(2) Vox Populi/LUA/LoadScreen.lua` live (absent in the EUI copy); the modpack form; the rows
  laid by a built installer of this branch (the hermetic suites build and lay them).
- The two merged commits #13672 and #13735 live (their tooltip lines); read [C] only.


### 18.8 Upstream's own test of the merged #13803 (2026-12-08)

Upstream merged #13803 on 2026-12-08 01:38 UTC with head `e1297faf3`, the head our rows pin; merge commit `fd36a340b`
[C: GitHub API, 2026-12-08 04:2x EST]. The upstream tester JohnsterID reported on the issue thread (relayed by the fork
watcher, 2026-12-08 03:49 EST) [L, theirs, stock 32-bit game, not ours]:
- With both changed LoadScreen.lua files and EUI: the interface appears at once for both players after a resync and
  after loading a saved network game; no desyncs; hot seat fine.
- Without the change, loading a saved network game alone reproduces the missing interface for the joining player (#13802).
- Correction to "laid out at once": on a dense map the deferred layout is not finished in the first frames. A Small map
  with farms and roads on nearly every plot ran at about 2 fps for a bit over a minute after the interface appeared;
  the event stream stayed at or below 12 %. So #13803 moves the wait into the game; it does not shorten it.
- #13777's crash one turn after a rejoin was not reproduced and is not explained by #13803; the tester suggests it stays
  open or gets its own issue.

For us: nothing changes in the rows (same head). A VP64 player on a dense map may see the same low-fps minute after a
network load; not measured on the 64-bit route, where the layout is not held (18.7).

## 19. The load menu refuses a save whose mods are not active: #13809 (JohnsterID), a file ADDED to the game folder (ticket 5295, D358, MC #34915, 2026-12-07)

Upstream pull request #13809 (JohnsterID, trusted, opened 2026-12-07 10:48 UTC, "Don't load a save whose mods are not
active", open when taken). Fetched read only into the ticket's own `--shared` clone `C:/c5-64bit-work/5295/cpd`
(`server/evidence/5295/clone_5295.sh`, from VoxPopuliTeam/Vox-Populi, D378; `fork_identity.py set` on it; the owner's
clone read only), 2026-12-07 09:4x EST: upstream master `525c91ea3`; `pr/13809` = `5b596238ae2ae6370b9526dabec5ed8c849f7d46`
(the newest head at the take; GitHub: 2 commits, 1 file, +784). Nothing was sent upstream.

### 19.1 The two commits [C: `git show`; the game's file compared by git blob hash]

- `c629229e82fce4f59f08226f00247f65e16752f1` "Add the game's load menu to VPUI, unchanged": adds `VPUI/FrontEnd/LoadMenu.lua`,
  git blob `0951d26e`, the same blob as the game's own `Assets/UI/FrontEnd/LoadMenu.lua` (c5h-55-d's install copy,
  `git hash-object`). No Release (5.4.8, 5.5) and not upstream master has the file; neither `UI_bc1` nor `VPUI` has any
  `LoadMenu` at 5.5 [C, `git ls-tree`; the c5h-55-d listing].
- `5b596238a` "Don't load a save whose mods are not active" (+55/-1): a global `GetInactiveModsTooltip(savedMods)`:
  counts the mods of the save the game would look up (all of them when an active mod that affects saves is missing from
  the save or older than its `MinCompatibleSaveVersion`; else the save's mods less the active ones it has); under 2
  look-ups it answers nil (the game's own activation handles one mod: scenarios, CP-only saves, saves without mods);
  else a tooltip `TXT_KEY_MODDING_ERROR_SAVE_INCOMPATIBLE_MODS` (only with another active mod) +
  `TXT_KEY_LOAD_MENU_REQUIRED_MODS` + up to 10 `[ICON_BULLET] title (v. N)` lines. `SetSelected` uses it, for single
  player and hot seat only, when the game's own `CanLoadSaveResult` has no error, and `StartButton:SetDisabled(tooltip ~=
  nil or ...)`. `OnStartButton` calls `collectgarbage()` first, in single player and hot seat: "closes the queries left
  open by SetSelected, or the game can't change the database when it switches mods" (the database queries' Lua objects
  are finalised, which ends their statements; the same class as 17's K53 and 0184) [C for the code; the finaliser
  behaviour I]. Both text keys are base game's (`CIV5GameTextInfos_FrontEndScreens.xml`) [C], so the front end with no
  mod active has them.
- It answers our K52 (`../06-tooling-and-workflows/known-crash-causes.md`): a VP save loaded from the plain main menu's
  LOAD GAME activates only (1) Community Patch and crashes (stock) or ends the server (patch on). With #13809 that
  save's Load Game is greyed out. Not covered (the pull request says so): quick load, replays, CP-only installs (no
  VPUI), another mod's own `LoadMenu.lua`.

### 19.2 Where the file goes, and the MC's ruling [C: VPSetupData.iss at Release-5.5; MC #34915]

VP 5.5's installer copies `VPUI\*` to `<game folder>\Assets\DLC\VPUI` for every VP component (not CP-only) and its
`[InstallDelete]` wipes `Assets\DLC\VPUI` (and `UI_bc1`) on every VP install or uninstall. `VPUI_0/1/2.Civ5Pkg` list
`<Directory>FrontEnd</Directory>` in their skins, so a `LoadMenu.lua` there replaces the game's own by name before any
mod is active, in both forms (mods and modpack). Before 5295 the VP64 installer wrote into the game folder only in the
modpack form (the pack under `Assets\DLC`) and, in both forms, the one file of 17 (`UI_bc1\GameSetup\PopulateUniques.lua`,
MC #28561); it never created a file there. MC #34915 (09:5x): option (a), narrow: exactly one ADDED file, Release-5.5
only (no 5.4.8 row), placed only when the VP DLL is a table one, the VPUI folder exists and the target is absent; our
hash = already done, any other file left with one line; removed only on our hash; the VPUI page names the second
game-folder file. Options not taken: a `LEFT_OUT` row (K52 stays reachable until VP's next release), a mod-folder copy
(does not run: the target case has no mod active), a change of the game's own `Assets\UI\FrontEnd\LoadMenu.lua` (a
Steam file).

### 19.3 As built [C: code; L: hermetic tests 19.4]

- `vp_lua_fixes.py`: `GAME_ADDED = {'VPUI/FrontEnd/LoadMenu.lua': ('Release-5.5',)}`; `added_row()`: for a release it
  names, a `file` row with installed hash `-` (`ABSENT`), only when the release has no such file, the chain starts from
  no file (the first commit's parent has none) and each later commit's parent is the file so far (the plain rule from
  nothing; `APPLY_ON_TOP` refused); the fixed file = upstream's blob at the last commit, CRLF form. Any other release: a
  `left` row ("MC #34915: added to the game folder for Release-5.5 only"). Two `FIXES` rows, `OPEN_PRS[13809]` pins
  `5b596238a`, `PR_WORDS[13809]` "the crash of a save loaded while its mods are not active", `PR_AUTHORS[13809]`
  JohnsterID (the notice names him by `notices.py`'s existing code). Regenerated (`server/evidence/5295/gen_5295.sh`):
  **36 files** (was 35): `file Release-5.5 VPUI FrontEnd/LoadMenu.lua - cb4ee6287133ad1b10a6850580734a92f536029c3f0cdf5f0868dcce682d0319
  27718 c629229e8...,5b596238a... 13809 -` and `left Release-5.4.8 VPUI FrontEnd/LoadMenu.lua`. A build clone needs
  `pr/13809` (runbook 1.13; `tools/installer/README.md`).
- `build_installer.py` `stage_vpfix`: a row with installed hash `-` must be a `GAME_ADDED` path and not an own fix, and the
  release must have no such file (else refused, exit 4); the fixed file is checked by hash as any row.
- `install.iss` `P64PlaceVpFixes`: a `VPUI\` row: only `VPUI\FrontEnd\LoadMenu.lua` with `-` (any other VPUI row is left
  and named "a file of the game folder that the installer does not change"; `-` on any other row is "a line not
  understood"); no game folder or no `Assets\DLC\VPUI\FrontEnd` folder: "not installed"; target absent: placed
  (`P64PlaceFile`, checked by hash) and recorded as a `vpfix` step with H1 `-`; our hash there: "already fixed"; any other
  file: left with one `vpfix left (a file the installer did not put there: another mod's or a newer Vox Populi's)` line in
  the log and `vpproxy.ini`. The summary adds "(N of them added: Vox Populi has no such file)". `P64Revert`: a `vpfix`
  step with H1 empty is deleted only when its hash is still ours AND the proxy holds VP's place (as a replaced file:
  after a VP update a file of that name is the new VP's); absent = "already gone" (VP's reinstall wipes VPUI); any other
  hash left. The removal's backup pre-check skips it (no backup). The record format is unchanged.
- `patch64.iss` (the VPUI page and the checks line): "This installer does not change that folder, except that its Lua
  fixes may add one file to it, VPUI\FrontEnd\LoadMenu.lua (Vox Populi's fix of the load menu), where there is none. The
  only other file of the game folder it may change is EUI's ... PopulateUniques.lua, ...".

### 19.4 Hermetic test results [L, 2026-12-07 09:48-10:2x, workstation, through testrun + `quietlock.py run`]

`server/evidence/5295/suites_5295.sh` (C5_VP_CLONE = the ticket's clone): `test_vpfix.py` 61 OK (24 new,
`VpGameFolderAdd` in both forms: added and deleted by hash, already fixed kept, another file left, no VPUI folder, no
game folder, another VPUI row never written, changed after the install left, VP changed over the patch leaves it, VP's
reinstall removed it, a fault at every step rolled back, update keeps it, update with the box off takes it away);
`test_vpfix_build.py` 31 OK (the committed rows, pins, words, author; `GameAddedTest`: the added row, the `left` row,
refused when the release has the file, refused when the chain does not start from no file, refused without the rule);
`test_vp55.py` 11 OK (the real build stages the added file from the clone; the checks page: "... and the crash of a save
loaded while its mods are not active (pull requests ... #13805 and #13809) ...: up to 14 Lua files of Vox Populi 5.5");
`test_vpui.py` 13 OK (after its text expectation was updated: TRAP, the VPUI page's sentence is asserted in two places
there); `test_install_removal.py` 74, `test_vp_own_fixes*.py` 7 + 7 + 6, `tools/harness/tests/test_installer.py` +
`test_safety_static.py` 122 passed, `negative_control.py` PASS, `vp_lua_fixes.py --check` up to date (36 files).

### 19.5 Live: not run [L for what happened, 2026-12-07 11:13-11:22, c5h-55-d, VP 5.5 mods form with EUI, EXE 26577625]

Plan (`server/evidence/5295/drv_5295.sh`, dry OK; MC GAP #34923, desk gate clear 11:13): a CP-only Tiny new game on VP's
own DLL to make a CP-only save, then 0.1b7h1's installer, the added file swapped by SHA-256 (arm A absent, arm P the
table's file), the plain main menu's LOAD GAME with a REL55-TINY_0008 copy (Load Game enabled in A, greyed with the mods
tooltip in P) and the CP-only copy (loads in P), and MODS > NEXT > LOAD in P. What happened: rest and the 62-autosave
snapshot taken; the CP-only start (`prep_new.py ... "cp"`, the patch off) raised the EXE's **`Texture Load Error`
`Unable to load texture [DC45_WorkerPlanner.dds]` [OK]** box at 11:17:45, before the game started. It is the runbook's
known trap (runbook, the leader-screen paragraph: on an EUI instance a load without the EUI compatibility mod (3a) shows
it every time, because only (3a) carries the texture CP 5.5's `WorkerPlanner.lua` asks for); a stock VP 5.5 box, not the
patch's and not #13809's (MC #34954). The plain `cli.py dismiss --button OK --requested-by MC` refused it (exit 2: "the
settled-save check needs a human-turn check"; no game had started), the coordinator-override path was not taken (MC
#34959), and the plain `cli.py stop` refused too (exit 2: a dialog is open). The instance was left running on the box
under the claim for the MC (#34962). **TRAP for the next live run of a CP-only save on an EUI instance:** the box comes
before the game starts, where only a coordinator's override can press it; make the CP-only save on an instance without
EUI, or plan the override with the MC before launching. No arm of #13809 itself ran: its behaviour is [C] from 19.1
and the installer route [L] only in the hermetic suites (19.4).

### 19.6 Not verified

- Both behaviours live: the greyed Load Game with its tooltip for a VP save in the plain main menu, and a CP-only save
  loading from the plain main menu (the `collectgarbage()` change). Re-run: `drv_5295.sh` on an instance without the
  box's cause (a non-EUI copy for the CP-only save), or with the MC's override planned; the VP-save arms need no CP-only
  save.
- The added file laid by a built installer of this branch on a real game folder (the hermetic suites lay and remove it
  in fixture trees with the real `install.iss`).
- That the `collectgarbage()` call closes every query `SetSelected` leaves open (the finaliser path) [I]; the modpack
  form (no `Modding` activation; the function answers nil there [I]); hot seat's load list; 5.4.8 (not taken, MC #34915).

### 19.7 Vox Populi 5.5.1: #13827, the re-submission (ticket 5381, D223, MC #37589, 2026-12-09)

Upstream merged #13809 after the 5.5.1 tag (`ba471a65e`, 2026-12-08 20:28 UTC) and reverted it a minute later (#13821),
so 5384 left it out of 5.5.1 (`DROPPED`, MC #36791). JohnsterID re-submitted it as #13827 (head `7151a94eb`, three
commits on upstream master `30c62b947`); the revert was for luacheck warnings only. The installer takes #13827 for
Release-5.5.1 (`RELEASES_OF`), and 5.5 keeps #13809. What the three commits are, and the check that the change from
`5b596238a` is lint only: `../06-tooling-and-workflows/installer-notes.md` 27.

## 20. Database XML through the same route? #13818's three XML files: no rows (ticket 5372, D358, MC #36156, 2026-12-08)

Upstream #13818 (espionage duration texts) changes one DLL line and three of VP's database XML files; its DLL half and
the dependence between the halves are in [upstream-dll-takes.md](upstream-dll-takes.md) section 17. Evidence
`server/evidence/5372/` (`xmlform.log`, `md5check.log`, `inspect.log`). The MC chose route (a) (#36156): **no installer
rows for XML**; the DLL line waits for the VP release that carries the XML. Recorded here for the next take that
changes VP's database files.

- **The generator lays `.lua` only today** [C: `tools/installer/vp_lua_fixes.py` 375-376, 437-438, 478-479: "only .lua
  files are handled (their installed form is CRLF)", exit 4]. *Updated 2026-12-12 (ticket 5535):* an upstream row may
  now also be one of the UI layout files named in `UPSTREAM_UI_XML` (only `(2) Vox Populi/LUA/LoadScreen.xml`, for
  #13841; loaded through the VFS, `import="1"`, not a database file); database XML is still refused, so this section's
  route (a) stands ([installer-notes.md](../06-tooling-and-workflows/installer-notes.md) section 31).
- **The installed form of a database XML file is the same rule as Lua's** [C, `md5check.log`]: Release-5.5's
  `.gitattributes` has `*.xml eol=crlf` (and `*.sql`); the three blobs are LF only (0 CR bytes), and the MD5 of each blob
  with every LF turned into CRLF equals the md5 its `.modinfo` lists (`NewEventTables.xml` `641EE123...` in CP v152,
  `NewCityEvents.xml` `277F26C4...` and `Events/NewEventText.xml` `EBE63ADA...` in VP v17); the raw blob's MD5 does not.
  So allowing `.xml` in the four mod folders is a small generator change (the CRLF rule and the refusal of a blob holding
  a CR carry over). (A trap met here: Git Bash's `grep -c $'\r$'` counted every line of these LF-only blobs as CRLF;
  count CR bytes in Python.)
- **It would reach the mods form only** [C for the files; I for the import]: the files are loaded by `<UpdateDatabase>`
  actions of the `.modinfo` (CP v152 line 840; VP v17 lines 1452 and 1615). In the modpack form the game's database is
  the Modpack Maker's snapshot (`Override\CIV5Units.xml`, the whole database; `Override\CIV5Units_Mongol.xml`, the text
  tables; `../06-tooling-and-workflows/installer-notes.md` 14.1); the copies under the pack's `Mods\` are not imported, as
  the package file has no `UpdateDatabase` actions [I]. A replaced XML file there changes nothing, so a modpack player
  would get a DLL line without the text it needs. Whether the game re-imports a replaced XML file in the mods form at the
  next mod activation (no stale cache) was not checked live.
- **Other weights against XML rows** [I]: a database row that changes a game rule (`Expires` on Arson Docks) through the
  installer makes the patched mods form's rules differ from an unpatched VP of the same version (multiplayer with an
  unpatched player, and the modpack form); a text-only file does not.
- **When a later take needs XML rows** (smallest route, not built): allow `.xml` (and `.sql`) in the four mod folders
  with the Lua CRLF rule; text-only files first; name the modpack form as not served on the finished page; one live check
  in the mods form that the changed text shows after the install (a fresh mod activation), and one that removal restores
  it.

### 20.1 The out-of-sync chat line (`TXT_KEY_VP_MP_WARNING_DESYNC`): a row on VP's text file would not reach a multiplayer game (ticket 6047, 2026-12-23 13:49)

Asked: VP's own out-of-sync chat line names VP's issue page; in VP64 installs it shall name VP64's (D337). Read only,
nothing built or run.

- **Where the text lives** [C]: `(1) Community Patch/Database Changes/Text/en_US/CoreNewChatMessageText.xml`, loaded by an
  `<UpdateDatabase>` of the `.modinfo`; database XML, not in the DLL, English only (no other file of the release has the
  key). Release-5.5.1, installed form (CRLF, 1,848 B) SHA-256 `0729fb02...a2ad`, equal on c5h-551-mpk. The DLL sends it with
  `sendChat` to everyone at the turn's end (`CvGame.cpp`, `isDesynced()`). No placeholder. The link is
  `https://github.com/VoxPopuliTeam/Vox-Populi/issues` in 5.5.1, `.../LoneGazebo/Community-Patch-DLL/issues` in 5.4.8, 5.5
  and the source at the x64 pin 197833007.
- **Siblings with the same link** [C]: `TXT_KEY_VP_EVENT_STREAM_NEAR_FULL` and `..._OVERFLOW` (placeholders `{1_Num}`,
  `{2_Num}`). VP64 never sends them: in the server build (`VP_OUT_OF_PROCESS`) `Exe::TryReadLocalMachineEventStreamStats`
  answers `REASON_UNSUPPORTED_EXE` or `REASON_BIN_HOOKS_OFF`. The two other `TXT_KEY_VP_MP_WARNING_*` lines have no link.
- **The generator refuses the file today** [C]: an own fix takes `.lua` in the mod folders and the names in `GAME_FILES` and
  `MYGAMES_FILES`; an upstream row also `UPSTREAM_UI_XML`. Letting this one name through would be small.
- **But it would serve the mods form only, and supported multiplayer is the modpack form (D398).** There the text comes from
  the Modpack Maker's dump: `Override/CIV5Units_Mongol.xml` of c5h-551-mpk and -mpk2 (7,316,706 B) holds the key as a
  `<Replace>` row with VP's link [C, the files]. That a modpack game does not read the mod folder's database XML: seen live
  for `NewCustomModOptions.xml` (`mp-oracles.md` 3.9, ticket 5750) [L]; for this text file [I]. The dump is made on the
  player's machine, so it has no hash to be exact about; the installer cannot patch it under the exact-file rule.
- **Not a way out:** a row in `My Games/.../Text/VPUI_tips_en_us.xml` (5476's file). Its order against the modpack's
  `Override` is not known, and in the mods form VP's plain `<Row>` insert would meet a tag that already exists [I].
- **The way taken (MC #57667; written 2026-12-23 13:59, built and unit-tested the same day):** `EngHook_ICvEngineUtility4_sendChat` in
  `proxy/src/proxy_desync_line.cpp`, found by the generator by its name. *Replaces "proposed, not built", same day.*
  - It compares the WHOLE text with VP's sentence as Release-5.5.1, 5.5 and 5.4.8 have it (three constants), white space
    around it left out: the Modpack Maker's dump has line ends and tabs around the text; whether the EXE trims them is not
    known. Equal: VP64's words go to the generated call with the same target and player. Everything else goes on with the
    argument bytes as they came: no copy, no lock, no log line. One line in vpproxy.log at the first replacement.
  - Languages [C]: only `Language_en_US` has the key in all three releases. A translated or changed sentence does not match
    and stays VP's.
  - A player's typed chat, quoting the sentence or not, is the EXE's own and does not come through the DLL's `sendChat` [C:
    the hook sits on the server-to-EXE call only].
  - **Who sees which text:** the text itself travels. The EXE's log of the receiving machine has it in the line
    `NetChat : Player N said "<text>"` [L, 5303 S8, `multi-client-on-one-machine.md`]. So every player sees the words of the
    machine that found the difference: VP64's words also on a machine without the hook, and VP's words on a machine with the
    hook when the sender has none (an older build; such lobbies are not supported, D398).
  - The words (188 bytes; the EXE cuts at 255, markup included [C, the comment at `SendChatLines` in the DLL's `CvMap.cpp`]):
    `My game is out of sync. If this line comes back, the host can press Force Resync. Please report it with a bug report zip: [COLOR_CYAN]https://github.com/VoxPopuliTeam/VP64/issues[ENDCOLOR]`
  - `tools/mp/oracles/gamesigns.py` names both wordings `desync warning` (`VP64_CHAT`; a test holds it equal to the proxy's).
  - Tests: `proxy/tests/desync_line/test_desync_line.py` (14 of 14 with planted faults and ASan, `server/evidence/6047/README.md`). Not shown live yet: ticket 5441.

## 21. An own fix of Community Patch's research panel: no refresh while it is hidden (ticket 5415, 2026-12-10)

The cut that ticket 5034 measured and ticket 0750 proved equal live on VP 5.4.8
([ui-lua-lock-holds.md](ui-lua-lock-holds.md) 7.3, 7.4, 7.6), shipped by section 9's route for **Release-5.5.1 only**
(D407). MC #38867 (2026-12-10): the route and the existing box as the option are approved; the owner's own yes comes
before the merge, as for `UnitPanel.lua` (D330, D341).

### 21.1 The change [C: the generator's table; hashes]

- Own fix `techpanel-hidden` in `tools/installer/vp_own_fixes.py`, two exact edits of `(1) Community Patch/Core
  Files/Overrides/TechPanel.lua`: the refresh body is renamed `RefreshTechPanel`, and a new `OnTechPanelUpdated` marks a
  refresh pending while `ContextPtr:IsHidden()`; a show-hide handler refreshes once when the panel is shown.
- Release-5.5.1's installed file is the file 0750 worked on: SHA-256 `5efa5495...2769`, 6,604 B, read on the copies
  c5h-551-a (mods) and c5h-551-mpk (modpack, under `VP_MODPACK/Mods/`). The fixed file is **0750's candidate, byte for
  byte**: `03e22fdd9e817df86f2b183742b678d710096b3660e0ae54bddd8e1704276dc4`, 7,034 B.
- `vp_lua_fixes.tsv` gains one `file` row (40 in all). `TechPanel.lua` is not one of the Modpack Maker's `UI\` copies, so
  the modpack form has one copy of it.
- The option is the installer's box for the Vox Populi files (`/VPFIXES=0` in a silent run), ticked by default. It covers
  all of them together: this file cannot be unticked alone.

### 21.2 Where the panel is not the same [C: the release's file; L: the offline test, Lua 5.1 with stand-ins]

0750's 20 live steps did not reach these two states. The release's refresh does not set everything it draws, so what is
left over from an earlier refresh can show, and the fixed file has skipped the hidden ones:

- **The round icon, for a player with neither a current research nor a last acquired tech.** The refresh then leaves
  `TechIcon` as it was. Hidden refresh for player 0 (with a research), active player changed to player 1 (no tech at
  all), panel shown: the release shows player 0's icon on player 1's panel, the fixed file shows no icon. The next
  research makes them equal. One player starting a new game is equal.
- **The icon's right click for an observer during a city-state's turn** (no active player): the refresh returns before
  it sets the two techs the click looks up, so the Civilopedia entry can differ.

Not modelled: a change of the game's data that has not raised its `SerialEventGameDataDirty` yet when the panel is
shown. The fixed file then reads the newer state a moment before the release's file would [I].

### 21.3 Tests

- Offline `[L, 2026-12-10, workstation]`: `tools/installer/tests/test_vp_own_fixes_techpanel.py`, 8 of 8. Both whole files
  run on the same 200 random orders of 60 events (research, progress, dirty events, show, hide, choice popup, active
  player, an observer's AI turns), with the show-hide handler called on a change only and on every `SetHide`: the same
  panel at every shown step. 26 dirty events while hidden: 26 refreshes in the release's file, 0 in the fixed one, then 1
  on show. 4 of 4 mutations caught. The two states of 21.2 are pinned by tests of their own.
- The installer suites `[L, 2026-12-10 15:39-15:52, workstation, one plain GAP, 0136 #39051/#39109]`:
  `perf/evidence/5415/suites_5415.sh` (C5_VP_CLONE `C:/c5-64bit-work/5381/fork`), 10 runs in 12 min 32 s: table check
  up to date (40 files); techpanel 8/8, actions 7/7, eui 6/6, vpfix_build 32/32, vp551 9/9, vp55 11/11, vpfix 61/61 (366
  s), vpui 13/13; `test_vp_own_fixes.py` 6/7 at first: its row count for `unitpanel-sort` had been stale on main since
  5384 added Release-5.5.1's copy (2 rows, 1 expected), as had one line of `test_vp_own_fixes_eui.py`; both corrected here
  (MC #38941, #39099) and both pass (7/7, 6/6). Neither failure came from this fix.
- **Live on VP 5.5.1 `[L, 2026-12-10 15:40-15:50, oldpc]`**: job `20261210-154001-d31c` (`submit5415.sh ident`, grant
  0136 #38929, END #39116), copy tb1-551, EXE build 4390913, beta 8's shipped files
  (`F:/c5-64bit-work/5381/deliverables/0.1b8/payload/std`, the release's options, `vp64helper on`), save
  `HI-0771-LC21B55-T200` (SHA-256 3a660ea8...9825), one launch per file, 0750's 20 steps in each
  (`perf/evidence/0750/drive0750.py`, `compare0750.py`). Installed `TechPanel.lua`: eager 5efa5495...2769, deferred
  03e22fdd...6dc4. **The 10 steps with the panel shown: 10 equal, 0 different** (s03-s08, s12, s14, s17-s19, compared by
  dump or by next frame); the hidden steps differ as designed (s00-s02, s10, s11, s16: the fixed file has not refreshed
  yet) and every show after them is equal; the probe step s19 shows the show-hide handler with `IsHidden()` already false
  at the show, as on 5.4.8 (ui-lua-lock-holds.md 7.6). After each launch the copy's file back by SHA-256, the backup's
  entries all equal or absent, provision verify rc 0. Job 10 min 4 s, exit 0. Both launches end with product_path code 5
  (98 and 100 LOUD lines, recorded): the same server render kinds in both arms (embarked-unit art `PlayerArtUnknown` and
  `AnimFailed`, deleted `Unit` instances read, the scene pass's tap line; unit-server-scene.md), none from interface Lua.
  Fetched to `C:/c5-64bit-work/5415/tb` (not kept).
- **Timing `[L, 2026-12-10 15:57-17:15 EST, oldpc]`**: job `20261210-155631-7486` (`submit5415.sh time`, grant 5415
  #39118, START/END on 0136), the same copy, files, options and save as the identity job; 12 launches, 6 a file, order
  turned each round (r01 eager first, then deferred-eager, eager-deferred, ...), 11 human turns each from turn 200 with a
  far research queued so no choice popup opens the panel, the first turn not counted (10 counted turns a launch, the
  panel hidden at the start and end of every one). `helper5415.lua`'s clock: t0 the end of the human turn, t1 the start of
  the next human turn, t2 its 60th frame; `refresh` = time inside the panel's tooltip and small-button functions in
  t0..t2. A launch's value is its mean over the 10 turns; Welch's 95 % interval (`analyze5415.py`, exit 0: same turns
  and same end state in all 12):

  | metric (per turn) | VP's file (eager), n 6 | fixed file (deferred), n 6 | deferred - eager, 95 % |
  |---|---|---|---|
  | turn t0..t2 | mean 10,957.7 ms, sd 43.1, median 10,965.0, 10,880.0-10,999.2 | 10,832.5, sd 60.9, median 10,814.7, 10,765.7-10,921.5 | **-125.2 ms [-194.1, -56.3]** (-1.14 %), detectable 68.9 |
  | AI phase t0..t1 | 8,263.5, sd 36.6 | 8,259.9, sd 55.5 | -3.5 [-66.1, +59.0], not significant |
  | after the AI t1..t2 | 2,694.2, sd 9.1, 2,678.5-2,705.5 | 2,572.6, sd 12.7, 2,556.1-2,589.6 | **-121.7 [-136.1, -107.3]**; every fixed-file launch below every VP-file launch |
  | panel refresh time | 316.9, sd 3.4 | 0.0 | -316.9 [-320.5, -313.3] |
  | panel refreshes | 4.5 | 0 | -4.5 |

  **Why the numbers moved** (the cost that moved is the `refresh` row): VP's file refreshes the hidden panel 4.5 times a
  turn for 317 ms of the EXE's main thread; the fixed file not at all. The AI plays in the server while the main thread
  is otherwise idle, so the refreshes made during the AI phase do not lengthen it (AI phase unchanged). About 122 ms of
  them run after the AI phase, when the human turn starts and before its 60th frame, on the path the player waits on:
  that stretch is shorter by the same amount `[L: t1..t2]`; which refreshes fall there is inferred from the split, not
  recorded one by one `[I]`. **Load:** `alone` true, no other job; the quiet tool marks the series NOT undisturbed: other
  processes 0.252 cores on average (limit 0.1; Defender `MsMpEng.exe` 570 CPU s, `svchost.exe` 358 s), with one Defender
  burst of about one core 16:31-16:34 inside launch r03-deferred, the slowest fixed-file launch (it works against the
  fix); available memory at least 4,812 MB. The interleaving spreads the background load over both arms. Per MC-B's
  grant condition (f), a disturbed series claims nothing on its own; the MC decides whether the player texts may name
  the saving. Until then no text claims a speed-up. Statistics logging as shipped in beta 8's options (not read
  separately) `[I]`. Fetched to `C:/c5-64bit-work/5415/tbtime` (not kept).

## 22. Trade Route Overview: the "Trade Routes Available" tab shows the "Your Trade Routes" list (ticket 5462, 2026-12-10)

A player's report through the owner (VP 5.5.1, turn 1,199, 40+ own cities, dozens of foreign and city-state cities):
on first switching to "Trade Routes Available" the tab lists what "Your Trade Routes" lists; with the filters only a
handful of rows show (the screenshot: 12 rows, origins Addis Ababa, Athens, Berlin, Lalibela, Marrakech, every filter
ticked except "Only for selected Unit"). Trade units still offer every route. This section is the cause, not a fix: a
fix waits for the MC's word.

### 22.1 Offline reading: the Lua, the DLL binding, the patch's codec [C, 2026-12-10, reading only]

- **The Lua is VP's, unchanged by the patch.** `(2) Vox Populi/Core Files/Overrides/TradeRouteOverview.lua` of
  Release-5.5.1 (the "Filters in Trade Route Overview" file, 964 lines) equals the copies' file with CR ignored; SHA-256
  `833c2743...413c` on both c5h-551-a (mods) and c5h-551-mpk (modpack). The patch ships no change to it.
- **How the tab fills** (`TradeRouteOverview.lua`): `TabSelect("AvailableTR")` (:408) first sets the highlight and
  `g_CurrentTab`, then calls `RefreshAvailableTR` (:442), which runs `SetData(pPlayer:GetTradeRoutesAvailable())`,
  `SortData()`, `DisplayData()`. `SetData` (:480) loops `for i,v in ipairs(data)` and only at its end sets
  `g_Data = data` (:507). **If `GetTradeRoutesAvailable()` returns nil, `ipairs(nil)` raises a Lua error inside
  `SetData`: `g_Data` keeps the list of the tab shown before ("Your Trade Routes", the tab the popup opens on, :952),
  `SortData`/`DisplayData` do not run, and the stack keeps that tab's rows under the Available highlight.** A filter
  click then calls `DisplayData()` (:387, :400) over that same old `g_Data` with the Available tab's filters: the
  player's own routes, a handful. Both symptoms of the report follow from one nil.
- **The DLL binding** `CvLuaPlayer::lGetTradeRoutesAvailable` (Release-5.5.1 `Lua/CvLuaPlayer.cpp:6705`) returns one
  table: a row for every own origin city x every non-barbarian living player's city x {land, sea} x each connection
  type that `CanCreateTradeRoute` allows, 25 fields per row (12 named keys plus 13 yields), two of them city objects
  (`luaEx_pushCity`). It never returns nil and has no row limit. At 5.5.1 it differs from the fork's master only in
  two initialised loop variables and `luaEx_pushCity` for `CvLuaCity::Push`.
- **The patch's codec has a size limit.** With the patch the DLL runs in the server; a UI Lua call crosses as
  `kRt_LuaCall` and each result goes through `EncodeTop` (`server/src/remote/srv_remote_lua.cpp:1702-1720`, the call's
  loop at :3528): a table is encoded into a scratch writer first and, when it is over `vpw::kLuaMaxBytes` =
  **4 MiB** (`proxy/include/vp_wire.h:316`), it is sent as `kLUnsupported` ("table over kLuaMaxBytes"), which the
  proxy decodes as **nil** (`proxy/src/proxy_lua.cpp:672-677`). The server logs the kind once per run
  (`remote: Lua codec: a table over kLuaMaxBytes cannot cross (sent as kLUnsupported, nil on arrival)`, :177; not
  LOUD) and counts it in `server-report.txt` ("values that could not cross"); the proxy only counts it on decoding
  (its log line, `proxy_lua.cpp:143`, is for values it encodes; corrected 2026-12-10 after 22.2, which found no proxy
  line). Stock has no such limit: the table is built in the EXE's own Lua state.
- **Bytes per row** (the encoder's rules: tag u32; number f64; string u32 length + `round4(len + 1)`; instance =
  tag + type name string + u64): the 25 keys 516 B, 21 numbers 252 B, two city names of about 8 characters 40 B, two
  city instances 48 B, the row's table header 8 B and its index key 12 B: **about 876 B a row**, so the limit is
  reached at **about 4,790 rows** (fewer with longer city names) `[C: arithmetic from the encoder]`.
- **Is 4,790 rows reachable?** The row count is not "routes worth showing": every own city pair in range counts twice
  for internal routes (food, production) and again for sea when both are coastal. 40 own cities give 1,560 ordered
  own pairs, so up to 3,120 land rows and as many sea rows from internal routes alone, plus 40 x every reachable
  foreign city for international ones. At turn 1,199 trade ranges are long, so a count above 4,790 is plausible
  `[I]`; the live repro (22.2) measures it.

Working cause `[C for the mechanism, I for the player's game until 22.2]`: **the patch's server refuses to carry the
result table of `Player:GetTradeRoutesAvailable()` because it is over 4 MiB; the EXE receives nil; VP's Lua errors in
`SetData` and the tab keeps the previous tab's rows.** Not VP's own bug: stock carries any size. Lua.log of such a
game should hold `bad argument #1 to 'ipairs' (table expected, got nil)` at `TradeRouteOverview.lua:498`.

### 22.2 Live: stock against 0.1b8 on one state [L, 2026-12-10 20:32-20:55 EST, workstation, c5h-551-mpk2]

Set-up: the test copy c5h-551-mpk2 (F:, VP 5.5.1 in the **modpack** form, EXE build 26577625), hidden through the
harness launcher, a watcher per launch; MC GO 0136 #39524, MC-B #39527, SLOT #39542-#39570. The save copy
`C5462-MPK-T0019` of `keep/vp55-saves/MPK55-STD-T0019` (SHA-256 `fefe04b7...`; Standard Continents, Aztecs, turn 20,
no city yet). No large late VP 5.5.1 save exists on the workstation in the modpack form, so the row count was built
by Lua instead: `evidence/5462/grow.lua` founds cities for the active player on a fixed grid around the settler
(`InitCity`, nearest rings first, unowned land only), gives every own city the first database building with
`AllowsFoodTradeRoutes` (Granary) and the first with `AllowsProductionTradeRoutes` (Mud Pyramid Mosque, chosen by
table order) so that internal rows exist, then calls `Player:GetTradeRoutesAvailable()` once and reports rows or nil.
Batches of 10 cities to 90, each followed by a measure-only call (`series.sh`); first-contact leader screens closed by
Goodbye between batches (`goodbye.sh`). Arm **stock**: the copy at rest (Release-5.5.1's `-ia` DLL `5b131612...`, no
patch). Arm **patch**: the 0.1b8 installer for VP 5.5.1 laid as a player does (proxy `38ddfd9a...`, composite
`07ba3837...`), the same calls in the same order. Driver `evidence/5462/drv5462.sh`; records
`evidence/5462/grow-stock.txt`, `grow-patch.txt`, `tro-reads.txt`, `patch-log-excerpts.txt`.

| own cities | rows, stock | rows, 0.1b8 | of which land / sea / international |
|---|---|---|---|
| 10 | 176 | 176 | 160 / 16 / 0 |
| 20 | 652 | 652 | 600 / 52 / 12 |
| 30 | 1,072 | 1,072 | 1,019 / 53 / 38 |
| 40 | 1,708 | 1,708 | 1,607 / 101 / 50 |
| 50 | 2,488 | 2,488 | 2,381 / 107 / 100 |
| 60 | 3,343 | 3,343 | 3,232 / 111 / 127 |
| 70 | 4,252 | 4,252 | 4,127 / 125 / 152 |
| 80 | 4,927 | **nil** | 4,789 / 138 / 163 (stock) |
| 90 | 5,794 | **nil** | 5,624 / 170 / 178 (stock) |

- **Equal counts below the limit, nil above it** `[L]`. The DLL builds the same list in both arms; the patch loses it
  whole between 4,252 and 4,927 rows. `server.log` (run `20261210-204539-40564-1`) at 169.993 s:
  `remote: Lua codec: a table over kLuaMaxBytes cannot cross (sent as kLUnsupported, nil on arrival)`;
  `server-report.txt`: `7 values that could not cross` = the 4 nil calls of the series and the 3 of the overview.
- **875 bytes a row, measured** `[L]`: `proxy-lua-calls.tsv` gives the function 23,966,632 bytes out over 19 calls on
  the core channel, 15 of them tables with 27,382 rows in all; less the 8-byte call header of each, the 32-byte
  refusal of each nil and the 8-byte table header of each table, **875.25 B a row** (city names 8.3 characters on
  average), against 876 estimated in 22.1. 4,252 rows = 3.72 MB passes; 4,927 rows = 4.31 MB is over 4 MiB
  (4,194,304 B). The limit in rows is about **4,790** at this name length.
- **The overview** (`tro_open.lua`, `tro_select.lua`, `tro_read.lua`, `tro_close.lua`; the tab chosen by `TabSelect`
  under `pcall` on the main thread, then once more by a posted mouse click on the tab, 0.4996 0.312), 90 own cities, no
  own trade route (so "Your Trade Routes" is empty):
  - stock: the Available tab holds **5,794 rows**, `pcall` ok; drawing them kept the main thread about 40 s
    (select 20:41:59, the next answer 20:42:44); the picture shows the list with all filters ticked. Stock's Lua.log has
    no line at `TradeRouteOverview.lua:498`.
  - 0.1b8: the tab highlight moves to Available, `g_CurrentTab = AvailableTR`, but `g_Data` is **the same table** the
    "Your Trade Routes" tab set (`table: 44A97250` before and after the mouse click); `DisplayData` does not run.
    `pcall` returned `TradeRouteOverview.lua:498: bad argument #1 to 'ipairs' (table expected, got nil)`; the mouse
    click wrote the same as a `Runtime Error` with `in function 'SetData'` to Lua.log. Both symptoms of the report.
- Pictures (Visual Checks feed, issue 5462, never committed): `stock-available` (pass), `patch-available` and
  `patch-available-click` (fail), `stock-yourtr`, two leader screens.
- **Cause [L]: the patch's server refuses to carry a Lua result table over 4 MiB and the EXE gets nil; VP's
  Trade Route Overview then keeps the previous tab's rows.** The player's game (40+ cities at turn 1,199, long ranges)
  is above the limit `[I]`: its row count was not measured (no copy of that save).
- Restored: installer removed (tree diff only `Logs\` and `cache\`), save copy removed by hash, autosaves equal to the
  snapshot (none written: no turn ended), the DLL and `config.ini`, `UserSettings.ini`, `GraphicsSettingsDX11.ini`
  equal to the rest record by SHA-256 (`VP64Options.ini` absent before and after), `provision.py verify --full` ok
  (16,067 files hashed), claim released, no monitor left.

### 22.3 Fix proposal (made as ticket 5469 with three changes, see 22.5; kept as written)

Corrected 2026-12-10 (5469): the constant went into the server (`srv_lua_result.h`), not `vp_wire.h`; the bound is
32 MiB, not 64; above it the reply is a named Lua error, not a nil. The memory bullet below was wrong: the proxy keeps
the payload's assembly buffer (22.5).

**Ticket proposal: "Lua results over 4 MiB reach the EXE as nil: raise the result limit" (server codec; p6 like 5462).**

- Cause to fix: `EncodeTop` applies `vpw::kLuaMaxBytes` (4 MiB, set in the design commit 145470ba0 of 2026-11-10, no
  measured reason recorded) to every top-level table, results included. The transport already carries large payloads
  (CHUNK messages, `ipc/PROTOCOL.md` 3.4; the writer's sanity bound is 1 GiB, `ipc/src/marshal.cpp:30`), and the proxy's
  decoder has no size check (`proxy/src/proxy_lua.cpp`, `Dec`), so the limit is the server's alone.
- Change: a separate, larger bound for results of `kRt_LuaCall` (and the sweep's replies, `SweepReplySink`), for
  example `kLuaMaxResultBytes = 64 MiB` in `proxy/include/vp_wire.h`, used by `EncodeTop` when it encodes results;
  arguments keep 4 MiB. No wire format change (the proxy reads what it gets), so no protocol version step `[C: reading]`.
  A result still refused above the new bound gets one LOUD line naming the function (today the line names no function
  and is not LOUD, so a player's report shows nothing).
- Touches: `server/src/remote/srv_remote_lua.cpp` (`EncodeTop` and its callers at the result sites), `proxy/include/
  vp_wire.h` (the constant), a codec test in the server's tests (a result table of about 6 MB crosses whole; one over
  the new bound is refused with the LOUD line), the runbook line, this section.
- Live check: this section's driver as is (`drv5462.sh` with a server build of the fix laid over 0.1b8, or the next
  beta): 90 cities, rows equal to stock's 5,794, the Available tab filled, no Lua.log error; time the tab against
  stock's about 40 s (with the patch each row's `SetData` and `DisplayData` calls cross the process boundary).
- Memory: a 6 MB payload and the decoded table in the 32-bit EXE are transient and small against the address space
  `[I]`; a 64 MiB bound would be the EXE's worst case and needs a look at the free block size before a release.
- Other callers that can hit the same limit (not checked here): every DLL Lua function that returns a list built from
  all cities or all plots, for example `Player:GetTradeRoutesToYou()`, `Player:GetTradeRoutes()` in very large games.
- No draft for VP: VP's file is correct for any list the DLL returns. An optional VP hardening (`SetData(data or {})`)
  would only hide the error.

### 22.4 Not verified

- The player's own save (not available): its row count, and that its tab is fixed by 22.3.
- The mods form (the arms ran on the modpack form; the Lua file and the codec are the same in both) `[I]`.
- Other DLL functions with large results (22.3) and how often players reach them.
- The fix itself: made as 5469 (22.5); live on the 90-city state PASS 2026-12-11 (22.5). Still not verified: the player's
  save, a result over the 32 MiB bound live (the named error and the LOUD line are unit-tested only), the mods form.

### 22.5 The fix (ticket 5469, 2026-12-10, impl-5469, branch task-5469-lua-result-bound)

**What changed [C: the code and its unit test].**
- `server/src/remote/srv_lua_result.{h,cpp}` (new): the reply body of a DLL Lua call (u32 status 0, u32 count, the
  values), used by `kRt_LuaCall` and by the sweep's per-value reply (`SweepReplySink`, `kRt_LuaSweep`). The server's codec
  (`EncodeValue`) is passed in as an `Encoder`, so the file depends on Lua, vpipc's marshal and `vp_wire.h` only and its
  test links it alone.
- **Bound for results: `SrvLuaResult::kMaxResultBytes` = 32 MiB** (33,554,432 B, inclusive). Arguments and every other
  value the server encodes (`EncodeTop`: `kRt_LuaIndex`, registration, engine-call arguments, the utility pushes) keep
  `vpw::kLuaMaxBytes` = 4 MiB. The constant is the server's: `vp_wire.h` is not touched, `test_wire_pin` passes unchanged
  (kWireProtocol 1, hash `6af80366bab26b25`), and the wire files are equal to beta 8's cut 56543afab, so a fixed server.exe
  runs beside 0.1b8's proxy.
- **Every table result is encoded into its own scratch writer and checked before anything of the reply is written.**
  Over the bound, the reply is a **Lua error** (status 1) instead of the results: `vp64: result <k> of <function> is <N>
  bytes, over the 64-bit patch's bound of 33554432 bytes for one Lua result, so it cannot reach the interface (server.log
  has a LOUD line; please report it)`. The proxy raises it in the calling script (`PushReplyBytes`, the path of any DLL
  Lua error), so the script stops at the call with that text in Lua.log, never with a nil that fails later (22.1's
  `ipairs` error at `TradeRouteOverview.lua:498`). D118: no silent degraded path.
- server.log: `remote: LOUD: Lua result over the bound: <function> (kRt_LuaCall|kRt_LuaSweep) returned a
  table of N bytes as result k, ...` once per function and run (the error reports quote server.log's last LOUD line);
  `server-report.txt`: `Lua: <n> results over the result bound of 33554432 bytes ... from <m> functions: <name> x<count>`.
  The function's name is looked up (`StaleCalleeName`, the names NameFuncs recorded) only on a refusal, so the hot path
  pays nothing; a call whose results hold no table writes them straight into the reply as before.
  (Corrected 2026-12-12 by the MC: the line no longer names its ticket, since player-facing texts carry no ids (D95; test_player_texts). It replaced "over the bound (ticket 5469):".)
- **Why 32 MiB and not 64 [C: reading `ipc/src/channel.cpp` and `proxy/src/proxy_lua.cpp`]:** the 32-bit proxy assembles
  a chunked RETURN in one `malloc` of its full size (`asm_`) that it **keeps** for that channel until a larger payload
  comes (it is never freed between messages), and `SendLuaCall` copies the reply once more into a `std::string` before
  decoding. A result therefore costs the EXE about twice its encoded size beside the decoded table, and an allocation
  failure there breaks the channel. 32 MiB holds about 38,000 trade-route rows at 875 B (6.6 times the 5,794 of 22.2).
  After one 5 MB result the proxy keeps a 5 MB buffer for the UI channel for the rest of the run `[C]`.

**Tests [L, 2026-12-10, workstation].** `server/tests/remote/lua_result/test_lua_result.py` (runbook 2.10): on the code
before the fix (commit a69be2d85, the file split with the old rule) **6/11**: the 5,794-row table arrived as kLUnsupported
(40 bytes, nil), no named error over the bound; with the fix (6f1f0cfab) **26/26** including the MSVC ASan pass: 5,794
rows (4,982,856 B in the test's row model, 860 B a row) and 4,252 rows decoded back field by field; 42,007 rows
(36,126,028 B) refused as a Lua error naming `Player.GetTradeRoutesAvailable`, its size and the bound; a table of exactly
the bound crosses and one byte over is refused; mixed results (nil, booleans, number, string, table, instance) in order.

**Live: PASS [L, 2026-12-11 03:41-03:58 EST, workstation, c5h-551-mpk2, impl-5469b; MC GO 0136 #40157, START BESIDE
LTO #40165, SLOT #40169].** (Was "OPEN, 2026-12-10 23:09: the owner's game held the SLOT, MC-B #39740"; corrected
2026-12-11.) 22.2's set-up and Lua, one save copy `C5469-MPK-T0019` (`fefe04b7...`), driver
`server/evidence/5469/drv5469.sh` (5462's plus `swapsrv` of `VP64Server.exe`), one arm `arm5469.sh`, the whole check
`run5469live.sh` (and `resume5469fix.sh`, see the trap below). Arm **stock**: the copy at rest (Release-5.5.1's `-ia` DLL
`5b131612...`, no patch). Arm **fix**: the 0.1b8 installer for VP 5.5.1 laid (exit 0), then `VP64Server.exe` swapped by
SHA-256 (installed `da4ba8db...` kept and put back) for `6cc9896c...` (`build_5469.sh b8`: this fix on the 56543afab cut,
22a12e2bc pin; see the cut note below). Records in `C:/c5-64bit-work/5469/live/inst-c5h-551-mpk2/` (grow-stock.txt,
grow-fix.txt, tro.txt, logs-*), not committed.

| | stock | fix (0.1b8 + 5469's server) | 0.1b8 alone (22.2) |
|---|---|---|---|
| rows after each 10-city batch, 10..90 cities | 176 .. 5,794 | **176 .. 5,794, every batch equal to stock** | nil from 80 cities |
| Available tab after `TabSelect`, 90 cities | `tab=AvailableTR g_Data rows=5794`, `last select: ok=true` | **`tab=AvailableTR g_Data rows=5794`, `last select: ok=true err=nil`** | rows of Your Trade Routes, `:498` ipairs error |
| select to result (read every 10 s) | 48 s | 62 s | (fails) |
| `TradeRouteOverview.lua:498` in Lua.log | 0 | **0** | 1 |

- **The 5,794-row table crosses whole** `[L]`: `proxy-lua-calls.tsv` of the fix run gives `Player.GetTradeRoutesAvailable`
  on the UI channel 1 call, **5,064,044 bytes out** (over the old 4 MiB, under the 32 MiB bound; 874 B a row), and 18
  calls on the core channel with 42,707,824 bytes. `server-report.txt`: `Lua: 842949 kRt_LuaCall, ... 0 values that could
  not cross` and **`Lua: 0 results over the result bound of 33554432 bytes (ticket 5469; ...), from 0 functions`**;
  server.log has no "Lua result over the bound" line. Lua.log has no `vp64: result` error.
- The select-to-result times are read at a 10 s poll, so each is the true time rounded up by up to 10 s: stock 38-48 s
  (22.2: about 40 s), fix 52-62 s. Not a timing measurement: a hidden game beside impl-5480's LTO build (the MC's
  allowance, nothing measured) `[L]`; whether the patch is slower to draw 5,794 rows is not established.
- Pictures (Visual Checks feed, issue 5469, diagnostics): `available-stock` and `available-fix` (pass), the same first
  12 rows (Almeria to Lap Buri, Suwon, Til Barsip, ...) with all filters ticked.
- **The swap server is not beta 8's server + the fix exactly** `[L]`: beta 8's cut moved to **fa640f42e** (the database
  logging imports, runbook 1.2 and release-builds.md 22), and 0.1b8's installed `VP64Server.exe` says `build: repo
  fa640f42e` in server.log; 56543afab (the cut `build_5469.sh` takes) is a take-branch commit beside it without that fix.
  So the fix run's server.log has `database: LOUD: the DLL imports ?LogError@Connection@Database@@...` and
  `?LogMessage@...`, `2 not covered`, and server-report.txt's result line is `FAILED: database: the DLL imports database
  members the write recording does not cover`; the game played on (no box, the watcher saw none). Unrelated to the result
  bound; a swap build into 0.1b8 should take `CUT=fa640f42e` (not re-run: the Lua result path does not touch the database
  recording) `[C]` for the commits, `[I]` for "unrelated".
- **TRAP: a priority window holds the harness launch gate too** `[L]`: `quietlock.py run --light` passes another owner's
  priority window, but the launch inside it (`cli.py launch`, gate.py `_require_windows`, 5254) waits again; with the
  MC's allowance the launch passes with `C5_QUIETLOCK_OVERRIDE="<you>: <why>"` (logged), as `resume5469fix.sh` sets it.
  And `pool.py claim --ticket` refuses a ticket that is done on the queue: a live check after a merge needs the ticket
  reopened first (the MC reopened 5469 as v2, #40183).
- Restored: `VP64Server.exe` back by hash, the remover exit 0, save copy removed by hash, autosaves = snapshot (0 files),
  the DLL and config.ini, UserSettings.ini, GraphicsSettingsDX11.ini = rest by SHA-256 (VP64Options.ini absent before
  and after), `provision.py verify --full` ok (exit 0, 16,067 files hashed, no errors; run again 04:0x after the
  release), front end restored by hash, claim released 03:58, no monitor left.
- **A server.exe for a swap into a released beta** is built from the beta's repository cut with the change applied, not
  from main (main's server code moved since: the MP sync work), against the beta's x64 pin; the wire files are checked
  equal to the cut's first (`git diff --stat <cut> HEAD -- <test_wire_pin's WIRE_FILES>` empty) `[C]`. Take the cut from
  the installed server's own `build: repo` line in server.log, not from a take's notes (the 56543afab slip above).

## 23. After a change of the player at the screen: the resource icons and EUI's grid of unit types (ticket 5767, 2026-12-18)

Until this fix a change of the active player (VP's observer key, the AI takeover key, the next-player key, a hot-seat
hand-over) left two parts of the interface wrong until a save was loaded: the new player's resource icons were missing
from the map, and EUI's grid of unit types (lower left) kept the old player's units and counts. Seen live in ticket 5762
(X4d.2 of [extras.md](../05-graphics-composition/extras.md)). Shipped by section 9's route for **Release-5.5.1 only** (MC
#48095); VP64 only, nothing upstream (D344).

### 23.1 The causes [C: the files of Release-5.5.1 and of the game install, by reading]

- **The icons: the base game's own file, not Vox Populi's.** `ResourceIconManager.lua` is in `Assets/UI/InGame/` of the
  game (SHA-256 `9ff43e25...`); no Vox Populi release and no EUI folder has one (corrects ticket 5767's title and 5762's
  note, which call it VP's). It keeps a list of resources per player. The list is filled by the game's event
  `SerialEventRawResourceIconCreated`, which the EXE raises as plots become known while a player is seated, and on
  `GameplaySetActivePlayer` the file drops every icon and draws the new player's list. A player never seated in this
  process has an empty list.
- **The same list is wrong the other way in hot seat:** an entry is stored for every human player whose team has revealed
  the plot, without asking whether that team's technology shows the resource.
- **The grid:** EUI's `UnitPanel.lua` `SetActivePlayer` calls `UpdateOptions`, which builds the grid of unit types only
  when the option to hide it has another value than the last time.

### 23.2 The change

- `seat-resource-icons`: the base game's file cannot be edited or shipped (D83). Vox Populi's
  `(1) Community Patch/Core Files/Overrides/YieldIconManager.lua` is loaded beside it in every form (mods folder and
  `VP_MODPACK/Mods/`, with and without EUI; the same file, SHA-256 `dcff222a...33ae`). It gains one handler of
  `GameplaySetActivePlayer`: for each plot, the event `SerialEventRawResourceIconCreated` when the new player's **team** has
  revealed the plot, `GetResourceType(team)` names a resource (the DLL's own test of technology, and of a camp that hides
  it) and the plot has no city (as `CvPlot::updateLayout`); else `SerialEventRawResourceIconDestroyed` when the plot had
  an icon in this session. The game's file draws and stores them as for its own events. Fixed file `212ef4f2...6dba`,
  16,693 B.
- **The order does not matter.** The contexts are loaded in the order of `InGame.xml` (base game and both expansions:
  `YieldIconManager` before `ResourceIconManager`; neither the mods nor the modpack bring another one) `[C]`, so the new
  handler is presumably called first `[I]`. The game's file stores a created event under `Game.GetActivePlayer()` of that
  moment, and the DLL sets the active player before it publishes the change (`CvGame.cpp` 6307), so the events reach the
  new player's list in either order `[C]`; besides, an event raised by Lua was seen to reach its listeners in a later
  frame ([ui-lua-lock-holds.md](ui-lua-lock-holds.md) 7.6, with another event). What a team has revealed is game state,
  not the fog that `CvGame::setActivePlayer` refreshes after it publishes the change.
- **At a start or a load** the DLL publishes a change only when the player differs and the graphics are up, so normally
  not while icons exist `[C by reading, not seen live]`; if it does, nothing is drawn twice: the game's file releases a
  plot's icon before it draws a new one there `[C]`. Plots
  discovered afterwards come by the EXE's own event.
- `seat-unit-grid`: `SetActivePlayer` sets `g_isHideUnitTypes` to nil before it calls `UpdateOptions`, so the grid is built
  for the new player, or stays hidden when the option says so. A player without units (the observer) now gets an empty
  grid; the file's column count would be 0 / 0 there and is at least 1. It joins the two older own fixes of that file in
  one table row (`own:unitpanel-sort+unitpanel-actions+seat-unit-grid`).
- **Observer mode:** the observer's team has everything revealed and sees every resource, so the map shows the icons of
  all resources. Without the fix it showed none (the list of the observer is empty too) `[C by reading]`.
- **Multiplayer:** getters and interface events only; no game state, no synchronized random number, no network message.
- **Cost:** nothing without a change of the player, except one table entry per icon event. A change makes 2 to 4 getter
  calls per plot and about 5 more per icon shown: 27,980 calls on a 128x80 map with 1,500 icons `[L, offline count]`.
  Hot seat pays it at each hand-over; autoplay without a change of the player never.
- **VP 5.4.8 has both faults** (its `UnitPanel.lua` is the same blob be65315f9, and the icon list is the base game's) and
  stays as it is: that line takes crash fixes only (D410).

### 23.3 Tests

- Offline `[L, 2026-12-18 15:48-16:00 EST, workstation, one plain GAP, 0136 #48254, head dd2a2a2ec]`,
  `server/evidence/5767/gap5767.sh`: `tools/installer/tests/test_vp_own_fixes_seat.py` 20 of 20. The whole
  `YieldIconManager.lua` runs under Lua 5.1 beside a stand-in of the game's icon file (our own words), in both orders of
  the two files; the yardstick is a new session that gets only the state at the end, as a load does. Cases: a player never
  seated; back after the first one's explorer found a resource, or learned its technology; observer; from the observer to
  a player; a city on the resource; a site dug up meanwhile; hot seat; no change of the player (same events, same number
  of getter calls as the release's file). 60 random games with 371 changes of the player: the fixed file equals a load
  after every one, the release's file is wrong after 63. Broken variants of the edits are caught, 6 for the icons and 3
  for the grid. The whole `UnitPanel.lua`: the new player's units, the hide option, the observer's empty grid, 40 random
  games.
- **The same 12 icon tests with the game's own `ResourceIconManager.lua`** of a test copy in place of the stand-in
  (`with_game_file.py`, reads it, copies nothing): 12 of 12, the same 63 `[L, same GAP]`.
- The suites in the same GAP: table check up to date (49 files); own_fixes 7, actions 7, techpanel 8, eui 6, highlight
  13, vpfix_build 34, vp551 9, vp55 11, vpfix 77, vpui 13, lineage_tests 21: all passed. A first GAP (#48232) was red: the
  grid test's own stand-ins lacked a function, and the bound on how often the release's file must be wrong had been a
  guess (a quarter of the changes); both corrected in the test, the fix itself is unchanged since.
- **All of these again with main of 2026-12-19 merged in** (5775 had changed the installer's readers of VP's files) `[L, workstation,
  GAPs #50211 05:56-06:22 and #50274 06:25-06:28 EST, installer code of d63a89dda]`: seat 22, with the game's file 14, the table check
  (49 files) and the same eleven suites with the same numbers, all passed. 29 minutes beside other jobs, against 12 the day before.
- **The modpack form** `[C, hashes on c5h-551-mpk and c5h-551-mpk2]`: both files are the same text there (`dcff222a...33ae`,
  `fbf8cab0...7e51`), once each under `VP_MODPACK/Mods/`; the Modpack Maker's `UI\` folder has no copy of either, so the
  table's one path per file reaches them.
- The order `[L, GAP #48298, 2026-12-18 16:09, tests of 616386814]`: the test file again, now 22 of 22, and 14 of 14 with the
  game's own icon file. New: either file's handler first, raised events run later or at once, with and without hot seat;
  two changes before the interface hears of the first; a change to the same player.
- **Live `[L, 2026-12-19 05:31-05:48 EST, workstation, SLOT #50149, head ce83bf5d3]`**, `server/evidence/5767/live5767.sh`: test copy
  c5h-551-a (VP 5.5.1 mods form with EUI, EXE build 26577625), the 0.1b9h1 installer laid and the two fixed files over it
  by hash, a copy of 5762's save B (from the HUGE_0350 reference save, 128 x 80 plots, turn 350). Shown = the icons the
  game's file has drawn; expected = the plots by 23.2's rule:

  | state | icons shown / expected | missing, extra, wrong | grid / unit types owned | the new handler, whole map |
  |---|---|---|---|---|
  | Egypt, loaded | 824 / 824, the same plots | 0, 0, 0 | 15 / 15 | - |
  | observer mode | 859 / 858 | 0, **1**, 0 | 0 / 0 | 84 ms |
  | America, never seated (turn 352) | 811 / 811 | 0, 0, 0 | 21 / 21 | 72 ms |
  | next-player key: Persia | 821 / 821 | 0, 0, 0 | 20 / 20 | 97 ms |
  | back to Egypt, one resource found meanwhile (turn 363) | 815 / 815, the found plot among them | 0, 0, 0 | 20 / 20 | 85 ms |
  | 30 s later, no change | 815 / 815, nothing drawn or dropped | 0, 0, 0 | 20 / 20 | - |

  While this game loaded (05:34 to 05:35:30) another worker's dry run took five window pictures of it, without a click or a key
  (#50164); every reading and picture here was taken after 05:37:30, and no load time is given.
  The one extra icon in observer mode was read at most 12 s after the change, while the AI turn ran; most likely a resource
  went (or a city came) in between and the game's own event for it had not come yet `[I]`. The run did not name the plot;
  it should be 1739, 4070, 4702 or 4814 `[I]`: drawn in this reading, and in none of the later ones nor in the first run's
  observer reading; all four were on Egypt's list at turn 350 and off it at turn 363. The first run (SLOT
  #49919, 03:38, cut short by an AI's peace offer that silenced the Lua channel) read the observer at 856 / 856 two turns
  later, and America at 808 / 808, grid 17 / 17.
- **Cost, against a limit of 100 ms on this map set before the run:** 72 to 97 ms (first run 60 and 79), beside other jobs
  on the workstation. Worked out for 140 x 88 plots with as many icons: 84 to **113 ms**. Once per change of the player. The
  game's own drawing is apart from it: 89 to 104 ms for the changes to America, Persia and the observer.
  Left as it is (MC-B, #50205). The next step if a player meets it on the largest map: a list of the resource plots kept once
  per game, so that only those are asked.
- **"Invalid instance!" lines in Lua.log** (no stack): 381 in the run. They come with the AI turns: 177 of them during 72 s of
  observer mode without any change of the player (turns 352 to 359), none in the 44 s at the end without a turn, and 31 in
  the first observer turn, as many as 5762's run without these fixes. Not settled: 8 lines within 10 s after the
  next-player key, with no new turn.
- **Pictures** (outside git, `C:/c5-64bit-work/5767/pairs/`): America from the same two places, window and save, without the
  fix (5762's b1-1, b1-3, turn 351) and with it (s2-p1, s2-p3, turn 352). The roads look different in the two
  because 5762's run had the patch's own road options on (`EnableVisualAdditions`, `RoadLayout`, `RoadConnectionLook` and
  `RailConnectionLook`, `live5762.sh`) and this one the installed defaults `[C]`; it is not these fixes.
- **Trap:** an AI's leader screen after a change of the player silences the channel, and the harness then refuses to stop the
  game. Arm `tools/harness/diplo.py` before the first change.

## 24. The Courthouse in EUI's city screen: upstream #13932 (JohnsterID), joined to the row of `CityView.lua` (ticket 6022, 2026-12-23)

Upstream pull request #13932, open on 2026-12-23, head `9b440e8fc3`, reviewed by ticket 6011
([upstream-open-pr-review.md](upstream-open-pr-review.md)), taken for **Release-5.5.1 only** (D410: no crash fix, so not for
5.4.8). VP64 players get it before upstream's release; nothing was sent upstream.

### 24.1 The fault and the change [C: `gh api` of the pull request; Release-5.5.1's file]

- EUI's city screen (`(3a) VP - EUI Compatibility Files/LUA/CityView.lua`) takes building 0 for "no building" in two places,
  and in Vox Populi building 0 is the Courthouse. Its sell button opens the question with the refund, Yes closes it and sends
  nothing; the H key, which hides the building under the mouse from the production list, does nothing.
- The change is two characters: `g_HoverBuildingID > 0` and `buildingID > 0` become `>= 0`. "No building" is -1 in both places
  (line 210 and 1168; the Yes button's values after No, Escape, Yes or a change of the city).
- "Hidden" means only that: the player's H key leaves the building out of the production list until "show hidden buildings"
  is pressed. The change does not hide the Courthouse by itself.
- The file at #13932's base is Release-5.5.1's (same SHA-256 of the LF form, `3c03e28e...849a`), and the two edits alone give the
  file at its head (`f05bec29...c85d`), so nothing else of the pull request is left out.

### 24.2 The route

- One file has one row, and `CityView.lua` already carried 5476's Highlight Building Bonuses. The generator refuses an upstream
  row and an own fix on one file (`own_row`), so the change is the own fix `eui-courthouse` with `'author': 'JohnsterID'`; the
  row is `own:highlight-bonuses-cityview+eui-courthouse`, with the modpack's own copy `UI\CityView.lua` as before. The first own fix
  shipped of another author's code: the notice (`VP64-NOTICE.txt`) prints a fix's `what`, which names the pull request and
  JohnsterID.
- Installed forms: Vox Populi's `87d8108d...5624`; 0.1b9h3 lays `05faef12...823f`; now `6c14cb06...de6c`, 117,346 B. The number of
  files the installer names stays the same.
- **When a Vox Populi release holds #13932:** a new `RELEASES` entry gets its own copy of the own fixes; `eui-courthouse` is left out
  there (its old text no longer occurs, so a copy would be refused, not doubled).

### 24.3 Tests

- `tools/installer/tests/test_vp_own_fixes_courthouse.py` `[L, 2026-12-23]`, 15 cases, under a second: the whole `CityView.lua`
  under Lua 5.1 on stand-ins, its own callbacks pressed (sell button, Yes, No, Escape, mouse on a row, H). The release's file and
  0.1b9h3's show the fault, the new one sells and hides building 0 and does the same as the release for others; a second Yes, a
  puppet, H with no building under the mouse and H over unit 0 do nothing; Highlight Building Bonuses on, off and by default.
- `tools/installer/tests/test_vpfix_courthouse.py`: the real texts through the installer's routines on fake game folders, for the 22
  and the 43 civilization variant, mods and modpack form (both copies): install, the same installer again, Vox Populi's file put back
  by hand and repaired, update from 0.1b9h3's file, removal byte for byte, another file left; without EUI nothing is made or changed.
- Red before the change: `server/evidence/6022/red.txt`.
- Suites on the finished branch (15:00 to 15:25 EST): the two new ones and the eleven neighbours that read the own fixes, the table
  or the installer's Lua route, and the release's lineage tests, all exit 0, no skip: `server/evidence/6022/suites.txt`.

### 24.4 Live look [L, 2026-12-23, c5h-551-a: Vox Populi 5.5.1 with EUI, 0.1b9h3 with the new `CityView.lua` laid over its own, turn 350]

The rule (six points) was fixed before the game started; all six held. Mouse and H key as a player; Lua only for the situation and
for reading. Text: `server/evidence/6022/live.txt`; the pictures are in the Visual Checks feed.

- **Hide:** in Asyut (made an occupied city by Lua, so that its list offers a Courthouse) H with the mouse on the Courthouse:
  hidden false to true, gone from the list; H on the Factory: likewise, two hidden.
- **Sell:** the Courthouse (given by Lua) by its button and Yes: gold 2794.50 to 2886.50, the 92 of the question; buildings 29 to 28.
  In Dakyanus the Library: 2886.50 to 2920.50, its 34; 23 to 22. The turn stayed 350.
- **Highlight Building Bonuses:** the Seaport's outline (27 plots) is drawn with the mouse on its row, before and after the sale.
- `Lua.log`: no runtime error; no box; the instance was put back by hash (caches and logs aside).
- **Not shown live:** the installer carrying the new row (the file was laid by hand over 0.1b9h3; the row itself is tested on fake
  game folders), the modpack form, the 43 civilization variant, a network game.
