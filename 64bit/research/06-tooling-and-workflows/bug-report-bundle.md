# One action, one zip for a bug report (ticket 5456, fork #74)

*Written 2026-12-10 by impl-5456 (account B), branch `task-5456-bug-bundle-plan`. State: **PLAN accepted as written by
the MC (#39127, 2026-12-10), with two conditions: every test and the live bundle pass explicit paths only, never the
helper's defaults (the 5198 incident); the Start-menu entry is removed by the removal, and that is tested. Steps 1 and
2 (the `bundle` verb, the double-click, the popup's button) are built and tested offline: section 4. Step 3 (the
Start-menu entry) and step 4 (BETA-TESTERS.md, the VP64 bug form, the reply on #74) are not done yet.** The request:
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

- Zip with **deflate** (method 8) for text, stored for saves and dumps. Default cap **24 MB** for the whole zip (under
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
  0x0800), deflate (method 8, raw, level 6) only when smaller, else stored; saves and dumps are always stored. Written as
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
  of the two; a save written in the last 10 s is left out and named; a save over 256 MB, a dump over 64 MB is left out.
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
  run on c5h-551-a waits for the MC's GO); `CreateShellLink` against a redirected or roaming Programs folder.
