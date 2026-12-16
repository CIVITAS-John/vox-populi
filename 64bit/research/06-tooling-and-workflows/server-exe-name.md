# The server's file name: VP64Server.exe (ticket 5135, D366)

Decision D366 (the owner, 2026-12-02, on fork #33): the 64-bit server program is renamed from `server.exe` to
`VP64Server.exe`, so that a player who looks in Task Manager can tell what it is. In the knowledge base the process is
still "the server". **Everything written before 2026-12-04 that says `server.exe` (research, evidence, run records,
the ledger, the turn-time study's arms, comments in the code) means this same program under its old name; those texts
keep the old name (MC, ticket 5135, 2026-12-04 12:2x).**

Rule for the rename (MC 12:2x, 2026-12-04): only FUNCTIONAL uses change: the built file name, what the proxy starts
and finds, the pack and the installer's payload, and the tools that launch or resolve the program. Comments, log and
report labels and history keep `server.exe`. Every tool that takes a bin or `VP64\` folder accepts both names, the new
one first, while builds, pins and installs from before the rename exist.

## 1. The rules as built (task-5135-vp64server-rename, 2026-12-04)

| Where | Rule | Mark |
|---|---|---|
| `server/build_server.py` | links `VP64Server.exe` (and `VP64Server.pdb`) into `<out>/server` and copies it to `<out>/bin`; a `server.exe` and `server.pdb` an earlier build left in `<out>/bin` are removed, so a bin folder never holds both. `SERVER_EXE_NAMES` / `server_exe(folder)`: the lookup order for tools. | [C] code; [L] builds of 2026-12-04 (pin 8459e414d) and 2026-12-06 22:50 (pin bc9f5dde3, 149 s): `bin` holds `VP64Server.exe` and `VP64Server.pdb`, no `server.exe` (corrected 2026-12-06; was "build not yet run") |
| proxy, `ProxyLogic::ServerExeName(x64Dir)` (`proxy/src/proxy_rt_logic.cpp`) | `server_exe=` of `vpproxy.ini` wins; else `<x64 dir>\VP64Server.exe` when that file exists, else `<x64 dir>\server.exe` when that one exists (an older pack or test layout), else the new name (the start then fails as before with `server-missing`). A folder of that name is not taken. Unit test `TestServerExeName` (`proxy/tools/rt_tests/unit.cpp`), with negatives. | [C] code; [L] `test_proxy_rt.py` part 1 on 2026-12-04 (159/159) and 249/249 checks on the 2026-12-06 build (corrected 2026-12-06; was "unit test not yet run") |
| `tools/release/pack.py` | the pack always holds `VP64Server.exe`; an older layout's `bin/server.exe` is written into the pack as `VP64Server.exe` (its PDB keeps `server.pdb`, the name the program's debug directory names); manifest `files` names `VP64Server.exe`; a `bin/` with both names is refused. | [C] code and `tools/release/tests/test_pack_x64_name.py` (11 passed, 2026-12-04 12:40) |
| `tools/release/stages/build.py`, `tiers/stages/build.py` | a fresh build must have `bin/VP64Server.exe`; `x64_hashes` keys follow the file (`bin/VP64Server.exe`); the dll.lock `release` line names `VP64Server.exe`. | [C] code |
| `tools/release/tiers/store.py`, `tiers/stages/scenes.py` | the server key part reads `bin/VP64Server.exe`, else `bin/server.exe` of a base take made before the rename; "the other bin files" leave out both. A renamed server has new bytes (its PDB path), so a carried result keyed on the old server is not carried: the first take after the rename runs those stages again. | [C] code, [I] the new bytes |
| `tools/release/stages/hi_journey.py` | the build's server hash from `bin/VP64Server.exe`, else `bin/server.exe`; the installed one from `VP64\` by the proxy's rule (`installed_server_name`). | [C] code |
| `tools/instances/provision.py set-proxy` | `--bin` may hold either name (both refused); in `VP64\` the server is laid as `VP64Server.exe` when the proxy DLL carries that name (a proxy built with 5135), else as `server.exe` so that a pinned older proxy still starts it. | [C] code |
| `server/run_server.py` | starts `VP64Server.exe` of `--bin`, else `server.exe`. | [C] code |
| `tools/installer/build_installer.py` | runs the staged `VP64/VP64Server.exe` (else `VP64/server.exe` of an older pack) for the options page; a staged `VP64` with both is refused. `notices.py` names `VP64Server.exe`. | [C] code and `tools/installer/tests/test_options_schema.py` (34 passed, 2026-12-04 12:12, new case: both names refused) |
| installer upgrade and removal (`tools/installer/install.iss`) | no change needed: an update first removes the earlier release by its install record, and that record lists `VP64\server.exe` with its hash, so the old program goes; the new record lists `VP64Server.exe`, which the removal takes. A `server.exe` changed by hand is left with a note (the existing rule for every recorded file). | [C] code reading; hermetic case `test_update_over_a_release_with_server_exe` (`tools/installer/tests/test_install_removal.py`, 2026-12-06: an install whose payload has `VP64\server.exe`, then an update with `VP64Server.exe`: no `server.exe` anywhere in the tree, the record names only the new file, the removal gives every file back); [L] pending (live upgrade over 0.1b6h1) |
| `tools/installer/patch64.iss` (in the branch 2026-12-06, after 5161 and 5199 merged; MC #33396) | the running-game check (WMI `Win32_Process`) counts `VP64Server.exe` or `server.exe` whose path has a `\VP64\` folder (either name elsewhere does not count); the finished page says Task Manager lists `VP64Server.exe`. Tests: `tools/harness/tests/test_installer.py test_running_game_refused` (both names, in and outside a `VP64` folder) and `test_finished_page_shows_every_paragraph`; `tools/installer/tests/test_vpui.py` (the finished text). | [C] code |
| proxy pack-file advice (ticket 5212, `proxy_rt.cpp` and `proxy_report.cpp`) | no change needed: the advice names the path the proxy resolved (`ProxyReport::ShownName(g_cfg.serverExe)`, so `VP64\VP64Server.exe`, or `VP64\server.exe` of an older layout) and takes the manifest hash by that file name. The hash list's label `server.exe (server_exe)` is a label and stays. | [C] code reading, 2026-12-06 |
| `proxy/helper/vp64helper.cpp` | the RTSS advice names `VP64Server.exe`. | [C] code |
| `docs/INSTALL.md`, `docs/BETA-TESTERS.md` | name `VP64Server.exe` (`server.exe` up to beta 7). | [C] |

## 2. The list of every functional use (grep at task-5135-vp64server-rename, 2026-12-04 12:4x)

Command: code lines (not comments) matching `'server.exe'`, `"server.exe"`, `/server.exe`, `\server.exe`,
`server.pdb'` outside `research/`, `tracker/`, `docs/`, `ops/` and every `evidence/` and `results/` folder; then each
hit read and kept when it builds a path to the program, starts it, keys a hash by its name, lists it in a pack or
payload, or matches a process by that name. 368 code lines in 150 files, most of them test fixtures that stay valid
because every resolver accepts the old name.

- Product: `server/build_server.py`; `proxy/src/proxy_rt_logic.cpp` and `.h`; `tools/release/pack.py`;
  `tools/installer/build_installer.py`, `notices.py`, `patch64.iss` (2026-12-06); `proxy/helper/vp64helper.cpp` (text).
- Release tools: `tools/release/stages/build.py`, `stages/hi_journey.py`, `tiers/stages/build.py`,
  `tiers/stages/scenes.py`, `tiers/store.py`, `README.md` section 5; tests `fake_tool.py`, `fake_validated_tool.py`,
  `test_pack_x64_name.py` and the tier tests that build fake layouts.
- Instances: `tools/instances/provision.py` (and `tests/test_provision.py`, whose fake proxy must carry the new name).
- Launchers and resolvers, all changed on the branch (2026-12-04 13:0x) to accept both names, the new one first; a
  process-name match takes `vp64server.exe` or `server.exe`; `tools/testbed/jobs/product_path.py` has the shared
  helpers `is_server`, `server_exe_name` and `shipped_rel` (a shipped-file key stays `bin/server.exe` for an old layout,
  so readers of past records keep working); `memsampler --server-name` and the turnbench and series host take a comma
  list (`VP64Server.exe,server.exe`); `tools/stressmap/calibrate.py server_pid` matches either name when given either:
  `server/run_server.py`; `server/tests/run_preinit_report_test.py`, `run_stdout_console_test.py`,
  `runfolder/run_runfolder_test.py`, `remote/test_exe_crash_report.py`, `remote/test_dll_interface_version.py`;
  `proxy/tools/run_proxy_game.py`, `hutest/build_hutest.py`, `live/summarize_arms.py`; `tools/export/cleanbuild.py`;
  `tools/capture/capture_job.py`; `tools/d10/run_d10.py`; `tools/hi/capture.py`, `session.py`;
  `tools/humanplay/humanplay.py`; `tools/visualcheck/visualcheck.py`; `tools/validation/proxy_long.py`;
  `tools/stressmap/calibrate.py`; `tools/testbed/jobs/` cleanstart, fps_idle, hostruns, live_session, longgames,
  minimap_step_a, product_path, release_d125, release_d33_runtime, release_fallback, release_tb_repair, steam_launch;
  `perf/` capacity, ledger (adapters/release, adapters/tbseries, owners/m3_drive, record), memsampler, profilekit
  acceptance, speedkit (coverage, idjob, pair, tbpair), tbjobs/series, turnbench.
- Missed by the list, fixed later: `server/evidence/0600/lay.py` (the live-check layout tool, 0600 / 4967) still
  required `bin/server.exe` in `prep` and hashed `VP64\server.exe`, so it refused every bin built after the rename
  ("missing <build>in\server.exe"). Ticket 5297 (2026-12-07, `[L]` prep on c5h-a with a 5.4.8 build of that day)
  made both take either name, the new one first. The grep above skipped it because it skips every `evidence/` folder:
  tools that live there and that other tickets reuse (lay.py is used by many live drivers) need their own check.
  The original, `research/02-exe-internals/evidence/4967/lay.py`, still wants `bin/server.exe` (`[C]` read in its `prep`,
  ticket 5413, 2026-12-10): it refuses today's builds. Its header says so now and runbook 3.3 names 0600's copy; an older
  live driver that calls 4967's copy must be pointed at 0600's (the same commands) before it is run on a new build.
- Not functional (no change): the harness's production code finds the EXE's children by parent pid, not by name
  (`tools/harness/children.py`); `server/src` names the program only in comments and in log and report labels;
  `proxy_shell.cpp` and `proxy_report.cpp` only in comments; the crash dumps are named by pid, not by program
  (`*.dmp` in the run folder), and no Windows dump setting (LocalDumps) names the program.
- Re-grep after main's merge (impl-5135, 2026-12-06 14:4x, main 0a88b7bdc; the same command over the merged tree, and
  every line naming `server.exe` that main added since 590dd954c): 336 code lines, no file that was not on the list
  above. Main's new lines are labels and comments (5235/5260's DXVK lines in `proxy_rt.cpp` and `proxy_rt_logic.h`,
  `options/`, `shell_composite.ini`, `liveterrain`'s texts), test data of 5212's advice (`session_unit.cpp`, which
  already tests `VP64\VP64Server.exe`) and `test_proxy_session.py`, which already takes either name. The firewall and
  antivirus texts: `docs/INSTALL.md` and the proxy's 5212 advice name the resolved file, so the new name. Not a use:
  the hotfix 0.1b7h1 (5264) is cut from its own branch and keeps `server.exe`.
- Re-grep after main's merge (impl-5135r, 2026-12-06 22:4x, main 173b56229; the same command): 314 code lines, no file
  that was not on the list above; the only line naming `server.exe` that main added since 0a88b7bdc is a quoted desk
  post in a test's data (5264's "server.exe only" smoke), not a use [C].

## 3. Not verified yet

- Known limit [C]: `tools/testbed/jobs/hostruns.py _x64_cmd` now returns the host as `VP64Server.exe,server.exe`; the
  two evidence drivers that call it (`perf/evidence/0911/job0911.py`, `perf/evidence/0964/job0964.py`, past runs) were
  not changed and would pass that text to a monitor unsplit if run again.

- The suites after main's merge of 2026-12-06 and a server and proxy build at `deps/dll.lock`'s pin (bc9f5dde3): results
  in `server/evidence/5135/acceptance.txt`. The build of 2026-12-04 (pin 8459e414d, `--unlocked`) gave `bin/VP64Server.exe`
  and `VP64Server.pdb` and no `server.exe` [L]; the build of 2026-12-06 22:50 at bc9f5dde3 the same (149 s), and
  `test_proxy_rt.py` on it 249/249 [L]. The installer harness (`test_installer.py`, 67) and `test_hi_journey.py` (99) pass on
  the branch after main 173b56229 (2026-12-07 03:2x) [L].
- Fork issue #33 gets a note when the rename ships (acceptance 5; the MC posts it, never an implementer).
- Live (acceptance 3): a fresh install and an upgrade over 0.1b6h1 on a test copy, Task Manager showing
  `VP64Server.exe` under the game and no `server.exe` left, a removal leaving nothing; the D162 journeys on the
  installer-laid layout. Carried by beta 8's candidate take (MC, 2026-12-06 23:00): its installer is the first with the
  rename. Negative result [C] (2026-12-06): a branch TEST installer cannot show the rename cheaply. The 1-minute route
  (`build_installer.py --test-build` over an existing take, runbook) lays that take's proxy and `server.exe`; a proof
  needs this branch's proxy and a `VP64Server.exe` pack built at one pin with the DLL, which is a take with the LTO link
  (about 31 min, an LTO-lane item).
- Export test failures seen on the branch that are main's own (2026-12-06, the same result on origin/main):
  `test_export_suites.py` SuiteSplit (2 tests; pytest's "import file mismatch" between `tools/export/tests/test_check.py`
  and `tools/tests/export/test_check.py`) and `test_export_deps.py test_no_reference_to_an_unexported_file`.
