# Installer: what Vox Populi's installer does, and the shipping list and install process of ours

Status: sections 1-4 rewritten on 2026-11-16 by lead-2600 (epic 2600, issue 2601) as the **final shipping list and
install process, approved by the owner on 2026-11-16 (D171, MC #3304 [reworded for privacy]: approved as proposed, with the five choices at their proposals: 43-civ by the installed DLL, removal from the same .exe, an update keeps
mode=off, two VP copies refused, no cache clearing; tracker 0082 done)**. A later change a player would notice goes back
to the owner through the MC. (Was: "for the owner's confirmation", until 2026-11-16 23:55.) The earlier draft (written 2026-11-10 13:13 EST by the MC) was first confirmed by the owner on
2026-11-10 13:16 EST ([reworded for privacy] approved the draft overall, decision D28, section 5); what changed against it is marked "changed from
the draft". Decisions: D26 (nothing goes into the owner's real install until the project is complete), D27 (the patch ships
with an installer in the style of Vox Populi's), D28 (section 5), D166 (the owner, 2026-11-16 22:00: one self-contained
`.exe` per GitHub release, the 43-civ variant inside if possible, the installed VP's version checked with a link to
the right VP on a mismatch), D167 (epic 2600 runs now on account B).

## 1. Vox Populi's installer [C: `git show Release-5.4.8:VPSetupData.iss`, 230 lines, read 2026-11-16]

VP's installer is one Inno Setup script, `VPSetupData.iss`, at the repository root (there since `Release-4.9`,
`player-limits.md` 1.3). At `Release-5.4.8` (tag object `7d4dd837`, commit `7307aefdf`):

- **Setup.** `MyAppVersion "5.4.8"`; `Compression=lzma`, `SolidCompression=yes`; `PrivilegesRequired=admin` (it writes
  into the game folder); `Uninstallable=no` (no entry in Windows' installed programs, no uninstaller file);
  `LicenseFile=License.rtf`, `InfoBeforeFile=Opener.rtf`; `DefaultDirName={userdocs}\My Games\Sid Meier's Civilization
  5\`. So **the `My Games` folder is Inno's standard "Select Destination Location" page**, pre-filled with the Documents
  known folder (which follows a Documents folder moved to OneDrive [I: Inno resolves `{userdocs}` through the shell]) and
  correctable by the player.
- **The game folder** is a page of its own (`CreateInputDirPage` after the component page, "Select the Civilization V
  folder", with the hint "right-click on Civilization V in Steam and select Show local files"). Pre-fill
  (`NextButtonClick`): only when the field is empty **and** `{commonpf}\Steam\steamapps\common\Sid Meier's Civilization
  V\Assets\DLC` exists, the field becomes `HKCU\SOFTWARE\Firaxis\Civilization5` `LastKnownPath`, or that default Steam
  path when the value is missing. A game in another Steam library therefore gets an empty field and the player browses
  [C]. (`{commonpf}` is `Program Files (x86)` for a 32-bit installer on 64-bit Windows [I: Inno's documentation].)
  The check: the folder must hold `Assets\DLC`, and the ten DLC folders `DLC_01`-`DLC_07`, `DLC_Deluxe`, `Expansion`
  and `Expansion2` must exist; otherwise a message lists the missing DLC by name and the page does not advance.
- **No version check of anything installed, no check that the game is running, no runtime check** [C: the whole
  `[Code]` section is the four functions `CurPageChanged`, `InitializeWizard`, `NextButtonClick`,
  `UpdateReadyMemo`/`GetCIVDir`]. Instead `[InstallDelete]` (31 lines) deletes, for every component, the old mod
  folders under `MODS` (among them the whole `(1) Community Patch`, `(2) Vox Populi`, `(3a)`, `(3b)`, `(4a)`, `(5)` and
  18 older names), the game folder's `Assets\DLC\UI_bc1`, `Assets\DLC\VPUI`, `Expansion2.Civ5Pkg` and
  `MinorCivSounds_VoxPopuli.xml`, and `My Games\...\cache`, then copies.
- **Components**, mutually exclusive: Vox Populi with EUI, without EUI, Community Patch only, the three 43-civ twins of
  these, and "Uninstall all". A 43-civ component installs what its twin installs, plus the `(3b) 43 Civs Community
  Patch` folder's `.modinfo` and `AdvancedSetup.lua`, and writes the 43-civ DLL over `MODS\(1) Community
  Patch\CvGameCore_Expansion2.dll`. "Uninstall all" is the same `[InstallDelete]` plus a copy of the stock
  `Expansion2_Base.Civ5Pkg`: removal is a choice inside the same `.exe`, not a Windows uninstaller.
- **The modpack form** is not made by VP's installer: a player makes it with the `(5) Modpack Maker for VP` mod, and it
  lives in a DLC folder of the game whose name is not fixed (`VP_MODPACK`, `VP_MODPACK_5_4_8_NEUTRALS`,
  `MP_AUTOPLAY_VP_5_4_7` are the ones seen here) with the DLL at `Assets\DLC\<name>\Mods\(1) Community
  Patch\CvGameCore_Expansion2.dll` [C: `build-and-install-dll.md`, `tools/instances/provision.py` PROFILES; I: that the
  Modpack Maker is how players make it].

**How a VP release can be recognised [C: `tools/installer/vp_releases.py` and a survey of the tags `Release-5.3.1` to
`Release-5.4.8` in the local clone, 2026-11-16].** The `.modinfo` versions do not identify a release: every tag from
`Release-5.4.0` to `Release-5.4.8` has Community Patch `d1b6328c...` v151, Vox Populi `8411a7a8...` v17, EUI
compatibility `24923240...` v1. The committed 32-bit DLL does: every one of those tags has a DLL of its own SHA-256
(for example `ff190355...` 5.4.7, `262aee88...` 5.4.8; the 43-civ DLLs `1d84960e...` 5.4.7, `01451bd7...` 5.4.8). Over
all tags the table has 363 distinct DLLs; four later tags reuse an earlier tag's bytes (`Release-1.3.1`/`1.3.2` 43-civ,
`3.10.6`, `4.2.5a`) and are listed under the first. Not checked: whether VP's published installer `.exe` carries the
tag's DLL byte for byte (no installer is extracted, MC 2026-11-13 #206); the owner's install, made with VP 5.4.8's
installer, holds `262aee88...` [C, W3.2], which agrees.

**What ours takes from VP's, and what it does that VP's does not.** Taken: the `My Games` page as Inno's destination
page with the same default; the game folder page with the same pre-fill, the same `Assets\DLC` check and the same DLC
check; one `.exe` with mutually exclusive choices, removal among them, and no Windows uninstaller entry
(`Uninstallable=no`); lzma solid compression. **New behaviour, not a copy of VP's** (VP's installer checks none of it):
the installed VP is identified by its DLL's SHA-256 and a mismatch is refused with the link to the right VP release
(4.3); the installer refuses while the game runs; it checks for the Visual C++ runtime; it backs up what it replaces
and keeps a record, so that removal restores by hash; it deletes nothing of VP's and does not clear the `cache` folder.
It also looks in the other Steam libraries when VP's pre-fill finds nothing (4.1), and needs no administrator rights.

## 2. What a release ships today [C: `tools/release/README.md` 5, `stages/build.py`, `docs/OPTIONS.md`, `installer-notes` 11.1; 2026-11-16]

A release is taken by `tools/release/take_release.py <tag>` into a work folder. The installer is built from that
folder's outputs, never from loose builds:

| File | Bits | From the work folder | What it is |
|---|---|---|---|
| `CvGameCore_Expansion2.dll` (proxy) | 32 | `build` stage: `<x64 layout>/proxy/bin/` | takes VP's DLL's place in the EXE; starts the server; the D28 fallback |
| `vp64helper.exe` | 32 | the same `proxy/bin/` | the off switch, the D33 configuration (`on`/`off`), the D118 popup (section 9) |
| `vpproxy.ini` | text | written by the installer | `mode=on`, `fallback_dll=CvGameCore_Expansion2_x86.dll`, `x64_dir=VP64`, `pack=1` (the shipped values, 11.1) |
| `VP64\` = the pack | 64 | `pack` stage: `<work>/pack/vp64pack/` | `manifest.json`, the x64 DLL, `purity.tsv`, `server.exe`, `lua51_x64.dll`, `CvGameDatabase_x64.dll`, `CvLocalization_x64.dll` (section 7) |
| `shell_composite.dll`, `shell_composite.sha256` | 32 | the proxy's build | **increment 2 configuration only** (`ServerRenderer = 1`, `docs/OPTIONS.md`); the compositor, with MinHook linked in |

The 43-civ variant is a second take, `take_release.py <tag> --major-civs 43` (work folder `<tag>-m43`): its pack holds
the 43-civ x64 DLL, its purity file and a manifest whose `x86_dlls` is the tag's 43-civ DLL (`01451bd7...` for 5.4.8);
the proxy, the helper and the server are the same programs (`player-limits.md` 4.2, 8.1-8.2).

The release's **shell configuration** is a property of the release, not of the installer build (MC #3193, 2026-11-16):
`thin` = increment 1's thin client (`ServerRenderer = 0`, `config.ini` untouched, no `vp64helper on`, no compositor;
what `INSTALL-FIRST-PLAYABLE.md` ships), `i2` = increment 2's D119 A'' (`vp64helper on`, `ServerRenderer = 1`, the
compositor). Today's pack is the increment 1 release candidate: `thin`. Issue 2602 adds an optional descriptor field
`shell_config` (absent = `thin`), copied into `manifest.json` as an informational key (MC #3197).

Needed on the player's machine and not shipped: the Microsoft Visual C++ 2015-2022 x64 runtime (D15, D28).

## 3. The shipping list (final; approved by the owner, D171, 2026-11-16)

One file per GitHub release: **`VP64-Patch-<release>-for-VP<x.y.z>.exe`**, an Inno Setup installer, signed by nobody
(neither is VP's). It holds:

1. The 32-bit proxy DLL, which takes the place of VP's DLL in `(1) Community Patch`.
2. VP's own 32-bit DLL is **not** in the installer: the installer copies the player's own DLL to
   `CvGameCore_Expansion2_x86.dll` beside the proxy (the D28 fallback and off switch) after checking its hash.
3. `vp64helper.exe` and `vpproxy.ini` beside the proxy.
4. The pack `VP64\` beside the proxy (D28): the 64-bit server, the 64-bit game DLL **as `CvGameCore_Expansion2_x64.dll`**
   (MC #3403, 2026-11-17, issue 2606: under its old name `CvGameCore_Expansion2.dll` the EXE's DLC scan loaded it in the
   modpack form, 14.9 and 15; not a change a player notices, so no question for the owner), the three 64-bit libraries, the
   purity file and the manifest. **Two packs, the standard (22 majors) and the 43-civ one; the installer chooses the one
   that fits the installed VP's DLL by its hash** (changed from the draft: the 43-civ variant is new, D166). The player
   does not pick it; the ready page names it.
5. Increment 2 configuration only: `shell_composite.dll` and `shell_composite.sha256` beside the proxy.
6. Licence and notices: `VP64-LICENSE.txt` (GPL-3.0) and `VP64-NOTICE.txt` beside the proxy (where the source is: this
   repository and the DLL fork at the release's commits; the third-party notices of Lua 5.1.4, SQLite, zlib 1.2.3,
   MinHook when the compositor ships, and Inno Setup's licence for the installer itself); the notice is also shown on
   the installer's first page.
7. Written by the installer, not shipped: the install record and the backups (4.6), in
   `My Games\Sid Meier's Civilization 5\VP64\install\` (outside `(1) Community Patch`, because VP's installer deletes
   that folder, 11.3).

Not shipped: the game, its EXE (never modified, D4) and any file of the game (D83); Vox Populi itself (D28: add-on), except Vox Populi's own fixed Lua files for the release's VP version (ticket 0638, D225, 2026-11-21): for 5.4.8 up to 16 files, upstream's bytes at the fix commits of #13463, #13467 and #13539, each replaced only where it holds 5.4.8's exact installed SHA-256, backed up and restored by hash, behind one box ticked by default (`/VPFIXES=0`); `research/03-dll-engine-boundary/upstream-lua-fixes.md` 7-8;
the Visual C++ runtime (D28: detected and linked); debug symbols; `civ5save.exe`. `VP64Options.ini` is written by the
proxy at its first start, not by the installer (11.2).

## 4. The install process (final; approved by the owner, D171, 2026-11-16)

### 4.1 Pages, in order

1. **Welcome and notice.** The patch's name, the release and the VP version it is for; the notice (3, item 6).
2. **What to do**, mutually exclusive as in VP's installer: *Install* (or *Update*, when a previous version of the
   patch is found) and *Remove the patch*. *Remove* is offered only when the patch is found installed.
3. **`My Games` folder**: Inno's destination page, default `{userdocs}\My Games\Sid Meier's Civilization 5`, as VP's.
4. **Game folder**: VP's page with VP's pre-fill (section 1). When it finds nothing, the installer also looks in every
   Steam library (`HKCU\Software\Valve\Steam` `SteamPath`, then `steamapps\libraryfolders.vdf`) for
   `steamapps\common\Sid Meier's Civilization V`. The folder must hold `Assets\DLC\Expansion2` and
   `CivilizationV_DX11.exe` (the patch is for the DX11 EXE); VP's DLC check is not repeated, VP's installer did it.
5. **Checks**, all on one page and all before anything is copied (4.2-4.5). Any refusal says what to do and changes
   nothing.
6. **Ready**: the VP form and folder, the VP version found, the variant (standard or 43-civ), the configuration, the
   folders written.
7. **Install** (4.6), then **Finished**: how to tell the patch is running, the off switch, where the report goes (the
   text of `INSTALL-FIRST-PLAYABLE.md` 5, 6 and 9, shortened), and the folder of the install record and backups,
   `<My Games>\VP64\install\`, so the player can find it (MC #3201, 2026-11-16).

No administrator rights (`PrivilegesRequired=lowest`; changed from VP's `admin`). 64-bit Windows only. Nothing is
written to the registry.
*(Added 2026-12-04, ticket 5161, fork #38: pages 3 and 4 offer first the folders of the last successful install, when
they still hold the game; they are kept in a file under `%LOCALAPPDATA%`, never in the registry. Section 22.)*

### 4.2 Refused while the game runs (new; VP's installer does not check)

A running `CivilizationV.exe`, `CivilizationV_DX11.exe` or `CivilizationV_Tablet.exe`, or a `server.exe` started from a
`VP64` folder, stops the installer: "Civilization V is running. Close the game, then click Next again." (Also on
*Remove*.)

### 4.3 Which Vox Populi is installed, and what the player sees on a mismatch (new; VP's installer does not check)

1. **Find VP.** Mods form: `<My Games>\MODS\(1) Community Patch\CvGameCore_Expansion2.dll`. Modpack form: every
   `<game>\Assets\DLC\<any folder>\Mods\(1) Community Patch\CvGameCore_Expansion2.dll`. None found: "Vox Populi was not
   found in <My Games>\MODS or in a modpack under <game>\Assets\DLC. This patch is an add-on to Vox Populi <x.y.z>:
   install it from <link>, start the game once with it, then run this installer again." Found in the mods and in
   exactly one modpack: the player chooses where the patch goes, on the page "Which Vox Populi" or with
   `/VPFORM=modpack|mods` in a silent run (section 19; ticket 0955, 2026-11-30). Two modpacks (with or without the mods):
   refused, naming each, "Vox Populi is installed more than once. Keep one, then run this installer again."
   *(Corrected 2026-11-30, ticket 0955, fork #16: was "more than one found (the mods and a modpack, or two modpacks):
   refused"; a multiplayer player keeps the mods to make modpacks from, and could not install the patch into the pack.)*
2. **Identify it** by the SHA-256 of that DLL; when the patch is already installed there, by the kept
   `CvGameCore_Expansion2_x86.dll` instead.
3. **Match.** The hash is one of the standard pack's `x86_dlls`: the standard variant. One of the 43-civ pack's: the
   43-civ variant. Nothing else installs.
4. **Mismatch.** The hash is looked up in the installer's version table (`tools/installer/vp_releases.tsv`, every VP
   release's 22- and 43-civ DLL, generated from the tags; 2601). The player sees, for example: "This patch is for Vox
   Populi 5.4.8. Your Vox Populi is 5.4.7. Install Vox Populi 5.4.8 from
   https://github.com/LoneGazebo/Community-Patch-DLL/releases/tag/Release-5.4.8 and run this installer again." When
   the hash is in no row: "Your Vox Populi DLL is not one of a Vox Populi release (a newer release, a modified DLL, or a
   DLL of another mod). This patch is for Vox Populi 5.4.8: <link>." Both refuse; the link can be opened from the
   message. (The owner [reworded for privacy] floated, for maybe later, a fourth column naming the patch release for each VP release, once there are several.)
   This replaces the proposal of section 6 that the installer may only warn: the proxy's run-time check (section 6)
   stays as the second line.
5. **Development data that carry a release's DLL (ticket 5493, fork #81; 2026-12-11).** The DLL's hash does not tell a
   release from upstream's master between releases: upstream commits the 32-bit DLL only at a release, so master
   carries the last release's DLL with newer data `[C, GitHub API, 2026-12-11]`: `(1) Community
   Patch/CvGameCore_Expansion2.dll` is git blob `57948f56...` at Release-5.5.1 (7b6fd9864), at 62d05b2d6 (Better Lakes,
   #13736) and at 0eed0f584 (master that day). A save made on 5.5.0/5.5.1 data does not load on such data
   (research/03-dll-engine-boundary/save-mod-mismatch.md 9). What does change is the `.modinfo` files, which list every
   data file of their mod: `(2) Vox Populi (v 17).modinfo` is `9afc97a9...` at Release-5.5.1 and `f96f8b73...` from
   62d05b2d6 on; `(1) Community Patch (v 152).modinfo` is `d5ece88d...` at Release-5.5.1 and `a7ce80b3...` since 088b2088e.
   Installed `.modinfo` files are the tag's blobs byte for byte, in the mods form and in a modpack made by VP's Modpack
   Maker `[C, 2026-12-11: SHA-256 of keep/vp-release/vp-Release-5.5.1 and modpack551, and of modpack55, against the tags]`.
   - **The table's sixth column** `modinfo` (`tools/installer/vp_releases.py`): the sorted, comma-separated SHA-256 of
     every `.modinfo` file directly in the tag's `(1) ...` and `(2) ...` folders, over every tag that carries the row's
     DLL (a data-only re-release counts too); `-` where the tag has none (12 rows, the oldest tags). The 43-civ row has
     the same set as its 22-civ twin (the 43-civ install writes its DLL into `(1)` and keeps `(1)`'s `.modinfo`).
     `build_installer.py` takes a 5- or 6-column table (5: nothing checked) and passes the set as the fourth field
     after the hash of each `VerRows` line of `payload.iss`.
   - **The rule** (`patch64.iss` `VpDataCheck`, after the variant match; `vp_releases.data_check` the same in Python):
     every `.modinfo` file directly in the found `(1)` folder and in its sibling `(2) *` folders must be in the row's
     set. Then one check line "Vox Populi's data files: those of the Vox Populi 5.5.1 release (2 .modinfo files
     checked)." No row hashes or no `.modinfo` found: "not checked" with the reason. Otherwise a **warning, never a
     refusal**: a page of its own after the checks ("Vox Populi's data files", Next installs anyway, Cancel stops), in a
     silent run one `WARNING:` line ending "(Silent install: installed anyway.)", and the same paragraph on the finished
     page. The text names the files that are not the release's, says "This is development data, not a release (for
     example Vox Populi's files taken from its source repository between two releases), or files changed by hand", that
     saves of the release may not load on them and the other way round, and links the release's installer. Nothing of
     Vox Populi is changed. Test mode: `/P64VPDATAPAGETEST=<file>` writes the page as `VpuiPageSelfTest` does.
   - **Limit** `[C, GitHub API, 2026-12-11]`: upstream does not rewrite the `.modinfo` files on every data commit (the
     MD5s in them go stale): 310b49a91 ("Change priority of rice", after 5.5.1) changed data and no `.modinfo`. So the
     check catches development data with an added or removed file (or a ModBuddy rebuild), as fork #81's Better Lakes
     rows, and misses an edit of an existing file. Comparing each listed file's MD5 with the file would catch more
     `[I, not built]`; it reads all of `(1)` and `(2)` (about 270 MB).
   - **Triage**: `python -I tools/installer/vp_releases.py --installed "<...>\(1) Community Patch"` prints the DLL's row,
     each `.modinfo` with `[release]` or `[NOT the release's]`, and the verdict (exit 0 release, 1 not, 2 not checked).
   - **Tests** `[L, 2026-12-11, workstation]`: `tools/installer/tests/test_vp_releases.py` (the generator on a synthetic
     repository, `data_check`, `--installed`, the real 5.5 and 5.5.1 rows) and `test_vp_dev_data.py` (fixture installers:
     release data pass in both forms and for Community Patch only, development data and a changed `(1)` `.modinfo`
     warned in both forms and installed, a 5-column table and no `.modinfo` not checked); both failed first on main
     (`tools/installer/tests/evidence/5493/`). The error report and the save-mods popup are ticket 5494 (built
     2026-12-21, next bullet).
   - **At run time: the error report and the save-mods popup (ticket 5494, 2026-12-21)** `[C: the code and the offline
     tests; not run in a live game]`. The same rule as the installer's (`vp_releases.data_check`), applied by the proxy
     when it writes a report, so a report made months after the install describes the files as they are then.
     - **The reference** goes from the version table into each variant's `vpproxy.ini`: `build_installer.py`
       (`stage_variant`, `vp_reference`) adds two lines after `pack=1`, `vp_release=<the row's release, e.g.
       Release-5.5.1>` and `vp_modinfo=<the sorted union of the .modinfo SHA-256s of every table row whose DLL the
       variant's manifest accepts (x86_dlls)>`, CRLF like the rest. No row with hashes (a 5-column table, a `-` row, a
       test fixture's DLL in no row): neither line, and the reports say "not checked". The payload's file list hashes
       the file as staged. An install made before 5494 has neither line either (reports "not checked"); the helper's
       `on`/`off` switches keep unknown lines.
     - **The proxy** (`proxy_rt_logic.cpp` parses `vp_release=` and `vp_modinfo=`; a `vp_modinfo` that is neither `-`
       nor 64-hex SHA-256s separated by commas is one problem line and dropped; `proxy_rt.cpp` `ReadConfig` hands them,
       with the proxy's own folder as the `(1)` folder, to `ProxyReport::SetVpData` once at boot; nothing is hashed at
       boot). `ProxyReport::Write` (every report of the proxy, whichever part made it: boot, server death, save-mods,
       the non-fatal stages) puts one line first under `[mods]`, made by `ProxyReport::VpDataLine` at that moment:
       every `.modinfo` file directly in the proxy's folder and in each sibling folder whose name starts with `(2) `
       (suffix in any case; `(3a)` and others never), hashed with `ProxyPack::Sha256File`, compared case-insensitively
       with the set:
       `Vox Populi data: the files of the Vox Populi 5.5.1 release (2 .modinfo files checked)`;
       `Vox Populi data: development data, not a release: 1 of 2 .modinfo files are not those of the Vox Populi 5.5.1
       release: (2) Vox Populi\(2) Vox Populi (v 17).modinfo` (folder and file names only, never a full path);
       `Vox Populi data: not checked (<why>)` for no reference, a `-` reference, no `.modinfo` found, or a file that
       cannot be read and no other file that differs (a locked or cloud-only file is not called development data:
       5659's case (b) does not repeat here).
     - **The popup** (`vp64helper.cpp` `ReportLines`, both the `popup` and the `failed` verbs): at stage `save-mods`
       only, when `report.txt`'s `[mods]` section has a `Vox Populi data: development data, not a release` line, one
       sentence after the summary (before the `Details:` line): "The Vox Populi files installed here are not those of
       the Vox Populi 5.5.1 release: they are development data, not a release (...), or files changed by hand. A game
       saved with the release's files may not load with these files, and [the other way round], with or without this
       patch. To play the release, install Vox Populi 5.5.1 with its own installer, then this patch again." The
       release is read from the line ("the Vox Populi X release"); a line without it gives the sentence without the
       name. Release data, "not checked", an older report, another stage, or the line in another section: the popup
       is as before, byte for byte.
     - **The server's own reports (ticket 5938, 2026-12-22)** `[C: the code; L offline: report_vpdata
       209/209 plain and ASan, main red in exactly the line's 63 checks, 5 of 5 planted faults; not seen in a game;
       server/evidence/5938/acceptance-5938.txt]`: `exe-crash`, `dll-fatal` and the
       option reports (`srv_exe_crash.cpp` `WriteReport`) carry the same line first under `[mods]`, before their "(not read: ...)"
       text, which is unchanged. The line is now made in one header both sides compile, `shell/common/vp_data_line.h`
       (`VpData::Line`; `ProxyReport::VpDataLine` calls it, its output unchanged). The server was never handed the reference and
       is not now: it reads `vp_release=` and `vp_modinfo=` itself from the `vpproxy.ini` it already reads for `pack=`, when it
       writes a report, with the proxy's folder as the `(1)` folder. No file, no key, or a value that is no list of hashes:
       "not checked", never a guess. (Until then: these reports had no such line.)
     - **Limits**: an edit that adds or removes no file is not seen (above). A `vpproxy.ini` edited by hand to hold the
       key `vp_modinfo` twice, the last one not a list: the proxy keeps the earlier one, the server says "not checked".
     - **Tests** `[L, 2026-12-21, workstation]` (outputs in `proxy/evidence/5494/`; commands in runbook.md beside 5493's):
       failing first on main's code with the new tests: `rt_tests/unit.cpp` and `session_unit.cpp` did not build (no
       `Settings::vpRelease`, no `ProxyReport::VpDataLine`), `test_vp64helper.py` 617/622 (the 5 new positive cases
       failed, the negatives passed: the popup was already unchanged there), `test_vp_dev_data.py` 1 of 13 failed (the
       staged `vpproxy.ini` had no reference). After the change: unit 224/224; session_unit 282/282, also under ASan
       (`TestVpData`: release data, development data naming its one file, an extra `.MODINFO` in `(1)`, `(3a)` ignored,
       an upper-case reference, not checked for no reference, `-`, no files and a locked file, the line first under
       `[mods]` once set and absent before); `test_vp64helper.py --asan` 1229/1229 (the sentence in the `popup` and the
       `failed` verbs, the release as the line names it, none for release data, "not checked", an older report, another
       stage or the line in another section); `test_vp_dev_data.py` 13/13. Not run: a live game on development data
       (the report and the popup were checked offline from their writer's and reader's code), a real release build.
   - **False alarms, read from the code (ticket 5659, fork #99, 2026-12-16)** `[C for the code, I where marked]`. A player
     (0.1b9, VP 5.5.1 mods form + EUI, My Games under a OneDrive folder on D:) reported a "not clean 5.5.1 files"
     message after reinstalling; no installer string says "clean", so it is this warning (paraphrased). What can fire it
     although the files are the release's: (a) **any extra `.modinfo`** directly in `(1)` or in any `(2) *` folder of
     MODS (a backup, a renamed copy, a second `(2) ...` folder such as a copy of `(2) Vox Populi`), because every found
     file must be in the set; (b) **an unreadable `.modinfo`**: `Sha` returns '' on any exception and an empty hash is
     not in the set `[I: Pos('' , s) = 0 in Pascal Script as in Delphi]`, so a file that cannot be read when the check
     runs is listed; with OneDrive that is a cloud-only placeholder that cannot be fetched (sync paused, offline) or a
     file held by the sync `[I]`; (c) **OneDrive conflict copies** (`<name>-<PC name>.modinfo`) left in those folders
     when VP's installer deleted and re-wrote them during a sync `[I]`, which is case (a). Not a cause: the folder
     lookup (Inno's `{userdocs}` follows the OneDrive redirection like VP's own installer; a wrong folder gives "Vox
     Populi was not found", not this warning), path length, and EUI: `(3a) VP - EUI Compatibility Files` and the game
     folder's `UI_bc1` are never scanned (`test_vp_releases.py` asserts a `(3a)` `.modinfo` is not checked) and the
     patch's Lua fixes change no `.modinfo`. The patch's own files (proxy DLL, `_x86.dll`, `VP64\`, `vpproxy.ini`) are
     not `.modinfo` and not scanned. **What to ask the player for:** the warning's text (it names each failing file by
     full path), or a run with `/LOG="<file>"` (an interactive run writes no log otherwise: no `SetupLogging`); for
     OneDrive, the `*.modinfo` files of `MODS\(1) Community Patch` and every `MODS\(2) *` folder with their SHA-256
     (`certutil -hashfile <file> SHA256`) and `attrib` state, against `9afc97a9...` and `d5ece88d...` above.
     **The player's text (fork #99, 2026-12-17 02:58 EST)** `[L, the player's paste]`: the warning names exactly the two release files, `(1) Community Patch (v 152).modinfo` and `(2) Vox Populi (v 17).modinfo`, under `D:\OneDrive\Dokumente\My Games\...\MODS`, and it stayed after reinstalling VP 5.5.1 and the patch. So not case (a) or (c): either (b) unreadable at check time, or the files truly differ. Asked 2026-12-17 03:15 EST for `Get-FileHash` and `attrib` of both (issuecomment-7799704163). **Answer 04:02 EST `[C]`:** both files `A P` (pinned on the device, readable); SHA-256 `df1686e951edf6b0...` and `3d0feb0f70d15077...`, which are exactly the Release-5.5.1 blobs (`d5ece88d...`, `9afc97a9...`; UTF-8 with BOM, LF only) with every LF turned into CR LF (computed by the MC from the tag, 2026-12-17). So a **(d) cause**: the release's own files with Windows line endings (how they got CR LF on that machine is not known `[I]`: a git checkout with autocrlf, an editor, or a sync tool). The check was byte for byte and did not allow for it: a false alarm. *(Fixed 2026-12-17 by ticket 5682, below; this line said "Fix ticket 5682: hash the line-ending-normalised bytes (or add the CR LF variant of each blob to the table's set)".)*
   - **Line endings allowed for (ticket 5682, fork #99, 2026-12-17)** `[C: the code and the tests; L: the regenerated table against the clone]`. The chosen way: the **table** carries the line-ending forms; the **check is unchanged** and stays byte for byte in both places (`patch64.iss` `VpDataCheck` and `Sha`, `vp_releases.data_check`). `vp_releases.modinfo_hashes(blob)` gives, for each `.modinfo` blob of a tag, the SHA-256 of the blob as committed, of the bytes with every CR LF made LF, and of those bytes with every LF made CR LF (the BOM and every other byte kept); `tag_modinfo` adds all three to the row's set. Every `.modinfo` blob of every tag is LF today, so each set doubled: 354 rows from 2 to 4 hashes, one (Release-3.10.5) from 4 to 8, the 12 `-` rows unchanged, columns 1-5 unchanged, longest row 682 characters (was 422). Release-5.5.1's rows now hold `d5ece88d...`, `9afc97a9...` and their CR LF forms `df1686e951edf6b0c1cfef442009d717f03d4428d63085a02c2ac196d32370e2` ((1)) and `3d0feb0f70d150779462cf11dd455db16b8e1e08e73eba242d3621d26c237ac7` ((2)), the player's two hashes. Why this way and not normalising at check time: no change to the installer's Pascal (Inno's `GetSHA256OfFile` hashes the file; normalising would need `LoadStringFromFile` and a byte loop over an AnsiString of about 190 KB in Pascal Script, with the code-page risk of passing it through `String` functions), and every reader of the table (the installer, `--installed`, the coming error report of 5494) gets the same rule with no code of its own. What it does not cover: a file with **mixed** line endings, or with CR only, is still "not the release's" (no such case reported). Not weakened: a file with any other change, CR LF or not, is still named (tests below). Tests (failing first on main, 2026-12-17, the outputs kept outside the repository): `test_vp_releases.py` (the generator's sets with the CR LF forms; the synthetic release's files with CR LF, both or one, pass `--installed`; a development file, another release's file, an added byte or a changed word with CR LF still fail and are named one each; a blob committed with CR LF gets its LF form; the real 5.5.1 rows hold the player's hashes; 5.5's rows have 4); `test_vp_dev_data.py` (its 6-column fixture table is now `vp_releases.table()`'s output on a synthetic git repository with a Release-5.5.1 tag; fixture installers: the release's files with CR LF pass in the mods and the modpack form, development data with CR LF still warn). On main: 7 of 16 and 3 of 12 failed; with the fix all pass. The table was regenerated with `vp_releases.py --fork <clone>` (over 3 min on the busy workstation, 2026-12-17; the tests of `test_vp_releases.py` took 7 min with the real-tag cases). The fix rides the next installer build (a hotfix if one is cut).

### 4.4 The Visual C++ runtime (D28: detected and linked)

`HKLM\SOFTWARE\Microsoft\VisualStudio\14.0\VC\Runtimes\x64` (64-bit view) `Installed = 1` and `Version` at least the
one the release was built with (recorded by the build). Missing or older: "The patch needs the Microsoft Visual C++
2015-2022 x64 runtime. Download it from Microsoft: https://aka.ms/vs/17/release/vc_redist.x64.exe", with *Continue*
(the player installs it later) or *Stop*, as the draft said. The installer never runs Microsoft's installer.

### 4.5 Other checks

- **Write access** to the folder of the VP DLL (the modpack form is inside the game folder): a test file is written and
  deleted. Refused with the folder named when it fails; the installer never asks for administrator rights.
- **Increment 2 configuration only:** `<My Games>\config.ini` with its `[DisableSystems]` section must exist (the EXE
  writes it at its first start; `vp64helper on` needs it, section 9). If the EXE is shown to keep a `config.ini` that
  holds only `[DisableSystems]` at its first start (test in 2604), the installer may write that file itself, backed up
  and removed by hash; otherwise this check refuses with "Start the game once with Vox Populi, then run this installer
  again" (MC #3193). Never after a half install.

### 4.6 Install, update and removal

**Install.**
1. Back up every file that is replaced or changed into `<My Games>\VP64\install\backup\`, named by SHA-256, and check
   each copy by its hash.
2. Copy VP's DLL to `CvGameCore_Expansion2_x86.dll` and check the copy against the manifest (section 7, item 2); then
   put the proxy in its place (written under a temporary name, then renamed).
2b. Vox Populi's own Lua fixes when the box is ticked (step kind `vpfix`, 13.2; ticket 0638): never counted by
   the stale check; restored only while the proxy holds the recorded place of VP's DLL and the file still holds
   exactly what was placed.
3. Copy `vp64helper.exe`, `vpproxy.ini`, the variant's `VP64\` pack, the licence files and (increment 2) the compositor.
4. Write the install record `<My Games>\VP64\install\record.txt` last: the patch release, the variant, the VP form and
   paths, every file added with its SHA-256, every file replaced with its backup's SHA-256 (format: section 13.2;
   corrected 2026-11-16 by issue 2603; was `record.json`).
5. Increment 2 configuration only: `vp64helper on` with `--config` and `--vp64-options` named explicitly. Not 0: the
   install is undone from the record.
6. Any failure undoes what was done so far from the record. Nothing is left half installed.
Not done (changed from the draft's step 7): clearing the game's `cache` folder. The patch changes no mod content, and
the hand install of 11.2 started without it [L].

**Update** (a record of an earlier patch version is found): the earlier version is removed by its own record, then the
new one is installed. The player's `mode=off` is kept across an update [proposal for the owner]. The player's
`VP64Options.ini` is kept across an update too: the removal for an update does not put it back, and the new release's
option set does not override a value the file sets (ticket 0733, 2026-11-24, section 16.12; before, an update reset it).

**Removal** (*Remove the patch*):
1. `vp64helper off` (the player's `config.ini` values back, section 9).
2. Every file the record lists as added is deleted when its hash still matches; a file changed since is left and named.
3. Every replaced file is restored from its backup and checked by its SHA-256; VP's DLL is back under its own name,
   byte for byte.
4. The record and the backups are removed last. `VP64Options.ini`, `Logs\VP64` and `VP64\reports` stay unless the
   player ticks "also remove the patch's logs, reports and VP64Options.ini" (caption corrected 2026-11-20, ticket 0623,
   MC #8776; was "... logs and reports"). Without the tick the compositor's `Logs\shell_composite*` files are moved into
   `Logs\VP64\old\<stamp>\` (ticket 5199, 2026-12-04, section 22; until then they stayed directly in `Logs`).
A hand install (`INSTALL-FIRST-PLAYABLE.md`, no record) is recognised by `vpproxy.ini` and a kept
`CvGameCore_Expansion2_x86.dll` whose hash is in the version table, and removed the same way. A record whose files are
gone (VP was reinstalled over the patch, 11.3) is treated as "not installed" and removed.

**Never touched:** saves, the EXE, Steam's files, VP's other files. No junctions or symlinks.

### 4.7 For the tests and the build (not shown to players)

- Silent runs for the hermetic tests and the instances: `/VERYSILENT /SUPPRESSMSGBOXES /DIR=<My Games> /GAMEDIR=<game>
  /ACTION=install|remove /LOG=<file>`; a refusal ends with a non-zero exit code and its text in the log.
- `python -I tools/installer/build_installer.py --work <take_release work> [--work43 <the -m43 work>] --out <dir>`:
  reads both work folders' `state.json` (the `pack` and `build` outputs), stages the payload, writes the notices and the
  version table into the script, and compiles with the installed Inno Setup 6.2.2 (`ISCC.exe` SHA-256 `29856cf8...`,
  the owner's own install at `C:\Program Files (x86)\Inno Setup 6`, used as it is, MC #3196). Same work folders in, same
  payload hashes out; whether the `.exe` itself is byte for byte reproducible is measured in 2602.
- A build for the owner requires a work folder whose `take_release --art-check` passes (D162); the build refuses it otherwise
  unless it is marked a test build.
- D162 for an installer build (MC #3343, 2026-11-17; measured by 2604, #3333 [L]): both HI release journeys run on the
  same build, the product route on the installer-installed layout and the stock route on that build's default
  stage-laid path with the instance-aware DLL, each verdict line naming its layout, because the stock route needs the
  Lua channel that VP's own kept DLL lacks and no DLL is swapped inside an installed layout (#3211).

## 5. Choices put to the owner (tracker 0082) and the answers (D28, 2026-11-10 13:16 EST)

The owner [reworded for privacy]: approved overall; 1 add-on to existing VP, 2 detect and link to download, 3 yes, 4 yes.
Answers: 1 add-on; 2 detect and link (not the MC pick); 3 beside the proxy; 4 keep the fallback and the switch.
Consequence [I]: with nothing written to the Steam folder and no runtime installer to run, the installer needs
no administrator rights at all, unlike Vox Populi's (`PrivilegesRequired=admin`). Constraint on the real-EXE
epic: the proxy starts the server from a folder beside itself under `My Games` (mods form) or under the
install's `Assets/DLC/VP_MODPACK` (modpack form); if that proves impossible, it comes back to the owner.

1. Add-on to an installed Vox Populi of the matching version (MC pick), or one installer that installs Vox Populi
   and the patch together (it would be a fork of `VPSetupData.iss`).
2. Bundle Microsoft's redistributable installer (MC pick) or only detect and link to it.
3. Where the 64-bit files live: a folder beside the proxy inside `(1) Community Patch` (MC pick: no write to
   the Steam folder, so no administrator rights unless the redistributable must be installed), or a folder in
   the game install.
4. Keep the original 32-bit DLL as a fallback with a switch to turn the patch off without uninstalling (MC pick:
   yes).
Answered 2026-11-10 by epic 2500 [L, test instance c5h-a]: the server starts and runs from `MODS/(1) Community Patch/VP64/` under `Documents/My Games` (the D28 layout), with no administrator rights and no write outside that folder except the engine's cache folder (the DLL's own files); provisioning: `tools/instances/provision.py set-proxy`. The x64 files need the VC++ 2015-2022 x64 runtime (it was installed on the machine). Was: Unknown until later epics and therefore not asked yet: whether the server may be started from a folder under
`Documents` (the real-EXE epic decides the start layout), multiplayer requirements, increment 2 and 3 contents.

## 6. The DLL pack in the shipped layout (epic 3500, issue 3504, 2026-11-13) [C, L]

The 64-bit folder of D28 (`<user>\MODS\(1) Community Patch\VP64\`, `vpproxy.ini x64_dir`) **is** the DLL pack: beside
`server.exe`, the x64 DLL and the three x64 libraries it holds `manifest.json` (format 1: the release, the accepted
32-bit DLLs `x86_dlls` with their origins, the x64 DLL's and the purity file's SHA-256) and `purity.tsv`.
`tools/release/pack.py` writes that folder's content as `<out>/vp64pack/`; the installer copies it into `VP64\` and
writes `pack=1` into `vpproxy.ini`. With `pack=1` the proxy checks the pack before it starts the server and boots the
player's 32-bit DLL (`fallback_dll`, `CvGameCore_Expansion2_x86.dll`) instead when the pack is missing, damaged, made
for another Vox Populi DLL, or the server does not start. It says so in `vpproxy.log` (one FALLBACK line) and in the game
window's title (` - VP64 64-bit patch OFF: <reason>`). A shipped manifest lists only the release tag's committed
32-bit DLL (`262aee88...` for 5.4.8; MC ruling 2026-11-13 22:22). So the installer's step 3 of section 4 ("identify
Vox Populi by the SHA-256 of its DLL") and the proxy's run-time check compare against the same hash. Contract and
details: `tools/release/README.md` section 5; tests and live results: `release-driver.md` section W3.
Consequence for the installer (epic 2600) [I]: an install whose VP DLL is not the tag's (a local build such as the
toolkit's 4e91c58a, or a later VP update) is not refused at play time. The game runs on the 32-bit DLL and says so, so the
installer may warn instead of refusing. *(Superseded 2026-11-16 by issue 2601: the installer refuses a VP DLL that is
not the pack's and names the right VP release, 4.3; the proxy's run-time check stays as the second line.)*
## 7. The DLL pack in detail: what epic 2600's installer takes from a release (epic 3500, issue 3507, 2026-11-14)

Section 6 is 3504's short form; this section spells out the files, the layout and the proposals for epic 2600.

Written for epic 2600 from the pack as built by issue 3504 (W7 of epic 3500). The authoritative format is
`tools/release/README.md` section 5; the run-time behaviour and its tests are in `release-driver.md` section W3
[C: the code of `tools/release/pack.py` and `proxy/src/proxy_pack.cpp` on the epic-3500 team branch, 2026-11-14].
Nothing here is built for the installer yet.

**What a release hands the installer.** `take_release` (stage `pack`) runs `tools/release/pack.py`, which writes one
folder, `<work>/pack/vp64pack/`. Its content is, byte for byte, the content of the patch's 64-bit folder `VP64\` in
the D28 layout (section 5: `<My Games>/.../MODS/(1) Community Patch/VP64/` in the mods form):

| File | What it is |
|---|---|
| `manifest.json` | format 1. `release` (the tag). `x86_dlls` (the 32-bit DLLs the pack belongs to, each `{sha256, origin}`; a shipped pack lists only the tag's committed DLL, for example `262aee88...` for 5.4.8). `x64_dll` `{file, sha256}`. `purity` `{file, sha256}`. Optional: `built` (fork and tools commits) and `files` (hashes, for information only). `pack.py` writes it last, through a temporary name, so a folder without it reads as "no pack" |
| `CvGameCore_Expansion2.dll` | the 64-bit game DLL, built from the release's x64 branch |
| `purity.tsv` | the pure-function lists the proxy answers locally (D30); a `dll_sha256` line binds it to the x64 DLL (format: `tools/release/README.md` section 4, issue 3503) |
| `server.exe`, `lua51_x64.dll`, `CvGameDatabase_x64.dll`, `CvLocalization_x64.dll` | the server and the three 64-bit libraries (section 2) |

The pack does not hold these; the installer adds them itself:
- the 32-bit proxy (`CvGameCore_Expansion2.dll` from the same build's `proxy/bin/`; it must come from the same build as
  the server because of the schema hash, `new-vp-release-checklist.md` step 10);
- the kept original 32-bit DLL;
- `vpproxy.ini`;
- the licence files (section 3, item 6);
- any graphics settings (section 3, item 5).

**The layout the installer writes.** It is the one `tools/instances/provision.py set-proxy` writes into test instances
(issue 2505), in the folder of the installed Vox Populi DLL (`(1) Community Patch`):

```
CvGameCore_Expansion2.dll        the 32-bit proxy (replaces Vox Populi's DLL; the replaced file is backed up, section 4 step 5)
CvGameCore_Expansion2_x86.dll    Vox Populi's own 32-bit DLL, kept: vpproxy.ini fallback_dll (the D28 off switch and the fallback)
vpproxy.ini                      mode=on, fallback_dll=CvGameCore_Expansion2_x86.dll, x64_dir=VP64, pack=1 (the shipped value)
VP64\                            the pack folder's content (above)
```

**What the proxy does with it at every game start** (`pack=1`, issue 3504).
1. Before it starts the server, it reads `VP64\manifest.json` and hashes `fallback_dll`, the x64 DLL and `purity.tsv`.
2. It holds the x64 DLL and `purity.tsv` open without write sharing until the server has loaded the DLL.
3. On any mismatch it falls back to `fallback_dll`, the 32-bit game, as with `mode=off`. A mismatch is any of these:
   - no manifest, or one it cannot read;
   - an unknown format or a missing field;
   - a `fallback_dll` whose SHA-256 is none of `x86_dlls` (for example a Vox Populi update that replaced the DLL);
   - a changed x64 DLL or purity file;
   - a 64-bit boot that fails: the server is missing, exits, or does not attach within `connect_timeout_ms`.

Each fallback writes one loud line to `vpproxy.log` and adds ` - VP64 64-bit patch OFF: <reason>` to the game window's
title (no dialog, no focus). The check costs about 28 ms [L, W3.2]; hashing the player's 16.8 MB 32-bit DLL adds about
two thirds of that again [I].

**What a player gets with the patch switched off (ticket 0635, D224, 2026-11-21)** [C: code; live check in the
ticket]. With `mode=off`, `failed=1` or a pack fallback, the game runs on the player's own Vox Populi DLL
(`fallback_dll`), never on the project's 32-bit pin. Neither DLL has a guard of the EXE's UI message queue. Since
0635 the proxy installs its own queue guard there too, after that DLL's first `DllGetGameContext`, on every EXE build
the patch knows. It never hooks on top of a guard the 32-bit DLL brought itself. `VP64Options.ini` `[Proxy]
GuardsWhenOff = 0` (id 29, default 1; `docs/OPTIONS.md`) leaves it out. The installer writes no line for the key:
its default is the release's value. The farm builder guard with rule 2 runs there too, under the same key (D225).
The UI draw-list growth stays mode=on only: its frame hook needs the proxy on the EXE's Lua path, and in off mode the
player's DLL answers (`ui-queue-guard-product.md` 8.2). A player who sets `mode=off` by hand while config.ini is still
in the patch's form gets no play and a report, not a red map. `vp64helper failed` puts config.ini back, so the next
start is the normal game (MC #9064, `ui-queue-guard-product.md` 8.4). The off switch itself (`vp64helper off`) puts
config.ini back first and is not affected. Details: `research/03-dll-engine-boundary/ui-queue-guard-product.md`
section 8.

**What this means for the installer.** These are proposals for epic 2600, not decisions.
1. Section 4 step 3 ("identify Vox Populi's version by the SHA-256 of its DLL") becomes a check against the manifest:
   the installed `(1) Community Patch/CvGameCore_Expansion2.dll` must hash to one of the manifest's `x86_dlls`. The
   manifest already names the DLL and the release, so the installer needs no table of its own. On a mismatch it refuses,
   naming the release the pack was made for.
2. The installer copies Vox Populi's DLL to `CvGameCore_Expansion2_x86.dll` **before** it puts the proxy in its place,
   and checks that the copy hashes to the manifest's entry. Without that check, a bad copy would turn the patch off at
   the first start.
3. `vpproxy.ini` ships with `pack=1`. Every development and test layout keeps the default `pack=0`, so no test runs on
   the 32-bit DLL without saying so (3504's decision).
4. There is one pack per Vox Populi release. A player who updates Vox Populi with its installer loses the patch
   entirely, because that installer deletes the whole `(1) Community Patch` folder first, and plays the plain 32-bit game
   (corrected 2026-11-15 by issue 0324, section 11.3; replaced: "gets the 32-bit game and the title notice, not a broken
   game"). The title notice and the fallback come only when the kept `CvGameCore_Expansion2_x86.dll` is not the
   manifest's. The installer for the next release replaces the whole `VP64\` folder.
5. Which 32-bit DLL a player has:
   - the tag's committed DLL (`262aee88...` for 5.4.8) is the one in the owner's install and in the instances [C, W3.2];
   - the toolkit's modpack DLL `4e91c58a...` is a local test build and is never in a shipped manifest (MC
     2026-11-13, thread #206);
   - not checked: whether Vox Populi's Inno Setup installer ships the tag's DLL byte for byte.
6. Between releases, upstream master commits no new 32-bit DLL [C, issue 3507, `release-driver.md` W7.1]: master
   ba8aafdca still carries 5.4.8's `262aee88`. A pack made from master is therefore only a test artefact.

## 8. For beta testers: a start without the patch's DLL (D125, the owner 2026-11-14; text for the beta instructions)

Context (MC #575, decisions D119, D122, D125): the patch keeps the game's memory savers (D33) in `config.ini` while it is
switched on, because they must be set before the game starts. If the game then starts a session in which the patch's DLL
is not loaded (Vox Populi's mods not activated, another mod set, the base game, Vox Populi reinstalled over the patch,
or the patch's files deleted), nothing of the patch runs and nothing can warn. The owner chose to keep the memory saving and
let that case fail loudly, so testers report it (D125 [reworded for privacy]: the memory saving is preferred, with a loud failure). The
paragraph below is the draft for the testers' instructions; the off switch it names is the helper of issue 3520
(`vp64helper off`; built by issue 3520 on 2026-11-14 05:01, the contract is section 9; until then this line said
"planned, not yet built").

> **If the map is red and has no terrain.** A game whose map shows flat dark red ground, no terrain, water or rivers
> (units, cities and the interface still work) has started without the 64-bit patch's DLL while the patch's settings
> are still switched on. It usually means Vox Populi's mods were not activated, another mod set or the base game was
> started, or Vox Populi was reinstalled over the patch. Quit the game. To play without the patch, switch it off with
> the patch's off switch (it puts your own graphics settings back in `config.ini`); to keep testing, start Vox Populi
> with its mods activated. Please report what you did as an issue on Vox Populi's GitHub repository
> (https://github.com/LoneGazebo/Community-Patch-DLL/issues/new): issues are public, so do not attach saves or anything with
> your name in it.

*Corrected 2026-11-25 (D260, ticket 0767): the link names upstream's issues; it named the patch's own repository.*


## 8a. Known issue for the beta notes: changing mods after a game (issue 0184, MC 2026-11-14) [C, L]

With Vox Populi 5.4.8's Lua, changing the active mods in the same game session after a game was loaded can leave the game's database half rebuilt; on the patch's route the server then fails and the D125 popup and report appear (exit 3). The cause is Community Patch's `CPK.Misc.CustomModOptionEnabled.lua` (and `CPK.Util.Color`), fixed upstream on 2026-11-10 (commit 14d16fa3d, #13467) for VP's next release. The patch does not ship Vox Populi's files, so the beta notes say: after changing mods, restart the game before starting or loading one. Remove this line once the pinned VP release contains the fix.

A second known issue for the beta notes (MC 2026-11-17 04:30, from issue 0462: `research/03-dll-engine-boundary/upstream-lua-fixes.md`
3.3, an upstream fix in Vox Populi's own Lua, not in our pin) [C]. The player's text, with no internal ids (D95):

> With Vox Populi 5.4.8, loading a save from the game menu while a game is running can crash the game, with or without
> the 64-bit patch. Vox Populi has fixed this for its next release. Until then, quit to the main menu and load the save
> from there.

Remove it, like the line above, when the pinned VP release contains the fix.

## 9. The helper's contract for the installer and the off switch (issue 3520, D119/D125; 2026-11-14; the one switch, issue 0030, 2026-11-16) [C, hermetic tests]

`vp64helper.exe` ships beside the proxy DLL (in `MODS/(1) Community Patch/`, built by `proxy/build_proxy.py` step 5b).
The installer (epic 2600) calls it; this repository does not edit the installer. Without `--options`, the helper uses
`vpproxy.ini` beside the EXE. Without `--config`, it uses `VPPROXY_TEST_CONFIG_INI` (tests only), else `C5_DOCUMENTS`
(the shim's stand-in for Documents), else `Documents\My Games\Sid Meier's Civilization 5\config.ini`, but only when the
helper is the installed patch (next paragraph, ticket 5198).

**Default Documents paths only for the installed patch (ticket 5198, 2026-12-04) [C code; L hermetic tests 2026-12-04].**
Incident (MC-B #29842, 2026-12-04 07:2x): a worker ran a test copy's `vp64helper.exe off` (instance c5h-55-a) without
`--config`/`--vp64-options`; the default paths were the real user's Documents, so the owner's own config.ini D33 keys
and VP64Options.ini were put back while the owner's install kept `vpproxy.ini mode=on`. Since 5198 the helper uses a
default path in the Documents folder (config.ini from `C5_DOCUMENTS` or the shell's Documents, and VP64Options.ini or
GraphicsSettingsDX11.ini beside it) only when it sits in the installed layout: under `<config.ini's folder>\MODS` (the
mods form) or in the game install (`game_dir=` of vpproxy.ini, resolved from the helper's folder, else the nearest
folder at or above the helper holding `CivilizationV_DX11.exe`, `CivilizationV.exe` or `CivilizationV_Tablet.exe`: the
modpack form), and never when any folder on its path is named `c5-instances`, `c5-64bit-work` or `c5-testbed` (any
letter case). Otherwise every verb that would use such a default (on, off, status, failed, report, visual-additions
without `--vp64-options`/`VP64_OPTIONS`, terrain-cap without `--graphics`) prints one line `refused: this
vp64helper.exe (<folder>) is not the installed patch, so it does not use the default <path> (the Documents folder's
file); name the files with --config, --vp64-options or --graphics; nothing was changed`, reads and writes nothing of the
Documents folder, and exits **6**; the no-argument double-click shows that line in a message box (exit 6). Explicit
`--config`, `--vp64-options`, `--graphics`, and `VPPROXY_TEST_CONFIG_INI` / `VP64_OPTIONS` always work; `popup` uses no
Documents file. The proxy's `failed` start passes `--config` (proxy_session.cpp VerbFor) and the installer passes
`--config`/`--options`/`--vp64-options`/`--graphics` (install.iss P64RunHelper, P64RunTerrainCap): both unchanged.
Code: `proxy/helper/vp64helper.cpp` (main, GameDirFor, MayUseDefault), `proxy/helper/proxy_cfgini.cpp` (ConfigIniPath's
source, InCopyTree, UnderDir, InstalledFor). Tests: `test_vp64helper.py` case `copies` (failing first on the old helper,
39/66, `server/evidence/5198/failing-first.txt`; with the fix `--asan` 819/819), `test_cfgini.py --asan` 12/12
(cfgini_unit 447/447 plain and ASan), and the static `tools/harness/tests/test_safety_helper_paths.py` (every Python,
shell, PowerShell and batch call of the helper in the repository and the runbook's code lines name their files; on
main@5c7c2057c it flagged `shell/evidence/0030/run_0030.py` and the 0324 literal-follow scripts, which relied on
`C5_DOCUMENTS`). Not verified live: the refusal on a real instance and the double-click's message box (no window on the
workstation).

**The one switch (issue 0030, MC ruling 2026-11-16) [C, hermetic tests 2026-11-16].** `vp64helper on` / `off` is the
whole shell configuration: config.ini's D33 keys in the A'' form AND `VP64Options.ini [Renderer] ServerRenderer`
(`docs/OPTIONS.md`), so that no player reaches config.ini in D33 with `ServerRenderer = 0` (a degraded game: the EXE
draws its terrain, but its fog of war, forests, decals and yield icons are off and the server draws none of them;
**corrected 2026-11-20 by ticket 0624's live run**, `research/07-architecture-decisions/options-file.md` 7.4; replaced
"a game without terrain: the server would not draw it and the EXE's Terrain pass is off", which holds for the 32-bit
DLL's dark red map of section 8, not for the 64-bit path). Until 0030 the switch wrote only config.ini and
ServerRenderer was a second, manual step. The options file is the proxy's: `VP64_OPTIONS` when set, else
`VP64Options.ini` beside config.ini (the helper's `--vp64-options` names another); its record is
`vp64-options-side.ini` in the same folder (the whole file before `on` and the bytes `on` left, as hexadecimal).

**The proxy keeps the one switch too (ticket 0624, 2026-11-20) [C code; L offline suite].** Until 0624 a player who
deleted VP64Options.ini (as `docs/OPTIONS.md` advised for a reset) got it re-created by the proxy at the table's
defaults, `ServerRenderer = 0`, while config.ini kept the D33 form: the very state the one-switch rule exists to
prevent, reached without the helper. Now, in a D33 session, the proxy re-creates a missing file with the release's
option set (`VP64\release-options.txt`, the file install.iss writes from, ticket 0574) and `ServerRenderer = 1`, or not
at all when the set is missing or unusable; and a renderer guard in `Boot()` (`proxy/src/proxy_rt.cpp`, right after
`OptionsBoot`) refuses any D33 boot with `ServerRenderer = 0` in force (deleted file without a set, a hand-set 0, a file
without the key) on the D125 route: NO PLAY, the report, `vp64helper failed`, exit 3. The installer's and the helper's
own writing of the file is unchanged. Details and tests: `research/07-architecture-decisions/options-file.md` section 7.

| Call | When | What it does | Exit |
|---|---|---|---|
| `vp64helper on` | at install, and as the popup's "Try again next start" | refuses unless vpproxy.ini exists and can be written; `ServerRenderer = 1` into VP64Options.ini (the last `ServerRenderer` line replaced, else the proxy's commented default line `; ServerRenderer = 0`, else the line inserted under `[Renderer]`, else `[Renderer]` and the line appended; no file: a new small one), the file as it was recorded first in `vp64-options-side.ini`; stores the player's values of the A'' keys in `vp64-config-side.ini` beside config.ini, then writes ours; then `mode=on` and removes `failed=`. config.ini refused: VP64Options.ini put back; mode= not writable: both put back. A read-only, UTF-16, NUL-holding or over-64-KB VP64Options.ini refuses `on` with nothing changed (0030). The reason is one line on stdout only (`on: FAILED: ...`), no log file; since 5564 the installer captures it (section 32) | 0 ok; 1 refused, nothing changed |
| `vp64helper off` | the off switch, and at uninstall before the files go | puts the player's values back (only keys that still hold ours; a key the player changed is left alone); then VP64Options.ini: unchanged since `on`, its recorded bytes come back byte for byte (removed when `on` created it); edited after `on`, only the `ServerRenderer` line goes back (the other edits kept, said in the line); `ServerRenderer` changed by the player after `on`, left and named `kept:ServerRenderer` (0030); then `mode=off`. If config.ini cannot be restored, VP64Options.ini and vpproxy.ini are left as they are. If VP64Options.ini cannot be restored, `mode=off` is still written and the line says `FAILED` (ServerRenderer means nothing to a mode=off start). Without a usable side file (`on` never ran, the file lost or damaged) the file concerned is left as it is and the line says so (`no side file ...` / `side file ... unusable ...: ... left as it is`); a damaged side file is moved to `<side file>.unusable` (issue 0378, 2026-11-15; until then the stock values were written, 11.3) | 0 ok; 1 failed |
| `vp64helper status` | diagnosis | prints config.ini's state, the keys that differ, VP64Options.ini's state and value (`status: VP64Options.ini on (<path>): ServerRenderer = 1`), `status: switch partial` when the two files disagree, `mode` and `failed` | 0 off, 3 on (both files), 4 partial, 5 no config.ini |
| `vp64helper failed` | started by the proxy on a failure in a D33 session | after the EXE's end, off's config.ini part, then VP64Options.ini as `off` (0030; a failure there is logged in helper.log and `failed=1` is still written), then `failed=1` and the popup | as before |
| any verb above from a copy with a default Documents path (ticket 5198) | an agent's mistake | nothing; one `refused:` line | 6 |

Tests (2026-11-16, branch task-0030-shell-configuration, through `quietlock.py run`): `test_cfgini.py` 6/6, with
`--asan` 12/12 (`cfgini_unit` 277/277 plain and under MSVC `/fsanitize=address`, canary caught; 108 new checks, among
them `RendererValue` against the options parser itself, `options/src/vp64_options.cpp` linked into the unit, on 30
texts: 30/30 agree); `test_vp64helper.py` 154/154, with `--asan` 306/306 (the `switch` cases: on then off gives
config.ini and the proxy's default VP64Options.ini back by SHA-256 with the default path beside config.ini; a missing
options file created and removed; `--vp64-options` and `VP64_OPTIONS`; a player's change after on; status partial; a
read-only or UTF-16 options file; the rollbacks; failed and Try again). Live [L, 2026-11-16, c5h-f]: the release
layout of this branch, the game started once, then only `vp64helper on`: the huge save played 10 AI turns in the shell
configuration with the server drawing the terrain; `off` gave config.ini and VP64Options.ini back by SHA-256 and the
next start was the stock game (`research/02-exe-internals/disable-systems-and-masks.md`, issue 0030's section).

- config.ini must exist with its `[DisableSystems]` section before `on`: the EXE writes the file at its first start.
  So the installer runs `on` after one start of the game, or tells the player to start the game once and run `on`.
- The EXE rewrites config.ini unchanged at every start (`release-driver.md` W3c.2). Values set before the start
  therefore stay set [I: tested only with unchanged values].
- Uninstall: run `off` first, then remove the files. Without `off`, config.ini keeps D33 and every later start draws the
  red map (section 8).

## 10. The Steam-launched run on the laptop (issue 0323, 2026-11-15)

Issue 0323 runs the patch in a game that Steam itself starts, on the laptop's own Steam install, never the owner's main one
(D26/D27). The run uses the thin client: `ServerRenderer = 0`, `config.ini` left as it is, and no `vp64helper on`
(MC ruling, 0323/0324). Testbed host `laptop`, in the owner's logged-on session through the session helper
(`quiet-testbed.md` 15).

### 10.1 What the laptop's Steam install is (step 0, read-only) [L, 2026-11-15 11:03-11:05 EST]

Jobs `20261115-110242-aa6e` and `20261115-110439-ea96`: `tools/testbed/jobs/steam_launch.py --phase probe`, headed,
session 1. Nothing was written outside the job's folder and no process was started. The output names no user,
account or machine.

| What | Value |
|---|---|
| Steam | `C:\Program Files (x86)\Steam` (HKCU `Software\Valve\Steam` `SteamPath`), one library; signed in; `steam.exe` and 7 `steamwebhelper.exe` in session 1 |
| Game folder | `C:\Program Files (x86)\Steam\steamapps\common\Sid Meier's Civilization V`, app 8930, build id 4390913, `StateFlags` 4 (fully installed), 23 depots, 8,274,093,310 bytes |
| The EXE | `CivilizationV_DX11.exe`, 16,982,584 bytes, SHA-256 `ba0c491bebe7ab3a05b2a72fdb958108367d080611a538ca48e67f0575603657`, the same copy as `quiet-testbed.md` 15.2 and 15.3 |
| `steam_api.dll` beside it | 120,616 bytes, `b0fd893eaa8a225510389e04c0802312539a01fd2eb3a1a8a38005cee7f1d10f` (Valve's own file) |
| Files of ours beside the EXE | none: no `vpproxy.ini`, no `VP64Options.ini` |
| Who may write the game folder | inherited `BUILTIN\Users:(F)` from Steam's folder (Steam's own ACL), so a copy into it needs no administrator rights |
| Asset set (D94) | `Assets/DLC` holds DLC_01-07, DLC_Deluxe, DLC_SP_Maps 1-3, Expansion, Expansion2, Shared, Tablet. **No `VT`** (no Vibrant Textures), no `VP_MODPACK`, no `UI_bc1`, no `VPUI`. `Expansion2.Civ5Pkg` is the stock one (22,492 bytes, `8833f39f...`; VP's replaced one is 22,555 bytes, `c5886615...`) |
| Documents of a Steam-started EXE | the session user's Documents known folder: `%USERPROFILE%\Documents` (not redirected to OneDrive); `My Games\Sid Meier's Civilization 5` exists, made by the owner's one start on 2026-11-11 |
| What My Games holds | `config.ini` (7,938 bytes, `5d9d3410...`, has `[DisableSystems]`; `EnableTuner = 0`), `GraphicsSettingsDX11.ini` (`8d8e6df6...`), `UserSettings.ini` (`ab5a4889...`), `cache`, `Logs`, and the empty folders the game makes. `Saves` and `ModdedSaves`: no files |
| **Vox Populi** | **not installed**: `MODS` is empty and there is no DLC modpack (`VP_MODPACK`). Not in mods form, not in modpack form |
| Steam launch options for app 8930 | none set (the owner's `localconfig.vdf`, read only: the app block has no `LaunchOptions`) |
| `HKCU\Software\Firaxis\Civilization5` `LastKnownPath` | not set |

**What the testbed root on the laptop already holds** (the copies the instances use): `base/user/MODS` with `(1) Community
Patch` (737 files, 107.8 MB; its DLL is the tag's `262aee88...`), `(2) Vox Populi` (1,350 files, 147.5 MB) and
`(3a) VP - EUI Compatibility Files` (44 files). The pure_vp base install has `UI_bc1`, `VPUI`, `VT` and VP's
`Expansion2.Civ5Pkg` (`c5886615...`).

**Consequence [L].** Steam's own copy of the game on the laptop has no Vox Populi, so a Steam-started game there cannot
load the patch until Vox Populi is installed into that profile. Step 0 of 0323 stopped there, and the MC was asked
on thread 0323. *(Corrected 2026-11-15 by 10.3: no launch-option chooser appeared. Replaced: "If Steam starts the game
with no launch options set, it shows the game's launch-option chooser [I]".)*

### 10.2 The build and the session-only install (steps 1 and 2) [L, 2026-11-15 11:16-11:18 EST]

**Build** (MC #1728). 0175's candidate no longer exists: its run folder `C:/c5-64bit-work/0175/run3` was removed at
0175's hand-back. The current pin of COMMON 18 replaces it: layout
`%USERPROFILE%/c5-i0/dlls/x64-04b1211b-pfdee656`, which passed 0351's validated tier (parity 4/4).
- The pack is `tools/release/pack.py --layout <that layout> --x86-dll <the tag's 262aee88 DLL> --purity <purity>
  --release Release-5.4.8 --fork-commit 04b1211b8... --tools-commit fdee65668`.
- It holds: manifest `a0947879...`; x64 DLL `29f58e17...`; `server.exe` `5b254430...`; `CvGameDatabase_x64.dll`
  `9c37b39e...`; `CvLocalization_x64.dll` `35863ede...`; `lua51_x64.dll` `30724d6d...`; purity `6a0d7b6b...`.
- The proxy and the helper come from the same layout: proxy `75c40cec...` and `vp64helper.exe` `b8ac9a64...`.
- The layout has no purity file of its own. `proxy/tools/derive_purity.py` made one for x64 DLL `29f58e17...` from the
  04b1211b8 source copy of 0334 (`F:/c5-64bit-work/0334/rebuild/src-x64-04b1211b`): 143 of 143 rows kept. Apart from
  its `dll_sha256` line it equals 0334's file for the other 04b1211b8 build (`3e862705...`).
- Pack folder: `C:/c5-64bit-work/0323/pack/vp64pack`.

**Install** (MC #1730, 1). Job `20261115-111647-53a0`, `steam_launch.py --phase install`, 3 s of backup plus the
copies. Vox Populi 5.4.8 in mods form comes from the laptop testbed root's own copies, and the patch is in the shipped
D28 form. No installer ran and nothing needed administrator rights.
- **Backup first.** The whole `My Games\Sid Meier's Civilization 5` tree (37 files, 119.4 MB) and the three Steam
  install files to be replaced (`Assets/DLC/Expansion2/Expansion2.Civ5Pkg` `8833f39f...`,
  `Assets/UI/FrontEnd/MainMenu.lua` `ba20efc7...`, `FrontEnd.lua` `2c335764...`) were copied and hashed into the job's
  `work/mygames-backup`, with a listing of the whole game folder.
- **Documents\My Games\...\MODS:**
  - `(1) Community Patch` (737 files), `(2) Vox Populi` (1,350), `(3a) VP - EUI Compatibility Files` (44).
  - In `(1)`: the proxy as `CvGameCore_Expansion2.dll`; VP's DLL kept as `CvGameCore_Expansion2_x86.dll` (`262aee88...`,
    checked); `vp64helper.exe`; `vpproxy.ini` (`mode=on`, `fallback_dll=CvGameCore_Expansion2_x86.dll`,
    `x64_dir=VP64`, `pack=1`); and `VP64\` = the pack.
- **Steam install:**
  - `Assets/DLC/UI_bc1` (190 files) and `VPUI` (10 files) added.
  - VP's `Expansion2.Civ5Pkg` (`c5886615...`) and `Expansion2/Sounds/XML/MinorCivSounds_VoxPopuli.xml` copied in.
    These two are the only `Expansion2` files that differ in the testbed's pure_vp base.
  - The vp-dll-dev front end (`MainMenu.lua`, `FrontEnd.lua`). It activates CP, VP and EUI and starts a new game
    (Continents, `WORLDSIZE_TINY`, 3 AIs, Prince) 150 s of menu time after the menu came up with the mods active.
  - `cache\luaexec.enabled` for the Lua channel.
- **Not touched:** `config.ini`, `GraphicsSettingsDX11.ini`, `steam_api.dll` and the EXE. `VP64Options.ini` was made
  by the proxy itself at its first boot, with every option at its default (`ServerRenderer = 0`).

### 10.3 The game started by Steam (step 3) [L, 2026-11-15 11:19-11:41 EST]

Session jobs `20261115-111811-5bd7`, `-112107-3e59`, `-112620-2f5f`, `-113212-e314` and `-113939-6f1c`. One game ran
across them; each session job attaches to the running game, and a job ending never ends the game. Commands came from
the workstation (`tools/testbed/live.py send`).

| Time (EST) | What | Result |
|---|---|---|
| 11:19:01 | `steam.exe -applaunch 8930` | Steam started **`CivilizationV.exe` (DX9)**, parent `steam.exe`, with **no launch-option chooser**. That is not the EXE the patch is for, so it was closed by `WM_CLOSE` to its window at 11:21:58 (gone in 40 s; the game's own close handling, no process kill) |
| 11:22:48 | `steam://launch/8930/Dialog` through the shell | Steam started **`CivilizationV_DX11.exe`** (pid 12256, created 11:22:51), parent `steam.exe` (the running client, pid 13228), again with no chooser seen. Modules: `GameOverlayRenderer.dll`, `steam_api.dll`, `steamclient.dll`, `d3d11.dll` |
| 11:22:51-11:26:55 | start to the main menu | Steam's start-up check passed with nothing of ours in its path: the real `steam_api.dll` was untouched, there was no wrapper and no preload. Steam's overlay UI process connected to the game at 11:26:14 |
| 11:26:55 | mods activated at the menu | the proxy booted: `pack ... ok: release Release-5.4.8, 32-bit DLL 262aee88... matches x86_dlls, x64 DLL 29f58e17..., purity 6a0d7b6b... (checked in 326.0 ms)`. `server.exe` (pid 5680) started as the EXE's child and attached in 1.4 s, `kRt_Boot ok`. **No FALLBACK line**, no D125 report. Run folder `My Games\Logs\VP64\run\20261115-112655-12256-1` |
| 11:29:25 | the deferred new game | load screen; Lua channel: `Modding.GetActivatedMods()` = CP `d1b6328c...@151`, VP `8411a7a8...@17`, EUI `24923240...@1`; turn 0, `WORLDSIZE_TINY`, 56 x 36, single player |
| 11:31:01 | load screen closed through the channel (`frontend.ensure_in_game`) | in game |
| 11:34:39-11:35:31 | 10 AI turns (`diplo.arm`, `turns.end_turn` + `wait_turn`) | turns 0 -> 10: 7.4 s for the first, then 3.8-3.9 s each |
| 11:35:55 | `UI.SaveGame("VP64-0323-STEAM-T10")` on the main thread | `ModdedSaves\single\VP64-0323-STEAM-T10.Civ5Save`, 260,504 B, `03ff4f08...` |
| 11:36:15 | `Events.PlayerChoseToLoadGame(<that save>)` on the main thread | loaded in the same process; in game again at turn 10 with the same three mods; the diplomacy handler re-armed (a new Lua state, gen 2) |
| 11:37:35-11:38:0x | 1 more turn | 10 -> 11 in 4 s |
| 11:41:25 | `UI.ExitGame()` through the channel | the EXE ended in 5.5 s with **exit code 0x00000000**; `server.exe` ended with it; no D125 report, no `vp64helper` popup |

Findings:
- **Steam's launch-option chooser never appeared** [L, 2 of 2 starts]. With no launch options set for app 8930,
  `steam.exe -applaunch 8930` starts option 0, the DX9 EXE, and `steam://launch/8930/Dialog` started the DX11 EXE
  [I: why the URL picks DX11 is not known]. So a tool that starts the game through Steam names the URL, never
  `-applaunch`.
- **Steam injects its overlay into `server.exe` too** [L]. `GameOverlayRenderer64.dll` was loaded in `server.exe`,
  and Steam's own `Steam\logs\gameoverlay_renderer.txt` says "Current process: server.exe ... GameID = 8930,
  OverlayGameID = 8930", hooking SetCursorPos and the cursor functions. This file keeps only the last process that
  loaded the renderer, so the EXE's entry was overwritten. `server.exe` has no window and no swap chain in this
  configuration, and the injection did no visible harm.
- **The game was slow to reach its menu** [L]. From the start to the server's boot at mod activation took 4 min
  04 s. The overlay UI's log shows the game rendered no frame from 11:26:25 to 11:27:23 (the mod activation's database
  rebuild). [I: the rest is the opening movie and the first front-end load of this profile.]
- **The menu's 150 s delay counts menu time from the frame deltas** [L]. The new game began about 150 s after the
  activation (11:26:55 -> about 11:29:25). The planned overlay check at the menu was missed because the commands
  meant for it went out after the game had left the menu.
- **DPI on this laptop** [L]. The panel is 3840 x 2160 at 250 %, and the game runs at 1280 x 800 (its own setting).
  Its window covers the top-left 1280 x 800 physical pixels; a DPI-unaware tool sees it as 512 x 320. Steam's overlay
  log reads "SetScreenSize ... (1280, 800) with DPI scale factor 2.50".
- **Screen grabs of this Steam-started game are not black** [L]. A PIL `ImageGrab` showed the front end, the load
  screen and the map. This differs from the `tb` instances started by the harness (`quiet-testbed.md` 21.3).
  [I: the harness's focus guard or the instance's launch path; not compared.]
- **An elevated, maximized Task Manager on the desktop blocks input to the game** [L, with the cause I]. After the DX9
  window closed, Windows gave the foreground to Task Manager. From then on:
  - our job's injected clicks and keys did not reach the game: a click on the advisor popup's "Thank You" button,
    twice, did nothing;
  - `SetForegroundWindow` from the job was refused, also with `AttachThreadInput`.
  - [I: Task Manager runs elevated, and UIPI drops input that a medium-integrity process injects while an elevated
    window is in the foreground.]
  - The Lua channel, the turns, the save, the load and the exit do not need the foreground and all worked.
- **Logs.** The proxy's run folders are under `My Games\Logs\VP64\run\` (`keep_runs=10`), not under the mod folder.
  `Lua.log` gets only "Initializing Lua 5.1.4" with this profile's `config.ini`, so the front end's prints are not
  visible there.
- **The intro video played at both starts.** This profile's `UserSettings.ini` does not skip it. The owner saw it on the
  laptop, and decision D148 (MC, 2026-11-15) now has every client start skip the intro video and turn tutorials and
  advisors off. That order came after this run's last start, so it was not applied here (ticket 9070 makes it the
  default).

### 10.4 The Steam overlay, the pictures and the restore (steps 4, 5 and the end) [L, 2026-11-15 12:01-12:12 EST]

The owner closed the Task Manager window on the laptop at 12:00 (MC #1738). Session job `20261115-114313-ca88` then made a
second Steam start with `steam://launch/8930/Dialog`: `CivilizationV_DX11.exe` pid 5756, parent `steam.exe`.
`SetForegroundWindow` from the job now worked (`foreground` op).
- **Timing.** From the start to the server's boot took about 1.5 min, against 4 min in the first run while the
  window was in the background. Run folder `Logs\VP64\run\20261115-120314-5756-1`: pack ok, server attached, no
  FALLBACK.
- **Window size.** The game's window is 3840 x 2160 while it is in the foreground and 1280 x 800 otherwise, so a
  click aimed by an earlier picture can miss. One such click opened the in-game menu, which Esc closed.
- **Overlay at the main menu** (mods active, 12:04:00). Shift+Tab opened Steam's overlay: the "Back to Game (Shift+Tab)"
  panel was drawn over the menu, and `gameoverlayui64.exe -pid 5756` ran. Shift+Tab 6 s later closed it, and the menu
  was drawn normally. The EXE stayed in the foreground, `server.exe` stayed alive, and there was no D125 report.
- **Overlay in game** (Tiny, turn 0, CP/VP/EUI active, 12:09:02). The two advisor popups were closed first (D114) with
  `Events.AdvisorDisplayHide()` on the main thread. Shift+Tab opened the overlay over the map; Shift+Tab closed it; the
  map and interface were drawn normally. Then one AI turn (0 -> 1 in 7 s) and `UI.ExitGame()` (exit code 0x00000000
  in 4.4 s, `server.exe` gone, no D125 report).
- **Pictures (step 5)** (MC #1735: grabs allowed, cropped to the game window's rectangle, as DIAGNOSTIC because the
  front end is the test switch). Four entries are in the laptop's Visual Checks store, pulled to the workstation
  (`visualcheck.py pull --host laptop`, issue 0323): `vc-20261115-120451-laptop-403f` (menu, overlay open),
  `-120459-laptop-b5bd` (menu, after closing), `-120948-laptop-2f3d` (in game, overlay open) and
  `-120954-laptop-2779` (in game, after closing). Each names the asset set: the laptop's own Steam install, no
  Vibrant Textures (D94). None is undescribed. No RenderDoc and no wrapper were used (MC #1730, 4); a plain grab works
  for a Steam-started game on this laptop (10.3).
- **Restore** (jobs `20261115-121058-c4ad`, then `-121145-0ee7`).
  - *My Games* was put back to the backup and then checked file by file, all 37 files equal. 2,187 files were removed,
    among them the session's own save, its 8 autosaves (Saves and ModdedSaves held no files before, 10.1),
    `VP64Options.ini`, `GraphicsSettingsDX9.ini` (from the DX9 start), EUI's `ModUserData` database, the mods and the
    proxy's run folders. 12 files were copied back: 4 cache databases and 8 logs.
  - *Steam install*: `UI_bc1`, `VPUI` and the added Sounds XML were removed. `Expansion2.Civ5Pkg`, `MainMenu.lua` and
    `FrontEnd.lua` were copied back and equal their backups by SHA-256.
  - The first pass ended with exit 7, because the listing of the game folder found one file the game had written
    itself: `Config.ini.lnk` in the install folder, made at 12:01:30 by the second start. The shortcuts `Logs.lnk` and
    `Saves.lnk` were there before. The second pass removed it (only an `.lnk` at the folder's top made after the
    install began is removed) and ended `ok`: My Games equal to the backup, Steam install equal to before. The open
    install's state file is gone.
  - Not restored, by design: Steam's own records of starting the game (play time and last played in the owner's Steam
    profile, its overlay logs). These are what any start of the game does.

Evidence: `research/06-tooling-and-workflows/evidence/0323/`. It holds the probe, install and restore records; both
runs' `vpproxy.log` and `server.log`; the session record; and the command results (facts, turns, save, load, exit,
overlay). Every file is scrubbed of the user profile path. No pictures are committed; they are in the Visual Checks
store.

## 11. The first playable build and its install instructions (issue 0324, 2026-11-15)

Issue 0324 staged increment 1's first playable build (the thin client: `ServerRenderer = 0`, `config.ini` untouched, no
`vp64helper on`; MC ruling 0324/0323) and wrote the player's instructions, `docs/INSTALL-FIRST-PLAYABLE.md`. Nothing
was published (D27); nothing went into the owner's install (D26).

### 11.1 What ships, and from where [C, 2026-11-15 15:35 EST]

MC ruling (thread 0324, #1911): the build ships **a copy of the pinned layout** `x64-04b1211b-pfdee656` (COMMON 18,
`deps/dll.lock` `release`; the bytes that 0351's validated tier, 0322's human long game and 0323's Steam-started run
used), never a rebuild (pins are copied, `release-driver.md` 0358). The release driver run of the same ticket checks the
driver on main; its bytes are not shipped (`release-driver.md` section 0324).

Staged by `research/06-tooling-and-workflows/evidence/0324/stage_first_playable.py stage`, which runs main c80733b0's
`tools/release/pack.py` and `proxy/tools/derive_purity.py` (the release driver's own pack and purity tools) on the
pinned layout, after checking the layout's `SHA256.txt` (8 of 8). Folder
`F:/c5-64bit-work/0324/stage/VP64-first-playable-VP5.4.8-x64-04b1211b-pfdee656/`:

| Path in the folder | SHA-256 | Size (B) | Source commit / pin |
|---|---|---|---|
| `MODS/(1) Community Patch/CvGameCore_Expansion2.dll` (32-bit proxy) | `75c40cec...54ec` | 1,097,216 | patch fdee65668 (`proxy/`), pin layout |
| `MODS/(1) Community Patch/vp64helper.exe` | `b8ac9a64...8e0f` | 215,040 | patch fdee65668 (`proxy/helper/`), pin layout |
| `MODS/(1) Community Patch/vpproxy.ini` | `70f2c066...8872` | 324 | written by the script: `mode=on`, `fallback_dll=CvGameCore_Expansion2_x86.dll`, `x64_dir=VP64`, `pack=1`, CRLF, three `#` comment lines |
| `.../VP64/CvGameCore_Expansion2.dll` (x64 DLL) | `29f58e17...7b1d` | 23,655,424 | fork 04b1211b8 + patch fdee65668 stubs, pin layout |
| `.../VP64/server.exe` | `5b254430...40e5` | 3,285,504 | patch fdee65668, pin layout |
| `.../VP64/CvGameDatabase_x64.dll` | `9c37b39e...466e` | 778,752 | pin layout |
| `.../VP64/CvLocalization_x64.dll` | `35863ede...7d8a` | 169,472 | pin layout |
| `.../VP64/lua51_x64.dll` | `30724d6d...0f1a` | 173,056 | pin layout |
| `.../VP64/purity.tsv` | `6a0d7b6b...3922` | 5,746 | derive_purity on the fork source 04b1211b8 for DLL 29f58e17: 143 kept, 0 dropped (the same file as 0323's) |
| `.../VP64/manifest.json` | `79427572...bf0` | 1,032 | pack.py: release Release-5.4.8, `x86_dlls` = only the tag's `262aee88...`, built fork 04b1211b8 / tools fdee65668 |
| `LICENSE.txt` | `230184f6...4809` | 35,823 | this repository's GPL-3.0 text (CRLF) |
| `NOTICE.txt`, `BUILD.txt`, `INSTALL-FIRST-PLAYABLE.md`, `SHA256SUMS.txt` | in `SHA256SUMS.txt` | | written by the script; the doc is a copy of `docs/INSTALL-FIRST-PLAYABLE.md` |

`NOTICE.txt` names the licence (GPL-3.0-or-later, D22) and the source: this repository at fdee65668, and the DLL from
the project's DLL fork (its GitHub address) branch `x64-batch2` at 04b1211b8. Both were public on 2026-11-15 [C: `git merge-base
--is-ancestor` on origin/main, `git ls-remote`]. It also carries the third-party notices: Lua 5.1.4's COPYRIGHT and
zlib 1.2.3's licence block, read at staging time from the archives of `deps/third-party.lock` (SHA-256 checked), and
SQLite's public-domain note. None of these texts is committed. Not shipped: PDBs, `civ5save.exe`, and the composite
(`shell_composite.dll`, only needed for `ServerRenderer = 1`, with the MinHook it links).

**Purity check (acceptance 2) [C, 2026-11-15 15:34].** `stage_first_playable.py check` compares every file of the
folder with every file of the same size under test instance c5h-e's `install` (a copy of the pure_vp game install
with VP's DLC folders) and `Documents` (VP 5.4.8's mods), by SHA-256. Result **PASS**: 15 files against 15,782; no
file has a Vox Populi file's name except the proxy's `CvGameCore_Expansion2.dll`; the tag's 32-bit DLL is absent;
LICENSE and NOTICE are present. Negative control: the same check against the pinned layout folder fails with exit 1
(7 files with equal bytes). The binaries hold no build path: their only `.pdb` strings are bare names (`server.pdb`,
...), and there is no user name, e-mail address or machine name in them [C, a string scan of all seven].

### 11.2 The literal-follow test on c5h-f [L, 2026-11-15 15:37-15:57 EST]

test instance c5h-f (F:, claimed through the pool), VP 5.4.8 in mods form.

**Prep (the player's state).** The instance's `(1) Community Patch` DLL is the pin's instance-aware build `3c2f47da...`,
which the harness needs. It was backed up and replaced by the tag's own 32-bit DLL `262aee88...` (`git show
Release-5.4.8:...`), the DLL a player of VP 5.4.8 has.

**Changes from the text.** The document's sections were then followed as written, in Windows PowerShell 5.1, with two
changes:
- `$cp` named the instance's folder. A test instance has its own Documents. The document's `GetFolderPath('MyDocuments')`
  line was evaluated on its own and names `%USERPROFILE%\Documents\My Games\Sid Meier's Civilization 5\MODS\(1)
  Community Patch`.
- `C5_DOCUMENTS` named the instance's Documents for `vp64helper`. Without it the helper would reach the workstation's
  own config.ini.

Scripts and outputs: `evidence/0324/literal/`.

| Section | What was done | Result |
|---|---|---|
| 1.4 runtime check | the registry line | `v14.51.36247.00` |
| 2 DLL check | `Get-FileHash` | `262AEE88...` as the text says |
| 3.2-3.4 rename, copy, check | `Rename-Item`, `Copy-Item -Recurse`, three hashes | the three hashes of the text, in order; the folder as listed |
| 5 first start | harness launch (no focus, capped), main menu, **MODS** (no notice: this profile had accepted it; the three mods already ticked), **Next** | the proxy booted at the activation: `boot: pack ... ok: release Release-5.4.8, 32-bit DLL 262aee88... matches x86_dlls ... (checked in 89.6 ms)`, purity loaded (114 methods, 29 Lua names), `ServerRenderer = 0 (default)`, `VP64Options.ini` created, **server attached after 11.6 s**, `kRt_Boot ok`; no FALLBACK, 0 LOUD lines |
| 5 game | the instance's front end loaded the harness save `C5H-0366-TINYB_0008` by itself (its auto-load, not a document step); "Continue Your Journey" clicked | in game at turn 9, the map drawn by the EXE as stock (DIAGNOSTIC vc-20261115-154717-workstation-d492); two AI turns 9 -> 11 through the server; harness stop rc 0, server.exe ended with the EXE, leftovers clean, no report folder, config.ini unchanged (`b494c28f...`) |
| 6 off | `& "$cp\vp64helper.exe" off \| Out-Host` | `off: ok: config.ini ...: restored (none); ...vpproxy.ini: mode=off`, exit 0, config.ini unchanged |
| 6 off, played | launch, MODS, Next | `Logs\VP64\vpproxy.log`: `mode=off: the original 32-bit DLL ...CvGameCore_Expansion2_x86.dll loaded ...; no server is started`; no run folder, no server.exe; the front end loaded the turn-11 autosave that the 64-bit session had written, and the 32-bit DLL played it (turn 11 on screen); harness stop through `stop_nolua` rc 0 |
| 6 on again | the `mode=` line edited back | a line-only edit gives the shipped `vpproxy.ini` bytes again (`70f2c066`, checked on a scratch copy). This run's own edit also changed the `#` comment, which names both modes: a fault of the test's text replacement, not of the document |
| 7 uninstall | `vp64helper off`, the `Remove-Item` and `Rename-Item` lines, `VP64Options.ini` deleted | `262AEE88...` as the text says; the folder back to VP's DLL and modinfo |

**Restore.** The instance's own `3c2f47da...` DLL was copied back and checked. The six autosaves, the run folder and
`Logs\VP64\vpproxy.log` of this test were removed. `provision.py verify c5h-f` (full) ok, no error, no warning; claim
released. Other tickets' runs under `Logs\VP64` were left (the document's step 7.3 is optional).

**Corrections the test made to the text:**
- the mods are usually ticked already (step 5.2 now says "make sure ... are ticked");
- the activation shows "Configuring Game Data... Please Wait." for 1-2 minutes;
- the log lines' wording (`boot: pack ... ok: release Release-5.4.8`, then `boot: server attached`);
- where a mode=off start logs (`Logs\VP64\vpproxy.log`, no run folder);
- the helper's real output line (`off: ok: ...`);
- the Notepad edit names the `mode=` line.

### 11.3 Findings for the thin client

- **VP's installer deletes the whole `(1) Community Patch` folder before it copies its own** [C: `VPSetupData.iss` of
  Release-5.4.8, `[InstallDelete]` line 92; also `(2) Vox Populi`, the other VP folders and `My Games\...\cache`].
  Reinstalling or updating Vox Populi therefore removes every file of the patch, `VP64\` included. Only what the patch
  wrote under `My Games` stays (`VP64Options.ini`, `Logs\VP64`, `VP64\reports`). This corrects the assumption of 7,
  item 4, that a VP update leaves the patch in place and switched off: that happens only when the kept
  `CvGameCore_Expansion2_x86.dll` differs from the manifest. For epic 2600: the installer must run again after every VP
  install.
- **`vp64helper off` without a side file reset a player's own `1` in the A'' keys: fixed by issue 0378 (2026-11-15),
  see 11.4.** [L hermetic, 2026-11-15 15:28, helper vp64helper.exe `b8ac9a64...` of the pinned layout
  `x64-04b1211b-pfdee656`, scratch copy of c5h-e's config.ini with `FluidFOW = 1`]: output `restored stock:FluidFOW`, the
  key back to `0`. That was the helper's safety path of then (`release-driver.md` W3c.4: "without a usable side file it
  writes the stock values"). In the thin client, where `on` never ran, it changed a hand-set `Decal`, `Forest`, `FOW`,
  `FluidFOW`, `DistanceFog` or `YieldIcons`. With a stock config.ini it changed nothing (`restored (none)`, hash
  unchanged). The instructions told such players to use the Notepad edit (removed 2026-11-15 by 0378). *Corrected
  2026-11-15 (issue 0378): the inference about the session rule is now confirmed, 11.4; was "[I, not tested]".*
- **The helper's output reaches PowerShell when piped** [L]: `& vp64helper.exe off | Out-Host` waits for the
  GUI-subsystem helper, prints its line and sets `$LASTEXITCODE` (0). Without the pipe, PowerShell does not wait for a
  GUI program.
- **A `mode=off` start writes `Logs\VP64\vpproxy.log`** (build line, `mode=off`, the 32-bit DLL loaded, "no server is
  started") and no run folder [L].
- **A save that the 64-bit session wrote played on the 32-bit DLL** [L, one autosave, turn 11, by picture; which file
  the front end chose was not logged]. The save tests (D24, 0351) are the systematic evidence.

### 11.4 `vp64helper off` keeps the player's own values; the session rule on such a config (issue 0378, 2026-11-15)

**The fix [C, hermetic tests 2026-11-15 21:02-21:10 EST, branch task-0378-helper-off-keeps-keys].** `cfgini::Off`
(`proxy/helper/proxy_cfgini.cpp`) without a usable side file no longer writes anything into config.ini:
- **Side file missing** (`on` never ran, as in the thin client, or the file was lost): config.ini is left byte for byte.
  The helper's line says so: `off: ok: config.ini <path>: no side file <path>: config.ini left as it is, no key
  written; keys at 1 left as they are: FluidFOW (the player's own values, or the patch's if its side file was lost);
  <vpproxy.ini>: mode=off`. A stock config.ini gives the same line without the `keys at 1` part. `cfgini::Result` has a
  new `note` field for the case, and names each of our keys at 1 `left:<key>` (not the stock-off pair OverlayDebug,
  ColorKeyEdit). Exit 0, `mode=off` written as before.
- **Side file unusable** (garbage, a key missing, a key neither ours nor former): config.ini left as it is; the side file
  is moved to `vp64-config-side.ini.unusable` (kept for a report; replaces an older one), so that a later `on` no longer
  refuses; the line names the reason (`side file ... unusable (side file line 1 not understood): config.ini left as it
  is ...; the side file moved to ...`). `on`'s refusal text now says that `off` moves the file aside (was "it writes
  the stock values").
- **`failed`** (the D33 failure path): its helper.log line is `not restored: <the same text>` instead of `restored:`;
  `failed=1` is still written; the popup says "Your config.ini was left as it is: the patch's record of your own settings
  (vp64-config-side.ini) was missing or unreadable, so it changed nothing" instead of "is back to your own settings".
- With a side file nothing changed: `on` records the player's values (a key already at 1 is recorded as `1`), `off` gives
  exactly them back (byte compare).
- The trade-off: a config.ini that holds all of D33 by hand (or whose side file was lost after `on`) stays in D33 after
  `off`; the 32-bit DLL then draws the dark red map (section 8). That is now the player's to change; the off line names
  every key left at 1. Before 0378 such a file was reset to the stock values, and a player's own 1 with it.

**Tests [C, 2026-11-15].** `python -I proxy/tools/test_cfgini.py --scratch C:/c5-64bit-work/0378/cfgini --asan`
(through `quietlock.py run`): **12/12**, `cfgini_unit` **169/169** plain and under MSVC `/fsanitize=address` x86 (canary
caught), 0 skipped. New cases: the player's FluidFOW = 1 kept through `on` and `off` (side file `FluidFOW=1`, original
bytes back); `off` without a side file keeps FluidFOW = 1 byte for byte and reports `left:FluidFOW` only; a stock
config.ini without a side file (negative control: unchanged, note, no `left:`); a read-only config.ini without a side
file (`off` ok, nothing written); a corrupt side file and one missing a key (config.ini left, the file moved aside byte
for byte, `off` twice ok, `on` works again); all keys ours with the side file deleted (left at 1, never 0); the
`unknownkey` case (a `Terrain=` line) now on the same path. `python -I proxy/tools/test_vp64helper.py --scratch
C:/c5-64bit-work/0378/helper --asan`: **236/236** (clang build and the ASan build, 111 checks each under ASan, no
report), with the helper-level cases: player 1 through `on`/`off`, `off` with no side file (exit 0, bytes kept, the line
names the case and FluidFOW, no `stock:`), `off` with a corrupt side file (exit 0, `mode=off`, file moved aside, `on`
works again), `failed` with no side file and FluidFOW = 1 (exit 0, bytes kept, `failed=1`, helper.log `not restored:`,
the popup's "left as it is" line, Try again offered). **Negative control:** the same unit against main 0e43a2d0's
`proxy_cfgini.cpp`: **157/169**, the 12 new checks fail (`stock:FluidFOW` written over the player's 1, the read-only
file refused, the unusable file deleted), outputs `C:/c5-64bit-work/0378/cfgini-old.txt` (removed at hand-back).

**Not in a shipped build yet.** The staged first playable build (11.1) carries the helper of the pinned layout
`x64-04b1211b-pfdee656` (`b8ac9a64...`, repository fdee65668), which still has the old behaviour. The fix reaches players
with the next layout built from a repository commit that contains it. `docs/INSTALL-FIRST-PLAYABLE.md` section 6 now
describes the fixed helper (the Notepad workaround for a player's own 1 removed; the `no side file ... left as it is`
line named).

**The proxy's session rule on such a config: a D33 session [C code + unit 2026-11-15; L for the mask 2026-11-14].**
- config.ini `FluidFOW = 1` with every other key stock gives the EXE's config mask **0xFFEF7FF7** (bit 15, 0x8000,
  cleared) [L: `release-driver.md` W3b.4, oldpc tb2, 2026-11-14 02:34, "masks cfg = view = 0xFFEF7FF7"].
- The rule (`proxy/src/proxy_session.cpp` `Classify`): D33 when any rule bit is clear; rule bits **0x0003C090** = Decal,
  Forest, FOW, FluidFOW, DistanceFog, YieldIcons (our keys minus the stock-off pair). So a single hand-set 1 in any of
  the six makes a D33 session [C].
- `python -I proxy/tools/test_proxy_session.py --build <unused> --scratch C:/c5-64bit-work/0378/session --only unit -v`
  (2026-11-15 21:08): `session_unit` **68/68**, among them "the stock mask with any ONE rule bit cleared is a D33 session
  (each of the 6)" and "SessionKind with a test mask, FluidFOW off: D33 ... config mask 0xFFEF7FF7, rule bits 0x0003C090,
  rule keys off: FluidFOW". The loader case `fluidfow-only` (mask 0xFFEF7FF7, a bad pack) gives NO PLAY, exit 3 and
  `vp64helper failed --pid ... --config ...` (proxy-design 22.8, last run there; not rerun here: it needs a server build).
- Consequence for the thin client: a player with one of the six at 1 who meets any 64-bit failure gets the D33 path
  (the game ended, `failed`), not the boot fallback to the 32-bit game that a stock config.ini gets. With 0378 that path
  no longer changes their config.ini (the side file is missing, so `failed` leaves it and writes `failed=1`); the next
  start is the 32-bit game with their own settings. Whether such a player should rather get the boot fallback is a
  question for the session rule's owner, not changed here [I].

## 12. The installer build (issue 2602, 2026-11-16)

Worker-2602 of epic 2600, branch `task-2602-build`. Code: `tools/installer/` (`build_installer.py`, `patch64.iss`,
`notices.py`, the stand-in `install_stub.iss`), tests `tools/harness/tests/test_installer.py`; how to build, the
parameters and the exit codes: `tools/installer/README.md`. Install, update and removal are issue 2603's
`install.iss` (section 13), included inside `patch64.iss`'s `[Code]`.

### 12.1 What the build does [C: the code; L: the hermetic tests, 12.5]

`python -I tools/installer/build_installer.py --work <take> [--work43 <the -m43 take>] --out <dir> [--test-build]`
reads each work folder's `state.json` (`build` and `pack` stages must be `ok`), checks each pack against its manifest
(every named file's SHA-256, no unnamed file), the 43 folder by `"major_civs": 43`, one release and one configuration
for both, and without `--test-build` runs `take_release.py <tag> --art-check --work <dir>` (D162) before staging and
again with `--build-folder` on each staged variant. It stages `<out>/payload/std|m43/` with exactly the files that go
into `(1) Community Patch` (the lead's layout: the proxy as `CvGameCore_Expansion2.dll`, `vp64helper.exe`,
`vpproxy.ini` with 0324's shipped bytes, `VP64-LICENSE.txt`, `VP64-NOTICE.txt`, `VP64\` = the pack byte for byte, and
for i2 `shell_composite.dll` with a `shell_composite.sha256` written by `proxy/tools/shell_manifest.py`'s
`manifest_text`), writes `payload.iss` (the defines, and a Pascal procedure `P64Data` that fills the accepted 32-bit
DLLs per variant, the version table and the payload's SHA-256 list) and compiles `patch64.iss` with ISCC.

- **ISCC** is `C:/Program Files (x86)/Inno Setup 6/ISCC.exe`, SHA-256 `29856cf8...7660f` [C, 2026-11-16 22:44]; any other
  is refused (exit 4). Nothing was installed (MC #3196).
- **The notices** reuse 0324's logic (`stage_first_playable.py` `licence_texts`/`notice`), made general in
  `tools/installer/notices.py`: commits from the build stage's outputs, the Lua and zlib archives through
  `tools/x64-dll/thirdparty.py` (`deps/third-party.lock`, SHA-256 checked, offline), MinHook's licence from
  `shell/third_party/minhook/LICENSE.txt` for i2 only, and Inno Setup's own `license.txt` read from the compiler's
  folder. None of these texts is committed. The notice is also the installer's information page (`InfoBeforeFile`).
- **The patch release's name** in `VP64-Patch-<release>-for-VP<x.y.z>.exe` defaults to the standard build's layout
  name (`x64-<fork8>-p<tools8>`, as 0324 named its folder); `--release-name` sets another. `<x.y.z>` comes from the
  version table's row of the standard pack's first `x86_dlls` hash (the tag's DLL), else from the release name.
- **The configuration** (`thin` | `i2`) is the pack manifest's `shell_config` (12.4); there is no switch.
- **Exit codes of the build:** 0 built, 1 failed, 2 usage, 3 the gate refused the compile (`perf/quietlock/gate.py`
  `require` before ISCC), 4 refused.

### 12.2 The minimum Visual C++ runtime [C: PE headers and build records, 2026-11-16]

- The PE header's linker version does **not** give the toolset: every x64 file of the pinned layout
  `x64-04b1211b-pfdee656` and of the 3500 take (`server.exe`, the x64 DLL, the three libraries) says linker 14.0,
  because they are linked by `lld-link` (LLVM 19.1.7), which writes 14.0 [C, 2026-11-16 scratch `peinfo.py`].
- Their imports are `MSVCP140.dll`, `VCRUNTIME140.dll`, `VCRUNTIME140_1.dll` (the x64 DLL and `server.exe`) and the
  UCRT `api-ms-win-crt-*`: they link the MSVC STL of the Visual Studio toolset they were built with.
- `tools/x64-dll/build.py` records that toolset in the build's `build-summary.json` (`versions` "MSVC
  (VCToolsVersion)", e.g. `14.43.34808` in 0441's release build). So the build takes the minimum runtime from the
  `build-summary.json` under the build stage's `x64_out` (the highest of the variants; graded C in the build record) and
  the installer compares the registry's `Major`.`Minor` (`HKLM64\SOFTWARE\Microsoft\VisualStudio\14.0\VC\Runtimes\x64`,
  `Installed` = 1) with it. [I: a runtime of the same major.minor or later runs binaries of that toolset; Microsoft's
  rule for the 14.x runtime, not tested here.]
- When the record is gone (the 3500 take's `x64_out` was removed after its run), the build falls back to the build
  machine's installed runtime (here `14.51.36247`) and grades it **I** in the record. A take for a release must keep
  its `x64_out` until the installer is built.

### 12.3 Reproducible: the same work folders give the same payload and the same `.exe` [L, 2026-11-16 23:05]

- Every staged file and `notice.txt` gets the fixed time `FIXED_MTIME` = 2026-01-01 00:00:00 UTC; `[Setup]
  TimeStampsInUTC=yes`. Inno Setup stores each file's time in the setup data (the log shows "Time stamp of our file:
  2025-12-31 19:00:00.000", local time).
- Three builds of the same fixture work folders into three different `--out` folders gave the same `.exe`,
  1,700,005 bytes, SHA-256 `c90476a2...` (0 differing bytes). Two ISCC compiles of one staged folder: equal; the same
  folder with its file times touched to the present: another `.exe` (`dd835e90...`). So the compile time is not in the
  `.exe`; the file times are, and fixing them makes the build byte for byte reproducible. (The out folder's path is in
  `payload.iss` but only as a source path; it does not reach the `.exe`.)
- The hermetic test `test_build_is_reproducible` builds twice and compares the payload list, `payload.iss` (out path
  masked) and the `.exe`'s SHA-256.

### 12.4 The shell_config field (MC #3197) [C, tests 2026-11-16]

- `tools/release/descriptor.py`: optional `shell_config`, `"thin"` | `"i2"`, any other value a `DescriptorError`;
  absent = thin (`d.shell_config` None, `d.shell_configuration` "thin"). No existing descriptor has it.
- `tools/release/pack.py --shell-config thin|i2`: written into the manifest as `"shell_config"`; without the option the
  manifest has no such key. **The build's configuration** is `i2` when the layout carries the compositor
  (`shell_composite.dll`, an x86 image, in `proxy/bin/` or `composite/bin/`), else `thin`; a disagreement is refused
  (exit 1, nothing written), as are two compositors; for i2 a `shell_composite.sha256` in the build must name the
  build's proxy and compositor. `stages/pack.py` passes the descriptor's value only when it has one (inputs hash and
  outputs unchanged otherwise).
- Byte for byte unchanged: `tools/release/tests/test_take_release_shell_config.py` runs the merge base's `pack.py` and
  this one on three fake layouts (22, 43, a layout with a compositor) and compares every file; and the branch's
  `pack.py` on the inputs of the real take `C:/c5-64bit-work/3500/releases/Release-5.4.8` (layout
  `x64-99fb2c1c-p0ea6fd7`, purity, the tag's DLL) gave its recorded pack, 7 of 7 files equal, manifest `285f6da9...`
  [L, 2026-11-16 22:48].
- **Finding (fixed by issue 0464, 2026-11-17):** the build stage laid out no compositor (`stages/build.py` copied `bin/`
  and `proxy/bin/`; the compositor is built by `shell/build.cmd`, laid out by hand in evidence scripts such as 0382's
  `composite/bin/`), so a take of an `i2` release stopped at `pack`. Since 0464 the build stage builds it and lays it out
  in `proxy/bin/` (12.4a).

### 12.4a The i2 take (issue 0464) [C, hermetic tests 2026-11-17]

- **The candidate descriptor dropped `shell_config`** [C, `stages/testdata.py` `s_descriptor` before 0464]: testdata's
  candidate (`<work>/testdata/<tag>.json`, `tools/release/README.md` 1a) was written field by field and had no
  `shell_config`; every stage after testdata reads the candidate (`Driver.desc_for`), so build and pack saw none and an
  `i2` release would have been built and packed as thin with exit 0. Fixed: the candidate carries the base descriptor's
  value (absent stays absent), and `build` and `pack` fail when the run's own descriptor names a `shell_config` and the
  candidate names another or none (MC #3827: fail loud, never read the other descriptor).
- **The i2 layout:** `x64-<commit8>-p<tools7>/proxy/bin/` gets `shell_composite.dll` and `.pdb` (`shell/build.cmd` with
  `C5_SHELL_BUILD=<work>/build/shell-<tools7>`, under `quietlock.py run`, same repository commit as the server and the
  proxy), `shell_composite.sha256` (proxy + compositor, `shell_manifest.py` format), `shell_composite.ini` and
  `MinHook-LICENSE.txt`; the stage ends with `pack.check_shell_config(layout, 'i2')`. A thin take's files, inputs and
  outputs are byte for byte those of the stage before 0464 (`tools/release/tests/test_take_release_i2_compositor.py`
  runs the build stage of 63da63dc7 and the new one on the same fake inputs). No real i2 take ran (needs the i2-rc1
  pins, 0463).
- **Closed by 0490 (2026-11-17, 12.4b): the defaults now equal the ini and the installer ships it.** Kept as found:
  **The compositor's built-in defaults are not `shell_composite.ini`'s** [C, `shell/composite/shell_composite.cpp`
  `struct Config` / `ReadConfig`, 2026-11-17]: each key is read from `VPSHELL_<KEY>`, else `[composite]` of
  `shell_composite.ini` beside the DLL, else the default. Defaults vs the committed ini: `insert` clear vs `tagged`,
  `tap` 0 vs 1, `lockstep` 0 vs 1, `handover` 0 vs `ring`, `depth_write` 0 vs 1, `shadow_tap` 0 vs 1, `ice_tap` 0 vs 1
  (others equal or test-only). The proxy reads `model_fow` from the same file (`proxy/src/proxy_shell.cpp`, ticket
  0339). The installer (`build_installer.py` `stage_variant`, `install.iss`) ships `shell_composite.dll` and `.sha256`
  only, so an installed i2 patch would run the compositor in a configuration no test ran [I: not run live]. The release
  layout carries the ini since 0464; the installer does not copy it yet. The MC opened ticket 0490 for it (2026-11-17,
#3832): built-ins equal to the shipped ini with a test comparing them, the installer ships and removes the ini, a
missing ini logged.

### 12.4b The compositor's ini in the installer; one truth for its defaults (ticket 0490, 2026-11-17) [C code; L hermetic tests]

Closes the open point of 12.4a (0464's finding, MC #3830: the compositor's built-in defaults were not the shipped
`shell_composite.ini`'s, and the installer shipped only `shell_composite.dll` and `.sha256`).

- **Defaults = the shipped ini** (`shell/composite/shell_composite.cpp` `struct Config`): `insert` tagged, `tap` 1,
  `lockstep` 1, `handover` ring, `depth_write` 1, `shadow_tap` 1, `ice_tap` 1 (were clear, 0, 0, v3, 0, 0, 0). A
  compositor without its ini, or an ini missing a key, now runs the shipped configuration. The DLL logs every value it
  uses, how the ini differs from the defaults, and a missing, unreadable or sectionless ini once (CONFIG ERROR with the
  path and the Windows error); `shell/tests/test_config_defaults.py` compares the values with the shipped ini and with
  no ini and fails when either changes alone. Details: `research/05-graphics-composition/renderer-in-server-design.md`
  section 5, "The compositor's configuration has one truth".
- **`build_installer.py`:** for an i2 release `Work` takes `shell_composite.ini` from beside the build's compositor
  (`<layout>/proxy/bin/`, laid out by take_release since 0464, or `composite/bin/`) and refuses a build without it
  (exit 4, "has no shell_composite.ini beside the compositor ... a layout older than ticket 0464 cannot be installed");
  `stage_variant` copies it byte for byte into the variant folder beside `shell_composite.dll`. It is then an ordinary
  payload file: listed with its SHA-256 in `payload.iss`, given `FIXED_MTIME`, installed and recorded as `added`. A thin
  layout is unchanged (no ini copied; the thin payload test is unchanged).
- **`install.iss`:** an i2 install refuses a payload without `shell_composite.ini` (as it refuses one without the DLL or
  the manifest), before anything changes. Removal by the record deletes it like every added file; an ini the player has
  edited since the install is **left in place** with the note "left as it is (changed since the install)", like
  `vpproxy.ini` [L hermetic]. The hand-install removal (`P64RemoveHand`) deletes it too.
- **Not changed:** `shell_composite.sha256` (`proxy/tools/shell_manifest.py`) still names only the proxy and the DLL; the
  proxy does not check the ini (the player may edit it; the DLL re-reads it live).
- **Tests** [L 2026-11-17, branch task-0490-compositor-defaults]: `tools/installer/tests/test_install_removal.py`
  (i2 payload with the ini: installed byte for byte and recorded, removed; i2 without the ini refused, tree unchanged; an
  edited ini left on removal; an i2 hand install removed with its ini) and `tools/harness/tests/test_installer.py`
  (the i2 fixture's layout carries the ini; the payload has it byte for byte and the stub record lists it; an i2 build
  without it refused). Results in the ticket's log.

### 12.5 The installer: pages, checks and silent runs

Pages as 4.1: welcome (`WelcomeLabel1/2` name the release and VP; TEST BUILD marked), the notice
(`InfoBeforeFile`), *What to do* (an exclusive option page; *Remove* enabled only when `P64FindInstalled` finds a record
under the My Games folder chosen so far, or a hand install, and *Install* then reads *Update ... (found: ...)*; a check box
"also remove logs, reports and your settings (VP64Options.ini)" (ticket 0623; was "also remove the patch's logs and
reports")), My Games (Inno's destination page, `DefaultDirName={userdocs}\My
Games\Sid Meier's Civilization 5`), the game folder (VP's pre-fill: `{commonpf32}\Steam\...\Assets\DLC` then
`HKCU\SOFTWARE\Firaxis\Civilization5 LastKnownPath`; then `HKCU\Software\Valve\Steam SteamPath` and every `"path"` of
`steamapps\libraryfolders.vdf`; asked on *Remove* too, because a hand install in a modpack is found through it), the
checks (a memo page, filled when shown; Next re-runs them), ready (form, folder, version, variant, configuration, folders
written), install, finished (how to tell it runs, the off switch, the report and record folders; or the failure text).
`PrivilegesRequired=lowest`, `Uninstallable=no`, `CreateUninstallRegKey=no`, `ArchitecturesAllowed=x64 arm64` (corrected 2026-12-02, ticket 5084: was `x64`, which
refused Windows on ARM; ARM64 gets an "untested platform" page, [windows-arm64.md](windows-arm64.md)), no 64-bit
install mode (the registry check names `HKLM64` itself), `Compression=lzma`, `SolidCompression=yes`,
`CloseApplications=no`; nothing is written to the registry.

- **One check function, two callers.** `RunChecks` runs the checks of 4.2-4.5 in order (game running; then for
  *Remove*: a record or a hand install; for *Install*: the game folder, VP found exactly once, the hash, the variant,
  write access, i2's config.ini, the runtime) and is called by the checks page (interactive, with the runtime's
  Continue/Stop box and the offer to open a link) and always by `PrepareToInstall`. A silent run is decided only there.
- **Defined exit codes of a refusal** [L, the tests]: `PrepareToInstall` returning the refusal text ends a silent
  run with **exit 7** and the text in the log (`REFUSED: ...`); `InitializeSetup` returning False ends it with exit
  **1**; failures after the copy use `GetCustomSetupExitCode`: **20** install failed, **21** removal failed, **22**
  payload damaged. `NextButtonClick` returns True in silent mode, so no silent run ends on Inno's own page logic.
- **The payload** is two `[Files]` entries (`payload\std\*`, `payload\m43\*`) with `DestDir: {tmp}\payload\<variant>` and
  `Check: P64ShouldExtract(<variant>)` (true only for *Install* and the variant the hash chose): only the chosen
  variant is extracted, nothing for *Remove*. At `ssPostInstall` every extracted file is checked against the build's
  SHA-256 list (exit 22 on a mismatch), then `P64Install(MyGames, CpDir, {tmp}\payload\<variant>, variant, config,
  release)` runs; *Remove* calls `P64Remove` (a record) or `P64RemoveAt` (a hand install). Inno deletes `{tmp}` at exit.
- **The running game** is read with WMI (`WbemScripting.SWbemLocator`, `Win32_Process`, `ItemIndex`): the three game
  EXE names, and `server.exe` only when its path has a `\VP64\` folder. In test mode only processes whose path lies
  under `/P64PROCROOT` count: the workstation runs other teams' games.
- **Test mode** `/P64TEST=1` refuses to start (exit 1) without `/DIR`, `/GAMEDIR` and `/P64PROCROOT`, so a test never
  falls back on the real Documents folder; it allows `/P64STARTMENU=<folder>` (ticket 5456, 2026-12-10: the folder of
  the Start-menu entry "make a bug report"; without it no entry is made or removed, so a test never touches the real
  Start menu; the entry itself: `tools/installer/README.md`), `/P64RUNTIME=ok|missing|old` (the registry is then not read) and
  the stub's `/P64STUBFAIL`. A silent run that finds the runtime missing or old refuses (exit 7): no one answers the
  Continue/Stop box.
- **Not verified:** the interactive pages (no window was shown on the workstation: every run was silent on a hidden
  desktop); the Steam library scan and VP's pre-fill against a real Steam install; a running game seen without test
  mode's path filter; the write-access refusal (no test makes a folder unwritable); an install of real release files on a
  test instance and the game started from it (12.6's real-include tests use fixture files; issue 2604 does instances).

### 12.6 Tests [L, 2026-11-16, branch task-2602-build]

All through `perf/quietlock/quietlock.py run`:
- `python -I -X utf8 -m unittest discover -s tools/harness/tests -p test_installer.py -v`: **25/25** in 75 s (final run 23:3x; first 97 s), 0
  skipped (2026-11-16 23:3x). `InstallerTests` (the stub include, 19): the build's payload layout, notice and record;
  the build reproducible (`.exe` SHA-256 equal); the build's refusals (exit 4: pack stage not ok, 43 folder as `--work`
  and 22 as `--work43`, two releases, no `vp64helper.exe`, i2 without a compositor, D162 without `--test-build`,
  `--version-table` without `--test-build`, another ISCC, a pack file changed after its manifest, a non-empty
  `--out`); the toolset fallback graded I; silent runs: the mods form, the modpack form under an arbitrary DLC name,
  the 43 variant chosen by hash, both forms refused, two modpacks refused, no VP refused with the link, a known other
  release (9.9.8) and an unknown DLL refused with the link and the exact texts of 4.3, not a game folder, a running
  `CivilizationV_DX11.exe` (a copy of ping.exe, ended by its handle) refused, a `server.exe` outside `VP64` ignored and
  one in `VP64` refused, the runtime missing and old refused, test mode without `/DIR` or `/GAMEDIR` exit 1, a bad
  `/ACTION` exit 1, removal and "nothing to remove" (7), the stub's failures 20 and 21. Every refusal is checked to
  have written nothing into My Games. `InstallerI2Tests` (2): the compositor and a `shell_composite.sha256` that
  `shell_manifest.py check` accepts, MinHook in the notice; config.ini missing refused, present installed.
  `InstallerRealTests` (4, with 2603's `install.iss` and its stand-in helper built by clang): a thin install (the proxy
  in place, VP's DLL kept byte for byte, the record) and its removal (the folder back to VP's DLL alone, byte for
  byte); the stale i2 record (12.7) and its failure; a stale thin record runs no helper.
- `python -I -X utf8 -m unittest discover -s tools/release/tests` (the whole tools/release suite with the shell_config
  change): 353 tests, 352 passed and 1 failed (`test_descriptor` `test_wrong_types` lists every field and did not know
  `shell_config`); fixed in the test, then `-p "test_descriptor*.py"` **63/63** (2026-11-16 23:2x). The new
  `test_take_release_shell_config.py`: **14/14**.
- 2603's `python -I tools/installer/tests/test_install_removal.py` on this branch's final `install.iss` (with 12.7 and 12.8): **33/33** in 259 s (3 assertions changed for 12.8). `tools/harness/tests/test_safety_static.py`: 55 passed.

### 12.7 A stale i2 record: the new helper's `off` first (2603's open point 13.7; lead-2600, 2026-11-16) [C, L hermetic]

When Vox Populi's installer has deleted an i2 install's files, the record is stale and config.ini may still hold the
patch's settings with the patch's helper gone. `P64Install` now calls `P64StaleHelperOff(MyGames, PayloadDir)` first
(`install.iss`): for a stale record of configuration `i2` while `vp64-config-side.ini` is beside config.ini, it runs
the **new payload's** `vp64helper.exe off --config <My Games>\config.ini --options <{tmp}\p64-stale-off>\vpproxy.ini
--vp64-options <My Games>\VP64Options.ini` (the `--options` file a scratch copy of the payload's `vpproxy.ini`, so the
payload stays as built); exit 0 lets the install go on (`P64CleanStale` then removes the record), anything else refuses
the install with nothing installed (exit 20, "... could not put your own values back (exit N); nothing was installed").
Tested with 2603's stand-in helper: the calls are `on`, `off` (the scratch options file), `on`; the second `on`'s side
file equals the first's (the player's own config.ini was recorded, not the patch's settings); the removal gives the
original config.ini back byte for byte; `off` exiting 5 installs nothing and leaves config.ini and the folder as they
were; a stale thin record runs no helper. Not run with the real helper (13.7's second point).

### 12.8 A test build of real bytes, installed and removed (2026-11-16 23:2x) [L]

`F:/c5-64bit-work/2600/realtrial/` (scratch, removed at hand-back): a synthetic take state naming the pinned layout
`x64-04b1211b-pfdee656` (proxy `75c40cec...`, helper `b8ac9a64...`) and the pack 0324 staged from it (manifest
`79427572...`), built with `--test-build` (no `build-summary.json`, so the minimum runtime was the build machine's
`14.51.36247`, graded I).
- **Size and time:** payload 12 files, 29,423,622 B; the `.exe` **7,508,345 B** (lzma solid), built in 15.1 s and 9.4 s
  (the compile included). The two builds were byte for byte equal (`5785487e...`). A 43-civ variant beside it was not
  built (no 43 pack of this layout); [I] solid compression shares the five equal files, so it adds less than its size.
- **Silent install** (test mode, hidden desktop, a synthetic tree under `C:/c5-64bit-work/2600/w2602/realrun`, VP's
  tag DLL `262aee88...` copied from the 3500 take's inputs): exit 0; `(1) Community Patch` held the proxy
  `75c40cec...`, the kept `CvGameCore_Expansion2_x86.dll` `262aee88...`, `vp64helper.exe`, `vpproxy.ini`, the notices
  and `VP64\`; the record and the backup `backup\262aee88...`.
- **Removal failed, exit 21:** the record's removal ran `vp64helper off --config ... --options ... --vp64-options ...`
  and **the pinned helper `b8ac9a64` exited 2**: it is built from repository fdee65668, before issue 0030 added
  `--vp64-options` (commit e7230034), and its usage text is `vp64helper on|off|status [--config <config.ini>]
  [--options <vpproxy.ini>]`, exit 2 = usage [C: `git show fdee65668:proxy/helper/vp64helper.cpp`, lines 642-646].
  2603's removal refused correctly and changed nothing, but every thin install of a pre-0030 layout could not be removed.
- **Fixed** in `install.iss` `P64HelperOff` (13.4 step 3, corrected): `off` runs only when a side file is beside
  config.ini, i.e. when `on` ran (a thin install never runs `on`; without side files `off` changes neither file,
  section 9 and 11.4). 2603's tests that counted an `off` call for a thin removal and a hand-install removal now expect
  none (`tools/installer/tests/test_install_removal.py`). An i2 install still needs a helper with `--vp64-options`
  (issue 0030 or later): the i2 configuration does not exist without it.
- **After the fix** (2026-11-16 23:3x, the same inputs rebuilt): `.exe` 7,507,699 B, `7dc686d0...`, two builds equal
  (9.1 s, 10.9 s); install exit 0 as before; removal **exit 0** ("no side files ... `vp64helper off` has nothing to put
  back, skipped"), `(1) Community Patch` back to VP's DLL alone, `262aee88...` byte for byte, config.ini unchanged, My
  Games back to `MODS` and `config.ini`. The hermetic thin case now also runs the removal with a stand-in helper that
  exits 2 on `off` (as the old helper does) and expects exit 0 and no helper call.

## 13. Install, update and removal as built (issue 2603, 2026-11-16)

Written by worker-2603 (epic 2600, account B). The code is `tools/installer/install.iss`, Pascal Script for Inno
Setup 6.2.2 (the owner's installed `ISCC.exe`, SHA-256 `29856cf8...`), an include **without a section header**: the main
script (`patch64.iss`, issue 2602) `#include`s it inside its `[Code]` section. Every name starts with `P64`. It
implements section 4.6; where it goes beyond it, this section says so. [C: the code and the hermetic tests of 13.6;
nothing of it has run on a test instance or against a real release pack yet.]

### 13.1 The interface

| Function | What it does |
|---|---|
| `P64Install(MyGames, CpDir, PayloadDir, Variant, Config, Release, var Err): Boolean` | an earlier install found by its record is removed by that record first (an update), a hand install in CpDir likewise, a stale record cleaned; then the install of 13.3. `PayloadDir`'s content is exactly what goes into CpDir. Variant `std`/`m43`, Config `thin`/`i2` |
| `P64Remove(MyGames, RemoveLogs, var Err): Boolean` | removal by the record (13.4). True with a non-empty Err = removed, with notes (files left because they changed) |
| `P64RemoveAt(MyGames, CpDir, RemoveLogs, var Err): Boolean` | added for hand installs: by the record when the record names CpDir, else the hand install in CpDir (13.5) |
| `P64FindInstalled(MyGames, var CpDir, Release, Variant): Boolean` | reads the record (`record.txt`, else `record.partial`); False when there is none, when it cannot be read, or when it is stale. Read-only |
| `P64KeptDll(CpDir): String` | `<CpDir>\CvGameCore_Expansion2_x86.dll` when it and `vpproxy.ini` are in CpDir (the patch is installed there, by the installer or by hand), else `''` |
| `P64CleanStale(MyGames): Boolean` | added: removes a stale record and its backups (True when it did). `P64Install` and `P64Remove` call it themselves |

Every step goes to Inno's log with the prefix `P64:` (`/LOG=<file>` in silent runs). `P64FaultAt` is a test-only
global (13.6); the main script never sets it. `P64KeepModeOffOnUpdate = True` is the one named constant of the
proposal to the owner (13.3, update).

### 13.2 The install record

`<My Games>\VP64\install\record.txt`, UTF-8 (Inno's `SaveStringsToUTF8File`, with a BOM), one item per line, fields
separated by TAB, written through `record.txt.p64tmp` and a rename (`MoveFileExW`, replace, write through), so it is
there whole or not at all:

```
VP64-INSTALL-RECORD<TAB>1                  magic and format version
release<TAB>Release-5.4.8                  the installer's release
variant<TAB>std | m43
config<TAB>thin | i2
form<TAB>mods | modpack                    mods = CpDir is under <My Games>\MODS\
cpdir<TAB>MG\MODS\(1) Community Patch      or AB\<absolute path> (modpack form)
mygames<TAB><absolute path>                informational
<kind><TAB><H1><TAB><H2><TAB><path>        one line per step, in the order done ('-' = no hash)
end<TAB><number of step lines>             'partial' instead of 'end' in record.partial
```

Paths are written `CP\<relative to CpDir>`, `MG\<relative to My Games>` or `AB\<absolute>`, so a record still
resolves when the Documents folder moves. Step kinds:

| Kind | H1 | H2 | Meaning |
|---|---|---|---|
| `dir` | - | - | a folder the install created (removed at the end when empty) |
| `backup` | its SHA-256 | - | a backup file the install wrote: `<My Games>\VP64\install\backup\<sha256>` |
| `added` | SHA-256 placed | - | a new file (the kept `CvGameCore_Expansion2_x86.dll`, the helper, the notices, `VP64\*`, the compositor) |
| `ini` | SHA-256 placed | SHA-256 of the text without `mode=`/`failed=` lines and empty lines | `vpproxy.ini`: still recognised as ours after the off switch or the helper changed `mode=` |
| `replaced` | the original's SHA-256 (= its backup's name) | SHA-256 placed | VP's DLL replaced by the proxy, or any payload target that already existed |
| `saved` | SHA-256 before `vp64helper on`, `-` when absent | - | i2 only: `config.ini`, `VP64Options.ini`, `vp64-config-side.ini`, `vp64-options-side.ini`; used by a rollback only (a removal leaves them to `vp64helper off`) |

**The journal.** While an install runs, the same format is rewritten after every step as `record.partial` (last line
`partial<TAB>n`). An install stopped from outside (killed, power cut) therefore leaves a record that
`P64FindInstalled` reports and `P64Remove` uses; a record whose last line is missing or whose count does not match is
refused as "cut short" (tested).

### 13.3 Install (section 4.6 steps 1-6)

Checks first, nothing changed on a refusal: the folders exist; Variant, Config and Release valid; `CvGameCore_
Expansion2.dll` in CpDir; the patch not already in CpDir and no record left (P64Install removes those first); the
payload holds the proxy, `vp64helper.exe`, `vpproxy.ini` and `VP64\manifest.json` and **not** a
`CvGameCore_Expansion2_x86.dll` (VP's DLL is never shipped); i2: `shell_composite.dll` and `.sha256` in the payload and
`<My Games>\config.ini` present (else "start the game once with Vox Populi, then run this installer again", 4.5); the
manifest's `format` is 1 and VP's DLL's SHA-256 is one of its `x86_dlls`. The manifest is read by a small JSON scanner
(strings with escapes, depth-aware): only `x86_dlls[].sha256` at the right depth counts, not `x64_dll.sha256` nor a
`"sha256"` inside an origin string; each must be 64 hex digits, any case (tested).

Then, each step journaled:
1. Create `<My Games>\VP64`, `\install`, `\install\backup` as needed; back up VP's DLL and every payload target that
   already exists into `backup\<sha256>` (copied through a temporary name, checked by SHA-256; one file per content).
2. Copy VP's DLL to `CvGameCore_Expansion2_x86.dll` (temporary name, hash check, rename), then check the copy against
   the manifest's `x86_dlls`; then write the proxy as `CvGameCore_Expansion2.dll.p64tmp`, check it, and rename it over
   VP's DLL (`MoveFileExW` with replace: VP's DLL is never missing, it is the kept copy or the backup at every moment).
3. Create the payload's folders (`VP64\`), copy every other payload file the same way (temporary name, hash, rename).
4. i2: the four `saved` files, each backed up when present.
5. The record, last (13.2); `record.partial` is deleted.
6. i2: `vp64helper.exe on --config "<My Games>\config.ini" --options "<CpDir>\vpproxy.ini" --vp64-options
   "<My Games>\VP64Options.ini"` (all three named, so `C5_DOCUMENTS` and `VP64_OPTIONS` never matter), hidden window,
   waited for; exit 0 required.
Any exception in 1-6 (a refused copy, a read-only target, a hash mismatch, the helper's non-zero exit) runs the
**rollback**: the journal in reverse; replaced files back from their backups (checked by hash), added files deleted
when they still hold what was placed, i2 `saved` files put back when they differ (so a helper that crashed after
changing config.ini is undone), side files the helper created deleted; then the backups, the record files and the
created folders. If the rollback itself cannot put something back, the record and the backups stay for another
attempt and Err says so.

**Update.** `P64Install` finds an earlier install by its record (`P64FindInstalled`), reads its `vpproxy.ini` `mode=`,
removes it with `P64Remove` (including `vp64helper off`), then installs. A hand install in CpDir is removed with the
hand-install removal first. With `P64KeepModeOffOnUpdate = True` (the proposal to the owner in 4.6) a player's `mode=off` is
written into the new `vpproxy.ini` (its `mode=` line only, line ends kept), and for i2 `vp64helper on` is not run, so
the switch stays off as a whole; the player switches on later. An update whose new install fails leaves Vox Populi
without the patch (VP's DLL restored, byte for byte), never half installed.

Not done, as 4.6 says: no clearing of the `cache` folder; nothing in saves, the EXE, Steam's files or VP's other files;
no junction or symlink is created; a payload holding a reparse point is refused; no administrator rights. Files copied
keep their source's attributes (`CopyFile`); the installer clears the read-only flag only on files it wrote itself
before deleting them.

### 13.4 Removal by the record

1. Read the record (`record.txt`, else `record.partial`). Stale (13.5): only the record and backups are removed.
2. **Before anything changes**, every backup that a restore will need (the replaced file still holds what the install
   put there, or is gone) must exist and hash to its name; else refuse: "the backup ... is missing / damaged ...;
   nothing was changed" (tested: the helper is not even run).
3. `vp64helper off` with the same three explicit options, but only when a side file (`vp64-config-side.ini`,
   `vp64-options-side.ini`) is beside config.ini (*corrected 2026-11-16 by issue 2602, 12.8: was "always"; without side
   files `off` has nothing to put back, and a helper older than issue 0030 refuses `--vp64-options` with exit 2*), and
   only when the helper in CpDir still hashes to the recorded SHA-256. Exit not 0: refused, nothing else changed. Helper missing or changed: refused when a side file
   (`vp64-config-side.ini`, `vp64-options-side.ini`) is beside config.ini (the patch's settings would stay in
   config.ini: the red map of section 8), else skipped with a log line.
4. The journal in reverse: replaced files back from their backups (temporary name, hash check, rename over the proxy;
   VP's DLL under its own name, byte for byte, before the kept copy is deleted); a replaced file that holds neither the
   original nor what the install put there is **left and named** in Err, and its backup and the record are kept;
   added files deleted when their hash matches (`vpproxy.ini` also when only `mode=`/`failed=` changed), else left and
   named; then the backups, `record.txt`, and the created folders when empty.
   **A refused delete is retried (ticket 5162, 2026-12-03)** [C code; L hermetic test]: 5148's re-take saw the removal
   fail once under load, `cannot delete ...\vp64helper.exe` 4 ms after `helper off exit code 0` (the file still in use
   by the just-exited helper or a scan of it; ok=0, record and backups kept, the next removal would finish). Every
   delete of the installer's own files (`P64DeleteOwn`, so the record removal, the hand-install removal 13.5 and the
   temporary files alike) now tries again 20 times 100 ms apart (about 2 s), one log line per retry: `cannot delete yet
   (error <n>: <text>), retry <k> of 20 in 100 ms: <file>`; after the last it logs `cannot delete <file>` and fails as
   before. A file that is gone between tries counts as deleted. Test: `test_install_removal.py`
   `InstallRemoveI2.test_i2_helper_released_late_is_still_removed`: the stand-in helper's `P64TEST_HELPER_HOLD_OFF_MS=700`
   leaves a copy of itself running 700 ms after `off` (a running image cannot be deleted, error 5); before the fix ok=0
   with `cannot delete` 5 ms after the helper's exit, after it 7 retry lines and `deleted` (2026-12-03 06:26 EST,
   branch `task-5162-remover-retry`). A prebuilt stand-in helper from before 5162 (no `hold` verb) skips the test.
   **A refused rename is retried (ticket 5233, 2026-12-05)** [C code; L hermetic test]: on c5h-new-b (impl-5097s2b,
   #30888 on ticket 0136, 2026-12-05 01:44) an install exited 20 at step 40 with `cannot rename
   ...\VP64\install\record.partial.p64tmp to ...\record.partial: Access is denied` and rolled back cleanly. `record.partial`
   is the install's journal: `P64Step` rewrites it (temporary file, then `MoveFileEx` with replace and write-through) after
   every step, about 40 times in 1 s; a process that opens the file without sharing delete for an instant (a real-time
   antivirus scan or the search indexer, `[I]`: nothing on c5h-new-b named the holder) makes the replace fail with
   ERROR_ACCESS_DENIED (5) while it holds the target, ERROR_SHARING_VIOLATION (32) when it holds the source (`[L]`
   2026-12-05 on the workstation, Windows 11 26100: `MoveFileExW(src, dest, REPLACE_EXISTING | WRITE_THROUGH)` with a
   Python `open(dest, "rb")` held gives 5, with `open(src, "rb")` held 32, free 1). A player's
   antivirus can hit the same race. Every `MoveFileEx` of `install.iss` now goes through `P64MoveFileRetry`: seven sites
   (the first count, five, missed two): `P64PlaceFile` (every placed file, backup and the removal's put-back),
   `P64PlaceIniModeOff`, `P64WriteRecord` (record.partial and record.txt), `P64BackupBytes`, the stale-record removal's
   `GraphicsSettingsDX11.ini` (`P64TerrainCapStaleOff`), the move of the compositor's logs (`P64MoveCompositeLogs`, 5199)
   and `P64WriteOptions`. On code 5 or 32 it tries again 25 times, 200 ms apart (about 5 s), one log line per retry:
   `P64: LOUD: rename refused (error <n>: <text>; another process holds the file for a moment, an antivirus scan or the
   indexer?), retry <k> of 25 in 200 ms: <src> -> <dest>`; a success after a retry logs `P64: LOUD: rename done at retry
   <k>: <src> -> <dest>`; after the last try `P64: LOUD: rename still refused after 25 retries ...` and the caller fails
   with the same message as before 5233 (the error code is the last try's, carried out of the helper, not re-read by
   `DLLGetLastError`). Not retried: any other code, and code 5 when the target has the read-only attribute
   (`GetFileAttributesW`; logged `rename refused (error 5), not retried: the target is read-only: <dest>`), which is
   permanent; so the read-only cases of 13.6 (`test_read_only_target_rolls_back`, `TerrainCap`'s read-only
   GraphicsSettingsDX11.ini) fail at once as before. Writing the record less often was considered and not done: the
   journal after every step is what lets an install stopped from outside be removed (13.2), and the retry covers every
   other rename as well. The bound (5 s per rename) costs nothing on a healthy machine; a rename that never succeeds
   delays the failure by 5 s.

   Tests (`tools/installer/tests/test_install_removal.py`, class `RenameRetry`; the stand-in holder is a thread of the
   test process that opens the file as the C runtime's `open()` does, sharing read and write but not delete; never a real
   antivirus):
   - `test_install_record_held_for_a_moment`: `record.partial` held from its first appearance until the installer's first
     retry line appears in the Inno log (at most 1.5 s); the install completes, the tree is as installed, the removal
     gives the original tree back.
   - `test_removal_target_held_for_a_moment`: the proxy in the Community Patch folder held from before the removal starts
     until its first retry line (at most 3 s); putting VP's DLL back over it is retried, the removal gives the original
     tree back.
   - `test_read_only_target_is_not_retried`: an install over a read-only VP DLL fails at once with the `not retried` line
     and no retry.
   Negative control: two new mutations in `negative_control.py` (`no-move-retry`, `no-read-only-skip`), and the three tests
   compiled against `main`'s install.iss before 5233 (`P64TEST_INSTALL_ISS`).

   Results (2026-12-05, workstation, through quietlock, branch `task-5233-installer-rename-retry`) `[L]`: against main's
   install.iss the three tests fail (03:39; the install with `cannot rename ...record.partial.p64tmp to ...record.partial:
   Access is denied`, the c5h-new-b failure reproduced; the removal `NOT restored: ...CvGameCore_Expansion2.dll: cannot
   rename`); with the fix they pass (record.partial held 12 ms, the proxy 374 ms, one `error 5` retry each, then `rename
   done at retry 1`; the read-only install refused at once). The Inno log is written through line by line: the holder saw
   the first retry line and released at once both times. Installer suites (238 tests, 27 min) and the negative control (14
   mutations, all caught, `no-move-retry` and `no-read-only-skip` new) pass; details and the suite's environment notes
   (lupa only outside `-I`; one test's own write of vp64helper.exe refused for a moment right after a helper call, passed
   on rerun) in `server/evidence/5233/acceptance.txt`. Not verified: a live install with a real antivirus.
   **The tests' own touches retry too (ticket 5258, 2026-12-05)** `[L]` hermetic: that one refusal
   (`TerrainCap.test_side_file_without_helper_refuses_the_removal`, PermissionError on the test's own write of the
   installed vp64helper.exe right after the install's `terrain-cap on`) was the tests' fault, not the installer's.
   `test_install_removal.py` now has `touch_retry(op, path, fn)`: PermissionError retried every 150 ms for at most 5 s,
   one stderr line per retry (`P64test: retry <op> <name> after PermissionError (errno <n>, winerror <n>), retry <k> in
   150 ms`), the last error raised after the bound; `P64TEST_TOUCH_RETRY_S` sets the bound (0 = one try, the negative
   control). Used at every touch a test makes of an installed helper that has just run: the TerrainCap test's chmod and
   write, `test_missing_helper_with_side_files_refuses_removal`'s unlink (after an i2 install's `on`), and inside
   `on_rm_error`, so the `shutil.rmtree` of a Community Patch folder right after an install (`vp_reinstall`,
   `test_stale_record_after_vp_reinstall`) and the fixture's cleanup wait out a hold as well. Not touches: the
   hand-install tests copy the payload's helper into a folder where none has run. Measured on the workstation (Windows 11
   26100): a running image refuses a write (`open(..., "wb")`: errno 13, no winerror from the C runtime's open) and a
   delete, not a chmod; the Holder's open (sharing read and write) refuses only the delete (winerror 32). The write
   stayed refused about 0.5 s after the stand-in's `hold 1500` should have ended (done at 2021 ms, 11 retries), which
   is the window 5233's suite met. Class `TouchRetry` (two tests, an installed thin payload, stand-in helper with
   `hold`): the helper running `hold 1500` from its own file, chmod and write; the Holder for 1.5 s, unlink. With
   `P64TEST_TOUCH_RETRY_S=0` both fail with PermissionError (23:10); with the retry both pass (unlink 10 retries, done
   at 1519 ms). Results (2026-12-06, workstation, through quietlock): `-k TerrainCap` three times in a row 11/11 OK
   (02:12, 04:01, 04:03), `-k RenameRetry` 3/3, the negative control 14 mutations all caught (04:06), the whole module
   73/73 on C: (04:44-04:49, 303 s; main's file without 5258 71/71 the same way, 323 s). **Disk trap** `[L]`: with
   `P64TEST_WORK` on F: (a USB drive, 100% busy that night) the module took 4683 s for 73 tests and `-k TerrainCap`
   3352 s (on C: 77-79 s, about 7 s per test), and four TerrainCap tests timed out in the driver itself (`hidden_run`'s
   180 s). Run these tests with `P64TEST_WORK` on C: (`C:/c5-64bit-work/<ticket>/tests`, under 100 MB even with
   `P64TEST_KEEP=1`). **5233's `RenameRetry.test_removal_target_held_for_a_moment` is load-sensitive** `[L]` failure,
   `[I]` cause: it failed (no retry line) in the two slowest whole-module runs (4683 s on F:, 852 s on a busy C:) and
   passed in the four quick ones (303-383 s, branch and main alike) and in `-k RenameRetry`; most likely its Holder's
   3 s bound ends before a slow removal reaches the put-back (its Inno log was not kept). Evidence:
   `server/evidence/5258/` (acceptance.txt, the outputs, `run_5258.sh` and `run_main_copy.sh` with the exact commands).
   **The hold has no timer any more (ticket 5266, 2026-12-06, branch `task-5266-renameretry-bound`)** `[L]` hermetic,
   cause confirmed: in the quick runs the proxy was held 382-1068 ms from the open to the first retry line, so a removal
   about three times slower already reached the put-back after the 3 s bound; a larger timer only moves the load at
   which the test fails. `Holder(..., max_ms=None)` has no timer: the hold ends on the signal it already watched (the removal's
   first `LOUD: rename refused` line in the Inno log) or on `stop()`, which the test calls once the driver has returned
   (an installer without the retry fails at once or after its 5 s window, the file still held; the `no-move-retry`
   mutation is still caught). The other two Holders (1.5 s, `test_install_record_held_for_a_moment` and `TouchRetry`)
   are unchanged. `P64TEST_RR_SLOW_S=<s>` (test only, default 0) sleeps between the Holder's open and the removal's
   start, the forced-slow case; the test prints a timeline (holder close, removal start and end in ms after the open,
   the first refused line's Inno time). Results (2026-12-06, workstation, the runbook's testrun.py -> `quietlock.py run`
   form, `P64TEST_WORK` on C:): with `P64TEST_RR_SLOW_S=4` the test at 360ed842e (the 3 s timer) fails as 5258 saw
   (holder closed at 3007 ms, released by the log line False, removal 4001-4506 ms, no refused line); with the change it
   passes at 4 s (holder closed 4360 ms, released by the line) and at 20 s (20403 ms); `-k RenameRetry` 3/3 (one of the
   three on a loaded moment, 66 s instead of 9-14 s, held 2663 ms: close to the old bound); the whole module 73/73 on C:
   (273 s); the negative control 14 mutations all caught, `no-move-retry` failing both hold tests. Exact commands and
   outputs: `server/evidence/5266/acceptance.txt`. A shell script that set its own priority
   with powershell.exe before these runs was refused by the permission system (2026-12-06 about 05:13, "Undermining
   Oversight") and was dropped: `quietlock.py run` lowers its job's priority itself; run the stages one at a time.
5. `VP64Options.ini`, `Logs\VP64` and `VP64\reports` stay unless RemoveLogs; with it they are deleted file by file,
   never following a reparse point. Without RemoveLogs the compositor's files in `Logs` are moved into
   `Logs\VP64\old\<stamp>\` (an update excepted) **(corrected 2026-12-04, ticket 5199, section 22; was "the compositor's
   files in `Logs` ... stay unless RemoveLogs")**. **Corrected 2026-11-20 (ticket 0623; MC #8718,
   #8776)** [C code and hermetic test; L for the gap it closes]: the compositor writes its log, its rotated logs and its
   records into `Logs` itself, outside `Logs\VP64` (`VPSHELL_OUT_DIR = <My Games>\...\Logs` in both forms since 0623,
   `research/02-exe-internals/new-exe-build-26577625.md` C.7.4 A), and no removal deleted them: one run left
   `Logs\shell_composite.log`, an instance used for days 37 more (`shell_composite.<stamp>.log`,
   `shell_composite.before-*.log`, one `.csv`; C.7.6). `P64DelCompositeLogs` now deletes, with RemoveLogs, every file
   of `Logs` whose whole name is `shell_composite.` + anything + `.log` or `.csv` (any case; the name is checked in the
   code, since FindFirst also matches 8.3 short names); never a folder, never a reparse point, never another file: the
   game's own logs (`APP.log`, `Lua.log`, ...) and the player's look-alikes (`my_shell_composite.log`,
   `shell_composite_notes.log`, `shell_composite.log.bak`, a `shell_composite.old\` folder) stay byte for byte
   (`tools/installer/tests/test_install_removal.py` `test_remove_logs_takes_the_compositors_files_in_logs_only`).
   **The box names the options file**: RemoveLogs deletes `VP64Options.ini` (the player's settings for the patch) by
   design, which the caption did not say (found by 0623's run on c5h-d, where a file that predated the install went);
   the caption is now "When removing: also remove logs, reports and your settings (VP64Options.ini)". Its width
   [C, measured 2026-11-20]: the box is the page surface's width, 417 px at 100 %, Tahoma 8 (logged by a throwaway
   installer with patch64.iss's page settings, WizardStyle modern); the text room is about 399 px after the check glyph.
   The MC's first wording ("... the patch's logs, reports and your settings file (VP64Options.ini)", #8827) measured
   451 px there (113 %, clipped); this caption 378 px (Inno) / 377 px (GDI), 94 %; at 150 % (GDI at 144 DPI) 561 of
   599 px, 94 %; the old caption 69 %. `tools/harness/tests/test_installer.py`
   `RemoveLogsCaptionTest` checks it, with the old caption as its negative. Was: `VP64Options.ini`, `Logs\VP64` and
   `VP64\reports` (the compositor's files in `Logs` not named).

### 13.5 Hand installs and stale records

**Hand install** (`INSTALL-FIRST-PLAYABLE.md` 3: VP's DLL renamed to `CvGameCore_Expansion2_x86.dll`, the patch's files
copied, no record): recognised by `P64KeptDll(CpDir)`; `P64RemoveAt` runs `vp64helper off` (no hash to check; refused
as above when it fails), copies the kept DLL over the proxy (temporary name, hash check, rename), deletes the kept
copy, `vp64helper.exe`, `vpproxy.ini`, `shell_composite.*`, `VP64-LICENSE.txt`, `VP64-NOTICE.txt` and the files of
`VP64\` (subfolders and links left and named). Whether the kept DLL is the manifest's is logged, not required (the main
script's version table check, 4.3, decides what it offers). **Stale record**: the record's CpDir is gone, or none of its
added files exists and no replaced file holds what the install put there (VP's installer deleted `(1) Community Patch`,
11.3). `P64FindInstalled` reports it as not installed; `P64Install`, `P64Remove` and `P64CleanStale` delete the record,
its backups and its empty folders. For i2, if side files are still beside config.ini, a note says that config.ini may
still hold the patch's settings and the helper is gone (open point, 13.7).

### 13.6 Tests

`python -I tools/installer/tests/test_install_removal.py` (unittest; started through `quietlock.py run`). It compiles
`tools/installer/tests/p64test.iss` (a test-only Inno script that `#include`s `../install.iss` and calls the routines
from `/ACTION=install|remove|removeat|find|kept|clean` parameters in a `/VERYSILENT` run, result in a `/RESULT=` file,
exit code 0 or 10) with the pinned ISCC (hash checked), and builds the stand-in helper `standin_vp64helper.c` with LLVM
clang 19.1.7 (it takes the real helper's `on`/`off` command line, requires all three paths, records config.ini and
VP64Options.ini in side files and puts them back, writes `mode=`; environment switches make it refuse, or crash after
changing config.ini). Each test builds synthetic trees under `C:/c5-64bit-work/2600/w2603/tests/` (removed at the end):
a My Games folder under a user name with non-ASCII letters (`Tést Üser`), a game folder, VP in the mods or the modpack
form with a fake VP DLL, saves, config.ini, `ModUserData`, `cache`; and payloads with a fake proxy, the stand-in
helper, `vpproxy.ini`, the notices and a `VP64\` whose manifest lists the fake DLL. Every comparison is of every file
of the whole tree by SHA-256 (and read-only flag) and every folder. Nothing of the game or VP is used (D83); the
driver refuses a path outside `C:/c5-64bit-work` or `F:/c5-64bit-work`.

**Results [C, hermetic, 2026-11-16 23:04-23:09 EST, branch task-2603-installer-install, through `quietlock.py
run`]: 33/33 in 268 s, 0 skipped.** What they show:
- install then removal gives every file and folder of the whole tree back by SHA-256, mods form and modpack form, thin
  and i2; the installed layout is checked file by file against the payload, the kept DLL is VP's bytes, the backup
  folder holds exactly VP's DLL, `record.partial` and `*.p64tmp` are gone, `P64FindInstalled` and `P64KeptDll` give the
  install back (the non-ASCII path round-trips through the UTF-8 record); the saves are unchanged after every install;
- i2: the helper is called exactly `on | --config <MG>\config.ini | --options <CP>\vpproxy.ini | --vp64-options
  <MG>\VP64Options.ini` at install and `off` with the same at removal; thin: only `off`, at removal; with an existing
  VP64Options.ini too; i2 refused without config.ini or without the compositor, nothing changed;
- **a fault injected at every step** (`/FAULTAT=k`, k = 1, 2, ... until the install finishes) rolls back to the original
  tree each time: 19 fault points for a thin install (mods), every one for the modpack form, 27 for i2, including faults
  after a successful `vp64helper on` (config.ini, VP64Options.ini and the side files put back);
- a read-only VP DLL (the proxy cannot be renamed over it) rolls back, the read-only flag kept; the helper refusing `on`
  (exit 1) or crashing after it changed config.ini (exit 9) rolls back to the original tree;
- a damaged backup (one bit) and a missing backup each make removal refuse with the tree unchanged and the helper not
  run; with the backup back, removal gives the original tree; `vp64helper off` failing, or the helper missing while side
  files exist, refuse with the tree unchanged;
- update: twice the same release; release 1 to release 2 (other proxy and pack bytes) with mode on and with the
  player's `mode=off` (kept, i2: `on` not run, config.ini stays the player's, helper calls `on, off, off`); then removal
  gives the original tree;
- a hand install (INSTALL-FIRST-PLAYABLE 3) is found by `P64KeptDll`, not by `P64FindInstalled`, and `P64RemoveAt`
  gives the original tree; an install over a hand install, then removal, too;
- stale record (the whole `(1) Community Patch` replaced by VP's files): not found; `P64Remove` cleans it and says the
  files were already gone, original tree; an install over a stale record works and is removable;
- `record.partial` (an interrupted install) is found and removable; a cut record is refused with the tree unchanged;
- a changed `VP64\server.exe` and a `vpproxy.ini` edited beyond `mode=` are left and named, VP's DLL still restored;
- RemoveLogs off keeps VP64Options.ini, `Logs\VP64` and `VP64\reports` byte for byte; on gives the original tree (the
  game's own `Logs\Lua.log` untouched);
- the manifest scanner: VP's hash only as `x64_dll.sha256` or inside an origin string is refused; compact JSON with the
  entry second, upper-case hex and escapes is accepted; format 2, an empty list, a short hash, unbalanced brackets and
  an unterminated string are each refused with their reason; a payload holding `CvGameCore_Expansion2_x86.dll` is
  refused.

**Negative control** (`python -I tools/installer/tests/negative_control.py`, 2026-11-16 23:09, through `quietlock.py
run`): five mutations of `install.iss` compiled into the driver through `/DP64Include=` (no rollback of the `saved`
files, no hash check of backups before removal, no check of VP's DLL against the manifest, no `mode=`-blind ini hash,
no rollback at all), each with its tests: **5/5 caught** (each a test failure, not an error).
`python -I -m pytest tools/harness/tests/test_safety_static.py`: 55 passed (2026-11-16 23:01).
First run (22:58-23:02): 30/32; two faults of the tests themselves (a hand edit of `vpproxy.ini` that also changed a
comment line, so the ini was correctly left as changed; a `Logs` folder the fixture lacked), fixed.

`RenameRetry` (ticket 5233): a file held by another process for a moment during an install
(`record.partial`) and a removal (the proxy) is renamed after a retry; a read-only target is not retried.

`TouchRetry` (ticket 5258): the tests' own write and unlink of an installed vp64helper.exe held for a moment (the
helper running, or the Holder) succeed through `touch_retry` (13.4 item 4, after 5233's results).

### 13.7 Open points

- **Stale i2 record.** After VP's installer deleted the patch's files, an i2 install's config.ini may still hold the
  patch's settings (the red map, section 8) and the helper is gone. The cleanup only names it. The next install puts a
  new helper in place and its `on` keeps the original values in the old side file, so a later `off` restores them
  [I: from the helper's contract, section 9; not tested with the real helper]. Whether the installer should run the new
  payload's helper `off` before the install in that case is for the lead. *Answered 2026-11-16 by lead-2600, done by
  issue 2602: `P64StaleHelperOff` runs the new payload's helper `off` first (12.7).*
- **The real helper** (`proxy/helper/vp64helper.cpp`, issue 0030) is not run by these tests: only the stand-in. The
  command line is the contract of section 9, checked against the source's usage line (`on|off|status [--config]
  [--options] [--vp64-options]`) [C], not by a run.
- **Long paths.** No path over 260 characters was tried; Inno's file functions and `MoveFileExW` are not given the
  `\\?\` prefix.
- **record.json.** 4.6 named the record `record.json`; it is `record.txt` in a line format (the lead's brief asked for a
  simple line format; corrected in 4.6).

## 14. Proof on test instances (issue 2604, 2026-11-16/17)

Written by worker-2604 (epic 2600, account B), on branch `task-2604-proof`. Instances are test copies (`c5h-*`,
claimed through `tools/harness/pool.py`), never the owner's install (D26). Asset set (D94): the instances are copies of
pure_vp, whose game files carry Vibrant Textures like every install the project tests on; no picture of this section
compares colours.

### 14.1 How a VP modpack is made, and the 5.4.8 modpack of the profile `modpack548` [C source; L 2026-11-17 00:00-00:06 EST, c5h-d]

**What a modpack is** [C: `(5) Modpack Maker for VP/ModpackMaker.lua` and `CvGame.cpp` 14539-14960 at `Release-5.4.8`,
`git show`, read 2026-11-16]. A modpack is not shipped by VP. A player makes it with the `(5) Modpack Maker for VP` mod
(VP's installer puts it in `MODS` for every component): enable it with the mods, load a game, press Ctrl-Shift-M.
The Lua calls six DLL functions (`Game.DeleteMPMP`, `CreateMPMP`, `CopyModDataToMPMP`, `AddUIAddinToMPMP`, `WriteMPMP`)
that write, relative to the EXE's working folder (the game folder):
- `Assets\DLC\VP_MODPACK\MPModsPack.Civ5Pkg`: a fixed package file (GUID `{b5932ae4-...}`, priority 300, its
  `GameplaySkin` directories `Mods` and `UI`; the same text as pure_vp's `MP_AUTOPLAY_VP_5_4_7`).
- `UI\InGame.lua`, `UI\CityView.lua`, `UI\LeaderHeadRoot.lua` copied from `Assets\DLC\Expansion2\UI\...`; then every
  file of an activated mod named `InGame.lua`, `CityView.lua`, `LeaderHeadRoot.lua`, `MiniMapPanel.lua` or
  `MapGenerator.lua` is copied over them; then one line `g_uiAddins[#g_uiAddins + 1] = "<addin>";` per activated
  addin entry point is appended (an "unmodded" game has no entry points of its own).
- `Override\`: an empty file for every XML under `Assets` that holds `<GameData>` (587 files for this install), so the
  base game's database files load as nothing; `Override\CIV5Units.xml`: **the whole running database**, every table
  (schema and rows, except 7 engine tables and 21 schemas that exist before XML loads) as XML (~23.6 MB);
  `Override\CIV5Units_Mongol.xml`: the text tables `Language_<lang>` of ten languages (~7.3 MB).
- `Mods\<mod name>\`: each activated mod's folder, copied by `CopyModDataToMPMP` **from `<Documents>\My Games\Sid
  Meier's Civilization 5\MODS`, where `<Documents>` is read from `HKCU\...\Explorer\Shell Folders` `Personal`**
  (`RegQueryValueExA`, the user's real Documents folder, as for a player). The Modpack Maker leaves itself out.
So a modpack is a snapshot of a running game's database: it **cannot be made from repository files alone**. And on a
test instance the stock Ctrl-Shift-M would copy from the real user's `MODS` (the harness shim redirects the EXE's
Documents folder, not this registry read: `headless-and-parallel-testing.md` 4.7, row 5 of 4.8, "optional", never
built). For the installer this means: a player's modpack is made from the player's own MODS folder, so the
installer's modpack check (4.3) meets exactly such a folder; the DLL inside is the one in the player's MODS at the time.

**How the profile's modpack was made** (MC #3196 and its three additions via lead-2600, 2026-11-16 23:5x). Script
`research/06-tooling-and-workflows/evidence/2600/make_modpack548.py`, on c5h-d (mods548, claimed by worker-2604,
ticket 2600):
1. `check-mods`: the instance's `(1)`, `(2)`, `(3a)` against `git archive Release-5.4.8` filtered by
   `VPSetupData.iss`'s FullEUI excludes [L]: **every file of the instance is the tag's byte for byte**, except the DLL
   (the instance's is the pin's instance-aware build `3c2f47da...`) and the three `.modinfo`, which differ in line
   ends only (*corrected 2026-11-25, ticket 0766: the installed `.modinfo` are the tag's blobs, LF; the CRLF came from
   `git archive` through a clone with `core.autocrlf=true`; every other installed file is the CRLF checkout form;
   headless-and-parallel-testing.md 6.5. Replaced: "git gives LF, VP's installer CRLF"*). 14 repository files are not in the installed form (`Credits.txt`,
   `Kit/readme.md`, `SampleContracts.xml`, `SampleEvents.xml` of `(1)`; ten `.xcf` atlases of `(2)`): VP's installer
   packs a ModBuddy `Build\` folder, not the repository folder [C: `Source: "Build\(1) Community Patch\*"`].
   So the instance's MODS are VP 5.4.8 as installed, and they are the copy source.
2. `install-mm`: the tag's `(5) Modpack Maker for VP` into the instance's MODS (not activated).
3. `frontend.py prepare --mods cp,vp,eui --load HI0423-TINY_0008`, `cli.py launch` (frame cap, guard and start-up watch
   ok), in game at 00:01.
4. `base`: `Game.CreateMPMP()` through the Lua channel (state InGame): `true`, 4.5 s; the package, three UI files and
   587 empty overrides in `F:\c5-instances\c5h-d\install\Assets\DLC\VP_MODPACK` (the Steam install's `Assets\DLC`
   listed before and after: unchanged).
5. `copy` (the one step of our own, replacing `CopyModDataToMPMP`): `Modding.GetActivatedMods()` = `(1) Community
   Patch` v151, `(2) Vox Populi` v17, `(3a) VP - EUI Compatibility Files` v1; each copied from the instance's MODS into
   `Mods\<name>\`, walking folders in the file system's order as the DLL does; UI entry files taken: `MapGenerator.lua`,
   `InGame.lua`, `MiniMapPanel.lua` from `(1)`, `CityView.lua`, `LeaderHeadRoot.lua` from `(3a)`.
6. `fill`: the instance's `ModpackMaker.lua` (`2db5cc39...`) read at run time up to its entry point, sent through the
   channel with `Game` shadowed so that `CopyModDataToMPMP` answers true, then its own `CopyActivatedMods` (now the
   addins only), `CopyFullDatabase`, `CopyTextDatabase`: 35.2 s in the game, 868 printed lines; the only warnings are
   the Modpack Maker's own "<lang> is not a loaded language database" for the nine languages an English game does not
   load (a player gets the same); `CIV5Units.xml` 23,580,709 B, `CIV5Units_Mongol.xml` 7,277,953 B (pure_vp's 5.4.7
   modpack: 23,580,705 and 7,282,058). `InGame.lua` ends with the addin lines (`RandomVCPopup`, `VassalageOverview`, ...).
7. The harness stop (human-turn hook), `frontend.py restore`, `harvest`: the folder moved to F:, **the tag's DLL
   `262aee88...` put into `Mods\(1) Community Patch\`** (the copy held the instance-aware DLL), the manifest written;
   `cleanup`: the Modpack Maker and `ModpackMaker.log` removed. `provision.py verify c5h-d --quick`: ok, no error.
Nothing of VP's code or files is committed (D83): the Lua is read from the instance at run time, the modpack stays on F:.

**The result** (kept for the profile; never committed):
`F:\c5-64bit-work\2600\modpack548\VP_MODPACK` (2,724 files, 288,147,018 B) and its manifest
`F:\c5-64bit-work\2600\modpack548\VP_MODPACK.manifest.tsv` (one row `sha256 TAB size TAB path` per file), SHA-256
**`0d4b5804f2063cba9f8857d39a9b5ebc6ea029667b5065c957f39ce94c0adcb6`**, made 2026-11-17 00:05 EST, pinned in
`tools/instances/provision.py` `VP548_MODPACK_MANIFEST_SHA256`.

**The owner's Documents untouched** (MC's condition 1) [L]: `evidence/2600/artdocs_listing.py list` before (2026-11-16 23:5x)
and after (2026-11-17 00:06) the generation, of the real `My Games\Sid Meier's Civilization 5` (names, sizes and
SHA-256 of every file; `Saves` and `ModdedSaves` by name and size only, their content not read): 14,031 files and 511
folders each time, **identical** (`compare`: 14,542 rows equal; the listing file's SHA-256 `34a9212c...`). The listings
stay on `F:\c5-64bit-work\2600\w2604\` (they hold the user's file names; not committed).

**The profile** `modpack548` (`tools/instances/README.md`, "VP 5.4.8 in the modpack form"): pure_vp without its 5.4.7
modpack, this modpack as `install\Assets\DLC\VP_MODPACK`, checked file by file against the pinned manifest before
anything is written, the VP installer's two other 5.4.8 files as in mods548, no mods in MODS; the DLL target is the
modpack's `(1)` DLL. Tests [L, 2026-11-17 00:1x, through `quietlock.py run`]: `test_provision.py` **115/115** (5 new in
`Modpack548Test`: the existing profiles' dicts unchanged and a mods548 create without a modpack; the modpack laid and
`verify` ok, a changed file caught; a manifest not the pinned one, an extra file, a changed file, a DLL not the tag's
and a missing source each refused with nothing written); `test_safety_static.py` 55 passed.

### 14.1a The VP 5.5 modpack and the profile `modpack55` (ticket 0779, D259) [L, 2026-11-26 07:14-07:25 EST, workstation]

No 5.4.8 save loads on a 5.5 build (`headless-and-parallel-testing.md` 6.5), so the modpack tier stage needs a 5.5
modpack-form instance and its own turn-19 save. The modpack was made as in 14.1, with
`research/06-tooling-and-workflows/evidence/2600/make_modpack55.py` (the 5.4.8 script adapted). What differs:
- **The source of truth is the Release-5.5 release tree** (`C:/c5-64bit-work/keep/vp-release/vp-Release-5.5`,
  manifest `bc4c091a...`, checked file by file by `provision.vp_tree_sources`), not a `git archive` of the tag: the tree
  is already the installed form (CRLF where the installer has it), so `check-mods` compares byte for byte, with no
  line-end allowance. `(5) Modpack Maker for VP` comes from the tree; its `ModpackMaker.lua` is the 5.4.8 one byte for
  byte (`2db5cc39...`), its modinfo `6c77bbeb...`.
- **The instance**: c5h-55-c (C:, profile mods55, build 26577625) with the Release-5.5 -ia DLL `63e997c1...` (the Lua
  channel); save REL55-TINY_0008 loaded with `--mods cp,vp,eui`.
- The tag DLL put into the result is the tree's `fd2fc01f...` (VP 5.5's own).

The run [L]: `check-mods` **OK**: `(1)` 755 files, `(2)` 1,350, `(3a)` 45, every one the tree's byte for byte (the DLL
aside). `install-mm`, `frontend.py prepare --mods cp,vp,eui --load REL55-TINY_0008`, `cli.py launch` (hidden, 30 fps
cap, guard installed, start-up watch ok), in game at 07:17:07 (one dismiss). `base`: `Game.CreateMPMP()` true in 4.2 s;
the package, three UI files and **587 empty overrides** (as on 5.4.8). `copy`: `Modding.GetActivatedMods()` = CP v152,
VP v17, `(3a)` v1; UI entry files `MapGenerator.lua`, `InGame.lua`, `MiniMapPanel.lua` from `(1)`, `CityView.lua`,
`LeaderHeadRoot.lua` from `(3a)` (the same five sources as 5.4.8). `fill`: 24.4 s, 869 printed lines, no warning but the
nine "not a loaded language database"; `CIV5Units.xml` **23,847,861 B** (5.4.8: 23,580,709), `CIV5Units_Mongol.xml`
**7,307,006 B** (5.4.8: 7,277,953); `InGame.lua` ends with the addin lines (`RandomVCPopup`, `VassalageOverview`, ...).
The harness stop (front end restored by hash), `harvest`, `cleanup` (the Modpack Maker and `ModpackMaker.log` removed,
no `VP_MODPACK` left in the install), `provision.py verify c5h-55-c --quick` ok, no error, no warning. Logs:
`tools/instances/evidence/0779/mm/`.

**The result** (kept for the profile; never committed, D83): `C:\c5-64bit-work\keep\vp-release\modpack55\VP_MODPACK`
(2,743 files, 284,183,552 B; README beside it) and its manifest `VP_MODPACK.manifest.tsv`, SHA-256
**`26dbf95e6795091d9dcd2fb1ae8b6c956ede6302e537c9534fd618cd3d801372`**, pinned in `tools/instances/provision.py`
`VP55_MODPACK_MANIFEST_SHA256`. The owner's Documents were not read (the Modpack Maker's own `CopyModDataToMPMP`, which
reads the registry's Documents folder, is replaced by `copy` from the instance's MODS, as in 14.1).

**The profile** `modpack55` (`tools/instances/README.md`, "VP 5.5 in the modpack form"): pure_vp without its 5.4.7
modpack; the Release-5.5 tree's game files (UI_bc1 and VPUI replaced whole, Expansion2.Civ5Pkg,
MinorCivSounds_VoxPopuli.xml) and `Text\VPUI_tips_en_us.xml` as in mods55; no mods in MODS; this modpack as
`install\Assets\DLC\VP_MODPACK`, checked against the pinned manifest before anything is written (`modpack_pin` names
each modpack profile's folder, pin and tag DLL; the 5.4.8 record is unchanged); the DLL only a Release-5.5 build.
Tests [C, 2026-11-26]: `test_provision.py` **154/154** (5 new in `Modpack55Test`: the profile and the others; the tree
and the modpack laid, `verify` ok, a changed file caught; a Release-5.5 -ia build taken and the 5.4.8 DLL refused by
`create` and `set-dll`; a manifest not the pinned one, an extra file, a changed file and a missing source refused with
nothing written; a modpack holding another DLL and an unpinned manifest refused). The instance and its turn-19 save:
`headless-and-parallel-testing.md` 6.5 ("The 5.5 modpack-form T19 save").

### 14.2 The EXE keeps a config.ini that holds only `[DisableSystems]` (MC #3193 (a)) [L, 2026-11-17 00:06-00:09 EST, c5h-d]

Script `evidence/2600/configini_first_start.py`. c5h-d's config.ini (`2fe27897...`, 8,490 B, ten sections) was backed
up by SHA-256 and replaced by the `[DisableSystems]` section alone: its 24 keys in the EXE's order, `Key = value`,
CRLF, with two values the stock file does not have (`Decal = 1`, `FluidFOW = 1`) and the stock pair `OverlayDebug = 1`,
`ColorKeyEdit = 1` (352 B, `e36ba42c...`). Then `cli.py launch` (no front-end patch, no save), the main menu reached
(front end idle, cache quiet), the harness stop at the main menu (terminate, the 0411 path).
**Result: the file was kept byte for byte** (`e36ba42c...`, 352 B after the start and the stop): the EXE added no
section and changed no value; it started with the other nine sections missing. Restored by hash (`2fe27897...`);
`provision.py verify c5h-d --quick` ok.
- So the installer may write a config.ini of that section alone when the player has none (4.5, i2), backed up and
  removed by hash like every other file (MC #3193 (a)).
- **Not shown:** an exit through the game's own menu (the harness stop terminates at the main menu; whether a clean exit
  writes the missing sections is not known), and a Documents folder with nothing else in it (c5h-d's has `cache`,
  `Logs`, the other ini files). That the EXE applies the values it read is not checked here (a D33 mask reading needs
  the proxy's log; `release-driver.md` W3b.4 reads masks from a full file) [I: it reads them, as from a full file].

### 14.3 HI release journeys on the installer-installed layout (MC #3211) [C code; L hermetic 2026-11-16 23:5x]

`tools/release/stages/hi_journey.py`: `C5_RELEASE_HI_INSTALLED=<instance>` (README 5a). It claims that instance only,
reads the install record (13.2) for the form and the Community Patch folder, and refuses (stage failed, nothing played)
unless the proxy DLL there, `VP64\CvGameCore_Expansion2.dll` and `VP64\server.exe` have the build's SHA-256 (the
record finished, `CvGameCore_Expansion2_x86.dll` and `vpproxy.ini` present). It never runs `provision.py set-dll` or
`set-proxy`, makes no test pack and needs no instance-aware DLL; the product route is `mode=on` on the installed
`pack=1` layout, the stock route `mode=off` (the proxy loads VP's own DLL, the installed fallback). `vpproxy.ini`, the
settings and the saves come back by hash; the restore re-checks the layout by hash instead of `provision.py verify`
(an installed instance is not what its provisioning manifest lists). A modpack-form install is skipped: the journeys
are recorded with `ModdedSaves` and the MODS menu. The report's title and verdict, each journey heading and the D162
line say "on the installer-installed layout (<instance>)". Unset, nothing changes, except that the default path now
skips an instance holding an install record instead of laying its own layout over it. Tests: `test_hi_journey.py`
**60/60** (8 new in class `Installed`; the 52 others unchanged and passing), through `quietlock.py run`.

### 14.4 The mods form on c5h-d: install, boot, refusal while running, removal [L, 2026-11-17 00:14-00:21 EST]

Installer: `build_installer.py --work <take> --test-build` (through `quietlock.py run`) from a copy of issue 4506's work
folder `F:\c5-64bit-work\0392\4506\rel` (state and inputs only; its build stage names the pinned layout
`x64-04b1211b-pfdee656`, its pack stage 0324's staged pack, manifest `79427572...`): `F:\c5-64bit-work\2600\w2604\
inst-std\VP64-Patch-x64-04b1211b-pfdee656-for-VP5.4.8-TEST.exe`, 7,507,699 B, SHA-256 **`7dc686d0...`**, the same bytes
worker A's build of the same inputs gave (12.8): the build is reproducible across two builders and worktrees.
Runs: `evidence/2600/run_installer.py` (silent, on a hidden desktop of its own, `/DIR` and `/GAMEDIR` always the
instance's). Instance c5h-d (F:, mods548), the player's state made first: `provision.py set-dll c5h-d --dll <the tag's
DLL 262aee88...>` (restored with `--previous` at the end). Evidence `evidence/2600/mods-c5h-d/`.

1. **Install, without test mode** (the running-game check sees every process on the machine; no game ran at 00:16 by
   `pool.py list`): exit 0. The log: "Civilization V is not running", VP found in the mods form with `262aee88...`,
   "Vox Populi 5.4.8: the standard variant (22 major civilizations)", the real runtime check "Microsoft Visual C++ x64
   runtime 14.51.36247 (at least 14.51.36247 is needed)", `install ... (std, thin, mods form)`. The tree of the
   instance's My Games after it differs from before by exactly: the proxy `75c40cec...` in place of VP's DLL, VP's DLL
   kept as `CvGameCore_Expansion2_x86.dll` (`262aee88...`), `VP64-LICENSE.txt`, `VP64-NOTICE.txt`, `vp64helper.exe`
   (`b8ac9a64...`), `vpproxy.ini` (`f80d7590...`, 314 B), `VP64\` with the seven pack files (the hashes of 11.1), and
   `VP64\install\record.txt` with `backup\262aee88...`. Every hash equals the staged first playable build's (11.1).
2. **Removal at once**: exit 0; **the whole My Games tree (2,545 files, 354 folders) is identical by SHA-256 to the
   tree before the install**, folders included (`tree-diffs.txt`).
3. **Install again and the game on the 64-bit path**: exit 0; `frontend.py prepare --mods cp,vp,eui --load
   HI0423-TINY_0008`, the harness launch (frame cap, guard, start-up watch ok), in game; the proxy's log
   (`Logs\VP64\run\20261117-001816-...\vpproxy.log`): `boot: pack ...\VP64 ok: release Release-5.4.8, 32-bit DLL
   262aee88... matches x86_dlls`, `boot: server attached, generation 1 ... (waited 873.6 ms)`, `kRt_Boot ok (38.6 ms)`;
   0 FALLBACK and 0 LOUD lines; two `server.exe` in Task Manager (this one and another team's). Four turns ended through
   the harness (turn 9 to 13, the AI turns through the server, 3-4 s each). Harness stop, no leftovers. The 32-bit
   DLL in place was VP's own: **the product route ran the harness (Lua channel, turns) without the instance-aware
   32-bit DLL** [L] (as 0324's literal test found, 11.2).
4. **Refused while the game runs, without test mode**: a removal started during that game: exit 7, "REFUSED:
   Civilization V is running (CivilizationV_DX11.exe (process 66672)). Close the game, then click Next again.", nothing
   changed.

### 14.5 Both D162 HI release journeys on the installer-installed layout [L, 2026-11-17 00:21-01:00 EST, c5h-d]

`C5_RELEASE_HI_INSTALLED=c5h-d take_release.py Release-5.4.8 --tier validated --only hi_journey --work <the copy of
4506's work folder>` (claim ticket 2600, through `quietlock.py run`), on the install of 14.4 step 3. Report
`evidence/2600/mods-c5h-d/5-hi-journeys-report.md` (and `.json`).

| Journey | Product route (mode=on, the installed layout) | Stock route (mode=off: the proxy loads VP's own `262aee88...`) |
|---|---|---|
| release-basic | **exit 0**, 63 steps, checkpoints founded, research, turn5, turn10, loaded, menu all ok, 566 s | exit 5 at step 8: the wait `judge in_game` reached its 60 s deadline |
| release-large | **exit 0**, 21 steps, checkpoints moved, attacked, city, camera, menu all ok, 431 s | exit 5 at step 6: the same wait |

Verdict line: "D162 HI release journeys of Release-5.4.8 on the installer-installed layout (c5h-d): verdict failed".
The restore re-checked the layout by hash (ok); `set-dll` and `set-proxy` never ran.

**The 32-bit DLL question (MC #3211), measured** [L]:
- **Product route: the harness needs no instance-aware 32-bit DLL.** Both journeys passed with VP's own DLL as the
  installed fallback; the Lua channel the HI judge and the harness use is answered on the product route by the x64 DLL
  in the server (as in 14.4 step 3 and 11.2).
- **Stock route: it does.** With `mode=off` the proxy loads VP's own DLL, which has no Lua channel (the channel is the
  fork's, `VPLuaExec`); the HI judge reads the game through it (`in_game`, then every checkpoint), so each stock
  replay stops at its first in-game wait. On the default path the stock route's fallback is the instance-aware DLL
  (`set-dll i0ia`, then `set-proxy`), which is why it plays there. On an installed instance the fallback is VP's DLL
  and #3211 forbids a swap. **Finding for the MC** (queue #3333): (a) the stock route of a D162 check on an installed
  build is played on the default path (same build) and only the product route on the installed layout (recommended);
  (b) an exception to #3211 that puts the instance-aware DLL in as the kept fallback for the stock route and restores
  it by hash; (c) an in-game reading of the HI judge without Lua. Not decided here.

### 14.6 A wrong Vox Populi refused with the link [L, 2026-11-17 01:04 EST, c5h-d]

`provision.py set-dll c5h-d --dll <Release-5.4.7's committed DLL, git show, ff190355...>`, then the installer (test
mode): **exit 7**, "REFUSED: This patch is for Vox Populi 5.4.8. Your Vox Populi is 5.4.7. Install Vox Populi 5.4.8
from https://github.com/LoneGazebo/Community-Patch-DLL/releases/tag/Release-5.4.8 and run this installer again." (the
text of `docs/INSTALL.md` step 6, word for word); My Games identical before and after.

### 14.7 The 43-civilization component [L, 2026-11-17 01:04-01:06 EST, c5h-d]

No pinned 43-civ x64 build exists. The one 43-civ layout is issue 4252's `F:\c5-64bit-work\0334\rebuild\layout\
x64-04b1211b-m43-p9aa30f1` (the DLL pin 04b1211b8 built with `--major-civs 43`, x64 DLL `cf981126...`; server
`d529d5d0...`, proxy `d6a43056...` and helper `e1f8b24c...` from repository 9aa30f190; "NOT a pin"). For this test
only: its purity file derived with `proxy/tools/derive_purity.py` from `git archive 04b1211b8` of the fork (166 kept, 0
dropped; bound to `cf981126...`; the 22-civ pack's purity of 2026-11-15 kept 143 under the baseline of then), a 43
pack by `tools/release/pack.py --major-civs 43 --x86-dll <the tag's 43-civ DLL 01451bd7...>`, a seeded work folder
(`evidence/2600/seed_take43.py`), and `build_installer.py --work <22> --work43 <43> --test-build`: 13,380,746 B,
`b25d4435...`, variants std+m43.
- c5h-d with the tag's 43-civ DLL `01451bd7...` in `(1) Community Patch`: the **standard-only** installer refuses, exit
  7: "Your Vox Populi is 5.4.8 (43 civilizations), and this installer has no variant for it. This patch is for Vox
  Populi 5.4.8: <link>".
- The **std+43** installer: "Vox Populi 5.4.8: the 43-civilization variant of the patch fits it", `install, variant
  m43`, exit 0; the tree gained exactly the 43 files: proxy `d6a43056...`, helper `e1f8b24c...`, VP64 x64 DLL
  `cf981126...`, server `d529d5d0...`, purity `b2677af4...`, manifest `b5478e40...` (and the shared libraries, notices,
  `vpproxy.ini`, the kept `01451bd7...`, the record and the backup); the removal gave the tree back identical.
- **Not done:** a game on the 43 variant (the layout is not a pin, the instance had no `(3b)` mod); the boot of the 43
  build stays with epic 0334's own tests.

### 14.8 Update over an installed patch [L, 2026-11-17 01:01-01:03 EST, c5h-d]

Only one patch release exists, so the update was the same release over itself (13.3's path): "update: removing
x64-04b1211b-pfdee656 (std) ... by its record first; mode=off kept: 0", exit 0, the tree identical to before. With
the player's `mode=off` (set with `proxy/tools/live/set_ini.py`): "mode=off kept: 1", "placed ... vpproxy.ini with
mode=off kept from the earlier install", exit 0, `mode=off` in the new file. Then `mode=on` back, the removal: exit 0.
**The whole My Games tree after everything (install, boot, journeys, two updates, removal) equals the tree before the
first install**, except the game's own run outputs (`cache`, `Logs`, the autosave folder `ModdedSaves\single\auto`):
`evidence/2600/mods-c5h-d/tree-start-vs-end-outside-run-outputs.txt` ("IDENTICAL"). An update from an older release
(other bytes) is covered by 2603's hermetic tests (13.6) and, live, by 0.1b8h1 over 0.1b8 with a player's edit kept
(2026-12-11, ticket 5475 H1, release-builds.md 24). c5h-d: DLL back to the pin's instance-aware build
(`set-dll`), `provision.py verify c5h-d --full` ok, no error, no warning; claim released 01:08.

### 14.9 The modpack form on c5h-mpk: the patch crashes the game at start (finding) [L, 2026-11-17 01:09-01:25 EST]

Instance **c5h-mpk** (new, `F:\c5-instances`, profile `modpack548`, made 01:09 by `provision.py --root F:\c5-instances
create c5h-mpk --profile modpack548` with the instances' `steam_api.dll` and `--import-wrapper`; `verify` ok), the tag's DLL
put in with `set-dll` (the player's state). Evidence `evidence/2600/modpack-c5h-mpk/`.

1. **Install** (the standard test installer of 14.4, test mode): "Vox Populi (modpack form): ...\install\Assets\DLC\
   VP_MODPACK\Mods\(1) Community Patch\CvGameCore_Expansion2.dll, SHA-256 262aee88...", the standard variant, "The
   folder can be written", `install ... (std, thin, modpack form)`, exit 0.
2. **The game crashes at start.** A new duel game (the front-end patch's `newGameSetup`, no mods: the modpack form is
   an "unmodded" game): the EXE ended about a minute after the launch with **0xC0000005 and no box**
   (dialog watcher: `exe-crash: 0xC0000005 EXCEPTION_ACCESS_VIOLATION (no proxy crash record)`), no proxy run folder and
   no `vpproxy.log`; `Logs\GameCore.log` holds one line: **"LoadLibrary failed with error 193: is not a valid Win32
   application."** (193 = ERROR_BAD_EXE_FORMAT).
3. **Control: the same modpack without the patch boots** (the patch removed by the installer, the same new-game
   start): the load screen with VP's Austria ("Habsburg Diplomacy", Begin Your Journey), no crash (DIAGNOSTIC picture in
   the Visual Checks feed, issue 2604; not a world-renderer picture).
4. **The cause** [L]: the patch installed again, then only `VP64\CvGameCore_Expansion2.dll` renamed: no crash; the
   proxy loaded and fell back as designed (`boot: FALLBACK ... pack check file-missing: the x64 DLL
   CvGameCore_Expansion2.dll`, the title notice, the report and the D118 popup). So in the modpack form **the EXE loads
   the game DLL by its file name from the DLC folder's files, finds the x64 `VP64\CvGameCore_Expansion2.dll` that the
   D28 layout puts inside the DLC folder, and fails on it** (a 64-bit image in the 32-bit EXE) [I: the EXE's choice
   between the two files of that name is inferred from the error and the experiment; the mods form is not affected
   because there the DLL comes from the activated mod's own file list, 14.4]. The D28 constraint of section 5 ("or
   under the install's `Assets/DLC/VP_MODPACK` (modpack form)") therefore fails as built. **Finding for the MC**: the
   patch cannot run in the modpack form until the x64 DLL has another file name inside the pack (a change of the
   proxy's pack reading, the server's load and `pack.py`) or the pack lives outside the DLC folder in that form.
   (Decided 2026-11-17, MC #3403: the rename, done by issue 2606, section 15; the server needed no change. Rerun on
   the renamed build 2026-11-17 03:31: the game boots on the 64-bit path in the modpack form, 14.12 [L].)
5. **A second modpack-form finding**: the proxy wrote its log to `<game>\Assets\DLC\VP_MODPACK\Logs\VP64\vpproxy.log`:
   it derives the user folder from its own place (two levels up from `(1) Community Patch`), which in the modpack form
   is the DLC folder; its error report went to the real `My Games\...\VP64\reports` (the EXE's folder). The installer's
   removal does not know that log folder. (Fixed 2026-11-17 by issue 2606, MC #3454: in the modpack form the run
   folders and the log go to config.ini's folder, `My Games\...\Logs\VP64`, section 15.)
6. **Removal in the modpack form** (after step 2): exit 0; the whole `Assets\DLC` tree of the instance (10,342 files,
   1,282 folders) identical by SHA-256 to before the install (11,624 rows), My Games untouched by the install.
The HI journeys are not played in this form (14.3: they are recorded for the mods form). How the experiment's game was
ended and the instance restored: the issue log of 2604.

### 14.10 `docs/INSTALL.md` followed literally once (issue 2604 item e) [L, 2026-11-17, c5h-d; C for the texts]

The page was followed as written on c5h-d, with the instance's My Games and game folders in place of the player's and
the installer run silently (`run_installer.py`, hidden desktop; no window may show on the workstation, COMMON 14), so
the page's clicks were checked against the installer's own texts in `tools/installer/patch64.iss` and its silent runs
(14.4-14.8). Where the text and the installer differ:

1. **The file name.** The page: `VP64-Patch-<release>-for-VP<version>.exe`. The build: `VP64-Patch-x64-04b1211b-
   pfdee656-for-VP5.4.8-TEST.exe`: `<release>` is the layout name by default (`--release-name` sets another), and a test
   build ends in `-TEST`. The page fits a release build named by `--release-name`; say that `<release>` is the patch's
   release name, not its layout.
2. **Pages the page does not name.** Before "What to do" the installer shows a welcome page and the notice page
   (`InfoBeforeFile`, the licence and third-party notices, which the player confirms with Next). Step 2 goes straight
   to "Choose Install".
3. **The option's words.** Page step 3 "Choose **Install**"; the installer's option reads "Install the patch (or update
   it, when an earlier version is installed)", and "Update the patch (found: <release>, <variant>)" when one is found.
   Section 5 "choose **Remove the patch**" matches the option "Remove the patch (offered when it is found installed)".
4. **The logs box.** Section 5 "Tick 'also remove the patch's logs and reports'": the box is on the *What to do* page
   and reads "When removing: also remove the patch's logs and reports". Say where it is. (Since 2026-11-20, ticket 0623:
   the box reads "When removing: also remove logs, reports and your settings (VP64Options.ini)", and
   docs/INSTALL.md's
   removal text says so.)
5. **The game folder hint** matches word for word ("right-click Civilization V, Manage, Browse local files").
6. **The version refusal** (step 6): the page's example is the installer's text (14.6 shows it live for 5.4.7).
   A 43-civ Vox Populi with an installer that has no 43-civ variant gets another text ("Your Vox Populi is 5.4.8 (43
   civilizations), and this installer has no variant for it ...", 14.7); the page says the installer "recognises" the
   43-civ version and installs the 43-civ build, true only for a build with `--work43`.
7. **"No administrator rights"**: true for these runs (a normal user's process; `PrivilegesRequired=lowest`) [L].
   **"Changes nothing in Windows' registry"**: not checked by a registry comparison [C: no registry write in the
   script].
8. **"Windows may warn ... More info, Run anyway"**: SmartScreen warns only for a file carrying a download mark; not
   testable here.
9. **Section 3 "How to tell that the patch is running"**: `server.exe` in Task Manager during the game and gone after it
   [L, 14.4]; the title ending ` - VP64 64-bit patch OFF` not seen (no fallback happened). Matches the finished page.
10. **Section 4 (the off switch, thin)**: `vpproxy.ini` `mode=on`/`mode=off`, as the finished page says; the stage
    `hi_journey`'s stock route is exactly that edit [L, 14.5].
11. **Section 5 "Update"**: 14.8. "Your saves and settings stay": the saves and config.ini were unchanged by every
    install and removal [L, the tree comparisons].
12. **What the installer writes** (`VP64\install\` with the copy of every replaced file and the record): as written [L].
Nothing in the page is wrong for the thin test build; items 1, 2, 4 and 6 are worth a line each in the page (for
lead-2600 / issue 2605, which owns `docs/INSTALL.md`).

### 14.11 The reruns on 2606's build: inputs and how windows were kept off the screen [L, 2026-11-17 03:10-03:54 EST]

Worker-2604b (epic 2600, account B), branch `task-2604b-reruns`, after issue 2606 (section 15) renamed the x64 DLL.
- **Installer under test:** `F:/c5-64bit-work/2600/w2606/inst/VP64-Patch-x64-04b1211b-p3aea9e66-for-VP5.4.8-TEST.exe`,
  15,092,282 B, SHA-256 `5c5bce272f5dec878b3277a49186d745a96acb260da0d67969ca6310f0ff50cf` (checked 03:1x), built by
  worker-2606 from the takes of 15.4: proxy and server of this repository at
  `3aea9e66d625fec825c14976d7358ea384f32dab` (0452 in), the pinned fork DLL `04b1211b8` (`29f58e17...` std, `cf981126...`
  m43). A test build (`-TEST`), not a pin; not rebuilt here.
- **Instances:** c5h-d (F:, `mods548`) for the mods form, c5h-mpk (F:, `modpack548`, 14.9) for the modpack form, both
  claimed for ticket 2600; never more than these two. Every installer run silent on a hidden desktop
  (`evidence/2600/run_installer.py`) in test mode (`--procroot` = the instance: other teams' games ran on the
  workstation), with the instance's own `/DIR` and `/GAMEDIR`. Trees compared by `evidence/2600/treehash.py` (every
  file by SHA-256, every folder; listings on `F:/c5-64bit-work/2600/w2604b/`, diffs in the evidence).
- **The patch's D118 popup kept off the screen (MC #3505, #3630):** 0473 was not merged at the start, so
  `evidence/2600/hide_watcher.py` (worker-2606's draft, finished: it also logs a matching window when first seen while
  still invisible, the nearest point to its creation) ran for each instance from before its first launch to after its
  last process ended, its full text quoted on thread 2600 (#3597) before first use. Self-test on a hidden desktop with
  the build's real `vp64helper.exe popup` (`evidence/2600/hide_watcher_selftest.py`, output
  `reruns-2604b/0-hide-watcher-selftest.txt`): 8/8, the instance's window hidden 28-32 ms after first seen (70-109 ms
  after the helper's start), a second helper outside the instance root logged NOT OURS and left visible. **No popup
  appeared in any run of these reruns** (both watcher logs: 0 windows seen). 0473 merged on main at
  `adcc99d1fa06a55f273beee9352e47d57741ef74` during the runs; at 03:52-03:53 the branch took main, the native harness was
  rebuilt and `wrapper.py install` laid the new import wrapper on both instances (`verify` ok); the default-path
  journeys of 14.14 ran with the 0473 guard and the watcher beside it (MC #3630: until 0475 covers the server-started
  helper).

### 14.12 The modpack form on c5h-mpk with the renamed x64 DLL: install, 64-bit boot, removal by hash (MC gate #3404) [L, 2026-11-17 03:28-03:47 EST]

Driver `evidence/2600/run_modpack_form.py`; evidence `evidence/2600/reruns-2604b/modpack-c5h-mpk/` (`summary.txt`).
The player's state first: `provision.py set-dll c5h-mpk --dll <the tag's DLL 262aee88...>` (`verify` ok before).
1. **Install** (03:29:24-03:29:32): exit 0, "Vox Populi (modpack form): ...\VP_MODPACK\Mods\(1) Community
   Patch\CvGameCore_Expansion2.dll, SHA-256 262aee88...", "the standard variant (22 major civilizations) of the patch
   fits it", `install x64-04b1211b-p3aea9e66 (std, thin, modpack form)`. The `Assets\DLC` tree gained exactly: the proxy
   `a2618e09...` in place of VP's DLL, VP's DLL kept as `CvGameCore_Expansion2_x86.dll`, the two notices,
   `vp64helper.exe` `1121f6db...`, `vpproxy.ini` `f80d7590...`, and `VP64\` with `CvGameCore_Expansion2_x64.dll`
   `29f58e17...`, the three libraries, `manifest.json` `7ac4705c...`, `purity.tsv` `f78cd16f...`, `server.exe`
   `625e0b14...` (14 rows); My Games only `VP64\install\record.txt` and `backup\262aee88...`.
2. **64-bit boot** (launch 03:30:31, a new duel game with no mods through the front-end patch's `newGameSetup`; frame
   cap 30 fps, guard installed, start-up watch ok, dialog watcher on): `vpproxy.log` in
   **`My Games\...\Logs\VP64\run\20261117-033132-9924-1`** (config.ini's folder; section 15), `boot: pack ...\VP64 ok:
   ... x64 DLL CvGameCore_Expansion2_x64.dll 29f58e17...`, server.cfg `dll=...\VP64\CvGameCore_Expansion2_x64.dll`,
   `server attached, generation 1, peer pid 19836 (waited 1402.2 ms)`, `kRt_Boot ok (24.0 ms)`; 0 FALLBACK, 0 LOUD
   lines; no `VP_MODPACK\Logs`; `Logs\GameCore.log` unchanged by SHA-256 (the 01:16 file of 14.9; the game wrote no
   LoadLibrary error). **The crash of 14.9 is gone with the rename** [L].
3. **Nothing new under the DLC folder while the game ran** (03:43:34, listing against the one after the install:
   identical); the run folder's 14 files are in My Games.
4. **Not verified: the AI turns.** The new game sat at its load screen ("Begin Your Journey"; `frontend.py ingame`:
   "LoadScreen state unreadable"); the harness's own channel close of the load screen (`frontend.py -i c5h-mpk
   dismiss`) was **refused by the permission classifier** of the worker account (03:37). Under COMMON 22 nothing else
   closed it (#3633); the MC accepted the boot evidence for the gate's boot part and recorded the turns as not verified
   until the owner answers whether account B may run that close (#3637). (Done 2026-11-17 by ticket 0489, 14.15: 13 AI
   turns on the 64-bit path in this form; the channel close itself cannot read the load screen in the modpack form,
   which is why this step's probe said "unreadable", and the screen was closed by a harness click.)
5. **Stop** on the MC's word (#3637): `turns.stop_readiness` ready ("turn 0 active, newest save settled (no saves)"),
   posted on thread 2600 first, then `cli.py stop --human-turn-hook tools.harness.turns:stop_readiness`
   (03:44:49-03:45:26), `leftovers`: clean.
6. **Removal** (03:45:26): exit 0; **the whole `Assets\DLC` tree (11,623 rows) identical by SHA-256 to before the
   install**; My Games identical outside the run outputs (`cache`, `Logs`, the autosave folders, `VP64\reports`) except
   **`VP64Options.ini`**, written by the patch's first run on this instance and kept by the removal by design (4.6:
   `VP64Options.ini`, `Logs\VP64` and `VP64\reports` stay unless the player ticks the logs box).
7. Restore: `frontend.py restore`, `set-dll --previous` (the pin's instance-aware `3c2f47da...`), `provision.py verify
   c5h-mpk --full` ok, no error, no warning. Claim transferred back to lead-2600 at 03:54.
A first driver attempt stopped at its launch (the harness refused a launch without `C5_POOL_OWNER` for a claimed
instance) and a later one at the stop (a game needs `--human-turn-hook`): both fixed in the driver, nothing launched or
stopped by them.

### 14.13 The mods form on c5h-d: install, removal, the 43 component [L, 2026-11-17 03:20-03:48 EST]

Scripts `reruns-2604b/modsA.sh`, `modsB.sh`; evidence `evidence/2600/reruns-2604b/mods-c5h-d/`. The player's state:
`set-dll c5h-d --dll <the tag's DLL 262aee88...>`.
1. **Install** (03:21:30): exit 0; My Games gained exactly the take's files (the same 14 rows as 14.12 under
   `MODS\(1) Community Patch`, the record and the backup).
2. **64-bit boot** in both product-route games of 14.14 (`2-boot-lines.txt`): `pack ...\VP64 ok`, server.cfg
   `dll=...\MODS\(1) Community Patch\VP64\CvGameCore_Expansion2_x64.dll`, `server attached` (1167.5 and 1713.6 ms),
   `kRt_Boot ok`, 0 FALLBACK, 0 LOUD; the AI turns ran in the server (release-basic reached its turn-10 checkpoint).
3. **Removal** (03:46:40-03:46:47): exit 0; My Games (2,757 rows) **identical by SHA-256 outside the run outputs**.
4. **The 43 component**: `set-dll c5h-d --dll <the tag's 43-civ DLL 01451bd7...>`, the same installer: "the
   43-civilization variant", exit 0; the tree gained exactly the m43 files: the proxy `a2618e09...` (one proxy for
   both variants), kept `01451bd7...`, `VP64\CvGameCore_Expansion2_x64.dll` **`cf981126...`**, `manifest.json`
   **`c27b7598...`**, `purity.tsv` **`ced4e32f...`**, the shared libraries, `server.exe` `625e0b14...`, the helper, the
   notices, `vpproxy.ini`, the record and `backup\01451bd7...`; removal exit 0, **identical** (2,764 rows). No game on
   the 43 variant (epic 0334's tests own its boot).
5. `set-dll --original` (`3c2f47da...`, the instance's first DLL).

### 14.14 D162 on this exact build: the product route on the installed layout, the stock route on the default path (MC #3343, 4.7) [L, 2026-11-17 03:22-04:5x EST, c5h-d]

Both runs `take_release.py Release-5.4.8 --tier validated --only hi_journey` through `quietlock.py run`, claim ticket
2600 by worker-2604b, on copies of the std take's work folder (`F:/c5-64bit-work/2600/w2604b/work-*`), the build of
14.11 (proxy `a2618e09...`, x64 DLL `29f58e17...`, server `625e0b14...`; the instance-aware DLL `3c2f47da...`).

| Journey | Product route, installer-installed layout (c5h-d) | Product route, default stage-laid path | Stock route, default stage-laid path (the -ia DLL) |
|---|---|---|---|
| release-basic | **exit 0**, 63 steps, founded/research/turn5/turn10/loaded/menu ok, 575 s | exit 0, 63 steps, all ok, 624 s | **exit 0**, 63 steps, all ok, 517 s; compare 6 of 6 the same |
| release-large | **exit 0**, 21 steps, moved/attacked/city/camera/menu ok, 453 s | exit 0, 21 steps, all ok, 478 s | **exit 0**, 21 steps, all ok, 424 s; compare 5 of 5 the same |

Verdict lines: "D162 HI release journeys of Release-5.4.8 **on the installer-installed layout (c5h-d)**: verdict passed
(stage ok)" (product route only, `C5_RELEASE_HI_ROUTES=product`; reports `reruns-2604b/mods-c5h-d/2-hi-product-
installed-report.*`); on the default stage-laid path: run 1 (03:54-04:18) "verdict incomplete (stage failed)" with
release-basic passed on both routes (`6-hi-default-run1-report.*`), see below; run 3 (`C5_RELEASE_HI_JOURNEYS=
release-large`, 04:44-05:05, with the fix below) "verdict passed (stage ok)", restore ok, `verify` ok
(`8-hi-default-large-report.*`). So on this build **both D162 journeys passed on both routes**: the product route on
the installer-installed layout and on the default path, the stock route on the default path, the comparisons all
"same"; not as one take (`--art-check` would need one run of both journeys and routes; the stage's verdict lines say
"for the owner: NO" because each run played a subset: none of these was a take for the owner).

**The stock game's exit crash and a stage gap (fixed).** After release-basic's stock replay had passed and the game had
left by the journey's own EXIT, the EXE ended with 0xC0000005 and no box (04:18:43; dialog watcher signature
`exe-crash: 0xC0000005 EXCEPTION_ACCESS_VIOLATION (no proxy crash record)`, `6-exit-crash-marker.json`). The MC
identified it as the -ia test DLL's known exit crash (ticket 0484; `proxy-design.md` 21, 0164: test builds only, the
release ships no -ia DLL; not an installer finding; the journeys' passes count, MC #3689). The stage then found the
crash marker before its next launch and treated it as a box on a running game (`LeftRunning`): stage failed, the laid
layout and the claim kept, no restore; a second run at 04:24 failed the same way at once (the marker stays until the
next launch moves it aside). c5h-d was restored twice by hand from the stage's undo list, by hash
(`evidence/2600/restore_after_hi_crash.py`, `7-restore-after-exit-crash.txt`; `verify --full` ok each time). **Fix**
(MC #3689, `tools/release/stages/hi_journey.py` `ended_crash`): before a launch, a marker of kind `crash` (the game
ended without a box) on an instance where no game runs is recorded in the row (`earlier_exit_crash`) and the replay
goes on (the launch archives the marker); a box, or a crash marker while a game still runs, still stops the stage.
Tests [L, 04:27-04:44, through `quietlock.py run`]: `test_hi_journey.py` **64/64** in 982 s (two new in `Failures`: an
exit crash after a passed replay plays on, restores and releases; a crash marker while the game still runs stops as
before); `test_safety_static.py` 55 passed. Live: run 3 at 04:44:54 logged "c5h-d: the earlier game crashed at its exit
without a box (exe-crash: 0xC0000005 ...); nothing runs; going on" and launched.

### 14.15 The modpack form plays a short game on the 64-bit path; the harness channel's gaps in that form (ticket 0489) [L, 2026-11-17 10:55-11:3x EST, c5h-mpk]

Implementer impl-0489 (account B), branch `task-0489-modpack-short-game`; driver `evidence/2600/0489/run_0489.py` (from
14.12's), evidence `evidence/2600/0489/` (`summary.txt` with every turn, `4-turns.json` for turns 10-13 and both memory
readings, `acceptance.txt`). Installer 5c5bce27 (14.11), the player's
state as 14.12 (`set-dll` 262aee88...), a new duel game with no mods (Continents, 1 AI, 2 city states).
1. **Install, boot**: as 14.12 (exit 0; the same 14 DLC rows and 4 My Games rows); launch 10:56:35, frame cap, guard,
   start-up watch ok; `vpproxy.log` in `My Games\...\Logs\VP64\run\20261117-105740-37348-1`: pack ok, the `_x64` DLL,
   `server attached` (3225.2 ms), `kRt_Boot ok`, 0 FALLBACK, 0 LOUD. (`Logs\GameCore.log` still holds 14.9's 01:16
   line; this run did not write it.)
2. **Finding: the proxy-served Lua channel cannot see UI objects in the modpack form** [L]. `frontend.py -i c5h-mpk
   dismiss` ran (D177: not refused) and ended exit 1, "nothing to dismiss: LoadScreen state unreadable (error)"
   (`3b-frontend-dismiss.txt`). Through the channel every UI object's method is nil: `ContextPtr:IsHidden()` and
   `Controls.ActivateButton:IsHidden()` give "attempt to call method 'IsHidden' (a nil value)" in the LoadScreen,
   InGame and VPUI_loader states; the objects exist (`LuaContext: 0F838C80`, metatable `CTypeName=LuaContext` with a
   C `__index` that returns nil for `IsHidden` and `SetHide`); `UI`, `Game`, `Players`, `GameInfo` work in the named
   states (`ls_probe.lua`, `ctx_probe.lua`). **Second gap**: the channel's default environment (no `--state`, which
   `turns.py`'s chunks use) lacks the game's globals in this form (`type` and `GameInfo` nil), so `turns.py end` failed
   40 tries with "attempt to index global 'GameInfo' (a nil value)" (`4a-turnspy-end-turn-01-main-state-failed.log`);
   `turns.turn_state` and `stop_readiness`, which read only `Game`/`Players`, answered. Both are harness-channel
   gaps, not game faults: **the game's own UI works** [L]: the load screen closed by a harness click on its own
   "Begin Your Journey" button (`cli.py click 0.868 0.707`, MC #4189), Elizabeth's greeting closed by a click on
   Goodbye, F6 opened the tech tree and Esc closed it (Visual Checks `vc-20261117-112248-workstation-767d`). On the
   mods form (14.4, 14.5) the same channel read UI states and drove turns [L]. (Corrected 2026-11-17 by ticket 0498,
   14.16: the cause is traced and fixed in the proxy; this entry said "not traced [I: the proxy's `VP_LUAEXEC` thread
   and its environment choice]", which was the right suspect.) The MC opens the harness ticket from this entry.
3. **AI turns** [L]: `turns.end_turn` / `turns.wait_turn` through their `runner` parameter with the chunks run in the
   InGame state (driver `--runner-state InGame`): **13 turns (0 to 13), 3.3-3.4 s each** (end 0.1 s, AI turn 3.1-3.3 s),
   the turn read from the game after each; turn 9 waited on the AI's first-contact greeting (the in-game diplomacy
   handler is not armed with an injected runner; it would need the UI methods too) until the Goodbye click. No box at
   any turn (dialog marker checked before each). Private memory: EXE 1,467.0 MB at turn 0, 1,488.6 MB at turn 13;
   `server.exe` 157.9 MB and 162.8 MB.
4. **DLC tree while running** (11:24): identical to the listing after the install. **Autosave check** (11:24:44):
   `turns.stop_readiness` ready, "turn 13 active, newest save settled (`AutoSave_0012 BC-3520.Civ5Save`)", posted on
   thread 0489 (#4200) before the stop; `cli.py stop --human-turn-hook tools.harness.turns:stop_readiness` exit 0
   (newest save stable 11.4 s), `leftovers` clean. **Removal** (11:25:13): exit 0; **the whole `Assets\DLC` tree
   (11,623 rows) identical by SHA-256 to before the install**; **My Games identical outside the run outputs**
   (`cache`, `Logs`, the autosave folders, `VP64\reports`: 64 differences there). `VP64Options.ini` was already in
   the "before" listing (written by 14.12's run, kept by design, 4.6), so it shows no difference this time.
   **Restore**: `frontend.py restore`, `set-dll --previous` (262aee88... back to the instance-aware `3c2f47da...`),
   `provision.py verify c5h-mpk --full` ok, no error, no warning.
This closes 14.12 item 4 (the AI turns) for the modpack form [L], with the deviations of item 2: the load screen and
one leader screen closed by harness clicks on their own buttons, the turns driven through `turns.py`'s functions in
the InGame state rather than its CLI.

### 14.16 Why the Lua channel could not see UI objects in the modpack form, and the fix in the proxy (ticket 0498) [L, C; 2026-11-17 11:50-1x:xx EST, c5h-mpk]

Implementer impl-0498 (account B), branch `task-0498-modpack-lua-channel`; driver
`evidence/2600/0498/run_0498.py` (from 0489's), probes `env_probe.lua`, `swap_probe.lua`, `key_probe.lua`,
`key_bisect.lua`, `exposed_probe.lua` (all read-only: they read the game's states and run calls in coroutines of their
own; nothing in a game state is written); evidence `evidence/2600/0498/` (`diag-mpk/` the installed proxy
`a2618e09...`, `fix-mpk/` the fixed proxy builds). Installer 5c5bce27 and the player's state as 14.15; a new duel game
with no mods; every probe at the load screen (turn 0).

1. **How a UI object finds its methods** [L, `fix-mpk/key-probe-b1.txt`, `key-bisect-b1.txt`]. A UI object
   (`ContextPtr` is a `LuaContext`, the controls are `...Control`) is a userdata whose metatable has `CTypeName`,
   `BaseType`, `__eq`, `__tostring` and a C `__index`. That `__index` looks the type's method table up in the global
   **`ExposedMembers`** of the **calling thread** (`LUA_GLOBALSINDEX`, the thread's own globals, not the environment of
   the Lua function that makes the call): `ExposedMembers` holds 62 tables named `"Metatable for type: <type>"`
   (`ImageControl`, `ButtonControl`, `UIManager`, `const SliderControl`, ...). Tried from a coroutine whose globals
   were set by `debug.setfenv`: LoadScreen's environment, InGame's (another context), and a table with only
   `__index = LoadScreen's environment` all resolve `ContextPtr:IsHidden()`; `_G`, the channel thread's own
   environment, `{ContextPtr}` and `{ContextPtr, Controls}` do not; of LoadScreen's 248 keys exactly one alone
   makes the method resolve: **`ExposedMembers` (LoadScreen's table)**, but then `IsHidden()` returns nil; a real
   answer (`false`, a boolean) needs **`ExposedMembers` and `ExposedTypes`** (the minimal set, `value-bisect-b2.txt`).
   The lookup goes through metatables (the proxy table works).
2. **Why the channel failed in the modpack form** [L, `diag-mpk/probe-diag-default.txt`, `fix-mpk/exposed-probe-b1.txt`].
   The channel runs every chunk on its own engine thread `VP_LUAEXEC` (made by the proxy with
   `ICvEngineScriptSystem1::CreateLuaThread` in `CacheGameDatabaseData` at the boot). The runner gives the chunk an
   environment that reads through to the target state, but the thread's globals stay the thread's own environment, so
   a UI call made by the chunk was resolved against that environment's `ExposedMembers`. In the modpack form:
   - the thread's own environment holds only the DLL's registration globals: **75-76 keys** (`Game`, `Players`, `Map`,
     `Teams`, `Events`, `LuaEvents`, `MapModData`, the `*Types` tables, `StateName = "VP_LUAEXEC"`; in one boot also an
     `ExposedMembers`, in the next not), **no metatable, no base library (`type`, `pairs`, `print`), no `GameInfo`,
     `UI`, `Locale`, `DB`, `GameDefines`**. That is gap 2: the runner's "Main" environment is this thread's own
     environment whenever it sees `Game` (it does), so `turns.py`'s chunks found `GameInfo` and `type` nil;
   - `_G` (`_LOADED._G`, 149 keys) has the base library, `GameInfo`, `UI`, `Threads` and its own `ExposedMembers`
     (62 type tables), but **152 of the 154 Lua states share another `ExposedMembers` table** (the UI contexts; the
     other two are `VP_LUAEXEC` and `Automation Monitor`, with none). `_G`'s table is not the UI contexts' current one,
     so a UI call through `_G` fails too. That is gap 1: `ContextPtr:IsHidden()` "a nil value" in every state through
     the channel, while the game's own UI (each context's own thread) works.
   **The mods form, same probe** [L, c5h-c, `diag-mods/probe-diag-default.txt`, installed proxy `a2618e09...`, the
   same installer, a new duel game with CP, VP and EUI]: the channel thread's own environment is a **full
   environment of 212 keys** (base library, `GameInfo`, `UI`, `Locale`, `DB`, `include`, the DLL's globals; no
   metatable) whose `ExposedMembers`/`ExposedTypes` are the UI contexts' current ones: `ContextPtr:IsHidden()` resolves
   on the thread itself. `_G` as globals fails there too. So the forms differ in what the EXE puts into the
   environment of a thread made by `CreateLuaThread` at the boot's `CacheGameDatabaseData` (in both forms on the
   boot thread, at 14.1 s and 20.5 s): a full one in the mods form, the DLL's registration globals only in the
   modpack form. [I] why: in the modpack form the DLL loads with the EXE's own DLC set, before the UI's Lua
   environment is set up; both forms call `RegisterScriptLibraries` a second time at the new game's start (mods
   42.6 s, modpack 51.7 s), so that call is not the difference.
3. **The fix** [C, `proxy/src/proxy_luaexec.cpp`; unit checks `tools/harness/tests/test_luaexec_modpack.py`]. In the
   runner (the Lua half, otherwise the fork's text): (a) while the chunk runs, the thread's globals are set
   (`setfenv(0, ...)`) to the chunk's target environment, seen through a small table that puts the UI contexts' current
   `ExposedMembers` and `ExposedTypes` (those of the environment whose `ExposedMembers` most states' environments hold)
   in front of it when the target's own are others (`setmetatable(pair, {__index = base, __newindex = base})`: nothing
   is written into a game state), and set back after the chunk's `xpcall`; (b) when the thread's own environment has no `type` and no metatable, it
   gets `setmetatable(T, {__index = _G})` once (the thread's own table; a "Main" chunk then sees the base library and
   `GameInfo` beside the DLL's globals). In C++ `RunExternalLua` keeps the thread's own environment in the registry
   (`VP_LUAEXEC_HOME`) and puts it back as the thread's globals before and after every run, so an error outside the
   runner's `xpcall` cannot leave a state's environment there. `frontend.py` and `turns.py` are unchanged.
   Builds (all `proxy/build_proxy.py --config release` from this branch against the pin source 04b1211b8, swapped
   for the installed proxy by SHA-256 and put back after): **b1** `6f40c02d...` did (a) without the pair, and (b): gap 2
   closed (`type`, `GameInfo` seen in "Main"), gap 1 not, because frontend's probe runs in "Main" and calls other
   states' UI objects; hence the key probes of item 1. **b2** `57b63c99...` put only `ExposedMembers` in front: the
   methods resolved but `IsHidden()` returned nil (`fix-mpk/value-bisect-b2.txt`: a boolean needs both
   `ExposedMembers` and `ExposedTypes`, the minimal set found by reducing a copy of LoadScreen's 248 keys; `_G`'s
   `ExposedTypes` differs from the UI contexts' too). **b3** `de3de9e1...` (the branch's code): both, `pair_probe.lua`
   by hand first (`T` or `_G` with the pair in front: `false/false`, the load screen's real answer).
4. **Acceptance with b3, the unchanged commands** [L]:
   - **Modpack form, c5h-mpk** (`fix-mpk/summary.txt`, 12:19-12:26 EST): boot as 14.15 (pack ok, `_x64` DLL, server
     attached 1736 ms, `kRt_Boot ok`, 0 FALLBACK, 0 LOUD); frontend's probe read **`load_screen_ready`** 82 s after the
     launch; **`frontend.py -i c5h-mpk dismiss` exit 0**, `dismiss -> ['closed']`, method `channel`, after: "in game:
     load screen hidden, InGame state present (hidden=false), not paused" (`3b-frontend-dismiss-b3.log`); **`turns.py
     end` + `turns.py wait`, 3 AI turns 0->3, no workaround**, 5.8, 2.6 and 5.0 s (`4-*-b3-*.log`); no box at any
     turn; the DLC tree while running differed from the installed listing only by the swapped proxy; autosave check
     posted (stop_readiness ready, turn 3), `cli.py stop` exit 0, leftovers clean. Private memory EXE 1,487.1 MB at
     turn 0, 1,504.2 MB at turn 3; server 158.3 / 159.8 MB.
   - **Mods form, c5h-c** (profile mods548, `fix-mods/summary.txt`, 12:32-12:37 EST; the same installer, CP + VP + EUI,
     a new duel game): load screen ready at 95 s; **dismiss exit 0** (`closed`, method `channel`); **3 AI turns 0->3**
     with the CLI (6.0, 6.2, 2.5 s); stop exit 0. With b3 the mods form's channel thread runs with its own environment
     unchanged (212 keys, no metatable added, the pair already current, so the runner uses the target itself): the
     mods form behaves as before. Then the installed proxy back by hash, removal exit 0, **My Games identical by SHA-256
     outside the run outputs**, `set-dll --previous`, `provision.py verify c5h-c --full` exit 0 (one warning: a stale
     `cache/stats.db-journal` of 2026-11-14 03:17, older than this run, left as found).
   - Not verified: a loaded save (only new games), a game in which the UI is reloaded, the 43-civilization variant,
     and the channel's behaviour at the front end before any game (no UI context with an `ExposedMembers` table there
     would leave the target's globals as they are, as before the fix [I]).

## 15. The x64 DLL as `CvGameCore_Expansion2_x64.dll`; the modpack form's logs in My Games (issue 2606, 2026-11-17)

Worker D of epic 2600 (worker-2606), branch `task-2606-x64-name`. Cause: 14.9 [L]. Decision: MC #3403 (option (i), the
rename, one name for both VP forms and the 43-civ variant, no question for the owner), files granted #3410, the run-root rule
accepted #3454.

*Added 2026-11-20 (ticket 0620, `research/02-exe-internals/new-exe-build-26577625.md` C.7.3, C.7.4 A) [L, C]:* the run-root rule covers the proxy's run folder only. With the compositor (i2, i3) the proxy also sets `VPSHELL_OUT_DIR` by `proxy_shell.cpp` `OutDirFor`, the last `\MODS\` of the composite's path in any case: in the modpack form that is `<game>\Assets\DLC\VP_MODPACK\Mods\`, so `shell_composite.log` (and the farm guard's records) go to `<game>\Assets\DLC\VP_MODPACK\Logs\`, inside the game folder, and the removal leaves that folder (the DLC tree is not identical after it; everything the install replaced does come back by hash). The modpack form of build 26577625 itself works installer-laid (start, load, 10 turns, exit by the Lua channel, instance c5h-new-mpk).

### 15.1 What changed [C: the code, 2026-11-17 01:40-02:00 EST]

- **The proxy** (`proxy/src/proxy_rt_logic.cpp/.h`, `proxy_rt.cpp`, `proxy_purity.cpp`; the rules are written once in
  `research/03-dll-engine-boundary/proxy-design.md` 14, "The x64 DLL's file name ..."). `X64DllName`: with `pack=1` the
  checked manifest's `x64_dll.file` (server.cfg's `dll=` gets `ProxyPack`'s checked path); otherwise
  `VP64\CvGameCore_Expansion2_x64.dll` when it exists, else `VP64\CvGameCore_Expansion2.dll`. Used for server.cfg's
  `dll=`, the error report's "x64 DLL" hash line and the pack=0 purity binding (`LoadBesideX64`). `UserLogsDir`: a
  proxy path under `Assets\DLC` (modpack form) puts the run root and the mode=off log in `<config.ini's folder>\Logs\VP64`
  (the report's rule, `ProxySession::ConfigIniPath`); under `MODS` (mods form) 0148's rule is kept (the same folder in
  an installed game; a test layout under a temporary MODS never writes the real My Games). `run_root=` is kept as written.
- **The server**: no change. It loads what server.cfg's `dll=` names; `srv_exe_crash.cpp` names only the proxy and the
  fallback [C, lead-2600 01:35].
- **`tools/release/pack.py`**: copies the build's `bin\CvGameCore_Expansion2.dll` into the pack as
  `CvGameCore_Expansion2_x64.dll` (`X64_DLL_PACK`, `PACK_FILES`), `manifest.json` `x64_dll.file` names it, `files` lists
  the other four; with `--pdb` the PDB keeps its name `CvGameCore_Expansion2.pdb` (the DLL's debug directory names it).
  A pack written before 2606 (old name in its manifest) still verifies: the installer's pack check
  (`build_installer.py` `check_pack`), the proxy and `hi_journey` read the name from the manifest.
- **`tools/release/stages/hi_journey.py`**: the installer-installed check (14.3) hashes `VP64\<manifest x64_dll.file>`
  (`installed_x64_name`: else `_x64` when present, else the old name; a name with a path separator is ignored);
  the layout record gets `x64_file`.
- **`tools/instances/provision.py set-proxy`**: `--bin` may hold the x64 DLL under either name (a build's `bin\` the old
  one, a pack the new one; `hi_journey` and `stages/instance.py` pass `vp64pack` as `--bin`, which the rename alone
  would have broken). New `--x64-name auto|new|old`: auto = the pack manifest's name when `--bin` is a pack; else
  `_x64` in the modpack form when the proxy knows that name (the bytes `CvGameCore_Expansion2_x64.dll` in the proxy
  image); else the old name. The new name with a proxy built before 2606 is refused (it would start the server with no
  x64 DLL). `instance.json` `proxy.x64_dll` records the name.
- **`tools/installer/notices.py`**: the notice names `VP64/CvGameCore_Expansion2_x64.dll`. `install.iss` names only
  the proxy and the kept DLL; `build_installer.py` reads the pack's names from the manifest: no change needed [C].

### 15.2 The fork DLL looks up its own name nowhere [C, 2026-11-17 01:56 EST]

How: `git grep -n -I -P <pattern> 04b1211b --` in the fork clone `D:/c5-64bit-work/9045/fork` (04b1211b resolves to
04b1211b8d5e4bc9465b581947ced284bfbc728f, the pin) for `CvGameCore_Expansion2` (42 hits), `GetModuleHandle` (4),
`LoadLibrary` (4), `GetModuleFileName` (5), `GetProcAddress` (3), `\.dll"` (17) and `(?i)gamecore[^"]*\.dll` (25),
over the whole tree (C++, Lua, SQL, XML, scripts). Result: no load-time or run-time lookup of the DLL's own file name.
`GetModuleHandle`/`GetModuleFileName` name the EXE (NULL), ntdll and dbghelp, or a crash address's module; the one
compare is `CvGlobals.cpp:3008` in the crash dialog (`bFromDLL` = the crashing module is named
`CvGameCore_Expansion2.dll`, which picks the "code error in the gamecore dll" wording over "unknown reason"). Renamed,
a crash inside the x64 DLL gets the "unknown reason" wording; cosmetic, and only where that handler shows a dialog in the
server at all [I]. Every other hit is the 32-bit mod's own files (`.modinfo`, `.civ5proj`, `.Civ5Pkg` `<GameCore>`,
`VPSetupData.iss`, `scripts/release.py`, `build_vp_clang*.py`, `CvGameCoreDLL.def` `LIBRARY`). The fork is not changed.
Same result as proxy-design 14 ("Off switch", 2502). Script and output: `evidence/2606/fork_selfname.py`, `.txt`.

### 15.3 Other tools that still read only `VP64\CvGameCore_Expansion2.dll` [C, 2026-11-17 02:00 EST; not changed: outside 2606's files]

`tools/hi/session.py:206` (`build_ids` `dll_sha256`: None on an installer layout), `tools/harness/framecap.py:175`
(`game_dlls`: the timing refusal does not see the x64 DLL), `tools/testbed/jobs/product_path.py:110` (`files_info`
`x64_dll`: None), `perf/profilekit/acceptance.py:200` (exits "client binary dll missing" on such a layout). Test
instances laid by `set-proxy` keep the old name in the mods form (auto), so nothing changes for them today; an installer
layout or `--x64-name new` needs these four to read the name as the proxy does. Reported to lead-2600 (#3467).

### 15.4 The team layouts and the two takes for 2604's reruns (not pins) [L, 2026-11-17 02:12-02:20 EST]

MC #3410: the team builds its own layout and takes; the MC places the release pin at 2600's merge. No DLL link (D121).

- **Build** of this repository at `3aea9e66d` (task-2606-x64-name with origin/epic-2600-installer 2ffdea5fa merged, so
  main cbd78456d with 0452's server change, MC #3484; repo_dirty=0 in both build ids): `python -I perf/quietlock/
  quietlock.py run ... -- python -I server/build_server.py --src F:/c5-64bit-work/0334/rebuild/src-x64-04b1211b --out
  C:/c5-64bit-work/2600/w2606/build2 --config release --offline --deps F:/c5-64bit-work/0334/rebuild/m43/deps`, 145 s
  (proxy 58 s). The `--deps` folder gives only the three libraries the server links (`lua51_x64`, `CvGameDatabase_x64`,
  `CvLocalization_x64`: byte-identical to the pin layout's, checked by `make_layouts.py`); the server has no
  compile-time civilisation count (G1), so one server and proxy serve both layouts. A first build at 0e82f8c08 (before
  the merge of 0452) was discarded.
- **Layouts** (`evidence/2606/make_layouts.py`), `F:/c5-64bit-work/2600/w2606/layout/`:
  `x64-04b1211b-p3aea9e66` (the pinned fork DLL `29F58E17...` and its libraries from
  `%USERPROFILE%/c5-i0/dlls/x64-04b1211b-pfdee656`) and `x64-04b1211b-m43-p3aea9e66` (0334's 43-civ DLL `CF981126...`
  from `F:/c5-64bit-work/0334/rebuild/layout/x64-04b1211b-m43-p9aa30f1`); both with server.exe `625E0B14...`
  (7,184,384 B), the proxy `A2618E09...` (1,155,584 B) and vp64helper.exe `1121F6DB...`; each has README.txt and
  SHA256.txt.
- **Takes** (`evidence/2606/take2606.py`): work folders seeded from `F:/c5-64bit-work/0392/4506/rel/state.json` (as
  2604's were), the build outputs replaced by the layouts, then the purity and pack stages run by their own tools with
  the stages' arguments (`derive_purity.py --src <the source copy> --dll <layout>/bin/CvGameCore_Expansion2.dll`;
  `pack.py --layout --purity --x86-dll <the tag's player DLL by git show, checked against the descriptor> --release
  Release-5.4.8 --fork-commit --tools-commit [--major-civs 43]`) and recorded in `state.json` as the stages record them
  (`inputs_sha` `seed-2606`).
  - `F:/c5-64bit-work/2600/w2606/takes/Release-5.4.8-std`: manifest SHA-256 `7ac4705c22f0d739a62b0eee561f55c01b1b5b6bd9788dac16379c87ff75e0d4`;
    `x64_dll` `CvGameCore_Expansion2_x64.dll` `29f58e17...`; purity `f78cd16f...` (137 methods, 29 Lua, 0 dropped);
    `x86_dlls` the tag's `262aee88...`.
  - `F:/c5-64bit-work/2600/w2606/takes/Release-5.4.8-m43`: manifest SHA-256 `c27b7598c5dbcbd7f163d1adb9d25c52167e1b16a318c93ea09f2254c996e5d4`;
    `x64_dll` `CvGameCore_Expansion2_x64.dll` `cf981126...`; purity `ced4e32f...` (137, 29, 0 dropped); `x86_dlls` the
    tag's (3b) DLL `01451bd7...`; `major_civs` 43.
  The purity file differs from the first playable build's (`6a0d7b6b...`, 0324): the audited lists on main have grown
  since (166 rows now; 0439, 4460) [C: the counts]. Each pack holds `CvGameCore_Expansion2_x64.dll` and no
  `CvGameCore_Expansion2.dll`.

### 15.5 Tests [L, 2026-11-17 02:18-02:5x EST, branch task-2606-x64-name, build2 of 3aea9e66d]

- `proxy/tools/test_proxy_rt.py --build build2`: 107/107 (126 s); its unit part 115/115 with the new `x64 name (2606)`
  (both names, a folder of the new name not taken, the manifest name winning, server.cfg naming each) and `user logs`
  checks (mods form, modpack form with and without config.ini, `MyAssets\DLC`, `Assets\DLCs`, `MODSX`, development
  layouts).
- `proxy/tools/test_purity.py`: unit `purity_unit` 66/66, also under MSVC /fsanitize=address (the three new `beside
  (2606)` checks: `_x64` wins, another `_x64` refused with no fall back to the old name, `_x64` alone). Its seven
  `derive` checks fail on a count the test hard-codes (114 methods / 143 rows) while main's audited lists have 137 / 166
  rows since 0439 and 4460: not 2606's, reported to lead-2600 (#3514).
- `proxy/tools/test_proxy_pack.py --build build2`: 70/70 (32 s); new: the pack holds `_x64` and no old name; **the
  chain check**: a pack made by `pack.py` from the build, laid as the installer lays it, booted by the real proxy and
  server through `loader.exe` on a hidden desktop: server.cfg's `dll=` is `VP64\CvGameCore_Expansion2_x64.dll`; and the
  same in the modpack form (`<tmp>\game\Assets\DLC\VP_MODPACK\Mods\(1) Community Patch\`, config.ini named by
  VPPROXY_TEST_CONFIG_INI): the 64-bit boot, the run folder in `<config.ini's folder>\Logs\VP64\run`, nothing under the
  game's DLC folder.
- `tools/release/tests/test_pack_x64_name.py` (new, 6), `test_hi_journey.py` Installed (10, two new), shell_config and
  major (byte-for-byte comparison with the merge base's pack.py allowing only the rename): 34 passed with the new file.
- `tools/instances/tests/test_provision.py`: 119 passed (116 s), with `test_choose_x64_name` and
  `test_set_proxy_x64_name` (auto in the mods form keeps the old name; `--x64-name new`; a pack as `--bin` laid under
  the manifest's name; an older proxy with a 2606 pack refused before anything is written; a pre-2606 pack; round trips
  restore everything).
- `tools/installer/tests` + `tools/harness/tests/test_installer.py`: 57 passed, 1 failed on the payload list's old name
  (`VP64/CvGameCore_Expansion2.dll`), fixed, the rerun passed.
- `tools/harness/tests/test_safety_static.py`: 55 passed.
- `tools/release/tests` (through `quietlock.py run`): 369 passed in 2003 s (02:29-03:03).
- The test installer built from the two takes (`build_installer.py --work <std> --work43 <m43> --test-build`):
  `F:/c5-64bit-work/2600/w2606/inst/VP64-Patch-x64-04b1211b-p3aea9e66-for-VP5.4.8-TEST.exe`, 15,092,282 B, SHA-256
  `5c5bce272f5dec878b3277a49186d745a96acb260da0d67969ca6310f0ff50cf`; both payloads' `VP64\` hold
  `CvGameCore_Expansion2_x64.dll` and no old name (the installer's pack check read the new manifests). Not verified here:
  a live game on the renamed layout in either form (2604's reruns).

## 16. The options page, taken from the code (one-off 9081, 2026-11-21)

The owner ordered (2026-11-21, one-off 9081, directed in person): the installer gets a mod-manager-style options page, a tree
of checkboxes and radio buttons grouped by the sections of `VP64Options.ini`, and the installer must take its option
list from the real code, never from a hand-kept list. The owner chose the route: the shipped `server.exe` is run at installer
build time to write the options file with the same code the proxy uses. The page's look is being designed with the owner
separately (mockups); what is built here is a plain first cut whose layout lives in one Pascal procedure.

### 16.1 server.exe's two verbs [C code; L 2026-11-21 23:33 EST]

`server.exe --write-options <ini> --write-options-schema <tsv>` (either alone or both;
`server/src/srv_write_options.h`/`.cpp`, called first thing in `main()` of `server/src/srv_main.cpp`, before the window
guard, the log and any DLL load). `--write-options` writes exactly `Vp64Opt::DefaultFileText` (CRLF, ASCII: the text
the proxy creates a missing file with). `--write-options-schema` writes one row per option with a non-empty key, in
table order, UTF-8, LF, no header: `id, section, key, default, min, max, category (0 none, 1 switch, 2 bugfix,
3 visual), needsKey or -, title, help`, title and help with a backslash as `\\`, a line break as `\n`, CR as `\r`, tab
as `\t`. The `title` column (added the same evening on the owner's word, 2026-11-21 about 23:55 EST): `Vp64Opt::Def::title`,
the last member of `Def`, a short title per option (1-45 characters, no trailing period; the owner's wording, kept only in
the table so that a change is one edit; `options/tests/test_options.cpp` `TestTitles`); `DefaultFileText` does not
change (11,108 B before and after).
Exit 0 written, 1 a file not written (one stderr line; a half-written file deleted), 2 usage. The source file is
self-contained (no `srv_common.h`): `server/build_server.py` compiles every `server/src/*.cpp`, so it is in the server
with no builder change, and the hermetic tests link it with `options/src/vp64_options.cpp` alone into a stand-in
(`tools/installer/tests/standin_server.cpp`). No other builder compiles `srv_main.cpp` [C, grep of every builder,
2026-11-21; the limits test extracts only its "4253 PLAYER LIMITS" block, untouched].

Measured [L, 2026-11-21 23:31-23:33 EST]: `server/build_server.py --src C:/c5-64bit-work/keep/pins-0.1b/src-x64-1b87dd185
--deps C:/c5-64bit-work/keep/pins-0.1b/deps-x64-release --config release --no-proxy --out
C:/c5-64bit-work/9081/impl/server-build`: OK in 69 s, `srv_write_options.cpp` rc=0, `server.exe` SHA-256
`93b7f56da95e7c765081f138d3d3dfa7ec6d0cdf0bdc00e8af5e6fff49738c54`. Both verbs: 58 ms wall, exit 0, only the two files
appear in the working folder; ini 11,108 B SHA-256 `86b3f1e26cee8f4acb7ef72f044ce6da7d8405758445dd64c392182cafa0b0cb`
(byte-equal to the 9081 mock folder's `VP64Options.default.ini`), schema 10,108 B, 26 rows, SHA-256
`fdcc612b11d029c82e9cebaaf3a6e7c0fd55e421d0ae385f682c4eab41588c41`; both byte-equal to the stand-in's. `server.exe`'s
static imports are system DLLs and the VC++ runtime only (lua51, the database, localisation, d3d11, dxgi and
D3DCompiler are delay-loaded) [C, `llvm-readobj --coff-imports` of the d234 take's server.exe], so the verbs run from a
staged folder on any machine with the runtime. (Those numbers are of the build before the title column.)

With the title column [L, 2026-11-21 23:55-23:58 EST]: `build_server.py ... --out C:/c5-64bit-work/9081/impl/server-build2`
(server and proxy, 141 s, both OK: the new `Def` member compiles in the x86 proxy and the x64 server), then
`--no-proxy --out .../server-build3` with the final titles (68 s): `server.exe` SHA-256
`7b2d53c87c52031d09afdde58a8721298021330ef13ec8c9722c9c617b8e89a5`; both verbs 123 ms wall, exit 0; ini unchanged
(11,108 B, `86b3f1e2...`); schema 10,990 B, 26 rows, SHA-256
`7decd07506a9a01e8ada14849566893dc71a2d068cf03533b070f3a9cb3325c9`; both byte-equal to the stand-in's. The options
unit tests (`ipc/build.py --arch both --target test_options`): 821 passed in the x86 and the x64 tree. The other
builders of `vp64_options.cpp` (runbook 2.10, 18) were not linked one by one.

After the owner's wording of 2026-11-22 (in person, through the 9081 session: AiSkipVisualDrain's and GameEventsOneCrossing's
titles; BakedTileCameraRadius' -1 line "prevent gray tiles by caching the whole map at the cost of resource usage
(default)"; AiUpdateTickMs' 0 line "(default, highest performance)") [L, 2026-11-22 00:10-00:11 EST]:
`.../server-build4` (`--no-proxy`, 70 s), `server.exe` SHA-256
`0dab56353fffad5d1fd9038197179048e40e02c893bb411dbabf21e0b1211ea6`; verbs 107 ms, exit 0; ini 11,198 B
`e3e05586e9d3a2ebfbb193d041a2216637f7cd538f7b54f241b9dbef762e22dd` (the default file changes with the help, as it
must); schema 11,083 B `c56a4a87550ae6b959557f85759eab71da93c4faed0ecbbfed948fe0db978b9a`; both byte-equal to the
stand-in's; options unit tests 821 passed in both trees (one check pinned the old "(default)" and now pins the new
words). These are the current numbers.

A server.exe older than 9081 has no such verb: the d234 take's (`C:/c5-64bit-work/d234/run/pack/vp64pack`) cannot feed
the page; `build_installer.py` refuses it (16.3).

### 16.2 The checks and the tree (`tools/installer/options_schema.py`) [C]

- **The default file's option lines.** A block is the lines between blank lines; its option line is its LAST line and
  counts only as `; <Key> = <whole number>` with nothing after it. The trap: ServerPath's help wraps so that one help
  line in `[Renderer]` reads exactly `; ServerRenderer = 1).` (found by the 9081 session). Section headers repeat
  (`[Renderer]` three times, `[Performance]` twice): sections are grouped by name in the order of first appearance
  (`Renderer, Performance, Proxy, Extras`).
- The blocks must name exactly the schema's keys, in the schema's sections, with its defaults and its help verbatim.
- Every schema row has a title of 1-45 characters without a trailing period, tab, line break or `|`; else refused. The
  page shows `<title>   (<key>)` as the line's label and the title above the help in the description.
- An option from 0 to 1 is a checkbox. Every other option's help must list value lines `  <n> = ...` or
  `  <a> to <b> = ...` (continuation lines indented further; also the one-line form `  0 = off (default). 1 = on ...`)
  covering min..max exactly once; each becomes a radio button whose caption is the value and its first clause (up to
  `: ` or `. `). Today: BakedTileCameraRadius (-1; 0 to 128), AiUpdateTickMs (0; 1 to 100; -1), AiSkipVisualDrain
  (0; 1; 2).
- The tree: `[Extras]` switches (category 1) at the top of `[Extras]`; an extra under the switch its help names
  ("needs <Switch> = 1"; all extras of a category must name the same switch and the two categories different ones),
  or under the extra its needsKey names; outside `[Extras]`, an option whose help says "needs <Key> = 1" with <Key> a
  checkbox of the same section sits under it (ServerUnits, ServerArc, ServerPath, ServerFarmFields, ServerCities,
  ServerLandmarks under ServerRenderer; ServerCombat under ServerUnits); AiDrainUnordered ("needs AiSkipVisualDrain
  = 1 or 2", not a checkbox) stays at the top of `[Performance]`. A cycle is refused.
- Starting values: the table's default, overlaid by the staged `VP64/release-options.txt` (i3). `[Renderer]
  ServerRenderer` is owned by `vp64helper on` (install.iss refuses it in a set): shown ticked and greyed for i2 and i3,
  unticked and greyed for thin (thin never runs `on`; the brief said "checked", which would be untrue for thin).
- std and m43 must give byte-equal schemas and default files.

Any failure refuses the build (exit 4, one `build_installer: REFUSED:` line). The only key named in Python is
`ServerRenderer` (as `HELPER_OWNED`); no option list is kept in `tools/installer`.

### 16.3 The build (`tools/installer/build_installer.py`) [C; L hermetic 2026-11-21]

After staging (and the D162 checks), each variant's STAGED `VP64/server.exe` runs with both verbs, working folder
`<out>/options/<variant>/` (where the two files stay for inspection), timeout 60 s, `CREATE_NO_WINDOW`. A server.exe
that cannot start, times out, exits non-zero or leaves a file missing is refused (exit 4) naming one-off 9081.
`payload.iss` gets `procedure P64OptData(Opts, Help, Vals, Items)` (rows: 16.4); `build-record.json` gets
`options_page`: each variant's server.exe SHA-256, the schema's and the default file's SHA-256, the option set used and
the tree as text lines.

### 16.4 The page (`tools/installer/patch64.iss`, "the options page") [C; L hermetic self-test 2026-11-21]

After the game-folder page, before the checks, skipped on Remove. `OptionsPageCreate` holds the whole layout (list,
number box, description); the rest is logic. Data rows from `P64OptData`: `Opts` 'section|key|default|min|max|kind
(B/R)|start|locked|parent|title', `Help`, `Vals` 'option|lo|hi|caption', `Items` 'S|section' or 'O|depth|option'.

**Finding [L, ISCC 6.2.2, 2026-11-21 23:40 EST]: `TNewCheckListBox.State[i]` cannot be written from a script** ("Column
5: Read-only property") although the help (`ISetup.chm`, topic_scriptclasses) lists it `read write`. Its `Checked[i]`
write runs the list's own tree logic: a checkbox's state is made from its children's (a parent on with all children
off shows unticked, or grayed with AHasInternalChildren), and unticking a parent unticks every child [I, from the help's
AddCheckBox parameters and Inno's components page; not stepped through]. That fights a mod-manager page, where a parent
is its own switch and a child keeps its tick while greyed. So every option line is a sibling at level 1 under its
section (radio buttons at level 2 under their option's group line), the tree is drawn by indenting captions (6 spaces
per depth), and the page keeps the values itself (`OptValue`) and greys a line whose parent is off (`ItemEnabled`).
A tree with real levels needs another control.

Starting ticks: the starting values of 16.2, then every uncommented `Key = value` line of the player's
`<My Games>\VP64Options.ini` that the proxy would take (a known key, a whole number in range, an inline `;`/`#` comment
cut, the last one wins; ServerRenderer ignored); loaded again when the My Games folder changes. An "a to b" radio's
number goes in a box under the list (checked on Next). The description box shows the selected option's help verbatim.
The ready page lists the choices that differ from the defaults. `WizardSizePercent=120`.

Silent runs: `/P64OPT=Section.Key=V;Section.Key=V` (test parameter; checked against the data, else the run refuses with
exit 1 and a `refused: /P64OPT ...` log line; ignored with a log line in an interactive run). Without it a silent run
has no choices: the behaviour before 9081. Test mode only: `/P64PAGETEST=<file> [/P64PAGECLICKS=Key;Key=V;...]` runs the
page's logic without a window (each click as the list's own toggle plus the page's handler) and writes every line's
state and the choices.

### 16.5 install.iss: the choices [C; L hermetic 2026-11-21]

Globals `P64OptSecs/Keys/Vals/Defs` (empty = no choices). `P64MergeChoices` (before anything changes): the release's set
(i3), each row overridden by the choice of the same key; every other choice added when it differs from the table's
default or when the player's file already sets it uncommented. ServerRenderer, a malformed or repeated choice, or a
UTF-16/binary options file refuse the install. Rows are written by the existing `P64WriteOptions` in every
configuration (before 9081: i3 only). Record: i2/i3 as before ('saved' entries, then 'options'); a thin install with
rows gets a 'saved' entry for `VP64Options.ini` (the rollback) and the 'options' entry (the removal puts the file back
by SHA-256, or deletes it when the installer created it). `install_stub.iss` records the choices as one line
`choices S.K=V(default);...`.

### 16.6 Pre-existing: install.iss took a help line for a commented default line [C; fixed 2026-11-21]

`P64IniKeyLine` counted any comment line that began `Key =` as the commented default line, and `P64IniSet` replaces the
FIRST commented match in the section when there is no uncommented one. In today's default file every key's own line
comes before any help line that looks like it (simulated for all 26 keys on the default file, 2026-11-21), and
ServerRenderer, the one key with such a help line (`; ServerRenderer = 1).` in ServerPath's help), is never in a set,
so no wrong line was written so far [C]. A player's or an older file with such a help line first would have had the
help line replaced. Fixed: a commented line counts only as `; Key = <whole number>` with nothing after it (as
vp64helper's scanner since ticket 4931). Test `InstallOptionsChoices.test_player_file_commented_default_line_not_a_help_line`
fails against install.iss without the fix (negative control through `P64TEST_INSTALL_ISS`, 2026-11-21) and passes
with it.

### 16.7 Tests [L hermetic, 2026-11-21, branch claude/oneoff-9081-installer-customizations-a02082]

- `python -I -X utf8 -m unittest discover -s tools/installer/tests -p test_options_schema.py -v`: the real verb outputs
  from the stand-in; the tree; ServerRenderer per configuration; the Pascal rows; the one-line value form; refusals
  (default, key, help, malformed rows, unknown escape, coverage gaps and overlaps, option-set rows, switch names, needs
  cycle; a server without the verb; std/m43 mismatch).
- `tools/installer/tests/test_install_removal.py`, class `InstallOptionsChoices`: thin file created and deleted on
  removal, choices at their defaults write nothing, the player's file (help-line trap, uncommented line), ServerRenderer
  refused, UTF-16 refused, a fault at every step rolls back, an i3 choice over the set, i2.
- `tools/harness/tests/test_installer.py` (the synthetic packs now carry the stand-in server.exe): the record and
  `payload.iss` data, the page self-test, silent `/P64OPT` reaching the install, bad `/P64OPT` refused, a server
  without the verbs refused.
Final runs [L, 2026-11-22 00:12-00:21 EST, through `quietlock.py run`, on the branch's last code]:
`PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -m pytest -q -p no:cacheprovider tools/installer/tests`: 95 passed in
426 s (was 36 in the runbook's 0627 row; this folder now holds test_options_schema.py's 22 and the include tests'
`InstallOptionsChoices` 8); `python -I -X utf8 -m unittest discover -s tools/harness/tests -p test_installer.py -v`: 56
tests OK in 117 s (51 before 9081's five); options unit tests 821 passed in each tree;
`tools/harness/tests/test_safety_static.py` and `test_runbook_paths.py`: 60 passed.

### 16.8 Not done, not verified

- The page has not been seen on a screen (hermetic self-test only); its look is being designed by the owner with the 9081
  session.
- No real installer was built: the d234 take's server.exe has no verb, and `build_installer.py` takes server.exe only
  from a take's pack (no code path for another one was added). The pipeline is proven by the hermetic build tests with
  the stand-in and by the real server.exe's byte-equal outputs (16.1).
- `docs/OPTIONS.md` said "the installer never writes an extra's own line" (Extras design, D170): the page lets the
  player tick an extra, and its line is then written. The owner's order of 2026-11-21 is the newer; the text now says what
  the page does.

### 16.9 [Renderer] UiDrawListGrowth is no longer an option (the owner, in person, 9081, 2026-11-22) [C; L builds and tests]

The owner's order (2026-11-22, in person, through the 9081 session [reworded for privacy]: the option is to be removed): the growth of the EXE's UI
draw buffers (ticket 0487) is always installed; the option goes. Done within the table's own rules: id 3 is a reserved
row (empty key, `Renderer`, no title; `kUiDrawListGrowth` renamed `kReserved3`, the `Options::UiDrawListGrowth()`
accessor removed), so no id renumbers. The proxy (`proxy/src/proxy_ui_bridge_rt.cpp`) calls `ProxyUiDraw::Configure(1)`
where it read the option; `proxy_uidraw.cpp` keeps its own build and byte checks and log lines (they still decide
whether the growth can be installed on the EXE build in use); its log and report no longer say "UiDrawListGrowth = 0
turns this off"; `Configure(0)` stays for the unit test only ("configured 0: off"). A player's file that still says
`UiDrawListGrowth = 0` gets the parser's normal warning "unknown option 'UiDrawListGrowth' (ignored)" and changes
nothing (`options/tests/test_options.cpp` `TestUiDrawListGrowth`, rewritten). `docs/OPTIONS.md` lost the section and
says in the format rules that the buffers are always enlarged; `docs/BETA-TESTERS.md` lost the table row. The options
page lists 25 options now.

Measured [L, 2026-11-22 00:20-00:26 EST]: `build_server.py ... --out C:/c5-64bit-work/9081/impl/server-build5` (server
and proxy, 112 s, OK); `server.exe` SHA-256 `63c46a2156f163ad516c69dd37399f6ee9ae9ea7bf73a6b0ec4dc624fe9167ee`; the
verbs give an ini of 10,681 B (`b8a6572effb07584835de3e8e59264f3bf55867ab7fbc67451825fc350dcd634`, no
`UiDrawListGrowth`) and a schema of 25 rows, 10,524 B (`9ba9903fec3cc73cea21a64c5e3c9b16551281a1a0e8fad325767fadd71a6722`).
These replace 16.1's numbers as the current ones. Builders linked for this change: `server/build_server.py` (server and
proxy), `proxy/tools/test_proxy_rt.py` (219/219 checks, `uidraw_unit` 274/274), the options tests in both `ipc/build.py`
trees (838 passed each; 10,681 B default text), `proxy/tests/options_boot/test_options_boot.py` (13/13, ASan included),
`server/tests/extras/run_extras_test.py` (OK), `server/tests/hidden_embark/run_hidden_embark_test.py` (PASS), all
2026-11-22 00:27-00:40 EST through `quietlock.py run`. The other builders of `vp64_options.cpp` (runbook 2.10) were not
linked: a grep of the whole tree finds no other use of `UiDrawListGrowth`, `kUiDrawListGrowth` or an aggregate `Def`
initialiser outside `options/` [C, 2026-11-22].

### 16.10 The page from a real take; FixAirBases ticked by default (one-off 9081, 2026-11-22) [C; L builds and tests]

A real installer with the page [L, 2026-11-22]: a take of the branch at `6a46d1d36` (stages survey to pack, standard
variant, no game stage; `--tier validated --carry pins`, the descriptor a copy of D234's `Release-5.4.8-i3-preview.json`)
ran 00:44:52-01:16:04 EST, the build stage 00:46:33-01:07:48 with its one LTO link; `build_installer.py --work <take>/run
--test-build` then gave `VP64-Patch-9081-options-for-VP5.4.8-TEST.exe`, 9,952,830 B, SHA-256
`3d7842f4bf3c9cebb3ab98bb2f7f48d5ba7970bdddef3285c9a5f42d826343a4` (test build: never to GitHub or players). The
command pattern is in the runbook, 1.13. This corrects 16.8's "no real installer was built". The page itself has still
not been checked on a screen by an agent; the owner has the test installer to click through.

FixAirBases default 1 [C]: the MC's D235 (2) (the owner, 2026-11-22; ticket 4985's live smoke at 01:26 passed) set
`[Extras] FixAirBases` to default 1 in `options/src/vp64_options.cpp` (row 26, listed in the options tests'
`kApprovedDefaults`), so the page shows it ticked, greyed while EnableBugfixes is unticked. Tests that had assumed 0
and now carry the row's default: `options/tests/test_options.cpp` (epic 0455's row check: default, the state under
the defaults, the out-of-range fallback), `tools/harness/tests/test_installer.py` (the page self-test: FixAirBases
`checked, disabled` under EnableBugfixes unticked), `server/tests/extras/units/test_units_extras.cpp` and
`test_fix_air_bases.cpp` (the module is on under the defaults; the "nothing on" checks now say `FixAirBases = 0` in the
file).

Merge check on the branch with main `6fb97b4bb` merged in [L, 2026-11-22 04:42-05:10 EST, through `quietlock.py run`]:
`tools/installer/tests` 95 passed; `test_installer.py` 56 OK; `test_hi_install_job.py` and `test_safety_static.py`
74 passed; options tests 838 passed in each `ipc/build.py` tree; `test_units_extras.exe` 13 of 13 cases;
`test_fix_air_bases.exe` 7 of 7; and the 18 builders of `vp64_options.cpp` in the runbook's 2.10 table linked one
after another (script `C:/c5-64bit-work/9081/links/run_links.sh`, results listed in ticket 9081's log).

### 16.11 RoadLayout a visual addition; the road options together on the page (the owner, in person, 2026-11-23) [C; L builds and tests]

The owner's decision (one-off 9081, 2026-11-23, after seeing the real page): [reworded for privacy] the main roads section is to move out of the
bugfix extras into the visual options, grouped with the rest of them. Asked whether the tidy layout (value 1)
should stay a fix, the owner chose to make all of it visual. `[Extras] RoadLayout` (id 18) is now `kCatVisual` with no `valueCategory`:
values 1 and 2 both need `EnableVisualAdditions = 1`, `EnableBugfixes` governs neither. This replaces ticket 4940's
category per value (1 a bugfix, 2 a visual addition, MC #8261); the `valueCategory` mechanism stays in the code with
no row using it (its rule is tested on synthetic rows). Default stays 0, so a default install is unchanged; a file with
`RoadLayout = 1` and visual additions off now gets stock roads. The reserved road bugfixes (ids 19-20, FixRoadBridges and
FixRoadClearance, which need RoadLayout) will need visual additions on too.

Order: `DefaultFileText` writes each [Extras] category by id, except that keys starting with `Road` close their
category together, so the default file and the page (which follows the file) show RoadLayout, RoadJunction, RoadJitter
last among the visual additions. RoadLayout's help names the switch as "(also needs EnableVisualAdditions = 1)", the
form `options_schema.py` reads to place an extra under its switch.

Mock 2 (built from the server.exe with the change): board "Roads" on the options-page canvas artifact.
Measured [L, 2026-11-23 22:22-23:55 EST, through `quietlock.py run`]: options tests 902 passed in each tree;
`test_options_schema.py` 22 OK; the 18 builders of `vp64_options.cpp` linked with their tests (`test_proxy_rt` 219/219,
`options_boot`, `run_extras`, `hidden_embark`, `test_units_extras`); `server/tests/extras/test_roads_scenes.py` 12
passed (830 s); `test_installer.py` 56 OK; `test_hi_install_job.py`, `test_safety_static.py`, `test_runbook_paths.py`
79 passed. Not verified: the page on a screen with this change (only the mock).

### 16.12 An update reset the player's VP64Options.ini; the update now keeps it (ticket 0733, 2026-11-24)

**What happened [L, the MC, 2026-11-24 23:29 EST].** Beta 4 (`0.1b4-std-only`, i3) installed silently over beta 3 on the
owner's game (`/VERYSILENT /SUPPRESSMSGBOXES /NORESTART /ACTION=install /DIR=... /GAMEDIR=...`, no `/P64OPT`, exit 0;
log `C:/c5-64bit-work/d254-backup/install-beta4.log`). Before: `[Extras]` with EnableVisualAdditions, RoadLayout,
GarrisonVisible, FixAirBases, AirInterceptPatrol set, and `[Performance] AiDrainUnordered = 0`, `AiSkipVisualDrain = 0`.
After: no `[Extras]` section, both Performance keys 1. The MC put the file back from its SHA-256 backup.

**The cause [C: install.iss and that log].** An update is the earlier install's removal by its record, then a new
install (4.6). The removal ran `vp64helper off` (exit 0), which gave back the bytes `on` had found: the file as beta 3's
installer had written it, with the player's choices. Then `P64Revert` (mode 1) met the record's `options` entry (ticket
0574: H1 = the file before beta 3's install, H2 = after beta 3's write): the file hashed to H2, so it was "unchanged
since the install" and was put back to H1, the file as it was before beta 3 (log: `restored ...VP64Options.ini from its
backup (9497f85b...)`). The new install then wrote beta 4's option set over that old file: `AiDrainUnordered = 1`,
`AiSkipVisualDrain = 1` among its rows (log: `options: [Performance] AiDrainUnordered = 1 in ...`). The run was silent
without `/P64OPT`, so there were no choices (16.4: such a run has none). The options page code had loaded the player's
values (log lines `options page: EnableVisualAdditions = 1 from ...`), but a silent run does not use them. Two
consequences of the same design that had not been met yet:
- an interactive update kept the page's values for the keys the page lists (the page preloads them from the file before
  the removal, 16.4). It lost only what the first install wrote for keys the page's choices do not cover, because the
  removal put back the file before the FIRST install [C: code; L: hermetic, ticket 0735, 2026-11-25]. With the file as
  the first install left it, the page's choices cover every key that install changed, so main's put-back plus the
  page's values gives the same bytes as the fix (`test_page_update_over_an_unchanged_file` passes on both). A page that
  lists every option but ServerRenderer covers every key of a release's set, so in practice nothing was lost on this
  path [I]. Anything the player added after the install (other sections, comments, keys the page does not list)
  changes the file's hash and takes the next case's path instead. *Corrected 2026-11-25 (0735); was: "but lost
  everything else the file held since the first install (other sections, the player's comments, keys the page does not
  list)".*
- an update where the player had edited the file after the install (its hash no longer H2) left the file and KEPT the
  backup, so the record stayed and the new install refused with "an install record is already in" [C, code; L:
  hermetic on oldpc, 2026-11-25, rc 10, thin (#13542) and i3 with the page (0735)]. This holds for the page's path too:
  the real helper's `off` keeps an edit made after `on` and gives back only the ServerRenderer line (section 9).

**The fix (`tools/installer/install.iss`) [C; hermetic tests written, not run on the workstation: ticket 0728].**
- `P64Install` sets `P64ForUpdate` when an earlier install is found (a record, live or stale, or a hand install); the
  body is `P64InstallUpdate`, and a `try/finally` clears the flags after it.
- `P64Remove` for an update reverts in mode 3: as mode 1, but the `options` entry is not put back; the file stays as
  `vp64helper off` gives it back (the player's file without the `ServerRenderer` line `on` wrote). The entry's H1 and
  the bytes of its backup are carried in memory (`P64CarryOpt/Sha/Bytes`); a missing or damaged backup carries nothing
  (one log line) and the new install records the file as it finds it.
- `P64InstallCore`: on an update, `P64KeepPlayerValues` drops every row of the release's option set whose key the file
  already sets on an uncommented line to a whole number (`P64OptPlayerValue`: the last such line in the section, an
  inline ` ;`/` #` comment cut, as the proxy reads it); log `options: [S] K: the player's V kept over the release's W
  (update)` or `... = V already in ...`. Rows for keys the file does not set are written as before. Then the choices
  (page or `/P64OPT`) override as before (16.5), so a value the player changes on the page is written.
- The carried entry goes into the new record: its backup written again (`P64BackupBytes`, recorded as a `backup` step)
  and the new `options` entry's H1 = the file before the FIRST install, also when the update writes no row (a `saved`
  entry is then taken for the rollback, as for thin with choices). So the final removal still gives back the file as it
  was before the patch was first installed, and deletes a file the first install created.

**Keys the release must set** (the only ones an update writes over the player's file): `[Renderer] ServerRenderer`,
by `vp64helper on` (installer-notes 9), never by the option set (install.iss refuses it in a set). No other key is
forced. A release that must change a value for every player (a renamed meaning, a value that became harmful) would need
a marked row in `release-options.txt` that `P64KeepPlayerValues` does not drop: not built.

**The trade-off [I].** The installer cannot tell a value the player set from one an earlier release's set wrote: both
are uncommented lines. So on an update a value the earlier release wrote counts as the player's, and a later release
that changes its set's value for that key does not reach players who updated (a fresh install, or the options page,
does).

**Not changed:** a first install (no earlier install) writes the set over the file's values as before (silent), and
the page preloads the file's values as before (`patch64.iss` `OptLoad`, covered by `test_installer.py`'s page
self-test: `options page: RoadLayout = 1 from`). The removal (Remove the patch) is unchanged (mode 1).

**Tests** (`tools/installer/tests/test_install_removal.py`, class `InstallOptionsUpdate`; the stand-in helper's `on`
replaces the file and keeps the bytes it found in `vp64-options-side.ini`, so the tests read what the installer wrote
there):
- `test_silent_update_keeps_the_players_file`: a player's file with `[Extras]`, `AiDrainUnordered = 0`,
  `AiSkipVisualDrain = 0`, an unknown section with a non-ASCII note and an inline comment; release 1 (i3) installed,
  then release 2 (i3, a set with the two Performance keys at 1 and `ServerCities = 1`) silently without choices: the
  file the update wrote equals release 1's file with only `; ServerCities = 0` turned into `ServerCities = 1`; the
  final removal gives the whole tree back as before release 1.
- `test_page_update_keeps_the_players_file`: the same with the page's choices (every option at the player's value, one
  changed on the page) and, after release 1, the player's own lines added to the file (a note and `Later = 3` in the
  player's section; written into the stand-in's side file, because the real `off` keeps such an edit, section 9): the
  update's file is release 1's file with the edit, with only that key and ServerCities changed, and the final removal
  gives back the tree before release 1. Before the fix the update refused (rc 10, "an install record is already in").
  *Changed 2026-11-25 (0735): without the edit this test passed on install.iss before 0733 as well (#13542, oldpc job
  20261125-000029-379c), so it did not prove the fix; the reason is in the first consequence above.*
- `test_page_update_over_an_unchanged_file` (0735): the earlier form, without the edit. Passes before and after the fix
  by design, and stays as a check of the common case.
- `test_thin_update_keeps_a_file_the_installer_created`: thin, the file created by release 1's choices; release 2
  silent: the file kept byte for byte (before the fix the update's removal deleted it), the final removal deletes it.
- `test_player_edit_after_the_install_kept_on_update`: thin, the player edits the file after the install; the update
  goes through and keeps the edit (before: refused, the record kept).
Run on the workstation: only `ISCC /Q /O<scratch> tools/installer/tests/p64test.iss` (compiles, exit 0, 2026-11-24
before 23:41 EST; no window) and `py_compile` of the test file. NOT run: the tests themselves, which start silent Inno Setup
processes that take the foreground (ticket 0728). On a test machine (oldpc or the laptop, nobody at the desk):
`PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -m pytest -q -p no:cacheprovider tools/installer/tests/test_install_removal.py -k "InstallOptionsUpdate or InstallOptionsChoices or InstallRemoveI2 or test_install_twice or test_install_over_hand"`,
then the whole folder. Negative control: `git show main:tools/installer/install.iss > <scratch>/install-main.iss`, then
`P64TEST_INSTALL_ISS=<scratch>/install-main.iss` with `-k InstallOptionsUpdate`: the four tests must fail (expected
from the code: the first two on the file compare, the thin one on the missing file, the last on the refused update).

**Runs on oldpc [L, hermetic].** 2026-11-25 00:00 EST, job 20261125-000029-379c (the 0733 checker, #13542): the fix
passes; against install.iss before 0733 three of the four fail and `test_page_update_keeps_the_players_file` passes
(the gap 0735 closed). 2026-11-25 01:23 EST, job 20261125-012307-6e69 (0735), drivers compiled on the
workstation console (ISCC 6.2.2, pinned SHA-256 `29856cf8...`; clang for the stand-in helper; no window, no
installer run there):
- against install.iss at 9aa69eb9b (the one before 0733, SHA-256 `e783903b...`, driver `a1a0cfb44ab0`), `-k
  InstallOptionsUpdate`: 5 run, 4 fail. `test_page_update_keeps_the_players_file` FAIL (rc 10, "an install record is
  already in"), `test_silent_update_keeps_the_players_file` FAIL (the file compare: `AiDrainUnordered = 1`),
  `test_thin_update_keeps_a_file_the_installer_created` ERROR (VP64Options.ini missing), and
  `test_player_edit_after_the_install_kept_on_update` FAIL (rc 10). `test_page_update_over_an_unchanged_file` ok, as
  expected;
- against main's install.iss (SHA-256 `c1641098...`, driver `7dc582cf65b5`): the 5 ok, and the whole
  `test_install_removal.py` 50 tests OK in 89 s.

How, on a host without ISCC and clang (P64TEST_PREBUILT and P64TEST_INSTALL_ISS exclude each other, so the old
install.iss goes into the driver at compile time): `git show 9aa69eb9b:tools/installer/install.iss > <P>/src/old.iss`;
through `quietlock.py run`, with `MSYS_NO_PATHCONV=1` and Windows paths, run `ISCC.exe /Q /O<P>/old
"/DP64Include=<P>\src\old.iss" tools/installer/tests/p64test.iss` and the runbook's normal ISCC and clang lines into
`<P>/fix`, with the helper copied into both. Then submit `tb.py --host oldpc submit --file <P>/pre=pre --file
<job>=job` with a job that runs `python -I -X utf8 -m unittest discover -v -s tools/installer/tests -p
test_install_removal.py -k InstallOptionsUpdate` once with `P64TEST_PREBUILT=%TESTBED_BIN%\pre\old` and once with
`...\fix`, with `P64TEST_WORK` under `C:\c5-64bit-work`.

**Seen on a real install (2026-11-25 11:00, the MC, `[L]`):** the beta 4 hotfix 1 installer (`0.1b4h1-std-only`, built from
the beta 4 cut dc259f0b1, which has neither 0733 nor 0735) run as an update over beta 4 in the owner's game failed with
exit 20, exactly as this section describes: the owner's VP64Options.ini had been put back by hash after the beta 4
install, so the removal found it changed since the install, kept it, its backup and the record, and the install then
refused ("an install record is already in ...\VP64\install"). The removal itself had completed: the game was left on
stock Vox Populi with every Vox Populi Lua file and the 32-bit DLL restored. Recovery: the leftover `VP64\install`
folder moved aside (copied and verified by hash first), the installer run again as a fresh install (exit 0), the
owner's VP64Options.ini restored by hash. Any installer built from a cut older than 0733 and 0735 needs the same steps
when it updates an install whose options file was edited.

### 16.13 The finished page cut its text off; the details now scroll (the owner, in person, 2026-11-27) [C; L hermetic test]

**What the owner saw [L, the owner's screenshot, 2026-11-27].** After an install, the finished page showed "The patch is
installed (...)" and then "How to tell it runs: while a game is set up or running, Task Manager lists", and nothing more.
It read like a typo, but the sentence goes on ("... lists server.exe, and the game window's title does not end with "VP64
64-bit patch OFF"") and four paragraphs follow (the off switch, where reports go and the report link, Vox Populi's
own crash fixes, the install record). **Why [C]:** `patch64.iss` put every paragraph into `WizardForm.FinishedLabel`,
whose height Inno Setup sets for its own short default text; setting `Caption` later does not grow it, so the label
showed its first lines and clipped the rest (WizardStyle modern, WizardSizePercent 120).

**The fix [C].** `FinishedFill` (called from `CurPageChanged(wpFinished)`): the label holds only the first sentence
(installed / removed / "Nothing is left half installed. What went wrong:") and is grown to it with
`WizardForm.AdjustLabelHeight`; the rest goes into `FinishedMemo`, a read-only, word-wrapped `TNewMemo` with a
vertical scroll bar (as the options page's `OptDesc`), from 12 px (scaled) below the label down to 12 px above the
page's foot, hidden when there is nothing more (the removal). The texts are unchanged; a failure's text now comes
after its lead sentence instead of before "Nothing is left half installed.".

**Test [L hermetic, 2026-11-27].** Test mode `/P64FINISHTEST=<file>` writes the page as `FinishedFill` lays it out
(page, label and memo geometry, the memo's lines) at `ssPostInstall`, without a window;
`tools/harness/tests/test_installer.py` `test_finished_page_shows_every_paragraph` checks the box is shown, below the
label, inside the page and holds every paragraph. **Not verified:** the page has not been seen on a screen with the
fix (the test reads the layout of a hidden wizard).

## 17. Vox Populi 5.5 (ticket 0767, D259, 2026-11-25)

Written by impl-0767 (account B), branch `impl-0767`. The installer for beta 5 is for Vox Populi 5.5 only.

### 17.1 What 5.5 changes for the installer [C: the fork clone, `git` reads only, 2026-11-25 14:4x EST]

- **VP's own installer**: `git diff Release-5.4.8 Release-5.5 -- VPSetupData.iss` is one line, `MyAppVersion "5.4.8"` to
  `"5.5.0"`. So section 1 holds for 5.5: the same `[InstallDelete]` (the whole `(1) Community Patch`, `(2)`, `(3a)`,
  `(3b)`, `(4a)`, `(5)` and My Games' `cache`), no version check, the modpack form untouched. The tag is `Release-5.5`
  (upstream `master` b0bce8c2f); the version the installer shows is the tag's, "5.5" (not VP's "5.5.0").
- **The 32-bit DLLs** are at the same paths (`(1) Community Patch/CvGameCore_Expansion2.dll`, the 43-civ one at
  `(3b) 43 Civs Community Patch/`): 22 majors 11,353,088 bytes, 43 majors 11,355,136 bytes (5.4.8: 16,837,632 and
  16,841,728). SHA-256 in `tools/installer/vp_releases.tsv` (regenerated, 17.3); a 5.5 release descriptor
  (`tools/release/releases/Release-5.5.json`, not this ticket's) needs them as `player_dll_sha256` and
  `player_dll_43_sha256`, since the pack's `x86_dlls` (what the installer accepts) come from there.
- **Vox Populi's own Lua fixes** (section 13 2b, ticket 0638): all three fix commits (475bd4997, 14d16fa3d, aa7a29b38;
  PRs 13463, 13467, 13539) are ancestors of `Release-5.5` (`git merge-base --is-ancestor`). `vp_lua_fixes.tsv` has rows
  for 5.4.8's DLLs only, so `build_installer.py vp_fix_rows` returns None for a 5.5 build: no box, no `payload/vpfix`,
  no Vox Populi file changed. Trap: `vp_lua_fixes.py --check` without `--release` now takes the latest tag, 5.5, and
  differs from the committed 5.4.8 table; give `--release Release-5.4.8`.
- **Saves**: Vox Populi 5.5 does not load games saved under 5.4.8 (upstream 0848d52cc, #13643, adds a field to
  `CvPlayer::Serialize` without a version guard; found by 0766) [C per lead-0763 #15167; not measured here].

### 17.2 The version check needs no code change; two texts were added [C: code]

`P64VPVersion` and `P64VPLink` come from the version table's row of the standard pack's first `x86_dlls` hash
(`vp_of`), else from the release name; the refusal of 4.3 is generic. A 5.5 build therefore says, to a 5.4.8 player:
"This patch is for Vox Populi 5.5. Your Vox Populi is 5.4.8. Install Vox Populi 5.5 from
https://github.com/LoneGazebo/Community-Patch-DLL/releases/tag/Release-5.5 and run this installer again." Added by 0767:
- `build_installer.py SAVE_NOTES` {build's VP version: (earlier version, sentence)} becomes `P64VPSaveFrom` /
  `P64VPSaveNote` in `payload.iss`; `patch64.iss` appends the sentence to that refusal only when the installed VP is
  `P64VPSaveFrom`: "Games saved under Vox Populi 5.4.8 do not load under Vox Populi 5.5 (a change in Vox Populi itself,
  not in the patch)." A 5.4.7 refusal has no such sentence (tested).
- D260 (the owner, relayed by lead-0763 #15190): the installer's links name upstream, no fork and no owner handle:
  `AppSupportURL` and the finished page's report link `https://github.com/LoneGazebo/Community-Patch-DLL/issues/new`,
  `AppPublisherURL` and both EXE-build refusals `https://github.com/LoneGazebo/Community-Patch-DLL/releases`,
  `notices.py REPORT_URL` the same issues link.
- D261 (the owner, relayed by lead-0763 #15298): the notice's "Source code:" lines name the public branch that holds
  the patch's `64bit/` folder and the DLL's 64-bit changes, with its commit: the fork's `x64` branch until the upstream
  merge, upstream after it. No address is written in `notices.py` any more (it named the patch's own repository and the
  fork, with the build's tools and DLL pin commits). `build_installer.py --source-commit` (required for a release build,
  refused with exit 4 otherwise), `--source-repo` (default: the release tools' setting `fork_url`, `.git` dropped),
  `--source-branch` (default `x64`), `--source-dll-commit` (default: `--source-commit`); recorded in
  `build-record.json` `source`. A test build without them says "this TEST build names no public source location" and
  lists the build's own commits. What 0759's take must pass: `--source-commit <the x64 branch's export commit>` (and
  `--source-dll-commit` if the DLL is to be named by the branch's first commit), with `fork_url` set as the lock stage
  already needs it. Open for lead-0763 [I]: the x64 branch's DLL commit is the defines-gated subset of the pin
  (0762), so whether it is the exact source of the built DLL is for the licence check of the take.

### 17.3 The update path from beta 4 on 5.4.8 [C: code; L: hermetic, 17.4]

What a beta tester meets (mods form, i3, the fixes box ticked as by default):
1. **The 5.5 installer before Vox Populi is updated** refuses (the kept `_x86` DLL is 5.4.8's), changes nothing, and
   beta 4 stays usable. Its **removal** works on 5.4.8: `RunChecks` checks no VP version for a removal.
2. **Vox Populi 5.5's installer over beta 4** deletes the patch's files with the mod folders, but not the record and
   backups in `My Games\VP64\install` and not the patch's D33 settings in `config.ini` (with `vp64-config-side.ini`
   beside it). A game started now runs plain VP 5.5 with D33 on: the red map of section 8. `vp64helper.exe` is gone with
   the folder, so the player has no off switch.
3. **The 5.5 installer then** finds the record stale (13.5: no added file left, and the DLL's place holds 5.5's DLL, not
   the proxy), runs the NEW payload's helper `off` first (`P64StaleHelperOff`, 12.7), so `config.ini` is the player's
   again, deletes the stale record and its backups (the 5.4.8 DLL's and the 5.4.8 Lua files' backups included; nothing
   of them is put back), and installs as an update (0733: the player's `VP64Options.ini` values kept).
So the docs (`docs/INSTALL.md` 5, `docs/BETA-TESTERS.md` 3) give the order: remove the patch first (with the new
installer), then Vox Populi 5.5, then the patch; and, for a player who already updated Vox Populi: do not start the
game, run the 5.5 installer first. A 5.4.8 modpack left beside a 5.5 in `MODS` is "Vox Populi is installed more than
once" (refused, nothing changed).

### 17.4 Tests

`tools/installer/tests/test_vp55.py` (new; runbook 1.13). It reuses `test_installer.py`'s fixtures but reads Vox
Populi's real 32-bit DLLs and the fix table's Lua files from the fork clone at test time (`git show`, read only; only
the real bytes have the real hashes; nothing of VP goes into the repository or an installer). Synthetic trees under
`C:/c5-64bit-work/0767/`, silent test-mode runs on a hidden desktop, `/P64RUNTIME=ok`; no game, no instance.

- `VersionCheckTests` (stub routines, the committed `vp_releases.tsv`): the build says 5.5, links Release-5.5, has no
  fixes box; 5.5's 22- and 43-civ DLLs install the std and m43 variants; 5.4.8's two are refused with the exact text
  and the save sentence ("5.4.8 (43 civilizations)" for the 43-civ DLL), nothing written; 5.4.7 is refused without
  the save sentence; no VP names 5.5; the table's 5.5 rows equal the clone's DLLs.
- `UpdateFromBeta4Tests` (the real `install.iss`, i3, a 5.4.8 "beta 4" and a 5.5 installer): (1) beta 4 on 5.4.8 ->
  5.5 refused, tree unchanged by SHA-256 -> VP 5.5's installer simulated -> the 5.5 install over the stale record
  (`off` first, the 5.4.8 DLL's backup gone, VP 5.5's Lua files untouched) -> removal gives exactly the tree VP 5.5's
  installer left, with the player's own `config.ini`; (2) the recommended order: the 5.5 installer removes beta 4 on
  5.4.8 (the original tree back by SHA-256, the 16 fixed Lua files back to 5.4.8's), then VP 5.5, then install and
  removal (VP 5.5's tree back); (3) both orders with a `VP64Options.ini` the player edited after beta 4's install: the
  5.5 install succeeds, the edit survives install and removal, no record left; (4) a 5.4.8 modpack beside VP 5.5 in
  MODS is refused, nothing changed.

**Results [L, hermetic, 2026-11-25, branch impl-0767, workstation, each through `quietlock.py run`]:**
`VersionCheckTests` 6/6 in 40 s (15:35); `UpdateFromBeta4Tests` 4/4 in each of three setups: the fixture installers
with the stand-in helper (15:41, 232 s; the edited-file test first failed on the test's own reading of the stand-in's
file and was corrected), the fixture installers with the real helper of beta 4 hotfix 1 (16:04, 224 s), and the
released beta 4 hotfix 1 installer (`0.1b4h1-std-only`, SHA-256 `99a406bd...`, a scratch copy) for the first install
with the 5.5 fixture shipping that real helper (16:1x, 229 s). `vp_releases.py --check` against the clone: up to
date, 365 rows (16:10-16:16). After the D261 notice change (16:28-16:39): `tools/harness/tests/test_installer.py`
61/61 (302 s; its D261 tests among them), `test_vpfix_build.py` 8/8, `test_vp55.py` 10/10 (stand-in helper),
`test_safety_static.py` 55 passed, `test_runbook_paths.py` exit 0.

**A fixture trap found on the way [L, 2026-11-25 15:5x].** `test_installer.Trees` writes `config.ini` with
`write_text('...\r\n...')` in text mode, so on Windows the file has CR CR LF line ends. The stand-in helper does not
read it; the real helper's `on` refuses: "config.ini has no [DisableSystems] section ... (start the game once so that
it writes one)", exit 1, and the install rolls back (exit 20). patch64.iss's own check (`ConfigIniOk`, a substring
search) accepts the same file. Not a player case (the EXE writes CRLF), but any test that ships the real helper must
write `config.ini` as bytes (`test_vp55.py game_case`). The installer's message "its line is in <My Games>\Logs\VP64"
is wrong for `on`: the helper writes its line only to stdout, which the installer's hidden `Exec` drops; it was
reproduced by running the helper by hand on a copy of the fixture's file. **Fixed by ticket 5564 (2026-12-13, section
32):** the installer now captures the helper's line and puts it into the error; a CR CR LF config.ini is refused before
any change. (A player met the bare message: fork #88, section 32; whether through CR CR LF is not known.)

### 17.5 Not verified

- A live run: the real 5.5 installer (from a 5.5 take, 0765) on a real game install updated from beta 4, and a game
  started after it. It rides on 0759's C5 tier (MC-B #15112).
- The modpack form of the update (only the "twice" refusal is tested).
- The save sentence's cause (upstream 0848d52cc) is lead-0763's / 0766's finding, not measured here.

## 18. The grey world: the patch's settings in config.ini while the game loads another DLL (ticket 0872, 2026-11-28)

Written 2026-11-28 by impl-0872 (account B, branch `task-0872-grey-world-detect` from main 756629599). The state is
`known-crash-causes.md` K15 (section 8 here: D125 keeps the memory savers in config.ini and accepts a loud failure). 0860
matched a player's picture of a grey world with only a dark red patch around the settler to it [I, by picture:
`research/05-graphics-composition/video-settings-sweep.md` 1.4]. Nothing of the patch runs in such a session, so the
player cannot tell why. This section lists the routes into that state and what the patch now does to show it.

### 18.1 The routes [C: the scripts named; I where marked]

| Route | What happens to the files | Can the patch see it afterwards? |
|---|---|---|
| **Vox Populi's installer over a mods-form install** (a reinstall, an update, another component) | VP's `[InstallDelete]` removes the whole `MODS\(1) Community Patch` (proxy, helper, `vpproxy.ini`, the kept DLL) and copies its own DLL there (section 1; 11.3). It deletes `My Games\...\cache` but not `config.ini`, `vp64-config-side.ini` or `VP64\install\record.txt`, so config.ini keeps the D33 keys and the record is left stale (13.5; 17.3 for 5.5 over beta 4) | Nothing of the patch is left to run. Our installer's next run sees it: Install runs the new payload's helper `off` first for a stale i2/i3 record (12.7), and since 0872 its checks page says so (18.2). A silent Remove names it in its refusal (18.2). |
| **Vox Populi's installer while the patch is in a modpack** | VP's installer only lays the mods form (section 1): afterwards VP is in `MODS\(1) Community Patch` and in the DLC folder with the proxy. When the player activates the mods (the Mods menu), the game loads the MODS DLL, not the modpack's [I: 0860's finding 4, not run] | The helper in the modpack folder sees the MODS copy (`status`, `report`). Our installer refuses this layout ("installed more than once", 4.3.1) when it runs again. |
| **A second copy in MODS under another folder name**, or **another mod with a DLL of its own** (a Steam Workshop copy, a copy by hand, another total conversion) | The installer's `FindVp` looked only at `MODS\(1) Community Patch` and the DLC folders, so such a DLL was never named | Since 0872 both the installer (checks page, finished page) and the helper (`status`, `report`) list every `CvGameCore_Expansion2.dll` under `MODS` down to two folder levels. |
| **The mods form, a game started without activating the mods** (the base game, another mod set) | Nothing changes on disk; the EXE loads its own Expansion2 DLL for that session (section 8) | No. It is the player's choice at each start; section 8's beta text covers it. |
| **Steam's "Verify integrity of game files"** | Steam restores the files of its own depot in the game folder. It does not touch My Games (config.ini, MODS) and does not remove a modpack's DLC folder, which is not in the depot [I: Steam checks only the depot's files; not run] | Not a K15 route on its own [I]. It could matter only if a later patch wrote into a depot file; none does (the patch writes into the VP folder and My Games only). |
| **The patch's files deleted by hand** | as the first route | as the first route |

### 18.2 What the patch does now [C: code; L: the hermetic tests of 18.4]

**`vp64helper status`** (the helper sits beside the proxy, so it can look) prints, after its switch lines:
- `status: game DLL: <folder>\CvGameCore_Expansion2.dll is the patch's proxy (SHA-256 <16 hex>..., as
  shell_composite.sha256 names it)`, or `is NOT the patch's proxy (...)`, with "it is the kept Vox Populi DLL's bytes"
  when it equals `CvGameCore_Expansion2_x86.dll`. The proxy's hash is the `proxy` line of `shell_composite.sha256`, the
  manifest the proxy itself checks before it loads the compositor (`proxy/src/proxy_shell.cpp`; `proxy/README.md`), so no
  hash list ships in the helper. Without that file (a thin layout, a hand install) the kept DLL's bytes still identify
  Vox Populi's DLL in the proxy's place; any other DLL is "not checked". No DLL in the folder: "none in <folder>".
- `status: game DLL also in MODS: <path>` for every `CvGameCore_Expansion2.dll` under `<folder of config.ini>\MODS`,
  down to two levels (`MODS\<mod>\` and `MODS\<mod>\<folder>\`), the helper's own folder and the pack's x64 folder
  (vpproxy.ini `x64_dir=`, default `VP64`) left out *(2026-11-29, ticket 0903: was the helper's folder alone, which named
  a `VP64\CvGameCore_Expansion2.dll` of a provision-laid layout; diagnostic-report.md section 10)*, links not followed,
  at most 32; "(the bytes of the Vox Populi DLL kept beside the patch)" when it is VP's own DLL. Else `... none`.
- Only while config.ini holds the patch's settings (the switch on or partial), one plain line `status: WARNING: ...`:
  for a DLL that is not the proxy, "Vox Populi was probably installed again over the patch ... every game shows a grey or
  flat red map without terrain. Run the patch's installer again, after Vox Populi ..."; for another DLL in MODS, "When the
  mods that hold it are activated, the game loads that DLL instead of the patch's ...", with "With Vox Populi as a
  modpack, activate nothing in MODS: start games from the main menu, not from the Mods menu, or remove the copy in MODS"
  (helper outside MODS) or "Keep only one Vox Populi in MODS, and activate only that one" (helper in MODS); both end with
  the off switch (`vp64helper.exe off` in that folder). The exit code stays the switch's (0, 3, 4, 5; section 9), so no
  caller changes.
- SHA-256 through `bcrypt.dll` loaded by name, as `SystemLines` loads advapi32: the helper's imports stay kernel32, user32,
  gdi32, shell32 (`test_vp64helper.py` imports check).

**`vp64helper report`** (the double-click of 0861) writes the same lines under `[game DLL]` in `report.txt` and, when
there is a warning, says it first (`report: WARNING: ...`; the double-click's message box shows the same list), so a
player who reports a grey world gets the answer from the report itself. Under `[game DLL]` it also writes
`config.ini last written: <local time>` and `newest run folder of the patch: <name>|none`: the EXE writes config.ini
early in its front end at every start and nowhere else (release-driver W3c.2), and run folders are named by the proxy's
local boot time (`proxy_rt.cpp`), so a reader can see whether the last start made a run folder. No verdict is printed:
in the modpack form the proxy may boot before the EXE's write (not measured), so the order alone proves nothing.
**Before 0872 (the helper of 0.1b5 h1)** the diagnostic report did not name the active game DLL: it held the helper's
path, the newest run folder's `vpproxy.log` first line and the run folders' names, from which a missing run folder for
the reported game is only an indirect sign of K15 (MC 15:5x, fork #14's report) [C: `CmdReport` at main 756629599].

**The installer** (`tools/installer/patch64.iss`):
- Checks page (install): one line per other `CvGameCore_Expansion2.dll` under `MODS` (two levels, CpDir left out,
  `OtherGameDlls`); not a refusal, since a mod of the player's may carry one.
- Checks page (install): when no install is found but `vp64-config-side.ini` is beside config.ini (the side file exists
  exactly while the switch is on, `proxy_cfgini.h`), a line says config.ini still holds an earlier install's settings
  whose files are gone, and that this install puts the patch back with the player's own values still recorded.
- Finished page (i2 and i3, the configurations whose `vp64helper on` writes config.ini): a paragraph "If every game
  shows a grey or flat red map without terrain ..." naming both routes, "Run this installer again after every Vox
  Populi install, and with the modpack form activate nothing in MODS", and `vp64helper.exe status` / `off` in the
  patch's folder; with another DLL found, a `WARNING:` paragraph before it (the form's advice as the helper's).
- Remove with nothing installed (a silent `/ACTION=remove`; the wizard greys Remove out then): the refusal keeps "there
  is nothing to remove" and, with `vp64-config-side.ini` present, adds that config.ini still holds the patch's settings
  and to choose Install, then Remove (Install keeps the player's values recorded whether or not the stale record is
  there: `on` keeps an existing side file, `proxy_cfgini.h`; the removal's `off` puts them back).
- Not done: a hash comparison of the active DLL with the proxy on the finished page. Right after the install it is the
  file the install has just placed and checked by hash (`P64PlaceFile`), so it says nothing; the later comparison is the
  helper's `status`, which the page names.

### 18.3 A check at game start: not possible in that session by approved means, not worth building now

In a K15 session the EXE loads another DLL, and the proxy is the only part of the patch the EXE loads (the compositor
and the server come from it), so nothing of the patch runs. The options considered:
- **A Lua add-in in the modpack's files** that asks whether the proxy is loaded and shows a message. It would run only on
  the modpack route (the DLC is loaded with the mods' DLL; [I], not tried), not after VP's installer removed the mods
  form, not in a base-game start. It means shipping a file into VP's own modpack, which the patch does not do today
  (D225's Lua fixes are VP's own files). Worth it only if such reports keep coming: a decision for the MC.
- **The proxy, at its next load, notices a start without it** (the EXE rewrites config.ini at each start, release-driver
  W3c.2, so a config.ini newer than the proxy's last run folder means a start without the proxy). After the fact, with
  false alarms (mods form: the proxy loads only when the mods are activated, so a start quit at the menu counts), and
  the first route never loads the proxy again.
- **A watcher process or scheduled task** on the player's machine: a system change, not approved. **A code write in the
  EXE**: not in the base product (D228).
So the detection is the helper's `status` and `report` and the installer's pages (18.2), and the player's text (section
8, the finished page).

### 18.4 Tests

[L, 2026-11-28, branch `task-0872-grey-world-detect`, through `quietlock.py run`, commands as in the runbook]:
- `python -I proxy/tools/test_vp64helper.py --scratch C:/c5-64bit-work/0872/th`: 289/289 (16:08-16:09, 38 s), the new
  `gamedll` case among them: 20 checks on a player's layout made by the test (the helper copied beside a stand-in
  proxy, the kept DLL and `shell_composite.sha256`; the switch set by the copied helper's own `on`), with negatives
  (switch off, the proxy in place, no manifest and an unknown DLL, a malformed proxy line, three folder levels down).
- the same with `--asan`: 573/573 (16:09-16:11, 131 s; the canary caught, 278 checks under the MSVC
  `/fsanitize=address` build, no AddressSanitizer report).
- `tools/harness/tests/test_installer.py`: 65 tests OK, none skipped (16:12-16:15, 201 s; the ISCC builds of the thin,
  i2 and i3 fixtures compile the changed `patch64.iss`); new tests
  `test_0872_other_game_dll_in_mods_named`, `test_0872_stale_settings_named_on_install_and_remove`,
  `test_0872_finished_page_warns_of_a_dll_in_mods` and three asserts in `test_finished_page_shows_every_paragraph`.
- `tools/harness/tests/test_safety_static.py`: 55 passed (58 s).
- Not done: a run of the new installer tests against the `patch64.iss` before 0872 (to show they fail without the
  change); the helper's negatives cover its paths.

### 18.5 Not verified

- That the game loads the MODS DLL over the modpack's when the mods are activated (0860's finding 4 is [I]); that a
  modpack's Lua would run in that session (18.3).
- Steam's file check (18.1) was not run.
- No live run of the new helper or installer on a game instance (hermetic tests only).
- Whether the mods are activated is not read (`cache\Civ5ModsDatabase.db` holds the activation, `new-exe-live-mechanism-check.md`;
  reading it needs SQLite in the helper): the warning names the risk, not a fact.

## 18. Report links back to the fork (ticket 0950, D337, 2026-11-29)

*Corrected 2026-12-08 (ticket 5382, D393/D394): the address below is replaced in every player link by
`https://github.com/VoxPopuliTeam/VP64` (section 24); the route (the patch's own issues) is unchanged.*

D337 reverses D260's issues link: every player-facing bug-report link names `https://github.com/artemigkh/Community-Patch-DLL/issues/new` again. Changed: `proxy/helper/vp64helper.cpp` (popup line), `tools/installer/notices.py REPORT_URL`, `patch64.iss` (`AppSupportURL`, the URL function), `docs/INSTALL.md`, `docs/BETA-TESTERS.md` (wording now "the patch's GitHub, the project's fork of Vox Populi"), `test_vp64helper.py` assertion. `UPSTREAM_REPO` in notices.py stays (credits). Not touched: the VP 5.5 release link (it is upstream's), the stock DLL's own crash popups (they name upstream and are the DLL's text). [C] test_vp64helper 311/311 on 2026-11-29 (builds the helper, the test prints the popup); no installer test names the URL; test_options_schema OK; test_vp55 did not finish in 110 s on the workstation (not run to a result, not URL related).  The D260 text above is superseded for the issues link only.

## 19. Vox Populi in MODS and in one modpack: the choice; a modpack made from patched mods (ticket 0955, fork #16, 2026-11-30)

Written 2026-11-30 from 02:52 EST by impl-0955 (account A, branch `task-0955-modpack-choice`). Fork #16's reporter
(2026-11-30 01:57) keeps Vox Populi in the mods form to make multiplayer modpacks from it; the patch went into
`MODS\(1) Community Patch` (the mods form's DLL slot), a modpack made from unpatched mods ran Vox Populi's own 32-bit
DLL, and the installer refused to install into the pack because it found Vox Populi twice (4.3 as it was).

### 19.1 What a modpack made from mods WITH the patch holds [C]

`CvGame::CopyModDataToMPMP` (the Modpack Maker's copy of each activated mod; Release-5.5 `CvGame.cpp` 14644-14698,
`CopyModFiles` 14831-14907, read with `git show Release-5.5:CvGameCoreDLL_Expansion2/CvGame.cpp` from the fork clone,
2026-11-30) finds the mod folder under the registry's `Shell Folders\Personal` + `My Games\...\MODS` by id and version,
then copies **every file and every sub-folder** of it into `Assets\DLC\VP_MODPACK\Mods\<mod>` with `CopyFileA` (no
filter; only the five UI entry files are also copied into the pack's `UI\`). So a pack made while the patch is in
`MODS\(1) Community Patch` holds the patch's proxy as the pack's `CvGameCore_Expansion2.dll`, the kept
`CvGameCore_Expansion2_x86.dll` (Vox Populi's own DLL), `vpproxy.ini`, `vp64helper.exe`, `shell_composite.*`, the
licence files and the whole `VP64\` folder (server, x64 DLL, manifest), and Vox Populi's Lua files as the installer left
them (with Vox Populi's own Lua fixes when they were put in). Before beta 6 the Maker built nothing with the patch on
(0879, `multiplayer-missing-dlc.md` 8); with 0879's fix it runs in the game folder, so this is the beta 6 case.
- **The copy runs the patch by itself [I]:** the shipped `vpproxy.ini` names only relative paths
  (`fallback_dll=CvGameCore_Expansion2_x86.dll`, `x64_dir=VP64`, `pack=1`; `build_installer.py`), resolved against the
  ini's own folder (issue 2502), so the pack's proxy finds its own `VP64\`. The modpack form's install is the same
  layout (14.12, 14.15 [L]). Not run with a pack the Maker itself copied (19.5).
- **The installer sees it as a patch without a record:** `P64KeptDll` is true for any folder with the kept DLL and
  `vpproxy.ini` (13.5), so the copy counts as a hand install: Vox Populi is identified by the kept DLL's SHA-256 (4.3.2),
  the action page offers Update and Remove, an install INTO it removes the copy as a hand install (`P64RemoveHand`) and
  installs the release with a record, and a removal of it gives Vox Populi's own DLL back. So the route is **supported,
  not refused**. What a hand removal leaves: Vox Populi's Lua files as copied (with Vox Populi's own fixes in, when the
  mods had them: those are Vox Populi's upstream fixes, 0638) and any sub-folder under `VP64\` (named in the log).
- **Each player installs the patch into their own copy of the pack**: config.ini's settings are written only by
  `vp64helper on` on that player's machine; a pack shared with the patch's copy in it does not carry them.

### 19.2 The choice (tools/installer/patch64.iss) [C: code; L: hermetic tests 19.4]

- **When:** install only, and only when `FindVp` finds exactly two Vox Populi DLLs, one in `MODS\(1) Community Patch`
  and one in a modpack (`TwoForms`). Two modpacks, with or without the mods, stay refused ("Keep one", plus "The
  installer offers a choice only between the mods and one modpack" when there are three). Found once: as before; a
  `/VPFORM` that names the other form is refused (exit 7, "/VPFORM=modpack was given, but Vox Populi was found only in
  the mods form (...)").
- **The page "Which Vox Populi"** (after the game folder, before the options; skipped otherwise): "Into the modpack
  <DLC folder name> (recommended for multiplayer)" or "Into the mods in MODS (games started from the Mods menu)", both
  folders below, and a line when the modpack holds a copy of the patch or the patch is in the mods now. First choice
  (once per pair of folders, so Back and Next keep the player's): `/VPFORM`, else the place of the recorded install,
  else the place of a copy of the patch (the mods only when the pack has none), else the modpack. Logged as
  `which Vox Populi: page shown; ...` (Inno walks the pages in a silent run too [L]).
- **Silent:** `/VPFORM=modpack|mods` (any case). Without it, both found: refused (exit 7) "Vox Populi is installed more
  than once: <both> The patch goes into one of them: choose the modpack (recommended for multiplayer) or the mods on
  the page "Which Vox Populi", or in a silent run with /VPFORM=modpack or /VPFORM=mods." Another value: refused at start
  (exit 1, "/VPFORM= takes modpack or mods.").
- **One install at a time** (one record per My Games folder, 13.2): when the record names the other place, the checks
  say "The patch <release> installed in <folder> is removed from there first", the ready page lists it under "Removed
  first", and `P64Install`'s update path does it (removal by record, `vp64helper off`), then the new place gets the
  install (`on`). install.iss needed no change.
- **Checks page lines:** the two folders and the choice (`/VPFORM=...` or "chosen on the page"); a copy of the patch in
  the other place (kept, named, "run this installer again and choose the <form>"); a copy where the patch goes
  ("replaces it ... and records it"); the modpack left with Vox Populi's own 32-bit DLL ("a game with that modpack (a
  multiplayer game) runs without the patch").
- **K15 texts (i2, i3; finished page WARNING):** the mods chosen and the modpack keeps Vox Populi's DLL: a game with
  that modpack loads it while config.ini holds the patch's settings (grey or flat red map); "For multiplayer, run this
  installer again and choose the modpack; or run vp64helper.exe off ... before a game with the modpack, and
  vp64helper.exe on after it". The modpack chosen with Vox Populi still in MODS (0872's "another game DLL in MODS"
  warning) gains: to make a new modpack from the mods, `vp64helper.exe off` in the pack's folder first (so the map is
  drawn while it is made), make it, then run the installer again and choose the modpack, because the Modpack Maker
  replaces `Assets\DLC\VP_MODPACK` and the patch with it (`DeleteMPMP` deletes the folder [C, `CvGame.cpp` 14535]). The
  record left behind is then stale and the next install handles it (12.7, 13.5).
- **Remove:** every other copy of the patch beside a Vox Populi DLL is named ("Another copy of the patch is in ...
  this removal leaves it; run this installer again and choose Remove to remove it too"); one removal takes one copy.

### 19.3 The multiplayer player's steps (the docs' text)

Keep Vox Populi in MODS to make modpacks; make the modpack (Modpack Maker, Ctrl+Shift+M) with the patch switched off
or not installed; run the installer and choose the modpack; start multiplayer games from the main menu (Multiplayer),
not from the Mods menu. After a new modpack: run the installer again and choose the modpack. Every player of the game
installs the patch into their own copy of the same modpack. (`docs/INSTALL.md`, `docs/BETA-TESTERS.md`.)

### 19.4 Tests [L, 2026-11-30, branch `task-0955-modpack-choice`, through `quietlock.py run`]

`python -I perf/quietlock/quietlock.py run --who <t> --what "installer tests" -- python -I -X utf8 tools/installer/tests/test_both_forms.py -v`
(about 90 s; scratch under `C:/c5-64bit-work/2600/w2602/`, removed at the end; `C5_KEEP_SCRATCH=1` keeps it):
- `ChoiceStubTests` (install_stub.iss, thin and i2 fixture builds; 11 tests, 33 s, 03:03 EST): the refusal without the
  switch naming both folders and the switch (no file changed); `/VPFORM=modpack` and `=MODS` reach the install with
  the chosen folder; a bad value refused at start (exit 1); a value naming a form not found refused both ways; two
  modpacks refused with and without the mods; Vox Populi found once unchanged and the page never shown (the negative
  control of the page); the page filled in a silent run (`chosen [1]` for `/VPFORM=mods`, the pack's name, both
  folders); Remove names the other copy; the i2 finished page's two warnings.
- `BothFormsRealTests` (install.iss with 2603's stand-in helper; 5 tests, 42 s, 03:04 EST): each choice installs and
  the removal gives every file of My Games and the game folder back by SHA-256 (thin); the choice switched from the
  mods to the modpack moves the install (helper `on`, `off`, `on`; removal `off`; every file back by hash); a modpack
  made by copying the patched mod folder as `CopyModFiles` does, the modpack chosen: the mods' install removed by its
  record, the copy replaced and recorded, the removal leaves Vox Populi's own files in both places and config.ini
  byte for byte; the same pack, the mods chosen: the copy named and left byte for byte, the removal names it, a second
  removal takes it as a hand install (no `off`: no side files then); the refusal without the switch changes no file
  and runs no helper.
- **Negative control** (03:08-03:10): the same file against main's `patch64.iss` (baf2dd444): 15 of the 16 tests fail;
  the one that passes is the found-once control, which must.
- `tools/harness/tests/test_installer.py` whole (03:10-03:15, 282 s): 67 run, 64 pass; its `test_both_forms_refused`
  passes (the refusal without the switch still says "Vox Populi is installed more than once" and names both). The 3
  failures are not this change's: `test_payload_option_set_and_compositor`, `test_support_link_is_the_fork` and
  `test_d261_a_release_names_its_public_source` assert the support link `https://github.com/LoneGazebo/...` that
  0950 (D337) changed back to the fork (section 18, second); `test_installer.py` was not updated with it [C, the
  assertion texts]. `tools/installer/tests/test_no_foreground.py`: OK (the new file starts installers only through
  the hidden-desktop `run_setup`).

### 19.5 Live: Vox Populi in MODS and in a modpack, the patch into the modpack, a LAN host, the removal [L, 2026-11-30 03:15-03:24 EST]

Workstation, test instance **c5h-new-mpk** (C:, profile `modpack548`, EXE build 26577625; the 5.5 modpack
instances were claimed by 0809 and 0961), claimed by impl-0955 for 0955, hidden (civ_bg guard; start-up watch ok).
Driver `server/evidence/0955/drv_0955.sh`, outputs in `C:/c5-64bit-work/0955/run/inst-c5h-new-mpk/`.
- **The installer:** a TEST build of this branch's `patch64.iss` and `install.iss` over the payload of
  `TEST-9087-vp548-not-for-release` (0.1b5-std-only, VP 5.4.8, i3; repo b72048d6e, x64 DLL pin e11d5b9ef), made by
  `server/evidence/0955/make_test_installer.sh` (the payload, its `payload.iss` and notice copied into
  `C:/c5-64bit-work/0955/inst/`, `P64TestBuild 1`, the output name `VP64-Patch-0955-TEST-NOT-FOR-RELEASE`, and the eight
  `P64VpFix*` text defines that a pre-0917 include lacks added empty, as build_installer.py writes them for a build
  without fixes), SHA-256 `39a5cbe5...df112`. For test instances only.
- **prep:** the modpack's DLL set to Vox Populi 5.4.8's release DLL `262aee88...` (`provision.py set-dll`; the instance's
  own was the -ia build `ff0f6e86...`), and the modpack's own `Mods\(1)`, `(2)`, `(3a)` copied into the instance's
  `MODS` (what a player who made the pack from the mods has). Tree lists of My Games (2,389 files) and of
  `Assets\DLC\VP_MODPACK` (2,724 files).
- **refuse** (03:15): the installer without `/VPFORM`: exit 7, "Vox Populi is installed more than once: ... choose the
  modpack (recommended for multiplayer) or the mods on the page "Which Vox Populi", or in a silent run with
  /VPFORM=modpack or /VPFORM=mods."; both trees IDENTICAL by SHA-256 afterwards.
- **install** (03:16): `/VPFORM=modpack`: exit 0; checks "Vox Populi is in the mods (...) and in the modpack VP_MODPACK
  (...): the patch goes into the modpack (/VPFORM=modpack); the other Vox Populi stays as it is", 0872's "Another game
  DLL is in MODS: ...\MODS\(1) Community Patch\CvGameCore_Expansion2.dll", Vox Populi 5.4.8 standard variant by the
  modpack's DLL; the proxy (`6ff5a216...`) in the modpack, the kept DLL `262aee88...` beside it, the mods' DLL
  `262aee88...` untouched and no kept DLL in the mods; `vp64helper on` exit 0.
- **A LAN multiplayer host** (03:16-03:22): the game to the main menu, MULTIPLAYER, STANDARD, LOCAL NETWORK, Host Game
  twice (0864's clicks): the staging room opened, and the patch ran from the modpack: `server.log` of run
  `20261130-031742-2124-1` names its image `...\VP_MODPACK\Mods\(1) Community Patch\VP64\server.exe`, parent pid 2124
  (the game). The host's Ready showed fork #10's "Ready is unavailable because another player is using a DLC that is not
  installed on your computer" (`FIFileSystem::Exist` answered by the generated stub at 189 s): this test payload
  predates 0864's fix (`multiplayer-missing-dlc.md` 6), so the game was not launched from the staging room.
  Pictures (DIAGNOSTIC, Visual Checks, issue 0955): `m1-menu`, `h1-staging`, `h2-ready`, `h3-ready-tip`.
- **remove** (03:23): exit 0, "The patch 0.1b5-std-only ... is installed in ...\VP_MODPACK\Mods\(1) Community Patch: it
  will be removed"; the modpack IDENTICAL to prep's list by SHA-256 (2,724 files), My Games different only under
  `cache\` and `Logs\` (the run's outputs; config.ini, VP64Options.ini and every other file identical).
- **unprep:** the MODS copies checked equal to the modpack's files by SHA-256, then removed (MODS empty as before);
  `set-dll --previous` (`ff0f6e86...` back); `provision.py verify c5h-new-mpk --quick` ok, no error, no warning; no box;
  claim released 03:24.

**Not verified:**
- A multiplayer game played past the staging room with the patch in the modpack: blocked in this run by fork #10's Ready
  bug of the older payload. The release gate's modpack-form stage plays a turn with the patch in the pack on every
  intermediate tier (validation-tiers-m2.md section 6), and 0915 played an INTERNET game on 0.1b5h2 [L], both
  without Vox Populi in MODS; the patch's files and calls do not depend on what MODS holds when the mods are not
  activated [I].
- The Modpack Maker's own copy of patched mods (19.1 is from the source; the tests copy the folder as `CopyModFiles`
  does). On a test instance it would read the real user's Documents through the registry (14.1), so it was not run.
- That a pack carrying the patch's copy runs the patch (19.1 [I]); the interactive page "Which Vox Populi" on screen
  (its captions are logged in a silent run [L], its layout was not seen); the K15 texts on a live grey world.
- VP 5.5: the live run was on VP 5.4.8's modpack and the 0.1b5-std-only payload; the choice is the same code for both.

## 20. The warning for an outdated VPUI folder (ticket 5096, fork #26 / #27, 2026-12-01)

Written 2026-12-01 from 15:47 EST by impl-5096 (account B, branch `task-5096-vpui-check`). The cause is
`fork26-worker-planner-crash.md`: VP 5.5's Worker Planner highlights plots with styles that only VP 5.5's
`Assets\DLC\VPUI\Core\Highlights.xml` defines; with an older VP's copy (or none) the EXE builds the missing style records
from uninitialised stack and the game crashes, patch on or off (K43). VP's own installer always lays VPUI 5.5; a player
who updated only the mod folders or a modpack keeps the old file. The installer now says so before it installs. It never
writes the VPUI folder and never touches the EXE's style map.

### 20.1 What the installer checks [C]

- **Reference per VP release:** `tools/installer/vpui_styles.tsv`, one row per release: the number of highlight styles
  its `Highlights.xml` defines, a style name only that release's file has (empty: none), and where a player meets the
  crash (empty: no sentence). Rows on 2026-12-01: **5.4.8 = 43** (no marker), **5.5 = 60**, marker `WorkerPlanSelected`,
  place "for example when you open the Worker Planner". Counts only, no file of Vox Populi. Checked against the clone:
  `python -I tools/installer/vpui_check.py --fork <clone> --check` (reads `Release-<v>:VPUI/Core/Highlights.xml` of
  every row with `git show`; the clone from `--fork`, else `C5_VP_CLONE`; corrected 2026-12-17, ticket 5691: there is no
  default clone any more, without either it refuses with one `REFUSED:` line, exit 2; it was `build_installer.py
  --vp-clone`'s default, a clone in the user's own GitHub folder, until 5625 and 5691) prints `Release-5.4.8: 43 ... ok`,
  `Release-5.5: 60 ... ok` [C, 2026-12-01]. The tag's blobs are LF (5.4.8 `a284e655...`, 4,214 B; 5.5 `c2dbd07e...`,
  5,807 B); VP's installer lays CRLF: the 5.4.8 blob with CRLF line ends has SHA-256 `8d6854d8bea3...`, the hash
  5092 read from an installed 5.4.8 instance [C], and the installed 5.5 file on c5h-55-mpk is `d4faaa5934ee...`. So a
  content hash depends on line ends; the count does not, which is why the check counts.
- **The count rule** (the same in `vpui_check.count_styles` and `patch64.iss` `VpuiStyleCount`, held by the tests):
  XML comments `<!-- ... -->` removed, then every `<style` (any case) followed by a space, tab, CR or LF. Both real files
  carry comments (5.5: `<!-- EUI styles -->`, `<!-- Worker planner, ... -->`) without a style inside; a commented-out
  style in a synthetic file is not counted. The marker is `name="<marker>"` outside comments, case as written.
- **The build** (`build_installer.py`) takes the row of the build's VP version (from the version table, as the
  installer's name) into `payload.iss`: `P64VpuiStyles` (0 = no row: not checked), `P64VpuiMarker`, `P64VpuiWhere`;
  the build record's `vpui_check` holds the row and the table's path (None without a row). No row: one
  `build_installer: LOUD: ... has no row for Vox Populi <v>` line; the installer then reports "not checked". A new VP
  release needs its row (`vpui_check.py --file <its Highlights.xml>` prints a count; then `--check`).
  `--vpui-table FILE` replaces the table in test builds only (refused without `--test-build`, exit 4).
- **The check** (`patch64.iss` `VpuiCheck`, in `RunChecks` right after the variant fits; install only, never on
  Remove): `<game folder>\Assets\DLC\VPUI\Core\Highlights.xml` for both forms (VP's installer lays VPUI into the game's
  `Assets\DLC` for the mods and the modpack form alike). OK when count >= the row's and the marker is there: a checks
  line `Vox Populi's interface files: <file> has N highlight styles (Vox Populi 5.5's has 60).` Else a warning, never a
  refusal: the folder missing, the file missing, unreadable, too few styles, or the marker missing. A newer VPUI (more
  styles) passes.
- **What the player sees:** the checks page lists the `WARNING: ...` line; then the page "Vox Populi's interface
  files" (after the checks, skipped when there is nothing to say and on Remove): the warning and the fix in a box that
  scrolls (a Steam path can be long; a label would cut it off), and above it "Click Next to install the patch anyway, or
  Cancel to stop here: nothing has been changed yet." Cancel is Inno's own (exit 2, nothing installed). The finished
  page repeats the warning and the fix. A silent run logs exactly one line, `checks: WARNING: ... (Silent install:
  installed anyway.)`, and installs (a silent run passes the hidden pages too; the page logs nothing of its own then).
  The text names the folder, the file and its count, VP's own installer as the fix or a copy of VP's VPUI folder over
  the old one, and that the installer does not change that folder; no internal ids.
- **Test switch:** `/P64TEST=1 /P64VPUIPAGETEST=<file>` writes, at PrepareToInstall of a silent run, `skip|0|1` and
  the page's text as `text|<line>` (as `/P64FINISHTEST` does for the finished page).

### 20.2 Tests [L, 2026-12-01]

`tools/installer/tests/test_vpui.py` (13 tests, about 90 s; `python -I perf/quietlock/quietlock.py run --who <t>
--what "installer tests" -- python -I -X utf8 tools/installer/tests/test_vpui.py -v`): three stub installers from
test_installer's synthetic work folders, a VP 5.5 and a VP 5.4.8 one (fixture DLLs a fixture version table names
Release-5.5 / Release-5.4.8) with the committed table, and a 5.5 one with an empty table. Cases: the 5.5 installer over
VP 5.4.8's real `Highlights.xml` (read from the clone at test time) warns in the mods and the modpack form; over 5.5's
it is quiet in both; a missing file (both forms) and a missing folder warn; synthetic files hold the count rule (60
with marker, CRLF, a commented-out style and `<STYLE\t`: quiet; 59: warns; 61 without the marker: warns); the 5.4.8
installer is quiet over 5.4.8's and 5.5's file and warns without one, with no place sentence; no row: "not checked";
a removal checks nothing. Every case: the install goes on (exit 0, stub record), `Assets\DLC\VPUI` unchanged by
SHA-256, one warning line in the log, the page file, the finished page. The other installer suites on the branch
(2026-12-01 16:01-16:22): test_both_forms 16 OK, test_vp55 11 OK (its VP 5.5 fixture trees have no VPUI: they now get
the warning and still pass), test_vpfix 25 OK, test_install_removal 65 OK, tools/harness/tests/test_installer.py 67
OK, test_safety_static 55 passed. The first four ran while the page was still a label (the box came at 16:12); the
change touches only the interactive page and the self-test, which test_vpui ran again (13 OK, 55 s).

### 20.3 Live on c5h-55-mpk (VP 5.5 modpack + EUI, EXE 26577625), 2026-12-01 16:06-16:14 EST [L]

MC-B GO #26295. A TEST installer from the beta 6 take, about one minute:
`build_installer.py --work C:/c5-64bit-work/0905/std/hot --out <new folder> --release-name 0.1b6-vpui-check-UNTESTED
--test-build` (standard variant only; the final one `128696b5...`, branch commit e09986fab). Driver
`tools/installer/tests/evidence/5096/live.sh` (claim, backup, old, new, restore, release): silent runs on a hidden
desktop by `research/06-tooling-and-workflows/evidence/2600/run_installer.py --procroot` with `/P64VPUIPAGETEST` and
`/P64FINISHTEST`; the game was never started. Three rounds: 16:06-16:09 with the label page (`a65be8e6...`: the silent
log had the warning three times, the checks line and two "page shown" lines, because a silent run passes the hidden
pages too; fixed so that the page logs only when the wizard is shown), the same with that fix (`200da560...`), and
16:13-16:14 with the final box that scrolls (`128696b5...`); the same results in each but the log count.

| Run | Highlights.xml laid | Checks line | Page | Install / removal | Trees after removal |
|---|---|---|---|---|---|
| old | VP 5.4.8's (`8d6854d8...`, the tag's blob with CRLF) | `WARNING: ... VPUI are older than your Vox Populi 5.5: ... has 43 highlight styles, Vox Populi 5.5's has 60, and none named WorkerPlanSelected. ...` (one line) | `skip|0`, the text | exit 0 / exit 0 | My Games IDENTICAL |
| new | VP 5.5's (`d4faaa59...`, the instance's own) | `... has 60 highlight styles (Vox Populi 5.5's has 60).` | `skip|1` | exit 0 / exit 0 | My Games IDENTICAL |

Afterwards `Highlights.xml` restored by hash, My Games and the game's `Assets\DLC` (10,361 files) IDENTICAL to before
(treehash), after each round.

### 20.4 Not verified

- The page on screen: its text is the self-test's [L], its layout was not seen (the runs are silent on a hidden
  desktop, as section 19's page).
- A real player's install with an old VPUI (fork #26 / #27's players were asked; `fork26-worker-planner-crash.md` 5).
- Other places of the same kind (EUI's `UI_bc1` differs between 5.4.8 and 5.5 in one file, `CityView.lua`, 5092 4a):
  not checked; no crash is known from it.

## 21. One file of the game folder: EUI's `UI_bc1/GameSetup/PopulateUniques.lua` (ticket 5158, MC #28561, 2026-12-03)

Until this ticket the installer wrote nothing into the game folder (MC ruling on 0638, #9044 (2); section 20's VPUI
text "This installer does not change that folder"). **The MC's narrow exception #28561 (2026-12-03, via MC-B #28562)**:
the installer may replace exactly ONE game-folder file, `<game folder>\Assets\DLC\UI_bc1\GameSetup\PopulateUniques.lua`
(EUI as Vox Populi's installer lays it, both forms), and only when its SHA-256 is Vox Populi's shipped one (2fd31481...;
the same in 5.4.8 and 5.5), otherwise it is left with one log line; it is backed up and put back by hash at the removal
through the record's absolute path (`AB\`), in the same `vpfix` step kind as the mod-folder fixes; no other game-folder
file falls under it. Why: the plain front end runs that file before any mod is active, and its open query is the stock
crash K53 (`known-crash-causes.md`; `../03-dll-engine-boundary/upstream-lua-fixes.md` 17 has the fix and its tests). As
built [C, branch `task-5158-mod-change-av`]: the fix table's row has mod folder `UI_bc1`; `install.iss`
`P64PlaceVpFixes` places that one path under `P64VpFixGameDir + '\Assets\DLC\'` (set by `patch64.iss` from the game folder
page, `GameDir`; the test driver's `/VPFIXGAME=`), leaves any other `UI_bc1` row ("vpfix left (a file of the game folder
that the installer does not change)") and counts the row "not installed" without a game folder; the VPUI text now names
this one file. Hermetic tests: `tools/installer/tests/test_vpfix.py` `VpGameFolderFix` (mods) and
`VpGameFolderFixModpack` [L, 2026-12-03, 37 tests OK].

## 22. The removal moves the compositor's logs out of `Logs` (ticket 5199, fork #15 / upstream #13717, 2026-12-04)

**Why** [L, `../05-graphics-composition/fork15-banners-min-terrain.md` sections 3 and 4]: with the logs box unticked
(the default) the removal left `Logs\shell_composite.log` and its rotated logs directly in `Logs`, and the game never
clears a file there that it does not write. A stock player's Logs zip then held the last patched session's compositor
log, whose first line names `MODS\(1) Community Patch\` as the folder it was loaded from; on upstream #13717 a VP
developer read that as the patch still being loaded.

**The choice** [I, ticket 5199's options]: (b), the fix in the remover. Not (a) (the compositor writing under
`Logs\VP64\`): about 900 lines in the repository read `Logs\shell_composite*` (the helper's diagnostic and error
reports, `proxy_report.cpp`, the perf ledger's and the pacing report's adapters, drivers), the compositor and the proxy
are beta 7's payload, and (a) alone leaves the files earlier releases wrote. Not "the box ticked by default": the box
also deletes `VP64Options.ini` and `VP64\reports`, against D240's keeping of diagnostics. No key (D255: a fault fix).

**As built** [C, `tools/installer/install.iss` `P64MoveCompositeLogs`, `P64RemovalLogs`; branch
`task-5199-compositor-logs-outlive-removal`]:
- A removal without RemoveLogs (by the record, a stale record, or a hand install: all three call `P64RemovalLogs`)
  moves every file directly in `Logs` whose name fits 0623's rule (`P64IsCompositeLog`: `shell_composite.` + anything +
  `.log` or `.csv`, any case; no folder, no reparse point) into a new folder `Logs\VP64\old\<yyyymmdd-hhnnss>\`
  (`-2`, `-3`, ... when that folder exists), by `MoveFileExW` (same volume, no copy), and writes `VP64-removed.txt`
  there: the removal's date and time, that these are the compositor's logs from patched sessions before it, that they do
  not mean the patch is still installed, and the moved names.
- Nothing is made when there is nothing to move. A file that cannot be moved stays and is named in the removal's notes;
  a folder that cannot be made leaves every file in `Logs` with one note.
- An update (`P64ForUpdate`: install over an install) moves nothing: the patch stays in place and its logs with it.
- With RemoveLogs nothing changes: 0623's delete of the files in `Logs`, then `Logs\VP64` as a whole, the `old` folders
  with it.
- The player's look-alikes (`my_shell_composite.log`, `shell_composite.log.bak`, a `shell_composite.old\` folder) and
  the game's logs stay byte for byte.
- `Logs\VP64\old` is beside the run root, not in it [C]: the proxy prunes only `Logs\VP64\run\` and only names of its
  run-folder form (`proxy_rt.cpp` `MakeRunFolder`, `proxy_rt_logic.cpp` `RunFoldersToPrune`), and the helper's reports
  take the newest folder of the run root and `Logs\shell_composite*.log` (`vp64helper.cpp`), so a later install neither
  deletes the old folders nor attaches them to a report.

**Tests** [L, 2026-12-04, hermetic, `tools/installer/tests/test_install_removal.py`, temp folders under
`C:\c5-64bit-work\5199\tests` only, through `quietlock.py run`]: `test_removal_moves_the_compositors_logs_out_of_logs`
(an update moves nothing; a removal moves exactly the four files byte for byte into one stamped folder with the note,
`Logs\VP64\run\...` kept; a second removal in the same second gets a folder of its own and the first stays; a removal
with nothing to move makes no folder; RemoveLogs afterwards gives the player's tree before the first install) and
`test_hand_removal_moves_the_compositors_logs`; both failed on main 6bb8e373f (`server/evidence/5199/failing-first.txt`:
`left directly in Logs: shell_composite.log`). 0623's `test_remove_logs_takes_the_compositors_files_in_logs_only`
now expects the move without RemoveLogs. Whole file: 68 tests OK in 465 s, exit 0 (2026-12-04 08:44-08:52 EST,
`server/evidence/5199/acceptance.txt`).

**Not verified**: a live removal on a test instance followed by a stock start (no game copy was asked for; the half
"the game leaves files in `Logs` that it does not write" is [L] in 5193 section 4, s9). Players who removed the patch
with an earlier installer keep their old `Logs\shell_composite*` files; only a removal by this installer or later
moves them. The off switch and the failure popup's "Remove 64bit patch" (D240) are not removals: the patch stays
installed and the logs stay where they are.

## 23. The remembered folders: the last install's My Games and game folder offered first (ticket 5161, fork #38, 2026-12-04) (numbered 23 at the merge: 5199 took 22)

**The report.** Fork #38 (2026-12-03, VP 5.5 and EUI under Linux/Proton) said the installer offers its own defaults on
every run, so the player browses again at every update to
`Z:\Data\SteamLibrary\steamapps\common\Sid Meier's Civilization V` and to the Proton prefix's
`Documents\My Games\Sid Meier's Civilization 5`. The default (`{userdocs}`) is the Documents folder of the Wine prefix
the installer runs in, not of the game's Proton prefix. Detection (section 12.5) finds no Steam library on `Z:\`.

### 23.1 Where they are kept, and why there [C: the script; I: Inno's documentation]

- **The file:** `{localappdata}\Vox Populi 64-bit patch\installer-folders.txt` (Windows: `%LOCALAPPDATA%`; Wine/Proton:
  the prefix's `drive_c\users\<user>\AppData\Local`, which persists with the prefix, so the same prefix gets the same
  folders on the next run). The file is UTF-8 with a BOM (`SaveStringsToUTF8File`, read with `LoadStringsFromFile`, BOM
  stripped as for the install record, 13.2). Its first line is `VP64-INSTALLER-FOLDERS<TAB>1`, followed by
  `mygames<TAB><folder>`, `gamedir<TAB><folder>` and `release<TAB><release>` (informational). Format 1; any other first
  line is not read.
- **Not the install record:** the record lies at `<My Games>\VP64\install\record.txt` (13.2), so it cannot tell the
  installer where My Games is. It could hold the game folder only.
- **Not Inno's previous data:** `UsePreviousAppDir`, `RegisterPreviousData` and `GetPreviousData` read and write the
  uninstall key (`...\Uninstall\<AppId>_is1`), and this installer has `Uninstallable=no` and `CreateUninstallRegKey=no`
  [I: Inno Setup 6 documentation; not tried]. Writing that key would also break 4.1's "nothing is written to the
  registry" and `docs/INSTALL.md`'s "changes nothing in Windows' registry". The static test checks that the script has
  no registry write and no previous-data call.
- **When it is written:** only after a successful install or update (`CurStepChanged`, right after `installed:`),
  with the folders that install used. A refusal (exit 7), a failed install (20) or a damaged payload (22) writes
  nothing and leaves an older file as it was. A failed write is one log line (`folders: ... could not be written ...`)
  and the install stands.
- **On removal:** a removal leaves the file. A successful removal with "also remove logs, reports and your settings"
  (`/REMOVELOGS=1`) deletes it, and its folder when that is empty. A failed removal (21) leaves it.

### 23.2 What the next run does [C: the script; L: the self-test, 23.3]

- `InitializeWizard` reads the file once (`RememberLoad`). A remembered My Games folder is offered when it exists and
  holds `config.ini` or `MODS`. A remembered game folder is offered when it passes the game folder page's own check
  (`GameFolderOk`: `Assets\DLC\Expansion2` and `CivilizationV_DX11.exe`). Each one that passes is put into its field
  (`RememberApply`): `WizardForm.DirEdit` (the My Games page) unless `/DIR` was given, and the game folder field unless
  `/GAMEDIR` was given. A game folder field left empty is filled by today's detection when its page is shown (VP's
  pre-fill, then the Steam libraries, 12.5).
- One log line per folder: `folders: the My Games folder of the last install is offered: ...`, or for a folder that is
  gone or no longer holds the game, `folders: the remembered My Games folder ... no longer exists or holds neither
  config.ini nor MODS: today's detection` and `folders: the remembered game folder no longer holds the game (<the
  check's text>): today's detection`. A missing file gives `folders: none remembered (no <file>): today's detection`,
  and a file of another format one line saying so.
- Because the My Games field is filled before the page "What to do", the Update and Remove choices there are found
  under the remembered folder too (they look under the My Games folder chosen so far, 12.5).
- A silent run without `/DIR` or `/GAMEDIR` takes the remembered folders as well.
- **Test mode** (`/P64TEST=1`) always names `/DIR` and `/GAMEDIR` (4.7), so the fields are never changed there. It reads
  and writes only `/P64REMEMBERFILE=<file>`, and without it reads and writes nothing (no `folders:` line). Its
  `/P64FOLDERTEST=<file>` sets the fields as a run without `/DIR` and `/GAMEDIR` has them (`DefaultDirName`'s text, an
  empty game folder), runs `RememberApply` on them, reads them back (`mygames|<folder>|remembered|detection`,
  `gamedir|<folder>|remembered|detection`, UTF-8), and then puts the test's own values back.

### 23.3 Tests

`tools/installer/tests/test_remember_folders.py` [L, 2026-12-04 14:19-14:21 EST, branch task-5161-installer-folders,
Inno Setup 6.2.2, install_stub.iss, silent test-mode runs on a hidden desktop]: **22/22 OK**, together with
`test_arm64.py` 11/11 (33 tests, 100 s, `python -I perf/quietlock/quietlock.py run --who <id> --what "installer tests"
-- python -I -X utf8 -m unittest discover -v -s tools/installer/tests -p "test_[ra][er]*.py"`), no skips.
`tools/harness/tests/test_safety_static.py`: 55 passed (53 s).
- **Static (6):** no registry write and no previous-data call anywhere in the script; `UsePreviousAppDir`,
  `Uninstallable` and `CreateUninstallRegKey` stay `no`; the real file only outside test mode and `/P64REMEMBERFILE`
  read once; the fields changed only outside test mode; one `RememberSave`, right after `installed:`, and one
  `RememberForget`, under the removal's settings box; the self-test's default equals `DefaultDirName`.
- **Silent runs (16):** an install with Proton-like folders (`...\steamapps\common\Sid Meier's Civilization V` and
  `...\compatdata\8930\pfx\drive_c\users\steamuser\Documents\My Games\Sid Meier's Civilization 5`) writes them (UTF-8
  with a BOM). The next run, whose own `/DIR` and `/GAMEDIR` name another place, offers both, read back from the
  wizard's fields. Further cases: a non-ANSI user name (Cyrillic and Danish letters) round trips; the same folders are
  offered again on an update; folders that are gone give two fall-back lines, one each; folders that exist but no longer
  hold the game (no `config.ini` or `MODS`; no `CivilizationV_DX11.exe`) fall back too; a My Games folder with only
  `config.ini` is still offered; one folder good and the other gone; no file; three files of another format; a file
  without a BOM and with a trailing backslash; a refused install writes nothing; a failed install keeps the old file
  byte for byte; an unwritable file is one line and the install stands (exit 0); a plain removal keeps the file and
  `/REMOVELOGS=1` deletes it and its folder; a failed removal keeps it; test mode without `/P64REMEMBERFILE` writes no
  `folders:` line, reads nothing and leaves the real `%LOCALAPPDATA%` file as it was.
- **Trap found while building:** `{localappdata}` written inside a `{ ... }` comment of the `[Code]` section ends that
  comment at its `}`, and ISCC then reports a syntax error on that line (exit 2). Write `%LOCALAPPDATA%` in comments.

### 23.4 Not verified

- The pages on screen, as in sections 19 and 20: every run is silent on a hidden desktop. The fields' values are read
  back from the wizard's own controls by the self-test.
- A real Wine or Proton run: no Linux machine here. What `{localappdata}` expands to under Wine and whether it persists
  between runs is [I] (Wine's user profile folders live in the prefix). Whether the reporter runs the installer in the
  game's own Proton prefix (then `{userdocs}` is already the right Documents) or in another prefix is not known; the
  remembered folders help in both cases.

## 24. The player links name the patch's repository in the VoxPopuliTeam organisation (ticket 5382, D393/D394, 2026-12-08)

Written 2026-12-08 13:0x-13:3x EST by impl-5382 (account B, branch `task-5382-org-move-links`). D393 (beta 8 is the first
release from the organisation) and D394 (the repository is `VoxPopuliTeam/VP64`) replace the fork address of section 18
(D337) in every player-facing link. The meaning is unchanged: updates on the patch's releases page (D263), reports on its
new-issue page (D337).

### 24.1 Where the address is written now [C]

| Component | Where | Links |
| --- | --- | --- |
| Error popup (helper) | `proxy/helper/vp64helper.cpp` `kDefaultHandin` | `https://github.com/VoxPopuliTeam/VP64/issues/new` (an options file's `handin=` still replaces the line) |
| Proxy, unknown or unsupported EXE build | `proxy/src/proxy_session.cpp` `kWhere` in `DecideBoot` | `.../VP64/releases` |
| Installer script | `tools/installer/patch64.iss`: one ISPP define `P64Repo`, and `P64Releases` / `P64Issues` built from it | `AppPublisherURL`, both EXE-build messages and links (`{#P64Releases}`, 5 uses); `AppSupportURL` and `ReportLink` (`{#P64Issues}`, 2 uses). ISPP expands `{#...}` inside the `[Code]` string literals too, as `'{#P64Config}'` already did. TRAP `[L]` 2026-12-08: the defines and their `;` comment sit under `[Setup]`; placed before it they followed the include `payload.iss`, which ends in its `[Code]` section, and ISCC stopped with "Error on line 40 ... 'BEGIN' expected" (every installer fixture build failed) |
| Installer notice | `tools/installer/notices.py` `PATCH_REPO`, `REPORT_URL = PATCH_REPO + '/issues/new'` | "Reporting problems:" line |
| Exported README | `README.md` "Bug reports" | `<https://github.com/VoxPopuliTeam/VP64/issues/new>`; it named upstream's issues before (5218's rename of D260's text, never moved to the fork by D337) |
| Player docs (not shipped, not exported) | `docs/INSTALL.md` section 6, `docs/BETA-TESTERS.md` section 8 | both links; the words "the project's fork of Vox Populi ... until the patch becomes part of Vox Populi" dropped (D344: no upstream merge is coming) |

Tests that pin the strings: `proxy/tools/test_vp64helper.py` (the default line names the new page; no line names
`Community-Patch-DLL`; the `handin=` override drops the default), `proxy/tools/rt_tests/session_unit.cpp` (the summary
names `.../VP64/releases` and not `Community-Patch-DLL`), `tools/harness/tests/test_installer.py`
(`test_support_link_is_the_fork`: the script's only GitHub address is the `P64Repo` define, the defines and their use
counts, none of `Community-Patch-DLL`, `LoneGazebo`, `Vox-Populi/releases`; the compiled fixtures' logs and notice name
the expanded links: `test_0588_*`, `test_payload_option_set_and_compositor`), `tools/export/tests/test_package.py`
(README), `tools/harness/tests/test_dialogwatch_signature_detail.py` (the dialog watcher's upstream rewrite leaves the
new address alone). The static installer test, run on its own, passes on the branch's script and fails on main's
42daa83ca script (2026-12-08 13:1x, `[C]`).

### 24.2 What still names the old fork address, and why [C]

- `deps/dll.lock` and the other locks' `repository =` lines, and the release setting `fork_url`
  (`deps/local-settings.ini`; it feeds the lock stage, `publish_check.py --fork` and the installer notice's "Source code"
  line through `build_installer.py --source-repo`): the release tools' address of the fork. After the owner's transfer the
  old address redirects (GitHub's documented behaviour for a transferred repository, as the ticket says; `[I]`, not
  tried), so they keep working; changing them is a
  release-pipeline step for the beta 8 take (5381), not a player link. A notice built before `fork_url` changes names the
  old address in its "Source code" line unless `--source-repo https://github.com/VoxPopuliTeam/VP64` is passed.
- `tools/export/check.py` `PUBLIC_FORK_*`: the export check's named exception for the old address (the handle inside
  it); still needed while the locks carry it. The new address holds no private term and needs no exception.
- The fork's own files on its `master` (read with `gh api` 2026-12-08 13:2x): `.github/ISSUE_TEMPLATE/config.yml`
  (contact link `.../Community-Patch-DLL/releases`), `.github/ISSUE_TEMPLATE/bug_report_v5.yml` line 8 (the Releases page
  link), and the README line 27 (upstream's old releases page, the upstream README's own text). The fork's `master`
  changes only by the MC's release process (D344-D348), so these are left to 5381's release steps.
- History (tracker, research, decision log, evidence logs) keeps the old address on purpose.

### 24.3 Not verified

- The links resolve only after the owner's transfer (D394); before it, `https://github.com/VoxPopuliTeam/VP64` is not the
  fork. A build with these links is therefore released only after the transfer (5381 step 6).
- No live run: the popup and the installer pages were checked by the hermetic suites only (results in the ticket's log).

## 25. Vox Populi 5.5.1 (ticket 5384, D396, 2026-12-08)

Written 2026-12-08 from 15:23 EST by impl-5384 (account B, branch `task-5384-vp551`). D396: beta 8 supports VP 5.5.1
only. Upstream released 5.5.1 at 14:57 EST (tag `Release-5.5.1` = `7b6fd986427f`, master aca3e581e plus the version
commit; D395).

### 25.1 What 5.5.1 is, for the installer [C: GitHub release and compare reads, the project clone through the project's
Python readers; 2026-12-08 15:2x-15:5x EST]

- **The download**: `Vox.Populi.5.5.1.exe`, 109,910,159 B, SHA-256 `2155a983f93e9d66f67f94df5cbecaf5263f6925d40500f7ab17a9f289dd04f4`
  (equal to GitHub's asset digest), kept at `C:/c5-64bit-work/5384/dl/` (never committed, D83). Not run: since 5.5.1
  VP's installer finds the game folder by itself (registry `LastKnownPath`, the default Steam folder, then every Steam
  library of `libraryfolders.vdf`), so a silent run on a test machine would aim at the real install.
- **VP's installer script**: `VPSetupData.iss` 5.5 -> 5.5.1 changes `MyAppVersion` (5.5.0 -> 5.5.1), `MyAppPublisher`
  ("Vox Populi Team"), the folder search above and two message boxes made suppressible. `[Files]` and `[InstallDelete]`
  are unchanged, so section 1 and 17.1 hold, and `vp_release_tree.py`'s component list stands.
- **The 32-bit DLLs** (`vp_releases.py` from the clone, two new rows, every other row unchanged): 22 majors
  `68737006f15c...` 10,267,648 B, 43 majors `892d0763de86...` 10,270,208 B. The same bytes are in upstream's source
  tarball of the tag (pax comment = the tag's commit).
- **Mod versions**: CP v152, VP v17, (3a)/(4a)/(5) v1, the same `.modinfo` names as 5.5: a 5.5 game names the same mods.
- **Saves**: no DLL change of Release-5.5..Release-5.5.1 touches what a save writes or reads (5381's upstream-table.md
  H2, impl-5381b; the GitHub compare shows `visitor(`/`Serialize` lines only in `CvDll*::Write`, now through a buffered
  stream, same bytes). The live check is 25.4's loads.
- **VPUI**: `VPUI/Core/Highlights.xml` is the same blob as 5.5's (`c2dbd07e...`, 60 styles, `WorkerPlanSelected`);
  `vpui_styles.tsv` row `5.5.1 60 WorkerPlanSelected ...`; `vpui_check.py --check` ok for all three rows.

### 25.2 What changed in the installer [C: code]

- `vp_releases.tsv` regenerated (the two rows). A 5.5.1 build therefore names 5.5.1 and the Release-5.5.1 page, and
  refuses 5.5 with the generic text of 4.3 ("This patch is for Vox Populi 5.5.1. Your Vox Populi is 5.5. Install Vox
  Populi 5.5.1 from <link> and run this installer again.").
- `build_installer.py SAVE_NOTES['5.5.1'] = ('5.4.8', ...)`: a 5.4.8 refusal adds "Games saved under Vox Populi 5.4.8 do
  not load under Vox Populi 5.5.1 ...". A 5.5 refusal has NO save sentence on purpose (the ticket's text says "the save
  sentence" for 5.5 as well; 5.5's saves load on 5.5.1, 25.1, so the sentence would be false).
- **The helper needs no change** [C: `proxy/helper/vp64helper.cpp` `CheckGameDll`]: it holds no VP version or DLL hash
  table; its game-DLL lines compare the DLL beside it with the proxy hash of `shell_composite.sha256` and with the kept
  `CvGameCore_Expansion2_x86.dll`, whatever release that is.
- **The Lua fix table (4b)**: `vp_lua_fixes.tsv` had rows for 5.4.8 and 5.5 only; `build_installer.py` finds rows by
  the build's DLL release, so a 5.5.1 build would have had no fixes box, no `payload/vpfix`, and none of the patch's own
  changes (0917/0918's EUI unit panel, 5158's PopulateUniques.lua), without any test noticing. Now: `RELEASES` gains
  Release-5.5.1; `vp_own_fixes.OWN_FIXES` carries the three 5.5 fixes to 5.5.1 (both files are unchanged from 5.5; the
  edits apply to 5.5.1's files from the tag tarball: UnitPanel.lua `ac00cbcd...` -> `30c75f02...`, PopulateUniques.lua
  `8503eaad...` -> `db14cab0...`, LF form); `MERGED_AS` names the squash merge commits of #13748 #13755 #13756 #13760
  #13803 #13805 (GitHub `merge_commit_sha`; their pinned head commits are never ancestors of a later tag, so without it
  5.5.1 would get misleading `left` rows); `DROPPED[13809]['Release-5.5.1']` (MC #36791): #13809 was merged at 20:28Z,
  after the tag, and reverted by #13821 one minute later, so beta 8 leaves it out with a `left` row (**corrected
  2026-12-09, section 27: lifted; 5.5.1 takes the re-submission #13827, which ADDS LoadMenu.lua**). #13759 (still open)
  was refused by the generator for 5.5.1 (exit 4: its commits were made on files 5.5.1 does not have, so 5131's
  three-way rule cannot place them), so `DROPPED[13759]['Release-5.5.1']` makes it a `left` row too (MC told, #36800s).
  (*Corrected 2026-12-14, ticket 5575, section 33: the DROPPED entry is lifted; 5.5.1 takes #13759 at its head
  `f30d8c82e` (apply_chain's one-line case places its MapmakerUtilities.lua commits on 5.5.1's file). Was, 2026-12-13:
  "#13759 stays dropped on 5.5.1, but both of its files carry #13863's rows"; before that "a `left` row too".*)
  Upstream state on 2026-12-08 15:4x EST: in 5.5.1 by ancestry #13463 #13467 #13539
  #13750 #13723 #13706 #13672 #13735; by squash merge the six above; not in 5.5.1 #13759 (open) and #13809 (reverted).
- **The table is regenerated** (2026-12-08 16:0x EST) from impl-5381a's clone `C:/c5-64bit-work/5381/fork`, which has
  the pinned pull request heads (MC #36798; the project clone lacks at least `e1297faf3`, #13803). 38 `file` rows: the
  5.4.8 and 5.5 rows unchanged; Release-5.5.1 has the two own rows only (hashes equal to 5.5's) and three `left` rows
  (MapmakerUtilities.lua and AssignStartingPlots.lua for #13759, VPUI/FrontEnd/LoadMenu.lua for #13809; since
  2026-12-09, section 27: 39 rows, 5.5.1 adds #13827's LoadMenu.lua and has a `.luacheckrc` `left` row instead). The installer
  suites need the same clone: `C5_VP_CLONE=C:/c5-64bit-work/5381/fork` (test_vp55 fails at its build without it, a
  state of the project clone, not of the branch).
- `open_pr_refused` accepts a moved `refs/remotes/upstream/pr/N` for a `MERGED_AS` pull request when the pinned commit
  is an ancestor of the ref (#13760's ref moved after its merge).
- **The VPUI warning's last sentence** (5295) said "its Lua fixes may add one file to it, VPUI\FrontEnd\LoadMenu.lua"
  in every build. A 5.5.1 build adds no such file, so `patch64.iss` now says it only when the generated include has
  `#define P64VpFixAddsFile 1` (`build_installer.py`: some fix row has installed hash `-`, a file added to the game
  folder); otherwise "This installer does not change that folder. The only file of the game folder it may change is
  EUI's ...PopulateUniques.lua ...". ISPP trap found on the way: a Pascal comment line that starts with `#` (after
  spaces) is read as a preprocessor directive (ISCC exit 2, "Unknown preprocessor directive").

### 25.3 Tests

`tools/installer/tests/test_vp551.py` (new): test_vp55's form one release on, with the real DLLs of 5.4.8, 5.5 and
5.5.1 from the clone: the table rows, the build's version, link, VPUI row and save define, both 5.5.1 variants install,
5.5 (22 and 43) refused with the link and no save sentence and nothing written, 5.4.8 refused with the sentence, no VP,
the 5.5.1 build's Lua fixes (own rows, `left` rows, staged hashes, `P64VpFixAddsFile 0`) and its VPUI warning
without LoadMenu.lua, and a negative control: a 5.5 build meeting a 5.5.1 DLL names it ("Your Vox Populi is 5.5.1")
with the committed table and calls it "not one of a Vox Populi release" with the table before 5384. (A 5.5.1 build with
the old table still installs 5.5.1, by the pack's own DLL hashes: the rows are what NAMES a release, not what accepts
it.) Suites run on 2026-12-08 through `tools/instances/evidence/5384/suites551.sh` (quietlock, MC GO #36856): results in
the ticket's log.

### 25.4 VP 5.5.1 on the testbed [L, 2026-12-08 16:15-16:30 EST]

- Copies: oldpc `tb1-551`, `tb2-551`, laptop `tb1-551`, profile `mods551` (commission.py), bases item `vp551` in
  `base/vp-release-551` (the tag's tree, manifest `26a7dcf8b99a...`, -ia DLLs 22 `5b131612...` and 43 `8af34a59...`),
  laid by `tools/instances/evidence/5384/lay551.sh`; `saves55` now also holds L (`HI-0771-LC21B55-T200`).
- Loads (`load551.sh`, stock route, Release-5.5.1 -ia DLL, one turn each, job rc 0): G `VP55-HUGE_0350-B` 350 -> 351
  (in game: CP v152, VP v17, EUI v1, MAX_MAJOR_CIVS 22, map 128) and L `HI-0771-LC21B55-T200` 200 -> 201 (map 87), on
  both machines. So 5.5 saves load and play on 5.5.1 [L], as 25.1 predicted.
- `tb.py submit` needs `--grant ENTRY` or `TB_GRANT=ENTRY`: the queue id of the MC or MC-B post that granted the job
  (ticket 0977); a ticket's claim is not a grant. Without it the submit is refused before anything is sent.

## 26. A range option's offer: the number box's value while the option is off (ticket 5388, D392, 2026-12-08)

Written 2026-12-08 from 18:00 EST by impl-5388 (account B, branch `task-5388-installer-offer-value`). D392 wants
`[Extras] AirAnimationMaxSeconds` shipped at 0 (off) with 3 offered in its number box.

### 26.1 Why the option set alone could not say it [C: patch64.iss before 5388, lead-5381's reading in 5381 #37036]

The page (16.4) fills an "a to b" radio button's number box in `OptLoad` only when the option's starting value lies in
that button's range; otherwise the box stays empty, and choosing the button with an empty box writes the range's low
end (`OptClickCheck`: `StrToIntDef(OptRowText[J], Lo)`). So a start of 0 gave an empty "1 to 20" box and a click on it
wrote 1. The release's option set (`options`, `VP64/release-options.txt`) holds one integer per key: no place for a
second value.

### 26.2 Where the offer lives, and why there [C: code]

In the **release descriptor**, as its own field `option_offers`, the same form as `options` and like it only with
`shell_config` i3:

```
"options":       {"Extras": {"AirAnimationMaxSeconds": 0}, ...},
"option_offers": {"Extras": {"AirAnimationMaxSeconds": 3}}
```

- Not inside `options` (for example `{"value": 0, "offer": 3}`): `options` is read as plain integers by
  `descriptor.parse_options`, the pack stage's inputs, the manifest, `release-options.txt`, install.iss and several
  release and evidence scripts; a second field leaves all of them as they were.
- Not in the server's option table (`options/src/vp64_options.cpp`, the schema of 16.1): the offer is a release choice
  (D392), like the set, and a schema change would have meant a server rebuild and an 11-field schema.
- The path: descriptor `option_offers` (`descriptor.parse_options`: names, integers, not ServerRenderer; refused
  without i3) -> the testdata stage's candidate descriptor carries it -> the pack stage writes
  `<work>/inputs/option_offers.json` and calls `pack.py --option-offers <file>` (inputs and outputs gain
  `option_offers` only when present, so a take without offers keeps its inputs hash) -> the manifest's
  `option_offers` (absent without the flag: the manifest of before) -> `build_installer.py` (`Work.offers`, i3 only;
  the variants must carry the same offers; record key `option_offers`, and `options_page.option_offers`) ->
  `options_schema.build_page(..., offers)`.
- The check against the code (at installer build time, exit 4 `REFUSED`): the offer's option must be a radio option
  (not a checkbox, not a text option, not ServerRenderer, a key of the schema in that section) and the offer must lie in
  one of its "a to b" value lines; `AirAnimationMaxSeconds` = 0, 21 or 25 is refused ("lies in none of its "a to b"
  value lines (1 to 20)"): 0 is the single value line "0 = off", not a range.
- The page data: that button's `Vals` row gets a fifth field, `'option|lo|hi|caption|offer'` (captions never hold
  `|`, 16.2); every other row keeps four fields, so a build without offers writes the `P64OptData` of before byte for
  byte. The build record's tree line reads `AirAnimationMaxSeconds = 0 (radio 0, 1..20, box offers 3)`.
- The page (`patch64.iss` `OptLoad`): a box whose option's value lies in its range shows that value (as before); else
  it shows the row's offer when it has one. Choosing the button then writes the box's value (the unchanged
  `OptClickCheck`), typing still wins, and a value of the player's own `VP64Options.ini` in the range keeps its box.
  The offer writes nothing by itself: an untouched page leaves the option at the set's value (0).
- The page self-test (16.4, test mode only) gained the click form `Key@V` (choose the button holding V without typing)
  and `box|Key|lo|hi|text` output lines for every "a to b" button.

For beta 8 (lead-5381): add `"option_offers": {"Extras": {"AirAnimationMaxSeconds": 3}}` beside
`"AirAnimationMaxSeconds": 0` in the options of `Release-5.5.1.json`. A changed descriptor changes the testdata stage's
inputs (its hash covers the whole raw descriptor), as any descriptor edit does; the pack stage then passes the offers.

### 26.3 Tests [results: 26.4]

- `tools/installer/tests/test_options_schema.py` class `Offers`: start 0 with offer 3 (row with `|3` on "1 to 20"
  only, the tree line), start 7 in the range with offer 3 (start kept), no offer (the Pascal data equal to the call
  without offers; every `Vals` row four fields), offers refused (21, 0, -1; unknown key, wrong section, ServerRenderer,
  a checkbox, a text option), `build_installer.options_page` with the works' offers (record, row; 25 refused as
  `Refused`), the descriptor and pack checks (`pack.check_offers` i3 only, bad values).
- `tools/release/tests/test_descriptor.py` `test_i3_option_offers`; `tools/release/tests/test_take_release_shell_config.py`
  `test_i3_option_offers` (pack.py CLI: the manifest key, absent without the flag, exit 2 without i3, exit 1 and nothing
  written for a bad value).
- `tools/harness/tests/test_installer.py` class `InstallerI3BuildTests` (its fixture packs now carry
  `I3_OFFERS = {"Extras": {"AirAnimationMaxSeconds": 3}}`): `test_options_page_offer` (the built `payload.iss` row; the
  page self-test of the compiled installer: no player file -> "0 = off" ticked, box 3, choice 0; the switch on and
  `AirAnimationMaxSeconds@1` -> choice 3; `=12` typed -> 12; the player's 7 -> box 7, choice 7; the player's 0 -> box 3;
  BakedTileCameraRadius without an offer -> empty box) and `test_refusals_of_option_offers` (25, a checkbox, offers in
  an i2 manifest, two variants with different offers: exit 4, nothing compiled).

### 26.4 Results [L hermetic, 2026-12-08, branch `task-5388-installer-offer-value`, desk GO #37072]

`bash tools/installer/evidence/5388/run_tests.sh C:/c5-64bit-work/5388/logs a b` (each step through
`quietlock.py run --who impl-5388`), 18:1x EST: (a) `test_options_schema.py` 41 passed in 4.4 s, exit 0 (the stand-in
server built from the real `vp64_options.cpp` and `srv_write_options.cpp`, so the offer is checked against the real
AirAnimationMaxSeconds row "0 = off" / "1 to 20"); (b) `test_installer.py` 69 tests OK in 175 s, none skipped, exit 0:
the fixture installers are compiled by ISCC 6.2.2 from the changed `patch64.iss`, and the page self-test of the
compiled installer gave box 3 with the option off, choice 3 after choosing "1 to 20" without typing, 12 when typed, box
and choice 7 for a player's 7, box 3 for a player's 0. This is the "headless run" the ticket allows; no installer was
built from a real take (no take with the offers exists before lead-5381's), and the page was not seen on a screen.
Not run as a negative control: the self-test against `patch64.iss` without the `OptLoad` change (it would show an
empty box and write 1, 26.1 [I]).
(c) on GO #37086, 18:18 EST: `test_descriptor.py` and `test_take_release_shell_config.py::TestPackShellConfig` 49 passed
in 7.6 s, exit 0. Its first run failed one test: `Fields.test_wrong_types` lists every descriptor field and checks the
list against `_REQUIRED | _OPTIONAL`, so a new descriptor field must be added there too (done).

## 27. VP 5.5.1's load menu fix: upstream #13827 in place of #13809 (ticket 5381, K52, D223, MC #37589, 2026-12-09)

Beta 8 (VP 5.5.1) had no K52 fix: 25.2 left #13809 out for 5.5.1 (`DROPPED`, MC #36791) because upstream merged it
after the 5.5.1 tag and reverted it a minute later (#13821). JohnsterID re-submitted it as #13827; the MC put it into
beta 8 by D223 (a known crash with a known fix). Worker impl-5381k, branch `task-5381-k52-loadmenu`.

### 27.1 The fetch [L, 2026-12-09 08:5x EST]

Into the KEEP clone `C:/c5-64bit-work/5381/fork` (the one `build_installer.py --vp-clone` and the suites read; refs
added only, MC #36798's footing), the same form as #13809's:
`git fetch -q https://github.com/VoxPopuliTeam/Vox-Populi.git +refs/pull/13827/head:refs/remotes/upstream/pr/13827`
(run from inside the clone; this worktree's guard refuses `git -C` to a path outside it, and refuses compound git
lines). Not refused. `refs/remotes/upstream/pr/13827` = `7151a94ebc7dca65c2cfb286aa404ae72c87ce89`; `cdc69f1a4` and
`ac4708618` resolve. The clone also holds `refs/remotes/pr/13827` (same commit), fetched there at 08:46 EST by someone
else (its reflog); the generator reads only the `upstream/pr/` ref.

### 27.2 The three commits [C: `git show --stat`, `git diff`, 2026-12-09]

| Commit | Parent | Files | What |
|---|---|---|---|
| `ac4708618` | `30c62b947` (upstream master, #13810) | VPUI/FrontEnd/LoadMenu.lua, new | the game's load menu unchanged: no diff against #13809's `c629229e8` |
| `cdc69f1a4` | `ac4708618` | VPUI/FrontEnd/LoadMenu.lua | the K52 change: no diff against #13809's `5b596238a` |
| `7151a94eb` | `cdc69f1a4` | LoadMenu.lua (+9 -11), `.luacheckrc` (+1) | the luacheck fixes |

**The diff `5b596238a..7151a94eb` of LoadMenu.lua is lint only** [C for the diff; I for "no behaviour change", from
reading it, not run]. It holds exactly: the four `Matchmaking.Host*Game` calls of `OnStartButton` lose their unused
result locals (the calls stay); three `for i, v in ipairs` loops name the unused index `_`; in `SetSelected` the first
of three assignments to `info` becomes `local info` (the other two, in the same block, now write that local, so the
global `info` no longer leaks; nothing else in the file reads it); `InputHandler` drops its unused third parameter;
the last line, which set the global `g_IsModVersion`, is removed (no file of the clone's VPUI or the four VP mod folders
reads `g_IsModVersion` at `7151a94eb`: `git grep`). The MC's reading (#37589) is confirmed, with one count corrected:
one local is declared (`info`), not two. `.luacheckrc` adds one global name (`MapUtilities`); it is not part of any mod
and gets a `left` row (`LEFT_OUT`).

### 27.3 The generator (`tools/installer/vp_lua_fixes.py`)

- `FIXES` + the three #13827 commits; `OPEN_PRS[13827]` pins `7151a94eb`; `PR_WORDS` / `PR_AUTHORS` as #13809's
  (JohnsterID; "the crash of a save loaded while its mods are not active").
- `DROPPED[13809]['Release-5.5.1']` lifted (the whole 13809 entry; #13759's stays).
- New `RELEASES_OF = {13809: (5.4.8, 5.5), 13827: (5.5.1,)}`: a pull request named there is skipped for any other
  release. It is needed because lifting the drop alone is not enough: #13809's and #13827's commits both add the same
  file, so on one release their chains run into each other (`ac4708618`'s parent has no file, so `added_row` refuses,
  exit 4); the synthetic test `GameAddedTest.test_releases_of_takes_one_of_two_pull_requests_per_release` shows both.
- `GAME_ADDED['VPUI/FrontEnd/LoadMenu.lua']` = (Release-5.5, Release-5.5.1); `GAME_ADDED_LEFT` names both.
- `LEFT_OUT['.luacheckrc']`.
- Regenerated with `python -I tools/installer/vp_lua_fixes.py --fork C:/c5-64bit-work/5381/fork`: 39 `file` rows
  (was 38). Changes: Release-5.5.1 gets `file VPUI FrontEnd/LoadMenu.lua - 092e7a01... 27554` (commits ac4708618,
  cdc69f1a4, 7151a94eb; pr 13827) and `left - .luacheckrc`, and loses 5384's `left` LoadMenu row; Release-5.4.8's
  `left` LoadMenu row has the new `GAME_ADDED_LEFT` text; Release-5.5 unchanged (still `cb4ee628...` 27718 at
  `5b596238a`). The fixed files differ in size by the lint (27718 vs 27554 bytes, installed CRLF form).
- So a 5.5.1 build now has `P64VpFixAddsFile 1` (the VPUI warning names LoadMenu.lua again), `payload/vpfix/VPUI/
  FrontEnd/LoadMenu.lua`, and `vp_fixes.prs` = [13827]. `install.iss` needed no change (its added-file rule names the
  path, not a release or pull request).

### 27.4 Suites [L, 2026-12-09, workstation, quietlock, `C5_VP_CLONE=C:/c5-64bit-work/5381/fork`]

Run 08:53-09:07 EST, one after the other, each `python -I perf/quietlock/quietlock.py run --who impl-5381k -- python
-I -X utf8 <suite> -v` (script `C:/c5-64bit-work/5381k/suites.sh`, logs beside it, not in git); all exit 0:

| Suite | Tests | Time |
|---|---|---|
| `test_vpfix_build.py` (incl. the new RELEASES_OF test and its negative control) | 32 OK | 43 s |
| `test_vp551.py` (incl. its version-table negative control) | 9 OK | 35 s |
| `test_vpfix.py` | 61 OK | 287 s |
| `test_vpui.py` | 13 OK | 31 s |
| `test_install_removal.py` | 74 OK | 274 s |
| `test_vp55.py` (5.5 unchanged) | 11 OK | 103 s |
| `negative_control.py` (install.iss mutations) | 14 of 14 caught, PASS | 68 s |

`vp_lua_fixes.py --check` against the clone: up to date (39 files), exit 0. The 5.5.1 tests changed in this ticket:
`test_the_5_5_1_build_carries_the_own_fixes_13827_and_leaves_13759` (vp_fixes.prs [13827], the LoadMenu.lua row first,
staged in `payload/vpfix/VPUI/FrontEnd/`, `P64VpFixAddsFile 1`, the crash words in the include) and
`test_the_vpui_warning_names_load_menu` (replaces 5384's `..._does_not_name_load_menu`).

### 27.5 Not verified

- K52 live on VP 5.5.1 with the built installer (the greyed Load Game in the plain main menu); 19.6's list applies.
- That `7151a94eb` stays #13827's head: the build refuses if the pull request moves (`open_pr_refused`).

## 28. Highlight Building Bonuses on by default in VP64, and the City Screen hover crash (ticket 5473, D411, 2026-12-11)

The owner (D411): for VP64 only, the EUI interface option Highlight Building Bonuses defaults to on and its tooltip
loses the red crash warning; a crash on the hover is root-caused and fixed. Marks: `[C]` source read, `[L]` live,
`[I]` inferred. Readers: `server/evidence/5473/read_551_lines.sh` (the three files at a tag and the DLL function at the
x64 pin, GitHub API, read only), `server/evidence/5473/fetch_pin_files.sh`.

### 28.1 Where the default and the text live (Release-5.5.1) [C, read 2026-12-11 00:0x EST]

| What | File as Vox Populi's installer lays it | Line at Release-5.5.1 |
|---|---|---|
| The value the hover uses | mod folder `(3a) VP - EUI Compatibility Files\LUA\CityView.lua` | 118 `local g_isHighlightBuildingBonuses = g_options.GetValue( "HighlightBuildingBonuses" ) == 1` (read once when the City View loads: "Requires reload" is still true) |
| The checkbox shown and saved | game folder `Assets\DLC\UI_bc1\Options\OptionsMenu.lua` (EUI; VP's installer, both EUI components) | 671 `SetCheck( EUI_options.GetValue( "HighlightBuildingBonuses" ) == 1 )`; 119 `OnOK` saves `SetValue( "HighlightBuildingBonuses", <checkbox>:IsChecked() )` with every other EUI box |
| The tooltip | `My Games\Sid Meier's Civilization 5\Text\VPUI_tips_en_us.xml` (VP's installer, `{app}\Text`; the modpack form the same, 14.1a) | 24 `TXT_KEY_EUI_HIGHLIGHT_BUILDING_BONUSES_BODY`: "Highlight plots that would be buffed by a building when hovering over it in the city view production menu.[NEWLINE][COLOR_NEGATIVE_TEXT](Requires reload to take effect. May cause crashes for some players when hovering over buildings in the City Screen.)[ENDCOLOR]" |

The value is stored in the EUI user data (`Modding.OpenUserData( "Enhanced User Interface Options", 1 )`, the player's
`ModUserData`); an unset key reads as nil, so `== 1` makes "never saved" mean off. EUI's own default-on boxes use
`~= 0` (`AutoClose`, `CityAdvisor`, `CityRibbon` at OptionsMenu.lua 642-647) [C]. Only English defines the two keys
(the other languages show nothing of their own) [C, grep of the fork clone]. The option came with upstream #10941
(2024-05-29, the owner's own pull request) as a reaction to the hover crash reports #10534, #10938, #10900, #10848
[C, GitHub]. Consequence for "a player who set the option keeps it" [C]: `OnOK` saves every EUI box, so any player who
ever pressed OK in the options has 0 stored (off) and keeps off after a `~= 0` change; only profiles that never saved
the options get the new default.

### 28.2 Root cause of the hover crash [C source; L stock and 0.1b8, 2026-12-11, ticket 5475's arms]

`City:GetPlotsBoostedByBuilding(building)` (DLL, `CvLuaCity::lGetPlotsBoostedByBuilding`, the same at Release-5.5.1,
upstream master and the VP64 x64 pin 623567bc1 line 1722) returns every boosted plot of the city's workable area as a
separate return value: one `lua_push` per plot, no `lua_checkstack`. Lua 5.1 guarantees a C function only
`LUA_MINSTACK` = 20 free slots (`ldo.c` `luaD_precall`: `luaD_checkstack(L, LUA_MINSTACK)`); the array holds
`stacksize = newsize + 1 + EXTRA_STACK(5)` slots (`luaD_reallocstack`), and without `LUA_USE_APICHECK` (neither the
game's `lua51_Win32.dll` [I] nor our `lua51_x64.dll` [C, `build_stubs.py` `lua_args`]) a push past the array writes
into the heap block after it. The workable area is up to `RING_PLOTS[MAX_CITY_RADIUS = 5]` = 91 plots (`CvCity.cpp`
`GetPlotsBoostedByBuilding`, `CvDefines.h`); a building that boosts sea plots, a common feature or terrain (Lighthouse,
Harbor, Smokehouse, Herbalist ...) in a large city easily passes 20. Whether that corrupts depends on how large the
state's stack already is (it only grows, and the GC halves it when a quarter is used): hence "some players", "late
game", "loading the save or IGE makes it go away", and the minidump buckets `HEAP_CORRUPTION ... CivilizationV_DX11.exe`
and the Lua log's "Memory Allocation Error" in #10848. The stock DLL's own list function caps itself at 20
(`lGetBuyablePlotList`: `aiPlotList.resize(20, -1)`), the same limit. The other function the hover reaches,
`Events.SerialEventHexHighlight` with style `BoostedResourcePlot`, is ruled out as the usual cause: the style is in
VPUI `Highlights.xml` of 5.4.8 and 5.5.x, so bug 0127's missing-style path (`fork26-worker-planner-crash.md`) does not
apply to an install made by VP's installer [C].

**With the 64-bit patch** [C code read; L live 2026-12-11, ticket 5475]: the EXE's UI Lua never runs the DLL function;
it calls the proxy's stub, which pushes the server's results with `lua_checkstack(L, n + 8)` (`proxy_lua.cpp`
`PushReplyBytes`): the EXE side is safe. The server runs the DLL function on its own state after `lua_checkstack(L, 64)`
(`srv_remote_lua.cpp` `kRt_LuaCall`). In Lua 5.1.4 that call grows a 45-slot stack (`BASIC_STACK_SIZE` 40 +
`EXTRA_STACK` 5) by `luaD_growstack(L, 64)` to `stacksize + 64` = 109, an array of 115 slots, not to top + 64. So 90
results pushed from a low top stay inside the array. The server writes past the array only after a stack history that
leaves the array smaller than the call's top + 3 + n [I, not seen]. Live (5475, c5h-551-a, VP55-HUGE_0350-B copy, Asyut
at work distance 5): 0.1b8 showed no crash and no sign in 43 mouse hovers of 72-90 results and a turn. Stock VP 5.5.1
(no patch) logged 'Memory Allocation Error: not enough memory' at the first 90-result hover and hung after the City
Screen closed (`server/evidence/5475/live/README.md`). So the crash of D411's warning is the stock 32-bit game's; on VP64
5475's `luaL_checkstack` is a safeguard, and the warning removal stands on this finding (MC #40281: D411 came from
EUI's own warning text, no hover crash was ever reported on VP64). *Corrected 2026-12-11 (5475 live check): replaces
'so the function has about 61 + 6 slots before the array ends: the overflow needs about 63 boosted plots or more [I] ...
So the patch makes the crash much rarer but does not remove it, and it would then corrupt the server's heap.'*

### 28.3 Fix and shipping route (PLAN accepted by the MC, #39881: item 1 is ticket 5475, item 2 ticket 5476)

*Updated 2026-12-11: the owner's answer to item 3 (MC #39887): "Yes, once at install": VP64's installer switches
HighlightBuildingBonuses on once per install for players with a stored 0; a later off is kept (5476's acceptance).
5475 wrote item 1 on both x64 pins' fork branches (`known-crash-causes.md` K73). Items 2 and 3 are done by ticket 5476
(28.5); item 3 by the fixed Lua with a mark key, once per profile, not by the installer (MC #40352).*

1. **DLL (the root cause), VP64 fork x64 branch:** in `lGetPlotsBoostedByBuilding`, before the pushes,
   `luaL_checkstack(L, (int)aiPlotList.size() + LUA_MINSTACK, "GetPlotsBoostedByBuilding")` (grows the stack; at most
   91 + 20 slots, far below `LUAI_MAXCSTACK`); results unchanged. The same pattern in `CvLuaUnit::lGetSquadMovementPreview`
   (one push per path plot) gets the same line. A failing-first test: the server's Lua host with a stand-in C function
   of the same shape under ASan, or a debug build with `LUA_USE_APICHECK`.
2. **The default and the text, VP64 only, as fixes of the patch's own (`vp_own_fixes.py`, the route of 0917) for
   Release-5.5.1:** CityView.lua line 118 `== 1` -> `~= 0` (mod folder: the table's normal case); OptionsMenu.lua line
   671 `== 1` -> `~= 0` (a game-folder file: needs the MC's narrow exception widened by one file, as #28561 did for
   `PopulateUniques.lua`); the tooltip's red part becomes "(Requires reload to take effect.)" in
   `My Games\...\Text\VPUI_tips_en_us.xml` (a My Games file: a new kind for the table, or the MC's ruling). Removal
   restores all three by hash, so stock VP returns to its own default.
3. **Open question for the owner (via the MC):** existing players with 0 saved keep off under step 2. A one-time VP64
   switch-on (set 1 once when a VP64 marker key is unset) would reach them but overrides a deliberate off.

### 28.4 Not verified (2026-12-11 00:1x EST; updated 05:0x EST)

- The crash live: done by 5475's arms, which stand as 5473's repro (MC #40281); see 28.2. *Was: "waits for the desk
  lift and an MC slot".*
- The 63-plot estimate: corrected in 28.2 (2026-12-11). The patched game draws the `BoostedResourcePlot` outlines
  (5475's B8 pictures) [L].
- A server-side overflow after a stack history that leaves the array smaller than top + 3 + n [I, not seen].
- The fixed DLL live: done 2026-12-11 by 5475's H1 arm on the 0.1b8h1 VP 5.5.1 candidate (fork 0364c5b38): 45 hovers
  with 72-90 results, no crash, the returned plots equal the predicted ones, the ring-5 outline drawn [L]
  (`server/evidence/5475/live/README.md`, H1).

### 28.5 The shipped form: three own fixes for Release-5.5.1 (ticket 5476, D411, 2026-12-11)

Marks as above. Code: `tools/installer/vp_own_fixes.py` (`highlight-bonuses-cityview`, `-options`, `-text`),
`vp_lua_fixes.py` (`own_split`, `own_row`), `install.iss` (`P64PlaceVpFixes`), the table `vp_lua_fixes.tsv`; evidence
scripts `tools/installer/evidence/5476/`.

**The three files at Release-5.5.1** [C, `show_files.py`, clone `C:/c5-64bit-work/5381/fork`]: equal to Release-5.5's.
Installed form CRLF for all three (VP's `.gitattributes`: `*.lua eol=crlf`, `*.xml eol=crlf`); equal by SHA-256 on
c5h-551-a, c5h-551-b and (OptionsMenu.lua, the text file) c5h-551-mpk [L, `cmp_installed.py`, 2026-12-11]:

| Row (mod folder, path) | Where the installer lays it | VP's SHA-256 (installed) | Fixed SHA-256 | Size fixed |
|---|---|---|---|---|
| `(3a) VP - EUI Compatibility Files`, `LUA/CityView.lua` (modpack UI copy `CityView.lua`) | MODS or the pack, both copies or neither | `87d8108d...5624` | `05faef12...823f` | 117,344 |
| `UI_bc1`, `Options/OptionsMenu.lua` | `<game folder>\Assets\DLC` | `e4a78f72...f7d3` | `0ec4a501...b9f8` | 71,604 |
| `VPUI Text`, `VPUI_tips_en_us.xml` | `<My Games>\Text` (VP's installer puts `VPUI Text` there in both forms) | `28a3061c...bbae` | `3cb20b83...6f8d` | 9,090 |

**Release-5.4.8 gets none** [C]: its CityView.lua is another file (`bcf16c1a...` LF) and already carries upstream
#13539's row; a box shown on while the City View reads the option as off would disagree. D410: 5.4.8 takes crash fixes
only (MC #40352). OptionsMenu.lua and the text file are the same bytes in 5.4.8, 5.5 and 5.5.1.

**The edits** (each old text exactly once, `apply()` refuses otherwise):
- CityView.lua line 118: `== 1` becomes `~= 0`, and before it the once-code below on `g_options`.
- OptionsMenu.lua: the once-code right after line 12 (`local EUI_options = Modding.OpenUserData(...)`, file level: it
  runs when the context loads, in the front end at game start and in game), and line 671 `== 1` becomes `~= 0`.
- The text: the red part of `TXT_KEY_EUI_HIGHLIGHT_BUILDING_BONUSES_BODY` becomes `(Requires reload to take effect.)`
  (still true: CityView reads the option once when the City View loads).

**The one-time switch-on (the owner's "once at install", MC #40352)** [C code; L the Lua tests]: Inno Pascal cannot
write EUI's store (an SQLite database, `ModUserData/Enhanced User Interface Options-1.db`, table
`SimpleValues(Name TEXT Primary Key, Value VARIANT)`; EUI's OK stores each box as int 0/1, seen on c5h-a), and the
helper has no SQLite, so the fixed Lua does it, as 28.3 item 3 put it to the owner:

```
if <store>.GetValue( "VP64HighlightBuildingBonusesOnce" ) ~= 1 then
	if <store>.GetValue( "HighlightBuildingBonuses" ) == 0 then <store>.SetValue( "HighlightBuildingBonuses", 1 ) end
	<store>.SetValue( "VP64HighlightBuildingBonusesOnce", 1 )
end
```

Behaviour: whichever of the two files loads first on a profile without the mark switches a stored 0 to 1 and sets the
mark; an unset option stays unset (read as on by `~= 0`); a stored 1 stays. Once the mark is set nothing is switched
again: a later off by the player is kept at every load, after an update, and after a removal and a reinstall (the
store is the player's; removal puts back VP's three files by hash and leaves both keys). The one difference from the
ticket's wording "once per install" (the MC tells the owner): a removal and a later reinstall does not switch it on
again. Stock VP (after the removal) reads `== 1`, so a profile the patch switched on stays on there too; one that
never stored the key returns to stock's off.

**The installer side** [C; L the hermetic suites, 28.6]: `GAME_FILES` gains `UI_bc1/Options/OptionsMenu.lua` (the MC
widened #28561 by this one file in the ticket); a new kind of row, `MYGAMES_FILES` = `VPUI Text/VPUI_tips_en_us.xml`
with mod folder `VPUI Text`, laid at `<My Games>\Text\<name>` only on VP's hash, backed up under its SHA-256, a
`vpfix` record line with an `MG\` path, put back by hash on removal; any other `VPUI Text` row is left with one line
("a file of the My Games folder that the installer does not change"); a file with another hash is left with one line
naming its SHA-256 (the rule of every row). The checks-page warning about VPUI now names both game-folder files; the
notice and the page say "files" (not "Lua files") once a text file is among them, and the notice no longer says the
changes leave what the game shows as it was (`changes_game` on the three fixes).

### 28.6 Tests and the live check (ticket 5476, 2026-12-11)

- **Lua and release tests** [L, 05:3x and 06:1x EST, workstation, clone `C:/c5-64bit-work/5381/fork`]:
  `tools/installer/tests/test_vp_own_fixes_highlight.py` 13/13 (the once-code under Lua 5.1 with a stand-in store shared
  by both files: fresh profile, stored 0, stored 1, a later 0 across loads and a reinstall, a marked 0, both load
  orders; two mutations caught; the fixed files equal the table, only the edits differ, both Lua files compile, the
  XML parses with the body `...[COLOR_NEGATIVE_TEXT](Requires reload to take effect.)[ENDCOLOR]`).
- **Installer suites** [L, 06:14-06:22 EST, beside LTO 5480 on the MC's START BESIDE LTO #40389, below normal,
  `evidence/5476/suites_5476.sh`]: table check up to date (43 files); own-fix Lua tests highlight 13/13, techpanel
  8/8, unitpanel 7/7, actions 7/7, eui 6/6; `test_vpfix_build` 32/32 (the table's 5.5.1 own rows with their hashes),
  `test_vp551` 9/9 (a built 5.5.1 test installer carries the seven rows, the page says "up to 7 files", the notice
  "the fixed files named below" and names `VPUI Text\VPUI_tips_en_us.xml`), `test_vp55` 11/11, `test_vpfix` 77/77
  (16 new, `VpHighlightBonuses` mods and modpack: all three laid and put back by hash, the record's `MG\Text\` path,
  another hash left with one line each, a missing text file not created, another `VPUI Text` row never written, a
  changed file left at removal, update keeps them, the box off gives them back, a fault at every step rolls back),
  `test_vpui` 13/13.
- **Live** [L, 06:25-06:32 EST, c5h-551-a (test copy, C:, mods551, EXE 26577625), MC GO #40358, beside LTO 5480, GAPs
  5098 and 5470 and impl-5482's SLOT on c5h-551-mpk2]: 0.1b8 for VP 5.5.1 (`0c155d8b...`) installed by its installer
  over VP 5.5.1's release DLL, then the three fixed files laid by `evidence/5476/live5476.sh lay` from
  `stage5476.py`'s output (each only on VP's hash, hashes = the table's; the installer's own placing of the three rows
  is proven by the hermetic suites, not live). The copy's EUI db had neither key (a fresh profile for this option).
  A copy of `VP55-HUGE_0350-B` (turn 350, Egypt) loaded hidden with a watcher; mouse only: the menu button, OPTIONS,
  INTERFACE OPTIONS: **Highlight Building Bonuses ticked**; the mouse on it: **the tooltip ends "(Requires reload to
  take effect.)", no crash warning** (Visual Checks `HB-tip`, 06:30); Cancel, RETURN TO GAME, Alexandria's banner, the
  mouse on Agribusiness in the production list: **its boosted plots outlined** (`HB-hover`, 06:31;
  `proxy-lua-calls.tsv`: `City.GetPlotsBoostedByBuilding` 1 call, 48 bytes out). Read-only Lua: the text key as above;
  EUI's store `VP64HighlightBuildingBonusesOnce` = 1, `HighlightBuildingBonuses` = nil (unset, read as on). After the
  harness stop the db read the same (the mark written, the option left unset). No box, the server alive throughout,
  Lua.log 0 runtime errors, vpproxy.log 0 LOUD, server.log 3 LOUD (the render tap's still-camera lines, as in 5415's
  runs). Restored by hash: the three files, 0.1b8 removed (exit 0), CP DLL `5b131612` (-ia), EUI db `880d6026`,
  autosaves by snapshot; backup verify 0, the DLC tree identical, `provision.py verify --full` ok.
- **Live with the real installer, the stored 0 included** [L, 2026-12-11 13:48-14:05 EST, ticket 5475 H1 (impl-5475h1),
  c5h-551-a, mods form]: the 0.1b8h1 VP 5.5.1 installer (`79552f28...`) run silently over 0.1b8 placed the three files
  at the fixed hashes (`placed ... CityView.lua (05faef12...)`, `OptionsMenu.lua (0ec4a501...)`,
  `Text\VPUI_tips_en_us.xml (3cb20b83...)`). The copy's EUI db was given `HighlightBuildingBonuses = 0` (no mark) before
  the launch: in game it read 1 and the mark 1 (the once-code switched the stored 0 on), Interface Options showed the
  box ticked and the tooltip without the warning (mouse only), and Asyut's 90-plot Wind Power Plant hover drew its
  outline. The removal put VP's three files back (`87d8108d`, `e4a78f72`, `28a3061c`). Evidence
  `server/evidence/5475/live/README.md` (H1).
- **Not verified:** the modpack form live (hermetic only). *Was (2026-12-11 06:3x): "the stored-0 switch-on live (by
  the Lua tests only); ... a build of a real installer carrying the three rows placed them on a live copy": both done
  by 5475 H1 above.*

## 29. The option descriptions say what changes for the player (ticket 5487, fork #80, 2026-12-11)

A player asked (fork #80, 2026-12-11) that the installer's option descriptions say how an option affects play, not only
what it draws (their examples: the attack arc, the planned-move markers, the minimap). Texts only: no default, range,
key, category, needsKey or title changed.

**Where the texts are [C].** The description the options page shows under an option's title is `Def::help` of its row
in `options/src/vp64_options.cpp` (`kDefs`; the text option `[Shell] WindowTitlePrefix` in `kTextDefs`), verbatim:
`server.exe --write-options-schema` carries it to `build_installer.py` (16.1-16.4). The same text is each key's comment
block in `VP64Options.ini` (`DefaultFileText`). One table feeds both installers: the 5.5.1 and the 5.4.8 builds make the
page from their staged `server.exe`, and the two releases' option sets are equal (`tools/release/releases/Release-5.5.1.json`
and `Release-5.4.8.json`, `options`, read 2026-12-11). `docs/OPTIONS.md` is the longer player document; it was not
changed (its test needs only each key's default line).

**The form.** Every old line stays word for word. New lines go before the value lines (two bugfixes, whose help ends
in a line after the values, get them after the values): what the player sees on and off, any speed or stability
effect, and a line `Recommended: <value> (the default | the installer's setting): <why>`. The rule for that line
(MC #40465, 2026-12-11): it names the shipped value (the release's option set where it sets the key, else the table's
default), or is left out where nobody has chosen a default; it never recommends against the default. Visual additions
whose default is still the maintainer's open choice (E4, D170) get "Only the picture changes; the game's rules and
saves do not." and no recommendation. No new line says "needs <Key> = 1": `options_schema.py` reads that phrase to
place an option in the page's tree.

**Checks [L, 2026-12-11].** A scratch reader of the table (`C:/c5-64bit-work/5487/helps.py`, `schema_check.py`, not
committed) ran `options_schema.py`'s value-line and needs rules over the old and the new texts: every radio caption and
every option's parent on the page unchanged (57 options). Every help line is at most 96 characters with its `; `, ASCII.
The default file grows from 28,006 to 34,448 bytes (still under the 64 KB `kMaxFileBytes` the proxy and the helper
read); `test_options.cpp` bounded it at 30,000 and kept it in 32,768-byte buffers, so its bound is now 60,000 (and
`kMaxFileBytes`) and its buffers 65,536. One new line first named `[Extras]` in ServerUnits' help, which broke
`TestExtras`' check that `[Extras]` appears once in the file; reworded. Tests: `ipc/build.py --arch both --target
test_options` and both `test_options.exe` with `docs/OPTIONS.md` (1670 passed, 0 failed, each tree);
`test_options_schema.py` 41 OK; `tools/harness/tests/test_installer.py` 71 OK (222 s; it builds the page from the
stand-in server.exe, so from these texts); `pytest tools/installer/tests` without the five `lupa` Lua-fix files (they
do not collect under `python -I`; runbook): 322 passed, 1 failed in 12 min. The one failure,
`test_arm64.py::test_arm64_page_text`, is not this ticket's: it reads `AppSupportURL` from `patch64.iss` as written and
gets the define `{#P64Issues}` instead of the address (section 24's change); 5487 changes no installer file. All
through `quietlock.py run`, 2026-12-11 07:3x-07:53 EST. Fixed 2026-12-11 by ticket 5489 `[L]`: the test was wrong,
the installer right (the built page shows `https://github.com/VoxPopuliTeam/VP64/issues/new`); `test_arm64.py` now
expands the script's string `#define`s before it compares, and a static check fails on any unexpanded `{#`.

**Not verified:** the page on a screen with the longer texts (the description box scrolls since 16.13); a real
installer built from these texts.

**The added lines, and the file behind each** (sections and numbers as cited; `docs/OPTIONS.md` where its entry was
the source of a player-facing fact already shipped):

| Option | Added lines (every old line kept word for word) | Backed by (research/ unless named) |
|---|---|---|
| `[Renderer] BakedTileCameraRadius` | Recommended: -1 (the default): no gray tiles. Lower it only if video memory runs short. | 07 options-file.md 10.1 (about 413 MB on huge, D88) |
| `[Renderer] ServerRenderer` | Not a choice on this page: the installer switches it on with the patch, and the patch's other drawing options work only while it is on. | 06 installer-notes.md 16.2 (locked, set by `vp64helper on`); 07 options-file.md 10.1 (ServerRenderer row) |
| `[Renderer] WhiteFogMask` | Recommended: on (the default); off only to compare pictures. | 07 options-file.md 10.1 (D136); 02 disable-systems-and-masks.md (FluidFOW off: deep red) |
| `[Renderer] ServerUnits` | Off also turns off the extras for units (garrisons, moored ships, aircraft). Recommended: on (the default); off only if units look, move or fight wrong (please report). | 06 release-builds.md 9.3 (D195, D352); 05 extras-units.md (unit extras read ServerUnits) |
| `[Renderer] ServerArc` | You see the same kind of arc either way, with no known gain in speed or memory. The server's arc is a test of the patch's renderer: it has not been checked against the game's picture for a release, and nothing takes over if it fails. Recommended: off (the default and the installer's setting). | 06 release-builds.md 1 (MC #6561: diagnostic pictures, no D118 failure route) and 9.3; 05 arrows-and-path-line.md 13.6 |
| `[Renderer] ServerPath` | You see the same markers either way, with no known gain in speed or memory. The server's markers are a test of the patch's renderer: they have not been checked against the game's picture for a release, and nothing takes over if they fail. Recommended: off (the default and the installer's setting). | 06 release-builds.md 1 and 9.3; 05 path-models.md 7.6-7.9 |
| `[Renderer] ServerFarmFields` | It removes a crash: the game's own farm-field layout can crash huge loads and large late games. The cost: the fields' pattern is the patch's, not the game's, and each farm's building stands at the centre of its tile. Recommended: on (the installer's setting), for the crash fix. | 06 known-crash-causes.md K1 (fix and its cost); 06 release-builds.md 9.3 (D230, D231) |
| `[Performance] AiUpdateTickMs` | Your own turn and the game's results do not change; only the AI turns get shorter. Recommended: 0 (the default and the installer's setting), for the shortest AI turns. | 06 release-builds.md 9.3 (D191); 08 turn-time-study.md |
| `[Performance] AiSkipVisualDrain` | Acts only while the game's Quick Combat and Quick Movement are both on; otherwise the game waits after each AI player as usual. The game's results do not change. Recommended: 1 (the installer's setting), with AiDrainUnordered = 1: shorter AI turns. | 06 release-builds.md 9.3 (D197, D246: only with both quick modes on); 02 quick-combat-movement-seat.md |
| `[Performance] AiDrainUnordered` | The game's results do not change. Recommended: on (the installer's setting), with AiSkipVisualDrain = 1. | 06 release-builds.md 9.3 (D197, D246) |
| `[Performance] GameEventsOneCrossing` | The installer leaves it off. | 06 release-builds.md 9.3 (MC #8392 Q4: stays 0) |
| `[Renderer] ServerCities` | You see the same cities either way; a mod's model the server lacks is drawn by the game. Recommended: on (the installer's setting): the patch is tested and released with it on. | 06 release-builds.md 9.3 (release set 1); 07 options-file.md 10.1 |
| `[Renderer] ServerLandmarks` | You see the same models either way; a mod's model the server lacks is drawn by the game. Recommended: on (the installer's setting): the patch is tested and released with it on. | 06 release-builds.md 9.3 (release set 1); 07 options-file.md 10.1 |
| `[Extras] FixUnknownWonderBase` | Vox Populi adds no such wonder: without a mod that does, this changes nothing. Only the picture changes; the game's rules and saves do not. Recommended: on (the default). | docs/OPTIONS.md entry (Vox Populi adds no such wonder); D169 (a bugfix on by default) |
| `[Performance] HiddenEmbarks` | The game's results do not change. Multiplayer has not been tested with it. Recommended: on (the installer's setting): about 2 to 3 s shorter AI turns mid-game. | 08 hidden-embarks.md (2-3 s per turn); 07 architect-2026-11-24-bugfix-list.md 6.4; 06 release-builds.md 9.3 (D193) |
| `[Extras] EnableBugfixes` | Only the picture changes; the game's rules and saves do not. Recommended: on (the default). | 07 options-file.md 10.1 (D169) |
| `[Extras] EnableVisualAdditions` | Only the picture changes; the game's rules and saves do not. Some shorten animations (fights, walks), so turns that show them wait less. | 07 options-file.md 10.1 (D169, D170); 05 quick-combat-extra.md, 05 extras-units.md (shorter fights and walks) |
| `[Extras] RoadLayout` | Only the picture changes; the game's rules and saves do not. | 05 extras.md, 05 extras-units.md; docs/OPTIONS.md "Extras" (display only) |
| `[Extras] RoadClearance` | Only the picture changes; the game's rules and saves do not. | 05 extras.md, 05 extras-units.md; docs/OPTIONS.md "Extras" (display only) |
| `[Extras] VisibleAreaOutline` | Only the picture changes; the game's rules and saves do not. | 05 extras.md, 05 extras-units.md; docs/OPTIONS.md "Extras" (display only) |
| `[Extras] FixUnitPlacement` | Only the picture changes; the game's rules and saves do not. Recommended: on (the installer's setting). | 06 release-builds.md 9.3 (release set 1, ticket 5381 take); 05 extras-units.md |
| `[Extras] GarrisonVisible` | (test value, not on the page (D243)) | - |
| `[Extras] ShipsMoored` | Only the picture changes; the game's rules and saves do not. | 05 extras.md, 05 extras-units.md; docs/OPTIONS.md "Extras" (display only) |
| `[Extras] FixAirBases` | Only the picture changes; the game's rules and saves do not. Recommended: on (the default). | 07 options-file.md 10.1 (D235 (2)) |
| `[Extras] AirInterceptPatrol` | Only the picture changes; the game's rules and saves do not. The installer sets 4, shown only while visual additions are on. | 06 release-builds.md 9.3 and Release-5.5.1/5.4.8 descriptors (set 4); 07 options-file.md 10.1 |
| `[Renderer] ServerCombat` | Recommended: on (the default): the patch is tested and released with it on. | 06 release-builds.md 9.3 (D210, MC #8627) |
| `[Proxy] GuardsWhenOff` | The guards stop two of the game's own crashes: on long loads (the interface's message queue) and in the farm-field layout of large late games. Recommended: on (the default); off only to find out whether a guard causes a problem. | 06 known-crash-causes.md K1, K3; 07 options-file.md 10.1 (D224, D225) |
| `[Extras] RoadJunction` | Only the picture changes; the game's rules and saves do not. | 05 extras.md, 05 extras-units.md; docs/OPTIONS.md "Extras" (display only) |
| `[Extras] RoadJitter` | Only the picture changes; the game's rules and saves do not. | 05 extras.md, 05 extras-units.md; docs/OPTIONS.md "Extras" (display only) |
| `[Extras] PerimeterGarrisons` | Only the picture changes; the game's rules and saves do not. | 05 extras.md, 05 extras-units.md; docs/OPTIONS.md "Extras" (display only) |
| `[Extras] FixMinimapUnexplored` | Vox Populi hides tiles again only in its debug mode: without a mod or script that does, this changes nothing. Only the picture changes; the game's rules and saves do not. Recommended: on (the default). | 05 minimap-server.md; docs/OPTIONS.md entry (VP hides tiles only in debug mode); D169 |
| `[Proxy] KeyboardHookThread` | (unchanged: its text already says what changes for the player) | - |
| `[Proxy] LeaderScenes` | (unchanged: its text already says what changes for the player) | - |
| `[Performance] RenderFrameJobs` | Helper threads get each picture of the map ready sooner on a processor with spare threads; more than 2 has not been measured to help. 0 uses the least processor time. | 07 options-file.md 10.1 10.2 R9 (0711: 2 workers by default) |
| `[Extras] FixSmoothWheel` | Recommended: on (the default); a notched mouse wheel works as before. | 02 camera-and-picking.md 11.4; D256 |
| `[Logs] KeepRuns` | More logs help when you report a problem; fewer save disk space. Play is not affected. | 07 options-file.md 10.1 10.2 R12 (about 33 MB of logs an hour per run folder) |
| `[Renderer] ModelStore` | Recommended: on (the default): no flashing models. The memory is the 64-bit server's, not the 32-bit game's. | 07 options-file.md 10.1 (D269: server memory only, about 1.5 MB on a late map) |
| `[Extras] DeferAIDiplomacy` | (unchanged: its text already says what changes for the player) | - |
| `[Extras] QuickCombatAnimations` | A fight of 2.5 to 5 seconds takes about 1.5 to 2.5, so turns with many fights end sooner. Only the picture changes; the game's rules and saves do not. | 05 quick-combat-extra.md 6, 11 |
| `[Extras] EnableGameplayChanges` | A game with one of them on plays differently from the same game without it. | 07 deferred-ai-deals-spec.md; docs/OPTIONS.md "Extras" (a game plays differently) |
| `[Extras] RoadConnectionLook` | Only the picture changes; the game's rules and saves do not. | 05 extras.md, 05 extras-units.md; docs/OPTIONS.md "Extras" (display only) |
| `[Extras] RailConnectionLook` | Only the picture changes; the game's rules and saves do not. | 05 extras.md, 05 extras-units.md; docs/OPTIONS.md "Extras" (display only) |
| `[Extras] FixPillageAtOnce` | Only the picture changes; the game's rules and saves do not. Recommended: on (the default). | D328 (default 1); 05 extras.md |
| `[Extras] AirRebaseFlight` | Only the picture changes; the game's rules and saves do not. | 05 extras.md, 05 extras-units.md; docs/OPTIONS.md "Extras" (display only) |
| `[Performance] ModelCaptureStaging` | Recommended: on (the default): faster on AMD Radeon cards and on Linux, little change on NVIDIA. Switch it off if you suspect it of a picture fault, and report it. | 08 frame-rate-phase2.md 4.5; D340 |
| `[Performance] MaxFrameRate` | Measured on a huge map (4-core machine): a limit of 60 used 57 % less processor time, 30 used 79 % less. The game's results do not change. | 08 idle-frame-rate.md 5 (30 and 60 fps: 79 % and 57 % less CPU, AI turn not slower) |
| `[Extras] AirAnimationMaxSeconds` | A short limit can end an air strike before its bombs land: then its explosion and sound are not shown. Only the picture changes; the game's rules and saves do not. | 05 extras-units.md (4988) |
| `[Renderer] ServerMinimap` | You see the same minimap either way, with no known gain in speed or memory. The server's minimap is new; the installer leaves it off. | 05 minimap-server.md; options table comment (default 1 is the MC's and the owner's call) |
| `[Extras] RoadConnectionAnyOwner` | Only the picture changes; the game's rules and saves do not. | 05 extras.md, 05 extras-units.md; docs/OPTIONS.md "Extras" (display only) |
| `[Extras] FixHitlessCityStrike` | The fight's result is the same; such a fight no longer holds the turn for 12 seconds. Recommended: on (the default). | 05 unit-combat-server.md 18.79 (the 12 s hold) |
| `[Extras] FixFieldsOverRoads` | Only the picture changes; the game's rules and saves do not. Recommended: on (the default). | 05 extras.md X3.20; 05 farm-fields-layout.md 19 |
| `[Extras] ExperimentBriefMovement` | (unchanged: its text already says what changes for the player) | - |
| `[Compatibility] ProtonDescriptorHeapOff` | Recommended: 1 (the default): it prevents that crash. | 06 known-crash-causes.md K60; D384 |
| `[Performance] PlotYieldsOneCrossing` | (unchanged: its text already says what changes for the player) | - |
| `[Performance] SaveStreamReadAhead` | Recommended: on (the default): faster loads, the same game. | 03 save-load-time.md 5-6; D385 |
| `[Memory] FreeTerrainReserve` | The map and the game are the same either way. Recommended: on (the installer's setting), for the memory it frees. | 03 upstream-13810-terrain-memory.md 6, 8; 06 release-builds.md 9.3 (release set 1) |
| `[Extras] AircraftDamageSmoke` | Only the picture changes; the game's rules and saves do not. | 05 extras.md, 05 extras-units.md; docs/OPTIONS.md "Extras" (display only) |
| `[Shell] WindowTitlePrefix` | Nothing in play changes. | 07 options-file.md 10.1 (G1, 0745): a title text only |

## 30. Upstream #13689 (EUI unit flags of units already gone): written as an own fix, NOT shipped (ticket 5496, 2026-12-11)

Upstream #13689 by JohnsterID (merged 2026-12-11 17:43 UTC as 3d60b6dcc; one commit da5501b62; trusted author, D358)
changes `(3a) VP - EUI Compatibility Files/LUA/UnitFlagManager.lua` only: `FinishMove`, `UpdateFlagType` and the
`LocalMachineUnitPositionChanged` handler return when the flag's unit `IsNone()` or `IsDead()`, and `FinishMove` skips
the old carrier's cargo count when that carrier `IsNone()` (an upgraded carrier's aircraft flags stayed on the old
tile). The author's own numbers (stock route, upstream master, Vox Populi with EUI): 17 "Object deleted!" errors in 40
turns down to 0, game state identical to master for 40 turns, LAN in sync. Marks: `[C]` source read, `[L]` run
(offline), `[I]` inferred. Scripts: `tools/installer/evidence/5496/` (`fetch_files.sh`, `fetch_dll_src.sh`: GitHub API,
read only; `check_upstream.py`; `isnone_probe.py`; `suites_5496.sh`).

**Overlap** `[C]`: none with the patch's own unit-flags guard (D235 is the UI draw-buffer growth, K4: the interface's
draw list, not Lua) and none with the installer's rows (no `UnitFlagManager.lua` row for any release in
`vp_lua_fixes.tsv`). Release-5.5.1's file (`c46af680...`) is not the pull request's base (`5ef229ef...`, upstream
5ec0e50e5): 5.5.1 has the sleep icons (`UpdateFlagSleep`) that master does not, and none of the four hunks touches them.
Release-5.5 and 5.4.8 share one file (`af7112b5...`). 5.4.8 does not get it (D410: not a crash fix).

**Why it is not shipped: `Unit.IsNone` at Release-5.5.1 and at the x64 pin** `[C]`. `CvLuaUnit::lIsNone` is
`GetInstance(L, false) == NULL` at Release-5.5.1 and at the x64 pin 623567bc1, with
`GetInstance(lua_State* L, int idx = 1, bool raise_error = true)` (`!CvLuaApiInstanceTemplates.h`): `false` is index 0
and errors stay on. Upstream master changed it to `GetInstance(L, 1, false)` in #13776 (merged 2026-12-08, 0295e0cfc;
`upstream-13776-scripting-uids.md` section 6 named the bug), and #13689 was written and tested on that master. Lua 5.1
without `LUA_USE_APICHECK` reads index 0 as the slot at `L->top`, the first slot above the arguments. `[L, offline,
2026-12-11 13:1x EST]` `isnone_probe.py` with the server's Lua build (`lua51_x64.dll` of ship-b5): a C method standing for
`lIsNone`, called by the guard in the register layouts of the three call sites, saw at index 0 a table (FinishMove) and nil
(UpdateFlagType, the position handler), never the unit; only a frame whose register above the arguments had held the
unit saw a userdata. So on those DLLs the guard raises "Invalid instance!" for a LIVE unit (the flag update stops at the
guard, every time: worse than today) or answers for whatever lies above the arguments `[I]` for the game's own Lua 5.1
in stock and for the server's state on VP64, where the slot holds the server's leftovers. No Lua file of Release-5.5.1 or
Release-5.4.8 contains `IsNone` (`git grep -c IsNone <tag> -- '*.lua'` in the project's upstream clone: no match) `[C]`,
which fits the bug going unseen.

**What is in the code** `[C; L the tests]`: `vp_own_fixes.py` entry `eui-unitflags-gone` (Release-5.5.1, `'shipped':
False`): four edits that are #13689's hunks, so `for_release()` leaves it out, no table row is made and no installer
carries it. `check_upstream.py`: the edits made on upstream's base give upstream's merged file byte for byte
(`fd7e6ba2...` both), and the 16 changed lines on Release-5.5.1 are upstream's 16 `[L]`. The fixed 5.5.1 file compiles
under Lua 5.1 (lupa) `[L]`. Test `tools/installer/tests/test_vp_own_fixes_unitflags.py` (no lupa, runs under `python -I`):
failing first (KeyError: no such fix), then 9/9: each guard before the unit's other calls in its function, the carrier
check before `GetOwner`, the edits the only change, applying once only (each guard once, every old text gone, a second
`apply()` refused), not shipped for any release and no table row. Suites `[L, 2026-12-11 13:48-14:10 EST,
`suites_5496.sh`, plain GAP]`: table check up to date (43 files, unchanged), the five lupa own-fix tests 41/41, and
`pytest tools/installer/tests` under `-I` without the five lupa files 355 passed (21 min).

**To ship it** (a later ticket): a pin whose `Unit.IsNone` reads its argument (upstream #13776's six-line `IsNone` fix
taken on the VP64 x64 branch, or a pin that carries #13776), then `'shipped': True`, the table row by
`vp_lua_fixes.py`, and the test's `TestNotShipped` turned round. On VP64 the guard then also meets the server's own
handling of a deleted unit (5.5 form: the DLL's invalidated userdata gives "Invalid instance!", proxy-design.md 5288ff);
whether `IsNone()` answers true there for a deleted unit needs a live probe (a unit killed while its flag is shown).
*Updated 2026-12-11 (ticket 5498):* the fix is VP64 branch `task-5498-isnone-551` (`5981b3456`, the unit's hunk only;
`research/03-dll-engine-boundary/upstream-dll-takes.md` section 24). The installer picks own fixes by VP release and
does not check the packaged DLL's commit, so the flip (`'shipped': True`, the table row, `TestNotShipped` turned round,
the installer suites) goes into the SAME commit that moves the VP 5.5.1 x64 pin onto a commit holding that fix (MC
#40824), never before.

**Not verified:** nothing ran in the game (no live check: the fix is not shipped); the index-0 reading in the game's
own Lua 5.1 (stock) is inferred from Lua 5.1's source and the offline probe on the server's build; whether the
server's stack leftovers at a real `IsNone` call ever hold a unit.

## 31. Upstream #13840 and #13841 (JohnsterID): the Military Overview's and the Squads list's missing units, the plain load screen's progress text; VP 5.5.1 only (ticket 5535, 2026-12-12)

Both by JohnsterID (trusted, D358), merged upstream on 2026-12-12 as squash commits on master: #13841 `cbf5f4f75`
(23:59:32Z, parent `e24a17d6a`), then #13840 `d092acf08` (23:59:53Z, parent `cbf5f4f75`). Taken at the merge commits
(no pull request head is pinned; nothing to follow). Marks: `[C]` source or hash read, `[L]` run. Scripts:
`tools/installer/evidence/5535/` (`blob_ids.sh`, `fetch_files.sh`: GitHub API, read only; `cmp_installed.py`: read only
on test instances; `suites_5535.sh`).

**What they change** `[C]`:
- #13840, `(2) Vox Populi/Core Files/Overrides/MilitaryOverview.lua` and `(4a) Squads for VP/UI/Squads.lua`, +5 -2 each:
  in `BuildUnitList`, the religious unit branch with no spreads left ("Inquisitor") looked up
  `GameInfo.Religions[unit:GetReligion()].IconString`; a Great Prophet whose owner has no religion yet has religion -1,
  the lookup is nil, the index raises, and `BuildUnitList`'s loop stops: that row half filled, every later unit missing,
  each time the screen opens or closes. Now the icon is skipped when there is no religion. (The branch with spreads left
  keeps its unguarded lookup, as upstream has it; that a prophet without a religion has no spreads left is upstream's
  reading `[I]`.)
- #13841, `(2) Vox Populi/LUA/LoadScreen.xml`, one line: the `LoadingLabel`'s colours `35,70,87,200` / `72,156,212,64`
  become `255,255,200,255` / `5,10,10,255`, the EUI load screen's (`(3a) .../LUA/LoadScreen.xml` writes the same numbers
  with dots). Release-5.5.1's `(2) LUA/LoadScreen.lua` already fills the bar with the map layout's progress and sets
  `TXT_KEY_VP_LOADSCREEN_PREPARING_MAP` (lines 125-127), so the text sits over the dark empty bar.

**Overlap and releases** `[C]`: the three files at Release-5.5.1 are byte for byte the merge commits' parents (blob ids:
MilitaryOverview.lua `5f2b0946` in 5.4.8, 5.5, 5.5.1 and the parent; Squads.lua `5db1553b` in 5.5, 5.5.1, the parent;
LoadScreen.xml `f4e272c2` in 5.5, 5.5.1, the parent), so 0638's plain rule: the fixed files are upstream's blobs at the
merge commits. No 5.5.1 row of these files existed. 5.4.8's Squads.lua row (#13463, #13539; fixed `1e0c4fb8...`, which is
5.5.1's own file) stays as it was; D410: neither fix is a crash fix, so no 5.4.8 row; D407: no 5.5 installer is built,
so no 5.5 row. Both in `RELEASES_OF` for Release-5.5.1 only.

**The route: generator rows, not own fixes.** Upstream's bytes are taken unchanged (`FIXES` + the two commits,
`PR_AUTHORS` JohnsterID for both, `PR_WORDS` "the Military Overview's and the Squads list's missing units" and "the load
screen's unreadable progress text without EUI"). The generator laid `.lua` only (upstream-lua-fixes.md 20); it now also
takes the .xml files named in `UPSTREAM_UI_XML` (`(2) Vox Populi/LUA/LoadScreen.xml` only): a UI context's layout file,
loaded through the VFS beside its `.lua` (`import="1"` in the `.modinfo`, line 1377 of v17), not a database file, so MC
#36156's "no installer rows for database XML" (5372) stands and any other .xml is still refused (exit 4). The installed
form is CRLF as for Lua: VP's `.gitattributes` has `*.xml eol=crlf`; the blob has 0 CR bytes, and the MD5 of its CRLF
form is `682F9C799CF8109B56AA3C345C296FBF`, the md5 the `.modinfo` lists for `LUA/LoadScreen.xml` `[C]`; the CRLF form
of `MilitaryOverview.xml` equals the installed file on c5h-551-b (mods), c5h-551-mpk and c5h-551-mpk2 (modpack) by SHA-256
`[L, cmp_installed.py, 2026-12-12 19:2x EST]`, and so do MilitaryOverview.lua (all three) and Squads.lua (c5h-551-b;
the modpacks have no Squads mod). `install.iss` needed no change (a mod-folder row is placed by path, any extension).
The notice and the box's upstream-only words say "files" instead of "Lua files" when an upstream file is not `.lua`
(`notices.vp_fixes_text`, `build_installer.vpfix_texts`).

**The rows** (Release-5.5.1; installed -> fixed SHA-256, fixed size, CRLF):

| Mod folder, path | VP's installed | Fixed | Size | Commit, PR |
|---|---|---|---|---|
| `(2) Vox Populi`, `LUA/LoadScreen.xml` | `7810d824...f634` | `b897a2f0...e247` | 7,557 | `cbf5f4f75`, #13841 |
| `(2) Vox Populi`, `Core Files/Overrides/MilitaryOverview.lua` | `603cf994...2c5c` | `da90426c...e743` | 21,157 | `d092acf08`, #13840 |
| `(4a) Squads for VP`, `UI/Squads.lua` | `1e0c4fb8...b656` | `0e3e4234...25a4` | 36,342 | `d092acf08`, #13840 |

Table: 46 `file` rows (was 43). A 5.5.1 build: `vp_fixes.prs` [13827, 13840, 13841], 10 files in the box (7 + 3).

**Where it reaches** `[C; I for the game's loading]`: VP's installer lays `(2) Vox Populi/LUA/` only in its form
without EUI (the EUI installs c5h-551-b, -mpk, -mpk2 have no such folder: `(3a)`'s LoadScreen files are in effect,
upstream-lua-fixes.md 18), so on an EUI install the LoadScreen.xml row counts as absent and nothing is laid; #13841
matters only without EUI. The Military Overview fix reaches both forms; the Squads fix only where `(4a) Squads for VP`
is installed.

**The clone.** The generator and the build refuse a clone without the commits (exit 2, "lacks the commit"). The keep
clone `C:/c5-64bit-work/5381/fork` (C5_VP_CLONE of the suites) got them on 2026-12-12 19:1x EST, refs added only:
`git -C C:/c5-64bit-work/5381/fork fetch -q https://github.com/VoxPopuliTeam/Vox-Populi.git +d092acf0873e2b037165e86e6ef8b325c4f29045:refs/remotes/upstream/merged/13840`
(`cbf5f4f75` is its parent). Any other clone used for an installer build or the table check needs the same fetch (or
upstream master at or after `d092acf08`).

**Tests** (`[L]` results below): `tools/installer/tests/test_vp_upstream_13840_13841.py` (`python -I`, no Lua): the
rows, the exact chain and hashes from the clone, the files as `build_installer.stage_vpfix` stages them equal upstream's
blobs, the Lua change is exactly the guarded lookup, the label's colours equal EUI's and the release's do not, one line
differs, `vpfix.tsv`'s pull requests, `UPSTREAM_UI_XML` and the only upstream .xml row; and
`test_vp_upstream_13840_lupa.py` (plain python, lupa in the user site, as the own-fix lupa tests): the block from
`-- religious units` to `-- Infixo: ShowXPinMO/end` of each staged file run as `BuildUnitList`'s loop runs it, under
Lua 5.1: the release's block raises "attempt to index" at a prophet without a religion and the units after it get no
row; the shipped block names all five units; with religions both give the same names; both whole files compile. Failing
first on main's installer code (`b4911f529`, `git archive` copy with the two tests): 5 run, 1 failure and 4 errors
(no rows, no `PR_AUTHORS[13840]`), and the lupa file's set-up refused (no rows) `[L, 2026-12-12 19:2x EST]`.
`test_vpfix_build.py` (46 rows, the 5.5.1 upstream rows, `RELEASES_OF`) and `test_vp551.py` (the build's pull
requests and files, "up to 10 files", the box's words, the notice's author lines, "the following 4 files") updated.
Suites `[L, 2026-12-12 19:26-19:46 EST, workstation, suites_5535.sh, plain GAP #42294-#42319, C5_VP_CLONE the keep
clone]`: table check up to date (46 files); the new `-I` test 9 OK (10 in the pytest run, with the `UPSTREAM_UI_XML`
test added during the run); the new lupa test 4 OK; the five own-fix lupa tests 7, 7, 6, 13, 8 OK; `pytest
tools/installer/tests` under `-I` without the six lupa files 365 passed in 1,072 s (5496's 355 + 10; `test_vp551` with
real Inno builds among them, 0 skipped). Evidence: `tools/installer/evidence/5535/acceptance.txt`.

**Not verified:** nothing ran in the game: the Military Overview and the Squads list with a prophet and no religion, and
the plain load screen's text, were not seen live (no game run was asked for this ticket); the modpack form of a VP
install without EUI (none on the test machines); the installer's live placement of the three files on 5.5.1.

## 32. Fork #88: "`vp64helper on` refused with exit code 1" on the VP 5.4.8 installer; the helper's reason now reaches the player (ticket 5564, 2026-12-13)

**The report.** Fork #88 (2026-12-13): the 0.1b8 and the 0.1b8h1 VP 5.4.8 installers both end with "The install failed
and was undone: `vp64helper on` refused with exit code 1 (its line is in <My Games>\Logs\VP64)", VP 5.4.8 installed
"as a mod" (the MODS form), a legitimate copy with all DLC, no logs.

**Reproduction [L, 2026-12-13 14:50-14:56 EST, workstation, scratch layout `C:/c5-64bit-work/5564/mods1`].** VP 5.4.8's
four mods copied from c5h-d (read only) with VP 5.4.8's release DLL (`262aee88...`, from 5567's take; c5h-d's own is
the provisioned test DLL, which the installer refuses with exit 7, runbook 9087), c5h-d's config.ini, a game folder with
c5h-d's `CivilizationV_DX11.exe` and `Assets\DLC\Expansion2`. Installer: 0.1b8h2's VP 5.4.8 `.exe` from 5567's
deliverables (0.1b8h1's VP 5.4.8 `.exe` is not on the workstation and was not downloaded; `P64RunHelper` and the `on`
step are the same code in both), run by `research/06-tooling-and-workflows/evidence/2600/run_installer.py` with
explicit `/DIR`, `/GAMEDIR`, `/P64PROCROOT`.
- The clean MODS form installs (exit 0, `helper on exit code 0`): **the MODS form itself is not the cause**.
- With config.ini read-only the reporter's message comes back word for word (exit 20, rolled back, config.ini's SHA-256
  unchanged), and `<My Games>\Logs` does not exist afterwards: the message names a folder where nothing is written.
- The helper alone (`vp64helper on` with `--config`, `--options`, `--vp64-options` on scratch copies) refuses with exit
  1 for: config.ini read-only; config.ini without `[DisableSystems]`; config.ini UTF-16; VP64Options.ini read-only; an
  unusable `vp64-config-side.ini`; a read-only vpproxy.ini. A duplicated key that is not one of the six A'' keys is
  accepted. Each prints one line `on: FAILED: <reason>` on stdout (scripts `C:/c5-64bit-work/5564/variants.sh`,
  `ro_repro.sh`, not committed).

**Cause [C: code; L: the runs above].** Two faults.
1. The helper prints its reason only to stdout (`vp64helper.cpp` `Out`, `CmdOn`); it writes no log file for `on` or
   `off`. `install.iss P64RunHelper` ran it with `Exec(..., SW_HIDE, ...)`, which discards stdout, and the message
   pointed at `Logs\VP64`. So every refusal of `on` (and of `off` at a removal, and of the stale-record `off`) reached the
   player as a bare exit code. Known since 2026-11-25 (section 17.4's fixture trap) and not fixed then.
2. Which refusal the reporter met is not known (no helper line exists to read). patch64.iss's page check
   (`ConfigIniOk`: the text holds `[DisableSystems]`) passed, so their config.ini holds that text and is neither UTF-16
   nor section-less as a substring; it does not check the line rule the helper uses, nor the read-only attribute. The
   remaining candidates, most likely first: **config.ini read-only** (a common Civilization V tweak to stop the game
   rewriting it; reproduces the report exactly) `[I]`; config.ini with CR CR LF line ends (written in text mode by another
   program; section 17.4: the helper finds no section, the page check passes) `[I]`; an unusable side file of an earlier
   install `[I]`; a write blocked by Windows' Controlled Folder Access or an antivirus (the helper's `WriteAtomic` fails;
   not testable here) `[I]`. The question for the reporter (is config.ini read-only?) is on the 5564 thread (#42839).

**Fix [C: code; L: the suites below] (branch `task-5564-548-installer-helper`; installer files only, no payload change,
so it fits a hotfix installer built from an existing take).**
- `install.iss P64RunHelper` runs the helper through `cmd.exe /D /S /C ""<helper>" <args> > "<{tmp}\p64-helper-<verb>.txt>" 2>&1"`
  (`/D`: no AutoRun commands; `/S`: the outer quotes stripped as they are; cmd returns the helper's exit code). The
  output's non-empty lines, joined by ` / `, are kept in `P64HelperSaid`, logged (`helper on exit code N; it said: ...`)
  and put into the error: "`vp64helper on` refused with exit code 1: on: FAILED: config.ini: config.ini is read-only:
  ...". The same for `off` at a removal and for the stale-record `off`. A missing helper file still counts as "could not
  be started" (code 2), as `Exec` gave it. Known limit: cmd expands `%NAME%` in the command line, so a folder name
  holding a defined variable between two `%` would break the paths (no such Documents path seen). Non-ASCII letters,
  `&` and the apostrophe in the paths pass and the helper's UTF-8 line reads back correctly (`Tést & Üser` in the
  error and the log) [L, scratch runs below].
- `install.iss P64ConfigIniProblem` (called in `P64InstallCore` before any change, only when `on` will run: i2/i3 and
  the player's mode=off not kept): read-only, UTF-16, NUL bytes, and the helper's own line rule for `[DisableSystems]`
  (lines end at LF, one CR before it dropped, UTF-8 BOM skipped, spaces and tabs trimmed, any letter case; a file whose
  text holds the section only with other line ends gets its own message about line ends). Each refusal names the
  remedy and says nothing was changed.
- `patch64.iss` checks (4.5): after `ConfigIniOk`, a read-only config.ini is refused (exit 7) with "Clear its Read-only
  box (right-click the file, Properties), then run this installer again." The attribute is the player's and is left.

**Tests (failing first).** `tools/installer/tests/test_install_removal.py` (InstallRemoveI2): the refusal's own reason
in the error and the log and no `Logs\VP64` in it; the success line logged; read-only, section-less, CR CR LF and UTF-16
config.ini refused before any change (no helper call, no `VP64` folder, the same tree, the attribute kept); a section
in any letter case and spacing after a BOM accepted; a thin install with a read-only config.ini not refused; a refused
`off` names its reason. The stand-in helper (`standin_vp64helper.c`) prints the real helper's line form.
`tools/harness/tests/test_installer.py` `InstallerI2Tests.test_config_ini_read_only_refused_at_the_checks` (exit 7, no
record, attribute kept). Script: `tools/installer/evidence/5564/suites_5564.sh` (one plain GAP on 0136; failing first on
main's `install.iss` through the suite's `P64TEST_INSTALL_ISS` define and main's `patch64.iss` swapped in for the one
page test; then the suites; then a TEST installer of the branch from 5567's 0.1b8h2 VP 5.4.8 take run by
`tools/installer/evidence/5564/scratch_runs.py` on a scratch MODS layout under a user folder named `Tést & Üser`).
**Results [L, 2026-12-13 15:34-16:11 EST, workstation, plain GAP #42909 on 0136, each step through `quietlock run`,
`C5_VP_CLONE=C:/c5-64bit-work/5381/fork`; logs in `C:/c5-64bit-work/5564/suites/`, summary
`tools/installer/evidence/5564/acceptance.txt`].**
- Failing first: InstallRemoveI2 on main's `install.iss` 23 run, 7 failures (exactly the 7 new tests that must fail;
  the any-letter-case and the thin read-only tests pass on main, as they should); the page test on main's
  `patch64.iss` fails (exit 0, not 7).
- The change: `test_install_removal.py` 83 OK; the six lupa files (plain python) 7, 7, 6, 13, 8, 4 OK;
  `pytest tools/installer/tests` (`-I`, the six lupa files left out) 374 passed in 1,296 s.
- `test_installer.py` first ran with 6 failures, all in InstallerRealTests (i3 and stale-i2 installs, exit 20): the
  fixture trap of section 17.4. `Trees` wrote config.ini with `write_text` (CR CR LF), which the new check refuses as
  the real helper would; `Trees` now writes bytes (CR LF). Rerun (GAP #42954): 1 failure, the stale-off test's
  assertion of the old message `(exit 5); nothing was installed` (now `(exit 5: off: FAILED: ...)`), updated; rerun
  (GAP #42956, 16:2x EST): 72 OK.
- TEST installer `VP64-Patch-0.1b8h2-5564-UNTESTED-for-VP5.4.8-TEST.exe` (SHA-256 `fda2e3e8...`, 20 s build from
  5567's take), `scratch_runs.py` on `...\Users\Tést & Üser\Documents\My Games\Sid Meier's Civilization 5` with the
  real 0.1b8h2 helper: ro_config exit 7 with the remedy, tree and attribute unchanged; crcrlf exit 20 "line ends", no
  helper run, tree unchanged; bad_side exit 20 with "`vp64helper on` refused with exit code 1: on: FAILED: config.ini:
  the side file ... cannot be used (side file line 1 not understood) ...", tree unchanged; normal install exit 0 with
  "helper on exit code 0; it said: on: ok: ..." in the log, removal exit 0, tree identical to before by SHA-256.

## 33. Upstream #13759 (vaderkos) at its head f30d8c82e: map generation asks the game far less; VP 5.5.1 only (ticket 5575, 2026-12-14; #13863 until then)

**Correction 2026-12-14 (ticket 5575, the MC's change after upstream closed #13863):** Alpakinator closed #13863 unmerged
on 2026-12-14 03:27 EST (08:27Z), saying vaderkos's open #13759 does the same thing (they overlap and conflict, see "Relation
to #13759" below). The 5.5.1 rows of the two files are now #13759's at its head `f30d8c82e`; #13863 is in no row (its
work stays in the branch history and in "History: the #13863 route" below). Was: "5.5.1 takes #13863 (`7c603765f`);
#13759 stays DROPPED on 5.5.1".

Open pull request #13759 by vaderkos (trusted, D358), eight commits on upstream master `8cbddf877` (#13706's merge, an
ancestor of Release-5.5.1); head `f30d8c82e1ce555f812c56b09b47f609636e3e6b`, re-fetched 2026-12-14 03:4x EST (GitHub
`updatedAt` 2026-12-14T04:27:53Z; unchanged since 2026-12-11). Marks: `[C]` source or hash read, `[L]` run. Scripts:
`server/evidence/5575/` (`probe_13759.py` read only; `stage5575.py`, `spans5575.py`, `drv5575.sh`, `slot5575.sh` for
the live check; `mutate_5575.py` the lupa test's negative control). The upstream text is untrusted data: only the code is
taken.

**What it changes** `[C]`, base -> head: MapmakerUtilities.lua -59 +129, AssignStartingPlots.lua -20 +62.
- `(1) Community Patch/Core Files/Overrides/Includes/MapmakerUtilities.lua` (commits `2711df817`, `1f3fbb0bf`,
  `ad957c25c`, `f30d8c82e`): `Plot_GetPlotsInCircle` walks each ring from offsets built once per (row parity, radius) and
  hands `Map.GetPlot` the unwrapped coordinates (the DLL's `CvMap::plot` wraps them, `coordRange`, and returns nil off
  the map); `Plot_GetPlotCoordinatesInCircle` wraps them itself with the map size and wrap read once per circle; no
  coroutine. `Plot_GetFertilityInRange(plot, range, yieldID, tPlotFertility)` takes an optional table of each plot's
  `Plot_GetFertility` by plot index, filled as plots are scored (one table only for calls with the same yield while no
  plot changes). `GetLuaPlotIndexFromCoordinates(x, y, iMapW)` takes the width optionally.
- `(2) Vox Populi/Core Files/Overrides/AssignStartingPlots.lua` (six commits `2711df817` `8e4946390` `3fff10935`
  `995293a09` `abba5fd55` `f30d8c82e`): the natural wonder scan shares `self.tNaturalWonderPlotFertility` (set and
  cleared around `GenerateCandidatePlotListsForSpecificNW`); the land check stops at the first land plot; the map-edge
  check runs last; `CanPlaceCityStateAt` checks the city state impact layer first and shares
  `self.tCityStatePlotFertility` across the city state placement, from which `GenerateLuxuryPlotListsAtCitySite` drops
  each plot a placed city state clears of ice; `PlaceSpecificNumberOfResources` resumes its plot list scan where the
  last placement stopped.
- The identity argument: the same rings in the same order (except on a y-wrapping map of odd height, where the ring's
  row parity is taken before the wrap; no VP map script wraps y `[C]`), the same sums (the table holds what
  `Plot_GetFertility` would return while the plot is unchanged), and the reordered checks have no side effects. The
  live same-seed check below is the proof on real maps.

**Overlap and the route** `[C, probe_13759.py, 2026-12-14]`: no own fix changes either file; no other ticket's row is
touched. 5.4.8 and 5.5 keep #13759's first six commits (to `abba5fd55`, ticket 5131) with unchanged rows and hashes:
`COMMIT_RELEASES` (new) takes `ad957c25c` and `f30d8c82e` for Release-5.5.1 only; `OPEN_PRS[13759]` moves to `f30d8c82e`
(the six earlier commits are its ancestors, so the 5.4.8 and 5.5 rows stay valid against the moved ref).
`DROPPED[13759]['Release-5.5.1']` (ticket 5384) is lifted: AssignStartingPlots.lua at the base IS 5.5.1's (`338a24a0`),
so its six commits are an exact chain (shipped = upstream's blob at the head); MapmakerUtilities.lua at the base is NOT
(`31a9526d` against 5.5.1's `6189b252`: 5.5.1 adds #13748's squash merge, IsTropical by the rainfall option's name, -1
+27 lines), which is why 5384 refused it. `apply_chain`'s one-line case (the 2026-12-13 "ancestor case", widened): a
commit that may be applied (`APPLY_ON_TOP`), FIRST in its file's chain, whose parent's file is not the release's, is
merged by `git merge-file` (base its parent's file, ours the release's) when its parent commit is an ancestor of the
release (#13759's MapmakerUtilities.lua on 5.5.1) or the release is an ancestor of it (#13863's case); later commits
follow 5131's rule. The four MapmakerUtilities.lua commits merge without a conflict, and the shipped file differs from
5.5.1's by exactly the pull request's own change (-59 +129, line for line), with 5.5.1's IsTropical change kept.

**The rows** (Release-5.5.1; installed -> fixed SHA-256, fixed size, CRLF):

| Mod folder, path | VP's installed | Fixed | Size | Commits, PR |
|---|---|---|---|---|
| `(1) Community Patch`, `Core Files/Overrides/Includes/MapmakerUtilities.lua` | `37093fb0...9c53` | `3ec7d546...d841` | 37,456 | `apply:` 2711df817, 1f3fbb0bf, ad957c25c, f30d8c82e; #13759 |
| `(2) Vox Populi`, `Core Files/Overrides/AssignStartingPlots.lua` | `8f858966...7fed` | `3adeec77...cee2` | 423,702 | 2711df817 ... abba5fd55, f30d8c82e (exact chain); #13759 |

Table: 48 `file` rows (46 on main); 5.5.1's `left` rows: `.luacheckrc` only. A 5.5.1 build: `vp_fixes.prs` [13759,
13827, 13840, 13841], 12 files in the box (6 upstream + 6 own), "slow map generation" in the box's words (#13759's).

**The clone must carry the moved ref.** The generator and `build_installer.py` refuse while a clone's
`refs/remotes/upstream/pr/13759` is not at `f30d8c82e` ("the pull request moved"). On 2026-12-14 the keep clone
`C:/c5-64bit-work/5381/fork` still has it at `abba5fd55` (main's pin), so this branch's checks ran on a scratch clone
`C:/c5-64bit-work/5575/fork` (objects borrowed from the keep clone by `alternates`, the ref moved there). At the merge the
builder's clone needs: `git -C <clone> fetch https://github.com/VoxPopuliTeam/Vox-Populi.git
+refs/pull/13759/head:refs/remotes/upstream/pr/13759` (then main's own 5.4.8 builds need the same ref; their rows are
unchanged). If #13759's head moves again, the generator refuses until the table follows (a new `FIXES` row and pin).

**Tests.** `tools/installer/tests/test_vp_upstream_13759_551.py` (`python -I`, no Lua, 15): the 5.5.1 rows, hashes,
commits and marks; no 5.5.1 `left` row and nothing DROPPED; the 5.4.8 and 5.5 rows keep the six commits and do not take
the two later ones; author, words, pinned head, `COMMIT_RELEASES`, #13863 in no row; 5.5.1's files' hashes and the line
of history (base an ancestor of 5.5.1, ASP equal, MMU not); the one-line case on the real clone (without `may_apply` a
`left` row; with it only the PR's own change; the head commit alone refused, its parent being off the release's line; a
commit skipped in the chain refused); the staged files (ASP = upstream's blob at the head; MMU = 5.5.1 + the PR's own
change, 5.5.1's own later change kept, no `coroutine.wrap`, the ring offsets and the table argument present; each
fertility table opened once and cleared once, in that order); `vpfix.tsv`; the notice (author, the merged-file line,
"not yet merged"). `tools/installer/tests/test_vp_upstream_13759_551_lupa.py` (plain python, lupa, 7): each whole
MapmakerUtilities.lua (5.5.1's, the shipped) under Lua 5.1 on stand-in maps (10x8 x-wrap, 21x13 no wrap, 16x10 both
wraps, 80x52 x-wrap; Park and Miller's generator; `Map.GetPlot` follows `CvMap::plot`'s `coordRange` with C's truncating
`%`): every plot's circle at five radius forms, plots and coordinates, the same plots in the same order; every plot's
fertility at five (range, yield) pairs exactly equal (`%.17g`) without the table, with it and with it again; the plot
index with the width passed; a dropped table entry scored again (without the drop the old score stays); game calls for
every plot of 80x52 at range 3: release 2,105,814, shipped 1,656,854, shipped with one table 350,324 `[L, 2026-12-14]`
(the stand-in's own call count, not the game's cost); the whole shipped files compile. `mutate_5575.py` `[L]`: 9 of 9
mutations of the shipped MapmakerUtilities.lua caught (row parity swapped, ring start, distance weight, one ring cache
for both parities, coordinate x and y wraps dropped, table read at the wrong key, table never filled, x and y swapped).
`test_vpfix_build.py` (48 rows; the 5.5.1 rows first; no 5.5.1 `left` row; 5.4.8 and 5.5 at `abba5fd55`;
`COMMIT_RELEASES`; two hermetic `ApplyOnTopTest` cases, the release ancestor of the commit and the commit's parent
ancestor of the release) and `test_vp551.py` (the build's pull requests and files, "up to 12 files", "the following 6
files", the author and the merged-file line) updated.

**Live check** (ticket 5575; c5h-551-b, VP 5.5.1 mods form, EXE 26577625, 0.1b8h1 for VP 5.5.1 laid by its installer;
Continents, seeds 5575, Standard R F R F and Huge R F R F, R = 5.5.1's files, F = the shipped ones; then VP64 removed and
stock VP arms V1R Standard, V2R Huge with 5.5.1's files; the map plot by plot and the start plots dumped (5113's
`mapdump.py`), Lua errors and "Invalid instance" lines counted in Lua.log) `[L, 2026-12-15 03:40-05:21 EST, SLOT START
#43864, desk 0136; main's server as laid by 0.1b8h1]`. Results (`server/evidence/5575/results5575.tsv`; seconds from
Lua.log's step lines by `spans5575.py`):

| Arm | Files | Map SHA-256 (dump incl. start plots) | Lua errors | Invalid instance | Map gen | Start placement | NW + CS steps |
|---|---|---|---|---|---|---|---|
| S1R, S3R Standard | 5.5.1 | `df1d462c...4266` both | 0, 0 | 0, 0 | 7.156, 7.047 | 6.344, 6.141 | 5.375, 5.140 |
| S2F, S4F Standard | shipped | `df1d462c...4266` both | 0, 0 | 0, 0 | 3.328, 3.234 | 2.359, 2.188 | 1.656, 1.468 |
| H1R, H3R Huge | 5.5.1 | `f8e2500b...fcb2` both | 0, 0 | 0, 0 | 18.657, 20.625 | 16.578, 18.344 | 14.453, 16.188 |
| H2F, H4F Huge | shipped | `f8e2500b...fcb2` both | 0, 0 | 0, 0 | 8.437, 7.969 | 6.203, 5.828 | 4.765, 4.265 |
| V1R Standard, stock VP (VP64 removed) | 5.5.1 | not dumped (see below) | 0 | 0 | 1.313 | 0.688 | 0.469 |

- **Identity:** with the same seed, every arm of a size gives the same dump (every plot's type, terrain, feature,
  resource and quantity, rivers, area, continent art, improvement, owner, and every player's start plot): the shipped
  files make the same maps and start positions as 5.5.1's on Standard and Huge `[L]`.
- **Time under VP64** (n = 2 per arm, so a description, not a graded claim under PERFORMANCE.md): start placement
  Standard 6.24 -> 2.27 s (mean of two, -64 %), Huge 17.46 -> 6.02 s (-66 %); whole map generation Standard 7.10 ->
  3.28 s, Huge 19.64 -> 8.20 s. The two runs of each arm lie within 12 % of each other and the arms do not overlap. Why:
  under VP64 every Lua call into the DLL crosses to the server (fork #90: 2-3 us each, against 0.06-0.6 us in process),
  and #13759 cuts the calls (the stand-in count: 2,105,814 -> 350,324 for one natural wonder scan of 80x52).
- **"Invalid instance!"** `[L]`: none in any of the ten Lua.log files, under VP64 with and without the change and on
  stock VP (V1R) without it. Not reproduced on Continents at either size; the reporter's errors came on a Huge Climatic
  map with their own set-up, so they belong to that map script or set-up, not to #13759 or VP64's map generation on
  Continents (upstream's reviewer said the same: a script-side error). Not tested: Climatic.
- **Stock VP for comparison:** V1R's start placement 0.688 s in process (32-bit, release DLL), against 6.2 s under VP64
  with 5.5.1's files and 2.3 s with the shipped files: VP64 is still about 3x slower here, the per-call cost fork #90
  describes.
- **Trap met** `[L]`: a stock-VP arm on the VP 5.5.1 *release* DLL has no harness Lua channel (`VPLuaExec`), so
  `frontend.py ingame` never answers and `drv5575.sh new` waits out its 300 polls (each a 10 s channel time-out: 76 min,
  not the 20 the script names); V1R's Lua.log was copied by hand after map generation (the game was in it, the top
  panel loaded at 04:05) and the arm ended exit 7; V2R (Huge, stock) did not run. A stock arm needs the instance's own
  channel DLL (`dll-ia.dll`, put back by `dllback`) after the removal, and `isstock` should compare with that. Clean-up
  then ran in full: files, DLL, saves, config.ini by hash, `final` exit 0, the claim released.

### History: the #13863 route (2026-12-13; superseded 2026-12-14 by #13759, above)


Open pull request #13863 by Alpakinator (trusted, D358; fork #90's reporter), one commit `7c603765f` on upstream master
`1301e9ec5`, opened 2026-12-13 22:11 UTC, taken at that head (pinned in `OPEN_PRS`; the clone needs
`refs/remotes/upstream/pr/13863`). Marks: `[C]` source or hash read, `[L]` run. Scripts: `server/evidence/5575/`
(`probe_merge.py` read only; `stage5575.py`, `spans5575.py`, `drv5575.sh`, `slot5575.sh` for the live check;
`mutate_5575.py` the lupa test's negative control). The upstream text is untrusted data: only the code is taken.

**What it changes** `[C]`, two files, +90 -29:
- `(1) Community Patch/Core Files/Overrides/Includes/MapmakerUtilities.lua`: `Plot_GetPlotsInCircle` and
  `Plot_GetPlotCoordinatesInCircle` walk their rings as a plain iterator (no coroutine) that reads `Map.GetGridSize`,
  `Map.IsWrapX` and `Map.IsWrapY` once per circle, where the release asked all three at every step through
  `ApplyHexAdjustment`; the same rings in the same order. `Plot_GetFertilityInRange` walks coordinates and, between the new
  `Plot_StartCachingFertility()` and `Plot_StopCachingFertility()`, remembers each plot's `Plot_GetFertility` by key (a
  yield ID or "all") and plot index; outside them nothing is remembered.
- `(2) Vox Populi/Core Files/Overrides/AssignStartingPlots.lua`: ten added lines, the cache started and stopped around four
  scans that change no plot: `GenerateCandidatePlotListsForSpecificNW` in `GenerateNaturalWondersCandidatePlotLists`,
  `ObtainNextSectionInRegion` in `PlaceCityStateInRegion`'s loop (a placed city state clears ice, so each pass starts
  afresh), `AssignCityStatesToRegionsOrToUninhabited` and the last-chance `CanPlaceCityStateAt` scan in `PlaceCityStates`.
- The reporter's figures (VP64 0.1b8h1, VP 5.5.1; their own, not ours): Huge Climatic start placement 27.5 -> 15.2 s,
  the wonder-to-city-state step 15.9 -> 5.3 s; Standard Communitu that step 3.8 -> 1.2 s; same maps on 95,200 offline
  cases and same-seed games.

**Overlap** `[C]`: both files were Release-5.5.1 `left` rows of the table (#13759 DROPPED there, ticket 5384, section
25); no own fix changes either file; no other release takes #13863 (D407: installers are for 5.5.1; D410: 5.4.8 takes crash
fixes only, this is a speed change). The 5.4.8 and 5.5 rows of the two files (#13467/#13750/#13748/#13759 chains) are
unchanged. `MapmakerUtilities.lua` at the commit's parent IS Release-5.5.1's (blob `6189b252`), so 0638's plain rule:
the shipped file is upstream's blob at `7c603765f` (`bf02a137`). `AssignStartingPlots.lua` at the parent is NOT
(`1113e12a` against 5.5.1's `338a24a0`): upstream's #13736 (Better Lakes, `62d05b2d6`) changed it after 5.5.1 (lake fish,
salt lakes), so upstream's blob would bring #13736 along. Release-5.5.1 is an ancestor of `7c603765f` `[C]`.

**The route: generator rows, and `apply_chain`'s ancestor case.** `vp_lua_fixes.py`: `FIXES` + `7c603765f`,
`RELEASES_OF[13863] = ('Release-5.5.1',)`, `APPLY_ON_TOP` + 13863, `OPEN_PRS[13863]` the head, `PR_AUTHORS[13863] =
'Alpakinator'`, `PR_WORDS[13863] = 'slow map generation'` (said once with the others of that name). `apply_chain` gains
one case: a commit that may be applied, FIRST in its file's chain, whose parent's file is not the release's, is merged
by `git merge-file` (base the parent's file, ours the release's, theirs the commit's) when the release tag is an
ancestor of the commit, so the parent's file is the release's plus upstream's later changes: the merge adds the commit's
own change and keeps the later ones out; a conflict refuses as before (exit 4). After an earlier commit of the chain, or
for a commit the release is not an ancestor of (#13759's on 5.5.1), it refuses as before. `probe_merge.py` `[L]`: the
merged `AssignStartingPlots.lua` differs from 5.5.1's by exactly the commit's own change (-0 +10 lines, the same lines).
A DROPPED pull request's file that a shipped fix also changes now gets that fix's row and no `left` row (it was
refused, "not handled"): #13759's commits are not in the chain. `build_installer.py` makes the same bytes (it calls
`apply_chain` with the table's `apply:` marks); the notice says "Vox Populi 5.5.1's file with the change of upstream
commit 7c603765f... made on top of it" and names "(pull request #13863 by Alpakinator)" (D346).

**The rows** (Release-5.5.1; installed -> fixed SHA-256, fixed size, CRLF):

| Mod folder, path | VP's installed | Fixed | Size | Commits, PR |
|---|---|---|---|---|
| `(1) Community Patch`, `Core Files/Overrides/Includes/MapmakerUtilities.lua` | `37093fb0...9c53` | `202cd8ce...b514` | 37,414 | `7c603765f`, #13863 |
| `(2) Vox Populi`, `Core Files/Overrides/AssignStartingPlots.lua` | `8f858966...7fed` | `bb76f2fa...8cd2` | 422,339 | `apply:7c603765f`, #13863 |

Table: 48 `file` rows (was 46); 5.5.1's `left` rows: `.luacheckrc` only. A 5.5.1 build: `vp_fixes.prs` [13827, 13840,
13841, 13863], 12 files in the box (6 upstream + 6 own). The installed forms on c5h-551-b (VP 5.5.1 mods form) equal the
"installed" column by SHA-256 `[L, read only, 2026-12-13 18:0x EST]`. Neither file is a Modpack Maker `UI\` copy.

**Tests.** `tools/installer/tests/test_vp_upstream_13863.py` (`python -I`, no Lua, 16): the rows, hashes and marks; no
`left` row for the two files on 5.5.1 and #13759 still DROPPED; no other release; author, words, pinned head,
`APPLY_ON_TOP`; the ancestor case (without `may_apply` a `left` row; with it only the commit's own lines; refused for
#13759's `2711df817` on 5.5.1's MapmakerUtilities.lua and for a second commit after the first); the staged files
(MapmakerUtilities.lua = upstream's blob; AssignStartingPlots.lua = 5.5.1's + 10 lines, no `lake_fish_ID`; each cache
start has its stop in the same function, in the four scans' functions in order; the cache functions defined only in the
shipped MapmakerUtilities.lua); `vpfix.tsv`; the notice. `tools/installer/tests/test_vp_upstream_13863_lupa.py` (plain
python, lupa in the user site, 7): each whole MapmakerUtilities.lua (release, shipped) run under Lua 5.1 on stand-in maps
(10x8 x-wrap, 21x13 no wrap, 16x10 both wraps, 80x52 x-wrap; plots drawn from a fixed seed by Park and Miller's
generator, every Map and plot call counted): every plot's circle at five radius forms, plots and coordinates, the same
plots in the same order; every plot's `Plot_GetFertilityInRange` at five (range, yield) pairs, exactly equal (`%.17g`)
with and without the cache and twice cached; both keys in one cached scan; no remembering outside start and stop; game
calls for every plot of 80x52 at range 3: release 2,105,814, shipped 1,664,854, shipped with the cache 71,925 `[L]`
(29x fewer; the stand-in's own calls, not the game's cost); the whole shipped files compile. `test_vpfix_build.py`
(48 rows, the 5.5.1 rows, no 5.5.1 `left` row for the two files, `RELEASES_OF`, `APPLY_ON_TOP`, a hermetic
`ApplyOnTopTest` case for the ancestor rule on a synthetic clone) and `test_vp551.py` (the build's pull requests and
files, "up to 12 files", "slow map generation" in the box, "the following 6 files", the author line and the merged-file
line in the notice) updated.
Trap met `[L]`: a Lua 5.1 LCG of the form `seed * 1103515245 % 2^31` loses its low bits in doubles (products above 2^53):
the first stand-in map was nearly all mountains, every sum 0, and the equality tests passed vacuously; the mutation run
showed it. Park and Miller's `seed * 16807 % (2^31 - 1)` stays exact; the test now also asserts a varied map.

**Relation to #13759 (vaderkos), asked by upstream's reviewer on #13863** `[C, 2026-12-13 18:1x EST; read only: gh, a
fetch into the keep clone's new ref refs/remotes/upstream/pr13759-head-5575]`. #13759 (open) changes the same two files
with the same aims: its 2711df817 scores each plot's fertility once in the natural wonder scan (a per-scan table passed
to `Plot_GetFertilityInRange`), 1f3fbb0bf walks plot circles without a coroutine, and two commits added after our pin,
ad957c25c (circles from cached ring offsets) and f30d8c82e (reuse plot fertility in `CanPlaceCityStateAt`, a table
dropped per plot when a city state's placement changes it). So the two pull requests overlap in purpose and conflict in
text: `git merge-tree` of #13759's head `f30d8c82e` and #13863's `7c603765f` conflicts in BOTH files. Upstream can take
one and rebase or close the other, not both as they stand.
- Taking #13863 alone for 5.5.1 stays correct whatever happens to #13759: our 5.5.1 rows are 5.5.1's files plus #13863's
  own change only (#13759 is DROPPED for 5.5.1, 5384; neither is in Release-5.5.1), checked by hash. If #13759 merges
  first and #13863 is rebased onto it, the merged #13863 is no longer placeable on 5.5.1's bytes (the same fate as
  #13759's on 5.5.1), so the 5.5.1 row stays at the pinned head until a VP release carries the merged code; the
  ticket's "follow the merged form" then means: if #13863 merges unchanged (or only rebased without code change), point
  the row at the merge commit; if its code changes, re-check sameness before moving the row. A later VP release carries
  whichever form upstream merged, and its table is generated against that release (no row).
- The two must never both be in one release's chain: `apply_chain` would refuse the second (conflict, exit 4).
- Found on the way: #13759's head moved on 2026-12-11 (`abba5fd55` -> `f30d8c82e`, two commits on top; the pin is an
  ancestor). The 5.4.8 and 5.5 rows still take the six pinned commits; a clone whose `refs/remotes/upstream/pr/13759` is
  re-fetched makes the generator and `build_installer.py` refuse ("the pull request moved"), which matters for the 5.4.8
  hotfix installers. The keep clone `C:/c5-64bit-work/5381/fork` keeps the pinned ref; the new head is under a separate
  ref only.

**"Invalid instance!" and #13776** `[C, GitHub compare and contents API, read only, 2026-12-13 18:1x EST]`: the reviewer
notes that the reporter's "Invalid Instance!" errors come from the map script and that #13776's clearer messages are not
in the reporter's DLL. Confirmed for VP64: neither 0.1b8h1's DLL pin `0364c5b38` nor the current x64 pin `4035ac846`
(`deps/dll.lock`) contains #13776's merge `0295e0cfc` (both "diverged" from it); both raise the plain
`luaL_error(L,"Invalid instance!")` in `!CvLuaApiInstanceTemplates.h` (line 86), where upstream master names the object.
The current pin does carry the `Unit.IsNone` fix (`GetInstance(L, 1, false)`, section 30's 5498 take).
