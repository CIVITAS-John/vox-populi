# The diagnostic report on demand (`vp64helper report`, ticket 0861)

*Written 2026-11-28 by impl-0861 (account B), branch `task-0861-diag-report`. Code: `proxy/helper/vp64helper.cpp`
(`CmdReport` and the functions above it). Test: `proxy/tools/test_vp64helper.py` (`report_cases`). The error report it
copies its rules from: `proxy/src/proxy_report.h` / `.cpp` (issue 3521, D119-D124), designed in
`research/07-architecture-decisions/architect-2026-11-14-failure-popup-and-report.md`; the helper's other verbs:
`release-driver.md` W3c.*

## 1. Why

The owner asked on 2026-11-28 whether there is a non-crash form of the error report, for a player whose world draws
wrong (or stutters) but does not fail. There was none: the proxy (`ProxyReport::Write`) and the server write the
report folder only on a failure of the 64-bit path, and players collected the files by hand. Upstream issue 13695
(ticket 0858) showed the cost: the one file with the cause, `shell_composite.log`, was not in the player's report.

## 2. How a player makes it [C, tested 2026-11-28]

*Corrected 2026-12-10 (ticket 5456): the double-click, the installer's finished page and the Start menu now make the
bug report zip (`bug-report-bundle.md` section 4), which carries this report's text as its report.txt; `vp64helper
report` (below) is unchanged and stays for scripts and the tests. The head-and-tail cut of both is now
`helper_bundle.cpp` `ReadCut` (same marker text for this report). The paragraph on the double-click below describes
the state before 5456.*

- **Double-click** `vp64helper.exe` in the patch's folder (`MODS\(1) Community Patch`, beside the proxy DLL; in the
  modpack form the DLC folder that holds the proxy), after closing the game. Started with no argument and without a
  console (no output handle, `AttachConsole(ATTACH_PARENT_PROCESS)` fails), the helper asks in a message box "Make a
  diagnostic report ...?"; Yes makes it, opens Explorer with the zip selected and says where it is in a second box.
  With a console or an output handle (cmd, a test's pipe) no argument still prints the usage and exits 2, as before.
  *Corrected 2026-12-06 (ticket 0930, section 14): under Wine/Proton every start has an output handle, so this rule
  printed the usage to an unseen stdout there; a no-argument start under Wine now always asks.*
- **Command**: `vp64helper.exe report [--config <config.ini>] [--options <vpproxy.ini>] [--vp64-options <VP64Options.ini>] [--no-ui]`
  from the patch's folder. `--no-ui` opens nothing and prints `open: explorer /select,<zip>` (the tests; COMMON
  rule 14). Exit 0 done; 1 the folder, `report.txt` or the zip could not be written; 2 usage (`--report`, `--pid` or a
  `--no-ui-choice` with `report` are usage errors).
- **Installer**: the finished page (`tools/installer/patch64.iss` `DiagReportText`) names both ways and the folder;
  `tools/installer/README.md` "Where players find the reports". No Start-menu shortcut: the installer has none
  (`DisableProgramGroupPage=yes`, no `[Icons]`, `Uninstallable=no`), and one would need its own removal step in
  `install.iss` and the removal tests; the double-click covers the same need. `docs/INSTALL.md` (the player's page) is
  not changed by 0861 (outside its touches): a follow-up line there should name the double-click.

## 3. What it writes [C, tested 2026-11-28]

`<folder of config.ini>\VP64\reports\<yyyymmdd-hhmmss>-diagnostic[-n]\` (the error reports' root, so the removal's
`/REMOVELOGS=1` deletes both kinds and players look in one place; the `-diagnostic` suffix keeps the name apart from
an error report of the same second) and the same files in `<that folder>.zip` beside it: a stored zip (no
compression: the helper has no compression library and its imports stay kernel32, user32, gdi32, shell32), UTF-8
names (flag bit 11), CRC-32 per entry; Python's `zipfile.testzip()` reads it back clean. GitHub issues take a `.zip`,
not a folder.

| File | Source | Rule that finds it |
|---|---|---|
| `report.txt` | made here | sections `[patch]` (the helper's path, the newest run's `vpproxy.log` first line = the proxy's build id, the x64 folder), `[switch]` (what `vp64helper status` reads: config.ini off/on/partial and the keys that differ, VP64Options.ini's state and ServerRenderer, vpproxy.ini `mode`/`failed`), `[runs]` (the run root and why, the run attached, up to 10 run names newest first, the composite log's path), `[system]`, `[attachments]`, `[not attached]` (each file that could not be read, with the Windows error), `[server minidump]` (named, never copied), `[left out]` |
| `vpproxy.ini` | `--options`, else beside the helper | as the other verbs |
| `VP64Options.ini` | `--vp64-options`, else `cfgini::OptionsIniPath` (VP64_OPTIONS, else beside config.ini) | as the other verbs |
| `GraphicsSettingsDX11.ini` | beside config.ini | the EXE's own file |
| `manifest.json` | `<x64 dir>\manifest.json`; x64 dir = `x64_dir=` of vpproxy.ini resolved against the helper's folder, else `VP64` | `proxy_rt_logic.cpp` ParseSettings |
| `shell_composite.log` | `<player>\Logs\shell_composite.log`, player = the folder before the last `MODS` of `<helper dir>\shell_composite.dll`, or config.ini's folder when an `Assets\DLC` pair is on the path; else beside the helper | `proxy_shell.cpp` OutDirFor (the proxy sets VPSHELL_OUT_DIR so) |
| `shell_composite.<x>.log` | the newest `shell_composite.*.log` in the same folder, only when it was written after `shell_composite.log`: a process whose rename of the older log was refused writes `shell_composite.<pid>.log` (ticket 0385); older kept logs (`shell_composite.<stamp>.log`) are not attached | `shell_composite.cpp` PrepareDefaultLog |
| every `*.log`, `*.txt` of the newest run folder (at most 40) | `run_root=` of vpproxy.ini, else `<player>\Logs\VP64\run` by the same player rule applied to `<x64 dir>\run`, else `<x64 dir>\run`; the newest run = the last by name among names of the form `<8 digits>-<6 digits>-<pid>-<n>` (they start with the time) | `proxy_rt.cpp` MakeRunFolder, `proxy_rt_logic.cpp` UserLogsDir, IsRunFolderName |
| `vpproxy-outside-run.log` | `<player>\Logs\VP64\vpproxy.log` (a boot without a run folder: mode=off) | `proxy_rt.cpp` OpenLog |
| `vpproxy-log-key.log` | `log=` of vpproxy.ini | `proxy_rt.cpp` OpenLog |

A file up to 256 KB is copied whole; a larger one keeps its first 64 KB and its last 192 KB, each cut at a line
start, with one line between them naming the bytes left out (the start of a log holds the build and set-up lines,
e.g. the overlay tap's description at the first load, its end the last frames and the pacing totals). The error
report keeps only a 64 KB tail of each log (`kTailBytes`). A name already taken in the folder gets `<n>-` in front.

**Privacy** (the error report's rules, D119/D122: reports go to public issues): every text, `report.txt` included,
goes through `ScrubText`, a copy of `ProxyReport::Scrub` in the same order (the profile folder in UTF-8 and ANSI, with
either separator and JSON's doubled backslashes, becomes `%USERPROFILE%`; USERNAME, COMPUTERNAME, USERDOMAIN as whole
words become `<user>` / `<computer>`; a SteamID64 becomes `<steamid>`). The helper does not link the proxy's sources
(`build_proxy.py` step 5b compiles two files), so the scrub is a copy; a change to one must go to the other (both
files name each other). Never read or copied: saves, config.ini itself (its patch keys are summed up under
`[switch]`), the run folder's `db\` and any other subfolder, `*.dmp` (named with its size only), the EXE's own logs.
The [system] lines are `SystemText`'s without the EXE-process lines (address space, the process's memory): the helper
is not the EXE.

**helper.log follows the same rule** (ticket 0998, 2026-12-01, `[C]` source, `[L]` unit test on the workstation): the
`failed` verb appends one line per step to `<error report folder>\helper.log`, a folder the player hands in. Until 0998
every line was written raw, so the report, config.ini, vpproxy.ini, VP64Options.ini and side-file paths carried the
player's user name (seen in fork issue #22's report, ticket 0994 section 6). Now `Log::operator()` in
`proxy/helper/vp64helper.cpp` passes each line through `ScrubText` before writing it: a path under the profile reads
`%USERPROFILE%\Documents\My Games\...`, a path outside the profile is written whole, user and computer names become
`<user>` / `<computer>`. The console's `failed: ` lines (not handed in, and read by the tests) keep the full path.
The rule for any new file the helper or the proxy writes into a report folder: write it through the scrub.

## 4. An in-game key: not worth it now (decided 2026-11-28, from the error report's code) [C]

`ProxyReport::Write` runs inside the EXE (the proxy DLL) and its `Input` is filled by the boot and failure paths of
`proxy_rt.cpp`, `proxy_pacing.cpp`, `proxy_route_s.cpp` and others. A key in the game could call it with an
"on-demand" stage and would add what only the running EXE knows: the SHA-256 lines of the DLLs and server.exe, the
`[session]` masks, the `[exe]` build line, the `[mods]` list from the mods database, and the live process's memory and
address-space lines. Against it:

1. The problems the report is for are in the logs after the game: a wrong picture's cause is in
   `shell_composite.log` and the server's logs, a stutter's numbers in the pacing lines, and the pacing totals are
   written only at the process's end (ticket 0697). A mid-game report would miss them.
2. A key needs an input path in the EXE (the proxy's keyboard hook work, ticket 0720, is about the EXE's own hook),
   a binding that does not clash with the game's or EUI's keys, and words for the player; or an in-game button, which
   is front-end Lua outside the patch's DLL path.
3. Writing a megabyte of copies on the game's thread during a stutter adds a hitch to what the player reports.
4. The extra sections are mostly in `vpproxy.log` already (the boot lines name the pack check, the purity check and
   the build id), which the helper's report carries.

Revisit when a report case needs the live process state (memory, address space): the cheapest form is then a Lua
channel command or key that calls `ProxyReport::Write` with stage `on-demand`, proxy-side, in its own ticket.

## 5. The error report and the two files (acceptance 2 of 0861)

The error report's `shell_composite.log` tail and a whole copy of `GraphicsSettingsDX11.ini` go into
`proxy_report.cpp` (one place for every caller) by ticket 0858 (impl-0858b, branch `task-0858-fix`), on MC-B's word
of 2026-11-28 (#20450/#20453): 0861 does not touch that file. Until 0858 merges, an error report lacks both; the
diagnostic report carries both.

## 6. Tests [L, 2026-11-28, workstation]

`python -I proxy/tools/test_vp64helper.py --scratch C:/c5-64bit-work/0861/scratch3 --asan` -> `test_vp64helper:
517/517 checks passed` (under 2 min with `--asan`). 28 checks per build are the report's: two layouts,
MODS and the modpack form, under a fake `%USERPROFILE%` with fake user and computer names and a SteamID64 planted in
the logs and settings; the zip against the folder byte for byte; the files present and left out (an older run, a
folder that is not a run, an older kept composite log, the dump, a save, the run's database); a newer
`shell_composite.<pid>.log`; no name, id or profile path in any file; the head-and-tail cut; report.txt's sections; a
second report's own folder and a missing file under `[not attached]`; three usage errors. The ASan build runs every
case with no AddressSanitizer report; the build step (`build_proxy.py` step 5b) checks the imports stay kernel32,
user32, gdi32, shell32. The installer: `test_installer.py -k test_finished_page` passes (the i3 fixture build with the
new paragraph), and a scratch check of the same fixture's finished page found the new paragraph's words.
Not verified: the double-click's message boxes and the Explorer call (no window on the workstation, COMMON rule 14),
and a report on a real player install.

helper.log (ticket 0998) [L, 2026-12-01, workstation, `--asan`]: `test_vp64helper: 701/701 checks passed`; 6 checks
per build (`helper_log_cases`): under a fake `%USERPROFILE%` with fake user and computer names, `failed` with
`--no-ui-choice remove` writes the report, config.ini and vpproxy.ini as `%USERPROFILE%\...`, no user name, computer
name or profile path in any line; a vpproxy.ini outside the profile is written whole; the console line keeps the full
path. Negative control: with the one-line fix reverted, 3 of the 6 fail (`350/353`).

## 7. The HAGS line in both reports (ticket 0869, 2026-11-28)

*impl-0869 (account B), branch `task-0869-hags-line`. Code: `proxy/src/proxy_hags.h` (header only), called at the end
of `proxy_report.cpp` SystemText (the error report) and of `vp64helper.cpp` SystemLines (this report).*

**Why.** lead-0686's request of 2026-11-28 (D303): the product's ring hand-over waits on a cross-process GPU fence that
the OS GPU scheduler resolves, and Hardware-accelerated GPU scheduling (HAGS) changes that scheduler; every frame-rate
report with the 5x slowdown so far is on AMD. A report without the HAGS state cannot be read against it. Changing HAGS
is a system setting plus a restart of Windows, which agents never do (AGENTS.md section 4); reading it is harmless.

**What is read [C, the code and its tests].** `HKLM\SYSTEM\CurrentControlSet\Control\GraphicsDrivers`, value
`HwSchMode` (REG_DWORD), the value the Settings switch "Hardware-accelerated GPU scheduling" (System > Display >
Graphics) writes: absent = the OS and driver default, 1 = off, 2 = on. The key is opened with `KEY_QUERY_VALUE` only
(a standard user may read it; no administrator rights, nothing written). The meaning of 1 and 2 is Microsoft's
documented one `[I]` (not checked against a Windows source here). WOW64 does not redirect `HKLM\SYSTEM`, so the 32-bit
EXE and the 32-bit helper read the same value as a 64-bit process `[I]`.

**The line** (last line of `[system]`, after the display lines, in both reports):
```
gpu scheduling (HAGS): <state>; HKLM\SYSTEM\CurrentControlSet\Control\GraphicsDrivers, as set (in effect after a restart of Windows)
```
`<state>` is one of: `HwSchMode absent = the OS and driver default` (no value, or no key); `HwSchMode 1 = off`;
`HwSchMode 2 = on`; `HwSchMode <n> = not a value Windows documents (1 off, 2 on)`; `HwSchMode not a DWORD (type <t>,
<b> bytes)` (also a value longer than 4 bytes, ERROR_MORE_DATA); `not readable (the key's open: error <e>)`;
`not readable (HwSchMode: error <e>)`; `not readable (advapi32 not available)`.

**Reading a report against it.** The value is the setting as stored, not proof that the scheduler runs in that mode:
a change takes effect only after a restart of Windows, and a GPU or driver without HAGS support runs without it
whatever the value says. "Absent" is common: Windows writes the value only once the player moves the switch, and the
default then depends on the Windows version and the driver. If a report case needs the mode in effect, the next step
is `D3DKMTQueryAdapterInfo` with `KMTQAITYPE_WDDM_2_7_CAPS` (fields `HwSchSupported`, `HwSchEnabled`) from gdi32 by
name; not done by 0869 (outside its acceptance) `[I]`.

**Tests [L, 2026-11-28, workstation].** `proxy/tools/rt_tests/session_unit.cpp` TestHags (run by
`python -I proxy/tools/test_proxy_session.py`): a fake registry for the three values of the acceptance (absent, 1, 2),
the key, value name and access asked for (HKLM, the GraphicsDrivers key, `KEY_QUERY_VALUE` only) and the key closed;
negatives: no key, the open refused, the query refused, a string value, a value longer than a DWORD, the values 0 and 3,
no advapi32; and SystemText on the real registry has exactly one such line, last *(2026-11-28, ticket 0877: no longer last: the two overlay lines of section 8 follow it; the check now asks for them right after it)*. `proxy/tools/test_vp64helper.py`
(report cases): report.txt holds one HAGS line of a known form under `[system]`. Results (2026-11-28 14:30):
`test_proxy_session.py --only unit --asan` 15/15 (session_unit 177/177 in the clang-cl -m32 build and under MSVC
ASan, no AddressSanitizer report); `test_vp64helper.py --asan` 533/533, the helper's imports still kernel32, user32,
gdi32, shell32. The workstation's value: `HwSchMode absent = the OS and driver default` `[L]`. Evidence:
`proxy/evidence/0869/acceptance0869.txt`. Not verified: the full proxy DLL build (`build_proxy.py`), an error report
from a real failure, a machine with the value 1 or 2 (only the fake).

## 8. Overlays in both reports and in `vp64helper status` (ticket 0877, 2026-11-28)

Fork issue #14's grey world was RivaTuner Statistics Server (RTSS) hooking the game's Present
(`../05-graphics-composition/hooks-overlays-and-ceg.md` section 7). Neither report could name it: the helper's report
showed only the compositor's raw hook bytes. Now, from `shell/common/vp_overlays.h` (no path in any line):

- **The error report** (`proxy/src/proxy_report.cpp` SystemText, in the EXE) and **the server's report**
  (`server/src/remote/srv_exe_crash.cpp` SystemText): after the HAGS line, `overlays in this process (the EXE)` /
  `(server.exe): <modules or "none of the known ones">` and `overlay programs running: <programs or "none of the known
  ones">`.
- **server.log** at kRt_Boot: `overlay: in server.exe: ...` and `overlay: in the EXE (pid N): ...` (the EXE's modules
  through a module snapshot of its pid), and the LOUD line when RTSS is in either.
- **`vp64helper status`**: `status: overlay programs running: ...`, one `status: last game (shell_composite.log): <line>`
  per distinct `LOUD: overlay` line of the last game's compositor log (at most 4; the compositor writes them since 0877
  step 2, 2026-11-28: the scan's line, a lost hook, command lists with no Present; research/05
  hooks-overlays-and-ceg.md section 7), and one `status: WARNING: ...` naming RTSS with the way out. The exit
  code stays the switch's.
- **`vp64helper report`**: the programs line in `[system]`, then `overlay lines of the last game (shell_composite.log):
  <n or none>` with the lines, and the same WARNING; it is also said to the player first (after 0872's grey-world
  warning), in the message box and the console lines.

The player's message: "RivaTuner Statistics Server (RTSS) is running: with it the 64-bit patch's world stays grey.
Close RivaTuner Statistics Server (and MSI Afterburner, which starts it) before you start the game, or set RTSS's
Application detection level to None for CivilizationV_DX11.exe and server.exe." (from the compositor's line instead:
"In the last game RivaTuner Statistics Server (RTSS) or another overlay was hooked into the game ..."). The RTSS
setting is the product's per-program switch, from its documentation, not tried `[I]`.

**Tests [L, 2026-11-28, workstation].** `proxy/tools/rt_tests/session_unit.cpp` TestOverlays (through
`test_proxy_session.py --only unit`): the tables (RTSS grave in any case, the Steam overlay not), Describe and the LOUD
text, the jump decoding with the bytes of the player's report (E9 to 0x0AE56570 and 0x70ED004A), EB, FF 25 through a
reader, push/ret, an unhooked prologue; live: this process has none, a stand-in `RTSSHooks.dll` (a copy of the test
program mapped with `DONT_RESOLVE_DLL_REFERENCES`, nothing run) is found by GetModuleHandleW and by the snapshot and
gone after FreeLibrary, a pid that does not exist gives its error. `proxy/tools/test_vp64helper.py` overlay cases: no
warning on the workstation, a copy of Windows' PING.EXE named `RTSS.exe` running for a few seconds named in status
and report with one WARNING each, not named once it ended, the compositor's LOUD line shown once (repeats folded) with
its warning, the report's section and no fake user name. `server/tests/remote/test_exe_crash_report.py` and
`test_dll_fatal_report.py` (part 1, the unit): both server.log lines and both SystemText lines, the 64-bit unit reading
its 32-bit stand-in EXE's modules without an error. Results: session_unit 201/201 (and under `--asan`: 15/15, no
AddressSanitizer report), test_vp64helper 295/295 (585/585 with `--asan`), test_exe_crash_report 108/108,
test_dll_fatal_report 45/45. Evidence: `server/evidence/0877/`. Not verified: the full proxy DLL and server.exe builds
(`build_proxy.py`, `build_server.py`; the changed files compiled by the tests' own builders), real RTSS (never run on
our machines). The compositor's part: step 2 (`shell/tests/test_overlay_hooks.py` 5/5, research/05
hooks-overlays-and-ceg.md section 7).

## 9. The frame hand-over's sync in both reports (ticket 0875, 2026-11-28)

Epic 0686 F1: a CPU-sync fallback of the ring costs about +2.8 ms a frame on NVIDIA and was silent before 0875. Design and
the reason codes: research/05 [shared-texture-and-compositor.md](../05-graphics-composition/shared-texture-and-compositor.md)
section 18.
- **Error report** (`proxy_report.cpp` `SystemText`): the last `[system]` line, `frame hand-over: ...` (the ring's
  generation and sync, and for a fallback the step and its HRESULT), from the compositor's export `VPShell_RingSync`;
  `frame hand-over: no compositor in this process` when none is loaded.
- **`vp64helper report`**: after the overlay lines, `frame hand-over of the last game (shell_composite.log): <the last
  ring generation line, or "no ring generation in the log">`, the `ring_*` keys of the log's last `pacing totals:` line,
  and `CPU-sync fallback lines (LOUD: ring sync): <n or none>` with up to 3 distinct lines.
- Tests: session_unit (the no-compositor line ends `SystemText`), test_vp64helper `ring_sync_cases` (2 cases). Results:
  section 18.5 of the research/05 file.

## 10. The patch's own x64 DLL is not "another game DLL" (ticket 0903, 2026-11-29)

**Symptom** [L, MC-B #21947, 0875's smoke on main 16c74cb27, c5h-55-a, VP 5.5 mods form]: `[game DLL]` said
`game DLL also in MODS: ...\MODS\(1) Community Patch\VP64\CvGameCore_Expansion2.dll` and the report's first line was
the WARNING "Another game DLL is in your MODS folder (...)", about the patch's own 64-bit DLL. 0872's `FindGameDlls`
(installer-notes.md section 18) left out only the helper's own folder, and the x64 folder `VP64\` sits under it.

**Which layouts it hits** [C: `tools/release/pack.py` `X64_DLL_PACK`; L: the smoke's prep log, MC-B #21984]:
- The installer's layout: **no**. The pack names the x64 DLL `CvGameCore_Expansion2_x64.dll` (issue 2606,
  2026-11-17, installer-notes.md section 15), and the search matches only the exact name `CvGameCore_Expansion2.dll`.
  The real 0.1b5h2 installer laid on c5h-55-c gave `game DLL also in MODS: none` (impl-0868, #21982) [L]. The premise
  that every player's report carried the warning was an [I] and is withdrawn (MC-B #21984).
- It does hit any `VP64\` that holds the build's name `CvGameCore_Expansion2.dll`: (a) `tools/instances/provision.py
  set-proxy` without `--x64-name` (the default; the 0875 smoke's layout: "VP64\: server.exe, CvGameCore_Expansion2.dll,
  ..."), so every test instance laid that way; (b) a pack built before 2606; (c) a hand copy of a build's `bin\`.
- The installer's own Checks page (`tools/installer/patch64.iss` `OtherGameDlls`, CpDir left out) has the same shape
  and the same three cases; it is not changed by 0903 (outside its touches; reported to the MC on thread 0903).

**Fix** [C, `proxy/helper/vp64helper.cpp`]: `CheckGameDll` takes vpproxy.ini and resolves the x64 folder by the
proxy's rule (`x64_dir=`, quotes dropped, relative to the helper's folder, a leading `.\` dropped; default `VP64`: the
same `ResolveW` the report's `x64 folder:` line uses); `FindGameDlls` leaves out both folders (full paths, case-blind).
A `CvGameCore_Expansion2.dll` anywhere else under MODS (two levels) is still named and still warns. Status and report
both go through it.

**Tests** [L, workstation, 2026-11-29]: `proxy/tools/test_vp64helper.py` `gamedll_cases`, layout `mods-vp64` (the
installer's vpproxy.ini text, `x64_dir=VP64`): the pack's `_x64` name gives MODS none; the build's name in `VP64\`
gives MODS none and no WARNING in status and in report.txt; another mod's DLL beside it is named and warns, the VP64
one not; layout `mods-x64dir` (`x64_dir=".\Pack64"`): its DLL left out, and then a DLL in `VP64\` is named (negative).
`python -I perf/quietlock/quietlock.py run --who <t> --what "test_vp64helper" -- python -I proxy/tools/test_vp64helper.py
--scratch F:/c5-64bit-work/<t>/scratch --asan` -> 605/605 (clang and ASan; buildstep included). Against the source before
the fix (main 3b69ce67b) the five checks on the build's name fail and the other 299 pass (299/304, no ASan).
Not verified: the fixed helper on a real installer-laid install (that layout never matched; the next take after
0.1b5h2 carries it).

## 11. The DXGI adapters and each process's adapter in all three reports (ticket 0942, 2026-11-29)

*impl-0942 (account A), branch `task-0942-report-adapters`. Code: `shell/common/vp_adapters.h` (header only, by
relative path, like `vp_overlays.h`), called by `proxy/src/proxy_report.cpp` (`AdapterText`, the error report, in the
EXE), `proxy/helper/vp64helper.cpp` (`CmdReport`, the diagnostic report) and `server/src/remote/srv_exe_crash.cpp`
(`SystemText`, the server's report). Test: `proxy/tools/test_vp_adapters.py` with `proxy/tools/rt_tests/adapters_unit.cpp`.*

**Why.** Fork issue #14's second reporter (ticket 0940; research/05
[hooks-overlays-and-ceg.md](../05-graphics-composition/hooks-overlays-and-ceg.md) section 8): on a hybrid-graphics
laptop the EXE drew on the integrated GPU and the server on the discrete one, every shared-texture open failed
0x80070057, and the game ended with `render-fog`. The reports named the displays (`EnumDisplayDevices`, which on such a
laptop lists only the GPU the panel hangs on) but not the DXGI adapters, nor which one each process used; the
composite's `host adapter` line had been pushed out of the 64 KB log tail by the held-frame lines. 0940's report-gap
list item 1 is this ticket.

**The lines** (the last lines of `[system]` in all three reports; the error report after `SystemText`'s ring line, the
diagnostic report after the frame hand-over lines, the server's report after the overlay lines) [C, the code and its
tests]:
```
dxgi adapters: <n> (as DXGI lists them when this report was made; a LUID is new at each start of Windows)
dxgi adapter <i>: <name>; LUID <16 hex>; dedicated video memory <m> MB[ or more (the most a 32-bit process is told)]; display outputs: <\\.\DISPLAYk (display <j>, on the desktop)>, ... | none
renders on, the EXE (its composite device): dxgi adapter <i>, <name>, LUID <hex> (from shell_composite.log's "host adapter" line)
renders on, the server (its device): ... (from server.log's "using adapter" line)
rendering adapters: the EXE and the server draw on the same adapter | DIFFERENT: the EXE draws on X (LUID ..), the server on Y (LUID ..); shared textures cannot cross adapters (...) | not compared (not both known)
```
- **The list**: `CreateDXGIFactory1` (else `CreateDXGIFactory`) from dxgi.dll by name, `EnumAdapters` /
  `GetDesc` / `EnumOutputs` (DXGI 1.0 types only: the proxy's and the helper's toolchain has the SDK v6.0A `dxgi.h`,
  which has no DXGI 1.1). No device is made, no window. The output's display index `j` is the `EnumDisplayDevicesA`
  index the reports' `display <j>` lines count, so a reader sees which adapter the panel hangs on (on an Optimus
  laptop the discrete GPU has `display outputs: none`). An adapter whose `GetDesc` fails is listed as `(not readable:
  0x...)`; a factory that cannot be made gives `dxgi adapters: not readable (...)`.
- **Each process's adapter** comes from the logs every report already reads, so each report names both: the
  compositor's `host adapter '<name>' LUID <hex>` (shell_composite.cpp, at the device's adoption) and the render host's
  `using adapter '<name>' LUID <hex> (...)` (srv_render_host.cpp `PickAdapter`, again after a follow or a re-created
  device: the last line wins). The file is read whole, in 64 KB pieces (constant memory, at most 512 MB), not from the
  64 KB tail, so the held-frame lines no longer hide it. The LUID is matched against the live list; a LUID that is not
  in it (Windows started again since the game, or the adapter is gone) is named with its log name and said so.
- **Which files.** Error report (in the EXE): `ShellCompositeLog()` (0858's rule: VPSHELL_LOG, VPSHELL_OUT_DIR, the
  compositor's folder; the `.<pid>.log` of a refused rename) and `<run folder>\server.log`. Diagnostic report: the
  same `shell_composite.log` path the report attaches (`CompositeLogPath`) and the newest run folder's `server.log`.
  Server's report: VPSHELL_LOG, else `VPSHELL_OUT_DIR\shell_composite.log` (inherited from the EXE when the proxy set
  it before the server's start), else `<player>\Logs\shell_composite.log` (`PlayerDir`, the proxy's `OutDirFor` rule);
  the EXE's `shell_composite.<pid>.log` is not looked for there; and its own run folder's `server.log`.
- **Privacy**: adapter names, LUIDs, memory sizes, `\\.\DISPLAYn` names. No vendor or device id (the unit test plants
  both in the fake and checks neither reaches a line), no serial, no path. The helper's lines go through `ScrubText`
  like every other line.
- **A 32-bit process is told at most 3072 MB** of dedicated video memory [L, 2026-11-29, workstation]: the RTX 4080
  reads as 16048 MB in the x64 build of the unit test and as 3072 MB in the x86 builds (clang-cl VC9 and MSVC ASan).
  The EXE's and the helper's lines therefore say `3072 MB or more (the most a 32-bit process is told)` at the cap; only
  the server's report has the full size. Which adapter the server picks (the largest) is in its own `using adapter`
  line, not in the 32-bit lists.

**Not done here (0941's item 2, moved to 0942's log by the MC).** The server's fatal reason naming both adapters when a
tap open fails with 0x80070057 needs `srv_render_scene.cpp`, `srv_render_host.cpp` or `srv_overlay_tap.cpp`, held by
0042, 0886 and 0922 on 2026-11-29: a follow-up once they merge. The reports' `rendering adapters: DIFFERENT` line
already names both after such a failure.

**Tests [L, 2026-11-29, workstation].** `python -I perf/quietlock/quietlock.py run --who <t> --what test_vp_adapters --
python -I proxy/tools/test_vp_adapters.py --scratch <dir> --asan` -> `test_vp_adapters: 11/11 checks passed`
(about 1 min): `adapters_unit` 48/48 in each of three builds, x86 (clang-cl -m32, VC9 headers, SDK v6.0A), x64
(clang-cl -m64, VS 2022) and MSVC x86 `/fsanitize=address` (its canary caught, no AddressSanitizer report). The unit:
the LUID form; the log lines (the compositor's, the server's last after a follow, lower-case hex, CRLF, a marker
without a LUID, a LUID on the next line, empty text); the file reader (a line across a 64 KB piece, a last line
without a line end, a cap and a line after it, a missing file, no path); the list, use and verdict lines exactly, the
callers' no-file reasons (no log name then: 0858's negative check in session_unit asks that a report without a
compositor never names `shell_composite.log`); a
fake DXGI factory (four adapters: outputs with and without a display index, none, two, a `GetDesc` failing
0x8007000E, a LUID with a high part; `EnumAdapters` failing 0x887A0001; zero adapters; the factory failing
0x887A0004; every fake object released); and the real dxgi.dll once (at least one adapter, all named, LUIDs unique).
This machine: `dxgi adapter 0: NVIDIA GeForce RTX 4080; LUID 000000000000E08C; ... display outputs: \\.\DISPLAY1
(display 0, on the desktop), \\.\DISPLAY2 (display 1, ...), \\.\DISPLAY3 (display 2, ...)`, `dxgi adapter 1: Microsoft
Basic Render Driver; LUID 0000000000010680; dedicated video memory 0 MB; display outputs: none` `[L]`.
The suites of the three callers, each through `quietlock.py run` (runbook 2.6, the 0877 set): `test_proxy_session.py --only
unit --asan` 15/15 (session_unit 202/202, under ASan too; its SystemText and Write cases now carry the adapter lines);
`test_vp64helper.py --asan` 617/617 (new: in both layouts and both builds, the live list with one line per adapter and
both processes "not known" with fake logs that have no adapter line; then a compositor line with this machine's
adapter 0 and a server.log whose last of two `using adapter` lines has a LUID not on this machine: `dxgi adapter 0`
named for the EXE, the server's "not among the adapters above", `DIFFERENT` with both); `test_exe_crash_report.py`
109/109 (new: the crash case with planted lines, both from the logs, the same adapter); `test_dll_fatal_report.py`
45/45; `test_savemods.py` 25/25 (another builder of `srv_exe_crash.cpp`). The link of server.exe, the proxy and the
helper: `server/build_server.py` on a git copy of `keep/pins-5.5-8459e414d` with `--unlocked` (runbook 1.1's older-pin
route; no keep folder at ac472986a) -> `build_proxy: OK in 46 s`, `build_server: OK in 151 s`, the helper's imports
unchanged. On that build `test_proxy_session.py --build <it>` 206/206 (139 s): the built proxy DLL's error report read the
built server.exe's real server.log, `renders on, the server (its device): dxgi adapter 0, NVIDIA GeForce RTX 4080, LUID
000000000000E08C (from server.log's "using adapter" line)`, and said `not known (no compositor in this process)` for the
loader `[L]`. Evidence: `server/evidence/0942/acceptance0942.txt`.
Not verified: a report from a real hybrid-graphics machine (none here; the laptop's EXE and server share the P3000),
an error report written by a real failure in the EXE with a compositor, and the server's report in a real crash (the
units only).

## 12. The DLL build's origin in all three reports and in the boot's pack line (ticket 0953, 2026-11-29)

*impl-0953 (account A), branch `task-0953-local-build-origin`. Decision D338 (2026-11-29, decision-log.md): every VP64
release carries its PGO `.profdata`, so collaborators may build the x64 DLL locally and lay it into an installed pack;
such a pack marks itself in `manifest.json` with an optional string `built.origin`. Code: `shell/common/vp_build_origin.h`
(header only, by relative path, like `vp_overlays.h`), `proxy/src/proxy_pack.cpp` (`ParseManifest`, `Check`),
`proxy/src/proxy_report.cpp` (`Write`), `proxy/helper/vp64helper.cpp` (`CmdReport`), `server/src/remote/srv_exe_crash.cpp`
(the report body). The player-facing rules for a local build (which hashes to rewrite): `BUILDING.md` section 4.*

**The rule [C, the code and its tests].** `built.origin` a non-empty string (after cleaning) = a local build; absent,
empty or blank = official (`tools/release/pack.py` never writes it: the packpy stage of `test_proxy_pack.py` checks a
release pack has none); present but not a string (a number, null, an array, an object) = not known. Cleaning: control
characters (below 0x20, and 0x7F) become spaces, so the origin is one line; leading and trailing spaces dropped; at most
120 bytes, cut before a UTF-8 continuation byte, then `...`. The field is optional and never fails the pack check: a
local DLL passes or fails on its hashes like any other.

**The boot's pack line** (`Check`'s `Result::why`, logged by the boot in vpproxy.log):
`pack <dir> ok: release ..., purity ... (held open read-only; built from fork <c>, tools <c>; DLL build official|local
(<origin>)|not known (built.origin is not a string); checked in <t> ms)`. A failure after the manifest parsed
(no-fallback, other-dll, file-missing, hash-mismatch, an unreadable x64 DLL or purity file) carries `; manifest: DLL build
local (<origin>)` when the manifest is not official, so a local DLL whose hash was not rewritten is named as such.
`ProxyPack::Manifest` has `origin` (cleaned) and `buildOrigin` (`VpBuildOrigin::State`). `proxy_rt.cpp` is not changed
(it logs `why` as before).

**The report line**, the first line of `[system]` in all three reports (before `windows:`):
```
DLL build: official
DLL build: local (<origin>)
DLL build: not known (manifest.json's built.origin is not a string)
DLL build: not known (manifest.json is not a JSON object)
DLL build: not known (no manifest.json in the pack folder)
DLL build: not known (manifest.json cannot be opened, error <e>)
DLL build: not known (manifest.json cannot be read or is larger than 64 KiB)
DLL build: not known (no pack folder known, so no manifest.json read)
```
Which manifest: the error report (in the EXE) the copy it attaches (the caller lists `<x64 dir>\manifest.json` among
`Input::copies`; the line follows the first copy named `manifest.json`); the diagnostic report `<x64 dir>\manifest.json`
(the same `x64_dir=` rule as its attachment); the server's report (exe-crash and dll-fatal) `manifest.json` beside
server.exe. Each reads the file at report time (any share mode, at most 64 KiB), not the boot's copy: a manifest edited
after the boot is reported as it is then. The JSON scan in the header finds `built.origin` at the top level only (a key
`origin` elsewhere is not it), first key wins (the boot's reader refuses duplicate keys), nesting bounded at 32. No path
is ever in the line; every report scrubs its whole text as before, so a user name in the origin becomes `<user>`. A known
gap `[I]`: the 120-byte cut happens before the scrub, so a profile path cut in the middle in an origin could escape the
scrub in part; collaborators are told to write `local: <who> <version>`, no path.

**Tests [L, 2026-11-29, workstation].** Each through `quietlock.py run` (runbook 2.6):
- `proxy/tools/test_proxy_pack.py --only unit --asan` -> 8/8 (pack_unit 128/128 in clang-cl x86 and under MSVC ASan; new
  `TestOrigin`: parse official / local / blank / a number / control characters / the 120-byte cut at a character; the boot
  line official, local, not a string (pack still ok); a local DLL with its hash not rewritten -> hash-mismatch naming the
  origin; a release pack's failure line naming none; the header's rule on 13 texts (escapes and a surrogate pair, an origin
  outside `built`, five malformed forms), the nesting bound, the two exact lines, and `FileLine` on files: local, read
  while held without write sharing, official, not a string, not JSON, over 64 KiB, missing, no path, open refused
  (error 32)). `--only packpy` -> 22/22 (new: a release pack has no `built.origin`).
- `proxy/tools/test_proxy_session.py --only unit --asan` -> 15/15 (session_unit 206/206, ASan too): the error report's
  `[system]` starts with `DLL build: official` for the test's manifest; a local manifest whose origin holds the seeded
  user name and a `\n` -> `DLL build: local (local: <user> 0.1b6 second)`; a listed manifest that is missing; no
  manifest among the copies.
- `proxy/tools/test_vp64helper.py --asan` -> 625/625: in both layouts the first report says official; the second (mods)
  a local origin with the fake user name scrubbed, (dlc) `built.origin: 7` -> not known.
- `server/tests/remote/test_exe_crash_report.py --asan` -> 194/194: the crash case (no manifest beside the unit's exe)
  -> `no manifest.json in the pack folder`; the second crash with a local manifest -> `DLL build: local (local: <user>
  0.1b6)`. The other builders of `srv_exe_crash.cpp`: `test_dll_fatal_report.py` 45/45, `test_savemods.py` 25/25.
Not verified: the full proxy DLL, helper and server.exe links (`build_proxy.py`, `build_server.py`; the changed files were
compiled by the tests' own builders), a real local build laid into an installed pack, and the boot line in a live game.

## 13. No internal ids in what a player reads (ticket 0859, 2026-12-04)

**The rule [C].** Every text the shipped patch shows a player or writes into report.txt, popup-summary.txt or the
diagnostic report is plain words: no decision numbers (`D<n>`, "decision <n>"), coordinator message numbers (`MC #<n>`,
`MC-B`, `JD #<n>`), ticket, issue or epic numbers, project role names or design-document references (`<name>.md`,
"design 5.5", `research/`). The ids stay in a source comment beside the text, so the reason stays traceable in the code.
Developer log lines may keep their ids. Seen in upstream issue 13695 (ticket 0858): the popup said "... cannot be drawn
(decision 5, D125)" and the proxy's FATAL line "no play, D125".

**Which texts are a player's [C, read 2026-11-29, survey in `tools/export/evidence/0859/`].** The failure popup shows the
server's own reason first: the render host's `HostConfig::fatal` text, logged as server.log's verdict `result: FAILED:
<why>` and copied into report.txt as "server's reason" (the scenes' `*FailWhy`, the models' and units' mode reasons,
`Fail(...)`, the start refusals). report.txt also quotes the last line of server.log and of shell_composite.log with the
word FAILED or LOUD, so a LOUD line on a failure route is a player text too. The rest: report.txt's header, opening
paragraph, `[failure]` details and `[session]` lines (the guards' and the boot gate's why, the non-fatal reports, the
pacing reports); the server's own report.txt (EXE crash, dll-fatal, the option reports: header, title, failure line);
the proxy's `Fatal()` texts (vpproxy.log's FATAL line); the diagnostic report of `vp64helper report`; the side files
beside config.ini; `shell_composite.ini` (shipped beside the compositor, its comments included); manifest.json's
`x86_dlls` origins (the manifest is copied whole into every report).

**What changed (step 2, branch task-0859-player-texts-step2) [C].**
- Words: a D33 session is a "patch session" in what the player reads (`ProxySession::KindName` returns `patch`, the
  `[session]` line reads `patch session: config mask ...`); `ConfigFormName(kFormA2)` is `patch form` (was `A''`); the
  off-switch failure code is `config-patch-form` (was `config-d33`; vp64helper does not key on it, the tests do); "the
  D119 report" / "the D118 report" are "the error report"; "LOUD: D125 route: %s" is "LOUD: the game is ended: %s"; the
  compositor's taps say "the server ends the game through its failure route".
- Headers: `VP64 error report (Vox Populi 64-bit patch)`; the server's own: `VP64 error report (Vox Populi 64-bit patch;
  <title>)`, for an EXE crash "the game's own process crashed"; `VP64 diagnostic report (Vox Populi 64-bit patch; made on
  request by vp64helper report)`; `[game DLL] (is the game's DLL the patch's?)`.
- The proxy's FATAL texts: "the server failed a call in a patch session, so the game was ended", "the server stopped
  answering in a patch session, ...", "the patch is switched off but config.ini still has the patch's settings, ...",
  "the patch failed to start and the game has nothing to run on, ...", "the game was not started in DirectX 11 and
  config.ini has the patch's settings, ... (the patch stays on)", "this version of the game is not supported and ...",
  "the 64-bit path failed in a patch session, so the game was ended".
- `shell_composite.ini`: comments rewritten without ids, research paths or tracker paths; keys and values unchanged
  (compared line by line), so the shipped copy is still the repository file byte for byte.
- `tools/release/pack.py`: the 32-bit DLL's origin is `tag <release> <the tag's DLL path>` (was followed by `(file <full
  path of the build folder>)`, a build folder of the project's work drive in the 0858 report); `x86_from_file` gives the file's
  name only. `tools/release/tests/test_pack_x64_name.py` checks it.
- `docs/OPTIONS.md`: its player prose without ticket and decision numbers; its quotes of developer log lines and its "For
  testers" paragraph keep theirs. The HTML comments of `docs/INSTALL.md` and `docs/BETA-TESTERS.md` (maintainer notes, not
  rendered) were left as they are.

**The check [C].** `tools/export/player_texts.py` (standard library; `--all` lists every player literal that matches a
rule) with `tools/export/tests/test_player_texts.py` and the allow-list `tools/export/tests/player_texts_allow.tsv`
(file, exact literal, reason; a stale entry fails; empty on 2026-12-04). It reads the string literals of the shipped
sources (`proxy/src`, `proxy/helper`, `server/src`, `render/src`, `shell/composite|common|frame|server`, `options`, `ipc`;
comments are never read, which is the allow-list for comments), the installer's and the release tools' Python literals,
the Inno Setup scripts' shown text and every line of `shell_composite.ini`. A literal is a player's when: its sink is
`Fatal(`, `SetFail(`, a reason or why or title assignment, `in.details`/`in.session` push_back or a `fail`/`Fail`/`bad`/
`Refuse` call; or it is in one of the files that build player texts through buffers (`PLAYER_FILES`: proxy_report,
proxy_session, proxy_options, proxy_pacing, vp64helper, proxy_cfgini, srv_exe_crash, srv_dll_fatal, the two option
reports, the seed report, srv_liveterrain_c5r, srv_models_mode, srv_units_mode, the save-variant and save-mods refusals,
srv_ifaces, srv_main, srv_render_host) and not a log call; or it is a server, render or compositor LOUD/FAILED line that
says the game ends or names the report or popup (not a TEST line). Left out: `render/src/unitanim/` (the readers of the
server's own record files) and the server's Lua summary script. A bare four-digit number counts only with a leading
zero (the ids' form: a quantity such as 1000 ms never has one). Runtime check beside it: `session_unit.cpp` writes the
report for each of 6 stages x 8 forms (patch/stock session, boot ended, non-fatal) and checks the header and opening
paragraph have no id.

**Not in the check.** The developer logs (vpproxy.log, server.log, render.log) except the lines named above, the
exe-crash.txt record and the marker files the proxy reads. Side finding [I, grep 2026-12-04]: VP64Options.ini's header,
the side file `vp64-options-side.ini` and install.iss say OPTIONS.md is "shipped with the patch", but neither
`build_installer.py` nor `tools/release` ships it; a follow-up should point those lines at the GitHub page or ship the
file (a product choice, not an id).

## 14. Logs under Wine/Proton without the helper (ticket 0930, 2026-12-06)

*impl-0930 (account B), branch `task-0930-wine-logs`, offline only: no Linux or Wine machine exists here, so nothing
below ran under Wine. Fork #18's reporter (Linux, Proton) wrote "I can't run the vp64helper.exe using wine or
protontricks" and asked for the logs to be collected when the game closes; their run folder had no
`shell_composite.log`, the one log a frame-rate report needs ([proton-dxvk-frame-rate.md](../08-performance/proton-dxvk-frame-rate.md) 1).*

### 14.1 Why the helper "does not run" under Wine

- **The no-argument start prints the usage where nobody sees it** `[C: Wine's source; I: that this is what the reporter
  hit]`. Wine gives every process started from Linux (a shell, a file manager's "open with Wine", protontricks, Steam)
  standard handles made from the Unix descriptors 0, 1 and 2, whatever its PE subsystem: wine-mirror
  `dlls/ntdll/unix/env.c` `get_initial_console` calls `wine_server_fd_to_handle` for fds 0-2 first and only then returns
  early for a non-console (`IMAGE_SUBSYSTEM_WINDOWS_CUI`) image (read 2026-12-06 from the GitHub mirror's default branch).
  vp64helper is `/SUBSYSTEM:WINDOWS` and took a valid `STD_OUTPUT_HANDLE` as "started from a console" (section 2), so a
  start with no argument printed the usage to the terminal, the desktop session's log or /dev/null and ended with exit 2,
  with no window. On Windows a double-click has no output handle, so it asks.
- **A plain `wine` runs in another prefix** `[C: the code; I: the reporter's prefixes]`. The helper finds config.ini by
  `SHGetFolderPathW(CSIDL_PERSONAL)` (`proxy_cfgini.cpp` `ConfigIniPath`), the Documents folder of the prefix it runs in.
  `wine vp64helper.exe` uses `~/.wine`, not the game's Proton prefix (`steamapps/compatdata/8930/pfx`), so even
  `vp64helper report` finds none of the game's files there. protontricks (`protontricks-launch --appid 8930 <exe>`) runs
  in the game's prefix. The helper's imports (kernel32, user32, gdi32, shell32) and its DXGI read (dxgi.dll by name) are
  ordinary Win32 calls Wine provides; nothing else in it is known to fail under Wine `[I]`.
- **Not the cause**: ticket 5198's copy refusal (2026-12-04) came after the report (2026-11-29). Under Proton the helper of
  the modpack form sits in the game install (`Z:\...\steamapps\common\Sid Meier's Civilization V\...`), which
  `GameDirFor` finds by the game's EXE above it, so its defaults are allowed `[C]`.

### 14.2 The proxy copies the compositor's log into the run folder (fix 1) `[C, tested 2026-12-06]`

- `ProxyReport::CopyCompositeLog(runDir, when, &line, cap)` (`proxy/src/proxy_report.h`, `.cpp`): the source is the
  error report's rule `ShellCompositeLog` (`VPSHELL_LOG`, else `<VPSHELL_OUT_DIR or the composite's folder>`
  `shell_composite.<pid>.log` when it exists, else `shell_composite.log`); the copy is `<run>\shell_composite.log`,
  replacing an earlier one. The source is read with share read, write and delete: the composite holds its log open for
  appending with `_SH_DENYNO` (share read and write, no delete), so `CopyFile`-style opens with share read only would fail
  with a sharing violation. Kernel32 only, a 256 KB `VirtualAlloc` buffer (no large heap block in the EXE's tight 32-bit
  address space). Over `cap` it keeps the first cap/8 and the last 7/8 (whole lines) with one marker line between them
  naming the bytes left out and the source path; a half copy after an error is deleted. Not scrubbed: the run folder's
  other logs are not either.
- Called from `proxy/src/proxy_rt.cpp` `CopyCompositeLogToRun` only while `shell_composite.dll` is loaded in the process
  (without one, `<out>shell_composite.log` is an earlier process's log) and only with a run folder:
  - `Shutdown` (`SetDLLIFace(NULL)`), after the server's exit and the worker threads' stop, cap 32 MB
    (`kCompositeCopyMax`). Lines the composite writes after it (its `pacing totals: why=exit` at its process detach) are
    not in the copy; its log writer flushes at least every 100 ms (`shell/composite/log_queue.h`), so the copy is current
    to about that.
  - `Fatal`, after `FlushCompositeTotals` (the composite's last pacing lines) and before `TerminateProcess`, cap 8 MB
    (`kFatalCompositeCopyMax`), to stay inside the 2,000 ms from Fatal to the end (0697).
  - One vpproxy.log line each: `composite log: <src> copied into the run folder at the shutdown: <n> bytes in <ms> ms`,
    `... (cut: its head and tail kept, <n> bytes left out)`, or `composite log: not copied at <when>: <why>`.
- Would it have caught fork #18's sessions? `[L]` All three of the reporter's Proton run folders (2026-11-29 and
  2026-11-30, read as data under `C:/c5-64bit-work/reports/fork18*`) end through the orderly shutdown (`shutdown:
  SetDLLIFace(NULL) forwarded`, server exit code 0, `detach: after the orderly shutdown`), so the copy would have run.
  Their composite logs were 0.45, 1.05 and 11.2 MB (the last a 25-minute session): under the 32 MB cap.
- Not covered: an EXE crash (the crash filter does no file copy) and a process killed from outside; there the helper's
  report or a manual zip of `Logs\shell_composite.log` is still the route.

### 14.3 vp64helper asks on a no-argument start under Wine (fix 2) `[C, tested 2026-12-06 on Windows through a seam]`

- `proxy/helper/vp64helper.cpp` `main`: `UnderWine()` (ntdll exports `wine_get_version`, the test of
  `shell/frame/ring_common.h` `ring::UnderWine`, which the reporter's render.log shows true under Proton: `sync cpu`);
  under Wine a start with no argument asks with the message box whether or not an output handle exists. When the prefix
  has no config.ini, a box says no report was made, names `protontricks-launch --appid 8930 vp64helper.exe` and the
  run folder to zip by hand, exit 5.
- Test seam (TEST ONLY): `VP64HELPER_TEST_WINE=yes|no` makes `UnderWine` true and answers the boxes, printing each as one
  `box: <text>` line; the report then prints its `open:` line as `--no-ui` does. Any other value is ignored.
- Not verified: a real Wine or Proton start (no machine here); whether a file manager's "open with Wine" gives the box a
  desktop to show on (Wine's own explorer does `[I]`).

### 14.4 Tests `[L, 2026-12-06, workstation, through quietlock]`

- `python -I -X utf8 proxy/tools/test_proxy_session.py --build <any> --scratch <dir> --only unit --asan`: 15/15,
  session_unit 239/239 in both builds; new checks `0930 copy: ...` (the open `_SH_DENYNO` log byte-equal, a second copy
  replaces the first, the pid log, `VPSHELL_LOG`, the cap's head, marker and tail, no log, no run folder). Failing first:
  the unit did not compile before `CopyCompositeLog` existed.
- `python -I -X utf8 proxy/tools/test_proxy_rt.py --build <b> --scratch <dir> --only-shell`: 145/145 (88 s), with `<b>` a
  build folder of `build_proxy.py` at the lock's commit (bc9f5dde3) plus a server.exe of the same schema hash
  (0x765d76dcdc4e55b2); the built proxy with the stand-in composite: `shell-complog` (orderly unload, the run folder's copy
  byte-equal, the line after the server's exit), `shell-fatal` (the Fatal's copy byte-equal, after the composite's last
  lines), `shell-on` and `shell-off` (negatives: no log at its name, no compositor).
- `python -I -X utf8 proxy/tools/test_vp64helper.py --scratch <dir> --asan`: 843/843 (clang and ASan builds); the
  `wine (ticket 0930)` cases (answer no:
  the box, no usage, exit 0; yes: the report and its open line; no config.ini: the protontricks box, exit 5; negatives:
  another seam value and no seam keep the usage, exit 2). Failing first: the three positive cases failed on the old helper
  (exit 2, the usage), 419/424.
