# tools/installer: the patch's installer (epic 2600)

One self-contained `.exe` per release, made with Inno Setup 6.2.2 from the outputs of `tools/release/take_release.py`.
Design: `research/06-tooling-and-workflows/installer-notes.md` sections 3 and 4; the build and its findings: section 12
(issue 2602); install, update and removal: section 13 (issue 2603). Player's page: `docs/INSTALL.md`.

| File | What it is | Owner |
|---|---|---|
| `build_installer.py` | the one-command build | 2602 |
| `patch64.iss` | the installer script: pages, checks, payload extraction, calls of the install routines | 2602 |
| `notices.py` | `VP64-NOTICE.txt` and `VP64-LICENSE.txt` (GPL-3.0, Lua, zlib, SQLite, MinHook for i2, Inno Setup) | 2602 |
| `install_stub.iss` | a stand-in for `install.iss` with the same interface (writes only a stub record); tests | 2602 |
| `install.iss`, `tests/` | install, update, removal, the install record (included inside `patch64.iss`'s `[Code]`); since 2026-11-16 also `P64StaleHelperOff` (2602) | 2603, then 2602 |
| `vp_releases.py`, `vp_releases.tsv` | the version table: every VP release's 32-bit DLL by SHA-256, and (5493) the release's `(1)`/`(2)` `.modinfo` SHA-256s that tell its data from development data with the same DLL; `--installed` checks an installed VP | 2601, 5493 |
| `vp_lua_fixes.py`, `vp_lua_fixes.tsv` | Vox Populi's own Lua crash fixes the installer may put in place (D225): per release, the files by SHA-256 as installed and as fixed; `python -I tools/installer/vp_lua_fixes.py --fork <clone> [--check]` (every release of `RELEASES`: 5.4.8 and, since 0917, 5.5); research/03-dll-engine-boundary/upstream-lua-fixes.md 7-8. Since 5113 also #13750 (faster map generation, an open pull request at its head pinned in `OPEN_PRS`): the clone needs `git -C <clone> fetch upstream +refs/pull/13750/head:refs/remotes/upstream/pr/13750`, else the generator (exit 2) and the build (exit 4) refuse; upstream-lua-fixes.md 11. Since 5116 also #13748 (the tropical band, MapmakerUtilities.lua, taken at its author's commit 7aa88b73 below the pinned head d589ef9c6): the same fetch with `13748`; upstream-lua-fixes.md 12. Since 5120 also JohnsterID's #13755 (Lakes.lua's Resources option) and #13756 (ChooseTradeUnitNewHome.lua's trade route quest mark), each at its pinned head: the same fetch with `13755` and `13756`; upstream-lua-fixes.md 13. Since 5124 also JohnsterID's merged #13723 (ProductionPopup.lua) and #13706 (both DiploCorner.lua, only for a release that has #13379: `INTRODUCED_BY`, so 5.5 and not 5.4.8): the clone needs upstream master at or past `8cbddf877` (`git -C <clone> fetch upstream +refs/heads/master:refs/remotes/upstream/master`); upstream-lua-fixes.md 14. Since 5131 also vaderkos's #13759 (faster map generation, six commits at its pinned head abba5fd55): the same fetch with `13759` (it also brings #13750's merge commit 96d5e4743, which the #13750 row now takes; `OPEN_PRS` no longer pins #13750); #13748 is now taken at its moved head 21cb1c0 (pinned there: fetch `13748` anew; `LuaCATS/Map.d.lua` a `left` row); #13759's commits of MapmakerUtilities.lua are made on top of #13748's fix by `git merge-file` (`APPLY_ON_TOP`, written `apply:<commit>` in the table; `apply_chain`, which `build_installer.py` runs the same way; a conflict refuses, exit 4); upstream-lua-fixes.md 15. Since 5149 also vaderkos's #13760 (the Communitas map's path search in a binary heap, `Mapscripts/Communitu_79a.lua`, one commit at its pinned head 7c07a9a27, the plain rule): the same fetch with `13760`; upstream-lua-fixes.md 16. Since 5287 also vaderkos's #13803 (network and hot-seat games show the interface without waiting for the map layout, both `LUA/LoadScreen.lua`, one commit at its pinned head e1297faf3; 5.5 only: `INTRODUCED_BY` #13633) and azum4roll's #13805 (the % sign of a building tooltip's projected yield modifiers, `InfoTooltipInclude.lua` at its pinned head 5aa50b6f6, with the merged #13672 and #13735 before it as an exact chain; 5.5 only): the same fetch with `13803` and `13805`, and upstream master at or past `e61b7008a`; upstream-lua-fixes.md 18. Since 5295 also JohnsterID's #13809 (the load menu greys out Load Game for a save whose mods are not active, the K52 crash, and closes its queries before loading; two commits at its pinned head 5b596238a): its `VPUI/FrontEnd/LoadMenu.lua` is a file the fixes ADD to the game folder (`GAME_ADDED`, MC #34915: Release-5.5 only, installed hash `-`; `install.iss` adds it under `<game folder>\Assets\DLC` only where no file is, and the removal deletes it only on the fixed hash): the same fetch with `13809`; upstream-lua-fixes.md 19 | 0638, 5113, 5116, 5120, 5124, 5131, 5149, 5287, 5295 |
| `tests/test_vpfix.py`, `tests/test_vpfix_build.py` | the fixes' install and removal (with test_install_removal.py's driver), and their build and the built installer's box | 0638 |
| `vp_own_fixes.py`, `tests/test_vp_own_fixes.py` | changes of the patch's own making to VP Lua files, as exact edits of one release's file (`unitpanel-sort`: EUI's unit panel sort with each distance once, Release-5.5); placed by the same vpfix route (table rows `own:<id>`); the one switch `SHIPPED` (or `build_installer.py --no-own-vp-fixes` for one build); the test proves the same order under Lua 5.1 (plain python, lupa); research/03-dll-engine-boundary/upstream-lua-fixes.md 9 | 0917 |
| `tests/test_vp_own_fixes_techpanel.py` | the own fix `techpanel-hidden` (Community Patch's research panel not refreshed while hidden, Release-5.5.1 only): both whole files under Lua 5.1 on the same random event orders, the same panel whenever it is shown, and the two states where they may differ; research/03-dll-engine-boundary/upstream-lua-fixes.md 21 | 5415 |
| `tests/test_vp_own_fixes_seat.py` | the own fixes `seat-resource-icons` (Community Patch's `YieldIconManager.lua` raises the game's own icon events for a newly seated player) and `seat-unit-grid` (EUI's grid of unit types built for that player), Release-5.5.1 only: both whole files under Lua 5.1, the icons beside a stand-in of the game's own file (`server/evidence/5767/with_game_file.py` runs the same with the real one of a test copy), compared with a fresh load; research/03-dll-engine-boundary/upstream-lua-fixes.md 23 | 5767 |
| `tests/test_vp_own_fixes_courthouse.py`, `tests/test_vpfix_courthouse.py` | the own fix `eui-courthouse` (upstream #13932 by JohnsterID: building 0, the Courthouse, sold and hidden in EUI's city screen), one row with `highlight-bonuses-cityview`, Release-5.5.1 only: the whole CityView.lua under Lua 5.1 with its own buttons pressed, and the real texts through install, repair, update from 0.1b9h3 and removal; research/03-dll-engine-boundary/upstream-lua-fixes.md 24 | 6022 |
| `tests/test_vp55.py` | Vox Populi 5.5: the version check with the committed table and VP's real DLLs (read from the clone at test time), the save sentence of `build_installer.py SAVE_NOTES`, and the update path from beta 4 on 5.4.8 (optionally the released beta 4 exe, `C5_BETA4_INSTALLER`, or the real helper, `C5_REAL_HELPER`); installer-notes 17 | 0767 |
| `options_schema.py` | the options page's data (one-off 9081): reads what the staged `server.exe --write-options <ini> --write-options-schema <tsv>` writes, checks the two against each other (keys, sections, defaults, help, titles, radio value lines covering each range), derives the tree and the starting values, writes `procedure P64OptData` for `payload.iss`; no option list is kept here (installer-notes 16) | 9081 |
| `option_presets.py` | reads the options menu's presets from `options/include/vp64_presets.h`, their one definition; `options_schema.py` `set_presets` makes the page's preset buttons of them, and a preset that names a key the page does not have refuses the build (options-file.md 11) | 6111, 6121 |
| `build_installer.py` `run_options_live`, `options_live` | ticket 5722: after the options page, each variant's staged server.exe runs `--write-options-schema <check> --write-options-live <out>/options/<variant>/options-live.tsv` (always beside the schema verb: a server.exe older than 5722 then answers exit 2 instead of starting the game server); the rows give each option's live group and multiplayer rule, which `tools/release/package.py` puts into `vp64-package.json`'s options (release-builds.md 37.2). A server.exe without the verb: one LOUD line in a `--test-build`, a refusal (exit 4) in a release build, unless `--no-live-fields "<why>"` (epic 5672, MC #54422: a hotfix on a take older than 5722 only, never a beta-10 or later take; LOUD, the reason in `build-record.json` and in `vp64-package.json` as `release.live_fields` false and `live_fields_why`, a NOTE from publish_check); tests `tools/release/tests/test_package_live.py` (offline; its `--desk` step compiles the stand-in and runs the verb) | 5722 |
| `tests/test_options_schema.py`, `tests/standin_server.cpp` | its tests on the real verb outputs of a stand-in server.exe linked from `server/src/srv_write_options.cpp` + `options/src/vp64_options.cpp`; the stand-in also goes into the synthetic packs of `tools/harness/tests/test_installer.py` | 9081 |
| `tests/test_installer_presets.py`, `tests/standin_menu.cpp` | the page's preset buttons against the game's menu: for each preset and three starting files, the options file the installer writes and the one the menu's own writer gives have the same values (about 45 s, hidden desktop) | 6121 |
| `tests/press_presets.py` | presses the preset buttons of a BUILT installer on the hidden desktop (no install, no game) and checks every value, from no file, from a release's file with a player's values (`--player NAME=<build folder>`) and from any file (`--start`); exit 0 or 1, about 2 s a press | 6121 |
| `vpui_styles.tsv`, `vpui_check.py` | Vox Populi's interface files: per VP release, the number of highlight styles its `Assets\DLC\VPUI\Core\Highlights.xml` defines, a style only that release has, where the crash an older file causes shows (5.4.8 = 43; 5.5 = 60, `WorkerPlanSelected`); the count rule; `python -I tools/installer/vpui_check.py --fork <clone> --check` (or `C5_VP_CLONE=<clone>`; no default clone, ticket 5691: refused, exit 2, without one) compares the table with the clone's `Release-*` tags (`--file <xml>` counts one file). The installer warns (a page, never a refusal) when the file is older than the VP it installs over, or missing; installer-notes 20 | 5096 |
| `tests/test_remember_folders.py` | the remembered folders (the parameters section below): an install with Proton-like folders and then the next run's offer, a non-ANSI folder name, folders gone or no longer holding the game, a file of another format, a refused, failed or unwritable case, removal; the static checks (no registry write, the real file only outside test mode); installer-notes 22 | 5161 |
| `tests/test_vpui.py`, `tests/evidence/5096/live.sh` | that warning: VP's real 5.4.8 and 5.5 files (from the clone at test time), a missing file and folder, both forms, the count rule, no table row, removal; the live driver of 2026-12-01 on c5h-55-mpk | 5096 |

## Where players find the reports (what the finished page tells them)

- **Error report** (after a failure of the 64-bit path, written by the proxy or the server; the popup's "Open folder"):
  `Documents\My Games\Sid Meier's Civilization 5\VP64\reports\<yyyymmdd-hhmmss>\`.
- **Bug report zip** (ticket 5456, fork #74; a wrong picture, a stutter, a crash, anything): close the game, then the
  Start-menu entry "Vox Populi 64-bit patch - make a bug report", a double-click on `vp64helper.exe` in the patch's
  folder, or the error popup's "Make bug report zip", and answer Yes. It writes
  `VP64\reports\<yyyymmdd-hhmmss>-bugreport.zip` (the patch's logs and settings, the last error report, the two newest
  autosaves and a newer quicksave, the game's crash logs and Logs folder; crash dumps only on a second Yes; under 24 MB)
  and opens Explorer with it selected; the player attaches it to the issue. What it packs:
  `research/06-tooling-and-workflows/bug-report-bundle.md`.
- **Diagnostic report on demand** (ticket 0861): `vp64helper.exe report` from a command prompt in the patch's folder
  (the double-click made it until ticket 5456). It writes `VP64\reports\<yyyymmdd-hhmmss>-diagnostic\` and the same
  files in `<that folder>.zip`. Same privacy rules as the error report. What it collects:
  `research/06-tooling-and-workflows/diagnostic-report.md`.
- **The grey world** (ticket 0872, K15: config.ini keeps the patch's settings while the game loads another DLL, after
  Vox Populi was installed again over the patch or, with the modpack form, mods were activated in MODS): the finished
  page (i2, i3) has a paragraph on it and a `WARNING:` before it when the checks found another
  `CvGameCore_Expansion2.dll` under `MODS` (also one checks-page line each, never a refusal); `vp64helper.exe status`
  in the patch's folder prints `status: game DLL: ...` lines and one `status: WARNING: ...` line, and the diagnostic
  report carries them under `[game DLL]` with the warning said first. With the patch's files gone but
  `vp64-config-side.ini` still beside config.ini, Install's checks name it and a silent Remove's refusal says to choose
  Install, then Remove. `research/06-tooling-and-workflows/installer-notes.md` 18.
- The removal's "remove logs" choice (`/REMOVELOGS=1`) deletes `VP64\reports` with both kinds in it.
- Ticket 5456 (fork #74): one Start-menu entry per user, `Vox Populi 64-bit patch - make a bug report.lnk` in
  `{userprograms}` (no program group page, no `[Icons]`: `patch64.iss` `StartMenuPut`/`StartMenuDrop` with Inno's
  `CreateShellLink`). It runs `<patch folder>\vp64helper.exe bundle --ask --config "<My Games>\config.ini"`. Made after
  every successful install (an update makes it again over the old one); deleted by every successful removal and after
  a failed install that left no helper in the patch folder; a failure there is one `WARNING: start menu:` log line and
  the install stands. Only that one file name is ever made or deleted. One entry for the player: with two installs
  (mods and a modpack) the last install's wins, and removing either deletes it. Test mode writes it only into the
  folder `/P64STARTMENU=<folder>` names; without that switch no entry is made or removed (`tools/harness/tests/
  test_installer.py` `test_5456_*`).

## Build

Through the quiet-machine tool (the compile is a heavy start, COMMON 16; the script also calls `perf/quietlock/gate.py`
before it starts ISCC):

```
python -I perf/quietlock/quietlock.py run --who <id> --what "installer build" -- ^
  python -I tools/installer/build_installer.py --work <take_release work folder> ^
    [--work43 <the --major-civs 43 work folder>] --out <new or empty folder> ^
    [--test-build] [--release-name NAME] [--install-inc install_stub.iss] [--deps DIR] [--stage-only]
```

- `--work`: the take of the release (22 majors); `--work43`: the `--major-civs 43` take of the same release (the
  43-civilization variant). Both must have `build` and `pack` stages `ok`; their packs must match their manifests; the
  43 folder's manifest says `"major_civs": 43`, the other's says nothing; same release, same configuration.
- The configuration (`thin` | `i2`) is the pack manifest's `shell_config` (absent = thin), set by the release descriptor
  (`tools/release/README.md` 1). An i2 release needs the compositor in its build (`shell_composite.dll` in the layout's
  `proxy/bin/` or `composite/bin/`); the installer ships it with a `shell_composite.sha256` naming it and the proxy, and
  the `shell_composite.ini` from beside it (ticket 0490; a build without the ini is refused; installer-notes 12.4b).
- Without `--test-build`: `take_release.py <tag> --art-check --work <dir>` must be exit 0 for each folder (D162),
  before staging and on the staged files. `--art-check-waiver m43 "D199: <reason>"` (ticket 0574, the owner's D199; only on
  the MC's word) records a failing art-check of the 43-civ folder as waived instead of refusing: one LOUD line, the
  reason in `build-record.json` (`art_check_waivers`, `d162.m43.waived`); the reason must name a decision (D<number>);
  only `m43`, never the standard variant, never with `--test-build` (refused, exit 4). `--test-build` skips that and names the installer `...-TEST.exe` and says
  TEST BUILD on its first page and in the notice.
- One-off 9081: each variant's staged `VP64/server.exe` is run (`--write-options` and `--write-options-schema`, 60 s,
  no window) to make the options page. A take whose server.exe predates one-off 9081 has no such verb and is refused
  (exit 4): such a take must be built again from a tools commit that holds 9081.
- `--source-commit SHA` (D261, ticket 0767; required without `--test-build`, else exit 4), `--source-repo URL`
  (default: the setting `fork_url` of `tools/release/settings.py`, `.git` dropped), `--source-branch` (default `x64`),
  `--source-dll-commit SHA` (default: `--source-commit`): what the notice's "Source code:" names, the public branch that
  holds the patch's `64bit/` folder and the DLL's 64-bit changes (the fork's `x64` until the upstream merge, upstream
  after it). A test build without them says it names no public source and lists the build's own commits.
  `--source-tag export/x64-<rev7>` (ticket 0884, 2026-11-28) names the patch's part by the export tag instead of
  `--source-commit` (both given: exit 4; another form than `export/x64-` plus 7 lower-case hex digits: exit 4); the
  notice then says "- The patch: tag export/x64-<rev7>, folder 64bit/" and names the DLL's changes by
  `--source-dll-commit` when given, else by the same tag; the build record's `source` holds `tag` in place of
  `commit`. The tag must already be on the public branch's export commit (pushed with it; see
  `research/06-tooling-and-workflows/upstream-export-package.md` 9.7): the installer does not check the network.
- `--release-name`: the patch release's name in the file name (default: the standard build's layout name,
  `x64-<fork8>-p<tools8>`). `--version-table FILE` only with `--test-build` (the hermetic tests).
- `--install-inc`: `install.iss` (the default, issue 2603) or the stand-in `install_stub.iss` (the hermetic tests of detection and refusals).
- `--vp-clone` (ticket 0638): the Community-Patch-DLL clone the fixed Lua files of `vp_lua_fixes.tsv` are taken from
  (default `~/Documents/GitHub/Community-Patch-DLL`); used only when the table has rows for the release's VP DLL; a
  clone that lacks a commit or a file whose hash is not the table's is refused (exit 4). `--vp-fix-table FILE` only with
  `--test-build`.
- Ticket 5096: the row of `vpui_styles.tsv` for the build's VP version goes into `payload.iss` (`P64VpuiStyles`,
  `P64VpuiMarker`, `P64VpuiWhere`) and the record's `vpui_check`; no row prints one `LOUD:` line and the installer does
  not check VPUI (it says "not checked"). `--vpui-table FILE` only with `--test-build`.
- Ticket 6054: `--rebuilt-proxy BINDING.json DECISION` with `--rebuilt-proxy-dll VARIANT DLL` for every variant: a proxy built again
  after the release journeys. The D162 check stays as it is and must pass on the played build; then the proxy is exchanged for the one
  pair of hashes the binding file (`tools/installer/rebuilt/<release>.json`) names, and every other staged file must be the played
  release file's. Any other pair, release, decision or file is refused (exit 4). `rebuilt_proxy.py`; only on the MC's word.
- `--deps`: a folder with `lua-5.1.4.tar.gz` and `zlib-1.2.3.tar.gz` for the notice (default: the archive cache of
  `deps/third-party.lock`; both are SHA-256 checked, never downloaded here).
- ISCC is `C:/Program Files (x86)/Inno Setup 6/ISCC.exe`, accepted only with SHA-256 `29856cf8...` (6.2.2, MC #3196).

Output in `--out`: `VP64-Patch-<release>-for-VP<x.y.z>[-TEST].exe`, `SHA256SUMS.txt`, `build-record.json` (inputs,
payload hashes, the minimum VC++ runtime and where it came from, the D162 results, the ISCC hash, `options_page`: each
variant's server.exe SHA-256, the schema's and default file's SHA-256, the tree), `options/<variant>/` (what the staged
server.exe wrote: `VP64Options.default.ini`, `options-schema.tsv`; one-off 9081), `payload/` (the
staged files), `payload.iss` (the generated include), `notice.txt`, `iscc.log`. The record's `notice_paths` (ticket
0993) lists the `64bit/` folders the notice names as the source (`notices.py` `NOTICE_PATHS`; empty for a test build);
`tools/release/publish_check.py` requires each of them at the release's export tag (for a record from before 0993 it
reads `notice.txt` beside the record instead).

Exit codes of the build: 0 built; 1 failed; 2 usage; 3 the gate refused the compile (wait with `quietlock.py wait`, then
again); 4 refused (inputs, D162, ISCC hash, a non-empty `--out`; one-off 9081: a staged server.exe without the options
verbs, or a schema and default file that do not agree or cannot make the page).

The same work folders give the same payload and the same `.exe`, byte for byte (installer-notes 12.3).

## The installer's parameters (silent runs: tests and test instances)

```
VP64-Patch-....exe /VERYSILENT /SUPPRESSMSGBOXES /NORESTART /DIR=<My Games> /GAMEDIR=<game folder>
                   /ACTION=install|remove [/REMOVELOGS=1] [/VPFIXES=0] /LOG=<file>
```

`/P64OPT=Section.Key=V;Section.Key=V` (one-off 9081, silent runs, for tests and test instances): the options page's
choices; each is checked against the build's option table (an unknown key, a value out of range or `[Renderer]
ServerRenderer` refuses the run, exit 1). Without it a silent run makes no choices (the release's option set alone).
Test mode only: `/P64PAGETEST=<file> [/P64PAGECLICKS=Key;Key=V;...]` runs the options page's logic without a window
and writes each list line's state and the choices (installer-notes 16.4); `preset:<id>` among the clicks is a preset's button (6121). `/P64VPUIPAGETEST=<file>` (ticket 5096)
writes whether the page "Vox Populi's interface files" would be shown (`skip|0|1`) and its text (installer-notes 20.1).
`/P64ARCH=arm64` (ticket 5084) fakes Windows on ARM (Inno's `IsARM64`); `/P64ARMPAGETEST=<file>` writes whether the page
"Windows on ARM: an untested platform" would be shown (`skip|0|1`) and its text (`research/06-tooling-and-workflows/windows-arm64.md`).
On real ARM64 Windows that page follows the welcome (Next goes on, Cancel stops) and a silent run logs one
`WARNING: untested platform` line and goes on; tests: `tests/test_arm64.py`.

**The remembered folders** (ticket 5161, fork #38). After a successful install the installer writes the My Games
folder and the game folder it used to `%LOCALAPPDATA%\Vox Populi 64-bit patch\installer-folders.txt` (UTF-8 with a
BOM; first line `VP64-INSTALLER-FOLDERS<TAB>1`, then `mygames<TAB>...`, `gamedir<TAB>...`, `release<TAB>...`). The next
run puts them into the My Games page and the game folder page (a silent run without `/DIR` or `/GAMEDIR` uses them too).
Under Wine/Proton that is the prefix's `AppData\Local`, so a player who browsed to a Proton prefix's Documents and a
Steam library on `Z:\` gets the same folders on the next update. A remembered My Games folder that is gone or holds
neither `config.ini` nor `MODS`, or a game folder that fails the game folder check, is dropped with one
`folders: ... today's detection` log line, and the run offers today's default or detection. A refused or failed install
writes nothing. A removal leaves the file unless "also remove logs, reports and your settings" (`/REMOVELOGS=1`) is
ticked. Nothing goes into the registry. Inno's own `UsePreviousAppDir` cannot be used, because it needs the uninstall
key this installer does not create. Test mode reads and writes only `/P64REMEMBERFILE=<file>` (when it is not given,
nothing is read or written). `/P64FOLDERTEST=<file>` writes what a run without `/DIR` and `/GAMEDIR` would offer, read
back from the wizard's fields: `mygames|<folder>|remembered|detection` and `gamedir|<folder>|remembered|detection`. Tests:
`tests/test_remember_folders.py`; installer-notes 23.

`/VPFIXES=0` unticks the box "Put in Vox Populi's own fixes for three crashes" (ticket 0638; default ticked): no file
of Vox Populi is changed. (Since 5113 the box's words come from the build's rows: "... fixes for three crashes and slow
map generation" for 5.4.8, the own change "and Vox Populi's own fix for slow map generation" for 5.5; since 5116 "... fixes
for three crashes, misplaced tropical resources and slow map generation" and "... own fixes for misplaced tropical
resources and slow map generation".)

Test mode, `/P64TEST=1`, refuses to start (exit 1) without `/DIR`, `/GAMEDIR` and `/P64PROCROOT=<folder>` (only
processes started from under that folder count as a running game, because the workstation runs other teams' games),
and allows the test-only `/P64STARTMENU=<folder>` (ticket 5456: the Start-menu entry's folder; none = no entry),
`/P64RUNTIME=ok|missing|old` (fakes the runtime check; the registry is not read) and, with
the stub only, `/P64STUBFAIL=install|remove`. A silent run that finds the runtime missing or too old stops (exit 7).

Dev only, TEST builds only (`build_installer.py --test-build`; epic 0673, the project owner's order of 2026-11-22):
`/P64IGNORERUNNING=1` skips the running-game check (install and removal), for a developer's own game on a machine
whose test instances run their own copies of the EXE (the check otherwise counts every `CivilizationV*.exe` on the
machine). The install log says `checks: /P64IGNORERUNNING=1 ... SKIPPED`. A release installer has no such code
(`#if P64TestBuild` in `patch64.iss`), so the parameter does nothing there. Close your own game first anyway.

| Exit | Meaning |
|---|---|
| 0 | done (installed, updated or removed) |
| 1 | the installer refused to start: a bad `/ACTION`, or test mode without `/DIR`, `/GAMEDIR`, `/P64PROCROOT` |
| 2 | cancelled before anything was installed |
| 7 | a check refused (game running, Vox Populi not found / found twice / another version, not writable, no config.ini for i2, the runtime, nothing to remove); the text is in the log after `REFUSED:` |
| 20 | the install failed and was undone (`FAILED (exit 20): ...` in the log) |
| 21 | the removal failed |
| 22 | the extracted payload did not match the build's SHA-256 list |

## Tests

```
python -I perf/quietlock/quietlock.py run --who <id> --what "installer tests" -- ^
  python -I -X utf8 -m unittest discover -s tools/harness/tests -p test_installer.py -v
```

Hermetic: synthetic work folders, packs and trees under `C:/c5-64bit-work/2600/w2602/` (removed at the end), every
installer run silent, in test mode, on a hidden desktop. 2603's own tests: `tools/installer/tests/`.
