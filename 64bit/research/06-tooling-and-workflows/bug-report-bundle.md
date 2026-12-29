# One action, one zip for a bug report (ticket 5456, fork #74)

*Written 2026-12-10 by impl-5456 (account B), branch `task-5456-bug-bundle-plan`. State (2026-12-23): **steps 1 to 3 are on main since 2026-12-10 (db0e86cb9e) and in 0.1b9; step 4's player text is
written; the bug form and the reply on #74 are drafts for the MC; section 5 has the paths, the limits and the live check.** Before that: **PLAN accepted as written by
the MC (#39127, 2026-12-10), with two conditions: every test and the live bundle pass explicit paths only, never the
helper's defaults (the 5198 incident); the Start-menu entry is removed by the removal, and that is tested. Steps 1 and
2 (the `bundle` verb, the double-click, the popup's button) are built and tested offline: section 4. Step 3 (the
Start-menu entry) followed the same day.** The request:
fork issue #74 (VoxPopuliTeam/VP64, 2026-12-10): "On vp64 we have to zip the vp64 bit folder, find the savegame, then
find the civ log ... It would be much nicer ... if the 64bit server found the log+savegame + 64bit logs and archived it
all". This file holds the inputs measured for the design (section 1), the PLAN (section 2), the questions to the MC
(section 3) and what was built (section 4).*

## 1. What exists and what was measured

### 1.1 The two report kinds the patch already makes [C, `diagnostic-report.md`, `../03-dll-engine-boundary/error-report-exe-crash.md`]

- **The error report** (D118/D119): written by the proxy (inside the EXE) or the server (after an EXE crash) on a
  failure, into `<My Games>\VP64\reports\<yyyymmdd-hhmmss>\`; the popup (`vp64helper popup` / `failed`, a window of
  its own, buttons "Open folder", "Remove 64bit patch" (failed only), "Close") points at it. Holds 64 KB log tails,
  settings copies, report.txt; no saves, no dumps, scrubbed.
- **The diagnostic report** (ticket 0861): `vp64helper report`, or a double-click on `vp64helper.exe` and Yes. Writes
  `VP64\reports\<stamp>-diagnostic\` and a **stored** zip of it (no compression library in the helper; imports kernel32,
  user32, gdi32, shell32). Holds the newest run folder's `*.log`/`*.txt` (at most 40, each whole up to 256 KB, else
  64 KB head + 192 KB tail), `shell_composite.log`, the settings files, the manifest, report.txt. **Never** saves,
  config.ini, `*.dmp`, the run folder's subfolders, **the game's own logs**. Every text through `ScrubText`.
- Neither is what the VP bug form asks for: the form (VoxPopuliTeam/VP64 `.github/ISSUE_TEMPLATE/bug_report_v5.yml`,
  read 2026-12-10) asks for (5) the save from one turn before (`My Games\...\Saves`, autosave every turn
  recommended), (6) the whole `My Games\...\Logs` folder (logging enabled first), (7) for a crash
  `crashes.log`, `CvAssert.log` and the `.dmp` from the game install's `crashlogs` folder. `docs/BETA-TESTERS.md`
  section 8 tells players to attach the error report folder, or else the newest `Logs\VP64\run\<run>` folder cleaned
  by hand in Notepad; it does not mention the diagnostic report.
- The installer makes no Start-menu entry (`tools/installer/README.md`: `DisableProgramGroupPage=yes`, no `[Icons]`,
  `Uninstallable=no`); the double-click on the helper in `MODS\(1) Community Patch` (or the modpack's DLC folder) is
  the only way in, named on the installer's finished page.

### 1.2 Sizes on the test instances [L, 2026-12-10 15:50 EST, workstation, read only]

Script `C:/c5-64bit-work/5456/sizes.py` (not committed) over the 20 instances under `%USERPROFILE%/c5-instances` and
`F:/c5-instances`; the compression ratio is zlib level 6 on the first 2 MB of each top-level file of `Logs`.

| What | Range seen | Note |
|---|---|---|
| `Logs\VP64` (all kept runs, 10 by rotation) | 0 - 680 MB | the bundle takes only the newest run |
| newest run folder, all files | 1.3 - 34 MB | subfolders (`db\` and others) included |
| newest run folder, top-level files only | 0.4 - 20 MB | what the diagnostic report reads |
| `Logs` top level (the game's and mods' logs) | 0.1 - 854 MB | test instances carry harness pictures (`backbuffer_*.bmp`, 8-14 MB each) and a 299 MB lockstep CSV; a player with VP's logging on has large AI CSVs [I] |
| zlib ratio of top-level log text | 0.05 - 0.52 (mostly 0.06 - 0.15) | 0.36-0.52 where bitmaps dominate |
| newest autosave | 0.17 - 0.41 MB (test games); 1.98 MB for VP55-HUGE_0350-B (huge map, turn 350) | already zlib inside: no gain from deflate |

GitHub's attachment limit for a non-image file (a `.zip`) is **25 MB** (docs.github.com "Attaching files", read
2026-12-10) [C].

Conclusions: (a) a stored zip of one session's patch logs alone can pass 25 MB; with deflate the same text is 5-15 %
of it, so **compression is needed** for a one-zip bundle that does not drop most of the logs; (b) a size cap with a
priority order is still needed for a game with VP's full logging on; (c) the saves are small and incompressible.

### 1.3 Compression options [C for the repository facts, I for the rest]

- zlib is already in the repository's lock (`deps/third-party.lock` `[zlib]`, 1.2.3, linked into the server; notice
  in `tools/installer/notices.py`). 1.2.3 was chosen only because it reproduces the game's save bodies byte for byte;
  the helper needs no such identity. 1.2.3's deflate side has CVE-2018-25032 (memory corruption on some inputs, fixed
  in 1.2.12) [I: severity for our inputs not checked].
- Windows' own `tar.exe` (libarchive, Windows 10 1803 and later) writes deflated zips (`tar -a -c -f x.zip ...`) [I:
  not tried here]; not under Wine, not on older Windows, and it needs the scrubbed copies on disk first.
- A deflate encoder of our own: rejected (reinvention; the test burden of a compressor).

## 2. The PLAN

### 2.1 Where the action lives (recommended: three doors, one code path)

One new helper verb, `vp64helper.exe bundle`, makes the zip. Three ways reach it:

1. **The double-click on `vp64helper.exe`** asks "Make a bug report zip ...?" (the box names what goes in, section
   2.2) instead of the diagnostic report's question; Yes runs `bundle` and opens Explorer with the zip selected.
   `vp64helper report` stays as it is for scripts and the tests.
2. **The error popup** (`popup` and `failed`) gets a button **"Make bug report zip"** beside "Open folder": it runs
   `bundle` with that error report folder added and selects the zip. This is the "crash window" of the ticket; the
   popup appears after the game has ended, so the saves and logs are settled.
3. **A Start-menu entry** from the installer, "Vox Populi 64-bit patch - make a bug report", in the per-user
   programs folder (`{userprograms}`, no administrator rights; the installer runs `PrivilegesRequired=lowest`),
   target `vp64helper.exe bundle --ask`. The removal and an update must delete or replace it (`install.iss`'s
   removal path and its tests). Reason: finding the helper inside `MODS\(1) Community Patch` is the hard step for a
   player; the entry also covers a game that closed with no window at all.

Not chosen: an in-game key or button (diagnostic-report.md section 4: the totals are written at the process's end, a
key needs an input path and words, the copy would add a hitch; and a save may be mid-write); a bundle written
automatically at every failure (time on the failure path, a large duplicate per failure, nobody asked for it).

**D255**: no stock behaviour, picture or play-time cost changes (the action runs only when the player asks), so no
`.ini` key. The Start-menu entry is an installer change without an option [I: the MC rules].

### 2.2 What is packed (zip entry names are relative and fixed; no path from the machine in any name)

`report.txt`'s `[patch]` section names the VP64 release (ticket 5829, 2026-12-19 `[C]`): `VP64 release: 0.1b9h1 (for Vox Populi 5.5.1)`, from
the first line of `VP64-NOTICE.txt` beside the helper. No such line: the notice is missing (older installs) or does not have the installer's
form. The patch's own error report and the server's crash reports carry the same line (release-builds.md 33.5).

Default contents, in priority order (the order the size cap uses, 2.4):

| Entry | Source | Rule |
|---|---|---|
| `report.txt` | made here | the diagnostic report's text (all its sections) plus `[bundle]`: every entry with its source path (scrubbed), size, whole or cut; `[left out]` with the reason of each (size cap, unreadable with the Windows error, being written, opt-in not chosen); `[privacy]`: what was scrubbed and what cannot be (saves, dumps) |
| `patch/` | as the diagnostic report | vpproxy.ini, VP64Options.ini, GraphicsSettingsDX11.ini, manifest.json |
| `error-report/<stamp>/` | the popup's report folder (door 2); else the newest error report folder whose time is after the newest run folder's start | whole (already scrubbed and small) |
| `vp64-run/<run name>/` | the newest run folder by the diagnostic report's rule; top-level `*.log`, `*.txt` | larger per-file cap than the diagnostic report (2.4); subfolders and `*.dmp` left out as before |
| `vp64-run/shell_composite.log` | the diagnostic report's rule (with the newer `.<pid>.log`) | |
| `saves/<file name>` | the newest **two** autosaves across `Saves\single\auto` and `Saves\multi\auto` (by write time: the turn of the problem and the turn before, the bug form's "1 turn before"), and the newest `quicksave*` save in `Saves\single` / `Saves\multi` if it is newer than the older of those two | byte copies, stored (no deflate); a save written in the last 10 s is left out as "being written" |
| `crashlogs/` | `<game dir>\crashlogs\*.log`, `*.txt` (`crashes.log`, `CvAssert.log`) | tails (crashes.log grows over every crash) |
| `game-logs/` | `<My Games>\Logs\*.log`, `*.csv`, `*.txt`, top level only | not `VP64\` (above), not `shell_composite*` (above), not images or other types, not subfolders |

The game folder for `crashlogs` is found as the helper finds it today (`GameDirFor`: vpproxy.ini `game_dir=`, else the
folder above the helper holding the game's EXE: the modpack form) and, for the MODS form, from the newest run's
`server.log` line `remote: exe-crash: watching the EXE (pid N, <path>)`; with none, `[left out]` says so.

**Opt-in only** (a second box, default button No, shown only when such a file exists and is newer than the newest
run's start): the newest `*.dmp` of the game's `crashlogs` and of the run folder. A dump holds the game's memory and
may hold the user name, the Steam id and chat text, and cannot be scrubbed (question Q1).

**Never packed**: config.ini (its patch keys are summed up in report.txt as today), any other save, `MODS`,
`ModUserData`, `cache`, `Text`, screenshots and other pictures, older run folders, the run folder's subfolders, older
composite logs, older error reports, anything outside `My Games` and the game's `crashlogs`.

### 2.3 Privacy (the player decides what is sent)

- Nothing leaves the machine: the helper has no network code; it writes one zip and selects it in Explorer. The box and
  report.txt say: GitHub issues are public; open the zip and delete what you do not want to share before attaching.
- Every text entry goes through `ScrubText` (the profile folder becomes `%USERPROFILE%`, USERNAME / COMPUTERNAME /
  USERDOMAIN become `<user>` / `<computer>`, a SteamID64 `<steamid>`), streamed in pieces cut at line ends.
- Entry names: fixed prefixes plus the source file's own name. Run folder names are `<date>-<time>-<pid>-<n>`;
  autosave and quicksave names are made by the game [I: the autosave name form `AutoSave_<turn> <year>` not checked
  here]; manual saves (named by the player) are never taken.
- Not scrubbable, said in the box and in `[privacy]`: the saves (binary; the pregame block holds each slot's nickname,
  which can be the Steam name [I]), the opt-in dumps, and a Steam persona name inside text logs of a network game
  (`ScrubText` knows the SteamID64, not the persona) [I].

### 2.4 Size

- Zip with **deflate** (method 8) for text and dumps, stored for saves (corrected 2026-12-23, 6030: this said dumps were stored too). Default cap **24 MB** for the whole zip (under
  GitHub's 25 MB), `--max-mb N` to change it.
- Per text file: whole up to 8 MB; larger keeps 1 MB head and 7 MB tail cut at line starts with one marker line (the
  diagnostic report's form). At the measured ratios a full 8 MB log deflates to about 0.4-1.2 MB.
- If the deflated total passes the cap, the lowest-priority entries of section 2.2's order are cut harder (tail 1 MB),
  then left out, last first (game logs by size, largest first; then crashlogs; the saves and the patch's own logs last),
  each named under `[left out: size cap]`. report.txt and `patch/` are never dropped.
- The helper writes the zip as a stream (the 0861 writer builds the whole zip in memory: not for 24 MB in a 32-bit
  process) to `<My Games>\VP64\reports\<stamp>-bugreport.zip.partial`, then renames it. No folder copy beside it
  (Explorer opens a zip; the saves are not duplicated twice). The removal's `/REMOVELOGS=1` deletes it with the rest of
  `VP64\reports`.

### 2.5 Failure behaviour

- The game still running (a `CivilizationV*.exe` process): the box says "close the game first", Yes goes on anyway,
  No ends (exit 0). From the popup the game has already ended.
- A file that cannot be read: `[not attached]` with the Windows error; the bundle goes on.
- The zip cannot be written (disk full, no folder): the `.partial` is deleted, a box says so, exit 1.
- The 5198 rule (a copy of the helper refuses the Documents folder's defaults, exit 6) and the 0930 Wine rules (ask
  under Wine; a prefix without config.ini names `protontricks-launch`, exit 5) apply unchanged.
- Exit codes as `report`: 0 done (also with entries left out for the cap), 1 not written, 2 usage, 5, 6.

### 2.6 Tests

- `proxy/tools/test_vp64helper.py` `bundle_cases`, both layouts (MODS and modpack), under the fake `%USERPROFILE%` with
  planted user name, computer name and SteamID64 in run logs, game logs and crashlogs: the zip passes
  `zipfile.testzip()`; text entries deflated and scrubbed (no planted value in any entry or name); saves byte-equal and
  stored; the two-newest-autosaves and quicksave picks by write time; a save written "now" left out; a dump left out by
  default and in with `--with-dumps`; the game folder found by `game_dir=`, by the EXE above the helper, by the
  server.log line, and not at all; generated large logs (compressible and not) give a zip under the cap with the
  `[left out: size cap]` lines; the head-and-tail cut; an unwritable output folder gives exit 1 and no `.partial`; the
  usage errors; the Wine seam; the copy refusal; the popup's new button through `--no-ui-choice bundle`.
- A zlib round trip unit (text, random bytes, empty, 300 MB streamed) in the helper's builds.
- Under ASan (`--asan`, as the 0861 suite); the build step's import check (still kernel32, user32, gdi32, shell32:
  zlib is static); `tools/export/tests/test_player_texts.py` over the new box and report texts (no ids).
- Installer: `test_installer.py` cases for the Start-menu entry at install, at an update (one entry) and its removal.
- Live: one bundle on a test instance after a short game (c5h-551-a, explicit `--config`, `--options`,
  `--vp64-options`), the zip read back. The real windows (box, popup button, Explorer) cannot be shown on the
  workstation (COMMON 14); a laptop run through the testbed (D63) if the MC wants them seen, else "not verified".

### 2.7 Cost, steps and code touches

Estimate **9-12 h** (the ticket's 4-8 h assumed the diagnostic report's stored zip):

1. Helper `bundle` verb, streaming deflate zip writer, size budget, game folder and save picks, tests (5-6 h):
   `proxy/helper/vp64helper.cpp` (or a new `proxy/helper/helper_bundle.cpp` beside it), `proxy/build_proxy.py` step 5b
   (zlib sources), `deps/third-party.lock` (Q2), `tools/installer/notices.py` (zlib's notice names the helper too),
   `proxy/tools/test_vp64helper.py`.
2. The double-click question and the popup's button (1-1.5 h): `proxy/helper/vp64helper.cpp`, its tests.
3. The Start-menu entry and its removal (1.5-2 h): `tools/installer/patch64.iss`, `tools/installer/install.iss`,
   `tools/installer/tests/test_installer.py`, `tools/installer/README.md`.
4. Words (1 h): `docs/BETA-TESTERS.md` section 8 (also in ticket 5434's touches: the MC orders the two),
   `docs/INSTALL.md`, the installer's finished page text, this file, `diagnostic-report.md`, the runbook line. The VP64
   bug form (`.github/ISSUE_TEMPLATE/bug_report_v5.yml` on VoxPopuliTeam/VP64: one line in items 5-7 "with the 64-bit
   patch: Start menu > ... makes one zip with all of this") goes through the MC's fork process (D346), as does the
   reply on #74.

### 2.8 Risks

- **Privacy in public issues**: saves, dumps and persona names are not scrubbable (2.3); mitigated by the words, the
  dump opt-in and `[privacy]`, not removed.
- **A new third-party dependency in a shipped binary** (zlib in the helper): licence notice, lock entry, the CVE above
  if 1.2.3 is reused.
- **Time and memory**: reads are bounded by the per-file cap (at most 8 MB read per file); scrub plus deflate of a
  worst case of about 100 MB read is a few seconds [I]; the box gives no progress, so a second click could start a
  second bundle (each gets its own name; harmless).
- **The installer's removal** gains a step; the Start-menu folder under a redirected or roaming profile [I].
- **Agents reading bundles**: D308/D323 allow our own diagnostic zips and saves to be downloaded without asking, but not
  "player-made zips of the Logs folder"; the bundle holds the game's logs too (Q4).

### 2.9 Recommendation

Build it as above: one `bundle` verb behind the three doors; deflate through a statically linked zlib of a current
version; saves on by default (two newest autosaves plus a newer quicksave), dumps opt-in with default No; a 24 MB cap
with the priority order; the Start-menu entry in the same ticket. Steps 1-2 first (they alone answer #74), step 3
next, step 4 at the end with the reply on #74.

## 3. Questions to the MC (posted on thread 5456 as #39122)

Answered 2026-12-10 by #39127 ("accepted as written"): Q1 dumps opt-in with default No; Q3 the Start-menu entry in
this ticket, removed by the removal and tested; Q5 and Q2 as recommended (the bundle on the double-click; a current
zlib for the helper, the server keeping 1.2.3). Q4 (agents downloading a bundle without asking) was not answered: until
it is, a bundle attached to an issue is asked for like a player's Logs zip.

- **Q1** Crash dumps: opt-in by a second box with default No (recommended), or never packed?
- **Q2** zlib for the helper: a new lock entry for zlib 1.3.1 from zlib.net with its SHA-256, helper only
  (recommended), or reuse the locked 1.2.3 (CVE-2018-25032 on the deflate side)?
- **Q3** The Start-menu entry: in this ticket (recommended), a later ticket, or not at all?
- **Q4** For the owner: may agents download such a bundle from a VP64 issue without asking, as the diagnostic zip
  (D308/D323), although it holds the game's Logs files?
- **Q5** The double-click makes the bundle instead of the diagnostic report (recommended; `report` stays as a verb)?

## 4. What was built (2026-12-10, impl-5456, branch `task-5456-bug-bundle-plan`)

State at this writing: steps 1-3 built and tested offline (no live game run; the live bundle on c5h-551-a waits for a
desk GO of the MC naming 5456). Step 4's words: `docs/INSTALL.md` section 6 done; `docs/BETA-TESTERS.md` section 8, the
VP64 bug form and the reply on #74 not done (outside this ticket's touches or the MC's).

### 4.1 The helper [C, code; tests below]

- **Verb** `vp64helper bundle [--ask] [--with-dumps] [--max-mb N] [--report <error report folder>] [--config <config.ini>]
  [--options <vpproxy.ini>] [--vp64-options <VP64Options.ini>] [--no-ui]`. `--max-mb` takes 2-1000 (default 24 =
  24,000,000 bytes). It is a config verb: the 5198 copy refusal (exit 6) applies unchanged. Exit codes: 0 written (also
  with entries left out for the cap) or the player said no; 1 not written (`bundle: FAILED: ... no zip was left`); 2
  usage; 5 and 6 as before.
- **Code**: `proxy/helper/helper_bundle.{h,cpp}` (zip writer, deflate through zlib, `ReadCut`, `ReadWhole`);
  `proxy/helper/vp64helper.cpp` `CmdBundle` and the doors. The diagnostic report's sections were moved out of
  `CmdReport` into shared functions (`FindWhere`, `RunFolderFiles`, `DiagSections`, `NewerCompositeLog`) so that the
  bundle's report.txt carries the same text; the 0861 report cases pass unchanged on the refactor.
- **zlib 1.3.1** (deps/third-party.lock `[zlib-helper]`, SHA-256 `9a93b2b7...df23`, from zlib.net/fossils, downloaded
  2026-12-10) is compiled into the helper by `build_proxy.py` step 5b (`helper_zlib_src`: adler32, crc32, deflate,
  trees, zutil; no inflate). The helper still imports only kernel32, user32, gdi32 and shell32 (`test_imports`). Its
  licence is in the installer's notice (`notices.py helper_zlib_text`). The server keeps zlib 1.2.3. Size: the release
  helper grew to 764,928 bytes [C, build of 2026-12-10].
- **Zip writer**: streams each entry as it is packed (never the whole zip in memory), version 20, UTF-8 names (flag
  0x0800), deflate (method 8, raw, level 6) only when smaller, else stored; saves are always stored (dumps are deflated: corrected 2026-12-23, 6030). Written as
  `<stamp>-bugreport[-n].zip.partial` with `CREATE_NEW`, renamed at the end; on any failure the `.partial` is deleted.
  report.txt is written last but put first in the central directory, so a zip tool lists it first.
- **What is packed and in which order**: as section 2.2, with these exact names: `patch/` (vpproxy.ini, VP64Options.ini,
  GraphicsSettingsDX11.ini, manifest.json), `error-report/<name>/` (*.txt *.log *.ini *.json *.cfg of the popup's
  report, else of the newest error-report-named folder made no earlier than the newest run's start minus 2 s; never a
  `-diagnostic` folder), `vp64-run/<run>/` (*.log *.txt, at most 40), `vp64-run/shell_composite.log` and the newer
  `.<pid>.log`, `vp64-run/vpproxy-outside-run.log` and `vpproxy-log-key.log`, `saves/<Saves|ModdedSaves>/<single|multi|
  hotseat>/<auto|quick>/<file>`, `crashlogs/` (*.log *.txt), `game-logs/` (top-level *.log *.csv *.txt of `<My Games>\Logs`,
  smallest first, without `shell_composite*`), `dumps/` (only on yes or `--with-dumps`). Saves: the two newest
  `auto\*.Civ5Save` across every `Saves` and `ModdedSaves` kind folder, plus `quick\*.Civ5Save` when newer than the older
  of the two; a save written in the last 10 s is left out and named; a save over 256 MB, a dump over 256 MB is left out (64 MB until ticket 6042, 2026-12-23).
  Dumps: `crashlogs\*.dmp` newer than the newest run's start, plus the run folder's and the error report's `*.dmp`.
- **The game folder** (for crashlogs): `GameDirFor` (vpproxy.ini `game_dir=`, else the game's EXE above the helper:
  the modpack form), else the newest run's server.log line `remote: exe-crash: watching the EXE (pid N, <path>)` (its
  `%USERPROFILE%` expanded again: the server writes the path scrubbed) [C, server.log of the test instances]; none =
  `game folder (for crashlogs): - (not found (...))` in report.txt.
- **Size**: text up to 8 MB whole, larger 1 MB head + 7 MB tail cut at line starts with the marker `[... vp64helper
  bundle: N bytes of this file left out here; the first 1024 KB and the last 7168 KB are kept ...]`. An entry is packed
  only if the zip so far + its local header + its data + the central directory of all entries + a 1 MB reserve for
  report.txt stays under the cap; a text entry that does not fit is tried again cut to 1 MB (64 KB head + 960 KB tail,
  `cut harder for the size cap`), then left out (`left out for the size cap (N bytes)`) under `[left out]`. The order
  above is the priority, so game logs go first. Measured on the fixture: a 12 MB repetitive log deflates to under
  400 KB; the 3 MB cap with four 9-12 MB random-base64 logs keeps every higher-priority entry [C, test of 2026-12-10].
- **report.txt**: the header `VP64 bug report (Vox Populi 64-bit patch; made on request by vp64helper bundle)`, the
  diagnostic report's sections, `[bundle] (what is in this zip)` with one line per entry (source path scrubbed, size,
  whole/cut, deflated/stored), the game folder and how it was found, the error report, the cap, `[not attached]` (does
  not exist; cannot be read with the Windows error), `[left out]` (size cap, being written, dumps not chosen, over the
  limit) and `[privacy]`; CRLF; scrubbed like every text entry (`ScrubText`: profile path, user, computer, SteamID64).
  *Corrected 2026-12-10 (MC-B review #39314): `ScrubText` also replaces the profile folder's 8.3 short form
  (`GetShortPathNameW` of USERPROFILE, a long user name as `NAME~1`; this workstation's C: makes short names [L]), and every
  zip entry NAME goes through `EntryName` (the scrub, then `< > : " | ? *` to `_`), so `--report` with a folder named
  after the user gives `error-report/_user_/`. The same scrub serves the diagnostic and the error reports' helper
  lines.*
- **The boxes** (title "Vox Populi 64-bit patch: bug report"): with `--ask` the question (it says when a game EXE is
  running: a Toolhelp snapshot for CivilizationV_DX11.exe, CivilizationV.exe, CivilizationV_Tablet.exe), then, when the
  last game left dumps, the dump box with default No. Test seam `VP64HELPER_TEST_ANSWERS=yes,no,...` answers the boxes in
  order; the 0930 seam `VP64HELPER_TEST_WINE=yes|no` answers all of them; with `--no-ui` and no seam each box is printed
  as `box: ...` and takes its default (question yes, dumps no).
- **The doors**: (1) a start with no argument (the double-click) now asks the bundle question and makes the zip (it made
  the diagnostic report; `vp64helper report` stays for scripts); under Wine the same, the no-config case still exit 5.
  (2) `popup` and `failed` show **Make bug report zip** after Open folder when the report folder lies under
  `<My Games>\VP64\reports\` with a config.ini beside My Games (`ConfigOfReport`); it runs the bundle with that report
  (both boxes), adds `Make bug report zip: done, <zip>` to the window's text and logs `Make bug report zip pressed:
  written <zip>` (scrubbed) to the report's helper.log; `--no-ui-choice bundle` for the tests. (3) The Start-menu entry
  (4.2).
  *Corrected 2026-12-10 (MC-B review #39314): the bundle runs on the popup window's own thread, so its boxes are owned
  by the popup (`BundleArgs::owner`, `Asker::owner`: modal to it) and every button of the popup is disabled while it
  runs and put back as it was after (`Bundle(hwnd)`); before, the boxes had no owner and the popup still took clicks,
  so a second press started a second bundle and "Remove 64bit patch" could run in the middle of one. Tested on the
  real window on the suite's hidden desktop (`bundle_window_cases`: BM_CLICK, GW_OWNER, IsWindowEnabled, IDNO).*

### 4.2 The Start-menu entry [C, code; L on hidden-desktop installer runs with the stub include]

`Vox Populi 64-bit patch - make a bug report.lnk` in `{userprograms}`, made by `patch64.iss` `StartMenuPut` (Inno
`CreateShellLink`) after every successful install, target `<patch folder>\vp64helper.exe`, arguments `bundle --ask
--config "<My Games>\config.ini"` (the install's own My Games named explicitly), working folder the patch folder.
Deleted by `StartMenuDrop` after every successful removal and after a failed install that left no helper in the patch
folder; a failed removal leaves it. Only that file name is ever made or deleted. In test mode it is made only in the
folder `/P64STARTMENU=<folder>` names, never in the real Start menu. Not in `install.iss` (the stub include and
`p64test.iss` stay unchanged): the main script is the one that knows `{userprograms}` and the test mode. Known limit
[I]: one entry per player; with two installs (mods and a modpack) the last install's wins and either removal deletes it.

### 4.3 Tests [C, 2026-12-10, workstation, through quietlock]

- `proxy/tools/test_vp64helper.py --scratch <dir> [--asan]`: `bundleunit` (bundle_unit.cpp, 34 checks, then Python
  `zipfile` reads its zips: order, methods, UTF-8 name, a 40 MB streamed entry), `bundle` cases in both layouts (see the
  file's docstring), the copy refusal for `bundle`, the Wine double-click with the bundle question. Every case passes
  `--config` (and `--options`/`--vp64-options` where it matters) explicitly; only the 5198 copy cases exercise the
  default path, inside fake profiles. Result 2026-12-10: 997/997 with `--asan` (both builds), about 14 min through
  quietlock; first finding: the cap case with 9-12 MB random logs passed the 60 s per-run limit under ASan, so its logs
  are 1.2-2.4 MB now (`proxy/evidence/5456/`).
- `tools/harness/tests/test_installer.py` `test_5456_*`: install makes the entry (the .lnk's UTF-16 arguments, working
  folder, helper name checked), an update leaves one, the removal deletes it and not a neighbour file, a failed update
  without a helper deletes it, a failed removal leaves it; test mode without `/P64STARTMENU` makes none. Full suite
  2026-12-10: 71 passed.
- `tools/export/tests/test_player_texts.py` with `helper_bundle.cpp` added to `PLAYER_FILES`: 12 passed.
- **Not verified**: the real windows (the boxes, the popup button, Explorer selecting the zip, the Start-menu entry
  started by a click): no window is shown on the workstation (COMMON 14); a bundle of a real game's folders (the live
  run on c5h-551-a waited for the MC's GO: done 2026-12-10 20:06 with the game at rest, `proxy/evidence/5456/live-c5h-551-a.txt`; the windows:
  section 5.3); `CreateShellLink` against a redirected or roaming Programs folder.

## 5. What a second look found (2026-12-23, impl-5456, branch `task-5456-bundle-finish`)

### 5.1 Which files a run touches when a path is left out [C, code]

- **config.ini**, when `--config` is missing (and always for the double-click, which has no arguments): `VPPROXY_TEST_CONFIG_INI`, else
  `C5_DOCUMENTS\My Games\...`, else the real Documents folder (`cfgini::ConfigIniPath`). For the last two the 5198 rule asks whether this helper is the
  installed patch: a helper under a folder named `c5-instances`, `c5-64bit-work` or `c5-testbed` never is, and ends with 6.
- **vpproxy.ini**: beside the helper. **VP64Options.ini**: `VP64_OPTIONS`, else beside config.ini.
- **The zip has no option of its own**: it always goes to `VP64\reports` beside config.ini. Naming config.ini names the output too. Nothing is written
  to the Desktop or to Downloads.
- **The popup's button** takes config.ini from the report's own place (`<x>\VP64\reports\<name>` with `<x>\config.ini`), never from a default.
- So the one start that cannot name its paths is the double-click: a test sets `VPPROXY_TEST_CONFIG_INI`, and `C5_DOCUMENTS` as a second line.

### 5.2 Limits, said openly [C, code, unless marked]

- **Until ticket 6029 (5.2a) not cleaned, and not said by the box or `[privacy]`:** e-mail addresses, IPv4 and IPv6 addresses, the short Steam id forms (`[U:1:N]`, `STEAM_0:x:y`).
  Only the 17-digit SteamID64 is replaced. None was found in the first 3 MB of each log of the test copies `[L]` 2026-12-23; a log of an internet
  game was not looked at. `docs/BETA-TESTERS.md` section 8 tells the player. Ticket 6029.
- **A save that does not load is usually not in the zip**: only the two newest autosaves and a newer quicksave are. That matters most for the popups of
  5997 (a refused save) and 5245 (a cut save). The player text says to attach it. **Changed by ticket 6030: 5.2b.**
- **A full disk**: a failed write ends in the same way for every entry: the `.partial` is deleted, the box names the Windows error, exit 1. Read in the code,
  not tested with a full disk; tested are the abort of the zip writer (`bundleunit`) and a reports folder that cannot be made.
- **A missing log** is named under `[not attached]`, the zip is made all the same (suite, and the rehearsal below).
- The warning that the game still runs looks at every process of the PC by name, so on a machine with another copy running it is a false alarm.

### 5.2a E-mail, IP addresses, short Steam ids: the rule (ticket 6029), written 2026-12-23 before any count

Replaced in every text file, in the entry names and in report.txt, after the names, paths and 17-digit ids:
- **E-mail** `<email>`: a name, an `@` and a domain with a dot, its last label 2 to 24 letters and not a file ending (dll, exe, lib, obj, pdb, cpp, lua, log, txt, ini, xml, sql).
- **Short Steam ids** `<steamid>`: `[U:1:N]` with or without brackets, `STEAM_x:y:N`.
- **IPv6** `<ip>`: a valid form (eight groups, or one `::`) whose first group is one an address in use has: `2xxx`, `3xxx`, `fc..`/`fd..`, `fe8.` to `feb.`, or
  `::ffff:` before an IPv4 one. So times, hashes and C++ names (`Face::Add`) stay.
- **IPv4** `<ip>` (a port stays): four parts of 0 to 255 not inside a longer word or number; never 0.x, 127.x or 224 and above. A version of four small parts looks the
  same, so in this order: (1) right after a version word (version, ver, v, build, release, driver, runtime, sdk, revision, patch, dll, exe, vp, windows, assembly) it stays; (2) with a port,
  in a `net_*` log, or on a line with a network word (ip, address, peer, host, socket, port, udp, tcp, connect..., remote, lan, nat, endpoint) it is replaced; (3)
  elsewhere it is replaced unless it looks like a version: the first part under 20 and fewer than two of the others 20 or more. What (3) lets through is the price:
  about 1 random address in 700 (19/223 times 0.017), and most of 10.x, on a line that nothing marks as a network line.
- UTF-16 files (with their mark, or every second byte 0) are written into the zip as UTF-8, so that all cleaning works on them.
- **Limit, set before the count: 0 changed version numbers, hashes, coordinates, times and own log lines** over the logs of three real reports or test runs.

**The count (2026-12-23, `[L]`): 0 strings changed**, of any kind, so 0 false hits, in the texts of three players' reports (forks 13, 14, 99: 57 files, 28 MB) and in
478 log files of the test copies (276 MB). They hold 354,000 times, 1,070 long hex numbers, 10,900 C++ names, 583 `@` and 364 plots. What the count does
**not** show: these logs hold no four-part number with every part under 256, only 7 with a larger part (driver and Windows versions, which can never match). So the order
for small versions is proven by planted lines only (`bundle_unit.cpp`, 28 lines). They hold no address either: no log of an internet game was at hand.

**Cleaned** in every text file: user name, this computer's name, profile folder (5456), the 17-digit Steam id (5456), short Steam ids, e-mail, IPv4, IPv6 (6029). **Not cleaned:** Steam
names, other computers' names, a bare 32-bit account number, an address written another way (as one number, or in a provider's host name), the
small IPv4 addresses that (3) lets through, saves, dumps. The box, the closing box and `[privacy]` say "where the helper recognises them".

**Cost** `[L]`: the cleaning alone 5.6 ms per MB (276 MB in 1.56 s). A zip of 61 MB of extra logs, the old and the new helper by turns, two runs each beside other work: 12.6 s
both (medians), so not to be seen; too few runs to say more.

**The diagnostic report** (`vp64helper report`, whose zips players post too) is cleaned by the same function, report.txt included, and says the same in report.txt and in
its closing lines (the ticket was widened 2026-12-23): 13 of its 16 cases failed first. The error report's folder on the player's disk: 5.2c.
Code: `CleanText::CleanPersonal` (proxy/src/clean_text.h, moved there by 6042), `ReadCut`; tests: `report_personal_cases`, `bundle_personal_cases` (every text type in every folder of the zip), `bundle_unit.cpp`. The whole helper suite 2026-12-23: 1367/1367, ASan clean.

### 5.2b The save that would not load (ticket 6030, 2026-12-23)

**What goes in** `[C]`: a zip whose error report comes from a failed load also takes the save that was being loaded, right after the error report and before the
logs, under its folder's name (`saves/ModdedSaves/single/...`), whole and byte for byte. The question names it. When it cannot be told or taken, the
question and the closing box ask the player to attach it, and report.txt says why. The save is only read.

**Which save** `[C]` (`FindFailedSave`, vp64helper.cpp). Only the packed error report is read:
1. It is a failed load when `[failure]`'s code is `save-refused`, `save-refused-count`, `save-incomplete` or `save-mod-mismatch`, or when the last "save stream:" line of
   `server.log.tail.txt` ends "(at the server's end)": the load was still open. Any other report takes no such save, so an old refused save cannot come along.
2. The name is the one in the server's reason, else the one in that line. It is compared, in its cleaned form, with the names of the saves on the disk; it is never
   opened as a path. Searched: Saves and ModdedSaves, four folders deep, no link followed below those two (not tested: no junctions are made in tests).
3. Exactly one save must fit, by size and folder where the report gives them. Several: all named, none taken. A save written after the report is not the file
   that failed: not taken. The size limits hold; a save over them is named.

**The server's side** `[C]` (srv_remote_savemods.cpp). A refused save (5997) stood in the reports as "(no file name)": the DLL's pregame has no name in remote mode. The refusal
now runs the search by the body's first bytes that a mod mismatch already used, and the reason names the save. Every search that finds its save also logs
`save file: '<path below the game's documents folder>' (<n> bytes) is the save being loaded`. The helper uses that line only for the folder and size of a name it has
from the reason or the stream line, so the line of an earlier load cannot mislead it.
The end never depends on the search: it runs on a thread of its own, waited for 3 s at most, under a C++ catch and the structured guard of `srv_lua_stale.cpp`.
A search given up is told so: it logs nothing any more, and the server's end (TerminateProcess) does not wait for it. A line begun in the same instant could still
come; that is harmless. Planted: the search throws, faults, hangs (the end after 3.0 s), comes back late, cannot open the save, cannot list the folder, finds no save.

**Old and new together:** an old server's report without a name works with the new helper (the player is asked to attach the save); a new report with an old
helper gives the zip without the save, as before.
**Not run:** a refused load in the game itself. No real pin with #13690 is in use with an old save here; the cases use reports in the form of 5456's and 5997's live ones.
**Dumps:** 5.2c.

Tests: `bundle_failed_save_cases` (test_vp64helper.py), the `refused*` cases of server/tests/remote/test_savemods.py. Evidence: `proxy/evidence/6030/`.

### 5.2c The error report folder, and large dumps (ticket 6042, 2026-12-23)

**The folder** `<My Games>\Sid Meier's Civilization 5\VP64\reports\<date-time>\` `[C]`: a player may attach its files by hand, so the proxy cleans them by the zip's own rule
(5.2a). One implementation, `proxy/src/clean_text.h`, header only, used by the helper (`HelperBundle::CleanPersonal` calls it) and by the proxy's `ProxyReport::Scrub`, through which
every text of the folder and every scrubbed line of vpproxy.log goes. A settings file in UTF-16 is copied as UTF-8, or neither scrub would see its words. The helper's own
helper.log in that folder is cleaned too. Tests: session_unit.cpp plants all four kinds in each source of the folder and looks into each of its nine files
(10 of 19 checks failed first); helper.log (6042).
After a crash of the EXE the **server** writes that folder (`srv_exe_crash.cpp`, its own scrub): the same header, by path, and the same UTF-16 step since 6042. Its report survives a failed
allocation: a file (or a hash) there is no memory for is named, and when report.txt itself cannot be made, a short one with the stage and the code is written; the popup starts either
way. On main before 6042 a failed allocation there left no complete report and started no popup (2026-12-23, exe_crash_unit). Tests: test_exe_crash_report.py `personal`,
`nomem-file`, `nomem-report` (the unit's own operator new fails); 26 of their 40 checks failed on main's server source.
**The proxy's own writer** (`ProxyReport::Write`, proxy_report.cpp; ticket 6048, 2026-12-23) `[C]`: the same rule. No exception leaves Write: a log tail, the compositor's log,
a copied file or a carried report there is no memory for is named under [attachments] as `(not attached: <file>: not enough memory)` and the rest is written;
a hash without memory says `(not enough memory)`; when report.txt itself cannot be made, a short one (fixed words, the stage and the code, built on the stack, scrubbed
when there is memory for it) is written, Write returns true and its line is `report: LOUD: not enough memory for the whole report: a short report.txt ...`; with no folder
made, `report: FAILED: not enough memory for the report; no report`. `ReportNonFatal` lets nothing out either and starts the popup in every case; the fatal callers
(proxy_rt.cpp, proxy_pacing.cpp, proxy_ui_bridge_rt.cpp) start theirs after Write returns, as before. Tests: session_unit.cpp `nomem-file`, `nomem-report`, `nomem-popup`,
`nomem-after` (the program's own operator new fails from a size on, as exe_crash_unit's): 6 of their 14 checks failed on main's proxy source
(proxy/evidence/6048/red-on-main.txt); session_unit 314/314, under ASan 314/314 (2026-12-23). `[L]` under a real exhausted address space (report_nonfatal_unit's
`stuck (bad_alloc)`, not under ASan): the first Write now ends with the short report.txt and the second report is written at once.
Replaced (2026-12-23, 6048): "The proxy's writer has no such catch: a failed allocation there still ends the report (5945's `stuck` cases show the next one is written)."

**Dumps** `[L]`, the released helper's form (32-bit), dumps that compress like a real one: the limit on the file's size on the disk is 256 MB (`kBunDumpMax`; 64 MB before left out 6041's stack
overflow dump, 67 MB, 0.4 MB deflated). The zip's 24 MB cap counts the deflated size. Memory at its peak: 136 MB for a dump of 67 MB, 502 MB for one of 250 MB
(the file and zlib's worst-case output side by side). No memory for it: the dump is named "not enough memory to pack it" and the zip is made without it (tested in a job
of 300 MB; before, a failed allocation would have ended the helper with no zip). One that does not compress is named as left out for the size cap.
The player's own yes, default No, stays.

### 5.2b The save that would not load (ticket 6030, 2026-12-23)

**What goes in** `[C]`: a zip whose error report comes from a failed load also takes the save that was being loaded, right after the error report and before the
logs, under its folder's name (`saves/ModdedSaves/single/...`), whole and byte for byte. The question names it. When it cannot be told or taken, the
question and the closing box ask the player to attach it, and report.txt says why. The save is only read.

**Which save** `[C]` (`FindFailedSave`, vp64helper.cpp). Only the packed error report is read:
1. It is a failed load when `[failure]`'s code is `save-refused`, `save-refused-count`, `save-incomplete` or `save-mod-mismatch`, or when the last "save stream:" line of
   `server.log.tail.txt` ends "(at the server's end)": the load was still open. Any other report takes no such save, so an old refused save cannot come along.
2. The name is the one in the server's reason, else the one in that line. It is compared, in its cleaned form, with the names of the saves on the disk; it is never
   opened as a path. Searched: Saves and ModdedSaves, four folders deep, no link followed below those two (not tested: no junctions are made in tests).
3. Exactly one save must fit, by size and folder where the report gives them. Several: all named, none taken. A save written after the report is not the file
   that failed: not taken. The size limits hold; a save over them is named.

**The server's side** `[C]` (srv_remote_savemods.cpp). A refused save (5997) stood in the reports as "(no file name)": the DLL's pregame has no name in remote mode. The refusal
now runs the search by the body's first bytes that a mod mismatch already used, and the reason names the save. Every search that finds its save also logs
`save file: '<path below the game's documents folder>' (<n> bytes) is the save being loaded`. The helper uses that line only for the folder and size of a name it has
from the reason or the stream line, so the line of an earlier load cannot mislead it.
The end never depends on the search: it runs on a thread of its own, waited for 3 s at most, under a C++ catch and the structured guard of `srv_lua_stale.cpp`.
A search given up is told so: it logs nothing any more, and the server's end (TerminateProcess) does not wait for it. A line begun in the same instant could still
come; that is harmless. Planted: the search throws, faults, hangs (the end after 3.0 s), comes back late, cannot open the save, cannot list the folder, finds no save.

**Old and new together:** an old server's report without a name works with the new helper (the player is asked to attach the save); a new report with an old
helper gives the zip without the save, as before.
**Not run:** a refused load in the game itself. No real pin with #13690 is in use with an old save here; the cases use reports in the form of 5456's and 5997's live ones.
**Dumps** `[L]`: one of 67 MB is left out by the 64 MB limit on the file's size on the disk (`kBunDumpMax`), not by the zip's cap; deflated it has 0.4 MB.

Tests: `bundle_failed_save_cases` (test_vp64helper.py), the `refused*` cases of server/tests/remote/test_savemods.py. Evidence: `proxy/evidence/6030/`.

### 5.3 The real windows and a real failure

`proxy/evidence/5456/`: `winhelper5456.py` starts the helper on a private desktop, created inside a job that allows one process, and presses its real
buttons after checking the window's process and desktop; `live5456.py` is the session with the game and holds the rule; `rehearse5456.py` rehearses both.
Traps: a finished bundle starts Explorer, which opens on the desktop of the person at the PC, hence the job; the launcher may press only Close on a game's popup;
the helper attaches to its parent's console and then prints the usage in place of the double-click's question, so the starter must have none.
- **Rehearsal** `[L]` 2026-12-23, workstation, 0.1b9h3's helper, a stand-in copy: the popup's button with a real `save-refused` report, the double-click, both to
  a finished zip of 27 entries, each exactly the list this note promises; the double-click of a copy without a named config.ini is refused (exit 6);
  no second process ran. The planted faults of the session, the job, the press, the windows and the zip are each noticed.
- **The live run** `[L]` 2026-12-23 10:47-10:51 EST, c5h-551-old, 0.1b9h3's server, proxy and compositor with this branch's helper (16de8d74...): a save cut after
  three pieces gave the patch's popup "This save file is incomplete" with the button; the launcher closed it. Then the copy's helper on the private desktop: the
  popup's button with this failure's report 39 entries, 4,153,993 bytes; with 5997's recorded save-refused report 39 entries, 4,150,709 bytes; the
  double-click 39 entries, 4,154,037 bytes. Each held exactly the promised list, saves equal byte for byte, no name, path or SteamID64 in a text, no
  e-mail address, IPv4-like number or short Steam id either. A double-click without a named config.ini: refused, exit 6, no zip. The copy went back
  equal by hash (15,528 files). `proxy/evidence/5456/live-c5h-551-old-2026-12-23.txt`.
- Not run: the button pressed in the very popup that the game raised (the launcher may press only Close there; the same helper verb was run again with the same report),
  Explorer's opening of the folder, a zip with a crash dump in it from a real game, a full disk.
