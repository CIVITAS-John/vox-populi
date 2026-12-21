# The runbook of commands

One file of exact, copyable commands, grouped by what a worker wants to do (decision D233, `docs/briefs/COMMON.md`
rule 32). Look here before you search the repository or start a helper. It is an index: each entry links the file
that explains the command; it does not repeat the explanation.

First version: one-off 9080 (the librarian), 2026-11-21, from the scripts' `--help` and headers, the research files
of sections 06 and 08, the evidence scripts beside merged tickets, the tickets' logs and the auditor's incident list
(`ops/effectiveness/incidents.jsonl`). Nothing heavy was run to write it: no build, no game, no take (the first
beta had the workstation).

## How to read and keep this file

- **Form of an entry.** `### I want to ...`, the command, then one line: what it needs first · about how long ·
  where the output goes · the last ticket and date known to have run it · the confidence mark · the file that
  explains it.
- **Confidence marks.** `[L]` ran today (the date in the entry) in the form given, or, for a build or game command,
  its `--help` ran today and the options are copied from it (the entry says "help"); `[C]` read from the script or
  its README; `[I]` taken from a ticket's log or an evidence script that ran; `NOT VERIFIED` where nothing confirmed it.
- **Where it runs.** From the root of your own checkout or worktree, in Git Bash, on the workstation, unless the
  entry says otherwise. A PowerShell or cmd form is given where it differs.
- **Placeholders.** `<t>` your ticket; `<inst>` a pool instance (c5h-a ...); `C:/c5-64bit-work/<t>` your work folder
  (C: only for work, D: is storage only since D133, F: holds instances and large archives);
  `%USERPROFILE%/c5-ops` the ops folder outside git (queue store, session log, tracker server state);
  `<src>` a DLL source tree at the pin (section 1.1).
- **Keep it current (rule 32).** When you work out a command this file lacks, or find that one here fails, write
  the working form here before your hand-back, with your ticket and the date, and say so in your "time lost" line.
  A command whose script is only on an unmerged branch carries the words `NOT ON MAIN` on its line.
- **It cannot rot silently.** `tools/harness/tests/test_runbook_paths.py` fails when a repository path or a link in
  this file no longer exists. Run it after editing:
  `PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -m pytest -q -p no:cacheprovider tools/harness/tests/test_runbook_paths.py`
  (about 1 s; `[L]` 2026-11-21). A path absent from the tree passes when git ignores it (build outputs) or the test's
  ALLOWED_ABSENT lists it with its writer; a `--file SRC=DEST` is read as SRC; write a build dir's or layout's subfolder
  with a placeholder (`<render build>/tools/shaderdump`) (5272, 2026-12-06).

## Contents

0. [Traps that cost the most time](#0-traps-that-cost-the-most-time) (read once)
1. [Builds](#1-builds): pins and sources, server.exe, proxy, shell and composite, render, x64 DLL, 32-bit DLL,
   43-civ variants, release take, validation tiers, installer, EXE build table, a build for VP 5.4.8 (C5_VP_RELEASE)
2. [Tests](#2-tests): settings every suite needs, suite by suite, ASan, shared sources and their builders, the
   closed-library replacements' own checks (2.11), a test run that cannot raise an error box (2.12)
3. [Test instances](#3-test-instances): pool, provision, layouts, launch, load, turns, Lua, stop, boxes, sound,
   human-input journeys, headless D10, test machines, the land/water switch-off check, a save for one run, the restore
   check before a release, keeping a long session's run folders, a one-instance LAN staging room (multiplayer), a
   Documents folder with a non-ASCII name (3.21), an upstream UI pull request's Lua and the in-game Options screen (3.22)
4. [Capture](#4-capture): Visual Checks, scene player and bundles, taps, trigger log, RenderDoc, crash evidence,
   replays from F: in quiet windows, every displayed frame of a visible window (dupcap), stock against product with the
   same inputs on the laptop (capture_job), the lockstep's numbers on a hidden workstation instance, the server's
   pass split by stage, the terrain stage's parts (live logs and offline per draw), stock against product interface
   pictures on one hidden instance, a player's diagnostic report (vp64helper report), the unit flags against the
   server's figures in observer autoplay (4.37), the EXE's minimap view bit toggled live and the minimap probes (4.38), the terrain pool free checked live
   (4.39)
5. [Measurement](#5-measurement): quiet lock, turn benchmark, testbed series, memory, metrics ledger, disk, studies
6. [Coordination](#6-coordination): queue, tracker, hand-back and merge request, privacy grep, a fork clone's commit
   identity and push check (6.4a), the AI footer on GitHub posts (6.4b), monitors, worktrees,
   session log, export

---------------------------------------------------------------------------------------------------------------------

## 0. Traps that cost the most time

Each of these cost several workers time between 2026-11-11 and 2026-11-21 (auditor's incidents, tickets' logs).
The working form is first.

- **Fresh worktree: build the harness binaries before the first launch, lay or hold.** `tools/harness/native/bin` (created by the command)
  is git-ignored. Git Bash:
  `cmd //c "$(cygpath -w "$PWD/tools/harness/native/build.bat")"` · about 1 min · 12+ incidents, about 50 min ·
  `[I]` `research/06-tooling-and-workflows/evidence/3507/scripts/build_harness.sh` · do NOT add
  `MSYS_NO_PATHCONV=1` to `cmd //c` (0587: built nothing). PowerShell: `cmd /c tools\harness\native\build.bat`.
  A job that captures frames also needs `tools/capture/bin/dupcap.exe` (created by the command), git-ignored too:
  `cmd //c tools\\capture\\build.cmd` first (0874, 2026-11-28, 10 min lost in a fresh worktree, `[I]`).
  TRAP (5133, 2026-12-02, `[L]`): a `C5_HARNESS_BIN` or checkout bin built before 0473 (the main checkout's bin was
  from 2026-11-15 on that day) makes every vp64helper start fail with `CreateProcessW error 1114`, so no patch popup and
  no WER box. Since 5144 (2026-12-02) `helper_launch` checks this on the workstation and refuses such a bin before
  anything starts (`StaleChildGuard`; `cli.py launch` prints `error: C5_CHILD_GUARD: <file> has no child mode ...` and
  exits 1): rebuild the bin it names with the command above; a `WARNING (5144)` in the launch's stderr (no
  `CHILDREN child_guard=1` line) means the same (run-and-drive-the-game.md 7.3.3).
- **Every fork clone gets the handle identity before its first commit (D329, 5288).** A new clone of the
  Community-Patch-DLL fork commits with the workstation's global identity, the owner's private one, unless
  `python -I -X utf8 tools/fork/fork_identity.py set <fork clone>` ran in it (also installs the pre-push check) ·
  seconds · 6 such commits reached the fork's remote on 2026-12-05/06 · section 6.4a.
- **Exit codes hidden by `| tail` and `;`.** Start driver scripts with `set -u -o pipefail`, chain with `&&`, write
  suite output to a file and read its summary line. About 47 min lost, 17+ incidents (merges committed after a
  failed merge among them). [EFFECTIVENESS.md](../../docs/briefs/EFFECTIVENESS.md) lines 94-97.
- **`python -I` everywhere, with `-X utf8`.** `-I` ignores `PYTHONIOENCODING` (cp1252 crashes on non-ASCII output):
  `python -I -X utf8 <script>`. `python -I -m unittest <file>.py` cannot import: use
  `python -I -X utf8 -m unittest discover -s <dir> -p <file>`.
- **pytest: always** `PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -m pytest -q -p no:cacheprovider <path>` (a
  third-party plugin on this machine crashes collection and the notice still says exit 0). PowerShell:
  `$env:PYTEST_DISABLE_PLUGIN_AUTOLOAD='1'; python -I -m pytest -q -p no:cacheprovider <path>`.
- **Git Bash rewrites arguments that start with `/`.** `cmd /c` becomes a path: write `cmd //c "<windows path>"`; but where `MSYS_NO_PATHCONV=1` is set, also when inherited from a parent `MSYS_NO_PATHCONV=1 cmd.exe /c start /b /belownormal /wait bash x.sh` chain, write `cmd.exe /c`: `//c` then reaches cmd unchanged, it opens a prompt, runs nothing and exits 0 (5518, 2026-12-14, 2 min);
  `-D` defines go through `CL`; Lua paths like `/InGame/...` need `MSYS_NO_PATHCONV=1`; write `C:/...` not `/c/...`
  for any argument a Python tool compares; `tar` on `C:/...` needs `--force-local`; a bare `build.bat` or `./x.exe`
  is "not recognized": give the full Windows path (`$(cygpath -w ...)` or `$(pwd -W)`).
- **Here-documents and inline Python eat backslashes** (`\n`, `\0`, `\b`) and break on apostrophes: about 35
  incidents. Write anything multi-step as a script file with the Write tool; edit source with the Edit tool; use
  `<<'EOF'` (quoted) when a here-document is unavoidable.
- **Long runs go through the quiet lock** and need `--who` and `--what` and an absolute executable path:
  `python -I perf/quietlock/quietlock.py run --who <t> --what "<text>" -- <command>` (section 5.1).
- **A timing hold (`run --take`) needs MC-B's window first** (thread post; he empties the machine, games included): a take
  on a busy machine waits 25 min and then holds a DISTURBED, refused-elsewhere lock. Inside the hold, `--who` must equal
  the `C5_QUIETLOCK_WHO` your launches carry, or the harness's launch gate refuses your own games ("the quiet-machine lock
  is held") · 0655, 2026-11-21, about 25 min lost · `[L]`.
- **Stopping your own stale registered run** (`taskkill` is refused on account B, and forbidden for games anyway):
  `C5_JOB_OWNER=<t> python -I perf/quietlock/quietlock.py stop --pid <pid>` · 25 min lost once (4752, 2026-11-17).
- **Withdrawing your own run that waits on another's priority window** (5511, 2026-12-12 `[C]` by
  `perf/quietlock/tests/test_5511.py`): a `quietlock.py run` or gated start that waits on a window is registered in state
  waiting; `quietlock.py check` lists it as `pid N WAITING on the priority window of <owner>, owner <t>`, and
  `python -I perf/quietlock/quietlock.py stop --pid <N> --who <t>` (or `C5_JOB_OWNER=<t>`) ends it before it starts.
  Another owner is refused; the MC (`--who MC`) may stop any waiting run, never a running one. A branch without 5511
  does not register waiting runs (merge `main`); before 5511 the stop was refused, "no running job ... is registered"
  (MC-B #41311, pid 50088).
- **One `frontend prepare` per launch:** the load token is used up by one launch (section 3.5).
- **After `ticketq.py post`, wait with `--since`,** never `--from-now` (it skips an answer already posted; section 6.1).
- **Set the owner in every shell that starts work:**
  `export C5_JOB_OWNER=<t> C5_POOL_OWNER=<t> C5_QUIETLOCK_WHO=<t>` (PowerShell: `$env:C5_JOB_OWNER='<t>'` and so on).
- **The `--config` defaults differ:** `server/build_server.py` defaults to debug, `proxy/build_proxy.py` to release.
  Always pass `--config release` unless you want debug.
- **TaskStop on a run wrapper does not stop its bash children:** they go on with the wrapper's next steps (an
  installer, a launch). Stop a driver by its own STOP file or let it end; never edit a driver script while bash runs
  it (bash reads it as it goes) · 0866, 2026-11-28 · `[L]`.
- **Never TaskStop a shell whose children still run (MC-B #30281):** TaskStop ends the task's shell and its console
  host; native grandchildren (build.py, memcap, ctest) live on, and every process they start then fails with
  0xC0000142, which under ctest is an error box on the owner's desktop (six on 2026-12-04, 98 min held). Stop a chain by
  its STOP file at a step boundary. Start test runs under `tools/testrun/testrun.py` (2.12) · 5216, 2026-12-04 · `[L]`
  [test-runs-no-error-boxes.md](test-runs-no-error-boxes.md).
- **Never TaskStop a background queue wait:** TaskStop of a background `ticketq.py wait` leaves the Python wait alive
  until its `--minutes` deadline or the first entry for its address. To move a wait on, let it return and re-arm it with
  a newer `--since` · 5361 (W292), 2026-12-08 · `[L]`.

---------------------------------------------------------------------------------------------------------------------

## 1. Builds

Rules for every build here ([release-builds.md](release-builds.md) 6.5, [x64-dll-build-configurations.md](x64-dll-build-configurations.md)):

- `server/build_server.py`, `proxy/build_proxy.py`, `render/build.py` and `tools/x64-dll/build_all.py` call the launch
  gate themselves: exit 3 = another team holds the quiet lock; `python -I perf/quietlock/quietlock.py wait`, then run
  again. Builds without their own gate (`shell/build.cmd`, the 32-bit `build_vp_clang.py`, the installer) are started
  through `quietlock.py run` (section 5.1).
- One whole-program (LTO) link at a time, machine-wide (D121): `tools/x64-dll/build.py --config release` and
  `pgo-instr` take the place themselves and wait in place (progress line every 5 min naming the holder; gives up after
  60 min with exit 4, `--link-place-wait MIN` or `C5_LTO_LINK_WAIT_MIN`; the objects stay, `--link-only` links later). In a tree without `perf/quietlock/` (the export) `C5_LINKPLACE_DIR=<a checkout's perf/quietlock>` names the helper's folder (it wins when set; a folder without `linkplace.py` fails before the compile, exit 1); `cleanbuild.py --link-place` sets it (0848).
  See the holder: `python perf/quietlock/linkplace.py status`. `tools/release/linkslot.py` is retired; do not use it.
- Outputs go outside the repository (every builder refuses `--out` inside it), on C:.
- The EXE address tables must exist locally (setting `exe_tables`, env `C5_EXE_TABLES`, D202): every builder runs
  `tools/exebuild/emit_header.py` first and fails naming the setting without them (section 1.12).
- This machine's settings (paths of the pins, clones, tables, game copies): `python -I tools/release/settings.py`
  prints them (`deps/local-settings.ini` or env). The DLL source default: `python -I tools/x64-dll/dll_source.py`.
- Toolchain: LLVM 19.1.7 (clang-cl, lld-link), VS 2022 (MSVC 14.4x), Windows SDK 10.0.26100.0, VS 2008 (VC9) for every
  x86 DLL-side build, CMake + Ninja (render), Inno Setup 6.2.2 (installer, pinned by SHA-256), Python 3.11.
  `VSCMD_SKIP_SENDTELEMETRY=1` (bug 0108) is set by the builders themselves.

### 1.1 I want a DLL source tree at the pin (every x64 build needs `--src`)

*0870, 2026-11-29 `[L]`: at main d379c6ec `deps/dll.lock` pins **79e4e8100** (the 0.1b5h3 installer's x64 DLL; no keep
folder at it): the same route as below. `C:/c5-64bit-work/0870/src_79e.sh` (scratch: `git clone --shared --no-checkout`
of the owner's fork clone, `fetch origin x64-vp55-defer-render-events`, `git archive 79e4e8100`, `tar -x`; fingerprint
v1 4d54e47a... 493 files = the lock's; under a minute), then `C5_RELEASE=Release-5.5 build_all.py --config release` (1029 s,
of it 540 s waiting for the one LTO link place) and `build_server.py --deps <that> --config release --no-proxy` (122 s).*
*0896, 2026-11-30 `[L]`: two traps on that route. (1) In the `--shared` scratch clone `origin` is the local fork clone,
which lacked the branch: `git -C <clone> fetch https://github.com/artemigkh/Community-Patch-DLL.git
x64-vp55-defer-render-events` (exit 12 "couldn't find remote ref" with `origin`). (2) Without `C5_RELEASE=Release-5.5` the
smoke step runs the 5.4.8 database and fails (exit 2, last row `FreeLibrary ... ok`), and build_server refuses those deps.
A debug pair for a compile-and-link check needs no LTO place: `C5_RELEASE=Release-5.5 build_all.py --src <tree> --out
<deps> --config debug --offline` (91 s) and `build_server.py --src <tree> --deps <deps> --config debug --out <out>`.
Script: `options/evidence/0896/server_build.sh`.*

**Shared pin folder at 22a12e2bc (main's lock x64-0.1b8-pins-h2 since 5381, beta 8; 4989, MC #37427, 2026-12-08):**
`F:/c5-64bit-work/keep/pin-22a12e2bc-release-pgo` = `build_all.py --config release-pgo --offline` (C5_RELEASE=Release-5.5)
of a plain source copy at `C:/c5-64bit-work/4989/src-22a12e2bc` (read only; fingerprint v1 3482d52e... 506 files = the
lock's, `[L]` 2026-12-08 22:4x: `bash server/evidence/0455/4989/pin_4989.sh src`, 5 s: a `--shared` clone of the owner's fork
clone, `git archive` of the 15 top-level entries the b2690b0e1 copy holds); the deps step `pin_4989.sh deps` is an LTO turn
(its own LTO START/END on desk 0136). The lock's profile is still vp64-077dc9808.profdata (trained on h1; `[I]` from a read of
`tools/x64-dll/build.py`: no check of the profile's pin against the commit was found). README.txt there. Laid out 2026-12-08 22:40-22:46 EST
(LTO START #37434 / END #37438) `[L]`: build_all OK in 366 s (dll 303 s), x64 DLL sha256 `5baa1650...`, 17,240,064 B,
"Release-5.5-138-g22a12e2bca". The build warns "RETRAIN the profile" (1 of 30168 functions unmatched, 0.003 %; a release take
stops on it): fine for functional builds, not a release build.

**Shared pin folder at b2690b0e1 (main's lock since 5277; 4790 W284, 2026-12-07, `[L]`):**
`F:/c5-64bit-work/keep/pin-b2690b0e1-release-pgo` = `build_all.py --config release-pgo --offline` (C5_RELEASE=Release-5.5)
of a plain source copy (fingerprint v1 a5c13156... 500 files = the lock's; read-only copy at
`C:/c5-64bit-work/5277/src-b2690b0e`), x64 DLL `4822a2b2...`, README.txt there. Laid out on the MC's word (#35346) in the
LTO turn (393 s, of it the DLL step 342 s). Use it read-only: `server/build_server.py --src <copy> --deps <that folder>
--config release --offline --out <out>` (build_server takes a release-pgo deps folder for `--config release`).

**Main's pins since 0914 (2026-11-29, beta 6; x64-vp55-defer-render-events ac472986a, i0-vp55 a7949901d = 0854's pins
+ 0902's Lua major-index guard):** TRAP `[C]`: the tools refuse `keep/pins-5.5-8459e414d` below against this lock, and
no shared keep folder at ac472986a exists until the MC names one. Build your own as 0914 did: `git -C <fork copy> archive
-o <t>/src.tar ac472986a <the top-level entries of keep/pins-5.5-8459e414d/src-x64-8459e414d>`, `tar --force-local -x`
into `<t>/src-x64-ac472986a` (fingerprint v1 c3fad8ae...ce5a 492 files = the lock's) (TRAP 0933, 2026-11-29 `[L]`: the owner's fork clone has no `ac472986a`; `git clone --shared --no-checkout <fork clone> C:/c5-64bit-work/<t>/fork`, then `git -C <that> fetch <fork_url> x64-vp55-defer-render-events`, then the archive from that clone), then `C5_RELEASE=Release-5.5
python -I -X utf8 tools/x64-dll/build_all.py --src <copy> --out F:/c5-64bit-work/<t>/deps --config release --offline`
(666 s, LTO link 345 s, 9.6 GB peak; DLL 3dfbcfd9...) and `server/build_server.py --src <copy> --deps <that> --config
release --offline --no-proxy --out F:/c5-64bit-work/<t>/srv` (365 s). Read-only copies while 0914's folders last:
`C:/c5-64bit-work/0914/src-x64-ac472986a`, `F:/c5-64bit-work/0914/deps`. **A server.exe + proxy of this checkout on
an OLDER pin** (to swap into a beta laid at that pin, as 0882 and 0899 did into beta 5): a plain copy at another commit is
refused even with `--unlocked` (`--unlocked` takes only a git `--src`). Copy `keep/pins-5.5-8459e414d/src-x64-8459e414d`
(40 MB) to `C:/c5-64bit-work/<t>/src-git`, `git init` + `git add -A` + one commit there
(`perf/evidence/0899/mksrc0899.sh`, paths at its top), then `python -I -X
utf8 server/build_server.py --src <that> --deps C:/c5-64bit-work/keep/pins-5.5-8459e414d/deps-x64-release --config
release --unlocked --offline --out C:/c5-64bit-work/<t>/server-build` through quietlock: OK in 119 s with the proxy ·
0899, 2026-11-29 `[L]`. The PGO retrain at this pin (runbook 1.8, about
50 min end to end with three LTO links): speedup-p1-pgo.md 14 · 0914 `[L]`. The model at a new pin: `python -I -X utf8
proxy/gen/regen_model.py --src <copy> --lock deps/dll.lock --write` (336 s), then `python -I -X utf8
proxy/tools/test_policy_table.py --src <copy> --out <scratch>` (both arguments required; 13/13),
`python -I -X utf8 proxy/gen/tests/test_gen_inout.py` and `python -I -X utf8 proxy/tools/gen_pure_list.py --check`; commit
all five model files of the one run. The i0 pin's 32-bit release (runbook 1.9) is laid out as `F:/c5-64bit-work/<t>/layouts/
i0ship-<c8>/` (DLL, PDB, SHA256.txt, README.txt) and named by i0.lock `release`; `python -I -X utf8
tools/d10/tests/test_pin_defaults.py` fails on the folder name until it is · 0914 `[L]`.

**Main's pins since 0854 (2026-11-28; x64-vp55-defer-render-events 8459e414d):**
`C:/c5-64bit-work/keep/pins-5.5-8459e414d/src-x64-8459e414d` (fingerprint v1 f1865e93... 492 files) and
`C:/c5-64bit-work/keep/pins-5.5-8459e414d/deps-x64-release` (0854's build_all release, x64 DLL 0976a1b7...; README.txt
there): use these in 1.2 and 1.4 in place of the a98c277ed folder named there; the commands are the same with the folder
name changed · laid out by impl-0854 on the MC's word #20391, 2026-11-28 11:3x · `[L]`.
TRAP (0854, 2026-11-28 `[C]`): from the merge of ticket 0854 `deps/dll.lock` names x64 `8459e414d`
(x64-vp55-defer-render-events, fingerprint v1 f1865e93... 492 files), so the tools refuse the a98c277ed folder below as
well. A build of your own at a later pin, as 0854 did before its folder existed: a plain source
copy of the build folders (`git -C <fork copy> archive <commit> CvGameCoreDLL_Expansion2 CvGameDatabase ...`, the
top-level entries of `keep/pins-5.5-a98c277ed/src-x64-a98c277ed`, then `tar --force-local -x`; its fingerprint must equal
the lock's, no `--unlocked`), `C5_RELEASE=Release-5.5 python -I -X utf8 tools/x64-dll/build_all.py --src <copy> --out
<out>/deps --config release --offline` (355 s, one LTO link place) and `server/build_server.py --src <copy> --deps
<out>/deps --config release --offline --out <out>/srv` (230 s) · vp55-dll-branches.md 9.2.
TRAP (0835, 2026-11-28 `[C]`): from the merge of ticket 0835 `deps/dll.lock` names x64 `a98c277ed`
(x64-vp55-defer-ai-diplomacy, fingerprint v1 93106581... 490 files), so the build tools REFUSE the a2627c8ac folders below
until a pin folder at a98c277ed is laid out (check `deps/dll.lock` `commit` against the folder name); meanwhile build your own
as 0835 did: a `--shared` clone checked out at a98c277ed, then `C5_RELEASE=Release-5.5 python -I -X utf8 tools/x64-dll/build_all.py
--src <clone> --out <out>/deps --config release --offline` (353 s, one LTO link place) and `server/build_server.py --src <clone>
--deps <out>/deps --config release --offline --out <out>/srv` (217 s) · deferred-ai-deals-spec.md 9.2.
Fastest: the shared read-only pin folder. **Main's pins since 0835 (2026-11-28; VP 5.5, x64-vp55-defer-ai-diplomacy a98c277ed):** `C:/c5-64bit-work/keep/pins-5.5-a98c277ed/src-x64-a98c277ed` (fingerprint v1 93106581...) and `C:/c5-64bit-work/keep/pins-5.5-a98c277ed/deps-x64-release` (0835's build_all release, x64 DLL ca9f42e6...; README.txt there); build.py refuses the older folder against main's lock. **The older pins (x64-vp55 a2627c8ac, main 0765-0835, the C5 cut of beta 5 and its hotfix 0.1b5h1 build on these; keep them):**
`C:/c5-64bit-work/keep/pins-5.5/src-x64-a2627c8ac` (the source, fingerprint v1 94579acb...) and
`C:/c5-64bit-work/keep/pins-5.5/deps-x64-release` (its `build_all.py --config release` with `C5_RELEASE=Release-5.5`,
x64 DLL sha256 2019c9d3...) · made by impl-0783 on MC-B's word, 2026-11-26 00:55-01:10, `bash server/evidence/0783/pins55.sh`
(652 s) · `[L]` its README.txt. The VP 5.4.8 pins (builds for a 5.4.8 machine, such as the laptop's tb1 on 2026-11-26,
from a commit before 0765's merge): `C:/c5-64bit-work/keep/pins-0.1b/src-x64-1b87dd185` and
`C:/c5-64bit-work/keep/pins-0.1b/deps-x64-release` (made by 0616). The commands below name the 5.5 pins. **On main the build tools REFUSE the 0.1b source folder**
(`build_proxy.py` and `build_server.py` check it against `deps/dll.lock`, a2627c8ac; MC-B #17882, 2026-11-26): a 5.4.8 build
needs a git tree at 1b87dd185 with `--unlocked`, a `--shared` clone of the local fork clone on C: (COMMON 15). Never
write into either pin folder. · `[I]` their README.txt,
[release-builds.md](release-builds.md) 6.5.

Your own copy (Git Bash) from a fork clone that has the pin (pins: `deps/dll.lock` `commit` for x64, `deps/i0.lock`
`commit` for 32-bit):
```
git -C <fork clone> archive -o C:/c5-64bit-work/<t>/src.tar <commit from deps/dll.lock>
mkdir -p C:/c5-64bit-work/<t>/src && tar --force-local -x -f C:/c5-64bit-work/<t>/src.tar -C C:/c5-64bit-work/<t>/src
```
or `git -C <fork clone> worktree add --detach <dir> <commit>` · seconds · every tool checks the source with
`resolve_src` (a git checkout at the pin without tracked changes, or a plain copy whose fingerprint equals the lock's;
`--unlocked` accepts only a git tree at another commit) · `[I]` `proxy/evidence/0535/build_0535.sh`, 0616 ·
[tools/x64-dll/README.md](../../tools/x64-dll/README.md) "What --src must be".

One fork file at a branch, from a worktree-isolated agent (the worktree guard refuses git in the fork clone; 0787,
2026-11-27, `[L]`, seconds, read only, nothing written to the fork):
`gh api "repos/<owner>/<repo>/contents/<path in the fork>?ref=<branch or commit>" -H "Accept: application/vnd.github.raw" > <file in your scratch>`
(`<owner>/<repo>`: the fork_url setting, `python -I tools/release/settings.py`). 0787 read the DLL's
deferred-diplomacy counters struct this way (72 bytes).

Fingerprint after a re-pin: `python tools/x64-dll/src_fingerprint.py --git <fork clone> [--commit REV]` or
`--dir <tree>` (prints the `fingerprint = ...` line) · `[L]` help 2026-11-21; the re-pin also runs
`python proxy/gen/regen_model.py --src <pin source> --lock deps/dll.lock --write` (`deps/dll.lock` header) `[C]`.

A fork clone of your own for a release take (D111; never the owner's own clone):
```
git clone --shared --no-checkout "$USERPROFILE/Documents/GitHub/Community-Patch-DLL" C:/c5-64bit-work/<t>/fork
python -I -X utf8 tools/fork/fork_identity.py set C:/c5-64bit-work/<t>/fork   # D329 handle identity + push check (6.4a)
FORK_URL=$(python -I tools/release/settings.py | awk -F'\t' '$1=="fork_url"{print $2}')   # the fork_url setting
git -C C:/c5-64bit-work/<t>/fork remote set-url origin "$FORK_URL"
git -C C:/c5-64bit-work/<t>/fork fetch origin x64-0.1b i0-0.1b ia-luaexec-no-loadstring
git -C C:/c5-64bit-work/<t>/fork fetch origin tag Release-5.4.8
```
· about a minute · `[I]` 0626 (2026-11-20, `tools/release/evidence/0626/`) · [release-driver.md](release-driver.md).

The MC's pins folder (setting `pins_dir`, `%USERPROFILE%/c5-i0`): `dlls/x64-<commit8>-p<tools8>/` and
`i0ship-<commit8>[-ia]/`. Read only for everyone but the MC. `[C]` `tools/release/settings.py`.

### 1.2 I want server.exe and the proxy against the shared pin build (the normal case)
```
python -I -X utf8 server/build_server.py --src C:/c5-64bit-work/keep/pins-5.5-a98c277ed/src-x64-a98c277ed --deps C:/c5-64bit-work/keep/pins-5.5-a98c277ed/deps-x64-release --config release --out C:/c5-64bit-work/<t>/server-build
```
Against `deps/dll.lock` since ticket 0854 (x64 8459e414d, 2026-11-28; the folder above is refused against that lock):
`python -I -X utf8 server/build_server.py --src C:/c5-64bit-work/keep/pins-5.5-8459e414d/src-x64-8459e414d --deps
C:/c5-64bit-work/keep/pins-5.5-8459e414d/deps-x64-release --config release --out C:/c5-64bit-work/<t>/server-build`: OK in
90 s with the proxy (34 s, purity test cached) · impl-0880 (2026-11-28 18:17) · `[L]`.
A server.exe to swap into a release built on an OLDER pin than the lock (0.1b5h2 = x64 8459e414d while the lock is
79e4e8100): the plain keep copy no longer matches the lock's fingerprint (`resolve_src` takes `--unlocked` for git
checkouts only `[C]`), so make a `--shared` clone at that commit and build with `--unlocked` against the keep deps
(script file, COMMON 12): `git clone --shared --no-checkout "$USERPROFILE/Documents/GitHub/Community-Patch-DLL"
C:/c5-64bit-work/<t>/fork`; `git -C <that> fetch https://github.com/artemigkh/Community-Patch-DLL.git
x64-vp55-defer-render-events` (the local clone lacked 8459e414d); `git -C <that> checkout --detach 8459e414d...`; then
`python -I -X utf8 server/build_server.py --src C:/c5-64bit-work/<t>/fork --unlocked --deps
C:/c5-64bit-work/keep/pins-5.5-8459e414d/deps-x64-release --config release --out C:/c5-64bit-work/<t>/srv`: OK in 182 s
with the proxy · 0879 (2026-11-29 22:00) · `[L]`.
Needs exe_tables; `--deps` a finished `build_all.py` folder of the same `--config` · 161-304 s (0616, 2026-11-20) ·
`<out>/bin` (server.exe, civ5save.exe, the x64 DLL and its libraries, PDBs: ready for `server/run_server.py --bin`),
`<out>/proxy/bin` (`--no-proxy` skips it), `<out>/render`; last line `build_server: OK` or `build_server: FAILED: <why>`
· 0616, 2026-11-20 · `[I]`, options `[L]` help · [release-builds.md](release-builds.md) 6.5-6.6, script docstring.
Without an LTO link place (5212, 2026-12-04, lock d351d20b3, `[L]`): another ticket's finished pin folder at the lock
(`<its folder>/pin/src-x64-d351d20b` and `pin/deps`, a `release-pgo` build_all whose `build_all.json` names the lock's
`src_commit`) copied whole into your own work folder (`cp -r`, 952 MB, never built in place: its owner may delete it), the
copy's fingerprint checked as below, then `python -I -X utf8 server/build_server.py --src <copy>/src-x64-d351d20b --deps
<copy>/deps --config release --offline --out <your folder>/srv` (a `release-pgo` deps folder is taken by `--config
release`): `build_server: OK in 421 s` with the proxy, through `quietlock.py run`.
No shared deps folder at the lock's commit (2026-12-01: none under `keep/` for 126d6de1a): copy a plain source at the lock
(`python -I tools/x64-dll/src_fingerprint.py --dir <copy>` must say "matches deps/dll.lock") and leave out `--deps`;
build_server then builds the DLL and its libraries too (LTO link place). TRAP `[L]`: set `C5_RELEASE=Release-5.5` for that
build: without it build_all's smoke step loads the 5.4.8 test database and the 5.5 DLL stops in CacheGameDatabaseData
with 0xC000001D (`build_all: FAILED at step smoke`) · 4938, 2026-12-01, about 8 min lost.
Segment Heap server (allocator trial): the same command with `--heap-type segment` (an embedded manifest; default
`default` = no manifest). Two arms for an A/B: build both from ONE clean commit (the build id is in `.text`), then check
`python -I -X utf8 perf/evidence/5037/pesections.py <a>/bin/server.exe <b>/bin/server.exe` (`.text` same) and, while it
runs, `python -I -X utf8 perf/evidence/5037/heapkind.py --image-dir <b>/bin` (SEGMENT or NT, read only) · 91-102 s
with `--no-proxy` · 5037, 2026-11-24 · `[L]` · [server-allocator.md](../08-performance/server-allocator.md).
A compile check of the server sources when `keep/` has no deps folder at the lock (never a build of record: `bin/` carries
the older DLL): `server/build_server.py --src <git archive at the lock> --deps <copy of an older
keep/pins-*/deps-x64-release> --config release --no-proxy --offline --out <dir>` through `quietlock.py run` after
`desk_slots --kind build` · 113 s · 5431, 2026-12-10 · `[L]`.
The same compile check at lock 623567bc1 with the kept beta 8 pin as deps (no keep folder at the lock; the lock's source
by `git -C <a clone that has it> archive`), and a VP64Server.exe for a swap into installed 0.1b8 for VP 5.5.1 (beta 8's
repository cut 56543afab, `git archive`d, with the branch's `server/src` diff applied, against
`F:/c5-64bit-work/keep/pin-22a12e2bc-release-pgo` read only and a copy of `C:/c5-64bit-work/4989/src-22a12e2bc`,
`--repo-commit` the cut): `bash server/evidence/5469/build_5469.sh prep|branch|b8` (tar needs `--force-local` for
`C:/` paths) · branch 123 s, b8 94 s, `--no-proxy`, out `<W>/srv-*/bin/VP64Server.exe` · 5469, 2026-12-10 · `[L]`.
CORRECTION (2026-12-11, impl-5469b, `[L]`): 56543afab is NOT beta 8's final cut; 0.1b8's installed server says `build: repo
fa640f42e` in server.log (the database logging imports fix, above). A server built at 56543afab boots with `FAILED: database
... LogError/LogMessage` in server-report.txt. Take the cut from the installed server's own `build: repo` line; for a swap
into 0.1b8 set `CUT=fa640f42e` in `build_5469.sh`. The live check that swaps it in, stock arm then fix arm on one save copy,
everything back by hash (about 17 min, on a SLOT GO; the ticket must be OPEN on the queue or `pool.py claim --ticket`
refuses): `ROOT5469=F:/c5-instances bash server/evidence/5469/run5469live.sh c5h-551-mpk2 [FROM_STEP]`; when another
owner's priority window holds the fix arm (quietlock run AND the harness launch gate both wait) and the MC allows the game
beside it: `bash server/evidence/5469/resume5469fix.sh c5h-551-mpk2 "<MC's post>"` (`--light` plus
`C5_QUIETLOCK_OVERRIDE`, logged), then it runs steps 10-16 · 5469, 2026-12-11 · `[L]` ·
[upstream-lua-fixes.md](../03-dll-engine-boundary/upstream-lua-fixes.md) 22.5.

### 1.3 I want server.exe from scratch (the DLL and its libraries too)
```
python -I server/build_server.py --config release --src C:/c5-64bit-work/<t>/src --out C:/c5-64bit-work/<t>/server-build-rel --offline
```
Needs the third-party archives in the cache (`python tools/x64-dll/thirdparty.py --offline` checks them), the LTO link
place · about 19 min (1,123 s, 4967, 2026-11-20) · as 1.2 · `[I]` ·
TRAP at a VP 5.5 pin (0923, 2026-11-29, `[L]`): without `C5_RELEASE_TEST_DB` the smoke uses the default descriptor's
5.4.8 database and `build_all` ends `FAILED at step smoke` with `CacheGameDatabaseData` `EXCEPTION_ILLEGAL_INSTRUCTION`;
prefix `C5_RELEASE_TEST_DB=C:/c5-64bit-work/keep/release-5.5-db/Civ5DebugDatabase.db` (1.11): at ac472986a `build_server:
OK in 661 s` (DLL 342 s, server 486 s in all, proxy 175 s with an uncached purity test 98/98) ·
[new-exe-build-26577625.md](../02-exe-internals/new-exe-build-26577625.md) C.1. Other switches (`[L]` help):
`--civ5save-only` (zlib + `civ5save.exe`, no `--src`), `--test-dialog`, `--no-render-events`, `--jobs N`,
`--unlocked`, `--quietlock-override "WHO: WHY"` (emergencies).

### 1.4 I want the proxy alone (x86 `CvGameCore_Expansion2.dll` + `vp64helper.exe`)
```
python -I -X utf8 proxy/build_proxy.py --src C:/c5-64bit-work/keep/pins-5.5-a98c277ed/src-x64-a98c277ed --out C:/c5-64bit-work/<t>/proxy
```
Needs VS 2008, LLVM, exe_tables; `--config` defaults to release; `--no-purity-test` drops step 7 (not for release
checks) · 61-73 s with the purity test cached (`C:/c5-64bit-work/cache/purity-test/`), about 4-6 min otherwise ·
`<out>/bin/`, `build-proxy.log`, `build-proxy.json` · 0616, 2026-11-20 · `[L]` help · [proxy-build-settings.md](proxy-build-settings.md).
TRAP (0984, 2026-11-30, `[L]`): at main 0793258100 `deps/dll.lock` pins 126d6de1a, and the command above with
`keep/pins-5.5-a98c277ed` stops at once ("plain copy (no .git) that is not the locked commit 126d6de1a"): make a copy at
the lock's commit as section 1.1 says, or pass `--unlocked` on purpose. A change to the helper alone
(`proxy/helper/*`) is linked by `build_proxy.py`'s own step 5b in `python -I proxy/tools/test_vp64helper.py --scratch
<dir>` (the `buildstep` case, with the build's environment; seconds), without a pin source.

### 1.5 I want the shell programs and the composite (plain, or ASan)
Git Bash, through the quiet lock (the `C5_SHELL_BUILD` value is THIS checkout's own folder; unset = refused, exit 2):
```
C5_SHELL_BUILD="C:\\c5-64bit-work\\<t>\\shell-build" python -I perf/quietlock/quietlock.py run --who <t> --what "shell build" -- cmd //c "shell\\build.cmd"
C5_SHELL_BUILD="C:\\c5-64bit-work\\<t>\\shell-build-asan" python -I perf/quietlock/quietlock.py run --who <t> --what "shell build asan" -- cmd //c "shell\\build.cmd asan"
```
cmd: `set C5_SHELL_BUILD=C:\c5-64bit-work\<t>\shell-build` then `shell\build.cmd [asan]`. PowerShell:
`$env:C5_SHELL_BUILD='C:\c5-64bit-work\<t>\shell-build'; cmd /c shell\build.cmd`. Needs VS 2022, SDK 10.0.26100.0,
`shell/third_party/minhook`, exe_tables; builds c5render first · about 4 min (2026-11-20, under load); ASan not timed
· `%C5_SHELL_BUILD%\bin\` (shell_composite.dll, test_host.exe, shell_server.exe, the tap hosts, farm guard test
programs, shell_composite.ini copied once), last line `BUILD OK: <bin>` · 4967, 0627 (2026-11-20); asan 0535
(2026-11-18) · `[I]` (no `--help`: any argument but `asan` exits 2) · [test-health-on-main.md](test-health-on-main.md) 6.
TRAP `[L]` (0877, 2026-11-28): with `MSYS_NO_PATHCONV=1` set, `cmd //c` under quietlock opens an interactive cmd that builds nothing; leave MSYS_NO_PATHCONV unset for this line (also noted near the quietlock section).
The frame build the shell suite also reads: `cmd //c "shell\\frame\\build.cmd <dir>"` (sets `C5_FRAME_BUILD`; section 2.3).
The model filter's and unit filter's stand-in suites on such a build (Git Bash, from the worktree root):
`C5_SHELL_BUILD='C:\c5-64bit-work\<t>\shell-build' PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I perf/quietlock/quietlock.py run --who <t> --what "model+unit filter tests" -- python -X utf8 -m pytest -q -p no:cacheprovider shell/tests/test_model_filter.py shell/tests/test_unit_filter.py`
· 152 tests, 433 s plain (2026-12-05); 158 with 5234 v3's six, 385 s plain and 404 s ASan (F:, 2026-12-05) · the palette
route cases alone: `-k "palette_route or skinned_ or map_def_one"` (26 tests, 79 s) · on an ASan build add `ASAN_OPTIONS="log_path='C:/c5-64bit-work/<t>/asanlogs/asan':log_exe_name=1" C5_ASAN_LOG_DIR='C:\c5-64bit-work\<t>\asanlogs'` (section 2.2's ASan line).
A failing-first build of ONE source file with this branch's host and tests (5234, 2026-12-05 `[L]`): commit first, then
`git checkout <old commit> -- shell/composite/unit_filter.cpp`, build into its own `C5_SHELL_BUILD` folder, `git checkout HEAD --
shell/composite/unit_filter.cpp`, run the new cases on that build; the chain `C:/c5-64bit-work/5234/chain.sh` (outside git)
does it with ASan (about 6 min a build). The skinned mixed-copy cases: `unit_filter_host --models --map-def-one ids|pal`
(`test_model_filter.py -k "skinned_ids_own or skinned_palette_own"`, 20 s) · research 05 unit-draw-filter.md 8.2a.
The particle tap (4788, TEST ONLY key `particle_tap`) on such a build: the same line with `shell/tests/test_particle_tap.py` (8 tests since 4788 a3, about 30 s ASan, 2026-12-06 `[L]`); its host runs `unit_filter_host --fake-exe --fork` with `VPSHELL_PARTICLE_TAP=1` and a test table of 34 digests (0..33) · research 05 effects-server.md 5.8. Live on a testbed host (4788 a2, 2026-12-06 [L], oldpc tb1, about 6 min a job under a TB_GRANT): the submit in `proxy/evidence/0042/4788/job_4788a2.py`'s docstring (product_path.py + arm h5 + the effect player + the tap's reader; BOTH `--env VP64_TEST_EFFECT_PLAYER=1 --env VP64_TEST_SOUND_EXEC=1`, else no record is played; the saves rule with copies inside the job), then `tb.py fetch JOB --out <work folder outside git>` and `python -I proxy/evidence/0042/4788/an_4788a2.py <fetched>/out` · effects-server.md 5.9.
The sweep (4788 a3, 2026-12-06): the cover file `python -I -X utf8 proxy/evidence/0042/4788/make_cover.py <census
out>/cover_set.tsv <work folder outside git>/cover.json` (census.py with `--game` and `--out` on C:, F: closed); offline
checks `python -I proxy/evidence/0042/4788/ptap_read.py selftest`, `sweep_rec.py selftest`, `run_4788.py selftest` (all
exit 0, about 15 s); the live job's submit in `run_4788.py`'s docstring (`--from ORDER --budget-s S [--subsets]`, the
next launch's `--from` in the fetched `out/resume.json`); after the fetch `python -I -X utf8
proxy/evidence/0042/4788/resolve_tex.py --sweep <fetched>/out/sweep --census <census out> --out <outside git>` · 5.10.

### 1.6 I want the render library or a render target, and the render tests
```
python render/build.py --config Release --target c5render --build-dir C:/c5-64bit-work/<t>/render-build
python render/build.py --test -R "landwater_region|coaststrips"
python -I perf/quietlock/quietlock.py run --who <t> --what "render asan" -- python render/build.py --asan --test -R coaststrips --build-dir C:/c5-64bit-work/<t>/build-asan
```
Needs VS 2022, LLVM, CMake + Ninja, exe_tables; tests need settings `render_game_dir` / `render_exe` (env
`C5_RENDER_GAME_DIR`, `C5_RENDER_EXE`) or `--game-dir`/`--exe`; any skipped test fails the run (COMMON rule 9) ·
default build tree `C:/c5-64bit-work/render-build/<key>/<config>` per checkout · 4911, 4914 (2026-11-20) · `[I]`,
options `[L]` help (bare: the docstring is the documentation) · `render/build.py` docstring.
TRAP `[L]` (5273, 2026-12-07): a `--build-dir` (and a builder's `--out` that holds its own c5render tree, e.g.
`build_render_tests.py`'s `<out>/c5render`) is tied to the worktree that configured it. From another worktree, configure
fails in seconds with `CMake Error: The source ".../render/CMakeLists.txt" does not match the source ... used to generate
cache` (`render/build.py: FAILED: configure`). A successor that resumes in a new worktree removes the old trees (or uses
new folders) before its first build.

The full ASan render build without tests: `python -I perf/quietlock/quietlock.py run --who <t> --what "render asan" -- python render/build.py --asan --build-dir C:/c5-64bit-work/<t>/build-asan` (cold about 3-4 min); this configuration builds with /WX, so a constant-expression check in a test fails with C4127 (the one-off of 2026-11-22 after 0665) `[L]`.

One test target alone, built and run (ticket 5250, 2026-12-06 `[L]`): `--target <test> --test -R "^<test>$"` builds only that
target, and ctest then says `Not Run` / "Could not find executable ... c5r_test_launcher.exe" (every render test runs through
the launcher, which a single-target build does not make). Build `--target c5r_test_launcher` into the same tree first;
`perf/evidence/5250/t5250.sh plain|asan [REGEX]` does both, each step through `quietlock.py run`.

The frame-jobs pool's own suite (`server/tests/render/frame_jobs`, tickets 0711, 0922, 5250, 5570; no c5render, three .cpp files
since 5570 (srv_render_common.cpp for W8's log collector, include shell/common), about 1 min plain): `python -I server/tests/render/frame_jobs/build_frame_jobs_tests.py --out C:/c5-64bit-work/<t>/fj [--asan]`,
then `C5_FRAME_JOBS_BUILD=C:/c5-64bit-work/<t>/fj/bin[-asan] python -I -m pytest -q -p no:cacheprovider server/tests/render/frame_jobs`
(the in-process suite, last line `frame_jobs_test: OK (<n> checks)`, and the negative children); both through
`quietlock.py run`; `perf/evidence/5250/fj5250.sh plain|asan` does build, suite and pytest (5250, 2026-12-06 `[L]`). 5570 (2026-12-13 `[L]`, workstation): build about 1 min, pytest 7 passed in
43-50 s, `frame_jobs_test: OK (6924 checks)`. Under another owner's priority window a light unit build passes the gate only
with `C5_JOB_CLASS=idle` AND MC-B's yes per build (5570 #42885, #42891: below normal priority, one compile, no ASan).

The server renderer's adapter choice (`ChooseAdapter`, `server/src/render/srv_adapter_pick.h`; ticket 5566, fork #89; no
c5render, no D3D, one .cpp): `python -I perf/quietlock/quietlock.py run --who <t> --what "adapter pick test" -- python -I
server/tests/render/adapterpick/build_adapterpick_test.py --out C:/c5-64bit-work/<t>/ap [--asan] --run`, last line
`build_adapterpick_test: OK: ... (cases passed)`, 12 cases · about 10 s plain, 15 s ASan · 5566, 2026-12-13 `[L]`.

A single-target test build (`render/build.py --target <test> --test -R "^<test>$"`) in a fresh tree first needs
`--target c5r_asan_canary` (ASan trees) and `--target c5r_test_launcher` built in the same tree, else the test cannot
start under ctest (4791, W254, 2026-12-05) `[L]`.

Do not name a variable, parameter or field `near` or `far` in render code: windows.h defines both as empty macros, so
the name vanishes and the code fails to compile with an unrelated error (4791, W254, 2026-12-05) `[L]`.

### 1.6e I want the kept-folder inputs of the render tests and tools: which, check them, copy them again (ticket 5401)
```
python -I -X utf8 render/evidence/0042/5401/check_defaults_5401.py [--hashes]
python -I -X utf8 render/tools/unitscene/oracle.py --list-inputs
python -I render/tools/bakecompare/test_bakecompare_4106.py --list-inputs
python -I -X utf8 render/evidence/0042/5401/copy_kept_5401.py dtap|oracle|exports|decal|all [--dry-run]
```
Default inputs that live in a kept folder, `C:/c5-64bit-work/keep/` or `F:/c5-64bit-work/keep/` (COMMON 16; never
under a ticket's tree, which a clean-up removes). 5401's copies are on F: by the MC's order (#37687: C: was the take's
drive) in `F:/c5-64bit-work/keep/5401-test-inputs/`. Each sub-folder's README.txt names its readers and originals;
its SHA256SUMS.txt lists sha256, path, size:
- `unit-oracle/`: `render/tools/unitscene/oracle.py`'s runs (`3907-runs`), 3909's records (`3909-out`), K3 fits
  (`4153-instances.csv`), gr2 manifest and archives (`0327-extract`), database (`0327-db`), height field
  (`heightfield/C5H-0301-TINY_0009_20261115-225124_workstation`; the old default under `scene-library/bundles/` had
  moved to `scene-library/retired/`), 3901's export (`0327-export-3901`, also `oracle_draws.py`'s EXPORT_3901); the
  install and MODS stay the c5h-c instance's. The same database copy is the default of the render units and landmarks
  ctests (`C5R_UNITS_DB`, `C5R_LANDMARK_DB`), `oracle_anim.py --db` and `server/tests/units/oracle_check.py --db`;
  its fpk/UnitModels of `oracle_anim.py --units-dir`; its height field the first default of
  `test_placement_catalogue.cpp` and of `oracle_check.py --heightfield` (all were `F:/c5-64bit-work/0327/...`, the
  scene library or the gone `C:/c5-64bit-work/0364/bundles`); `anim/` holds `oracle_anim.py`'s 0374 and 0395 inputs
  (census, tables 4405/4407/0395, blends, fits, bones; about 20 MB).
- `3907-exports/`: the 24 exports `shell/evidence/0301/3907/index.csv` and 3909's records name. oracle.py maps
  `F:/c5-64bit-work/0301/3907/exports/<rel>` to `--exports`/<rel> (B step: a rewritten `OUT/bc/index_kept.csv`).
  cities/c_industrial and c_modern were already gone (only their xml conversions remained); their units count as
  "file missing" in the pose step, as before. `C:/c5-64bit-work/keep/3907-exports` (5389) holds six of them again
  for the forest draw and unit shadow tests.
- `bakecompare-dtap/`: `test_bakecompare_4106.py`'s three recordings (4106, 4111, 0366); `C5_BC4106_DTAP_ROOT` moves
  all three, `--dtap` the first.
- `decal-install/`: `c5r_decal_test`'s install arm, `C5R_DECAL_GAME_DIR` = `install` (c5h-g's Assets/ and Resource/
  without audio and video, what c5r::gamefs opens) and `C5R_DECAL_MODS` = `MODS/(2) Vox Populi`. Its reference tiles
  stay in `C:/c5-64bit-work/keep/4104-decal-ref/` (5392).
Still NOT kept (git grep of 2026-12-09 over the render and server tests and tools, not evidence): `C5R_ARC_REF`
(F:/c5-64bit-work/0199/ref, render/tests/arc/arc_testutil.h), bakepost_test.cpp (F:/c5-64bit-work/0371/refupres),
`C5R_ICE_HUGE` and `C5R_ICE_REF` (F:/c5-64bit-work/0169/4307/ref_huge, 0169/4301/ref; render/tests/seamg),
`C5R_REFL_REF` (F:/c5-64bit-work/0382/ref, render/tests/water/reflection_test.cpp): move them before 0199, 0371,
0169 or 0382 is removed (COMMON 16).
The copy script reads each original once, never overwrites (an equal file is kept, a different one stops it), and
hashes the copy back; run it through `quietlock.py run`, one step at a time, with F: WRITE START/END on the desk.
Sizes and times (2026-12-10 01:4x-02:01, F: to F:, workstation quiet): dtap 4.6 MB (3 files, under 1 s), oracle
2.11 GB (26112 files, 418 s), exports 6.46 GB (43106 files, 705 s), decal 3.94 GB (7991 files from c5h-g, 198 s) ·
5401 (2026-12-09/10) · every step `[L]`.

### 1.6a I want the Fork particle draw tested, and its offline pictures (ticket 4790)
```
python -I perf/quietlock/quietlock.py run --who <t> --what "4790 plain" -- python render/build.py --build-dir C:/c5-64bit-work/<t>/rb --test -R c5r_effects_test_particle
python -I perf/quietlock/quietlock.py run --who <t> --what "4790 asan" -- python render/build.py --asan --build-dir C:/c5-64bit-work/<t>/rb-asan --test -R c5r_effects_test_particle
C5R_GAME_DIR=<install> C5R_EXE=<CivilizationV_DX11.exe> C:/c5-64bit-work/<t>/rb/tools/particle_draw/c5r_particle_shot.exe --list
C5R_GAME_DIR=<install> C5R_EXE=<exe> C:/c5-64bit-work/<t>/rb/tools/particle_draw/c5r_particle_shot.exe --effect ART_DEF_VEFFECT_<name> --out <existing scratch dir> [--times 0.25,1] [--dist 300] [--any] [--warp]
C5R_GAME_DIR=<install> C5R_EXE=<exe> C:/c5-64bit-work/<t>/rb/tools/particle_draw/c5r_particle_shot.exe --effect ART_DEF_VEFFECT_UNIT_SWORD_TRAIL_01 --out <dir> --times 0.25,0.5 --move 120,0,40
```
`--move VX,VY,VZ` (5359, 2026-12-08): the record moves at that world velocity, so a strip (trail) shows; each time also
prints `strips N (segments M)` and every face-the-emitter item's origin (effects-server.md 5.15).
The -R filter runs test_particles, test_particle_draw and test_particle_effects (the last two need C5R_GAME_DIR and
C5R_EXE, render/build.py sets them from its settings; the GPU test takes the hardware device, else WARP). Cold plain
build about 4 min, ASan about 4 min (2026-12-06, W276) `[L]`. The tool's `--out` folder must exist (exit 3 otherwise);
pictures are DIAGNOSTIC, never in git. effects-server.md 5.13.1.
Stage 2 (the server's divert and the render_particles key; W279, 2026-12-06): `python -I perf/quietlock/quietlock.py run
--who <t> --what "4790 divert" -- python -I server/tests/effects/run_particle_divert_test.py --out <dir> --render-build
<render/build.py --target c5render dir> [--asan --render-asan-build <ASan c5render dir>]` (plain, the injected negative,
ASan after a canary; no game files) and `python -I server/tests/effects/test_particles_key.py [--root <tree>]` (the key's
chain from the sources, seconds, no build) `[C]`. Run on 2026-12-07 (W281) `[L]`: the divert runner plain 21 s, with
`--asan` 35 s, on a plain render tree built by the -R line above (it builds c5render.lib and src/units/c5r_models.lib).
A render failing-first on an older commit of this repository from `git archive <commit>` needs the WHOLE commit (a
partial archive fails CMake configure: deps/sqlite's cmake takes server/src/common) and a copy of your
`deps/local-settings.ini` in it (else emit_header fails: `exe_tables` not set); use a new `--build-dir` after a failed
configure (W281, 2026-12-07, about 10 min lost) `[L]`.
Since 5376 (2026-12-08) the same runner also tests 4791's model divert (`testModelDivertClipEnd`; the class is in
`server/src/effects/srv_model_divert.h`, header-only, so no extra source): the model divert's OwnerEnd needs no other
runner; a change to `srv_trigger_stream.cpp` itself still needs a server build (1.2) to compile `[C]`.

### 1.6c I want our simulated particle directions swept against stock's fitted groups (tickets 5361, 5373)
```
python -I perf/quietlock/quietlock.py run --who <t> --what "<t> particles tool" -- python -I render/build.py --target c5r_effects_particles --build-dir C:/c5-64bit-work/<t>/build --game-dir <install>
python -I perf/quietlock/quietlock.py run --who <t> --what "<t> sweep" -- python -I render/evidence/0042/5373/sweep_dirs.py --tool C:/c5-64bit-work/<t>/build/tools/effects/c5r_effects_particles.exe --game <install> --cover C:/c5-64bit-work/4788/census/cover_set.tsv --fit C:/c5-64bit-work/5265/table/fit_table.jsonl --work <scratch dir> --out <after.csv> [--rings <rings.csv>] [--orders 157,172] [--reuse]
python -I render/evidence/0042/5361/sweep_dirs.py --tool <same exe> --game <install> --cover <same> --fit <same> --work <scratch dir 2> --out <before.csv>     # 5361's form: two coarse ticks, 4 seeds
python -I render/evidence/0042/5373/sweep_dirs.py --compare <before.csv> <after.csv>     # every changed group by name; exit 0 none lost, 1 some lost
python -I render/evidence/0042/5373/sweep_dirs.py --selftest                              # the ring measure on synthetic rings, seconds, no game data
```
A desk item (GAP on 0136; the tool build about 5 min from a cold tree, each whole cover-set sweep about 12-15 min, one
tool process at a time; 2026-12-08, W299) `[L]`. 5373's form ticks at 1/30 s (`--step`; 5361's two ticks of 0.0333 and
0.0667 s flip or freeze drag emitters, effects-server.md 5.20) and judges planar ring groups by the ring measure (64
seeds). `--reuse` rescores from the tool CSVs already in `--work` without running the tool (no desk item; the `--tool`
path must still exist). Outputs hold direction values: scratch only, never git (D83). Results: effects-server.md 5.13.1
"Ticket 5361" and 5.20; `render/evidence/0042/5373/sweep-gate.txt`.
The same measures with the emitters' start delay changed (ticket 5395, 2026-12-10, W307) `[L]`:
```
python -I render/evidence/0042/5395/sweep_md.py --delay N v3|v4 <sweep_dirs.py | sweep_v4.py arguments>
```
It adds `--motion-delay N` to every particles-tool call of the unchanged v3 (5373) or v4 (5390) measure; a desk item like
the sweep itself. The sweeps judge velocity, not timing, so a start delay is judged by particle_check, not by them
(effects-server.md 5.25).

### 1.6d I want the server's Fork strips dumped or drawn without depth in a live arm (ticket 5385, 2026-12-10, W306) `[L]`
Two TEST ONLY switches of `ParticleRenderer` (render/src/effects/particle_draw.cpp), read from the server's environment
at each create, so only where `render_particles=1` made the renderer; unset, nothing runs:
```
VP64_TEST_PARTICLE_STATS=<path> VP64_TEST_STRIP_DUMP=1     # every strip command into <path>.strips (magic C5SD5385; JSON lines, records with cb1, viewport, t0, the 68-byte vertices; ends at 64 MB)
VP64_TEST_STRIP_DEPTH_OFF=1                                 # every strip drawn with no depth view bound (quads unchanged)
VP64_TEST_STRIP_DEPTH_OFF=alt                               # only draw calls in an odd whole QPC second: depth on and off in one run
```
Their test: `python -I perf/quietlock/quietlock.py run --who <t> --what "5385 tests" -- python render/build.py --build-dir
<dir> --test -R c5r_effects_test_particle` (test `strip_dump_and_depth_off_test_only`, with C5R_GAME_DIR and C5R_EXE set;
ASan the same with `--asan`; 4 of 4, about 90 s plain and 150 s ASan on 2026-12-10). The live arm is 5375's `job_4794.py`
arm b with the switches (default alt; `--depth-off alt|1|0`), one oldpc job under a TB_GRANT entry (a desk item, about
7 min plus 1 min fetch), with a server and composite built for it (1.2) and the job's files as in 5375's job_4794 runs:
```
python -I -X utf8 tools/testbed/tb.py --host oldpc submit --grant <TB_GRANT entry id> --by <t> --headed --wait --timeout 3600 --file <dupcap.exe>=cap/dupcap.exe --file <native dir>=native --file <frontend assets>=frontend-assets --env TESTBED_SAVES=E:/c5-testbed/base/saves55 --file <server bin>=pp/bin --file <x64 DLL>=pp/proxy/CvGameCore_Expansion2.dll --file <shell_composite.dll>=pp/composite/shell_composite.dll --name "5385 b1" -- "%TESTBED_PYTHON%" render/evidence/0042/5385/job_5385.py --arm product --instance tb1-55 --save REL55-TINY_0008 --fights kill,melee --extras QuickCombatAnimations=0 --uncapped --issue 5385 --crop-max 1500x880
python -I -X utf8 tools/testbed/tb.py --host oldpc fetch <job> --out <work folder outside git>
```
The reader (`render/evidence/0042/5385/dumpstrips.py`; run in the worktree root, seconds to a minute):
```
python -I render/evidence/0042/5385/dumpstrips.py fields . --dump <fetched>/out [--tap <4794 A1 out with tap4794.ptz>] --fight kill   # the sword strips' vertex fields, server (depth on / off) against stock's tap
python -I render/evidence/0042/5385/dumpstrips.py swings . --dump <fetched>/out --fight kill [--jpg <scratch dir>]                  # per swing: RGB change inside the projected triangles vs a ring; crops with the outlines
python -I render/evidence/0042/5385/dumpstrips.py frames . --dump <fetched>/out --fight melee                                     # per frame glow medians, depth on against depth off
python -I render/evidence/0042/5385/dumpstrips.py selftest
```
The sword's strips are picked by texture `fx_trailwhite_01.dds`, set 45, blend 1 and the fight's QPC window from
`marks4794.json`. Crops and dumps are scratch, never git (COMMON 27, D83). Results: effects-server.md 5.26.

### 1.6f I want to know which depth view stock's Fork draws bind, or the sword strips per swing, server against stock (ticket 5405, 2026-12-10, W309) `[C]`
Offline only, read-only, seconds to a minute each, run in the worktree root; they print ids and numbers only (D83):
```
python -I -X utf8 render/evidence/0042/5405/fork_depth_5405.py exports <RenderDoc export root> [<root> ...]   # per Fork draw its target/depth resources; the units' pass-0 draws against the first Fork draw, with their depth state
python -I -X utf8 render/evidence/0042/5405/fork_depth_5405.py xml <capture .xml> [<.xml> ...]                 # every ClearDepthStencilView and every copy or resolve into a texture, per capture
python -I -X utf8 render/evidence/0042/5405/strips_5405.py geom . --dump <B job>/out --tap <A job>/out --fight kill     # where the sword strips lie: x/y/z, distance from the newest, camera depth, server against stock
python -I -X utf8 render/evidence/0042/5405/strips_5405.py swings . --dump <B job>/out --tap <A job>/out --fight kill   # per swing, by time from its first strip: count, path length, newest/max z, w and alpha
python -I -X utf8 render/evidence/0042/5405/strips_5405.py glow . --dump <B job>/out --tap <A job>/out --fight melee     # per capture frame the glow of the arc and the tail strips, stage A (its tap) against stage B (the dump); about 1 min
python -I -X utf8 render/evidence/0042/5405/strips_5405.py rest . --ptz <4788 sweep .ptz>                             # stock's material-45 strips of one sweep start over time (births at rest)
```
The export roots of 2026-12-10's run: `F:/c5-64bit-work/0301/{3907,3910}/exports` (XML under `exports/xml/`); B is a
5385-style job (job_5385.py, `VP64_TEST_STRIP_DUMP=1`), A a 4794 arm-a job with `tap4794.ptz`. `strips_5405.py` reads
5385's `dumpstrips.py` (`--lib <dir>` for another copy). Results: effects-server.md 5.27.
The live pair of 5.27 `[L, 2026-12-10]`: two oldpc jobs on one TB_GRANT entry with 1.6d's submit line and the same
`--file` lines (server and composite of one build), the command after `--` being `render/evidence/0042/5375/job_4794.py
--arm4794 a ...` for stage A (the tap) and `render/evidence/0042/5385/job_5385.py --depth-off 0 ...` for stage B (the
dump, depth always on), each with `--arm product --instance tb1-55 --save REL55-TINY_0008 --fights kill,melee --extras
QuickCombatAnimations=0 --uncapped --crop-max 1500x880 --issue <t>`; about 5 min each on oldpc plus 1 min fetch
(`fetch <job> --out <dir> --include out/tap4794.ptz`: the tap is left on the host otherwise).

### 1.6b I want the server's minimap pass (c5r::minimap) tested offline and against step A (ticket 5202)
```
python -I perf/quietlock/quietlock.py run --who <t> --what "minimap tests" -- python render/build.py --build-dir C:/c5-64bit-work/<t>/rb --test -R c5r_minimap
python -I render/tests/minimap/mkstate.py --out F:/c5-64bit-work/<t>/states --bundle C:/c5-64bit-work/scene-library/bundles/<newest C5H-0301-HUGE_0350_* in index.json> --stock2 F:/c5-64bit-work/0035/captures/huge/stock2 --shots0552 F:/c5-64bit-work/0552/shots
python -I perf/quietlock/quietlock.py run --who <t> --what "minimap compare build" -- python render/build.py --build-dir C:/c5-64bit-work/<t>/rb --target c5r_minimap_compare
C5R_GAME_DIR=<install> C:/c5-64bit-work/<t>/rb/tests/minimap/c5r_minimap_compare.exe F:/c5-64bit-work/<t>/states [--state huge_load] [--srgb 0] [--weight-bits N] [--diff-out <scratch>]
python -I perf/quietlock/quietlock.py run --who <t> --what "scenebundle minimap" -- python -I server/tests/render/scenebundle/build_scenebundle_tests.py --out C:/c5-64bit-work/<t>/sb --run --only minimap_inputs_test
```
ctest `c5r_minimap_test` (9 tests; needs C5R_GAME_DIR as every render test; `--asan --test -R c5r_minimap` the same under
ASan) · mkstate.py about 1 min, its states and every picture stay in scratch (COMMON 27) · c5r_minimap_compare is built
but not a ctest test: without a state folder it prints `SKIP: ...` and exits 77; last lines `FR2: minimap: seq 4 full 2
partial 0 frame-only 2 unchanged 0; every picture equal to a fresh full draw: yes` and `RESULT: 4 state(s) compared` ·
the member builds its own c5render (about 3 min), needs C5R_EXE, C5R_GAME_DIR and the C: library copy (C5_SCENE_LIBRARY
to override), last line `build_scenebundle_tests: OK: 1 test program(s) passed in ...` · 5202 (2026-12-01) · `[L]` ·
[minimap-server.md](../05-graphics-composition/minimap-server.md) 3.6.
*5472 (2026-12-10, `[L]`): the same member test as a failing-first RED on an older stage of a branch: `git archive` the stage into a scratch tree WITH `exebuild/`, `proxy/`, `ipc/` and the top `CMakeLists.txt` beside server, shell, render, models, options, tools, perf and deps (without them: emit_header's "no table ... catalogue (hash e3b0c442...)", then a missing `proxy/include/vp_livereload.h`), copy `deps/local-settings.ini` in, run the builder FROM that tree (it builds its own REPO). While the owner plays (plain GAP, below normal, 2 jobs): `CMAKE_BUILD_PARALLEL_LEVEL=2` and `MSYS_NO_PATHCONV=1 cmd.exe /c "start /b /belownormal /wait bash <script>"`; the c5render build about 10 min at 2 jobs, a second run with `--c5render <first out>/c5render` about 4 min (the common objects compile one by one). Scripts: `bash server/evidence/5472/bn5472.sh <tree> <out> [--c5render <dir>]` (it starts `sb5472.sh` below normal).*
*5472: a mod from its ModBuddy project (a `.civ5proj` without a built `.modinfo`, e.g. InGame Editor+ from n-core/InGame-Editor-Plus) into a TEST copy's MODS: `python -I -X utf8 server/evidence/5472/civ5proj_mod.py lay --proj <clone>/<name>.civ5proj --mods <copy>/Documents/My Games/Sid Meier's Civilization 5/MODS [--folder NAME]` (seconds; 92 files for IGE+ v46), `... remove --mods <MODS> --folder NAME` (only a folder it laid); refuses the owner's Documents. IGE+ v46 does NOT open on VP 5.5.1 (its own "IGE couldn't start" popup, minimap-server.md 7.7): run its HideFog / RestoreFog on the main thread with `drv5472.sh <inst> lua glance|unglance` (`ige5472.lua`).*
*5472 (2026-12-11, `[L]` c5h-551-b): the 0.1b8 VP 5.5.1 installer refuses a provisioned copy's test DLL too (exit 7, as 9087 on 5.4.8): `drv5472.sh <inst> dllrel` lays the VP 5.5.1 release DLL (keeps the copy's by hash), `dllback` after the removal. The installer writes no `ServerMinimap` line: `drv5472.sh <inst> opt ServerMinimap 1` adds it under `[Renderer]`. A back-buffer picture of the live composite: `drv5472.sh <inst> bb <tag>` (touches `shell_composite.shot` beside the DLL, converts the BMP from Logs; about 2 s).*
*5503 (2026-12-11): the member test finds its bundle BY SCENE ID through the library index, not by a dated folder: it reads `index.json` beside `C5_SCENE_LIBRARY` (the `bundles/` folder; `scenerun.py index` writes it, retired bundles are not in it) and takes the newest listed bundle whose `save` is `<prefix>-HUGE_0350` and whose name is `<save>_<yyyymmdd-hhmmss>_<machine>` (largest stamp); it prints `bundle by scene: HUGE_0350 -> <name> (newest of <n> listed in <index>)`. No index, a malformed one, no listed bundle of the scene, or a listed one whose folder is missing FAILS with a line naming the index and the scene. Until 5503 it named `C5H-0301-HUGE_0350_20261122-124422_workstation`, which 5492 moved to `F:/c5-64bit-work/scene-library/retired/` on 2026-12-11 (and the C: copy dropped): 4 checks failed (main 7b5c615 on the C: copy, 2026-12-11 23:22 `[L]`: `RESULT: 65 passed, 4 failed`, the feed, ice and water members missing and the mesh draw empty); with 5503 `RESULT: 121 passed, 0 failed` on the C: copy and on the F: master (`C5_SCENE_LIBRARY=F:/c5-64bit-work/scene-library/bundles`; main there 65/4 too), scenebundle-programs 5 of 5 on the C: copy (bundle_format 1337, minimap 121, recorder 276, sceneshot 384, sources 24; 17 min plain with sceneshot about 10 min) (TestBundleLookup adds the synthetic libraries below `--work`; the huge counts are unchanged on the new bundle: land 2689, mountains 66, explored 9808, 33 players, ice 427,774 triangles, River 27,480) `[L]`. The failing-first build of an older commit: `git archive` it into `C:/c5-64bit-work/<t>/red`, copy `deps/local-settings.ini` in, run that tree's `build_scenebundle_tests.py --out <t>/sb-red --run --only minimap_inputs_test` (c5render and the test about 7 min, plain, 2026-12-11), then the branch's with `--c5render <t>/sb-red/c5render` (render/ unchanged) to skip the second c5render build. That bundle is also what 5202's `mkstate.py --bundle` example above used. Same lookup by hand: `python -I -c "import json,sys; b=json.load(open(sys.argv[1]))['bundles']; print(max(k for k,v in b.items() if (v.get('save') or '').endswith('-'+sys.argv[2])))" C:/c5-64bit-work/scene-library/index.json HUGE_0350`.*
Since 5207 (2026-12-02, `[L]`): `mkstate.py` adds the bundle's River mesh (C5MM file form 2; `--no-rivers` for the old
states); `c5r_minimap_compare.exe --dump-textures <scratch>` (C5R_GAME_DIR set) writes the seven Minimap DDS files to
scratch and prints their formats; the member test also checks the ice/River mesh conversions (`RESULT: 95 passed`).
The live minimap rows on a 0.1b6h1 layout (one game copy, claimed; launches about 2 min to the map on 2026-12-02):
`bash server/evidence/5207/build_5207.sh all` (needs the held host patch in the working tree: `git apply
server/evidence/5207/host-5207.patch`, never committed while srv_render_host.cpp is held), then `run_5207.sh INSTANCE prep`,
`run_5207.sh INSTANCE 0`, `run_5207.sh INSTANCE 1`, `cmp_5207.sh`, `run_5207_pulse.sh INSTANCE FPS K` (the composite's
pulse dump: `C5_MMPULSE_DUMP=<folder>` in the game's environment) and `pulse_cmp.py <folder>`, `run_5207.sh INSTANCE
restore`; a rebuilt server swapped in with `swap_5207.sh INSTANCE` (all under `server/evidence/5207/`) · minimap-server.md 6.7.

### 1.6c I want a test program to run as on a system without System32's winsqlite3.dll (Proton 10.0), or to compare the bundled SQLite with winsqlite3
- Stand-in: include `server/tests/feed/no_winsqlite3.h` and call `NoWinsqlite3::Install()` (the test program's own LoadLibrary* import slots refuse any "winsqlite3" name with error 126), or link `server/tests/feed/no_winsqlite3_auto.cpp` and set `C5_TEST_NO_WINSQLITE3=1` (prints `NO-WINSQLITE3 slots N refused N loaded no` at exit).
- Feed suite with the stand-in, the TEST key and the negative: `python -I perf/quietlock/quietlock.py run --who <t> --what "feed tests" -- python -I server/tests/feed/run_feed_test.py --out <dir> [--asan] [--dbcopy-src <another srv_feed_dbcopy.cpp>]` (about 2 min; 3 min with --asan; the first run compiles sqlite3.c, about 40 s).
- The other SQLite source for a comparison: environment `C5_SQLITE_SOURCE=winsqlite3` (TEST key, read once; unset = the bundled 3.54.1).
- Every builder of the SQLite change: `bash server/evidence/5172/allb_5172.sh 1|2|2r|asan|3` (1 server.exe at the pin 137 s; 2 every Python builder 37 min; 2r render tests 27 min; asan 40 s; 3 rule A, MC-B's slot) · `C5_5172_SRC/DEPS/ALLB` move the inputs.
- Live smoke of a branch's server.exe on the 0.1b6h2 layout, new game and a load: `ROOT5172=<root> bash server/evidence/5172/drv5172.sh <inst> claim|stamp|rest|snap take|install|swap <server bin>|opts|new TAG|watch 100 TAG|collect TAG|check TAG|stop|putsave <exact save path> NAME|launch NAME|swapback|opts back|remove|rmsave NAME|snap restore|final|release` (about 15 min; set ROOT5172 or every phase waits a minute on pool.py list) · research: city-renderer.md 22.1, deps/sqlite/README.md. · 5172, 2026-12-03 `[L]` · [known-crash-causes.md](known-crash-causes.md) K56.

### 1.7 I want the x64 DLL and its libraries in one command (build_all)
```
python -I -X utf8 tools/x64-dll/build_all.py --src <src> --out C:/c5-64bit-work/<t>/deps --config release
```
Needs `<src>` at the pin, third-party archives (`--offline` refuses downloads), the smoke database (`--db`, default
the release descriptor's `test_db`), the LTO link place · about 13-16 min release (800-946 s, 4252; 15 min 0616);
debug 65-115 s · `<out>/dll/` (DLL, `build-summary.json`, `build.log`), `stubs/`, `host/`, `logs/<step>.log`,
`build_all.json`; last line `build_all: OK` with the DLL's SHA-256 · 0616, 2026-11-20 · `[L]` help ·
[tools/x64-dll/README.md](../../tools/x64-dll/README.md). `--config debug|release|release-pgo` here (no `fast`, no `pgo-instr`).
`--config release-pgo` (0513, 2026-11-24): the dll step with deps/dll.lock's locked PGO profile (its `profile-file`, or
`--profile FILE`; a file with another SHA-256 is refused before any step unless `--profile-unlocked`); stubs, libraries
and smoke host as release; then `server/build_server.py --config release --deps <that out>` lays it out (its
`bin/build.json` says `deps_config: release-pgo`) · `[C]` tests · [x64-dll-build-configurations.md](x64-dll-build-configurations.md) 4b.
The smoke step alone on a DLL of your own (0929, 2026-11-29, `[L]`, about 2 min): `python -I -X utf8
tools/x64-dll/smoke-host/run_smoke.py --host <a build_all out>/host --dll-dir <folder with the DLL> --dep-dir <that
out>/stubs --run <new folder> --db <the descriptor's test_db>` through `quietlock.py run`; `--host` is the FOLDER of
`smoke_host.exe` (the exe's path fails with FileNotFoundError); two arms: `server/evidence/0929/smoke.sh`.
Every 2D database table's values, two DLL forms compared (test-only dump hooks on scratch branches, a 1-turn headless
game each): `server/evidence/0929/run_dumps.sh` + `dumpcmp.py` (0929, `[L]`, about 1 min of games) ·
[upstream-13522-address-space.md](../03-dll-engine-boundary/upstream-13522-address-space.md) 6.3.

### 1.8 I want only the DLL (`build.py`): fast for functional work, release, PGO
```
python tools/x64-dll/build.py --src <src> --config fast --stubs <a release build's deps/stubs> --out C:/c5-64bit-work/<t>/dll-fast
python tools/x64-dll/build.py --src <src> --config release --stubs <stubs> --out C:/c5-64bit-work/<t>/dll-rel
```
`--config debug|release|fast|pgo-instr|release-pgo` (`[L]` help). Fast = release without LTO: compile about 4 min, link 1.9 s;
marked "not for timing", a layout holding it is named `<layout>-fast`; turnbench refuses it. Release link 470 s,
13.3 GB peak (2026-11-14), takes the link place. Exit 0 / 1 / 3 narrowing gate / 4 gave up waiting for the place ·
fast 0159 (2026-11-14), pgo-instr 4801 (2026-11-17) · `[I]` · [x64-dll-build-configurations.md](x64-dll-build-configurations.md) 1-4a.
The steps by hand (stubs, database, localization, smoke host) are in [tools/x64-dll/README.md](../../tools/x64-dll/README.md)
"The steps by hand". Link repeatability: `python -I tools/x64-dll/repeatcheck.py <out>/link.rsp` (no `--help`; build.py
prints the same line) · [x64-lto-link-repeatability.md](x64-lto-link-repeatability.md). ThinLTO: none (D121).
A header-only DLL helper tested on the host, without a DLL build (5466, 2026-12-10, `[L]`, seconds): `C5_JOB_OWNER=<t>
python -I perf/quietlock/quietlock.py run --light --who <t> --what "5466 test" -- python -I -X utf8
server/evidence/5466/test/run_text_bound_test.py --src <DLL tree> --asan --out <dir>` (the bound on notification texts,
`CvTextBound.h`; clang-cl x64 and MSVC ASan x64, `--expect-fail` negatives; the pattern for another header:
`server/tests/mp/sync_send/run_sync_send_server_test.py`) · [known-crash-causes.md](known-crash-causes.md) K72.6.
Three fast DLL builds of a fix on several pins one after another (5.5.1, 0.1b8's commit, 5.4.8 with `C5_VP_RELEASE=5.4.8`
and the 0.1b pin's stubs): `bash server/evidence/5466/build5466.sh build pin|b8|548` (2-3 min each with `--jobs 8`).

PGO (D184; the configuration `release-pgo`, ticket 0513, 2026-11-24; the release take uses it when deps/dll.lock
has `release-config = release-pgo`, set since 0774, 2026-11-26): `python tools/x64-dll/build.py --src <src> --config
release-pgo --stubs <stubs> --out F:/c5-64bit-work/<t>/dll-pgo [--shorten]` (the locked profile from deps/dll.lock
`profile-file = <pgo_dir>/<name>`: the setting `pgo_dir` (deps/local-settings.ini, env `C5_PGO_DIR`) is the folder
`C:/c5-64bit-work/keep/pgo`; unset, the build refuses naming it; `--profile FILE --profile-unlocked` for a trial).
`build.py --config release --profile` is refused since 0513. **Retraining** (the retrain rule: build-summary.json
`pgo_retrain.needed`, at every new pin; about 30 min, two LTO links of 12-16 GB; outputs on F: while C: is low): (1)
instrumented build `python -I perf/quietlock/quietlock.py run --who <t> --what "pgo-instr" -- <python.exe> -I -X utf8
<repo>/tools/x64-dll/build.py --src <pin src> --config pgo-instr --stubs <a release build's stubs> --out F:/c5-64bit-work/<t>/instr --shorten --jobs 8`
(15 min, link 519 s on 5.5); (2) a template bin with server.exe of the pin: the lock's `release` layout's bin, or `python -I -X utf8 server/build_server.py --src <pin src> --deps <a release build_all of the pin> --config release --offline --no-proxy --out F:/c5-64bit-work/<t>/srv` (4 min);
(3) `python -I -X utf8 tools/x64-dll/pgo/train.py --dll <t>/instr/CvGameCore_Expansion2.dll --template-bin <bin> --work F:/c5-64bit-work/<t>/train --raw F:/c5-64bit-work/<t>/raw --profile F:/c5-64bit-work/<t>/profile --saves <folder of the sets' saves>`
(under `quietlock.py run`; about 8 min; the sets and `--release` default from deps/dll.lock `base`: Release-5.5 = G,L,S
(0771's `VP55-HUGE_0350-B`, `HI-0771-LC21B55-T200`; no `--db`), Release-5.4.8 = H,M,S with `--saves F:/c5-64bit-work/0438/saves
--db F:/c5-64bit-work/0438/clientdb/stats-on/Civ5DebugDatabase.db`; writes `<work>/dll-lock-profile.txt` with `profile-file = <pgo_dir>/<name>`);
(4) `python -I tools/x64-dll/pgo/check_profile.py <profile> --work <dir>`;
(5) copy the profile to `C:/c5-64bit-work/keep/pgo/` (a README line there), replace the `profile`/`profile-file` lines of deps/dll.lock with the
txt's; (6) a release-pgo build and the identity check `python -I tools/x64-dll/pgo/identity.py --arm pin=<pin release DLL> --arm pgo=<release-pgo DLL> [--arm instr=<instr DLL> --reuse instr:L=<train>/run-L ...] --template-bin <bin> --work <dir> --saves <dir>` (sets by the release as in (3); IDENTICAL required) ·
scripts of the 5.5 retrain `tools/x64-dll/evidence/0774/scripts/` · 4801 (2026-11-17), 0513 (2026-11-24), 0774 (2026-11-26) · `[L]` · [speedup-p1-pgo.md](../08-performance/speedup-p1-pgo.md) 11, 12.
Define-off check when the lock's `release` layout of the pin is not on disk (5320, 2026-12-06, `[L]`, 15 min, two LTO
links as one LTO START/END pair on 0136, about 1.5 GB on C:): from a read-only detached worktree of the repository branch
whose `deps/dll.lock` names the pin, `python -I perf/quietlock/quietlock.py run --who <t> --what <text> -- python -I
perf/evidence/0562/5320/defineoff_control.py --repo <that worktree> --fork <fork clone> --branch <package branch> --work
C:/c5-64bit-work/<t>/defineoff[-m] [--markers] [--stubs-from <an earlier run's build/stubs>] [--lto-hook <script>]`:
defineoff.py's steps, then the pin itself built the same way and compared (`--markers`: the tools' marker defines in
CL for both, the shipped configuration). Fast define-on builds with the markers: `MARKERS=1 bash
perf/evidence/0562/5320/fastbuilds_5320.sh`. `#line` numbers on a base that has `#line` lines of its own:
`python -I perf/evidence/0562/5320/linecheck55.py --fork <clone> --base <pin> --define <P>[,<P2>] [--fix | --rev <ref>]`.
A package stacked on another package's head (5321 on TRADE, 2026-12-06, `[L]`, 11 min, two LTO links): the reference is
that head, not the pin, and both builds carry the markers and the lower package's defines:
`python -I perf/evidence/0562/5321/defineoff_control.py --repo . --fork <clone> --branch <package branch> --ref <lower
package head> --markers-on --define VP64_SPEED_TRADE --define VP64_SPEED_TRADE_TR4 ... --stubs <build/stubs> --work <new
dir> --lto-hook <script>` (main's own tools since 0960's merge: `--repo .`). Trap (5362, 2026-12-07 23:47, `[L]`):
the bc9f5dde3 pin STUBS (`--stubs-only`) can no longer be built with `--repo .`: main's `deps/dll.lock` pins b2690b0e1
since 5277, and `build_stubs.py` refuses the bc9f5dde3 source copy (fingerprint check, rc 1 in 14 s). Build them from a
detached worktree of 0a1cffe5f, whose lock pins bc9f5dde3 (fingerprint 4a7329b5, 497 files): `git worktree add
--detach C:/c5-64bit-work/<t>/r0960 0a1cffe5f`, then `defineoff_control.py --repo C:/c5-64bit-work/<t>/r0960 ...
--stubs-only` (`perf/evidence/0562/5362/fb_5362.sh`). Waiting for a slot on desk 0136 outside
`quietlock.py run`, and counting the open plain GAPs that `desk_slots.py --plain` does not limit:
`perf/evidence/0562/5321/gap_5321.sh`, `lto_hook_5321.sh wait`, `hold_5321.py` (an Nth `LTO END <t>` by a holder after
an entry id).
A speed package's identity, verify and negative controls on VP 5.5 on the LAPTOP (5320, 2026-12-06, `[L]`, a granted
functional job, inputs from C: only): `bash perf/evidence/0562/5320/stage_5320.sh` (pin layout, saves, game folder to
C:), `python -I -X utf8 perf/evidence/0562/5320/inputs5320.py write`, commit, then `python -I -X utf8
perf/evidence/0562/5320/submit5320.py --host laptop --grant <entry> --name <n> --expect-min <m> -- --games G,L,S` (9 min:
G 216 s, L 224 s, S 84 s, five arms each) or `--games V300,C43` (21 min); last line of `out/judge.txt` `job5320: PASS`;
`--smoke` first (4 min), `--dry-run` locally. Another package copies the three files and changes the arms and the rows.
A speed package's CLIENT items (windowed S4 identity pair, client soak) on the laptop's VP 5.5 copy, and its PGO arms
trained off the workstation (5320, 2026-12-06, `[C]` dry-runs only, not yet run): `python -I -X utf8
perf/evidence/0562/5320/subcl5320.py stage`, commit, `... subcl5320.py submit --grant <G> --name <n> --expect-min <m> --
--mode pair|soak` (`client5320.py`: product_path.py per arm with `SQLITE_LOGGING` on, statscmp; the soak runs 4807's screen
cycles inside product_path's game); PGO: `perf/evidence/0562/5320/pgo5320.py build pin|on instr|rel`, `inputs train|time`,
`submit train|time [--quiet] -- --mode train|pair|grade`, `merge pin|on --job-dir <fetched train job>` (research
08-performance/speedup-trade.md 5.6, 5.7).
Define-off check at a pin built with marker defines (4808, 2026-11-23, `[L]`, ~13 min, one LTO link, output on F:):
`bash perf/evidence/0504/4808/defoff.sh` (build_as_pin with the pin's describe, CL set to the marker defines, SOURCE_DATE_EPOCH read
from the pin DLL's __DATE__/__TIME__, then dllcmp --allow-build-id). A fast define-on build with the 0.1b markers (~5 min):
`bash perf/evidence/0504/4808/kb.sh <name> [--config release] DEFINES`. Trap: speedkit's defineoff/kitbuild scripts do not fit pins
built with marker defines.
A speed package stacked on another package's fork branch (5322, 2026-12-06, `[C]`): `#line` numbers against the branch
it is cut from, `python -I perf/evidence/0562/5322/linecheck55.py --fork <clone> --base <that branch's commit> --define
VP64_SPEED_<P> [--fix]` (seconds; new code goes in the `#if` branch, the stock text in `#else` + `#line N`); fast builds
with the pin's 7 markers + the lower package's defines: main's `perf/speedkit/kitbuild.py` (knows bc9f5dde3's markers
since 0960's merge), e.g. `perf/evidence/0562/5322/fastbuilds_5322.sh`. Trap: a script that runs `git -C <clone> commit -F
<msg>` needs an absolute message path (`"$(pwd -W)/..."`); the Edit tool drops the tabs of a whitespace-only line in a CRLF
file, which linecheck reports as "stripped line N differs".
Sampled grade profiles through `perf/evidence/0964/job0964.py` `profile_run`: between 5135 (`07dd48d31`, server named
`VP64Server.exe,server.exe`) and 5357 (`d856ab3f9`, 2026-12-07) the sampler's `wait_for_child` matched one name only and
every sampled run ended "did not start (exit 0)" (found by 5322, `[L]`). Fixed by 5357: no wrapper is needed; 5322's
`tjob5322.py` `comma_name_wait` is history (corrected 2026-12-07 by lead-0562, replaced the workaround line).
A fast define-on x64 DLL for a live check of a feature that needs the render messages (4986, 2026-11-23, `[L]`, about 6 min, no
LTO link; a local scratch branch only, never pushed): `git clone --shared <long-lived fork clone> <dir>`; fetch x64-0.1b and
x64-render-events from origin; `checkout -B <scratch>` at x64-0.1b; `cherry-pick -x addd57b8bf3f`; then `python -I -X utf8
perf/speedkit/kitbuild.py --fork <dir> --branch <scratch> --stubs C:/c5-64bit-work/keep/pins-5.5/deps-x64-release/stubs --out <out>
--config fast --define VP64_HIDDEN_EMBARK --define VP64_SPEED_DANGER --define VP64_SPEED_DANGER_DG7`; swap
`<out>/dll/CvGameCore_Expansion2.dll` into the layout's bin and restore by hash. Pictures from it are DIAGNOSTIC (D112).
The same on VP 5.5 with the render messages of version 2 (kind 1002; 0656, 2026-11-27, `[L]`): the fork branch
`x64-render-events-vp55` (x64-vp55 + both render-event commits) in your own `--shared` clone, then `perf/speedkit/kitbuild.py
--fork <clone> --branch <it> --stubs C:/c5-64bit-work/keep/pins-5.5/deps-x64-release/stubs --out <out> --config fast --define
VP64_HIDDEN_EMBARK --define VP64_SPEED_DANGER --define VP64_SPEED_DANGER_DG7` (86 s on a busy machine); server.exe and the proxy
against that tree so the server checks the header: `server/build_server.py --src <clone> --unlocked --deps
C:/c5-64bit-work/keep/pins-5.5/deps-x64-release --config release --out <out>` (277 s); a layout copy with the bin's DLL replaced,
laid by `lay.py` and the live plot changes by Lua: `bash server/evidence/0656/drv_0656.sh build|shell|layout`, then
`drv_0656.sh <inst> claim|prep|put|launch|ingame|dismiss|pick|apply <mode> <x> <y>|lines|shot|stop|collect|restore|verify|release`
(edit OWNER and W in the script for another ticket; a Tiny 5.5 load on F: about 2 min, the load screen needs `dismiss`) ·
[render-events.md](../03-dll-engine-boundary/render-events.md) 7.
The 32-bit preprocessed check of a fork commit that adds code behind a define (equal except `__LINE__`):
`bash server/evidence/0656/pp32_0656.sh` (edit A and B; a worktree of your fork clone; about a minute) · 0656 `[L]`.
Without editing, for every unit a branch changes: `bash server/evidence/0854/pp32_0854.sh <fork tree> <head sha> [<base sha>]`
(default base x64-vp55 a2627c8ac; put a one-line `commit_id.inc` stub in the tree first, the build makes it otherwise;
a failed preprocess leaves the tree detached at the base) · 8 units in about a minute · 0854 `[L]`.
A counting DLL at the 0.1b pin (counters behind your own `VP64_COUNT_*` define on a local scratch branch, the marker defines on)
and its census runs, headless (5040, 2026-11-24, `[L]`): scratch clone and branch `bash perf/evidence/5040/setup_fork.sh` (a
`git clone --shared` of the local fork clone, branch `count-5040` at 1b87dd185; seconds), edit, `bash perf/evidence/5040/fork_commit.sh
"<message>"`; build
`bash perf/evidence/5040/kb.sh <name> [--config release]` (fast 249 s; release 715 s with the LTO link place), output on F:; a
pin layout of your own `python -I -X utf8 server/build_server.py --src C:/c5-64bit-work/keep/pins-5.5/src-x64-a2627c8ac --deps
C:/c5-64bit-work/keep/pins-5.5/deps-x64-release --config release --no-proxy --out F:/c5-64bit-work/<t>/server-build` (215 s);
the identity job of M and H with the counters' CSVs from the candidate's run folders `bash perf/evidence/5040/id.sh <build> <job>`
(about 6 min; the headless server's working folder is its run folder, so a DLL's output files land there); longer runs without a
reference `bash perf/evidence/5040/long.sh <build> <job> [M_TO] [H_TO]`. Research: [speedup-danger.md](../08-performance/speedup-danger.md) 9.

### 1.9 I want the 32-bit (i0) release DLL of the pin by hand
From a worktree of the fork at `deps/i0.lock` `commit`, PowerShell (the PATH prefix is needed:
`NoDefaultCurrentDirectoryInExePath=1` hides `update_commit_id.bat`):
```
git -C <fork clone> worktree add --detach <dir> <commit from deps/i0.lock>
$env:PATH = "C:\Program Files\LLVM\bin;<dir>;$env:PATH"; python build_vp_clang.py --config release
```
Git Bash, from `<dir>` (the take's form, NOT VERIFIED by hand): `PATH="/c/Program Files/LLVM/bin:$PWD:$PATH" python build_vp_clang.py --config release`.
The same through quietlock from the repository root, for a fork worktree with a fix on the i0 pin (0902, 2026-11-29, `[L]`):
`python -I perf/quietlock/quietlock.py run --who <t> --what "<what>" -- sh server/evidence/0902/build_x86.sh <tree> debug|release`
(prints the DLL's size and SHA-256; debug ~1 min without LTO, release is an LTO link: MC-B's or the owner's word first, D121).
A `git archive` copy has no git: stub `update_commit_id.bat`. Start it through `quietlock.py run` · about 5 min
(271 s, 2026-11-14) · `<dir>/clang-output/Release/CvGameCore_Expansion2.dll` · normally built by the take (0626,
2026-11-20, plain and instance-aware `-ia`; the IA patch is the pin's `tools/release/ia/ia-<pin>.patch` since 0825,
else per base `IA_PATCHES` in `tools/release/stages/build.py`) ·
`[I]` · [build-and-install-dll.md](build-and-install-dll.md) 1, 5.
The release (LTO) build of a fork tree inside the link place, and an `-ia` pair by hand (0929, 2026-11-29, `[L]`, about
7 min each, one after the other): `git apply --whitespace=nowarn tools/release/ia/ia-<pin>.patch` in a detached worktree
of your fork clone (uncommitted, as the take does; 0766's patch does NOT apply on the 5.5 pins), then
`bash server/evidence/0929/build_x86_all.sh` (edit its tree names; each tree through `quietlock.py run` +
`server/evidence/0929/x86_rel_linkplace.py <repo> <tree>`; DLL and PDB copied to `F:/c5-64bit-work/<t>/x86-<tree>/`).
The log stays empty until the build ends (buffered).

### 1.10 I want a 43-civ variant
| Part | Command | Notes |
|---|---|---|
| x64 DLL | `python -I -X utf8 tools/x64-dll/build_all.py --src <src> --out <out> --config release --major-civs 43` (also `build.py ... --major-civs 43`) | define `MOD_GLOBAL_MAX_MAJOR_CIVS=43` on the DLL step only; version `+m43`; the smoke must print "Supporting 43 major civilizations" · 0616, 4252 `[I]`, option `[L]` help |
| server + proxy | `server/build_server.py --deps <the 43 build_all out> ...` (1.2) | no define: server and proxy are the same for 22 and 43 (MC decision G1) |
| shell / composite | unchanged | |
| 32-bit plain and `-ia` | only through the take (`take_release.py ... --major-civs 43`): the define is injected into the copy's `build_vp_clang.py` predefs; layouts `i0ship-<c8>-m43[-ia]` | no fork commit |
| release take | `python -I tools/release/take_release.py Release-5.4.8 --carry pins --major-civs 43 --descriptor <d> --fork <clone> --work <run> --scratch <s> --who <t> --gate-wait 60 --tier candidate --only <stage>` for stages survey, branches, testdata, lock, build, model, purity, pack | 37-38 min, build 1,791 s · `tools/release/evidence/0626/s11_take43.sh`, 0626 2026-11-21 `[I]`; a work folder of one count refuses another (exit 2) |
| installer | `build_installer.py --work <std take> --work43 <m43 take> ...` (1.13) | one installer holds both |

Validated values 22 and 43; 2-62 with `--unvalidated-major-civs`; 63+ refused. 43-civ journeys need an instance
carrying the 43-civ VP (0643). · [player-limits.md](../03-dll-engine-boundary/player-limits.md),
[release-builds.md](release-builds.md) 7.
Another count, headless (0595, 2026-11-27, `[L]`): `bash research/07-architecture-decisions/evidence/0595/build_m62.sh` (build_all `--major-civs 62 --unvalidated-major-civs` + build_server `--no-proxy`, about 30 min under load), then `run_arm.sh <name> <layout> <majors> <city states> <turns> <timeout>` there. On VP 5.5 a 62 build needs `make_c0_inputs.py` (stand-in civilisations and the luxury constant): without them every new game fails in map generation ([idea-0595-more-civs-stage1.md](../07-architecture-decisions/idea-0595-more-civs-stage1.md) 3).

### 1.11 I want a release take (`tools/release/take_release.py`)
DESCRIPTOR GUARD (0837, 2026-11-27, `[C]`): a take is refused (exit 2, one line per missing field) unless its descriptor
carries `shell_config` i3 and a non-empty `options` set (the repository's Release-5.5.json and Release-5.4.8.json do since
0837), or the take says `--test-only` (recorded in the state; `--not-test-only` takes it back; `--test-only` with `--for-owner`
is exit 2, and `--owner-check` answers NO for a test-only state). build_installer.py refuses a thin pack (exit 4) unless
`--test-build`; the hi_journey stage refuses D162 for a build without the compositor. release-builds.md section 9.
Candidate tier (build to fixchecks), started in the background, never under a shell timeout:
```
python -I tools/release/take_release.py <tag> --fork C:/c5-64bit-work/<t>/fork --gate-wait 60 --work C:/c5-64bit-work/<t>/run [--skip-ia]
```
The validated take of the pins for a build the owner plays (the first beta's form):
```
python -I tools/release/take_release.py Release-5.4.8 --tier validated --carry pins --for-art --descriptor C:/c5-64bit-work/<t>/<descriptor>.json --fork C:/c5-64bit-work/<t>/fork --work C:/c5-64bit-work/<t>/std/run --scratch C:/c5-64bit-work/<t>/std/scratch --who <t> --gate-wait 60
```
with, in the same shell, `C5_JOB_OWNER`, `C5_POOL_OWNER`, `C5_RELEASE_INSTANCE`, `C5_RELEASE_HI_INSTANCE`,
`C5_RELEASE_HI_TICKET`, `C5_RELEASE_HI_ADDRESS`, `C5_RELEASE_HI_BY`, `C5_RELEASE_TESTBEDS=local`,
`C5_SCENE_ASSET_ROOT=C:/c5-64bit-work/scene-asset-root/mods548-vt`, and `unset VP64_DEV_READY_BUILD` ·
`C5_RELEASE_TICKET=<ticket> C5_RELEASE_ADDRESS=<live queue address>`: the instance stage claims with them (else with
`C5_RELEASE_HI_TICKET`/`_ADDRESS`); without either it stops at once, nothing claimed (0640, 2026-11-23, `[C]` hermetic; the
earlier work-around `pool.py transfer <I> --by <who>-release --ticket <id> --address <addr>` is no longer needed) ·
Installed-layout journeys (0640, 2026-11-23, `[C]`): `C5_RELEASE_HI_INSTALLED=<I>` plays the product route only
(`C5_RELEASE_HI_ROUTES` unset = product); a stock route there stops before the claim (cannot be judged). A fresh stock route: after
the installer's removal, `C5_RELEASE_HI_ROUTES=stock C5_RELEASE_HI_INSTANCE=<I>` without `C5_RELEASE_HI_INSTALLED`, or the tier path ·
`tools/release/evidence/0626/s10_take.sh` (0626, 2026-11-20/21) `[I]`.
Needs settings `pins_dir`, `clones_dir`, `fork_url`, `core_db`, `exe_tables`; 65 GB free on C:; the LTO link place ·
candidate about 1 h; validated standard take about 4 h 35-40 min; with the 43-civ take, the installer and one
installed instance about 6 h · exit 0 tier reached, 10 STOP (one line naming the stage and how to unblock; fix and run
the same command again, it resumes), 1 failed (`<work>/logs/<stage>-<name>.log`), 2 arguments, 3 gate. A file
`<work>/STOP` ends it before the next step (never while a journey's game runs). Rerun one stage with `--only STAGE`,
from a stage on with `--from STAGE`. D162 answer from the state alone:
`python -I tools/release/take_release.py <tag> --art-check --work <dir>` (exit 0 yes, 10 no, 2 no state).
Tiers and stages: `candidate` = survey, branches, testdata, lock, build, narrowing, census, model, purity, pack,
offline, savetest, drift, fixchecks; `validated` adds refsave, instance, wholegames, hi_journey, report
(`tools/release/stages/validated.py`) · `[C]`, options `[L]` help ·
[release-driver.md](release-driver.md) W7.3, [release-builds.md](release-builds.md) 7, [tools/release/README.md](../../tools/release/README.md),
[new-vp-release-checklist.md](new-vp-release-checklist.md).
Read a descriptor: `python -I tools/release/descriptor.py [--tag TAG] [--field NAME] [--check-files]` (files in
`tools/release/releases/`) `[C]`.
A new release with no descriptor and a two-part tag (Release-5.5, 0764, 2026-11-25, `[L]`): the tag check wants
`Release-x.y.z`, so name the base commit, start from the old descriptor and carry a release copy of the series:
`python -I tools/release/take_release.py Release-5.5 --base-commit b0bce8c2f23c865cf5b0779986654366c88cef62 --base-release Release-5.4.8 --tier candidate --carry series --series tools/x64-dll/evidence/0764/carry-Release-5.5.tsv --skip-ia --fork <clone> --work F:/c5-64bit-work/<t>/take --scratch F:/c5-64bit-work/<t>/scratch --who <t> --gate-wait 60 --only <stage>`
(wrapper `bash tools/x64-dll/evidence/0764/take.sh <work> <scratch> <clone> --only <stage>`) · testdata 1.5 min (writes
`<work>/testdata/Release-5.5.json` and the 5.5 database), build 40 min, drift 8 min · results
[vp55-dll-branches.md](../03-dll-engine-boundary/vp55-dll-branches.md) 5-6.
The patch side of a pin move (0765, 2026-11-25, `[L]`; research [vp55-patch-side.md](../03-dll-engine-boundary/vp55-patch-side.md),
scripts `research/03-dll-engine-boundary/evidence/0765/`):
- A small source copy of a pin (40 MB, the build folders only; the fingerprint covers only those, so every builder
  takes it): `bash research/03-dll-engine-boundary/evidence/0765/srccopy.sh <commit> <dest>` (seconds; it reads
  `C:/c5-64bit-work/0765/fork`: edit `G` for your clone), then `python tools/x64-dll/src_fingerprint.py --dir <dest>`.
- The smoke of a new release's DLL needs its database: `C5_RELEASE_TEST_DB=<the release's test db>` (or
  `C5_RELEASE=<its descriptor>`) before `server/build_server.py --config release --src <copy> --out <out> --offline`
  (about 18 min on C:, 2026-11-25). The release's own tools (`test_proxy_rt.py`, `run_server.py`, the take) read the
  descriptor through `C5_RELEASE=<file>`.
- The localization database of a release from its texts (the testdata stage keeps the base release's):
  `python -I research/03-dll-engine-boundary/evidence/0765/locbuild.py --plan <testdata>/db/Civ5DebugDatabase.db.build/plan.txt
  --game-dir <testdata>/game/<game folder> --exe <civ5-headless>/out/Release/<build>/civ5headless.exe --base <a base
  game Localization-Merged.db without mods> --work <dir>` (1-6 min; output `<dir>/Localization-Merged.db` and
  `locbuild.json`); 5.5's is kept in `C:/c5-64bit-work/keep/release-5.5-db/`.
- The purity lists at a new pin: `python -I -X utf8 proxy/tools/derive_purity.py --src <copy> --dll <x64 DLL> --out <dir>
  --commit <c>` (seconds; `report.tsv` names each dropped row and why); after the hand re-audit, `[cited at <c>]` on
  the rows whose cited text changed, `AUDITED_AT` in derive_purity.py = the pin, then
  `python -I -X utf8 proxy/tools/derive_purity.py --make-baseline --fork <clone>` (0 unresolved wanted) and
  `python -I -X utf8 proxy/tools/gen_pure_list.py --check`. A citation of a file whose name starts with `!` is not read
  (write it in prose). Without the re-baseline `build_proxy.py` stops at its step 7.
- **The database import coverage of a new x64 pin, before the pin is accepted** (5381, 2026-12-09 `[L]`, MC #37800):
  build the pin's x64 DLL (std, and m43 when the 43-civ line moves too), then
  `C5_DB_COVERAGE_DLLS=<dll> PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -m pytest -q server/tests/remote/test_db_import_coverage.py`
  (seconds): every `CvGameDatabase_x64.dll` member the DLL imports must be in the server's write recording
  (`server/src/remote/srv_remote_db.cpp`, kHooks or kNeutral). Beta 8's h2 pin imported `Connection::LogError` and
  `LogMessage` (upstream #13791, #13800), which the recording did not list: every session ended FAILED (server exit 2,
  strict ends at boot), and nothing before the take's offline stage caught it; the cut moved to fa640f42e
  (release-builds.md 22).
- The purity re-audit after a pin move, before the lock change is merged (0923, 2026-11-29, `[L]`; 0914 moved the lock
  without it and main's plain build failed at step 7 for a day): (1) a `--shared` fork clone of your own that holds the
  new pin (`git clone --shared --no-checkout <local Community-Patch-DLL> C:/c5-64bit-work/<t>/fork`, then `git -C <that>
  fetch <a clone or the fork remote> <pin>`), a plain copy (`git -C <that> archive <pin> | tar -x -C <t>/src-<pin8>`);
  (2) `python -I -X utf8 proxy/tools/derive_purity.py --src <t>/src-<pin8> --dll <any x64 DLL, only hashed> --out
  <t>/derive --commit <pin8>` (seconds): every `dropped` line is a row to re-audit by hand (proxy-design.md 17.5b, 17.5c are
  the worked examples), never an allow-list entry; (3) the list edits and the re-baseline as the line above;
  (4) compare the old and new baselines entry by entry (`python -I research/03-dll-engine-boundary/evidence/0923/cmp_baselines.py OLD NEW`, keep a copy of the old baseline first: only the
  re-audited rows may differ beyond moved lines); (5) `PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -m pytest -q -p
  no:cacheprovider proxy/tests/test_purity_drops.py` (its `test_baseline_is_audited_at_the_lock_commit` fails while
  the lock and `AUDITED_AT` differ) and again with `C5_VP_RELEASE=5.4.8`; (6) a plain `server/build_server.py` at the
  pin passes step 7 (1.3 from scratch, or 1.2 with the pin's shared deps). `regen_model.py` EQUAL and
  `gen_pure_list.py --check` do NOT show this: neither derives at the new source.
- A pin move that picks fork commits of speed packages (with `#line` directives) onto a pin whose other picks change the
  same files (0960, 2026-12-04, `[L]`; scripts `server/evidence/0960/`): picks with the public handle as committer and
  re-authored own commits, `bash server/evidence/0960/make_branches.sh` / `pick_infokey.sh` (edit the commit lists; the
  author file `C:/c5-64bit-work/0759/author.txt`; `git cherry-pick --no-commit` + `commit -F <message>` so no cherry-pick
  line), then the `#line` check, seconds: `python -I server/evidence/0960/linecheck.py <fork clone> <tree without the
  packages> <head> <files...>` (each `#line N` must be followed by line N of the file without the packages; 0960 found
  two wrong ones in CvGlobals.cpp, where the revised #13522 adds a line above 5181's block). A package's marker define
  goes into `tools/x64-dll/build.py` `MARKER_DEFINES`; a package without a header of its own gets a marker header in the
  fork (0960's `VP64SpeedMissionary.h`). Upstream PR state before the picks: `gh api
  repos/LoneGazebo/Community-Patch-DLL/pulls/<n> --jq '.state, .merged, .merge_commit_sha, .head.sha'` (a merged PR is
  taken as master's squash commit; since D378 the repository is `VoxPopuliTeam/Vox-Populi`).
- A pin move whose branch must sit on the LAST RELEASED pins (D346; 0960's rebuild, 2026-12-05, `[L]`; scripts
  `server/evidence/0960/rebuild/`): first the per-commit table, minutes: `bash pids.sh > pids.log` (`git patch-id
  --stable` of the released line, of your picks, of each PR's commits over its merge base with upstream master and of
  master's squash commits; about 5 min on a `--shared` clone) then `python -I table.py pids.log` (every commit with the
  others of the same patch id: a pick whose id is already on the released line is dropped; a released commit whose PR
  merged in another form would be replaced). Then `make_branches.sh x64|i0 <name>` (plain cherry-picks of your own
  commits onto the released pin, committer the handle), the `#line` check again (`linecheck.sh <head> <last upstream
  pick>`: the released commits may move lines under a package's `#line`), and `treecheck.sh` (the head's tree against
  `git merge-tree --write-tree --merge-base <old base> <old head> <released pin>`: equal but for the `#line` fixes).
  Trap [L]: with `core.autocrlf false` set in the worktree after its checkout, the x64 worktree's `git status` showed 51
  files changed (line ends only; the commits were clean, `git show --stat` 1 file) while the i0 one showed none: set it
  before `git worktree add`, and build the x64 DLL from a `git archive` copy (`srccopy.sh`), never from the worktree.
- The same-machine check that the owner is not playing before a heavy phase is MC-B's (#30860: `tasklist //FI
  "IMAGENAME eq CivilizationV_DX11.exe" //FO CSV //NH`, read only); a worker whose permission system refuses such a
  process listing leaves it to MC-B's GO (0960, 2026-12-05).
- The lock names the pins folder as `<pins_dir>` (the `pins_dir` setting): `run_d10.py`, `run_pair.py` and
  `perf/speedkit/defineoff.py` resolve it (and `%VAR%`).
- The 43-civ take of a release with a two-part tag on the moved locks: `python -I -X utf8 tools/release/take_release.py
  Release-5.5 --base-commit b0bce8c2f23c865cf5b0779986654366c88cef62 --descriptor <the release's descriptor> --tier
  candidate --carry pins --skip-ia --major-civs 43 --fork <clone> --work F:/c5-64bit-work/<t>/take43 --scratch
  F:/c5-64bit-work/<t>/scratch43 --who <t> --gate-wait 60 --only <stage>` for survey, branches, testdata, lock, build
  (`research/03-dll-engine-boundary/evidence/0765/p4_m43.sh take`; 1 h 47 min on a loaded F: drive, the two whole-tree
  source archives alone about 25 min), then one headless game on its x64 layout:
  `C5_RELEASE=<descriptor> python -I -X utf8 server/run_server.py server/tests/specs/continents-large-30majors-fixed-seed.json
  --turns 10 --run <dir> --bin <layout>/bin --fail-on-unserved` (148 s).
- The verify leg's `--proxy` is the proxy DLL FILE (`<build>/proxy/bin/CvGameCore_Expansion2.dll`), not its folder
  (PermissionError otherwise); with `VP_PROXY_PURITY="<purity.tsv>|<x64 DLL>"` it exercises the UI-Lua mirror.
- The harness checklist runs as a module from the checkout without `-I`: `python -X utf8 -m tools.harness.checklist
  --instance <inst> --turns 10 --out <json> --evidence-dir <dir>` (with `-I`: "No module named 'tools'").

### 1.12 I want the validation tiers (epic 0630, D220/D221; `tools/release/tiers/`)
A hotfix take (budget 60 min; only `hotfix` exists so far) on the last accepted take's results, started in the
background, never under a shell timeout, with the same environment as 1.11:
```
python -I tools/release/tiers/take_tier.py <tag> --tier hotfix --base-take <accepted take's work> --results C:/c5-64bit-work/<t>/results --descriptor <d> --fork <clone> --carry <the base's mode> --for-art --jobs 4 --work C:/c5-64bit-work/<t>/hotfix --scratch C:/c5-64bit-work/<t>/hotfix-scratch --who <t>
```
Options besides take_release.py's (all of them but `--tier` and `--art-check`): `--base-unaccepted` (a base that
reached no tier: dry runs and D232 only, said loudly and recorded), `--require-adoption` (D232: any build in the
tier is a STOP), `--results DIR` (the results store). Exit codes, `STOP` file, `--only` and `--from` as 1.11.
TRAP (9087, 2026-11-27 `[L]`): `--require-adoption` also STOPs when the base's checkout is another commit than the
tier's, even if only notes differ; the flag is kept in the work folder's state (a `--from` resume without it still
STOPs): use a fresh `--work`, or take the base from the tier's own commit (release-builds.md 8.5).
The report: `<work>/tier-report.md`, its first line the gate (`GATE PASS ...` or `GATE FAIL ... at <stage> ...;
first failing checkpoint: ...`); for a take that stopped before its last stage:
`python -I tools/release/tiers/stages/tierreport.py <work>`. D162 answer of a tier take:
`python -I tools/release/take_release.py <tag> --art-check --work <tier work>` (reads the tier's hi_journey).
Needs a base take whose build and pack are intact; for the journeys one clean test instance of build 26577625 in
the mods form (`C5_RELEASE_HI_INSTANCE`) and `C5_HARNESS_BIN` in a fresh checkout · 50-60 min when only proxy,
shell, tools or Lua changed on an accepted base, 90-105 min on a first take of new code (busy workstation) · exit 0
tier reached · `[C]`, options `[L]` help 2026-11-21 · [validation-tiers.md](validation-tiers.md) 15-17,
[docs/RELEASE-TIERS.md](../../docs/RELEASE-TIERS.md).
The first beta's gate (D232, one time; 0630, 2026-11-21) `[C]`, from ONE clean checkout of main:
```
for s in survey branches testdata lock build narrowing census model purity pack; do python -I tools/release/take_release.py <tag> --tier validated --carry pins --for-art --descriptor <d> --fork <clone> --work <cand>/run --scratch <cand>/scratch --who <t> --only $s || break; done
python -I tools/release/tiers/store.py import <cand>/run --results C:/c5-64bit-work/<t>/results
python -I tools/release/tiers/take_tier.py <tag> --tier hotfix --base-take <cand>/run --base-unaccepted --require-adoption --results C:/c5-64bit-work/<t>/results --descriptor <d> --fork <clone> --carry pins --for-art --jobs 4 --work <cand>/tier --scratch <cand>/tier-scratch --who <t>
```
In the same shell set `C5_TIER_EXE_BUILD=26577625 C5_TIER_BASE_EXE_BUILD=26577625` and `C5_HARNESS_BIN` (the main
checkout's `tools/harness/native/bin` (created by the command)): a base taken only to pack ran no live check, so its EXE build is the
operator's statement; without it the tier STOPs at `tierraise` in its first minute ("exe_build cannot be read on
the base take", exit 10; the MC, 2026-11-22 05:52) `[L]`. Two more traps of the same night `[L]`: the tier's
build folder was adopted without `gen/` and `gen-exebuild/` (`offline` failed rt 107/111): fixed by 0664 on a1e280631,
whole adoption now brings both and a base without them stops at `build` `[C]` (tests; its first live use is the next
tier take); while a tier runs, keep the base take's own source tree intact (census, model, purity and hutest read
`x64_src` from it); and `C5_RELEASE_HI_INSTANCE` only NAMES the instance: the
`hi_journey` stage claims it itself (owner `C5_POOL_OWNER`), so do not hold that instance's claim yourself, or the
stage retries "claimed by MC" every 120 s until its wait runs out (70 min lost, the MC, 2026-11-22 06:25-07:36;
release your own claim with `pool.py release <name> --owner <you>` and the next retry takes it).
Two more for a hotfix over an earlier take (the second beta candidate, 2026-11-22 12:22, `[L]`): do NOT export
`C5_RELEASE_INSTANCE` in the tier's shell: `test_tier_hi_journey.py` (in the `suites` stage) does not clear it and 29
tests fail while that instance runs a game ("EXE build unknown"); the tier needs only `C5_RELEASE_HI_INSTANCE`. And the
`suites` stage's export gate is `tools/export/check.py --rev <candidate> --since <base take's commit>`, counted per
file: one new `C:/Users/<name>` path or user name anywhere since the base (MC-STATE included) fails it; run that
command on the candidate commit before starting the tier.
then the usual plan resumes in `<cand>/run` (the first command without `--only`). The early installer of the
standard variant: `python -I tools/installer/build_installer.py --work <cand>/tier --out <deliverables>/early-std
--release-name <name>-std-only` (its D162 check passes only after the gate passed); before the hand-over the two
packs must hold the same files: the two `manifest.json` never hash equal, because each names its own work folder
in the x86 DLL's `origin` field (the MC, 2026-11-22 08:17 `[L]`); compare the files instead and the manifests without
that field: `diff <(cd <cand>/run/pack/vp64pack && sha256sum * | grep -v manifest) <(cd <cand>/tier/pack/vp64pack &&
sha256sum * | grep -v manifest)` and `diff <(grep -v origin <cand>/run/pack/vp64pack/manifest.json) <(grep -v origin
<cand>/tier/pack/vp64pack/manifest.json)`, both empty. The first beta's gate (run 3, 2026-11-22 05:53:58-08:16:48)
ran `--from offline` 2 h 23 min, of which 70 min was the held claim above: about 73 min of stages from `offline` on
(offline 2, suites 1, savetest 9, wholegames 19, hi_journey 40 with both routes; the stages before `offline` ran in
the earlier runs).
The results store: `python -I tools/release/tiers/store.py (import WORK | list) [--results DIR] [--dry-run]`
(`--dry-run` on import) `[L]` help. The suites that need no game, by area or diff:
`python -I tools/suites/run_suites.py (--all | --areas A,B | --diff BASE[..HEAD] | --suites S,T) [--tier hotfix] [--budget S] [--out DIR] [--list]`
(map `tools/suites/areas.json`, skips allowed only in `tools/suites/skip_allowlist.json`) `[L]` help 2026-11-21.
The export folder's tests by hand (ticket 0912, 2026-11-29): `python -I perf/quietlock/quietlock.py run --who <t> --what
"<t> export suites" -- python -I tools/suites/run_suites.py --suites export-tests,export-contributing --tier intermediate
--lanes 2 --out <dir>` (`tools/export/evidence/0912/measure.sh`); `export-contributing` is the one CONTRIBUTING 5.1 test
(an export of HEAD, then three pytest folders in it: commit first), the long one (1,426 s, and `export-tests` 1,059 s beside it, on a busy workstation, `[L]` 2026-11-29); `export-tests` is the rest
(`-k not ...`). A run of `pytest tools/export/tests` by hand still holds that test; leave it out with `-k "not
test_contributing_5_1_folders_pass_or_skip_with_a_reason"`.
Trap (5290, 2026-12-07, `[L]`): `export-tests` collects `tools/export/tests` and `tools/tests` in one pytest session, and
neither folder is a package, so two test modules with one basename stop the whole collection ("import file mismatch",
exit 2) and both SuiteSplit tests of `test_export_suites.py` fail; 5172 (4142a433b, 2026-12-03) added a
`test_check.py` to `tools/export/tests/` beside `tools/tests/export/test_check.py`, and 5290 renamed it to
`tools/export/tests/test_export_check.py` (the same rename as 5220's 163d3b267). Give a new test module a basename no other folder of the
suite uses; `python -I server/evidence/5290/collect_counts.py <out>` collects each folder alone and both together (after
5290: 246 + 49 = 295, exit 0; seconds). The whole run on 5290's branch, plain GAP, below normal, workstation: 627 s
(00:26-00:37); export-tests 292 passed, 2 failed and export-contributing 1 failed, all main's own at 032c2eb09 (the
same failures on `origin/main`: `test_export_deps` FAIL (4), and the export's `tools/release/tests` misses
`quietlock`/`take_tier`; `server/evidence/5290/suites/`).
In two halves at once (0937, 2026-12-18 11:17-11:29, `[L]`, workstation, plain GAP): `test_package.py` + `test_import_patch.py`
(96 tests, 713 s) beside the rest of `tools/export/tests` + `tools/tests` (216 tests, 123 s; `--ignore` the two files, the
same `-k`); they share no folder. Trap: leave `TMP` alone or put it outside `C:/c5-64bit-work`:
`test_terrainreplay_export_without_the_exporter` needs a temporary folder that is no work folder (exit 3 instead of 4).
Trap (MC-B from 0630 step 0, 2026-11-22, `[C]`): main's `take_tier.py` refuses a TIER take as the base of a hotfix
("its report stage is missing": `base_unaccepted()` looks only for the validated plan's `report` stage), so a third
candidate as a hotfix over `cand2/tier3` is refused; the second candidate's `--base-unaccepted` hid it. Fixed on the
0630 team branch only (28bef5de0: a take with `config.tier` is accepted by its `tierreport` + reached tier + the D162
yes); until 0630 M2 merges, cherry-pick 28bef5de0 into the take's worktree or base the hotfix on `cand1/run` again.

TRAP (0673, 2026-11-22): a hotfix tier over `C:/c5-64bit-work/cand1/run` taken on current main (177 commits later)
runs past the `suites` stage's 900 s budget (exebuild-tables alone 526 s; STOP exit 10, release-hotfix and safety-static
cut off, export-gate never started): run those suites by hand or resume with `--from savetest` after `offline`, and say
which did not run. The beta 4 take's form of it (0725, 2026-11-24, `[L]`; scripts `tools/release/evidence/0725/`): by hand
`python -I perf/quietlock/quietlock.py run --who <t> --what "<take>: suites by hand" -- python -I tools/suites/run_suites.py
--diff <base take's commit>..<candidate> --tier intermediate --lanes 3 --out <cand>/suites-by-hand` (26 min), then the tier
again with `--from savetest`; `exebuild-tables` is now NOT RUN without `--game-files`: run it by itself, `run_suites.py
--suites exebuild-tables --game-files --tier intermediate --out <dir>`. A hotfix whose diff over an already-taken cut
names only `server/` (0751, 2026-11-25, `[L]`, 19 min): only the hotfix selection, `run_suites.py --suites
exebuild-tables,release-hotfix,safety-static,proxy-gen,shell-tables --lanes 3 --rerun-failed 1 --tier intermediate
--game-files --out <dir>` through quietlock, with `C5_LUA51_DLL` = the take's `build/x64-*/deps/stubs/lua51_x64.dll`,
and `tools/export/check.py --rev <candidate> --since <base take's commit>` for the export gate (never `--range` beside
`--suites`: it then selects by diff); scripts `tools/release/evidence/0751/`. The `installer` suite's test installs run on a
hidden desktop since ticket 0728 (2026-11-25) and no longer take the foreground; before that fix (branches without
`tools/installer/tests/hidden_run.py`) leave it out on the workstation (`--suites` without it). A test installer for a developer from such a take (stages to `pack`, then
`build_installer.py --work <tier work> --out <new folder> --test-build --release-name <name with UNTESTED>`) and its
silent install on a developer's own game (`/P64OPT=` to keep the options, `/P64IGNORERUNNING=1` while test instances
run, test builds only): 0673's log of 2026-11-22 20:44 · `[L]`.
TRAP (5480, 2026-12-11, `[L]`): a hotfix of beta 8 (0.1b8h1, cut on 0.1b8's fa640f42e) stops its VP 5.5.1
`hi_journey` at once ("journeys.json: the index has no journey for VP 5.5.1"): 0.1b8 played its 5.5.1 game stages from
the tools checkout cut2d 5a3327e9f (fa640f42e + four tools commits). Run the 5.5.1 game stages (`hi_journey`,
`liveterrain`) from a detached worktree of the hotfix cut with 5a3327e9f merged (`server/evidence/5480/mktools551.sh`,
TOOLS551=1 in its env.sh); the builds stay the takes'. Then run `tierreport` again (take2.sh `FORCE_STAGES=tierreport`).
TRAP (5568, 2026-12-13, `[C]`): a VP 5.4.8 tier whose cut predates 5403 (every 5.4.8 cut to 0.1b8h2's 9253de7e4)
fails `liveterrain` on REL548-TINY_0008's first-contact popup (the old kit). Run that stage from
`bash tools/release/evidence/5568/mktools548.sh <take work> [main]` (a detached worktree `<W>/tools548` = the cut + main's
stage files; build its `tools/harness/native` first), then `tierreport` again. Check with `git merge-base --is-ancestor
1b3be455f <CUTREV548>`: true = the cut has the kit and needs none of this · release-builds.md 20 (5568).
Also: a take or tier whose stages have no timed step runs `--no-window` (MC #40200: the priority window bars every
other game and test on the workstation); after code parts join a cut that already has its base takes, the hotfix tier
runs without `--require-adoption` (it adopts the DLLs and rebuilds server, proxy and compositor).
A hotfix of a hotfix (5567, 0.1b8h2, 2026-12-13, `[L]`; scripts `server/evidence/5567/`, release-builds.md 25): cut the
5.5.1 line from the commit the last hotfix's 5.5.1 export tag names (it already carries the installer parts, so the
installer is built from the cut itself) and the 5.4.8 line from the last take cut (make the export source's lock copy
again on top, `mkexpcut.sh`); `chain1.sh` runs every take and tier in its own desk slot (`slot.sh`: read, START,
`--after-start`, the command with `DESK_ID` exported, END) and `take.sh` re-reads the desk with `--mine` at every stage
boundary, so an owner-plays HOLD stops a take at its next stage; `chain2.sh` the game SLOTs, the installers and the
live check. `test_scene_units.exe` started from such a script needs `C5R_GAME_DIR` as a Windows path (`cygpath -m`): an
MSYS `/c/Users/...` value with spaces is handed on unconverted and 72 of 193 cases fail at the units pre-check.
BEFORE ANY TAKE, the `-ia` instruments patch check (0825, 2026-11-29, `[L]`): `python -I tools/release/iapatch.py --fork
<clone of the DLL fork>` checks deps/i0.lock's commit with the patch the take will pick (`tools/release/ia/ia-<pin>.patch`
for a pin or a commit with its tree, else the by-base row) and every `ia-<pin>.patch` on its own pin; `--commit <i0
commit> [--patch <file>]` checks one commit (a series take's i0 branch, or the file you will pass as `--ia-patch`).
`git apply --check` on a git archive of the touched files, 1-2 s each; exit 0 all apply, 1 a patch does not apply (every
rejected hunk named, `file hunk #n @@ ... @@`), 2 usage. The take runs the same check itself in its preflight and at
the build stage's start, before any compile (STOP build CL 3). A new i0 pin: copy or resolve its patch into
`tools/release/ia/` (README there) · release-builds.md 12.
A candidate on a NEW VP release, taken on its own cut (beta 5 on 5.5, 0759, 2026-11-27, `[L]`; scripts
`tools/release/evidence/0759/`, validation-tiers.md 27): base takes `take_release.py Release-5.5 --base-commit
b0bce8c2f23c865cf5b0779986654366c88cef62 --tier validated --carry pins --for-owner --descriptor <d> --ia-patch
<the -ia patch resolved for the i0 pin> [--major-civs 43] --only <stage>` for survey..pack (`base.sh std|m43`), `store.py
import`, then `take_tier.py ... --tier hotfix --base-unaccepted --require-adoption` with the SAME `--ia-patch` (else
"build input ia_patch changed": STOP) (`tier.sh`). Traps: give `--ia-patch` from the first run (a changed one rebuilds
the x64 DLL from scratch); the descriptor's `game_dir` is copied by every take's `testdata`: keep it off a saturated F:
(a copy of the same folder on C:, proven equal with `tools/release/evidence/0759/treehash.py`); a hotfix tier over a take of the same
cut selects only the always-suites (run the hotfix selection by hand, `suites.sh hotfix`); the 43-civ journeys need
ticket 0834's stage and `C5_RELEASE_HI_STD_WORK=<the standard tier take>` (`hij43.sh`); the offline verify leg on a
43-civ take and after 0805 in the c5h host fail for harness reasons (tickets 0834, 0833). Start the descriptor from the
LAST candidate's descriptor (`shell_config` and `options`), never from `tools/release/releases/<tag>.json` alone (the thin
take), and never name a `game_dir` inside the take's own work. A hotfix over that take from ANOTHER commit (a late fix):
`BASE_SFX=<accepted tier> WT_OVERRIDE=<fix checkout> CUT_OVERRIDE=<fix commit> SOURCE_DATE_EPOCH=<the cut's commit time>
bash tier.sh std hotfix` (without the cut's epoch the relinked PGO DLL differs and the build stage FAILS "not the adopted
one"); never edit a running bash script. Upgrade over a same-version install and a leader-screen picture pair:
`tools/release/evidence/0759/leader.sh` (set the instance's CP DLL to the tag's VP DLL first; answer a leader screen
with REFUSE before the harness stop).
A HOTFIX of a released beta = its build commit plus chosen fixes' code parts (0853, 0.1b5h1, 2026-11-28, `[L]`; scripts
`tools/release/evidence/0853/`, release-builds.md 10): the cut `bash mkcut.sh` (a branch at the beta's build commit, one
commit per `git diff <from> <to> -- <code paths>`; a merge from `^1`) and `cmpblobs.sh` (each file against its fix
commit); the light stages one by one before the instance comes, `bash stages.sh "std:survey,...,pack" "m43:..."`; then
`C5_RELEASE_HI_INSTANCE=<I> bash tier.sh std --only hi_journey` (one take_tier per work folder: a second exits 2 on its
`driver.pid`), `bash hij43.sh` from the second checkout, the remaining std stages, `bash tier.sh std --only tierreport`;
a fresh export of the cut for D261 `bash export.sh` and its clean build `bash clean.sh`; `C1=<commit-1> C2=<commit-2>
bash installer.sh`; the upgrade, leader pair, Overlay Low game, report zip and the real finished page's layout
(`INST=<I> bash live.sh install-new <file>` passes `/P64FINISHTEST=<file>`) in `live.sh`; the laptop checks `lap.sh
zoom|fight|score`. About 2 h 30 min from the checkout to the installer and the live checks (11:45-14:11).
A HOTFIX WHOSE DLL PIN MOVED (0868, 0.1b5h2, 2026-11-28, `[L]`; scripts `tools/release/evidence/0868/`, release-builds.md
11): a hotfix tier STOPs at `tierraise` on a pin change (D221), so take the INTERMEDIATE tier over the last hotfix's
tier takes: `bash tier.sh std|m43 --only <stage>` (= `take_tier.py Release-5.5 --tier intermediate --base-take <last
hotfix's tier> --base-unaccepted ... --ia-patch <the same> --places headless=4,game=3,gpu=1`), the light stages one by one
(`stages.sh "std:survey,...,pack" "m43:..."`; each x64 DLL relinks release-pgo, about 8 min with the LTO link), the
suites barrier in a quiet window (`barrier.sh`: `--only suites` with `scenes.py bootstrap --base-take <base>` beside it,
about 30 min each), then the game stages (`game.sh std` = `--from offline`; `game.sh m43` = `--from wholegames`). Before
the cut: run `check.py --rev <cut> --since <base's commit>` (the preflight counts the whole repository); a pin commit no
local clone has: `mkfork.sh` (own hardlinked clone, the pin branch fetched, push disabled). TRAPS: on VP 5.5 leave
`C5_RELEASE_MODPACK_SAVE` unset (modpack.py's BY_VP default is right; a bare save name fails the stage); after ANY failed
stage the side-by-side driver starts nothing new but keeps the work folder until its running stages end (the laptop's
flash about 55 min), so a setting slip costs the whole remaining plan's start; then run the rest with `--only` one
stage at a time (`set.sh`). The instance stage on a 5.5 instance passes since ticket 0894 (2026-11-29; before it, arm.py exit 5
on the Tiny save's leader_screen and a refused idle window: see the instance stage block below). The installer from a
main checkout at or after a0d5018a8 with `--source-tag export/x64-<rev7> --source-dll-commit <pin>` (`installer.sh`).
A CANDIDATE TO THE OWNER AFTER THE 1 h HOTFIX SUITE ON MOVED PINS (beta 6, 0905, D349, 2026-11-30, `[L]`; scripts `tools/release/evidence/0905/`, release-builds.md 17): the intermediate light stages first (`light.sh` = `stages.sh` std and m43 side by side; the 43-civ intermediate plan has NO `census` stage, its hotfix plan has one), then a HOTFIX tier over that same work folder `hot.sh std|m43 --only <stage>` (= `take_tier.py <tag> --tier hotfix --base-take <own inter> --base-unaccepted --require-adoption ...`: whole adoption, the x64 release-pgo RELINKED and checked byte-equal, one more LTO link per variant), in `hotseq.sh` order (journeys before savetest), then `installer.sh` with `WS/WM` = the hotfix folders (`--source-tag export/x64-<rev7>` needs no local tag). Afterwards the intermediate game stages as ONE side-by-side driver `tier.sh std --from offline` (flash needs the folder's one driver), the laptop's Steam state read around it by a read-only job (`steamstate0905.py` through `tb.py --host laptop submit --wait --file <it>=steamstate0905.py`, then `tb.py --host laptop logs <job>`), a scenes STOP judged by `diffmask.py BASE.png CAND.png MASK.png SIDE.png` (no GPU) and the release owner's `<work>/scenes/accept.json`, then `--only scenes` again. Play the journeys on a C: instance: on an F: copy the stock route's database rebuild outlasted the 600 s front-end wait. About 2 h 20 min from the cut to the installer; the full intermediate tier after it about 6 h (sweep 3 h, flash 4 h with the laptop's frame fetches).
A HOTFIX OF A RELEASED BETA WHOSE FIX IS A DLL COMMIT (0.1b6h1, 5087, 2026-12-01, `[L]`; scripts `tools/release/evidence/5087/`, release-builds.md 18): the cut is a branch from the beta's cut with one commit per code part (`part.sh NAME MERGE PATHS...`), and the fix's pin move as its own commit when main has none (`mksrc.sh` plain copies by `git archive`; the locks by hand; `python -I -X utf8 proxy/gen/regen_model.py --src <copy> --lock deps/dll.lock --out <dir> --write` (`--out` is required); `derive_purity.py --src <copy> --dll <any x64 DLL> --out <dir> --commit <pin>`, a dropped row re-audited by hand and re-cited `[cited at <pin>]`, `AUDITED_AT`, `--make-baseline --fork <clone>`, `cmp_baselines.py`, `test_purity_drops.py`; `iapatch.py --fork <clone> --commit <i0 pin> --patch tools/release/ia/ia-<old pin>.patch`, then a copy under the new pin's name and its README row). A release-pgo build of the new pin with the OLD pin's locked profile (an MC override) is the descriptor key `"pgo_commit_override": {"commit": "<x64 pin, 40 hex>", "ruling": "<who, where>"}` in the take's descriptor copy (`mkdesc.py`): the build stage logs `PGO COMMIT OVERRIDE (...)` with the unmatched count and records it; any other retrain reason still stops. Then 0905's form above (intermediate light stages over the beta's intermediate takes, the hotfix tier over them), with `hot.sh` naming the granted journey instance. Give each `stages.sh` run its own log (a wait on "STAGES OK" in a shared log is released by the first run), and run stages that touch one take's `state.json` one at a time (an m43 journey that reads the std take's state failed with PermissionError while std's tier report wrote it). A F: work folder is slow on a loaded workstation (source copies and the game copy of testdata: 8-40 min); prefer C: when it has room. The WHOLE intermediate tier over the last hotfix tier's takes, same pins (5087 pass 4, 2026-12-02, `[L]`): `i4.sh` = `take_tier.py ... --tier intermediate --base-take <work>/{std,m43}/hot3 --base-unaccepted --places headless=4,game=3,gpu=1`, std as ONE driver over the plan, m43 by `--only` to pack then `--from wholegames` after std's pack (`run4.sh`); the base's scene set first (`boot4.sh` = `scenes.py bootstrap --base-take <hot3>`); after a failed suites barrier `i4.sh std --from narrowing` (`run4b.sh`); before flash read the laptop's free space (`python -I tools/testbed/tb.py --host laptop info`, `free_bytes`); the installer and its test twin (`inst4run.sh`: `NAME=<rel>-TEST-dev TESTBUILD=1 installer4.sh`) once both `take_release.py <tag> --owner-check --work <take>` say yes. GO to installers: 2 h 37 min.
A HOTFIX WHOSE DLL FIXES ARE FORK BRANCHES (0.1b6h2, 5148, 2026-12-02, `[L]`; scripts `tools/release/evidence/5148/`, release-builds.md 19):
pins = the last release's pins plus each fix branch's commits, picked in order in the take's own `--shared` clone (plain `git
cherry-pick <c>`, authors kept, no `-x`; `mkpins.sh`), pushed as NEW branches `x64-vp55-<release>` / `i0-vp55-<release>`; then
`lockedit.py` + `pinmove2.sh` (regen_model, derive_purity, re-baseline, the -ia patch copy, iapatch) and `mkdesc.py`
(`pgo_commit_override` on the new x64 pin). A headless smoke of new pins is a SAVE played on (`smoke20.sh`: `run_server.py --load`
HUGE_0350-B 350 -> 370, about 2.5 min); a spec new game never advances turn 0 on VP 5.5.
A HOTFIX ON THE BETA'S OWN PINS (0.1b7h1, 5264, 2026-12-06, `[L]`; scripts `tools/release/evidence/5264/`, release-builds.md 21):
the cut from the beta's cut, the merges listed by `fplist.sh`/`mfiles.sh`/`deps.sh` (code-carrying first-parent commits since the
cut, their code files, and which later main commits touch the same files), the parts by `parts.sh` (plain `git apply`, a 3-way only
without conflicts); a part that fails on CONTEXT lines of a change left out is placed with GNU `patch -p1 --fuzz=3` and checked
by `hunkcheck.py` (`git apply -C1` does not help when the differing line touches the added ones), a hunk inside a function the
cut lacks is left out with `git apply --reject` (keep the `.rej`), each only on the MC's word (`parts2.sh`). Then NO light stages:
the beta's descriptor file unchanged and its SOURCE_DATE_EPOCH, `hot.sh` = take_tier `--tier hotfix --base-take <beta's
{std,m43}/hot> --base-unaccepted` (a tier take has no `reached` entry, so without it take_tier refuses the base), one stage at a
time by `hotseq.sh` with LTO START/END posts around each build stage. A results store that is gone is rebuilt with
`store.py import <base take> --results <new dir> --repo <cut>` (`storeimp.sh`). The fixes' own build-needing tests by hand:
`fixtests.sh` (render, units, live terrain, models, shell filters, route S and combat hold, proxy session, helper, save mods,
ipc large return, hutest savewrite, installer suite). Live checks off the workstation (laptop tb1-55): `lap/lapdrv.sh` with
`lap/lay5264.py` (the TEST installer laid by hash with the variant's player DLL, removal checked by a tree listing) and
`live_session.py` jobs driven by `live.py`.
The intermediate tier (0630 M2, 2026-11-23, `[L]`; validation-tiers-m2.md 8.4i): `take_tier.py ... --tier intermediate` runs the
suites ALONE right after the build, as a barrier with a 60 min budget (20 min with B's and A's heavy starts held; 60+ min beside 9
heavy jobs): ask MC-B for a held barrier hour. release-hotfix (320 tests) and release-intermediate (165) replace release-tiers in
tier I; release-tiers itself is run at every merge that changes tools/release: `python -I tools/suites/run_suites.py --suites
release-hotfix,release-intermediate --lanes 3 --tier intermediate --out <dir>` (about 18 min on a busy workstation; the single
release-tiers suite took over 50 min there). Before a take, run the suites that hold any test added since the last take through the
take's runner: the same command with `--repo <runco>`. `run_suites.py --rerun-failed 1` (intermediate only) reruns a failed suite
once; flakes are listed in results.json `flakes`. A suite's interpreter is areas.json `python` (perf-ledger needs
`%USERPROFILE%/c5-ops/venvs/ledger/Scripts/python.exe`); the scenario suite needs `C5_LUA51_DLL=<a lua51_x64.dll>` (the tier's
suites stage sets it from the take's build).
After a STOP the side-by-side driver starts no new stage: stages that were waiting run only on a resume. To resume, run the same
take_tier command with the same `--work` from the same checkout: ok stages are skipped on unchanged inputs within seconds, and the
stopped stage runs again; a resumed stage counts once (MC #11436). Before a resume, copy the stopped stage's evidence out of
`<work>/<stage>/runs` (the resume writes over it). With `C5_RELEASE_INSTANCE` unset the instance stage takes the pool's choice and
can take the oldexe instance: name a second 4390913 instance there if one is granted. Measured: an intermediate take on the
workstation, every stage fresh, 3 h 8 min wall clock; the longest game stages sweep 83 min, scenes 74, wholegames 51, hi_journey
49, savetest 37. Traps: `pool.py list` took 3 min 7 s on the busy workstation before ticket 5412 (under 1 s since; on an older branch give it 300 s, or read
`%USERPROFILE%/c5-instances/_pool/claims/*.json`); appends from several processes to one file lose lines on Windows (test fakes
write one file per process).
The intermediate tier over a release's own take, with the suites by hand (0734, 2026-11-25, `[L]`; scripts
`tools/release/evidence/0734/`, validation-tiers.md 23): the tier's suites stage runs `run_suites.py --all`, which holds the
`installer` suite (a foreground "Setup" window on the workstation, 0728), so run the light stages with `--only` (survey to pack),
then in the barrier the suites by hand through `quietlock.py run`: `run_suites.py --suites <every needs-none suite of the tier but
installer and release-tiers, plus exebuild-tables> --lanes 3 --rerun-failed 1 --tier intermediate --game-files --budget 3600
--repo <take checkout> --out <dir>` with `C5_LUA51_DLL=<work>/build/x64-*/deps/stubs/lua51_x64.dll` (34 min with the bootstrap
below beside it), then `take_tier.py ... --from offline` (the tier's `suites` stays pending, so its report reads GATE FAIL at suites).
TRAP `[C]` run_suites.py at dc259f0b1: `--suites S,T --range A..B` selects by the DIFF A..B, not by `--suites` (`select()` tests
`a.diff`, which `--range` sets, before `a.suites`): only the always-suites ran (54 s). Give `--range` only with `--all`; run
export-gate apart (`--suites export-gate --range A..B` runs it, as the always-suite). A base take without a scenes stage (a hotfix
tier take) needs its scene set first: `python -I tools/release/tiers/stages/scenes.py bootstrap --base-take <base> --results
<store> --work <dir> --who <t>` (26 min; it may run beside the suites). Set `C5_DOCUMENTS=<own folder>` for offline's hutest
(MC-B 2026-11-25: hutest_host wrote D119 reports into the owner's real My Games before 0737). After any failed stage the
side-by-side driver starts nothing new (as after a STOP): resume the stages left with `--only <stage>` each, never `--from`
(it reruns every later stage).
The flash stage (ticket 0794, D269 step H; validation-tiers-m2.md 9): stage `flash` of the intermediate tier runs
capture_job.py stock and product jobs on the LAPTOP (ask MC-B on desk 0136 for tb1-55 first: the stage submits there; one
job at a time) and fails the tier on a 2-3 frame flash above max(stock's top on the same case, 6.0). Inside a take it needs
nothing but the laptop and, in a fresh checkout, `tools/capture/bin/dupcap.exe` (`cmd //c "tools\\capture\\build.cmd"`) (created by the command) and
`C5_HARNESS_BIN` (the main checkout's `tools/harness/native/bin`); one stage alone: `take_tier.py ... --tier intermediate
--only flash`. The same code outside a take, a TEST-ONLY proof on loose build files (writes only `--out`):
```
C5_HARNESS_BIN=<main checkout>/tools/harness/native/bin python -I tools/release/tiers/stages/flash.py run --test-only --tag Release-5.5 --who <t> --x64-bin <server build>/bin --proxy <server build>/proxy/bin/CvGameCore_Expansion2.dll --composite <shell build>/bin/shell_composite.dll --purity <purity.tsv> --out C:/c5-64bit-work/<t>/flash-<name>
```
Settings `C5_RELEASE_FLASH_*` (flash.py's docstring): `_SETS` (default `zoom0736,rest0790`; `ai0790` too), `_STOCK=<set>=<fetched
stock job>` (score recorded stock jobs instead of a stock arm), `_KEEP_ROOT` (kept frames; default `F:/c5-64bit-work/<who>/flash/<tag>`),
`_QUEUE_MIN` (45), `_PYTHON` (the scorer's interpreter: OpenCV is only in the user site, so never `-I`). Result:
`<out>/report.md` (fails with case and frames, t1/st "not gated", the seam plot and evidence) and `gate.json`; the entry
point also `result.json` (`test_only: true`) and exit 0 PASS / 1 FAIL / 2 missing input. The scorer alone on a fetched job:
`python -X utf8 tools/release/tiers/stages/flashscore.py <fetched job> --json <out.json> [--kmax 3] [--jobs 4]` (one line
per case: t1, t2, t3 with frames). The zoom case's setup Lua UN-REVEALS one block near the wrap seam in the test game (a game-
changing Lua: name it in the laptop grant; lead-0673 #20414, MC-B #20416). Times `[L]` 2026-11-28: a zoom pair 19-20 min, the
rest pair 34 min. Laptop power before a series (read only; 0846's hibernation on mains):
`python -I -X utf8 tools/testbed/tb.py --host laptop submit --name "<t> power check" --timeout 300 -- "%TESTBED_PYTHON%"
server/evidence/0794/power0794.py` (job log: `MAINS` and the critical action on AC). Tests: `PYTEST_DISABLE_PLUGIN_AUTOLOAD=1
python -I -m pytest -q tools/release/tests/test_tier_intermediate.py -k Flash` (the scorer tests start the plain interpreter
for OpenCV; `FlashScoreRecorded` runs where laptop job 20261127-164204-d5cb's frames are, `FLASH0794_D5CB`) · 0794, 2026-11-27.
The scorer's edge pass of the tooltip mask (ticket 5402, 2026-12-10; research/05-graphics-composition/flash-edge-tooltip-5402.md):
`flashscore.py ... --no-edge-tip` scores without it (comparisons only). Its tests (synthetic always; beta 8's kept frames where
`FLASH5402_B8` or `F:/c5-64bit-work/impl-5381c/flash/Release-5.5.1` holds them; about 4 min; `FLASH5402_STAGES=<folder>` tests
another flashscore.py, e.g. main's for the failing-first check): `PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -m pytest -q
server/evidence/5402/test_edgetip5402.py`. Where the edge pass fires over recorded jobs (the plain interpreter, OpenCV; about
10 min for 18,000 pictures with 4 processes; `--sheet DIR` writes the fired pictures' edge strips for reading by eye):
`python -X utf8 server/evidence/5402/edgecal5402.py <fetched job or case> [...] --tsv <out.tsv> [--sheet <dir>] [--jobs 4]`.
The drag start of recorded drag or fastdrag cases (t0 and, since 5402, the button from the mark's `t_first_move`, to the first
moved displayed frame; product jobs also the EXE camera from `out/shell_composite.lockstep.csv`; seconds a case):
`python -X utf8 server/evidence/5402/dragstart5402.py <fetched job or case> [...] --tsv <out.tsv> [--case-glob 'fastdrag*']`, then
`python -I -X utf8 server/evidence/5402/stats5402.py <tsv> [...] --metric move_ms|down_to_move|down_to_cam|cam_to_move
[--skip-first] [--jobs J1,J2]` (Welch 95 % per case kind, in ms and frames). Drag-only capture jobs on the laptop as the flash
stage runs them (beta 8's shipped payload as the product; inside MC-B's per-job grant; commit first, the job runs HEAD; build
`tools/capture/build.cmd` and `tools/harness/native/build.bat` first; about 15-25 min a job):
`ARM=stock|product GRANT=<entry> [REPEATS=5] [SHIP=<payload std folder>] bash server/evidence/5402/lap5402.sh submit`, then
`bash server/evidence/5402/lap5402.sh fetch <job> <F: folder>` (reduced frames, capture.json, the logs and the lockstep csv) · 5402.
The instance stage alone, outside a take (ticket 0894, 2026-11-29, `[L]` c5h-55-c PASS in 310 s; validation-tiers.md 28): a
work folder whose state.json holds a finished take's build, purity and pack entries (`tools/release/evidence/0894/mkstate.py`,
read only; copy the take's `inputs/player-x86` too, so the test pack needs no fork build), then, with MC-B's game-place grant:
```
INST=<granted 5.5 instance> bash tools/release/evidence/0894/instance_stage.sh     # DRY=1: no ticket, stops before any claim
```
= `take_tier.py Release-5.5 --tier intermediate --only instance --test-only --not-for-owner --results <own store> --fork
<any clone with the base commit> ...` with `C5_RELEASE_TICKET=<t> C5_RELEASE_ADDRESS=<your address> C5_RELEASE_INSTANCE=<I>`.
take_tier refuses a `--fork` folder that no longer exists (exit 2): a base take's fork may be gone. arm.py by hand (0894):
`python proxy/tools/live/arm.py <I> <name> --ev <dir> --load <save> [--idle 0 | --timing] [--checklist-skip leader_screen]`:
a refused (frame-capped) or failed idle window is exit 5 ("faults" in arm.json); `--idle 0` runs none; `--timing` launches
uncapped (C5_TIMING=1; off the workstation only, D106). Both instance stages pass `--idle 0` and, on VP 5.5, the Tiny arm
`--checklist-skip leader_screen` (stages/instance.py `arm_options()`). Tests: `python -I -X utf8 -m unittest discover -s
tools/release/tests -p "test_instance_arm_0894.py"` (11 tests, under a second) · 0894, 2026-11-29.
The live terrain check alone, outside a whole take (ticket 5228, 2026-12-05, `[C]` hermetic; live `[L]` by its proofs,
release-builds.md 20): over a finished take's work folder (build and pack ok), with MC-B's game-place grant and a START-REQUEST:
```
C5_RELEASE_HI_TICKET=<t> C5_RELEASE_HI_ADDRESS=<you> C5_RELEASE_LIVETERRAIN_INSTANCE=<clean 26577625 mods55 instance> \
  python -I tools/release/tiers/take_tier.py <tag> --tier hotfix --only liveterrain --base-take <its base> --work <the take's work> ...
# a negative proof: C5_RELEASE_LIVETERRAIN_SERVER_ENV=C5_RENDER_LIVE_TERRAIN=0 (never passes); farms off: C5_RELEASE_LIVETERRAIN_FARMS=0
```
The stage over a finished take WITHOUT writing into it (the 5228 proofs, `[L]` 2026-12-05, about 10 min per run on c5h-55-c;
the same environment as above plus `C5_POOL_OWNER`/`C5_JOB_OWNER`, `C5_HARNESS_BIN`, `C5_TIER_EXE_BUILD=26577625`; the
wrapper with the non-pool Civ V check: `tools/release/evidence/5228/arm.sh a|b|c` and `civcheck.py`):
```
python -I tools/release/evidence/5228/proof_5228.py seed --base <take work> --work F:/c5-64bit-work/<t>/proof [--server-exe <server.exe> --pack-copy F:/c5-64bit-work/<t>/pack]
python -I tools/release/evidence/5228/proof_5228.py run --work F:/c5-64bit-work/<t>/proof --descriptor <the take's descriptor .json> --who <t>
```
`seed` copies only state.json's build and pack entries (the take's paths kept, read only) and the player's DLL; with
`--server-exe` the pack is copied and that server.exe put in with its manifest SHA-256 (a server-only fix, as 5227's).
A server.exe of a take's own pins with one change: a detached worktree at the take's commit, the change applied, then
`C5_RELEASE=<descriptor> python -I perf/quietlock/quietlock.py run --who <t> --what "server build" -- python -I -X utf8
server/build_server.py --src <take>/src/x64-<pin> --deps <take>/build/x64-<pin>/deps --config release --offline --no-proxy
--out F:/c5-64bit-work/<t>/srv` (205 s; release-pgo deps are accepted by `--config release`; no LTO place).
The stage without any build, when the take's folder is gone but a TEST installer of it is kept (5403, 2026-12-10, `[L]`, 5-6 min
a save on c5h-551-a, the desk's GO first): `bash tools/release/evidence/5403/arm.sh std|m43 [suffix]`. `live_5403.py check` names
a missing input; its constants name the kept installer (beta 8's, both variants), the descriptor and the players' DLLs.
The same on VP 5.4.8 over 5567's 0.1b8h2 5.4.8 std hotfix take (read only; the installer is copied and checked first;
c5h-new-a, a SLOT on the desk): `bash tools/release/evidence/5568/arm.sh [suffix]` (5568, 2026-12-13).
Its in-game steps one by one on a running claimed instance (read the JSON; exit 4 = refused, nothing changed):
`python -I tools/release/tiers/stages/liveterrain_kit/probe.py -i <I> pick | zoom --ticks -4 --near X,Y | pixel --plots X,Y ... |
farms --plots X,Y ... | popups [--check] | apply --kind mountain|lake|hills|forest --plot X,Y | read --plots X,Y ... |
shot --out F.png` (popups closes every popup over the map, `--check` only names it, exit 6 = one is there, 5403; zoom: the
game's own camera steps by Lua; posted wheel does not zoom on the workstation's guarded copies, 5228 `[L]`). Tests (about 4-6 min, the driver
starts many fake-tool processes): `PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I perf/quietlock/quietlock.py run --who <t> --what
liveterrain-tests -- python -I -m pytest -q -p no:cacheprovider tools/release/tests/test_tier_liveterrain.py` · 5228, 2026-12-05.

### 1.13 I want the installer (test build, or the real one)
Test build (no D162 check; for test instances only):
```
python -I perf/quietlock/quietlock.py run --who <t> --what "installer test build" -- python -I tools/installer/build_installer.py --work <std take work> --work43 <m43 take work> --out C:/c5-64bit-work/<t>/installer-test --release-name <name> --test-build
```
The real installer: the same without `--test-build`, plus `--source-commit <the public x64 branch's commit>` (D261,
ticket 0767; `--source-repo` defaults to the setting `fork_url`); each work folder must pass `take_release.py <tag> --art-check`
(D162), else exit 4; the 43-civ waiver only on the MC's word (`--art-check-waiver m43 "D199: <reason>"`); never to
the owner or GitHub without the 0082 confirmation (D166). Dry check without compiling: `--stage-only`.
Live checks before the D162 journeys end (5148 re-take, 2026-12-03, MC-B's OK): build the `--test-build` from the
same takes as soon as both packs end, live-check it, then build the real one after both GATE PASSes and compare the
two `payload` folders file by file (`find . -type f -exec sha256sum {} \;`): only `std/` and `m43/VP64-NOTICE.txt`
may differ (the test build's "THIS IS A TEST BUILD" line); then a short re-check on the real one. Script:
`tools/release/evidence/5148/retake/` (installer2.sh with `SKIP_OWNER_CHECK=1 TESTBUILD=1`; cmpdeliv's compare is
the find line above) · 5148, 2026-12-03 · `[L]`.
Needs both takes' build and pack stages; ISCC 6.2.2 at `C:/Program Files (x86)/Inno Setup 6/ISCC.exe` (SHA-256
pinned); lua/zlib tarballs (`--deps`); a Community-Patch-DLL clone for VP's Lua fixes (`--vp-clone`; since 5113 it
must hold the open pull request #13750 at its pinned head: `git -C <clone> fetch upstream
+refs/pull/13750/head:refs/remotes/upstream/pr/13750`, else exit 4 "has no refs/remotes/upstream/pr/13750"; since 5116
also #13748 at its pinned head: `git -C <clone> fetch upstream +refs/pull/13748/head:refs/remotes/upstream/pr/13748`, same
refusal; since 5120 also #13755 and #13756: `git -C <clone> fetch upstream +refs/pull/13755/head:refs/remotes/upstream/pr/13755
+refs/pull/13756/head:refs/remotes/upstream/pr/13756`, same refusal; since 5124 also upstream master at or past `8cbddf877`
(the merged #13723 and #13706, and #13379 for the INTRODUCED_BY check): `git -C <clone> fetch upstream
+refs/heads/master:refs/remotes/upstream/master`, else exit 2 "lacks the commit"; since 5131 also #13759 (it brings #13750's merge
commit 96d5e4743 too; the #13750 ref is no longer checked): `git -C <clone> fetch upstream
+refs/pull/13759/head:refs/remotes/upstream/pr/13759`, and #13748 fetched ANEW (its pin moved to 21cb1c0), same refusal;
since 5149 also #13760 at its pinned head 7c07a9a27: `git -C <clone> fetch upstream
+refs/pull/13760/head:refs/remotes/upstream/pr/13760`, same refusal;
since 5287 also #13803 at its pinned head e1297faf3 and #13805 at its pinned head 5aa50b6f6: `git -C <clone> fetch upstream
+refs/pull/13803/head:refs/remotes/upstream/pr/13803 +refs/pull/13805/head:refs/remotes/upstream/pr/13805`, same refusal,
and upstream master at or past `e61b7008a` (the merged #13672 and #13735 of the same InfoTooltipInclude.lua chain);
since 5295 also #13809 at its pinned head 5b596238a: `git -C <clone> fetch upstream
+refs/pull/13809/head:refs/remotes/upstream/pr/13809`, same refusal (`server/evidence/5295/clone_5295.sh` adds it);
since 5381 also #13827 at its pinned head 7151a94eb (5.5.1's load menu fix): from inside the clone (a clone without an
`upstream` remote, as `C:/c5-64bit-work/5381/fork`) `git fetch -q https://github.com/VoxPopuliTeam/Vox-Populi.git
+refs/pull/13827/head:refs/remotes/upstream/pr/13827`, same refusal (`installer-notes.md` 27.1, 2026-12-09 [L]);
a clone of your own with those refs, leaving the shared clone's refs alone: `server/evidence/5131/clone_5131.sh` (5149's
`server/evidence/5149/clone_5149.sh` adds #13760 and upstream master; 5287's `server/evidence/5287/clone_5287.sh` adds
#13803 and #13805, from VoxPopuliTeam/Vox-Populi, and sets the fork identity on the clone); regenerate
or check the table with `python -I tools/installer/vp_lua_fixes.py --fork <clone> [--check]`, from a script file when
the clone's path names GitHub (the worktree guard), 2026-12-01 `[L]`; 5131's form: `bash server/evidence/5131/gen_5131.sh
[--check]`) · 26 s (over 2 min on the busy workstation, 2026-12-02 5131: run it in the background) ·
`--out` (new or empty): `VP64-Patch-<release>-for-VP<x.y.z>[-TEST].exe`, `SHA256SUMS.txt`, `build-record.json`,
`payload/`, `iscc.log` · 0626, 2026-11-21 (test build) · `[I]`, options `[L]` help ·
[installer-notes.md](installer-notes.md) 12-13, [tools/installer/README.md](../../tools/installer/README.md).
Installing it on a test instance: section 3.4.
A new Vox Populi release (ticket 0767, 5.5): add its DLL rows to the version table with
`python -I tools/installer/vp_releases.py --fork <Community-Patch-DLL clone>` (reads every tag's DLLs, about 5 GB of
`git show`; `--check` compares), then the version check and the update path from the last beta, hermetic, with VP's
real DLL and Lua bytes from the clone:
`python -I perf/quietlock/quietlock.py run --who <t> --what "installer tests" -- python -I -X utf8 tools/installer/tests/test_vp55.py -v`
(`C5_VP_CLONE` the clone; `C5_BETA4_INSTALLER=<released exe beside its payload/ folder>` runs a scratch copy of it for the first install,
`C5_REAL_HELPER=<vp64helper.exe>` ships the real helper in the fixture installers, `C5_KEEP_SCRATCH=1` keeps the
scratch) · version check 40 s, update path 4 min · 0767, 2026-11-25 `[L]` · [installer-notes.md](installer-notes.md) 17.
Since ticket 5493 the table has a sixth column, `modinfo` (the release's `(1)`/`(2)` `.modinfo` SHA-256s); the same
command writes it (~3 min on the workstation, 2026-12-11). Whether an installed Vox Populi has a release's data or
development data with a release's DLL (triage of a player's tree, read only):
`python -I tools/installer/vp_releases.py --installed "<...>\(1) Community Patch"` · under 1 s · exit 0 the release's
files, 1 not (or a DLL no release has), 2 not checked · 5493, 2026-12-11 `[L]` (tests) · [installer-notes.md](installer-notes.md)
4.3 step 5. Its tests: `python -I -X utf8 tools/installer/tests/test_vp_releases.py -v` (90 s; the real-tag cases need
`C5_VP_CLONE`) and, through the lock, `tools/installer/tests/test_vp_dev_data.py -v` (23 s).
Since one-off 9081 the build runs each variant's staged `VP64/server.exe` with the options verbs to make the options
page; a take whose server.exe predates 9081 is refused (exit 4). What a server.exe gives, by hand:
`<build_server out>/bin/server.exe --write-options <dir>/VP64Options.default.ini --write-options-schema <dir>/options-schema.tsv`
· 58 ms · exit 0 written, 1 a file not written, 2 usage · one-off 9081, 2026-11-21 `[L]` ·
[installer-notes.md](installer-notes.md) 16.
A range option's number box offered a value while the option is off (D392: AirAnimationMaxSeconds 0, box 3): the take's
descriptor gets `"option_offers": {"Extras": {"AirAnimationMaxSeconds": 3}}` beside `options` (i3 only); the pack stage
passes it (`pack.py --option-offers <json>`), the installer build checks it against the server's table (exit 4 outside
every "a to b" range). Tests: `bash tools/installer/evidence/5388/run_tests.sh <log folder> a b c` (each step through
quietlock run) · ticket 5388, 2026-12-08 · [installer-notes.md](installer-notes.md) 26.
A TEST installer of a work branch (to see an installer change with a real server.exe; standard variant only, no game
stage): run, from the branch's worktree, in the background, each stage in turn
`python -I tools/release/take_release.py Release-5.4.8 --tier validated --carry pins --descriptor <a copy of a take's descriptor> --fork <clone> --work <w>/run --scratch <w>/scratch --who <t> --gate-wait 5 --only <stage>`
for survey, branches, testdata, lock, build, narrowing, census, model, purity, pack, then
`build_installer.py --work <w>/run --out <new folder> --release-name <name> --test-build` (no `--work43`) · 31 min,
build 21 min with the LTO link · one-off 9081, 2026-11-22 00:44-01:16 `[L]` · [installer-notes.md](installer-notes.md) 16.10.
The same on VP 5.5 at main's lock when no standard take with build and pack survives (4986, 2026-12-07, `[L]`, desk LTO):
`bash server/evidence/0455/4986/take_4986v.sh fork|vpclone|prep|take|inst` from the branch's clean worktree (an own
`--shared` fork clone; the installer's `--vp-clone` with the pinned upstream refs fetched from a clone that holds them;
the last release's descriptor without its `pgo_commit_override`; `take_release.py Release-5.5 --base-commit b0bce8c2f
--tier validated --carry pins --ia-patch tools/release/ia/ia-<i0 pin>.patch --only <stage>` survey .. pack; then
`build_installer.py --test-build --vp-clone <clone>`) · 31 min in all, the build stage 24 min (release-pgo x64 DLL), the
installer 15 s · the take's build stage cannot reuse a shared `build_all` folder (it always builds its own deps).
Faster, when only the installer's own code changed: a TEST installer of the work branch from a release take that
already exists (read only; the branch's patch64.iss, the take's payload), from the branch's worktree:
`python -I perf/quietlock/quietlock.py run --who <t> --what "installer test build" -- python -I tools/installer/build_installer.py --work C:/c5-64bit-work/0905/std/hot --out <new folder> --release-name <name>-UNTESTED --test-build`
(beta 6's standard take; a later beta's `<cand>/hot` or `/inter` the same) · about 1 min · then silent runs on a granted
instance by `research/06-tooling-and-workflows/evidence/2600/run_installer.py <exe> --dir <MG> --gamedir <game> --action
install|remove --procroot <instance root>/<I> --log <f> [--extra /P64VPUIPAGETEST=<f> /P64FINISHTEST=<f>]` (one
`--extra` with all switches: a second `--extra` replaces the first), e.g. `tools/installer/tests/evidence/5096/live.sh` ·
5096, 2026-12-01 `[L]` · [installer-notes.md](installer-notes.md) 20.3.
A VP 5.4.8 MODS-form layout WITHOUT a game instance, for installer-only checks (no game is started): copy an
instance's `MODS` (about 251 MB) and `config.ini` into a scratch My Games, put VP 5.4.8's release DLL (`262aee88...`,
`<take>/inputs/player-x86/CvGameCore_Expansion2.dll`) in place of the instance's test DLL (refused, exit 7), and a game
folder of just `CivilizationV_DX11.exe` plus an empty `Assets\DLC\Expansion2`; then `run_installer.py` as above with
`--procroot <scratch root>`. Scripted with four cases (read-only, CR CR LF config.ini, a damaged side file, install and
removal by tree hash): `python -I tools/installer/evidence/5564/scratch_runs.py <installer.exe> <out folder>` (about
1 min) · 5564, 2026-12-13 `[L]` · [installer-notes.md](installer-notes.md) 32.
A TEST installer of a RELEASED beta with only the compositor rebuilt (a compositor fix for one reporter; no take, no
LTO link): `REL=<deliverables>/<beta> OUT=<empty folder> [TB=<work> FIX=<commit> WHO=<t> NAME=<name>] bash
shell/evidence/5234/testbuild.sh [FIRST [LAST]]` from a worktree root (REL and OUT have no default since 5234 v3; git archive of the beta's cut, the fixed
`unit_filter.cpp` from main, `shell/build.cmd` through quietlock, test work folders whose `state.json` is the take's with
only `x64_layout` pointed at a layout holding the new compositor and the take's `shell_composite.ini` (`mkwork.py`),
read-only owner-checks of the takes, `build_installer.py --test-build` from the cut's code, then a sha256 compare of every
payload file against the release: only `{std,m43}/shell_composite.dll`, `.sha256` and `VP64-NOTICE.txt` may differ).
Edit CUT, FIX, TAKE, REL, OUT, NAME at its top for another beta. MSYS `sha256sum` prints `*` before the name: strip it
before comparing names. · 3 min (compositor build 1.5 min) · 5234, 2026-12-05 `[L]` · record
`shell/evidence/5234/testbuild-record.txt`.
The same with a new SERVER too (a server-side fix for one reporter; 5234 v4): add `SERVER_PATCH=<git diff of render/ and
server/ only, e.g. git diff <fix commit>~1 <fix commit> -- render/include render/src server/src>` and, to keep an earlier
test build's compositor, `COMPOSITE=<its shell_composite.dll>` (no defaults). Step 1 applies the patch to the cut's copy
(`git apply --check` first; refused if it touches more than render/ and server/), step 2 builds `server/build_server.py
--src <take>/std/hot/src/x64-<pin> --deps <take>/std/hot/build/x64-<pin>/deps --config release --offline --no-proxy`
(read only; 700-1200 s on a loaded workstation), step 3 (`mkwork.py --server`) copies each pack with the new server.exe
and its SHA-256 in the copy's manifest `files`, step 6 also allows `VP64/server.exe` and `VP64/manifest.json`. REL may
be the previous test build's folder (its `payload/`). Step 1's `git archive` onto F: took 24 min on 2026-12-06 (F: at
96 %): put TB on C: when it has room · 5234 v4, 2026-12-06 `[L]` steps 1-3.
The VPUI warning's tests (VP's real `Highlights.xml` from the clone; `C5_VP_CLONE`):
`python -I perf/quietlock/quietlock.py run --who <t> --what "installer tests" -- python -I -X utf8 tools/installer/tests/test_vpui.py -v`
· 13 tests, 55-90 s · and the table against the clone `python -I tools/installer/vpui_check.py --check` · 5096,
2026-12-01 `[L]` · [installer-notes.md](installer-notes.md) 20.2.
The options page from a built server.exe (4940, 2026-11-22, `[L]`): `server.exe --write-options X.ini --write-options-schema X.tsv`,
then `tools/installer/options_schema.py`'s `build_page(<both files read as bytes, decoded UTF-8>, {}, 'i3')`. Trap: reading them
with `read_text` turns CRLF into LF and the page refuses them.
The hermetic installer suite (synthetic takes, every run silent on a hidden desktop), whole or one test by name:
`python -I perf/quietlock/quietlock.py run --who <t> --what "installer tests" -- python -I -X utf8 -m unittest discover -s tools/harness/tests -p test_installer.py [-k test_finished_page] -v`
(`-k` matches part of a test's name; the finished page's text after a `patch64.iss` change: `-k test_finished_page`,
one i3 fixture build and one silent install, 8 s) · scratch under `C:/c5-64bit-work/2600/w2602/` (removed at the end)
· 0861, 2026-11-28 `[L]` (the `-k` form) · [tools/installer/README.md](../../tools/installer/README.md).
Vox Populi Lua files the installer replaces (0638's upstream fixes and, since 0917, changes of the patch's own making in
`tools/installer/vp_own_fixes.py`): regenerate or check the table for every release in `RELEASES` (Release-5.4.8,
Release-5.5) with `python -I tools/installer/vp_lua_fixes.py --fork <Community-Patch-DLL clone> [--check]` (2 s; exit 1
differs, 4 a rule or an own fix's edit refused); the own fixes' Lua tests with
`python -X utf8 tools/installer/tests/test_vp_own_fixes.py -v` (plain python: lupa from the user site; 60 s; `C5_VP_CLONE`);
the install side `python -I perf/quietlock/quietlock.py run --who <t> --what "vpfix tests" -- python -I -X utf8 tools/installer/tests/test_vpfix.py -k VpOwnFix`
(17 s). A build without the own fixes: `build_installer.py ... --no-own-vp-fixes` (one build) or `SHIPPED = False` in
`vp_own_fixes.py` (every build) · 0917, 2026-11-29 `[L]` · [upstream-lua-fixes.md](../03-dll-engine-boundary/upstream-lua-fixes.md) 9.
A new own-fix row and every suite it can affect, in one go (5476, 2026-12-11, D411's three rows): from the worktree root,
`bash tools/installer/evidence/5476/suites_5476.sh [OUT]` (waits up to 30 min for a plain GAP place by desk_slots,
posts GAP START/END on 0136, then the table check and ten suites each through `quietlock run`; `C5_VP_CLONE` default
`C:/c5-64bit-work/5381/fork`; logs in `C:/c5-64bit-work/5476/suites/`). The D411 Lua tests alone (under a second):
`C5_VP_CLONE=<clone> python -X utf8 tools/installer/tests/test_vp_own_fixes_highlight.py -v`. The three fixed files in
their installed form, checked against the table, for a live lay: `python -I tools/installer/evidence/5476/stage5476.py
<clone> <out>`; the live check over 0.1b8 on c5h-551-a: `bash tools/installer/evidence/5476/d6.sh <phase> ...` (phases
in `live5476.sh`'s header; call the wrapper, not the driver through `cd`, or the worktree guard refuses) ·
[installer-notes.md](installer-notes.md) 28.5-28.6.
An upstream Lua pull request checked as an own fix (5496, 2026-12-11, `[L]`): the files at the tags and around the
merge, read only by the GitHub API, `bash tools/installer/evidence/5496/fetch_files.sh <empty dir>` (5 s; a worktree-
isolated agent cannot run `git` on another clone from Bash, so the API route), then `python -I -X utf8
tools/installer/evidence/5496/check_upstream.py <dir>` (the own fix's edits on upstream's base equal upstream's merge,
exit 1 otherwise). The unit-flags own fix's test needs no lupa and runs under `-I` with the suite:
`C5_VP_CLONE=<clone> python -I -X utf8 tools/installer/tests/test_vp_own_fixes_unitflags.py -v` (under a second). Whether
a DLL Lua method that reads stack index 0 finds its argument: `python -I tools/installer/evidence/5496/isnone_probe.py
<lua51_x64.dll of a built layout>` (a second). The suites in one go: `bash tools/installer/evidence/5496/suites_5496.sh
[OUT]` (5476's form plus the whole `pytest tools/installer/tests` under `-I` without the five lupa files) ·
[installer-notes.md](installer-notes.md) 30.
A MERGED upstream fix taken as generator rows (5535, 2026-12-12, `[L]`): blob ids of the files at the tags and around the
merge commits by the GitHub API, `bash tools/installer/evidence/5535/blob_ids.sh` (seconds; a release file equal to the
merge's parent = 0638's plain rule); put the merge commit into the keep clone, refs added only (`git -C` on the clone
worked for this fetch from a worktree-isolated agent on 2026-12-12): `git -C C:/c5-64bit-work/5381/fork fetch -q
https://github.com/VoxPopuliTeam/Vox-Populi.git +<merge sha>:refs/remotes/upstream/merged/<pr>`; add the commit to
`FIXES` (with `RELEASES_OF`, `PR_WORDS`, `PR_AUTHORS`), then `python -I tools/installer/vp_lua_fixes.py --fork
C:/c5-64bit-work/5381/fork` (35 s). The 5535 tests: `C5_VP_CLONE=<clone> python -I -X utf8
tools/installer/tests/test_vp_upstream_13840_13841.py -v` (the staged files, 3 s) and `C5_VP_CLONE=<clone> python -X utf8
tools/installer/tests/test_vp_upstream_13840_lupa.py -v` (lupa, a second). The installed hashes against test instances,
read only: `python -I tools/installer/evidence/5535/cmp_installed.py <clone> F:/c5-instances/c5h-551-b ...`. Failing first
on main's code, the suites and the GAP in one go: `bash tools/installer/evidence/5535/suites_5535.sh [OUT]` (6.1a's read,
START, `--after-start` recheck and `--mine` before each step; main's installer by `git archive` into OUT with the new
tests copied in, expected to fail; then the table check, the six lupa files with plain python and `pytest
tools/installer/tests` under `-I` without them) · [installer-notes.md](installer-notes.md) 31.
The options page of a BUILT installer, no window and no game (a release's offers, e.g. AirAnimationMaxSeconds's 3):
`python -I tools/release/evidence/5381/take/pagetest.py <installer.exe> <new scratch folder>` (about 10 s; the exe's
`/P64TEST=1 /P64PAGETEST` self-test on the installer tests' hidden desktop with empty scratch trees; the silent install
after it refuses on the empty game folder, exit 7, by design; prints the box and choice lines and `PAGETEST PASS`;
edit its two expectations for another option) · 5381, 2026-12-09 `[L]` · [release-builds.md](release-builds.md) 22.

### 1.13a I want to publish a release on the fork: the order, and the check before the draft goes public
The package first (5164, 2026-12-03): `package.py` on the public tip with `--dll-branch <the pin's branch>
--author-file C:/c5-64bit-work/keep/fork-author.txt` (the command under "The export commit on the public tip" below).
When the pin moved it makes the public line itself: each pin commit since the last export's pin again on the tip, with
its own author, author date and message (no cherry-pick line), the handle as committer and the tip's `64bit/`, then
the export commit; all of them go into `ops/export/public.tsv`, so `sync_check.py before` passes on that line. No hand
rebuild (0.1b6h2's line was rebuilt by hand, and `before` refused it on the commit ids). `summary.txt` lists each pin
commit with its author; check it. A merge commit in the pin, or a pin that does not grow from the last export's pin,
is exit 2: linearise the pin, or name the old pin with `--dll-since`. `--squash-dll` (one commit, authors lost) only
against D346 on the owner's word. Rehearsed on 0.1b6h2's data: the 11 pin commits and the export commit equal the
released line in tree, author, author date, committer and message ([upstream-export.md](upstream-export.md) 29) ·
`[C]` tests, rehearsal.
The order (MC only; D346; since the fork's org rulesets of 2026-12-10 the handle can push neither `master` nor a
release tag: ticket 5407, [release-builds.md](release-builds.md) 22.1 and 23): run `sync_check.py before` again after a
fetch of `master` and `x64`; push, from the fork clone to a remote NAME of `VoxPopuliTeam/VP64` (never a URL: the
pre-push identity hook needs the name, 22.1), the export commit to the release branch `x64-export-<rev7>`, to `x64`
and as the export tag in one push, then open the pull request into `master` (both lines are printed by `package.py`'s
`summary.txt`; the body is the package's `release-pr.md`, which ends with the coordinator's D388 line):
```
git -C <clone> push <remote> <E>:refs/heads/x64-export-<rev7> <E>:refs/heads/x64 <E>:refs/tags/export/x64-<rev7>
gh pr create --repo VoxPopuliTeam/VP64 --base master --head x64-export-<rev7> --title "Update the 64bit folder (export/x64-<rev7>)" --body-file <package>/release-pr.md
```
The owner merges it with a merge commit (the ruleset allows only that method); fetch `master` and run `sync_check.py
after` (6.9; it accepts `master` = the merge commit whose second parent is E, every path from one of its parents, and
`x64` = E). Make the release a DRAFT that names its tag and targets the merge commit (`gh release create <release>
--draft --target <merge commit> ...`: a draft creates no tag) whose body names the export tag; attach the installer,
`vp64-<pin9>.profdata` (D338; none for a release built without PGO) and a `SHA256SUMS.txt` with a line for every other
asset; then run, read-only:
```
python -I -X utf8 tools/release/publish_check.py <release> --installer <installer out>/VP64-Patch-<release>-for-VP<x.y.z>.exe --clone <fork clone> --package <the export package folder> [--branch <the record's source.branch; default master since 5114>] [--descriptor <Release-x.y.z.json>]
```
and the owner publishes (as the org admin: that creates the tag) only on exit 0 (the draft stays a draft on a FAIL).
`--package` gives the kept paths of `package.py --keep-tip-outside` (its `summary.txt`), each bound to the tip's entry
the package recorded (or `--keep-tip-outside <path>` without that binding); the descriptor's `pgo_commit_override` is
read at the tag (`64bit/tools/release/releases/<the record's VP tag>.json`) or from `--descriptor`; a release whose
`64bit/deps/dll.lock` at the tag says `release-config = release`, or has neither a release-config nor a profile line
(the VP 5.4.8 lock), passes `profile` without a profile asset. Each such pass prints a `NOTE <check>:` line, and the
result line counts them (`RESULT PASS: 9 checks (2 with notes)`). The fork's address is the setting `fork_url`
(`C5_FORK_URL`) or `--fork URL`; the build record is `build-record.json` beside the installer (`--record` otherwise);
`gh` reads the release (drafts too [I]); objects are fetched into the clone under `refs/publish-check/` only (a new
bare repository whose `objects/info/alternates` names the take's fork clones serves as `--clone` without touching
them, 5407). No network: `--offline --release-dir <dir with release.json (gh release view <release> --json
tagName,isDraft,body,assets) and the assets>`, the clone standing for the fork · 5 s online on 0.1b5h3, about 10 s on
0.1b8 · one `PASS`/`FAIL` line per check (record, installer-asset, tag-on-fork, pin-on-fork, tag-tree, tag-on-branch,
sums, profile, body), `NOTE` lines under passes by an exception and a `WARN notice-paths` line while no export carries
64bit/tools/installer/; exit 0 all pass, 1 a failure, 2 usage · tests: `PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -X
utf8 -m pytest -q tools/release/tests/test_publish_check.py` (60, about 6 min through quietlock) · 0992, 2026-11-30
`[L]`; 5407, 2026-12-10 `[C]` tests, `[L]` the 0.1b8 rerun · [release-builds.md](release-builds.md) 15, 23.
The 5.4.8 line beside it (0.1b8h1, 2026-12-11 `[L]`, [release-builds.md](release-builds.md) 24.1): `package.py
--public-tip <the 5.4.8 pin branch> --dll-branch <the same> --no-lockstep --last-export <the Release-5.4.8 commit
7307aefdf985>` (the last export must be an ancestor of the tip; the previous 5.4.8 export is a sibling), then ONE push
of `<E>:refs/heads/x64-export-<rev7> <E>:refs/tags/export/x64-<rev7>` (the pin branch is not moved; no pull request)
and publish_check with `--branch x64-export-<rev7>`. In a fork clone whose `origin` is not the fork, make local branches
`master` and `x64` at the fork's and pass `--public-tip master --lockstep x64`: package.py strips only `origin/`, and
a `refs/remotes/<name>/...` tip ends up in the push line and in release-pr.md. A hotfix whose take used a descriptor
outside the repository passes publish_check's `profile` only with `--descriptor <that file>`. Scripts:
`server/evidence/5480/release/package.sh`, `push.sh`.

### 1.14 I want this checkout's EXE build tables (after a catalogue change, or a new EXE build)
Run when a builder fails with "the EXE address header" (`emit_header` exit 2 naming `exe_tables`), e.g. after a merge
that added rows to `exebuild/symbols/`; not needed when the shared tables fit:
```
python -I tools/exebuild/gen_table.py --identity --old F:/c5-64bit-work/golden/civ5-steam-build4390913-ws/CivilizationV_DX11.exe
python -I tools/exebuild/gen_table.py --old F:/c5-64bit-work/golden/civ5-steam-build4390913-ws/CivilizationV_DX11.exe --new F:/c5-64bit-work/golden/civ5-steam-build26577625-ws/CivilizationV_DX11.exe --steam-build 26577625
```
1.3 s and 2.9 s · `<exe_tables>/<build>/table.json` (local only: never committed, pushed or quoted, D202); exit 0
complete, 4 incomplete (answer `review.tsv` in `<exe_tables>/<N>/hand-review.tsv`, run again), 1 a BAD pattern,
2 setting · 4960 (2026-11-19/20) · `[I]`, options `[L]` help · [exe-build-table.md](../02-exe-internals/exe-build-table.md) 6, 8.
The emitter by hand (tests only): `python -I tools/exebuild/emit_header.py --out <gen folder> [--tables DIR]`.
A new `code` row that is a look-alike of another function (same bytes, other operands, e.g. a second event manager's
register) is not carried by bytes (`review.tsv`, low confidence): find it in the new EXE by its shape with its operands
fixed (e.g. the channel index and the list offset), append `name<TAB>0xVA<TAB>reference` lines to
`<exe_tables>/<N>/hand-review.tsv`, run the second command again; a `C(name)` token of a caller's pattern confirms it ·
0655 (2026-11-21, `fg_a_register` and its three operands) · `[L]` · [farm-builder-guard.md](../02-exe-internals/farm-builder-guard.md) 13.4.

### 1.15 I want a build for Vox Populi 5.4.8 from main (the setting C5_VP_RELEASE, one-off 9087, D286)
Every builder and the release driver take the 5.4.8 pins when the shell has `C5_VP_RELEASE=5.4.8` (unset = main's 5.5
pins, the paths of before): `deps/vp-5.4.8/dll.lock` (x64-548-backport e11d5b9ef), `deps/vp-5.4.8/i0.lock`
(i0-548-backport 221353405), the proxy model `proxy/model-vp-5.4.8`. Check what is in force:
```
C5_VP_RELEASE=5.4.8 python -I tools/x64-dll/vp_release.py
```
(prints the release and the three paths; exit 2 for an unknown value, which also stops every builder at start). Then the
commands of 1.1-1.13 unchanged, e.g. `C5_VP_RELEASE=5.4.8 python -I -X utf8 server/build_server.py --src <a copy or git
checkout at e11d5b9ef> --deps <a 5.4.8 build_all> --config release --out <out>`, and the take: `C5_VP_RELEASE=5.4.8
python -I tools/release/take_release.py Release-5.4.8 --carry pins ...` (1.11, 1.12). No 5.4.8 deps folder anywhere
(2026-12-02, none under `C:/c5-64bit-work`): `git -C <fork clone> archive e11d5b9ef` into `C:/c5-64bit-work/<t>/src548`
(a script file: the worktree guard refuses `git -C` on the fork clone inline), then `C5_VP_RELEASE=5.4.8 python -I -X
utf8 server/build_server.py --src C:/c5-64bit-work/<t>/src548 --config release --out C:/c5-64bit-work/<t>/srv` without
`--deps`: build_all builds the DLL too (one LTO link place: ask MC-B first; lld-link 531 s, 13.4 GB peak), whole build
1,492 s, `srv/bin` ready for `lay.py prep --build` · impl-5123 2026-12-02 · `[L]`. A plain source copy at the pin:
`git -C <fork clone> archive e11d5b9ef` as 1.1 (the fingerprint in the lock checks it). The 5.4.8 model check:
`C5_VP_RELEASE=5.4.8 python -I proxy/gen/regen_model.py --src <5.4.8 copy> --out <dir>` (EQUAL wanted; 16 min on a loaded
machine). After a re-pin of the 5.4.8 lock: `derive_purity.py` `AUDITED_AT_BY_RELEASE['5.4.8']` = the pin, then
`C5_VP_RELEASE=5.4.8 python -I -X utf8 proxy/tools/derive_purity.py --make-baseline --fork <clone>` and
`gen_pure_list.py --check` (seconds). Tests: `tools/x64-dll/tests/test_vp_release.py` (18, seconds) and
`proxy/tests/test_purity_drops.py` with and without the setting · 9087, 2026-11-27 `[L]` ·
[release-builds.md](release-builds.md) 8, [vp548-backports.md](../03-dll-engine-boundary/vp548-backports.md).
New 5.4.8 DLL branches for a major beta (D355; beta 7's: `i0-548-beta7` / `x64-548-beta7`): a `--shared` fork clone of your
own (1.1; the `Release-*` tags come from `upstream`, the fork has none), then per branch `bash
tools/release/evidence/5097/scripts/pick.sh <new branch> <base: f33fc46a4 or 1b87dd185> <commit>...` (in-memory
`merge-tree` picks committed by `commit-tree`: original author and message, the handle as committer from
`C:/c5-64bit-work/keep/fork-author.txt`, no cherry-pick line, D329; a conflict is logged and skipped, seconds for 13
commits); a conflicted pick by hand in a scratch worktree (`conflict.sh`, resolve with the Edit tool, `commit_port.sh`);
checks `verify.sh` (patch ids i0 = x64, identities) and `cmplines.sh` (changed lines equal the source's); compile checks
as 1.8 (x64 fast `--unlocked --shorten`, 0.1b stubs) and 1.9 (i0 debug); `push.sh` (new branches only, by URL) ·
5097, 2026-12-01 `[L]` · [vp548-backports.md](../03-dll-engine-boundary/vp548-backports.md) 11.
**The 5.4.8 take beside the main (5.5.x) take passes `--no-window`** to every `take_release.py` / `take_tier.py` call of
the 5.4.8 scripts (5381, 2026-12-09 `[L]`, #37734-#37737): the scripts copied from 5097 opened priority windows (13:16 and
13:21, bound to the 5.4.8 take's driver pids) and the 5.5.1 tier's copies waited about 10 min behind them until the MC
had them ended (`quietlock.py window --who <worker> --end`). The main take keeps its window; the desk orders the 5.4.8
take's heavy steps by GO, and they wait for the main take's window to close.
Beta 8's form of the same (5381, 2026-12-08 `[L]`, minutes, all git): `tools/release/evidence/5381/vp548/scripts/`
`clone_548.sh` (own clone, `fork_identity.py set`, the fork's branches and upstream's tags), `base_548.sh` (which commits
the last beta's 5.4.8 installer was built from: the `-beta<N>c`-style lines, the export commit's parent), `list_548.sh`
(every commit between the two betas' 5.5 pins, `git cherry` against the 5.4.8 base), `dump_548.sh <commit>...` (diffs
plus a `merge-tree` pick test on both bases), `pick_548.sh <branch> <base> <commit>...` (committer from the clone's
handle config), `verify_548.sh` (patch ids i0 = x64 = source, or equal changed lines where 5.4.8 has other context),
`privacy_548.sh <base> <branch>`, then `fork_identity.py check <clone> <branch>...` (name the branches: the clone's
own checked-out branch is the owner's), `wt_548.sh` + `compile_548.sh x64|i0|both` (one desk GAP), `push_548.sh` (MC's
word) · [vp548-backports.md](../03-dll-engine-boundary/vp548-backports.md) 12.
**Run a #line check on EVERY pick, even when the base file has no `#line`** (MC #37242, 2026-12-08): a picked commit can
bring its own `#line N` with the number of the file it was made on. 5381's 9th 5.4.8 pick carried `#line 3080` from VP 5.5's
CvTeam.cpp where the 5.4.8 file needs 2983 (every later `__LINE__` 97 too high), found only at the 5.5 pin move. Check:
`git show <head>:<file> | grep -nE '^\s*#\s*line'` for every file the picks touch, and compare each number with the base's
line number of the line that follows (`scripts/h2_5381.sh` does it for CvTeam.cpp; `linecheck55.py` covers package files).
SMALLHEAP `#line` lines in a file an upstream pick shortens or lengthens, both block forms (`#if defined(VP64_SPEED_SMALLHEAP)`
reserve blocks and `#if !defined(...)` / `#else` signatures; 5397's `smallheap_line_check.py` knows only the second):
`python -I server/evidence/5495/line_check_5495.py <clone or worktree> <rev> <path in tree>` (exit 0 OK, 1 FAIL; seconds),
`--fix <worktree> <path>` sets the numbers in the work tree, CRLF kept; then a numbers-only commit (5495, 2026-12-11, `[L]`:
CvDealClasses.cpp OK at 623567bc1, FAIL on #13831's pick alone, OK after the fix; CvGlobals.cpp OK at the pin).
A one-fix pin move of a take's locked heads (5381 second run, 2026-12-08 `[L]`, scripts in `tools/release/evidence/5381/vp548/
scripts/`): `h2_5381.sh` (new branches = old heads + the fix, in-memory picks, #line and linecheck55), `priv_h2.sh`,
`fp_h2.sh` (describe and `src_fingerprint.py --git` / `--dir` for the lock), `compile_h2.sh [548|548only]` (one plain GAP:
x64 fast, m43 fast, i0 debug), `push_h2.sh` (new branches and plain fast-forwards, MC's word), `i0rel_h2.sh` (the i0 release
link in the link place and its `<pins_dir>/dlls/i0ship-<c8>` layout: `test_pin_defaults` needs the i0 `release` line to
name the commit), `model_h2.sh` (`regen_model --write` at the new x64 pin: `test_hi_coverage` checks the model's commit).
**The derive check is not the re-baseline** (5381, 2026-12-09 `[L]`, #37713/#37716): the h2 pin move above moved
`deps/dll.lock` to 22a12e2bc and ran only the `derive_purity` check (170 kept, 0 dropped); `AUDITED_AT` stayed at 077dc9808,
so `test_purity_drops::test_baseline_is_audited_at_the_lock_commit` failed at the cut until the take set `AUDITED_AT` =
the pin and ran `derive_purity.py --make-baseline --fork <clone>` (seconds; 170 entries, 0 unresolved, only moved lines).
A pin move always does steps (3)-(5) of "The purity re-audit after a pin move" above, for each release it moves.
The profile stays with `pgo_commit_override` in the release descriptor (release-builds.md 16). An i0 release output is
84 MB: build in the existing C: tree; a fresh F: checkout took 22 min on a busy F:.
An x64 pin batch with an upstream fix in a file that holds a speed package (5423, 2026-12-10 `[L]`, scripts in
`perf/evidence/0562/5423/`): put the upstream fix FIRST, under the new package (`pick13679_5423.sh`: `git commit -C <upstream>`
keeps author, date and message), then the packages' `#line` numbers in the files it touches (`renum_wt_5423.py <worktree>
<file>... [--check]`, which imports 5381's `renum_pin_5381.py`; one numbers-only commit), then `scan_drift_5423.py --old <pin>
--new <that commit> --define 'VP64_[A-Z0-9_]+\b' --files <files>` (0 #else drift wanted), then the package commits re-picked.
`git patch-id --stable` differs when a package block sits in a hunk's context: compare the changed lines instead
(`pidcmp_5423.sh <upstream> <pick>`). Cover the touched package with its own `_VERIFY` arm in the verify job (5423's `tvfy`).
The define-off control route's base is then the upstream part's head, not the old pin. D24 of an x64 pin: the testbeds sit
at or under run_d10's 8 GB free-commit floor (MC-B #38859); run it on the workstation on a desk GO
(`d24ws_5423.sh <GO>`, 5329's form).
A pin batch of finished take branches on both VP 5.5.1 pin lines and a 5.4.8 hotfix line (5562, 2026-12-13 `[L]`, scripts in
`perf/evidence/5562/`, run from the worktree root, seconds unless named): `clone_5562.sh` (own `--shared` clone, handle
identity, remote `vp64`, every take branch fetched by name), `inspect_5562.sh` (each branch's base pin and own commits:
it found that beta 9's pin lacked 0.1b8h1's DLL fixes, which sit ON 623567bc1 and were picked onto 22a12e2bc only for
the hotfix), `files_5562.sh` (files per take and which hold `#line`: no `#line` file shared by two takes means each take's
own `#line` commit stays valid), `branch_5562.sh make x64|i0|548` then `extra x64|i0` (`git cherry-pick --ff` of each
take's own commits in order: the first take and a one-take hotfix branch reuse the take commits themselves),
`verify_5562.sh` (per pick the patch id against its source; the head's tree against a `merge-tree --write-tree` chain of
the source heads; `perf/evidence/0986/line_check_0986.py` at pin and head per touched `#line` file; committer, no
cherry-pick line), `privacy_5562.sh` (then `fork_identity.py check ... --remote vp64`). TRAP: in a `set -o pipefail`
script `git show <rev>:<file> | grep -q` fails by SIGPIPE when the match is early: write the blob to a file first.
The new i0 pin's -ia patch: `python -I tools/release/iapatch.py --fork <clone> --commit <i0 head> --patch <old ia patch>
--scratch <dir>` (`--commit` takes hex only, not a branch name); two hunks failed on #13847's context and
`ia_resolve_5562.py` resolved them (5381's form), 1 of 1 apply. `srccopy_5562.sh <name> <rev>` (plain copies and
fingerprints), `purity_5562.sh derive|base` (170 kept, 0 dropped; then AUDITED_AT). TRAP: `build.py --unlocked` takes a
GIT checkout only; a plain copy of another commit fails "not the locked commit": the identity arms' fast builds use
detached worktrees (`wt_5562.sh`). TRAP: Git Bash `sed -i` on a CRLF file rewrote it with LF (`deps/i0.lock`): edit lock
files with the Edit tool. Builds while the owner plays (plain GAP, light): `bash perf/evidence/5562/bn_5562.sh
gap1_5562.sh [steps]` (below normal; the MC's rule while the owner plays is ONE light build at a time across both
accounts at `--jobs 4` (#42572): gap1 refuses its START unless `desk_slots --kind GAP --plain` reads 0 plain GAPs open;
x64 fast 96-113 s, i0 debug 41-51 s). TRAP: never edit a bash script while it runs (bash reads it as it goes; GAP
#42597 died of a syntax error mid-run). TRAP: a waiter that matches a desk marker (`RULE A END 5520`) must match it at
the START of the post: another worker's START text named that END. TRAP: `bn_5562.sh` (cmd `start /belownormal /wait`)
returns 0 whatever the script's exit: read the script's log for its result. TRAP: an identity compare of end bodies
from a fixed byte 64 fails when the two DLLs' describe strings differ in length (worktree build `Release-5.5-162-g...`
against a plain copy's `0.1b5h3-...`): skip the length-prefixed string (u32 at offset 20, text at 24), as
`ident_5562.sh cmp` now does; the LTO links `lto_5562.sh <GO>
instr|i0rel|i0rel548|x64rel548|rel`, identity `ident_5562.sh prep|run|cmp p5498 pbatch p548 [--go <GO>]`, D24
`d24_5562.sh <GO> 551|548`, training and lock `pgo5562.py inputs|submit train`, `merge`, `lock` (5423's pgo5423.py
and its unchanged testbed job `perf/evidence/0562/5423/tjob5423.py`).
A second pin batch of finished take branches onto the pins of the first (5595, 2026-12-14 `[L]`, scripts in
`perf/evidence/5595/`, run from the worktree root; upstream-dll-takes.md 33): `clone_5595.sh` (own `--shared` clone, handle
identity, remote `vp64`, the take branches by name, refuses when a branch to be made exists on VP64, fetches the PR head
an i0 take is made from), `branch_5595.sh take72i0|x64|i0|status` (a missing i0 take is cherry-picked from the upstream PR
commit itself, author kept, patch id printed against upstream's; `cherry-pick --ff` of each take's commits).
TRAP: two take branches that each carry a `#line` numbers-only commit for the same file conflict at the second one;
`branch_5595.sh` aborts that pick and remakes it with `line_check_0986.py --fix` + `commit -C <source>`; `verify_5595.sh`
then compares the head with a merge-tree chain of the PR commits only and requires `#line N` lines as the only
difference. `srccopy_5595.sh <name> <rev>`, `purity_5595.sh derive|base` (seconds). A new i0 pin needs its own
`tools/release/ia/ia-<pin9>.patch` (a copy when the old one applies: `iapatch.py --fork <clone> --commit <40 hex>`);
without it iapatch falls back to 0766's by-base patch and fails. Light builds before the desk places (the MC's word):
`bash perf/evidence/5595/bn_5595.sh fast_5595.sh [head p72 i0 i0t72 dbcov model pintests]` (x64 fast 130 s at `--jobs 4`).
Desk places: `bash perf/evidence/5595/bn_5595.sh place_5595.sh lto1|slot1|lto2|slot2` (lto1: pgo-instr 382 s + i0
release 278 s; slot1: identity `ident_5595.sh run head p72` 126 s + PGO training `train_5595.py` 106 s; then `pgo5595.py
lock` by hand, seconds; lto2: release-pgo 458 s; slot2: D24 tiny + standard 1290 s); identity prep and compare
`ident_5595.sh prep|cmp` outside the slot (seconds); `push_5595.sh <branch>...` (privacy check first, new branches only).
TRAP: `bn_*.sh` hands its arguments to `cmd.exe /c "start ... bash <script> $*"`, which loses the quoting of an argument
with spaces: a slot text in quotes arrived split and the steps were lost, so LTO START #43713 (2026-12-14 21:10) posted
START and END with no step run and the desk order moved past the place. Pass no spaced argument through `bn_*.sh`: name
the place in a small script (`place_5595.sh`), and let the slot script refuse to post without known steps.
A one-take pin batch whose upstream PR meets a VP64 fix of the same function (5599, 2026-12-15 `[L]`, scripts in
`server/evidence/5599/`, run from the worktree root; upstream-dll-takes.md 36): `clone_5599.sh` (own `--shared` clone,
handle identity, the four pins by name, refuses when a branch to be made exists on VP64, fetches `pull/<N>/head`),
`read_5599.sh` (each pin's copy of the PR's functions against the PR's base: it showed 5386's `updateTeamStatus` on all
four pins), `pick_5599.sh` (cherry-pick without -x; the expected conflict in the file VP64 already fixed is resolved to the
pin's text with `checkout --ours`, `cherry-pick --continue`, then `commit --amend -F` adds one message paragraph; patch id
compared with upstream's part for the files kept, `git diff <PR>^ <PR> -- <file> | git patch-id --stable`; the batch pin
branches are made AT the take heads). Light builds without a place: `bash server/evidence/5599/bn_5599.sh fast_5599.sh
[head x548 i0 i0548 dbcov model pintests]` (x64 fast 106 s, x64 5.4.8 fast 175 s at `--jobs 4`). `purity_5599.sh
derive|base`, `iapatch.py` as 5595. Identity `ident_5599.sh prep|run|cmp`: a change in `CvGame::InitPlayers` is reached
only by a NEW game (a load skips `init2`), so besides the HUGE_0350 load arm it plays the fixed-seed continents-standard
spec 0 -> 50 on both DLLs. Desk places `bn_5599.sh place_5599.sh lto1|slot1|lto2|slot2`; `slot_5599.sh` and
`placewait_5599.sh` read the MAIN checkout's `tools/queue/desk_slots.py` (`git rev-parse --git-common-dir`).
`privacy_5599.sh`, `push_5599.sh <branch>...`. TRAP: a log that prints a path under the user's home (the clone's origin,
a spec under Documents) carries the user name into the repository: print such paths relative or scrub the log before the
commit.
One upstream commit onto a take's unpushed pin heads and a pin move's heads (5214, 2026-12-04 `[L]`, about 15 min end to
end): a take's `x64-vp55-0.1b<N>` / `i0-vp55-0.1b<N>` live only in its own clone (`C:/c5-64bit-work/<take>/fork`), and
`git ls-remote` of the fork does not list them: fetch them from that folder (`server/evidence/5214/fetch.sh`), then
`pick.sh` (merge-tree + commit-tree onto each head, patch ids printed), `compile.sh x64|i0 [suffix]` through `quietlock.py
run` (x64 fast 151-184 s, i0 debug 1.5-3 min; 5.5 stubs `keep/pins-5.5-a98c277ed/deps-x64-release/stubs`), `push.sh`.
In a worktree-isolated agent, run every `git -C <clone>` from a script file: inline compound git commands are refused.
Several open upstream pull requests onto the CURRENT pins (5286, 2026-12-06 `[L]`, minutes): `server/evidence/5286/fetch.sh`
(own `--shared` clone of the owner's fork clone, fork branches from the fork URL, heads as `up/pr<n>`), `inspect.sh` (each PR
alone onto each pin and onto pending package branches by `merge-tree` with the PR's parent as base: which apply where, and
whether the pins carry the code a follow-up PR builds on), `pick.sh` (chained in-memory picks per line, patch ids against
upstream's), `compile.sh x64 i0` (x64 fast `--shorten`, i0 debug; stubs copied from the pin's release-pgo deps), `push.sh`.
A PR whose lines the pin already has merges to the pin's own tree: check that before picking (`inspect13804.sh`; a pick
would be an empty commit). TRAP: a `--shared` clone of the owner's fork clone gets that clone's checked-out branch as
its only local branch (2026-12-06: `boundary-benchmark`, an unpushed commit with the owner's private identity); push only
the new branches by name, never `--all`, and run `tools/fork/fork_identity.py set <clone>` first (COMMON 33). Release links, D24 and the probes: `build.sh x64|x86`, `d24.sh run|cmp`, `probe.sh` (runbook 3.11).
Only the DLL part of an upstream commit that also changes VP's XML (5372, 2026-12-08 `[L]`, seconds): `bash
server/evidence/5372/pick.sh` (the commit's `CvCity.cpp` hunk `git apply`'d to the pin's blob in a scratch folder,
`hash-object -w`, a temporary `GIT_INDEX_FILE` from `read-tree <pin>` + `update-index --cacheinfo`, `write-tree`,
`commit-tree` with `GIT_AUTHOR_NAME/EMAIL/DATE` of the upstream commit: no checkout; patch id printed against the hunk's),
then `push.sh` (refuses a branch that exists on the fork). Which half of such a PR needs the other: `inspect.sh` +
`missions.py` there (upstream-dll-takes.md 17). The installed form of a VP database XML file: `md5check.sh` (the blob
with LF turned into CRLF matches the `.modinfo` md5; count CR bytes in Python, Git Bash's `grep -c $'\r$'` miscounts).
Pushing take branches from a clone whose `origin` is the owner's local fork clone (5397, 2026-12-10 `[L]`, seconds): `bash
tools/release/evidence/5397/push_5397.sh check|push`. TRAP: without a remote NAME for `VoxPopuliTeam/VP64` and a fetch of the
pin branches from it, `fork_identity.py check` counts all history as new and refuses (308 old commits); the script adds the
remote `vp64` and fetches the pins first. The check's revisions go before `--remote`: `fork_identity.py check <clone>
<branch>... --remote vp64`. Does a block of `CvGlobals.cpp` start a thread or open a handle on Windows: `wincheck_5397.py`
there (the committed block in a console program, x64 and x86, with a positive control; through `quietlock.py run`, seconds).

---------------------------------------------------------------------------------------------------------------------
A 5.4.8 server layout without a 5.4.8 source copy (5176, 2026-12-04, `[L]`): `git archive` of the fork at the 5.4.8 pin into a
tar, then `tar --force-local -xf` (without it a C: path is read as a remote host), then `C5_VP_RELEASE=5.4.8
server/build_server.py --src <copy> --deps F:/c5-64bit-work/0908s2/deps548 --config release --offline` (245 s, no LTO link)
and shell + layout: `server/evidence/0042/5176/live5176_build.sh all` (6 min).

## 2. Tests

Rules: every pytest run with `PYTEST_DISABLE_PLUGIN_AUTOLOAD=1` (section 0); a suite over a minute through
`quietlock.py run` with `C5_JOB_OWNER` set; a missing build or reader FAILS a case, it does not skip, and a skip fails
the run (COMMON rule 9); one pytest per `perf/` tests folder (module names collide). Which folders no merge check runs,
their inputs and their results on main: [test-health-on-main.md](test-health-on-main.md).

### 2.1 I want the merge checks a MERGE-REQUEST names
```
PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -m pytest -q -p no:cacheprovider tools/harness/tests/test_safety_static.py
python -I tools/export/check.py --rev HEAD --since main --require-terms --no-env-terms
```
The safety test runs only under pytest: `python -I tools/harness/tests/test_safety_static.py` and `unittest discover`
run zero tests and exit 0 · 42 s, 55 passed; the export gate 45 s, PASS · `[L]` 2026-11-21 · the file's docstring,
[upstream-export.md](upstream-export.md). The other merge checks: all builders of a changed shared source (2.10),
scene-bundle rule A when server.exe draws something new by default (2.5), the test folder of every `tools/` area the
merge touches.

### 2.2 I want the shell stand-in suites (`shell/tests`, `shell/frame/tests`)
Build the inputs (each through `quietlock.py run`), set the variables, then run WITHOUT `-I` (`shell/tests/conftest.py`):
| Variable | Value | Built by |
|---|---|---|
| `C5_SHELL_BUILD` | the shell build folder | `shell/build.cmd` (1.5) |
| `C5_FRAME_BUILD` | the frame build folder | `cmd //c "shell\\frame\\build.cmd C:\\c5-64bit-work\\<t>\\frame-build"` (about 1 min) |
| `C5_WATER_READER` | `<dir>/bin/water_reader_test.exe` | `python -I server/tests/render/water/build_water_tests.py --out <dir>` |
| `C5_SHADOW_READER` | `<dir>/bin/shadow_reader_tool.exe` | `python -I server/tests/render/shadow/build_shadow_tests.py --out <dir>` |
| `C5_ICE_READER` | `<dir>/bin/ice_tap_test.exe` | `python -I server/tests/render/ice/build_ice_tests.py --out <dir>` |
| `C5_FOWMASK_PRODUCER` | `<dir>/bin/fowmask_producer.exe` | `python -I server/tests/render/fow/test_fow_build.py --out <dir>` (about 3.5 min) |
| `C5_OVERLAY_READER` | `<dir>/bin/test_reader_tool.exe` | `python -I server/tests/render/overlay/test_reader_build.py --out <dir>` |
| `C5_RENDER_TEST_BUILD` | `<dir>/bin` | `python -I server/tests/render/build_render_tests.py --out <dir>` (about 5 min) |
```
PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -X utf8 -m pytest -q -p no:cacheprovider shell/tests shell/frame/tests
C5_SHELL_BUILD=<shell build> C5_FOWMASK_PRODUCER=<dir>/bin/fowmask_producer.exe PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -X utf8 -m pytest -q -p no:cacheprovider shell/tests/test_fow_models.py
```
All six readers about 12 min; the whole suite about 60 min alone · 0627 (2026-11-20 23:17 to 2026-11-21 00:15) ·
`[I]` · [test-health-on-main.md](test-health-on-main.md) 5-6. Some cases are load-sensitive (they pass alone; listed there).
`test_fow_models.py` alone (33 cases) took 450 s beside 7 other heavy jobs; `-k test_exe_box_is_not_counted_in_the_wait -s` (about 15 s) prints its `5251 facts:` line (the box written, the host's start after it, the box time counted); no longer load-sensitive since 5251 (2026-12-05, `[L]`; script `server/evidence/5251/run5251.sh`).
The exact-lockstep cases alone (ticket 0691; v3 stand-in, about 2.5 min; with the shell build of 1.5 and `C5_FRAME_BUILD`
set as above, through `quietlock.py run`): `python -X utf8 -m pytest -q -s -p no:cacheprovider shell/tests/test_lockstep.py
-k "exact_"` (`-s` prints test (d)'s hung-mark and SendMessage times; `C5_SHELL_TIMING_LOG=<file>` keeps them as JSON
lines). A stand-in server whose heartbeat stops during a stall: `lockstep_server.exe ... --stall-for S
--stall-heartbeat-stop` · 0691 (2026-11-23) · `[L]`.
The ring's CPU-sync fallback cases (ticket 0875, 2026-11-28, `[L]` account B): with `C5_FRAME_BUILD` (and for the
second line also `C5_SHELL_BUILD`) as above, each through `quietlock.py run --who <t>`: `python -X utf8 -m pytest -q -p
no:cacheprovider shell/frame/tests/test_ring.py` (37 cases, about 80 s; `-k "loud or unopenable or unknown_process"` the
fallback ones) and `... shell/tests/test_lockstep.py -k ring` (12 cases, about 66 s, `test_ring_refused_fence_is_loud_in_the_composite`
among them); with `C5_RENDER_TEST_BUILD` too, `... shell/tests/test_join_ring.py -k server_ring_to_composite_ring` (2 cases,
about 60 s). A refused fence by hand: `ring_producer.exe ... --test-refuse-fence 887A0004` (CreateFence answers that
HRESULT) or `--test-no-ctx4 80004002`; `ring_consumer.exe ... --test-no-ctx4 80004002` (the EXE's side). Trap: two
timing cases of test_ring.py (`wait_ends_at_its_deadline`, `killed_consumer_then_new_consumer`) go red under another
team's load on main's binaries too (ABAB 2026-11-28): rerun alone before blaming a change ·
[shared-texture-and-compositor.md](../05-graphics-composition/shared-texture-and-compositor.md) 18.
A removed device under CPU sync (K60, ticket 5235, 2026-12-05, account B): the same setup and `-k removed_device` (1 case,
`test_cpu_wait_on_a_removed_device_ends_at_once`); its TEST ONLY key `render_test_cpu_wait_lost_at=N` (at the first
device's N-th CPU-sync wait the device counts as removed, DXGI_ERROR_DEVICE_RESET, and its GPU never finishes, as DXVK's
after its 5 s timeout). The proxy's section-1 unit test alone (unit.cpp + proxy_rt_logic.cpp, its P2 checks of
server.exe's environment under Wine): `python -I perf/quietlock/quietlock.py run --who <t> --what "proxy unit" -- python -I
-X utf8 server/evidence/5235/run_unit_5235.py C:/c5-64bit-work/<t>/unit` (test_proxy_rt.py has no switch for section 1).
The K60 fallback's checks in one run (ticket 5270, 2026-12-07, account B): `python -I perf/quietlock/quietlock.py run --who
<t> --what "5270 tests" -- python -I -X utf8 server/evidence/5270/run_tests_5270.py --out C:/c5-64bit-work/<t>/t` (the
options tests x86 and x64 with MSVC cl, the proxy section-1 unit with clang-cl -m32, the same unit.exe again with
`C5_UNIT_VULKAN=1` for a live `ProxyLogic::ReadVulkanGpus` on this machine's own Vulkan, then unit.cpp under MSVC
`/fsanitize=address` x86 with a canary; `--only options|unit|live|asan` for one step; exit 0 when all passed;
`--only options --options-root <folder with another commit's options/include, options/src, docs/OPTIONS.md>` runs this
checkout's test_options.cpp against that code, for a failing-first run, 2026-12-08). The whole offline set of a proxy +
options change in one script (5270, 2026-12-08): `bash server/evidence/5270/gap_5270.sh <main's commit>` from the worktree
root (each step through testrun + quietlock run, logs `C:/c5-64bit-work/5270/log-<step>.txt`; failing first, the set above,
`options/test_asan.py`, the installer schema test, `build_proxy.py` on the pin source copy, `build_server.py --deps` the
shared pin folder, `test_proxy_rt.py`); copy it and change W, SRC and DEPS for another ticket.
A CPU-sync frame past the GPU wait (K55, ticket 5167, 2026-12-03, `[L]` account B): with `C5_SHELL_BUILD` and
`C5_RENDER_TEST_BUILD` as above, through `quietlock.py run --who <t>`: `python -X utf8 -m pytest -q -p no:cacheprovider
shell/tests/test_join_ring.py -k cpu_wait` (3 cases, about 70 s; the whole file 7 cases, 160 s). The TEST ONLY server.cfg
keys behind them: `render_test_cpu_wait_fail_at=N` (the sink's N-th CPU-sync wait reports its timeout at once) and
`render_test_cpu_wait_slow_at=N` + `render_test_cpu_wait_slow_ms=MS` (that wait's GPU counts as busy for MS ms, default
2500). The same keys live, with CPU sync forced on a VP 5.5 mods-form copy (claim and MC-B's GO; a fresh Tiny game, the
auto and auto/prev autosaves snapshotted by hash and put back): run a COPY of `server/evidence/5167/drv_5167.sh` from the
worktree root, `INST claim; snap; (vp64aside.sh out); lay <build_server out WITH the proxy> <shell build>/bin; extra
<file with the key>; new; watch 60 T; settle; stop; collect T; unextra; ...; unlay; (vp64aside.sh back); snaprestore;
release` (about 4 min a launch). Trap `[L]`: `pool.py claim --address` must be an address the queue knows (an
implementer's own name is refused: give the dispatcher's). Trap `[L]`: an all-builders script edited while a phase of it
runs went on at the old byte offset after the phase (`ebundle-programs: command not found`, then a syntax error; a STOP
file in its work folder kept any later step from starting): always run a copy ·
[shared-texture-and-compositor.md](../05-graphics-composition/shared-texture-and-compositor.md) 18.7.
The ring's MSAA resolve cases (tickets 0809, 5153; 12 cases, about 40 s): with `C5_FRAME_BUILD` as above, through
`quietlock.py run --who <t>`: `python -I -X utf8 -m pytest -q -p no:cacheprovider shell/frame/tests/test_ring.py -k
"msaa_world_resolved or msaa_colour_with_alpha_zero or msaa_capped"`. Fails-before against main's `ring_sink.cpp` without a
second worktree: `git archive -o <t>/old.tar HEAD shell/frame shell/common`, `tar -x` into `<t>/src-old`, put main's file
there (`git show origin/main:shell/frame/ring_sink.cpp > <t>/src-old/shell/frame/ring_sink.cpp`), build with that tree's
`shell\frame\build.cmd <t>\frame-old` (build.cmd compiles the sources next to itself) and run the NEW test file with
`C5_FRAME_BUILD=<t>/frame-old`. Script: `server/evidence/5153/allb5153.sh` phases `old` / `new` · 5153 (2026-12-02) · `[L]`
once its run is in `polar-ice.md` 14.1.
The fatal end of a hung server (ticket 0697): `-k fatal_end` (`test_exact_hung_server_fatal_end_writes_the_totals`):
`test_host.exe ... --fatal-sink` sets the composite's hung sink and ends as the proxy's `Fatal(3)` does
(`VPShell_FlushTotals("fatal", ...)`, then TerminateProcess 3); the composite's log ends with `pacing totals: why=fatal`.
The held-frame cases (ticket 0691, MC #11169; about 40 s): `-k "held_frames_are_not or unreported_hold or stuck_hold"`; a
stand-in server that holds a frame for M EXE presents with the hold reported: `lockstep_server.exe ... --hold-for-exe N,M
--hold-on <file>` (M < 0 never clears; `--hold-unreported` = a server before the report). Fails-before against an older
composite: build that commit's shell in a scratch worktree (`git worktree add --detach <dir> <commit>`, then 1.5 there with
its own `C5_SHELL_BUILD`), copy the NEW `lockstep_server.exe` into its `bin`, run the new test file with `C5_SHELL_BUILD`
= that folder; remove the worktree after · worker-0673n (2026-11-23) · `[L]`.
The held run across the strategic view (ticket 0880; about 2.5 min with the cases above, one of them 60 s):
`-k "held_frames_are_not or unreported_hold or stuck_hold or held_run or frames_without_updateviews"` (6 cases). The
stand-in's strategic view: `test_host.exe ... --fake-strategic-on <file>` (while the file exists: view mode 2 and no fake
UpdateViews; the host logs `fake EXE: strategic view ON` / `OFF`); a hold that ends when the test says:
`lockstep_server.exe ... --hold-for-exe 1,-1 --hold-on <go> --hold-until <file>`. A fails-before control of ONE source file
without a second worktree: `git checkout <old commit> -- <file>`, build 1.5 into its own `C5_SHELL_BUILD` folder, then
`git checkout HEAD -- <file>` (the fix committed first), and run the new cases with `C5_SHELL_BUILD` = that folder (the
stand-in programs in it are the new ones) · impl-0880 (2026-11-28) · `[L]`. Load-sensitive on a shared machine:
`test_leader_scene.py::test_multisampled_scene_target_every_frame_with_updateviews_is_unchanged` (exact share >= 95 %)
failed 1 of 5 runs on main's composite and on 0880's alike, with another owner's game running (2026-11-28 18:15).
ASan: build with `shell\build.cmd asan` into its own folder, then add
`ASAN_OPTIONS="log_path='C:/c5-64bit-work/<t>/asanlogs/asan':log_exe_name=1" C5_ASAN_LOG_DIR='C:\c5-64bit-work\<t>\asanlogs'`
(quote the `log_path`: the drive colon ends it otherwise) · `proxy/evidence/0535/suites_0535.sh` (2026-11-18) `[I]`.
The timing files' series under the quiet lock (`test_lockstep.py` + `test_verification_defects.py`, N runs, each its own
`quietlock.py run --take --minutes 15`, 10 min between runs, desk 0136 read before each take, at most 4 h): builds with
`sh shell/evidence/0729/build_0729.sh` (harness native, shell, frame into `C:/c5-64bit-work/0729/b`, about 3 min on
2026-11-25), then from the worktree root `sh shell/evidence/0729/series_0729.sh <out name> [--stop-on-fail] [--first K
--runs N --desk-since <epoch>]` (out `C:/c5-64bit-work/0729/<out name>`: `series.jsonl`, `attempts.jsonl`, `run<i>.log`,
`fail_run<i>/`; a file `STOP` there ends it before the next run; exit 7 = a HOLD or QUIET WINDOW post on desk 0136, read it
and restart with `--first`). About 10 min per run plus the gap. Since 2026-12-12 (0729 runs 4-10, account B) the same with
every tool step inside its own plain GAP on desk 0136 posted first: `sh shell/evidence/0729/dec12_0729.sh build` (desk step,
gen_table for both EXE builds with table.json back by hash, then build_0729.sh) and `sh shell/evidence/0729/dec12_0729.sh series
<first> <runs>` (one plain GAP and one `--take` per run; out `C:/c5-64bit-work/0729/dec12`); the desk step alone is
`python -I -X utf8 shell/evidence/0729/deskstep_0729.py start --what "<text>" | mine --start <id> | end --start <id> --what "<text>"`
(desk_slots from `origin/main`; a desk post needs `--to`, else `refused: 0136 is a desk`). For another ticket copy the two scripts and change the owner
· 0729 (2026-11-25) · `[L]`. Ticket 0756's form of the same, `test_lockstep.py` alone: `sh shell/evidence/0756/build_0756.sh`, which built in about 5 min on 2026-11-25 into `C:/c5-64bit-work/0756/b`. Then `sh shell/evidence/0756/series_0756.sh <out> --runs 20 --gap-min 0 --max-hours 4`. The A/B of the two hung cases, with the stand-in before 0756 (`C5_LOCKSTEP_NO_POWER_OPTOUT=1` = `lockstep_server.exe --no-power-optout`) against the new one, is `sh shell/evidence/0756/ab_0756.sh <out> <rounds>`, about 2 min a round. Summarize with `python -I shell/evidence/0756/summarize_0756.py <dir>...`, which prints each server.log's power line and its draw rate, parts and wait-timeout mean before and after the stall. A stand-in smoke needs no host: `lockstep_server.exe --section Local\X --name Local\Y --seconds 2 --log <file> [--no-power-optout]`. Its `1s:` line `wait timeouts N mean M` shows the timer: about 1.5 ms with the opt-out, about 15.6 ms without · 0756 (2026-11-25) · `[L]`. A kept build tree from another worktree fails at `render/build.py: FAILED: configure` (the CMake cache names the old source folder): remove `<b>/shell-build/render` and build again (0756, 2026-11-29). Without a hold (MC #23698, a functional series under load): `sh shell/evidence/0756/unheld_0756.sh <out> --runs 20 --max-hours 6`, each run a registered `quietlock.py run`, `series.jsonl` gives `disturbed` and `jobs_start` per run; the two hung cases alone, unheld: `sh shell/evidence/0756/smoke_0756.sh <out> new|both`, about 35 s an arm · 0756 (2026-11-30) · `[L]`.
The killed-server rule's unit cases alone (no build, under a second):
`PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -X utf8 -m pytest -q -p no:cacheprovider shell/tests/test_verification_defects.py -k killed_server_rule`.
Negative control of the cut tap's fault handling (0690, 2026-11-22, `[L]`): through quietlock,
`python -I shell/evidence/0690/old_control.py --shell-build <shell build> --out C:/c5-64bit-work/<t>/old-control` (~30 s; prints
NEGATIVE CONTROL OK).


**The direct maps' read cases alone (0878):**
`C5_SHELL_BUILD=<shell build> PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -X utf8 -m pytest -q -p no:cacheprovider shell/tests/test_unit_filter_tailread.py -k "direct"`
(14 cases: the offline `--directread` bench at 40 rounds, `model_direct_stream` x `model_map_cache` x map patterns, a bad
value; about 25 s) · 0878 (2026-11-28) · `[L]`.

**The overlay checks alone (0877 step 2; another hooker such as RTSS):**
`MSYS_NO_PATHCONV=1 C5_SHELL_BUILD='C:\c5-64bit-work\<t>\shell-build' PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I perf/quietlock/quietlock.py run --who <t> --what "shell overlay" -- python -X utf8 -m pytest -q -p no:cacheprovider shell/tests/test_overlay_hooks.py`
(5 cases, about 46 s; `--basetemp <dir>` keeps the runs' `composite.log` / `host.log`). The stand-in hooker:
`test_host.exe ... --fake-hooker <shell build>/bin/fakehook/RTSSHooks.dll [--fake-hooker-retake S] [--fake-hooker-restore S]`
(hooks dxgi's Present, Present1, ResizeBuffers before the composite loads; the retake reproduces fork #14's lost
Present). Trap: the workstation's NVIDIA `nvspcap.dll` is in every D3D process, so a scan is never "none" there ·
impl-0877 (2026-11-28) · `[L]`.
Since 0895 (2026-11-29, `[L]`): 11 cases, about 2 min (the same command). The stand-in hooker reads two variables of the
host's environment (`run.start_host(..., env={...})`): `FAKEHOOK_RETAKE_AFTER=1` takes Present back from inside the first
Present that reaches it after the composite hooked on top (RTSS's timing, 0877 (a2)); `FAKEHOOK_VTABLE=1` also replaces the
swap chain object's vtable pointer at the retake (the vtable route's lost lead). The composite's `vtable_hook=0` (ini) is
the pre-0895 inline-only path; `fault_test=omset` raises one 0xC0000096 in a deferred context's OMSetRenderTargets
handler. TRAP `[L]`: in a script that exports `MSYS_NO_PATHCONV=1`, write `cmd /c "shell\\build.cmd"` (with `//c` cmd opens
an interactive prompt and quietlock reports rc 0 without a build; the log's last line is a prompt, not `BUILD OK`).
TRAP `[L]` (0895, 2026-11-29 12:30): two `product_path.py` jobs with the same `--instance` (tb1-55) submitted back to back
both START on oldpc (each takes one of the two slots; nothing serialises them by instance): the second found the first's
game running and went to its `stop` step (`status-check`, `status-before-stop`); cancelled at once (`tb.py cancel`), the
first game played on. Submit the next arm on the same instance only after the previous job has ended (`tb.py wait`).
With REAL RTSS (oldpc only, D309; the owner's install, never started or set by an agent): a product layout from a
`mkship0878.sh` folder (`SHIP=<new> COMP=<shell_composite.dll> bash perf/evidence/0878/mkship0878.sh`, the h1 payload by
hash), then `tb.py --host oldpc submit --headed ... --env TESTBED_SAVES=E:/c5-testbed/base/saves55 --env C5_TIMING=1 --
"%TESTBED_PYTHON%" tools/testbed/jobs/product_path.py --instance tb1-55 --save VP55-HUGE_0350-B --turns 2 --issue <t>`
(about 6 min; the natives: `--file <main checkout>/tools/harness/native/bin=native`). TRAP `[L]`: WITHOUT
`C5_TIMING=1` the harness's frame cap sees RTSS's `E9` on Present, writes its vtable slot before the composite hooks, and
the composite refuses Present (`target ... is in focus_guard.dll ... NOT hooked`): a no-Present run a player never has.
RTSS read only over SSH (version, profiles, autostart): `ssh oldpc "powershell -NoProfile -Command -" < <script.ps1>`
(pipe a script; inline `$_` and `(x86)` break the quoting) · impl-0877s3 (2026-11-28) · `[L]` · hooks-overlays-and-ceg.md 7.
- Before a quiet timed job on oldpc (a grant that says "RTSS not running, nothing queued"), Git Bash, read-only:
  `ssh oldpc "tasklist /FI \"IMAGENAME eq RTSS.exe\""` (not running = `INFO: No tasks are running ...`) and
  `python -I tools/testbed/tb.py --host oldpc status` (no `running` or `waiting` line) · impl-5320 2026-12-06 · `[L]`
- A gate script that reads a queue thread through a path it builds itself: its `--dry-run` must print a positive read
  (an entry id) before it is armed; `None` for every condition is a failed read, not "not yet" (5320's P4-3 gate had
  `REPO` one directory short and waited 60 min on reads that could never succeed) · impl-5320 2026-12-06 · `[L]`
- 0898 log queue cases (stand-in, 3 cases, about 33 s), Git Bash: C5_SHELL_BUILD=<shell build> PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I perf/quietlock/quietlock.py run --who <t> --what "log queue" -- python -m pytest shell/tests/test_log_queue.py -q -p no:cacheprovider · impl-0898 2026-11-28 · [L]
- The composite log's test seam (TEST ONLY, environment of the EXE or test_host): VPSHELL_LOG_TEST_DELAY_MS=N (every physical write of shell_composite.log sleeps N ms with the log lock held, from the first `stats` line on); VPSHELL_LOG_TEST_SYNC=1 (no writer thread: every line written by its own thread, the composite before 0898) · [L]
- What a composite log says about its writer: python -I -X utf8 shell/frame/evidence/0898/check_0898.py <shell_composite.log> (end line, drops, slow writes, stats ft_max; exit 0 = end line with 0 dropped; the harness's stop is a terminate, so a stopped game has no end line) · [L]
- Product-path smoke of a branch's composite on VP 5.5 (mods55 copy): INST=<inst> W=<dir> B=<build_server --out> SH=<shell build> bash shell/frame/evidence/0898/smoke_0898.sh claim | begin | prep | run TAG | end (KEEP_CLAIM=1 for an end without the release); the save is a copy of C:/c5-64bit-work/keep/vp55-saves/HI-KIT-MEDIEVAL-LARGE-55-T200 · about 8 min a launch · [L]
- TRAP [L]: c5h-55-a's own C5H-VP8P-HUGE_0350 is not loadable on VP 5.5 (front end: CanLoadSavedGame = 4, "REFUSING to load"; the game sits at the main menu): use keep/vp55-saves.
- TRAP [L]: c5h-55-a carried a leftover VP64/reports/20261128-135620-diagnostic (+ .zip): lay.py prep refuses ("VP64 exists: not a clean start"); moved aside and back by SHA-256 list with MC-B's yes (#21811).

### 2.3 I want the server render suites (`server/tests/render/run_all.py`)
```
python -I server/tests/render/run_all.py --list
python -I server/tests/render/run_all.py --out C:/c5-64bit-work/<t>/ra --exe <pre-update copy>/CivilizationV_DX11.exe --game <pre-update copy> --who <t> [--only <suite>] [--only <suite>] ... [--no-build] [--asan]
```
`--only` takes ONE suite and is repeated: `--only render-host --only scenebundle-programs --only scenebundle-py`
(`--only a b c` exits 2 at once, "unrecognized arguments"; 4735, W47, 2026-11-21 `[L]`). 15 suites (`--list`): render-host, cut-tap, decal-tap, ice-reader, overlay-reader, shadow-reader, fow-scene,
overlay-scene, shadow-ice-scene, water-scene, forest-scene, scenebundle-programs, scenebundle-py, offline-equals-live,
unchanged-vs-main (`--main <dir>`). It gates every step itself. `--exe`/`--game` (or `C5R_EXE`, `C5R_GAME_DIR`) point
at a copy of EXE build 4390913, never the Steam install (D200; another build stops the run, exit 2) · 7 suites about
40 min (4915, 2026-11-21) · last line `run_all: OK: <n> suite(s) passed`, logs `<out>/logs/`, exit 1 on a failure
or a skip, 9 on a `<out>/STOP` file · `[L]` `--list` 2026-11-21 · Without `--only` it also runs
`offline-equals-live`, which fails on a claimed pool instance and reads the F: library outside a rule A slot: pass
`--only` for the suites you want, or set `C5_SCENE_ASSET_ROOT=C:/c5-64bit-work/scene-asset-root/mods548-vt` (0659,
2026-11-22 `[L]`) · `run_all.py` docstring,
[offline-scene-harness.md](offline-scene-harness.md).
**scenebundle-programs on a loaded machine (ticket 0800, 2026-11-26):** `sceneshot_test`'s timeout is 7200 s by default
(was 1,500 s; it ran past 3600 s beside nine heavy jobs four times on 2026-11-25/26). On a loaded workstation or under
`--asan` add `--sb-timeout-scale 2` (every scene-bundle program's limit times 2, sceneshot_test 14400 s; `--sb-timeout S`
sets the per-program default, 600 s, and keeps sceneshot_test's floor); run_all forwards them to
`build_scenebundle_tests.py --run-only` as `--timeout-scale` / `--timeout`. A program that runs out of time is NOT A RESULT:
the suite line reads `SUITE scenebundle-programs TIMEOUT ... 1 timed out (timed out, no verdict (NOT A RESULT):
sceneshot_test.exe after 7200 s; ...)`, never FAIL; the last line is `run_all: NO VERDICT: ...` and the exit 4 when
nothing else failed (a real failure still gives `FAILED` and exit 1, with the timeouts named after it). Then rerun the
named program alone, with a larger limit, through quietlock:
`python -I server/tests/render/scenebundle/build_scenebundle_tests.py --out <out>/sb --run-only [--asan] --only sceneshot_test --timeout-scale 2`
(the builder itself: `TIMEOUT <exe>: no verdict after <s> s` lines, a `SUMMARY <p> passed, <f> failed, <t> timed out`
line, exit 4 for timeouts only). Replaces the line of 0482/0751 "under ASan run it alone with `--timeout 3600`".
`[L]` server/tests/render/test_run_all.py (9 tests, in the render-host suite; 26 since 5271's window tests, 2026-12-06,
about 35 s alone) and one run below (0800).
Which EXE build a copy is (before pointing `--exe`/`C5R_EXE` at it; run_all refuses any but 4390913), from
`tools/harness`: `python -I -c "import sys; sys.path.insert(0,'.'); import exe_build as e; print(e.describe(e.exe_build(sys.argv[1])))" "<install folder>"`
· prints `... is build 4390913 (TimeDateStamp 0x546CD0A8, ...)` · 0674, 2026-11-22 `[L]`.
The fog scene's stand-in cases without run_all (one build, then any case by name; exit = failed cases, 99 without
C5R_EXE): `python -I perf/quietlock/quietlock.py run --who <t> --what "fow scene build" -- <python> -I <repo>/server/tests/render/fow/test_fow_build.py --out C:/c5-64bit-work/<t>/fowb --c5render <render/build.py --build-dir>`
(the render build dir holds `c5render.lib`; about 1 min), then
`C5R_EXE=<copy>/CivilizationV_DX11.exe C5R_GAME_DIR=<copy> C:/c5-64bit-work/<t>/fowb/bin/test_fow_scene.exe [case ...]`
(the 30 cases about 1 min, WARP) · 0674, 2026-11-22 `[L]`.
The forest scene's cases the same way (`server/tests/render/forest/`): `python -I perf/quietlock/quietlock.py run --who <t> --what
"forest scene tests build" -- python -I server/tests/render/forest/test_forest_build.py --out C:/c5-64bit-work/<t>/build/forest
--c5render <a render/build.py --build-dir of an unchanged render/>` (about 1.5 min), then `C5R_EXE=<copy>/CivilizationV_DX11.exe
C5R_GAME_DIR=<copy> C:/c5-64bit-work/<t>/build/forest/bin/test_forest_scene.exe [case ...]` (27 cases about 1 min, WARP; the
pytest wrapper `C5_FOREST_SCENE_BUILD=<out> ... python -I -m pytest -q -p no:cacheprovider server/tests/render/forest/test_forest_scene.py`
about 1 min). Trap: a helper named `WriteFile` in test_forest_scene.cpp hides the Win32 one (call `::WriteFile`) · 0961,
2026-11-30 `[L]`.
One suite by hand, render-host:
`C5_RENDER_TEST_BUILD=<dir>/bin C5R_EXE=<copy>/CivilizationV_DX11.exe C5R_GAME_DIR=<copy> PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -m pytest -q -p no:cacheprovider server/tests/render/test_render_host.py` (about 9 min).
The residency's rig tests alone (render_host_test.exe of build_render_tests.py; 0703, 2026-11-23, `[L]`, about 3.5 min):
`C5_RENDER_TEST_BUILD=<out>/bin C5R_EXE=<4390913 copy>/CivilizationV_DX11.exe PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -m pytest -q
-p no:cacheprovider -rfEs server/tests/render/test_bake_fit.py server/tests/render/test_bake_yield.py
server/tests/render/test_residency_source.py` (also in run_all's render-host suite since ccea7804d). Switch `C5_RENDER_BAKE_FIT`
(0 off = the default since the MC's ruling of 2026-11-23, 1 while the camera moves, 2 always), read by server.exe at start.
Trap: `python -I server/tests/render/test_bake_fit.py` alone fails `No module named 'renderfx'` (`-I` keeps the script's folder
off sys.path): run it through pytest as above or run_all.
The idle bakes after a load (ticket 0749; `server/src/render/srv_bake_idle.h`), without run_all (both are in run_all's
render-host suite, build `bi`):
```
python -I server/tests/render/bake_idle/build_bake_idle_tests.py --out F:/c5-64bit-work/<t>/bi [--asan]      # bake_idle_test.exe, header only, no D3D
C5_BAKE_IDLE_BUILD=F:/c5-64bit-work/<t>/bi/bin C5_RENDER_TEST_BUILD=<rt out>/bin C5R_EXE=<4390913 copy>/CivilizationV_DX11.exe PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -m pytest -q -p no:cacheprovider server/tests/render/bake_idle
```
About 20 s build, the unit test 1 s (`bake_idle_test: OK (164 checks)`), the rig cases about 1 min (12 with the unit
test) · 0749, 2026-11-26 `[L]`. The window is switched by server.cfg `render_idle_bake_after_load_ms` (0 off, default
60000) and `render_idle_bake_after_load_cap_ms`, else `C5_RENDER_IDLE_BAKE_AFTER_LOAD_MS` / `_CAP_MS` (TEST ONLY
`_MOVING_MS`, the moving hold, 300 ms; it was `_HOLD_MS` until 0822). A rig test that pans the camera within 60 s of its field and waits for idle bakes sets the key to 0
(`test_bake_fit`, `test_bake_yield` and `test_decal_wiring` do).
The rest hold (ticket 0822, pan-coherence.md 5.24): server.cfg `render_idle_bake_after_load_hold_ms` (0 = off, the default;
a whole number up to 3600000), else `C5_RENDER_IDLE_BAKE_AFTER_LOAD_HOLD_MS`: the idle bakes wait at rest too for that many ms
from the window's start. Since 0822 the unit test prints `bake_idle_test: OK (667 checks)`. The laptop series of 0822:
`SHIP=<bin/, proxy/, composite/> OUT=C:/c5-64bit-work/<t>/laptop [HOLD_MS=40000] [DRAGS=3] [ARMS=... N0=<n> after a STOP] bash server/evidence/0822/lap0822.sh`
(24 headed --quiet jobs of 4.6-5.0 min, about 2.4 h; a file STOP in OUT pauses it at the next job boundary), then
`OUT=... bash server/evidence/0822/an0822.sh` (plain python: OpenCV). When a drag starts against a load's window:
`python -I -X utf8 server/evidence/0822/when0822.py <fetch root>` (capture.json t0 on the server's QPC; never the
`cam_moving_frames` jump, which is the harness's set-up move 6 s earlier). The onset as time to steady motion:
`python -X utf8 server/evidence/0822/steady0822.py --arm A=<job>,<job> --arm B=... [--tsv OUT]` · 0822, 2026-11-27/28 `[L]`.
test_bake_fit's timing cases under injected load and the fit's decisions against the cameras (tickets 5579, 5608;
terrain-bake-residency.md 10.2): one case N times, each run its own pytest with 5579's plugin (`gil:<hold>:<every>` GIL
holds in the pytest process, `cpu:<n>` below-normal busy loops; `C5_5579_HZ` sets SteadyCameras' rate):
`C5_RENDER_TEST_BUILD=<rt>/bin python -I server/evidence/5579/run_5579.py --out <dir> --label <name> --runs 12 [--inject gil:15:25]
[--node server/tests/render/test_bake_fit.py::<case>]`, summary `--summary <dir>` (about 4.5 s a run `[L]`). The GAP driver
of 5608: `sh server/evidence/5608/gap_5608.sh <worktree at main> <out> [native build series accept]` (harness natives,
rt+bi of the tree, `series_5608.sh` = before/after x solo/gil15/cpu8 + the 40 Hz rate check + the 40/44 Hz measurement,
then the render-host suite's files twice at once; every step through `quietlock.py run`; about 8 min for the series, 18
for the suites, 2026-12-15 `[L]`). The replay of the fit's decisions from the measurement runs (each pass of 0.2 ms or
more logged by `C5_RENDER_TEST_KEYS=render_pass_long_ms=0.2`, at most 20 lines a second, against SteadyCameras'
`arrival_qpc`): `python -I server/evidence/5608/replay_5608.py <out>/series [--labels meas-plf40 meas-plf44] [--json F]`.

### 2.4 I want "offline equals live" (scene-bundle rule A)
```
export C5_SCENE_LIBRARY=C:/c5-64bit-work/scene-library/bundles
export C5_SCENE_ASSET_ROOT=C:/c5-64bit-work/scene-asset-root/mods548-vt
python -I server/tests/render/run_all.py --out C:/c5-64bit-work/<t>/rulea --exe <copy>/CivilizationV_DX11.exe --game <copy> --who <t> --only offline-equals-live
```
Rule A is FOUR suites, not this one alone: offline-equals-live, render-host, scenebundle-programs and scenebundle-py
(run_all without `--only`, or each by its own `--only`), run alone and only on MC-B's GO; a pass names all four counts
(5171, 2026-12-04: a split run was lost to reading this section as one suite).
**The run's own priority window (5271, 2026-12-06, `[C]` code and tests):** a rule A selection (no `--only`, or `--only`
naming only these four suites) opens, before its first build, `quietlock.py window --who <--who> --what "rule A run_all
<variant>" --minutes 120 --by <--who> --pid <run_all's pid>` (console line `run_all: priority window opened for rule A
...`) and ends it on every path (pass, failed suite, STOP, exception; a killed run_all's window closes with its pid), so
every other owner's heavy `quietlock.py run` and gated start (5254) waits until it ends; run_all's own steps pass.
`--window-minutes N` sets the planned end, `--no-window` opens none (a light or partial run); a window of the same
`--who` bound to another process is left alone (one line); a failure to open is one line and the run goes on. MC-B's GO
and the RULE A START/END posts on 0136 stay. Tests: `server/tests/render/test_run_all.py` (temporary lock folder).
A gap note for one recording that lands with a merge: a dated `KNOWN_GAPS` entry in
`server/tests/render/scenebundle/test_offline_equals_live.py` (form and rules in its comment: keyed on the exact bundle
folder, frames before the entry's first frame still checked, xfail with the note, and a FAIL asking for the removal once no
frame differs any more); scene.json notes live in the library outside git (5176, 2026-12-04, `[C]`).
Set `C5_SCENE_LIBRARY` to the checked C: copy (4.3): only then does run_all run `scenelib.py check` (the test's own
default is the F: master). `C5_SCENE_ASSET_ROOT` may be exported globally: run_all passes it only to this suite.
TRAP `[L]` (0899, 2026-11-29): `--no-build` with `--only offline-equals-live` into an `--out` whose earlier run built the
other suites gives no `C5_SCENESHOT_EXE` (sceneshot is built by this suite's own build step): 18 failed in 2 s, nothing
passed. Run it without `--no-build` (it rebuilds c5render in 10 s and sceneshot in 55 s; 18 passed in 854 s).
`C5_P1_TOLERANCE` (`PIXELS:DELTA`) overrides the accepted `1:1`. A rule A gate that also runs `--only scenebundle-programs`
on a loaded workstation adds `--sb-timeout-scale 2`; a `TIMEOUT` suite (exit 4, `run_all: NO VERDICT`) is no result for
that program, never a failure: rerun it alone as in 2.3 (ticket 0800). Every rule A run so far ran in MC-B's slot ·
about 15 min for 16 bundles (0625, 2026-11-20: 17 passed, 900 s); 637-796 s (0042, 2026-11-21) · `[I]` ·
A rule A failure: is it main's? Run the suite on main alone from a git archive on F: and compare the COMPARE lines:
`bash perf/evidence/5239/oelmain5239.sh [REF]` (offline-equals-live only, about 16 min with its builds; out
`F:/c5-64bit-work/<t>/ra-main`; edit `W` for another ticket); byte-identical lines on main and the branch clear the
branch (5239, 2026-12-05, `[L]`: OVERTAKE failed on both); to find WHICH merge broke one bundle, bisect it offline with `bash server/evidence/5262/arm5262.sh src|build|shot <commit>`
(a build 4-7 min, a replay about 1 min, no game, on C:; 5262, 2026-12-06 `[L]`: 53f7de42e, 5237) ·
[offline-scene-harness.md](offline-scene-harness.md) "Commands a worker uses" 3, 6, 7 and the 0625 section,
[docs/briefs/epic-0301-offline-scene-harness.md](../../docs/briefs/epic-0301-offline-scene-harness.md).
Rule A's arms of a renderer path switch: the TEST variables the player reads replace the bundle's key, the picture must be
byte-equal with each. Frame jobs (0711): `C5_SCENESHOT_FRAME_JOBS=0|1|..8`, `C5_SCENESHOT_FRAME_JOBS_JITTER=0|1`; record
ahead (0753): `C5_SCENESHOT_RECORD_AHEAD=0|1|auto` with `C5_SCENESHOT_FRAME_JOBS=1` (the arms off / on / on + jitter). Each
run's logs say `sceneshot: render_config: record ahead 1 (TEST: C5_SCENESHOT_RECORD_AHEAD)` and, at the end, `sceneshot:
record ahead: on, driver lists N: lists K, ...` (K > 0 proves the path ran). The three arms and the other render suites as
one block: `bash server/evidence/0753/block_0753.sh [raon raj smoke 3d raoff 3 5]` (phases in `allb_0753.sh`; outputs
under `C:/c5-64bit-work/0753/allb`, `C5_0753_ALLB` moves them; no phase starts after `STOP_AT`, default 19:00) · 0753,
2026-11-25 · `[L]` (timings in pan-coherence.md 5.20).
**Proving an arm took (5250, 2026-12-07 `[L]`):** offline-equals-live captures the player's output and prints it only on
a failure, so a passing arm leaves no `render_config` line in run_all's logs (`--basetemp` keeps only `sceneshot.json`,
which does not carry it); a grep of run_all's logs for it finds nothing. Prove it by running the player run_all built on one
bundle with the arm's environment, the test's own command line: `bash perf/evidence/5250/armproof5250.sh <bundle name>`
(four arms, about 45 s each on HUGE_0350, through `quietlock.py run`, inside the rule A slot; prints each arm's
`render_config` lines and its COMPARE lines). Help arms (5250): `C5_SCENESHOT_FRAME_JOBS_HELP=0|join|all|auto` with
`C5_SCENESHOT_FRAME_JOBS=2`.
The render-host suite under the D3D debug layer (0753, `[L]`): `C5_RENDER_TEST_KEYS="render_record_ahead=1;
render_test_record_ahead_always=1;render_test_d3d_debug=1" C5_RENDER_TEST_BUILD=<run_all out>/rt/bin python -I -m pytest -q
-p no:cacheprovider -rfEs --basetemp <dir> <the render-host suite's files, as run_all's SUITES lists them>`, then
`python -I -X utf8 server/evidence/0753/debug_scan_0753.py <dir>` (exit 0: the layer on and no corruption, error or
warning message; 1: messages, printed; 2: the layer was never on). `C5_RENDER_TEST_KEYS` (renderfx.py) adds any render keys
to every Rig config (a test's own keys win); the layer is `C:/Windows/System32/d3d11_3SDKLayers.dll` (present on the
workstation 2026-11-25).
The three lists' frame-id check (5553 phase B, 2026-12-13, `[C]`; pan-coherence.md 5.20.11): the TEST ONLY variable
`C5_RENDER_TEST_RECORD_AHEAD_FRAME_SKEW=N` stamps every recorded list N frames off, so each place finds a mismatch (LOUD
`record ahead: frame id mismatch`, `frame_mismatch=` counted, the stage drawn inline; exit 0xF1 with
`render_test_frame_jobs_jitter=1`); honoured only with `render_record_ahead=1` and `render_test_record_ahead_always=1`
(else one LOUD "ignored" line). Tests: `test_render_host.py -k "frame_id_mismatch or frame_skew_refused"`. One GAP for the
whole change (gen_table, a server compile check, the failing-first build of the seam commit, render-host plain and ASan,
both debug-layer arms, the tables back by hash): `bash server/evidence/0686/d3s0/gap5553b.sh` (phases `tables srv ff rh
asan dbg restore`; status lines in `C:/c5-64bit-work/0686/w12/gap.status`, a `STOP` file there ends it).
A server compile check at a pin whose deps are not kept (5553, lock `4035ac846`): `--src` from `git archive` of the
worktree that holds that lock (here 5562's `wt-x64-0.1b10-pins` at `4035ac846`; `build_server.py` says "matches
deps/dll.lock"), `--deps` a copy of a release-pgo `build_all` output; it proves the server compiles, not a build of record.
When no local clone holds the lock's commit (5554, 2026-12-14, `[L]`; 5562's worktree was gone): `git clone --shared
--no-checkout <the local Community-Patch-DLL clone> <W>/fork`, `git -C <W>/fork fetch https://github.com/VoxPopuliTeam/VP64.git
x64-0.1b10-pins` (the branch `deps/dll.lock` names), `git -C <W>/fork archive <lock commit> | tar --force-local -x -C
<W>/src-<lock8>`, then `python -I tools/x64-dll/src_fingerprint.py --dir <W>/src-<lock8>` must say "matches deps/dll.lock"
(about 2 min with the fetch).
The three lists as frame jobs (5554, design 3 step 1, 2026-12-14, `[C]`; pan-coherence.md 5.20.12): server key
`render_record_ahead_jobs=auto|0|1` (auto is off; on only with record ahead on, a frame-jobs worker and a device that is not
single-threaded; render.log `record ahead jobs: on|off (...): lists TME; device flags ...`), TEST key
`render_test_record_ahead_jobs_lists=1..7` (bit 1 T, 2 M, 4 E); any TEST key with the jobs on makes the owner checks fatal.
Rule A's arms: `C5_SCENESHOT_RECORD_AHEAD=1 C5_SCENESHOT_FRAME_JOBS=2` with `C5_SCENESHOT_RECORD_AHEAD_JOBS=0` (render
thread), `=1` (jobs), and `=1` plus `C5_SCENESHOT_FRAME_JOBS_JITTER=1`; sceneshot's end line `sceneshot: record ahead jobs:
on, lists 7: worker t m e; at a join ...` proves the path ran. TEST ONLY variables of the render-host tests (honoured with
`render_record_ahead=1` and `render_test_record_ahead_always=1`, else one LOUD "ignored" line):
`C5_RENDER_TEST_RECORD_AHEAD_JOBS_LOG=1` (numbered lines per recording, a line per join: the log-order test) and
`C5_RENDER_TEST_RECORD_AHEAD_JOBS_THROW=<t,m,e letters>` (those recordings throw). Tests: `test_render_host.py -k
record_ahead_jobs`. The GAP: `bash server/evidence/0686/d3s1/gap5554.sh` (phases `tables srv ff rh asan dbg restore`; the
debug layer in the jobs and jobs + jitter arms; status in `C:/c5-64bit-work/0686/w13/gap.status`); rule A: `bash
server/evidence/0686/d3s1/rulea5554.sh all|raon|jobs|jitter|show` (show: GARRISON, FOG_0008, HUGE_0350 at 0:0 in four arms,
owner violations counted).

- Proving a KNOWN_GAPS entry is a deliberate switch: build sceneshot with the switch off and on, `bash server/evidence/0042/5186/arm5186.sh src|build|shot NAME` (off flips a header default; about 4.5 min a build, 1 min a replay); OFF equal and ON differing proves the gap (5186, 2026-12-11, [L]).
- A bundle that differs from its first dumped frame takes a KNOWN_GAPS entry with `"all_frames": True`; the merged change that moved it is found by replaying the bundle with sceneshot built from git archives of main X^ and X (5461's HUGE_0350, 2026-12-11, `server/evidence/0042/5186/huge0350-W326.txt`; re-record ticket 5492).

### 2.5 I want the unit, effects, extras and feed tests
```
python -I perf/quietlock/quietlock.py run --who <t> --what "unit scene build" -- python -I server/tests/units/build_units_tests.py --out <dir> [--asan]
C5_UNITS_TEST_EXE=<dir>/bin/test_scene_units.exe C5R_GAME_DIR=<copy> C5R_EXE=<copy>/CivilizationV_DX11.exe PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -m pytest -q server/tests/units/test_units_runner.py
python -I perf/quietlock/quietlock.py run --who <t> --what "<name>" -- python -I server/tests/units/run_units_seed_test.py --out <dir> [--asan]
```
The pytest wrapper is `test_units_runner.py`. The same
`--out <dir> [--asan]` form runs `server/tests/units/run_units_fights_test.py`, `run_units_queue_test.py`,
`run_units_records_test.py`, `server/tests/effects/run_trigger_emitter_test.py`,
`server/tests/effects/run_effect_routes_test.py`, `server/tests/extras/run_extras_test.py`,
`server/tests/feed/run_feed_test.py`. The deferred-AI-diplomacy host test (0787, 2026-11-27, `[L]`, about 10 s, no game,
no DLL): `python -I perf/quietlock/quietlock.py run --who <t> --what "defer ai diplomacy host test" -- python -I
server/tests/defer_ai_diplomacy/run_defer_ai_diplomacy_test.py [--asan] --out <dir>` · 32/32 checks, clang-cl x64 and
(with `--asan`) MSVC x64 /fsanitize=address after a canary · exit 0 pass, 1 a check or the canary failed, 2 a build
failed · a twin of `server/tests/hidden_embark/run_hidden_embark_test.py` (27/27, same form) · run it after a change to
`server/src/srv_defer_ai_diplomacy.*` or `options/src/vp64_options.cpp` ·
[deferred-ai-deals-spec.md](../07-architecture-decisions/deferred-ai-deals-spec.md) section 8. Trigger scenes: 4.6.
The Modpack Maker's game-folder scope (0879, 2026-11-29, `[L]`, about 1 min, no game, no DLL): `python -I
perf/quietlock/quietlock.py run --who <t> --what "gamefolder test" -- python -I server/tests/gamefolder/run_gamefolder_test.py
--out <dir> --asan` · 108/108 checks (49 cases each, clang-cl x64 and MSVC ASan x64 after a canary) · run it after a change
to the block "0879 GAME FOLDER CALLS" of `server/src/remote/srv_remote_lua.cpp` (same form as 0864's
`server/tests/fileexist/run_fileexist_test.py`, whose helpers it imports) ·
[multiplayer-missing-dlc.md](../03-dll-engine-boundary/multiplayer-missing-dlc.md) section 8.
Unitfeed:
`python -I server/tools/unitfeed/build_unitfeed.py --out <dir>`, then
`UNITFEED_BIN=<dir>/bin C5_UNITS_DB=<db copy> C5R_GAME_DIR=<copy> C5R_EXE=<copy>/CivilizationV_DX11.exe UNITSCENE_EXE=<render build>/tools/unitscene/unitscene.exe UNITANIM_EXE=<render build>/tools/unitanim/unitanim.exe PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -m pytest -q server/tools/unitfeed/test_unitfeed.py --basetemp <dir>/pytest`
(also after any change to the scene bundle format). TRAP (5165, 2026-12-03 `[L]`): `<render build>` must be a whole
`render/build.py --build-dir <dir>` build; a `--target c5render` build has no `<render build>/tools/unitscene` or `<render build>/tools/unitanim`, and
`test_replay_one_command` and `test_compare_anim` fail on the missing path (2 failed, 23 passed). A/B/OFF of a change
to the units feed sources without a host key: `<bin>/unitfeed_fixture.exe <variant> <bundle dir> <db copy>` for each of
good, aiturn, aiturnforest, aiturnplains, special, nukelong, nuker1, cityshot, cityshotnoplot, then each build's
`<bin>/unitfeed.exe --bundle <bundle dir> --db <db copy> --install <copy> --out <out>` and `diff -rq` of the outs
(`server/evidence/0042/5165/allb5165.sh` phase r). Unit-extras seams:
`python -I server/tests/extras/units/build_units_extras_tests.py --out <dir> --c5render <render build dir>` (required),
then `<dir>/bin/test_units_extras.exe` · 72/72 plain and ASan, 19/19 trigger scenes, unitfeed 19, seams 13/13
(0042 W32, 2026-11-20) · `[I]` · [unit-combat-server.md](../05-graphics-composition/unit-combat-server.md) 13.6, 19.2.
The roads scenes test (4940, 2026-11-22, `[L]`, 10 tests about 14 min): `python -I perf/quietlock/quietlock.py run --who <t> --what
'roads scenes' -- python -I -m pytest server/tests/extras/test_roads_scenes.py -q -p no:cacheprovider -rA --basetemp <dir>` with
`C5_SCENESHOT_EXE=<sceneshot build>/bin/sceneshot.exe`, `C5_SCENE_LIBRARY=C:/c5-64bit-work/scene-library/bundles`, `C5_GAME_DIR`
and `C5R_EXE` = a pure_vp install, `C5_SCENE_MODS=<mods548-vt asset root>/Documents/My Games/Sid Meier's Civilization 5/MODS`.
The road compose's cost on the calling thread, offline (4934 W1, 2026-12-01, `[L]`, about 1 min a build, 30 s a run):
`python -I perf/quietlock/quietlock.py run --who <t> --what "composebench build" -- python -I server/evidence/0454/4934/build_bench.py
--out <dir> [--after]` (`--after`: a branch with `SceneRoads::composeReady`), the route bands of a bundle
`python -I render/evidence/0454/4933/plotsbin.py <bundle> <dir>/huge_plots.bin`, then
`bash server/evidence/0454/4934/run_bench.sh <dir>/composebench.exe <out> 3 30` (arms interleaved, the bands read from
`C:/c5-64bit-work/0454/w1/*_plots.bin`: edit `SCR` for yours) and `python -I server/evidence/0454/4934/bench_stats.py <out>`
(pooled n / median / p95 / sd per arm, and the composed set's hash equal across modes) · extras.md X3.9a. TRAP: a wait loop
on `RoadLayoutProducer::busy()` never ends while a result sits in its slot (only `refresh()` takes it): poll with
`refresh()` + `composeReady()` as the scene does (W1's first after-run hung 6 min).
An extra's live smoke on a VP 5.5 instance and its quiet E8 on oldpc (4934 W1, 2026-12-01, `[L]`):
`bash server/evidence/0454/4934/live_w1.sh src|build|dry|check|prep|arm|end [INST]` (Tiny REL55 copy 8 -> 18, about 7 min
claimed; `live_w1.py lines` gives the producer's pass rule), then `SHIP=<new> LAYOUT=<its build>/layout bash
server/evidence/0454/4934/mkship_e8w1.sh`, `SHIP=... OUT=<F: folder> GRANT=<GO id> [DRY=1] bash
server/evidence/0454/4934/series_e8w1.sh` (12 quiet headed jobs ABBA, about 6.5 min each on tb1-55, huge T350) and
`python -I -X utf8 server/evidence/0454/4934/an_e8w1.py <OUT>` · extras.md X3.9a. TRAPS: `lay.py prep` exits 2 "VP64
exists: not a clean start" when the instance's user folder holds an earlier run's `VP64/` (c5h-55-c had six failure
reports): move it aside and put it back after `end`; on a testbed copy the job's prep refuses the same and names the
cure, a granted `tools/testbed/jobs/product_path.py --phase clean --instance tb1-55` job (about 1 min).
Traps (0642, 2026-11-23, `[L]`): `run_effect_routes_test.py` needs `--render-build <render/build.py build dir>` (the `--out <dir>
[--asan]` form alone exits 2); `test_units_runner.py` needs `C5_UNITS_TEST_EXE=<out>/bin/test_scene_units.exe`; the loader test of
`test_decal_wiring.py` needs `C5R_TINY_TAP` (a Tiny tap; the default path is on D:).
Since 5358 (2026-12-07) `run_effect_routes_test.py` also compiles `server/src/effects/srv_fight_geometry.cpp` (the
`FightGeometry::hitHeight` cases). Every builder and test of a change to `srv_effect_routes.*`, `srv_trigger_emitter.h` or
`srv_fight_geometry.*`, phase by phase, with a failing-first arm on a git-archive copy that carries main's
`srv_effect_routes.cpp`: `bash <a copy of server/evidence/0042/5358/allb5358.sh> rl|ff|rt|u6|uf|srv <worktree>` (environment
`C`, `FFWT`, `OUT`, `PIN`, `WHO`, `DBF`, and for srv `SRVSRC`; summary in `$C/allb/summary.txt`); rl about 2 min, ff 2 min,
rt 3 min, u6 12 min, srv 2 min (2026-12-07) · 5358 · `[L]` effects-server.md 6.2. TRAPS (`[L]`): `test_unitfeed.py`'s
fixtures want the 0327 database (`DBF=<a copy of F:/c5-64bit-work/0327/db/Civ5DebugDatabase.db>`; the Release-5.5 test
database fails 4 of 25); `build_server.py --deps <pin folder>` without `--src` refuses when the default fork clone's HEAD
is not the lock's commit: pass a plain copy of the lock's source (`src_fingerprint.py --dir` must match).
An oldpc product look of route S's fight effects with this branch's server.exe: `bash <copy of the scratch job.sh form in
look_5358.py's docstring>`, then `tb.py --host oldpc fetch JOB --out <dir> --include "cap/*"` (1,265 files, 237 MB, about
80 s) · 5358 · `[L]` effects-server.md 6.3.
The prop route (0795, 2026-11-26, `[L]`, about 1 min): `python -I perf/quietlock/quietlock.py run --who <t> --what "prop route
tests" -- python -I server/tests/effects/run_walk_effects_test.py --out <dir> --render-build <render/build.py --target c5render
dir> [--asan --render-asan-build <ASan render dir>]` (95 checks plain and ASan, and the injected negative; no game files: synthetic members). The
effect player's own suite after a change to `proxy/src/proxy_effect_player.*`: `python -I proxy/tests/effect_player/test_effect_player.py
--scratch <dir> [-v]` (12/12, core 152 checks with 0795's props and props-cost cases; `-v` prints the cost line).
The Fork particle simulation (4789, 2026-12-06, `[L]`, effects-server.md 5.12): tests `python -I perf/quietlock/quietlock.py run
--who <t> --what "particles" -- python render/build.py --test -R c5r_effects_test_particles --build-dir <dir>` (23 tests, 30 since 5285; the
install test needs `C5R_GAME_DIR`, which build.py passes from the `render_game_dir` setting; about 4 min cold, 1 min warm) and the
same with `--asan` and its own `--build-dir` (the whole render tree, about 8 min cold). One emitter of the install at given frame
times: `<render build>/tools/effects/c5r_effects_particles.exe --game <install> --psb <name> --emitter <i> --times <file> --out
<csv> [--effect <VisEffect>] [--rec-scale S] [--start T] [--stop T] [--seeds N] [--gravity X,Y,Z] [--burst cap|count]
[--motion-delay N] [--preroll S] [--strict] [--curve-lag 0|1] [--burst-update 0|1]` (exit 0 Ok, 2 usage, 4 inputs, 5 output, 6
the emitter refused; since 5285, 2026-12-06, `--gravity` overrides the default G = (0, 0, 1) of effects-server.md 5.11.8,
`--gravity 0,0,0` switches gravity off, and test_particles has 30 tests; since 5422, 2026-12-10, `--curve-lag` and
`--burst-update` set SimOptions::curveBeforeStep and burstBirthUpdate, default 0, effects-server.md 5.30). The offline check
against 4788's records beside 5265's fit (reads the table and the records outside git, writes only outside the repository):
`python -I perf/quietlock/quietlock.py run --who <t> --what "particle check" -- python -I -X utf8
render/tools/effects/particle_check.py --tool <that exe> --out C:/c5-64bit-work/4789/check/<run> [--orders 1-50] [--jobs 8]
[--gravity X,Y,Z] [--burst cap|count] [--motion-delay N] [--curve-lag 0|1] [--burst-update 0|1]` (exit 3 names an absent
input: a skipped check is a failed one; the last two passed to the tool, 5422, effects-server.md 5.30).
Its error paths: `python -I -m pytest -q -p no:cacheprovider render/tools/effects/test_particle_check.py` (5 tests, about 10 s;
the last needs the fit table at its default place). Trap (4789, 2026-12-06, `[L]` W272): a render build tree is tied to the
worktree whose source configured it; `--build-dir` on another worktree's tree fails at configure ("does not match the source ...
used to generate cache", build.py exit 1): give each worktree its own tree (cold plain build with the test about 2.5 min).
Trap (4982, 2026-11-23, `[L]`): a scene test that replays a library bundle with its recorded install exits 9 when that install's pool
instance is claimed by another run; give the player --install and --exe of an install outside the pool (C5_GAME_DIR, C5R_EXE), as
test_air_intercept_scenes.py and test_fix_unit_placement_scenes.py do. The C library copy's files are read-only: a test that copies a
bundle and rewrites a member copies content only (shutil.copyfile), as synhide.py does (else PermissionError in test_fix_air_bases_scenes E9b).
The models .psb reader test (4787, 2026-11-23, `[L]`, about 2 min each): `python -I perf/quietlock/quietlock.py run --who <t> --what
"test_psb" -- python -I models/build.py --target test_psb --out C:/c5-64bit-work/<t>/m-plain`, then with `C5R_GAME_DIR` = the
`render_game_dir` setting, through quietlock, `C:/c5-64bit-work/<t>/m-plain/test_psb.exe` (147 checks, 0 failures; without the variable it
skips with exit 77). ASan: the same build with `--asan --out C:/c5-64bit-work/<t>/m-asan`, run with the MSVC
`VC/Tools/MSVC/<ver>/bin/Hostx64/x64` folder on PATH (else exit 127).
The whole models suite with no skipped part (5261, 2026-12-05, `[L]`; build about 6 min on a busy machine, ctest about 70 s, 12 of 12):
build with `python -I perf/quietlock/quietlock.py run --who <t> --what "models build" -- python -I models/build.py --out F:/c5-64bit-work/<t>/m-plain`
(add `--test` only with the variables below set, else `test_effect_xml` skips and the run fails), then in the build tree, with
`C5R_GAME_DIR` = the `render_game_dir` setting, `C5M_SAMPLES=D:/c5-64bit-work/3100/extract` and
`C5M_FX_EXTRACT=F:/c5-64bit-work/0042/w7/extract` (the effects extraction with `.psb`; the 3100 extraction has none and
`test_effect_xml` then fails 8 checks on missing particle files), `quietlock.py run --who <t> --what "models ctest" -- ctest --output-on-failure`.
The negative arm of a units case (0742, 2026-11-25, `[L]`, about 104 s build): `git archive HEAD` into a scratch dir, disable the one
guard the case covers in that copy, `python -I server/tests/units/build_units_tests.py --out <dir> --c5render <render build>`, run the
case: it must FAIL there and pass on HEAD.
Calling an export of the x64 DLL outside the server (0841, 2026-11-27, `[L]`, about 10 s): not with `ctypes` in python.exe:
the DLL's FireWorks stubs need 22 exports of the main module during `DllMain`, and without them the process ends with
0xC0000409 (Git Bash shows exit 127; `stubcalls.log` in the current folder says "host executable does not export
FStringA_GetStringInitData"). Use a host EXE that exports them: `python -I server/evidence/0786/scripts/export_check.py
<layout bin> <define-on dll> <define-off dll> <work dir>` builds `export_check_host.c` (the 22 exports, clang-cl + lld)
and calls `VP64DeferAIDiplomacyControl`; copy that host for another export.
The server's file Exist, disk half (0864, 2026-11-28, `[L]`, under 1 min, no game): `python -I perf/quietlock/quietlock.py run --who
<t> --what fileexist -- python -I server/tests/fileexist/run_fileexist_test.py --out <dir outside the repo> [--asan]` · builds the
block "0864 FILE EXIST" of `server/src/srv_ifaces.cpp` with clang-cl x64 (and, with `--asan`, MSVC x64 ASan after a canary),
18 cases, 46/46 checks · exit 0 pass, 1 a check failed, 2 set-up · run it after a change to that block ·
[multiplayer-missing-dlc.md](../03-dll-engine-boundary/multiplayer-missing-dlc.md) 5, 6.

The units' bone pose (`render/src/effects/bone_pose.cpp`, the walk-clip props' launcher pose; 0838, 2026-11-27, `[L]`, no game,
install-backed: it skips without `C5R_GAME_DIR`): `bash server/evidence/0838/build0838.sh plain --target c5r_effects_test_bone_pose`
(render/build.py through quietlock into `F:/c5-64bit-work/0838/render-plain`, about 2 min warm), then `bash
server/evidence/0838/run0838.sh F:/c5-64bit-work/0838/render-plain OUT.txt [ROUNDS]` (C5R_GAME_DIR = the render_game_dir
setting; ROUNDS sets C5R_BONE_POSE_BENCH, the cost rounds; about 10 s) -> 5 tests, 0 failed checks. In the render suite:
`python render/build.py --test -R test_bone_pose`. ASan: `build0838.sh asan --target c5r_effects_test_bone_pose` (MSVC, into
`F:/c5-64bit-work/0838/render-asan`; the MSVC `bin/Hostx64/x64` folder on PATH) -> 5/5, 0 reports. Run it after a change to
`bone_pose.cpp` or `c5r/effects/bone_pose.h` ·
[unit-server-scene.md](../05-graphics-composition/unit-server-scene.md) 19.17.1 (0838: the cause, the fix, the test).
The units queue test (0973's per-unit queue, 5171's held embarks): `python -I perf/quietlock/quietlock.py run --who <t>
--what "units queue" -- python -I server/tests/units/run_units_queue_test.py --units <build_units_tests out> [--asan]
[--main-api]` · 5171, 2026-12-04 · `[L]`.
The recorded walk embarks offline (5182, 2026-12-04, `[L]`): `python -I server/tests/effects/run_embark_scenes.py --fixture
<unitfeed_fixture.exe> --arm MAIN=<unitfeed.exe> [--arm OFF=<unitfeed.exe built with setHoldWalkEmbarks(false)>] --db <db>
--install <copy> --work <dir> [--expect-fail OFF]` (cases walkembark-out0/out1/in0/in1; `RESULT PASS n/m`): a change to the
embark path shows up as a swap frame off the EXE's arrival · [unit-server-scene.md](../05-graphics-composition/unit-server-scene.md) 17.7.7.
Every builder and suite of a change to `srv_units_anim.{h,cpp}` / `srv_units_scene.cpp` in one script, with a failing-first
arm (5117, 2026-12-05, `[L]`): from a copy, `OUT=<dir> ALLB=<dir>/allb DBF=<db copy> C5_DOCUMENTS=<dir> WHO=<t> bash
allb5117.sh <phase> <worktree>` (`server/evidence/0042/5117/allb5117.sh`; phase `2` render lib, units build and every
case, the units runners, six extras tests, unitfeed and its test, trigger_scene, routes, emitter; `ff` a `git archive`
copy with the change's outputs cut, its `fightend_*` cases must all FAIL; `x` scene bundle tests, sceneshot, server.exe;
`a` ASan units and queue) · every step through `quietlock.py run`, a refusal waits and runs again · summary in
`<ALLB>/summary.txt` · units build 67 s, the 160 cases 221 s · the `fightend_*` cases alone: `test_scene_units.exe
fightend_lines fightend_queued fightend_queued_controller fightend_queued_not_held fightend_dead_entry` (about 70 s;
`fightend_dead_entry` waits about 48 s of frames for a fidget) · [unit-combat-server.md](../05-graphics-composition/unit-combat-server.md) 18.98.
The route S holds a run could not play, from its `vpproxy.log` (5117, 2026-12-05, `[L]` on the 4780 soak's log, 1 s):
`python -I -X utf8 server/evidence/0042/5117/notplayed_5117.py <vpproxy.log> [--after <proxy seconds>]` (gap to the drop
before, queue position at the take; a server.log or render.log wall time converts to the proxy's clock through one fight
both logs name) · 18.97.
Held embarked units in fights (5118, 2026-12-05, `[L]`): the same script for 5118, `OUT=<dir> ALLB=<dir>/allb DBF=<db copy>
C5_DOCUMENTS=<dir> WHO=<t> bash allb5118.sh <2|ff|x|a> <worktree>` (`server/evidence/0042/5118/allb5118.sh`, from a copy;
`ff` builds a `git archive` of HEAD with `m_followBound = false` and needs `heldembark_teleport_hold` and
`heldembark_disembark_hold` to FAIL; TRAP 2026-12-06 `[L]`: the 334 MB archive crawled on a nearly full F: (18,336 of
26,916 files in 20 min): use `server/evidence/0042/5118/ff_inplace5118.sh`, which flips the default in the worktree, builds,
runs and restores, 4 min; the ASan phase on C:: `asan5118.sh`, 55 min, the queue test needs the plain units-own build
beside its ASan one) · the cases alone (about 40 s, the install in `C5R_GAME_DIR` / `C5R_EXE`):
`test_scene_units.exe heldembark_plain heldembark_teleport_hold heldembark_barrier heldembark_walk heldembark_disembark
heldembark_disembark_hold heldembark_off` · a unit database copy for `DBF`: copy `F:/c5-64bit-work/0327/db/Civ5DebugDatabase.db`
(sha256 27fc81c6...19b4) into your own folder · a live run's occurrences: grep server.log for `drawn art follows the controller
(5118)` and `art swap (5118)` · [unit-combat-server.md](../05-graphics-composition/unit-combat-server.md) 18.100.
The turn digest's host test (oracle 3, 5431): `python -I perf/quietlock/quietlock.py run --who <t> --what "digest test" --
python -I -X utf8 server/tests/mp/run_mp_digest_test.py --asan --out C:/c5-64bit-work/<t>/t` · about 1 min · 121/121 under
clang-cl x64 and MSVC ASan x64 · 5431, 2026-12-10 · `[L]` · [mp-oracles.md](../03-dll-engine-boundary/mp-oracles.md) 1.
TRAP (5461, 2026-12-11, `[C]` + a live log): a host case about a load's setup must feed the setup BEFORE the host's
first `poll()` (the live order). Live, the render thread takes the load's `kLoadBegin` and setup, and only then does
`poll()` see the load's database. `UnitsHost::startDatabase` then makes a new AnimFeed. A case that polls and waits for the
pre-check first passes even when the new AnimFeed drops what the setup left (F1's `restorework_host` did; its live check
failed). The live-order case and its GAP, below normal, beside a granted LTO: `START=<GAP START id> BESIDE=<the LTO's
START id> MSYS_NO_PATHCONV=1 cmd.exe /c "start /b /belownormal /wait bash server/evidence/5461/gapbn5461.sh all"`
(gap5461b.sh: units build, the cases, a `git archive` copy of the failing-first commit built against the same c5render,
suite, extras, queue; log `C:/c5-64bit-work/5461/gap2/gap-all.log`). quietlock run waits while another owner's priority
window is open · [civilian-work-pose.md](../05-graphics-composition/civilian-work-pose.md) 7.
- **WonderPlacement (`[Extras]`, id 61; ticket 5512, 2026-12-12):** the wonderplace unit tests (96 checks), the builders after a header change and the live check on an installed beta: [wonder-placement.md](../05-graphics-composition/wonder-placement.md) 7.8.
- **The moved wonder's shadow (ticket 5529, 2026-12-12):** `C5R_EXE=<install EXE, read-only> C5_JOB_OWNER=<you> python -I perf/quietlock/quietlock.py run --who <you> --what "..." -- python -I server/tests/render/wonderplace/build_wonder_shadow.py --out <dir> [--asan] [--c5render <dir>] --run` (its own c5render build, then 14 cases on WARP; plain about 1.5 min with the c5render build `[L]`); the failing-first rerun `C5_WS_TEST_BEFORE=1 <dir>/bin/test_wonder_shadow.exe` (6 merge cases fail); the GAP driver `START5529=<GAP START id> bash server/evidence/5529/gap5529.sh ws before wsasan wp models` · [wonder-placement.md](../05-graphics-composition/wonder-placement.md) 7.10.7.

### 2.6 I want the proxy's tests (most are scripts, not pytest files)
```
python -I perf/quietlock/quietlock.py run --who <t> --what "proxy farm guard test" -- python -I proxy/tests/test_farm_guard_proxy.py --scratch <new dir>
python -I proxy/tests/thread_stop/test_thread_stop.py --scratch <new dir>   # 0812: the orderly thread stop, 7/7, seconds
python -I -X utf8 proxy/tests/test_crash_filter.py --scratch <dir>
PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -m pytest -q -p no:cacheprovider proxy/tests/test_build_settings.py proxy/tests/test_purity_drops.py
python -I perf/quietlock/quietlock.py run --who <t> --what "exe box test" -- python -I proxy/tests/exe_box/test_exe_box.py --scratch <new dir>
```
`test_exe_box.py` (5109, 2026-12-01, `[L]`, about 3 min with ASan: `test_exe_box: 10/10 passed`; `--no-asan` about 1 min):
the proxy's watch of the EXE's modal boxes; its program shows real MessageBoxes, always on a hidden desktop (the script
does it). TRAP `[L]`: a posted `WM_COMMAND` `IDOK` does not close an `MB_OK` box on Windows 11 26100 (its button has id
2); and `MessageBoxW` shows its window about 2 s after the call on a hidden desktop ·
[terrain-bake-slow-first-use.md](../05-graphics-composition/terrain-bake-slow-first-use.md) 7.8.8.
`test_crash_filter.py` (5142, 2026-12-02, `[L]`, about 3 min with ASan: `test_crash_filter: 195/195 passed` with
`external`; `--only planted,external --no-asan` about 30 s): the proxy's crash record incl. its code-address lines; the
case `external` runs `proxy/tests/provoke_fault.py` on the stand-in.
**I want a player's `exe-crash.txt` code addresses read** (5142, `[L]`): the `return:`/`frame:` lines give
`<module>+0x<rva>`; EXE lines: `python -I tools/exebuild/addr_match.py <EXE of the report's build> <EXE 4390913> vas.txt`
(the `(VA ...)` values, one per line) and name the 4390913 function; proxy or composite lines: `llvm-symbolizer
--obj=<that release's CvGameCore_Expansion2.dll or shell_composite.dll, PDB beside it> --relative-address 0x<rva>`.
Keep build-26577625 values local (D202) · [fork26-worker-planner-crash.md](fork26-worker-planner-crash.md) 6.10.
**I want a test game crashed on purpose, to see the crash record live** (5142, 2026-12-02, `[L]` on c5h-55-c, with the
claim and the coordinator's GO; never on a game that autosaves): `bash server/evidence/5142/drv_5142.sh <inst>
claim|snap|install|swap <proxy>|putsave|launch|settle|provoke|record|collect|swapback|rmsave|snapdiff|remove|release`
(README there; `record` prints the lines masked); about 18 min for the whole cycle.
**Route S and the combat hold, offline, and a failing-first run against older proxy sources** (5238, 2026-12-05, `[L]`,
about 1 min each with ASan, through `quietlock.py run`): `bash server/evidence/5238/scripts/run_proxy_tests.sh <label>
[--no-asan]` runs `proxy/tests/route_s/test_route_s.py` and `proxy/tests/combat_hold/test_combat_hold.py --scratch
F:/c5-64bit-work/5238/tests/<label>/...` (`T5238` moves it; results `server/evidence/5238/results/<label>-*.txt`; `ROUTE_S_ONLY=1` the first
alone). Against another commit's proxy: `git archive -o <t>/old.tar <commit> proxy/src`, `tar -xf` it, then
`test_route_s.py --scratch <dir> --no-asan --old-api --src <that>/proxy/src` (`--old-api` = `VP5238_OLD_API`: the checks
naming 5238's new functions are left out and the Parts stand-in has its six old members; a case added later that names
newer functions needs its own guard). The proxy at the lock: `bash server/evidence/5238/scripts/src_and_proxy.sh` (a
`--shared` fork clone on C: (no git repository on F:), `git archive` of `deps/dll.lock`'s commit into F:, fingerprint
check, `build_proxy.py --config release`; 46 s with the purity test cached).
`test_farm_guard_proxy.py` is a script (`--scratch`, `--no-asan`; under pytest it errors "fixture 's' not found"):
11/11 (0042 W32, 0627, 2026-11-20). The same `--scratch <dir>` form runs `proxy/tools/test_cfgini.py`,
`proxy/tools/test_vp64helper.py`, `proxy/tests/combat_hold/test_combat_hold.py`, `proxy/tests/minimap_fog/test_minimap_fog.py`
(0727, 2026-11-25, `[L]`, about 1 min: `test_minimap_fog: 15/15 passed`, its binding variant needs the local EXE tables),
`proxy/tests/wheel/test_wheel.py` (0755, 2026-11-25, `[L]`, about 40 s through `quietlock.py run`: `test_wheel: 9/9
passed`, wheel_test 118/118 in the proxy's toolchain and under MSVC x86 ASan; `--no-asan` leaves the ASan run out;
its live form on the laptop, inside MC-B's grant, from the worktree root with the harness natives built: `SHIP=<bin/,
proxy/ with the proxy's CvGameCore_Expansion2.dll, composite/shell_composite.dll, purity.tsv, probe/wheel_probe.dll (perf/evidence/5042/build.bat),
saves/W5042-TINY_0008.Civ5Save> OUT=<F: folder> bash proxy/tests/wheel/live/laptop0755.sh`, two headed jobs of about 7 min,
key 1 then 0; the purity file for a pins-0.1b x64 DLL: `proxy/tools/derive_purity.py --src <pin src> --dll <deps dll> --out
<dir> --commit 1b87dd185`, seconds; camera-and-picking.md 11.6),
`proxy/tests/turnstatus/test_turnstatus.py --scratch <dir>` (`--scratch` is required, exit 2 without it; 5480,
2026-12-11, 20 s a cut) (5455, 2026-12-10, `[L]`, about 1 min through `quietlock.py run`:
`test_turnstatus: 9/9 passed`, turnstatus_test 28/28 in the proxy's toolchain and under MSVC x86 ASan: the EXE's
PublishPlayerTurnStatus made on the main thread only, in order, once; a real core thread against the main thread's
frames; failing-first a9eff32f5 = the build step fails without proxy_turnstatus.cpp; known-crash-causes.md K71),
`proxy/tests/livereload/test_livereload.py`,
`proxy/tests/luaexec/test_luaexec.py`, `proxy/tests/ui_bridge/test_ui_bridge.py`, `proxy/tests/inout/test_inout.py`;
`proxy/tools/test_proxy_rt.py` needs `--build <build_server out>` (a debug or a release build since 0752; before it a
debug or fast server gave 231/235: d28's exit code and three strict checks, `FAILED: database` on the x64 DLL's
`Results::Bind(int, float)` import, [upstream-fix-batch-2.md](../03-dll-engine-boundary/upstream-fix-batch-2.md); on an
older main build the server with `--config release`); `proxy/tools/test_purity.py` needs the source at the
pin · only the two pytest files: 13 passed, 1 skipped `[L]` 2026-11-21 · [test-health-on-main.md](test-health-on-main.md) 4,
[farm-builder-guard.md](../02-exe-internals/farm-builder-guard.md).
The skip is `test_build_objects` (`C5_PROXY_BUILD_OUT not set`): set `C5_PROXY_BUILD_OUT=<build_server out>/proxy` (or a
`build_proxy.py --out` folder) and `test_build_settings.py` runs it on that build's objects: 4 passed, 5 s · 0603,
2026-11-24 · `[L]`.
Purity lists after a hand re-audit (0628, 2026-11-24, `[L]`): a `--shared` fork clone of your own
(`git clone --shared --no-checkout <the local Community-Patch-DLL clone> C:/c5-64bit-work/<t>/fork`, seconds), then
`python -I -X utf8 proxy/tools/derive_purity.py --make-baseline --fork C:/c5-64bit-work/<t>/fork` (rewrites
`proxy/model/purity-baseline.json`, about 15 s), `python -I -X utf8 proxy/tools/derive_purity.py --src
C:/c5-64bit-work/keep/pins-5.5/src-x64-a2627c8ac --dll C:/c5-64bit-work/keep/pins-5.5/deps-x64-release/dll/CvGameCore_Expansion2.dll
--out <scratch> --commit 1b87dd185` (ends `N kept ..., 0 dropped`) and `python -I -X utf8 proxy/tools/gen_pure_list.py
--check`. A row re-audited at a later commit starts its evidence column with `[cited at <commit>]` ·
[proxy-design.md](../03-dll-engine-boundary/proxy-design.md) 17.5b, [release-builds.md](release-builds.md) 6.4.
hutest against a build_server output (0681, 2026-11-22, `[L]`, about 1 min): `python -I perf/quietlock/quietlock.py run --who <t>
--what hutest -- python -I proxy/tools/hutest/build_hutest.py --b <build_server out> --src
C:/c5-64bit-work/keep/pins-5.5-a98c277ed/src-x64-a98c277ed --deps C:/c5-64bit-work/keep/pins-5.5-a98c277ed/deps-x64-release --out <scratch>`; ends
`hutest: PASS`.
hutest on a SHIPPED release's own binaries, no server build (5108, 2026-12-01, `[L]`, about 1 min per arm): make a `--b` folder
by hand, `<b>/bin/` = the payload's `VP64/server.exe`, `lua51_x64.dll`, `CvGameDatabase_x64.dll`, `CvLocalization_x64.dll`
and `<b>/proxy/bin/CvGameCore_Expansion2.dll` = the payload's proxy (or a `build_proxy.py` output to test a proxy fix against
the shipped server: proxy/gen and proxy/model must be unchanged since the release's tools commit, else the schema differs);
`--src` a plain DLL source at the lock (`src_fingerprint.py --dir` "matches"), `--deps` any 5.5 `build_all` folder (its
stubs only: `keep/pins-5.5-8459e414d/deps-x64-release` worked). Script: `server/evidence/5108/hutest_arms.sh`. The
`pacing: FAILED check exe` line in its log is the fake host's, expected.
The negative run (0693, 2026-11-23, `[L]`): add `--break`; it ends `hutest --break: PASS (every perturbed value was caught, nothing
else failed)` with 17 expected failures (20 since ticket 0314, 29 since ticket 5348). `--no-build` reuses the hutest binaries in `--out`.
Failing-first arm of a bridge change (5348, 2026-12-10, `[L]`): your branch's hutest against MAIN's server and proxy, built
from a `git archive` copy of main with `.repo-commit` (no second worktree): `bash research/03-dll-engine-boundary/evidence/5348/s03_gap.sh
build-branch build-main hutest-branch hutest-branch-break hutest-main` (the pin's shared `--src C:/c5-64bit-work/4989/src-22a12e2bc
--deps F:/c5-64bit-work/keep/pin-22a12e2bc-release-pgo --config release --offline`; each step through quietlock run after
`desk_slots --kind GAP --plain`).
The save-read scenarios (5134, 2026-12-02, `[L]`): `--scenario readthrow` (and `readthrow-unknown`): the fake DLL's own
`ICvGame1::Read` throws inside the served call; PASS = the server ended on purpose (server-report.txt `save-read: the DLL
threw a C++ exception while reading the save in ...`, host exit 3). On a shipped server without the 5134 catch it FAILS
(`result: FAILED: an exception (see server.log)`). Shipped-layout arm without a build: `--b` = the take's
`layout/x64-<dll8>-p<tools8>-pgo` folder (`<layout>/bin/` and `<layout>/proxy/bin/` as the runbook's shipped-binaries line), `--src` the pin's
DLL source, `--deps C:/c5-64bit-work/keep/pins-5.5/deps-x64-release`; about 2 min with the fake DLL's build ·
`server/evidence/5134/README.md`.
Since 0737 (2026-11-25, `[L]`) every hutest run's last line is `real Documents check: passed (...)`; a `FAILED` there
means the run wrote into the real Documents (exit 1; the entry is left alone, tell the MC). Each run folder holds its own
`Documents/My Games/Sid Meier's Civilization 5/VP64/reports` (the pacing check's `install-exe` report of every run lands
there). Offline check of the helpers: `python -I proxy/tools/hutest/test_documents_redirect.py` (9/9, seconds) ·
[proxy-design.md](../03-dll-engine-boundary/proxy-design.md) 34.4.
**hutest bench of the plot block** (5111, 2026-12-01, `[L]`): the check `plot_block_burst` runs 11 soundscape-shaped
bursts 1.05 s apart (about 12 s more per run) and prints `BENCH plot_block_burst ... burst_us ...`; the proxy writes one
`local: plot block 1s:` line per burst into `<out>/run/vpproxy.log`. Two proxy variants against one server: build each with
`python -I -X utf8 proxy/build_proxy.py --src <pin src> --gen <build_server out>/gen --out <dir>/proxy --config release
--no-purity-test` (35-50 s; copy `<build_server out>/bin` to `<dir>/bin`), run hutest with `--b <dir>` per arm, interleaved,
keeping each run's `vpproxy.log`, then `python -I server/evidence/5111/an5111.py --min-burst 1000 --skip-first 1
A=<run1>,<run2>... B=...` (per-burst means, sd, 95 % intervals, differences). About 1.3 min a run with `--no-build`. The batch
counts are exact; times on the workstation are an indication only (D106) · scripts `C:/c5-64bit-work/5111/bench3.sh`'s shape ·
[proton-focus-hitch.md](../08-performance/proton-focus-hitch.md) 8.7.
**A proxy of this branch for an older release's payload** (5111, 2026-12-01, `[L]` build): `git archive -o <t>/tools.tar
<the release's tools_commit from its build-record.json>`, `tar --force-local -x` into `<t>/tools-<arm>`, put the changed
proxy source file in (only if it is identical at both commits apart from the change), a fork copy at THAT tools commit's
`deps/dll.lock` pin (runbook 1.1 route; check the fingerprint against that lock, not the current one), then from
`<t>/tools-<arm>`: `python -I -X utf8 proxy/build_proxy.py --src <that fork copy> --out <t>/proxy-<arm> --config release
--no-purity-test` (35 s; LOUD "repo unknown" in the build id: no .git) and `SHIP=<t>/ship-<arm> PROXY=<t>/proxy-<arm>/bin bash
server/evidence/5111/mkship5111.sh` (0.1b6h1's payload by hash + that proxy) · 5111.
The proxy Lua bridge on upstream master (tickets 0308, 0313, 0314; 0314's scripts in
`research/03-dll-engine-boundary/evidence/0314/`, `[L]` 2026-11-24): (1) a `git clone --shared --no-checkout` of the local fork clone
`Community-Patch-DLL-x64` into `C:/c5-64bit-work/<t>/fork`, `git -C .../fork tag -f Release-5.4.9 ba8aafdca` (local only, never
pushed), `git -C .../fork worktree add --detach C:/c5-64bit-work/<t>/src-master 76b3a5f70` (the master port; build_all
`--unlocked` refuses a plain copy of any commit but the pin's); (2) master's test database, about 1 min when the game copy is
there: `python -I tools/release/stages/testdata.py --tag Release-5.4.9 --out C:/c5-64bit-work/<t>/testdata --fork
C:/c5-64bit-work/<t>/fork --base Release-5.4.8 --no-compare` (through `quietlock.py run`); (3) with `C5_RELEASE_TEST_DB=<t>/testdata/db/
Civ5DebugDatabase.db`: `python -I tools/x64-dll/build_all.py --src <t>/src-master --out <t>/master-deps --config release --offline
--unlocked --no-gate --jobs 6` (580 s); (4) `python -I -X utf8 server/build_server.py --src <t>/src-master --deps <t>/master-deps
--config release --offline --unlocked --out <t>/b-master` (about 100 s; the purity test is skipped on an unlocked source); (5) the
verify leg: `python -I proxy/tools/run_proxy_game.py --bin <t>/b-master/bin --proxy <t>/b-master/proxy/bin/CvGameCore_Expansion2.dll
--spec server/specs/continents-tiny-fixed-seed.json --turns 50 --mode proxy --fail-on-unexpected --ini strict=1 --ini local_answers=1
--ini local_verify=1 --ini test_slot_poll=4 --ini lua_mirror=1 --db <t>/testdata/db/Civ5DebugDatabase.db --loc-db
%USERPROFILE%/Documents/civ5-headless/pinned/vp-modpack-5.4.8-cdrift/Localization-Merged.db --run <dir>` (add `--game-dir
"<t>/testdata/game/Sid Meier's Civilization V"` for master's game folder; the pin's leg takes `--db .../vp-modpack-5.4.8-cdrift/
Civ5DebugDatabase.db`); the counts are in `<dir>/proxy/server/server-report.txt` and `proxy-lua-calls.tsv`.
A DLL fork branch on Release-5.5 checked against upstream master (ticket 0762, 2026-11-25, `[L]` workstation; scripts in
`tools/x64-dll/evidence/0762/scripts/`, each step through `quietlock.py run`, `C5_JOB_OWNER` set): (1) a `--shared` fork clone
with remote `upstream` = LoneGazebo, `git fetch upstream master --tags` (tag `Release-5.5` = b0bce8c2f); (2) x64 compile check:
`python -I tools/x64-dll/build.py --src <branch worktree> --unlocked --config debug --census --out <dir>` (85 s; 0 errors,
327 unresolved = the closed libraries); (3) 32-bit builds of master, the branch and master again in ONE worktree folder,
`python build_vp_clang.py --config release` with LLVM on PATH, about 8.5 min each, started only while `perf/quietlock/linkplace.py
status` says "none taken" (it links with /LTCG): `s03_x86_builds.sh`; byte compare `tools/x64-dll/evidence/4705/scripts/pe32cmp.py
NEW REF` (never byte-equal, even master vs master); (4) 5.5 test data: `python -I tools/release/stages/testdata.py --tag Release-5.5
--out <t>/testdata --fork <clone> --base Release-5.4.8 --no-compare` (2 min 15 s; no DLL build needed: the tag's own DLL post-processes);
(5) the save test games 32-bit A vs B: `C5_RELEASE=<t>/testdata/Release-5.5.json python -I tools/x64-dll/evidence/0762/scripts/s12_x86ab.py
--a <A dll> --b <B dll> --out F:/... --games tiny,standard` (about 32 min beside other work; exit 0 = PASS; `report.json`); (6) the
debug product path, no LTO: `C5_RELEASE_TEST_DB=<t>/testdata/db/Civ5DebugDatabase.db python -I tools/x64-dll/build_all.py --src <src>
--out <deps> --config debug --offline --unlocked --no-gate --jobs 6` (166 s), then `python -I -X utf8 server/build_server.py --src <src>
--deps <deps> --config debug --offline --unlocked --out <b>` (148 s), then the verify leg above with `--bin <b>/bin --proxy
<b>/proxy/bin/CvGameCore_Expansion2.dll --db <t>/testdata/db/Civ5DebugDatabase.db --game-dir "<t>/testdata/game/Sid Meier's
Civilization V"` (`s11_proxy_game.sh`, 30 turns about 9 min) · [upstream-export-e4-dll-commit.md](../03-dll-engine-boundary/upstream-export-e4-dll-commit.md) 10.
Upstream master live on one instance, the 32-bit stock route against the proxy route (0315, 2026-11-25, `[L]` c5h-b; scripts in
`research/03-dll-engine-boundary/evidence/0315/`, E below; claim, MC-B's grant, `C5_DOCUMENTS` set, owners exported): `python -I E/mods.py .
<inst> backup`, `python -I E/mods.py . <inst> swap` (master's three mod folders from 0314's testdata stage, the CP `.modinfo` with the
GamecoreInit imports, the mods database removed, `nopopups.please`), `python -I tools/instances/provision.py set-dll <inst> --dll
D:/c5-64bit-work/3515/i0ship-8be73b6f-ia/CvGameCore_Expansion2.dll` (the 32-bit master `-ia` build), then per arm `python -I -X utf8 E/prep.py
<inst>` (a new Tiny game), `cli.py -i <inst> launch`, `frontend.py dismiss`, `python -I tools/harness/lua.py --instance <inst> --state InGame
-f E/probe.lua`, `turns.py end`, `cli.py stop`; the proxy arm after `provision.py set-proxy <inst> --bin <build>/bin --proxy
<build>/proxy/bin/CvGameCore_Expansion2.dll --pdb`; compare: `python -I -X utf8 E/compare_lualog.py <arm1>/Lua.log <arm2>/Lua.log` (exit 0 =
the GamecoreInit lines equal). Restore, in this order: the recorded proxy and server binaries back if you swapped any by hand, `python -I
E/mods.py . <inst> restore keep-proxy`, `provision.py set-proxy <inst> --original --runs-to <new folder>`, `provision.py set-dll <inst>
--previous`, `python -I E/mods.py . <inst> restore` (all equal), `provision.py verify <inst> --quick`. TRAP: `set-proxy --original` refuses
("unrecorded file ... (in the mod folder)") while master's extra mod files are there, and the plain restore would delete the proxy layout:
hence `keep-proxy`. TRAP: in a UI context `rawequal` and `rawget` are nil (`attempt to call global 'rawequal'`): probe without them.
About 6 min per arm on Tiny.
The merge check of a proxy Lua bridge change (`proxy/src/proxy_lua.cpp`, `server/src/remote/*.cpp`; 0314 and 0315 checkers,
2026-11-25, `[L]`, about 20 min in all on the workstation, each through `quietlock.py run --who <t>`, `C5_DOCUMENTS` set): (a) the
build_server line of 1.2 on the 0.1b pins (230 s, its proxy step 111 s); (b) the build_proxy line of 1.2 (89 s), hutest and
`hutest --break --no-build` as above (65/65; 20 expected failures); (c) builders: compiled_by.py lists only build_server.py and
build_proxy.py (purity_unit.cpp), plus build_hutest.py found by grep; (d) `test_proxy_rt.py --build <B> --scratch <dir>` (235/235,
166 s), `proxy/tests/luaexec/test_luaexec.py --scratch <dir>` (9/9, ASan 23/23, 35 s), the two pytest files above, and the remote
tests: `python -I -X utf8 server/tests/remote/test_dll_fatal_report.py --out <dir> --build-out <B>` (47/47),
`test_exe_crash_report.py --out <dir> --build-out <B>` (135/135), `test_dll_interface_version.py --out <dir>` (19/19),
`server/tests/remote/stale_instance/test_stale_instance.py --out <dir> --stubs C:/c5-64bit-work/keep/pins-5.5/deps-x64-release/stubs
--src C:/c5-64bit-work/keep/pins-5.5/src-x64-a2627c8ac` (24/24; both arguments required), the reply body of a Lua call
(ticket 5469, srv_lua_result.cpp: the result bound, the named Lua error over it): `python -I perf/quietlock/quietlock.py run
--who <t> --what "lua_result test" -- python -I -X utf8 server/tests/remote/lua_result/test_lua_result.py --out <dir> --stubs
C:/c5-64bit-work/keep/pins-5.5/deps-x64-release/stubs --src C:/c5-64bit-work/keep/pins-5.5/src-x64-a2627c8ac --asan` (26/26
with ASan, about 1 min; 11/11 without `--asan`; `[L]` 2026-12-10, 5469), `python -I
server/tests/luaraise/run_luaraise_test.py --out <dir>` (20231 passed, `run_luaraise_test: OK`); `<B>` = the (a) out folder. The two
crash-report tests need `C:/Program Files (x86)/Microsoft Visual Studio/Installer` on PATH from Git Bash (trap below).
Trap (0682, 2026-11-22, `[L]`): `test_proxy_session.py --only unit` still needs a `--build` argument; any path works.
After a change to the overlay detection or the error reports' system lines (0877, 2026-11-28, `[L]` on account B; the
header `shell/common/vp_overlays.h`): `python -I -X utf8 proxy/tools/test_proxy_session.py --build
<any path> --scratch <dir> --only unit [--asan]` (session_unit 201/201, ASan 15/15); `python -I -X utf8 proxy/tools/test_vp64helper.py
--scratch <dir> [--asan]` (295/295, ASan 585/585); `python -I -X utf8 server/tests/remote/test_exe_crash_report.py --out <dir>` (108/108)
and `python -I -X utf8 server/tests/remote/test_dll_fatal_report.py --out <dir>` (45/45); each through `quietlock.py run`; a change to
`proxy_report.cpp`, `srv_exe_crash.cpp` or `vp64helper.cpp` also needs the build_proxy and build_server links of 1.2 (2.10) ·
[hooks-overlays-and-ceg.md](../05-graphics-composition/hooks-overlays-and-ceg.md) 7.
The same set after a change to the reports' DXGI adapter lines (`shell/common/vp_adapters.h`, 0942, 2026-11-29, `[L]`), plus
its own unit test in the three toolchains that compile the header: `python -I perf/quietlock/quietlock.py run --who <t> --what
test_vp_adapters -- python -I proxy/tools/test_vp_adapters.py --scratch <dir> --asan` -> `test_vp_adapters: 11/11 checks passed`
(adapters_unit 48/48 in x86 VC9 clang-cl, x64 clang-cl and MSVC x86 ASan; about 1 min; no window, no device). At 0942: session_unit
202/202, test_vp64helper 617/617 with `--asan`, test_exe_crash_report 109/109, test_dll_fatal_report 45/45. TRAP: the proxy's and
the helper's toolchain has only the SDK v6.0A `dxgi.h` (DXGI 1.0: no `IDXGIFactory1`, no `DXGI_ADAPTER_DESC1`); a 32-bit build
reads at most 3072 MB of dedicated video memory (diagnostic-report.md 11).
The same set after a change to the pack's manifest reader or the reports' `DLL build:` line (`proxy/src/proxy_pack.cpp`,
`shell/common/vp_build_origin.h`, 0953, 2026-11-29, `[L]`), plus the pack's own unit and pack.py stages without a server build:
`python -I perf/quietlock/quietlock.py run --who <t> --what test_proxy_pack -- python -I -X utf8 proxy/tools/test_proxy_pack.py
--build <any path> --scratch <dir> --only unit --asan` -> `test_proxy_pack: 8/8 checks passed` (pack_unit 128/128 in clang-cl x86
and under MSVC ASan, about 25 s; `--build` is required but unused by `--only unit`), and `... --only packpy` -> 22/22 (about 8 s).
At 0953: session_unit 206/206 (ASan too), test_vp64helper 625/625 with `--asan`, test_exe_crash_report 194/194 with `--asan`.
The proxy's shared non-fatal report tail (`ProxyReport::ReportNonFatal`, 5414, 2026-12-12, `[L]` account B; no game, no
build needed): `python -I perf/quietlock/quietlock.py run --who <t> --what report_nonfatal -- python -I -X utf8
proxy/tests/report_nonfatal/test_report_nonfatal.py --scratch <dir> [--no-asan] [-v]` -> `test_report_nonfatal: 14/14 checks
passed` (unit 55/55 in clang-cl -m32 and under MSVC x86 ASan, about 20 s; exe_tables needed, 1.14). Its other builders at
5414: `build_proxy.py` (39 s), `test_proxy_rt.py --build <build_server out> --asan` 359/359 (174 s), `test_proxy_session.py
--only unit --asan` (session_unit 239/239), `test_report_processor.py` 55/55, combat_hold 15/15, sound_exec 12/12,
effect_player 12/12, route_s 9/9 (each `--scratch <dir>`, seconds). A `build_server` out at lock 623567bc1 without a keep
folder at the lock and with the LTO place held: a `git archive` of the lock from a `--shared` clone (a script file, COMMON 12:
`git clone --shared --no-checkout <the local Community-Patch-DLL clone> <t>/fork`; in it `git fetch --no-tags
https://github.com/VoxPopuliTeam/VP64.git x64-0.1b9-pins` (the local clone lacked 623567bc1) and `git archive 623567bc1 |
tar -x -C <t>/src`; about 1 min) and `--deps
F:/c5-64bit-work/keep/pin-22a12e2bc-release-pgo --config release --offline` (136 s with the proxy; `bin/` has the older
DLL: good for the proxy suites, never a build of record). TRAP: `build_proxy.py --unlocked` refuses a plain copy (no
`.git`) of another commit; `--unlocked` is for git checkouts only.
The save-mods end at the DLL's first deserialization error and the proxy's server-fatal.txt rule (0744, 2026-11-25, `[L]`,
no game, no server build; the same PATH entry for vswhere): `python -I perf/quietlock/quietlock.py run --who <t> --what savemods --
python -I -X utf8 server/tests/remote/test_savemods.py --out <dir> [--asan]` -> `test_savemods: 25/25 checks passed` (about 12 s;
`--asan` adds the MSVC ASan build, its canary and the cases again: 55/55, about 1 min); the proxy's end-to-end cases `death-server-fatal-pid` and
`death-server-fatal-otherpid` are in `python -I -X utf8 proxy/tools/test_proxy_session.py --build <B> --scratch <dir>` (needs a
build_server out); research `../03-dll-engine-boundary/save-mod-mismatch.md` 6.
Cut saves (5245, 2026-12-05, `[L]`): the same `test_savemods.py` has the cases `cut`, `cut-whole`, `cut-more`, `cut-other`,
`cut-nofn`, `cut-nosave` (the unit links `srv_civ5save.cpp` and zlib through `server/tests/remote/civ5save_bundle.py`, from
the cv64-deps cache): 79/79 with `--asan` in about 4 min on a loaded F:; the proxy's `death-server-fatal-cut` is in
`test_proxy_session.py` (209/209, 528 s). Does a save end on the game's sync flush, or was it cut while written:
`python -I -X utf8 server/evidence/5245/cutsave.py <save> ...` (read only; exit 1 when one is cut); research
`../03-dll-engine-boundary/cut-saves.md`.
Large save writes through a fragmented 32-bit address space (5248, 2026-12-05, `[L]`): the E2E, REAL proxy and server
with the fake engine cutting its own free address space below 8 MiB: `python -I perf/quietlock/quietlock.py run --who <t>
--what "hutest savewrite" -- python -I -X utf8 proxy/tools/hutest/build_hutest.py --b <build_server out> --src <pin src>
--deps <build_all out> --out <F: folder> --scenario savewrite` (then `--no-build --scenario savewrite-nofrag`; about 5 min
the first time on a loaded F:, the build of the host and the fake DLL included; `savewrite` FAILS on a build before 5248
with "out of memory for a 21360128-byte chunked payload"). The same in one process, MSVC plain and ASan, x86 and x64:
`python -I ipc/tests/asan_large_return.py --scratch <dir>` (16/16, about 6 min); in the clang-cl trees it is the ctest
`test_large_return` of `python -I ipc/build.py --arch both --test`. Research `../03-dll-engine-boundary/cut-saves.md` 4.
Large single DLL reads of a load through a fragmented 32-bit address space (5269, 2026-12-06, `[L]`): the same command
with `--scenario loadread` (then `--no-build --scenario loadread-nofrag`): the fake DLL's `ICvMap1::Read` reads 1,000 to
21,360,124 bytes in ONE `ReadIt` each from a sizeless engine stream; the host checks each read came through the engine
stream in ceil(n / 240 KiB) `ReadIt` calls of at most 245,760 bytes, the fake DLL every byte (`map_read ... bad=0`); about
40 s per scenario after the build (the first run with the host's build about 1 min, C: scratch). `loadread` FAILS on a
build before 5269 (`std::bad_alloc` in the served `kRtE_StreamRead`, server `exe_exception`, host exit 3),
`loadread-nofrag` too (host exit 9: each read whole). Its offline twin: case 12 of `server/tests/readahead`
(`run_readahead_test.py --out <dir> [--asan]`, 101 checks). Evidence `server/evidence/5269/`. A live load's largest
DLL read: the run folder's `server.log` / `server-report.txt` line "save stream reads: largest DLL read N bytes" (only on
a load the 5252 path opens; `server/evidence/5269/drv_5269.sh <inst> reads`); 3,072 bytes on the huge and m43 saves.
The proxy's `Fatal` with a composite (ticket 0697): `test_proxy_rt.py --build <build_server out> --scratch <dir> --only-shell` runs the
cases `shell-fatal`, `shell-fatal-flushhang`, `shell-fatal-old`: `rt_tests/composite_standin.cpp` built with
`/DSTANDIN_FATAL` (and `/DSTANDIN_NO_FLUSH`: an older composite) calls the proxy's hung sink `STANDIN_HUNG_AFTER_MS` ms
after its load; `STANDIN_FLUSH_HANG=1` makes its `VPShell_FlushTotals` never return (the 1,500-ms bound ends the wait).
The pacing unit alone (0718, 2026-11-23, `[L]`, about 10 s, no game): `python -I -X utf8 proxy/tools/test_proxy_rt.py --build <any path>
--scratch <dir> --only-offline pacing` -> `pacing_unit: N/N checks passed`. `test_proxy_rt.py` always needs `--scratch` (the MC's check
2026-11-24 stopped at the argument error without it).
The keyboard-hook unit tests alone (0720, 2026-11-23, `[L]`, about 1 min, 61 s with `--asan`; 9/9 checks, section 9 of the script):
`python -I perf/quietlock/quietlock.py run --who <t> --what kbhook -- python -I proxy/tools/test_proxy_rt.py --build <build_server out>
--scratch C:/c5-64bit-work/<t>/rt --only-kbhook [--asan]`. A stall table of composite logs: `python -I shell/evidence/0720/stalls.py
<shell_composite*.log>`.
The Force Resync unit tests alone (5125, 2026-12-02, `[L]`, 9-13 s with `--asan`; 9/9 checks, section 10 of the script;
needs this checkout's exe_tables for its catalogue, 1.14): `python -I perf/quietlock/quietlock.py run --who <t> --what resync --
python -I -X utf8 proxy/tools/test_proxy_rt.py --build <any path> --scratch C:/c5-64bit-work/<t>/rt --only-resync [--asan]`.
The proxy's answer to the EXE's `GetSyncArchive` (K68, ticket 5367, 2026-12-08, `[L]`, 3 s plus the stand-in's build; 50
checks): `python -I perf/quietlock/quietlock.py run --who <t> --what sync_archive -- python -I -X utf8
proxy/tests/sync_archive/test_sync_archive.py --build <build_server out WITH the proxy> --scratch C:/c5-64bit-work/<t>/sa
[--only city|player|plot|unit] [-v]` (needs the proxy's PDB and `llvm-pdbutil`, as test_proxy_rt.py's strict checks; four
short proxy + server boots on a hidden desktop; reports under `--scratch`). On a build before 5367: 14/50 (the zeroed
dummy returned) · [sync-archives-multiplayer.md](../03-dll-engine-boundary/sync-archives-multiplayer.md) 7.
R1's send half, the DLL's four `send*SyncCheck` through the proxy to the EXE's own send (ticket 5438, 2026-12-10, `[L]`,
impl-5438): `C5_JOB_OWNER=<t> python -I perf/quietlock/quietlock.py run --who <t> --what '5438 suite' -- python -I -X utf8
proxy/tests/sync/test_sync_send.py --scratch <dir> --src <DLL source at the lock> --build <build_server --out>`: 120/120 in
13-15 s (core plain and MSVC ASan x86, the stand-in on the built proxy and real server with `VP_SERVER_TEST_SYNC_SEND`
cases). The server's host test: `... -- python -I -X utf8 server/tests/mp/sync_send/run_sync_send_server_test.py --asan
--out <dir>`: 20/20 twice (clang-cl x64 and MSVC ASan x64), about 10 s. A DLL source at the lock (623567bc1 on
2026-12-10): `git archive` of the lock's commit from a local fork clone that holds it (on 2026-12-10 only
`C:/c5-64bit-work/5423/fork`; impl-5438's script `C:/c5-64bit-work/5438/mksrc.sh`). Read 0136 for desk orders before the
run (desk_slots shows slots, not orders) · [sync-archives-multiplayer.md](../03-dll-engine-boundary/sync-archives-multiplayer.md) 8.
R1's receive half, form A: the proxy's archive look-alike for the EXE's `GetSyncArchive` and the server's
`ServerHook_*_GetSyncArchive` (ticket 5439, 2026-12-10, `[L]`, impl-5439): `C5_JOB_OWNER=<t> python -I perf/quietlock/quietlock.py
run --who <t> --what '5439 suite' -- python -I -X utf8 proxy/tests/sync/test_sync_recv.py --scratch <dir> --src <DLL source at
the lock> --build <build_server --out>`: 151/151 in 20 s (static, core plain and MSVC ASan x86, the stand-in on the built proxy
and real server with `VP_SERVER_TEST_SYNC_RECV=1`: words, equal, differ, predict, slots, off, past, later, short, thread;
`--only <case>` for one). The server's receive core: `... -- python -I -X utf8 server/tests/mp/sync_recv/run_sync_recv_server_test.py
--asan --out <dir>`: 32 passed (clang-cl x64 and MSVC ASan x64). The static part alone, no build (seconds; ends with 2 parts
skipped, exit 1 by design): `quietlock.py run --light ... test_sync_recv.py --scratch <dir> --src <src> --only words`. With 5439
in, test_sync_archive.py (5367) runs the switch-off path (R2's stop after one info round trip) and stays 50/50. Read 0136 for
desk orders before the run · [sync-archives-multiplayer.md](../03-dll-engine-boundary/sync-archives-multiplayer.md) 9.
**The wire protocol version (5283, 2026-12-06):** after ANY change to what crosses between proxy and server (vp_wire.h,
vp_stream_push.h, vp_luaraise.h, vp_dbfp.h, proxy/gen/gen_runtime.py) run `python -I proxy/tests/wire_protocol/test_wire_pin.py`
(seconds, no build; ends `test_wire_pin: PASS`). A FAIL says what to do: raise `kWireProtocol` in vp_wire.h, add it to the
`// History:` line, `python -I proxy/tests/wire_protocol/test_wire_pin.py --repin`, commit `wire_pin.json` (re-pin alone for
a change that does not alter the wire). The handshake itself: the guard section of `test_proxy_rt.py` has the cases
`wire (5283)`, `wire-old-server`, `wire-new-server` (a fake server answering kRt_Boot with no number / N + 1), and with
`--old-set <a released payload folder, e.g. a copy of 0.1b7's payload/std>` the cases `wire-oldset-proxy` and
`wire-oldset-server` (the released proxy or server beside this build's); the server's side against the real server.exe:
`python -I perf/quietlock/quietlock.py run --who <t> --what wire -- python -I -X utf8 server/tests/remote/test_wire_protocol.py
--build <build_server out> --out C:/c5-64bit-work/<t>/wire` (0418's stand-in EXE in mode `boot none|N`; 15/15, 17 s). The
whole series as 5283 ran it (copy, build_server 137 s, test_proxy_rt 87 s, the server test, fail-first against an older build,
hutest, test_exe_crash_report e2e; 7 min in all): `GAP_LAST_START=<HHMM> bash server/evidence/5283/gap.sh <worktree> [steps]` ·
5283, 2026-12-06, `[L]` · [cut-saves.md](../03-dll-engine-boundary/cut-saves.md) 6.

The Miles Ogg plug-in guard (fork #66, K67; `proxy/src/proxy_miles_guard.cpp`) and its fail-first check on the game's
own plug-in, read from a game folder at run time (Git Bash, from the worktree):
`python -I -X utf8 proxy/tests/miles_guard/test_miles_guard.py --scratch C:/c5-64bit-work/<t>/mg --game
F:/c5-64bit-work/golden/civ5-steam-build4390913-ws` (or an instance's `install` folder; `mssogg.asi` is the same file in
both builds) · 12/12 in about 1 min with the ASan part (`--no-asan` skips it) · the program's `measure: B1`/`B2` lines
show the plug-in faulting as the player's game did (read of 0xDC at +0x6575) without the guard, `B3`/`B4` the guard's
clean failure and a music file decoding · TRAP `[L]`: a stdcall prototype with one argument too many (here
`BCryptHash`) passes every check and then ends the program 0xC0000005 at `main`'s return (execution at a stack address):
count the arguments of every function pointer you declare by hand. The crash record's new `address space:` line is
checked by `python -I -X utf8 proxy/tests/test_crash_filter.py --scratch <dir>` (207/207). Live: `bash
server/evidence/5352/drv5352.sh claim|prep|run|stay|end|release <inst>` on a mods55 copy (`stay` raises the music knob in
the muted game and waits 7 min for the wrapper's sample line) · 5352, 2026-12-07, `[L]` ·
[exe-audio.md](../02-exe-internals/exe-audio.md) 14.

The label text setter guard (fork #77, K72 fix B; `proxy/src/proxy_label_guard.cpp`, the owner-OKed in-memory jump) on
a fake image laid from the build table (needs this checkout's local tables: gen_table for both builds first when the
catalogue changed): `python -I perf/quietlock/quietlock.py run --who <t> --what "label guard" -- python -I
proxy/tests/label_guard/test_label_guard.py --scratch C:/c5-64bit-work/<t>/lg` · 11/11 (unit 48 checks with the
fail-first fault, ASan 45 with `--no-fault`), about 1 min · 5467, 2026-12-11, `[L]`. A proxy with the guard for an
installed 0.1b8 (the 0.1b8 cut + the guard, against a copy of the 0.1b8 pin's source):
`bash server/evidence/5467/build_5467.sh prep|tables|build` (W5467 = the work folder); live arms:
`VP=551|548 bash server/evidence/5467/drv5467.sh <inst> <phase>` (phases in its header) · known-crash-causes.md K72.7.

The EXE's music state in vpproxy.log (fork #83; `proxy/src/proxy_music_state.cpp`, reads only) on a fake image laid
from the build table (gen_table for both builds first when the catalogue changed, 1.14): `python -I perf/quietlock/quietlock.py
run --who <t> --what "music state" -- python -I -X utf8 proxy/tests/music_state/test_music_state.py --scratch
C:/c5-64bit-work/<t>/ms` · 10/10 (unit 37 checks in clang-cl -m32 and under MSVC x86 ASan), about 1 min; its fail-first
(a stand-in of the product before 5525 must fail, the real file pass): `python -I -X utf8
server/evidence/5525/failfirst_5525.py --scratch <dir>` · 25 FAIL lines, seconds · 5525, 2026-12-12, `[L]` ·
[exe-audio.md](../02-exe-internals/exe-audio.md) 15.5. Both inside a desk GAP (6.1a). A proxy with a change for an
installed 0.1b8h1 for VP 5.5.1 (its cut 12730802c, pin 0364c5b38; the local fork clone lacks the pin, so `src` fetches
`x64-0.1b8h1-pins` from VP64 into a `--shared` clone): `bash server/evidence/5525/build_cut5525.sh src|prep|tables|build`
(W5525 = the work folder; `build` 23 s, `src` about 1 min); the live check with the music-state lines (claim, backups,
installer, proxy swap, launch, `musiclog`, `mem`, war by Lua, stop, proxy back, remover, verify; phases in its header):
`START5525=<SLOT START id> bash server/evidence/5525/d.sh <phase> ";;" <phase> ...` · about 12 min a launch with the
steps · 5525, 2026-12-12, `[L]`. On account B the pool claim's `--address` is `dispatcher-B` (an `impl-<t>` address is
refused as "not a live address").
The same on a MODPACK copy (c5h-551-mpk; CP under `install/Assets/DLC/VP_MODPACK/Mods`, saves in `Saves/single`, mods
"" at prepare, the frame cap told `C5_FRAME_CAP_AFTER=shell_composite.dll`), with main's music state backported into
the 0.1b8h1 cut: `bash server/evidence/5526/build_cut5526.sh src|prep|tables|build` (W5526; `src` exits 1 on main's
dll.lock, `prep` checks the cut's; build 23 s) · then `REPO5526=$(pwd -W) START5526=<SLOT START id> bash
server/evidence/5526/live5526.sh <phase>` (claim, backup, `snap take|check|restore` of Saves/single/auto and
VP64/reports, putsave, install, proxyswap, launch, lua (5523's calls or `T5526.hook(-1)`, `T5526.status()`: an AI
declares war on the human at the start of its own turn), mem, musiclog, turn, settle (the newest autosave unchanged for
15 s; stop runs it first), stop, collect, proxyback, remove, rmsave, verify, release) · 5526, 2026-12-12, `[L]`. A stock
crash in a copy appends to `install/crashlogs/crashes.log`, which `provision.py verify --quick` then reports as
`size crashlogs\crashes.log`: cut it back to the size `install.manifest.tsv` records and check the hash; move the new
minidump to the work folder. A fatal box of your own launch: `cli.py -i <i> dismiss --button OK --fatal --requested-by
<you>`, then `stop --after-fatal`; the patch's popup after the game ended: `dismiss --button Close --patch-popup`.
A REPORTER'S OWN MODPACK on a modpack copy (5526 v2, 2026-12-12, `[L]` c5h-551-mpk; their zip untrusted, read in
memory, no binary taken): `python -I server/evidence/5526/modpack5526.py plan|apply|check|revert <zip>
<copy's VP_MODPACK> C:/c5-64bit-work/keep/vp-release/modpack551/VP_MODPACK <state dir>` lays their data as a delta
(add, replace, move aside; skips every binary and the CP folder's patch files; refuses unless the copy's touched files
equal the reference; 12 s for 429 files) and takes it back by hash; `REPO5526=<worktree> START5526=<SLOT START id>
bash server/evidence/5526/seq5526v2.sh prep|install|screens <tag>|remove|restore|release` wraps live5526.sh (W5526 =
a new work folder) with it. `screens <tag>` waits for a free quiet lock before the launch (another team's 15-min timing
holds refuse a launch, and a refused launch leaves the front end prepared: `frontend.py -i <i> restore`), then answers
leader screens by mouse (`cli.py -i <i> click X Y`, client fractions; a leader's buttons sit at y 0.977) only while
`musicstate.py` shows that leader's screen (+0x38); the Lua channel is silent while a leader screen is up. About 4 min a
load on a Huge late-game save. A background `mem` reader is not stopped by killing its bash wrapper: give it a bounded
count.

### 2.7 I want the tools, tracker, queue and ops tests
| Folder | Command | Count, time, last |
|---|---|---|
| harness (all) | `PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -m pytest -q -p no:cacheprovider tools/harness/tests` (through the lock; never a `--basetemp` under `C:/c5-64bit-work`: two test_preload work-root cases then fail, 5272) | 2,251 passed, 3 failed, 74 skipped, 17 min (5272, 2026-12-06 `[L]`; the 3: test_pool_host_alias's static reader check, red on main from 3894ea9ad until 5274 (the backup record writes the host alias; that file alone 13 passed, 2026-12-06 `[L]`), and the two basetemp cases); was 2,201 passed (0627, 2026-11-20) |
| backup | `... pytest -q -p no:cacheprovider tools/backup/tests` (hermetic: a temporary folder, no backup run) | 8 passed, 1 s (5274, 2026-12-06) `[L]` |
| HI kit | `... pytest -q -p no:cacheprovider tools/harness/tests/test_hi_kit.py` (it is in `tools/harness/tests/`, not `tools/hi/kit/`) | 105 passed, 15 skipped, 8 s `[L]` |
| x64 DLL tooling | `... pytest -q -p no:cacheprovider tools/x64-dll/tests` | 151 passed, 27 s `[L]` |
| Lua library tables by reference, proxy and server (5482) | `python -I perf/quietlock/quietlock.py run --who <t> --what "libref" -- python -I proxy/tests/libref/test_libref.py --scratch <dir>` and the same with `server/tests/remote/libref/test_libref_server.py --scratch <dir>` (stock Lua 5.1.4 from source; a failing-first arm built with `-DLIBREF_TODAY`; MSVC ASan) | 14/14 (47 checks) and 13/13 (17 checks), about 1 min each, 2026-12-11 `[L]` |
| the map's dimensions and structure answered in the proxy (5488) | `PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I perf/quietlock/quietlock.py run --who <t> --what "mapanswer" -- python -I proxy/tests/mapanswer/test_mapanswer.py --scratch <dir>` (stock Lua 5.1.4 from source; a failing-first arm built with `-DMAPANSWER_TODAY` must fail exactly its 9 `[5488]` checks; MSVC ASan x86) | 13/13 (40 checks), about 1 min, 2026-12-11 `[L]` |
| a cheaper Lua crossing, server side (5491: the callee's kept closure, LuaPCall's kept handler, OnCall's argument copy) | `python -I perf/quietlock/quietlock.py run --who <t> --what "luacrossing server" python -I server/tests/remote/luacrossing/test_luacrossing_server.py --scratch <dir>` (stock Lua 5.1.4 from source; the `-DLUACALLEE_TODAY` arm must fail exactly its 10 `[5491]` and 1 `[5501]` checks; MSVC ASan x64; since 5501 it also copies srv_remote_lua.cpp's kRt_LuaCall table into the scratch) | 15/15 (31 checks), about 3 min, 2026-12-12 `[L]` (5501) |
| a cheaper Lua crossing, proxy side (5491: the reply buffer, the release queue's empty check, the token store) | `python -I perf/quietlock/quietlock.py run --who <t> --what "luacrossing proxy" python -I proxy/tests/luacrossing/test_luacrossing.py --scratch <dir>` (no Lua; the `-DLUACROSSING_TODAY` arm must fail exactly its 5 `[5491]` and 3 `[5501]` checks; MSVC ASan x86; since 5501 it copies PhaseWord and MirrorBegin's functions from the sources into the scratch) | 14/14 (27 checks), about 1 min, 2026-12-11 `[L]` (5501) |
| queue | `python -I -X utf8 -m unittest discover -s tools/queue/tests -p "test_*.py"` (through the lock: `quietlock.py run --light --who <t> --what "tools/queue suite" -- ...`) | 274 tests, 12.0 min `[L]` 2026-12-13 (5582, light lock while the owner played; 224 tests, 7.7 min 2026-12-12, 5516; 111 tests, 36 min at 9085, 2026-11-24) |
| queue: desk 0136 slot reader (5275, 5278, 5458, 5474, 5516, 5524, 5573) and epic 0042's shared guard (5524) | `python -I perf/quietlock/quietlock.py run --light --who <t> --what "desk_slots tests" -- python -I -X utf8 -m unittest discover -s tools/queue/tests -p "test_desk*.py"` (offline; real 0136 posts copied in; section 6.1a) | 141 tests (109 desk_slots + 24 ordered hold + 8 guard), 19-20 s `[L]` 2026-12-13 (5573; 117 tests 2026-12-12, 5524; 97 tests 2026-12-12, 5516; 88 tests 2026-12-11, 5474; 70 tests 2026-12-10, 5458; 46 tests 2026-12-06, 5278) |
| tracker | `python -I -m unittest discover -s tracker -p "test_build.py"` (and `-p "test_live.py"`; `python -I -m unittest tracker/test_build.py` cannot import) | live 16 OK; build 55 run, 1 FAILED on main 4e567dc68 (page over its 2 MB budget) `[L]` |
| ops | `... pytest -q -p no:cacheprovider ops/tests --ignore=ops/tests/test_hooks.py` and `python -I ops/tests/test_hooks.py` (a script) | 39 passed, 10 s; hooks exit 0, 28 s `[L]` |
| orphan monitors | `... pytest -q -p no:cacheprovider ops/monitors/test_orphan_monitors.py` (starts and ends its own stand-in `tail.exe`; stops nothing) | 12 passed, 5 s `[L]` 2026-12-05 (5231; was 4) |
| installer | `... pytest -q -p no:cacheprovider tools/installer/tests` (through the lock; every Inno Setup test install runs on a hidden desktop in a job object, `hidden_run.py`, so it takes no focus on the workstation, ticket 0728) | 95 passed, 7 min `[L]` 2026-11-22 (9081; 36 in 0627); the no-focus form not yet run whole on the workstation. 2026-12-11 (5487) `[L]`, workstation: under `python -I` the five `test_vp_own_fixes*.py` files fail to collect (`lupa` is in the user site; run them by their own row with plain python), so add `--ignore=` for each: 322 passed, 1 failed, 12 min; the failure `test_arm64.py::test_arm64_page_text` read `AppSupportURL` raw and got the define `{#P64Issues}` (pre-existing, from the repository-link change; 5487 touches no installer file). Fixed by 5489 (the test expands the defines): same command with the five `--ignore=`, 324 passed, 13.5 min `[L]` 2026-12-11 |
| release | `... pytest -q -p no:cacheprovider tools/release/tests` (through the lock; do not commit in that checkout while it runs) | 1126 passed, 4 h 19 min on the loaded workstation `[L]` 2026-12-06 (5253; 414 in 100 min in 0627). Form used: `sh server/evidence/5253/run5253.sh <label> release` (testrun outermost, `--basetemp` on F:) |
| installer: options page data (9081) | `python -I -X utf8 -m unittest discover -s tools/installer/tests -p test_options_schema.py -v` (builds a stand-in server.exe with LLVM clang++) | 22 tests, 3 s `[L]` 2026-11-21 |
| installer: install and removal include | `python -I perf/quietlock/quietlock.py run --who <t> --what "installer include tests" -- python -I -X utf8 tools/installer/tests/test_install_removal.py [-k CLASS]`; negative control: `P64TEST_INSTALL_ISS=<mutated copy of install.iss>` | see the 9081 row of [installer-notes.md](installer-notes.md) 16.7 `[L]` 2026-11-21 |
| installer: include compiles, no window (workstation-safe) | `MSYS_NO_PATHCONV=1 "C:/Program Files (x86)/Inno Setup 6/ISCC.exe" /Q /O<scratch> tools/installer/tests/p64test.iss` (compiles `install.iss` into the test driver; runs nothing, so no Setup window; the include tests start the driver on a hidden desktop since ticket 0728) | exit 0, a few s `[L]` 2026-11-24 (0733) |
| installer: no-focus checks (0728, workstation-safe) | `python -I -X utf8 -m unittest discover -s tools/installer/tests -p test_no_foreground.py -v` (static: no installer start outside `hidden_run.run`; offline: what CreateProcessW gets; live: Python on the hidden desktop, timeout ends the tree; starts no installer) | 10 tests, 10 s `[L]` 2026-11-25 |
| installer: include tests on a host without ISCC/clang (0728) | build on the workstation (no window): `MSYS_NO_PATHCONV=1 "C:/Program Files (x86)/Inno Setup 6/ISCC.exe" /Q /O<P> tools/installer/tests/p64test.iss` and `"C:/Program Files/LLVM/bin/clang.exe" -O1 tools/installer/tests/standin_vp64helper.c -o <P>/helper/vp64helper.exe`; then `P64TEST_PREBUILT=<P> P64TEST_WORK=C:/c5-64bit-work/<t>/tests python -I -X utf8 -m unittest discover -s tools/installer/tests -p test_install_removal.py` (and `-p test_vpfix.py`) | oldpc 49 tests 104 s, 20 tests 47 s `[L]` 2026-11-25 |
| installer: foreground log of silent test installs (0728; NEVER on the workstation: phase A takes the foreground) | `python -I -X utf8 tools/testbed/tb.py --host oldpc submit --name "<t> installer foreground probe" --headed --timeout 3600 --expect-min 25 --file <P>=p64 -- "%TESTBED_PYTHON%" tools/installer/tests/evidence/0728/fg_probe.py --prebuilt "%TESTBED_BIN%/p64" --reps 5 --suite` (`<P>` as the row above; out: `fg_summary.json`, `fg_events.jsonl`) | 4 min `[L]` 2026-11-25, job 20261125-002441-a242 · [keyboard-hook-and-hangs.md](../02-exe-internals/keyboard-hook-and-hangs.md) 6.1 |
| options (both trees) | `python -I ipc/build.py --arch both --target test_options`, then through `quietlock.py run` with absolute paths `<repo>/build/<arch>/Release/options/test_options.exe <repo>/docs/OPTIONS.md <repo>/build/<arch>/Release/options/scratch` (`<arch>` x86, x64) | 1281 passed in each tree `[L]` 2026-11-27 (0787; MC check at its merge; 838 on 2026-11-22, 9081) |
| this runbook | `... pytest -q -p no:cacheprovider tools/harness/tests/test_runbook_paths.py` | 10 passed, 3 s `[L]` 2026-12-06 |
| others | the same pytest form per folder: `tools/d10/tests`, `tools/diskwatch`, `tools/exebuild/tests`, `tools/export/tests`, `tools/instances/tests`, `tools/scenario`, `tools/scenelib`, `tools/testbed`, `tools/wait`, `tools/tests`, `tools/humanplay/tests`, `tools/hi/tests`, `tools/hi/journeys/tests` | counts in [test-health-on-main.md](test-health-on-main.md) 3 |

`...` = `PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -m pytest`. The harness's native shim test is a script: build the
natives (section 0), then `python -I -X utf8 tools/harness/native/tests/test_shim.py`. All `[L]` runs 2026-11-21.
Only `bg_helper32.exe`'s protected-install refusal, in seconds and with no process created (5509, 2026-12-12 `[L]`):
`bg_helper32.exe launch -- "$USERPROFILE\Desktop\pure_vp\c5-harness-no-such-dir\none.exe"` (the helper from the natives' bin folder)
must exit 5 with `REFUSED` (also with `USERPROFILE` pointed elsewhere: the root is Windows' profile folder), and the
same call on a missing EXE outside the protected roots exits 2 (CreateProcessW fails); through `quietlock.py run --light`.
The four suites of ticket 5509 on 2026-12-12 `[L]`: `python -I tools/harness/run_tests.py` (harness 2,460 passed, 1
failed: `test_runbook_paths` on three runbook paths that do not exist at main 298364a54, 32 skipped; instances 199 OK;
17 min), `pytest tools/testbed` 413 passed (3 min), queue 215 tests OK (7.5 min).
The stop that waits for the EXE's end (0700, 2026-11-23, `[L]`, about 3 min): `PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -m pytest
-q -p no:cacheprovider tools/harness/tests/test_core_stop_lingering.py`. Stand-in: `python -I tools/harness/tests/lingering_standin.py
--hold 40 [--old] --work C:/c5-64bit-work/<t>/x`.
A release-stage fix shown against main's code offline (0634, 2026-11-23, `[L]`): copy tools/release, tools/hi and
tools/harness/dialogwatch.py into a scratch folder (`C:/c5-64bit-work/<ticket>/old/tools/...`), put main's stage there with `git show
<main>:tools/release/stages/<stage>.py > ...`, then from that folder `python -I -X utf8 -m unittest discover -s tools/release/tests -p
test_<stage>.py -k <NewClass> -v` (hi_journey's 6 tests: 40 s). The release-tiers suite took 49 min on 2026-11-23 beside two other
suites; its log is written only at the suite's end.
test_options x64 alone from Git Bash (4982, 2026-11-23, `[L]`, about 2 min): `python -I perf/quietlock/quietlock.py run --who <t> --what
"test_options build" -- python -I ipc/build.py --arch x64 --target test_options`, then `quietlock.py run ... --
<repo>/build/x64/Release/options/test_options.exe <repo>/docs/OPTIONS.md <scratch>`: 905 passed on 2026-11-23 (838 on
2026-11-22); 1281 on 2026-11-27 (0787).

### 2.8 I want the perf tests
One pytest per `tests` folder, never all of `perf/` in one session:
`PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -m pytest -q -p no:cacheprovider perf/speedkit/tests` (25 passed, 2 s),
`perf/turnbench/tests` (15 passed, 30 s), `perf/memsampler/tests` (25 passed), `perf/cputime/tests` · `[L]` 2026-11-21.
The ledger page tests need the ledger venv:
`PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 %USERPROFILE%/c5-ops/venvs/ledger/Scripts/python.exe -I -m pytest perf/ledger/page -q` `[C]` ·
[perf/README.md](../../perf/README.md).
Frame-pacing instruments (0688, 2026-11-23, `[L]`): `PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -m pytest -q -p no:cacheprovider perf/pacing/tests`
(~75 s); `C5_SHELL_BUILD=<shell build> PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -X utf8 -m pytest -q -p no:cacheprovider shell/tests/test_pacing.py` (without the variable pytest may fail to start on a user-site plugin, 0705) (~2.5 min);
`C5_RENDER_TEST_BUILD=<run_all out>/rt/bin python -X utf8 -m pytest -q -p no:cacheprovider server/evidence/0688/test_pass_lines_0688.py`
(~1 min). Cost arms: `C5_PACING_COST_ROUNDS=6` / `C5_PASS_COST_ROUNDS=6` on the two `test_cost_arms_*` tests.
The frame cap `[Performance] MaxFrameRate` / `[composite] max_fps` on the stand-in (0959, 2026-11-30, `[L]`): `C5_SHELL_BUILD=<shell
build> PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I perf/quietlock/quietlock.py run --who <t> --what "shell tests" -- python -m pytest
-p no:cacheprovider shell/tests/test_max_fps.py shell/tests/test_config_defaults.py -q` (21 passed in 120 s; a new `[composite]` key
needs its line in the shipped ini, test_config_defaults checks it).
A run's pacing report (0688): `python -I -X utf8 perf/pacing/pacing_report.py --composite <run>/shell_composite.log [--csv <lockstep csv>]
[--render <run>/render.log] [--json OUT]` (F1-F6 of epic 0686; freezes joined to the server's long-pass lines).
The units controller's frame offline, main against a branch, cold caches (5239, 2026-12-05, `[L]`): `sh perf/evidence/5239/ff5239.sh
<main commit>` (main's source by git archive into `C:/c5-64bit-work/<t>/base-src`; also the failing-first run of a new test there),
`sh perf/evidence/5239/basebench5239.sh` (main + this bench), then `sh perf/evidence/5239/bench5239.sh series 6 32 base new A --evict 64
[--rotate 4]` and `python -I -X utf8 perf/evidence/5239/an5239.py <bench dir>/series-A.txt` (about 1.5 min a run; bench_frame's
`--evict MB` makes the controller's data cold as on the render thread: warm, the quiet units cost almost nothing). Edit the
script's `W`, timeline and instance for another ticket. A live A/B of two server.exe in 5226's form on the laptop:
`perf/evidence/5239/srv5239.sh` (two build_server --no-proxy against one copy of a pin's src-x64 + deps, 106-108 s each),
`perf/evidence/5239/series5239.sh` (job5239.py over job5226.py: arms m and u swap only server.exe; TB_GRANT = the MC's GO).
The units controller's FIRST frame after a load (the creates), offline and on oldpc (5298, 2026-12-07, `[L]`): `bash
perf/evidence/5298/first5298.sh build new Release`, then `run new Release 1 <label> [--no-fresh | --warm]` (bench_frame `--first 3`:
fresh controllers with a cold art resolver on frame 1 of the 0470 timeline; outputs hash, apply ms, binds, the pose step); the oldpc
A/B `perf/evidence/5298/series5298.sh` (series5243p.sh accepting VP64Server.exe; 5243's job5243p.py), read with
`python -X utf8 perf/evidence/5298/firstlive5298.py <root>/2026120*-*` (the first drawn frame's ms and parts per launch, Welch).
ASan of the unit scene tests: run `<out>/bin-asan/test_scene_units.exe` directly (26 min on 2026-12-07; test_units_runner.py's
900 s subprocess cap is too short under ASan). Commands in full: unit-controller.md 22.6.
The same after 5347 (2026-12-07, run 2026-12-08): `bash perf/evidence/5347/gap_5347.sh prep|tests|bench|ship|shipb|rtasan MB` (prep is light: own
copies of the pin's source from 5277's src-b2690b0e with its fingerprint checked, a deps folder of keep/pins-5.5's stubs and
build_all.json with 5277's release-pgo DLL b040f6b4... so that build_server links no DLL, the save copy; the rest in a
plain GAP), bench arms `--warm` vs `--warm --start-clips` (bench_frame lists each first-frame clip the start clips do not
name); the oldpc series `perf/evidence/5347/series5347.sh` (5298's, job name 5347p) with SAVE=C5347-LARGE-T200, 6 jobs
about 82 min; reader `python -X utf8 perf/evidence/5347/firstlive5347.py
<root>/2026120*-*` (adds the controller's parts, prepare, the clips bound, the start-clip warm, embarked rows, the worker's
open and the first frame's lead over the load-screen dismiss). Before arm on one build: `C5_RENDER_UNITS_START_CLIPS=0`.
The GAP's times on 2026-12-08: ship about 12 min, bench 2 min, render ctest plain 7 min, unit scene build and tests 7 min,
the unit scene ASan exe 33 min, the render ctest under MSVC ASan (build and 47 tests) 95 min wall, of it
test_prepare_phases about 40 min and test_evaluate_range about 17 min: start rtasan first, it is the long pole. Never edit
gap_5347.sh while a step of it runs (bash reads the script as it goes): run an edited copy from outside the worktree.
Commands in full: unit-controller.md 23.4.

### 2.9 I want the ASan variants
All use MSVC `cl /fsanitize=address` (LLVM 19's clang-cl ASan runtime crashes at start-up here), go through
`quietlock.py run`, run under a memory cap (`shell/tools/memcap.py`) with a canary that must be caught: shell
`shell\build.cmd asan` (2.2), frame `shell\frame\build.cmd <outdir> asan`, c5render `python render/build.py --asan --test`
(1.6), server render `run_all.py --asan` (2.3), single builders `--asan` (into `<out>/bin-asan`), unit/effects/extras/feed
scripts `--asan` (2.5), proxy scripts by default (`--no-asan` skips), options
`python -I options/test_asan.py [--out DIR]` · `[C]`. Under x86 ASan a fault caught by SEH leaves the frame poisoned
and the next report is false (4855).
One x64 ASan test executable by hand (a render test, `<build tree>/tests/<module>/<name>.exe`): MSVC's runtime
`clang_rt.asan_dynamic-x86_64.dll` is not on PATH outside vcvars, and without it the test cannot start (0xC0000135):
`PATH="/c/Program Files/Microsoft Visual Studio/2022/Community/VC/Tools/MSVC/14.43.34808/bin/Hostx64/x64:$PATH"
python -I tools/testrun/testrun.py -- <build tree>/tests/<module>/<name>.exe` (game-reading tests also want `C5R_GAME_DIR`,
`C5R_EXE`, `C5R_WORK`, 1.6) · or one test through ctest: `python -I render/build.py --asan --test -R "^<name>$"
--build-dir <dir>` · 5216, 2026-12-04 · [test-runs-no-error-boxes.md](test-runs-no-error-boxes.md).
The save-mods pure block under MSVC ASan with a canary (0681, 2026-11-22, `[L]`, ~40 s):
`C5_0681_ASAN=1 python -I -X utf8 server/tests/tools/test_save_mod_mismatch.py`.
The pacing unit under MSVC x86 ASan with the build table's include flags (0718, 2026-11-23, `[L]`, about 1-2 min):
`python -I perf/quietlock/quietlock.py run --who <t> --what "pacing asan" -- python -I -X utf8 server/evidence/0718/asan_pacing_0718.py
--scratch <dir>` -> `asan_pacing: OK` (its canary is caught first).
DLL Lua C functions verbatim from a fork commit, in an MSVC x64 ASan host with stock Lua 5.1.4 (the locked tarball) and
same-shape shims (5475, 2026-12-11, `[L]`, about 1 min, light): `bash server/evidence/5475/run_5475.sh <repo>
C:/c5-64bit-work/<t> <label> <name>=<commit>:<pass|asan> ...` (needs `<t>/fork`, a fork clone with the commits:
`bash server/evidence/5475/mkfork.sh <repo> C:/c5-64bit-work/<t>`; the script opens and closes a desk 0136 plain GAP
and runs under `quietlock.py run --light`; output `<t>/t-<label>.log`, last line `test_checkstack_5475: OK`). Another
function: add its file and header line to `FUNCS` in `test_checkstack_5475.py` and its shim to `HOST_HEAD`.
Code fragments of DLL functions (not whole functions) verbatim from a fork commit in an MSVC x64 ASan host, for a
use-after-free (5478, 2026-12-11, `[L]`, about 1 min, light, no Lua): `bash server/evidence/5478/run_5478.sh <repo>
C:/c5-64bit-work/<t> <label> <name>=<commit>:<pin|fix> ...` (fork clone: `bash server/evidence/5478/mkfork.sh <repo>
C:/c5-64bit-work/<t>`; desk 0136 plain GAP and `quietlock.py run --light` inside; output `<t>/t-<label>.log`, last line
`test_unit_after_kill_5478: OK`). Each fragment is cut from a first-line text to a last-line text with its open braces
closed (`SITES` and `cut()` in `test_unit_after_kill_5478.py`); the shims stand around it in `HOST`.
Whole `case` blocks of DLL functions verbatim from a fork commit in an MSVC x64 host (no ASan), for a logic fix with
expected answers per scenario at pins and fix heads (5495, 2026-12-11, `[L]`, under 10 s, light): `bash
server/evidence/5495/gap_5495.sh C:/c5-64bit-work/<t> test` (fork clone: `server/evidence/5495/mkfork.sh <repo>
C:/c5-64bit-work/<t>`; one desk 0136 plain GAP, `quietlock.py run --light` inside; output `<t>/logs/test.log`, last line
`test_pact_renewal_5495: OK`). `cut_case()` takes `case X:` to the line before the next `case`/`default:` of the same
function, checks the braces balance; the host keeps the real function's local names (`HOST` in
`test_pact_renewal_5495.py`). The same script with `551 548` runs the two fast `--shorten` builds of the heads after it.
One hunk of a large upstream squash taken alone onto a pin, author kept (5498, 2026-12-11, `[C]`, seconds): `bash
server/evidence/5498/pick.sh C:/c5-64bit-work/<t>` cuts the hunk whose body names a text from upstream's own diff of
one file (`git show --format= <sha> -- <file>`), `git apply`s it on a worktree of the pin and commits with `--author`
and `--date` of the upstream commit (no cherry-pick line, D95); `privacy.sh`, `push.sh` as 5495's. Whether a smaller
take is contained in a larger one: `bash server/evidence/5498/with_5459.sh C:/c5-64bit-work/<t>` (`git merge-tree
--write-tree` both ways, merged tree compared with the larger branch's tree). What a Lua C method of the DLL reads off
the stack, evaluated from its source at a commit in the server's Lua (5498, `[L]`, under 5 s, no build, no game):
`python -I -X utf8 server/evidence/5498/isnone_probe_5498.py <keep/pins-5.5/deps-x64-release/stubs/lua51_x64.dll>
<fork clone> <commit>:broken <commit>:fixed` (last line `isnone_probe_5498: OK`; exit 1 when a commit is not as marked).

### 2.10 I want every builder of a shared source (the merge check "all builders of a shared source")
The tests and builders that compile, include or name given files, found mechanically (ticket 0605; the list a carry's
or any product change's acceptance carries):
```
python -I tools/exebuild/compiled_by.py <file> [<file> ...]             # text; --json, --all (every CMake target), --no-partners
PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -m pytest -q -p no:cacheprovider tools/exebuild/tests/test_compiled_by.py
```
Needs nothing built (static: batch/sh command lines, Python path expressions, CMake, `#include`) · about 6-10 s per
call on the workstation (reads every script once), the test 11-25 s · prints three groups: tests that compile it (or
name it: a Python script), partner tests (a small test that compiles it with another product source brings that
source's tests), product and tool builds; a CMake project with more than 8 hits is one summary line (run its ctest:
render `render/build.py --test`, 1.6) · 0605 (2026-11-24) · `[L]` · the tool's docstring (what it does not see) and
`research/02-exe-internals/exe-build-table.md` section 8 step 7. The table below is the hand-made scan it replaces;
keep it as a cross-check.

A change to a file that several builders compile needs a link of each (0598 broke three builders, 2026-11-20). Static
scan of 2026-11-21 (one-off 9080, from main 4e567dc68; CMake trees not covered). A worked all-builders pass:
[unit-combat-server.md](../05-graphics-composition/unit-combat-server.md) 19.2. A worked pass for a change to
`render/src/unitanim/combat.cpp` or `combat.h` (4743, 2026-11-22 08:37-09:12 `[L]`): `C:/c5-64bit-work/0042/w48/allb48.sh <1|2|3>`
(phase 1 render lib + server, about 4 min; phase 2 render ctest, trigger_scene + run_charge_scenes x2 + run_trigger_scenes
x4 + run_turn_scenes, units, extras, unitfeed, routes, emitter, about 19 min; phase 3 render-host, scene bundle,
sceneshot --smoke, recorder, farm, unit shadow, about 11 min), each build through `quietlock run --who <t>`, with
`C5R_GAME_DIR`/`C5R_EXE`/`C5_GAME_DIR` = a game copy outside the pool, `C5_JOB_OWNER`/`C5_POOL_OWNER`/`C5_QUIETLOCK_WHO`
and `PYTEST_DISABLE_PLUGIN_AUTOLOAD=1` (the script is in a scratch folder: copy it).
A CombatParams switch with A / B / OFF arms (5130, 5350, 5356; in git): `server/evidence/0042/5356/allb5356.sh <phase>
<worktree>` (phases ff, fb, ab, 2, r, a, x, post, ra in its header; env OUT, ALLB, MSRC, OSRC, MBASE, DBF, WHO; run a
copy with CR stripped: `tr -d '\r' < allb5356.sh > run.sh`; `SIDES="B OFF"` reruns only those runner arms after a code
change). Below-normal priority for the whole chain from Git Bash: `MSYS_NO_PATHCONV=1 cmd.exe /c "start /b /belownormal
/wait bash <wrapper> <phases>"` (children inherit the class). Times on the workstation 2026-12-08 (trees on F:): ff+fb
2 min, ab 2 min, phase 2 21 min (render ctest 10 min), r 26 min, a about 15 min (5356). 5190's copy:
`server/evidence/0042/5190/allb5190.sh` (knob tag `5190-knob`). A type 2 foot fight's strikes, waves and phases against
stock's 24 recorded fights (5190, 2026-12-08, `[C]`): `bash server/evidence/0042/5190/cal5190.sh <trigger_scene.exe>
<out> <tag>` through quietlock run (288 runs, about 6-8 min on the workstation; summary, tl and cmp files in `<out>`).
Trap: never edit a dev script while a copy of it runs from the same file (bash reads it as it runs; 5190 lost a build
chain to it): run a copy. allb5190.sh: `SKIP="<step> ..."` resumes a phase past steps that passed; `CLINE_F=30` lowers
the C: stop line for trees on F: (MC #36586: 30-43 GB allowed then). Trap: a dev loop that builds only test_combat
misses the other combat binaries (5190's h3 / n1 failed first in the builders' phase 2): build and run
`c5r_unitanim_test_combat_special`, `_controller`, `_kinds` and `_live` as well. Trap: MSVC's ASan build compiles the
tests with /W4 /WX where the Release (clang-cl) build does not warn (C4244 on a `std::pair<int32_t, int32_t>` passed for a
`uint16_t` key): cast in the test. Trap: a desk waiter must match a post whose text OPENS with the cue ('RULE A END 5196')
by its author, never a quote of the cue inside the MC's grant (5190's first piece started early on it).
5276's copy (2026-12-08): `server/evidence/0042/5276/allb5276.sh` (knob tag `5276-knob`; fb also builds and runs
`c5r_unitanim_test_combat_special`, `_controller`, `_kinds`, `_live`; phase `dev` builds trigger_scene A and B and runs
`fights5276.sh ... scout` on both; phase `s` runs `fights5276.sh` scout and census and `fights5183.sh` on A, B and OFF with
`land5276.py`, A-OFF and A-B file for file, `$OUT/scout/summary.txt`). The per-strike landing of a charge attack (1140) in
trigger_scene dumps: `python -I server/evidence/0042/5276/land5276.py <runs dir> [case prefix ...]` (start -> own landing
per side, landings after the striker's death). 5377's copy (2026-12-09): `server/evidence/0042/5377/allb5377.sh` (knob
tag `5377-knob`; phase `dev` builds trigger_scene B and A and runs walk5130.sh on both with `walk5377.py` (the riders'
picks per run against stock's), cnt5350.py and walk5356.py; no phase s; phase r adds walk5377.py per arm). Times on the
workstation 2026-12-09 (trees on F:, sources on C:): ff+fb+dev 8 min, fb+ab+2 21 min (render ctest 584 s), r 19 min.
Stock's ride picks and killers from the four Knight sampler records: `bash server/evidence/0042/5377/run5377.sh` (writes
pick-stock.txt, seconds); stock's dying-to-removal: `removal5377.py` (usage in its header). 5396's copy (2026-12-10):
`server/evidence/0042/5396/allb5396.sh` (knob tag `5396-knob`; phase `dev` also runs rs5188.sh at `--product` on 5188's
cases-live.txt, 288 runs, on A and B, with `land5396.py` (a struck striker's hits: before / in the step / after its
death / never) and strikes5188.py rs; phase s adds the set `f5188`); its source trees by `prep5396.sh` (MBASE, BCOMMIT,
MSRC, OSRC: git archive of main and of the branch with the default flipped, seconds) and the whole chain by
`run5396.sh <phases>` (exports OUT, ALLB, DBF, MSRC, OSRC, CLINE_F=30 and RULEA_WAIT = desk_slots --kind GAP --plain,
so every step waits while the desk is not clear; strips CR from a copy; run under `cmd.exe /c "start /b /belownormal
/wait bash ..."` from the worktree). Times 2026-12-10 (trees on F:): ff 1 min, fb 2 min, dev 21 min (288 runs about
6.5 min an arm). Stock's struck strikers from a raw simfig5188.py record: `events5396.py SIM --labels CASES --rows`
(own hit moment per strike against the target side's events), `deep5396.py`, `req5396.py`; from the derived strike
tables: `struck5396.py`, `mutual5396.py` (all seconds; usage in their headers). Trap: `wait_for.py --from-start --fail
STOPPED` on a summary file that holds an older run's STOPPED line ends at once; use `--new-only` or a pattern of this run.
A worktree-isolated agent
whose worktree path holds `GitHub`: put the below-normal start (`cmd.exe /c "start /b /belownormal /wait bash ..."`) in a
wrapper script that takes the worktree from `pwd -W`, and run that from the worktree (the guard refuses the compound
command with the path in it). Trap (5276, 2026-12-08 19:16-19:24): `git archive | tar -x` of the whole
repository onto `F:/c5-64bit-work/<t>/` extracted about 2 files a second (1,006 of 28,979 files in 8 min); onto C: it took
18 s for 21,654 files. Put MSRC on C: (`render deps ipc models options server perf tools exebuild shell proxy
CMakeLists.txt` are enough for ff and trigger_scene A, about 330 MB; without `exebuild` render/build.py stops at
emit_header with "no table of build 4390913 for this checkout's catalogue (hash e3b0c44298fc1c14)", the hash of an empty
catalogue; without `shell` c5render's landmarks and particle sources miss `shell_model_tap.h` and
`shell/common/fork_programs.h`) and keep only the build trees on F:.
A type 2 foot fight's live look on the 5.4.8 product (5190, 2026-12-08): `FORK=<fork clone> bash
server/evidence/0042/5190/build5190.sh src|server|shell|layout` (work folder F:/c5-64bit-work/5190/live), then per phase
`bash server/evidence/0042/5190/live5190.sh <inst> claim|stamp|snap take|chain TAG|read TAG|snap restore|release`
(run5190.py's session S5190p: twelve fresh Swordsman-on-Spearman fights, arm p --evidence, Run -> End per fight in
`out-p-<tag>/verdict-4779.json` cases[*].fights[*].length, 37 min on c5h-b). Trap (D366): run_4779's kit wants
`bin/server.exe` in the layout (run_4757) while main builds `VP64Server.exe`: run `build5190.sh oldname` after `layout`
(the same bytes under the old name; provision.py lays it as VP64Server.exe in the instance) and use a tree with 5190's
run_3306 / run_3308 fix (they accept either name in VP64). A struck striker's one-step 1600 in a live controller timeline:
`python -I -X utf8 server/evidence/0042/5190/struck5190.py <big>/anim-<S>-<tag>/server.c5anim [--wall]`. Abbreviations:
5398's copy (2026-12-12): `server/evidence/0042/5398/allb5398.sh` (knob tag `5398-knob`; driven by `dev5398.sh` with RULEA_WAIT = desk_slots --kind GAP; phase r adds `rech5398.py`: the attacker's re-charges per runner A/B/OFF from steps.csv and trigger logs). Times 2026-12-12 (trees on C:): ff 1 min, fb 2, dev 3, ab 2, 2 22 (ctest 632 s), x 16, a 40 (units ASan 33 min), r 24. Stock's whole-unit ride marks: `bash server/evidence/0042/5398/run5398.sh` (rules-stock.txt and prod-stock.txt, seconds).
5399's copy (2026-12-12): server/evidence/0042/5399/allb5399.sh phase acc (DBF=<db copy>; MSRC from src5399.sh <commit> <dir>; ACC_MORE="<seeds>" adds seeds; dev5399.sh runs it below normal with the desk guard): trigger_scene of main, walk5130.sh, walk5399.py <walk dir> [--per-figure] (each dead figure's death request -> removal and its clip, the last removal, End - last removal, the gate per fight, each side's last step), --clip-times; about 7 min for 240 runs. Stock's death clips and tails: python -I -X utf8 server/evidence/0042/5399/stock5399.py (seconds). Trap: the Knight's DeathA (1200) is its LONG clip (1.533 against DeathB 0.933), the Spearman's DeathA its short one; walk5130.sh's four arms of a seed draw the same controller stream, so its 12 runs are 3 independent draws.
5517's copy (2026-12-12): gate `python -I -X utf8 render/evidence/0042/5517/rows5517.py` (rules5398's slot-table row on the per-fight table); model `FORMATIONS=<UnitFormations.xml> bash render/evidence/0042/5517/run5517.sh`; GAP `bash render/evidence/0042/5517/src5517.sh`, then `MBASE=<main> PHASES="ff fb dev ab 2 x a r" bash render/evidence/0042/5517/dev5517.sh` (`DESK_IGNORE=<entry id>` on an MC order); rule A `DESK_CHECK="desk_slots.py --kind RULEA ... --after-start <START>" PHASES=ra`.
- **R13** = `server/build_server.py`, `server/tests/extras/units/build_units_extras_tests.py`,
  `server/tests/render/build_render_tests.py`, `server/tests/render/farmfields/test_farmfields_build.py`,
  `server/tests/render/forest/test_forest_build.py`, `server/tests/render/fow/test_fow_build.py`,
  `server/tests/render/overlay/test_scene_build.py`, `server/tests/render/scenebundle/build_scenebundle_tests.py`,
  `server/tests/render/shadow/build_scene_shadow.py`, `server/tests/render/test_render_host.py`,
  `server/tests/units/build_units_tests.py`, `server/tools/sceneshot/build_sceneshot.py`,
  `server/tools/unitfeed/build_unitfeed.py`.
- **U6** = `server/build_server.py`, `server/tests/extras/units/build_units_extras_tests.py`,
  `server/tests/render/scenebundle/build_scenebundle_tests.py`, `server/tests/units/build_units_tests.py`,
  `server/tools/sceneshot/build_sceneshot.py`, `server/tools/unitfeed/build_unitfeed.py`.
5519 (2026-12-12): route S's phase-4 death per rider fight, A/B/OFF on --product: `DBF=<db copy> bash render/evidence/0042/5519/prod5519.sh <A trigger_scene.exe> <B> <OFF> <out dir>` (56 fights per arm, quietlock run per launch); readers `python -I -X utf8 render/evidence/0042/5519/p4walk5519.py <dir> [--cmp <A dir> <B dir>]` (phase-4 death, first arrival by step, same-step ride starts, striker distance, 1120/1140 after the first strike) and `s2chk5519.py <A dir> <B dir>` (the old spare's S2 run, walk home).
5601 (2026-12-15): route S rider marks without an attacker planned death (5518's switch, 18.124) on the install's art: python -I perf/quietlock/quietlock.py run --who <t> --what "rider marks" -- python -I -X utf8 server/tests/effects/run_rider_marks_scenes.py --exe <ts>/bin/trigger_scene.exe --game <render_game_dir> --db <db copy> --work <dir> [--exe-base <base ts>/bin/trigger_scene.exe] [--expect-fail] [--seeds 1,2,3] [--cases rm_kn_sc,rm_kn_sp,rm_ctl,rm_kill] [--modes tool,product] [--csv OUT.csv] (cases rm_kn_sc and rm_kn_sp take the path: every planned death marked, no phase-4 death; rm_ctl and rm_kill do not read the switch; --expect-fail on a build before 5518 or with the default false; --exe-base: controls byte-equal, path cases differ; prints RESULT PASS|FAIL n/m); A/B/OFF: bash render/evidence/0042/5601/src5601.sh <A> <OFF base> <dir>, then GAP_START=<id> PHASES="b r" bash render/evidence/0042/5601/dev5601.sh. (2026-12-15: each trigger_scene build about 70 s, one runner arm about 30 s, with --exe-base about 50 s; the whole A/B/OFF GAP 8 min.)
5508's copy (2026-12-14): GAP part 1 `MBASE=<main> BR=<branch commit> bash <CR-stripped copy of server/evidence/0042/5508/p1_5508.sh> <worktree> src ff bt ts mea` (mea5187 --product on main and branch, both geometries); per-run walks `python -I -X utf8 server/evidence/0042/5508/lw5508.py <runs A> <runs B>`; after-end walkers `python -I -X utf8 server/evidence/0042/5508/after5508.py <runs> [--turned]`; GAP part 2 `bash server/evidence/0042/5508/src5508.sh <main> <branch> <dir>` then `MBASE=<main> GAP_START=<START id> PHASES="ff fb dev ab 2 x a r p" bash server/evidence/0042/5508/dev5508.sh`; rule A `MBASE=<main> DESK_CHECK="python -I tools/queue/desk_slots.py --kind 'RULE A' ... --after-start <START>" PHASES=ra bash server/evidence/0042/5508/dev5508.sh`. Times 2026-12-14: part 1 30 min (ts 4, mea 2 x 2 geometries 20); part 2 ff 1, fb 2, dev 3, ab 2, 2 21 (ctest 587 s), x 17, a 44 (units ASan 35 min), r 25, p 11; rule A 44 (render-host 18 min, offline-equals-live 10 min). Note: DESK_CHECK must spell the kind RULEA (one word): "--kind 'RULE A'" inside the variable splits into two words and pauses forever
5561 (2026-12-14): GAP part 1 `MBASE=<main> BR=<branch commit> bash <CR-stripped copy of server/evidence/0042/5561/gap1_5561.sh> <worktree>` (failing first, branch test, main / branch / probe (a) trigger_scene from `PROBE=<main's combat.cpp with p1/probe-a.diff applied>`, mea5187 --product both geometries, readers); part 2 `bash <CR-stripped src5561.sh> <main> <head> <scratch>` then `MBASE=<main> GAP_START=<START id> PHASES="fb 2 ab p r a x" bash server/evidence/0042/5561/dev5561.sh`; readers over a run folder: `target5561.py <runs>/sw-*`, `mind5561.py server/evidence/0042/5561 <runs>/sw-*`, `abcmp5561.py <rs A.tsv> <rs B.tsv> [--stock server/evidence/0042/5184/st-live.tsv]`, `trig5561.py <A runner dir> <B runner dir>`.

Route S runners and formation seeds (5520, 2026-12-13, `[C]`): `run_type2_scenes.py` and `run_charge_scenes.py` lay each stock record's formation seeds by default; `--formation-seed-0` gives the lines before 5520 (needed with a `trigger_scene` built before 5520); `walk5130.sh` the same with `FSEEDS=0`. `trigger_scene --attacker-formation-seed N --defender-formation-seed N` (default 0).

| Shared source | Builders |
|---|---|
| `server/src/render/srv_render_common.cpp` | R13 + `server/tests/render/cities/build_models_tests.py`, `cut_tap/build_cut_tap_tests.py`, `decal/build_decal_tests.py`, `ice/build_ice_tests.py`, `overlay/test_reader_build.py`, `shadow/build_shadow_tests.py`, `shadow/build_unit_shadow.py`, `water/build_water_tests.py` (21) |
| `options/src/vp64_options.cpp` | R13 minus `test_render_host.py`, + `proxy/build_proxy.py`, `proxy/tests/options_boot/test_options_boot.py`, `proxy/tools/test_proxy_rt.py`, `server/tests/extras/run_extras_test.py`, `server/tests/defer_ai_diplomacy/run_defer_ai_diplomacy_test.py`, `server/tests/hidden_embark/run_hidden_embark_test.py`, `shell/build.cmd` (19) |
| `server/src/feed/srv_feed.cpp` | R13 minus `test_render_host.py`, + `server/tests/feed/run_feed_test.py`, `run_remote_feed_test.py`, `run_render_events_test.py`, `run_ui_record_test.py`, `server/tests/render/cities/build_models_tests.py` (17) |
| `server/src/render/srv_cut_tap.cpp` | R13 + `server/tests/extras/run_extras_test.py`, `server/tests/render/cut_tap/build_cut_tap_tests.py` (15) |
| `server/src/render/srv_liveterrain_exefield.cpp` | R13 + `server/tests/render/liveterrain/exe_field/test_exefield_build.py`, `liveterrain/test_liveterrain_build.py` (15) |
| `srv_decal_tap.cpp`, `srv_ice_tap.cpp`, `srv_overlay_tap.cpp`, `srv_shadow_tap.cpp`, `srv_unit_shadow.cpp`, `srv_water_tap.cpp` (all `server/src/render/`) | R13 + that tap's own test builder (`decal/build_decal_tests.py`, `ice/build_ice_tests.py`, `overlay/test_reader_build.py`, `shadow/build_shadow_tests.py`, `shadow/build_unit_shadow.py`, `water/build_water_tests.py`) (14) |
| `srv_liveterrain.cpp`, `srv_liveterrain_c5r.cpp`, `srv_liveterrain_icewaves.cpp`, `srv_liveterrain_derived.cpp`, `srv_liveterrain_pages.cpp` | R13 + the matching `server/tests/render/liveterrain/` builder (`test_liveterrain_build.py`, `derived/test_derived_build.py`, `pages/test_pages_build.py`) (14) |
| the rest of `server/src/render/` (`srv_render_host.cpp`, `srv_scene_bundle.cpp`, `srv_scene_recorder.cpp`, `srv_farmfields.cpp`, `srv_fow_*`, `srv_water_scene.cpp`, ...) | R13 (13) |
| `server/src/render/srv_adapter_pick.h` (header, ticket 5566; only srv_render_host.cpp includes it) | R13 + `server/tests/render/adapterpick/build_adapterpick_test.py` (14) |
| `shell/frame/ring_sink.cpp` | R13 minus `test_render_host.py`, + `shell/frame/build.cmd` (13) |
| `server/src/units/srv_units_fights.cpp` | U6 + `server/tests/effects/build_trigger_scene.py`, `run_effect_routes_test.py`, `run_trigger_emitter_test.py`, `server/tests/units/run_units_fights_test.py` (10) |
| `server/src/effects/srv_trigger_emitter.cpp`, `srv_trigger_logsink.cpp` | U6 + `build_trigger_scene.py`, `run_effect_routes_test.py`, `run_trigger_emitter_test.py` (9) |
| `server/src/effects/srv_effect_routes.cpp` | U6 + `build_trigger_scene.py`, `run_effect_routes_test.py` (8) |
| `server/src/effects/srv_fight_geometry.cpp`, `srv_trigger_tap.cpp` | U6 + `build_trigger_scene.py` (7) |
| `server/src/units/srv_units_queue.cpp`, `_records.cpp`, `_seed.cpp` | U6 + the matching `server/tests/units/run_units_*_test.py` (7) |
| `srv_trigger_stream.cpp`, `srv_units_anim.cpp`, `srv_units_core.cpp`, `srv_units_mode.cpp`, `srv_units_scene.cpp` | U6 (6) |
| `server/src/units/srv_units_scene.h` (header) | U6 + `server/tests/effects/build_trigger_scene.py` (trigger_scene `--product` includes it, 5185) |
| `render/src/common/status.cpp` | `run_trigger_emitter_test.py`, `run_extras_test.py`, `cities/build_models_tests.py`, `cut_tap/build_cut_tap_tests.py`, `decal/build_decal_tests.py`, `ice/build_ice_tests.py`, the three `liveterrain/` builders (9) |
| `ipc/src/marshal.cpp` | `proxy/build_proxy.py`, `proxy/tests/inout/test_inout.py`, `proxy/tools/test_proxy_rt.py`, `server/build_server.py`, `server/tests/run_rt_ring_test.py` (5) |
| `ipc/src/channel.cpp`, `common.cpp`, `endpoint.cpp`, `ring.cpp`, `wait.cpp` | `proxy/build_proxy.py`, `proxy/tools/test_proxy_rt.py`, `server/build_server.py` (3) |
| `server/src/render/cities/srv_models_mode.cpp`, `landmarks/srv_model_geom.cpp`, `srv_model_tap.cpp`, `srv_models_scene.cpp` | `server/build_server.py`, `cities/build_models_tests.py`, `scenebundle/build_scenebundle_tests.py`, `test_render_host.py`, `build_sceneshot.py` (5; `srv_model_layer_c5r.cpp` the same without `build_models_tests.py`) |
| `shell/composite/farm_guard.cpp` | `proxy/build_proxy.py`, `proxy/tests/test_farm_guard_proxy.py`, `shell/build.cmd` (3) |
| `server/src/extras/*.cpp` | `server/build_server.py`, `server/tests/extras/run_extras_test.py`, `build_sceneshot.py` (3); `server/src/extras/units/*.cpp`: `server/build_server.py`, `build_units_extras_tests.py`, `build_sceneshot.py` (3) |
| `proxy/src/proxy_combat_hold.cpp`, `proxy_effect_player.cpp`, `proxy_sound_exec.cpp` | `proxy/build_proxy.py`, its own `proxy/tests/<name>/test_<name>.py`, `proxy/tests/route_s/test_route_s.py` (3) |
| `proxy/src/proxy_rt.cpp`, `proxy_session.cpp`, `proxy_shell.cpp`, `proxy_update.cpp`, `proxy_queue_guard.cpp`, `proxy_pacing.cpp`, ... | `proxy/build_proxy.py`, `proxy/tools/test_proxy_rt.py` (2) |
| a `server/src/` file with its own `server/tests/*/run_*_test.py` (`srv_rt.cpp`, `srv_vfs.cpp`, `srv_crashdump.cpp`, `srv_hidden_embark.cpp`, `srv_main.cpp`, `remote/*.cpp`, `srv_guard.cpp`) | `server/build_server.py` + that test (2-3) |
| `render/src/**`, `models/**` (CMake) | every builder that links `c5render.lib` or `c5r_models.lib`: R13, U6, the `server/tests/render/*` builders, `build_trigger_scene.py`, `run_effect_routes_test.py`, `run_all.py`, `shell/build.cmd` |

TRAP: `build_trigger_scene.py --asan` on main needs `CL=-wd4456` in `<out>/vcvars-env.json` (the builder runs cl in
that cached environment; `/wd4456` passed from MSYS becomes a path) · 0796 W178 (2026-11-26) · `[L]`. Still so on
main bedb3fa30: the file exists only after a first (failing) try, then the second build passes · 5121 W232 (2026-12-03) ·
`[L]`. `server/tests/extras/units/build_units_extras_tests.py` has no `--asan` option (it refuses the argument): the
extras have no ASan arm · 5121 W232 (2026-12-03) · `[L]`.

Each builder links with `python -I <builder> --out <dir> [--asan] [--c5render <dir>]` through `quietlock.py run` · `[C]`
(static scan, NOT VERIFIED by a link today).

A worked pass for a change to `server/src/render/srv_render_scene.cpp` with `server/src/extras/srv_extras.h` and `server/src/extras/srv_extras.cpp`
(mc-red, 2026-11-22 09:56-10:33 `[L]`, every build through `quietlock.py run --who <t>`, `C5R_GAME_DIR`/`C5R_EXE`/`C5_GAME_DIR` = a
4390913 copy outside the pool, `C5_SCENE_ASSET_ROOT` unset for the builders): (1) `run_all.py ... --only fow-scene --only
overlay-scene` (6 min); (2) `run_all.py ... --only render-host --only shadow-ice-scene --only water-scene --only forest-scene
--only scenebundle-programs --only scenebundle-py` (builds rt, shadow, water, forest, sb; 30 min); (3) `server/build_server.py`
(as in the pass above, 167 s), `build_units_tests.py` + `test_scene_units.exe`, `build_units_extras_tests.py` +
`test_units_extras.exe`, `server/tests/extras/run_extras_test.py --out <dir>`, `build_unitfeed.py`,
`farmfields/test_farmfields_build.py` (each `--c5render <a run_all out>/rt/c5render`; 8 min together),
`server/tests/effects/build_trigger_scene.py` (the header reaches it through `srv_units_scene.cpp`), and
`build_sceneshot.py --c5render <(2)'s out>/rt/c5render --common-objs <(2)'s out>/sb/obj/common --smoke`. Two `run_all.py`
runs may go side by side with the builders: the lock queues the builds. Do not edit the worktree while a run_all build step
runs: it compiles the files as they are when it reaches them (a mid-build edit spoiled mc-red's first "before" run); stop a
run with a `<out>/STOP` file, it ends after the current step.

A worked pass for a change to `render/src/liveterrain/`, `server/src/render/srv_liveterrain*.cpp` and
`server/src/remote/srv_remote_feed.cpp` (epic 0615's second request, `[L]` 2026-11-21 21:46-22:00, LINKS9 OK in 15 min on
a busy workstation; each line through `python -I perf/quietlock/quietlock.py run --who <t> --what "<step>" -- ...`, one
after the other; `GAME` = an install outside the pool, `W` = your link folder on C:):
```
export C5R_GAME_DIR="$GAME" PYTEST_DISABLE_PLUGIN_AUTOLOAD=1
python -I render/build.py --test --build-dir "$W/render" --game-dir "$GAME"          # render ctest whole (108 tests)
python -I server/tests/units/build_units_tests.py --out "$W/units" --c5render "$W/render"
python -I server/tools/unitfeed/build_unitfeed.py --out "$W/unitfeed" --c5render "$W/render"
python -I server/tests/render/farmfields/test_farmfields_build.py --out "$W/farm" --c5render "$W/render"
python -I server/tests/render/liveterrain/test_liveterrain_build.py --out "$W/lt"
C5_LIVETERRAIN_BUILD="$W/lt" python -I -m pytest -q -p no:cacheprovider server/tests/render/liveterrain/test_liveterrain.py server/tests/render/liveterrain/test_icewaves.py
python -I server/tests/render/liveterrain/derived/test_derived_build.py --out "$W/derived" --c5render "$W/render"
C5_4904_DERIVED_BUILD="$W/derived" python -I -m pytest -q -p no:cacheprovider server/tests/render/liveterrain/derived/test_derived.py
python -I server/tests/render/liveterrain/exe_field/test_exefield_build.py --out "$W/ef"
C5_EXEFIELD_BUILD="$W/ef" python -I -m pytest -q -p no:cacheprovider server/tests/render/liveterrain/exe_field/test_exefield.py
python -I server/tests/render/liveterrain/pages/test_pages_build.py --out "$W/pages"
C5_0587_PAGES_BUILD="$W/pages" python -I -m pytest -q -p no:cacheprovider server/tests/render/liveterrain/pages/test_pages.py
python -I server/tests/feed/run_remote_feed_test.py --out "$W/feed"                   # srv_remote_feed.cpp
python -I -X utf8 server/build_server.py --src <src> --deps <deps> --config release --out "$W/srv"
C5_SHELL_BUILD="$(cygpath -w $W/shell)" cmd //c "shell\\build.cmd"
python -I -m pytest -q -p no:cacheprovider tools/harness/tests/test_safety_static.py
```
The 0.1b pins' `<src>`/`<deps>` were the kept copies under `C:/c5-64bit-work/keep/pins-0.1b/` · the script of that pass
(with a no-new-step cut time) is `C:/c5-64bit-work/0615/lead9/links9.sh`, outside git · 0615 (2026-11-21) · `[L]`.

A change to `server/src/remote/srv_remote_feed.cpp` or `srv_remote_objects.cpp` alone has two builders: the remote feed
test and the server build. TRAP (0907, 2026-11-29 `[L]`): `run_remote_feed_test.py` without `--src` takes `git archive`
of `deps/dll.lock`'s commit from the default fork clone, and that clone does not hold main's pin ac472986a (exit 2, "not a
tree object"): pass `--src <a fork tree>`, e.g. the 8459e414d git copy of `server/evidence/0907/build_0907.sh src`.
*5173, 2026-12-03 `[L]`: at the pin d351d20b3 the default works with no `--src`/`--fork` (it archives from
the default x64 fork clone, `tools/x64-dll/build.py` DEFAULT_SRC): `python -I perf/quietlock/quietlock.py run --who <t> --what "remote
feed test" -- python -I server/tests/feed/run_remote_feed_test.py --out <dir>`, about 1 min, 385 checks. Failing-first
against main's file (swap it in, run, `git checkout` it back; the file committed first): `bash
server/evidence/5173/failfirst_feed.sh`; the same for `render/src/extras/roads.cpp` and `c5r_extras_roads`:
`bash server/evidence/5173/failfirst.sh` (about 2 x 4 min). Do not edit the swapped file while either runs.*
`bash server/evidence/0907/tests_0907.sh plain|asan` (about 1 min plain, a few min with `--asan`) and `bash
server/evidence/0907/build_0907.sh server` (server.exe at 8459e414d for a swap into 0.1b5h2, `--unlocked`, about 3 min) ·
0907 (2026-11-29) · `[L]`.

---------------------------------------------------------------------------------------------------------------------
From Git Bash, shell/build.cmd through quietlock (4940, 2026-11-23, `[L]`): `MSYS_NO_PATHCONV=1 C5_SHELL_BUILD=<win dir> python -I
perf/quietlock/quietlock.py run --who <t> --what ... -- cmd /c "shell\build.cmd"`. Trap: the `cmd //c` form under quietlock opens
an interactive cmd that exits 0 WITHOUT building.
Trap (5050 W74, 2026-11-22, `[L]`): never edit a bash script while it runs in the background; bash reads the file as it goes.
Trap (0681, MC review 2026-11-22, `[L]`): a scan of build_server.py's source list misses test builders. Search every test script
for the changed file's name: `test_exe_crash_report.py` and `test_dll_fatal_report.py` compile `srv_exe_crash.cpp` on their own;
from Git Bash they need `C:/Program Files (x86)/Microsoft Visual Studio/Installer` on PATH for vswhere.
Every builder and rule A after a change to `server/src/units/srv_units_scene.{h,cpp}` or `render/src/extras/units/` (4983,
2026-11-23, `[L]`, ~100 min): `bash server/evidence/0455/4983/allb_4983.sh 1|2|3`.
A log-line-only change in `srv_units_scene.cpp` (no header, no option; 5364, 2026-12-08, `[L]`, plain GAP, phases rl+ff+u
in 8 min): `bash <copy>/allb5364.sh rl|ff|u|asan <worktree>` (`server/evidence/0042/5364/`): the render Release lib (74 s),
a failing-first units build from a `git archive` of the test-only commit (`FFWT`), then `build_units_tests.py --c5render`
(45 s) + `test_scene_units.exe <case>` and every case (183 s, 188 cases), `build_units_extras_tests.py` + run (16 cases),
`build_trigger_scene.py`; asan: `build_units_tests.py --asan` (own ASan c5render) and the cases under `memcap.py --mb 8192`.
For `server/src/units/srv_units_anim.{h,cpp}` with `srv_units_scene.cpp` (0685, 2026-11-24, `[L]`, phases 1-2 in 30 min, the
render ctest 11 min of it): `bash server/evidence/0685/allb0685.sh 1|2|3|4` (4983's phases plus 4: the units tests under
ASan with their own ASan c5render). Run the units exe directly too, `C5R_GAME_DIR=<install> C5R_EXE=<install>/CivilizationV_DX11.exe
<W>/units/bin/test_scene_units.exe [case ...]` (no case: every case; the pytest wrapper hides which case failed).
Trap (0795, 2026-11-26, `[L]`): under load the ASan build (`bin-asan`, 108 cases) runs past the wrapper's 900-s subprocess
timeout (`test_every_case_passes` fails with TimeoutExpired, no case named); run it directly under
`python -I shell/tools/memcap.py --mb 8192 -- <W>/units-asan/bin-asan/test_scene_units.exe` through `quietlock.py run`
(about 17 min, peak 1.6 GB; `server/evidence/0795/allb0795.sh` phase 4 is the wrapper form).
Trap (0685, 2026-11-24, `[L]`): two tests fail now and then under builder load, on code nobody changed: render ctest
`c5r_bakeresidency_test` (`visible_first_then_rings_and_gray_counter`: `bakes` 2 expected, or other timing checks; 3 of 3
alone passed, `C5R_EXE` set) and `test_scene_units feed_out_of_order` (`live_feed_no_race` drew 1 batch, needs 2; 1 of 6 full
runs). Re-run them alone before calling a change red; unit-combat-server.md 18.29.1 (5057, 2026-11-23) saw both.
Trap (5052 T, 2026-11-23, `[L]`): `test_scene_units --asan` needs its own ASan c5render: `build_units_tests.py --out DIR --asan`
WITHOUT `--c5render` (with the plain render lib the link fails LNK2038 annotate_string/annotate_vector). `srv_units_scene.h`
reaches every render unit through `srv_render_scene.h`: a change there needs the R13 builders and `build_trigger_scene.py`.
A worked builder pass for a default change in `combat.h` + `srv_units_*.h` + `srv_render_host.cpp` (4743 W81, 2026-11-23, `[L]`,
about 1 h 50 min on a busy workstation): `server/evidence/0042/4743/w81/scripts/allb81.sh <b|q|t|r|1|2|3|lw|sh|a>`, `allb81e.sh e`
(like-for-like identity), `allb81f.sh f1-f3` after a merge. Trap: the `--exe-base` arms of run_phase_scenes (`--expect-fail`),
run_names_scenes and walk/reform/city need a base from before their own knob's default change; against today's main they compare
main with main: compare the branch with `--no-4743` against main with `cmp_logs.py` instead. Trap: unitfeed's
`test_replay_one_command` (since 5052 T) needs `C5R_EXE`; its pytest needs `UNITFEED_BIN` and `C5_UNITS_DB`. Trap: a Python edit of
a `.sh` written through a bash here-document can leave a literal backslash-n: run `bash -n` and grep the new line.
Every builder after a change to `srv_units_core`, `srv_units_scene` or the units extras (4986, 2026-11-23, `[L]`): `bash
server/evidence/0455/4986/allb_4986.sh 1|2|3|4`.
A new units extra with an `[Extras]` row (4987, 2026-11-29, `[L]`): `bash server/evidence/0455/4987/allb_4987.sh 1|2a|2b|3`
from the worktree root (1 = build_server on main's pin `ac472986a` from copies of a source tree at the pin and of 0914's deps
in `F:/c5-64bit-work/<t>/`, 718 s; 2a = the six units-extras tests + `test_options` x86/x64 + the installer's
`test_options_schema.py`, 10 min; 2b = the other builders of `vp64_options.cpp`; 3 = rule A on the C: library copy; `ux TEST...`
reruns tests). A new option id also moves `test_options_schema.py`'s pin of the last ids and `test_units_extras`'
`null_factory` line count. A live rebase (or any Lua-ordered move) on a mods55 instance:
`bash server/evidence/0455/4987/live_4987.sh shell|claim|begin|aside|prep|run TAG|end` with `rebase_4987.py fly` (Quick
Movement off by `Network.SendGameOptions`; TRAP `[L]`: the scenario runner's `quiet.lua` calls `FinishMoves()` on every unit,
so give a unit `SetMoves(MaxMoves())` before a Lua `RebaseAt` / move, else it returns false; a PrintWindow capture takes
2-3 s on a busy workstation, so a flight under 2 s is caught only at its start) · about 5 min a run.
A change to the fight clock, the units feed or scene and the render host together, with a new option id (4988, 2026-12-01,
`[L]`): `bash server/evidence/0455/4988/allb_4988.sh 1|2a|2b|3` from the worktree root. 1 = build_server release on
main's pin `126d6de1a` from copies, in `C:/c5-64bit-work/<t>/pin/`, of 0981's `src-x64-126d6de1a` and its `deps-pgo3`
(the beta 6 take's build_all output at that commit; no LTO link of your own). It took 127 s, with the proxy, and
`C5_RELEASE_TEST_DB` set as 1.3 says. 2a = the fight clock (plain + ASan), test_options x86/x64, the schema test, and the
trigger emitter, effect routes and trigger scene builders of `srv_units_fights.cpp`: 2.5 min. 2b = the other builders:
26 min. 3 = rule A. TRAP `[L]`: a copy of another ticket's allb script still names that ticket's folders. Run it
only after the first edit, never right after `cp` (a phase-1 run of 4987's copy wrote into F:/c5-64bit-work/4987/allb).
TRAP `[L]`: `deps/dll.lock` moved from `ac472986a` to `126d6de1a` (main 0793258100), so 4987's pin copies are refused.
Live air fights (an air strike, a far one, an interception by a city state's AA gun, a Nuclear Missile) with Quick Combat
off, and the EXE's hold per fight from the proxy's `combat hold: drop id N by OwnerEnd after X ms`: `bash
server/evidence/0455/4988/live_4988.sh shell|claim|begin|prep|run cap<N>|off|end` on a mods55 instance (lay.py lays the
mods form only), `air_4988.py fights` / `spans --cap N`.
A units extra that draws particles of its own (an extras particle scene beside 4790's), with a new option id (4989,
2026-12-08/09, `[L]`: GAPs 20:38-21:05 and 21:27-22:35, rule A 23:18-00:04, live 00:58-01:25): `bash server/evidence/0455/4989/gap_4989.sh` from the
worktree root = `allb_4989.sh render ff 2a opt 2b 4` with `desk_slots.py --kind GAP --plain` read before each phase (exit 3:
stop); build trees under `F:/c5-64bit-work/4989/allb`. render = `render/build.py --build-dir <W>/render --target c5render`
(the folder build_server lays into `<out>/render`), the `--c5render` of every test phase, so the tests need no DLL pin;
1 = build_server release, only with `GAP_PHASES` naming it and `C5_4989_SRC` / `C5_4989_DEPS` set to pin folders at
`deps/dll.lock` (TRAP 2026-12-08 `[C]` from `tools/x64-dll/build.py` resolve_src: the lock moved to 077dc9808 at 17:38
(5381 step 0), so the shared b2690b0e1 folders of 1.1 are refused as `--src`; a plain copy must match the lock's
fingerprint); ff = failing-first on a `git archive` copy on C: (`C:/c5-64bit-work/4989/ff-src`, with
`deps/local-settings.ini` copied in) edited by `stub_4989.py` (the API without the behaviour; the new tests must FAIL); 2a = the units
extras tests; opt = `test_options` x86/x64 + the schema test; 2b = 5196's builder list, `test_scene_units` (cases
`extras_smoke`, `extras_smoke_off`), the divert runner (`--render-build`) and `test_particles_key.py`; 4 = ASan
`test_scene_units` under memcap 8 GB; `shell` = main's composite for a live layout; `ux TEST...` reruns tests. The live
look (on a mods551 instance for a server at the h2 lock, `INST=c5h-551-a ROOT=<its root>`): `bash server/evidence/0455/4989/live_4989.sh claim|stamp|snap|begin|prep|run on-s1|run off-s1|sqlon|e1 e1on|e1 e1off|statscmp|sqlback|unlay|restore-saves|end` (`sqlon` = CP's SQLITE_LOGGING 1 after a SHA-256 backup, else E1 has no stats.db; about 30 min in all, each E1 arm about 3 min)
(E1: 4938's form, `acceptance.py run --config inc2 --no-ledger` on a hash-checked copy of keep/vp55-saves' REL55-TINY_0008,
8 -> 18, then `tools/d10/statscmp.py`)
after `kit_4989.sh rest|dllia|new|scene|savegame|stop|dllback|final` (5196's kit form; on mods551 skip dllia/dllback and set `ROOT5194`; a random map without a mountain 2-7 plots from the capital fails `scene`: stop and `new` again), driver `arms_4989.py intercept`
(a fighter damaged to 60 of 100 by `SetDamage`, its intercept ring and landing, a dump sequence each).
Every builder after a change to `server/src/render/landmarks/srv_models_scene.h` (it reaches every server render unit
through `srv_render_scene.h`, so R13 + `cities/build_models_tests.py`), `srv_models_scene.cpp` or `srv_model_layer_c5r.cpp`
(0709, 2026-11-23 14:30-16:41, `[L]`): `bash C:/c5-64bit-work/0709/impl/allb0709.sh 1|2|3|4` from the worktree root
(outside git: copy it, edit `OWNER`/`W`): 1 = `run_all.py --only render-host --only scenebundle-programs --only
scenebundle-py --only fow-scene --only overlay-scene --only shadow-ice-scene --only water-scene --only forest-scene`
(builds rt, sb, fow, ovl, shadow, water, forest; 46 min on a busy workstation); 2 = `server/build_server.py` on the 0.1b
pins (158 s) and units, units extras, unitfeed, farmfields, sceneshot (`--common-objs <1>/ra/sb/obj/common`) with
`--c5render <1>/ra/rt/c5render` (4 min); 3 = rule A with `C5_SCENE_LIBRARY` on the C: copy (17 bundles, 13 min);
4 = `run_all.py --asan --only render-host --only scenebundle-py --only fow-scene` (36 min; `test_recorder_host.py` cases flake under ASan with "1 dumped frame(s) of 2", a different case each run). Each step through `quietlock.py run`
and not while desk 0136's last leading BARRIER post is a START (the script's `barrier()` waits). Plus
`build_models_tests.py --out <d>` and `--asan`, then `C5_MODELS_BUILD=<d> [C5_MODELS_ASAN=1] python -I -m pytest -q -p
no:cacheprovider server/tests/render/cities/test_models.py` (31 tests, 40 s). Trap `[L]`: `reader_torn` and
`feed_model_load_begin` failed once each under load (timing cases) and passed on every rerun alone.
A worked builder pass for a default change of a trigger-stream knob (srv_trigger_stream.h + srv_units_scene.{h,cpp} +
srv_render_host.cpp + trigger_scene.cpp + unitfeed.cpp; 5052 part D, 2026-11-23, `[L]`, about 70 min plus 32 min after a merge):
`server/evidence/0042/5052/w89/scripts/allb89.sh rl|b|q|r|1|2|3|lw|t`, `allb89m.sh m` after a merge of main. Phase b builds the
base trigger_scene and unitfeed in a detached worktree of main with `--c5render` of the same lib; phase r compares every runner's
default arm with main byte for byte (cmp_logs.py); uf_identity89.py does the same for unitfeed. Trap: run_names_scenes cases aw/gw
pass only `--striker-weapon`, so once a knob defaults on they no longer equal main's aw/gw: pair them by meaning (cmp_names89.py).
Trap: `python -I -c "..."` in double quotes with Markdown backticks inside runs the backticks as shell commands and drops the code
spans silently: write such edits as a script file.
Every builder, rule A and the five unit-extras scene tests after a change to render/src/units/placement.cpp,
render/src/unitanim/motion.cpp, render/src/extras/units/ or the units seam (srv_units_scene.*, srv_units_core.*, server/src/extras/units/)
(4982, 2026-11-23, `[L]`): from the worktree root `bash server/evidence/0455/4982/allb_4982.sh 1|2|3|4|5|6` (owner C5_ALLB_OWNER, work
C5_4982_ALLB). 1 = render ctest whole + build_server on the 0.1b pins, 11 min; 2 = U6 + units runners + the five unit-extras tests + farm,
unit shadow, sceneshot --smoke, 15 min; 3 = run_all render-host, scenebundle-programs, scenebundle-py, offline-equals-live, 33 min, only in
MC-B's rule A slot; 4 = the five unit-extras scene tests with phase 2's sceneshot, 17 min; 5 = run_all fow/overlay/shadow-ice/water/forest
scene suites, 13 min; 6 = phase 3 without offline-equals-live (no slot), for a relink after a main merge.
Every builder of 5171's change (srv_units_core.*): `bash server/evidence/0042/5171/allb5171.sh 1|2`; the A/B/OFF unitfeed
and trigger-scene comparison: `bash server/evidence/0042/5171/runab5171.sh m|b|off|r` · 5171, 2026-12-04 · `[L]`.
A failing-first build and the A and OFF builds without moving the worktree (5506, 2026-12-12, `[L]`): from the worktree
root, `git archive <main> CMakeLists.txt deps models options perf render server/src server/tests server/tools shell tools
ipc proxy exebuild | tar -x -C <dir>/src-main` (257 MB; the three trees in about 1 min; the same into `src-ff`, then `git archive HEAD
server/tests/units | tar -x -C <dir>/src-ff` lays the branch's cases over main's code, a `#define <TICKET>_FF 1` at the
top of the new .inc leaves out the rows that name the new switch; `git archive HEAD ... | tar -x -C <dir>/src-off` with
the default flipped by `sed` gives OFF). `build_units_tests.py` and `build_unitfeed.py` build the tree they sit in
(`REPO = HERE.parents[2]`), so `python -I <dir>/src-ff/server/tests/units/build_units_tests.py --out <out> --c5render <rb>`
(47 s) and `python -I <dir>/src-main/server/tools/unitfeed/build_unitfeed.py --out <out> --c5render <rb>` need no
checkout; `<rb>` is the worktree's render build (render/ unchanged). Then the A/B/OFF fixture runs as 5171's phase r.
The same pass for a change to `srv_units_anim.*` with `srv_units_core.*` (5515, 2026-12-12): `bash <copy>/allb5515.sh
prep|ff|dev|2|a|abm|aboff|r` from the worktree root, phases in order by `START=<GAP START id> bash <copy>/run5515.sh`
(both outside git in `C:/c5-64bit-work/5515/`, with `deskhit.py`: a copy of 5506's scripts; prep checks that src-ff's four
`srv_units_{anim,core}.{h,cpp}` equal main's; when two .inc files share the cases, the `#define <TICKET>_FF 1` goes at
the top of the one included FIRST, so the second sees it). TRAP (5515, 2026-12-12 06:37 `[L]`): a CLEAR desk_slots read
is only good until the next post: a RULE A START (#41479) landed one entry before this GAP START (#41480); the script's
per-step guard caught it before the first step (exit 3). Read desk_slots again right before posting, and after posting
check that no RULE A or LTO START came in between (since 5516, 2026-12-12: `desk_slots.py --after-start <your START id>
--who <you> --account B` from main's copy, 6.1a; 5515's START #41524 read CLEAR at 08:27; for a plain GAP pass `--plain`
too: without it, at 08:46 an open plain GAP (5517 #41591) read CROSSED, exit 3, and with it CLEAR for the next START
#41624 `[L]`). TRAP (5515, 2026-12-12 07:57-07:59 `[L]`): 5506's `deskhit.py` stops on
any MC or MC-B entry that names the worker, and MC-B's staffing notes list running workers by address (#41548, #41551
stopped the run twice with no hold in them); 5515's copy stops on such an entry only when it also says stop, pause or
halt (HOLD other than #39025 and DESK STOP still stop it).

### 2.11 I want the closed-library replacements' own checks (`tools/x64-dll/closedlib-stubs`, `civ5map`)
```
python -I perf/quietlock/quietlock.py run --who <t> --what "stub selftest" -- <python.exe> -I -X utf8 <repo>/tools/x64-dll/closedlib-stubs/_test/run_selftest.py --out F:/c5-64bit-work/<t>/selftest-release --config release --src <pin src>
python -I -X utf8 tools/x64-dll/closedlib-stubs/_test/wx_check.py --out F:/c5-64bit-work/<t>/wx --src <pin src>
python -I perf/quietlock/quietlock.py run --who <t> --what "civ5map A/B" -- <python.exe> -I -X utf8 <repo>/tools/x64-dll/civ5map/run_ab.py --out F:/c5-64bit-work/<t>/wb --src <pin src> --config release --steam-install F:/c5-64bit-work/golden/civ5-steam-build4390913-ws --asan
python -I perf/quietlock/quietlock.py run --who <t> --what "kit fwprobe" -- <python.exe> -I C:/c5-64bit-work/cleanroom/0933/kit/build.py fwprobe --impl <folder holding copies of the closedlib-stubs .cpp files> --out F:/c5-64bit-work/<t>/fw
```
Self-test about 1.5 min per configuration (`SELFTEST PASSED`, exit flush written); wx_check seconds (`wx_check: PASS`); the
civ5map A/B `--asan` over the 100 default maps 6 min (`ab-summary.txt` starts `PASS`; `--no-default-maps --maps <one folder>`
for a 2-min loop); kit fwprobe about 3 min (`build.py fwprobe: PASS`). Since 0933 the A/B has no ours-x86 leg (the clean-room
sources build for x64 only) · 0933 step 3, 2026-11-29 · `[L]` · [cleanroom-closedlib-stubs.md](cleanroom-closedlib-stubs.md) 7.

### 2.12 I want a test run that cannot put a Windows error box on the owner's desktop
```
python -I tools/testrun/testrun.py -- python -I perf/quietlock/quietlock.py run --who <t> --what "<what>" -- <command>
python -I tools/testrun/testrun.py -- <test.exe or pytest or ctest command>          # anything under a minute
```
`testrun.py` sets SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX for everything below it, runs
the command in a console of its own without a window (its stdout/stderr passed on; stdin NUL, `--stdin inherit` to pass
it) and in a kill-on-close job; exit code the command's own, 2 when it cannot start. Put it outermost (above
`quietlock.py run`): a stop of your shell then ends the whole run, and nothing it starts can fail on a dead console. A
render ctest test runs through `c5r_test_launcher` by itself (`c5r_add_test`, a rebuild of the tree picks it up); a start
failure shows as `c5r_test_launcher: <exe> did not start: 0xC0000142 STATUS_DLL_INIT_FAILED` and `Exit code 0xc0000142`
in ctest's log, never a box. Tests of both: `PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I perf/quietlock/quietlock.py run
--who <t> --what "testrun tests" -- python -I -m pytest -q -p no:cacheprovider tools/testrun/tests` (VS 2022 and cmake
on PATH; compiles the launcher and three stand-ins into pytest's tmp; about 2 min on a loaded machine) · 5216,
2026-12-04 · `[L]` · [test-runs-no-error-boxes.md](test-runs-no-error-boxes.md).
The console-loss test alone takes about 9 s since 5232 (was 20-25 s). Since 5263 the module calls `vcvars64.bat` once:
dumpbin runs in the build batch and `test_launcher_imports_kernel32_only` reads its listing, with no bound of its own;
the build (bound 1200 s) and cmake/ctest (600 s) bounds only catch a hang. With 1-6 heavy jobs of others running the
whole suite took 30-88 s (8 of 8 passed), the build with dumpbin 13-79 s · 5263, 2026-12-06 · `[L]`. (Replaced 5232's 2026-12-05 line: two vcvars
calls of about 2 min each, suite 5 min 17 s, and that test timing out at its fixed 120 s under load.)

## 3. Test instances

Every workstation game launch by an account-A agent needs MC-B's grant first (a START-REQUEST on your ticket's
thread) and a claim. Offline commands (help, list, status) need neither. On oldpc and the laptop games run only as
testbed jobs (3.11). Instances live under `%USERPROFILE%/c5-instances` (C:) and `F:/c5-instances`; where each one is
now: [capacity-series.md](capacity-series.md) 10. The no-focus launch for test instances is `tools/harness/cli.py`
(the library form of `civ_bg.py`; the `civ_bg.py` copy under `research/sources/` does not run from this repository).

### 3.1 I want to see, claim, hand on, renew or release an instance (the pool)
```
python -I tools/harness/pool.py list [--json]
python -I tools/harness/pool.py claim --owner <you> --name <inst> --hours 6 --ticket <t> --address <queue address> --note "<what>"
python -I tools/harness/pool.py claim --owner <you> --ticket <t> [--profile mods548|modpack548] [--exe-build 4390913|26577625] [--length short|long]
python -I tools/harness/pool.py transfer <inst> --by <current owner> --ticket <t> --address <addr> [--to <new owner>]
python -I tools/harness/pool.py renew <inst> --owner <you> [--hours 12]
python -I tools/harness/pool.py release <inst> --owner <you>
python -I tools/harness/pool.py holder "<path>"          # exit 4 when the path lies in a claimed instance
```
A claim on an instance whose folder was removed (or retired): its owner clears it with the same
`pool.py release <inst> --owner <claim owner>`, which releases the claim file alone and prints one `notice: the folder of
<inst> (<dir>) no longer exists: its claim is released` line on stderr (exit 0); it refuses another owner, and refuses
while a process runs from the claim's folder when that folder still exists · `reap` never takes such a claim before its
lease lapses (an unplugged F: looks the same as a removed folder) · 0803, 2026-11-26, tested offline by
`tools/harness/tests/test_pool.py` `test_0803_*` (before 0803 `release` refused with "no instance <inst> under ...").
Run pool queries alone, not inside a chain (a `list` hung 2+ min in one, 4652) · about 2 s · claims in
`<pool dir>/claims/<name>.json`; `claim` prints the name, then the root · the ticket must be open and the address
live, else exit 2; `release` refuses while the game runs · 0643, 2026-11-21 (`tools/release/evidence/0643/s20_m43_run.sh`)
· `[L]` list and help 2026-11-21 · [tools/harness/README.md](../../tools/harness/README.md) "the pool (issue 9014)",
[run-and-drive-the-game.md](run-and-drive-the-game.md) 17.2.
A script that checks one claim reads it with `pool.read_claim` and `is_expired`, not `pool.py list` (4983, 2026-11-23, `[L]`:
the list took 3 min 10 s under load; since ticket 5412, 2026-12-10, it takes 0.5-0.8 s under load, so the
"slow `pool.py list`" traps elsewhere in this file hold only for a branch without 5412:
[run-and-drive-the-game.md](run-and-drive-the-game.md) 17.9).
Trap (0698, 2026-11-23, `[L]`): `ticketq.py wait --for <your dispatcher's address>` takes the dispatcher's own entries (each entry
goes to the first reader): an implementer never waits on its dispatcher's address.

### 3.2 I want to check, provision or change an instance (`tools/instances/provision.py`)
```
python -I tools/instances/provision.py verify <inst> --quick                 # before and after a run
python -I tools/instances/provision.py verify <inst> --full                  # 56-76 s on C:
python -I tools/instances/provision.py set-dll <inst> --dll <path>/CvGameCore_Expansion2.dll
python -I tools/instances/provision.py set-dll <inst> --previous             # a run's restore step (not --original)
python -I tools/instances/provision.py set-dll <inst> --original             # instance.json's dll.original_sha256, by hash
python -I tools/instances/provision.py set-proxy <inst> --bin <build>/bin --proxy <build>/proxy/bin/CvGameCore_Expansion2.dll
python -I tools/instances/provision.py set-proxy <inst> --original [--runs-to <new folder outside the instance>]
python -I tools/instances/provision.py create <name> --like <existing inst>   # coordinators; 8.2 GB, 106-123 s
python -I tools/instances/provision.py list
```
Changes refuse while any process runs from the instance · 0643, 0646 (2026-11-21) · `[L]` help ·
[tools/instances/README.md](../../tools/instances/README.md), [headless-and-parallel-testing.md](headless-and-parallel-testing.md) 3.8.
TRAP (0971, 2026-11-30, `[L]`): check the DLL's SHA-256 after every `set-dll`. On c5h-55-c, `set-dll --dll` of
`keep/vp-release/dlls/vp55-ia` (63e997c1, the instance-aware test build: the 0.1b5h3 installer refuses it, exit 7) and then
`set-dll --previous` left 63e997c1 in place, not the fd2fc01f it replaced. The release DLL the installer takes is
`keep/vp-release/vp-Release-5.5/user/MODS/(1) Community Patch/CvGameCore_Expansion2.dll` (fd2fc01f, also that instance's
`run/dll-original`): set it with `--dll`, then compare the hash with what was there before the run.
`set-dll --original` (5081, 2026-12-01, `[C]` tests `test_original_*_5081`): installs the file whose SHA-256 is
instance.json's `dll.original_sha256`. `run/dll-original` is used only when it has that hash; it holds the DLL found at
the first `set-dll --dll` swap, which on an instance made with `create --dll` is that DLL, not the original. Before 5081
`--original` took `run/dll-original` as it was: on c5h-55-mpk (2026-11-30, MC-B #25021) it laid 63e997c1 (vp55-ia), not
the fd2fc01f of the record. Otherwise it takes a file of that hash from the record (`dll.original_source`, then the DLL
history's sources) or the store (the profile's modpack source, the VP release tree's Community Patch DLL), prints a
`NOTE: --original is instance.json's dll.original_sha256 ...` line naming both hashes, and leaves `run/dll-original` as
it is. No file has the hash: `refusing --original: ... nothing written`, with the `--dll` command to use. A
`run/dll-original` that is not its own `kept_sha256` is refused. A record without `original_sha256` keeps the old
meaning (the kept copy). 2026-12-01 read-only check `[L]`: c5h-55-c and c5h-55-a keep fd2fc01f = their record;
c5h-55-mpk and c5h-55-mpk2 keep 63e997c1 against a record of fd2fc01f (`[I]` both made with `create --dll` vp55-ia:
their first history entry replaces 63e997c1). Their `dll.original_source` names a pure_vp `VP_MODPACK` path that does not
exist (a modpack profile's create lays the modpack from the store but records the pure_vp path); the store
(`keep/vp-release/modpack55`) has fd2fc01f, so `--original` on them now takes it from there.
Stale SQLite journals (front end never idle): `python -I tools/harness/sqlite_journal.py scan --instance <inst>`,
then `clean --instance <inst> --owner <you> --backup-dir <dir>` · [run-and-drive-the-game.md](run-and-drive-the-game.md) 11.4.
Back up and restore files by hash: `python -I tools/harness/backup.py backup --out <dir> --instance <inst> [files ...]`,
`verify <dir>`, `restore <dir>` · `[L]` help.

**An instance on Vox Populi 5.5 (profile `mods55`)** (0766, 2026-11-25, `[L]`):
```
python -I tools/instances/vp_release_tree.py build --tag Release-5.5 --out C:/c5-64bit-work/keep/vp-release/vp-Release-5.5   # once; ~1 min
python -I tools/instances/vp_release_tree.py check C:/c5-64bit-work/keep/vp-release/vp-Release-5.5 --sha256 bc4c091a769ee248bc112d5e40c3d2a18905234f0bfe4cc26d4b9f22559d9918
python -I tools/instances/provision.py --root <root> create <name> --like c5h-new-a --profile mods55 --dll mod --exe-build 26577625
python -I tools/instances/provision.py set-dll <name> --dll C:/c5-64bit-work/keep/vp-release/dlls/vp55-ia/CvGameCore_Expansion2.dll
```
Run `create` through `quietlock.py run --who <you> --what "<what>" -- ...`: 8.2 GB, 134 s on C:, 324 s on F:. The 5.4.8
pin is refused on a mods55 instance (`--dll mod` = VP 5.5's own DLL, no Lua channel). The first launch activates the
mods (about 3-4 min). Do not put a game instance on F: while F: is saturated (games did not start on 2026-11-25, 0 %
idle): headless-and-parallel-testing.md 6.5. Compare a tree with an installed form: `vp_release_tree.py compare <tree>
--user "<My Games>" --install <game folder>` (exit 1 on a difference) · [tools/instances/README.md](../../tools/instances/README.md).

**VP 5.5.1: the tree, the -ia DLLs, instances (profiles `mods551`, `modpack551`) and the testbed copies** (5384, 2026-12-08):
```
python -I tools/instances/vp_release_tree.py build --tag Release-5.5.1 --out C:/c5-64bit-work/keep/vp-release/vp-Release-5.5.1   # ~1 min; manifest 26a7dcf8...
curl -sSL -o <dl>/Release-5.5.1.tar.gz https://github.com/VoxPopuliTeam/Vox-Populi/archive/refs/tags/Release-5.5.1.tar.gz          # the tag's source, no git; pax comment = 7b6fd986427f
tar --force-local -xzf <dl>/Release-5.5.1.tar.gz -C <src>          # --force-local: a C: path is otherwise read as a remote host
patch -p1 -d <src>/Vox-Populi-Release-5.5.1 -i tools/d10/evidence/0766/ia-b0bce8c2f-0766.patch    # offsets only (iapatch.py --commit 7b6fd9864 says OK)
python -I tools/instances/evidence/5384/prep_ia551.py <src>/Vox-Populi-Release-5.5.1 C:/c5-64bit-work/5384/ia   # ia22, ia43 with stubs and the 43 define
bash tools/instances/evidence/5384/build_ia551.sh     # two LTO links in the link place, through quietlock; kept in keep/vp-release/dlls/vp551-ia[-m43]
python -I tools/instances/provision.py --root <root> create <name> --like c5h-new-a --profile mods551 --dll <keep>/dlls/vp551-ia/CvGameCore_Expansion2.dll --exe-build 26577625
python -I tools/testbed/commission.py --host <H> create-instances --profile mods551 --names tb1-551     # after ship-tooling and ship-bases --only vp551,saves55
TB_GRANT=<post id> HOST=<H> SAVE=VP55-HUGE_0350-B OUT=F:/c5-64bit-work/5384/loads bash tools/instances/evidence/5384/load551.sh   # a 5.5 save loaded and one turn played on tb1-551; tb submit refuses a job without TB_GRANT (0977)
bash tools/instances/evidence/5384/suites551.sh      # the installer suites through quietlock; C5_VP_CLONE = a clone with the pinned PR heads (default C:/c5-64bit-work/5381/fork)
```
**The workstation's shared mods551 instance: `c5h-551-a`** in the C: instances root of `pool.py list` (4989, MC #37490, 2026-12-09
00:13-00:15 EST, `[L]`): `python -I tools/instances/provision.py --root <that root> create c5h-551-a --like
c5h-new-a --profile mods551 --dll C:/c5-64bit-work/keep/vp-release/dlls/vp551-ia/CvGameCore_Expansion2.dll --exe-build
26577625` through `quietlock.py run` (explicit `--root`, 5198): 13312 + 2171 files, 8.21 GB, 96 s (the install tree from the
golden copy on F:), DLL `5b131612...` instance-aware. Use it for anything run on the h2 lock's server (VP 5.5.1's DLL); the
mods55 instances (c5h-55-a/-c/-d) carry VP 5.5's database.
A `mods551` instance takes only a DLL whose build string starts `Release-5.5.1` or the tag's own (a Release-5.5 build is
refused); `modpack551` refuses until its modpack is made and its manifest pinned (`VP551_MODPACK_MANIFEST_SHA256`). Item
`vp551` lays into its own `base/vp-release-551` (ship_item replaces an item's dest whole) ·
[installer-notes.md](installer-notes.md) 25.

**The D239 save pair on a testbed copy: stock -> a release -> the release removed** (5155, 2026-12-10, `[L]`, oldpc `tb1-551`,
5-7 min a job; needs a testbed grant, a commit, `tools/harness/native/build.bat` and an installer's `payload/std` folder):
```
D=research/03-dll-engine-boundary/evidence/5155 ; export GRANT=<post id> HOST=oldpc TB_BY=<you> SHIP=<deliverable>/payload/std   # SHIP default: 0.1b8's
python -I $D/test5155.py                                                           # offline: the helper's path refusal, the comparison's controls
bash $D/submit5155.sh stock <copy of a save>.Civ5Save C5155-STOCK-T351 1           # then per job: tb.py wait JOB ; tb.py fetch JOB --out <dir>
bash $D/submit5155.sh product <dir>/out/saves/C5155-STOCK-T351.Civ5Save C5155-B8-T353 2
bash $D/submit5155.sh removed <dir>/out/saves/C5155-B8-T353.Civ5Save C5155-REMOVED-T355 2   # vp64helper off with explicit paths only
python -I $D/cmp5155.py <stock>/out/result5155.json <product>/out/result5155.json <removed>/out/result5155.json   # exit 0 = PASS
```
The job's exit 0 is its own verdict; `product_path_exit` 5 inside it is the black PrintWindow picture or known LOUD lines ·
[upstream-dll-takes.md](../03-dll-engine-boundary/upstream-dll-takes.md) 19.

**VP 5.5 in the modpack form: the modpack, the instance (profile `modpack55`) and its turn-19 save** (0779, 2026-11-26, `[L]`):
```
M=research/06-tooling-and-workflows/evidence/2600/make_modpack55.py      # C5_POOL_OWNER = the claim's owner; a claimed mods55 instance with the -ia DLL
python -I $M check-mods <inst> ; python -I $M install-mm <inst>
python -I tools/harness/frontend.py -i <inst> prepare --mods cp,vp,eui --load REL55-TINY_0008 ; python -I tools/harness/cli.py -i <inst> launch   # then ingame / dismiss (3.5)
python -I $M base <inst> ; python -I $M copy <inst> ; python -I $M fill <inst>
python -I tools/harness/cli.py -i <inst> stop --human-turn-hook tools.harness.turns:stop_readiness
python -I $M harvest <inst> C:/c5-64bit-work/keep/vp-release/modpack55/VP_MODPACK ; python -I $M cleanup <inst>   # then the manifest's SHA-256 into provision.py
# VP 5.5.1 (5384, 2026-12-09): the same steps with C5_MODPACK_TAG=Release-5.5.1 on a mods551 instance, harvest to keep/vp-release/modpack551/VP_MODPACK (manifest 347866fa...), then: python -I tools/instances/provision.py --root F:/c5-instances create c5h-551-mpk --like c5h-new-mpk --profile modpack551 --exe-build 26577625 --dll <vp551-ia> --user-src C:/c5-64bit-work/5384/user --min-free-gb 40 ; mkdir its Saves/single and put MPK55-STD-T0019 there (a fresh instance has no Saves/single)
# a second copy, c5h-551-mpk2 (5452, 2026-12-10, [L]; 8.24 GB, 159 s): the create command with every source written out is in headless-and-parallel-testing.md 6.5, last entry
C5_GAME_USER_DIR=<a kept folder> python -I tools/instances/provision.py snapshot OUT.txt      # before and after a create, without opening the owner's game folder (D380); then provision.py diff BEFORE AFTER
# cli.py status exits 1 for "not running": a script reads `running` from its --json output (5452)
python -I tools/instances/provision.py create c5h-55-mpk --like c5h-new-mpk --profile modpack55 --exe-build 26577625 --dll C:/c5-64bit-work/keep/vp-release/dlls/vp55-ia/CvGameCore_Expansion2.dll --user-src <folder with the 3 ini files, outside the instances root> --min-free-gb 40
python -I -X utf8 tools/instances/evidence/0779/drive_t19.py prepare <inst> ; python -I tools/harness/cli.py -i <inst> launch
python -I -X utf8 tools/instances/evidence/0779/drive_t19.py play <inst> --to 20 --out <dir>      # AutoSave_0019 is written when turn 20 begins
python -I -X utf8 tools/instances/evidence/0779/drive_t19.py keep <inst> --to 19 --name MPK55-STD-T0019 --out <dir>
python -I tools/harness/frontend.py -i <inst> prepare --mods "" --load MPK55-STD-T0019 --restore-first   # a load in the modpack form
```
Modpack about 5 min in game (CreateMPMP 4 s, fill 24 s); create 93 s on C: (run it through `quietlock.py run`); new
Standard game to the load screen about 1.5 min; 20 turns about 3.5 min. Traps: `--user-src` inside the instances root is
refused; `--like` an instance whose manifest records saves from the owner's folder (c5h-55-c) re-reads them, so like
c5h-new-mpk (none); a failed `prepare` followed by `launch` starts the stock menu and no game (stop it at the menu) ·
[installer-notes.md](installer-notes.md) 14.1a, [headless-and-parallel-testing.md](headless-and-parallel-testing.md) 6.5.

**VP 5.5's yield icons, UI add-ins and event popup on a running game (mods or modpack form, patch on or off)** (0921, 2026-11-29, `[L]`):
```
W0921=C:/c5-64bit-work/<t>/run C5_OWNER0921=<claim owner> bash server/evidence/0921/drv_0921.sh <inst> install|launch <save>|check <tag> "<arm>"|stop|remove
python -I tools/harness/lua.py --instance <inst> --states          # one Lua state per loaded InGameUIAddin (EventChoicePopup, ...)
python -I tools/harness/lua.py --instance <inst> --state EventChoicePopup -f server/evidence/0921/ev_state.lua   # hidden/SHOWN
```
`check` asks for every yield icon, starts `PLAYER_EVENT_COMET` for the human and activates its blocking notification (the
end-turn button's action), two DIAGNOSTIC pictures (issue 0921) and Lua.log's errors; about 1 min on a loaded game. The
installer is `EXE0921` (default 0.1b5h2's); `install` puts VP 5.5's release DLL in first (the installer refuses the -ia
DLL), `remove` puts the previous DLL back and verifies. Traps: add-ins are loaded with no ID, so
`ContextPtr:LookUpControl("/InGame/<name>")` finds none (read the add-in's own state instead); at turn 0 no event choice
is valid before the event starts; `Player:IsEventActive` does not exist · [modpack-yield-icons-events.md](../03-dll-engine-boundary/modpack-yield-icons-events.md) 3.

### 3.3 I want to lay the product layout out and restore it by hash (`lay.py`)
There is no `lay.py` under `tools/`; the one in use is an evidence script, `server/evidence/0600/lay.py` (corrected
2026-12-10, 5413: the commands named `research/02-exe-internals/evidence/4967/lay.py`, whose `prep` wants `bin/server.exe`
and so refuses every build since 5135 named the server `VP64Server.exe`; 5297 taught only 0600's copy the name `[C]`):
```
python -I -X utf8 server/evidence/0600/lay.py prep <inst> --build <B> --work C:/c5-64bit-work/<t>/pp --composite-dll <composite>/bin/shell_composite.dll --composite-ini <shell build>/bin/shell_composite.ini
python -I -X utf8 server/evidence/0600/lay.py helper <inst> --work C:/c5-64bit-work/<t>/pp on
python -I -X utf8 server/evidence/0600/lay.py collect <inst> --work C:/c5-64bit-work/<t>/pp --label logs
python -I -X utf8 server/evidence/0600/lay.py restore <inst> --work C:/c5-64bit-work/<t>/pp
python -I -X utf8 server/evidence/0600/lay.py cfgextra <inst> --work <W> --file <F>     # vpproxy.ini server_cfg_extra, TEST ONLY
```
B = a `build_server.py --out` folder; a NEW work folder per prep. `prep` backs up by SHA-256 and refuses a running or
already proxied instance; `helper on` = the installer's config.ini form; `restore` runs every step even after a failure
and ends with `provision.py verify` · seconds · 4914 smoke, 0637 (2026-11-21) · `[L]` help ·
[new-exe-build-26577625.md](../02-exe-internals/new-exe-build-26577625.md) C runs, [live-terrain.md](../05-graphics-composition/live-terrain.md).
One test-only server.cfg line by hand: `python proxy/tools/live/set_ini.py "<mods>/(1) Community Patch/vpproxy.ini" server_cfg_extra=C:/c5-64bit-work/<t>/extra.cfg`,
and `--unset server_cfg_extra` before the restore · `[C]` [tools/harness/README.md](../../tools/harness/README.md).
A layout folder for the live-terrain smoke drivers (`server/evidence/0615/4914/smoke_4914.sh` with `PREP=lay`; epic 0615's
t8/t12/t13 shape) from a `build_server.py --out` folder `S` and a shell build `SH`, checked by hash:
```
L=C:/c5-64bit-work/<t>/t<n>/layout; mkdir -p "$L/bin" "$L/proxy/bin" "$L/composite/bin"
cp "$S"/bin/* "$L/bin/"; cp "$S"/proxy/bin/* "$L/proxy/bin/"; cp "$SH/bin/shell_composite.dll" "$L/composite/bin/"
(cd "$L" && sha256sum bin/*.dll bin/*.exe proxy/bin/* composite/bin/*.dll) > "$L/SHA256.txt"
```
The smoke's prep also wants `shell_composite.pdb` and `shell_composite.ini` from `$SH/bin` (W9's t13 copy stopped at
the prep without the pdb, 2026-11-21 23:41): copy the whole `$SH/bin` folder's composite files, not only the dll.
Record the code head in `$L/HEAD.txt`; the user copies it and runs `sha256sum -c SHA256.txt` · seconds · 0615 t13
(2026-11-21) · `[L]` · [live-terrain.md](../05-graphics-composition/live-terrain.md) 11.1.

A proxy or composite copied into a laid layout by hand (to test another build) must be put back to the recorded one
(`<B>/proxy/bin/CvGameCore_Expansion2.dll`) before `restore`: otherwise `provision.py set-proxy --original` refuses ("not the
recorded proxy") while the backup step still writes the original DLL back; recovery: copy the recorded proxy in and run
`restore` again (then `restore ok`) · 0655, 2026-11-21 · `[L]`. A layout from another `--build`: a new work folder.
`lay.py` (both copies, `server/evidence/0600/` and `research/02-exe-internals/evidence/4967/`) prep and restore exit 4 'refused: ...
have not ended ... Nothing was changed' while a process of the instance runs: wait for the stop to return, then run it again (0700,
2026-11-23, `[L]`). (Replaces the 2026-11-23 W84 recovery of a restore run while the EXE still lived.)
TRAP (0720, 2026-11-23, `[L]`): `lay.py prep` without `--composite-dll` plus `helper on` (ServerRenderer = 1, D33) makes the proxy's
boot fail by design (0624) and the EXE then crashes on the NULL context (K30, ticket 0721): always pass the composite on the product route.
TRAP (0813, 2026-11-26, `[L]`): a live test of the failure popup and report.txt needs a test pack laid with it: `python -I -X utf8 server/evidence/0600/lay.py pack ...` with a pack from `python -I -X utf8 tools/release/pack.py --layout <server build> --out <dir> --x86-dll <the instance's own 32-bit DLL> --x86-origin "test only: ..." --release <t>-test`. Without it vpproxy.ini has no `pack=1`, the proxy's failure route is `on_server_death=exit` (exit 3) and there is no popup and no report. The forced no-insertion arm (the composite never inserts the world): `test_no_scene_clear=1` in the `--composite-ini` (or env `VPSHELL_TEST_NO_SCENE_CLEAR=1`; tests only, never shipped); expect the server's `LOUD: scene insertion: ...` line, the composite's LOUD line after 300 map frames, and the popup code `render-insertion` · [shared-texture-and-compositor.md](../05-graphics-composition/shared-texture-and-compositor.md) 16.10.
The turn digest on a test instance (5431, 2026-12-10, `[C]`, not yet run live): a file with the line `mp_turn_digest=1` (or
`2` for the per-object dump), named by `lay.py cfgextra <inst> --work <W> --file <F>` (vpproxy.ini `server_cfg_extra`,
TEST ONLY); the outputs are `mp-digest.tsv`, `mp-digest-cost.tsv` and (2) `mp-digest-dump.tsv` in the server's run folder ·
[mp-oracles.md](../03-dll-engine-boundary/mp-oracles.md) 1.10.
The whole 5431 live check (the build of record at the lock, then four Huge arms of 10 turns: key 2 twice, off, key 1,
statscmp across arms), `[C]` driver, not yet run (2026-12-11, handed back while the desk was booked, MC #40627); each step
on its own desk 0136 slot and GO, from the worktree root, Git Bash:
```
bash server/evidence/5431/live_5431.sh deps                 # LTO: build_all release-pgo at the lock (C5_RELEASE=Release-5.5)
bash server/evidence/5431/live_5431.sh build                # plain GAP: build_server --deps (server + proxy) + composite
bash server/evidence/5431/live_5431.sh dry                  # no instance: files, hashes, tools, save, fresh folders
export C5_5431_OWNER=<you>
python -I tools/harness/pool.py claim --owner <you> --name c5h-551-a --hours 3 --ticket 5431 --address <you>
bash server/evidence/5431/live_5431.sh check c5h-551-a      # then: prep, arm d2a, arm off, arm d1, arm d2b, compare, end
python -I tools/harness/pool.py release c5h-551-a --owner <you>
```
Paths and the save are set at the script's top (`C5_5431_*` overrides); build the harness bin first (section 0) · [mp-oracles.md](../03-dll-engine-boundary/mp-oracles.md) 1.12.

### 3.4 I want the installer-laid layout on a test instance, and its removal
```
python -I research/06-tooling-and-workflows/evidence/2600/run_installer.py <installer .exe> --dir "<inst root>/<inst>/Documents/My Games/Sid Meier's Civilization 5" --gamedir "<inst root>/<inst>/install" --action install --procroot "<inst root>/<inst>" --log C:/c5-64bit-work/<t>/1-install.log
python -I research/06-tooling-and-workflows/evidence/2600/run_installer.py <installer .exe> --dir "<My Games>" --gamedir "<game>" --action remove --procroot "<inst root>/<inst>" --log C:/c5-64bit-work/<t>/3-remove.log
```
Before: `provision.py set-dll <inst> --dll <the tag's 32-bit DLL>` and a tree list with
`research/06-tooling-and-workflows/evidence/2600/treehash.py list`; after removal `treehash.py diff`, `set-dll --previous`,
`verify --quick`. The whole recipe as a driver: `tools/release/evidence/0643/s20_m43_run.sh <inst> check|install|swap|hi|unswap|remove`
(reads the instance root from `pool.py list`; do not copy 0626's driver, which hard-codes `F:/c5-instances`) ·
install 8-25 s, removal 3-12 s · exit codes of the installer ([tools/installer/README.md](../../tools/installer/README.md)) ·
0643, 2026-11-21 · `[I]`, options `[L]` help · [release-builds.md](release-builds.md) 7.5-7.8.
The owner's-build layout by installer on one instance and its removal (0683, 2026-11-22, `[L]`):
`bash server/evidence/0683/drv_0683.sh <inst> install|remove`.
TRAP (0716, 2026-11-23, `[L]`): an options file edited after the installer laid it (`set_opts.py` or by hand) is LEFT by the removal,
with `VP64/install/backup/<sha>` and `record.txt` (as designed); put it back from that backup by its SHA-256 and remove `VP64/` before
the tree diff. Patch arm driver: `bash server/evidence/0716/drv_0716_patch.sh <inst> install|remove` (the beta 3 release installer).
A PLAYER'S OWN SAVE AND MODS on an installer-laid instance (5223, 2026-12-04, `[L]` prep): the files unzipped into new folders of the
work folder (untrusted data: read and loaded only on the test copy, never run, never in git), then
`REPO5223=<worktree, Windows form> bash server/evidence/5223/live5223.sh claim|backup|install|mods in|putsave` and one arm per
mod set `ALLOW_5083_HEADLESS=1 REPO5223=... bash server/evidence/5223/arm5223.sh <tag> "cp,vp,<mod name>,<mod name>" <turns> <snap n>`
(F: latency, autosave snapshot by SHA-256, hidden load, N turn ends with an EXCEPTION check after each, pictures, harness stop,
collect, `ufcheck` verdict, autosave restore); afterwards `mods out` (moved to the work folder by hash), `rmsave`, `remove`, `verify`.
Mods are named by a substring of their `.modinfo` `<Name>` (`frontend.py` `resolve_mods`). Read the save's mod list and map from
its header first (printable strings of the first 6 KB). Install about 25 s.
A BRANCH'S COMPOSITE over an installer-laid release for a quick smoke (5246, 2026-12-05, `[L]`): `REPO5246=<worktree> COMP=<shell-build>/bin/shell_composite.dll
bash server/evidence/5246/live5246.sh comp lay` saves the installed composite AND `shell_composite.sha256` by hash and rewrites the
manifest's `composite` line (TRAP: without it the proxy does not load the laid composite: it loads only the one the manifest
names); `comp restore` puts both back by hash before `remove`. The rest of the phases are 5223's; `arm5246.sh` = `arm5223.sh` plus
the `tgt` counter lines. A composite built from main over an older release's proxy loaded and ran there (0.1b7, 1da36d726+fix);
for an exact match use the `git archive` route below. TRAP: a fresh worktree needs `tools/harness/native/build.bat` before the
first launch (section 0); the arm otherwise ends with `bg_helper32.exe is missing` (launch rc 4) and costs a snapshot cycle.
A BRANCH'S x64 DLL in an installer-laid release's pack, no server build (5466, 2026-12-10, `[L]` c5h-551-mpk, 0.1b8 for VP
5.5.1): cherry-pick the DLL commits onto the release's `fork_commit` (the pack's `VP64/manifest.json` `built`), a fast build
`build.py --src <that tree> --unlocked --config fast --stubs <the pin's keep folder>/stubs --out <dir> --jobs 8` through
`quietlock.py run` (124 s), then `VP=551 bash server/evidence/5466/drv5466.sh <inst> dllswap <dir>/CvGameCore_Expansion2.dll`
(keeps `CvGameCore_Expansion2_x64.dll`, `purity.tsv`, `manifest.json` by SHA-256, copies the DLL in, writes an empty purity
list and the new hashes and marks `built.origin` local: BUILDING.md 4, `manifest5466.py`) and `dllback` before the
installer's `remove`. The proxy's boot line names the swapped DLL (`pack ... ok ... x64 DLL ... <sha>`). The same driver
adds a long notification (`note BYTES`), saves by Lua (`save NAME`, `UI.SaveGame` from a one-shot
`LocalMachineAppUpdate`; `rmgame NAME` moves it out by hash) and opens VP's notification log (`logpop`). TRAP: a crash
report folder (`VP64/reports/<stamp>/`) is a subfolder, which `snap restore` (maxdepth 1) does not move: move it by a
SHA-256 list and remove the empty `VP64` folder, or the installer's removal warns and `lay.py prep` refuses.
TRAP on a modpack548 copy with the player's modpack copied in (5464, 5466, 2026-12-10/11, `[L]` c5h-new-mpk): after
`remove` (drv_0860's `set-dll --previous`) and `mpk back`, `provision.py verify --full` fails "DLL ... hash ff0f6e86... !=
manifest 262aee88..." (the player's DLL stays recorded while the copy's own is back on disk); record the copy's own again:
`provision.py set-dll <inst> --dll <a file of the copy's own DLL, e.g. C:/c5-64bit-work/5464/live/dll-ff0f/CvGameCore_Expansion2.dll>`,
then verify passes. Also: the drivers' `snap restore` (5462, 5464, 5466) matches `"  ./name"` while Windows `sha256sum`
writes `"*./name"`, so it moves every file aside and copies the snapshot back: the result is equal (it says so), the
`moved-*` folder then holds the at-rest files too. `server/evidence/5477/drv5477.sh` (5477) writes its snapshot lists
through `sed 's/ \*/  /'`, so its `snap restore` moves only the run's own files (`[L]` 2026-12-11).
What the worker advisor recommends for each builder, and a fix's DLL against stock and 0.1b8 (5477, 2026-12-11, `[L]`
c5h-551-mpk, about 25 min for three arms): `bash server/evidence/5477/drv5477.sh <inst> claim|stamp|rest|snap take|putsave
<save> NAME|launch NAME|watch TAG|setup N|spawn N|prod|save NAME|turn|probe TAG|stim TAG [UNIT]|install|dllswap
<dll>|dllback|stop|remove|snap restore|rmsave NAME|rmgame NAME|final|release` (probe: every builder selected by
`UI.SelectUnit` on one frame, `Player:GetRecommendedWorkerPlots()` read on the next; stim: the recommended plot given
the build's result by Lua). TRAP: a city founded by Lua has no production, and `turns.py end` forcing the turn then
raises the continuable assert `CvPlayer.cpp:34610` (end-turn blocking 3): run `prod` before each forced turn end.

### 3.4a I want an instance back after a killed `hi_journey` tier stage (installed layout left on it)
When the stage's process dies (shell timeout, restart) its removal never runs. Everything needed is in the take:
`<work>/hi_journey/installer/<installer .exe>`, `installcheck/mg-0-before.tsv`, `kept/` (`*.bak` named
`<file>.<sha12>.bak`, `dll-before/<sha16>/CvGameCore_Expansion2.dll`) and `kept-saves/` if a start save existed before.
No game may run from the instance (`tasklist`); then, with `C5_JOB_OWNER`/`C5_POOL_OWNER` = the claim's owner:
```
python -I research/06-tooling-and-workflows/evidence/2600/treehash.py list "<My Games>" <work>/hi_journey/installcheck/mg-1b-at-recovery.tsv
python -I tools/harness/frontend.py -i <inst> status       # MainMenu.lua "patched" = the stage's prepare is still in place
rm "<My Games>/ModdedSaves/single/"{HI-4506-SAVED,HI-4506-BASIC-T0,HI-4506-LARGE-SCENE}.Civ5Save   # start saves (none in mg-0) and made saves
cp -p <work>/hi_journey/kept/GraphicsSettingsDX11.ini.<sha12>.bak "<My Games>/GraphicsSettingsDX11.ini"   # same for UserSettings.ini; sha256sum = the name's sha12
python -I tools/harness/frontend.py -i <inst> restore
python -I research/06-tooling-and-workflows/evidence/2600/run_installer.py <work>/hi_journey/installer/<installer .exe> --dir "<My Games>" --gamedir "<inst root>/<inst>/install" --action remove --procroot "<inst root>/<inst>" --log <work>/hi_journey/installcheck/3-remove.log
python -I research/06-tooling-and-workflows/evidence/2600/treehash.py list "<My Games>" <work>/hi_journey/installcheck/mg-2-removed.tsv
python -I tools/instances/provision.py set-dll <inst> --dll <work>/hi_journey/kept/dll-before/<sha16>/CvGameCore_Expansion2.dll
python -I tools/instances/provision.py verify <inst> --quick
python -I tools/harness/pool.py release <inst> --owner <claim owner>
```
TRAP (5134, 2026-12-02, `[L]`): the c5h copies' OWN install `MainMenu.lua` (`5c525c54...`, what `frontend.py restore`
puts back) is not stock: on the first ReloadUI of each MainMenu context it loads a "newest" single-player save by
itself (after MODS > NEXT, and again after Exit to Main Menu, then from the plain no-mods state: a CP-only load of a VP
save, K52), and its "newest" may be another run's autosave. A run that needs a given save: `frontend.py prepare --load
NAME`, or `prepare --mods ""` (stock-acting, no auto-load) and the menu clicks of `server/evidence/5134/drv_5134.sh`.
Compare mg-0 with mg-2 as the stage does (`tree_diff` in `tools/release/tiers/stages/hi_journey.py`: rows under
`Logs\ cache\ ModdedSaves\ Saves\ ModUserData\` are run outputs, anything else is a difference); vpproxy.ini needs no
step (the removal deletes it; check its hash against `kept/vpproxy.ini.<sha12>.bak` first). No game launch, so it is
allowed while the workstation is closed to game runs · about 3 min · c5h-new-a, 0671, 2026-11-22 15:40-15:44: removal
exit 0, 0 differences outside the run outputs, verify exit 0 · `[L]` · [validation-tiers.md](validation-tiers.md) 19.

### 3.5 I want to launch, load a save, and get into the game
```
python -I tools/harness/frontend.py -i <inst> prepare --mods cp,vp,eui --load <SAVE NAME without extension>
python -I tools/harness/cli.py -i <inst> launch
python -I tools/harness/frontend.py -i <inst> ingame          # exit 0 in game, 1 not yet, 2 channel silent, 8 a box is open
python -I tools/harness/frontend.py -i <inst> dismiss         # close the load screen through the channel, once
```
Needs the claim, MC-B's grant, the harness binaries (section 0), the save as a copy with its own name in the
instance's `ModdedSaves/single` (never the owner's saves). One `prepare` per launch: a used load token is refused (exit 2)
unless `--reuse-load-token`. `cli.py stop` and a failed launch restore the front end themselves (`frontend.py restore`
by hand). Launch options (`[L]` help): `--mode cloak|offscreen`, `--timing` (uncapped; otherwise 30 fps),
`--audible`, `--keep-frontend`, `--assert-policy`, `--env NAME=VALUE`. A new game instead of a save:
`research/02-exe-internals/evidence/4967/c_prepare.py <inst> new` · launch to window 18-29 s, to in game on Huge t350
132-182 s on C: · `<inst>/run/harness_state.json`, `run/harness.log`, the guard log (read it after every real-EXE
launch, COMMON 14c) · 0626 play phase, 0635 (2026-11-21) · `[L]` help · [tools/harness/README.md](../../tools/harness/README.md)
"Core (1103)", [run-and-drive-the-game.md](run-and-drive-the-game.md) 11-12, 15.
Status and checks: `cli.py -i <inst> status [--json]`, `leftovers` (exit 7 if anything is left), `watch 30` (exit 5 if a
window took the focus), `framecap`.
The desk and stop gates of every launch (5500, 2026-12-11, `[C]` offline tests):
```
python -I -X utf8 tools/queue/desk_slots.py --launch --who <claimant> --account B   # what the launcher asks; exit 0 clear, 3 held
python -I tools/harness/cli.py -i <inst> launch --desk-override "MC: WHY"           # the MC only: past an open hold (logged)
python -I tools/harness/cli.py -i <inst> stop --requested-by MC [--human-turn-hook ...]   # not the claimant: a stop mark first
python -I tools/harness/cli.py -i <inst> clear-stop --by <claimant>                 # after reading the desk (MC, MC-B may too)
```
A game launch on the workstation is refused (exit 2, one line `refused: ... desk 0136 refuses a game launch ...`) while
the owner-plays hold (`HOLD (owner plays`), a `DESK STOP <your address>:`, an MC hold or a desk order for your account
that blocks SLOT or RULE A is open (section 6.1a); a desk that cannot be read refuses too. Any launch of an instance is
refused while another party's stop mark of its claim stands (`<pool>/stop_requests/<name>.json`). A driver needs no
desk read of its own between launches for these; it ends on the launch's exit 2. Set `C5_POOL_OWNER` (who) and
`C5_DESK_ACCOUNT=A|B` (else the claim ticket's queue account is looked up) · tests
`tools/harness/tests/test_launch_desk_hold.py` (20, about 2 s) · [run-and-drive-the-game.md](run-and-drive-the-game.md) 11.13.
A launch can pass a variable to server.exe (4983, 2026-11-22, `[L]`):
`python -I tools/harness/cli.py -i <inst> launch --env NAME=VALUE` (the proxy starts server.exe with the game's own
environment).
One Huge load with the product layout, then stop and collect (0690, 2026-11-23, `[L]`, ~7 min per load): after `lay.py` prep and
the helper on, with C5_JOB_OWNER and C5_POOL_OWNER set: `bash shell/evidence/0690/live_0690.sh <n> [inst] [save]`.
A forced D33 failure for failure-popup tests (0682, 2026-11-22, `[L]`): `python -I server/evidence/0600/lay.py prep <inst> --build
<build_server out> --work W --composite-dll <shell>/bin/shell_composite.dll --composite-ini <shell>/bin/shell_composite.ini`, then
`lay.py helper <inst> --work W on`, then `lay.py pack <inst> --work W --pack <pack.py out>/vp64pack` (pack=1 is needed for the
report and the popup), then `lay.py cfgextra <inst> --work W --file F` with F holding `render_test_init_fail=device`; the popup
comes about 70 s after launch. Remove the key with `python -I proxy/tools/live/set_ini.py <vpproxy.ini> --unset server_cfg_extra`.
The switch files' SHA-256 and the helper.log lines: `python -I -X utf8 server/evidence/0682/snap.py <inst> --label L --out F`.
A live pass of the stop (0700, 2026-11-23, `[L]`): `bash research/06-tooling-and-workflows/evidence/0700/live_stop_0700.sh
prep|run|ingame|end <inst>`.
A live check of a unit extra on the product path (look arms, orders staged by Lua, E1, end, stock) (4986, 2026-11-23, `[L]`): `bash
server/evidence/0455/4986/smoke_4986.sh src|build|dry|check|prep|arm|e1|statscmp|end|stock` (`C5_SMOKE_TREE` swaps in another
layout).
Live smoke of a unit extra on the 4980 kit with E1 (4982, 2026-11-23, `[L]`, about 26 min for the E1 pair, two arms and the stock arm):
`bash server/evidence/0455/4982/smoke_4982.sh src|build|dry|check|prep|e1|statscmp|arm|end|stock [INST] [ARM]` (a copy of 4986's; claim
first; an extra's counts are in the run's render.log ` | x shown=... foot=...` part: each second on the `units 1s` line, at
the end on the line `units extras totals:` of its own (5273, 2026-12-06; before it the end of `units totals`), collected by lay.py collect under
C5_SMOKE_WORK/pp/<label>/runs-Logs-VP64/).
E1 (statscmp on vs off) of a renderer extra on a VP 5.5 mods-form copy (4938, 2026-12-01, `[L]` on c5h-55-c, about 11 min
for the pair on the REL55-TINY_0008 copy, turns 8 -> 18): `bash server/evidence/0454/4938/smoke_4938.sh build|dry|check|prep|e1|statscmp|end
[INST] [e1on|e1off]` (claim first; `check` stops unless the CP DLL is instance.json's `dll.original_sha256`; `end` puts it
back with `provision.py set-dll --original`). A copy whose `<user>/VP64` holds earlier runs' reports (lay.py prep: "not a
clean start"): with MC-B's yes, `bash server/evidence/0454/4938/vp64aside_4938.sh aside|back <inst>` moves it aside and
back by its SHA-256 list (`back` after `end`).
A main-thread stall probe from a second process, no input (0720, 2026-11-23, `[L]`): `python -I shell/evidence/0720/hangprobe.py sample
--pid <game pid> --seconds S --out F.csv` (WM_NULL SendMessageTimeout 200 ms every 250 ms + IsHungAppWindow; prints the unanswered
spans); `hangprobe.py activate --pid P on|off` posts WM_ACTIVATE so the EXE runs its hook install / unhook. The live kbhook check and its
stock arm: `B=<build_server out> SH=<shell build> bash shell/evidence/0720/live_0720.sh prep|patch|stock|end <inst>` (about 6 min per
arm on a Tiny save).
A live terrain check that needs a natural wonder the EXE does not know (0613, 2026-11-24, `[C]` the driver; live results in
[live-terrain.md](../05-graphics-composition/live-terrain.md) 8.13.5): launch with `cli.py -i <inst> launch --env
C5_RENDER_LIVE_TEST_UNKNOWN_WONDERS=FEATURE_ULURU,FEATURE_KILIMANJARO` (TEST ONLY: the server's producer takes those stock
wonders as unknown; the mod set has none of its own). The whole check, four loads with the option on and off:
`bash server/evidence/0613/live_0613.sh build|dry|check|prep|run|end|compare [inst]` (0717's form; owner `C5_0613_OWNER`).
`[Extras] FixUnknownWonderBase = 0` on an instance after `lay.py prep` (restored by hash by `lay.py restore`): the `run` step's
in-place edit of `<user>/VP64Options.ini` (the commented default line made `FixUnknownWonderBase = 0`, or an `[Extras]` block appended).

A beta's release installer on a VP 5.5 instance, a save copy loaded, leader screens pictured (0844, 2026-11-27, `[L]` on c5h-55-a):
```
bash server/evidence/0844/drv_0844.sh <inst> install|putsave|launch|dismiss|stop|collect <tag>|rmsave|remove   # EXE0844= another installer (its SHA-256 is checked: edit EXE_SHA)
bash server/evidence/0844/drv_0844.sh <inst> gfx 8 1 ; ... gfxrestore              # MSAASamples / AllowLeaderAA, the ini backed up and put back by SHA-256
bash server/evidence/0844/drv_0844.sh <inst> composite <dll> ; ... compositeback   # a test composite into the installed layout, manifest rewritten, back by hash
bash server/evidence/0844/lc_0844.sh <inst> <arm>                                    # map steps stamped + pictures, leader screens, an AI turn
bash server/evidence/0844/sv_0844.sh <inst> <arm>                                    # the strategic view on (ToggleStrategicView from MiniMapPanel), pans, zooms, off
python -I -X utf8 server/evidence/0844/stats_0844.py <shell_composite.log> <steps.tsv> # the composite's counters per step
python -I -X utf8 server/evidence/0844/leader_0844.py <inst> <png> "<what>" [--skip N] # an AI leader screen on the human turn, pictured, closed by Goodbye
```
The stand-in test of a leader screen's frames (no UpdateViews) against the scene-target rules, with the shell build of 1.5 and
`C5_FRAME_BUILD` as in 2.2, through `quietlock.py run` (about 1 min; 2.5 min with test_msaa.py): `PYTEST_DISABLE_PLUGIN_AUTOLOAD=1
python -X utf8 -m pytest -q -p no:cacheprovider shell/tests/test_leader_scene.py shell/tests/test_msaa.py` (0844, 2026-11-27, `[L]`:
16 passed on main with the fix three times; 2 of test_leader_scene's 3 fail on 7b58a8214 without it).
`ROOT0844=F:/c5-instances` (or the C: root) skips the slow `pool.py list`. Traps: on a VP 5.5 cp + vp load (no EUI compat
mod) the EXE shows `Texture Load Error ... DC45_WorkerPlanner.dds` at every load; it holds the EXE, and when it opened
before the fog's install, 120 s after the EXE's first drawn map frame the fog's slow-load bound ends the game (the patch
popup follows after OK); press its OK at once (a coordinator's override; COMMON 29). Tick `cp,vp,eui` (frontend.py's
default) on an EUI instance and the box does not come (5091, 2026-12-01: terrain-bake-slow-first-use.md 7.8;
`server/evidence/5091/drv_5091.sh` holds and presses it on purpose under a grant). A CP-only NEW game on an EUI instance (`prep_new.py ... "cp"`) raises it before the game starts (5295, 2026-12-07, `[L]` c5h-55-d): there the plain `cli.py dismiss --button OK --requested-by ...` refuses (exit 2, no human turn for the settled-save check) and so does `cli.py stop` (exit 2, a dialog is open): plan the override with the MC before such a launch, or make the CP-only save on a copy without EUI (`../03-dll-engine-boundary/upstream-lua-fixes.md` 19.5).
Since 5090 (2026-12-02, `[L]` on c5h-55-c with `cp,vp` and with `cp`) `tools/harness/diplo.py` arms on EUI's own leader
screen too (the cp + vp or cp-only load without the EUI compatibility mod; `diplo arm` prints `ui=eui`) and `turns.py
wait` passes AI leader screens; before, it refused with `LeaderHeadRoot has no OnClose` and the wait stalled (exit 3).
A branch older than 5090 still needs the old answer: REFUSE by a posted click at (0.459, 0.978), the deal screen's
button, as `lc_0844.sh` does; a human-opened leader screen closes with Goodbye at (0.501, 0.980) (0.945, 0.953 on the
EUI layout, 3.5d2). One AI-contact turn on a claimed copy: `bash tools/harness/evidence/5090/drv_5090.sh <inst> snap`,
`dllia`, `new A "cp,vp"`, `contact A`, `stop`, `dllback`, `saves-back --remove-new` (`C5_HARNESS_BIN` a copy, 3.5d2;
about 4 min per game on C:) · run-and-drive-the-game.md 12.2. Never edit a driver script
while it runs (bash reads it as it goes: a syntax error at the next line). One load to the leader screen about 3 min on F:.
On a VP 5.4.8 instance (9087, 2026-11-27, `[L]` on c5h-new-b; release-builds.md 8.6): the installer refuses the provisioned
test DLL (exit 7, "not one of a Vox Populi release"): keep the instance's DLL by SHA-256, then `python -I tools/instances/provision.py
set-dll <inst> --dll <tier work>/inputs/player-x86/CvGameCore_Expansion2.dll`, and after the removal set-dll the kept copy back and
check its hash. A met AI at peace on a small 5.4.8 save: the HI kit's HI-KIT-AI-DEMAND (Tiny, turn 9; mods cp,vp,eui). Under EUI the
Goodbye button is at (0.945, 0.953), so leader_0844.py's click at (0.501, 0.980) leaves the screen up: click
`python -I tools/harness/cli.py -i <inst> click 0.945 0.953` (or use a copy of the script with that position).

The strategic view's live check, three arms on one VP 5.5 mods-form instance (0866 step 2, 2026-11-28, `[L]` on c5h-55-a; the
scripts in `server/evidence/0866/`): stock with the vp55-ia DLL, the 0.1b5
installer as shipped, the same layout with a test `shell_composite.dll`; one load of the kit save's copy each:
```
C5_HARNESS_BIN=<main checkout>/tools/harness/native/bin bash server/evidence/0866/run_0866fix.sh <inst> <shell build>/bin/shell_composite.dll [stock shipped fix unlay end]   # W0866 work folder, OWNER0866 claim owner; <arm>-resume for a game already at its load screen
python -I -X utf8 server/evidence/0866/stats_0866.py <shell_composite.log> <steps.tsv>              # per-step counters, with notmap
python -I -X utf8 server/evidence/0866/blackpix_0866.py <W>/inst-<inst>/seq-stock <W>/inst-<inst>/seq-fix <W>/inst-<inst>/seq-fix/dump   # black share of the strategic area against stock
bash server/evidence/0866/drv_0866.sh <inst> inibak ; ... inicheck   # UserSettings.ini (G saves GridOn) and GraphicsSettingsDX11.ini by SHA-256 before any key press, back by hash
bash server/evidence/0866/drv_0866.sh <inst> dllia ; ... dllback     # the vp55-ia DLL for a stock arm, back by hash
```
TRAPS: VP 5.5's release DLL (fd2fc01f, the at-rest DLL of c5h-55-a) has no Lua channel: a stock arm launched with it stays on the
load screen (`dismiss` and `ingame` see a dead channel) and `cli.py stop` refuses; use the `-ia` DLL. Esc with no popup open opens
the game menu: check `UI.IsPopupTypeOpen` first. PrintWindow pictures of the strategic view can be all black (4.10) · about 2 h for
the three arms · [shared-texture-and-compositor.md](../05-graphics-composition/shared-texture-and-compositor.md) 16.13.

The EXE's texture handle table (12,287 handles; full = textures created after it draw black) and the terrain pool
globals of a running game, read only, build 4390913 only; plus a graphics-ini arm driver (backup and restore by
SHA-256), a plain Civilization V game (no mods, no Lua channel: driven by clicks, ended by the game's own Exit to
Windows) and a main-menu-only launch (0871, 2026-11-30, `[L]` on c5h-a):
```
python -I server/evidence/0871/handles.py --pid <game pid from cli.py status --json> [--json OUT]
bash server/evidence/0871/drv_0871.sh <inst> dll|gfx <base|tdet0|tdet1|tdet0c16>|putsave <src> <name>|launch <save>|handles <tag>|shot <tag> "<what>" <result>|stop|gfxrestore|dllback|rmsave <name>
bash server/evidence/0871/drv_0871.sh <inst> plain          # a new Tiny game WITHOUT mods; then cli.py click 0.4995 0.750 (Begin Your Journey, 2554 x 1411)
python -I tools/harness/frontend.py -i <inst> restore ; python -I tools/harness/cli.py -i <inst> launch   # main menu only (about 70 s); cli.py stop there
```
`W0871` work folder (default `C:/c5-64bit-work/0871/run`), `C5_OWNER0871` claim owner. A plain game's stop: Esc, Esc,
Exit to Windows at (0.4995, 0.548), Yes at (0.4995, 0.511), then `cli.py stop` (restores the front end); remove its
`Saves/single/auto/AutoSave_Initial_*` after. Load of a Tiny save about 2 min, huge turn 418 about 3.5 min ·
[terrain-detail-0-interface-icons.md](../02-exe-internals/terrain-detail-0-interface-icons.md) 2-4.
Main-menu handle series, the options menu's Accept through the Lua channel, and an off/on pair with a release installer
(0984, 2026-11-30, `[L]` on c5h-a and c5h-55-c; each run needs MC-B's per-job grant on desk 0136, the workstation included):
```
export ROOT0984=C:/Users/<you>/c5-instances C5_OWNER0984=<claim owner>       # IS55=1 for a VP 5.5 instance (its -ia DLL)
bash server/evidence/0984/drv_0984.sh <inst> inibak ; bash server/evidence/0984/drv_0984.sh <inst> dllia
bash server/evidence/0984/menu_series.sh <inst> "m-l1:TerrainDetailLevel=1" "m-l1c16:TerrainDetailLevel=1,Terrain64Chunks=16"   # about 1.7 min per arm
bash server/evidence/0984/commit_series.sh <inst> "<path of a save to copy>" "c-4096:-" "c-100:Terrain64Chunks=100"            # about 2.3 min per arm
bash server/evidence/0984/pair_series.sh <inst> <save copy name> off-c16 off-uncapped on-c16                                  # installer laid and removed
bash server/evidence/0984/drv_0984.sh <inst> dllback ; ... rmsave <name> ; ... inirestore
```
TRAP `[L]`: `frontend.py menu-ready` answers "ok" before the main menu is up (5 texture handles at its answer, 7,378 a
minute later); `drv_0984.sh menu` waits for Lua.log's "MainMenu: Restoring MainMenu UI" and a handle count steady for
20 s. At the main menu `cli.py stop` needs `--human-turn-hook tools.harness.turns:stop_readiness` (without it: "refused:
... stop needs a human-turn check"). Work folder `W0984` (default `C:/c5-64bit-work/0984/run`) ·
[terrain-detail-0-interface-icons.md](../02-exe-internals/terrain-detail-0-interface-icons.md) 6.

The texture handle table on **any** EXE build that `tools/exebuild/addr_match.py` carries from 4390913 (26577625
included; 5193, 2026-12-04, `[L]` on c5h-55-a, about 2 s, the carried addresses only in a local cache, D202):
`python -I server/evidence/5193/handles_x.py --pid <game pid> --old %USERPROFILE%/c5-instances/c5h-a/install/CivilizationV_DX11.exe [--json OUT]`.
The modules of a 32-bit game process (`tasklist /m` from a 64-bit shell lists only the WOW64 ones):
`python -I server/evidence/5193/mods.py --pid <pid>`. A 43-civ CP-only arm with a turn and camera looks:
`server/evidence/5193/drv_5193.sh` (set-up phases delegate to 0900's driver) and `tarm_5193.sh INST TAG "KEYS" N UNTIL "WHAT"`
(about 4 min an arm on F:). **TRAP (5193, 2026-12-04):** `vp64helper.exe` run by hand from an instance's CP folder
without `--config`, `--options` and `--vp64-options` acts on the REAL user's Documents (its defaults), not the
instance's: always pass all three for the instance's files (`drv_5193.sh helper`) · [fork15-banners-min-terrain.md](../05-graphics-composition/fork15-banners-min-terrain.md).

### 3.5b I want a new game with a chosen civilisation, then a save of it (0766, 2026-11-25, `[L]`)
```
C5_FRONTEND_ASSETS=<a copy of 0580's fe-assets: the skill's MainMenu.lua + human=> python -I -X utf8 -c "import sys; sys.path.insert(0,'.'); from tools.harness import frontend; from tools.harness.instance import Instance; frontend.prepare(Instance.load('<inst>'), ('cp','vp','eui'), None, new_game='map=Continents;size=WORLDSIZE_TINY;ais=3;minors=-1;speed=GAMESPEED_STANDARD;handicap=HANDICAP_PRINCE;human=CIVILIZATION_POLYNESIA', restore_first=True)"
python -I tools/harness/cli.py -i <inst> launch ; python -I tools/harness/frontend.py -i <inst> dismiss
python -I tools/harness/lua.py --instance <inst> --state InGame -f tools/instances/evidence/0766/found.lua     # capital where the settler stands
python -I tools/harness/lua.py --instance <inst> --state InGame -f tools/instances/evidence/0766/choose.lua    # before EVERY turns.py end
python -I tools/harness/turns.py end --instance <inst> ; python -I tools/harness/turns.py wait --instance <inst> <turn before>
python -I tools/harness/lua.py --instance <inst> --state InGame -f <save.lua with @NAME@ replaced>              # file in ModdedSaves/single
python -I tools/harness/lua.py --instance <inst> --state InGame -f tools/instances/evidence/0766/info.lua      # turn, civ, majors, units
```
Needs an -ia DLL (the Lua channel), the claim, C5_HARNESS_BIN (the main checkout's `tools/harness/native/bin` when the
worktree has no build). `human=` exists only in 0580's copy of MainMenu.lua (`C:/c5-64bit-work/0580/fe-assets/`).
TRAP (5222, 2026-12-05, `[L]` c5h-55-a, stock -ia and 0.1b7 alike): `turns.py end` (`CONTROL_FORCEENDTURN`) never runs
the human player's queued missions: a worker on Route To made no build progress and did not move over 5 turn ends, and
`Game.DoControl(ControlTypes.CONTROL_AUTOMOVES)` did not move it either. Only what the order itself does (its first
step, at once) is seen; a check of a multi-turn order needs another way to end the turn (not found yet) ·
[unit-controller.md](../05-graphics-composition/unit-controller.md) 21.4. The live check of a worker's Route To, stock and
product (pick, route, pictures): `REPO5222=<worktree> bash server/evidence/5222/run5222.sh stock|product|cleanup`
(`ROUTE=shipped` for beta 7 as shipped, `RECORD=<new folder>` for a render bundle) · about 10 min per arm on F:.
Without `choose.lua` a forced turn end with an empty city queue raises the -ia DLL's continuable assert
CvPlayer.cpp:34626 (a box: D155). New game to the load screen about 3 min on C:; 8 Tiny turns about 2 min ·
[headless-and-parallel-testing.md](headless-and-parallel-testing.md) 6.5.
The -ia DLL of Release-5.5 itself: runbook 1.9 in a worktree of the fork at Release-5.5 with
`git apply tools/d10/evidence/0766/ia-b0bce8c2f-0766.patch` and a version stub (or a take, which picks the patch by
base, IA_PATCHES row 0766); about 7 min under load.

### 3.5c I want a new game on a chosen map script or World Builder map, on a modpack instance with a release laid (5093, 2026-12-01, `[L]`)
```
bash server/evidence/5093/drv_5093.sh <inst> install                     # EXE5093 = the installer (default beta 6's); W5093 work folder
bash server/evidence/5093/drv_5093.sh <inst> new Europe WORLDSIZE_HUGE 5   # map = script or .Civ5Map basename; size; AIs
bash server/evidence/5093/drv_5093.sh <inst> grid 10                     # the newest run's feed / field / fog / LOUD / FAILED lines
bash server/evidence/5093/drv_5093.sh <inst> mapput Assets/DLC/Expansion/Maps/Europe.lua Europe_5093 ; ... maprm Europe_5093
bash server/evidence/5093/drv_5093.sh <inst> swapsrv <build_server out>/bin ; ... swapsrv back   # server.exe only, by SHA-256
bash server/evidence/5093/drv_5093.sh <inst> turns 22 ; ... stop ; ... collect <tag> ; ... remove
```
`new` makes the skill's front end with a World Builder lookup (`mkassets.py`: `Modding.GetMapFiles()` by basename) and
stops at once when the menu prints "cannot start" (it waited 10 min before). `mapput` puts a copy of a stock map script
under its own name in the instance's Maps folder with `handler_off.lua` on top: the engine then finds no Lua error
handler and the script's `GetMapInitData` grid and wrap reach the DLL under the patch (they do not otherwise: ticket 5094);
the game's file is never committed. A beta-6-based server.exe: `git archive` beta 6's tools commit, `git apply` the
change, `server/build_server.py --src <copy of the pin's src> --deps <copy of beta 6's deps-pgo3> --config release
--offline --no-proxy` (137 s); swap it alone (main's wire files moved since beta 6, so main's server.exe is not swapped
into beta 6). New Huge game to the map about 4 min; 22 early Huge turns (5 AIs) about 5 min · TRAP `[L]`: a World Builder map
does not start on beta 6 (known-crash-causes.md K45, ticket 5100) · TRAP `[C]`: on a mods-form copy the five
`DLC_SP_Maps` maps (Bering Strait) are not in `Modding.GetMapFiles()`, VP's modinfo blocks that DLC (ticket 5110,
[civ5map-format.md](../03-dll-engine-boundary/civ5map-format.md) 11); see what a copy offers with
`python -I server/evidence/5110/map_listing.py C:/.../install "C:/.../Documents/My Games/Sid Meier's Civilization 5"` ·
[fog-of-war.md](../05-graphics-composition/fog-of-war.md) 15.

### 3.5c2 I want a new game whose map script stops with a Lua error, on stock, a release and a fix (5369, 2026-12-08, `[L]`)
```
bash server/evidence/5369/drv_5369.sh <inst> mapput Communitu5369 ; ... maprm Communitu5369   # VP's Communitu_79a + VP #13365's stop
bash server/evidence/5369/drv_5369.sh <inst> newstock Communitu5369 WORLDSIZE_SMALL 3     # patch off: waits for the initial autosave
bash server/evidence/5369/drv_5369.sh <inst> install ; ... new <map> <size> [ais] ; ... watch 40 <tag> ; ... grid
bash server/evidence/5369/build_live.sh C:/c5-64bit-work/<t>    # a release's tools commit + a patch, server AND proxy (109 s)
bash server/evidence/5369/drv_5369.sh <inst> swap <out>/srv/bin ; ... swap back ; ... stop ; ... collect <tag> ; ... remove
```
A MODS-form instance (c5h-55-c: cp, vp, eui and Squads for VP), the 0.1b7h1 installer by default (`EXE5369`). `swap` puts
server.exe AND the proxy of a `build_server.py` out (its `proxy/bin`) into the laid release by SHA-256 and rewrites the
composite manifest (the release starts with them); `build_live.sh` builds them from `git archive` of the release's tools
commit plus a patch over copies of the pin's source and release deps. About 2 min to a Small map, 2.5 min to a Huge one.
TRAPS `[L]`: (1) stock VP's DLL raises the continuable assert `Zero possible players?` (CvTeam.cpp:888) after such a map
script, and `cli.py dismiss --button OK` refuses it ("the settled-save check needs a human-turn check"; `stop` too): ask the
MC for `--coordinator-override` before the stock arm (MC #36096); (2) the release's fatal leaves the helper's D118 popup:
`cli.py -i <inst> dismiss --button Close --patch-popup --requested-by <owner>`; (3) the remover leaves the run's
`Documents/.../VP64/` (reports) and the composite manifest the swap wrote: move them to the work folder by hash; (4) a
stale `VP64Options.ini` on an instance without the patch is not a sign that a patch is laid (the driver reads
`VP64/server.exe`). The fog test of an old commit (failing-first) needs the WHOLE tree: `git archive --format=tar -o
<w>/base.tar <commit> -- . ":(exclude)research" ":(exclude)tracker" ":(exclude)perf/evidence"`, unpack, then its
`test_fow_build.py --out <w>/fowb-base --c5render <a c5render build dir>` (a partial archive fails in render/build.py or on
`tools/exebuild`) · [fog-of-war.md](../05-graphics-composition/fog-of-war.md) 16.4.

### 3.5d I want a test mod from MODS in a new game, units placed by Lua, an off / release / swapped-server series (5107, 2026-12-01, `[L]`)
```
export ROOT5107=F:/c5-instances      # the instance's root (default %USERPROFILE%/c5-instances); W5107 work folder, C5_OWNER5107 claim owner
bash server/evidence/5107/drv_5107.sh <inst> modput ; ... modrm      # the test mod "(9) 5107 Single Unit Test" (its SQL from the ticket) in / out by hash
bash server/evidence/5107/drv_5107.sh <inst> dllia ; ... dllback     # patch-off arm: the vp55-ia DLL (Lua channel) / the release DLL back by hash
bash server/evidence/5107/drv_5107.sh <inst> install ; ... remove    # beta 6's installer (drv_5093.sh / drv_0860.sh)
bash server/evidence/5107/drv_5107.sh <inst> new <tag> ; ... place <tag> "<what>" ; ... units ; ... stop ; ... collect <tag>
bash server/evidence/5107/drv_5107.sh <inst> su 0|back ; ... swapsrv <build_server out>/bin|back   # ServerUnits / server.exe alone, by hash
```
A new Tiny game with cp,vp,eui + the test mod (mods form) or the test mod alone (modpack form), about 2-2.5 min to the
map; `place` puts units next to the start Settler and records one picture. TRAPS `[L]`: (1) a test mod that changes VP's
own rows needs `<References>` to CP and VP in its modinfo, or the mods form applies it BEFORE VP; (2) on the MODPACK form
with beta 6 any extra mod from MODS breaks the server (engine-utility handle lost, no map script, the game ends):
use a mods-form copy; (3) beta 6's installer writes `ServerUnits = 1`; (4) `lua.py` prints the chunk's answer in JSON
quotes; (5) each new game rotates `ModdedSaves/single/auto` into `prev`, dropping older autosaves of the copy; (6) a
game ended by the patch (fog bound) leaves the front end prepared: `frontend.py -i <inst> restore` before `provision.py
verify` · [unit-formations.md](../05-graphics-composition/unit-formations.md) 13.1.

### 3.5d2 I want an AI leader screen opened, pictured and closed; a static-picture leader; off / release arms (5128, 2026-12-02, `[L]`)
```
export C5_HARNESS_BIN=C:/c5-64bit-work/<t>/hbin   # a COPY of the main checkout's tools/harness/native/bin (see TRAP 1)
bash server/evidence/5128/drv_5128.sh <inst> snap ; ... shots 1|back ; ... modput|modrm   # autosaves; UseScreenShots by hash; test mod
bash server/evidence/5128/drv_5128.sh <inst> new <tag> [mod] ; ... leader <tag> "<what>" [--keep --wait 15]
bash server/evidence/5128/drv_5128.sh <inst> comp 20      # the composite's lockstep / insertion lines (nopub, noins, notmap)
python -I tools/harness/cli.py -i <inst> click 0.945 0.953  # Goodbye on VP 5.5 + EUI (0844's 0.501,0.980 misses it)
```
`dllia`, `install` (0.1b6h1 by default, `EXE5128`), `remove`, `stop`, `collect` as 3.5d. New Tiny game about 2.5 min;
the opener meets the first AI by Lua first. `GraphicsSettingsDX11.ini` `UseScreenShots = 1` gives every stock leader its
static picture (no mod needed). TRAPS `[L]`: (1) a worktree has no `tools/harness/native/bin`; pointing
`C5_HARNESS_BIN` into the main checkout's folder made the session's worktree guard refuse every later command (the path
names the repository), so copy the binaries to a work folder; (2) in-game Lua `GameInfo.Leaders` showed the unmodded
`ArtDefineTag` while the mod's change was in the database (`DB.Query` returned it) and the EXE used it: check with
`DB.Query`; (3) the Lua channel is dead while a leader screen is up (it holds CvGame::update) · section 16.16 of
[shared-texture-and-compositor.md](../05-graphics-composition/shared-texture-and-compositor.md).
The same with a composite swapped in by hash, map pans and counters per window (5140, 2026-12-02): `W5140=<work>
C5_HARNESS_BIN=<copy> bash server/evidence/5140/drv_5140.sh <inst> composite <shell build>/bin/shell_composite.dll` (the
manifest rewritten; `compositeback` puts both back by hash), `... leader <tag> "<what>"` (pictures under issue 5140),
`... pan <tag>` (key pans, wheel zooms, one picture), `... collect <tag>`, then `... counts <tag>`: per window between the
stamps in `marks.txt` the `lockstep 1s:` sums (pub_uv, nopub, notmap, nouv, ...) and the `stats` sums (comp_n,
miss_nomatch). Every other phase passes to drv_5128.sh · section 16.17 of the same file. TRAP `[L]`: on a MODPACK copy a
new game without mods autosaves to `Saves/single/auto`, not `ModdedSaves/single/auto` (drv_5128.sh `snap` covers only the
latter): copy both folders before the first new game (5140 lost an earlier test autosave pair that way).

### 3.5d3 I want stock against a branch's server before and after a fix, at a chosen MSAA, on a player's save (5153, 2026-12-03, `[L]`)
```
export ROOT5153=<the instance root from pool.py list>   # skips a pool list (about a minute under load)
bash server/evidence/5153/drv_5153.sh <inst> claim|snap|put           # claim, the auto folder's hashes, the save copy in
bash server/evidence/5153/arms5153.sh O4 UN N4 UN SD S4 SP           # lay old -> arm -> unlay, lay new -> arm, stock arm
bash server/evidence/5153/drv_5153.sh <inst> rmsave|msaarestore|snapcheck|verify|release
```
`lay old|new` lays `build_server.py` outs (`srv-old` = an archive copy of the branch with main's file, `srv` = the branch;
`allb5153.sh` phase `o`), `msaa N` sets `MSAASamples` from a SHA-256 backup, `arm TAG WHAT` = launch, the popup's Close,
the Lua camera (`ice_look.lua`), one Visual Checks shot, the safe stop, the logs. About 3-4 min per arm on C:; on F:
(c5h-55-a) one load sat on the load screen for over 15 min. Traps: (1) `lay.py prep` refuses while `<user>/VP64` exists
(left by earlier owners' patch runs on c5h-55-c): move it aside with a hash list and put it back after
(`server/evidence/5153/vp64aside.sh out|back`, paths for c5h-55-c at its top); (2) the stock arm needs the Lua channel:
the instance's VP 5.5 release DLL has none, so `provision.py set-dll <inst> --dll keep/vp-release/dlls/vp55-ia/...` for
that arm and `set-dll <inst> --previous` after (3.6's traps); a load already started without it: `stop_nolua.py -i <inst>
--settle 60`, then `frontend.py -i <inst> restore`; (3) never edit a driver while an arms script runs (bash re-reads it per
call: one unlay ended with `TAG: unbound variable` after its restore).

### 3.5d4 I want a second game in ONE EXE session: an in-game load, or Exit to Main Menu with a second proxy boot (5163, 2026-12-03, `[L]`)
```
export ROOT5163=<inst root>; D=server/evidence/5163/drv_5163.sh      # W5163 work folder, EXE5163 installer (default 0.1b6h1)
bash $D <inst> snap take ; bash $D <inst> install ; bash $D <inst> putsave <src> <NAME>     # autosaves by hash; installer; save copies
bash $D <inst> swap <dir with server.exe> <shell build bin>                     # optional: a branch's composite/server, by hash
bash $D <inst> launch <BIG>                                                     # prepare --mods cp,vp,eui --load, in game
S=$(date +%s); bash $D <inst> load2 <SMALL>                                     # form A: the game menu's load (same server)
S=$(date +%s); bash $D <inst> menu ; bash $D <inst> menuload <SMALL>            # form B: Exit to Main Menu, MODS NEXT BACK (boot 2), LOAD GAME
bash $D <inst> verdict $S                                                       # exit 0 PASS / 1 FAIL (ackResult 5, cannot install) / 2 undecided
bash $D <inst> collect <TAG> 2 ; bash $D <inst> stop ; bash $D <inst> swapback ; bash $D <inst> remove ; bash $D <inst> snap restore
```
The Lua channel is dead in the front end: form B's menu steps are posted clicks (client fractions at the c5h copies' 2554 x
1410 client). Another client size (read `cli.py -i <inst> status --json`'s `client`; c5h-55-d was 1914 x 1051 on
2026-12-03 from 11:2x after its ini said 1920 x 1080): the controls keep their pixel size, centred, so map each fraction
as `0.5 + (f - 0.5) * 2554 / W` and `0.5 + (f - 0.5) * 1410 / H` (5148 re-take 2's driver copy takes `POS_CLIENT "W H"`:
`tools/release/evidence/5148/retake2/lv/d5163/drv_5163.sh`, also its `click NAME` and `menuwait RUN` phases) · `[L]`.
TRAPS `[L]`: Exit to Main Menu alone keeps the mods active and the same server (no second boot); the modded
single-player menu's BACK deactivates them and the prepared MainMenu activates them again (`shell: boot 2 of this EXE
process`). A run folder count does not show a new boot (`KeepRuns` 10 keeps the count): compare the newest folder's name.
Never edit the driver while a phase of it runs (bash reads the script as it goes: a launch ended in a syntax error).
`cli.py stop` refuses at the front end (no human-turn check): leave the game from a map, or close the D118 popup with
`cli.py -i <inst> dismiss --button Close --patch-popup --requested-by <owner>` after a fatal (the EXE is already gone)
A branch's composite for an OLDER release's installed layout (so it matches that release's proxy): `git archive --format=tar
-o <work>/rel.tar <the release's tools commit>` (one git command), unpack into `<work>/src-rel`, copy the changed files in,
then `C5_SHELL_BUILD="<work>\\shell-build-rel" python -I perf/quietlock/quietlock.py run --who <t> --what "shell build" --
cmd //c "<work>\\src-rel\\shell\\build.cmd"` (about 3 min); `swap` then rewrites `shell_composite.sha256` for the release's
proxy (shell_manifest OK) and takes a server.exe folder too (give one holding the installed server.exe to swap the
composite alone) · one form about 6-8 min · c5h-55-c, impl-5163 · [terrain-decals.md](../05-graphics-composition/terrain-decals.md) 23.


### 3.5d5 I want a save-free embark or move test on a VP 5.5 copy (5168, 2026-12-03, `[L]` c5h-55-d)
```
bash server/evidence/0042/5168/drv5168.sh <inst> claim|stamp|rest|snap take|install|new TAG
python -I -X utf8 server/evidence/0042/5168/e5168.py <inst> setup|case TAG out|in
# then: stop; remove; dllia/dllback; snap restore; final; release (phases of drv5168.sh)
```
The install needs no set-dll when the at-rest DLL is VP 5.5's release DLL. `tree5168.py` lists the user folder WITHOUT
ModdedSaves/Saves (treehash.py's list hashes every save, including copies of the owner's). TRAPS `[L]`: a worktree needs
`C5_HARNESS_BIN` (the main checkout's `tools/harness/native/bin`) or the launch fails "bg_helper32.exe is missing"; a Lua
reveal that meets an AI opens its leader screen and the Lua channel times out until Goodbye is clicked (EUI layout 0.944,
0.953), then the tech Continue (0.434, 0.674) and the natural wonder Close (0.4996, 0.644); a river crossing ends a land
unit's move; a path longer than one turn's moves stops after the first part (give MaxMoves by promotions, SetMoves alone
is not enough); embarked units cannot enter ocean; the embark step ends the move · W237 · [unit-server-scene.md](../05-graphics-composition/unit-server-scene.md) 17.7.5.
5171 (2026-12-04, `[L]` c5h-55-d): `bash server/evidence/0042/5171/drv5171.sh swap|swapback` (a branch server.exe into the
laid 0.1b6h2 copy by hash, and back), `server/evidence/0042/5171/e5171.py` (the embark release against the EXE's
Destroyed) and `clk5171.py` (the Lua clock against wall time, 17-32 ms) · [unit-server-scene.md](../05-graphics-composition/unit-server-scene.md) 17.7.6.
0742's overtaking scene as a live look with any server layout (5176, 2026-12-04, `[L]` c5h-a), on MC-B's GO: `bash
server/evidence/0042/5176/live5176.sh <inst> claim|snap take|rec|snap restore|release` (rec about 6 min; the bundle stays in the
worker's folder).
A walk's stop frames against stock, per EXE frame (5237, 2026-12-05, `[L]` c5h-55-d, 0.1b7; the MC's GO first):
```
D=server/evidence/5237/drv5237.sh; E=server/evidence/5237/e5237.py      # W5237 default F:/c5-64bit-work/5237/run
bash $D <inst> claim ; bash $D <inst> stamp ; bash $D <inst> rest ; bash $D <inst> snap take ; bash $D <inst> install
bash $D <inst> opt ServerUnits 0 ; bash $D <inst> new S                 # arm S: stock's picture (new exports the walk log)
python -I -X utf8 $E <inst> setup ; python -I -X utf8 $E <inst> walk S ; python -I -X utf8 $E <inst> legs S
python -I tools/harness/lua.py --instance <inst> --state InGame "UI.ExitGame() return 'exit asked'" ; bash $D <inst> collect S
bash $D <inst> opt back ; bash $D <inst> swap [BIN] ; bash $D <inst> new P ; (setup, walk P, legs P, exit, collect P as above)
bash $D <inst> swapback ; bash $D <inst> remove ; bash $D <inst> snap restore ; python -I tools/harness/frontend.py -i <inst> restore
bash $D <inst> final ; bash $D <inst> release
python -I -X utf8 $E stops <W>/cases/<ARM>-walk.json                   # per walk: last step, first standing frame, arrival
```
Each case writes `<W>/cases/<ARM>-walk.json` / `<ARM>-legs.json` with the per-walk stop in `stops`; arm P's
`render.log` units totals end in `stops= stands= stop_frames=<arrivals>/<sum>/<max>` (drawn frames from the figures' stop
to the arrival record). About 15 min for both arms. TRAP `[L]`: the first case of each new game meets an AI (the reveal),
its leader screen holds the Lua channel (TIMEOUT): `cli.py -i <inst> key ESC`, then run the case again (a fresh unit).
TRAP `[L]`: the in-game exit (needed for the totals line, 3.7) leaves `new`'s prepared front end in place;
`provision.py verify --quick` fails "front end left patched" until `frontend.py -i <inst> restore` (hold the claim
for it) · impl-5237 · [unit-server-scene.md](../05-graphics-composition/unit-server-scene.md) 23.7.
### 3.5d6 I want farms, roads and resources made by Lua in a fresh game, pictured, stock against installed-patch arms (5174, 2026-12-03, `[L]` c5h-55-c)
```
D=server/evidence/5174/drv5174.sh      # W5174 work folder, C5_JOB_OWNER the claim's owner; MC-B's GO first (a START-REQUEST)
bash $D <inst> stamp ; bash $D <inst> rest ; bash $D <inst> snap take           # build check; DLL + VP64Options.ini by hash; auto saves by hash
bash $D <inst> dllia ; bash $D <inst> new stock ; bash $D <inst> sites stock "<arm>" ; bash $D <inst> stop ; bash $D <inst> dllback
bash $D <inst> install ; bash $D <inst> new p1 ; bash $D <inst> sites p1 "<arm>" ; bash $D <inst> stop
bash $D <inst> opt ServerFarmFields 0 ; ... ; bash $D <inst> opt back           # one key over the installed file, back by hash ([Extras] keys appended)
bash $D <inst> remove ; bash $D <inst> snap restore ; bash $D <inst> final
python -I server/evidence/5174/sheet5174.py <W>/shots <tag>                     # a 2 x 2 sheet of an arm's four pictures (not committed)
```
`sites` runs `site5174.lua`: pick (sites chosen and revealed on the MAIN thread with `Map.UpdateDeferredFog()`), build
(features, resources, roads, farms, main thread), read, a minute's wait, then `shots` (the natural wonder popup closed,
camera per farm, one Visual Checks picture each). About 2.5 min to the map, 3 min per arm's sites and pictures. TRAPS
`[L]`: Lua changes from the channel thread without the fog flush never reach the EXE (no fields, LookAt ignored); a
forest removed by Lua leaves the stock terrain tile stale for minutes (sites are feature-free); a tile next to a new farm
can stay half stale until the camera pans away and back; the reveal can meet an AI: its leader screen kills the
channel ("never picked up") until Goodbye `cli.py -i <inst> click 0.944 0.953`; `UI.IsPopupOpen` is nil, use
`UI.IsPopupTypeOpen(ButtonPopupTypes.BUTTONPOPUP_NATURAL_WONDER_REWARD)`, which still answered false while the popup was up: look at each arm's first picture and rerun `shots` after `cli.py click 0.4996 0.644`; VP's DLL resets a farm plot's continent art
(rice -> Asia, maize -> America) so `Plot:SetContinentArtType` does not hold on a farm · [farm-fields-layout.md](../05-graphics-composition/farm-fields-layout.md) 19.
The road over a rice farm, `[Extras] FixFieldsOverRoads` (5175, 2026-12-03, `[L]`): every builder of the change
(vp64_options.*, srv_farmfields.*, srv_render_scene.*, srv_render_host.cpp, sceneshot.cpp):
`bash server/evidence/5175/b5175.sh o|i|f|fa|1|2b|2c|3` (o options plain + ASan 1 min; i installer schema 3 s; f c5render
+ the farm producer test about 3-6 min; fa the same under ASan; 1 server.exe at the pin 166 s; 2b the R13 builders; 2c
shell; 3 rule A, MC-B's slot) · `C5_5175_SRC/DEPS/ALLB` move the inputs. The live look at a road across a rice farm, key
0 and 1 (5174's site on fresh Tiny games, a branch server.exe swapped into the installed 0.1b6h2 layout), with MC-B's
GO only: `bash server/evidence/5175/drv5175.sh <instance> claim|rest|snap take|install|swap <srv bin>|fix 0|1|opt
ServerFarmFields 0|1|new TAG|arm TAG "ARM"|stop|collect TAG|check TAG|swapback|remove|snap restore|final|release` ·
[extras.md](../05-graphics-composition/extras.md) X3.20.
A live per-figure read of a stock fight (each figure's requested and played action, state, the deaths planned and done) on
an EXE 4390913 copy (5178, 2026-12-04, `[L]` c5h-a), with MC-B's GO: `bash server/evidence/0042/5178/drv5178.sh <inst>
claim|stamp|rest|snap take|pre|dllia|launch|dismiss|ingame`, then `python -I -X utf8 server/evidence/0042/5178/s5178.py <inst>
scene`; `... opts off`; `... case LABEL ATK DEF [DIR] [DUMP_S]` (one non-invasive `cdb -pv` read with `sim5178.cdb` DUMP_S s
after the order; that fight is not timed) or `... batch time|dump|ref`; `python -I server/evidence/0042/5178/cdbsum5178.py
<cdb files>`; end: `stop, dllback, post, snap restore, release`. Needs `C5_HARNESS_BIN` (the main checkout's
`tools/harness/native/bin`). About 6 s a fight, a read 1.5-2.6 s. TRAPS: a `$$` comment in a `$$><` script swallows the
whole script (the file is read as one line: no comments); after launch, `frontend ingame` stays NOT IN GAME
[load_screen_ready] until `frontend dismiss` clicks Continue; a `--target`-only `render/build.py --asan --test` fails
"ASan canary missing" (build the whole ASan tree) · [unit-combat-server.md](../05-graphics-composition/unit-combat-server.md) 18.87.
A `--target`-only `render/build.py [--asan] --target <test> --test -R <name>` in a fresh tree also needs the
`c5r_test_launcher` target built there first (since 5216 every ctest test starts through it): without it ctest reports
`Not Run` / `Unable to find executable .../c5r_test_launcher.exe` and build.py exits `FAILED: tests` (5130, 2026-12-06,
`[L]` F: build tree). Build it with `python -I render/build.py [--asan] --build-dir <tree> --target c5r_test_launcher`
before the test step, as the ASan canary (`--target c5r_asan_canary`); `server/evidence/0042/5130/allb5130.sh` does both.
A per-phase timeline of a stock melee fight with each figure's requested and played action, no pause (5184, 2026-12-04,
`[L]` c5h-b), on MC-B's GO: `bash server/evidence/0042/5184/drv5184.sh <inst> claim|stamp|rest|snap take|pre|dllia|launch`,
then `drv5184.sh <inst> sample 2400` in the background (simfig5184.py, ReadProcessMemory only, build 4390913 only, ends with
the game), `frontend dismiss` at load_screen_ready, `s5178.py <inst> scene` / `opts off`, `bash server/evidence/0042/5184/f5184.sh
<inst> 2` (12 Swordsman x Spearman fights, about 2 min); end: `stop, dllback, post, snap restore, release`. Route S at the same
damages: `TSX=--type2-phase2 bash server/evidence/0042/5184/rs5184.sh <trigger_scene.exe> <out> <cases file>`; tables: `bash
server/evidence/0042/5184/tables5184.sh`. Needs `C5_HARNESS_BIN`. TRAP: trigger_scene's defaults are the library's, not the
server's (`keys5184.py` lists the difference: type2_phase2 only on 2026-12-04); a parity calibration must pass
`--type2-phase2` · [unit-combat-server.md](../05-graphics-composition/unit-combat-server.md) 18.90.
A per-strike read of a stock melee fight with each figure's target (5188, 2026-12-04, `[L]` c5h-b), on MC-B's GO: `bash
server/evidence/0042/5188/drv5188.sh <inst> claim|stamp|rest|snap take|pre|dllia|launch`, then `drv5188.sh <inst> sample 2400` in
the background, `frontend dismiss` at load_screen_ready (retry every 10 s until rc 0; about 1 min), `s5178.py <inst> scene` /
`opts off`, `bash server/evidence/0042/5188/f5188.sh <inst> "sw ww ws"` (24 fights, about 4 min); end: `stop, dllback, post, snap
restore, release`. Route S with named units: `TSX=--type2-phase2 bash server/evidence/0042/5188/rs5188.sh <trigger_scene.exe> <out>
<cases file>`; tables: `bash server/evidence/0042/5188/tables5188.sh`. TRAP: a target whose high half is 0x100 + the figure's own
participant is a friendly figure, not participant 256 · [unit-combat-server.md](../05-graphics-composition/unit-combat-server.md) 18.92.
Figures a fight leaves stuck in a state (5160, 2026-12-04, `[C]`): apply `server/evidence/0042/5160/trace-controller-5160.patch`
for a diagnostic build only (`git apply`; `render/build.py --target c5render`; `build_trigger_scene.py`; `git apply -R`), then
`EXE=<ts> RUNS=<dir> DB=<db> bash server/evidence/0042/5160/riders5160.sh`. Every A-B runner difference explained by held
requests: `allb5160.sh` phase h (`C5R_TRACE_5160_HELD=1` writes `<out>/held5160.txt`) and `ab5160.py`. Open rule A passes on
the queue: `python -I server/evidence/0042/5160/rulea_open.py SINCE [--wait]`. A live look's quick modes: run_4779 switches only
Quick Combat off; a session that needs Quick Movement off too sends GAMEOPTION_QUICK_MOVEMENT false in the same chunk
(run5160.py's form) and reads both back in qc_read_off · [unit-combat-server.md](../05-graphics-composition/unit-combat-server.md) 18.86.
An aircraft rebased live so stock hides it (FixAirBases shows it), on a release's installer-laid VP 5.5 copy, with the
scene recorder, composite back-buffer dumps and the unit-shadow lines (5195, written 2026-12-04; `[L]` run 2026-12-05
20:56-21:4x on c5h-55-d with beta 7's installer, about 45 min from install to restore, each launch about 2 min to the
map; `ROOT5195=<instances root>` skips the slow `pool.py list` of every phase), on the MC's GO (`OWNER5195`, `ADDR5195`, `DOCS5195`, `W5195`: the claim's
owner, its queue address, the documents and work folders; defaults impl-5195 and `F:/c5-64bit-work/5195/`, 2026-12-05): `D=server/evidence/0455/5195/drv5195.sh; EXE5195=<installer>
EXE5195_SHA=<sha prefix> C5_HARNESS_BIN=<a COPY of the harness bin> bash $D <inst> claim|stamp|rest|snap take|install|new
T1|scene|savegame C5H-5195-SETUP|stop|recon 3600|launch C5H-5195-SETUP|live T2|bundlewait 600|lines T2|stop|recoff|rmsave
C5H-5195-SETUP|remove|snap restore|final|release` (`rebase5195.lua`: three cities and two fighters by Lua, F1 rebased A -> B,
a control fighter created in C; `dump5195.py`: dumps, never PrintWindow). TRAPS `[L]`: after the load the EXE opened the
capital's city screen, which holds the camera (`lookB`/`lookC` did not move it): close it on the main thread with
`Events.SerialEventExitCityScreen()` before `UI.LookAt` (`lua.py ... -f server/evidence/0455/5195/exitcity5195.lua`); the recorder's span starts at published
frame 3600 (about 2 min after the first present), so start `live` the moment `launch` ends or the bundle shows the state
before the rebase; each Lua call took 20-40 s under load. Which shadow is whose: a removal pair at the same camera
(`bash server/evidence/0455/5195/removal5195.sh <inst> <out>`: dumps, the units killed by `kill5195.lua`, dumps; about 40 s)
and a per-area luminance difference (`python -I server/evidence/0455/5195/rmdiff5195.py BEFORE AFTER OUT.png 12`) · [extras-units.md](../05-graphics-composition/extras-units.md) "4985 shadows".
A live-terrain change (IGE's mountain and lake calls) after VP's farms, the release installer as shipped against a branch's
server.exe (5227, 2026-12-05, `[L]` c5h-55-c, about 13 min for both arms), on the MC's GO: `D=server/evidence/5227/drv5227.sh`
(`C5_JOB_OWNER` the claim's owner, `W5227` the work folder, `EXE5227` the installer, checked by SHA-256): `bash $D <inst>
claim|stamp|rest|snap take|install`, then per arm `new TAG` (a Standard new game, about 2.5 min) and `case TAG` (3 farms
farthest from the first unit by `farms_5227.py`, a mountain next to it by `lt.py set --pt PLOT_MOUNTAIN`, `lt.py apply lake
--near`, three stills, the render.log live-terrain lines), `stop`, `collect TAG`; `swap <srv bin>` before arm B,
`swapback` after; end `remove|snap restore|final|release`. A camera move away and back: `python -I tools/harness/cli.py -i
<inst> key LEFT --hold 1500`, then `... key RIGHT --hold 1500` (hold in ms). TRAP: the last line of `case` exits 1 when
the arm has no `live` line (a grep count of 0), so arm A ends 1 by design · [live-terrain.md](../05-graphics-composition/live-terrain.md) 11.12.

### 3.5d7 I want a player's save on the installed release at a chosen graphics setting, a natural wonder in view, an in-game reload, and a branch's server.exe built for THAT release (5341, 2026-12-07, `[L]` c5h-55-c, 0.1b7h1)
```
D=server/evidence/5341/drv5341.sh          # W5341 work folder, EXE5341/EXE5341_SHA the installer; owner impl-5341a by default
bash $D <inst> claim ; bash $D <inst> stamp ; bash $D <inst> rest ; bash $D <inst> snap take ; bash $D <inst> install
bash $D <inst> put <save copy>.Civ5Save <NAME>                     # by hash, never over an existing save
bash $D <inst> gfx TextureQuality 0                                 # GraphicsSettingsDX11.ini kept by SHA-256 first
RELOAD=1 bash server/evidence/5341/arm5341.sh <inst> <TAG> <NAME>  # load, find + LookAt the wonder, shots at 5/20/50/120 s, in-game reload, shots
bash $D <inst> stop ; bash $D <inst> collect <TAG> ; bash $D <inst> swap <folder holding server.exe> ; ... ; bash $D <inst> swapback
bash $D <inst> gfx back ; bash $D <inst> rmsave <NAME> ; bash $D <inst> remove ; bash $D <inst> snap restore ; bash $D <inst> final ; bash $D <inst> release
```
About 4 min per arm on a Huge T32 save (load about 70 s). `uluru5341.lua find` lists every natural wonder (R = revealed)
and `look` moves the camera to Uluru. A server.exe for an installed RELEASE must be built from that release's repository
commit (`tools_commit` in `VP64/manifest.json`): TRAP `[L]` a server.exe built from main over 0.1b7h1's proxy ends the
game at the handshake (`dll-boot`, "wire protocol mismatch: the patch's proxy ... sends no wire protocol number", the
patch popup; close it with `cli.py -i <inst> dismiss --button Close --patch-popup --requested-by ...`). Working form:
`git archive` the tools commit into a work folder, `git apply --ignore-whitespace` the branch's diff of the files you
changed (the server's own files may not apply on an older tree: apply the library part alone), a `git clone --shared
--no-checkout` of the fork checked out at the release's x64 DLL commit (`fork_identity.py set` on it), then from the
archive folder `python -I perf/quietlock/quietlock.py run ... -- python -I -X utf8 server/build_server.py --src <clone>
--unlocked --deps <a release-pgo deps copy> --config release --offline --no-proxy --repo-commit <tools commit> --out
<work>/srv-rel` (69-96 s; `server/evidence/5341/buildrel5341.sh`). Main's build is named `VP64Server.exe`, the release's
`server.exe`. Which texture the EXE binds to a dropped model draw: a DIAGNOSTIC composite
(`server/evidence/5341/diag5341-unit_filter.diff` on the release tree's `shell/composite/unit_filter.cpp`, one `DIAG5341`
line per new t2-t4 texture: desc and the tap's identity), built with the release tree's shell build, laid with `COMP=<its shell_composite.dll> bash $D
<inst> comp lay` (the installed DLL and the manifest's `composite` line kept by SHA-256) and put back
with `comp restore`; then `python -I server/evidence/5341/cubehash5341.py <copy of a .dds> <identity hex>` names the face
and level of a cube that holds it. TRAP `[L]`: at Texture Quality Low the EXE reads the `Resource/DX9_Low/*DX9Low.fpk`
copies; search those packs too (`research/05-graphics-composition/evidence/9012/fpk.py list`) ·
[landmark-renderer.md](../05-graphics-composition/landmark-renderer.md) 7.11.

### 3.5e I want the same map twice: fixed seeds, a new game, the map plot by plot, two arms compared (5113, 2026-12-01, `[L]`)
```
bash server/evidence/5113/drv_5113.sh <inst> snap ; ... seed 13750 ; ... install     # EXE5113 = the installer; W5113 work folder
bash server/evidence/5113/drv_5113.sh <inst> asp A|B|show|back                    # one VP file swapped by hash (5113's)
ARMS5113="B A B A B A" bash server/evidence/5113/series_5113.sh <inst>           # per arm: asp, new (Huge Continents), dump, stop
python -I -X utf8 server/evidence/5113/mapdump.py cmp <W>/inst-<inst>/map-1B.tsv <W>/inst-<inst>/map-2A.tsv   # exit 0 equal
bash server/evidence/5113/drv_5113.sh <inst> remove ; ... seed back
```
`seed N` sets `MapRandSeed` and `SyncRandSeed` in the copy's `config.ini` (kept by SHA-256; `seed back` restores it;
remove the patch first, its helper keeps a copy of config.ini); with both fixed, a new game with the same setup makes
the same map. `mapdump.py dump` reads every plot through the Lua channel (plot type, terrain, feature, resource and
quantity, river edges, area, continent art, improvement, owner) and each player's start plot, 4 rows per call; `gen
LUA.LOG` prints the map script's seconds from "Map Script: Generating Map" to its last line (on the workstation an
indication only, D106). New Huge game to the map about 4-5 min on C:.
With map options and a VP file swapped three ways (5116, 2026-12-02, `[L]`, instance on F:):
```
bash server/evidence/5116/drv_5116.sh <inst> snap ; ... seed 5116 ; ... install   # EXE5116 = the installer; W5116 work folder
bash server/evidence/5116/series_5116.sh <inst> "5A-hot:A:ContinentsPlus:TXT_KEY_MAP_OPTION_TEMPERATURE:3,TXT_KEY_MAP_OPTION_RAINFALL:2" 12G:G:Europe
python -I -X utf8 server/evidence/5116/bands.py <W>/inst-<inst>/map-5A-hot.tsv <W>/inst-<inst>/map-6G-hot.tsv <W>/inst-<inst>/resources.txt
bash server/evidence/5116/drv_5116.sh <inst> mmu back ; ... remove ; ... seed back ; ... saves-back --remove-new
```
`mkassets.py` adds `newGameSetup` "mapopt=NAME:VALUE,..." (the map script's options by name, as Advanced Setup sets them;
`dump` reads them back with `Map.GetCustomOption`); a worktree needs `C5_HARNESS_BIN` (the driver defaults it to the main
checkout's `tools/harness/native/bin`); `git -C <clone>` in a script file, not on the command line (the worktree
guard). New Standard game to the map 6-15 min on the busy workstation; a series touches `STOP` in the work folder to
end before the next arm.
Two VP files swapped together by hash (today's rows T, the combined rows C from a TEST installer's payload, a variant
C2 made by `variant_5131.py`), with the patch OFF on a VP 5.4.8 mods copy (the shipped bytes are the same for 5.4.8 and
5.5) (5131, 2026-12-02, `[L]`, c5h-new-a under `%USERPROFILE%/c5-instances`):
```
export ROOT5131=$(cygpath -m "$USERPROFILE")/c5-instances      # the copy's root (default F:/c5-instances); W5131 work folder, EXE5131 installer, PAY5131 its payload/vpfix, VAR5131 variants
bash server/evidence/5131/drv_5131.sh <inst> snap ; ... seed 5131 ; ... files show
bash server/evidence/5131/series_5131.sh <inst> 1T-cont:T:Continents 2C-cont:C:Continents 7C2-amaz:C2:Amazon_XP ...
python -I -X utf8 server/evidence/5113/mapdump.py cmp <W>/inst-<inst>/map-1T-cont.tsv <W>/inst-<inst>/map-2C-cont.tsv
bash server/evidence/5131/drv_5131.sh <inst> files back ; ... seed back ; ... saves-back --remove-new
```
`arm` (one per series item) = 5116's `new` + `dump` + `mapdump.py gen` (map script seconds from Lua.log, an indication
only, D106) + the safe stop; one line per arm in `<W>/inst-<inst>/results5131.tsv`. On a modpack copy the driver
delegates to 5120's (both save trees, Tiny games, `MAP5131`). TRAP `[L]`: with the patch installed, run `seed N`
BEFORE `install` (snap ; stamp ; seed ; install), or `seed back` restores the post-install config.ini (the helper sets
six `[DisableSystems]` keys to 1 on install); fixed on c5h-55-mpk on 2026-12-02 by setting those keys back to 0, which
gave the pre-install hash.
On the modpack form, a VP map script or UI file swapped by hash, a Lakes Tiny game per arm, and a check inside a popup's
own Lua state (5120, 2026-12-02, `[L]`, c5h-55-mpk2 on F:):
```
bash server/evidence/5120/drv_5120.sh <inst> snap ; ... stamp ; ... install ; ... seed 5120    # EXE5120 = the installer
bash server/evidence/5120/drv_5120.sh <inst> new 1PA "TXT_KEY_MAP_OPTION_RESOURCES:3,TXT_KEY_MAP_OPTION_BODIES_OF_WATER:1"
bash server/evidence/5120/drv_5120.sh <inst> dump 1PA ; ... trade 1PA     # trade only from turn 1 (turns.py end first)
python -I tools/harness/lua.py --instance <inst> --state ChooseTradeUnitNewHome --timeout 120 -f server/evidence/5120/tradeui.lua
bash server/evidence/5120/drv_5120.sh <inst> lua lakes|trade A|P|show|back ; ... remove ; ... seed back ; ... saves-back --remove-new
```
The driver finds the form itself (modpack: the files under `Assets/DLC/VP_MODPACK/Mods/`, no mods activated,
`C5_FRAME_CAP_AFTER=shell_composite.dll`) and snaps both `ModdedSaves/single/auto` and `Saves/single/auto`. Traps: in
the modpack form VP's map scripts have no row of their own: `GameInfo.MapScripts` lists `Assets\Maps\Lakes.lua` with
VP's name `TXT_KEY_MAP_LAKES_VP` (the VFS serves the pack's file for the base path), so `map=lakes`, not a path; with
a busy F: the Lua channel misses its 15 s (`--timeout 90`); city states found their cities in turn 1, so a set-up
that needs them runs after one `turns.py end`; `lua.py --states` lists a popup's state (`ChooseTradeUnitNewHome`); its
Player objects are userdata with a protected metatable (a method cannot be wrapped).
The same check OFFLINE, no game and no place: a VP map script before and after a Lua change, run in a plain Lua 5.1 on a
stand-in map API, seed by seed (5149, 2026-12-02, `[L]`, workstation, about 4-16 s per arm):
```
python -X utf8 server/evidence/5149/mapgen_5149.py [--clone C:/c5-64bit-work/5149/cpd] [--seeds 5149,1,2] [--cases STANDARD:2,HUGE:1]
python -X utf8 server/evidence/5149/mapgen_5149.py --mutate --seeds 5149 --cases STANDARD:2 --out <scratch>.tsv   # negative control: expect DIFFERENT
```
Plain python (lupa from the user site, `lupa.lua51`). `include()` is answered from the clone's `Release-5.5` tree by file
name (MapmakerUtilities.lua = the table's fixed file by `vp_lua_fixes.apply_chain`, VPUI_core.lua empty); the base game's
IslandMaker.lua and TerrainGenerator.lua are not there, so island groups are skipped; the plots, landmasses and
`Map.Rand` are `server/evidence/5149/mock_5149.lua`'s own. It proves a changed Lua function returns the same on the
inputs the script's phase gives it, not that the game's maps are equal; for another script or phase, copy the driver
and change the Lua `DRIVER` text (missing engine calls fail with `mock_5149: no plot method X`; add them to the mock).
Lines from impl-5149.

A net message sent through the Lua channel on a game with the patch, pin against fix (5132, 2026-12-02, `[L]`):
`sh server/evidence/5132/drv_5132.sh <inst> dll <fix DLL>` (the DLL and the manifest's `x64_dll.sha256` by hash),
`sh server/evidence/5132/arm_5132.sh <inst> <tag> <msg> [watch s]`, `sh server/evidence/5132/fix_arm_5132.sh <inst> <fix DLL>`;
the refusal lines are in `<run>/Logs/custommods.log` (lower case). On a saturated F: a launch can stall before its window (25 s CPU,
no log): use a C: instance. Lines from impl-5132 (#28015).

Two VP map-generation files swapped by hash (R = Release-5.5.1's, F = the table's shipped files, staged by
`build_installer.stage_vpfix`) on a VP 5.5.1 mods copy with a released installer laid, Standard and Huge, with the
start-placement spans (5575, 2026-12-13): the whole SLOT in one script, START, recheck, set-up, arms, clean-up, END:
```
bash server/evidence/5575/slot5575.sh c5h-551-b        # W5575 work folder, EXE5575 installer (0.1b8h1 for VP 5.5.1), ARMS5575
python -I -X utf8 server/evidence/5113/mapdump.py cmp <W>/inst-<I>/map-S1R.tsv <W>/inst-<I>/map-S2F.tsv   # exit 0 equal
python -I -X utf8 server/evidence/5575/spans5575.py <W>/inst-<I>/Lua-*.log     # map, start, nw, cs, nw_cs seconds
```
Phases one by one: `drv5575.sh <I> claim|stamp|rest|snap take|dllrel|seed N|install|stage|files R|F|show|back|arm TAG
R|F WORLDSIZE_...|stop|remove|dllback|snap restore|final|release` (drv5472's set-up: c5h-551-b's provisioned DLL is
refused by the installer, exit 7, so `dllrel` first). The installer suites with the lupa files apart:
`bash server/evidence/5575/suites_5575.sh` (a plain GAP; failing first on main's `git archive`). Since 2026-12-14 (#13759): after the arms
VP64 is removed and the stock arms run (`STOCK5575`, default `V1R:R:STANDARD V2R:R:HUGE`; `drv5575.sh <I> isstock`
exits 0 when Community Patch's DLL is the VP 5.5.1 release DLL); each results line says `vp64` or `stock` and counts
"Invalid instance" lines. Trap (2026-12-15): the release DLL has no harness Lua channel, so a stock arm on it never
reads as in game (76 min of polls, exit 7); run stock arms on the instance's own channel DLL (`dllback` first). A pull request whose head moved after main's pin: run the generator and tests on a scratch
clone that borrows the keep clone's objects, never by moving the keep clone's ref before the merge:
```
git init -q C:/c5-64bit-work/<t>/fork && echo C:/c5-64bit-work/5381/fork/.git/objects > C:/c5-64bit-work/<t>/fork/.git/objects/info/alternates
git -C C:/c5-64bit-work/<t>/fork fetch -q C:/c5-64bit-work/5381/fork '+refs/remotes/upstream/*:refs/remotes/upstream/*' '+refs/tags/*:refs/tags/*' '+refs/heads/*:refs/heads/*'
git -C C:/c5-64bit-work/<t>/fork update-ref refs/remotes/upstream/pr/<N> <new head>    # objects fetched into the keep clone first
export C5_VP_CLONE=C:/c5-64bit-work/<t>/fork
```

### 3.5f I want Restart Game (or a new game) timed by mouse, stock against a release, the same map every time (5471, 2026-12-11, `[L]` c5h-551-mpk2)
```
D=server/evidence/5471/drv5471.sh; I=c5h-551-mpk2      # W5471 work folder, EXE5471 installer (0.1b8 for VP 5.5.1 by default)
bash $D $I claim ; bash $D $I rest ; bash $D $I seed 5471 ; bash $D $I mapput CDrift5471
python -I perf/quietlock/quietlock.py run --who <you> --what "<t> S new" -- bash $D $I new CDrift5471 WORLDSIZE_HUGE 11 S   # background
bash $D $I watch S1 ; bash $D $I menu S1          # the launch watcher; a picture of the in-game menu (then Esc to close it)
python -I perf/quietlock/quietlock.py run --who <you> --what "<t> S restarts" -- bash server/evidence/5471/series5471.sh $I S1 4
bash $D $I collect S1 ; bash $D $I stop ; bash $D $I install      # then the same with arm P: new ... P, series P1, collect, stop, remove
python -I server/evidence/5471/stats5471.py C:/c5-64bit-work/5471/live/inst-$I/restarts.tsv
bash $D $I maprm CDrift5471 ; bash $D $I seed back ; bash $D $I final ; bash $D $I release
```
`seed` fixes MapRandSeed and SyncRandSeed in the copy's config.ini (by SHA-256), so each launch's first game rolls the
same map in both arms; the restarts' maps vary from launch to launch in both arms alike (5482, 2026-12-11, `[L]`: the
Lua.log rift positions; was "the first game and every restart roll the same map"). `restart` sends Esc and one posted click on Restart Game (0.4996, 0.349 of the client area at turn 0,
VP 5.5.1 modpack copy, 2554x1410 client: the menu's first button) and times the click to the load screen's Continue button through the Lua channel
(0.5 s poll); `stopwatch.log`'s `CvMapGenerator - GenerateRandomMap()` gives stock's map time, the VP64 run folder the patch's
phases (`owner_runs.py`). TRAP `[L]`: on a modpack copy the front end's `GameInfo.MapScripts` holds no VP map script ("cannot
start ... map [continental_drift] not found", the EXE then sits at the main menu): `mapput` copies VP's Continental_Drift.lua
(same bytes as the mods form's) into the copy's Maps folder. TRAP: 0.1b8's server is `VP64/VP64Server.exe`, not `server.exe`.
Times (2026-12-11): stock new Huge game to Continue 147-160 s, a stock restart 30-48 s; 0.1b8 new game 229-237 s, a
restart 103-160 s; install or removal about 40 s; the whole S P S P series with `verify --full` (71 s) about 65 min ·
[server-host.md](../03-dll-engine-boundary/server-host.md) 22.
The same series with a branch's proxy AND server swapped into the laid 0.1b8 (a wire change: both sides at once; 5482,
2026-12-11, `[L]` c5h-551-mpk2): `bash server/evidence/5482/build_5482.sh prep` (the lock's source and 0.1b8's cut
fa640f42e + the branch's `server/src proxy/src proxy/include` diff, by `patch -F3`; the cut's `wire_pin.json` repinned by
the cut's own tool), `build_5482.sh b8` (about 2 min, `build_server: OK`, proxy included: `<W>/srv-b8/bin/VP64Server.exe`
and `proxy/bin/CvGameCore_Expansion2.dll`), then `bash server/evidence/5482/seq5482.sh c5h-551-mpk2 <W>/srv-b8
setup|arms|cleanup` with `ARMS5482="F S F S"` (arm F = `drv5482.sh install` + `swap <build>`: the installed proxy,
`shell_composite.sha256` and `VP64/VP64Server.exe` kept by SHA-256, the manifest rewritten by the cut's
`proxy/tools/shell_manifest.py`; after the launch `swapback` + `remove`). `$W/STOP` stops it at the next restart or launch;
before each launch it reads desk 0136 through main's `desk_slots.py` and stops on an open MC hold or desk order.
`python -I server/evidence/5482/stats5482.py <restarts.tsv> --ref5471 server/evidence/5471/restarts.tsv` gives F - S.
TRAP `[L]`: the proxy's `vpproxy.log` registration line counts `kLLib` sent; read it after the first F map before running
the whole series (two builds sent 0 and only showed it there) · [server-host.md](../03-dll-engine-boundary/server-host.md) 22.3.
**Where a map script's time goes, per crossing (5488, 2026-12-11, `[L]` c5h-551-mpk2, one F launch, about 10 min).**
`bash server/evidence/5488/build_5488.sh prep` (`NODIAG5488=1`: without the stamps; 0.1b8's cut + 5482's merged fix 1de42391b + the
`LUAPROF5488` stamps of `server/evidence/5488/diag/inject.py`; never shipped), `build_5488.sh b8` (165 s, a plain GAP),
then `bash server/evidence/5488/seq5488.sh c5h-551-mpk2 C:/c5-64bit-work/5488/srv-b8 setup`, `ARMS5488=F ...
arms`, `... cleanup` (a SLOT), then `python -I server/evidence/5488/luaprof.py <W>/live/inst-<I>/logs-F1` (per map:
the EXE's VM, proxy pre/enc/send/recv/post, transport, server din/dfn/dargs/pcall/res/dout); `keep_f1.sh` copies the
small evidence (the server's `proxy-lua-calls.tsv` is written at the EXE's exit: read it from the copy's run folder, not
from `collect`). Stamp cost about 0.13 us a crossing (4 % of a map). · server-host.md 22.4.
A proxy-only change on 0.1b8 + 5482 (5488's map answers, 2026-12-11, `[L]`): `build_5488.sh prepfix` (cut-fix: the cut +
5482 + this branch's `git diff` of the named proxy files) then `fix` (120 s); `bash server/evidence/5488/slot2.sh
c5h-551-mpk2 C:/c5-64bit-work/5488/srv-fix` runs arm V (the fix with `local_verify=1` in the laid vpproxy.ini, kept and put
back by hash: `drv5488.sh verify on|off`; read the server's `proxy-lua-calls.tsv` `would_hit` column for the checked
answers and vpproxy.log for LOUD lines: the proxy's exit report is not written after the harness's stop) then F S F S
(about 35 min); `keep_slot2.sh` and `stats5488.py` give the evidence and F - S · server-host.md 22.6.
A change on both sides, profiled before and after (5491, 2026-12-11, `[L]` builds): `bash server/evidence/5491/build_5491.sh
prep` (a copy of the 0.1b8 pin's source must be in `<W>/src-b8` first: `cp -r` of a ticket's copy whose fingerprint
`python -I tools/x64-dll/src_fingerprint.py --dir <copy>` gives 0.1b8's lock value 3482d52e...; the shared
`C:/c5-64bit-work/4989/src-22a12e2bc` was gone on 2026-12-11) makes four copies of the cut + 5482 + 5488 (`base`, `fix` =
+ this branch's `git diff` of server/src and proxy/src, and both again with 5488's stamps: `diag/inject5491.py` rewrites the
two anchors 5491 changed), then `build_5491.sh build fix|base-diag|fix-diag` (about 2 min each, a plain GAP);
`server/evidence/5491/slot5491.sh c5h-551-mpk2` after `seq5491.sh <I> <W>/srv-fix setup` runs profile launches B A B A,
V and F S F S (about 60 min); `keep5491.sh` runs 5488's `luaprof.py` per launch and `profcmp.py` (each segment's us per
crossing, A - B with Welch's interval over maps) · server-host.md 22.7.
The series alone, after the SLOT START post on 0136 (5491, 2026-12-11 20:14-20:44, `[L]` c5h-551-a on C:, 30 min with
setup and cleanup): remove a stale `<W>/STOP`, move an earlier `<W>/live/inst-<I>` aside (its `rest.done` makes `rest`
refuse), then `bash seq5491.sh <I> <W>/srv-fix setup`; `DESK5491_SINCE=<SLOT START id> SKIP5491="profile verify" bash
slot5491.sh <I>`; `bash seq5491.sh <I> <W>/srv-fix cleanup` (the three in one wrapper with the failure path of run_t.sh:
`C:/c5-64bit-work/5491/run_s.sh <I> <id>`, export `C5_HARNESS_BIN` to the worktree's built bin); `stats5491.py
<inst>/logs-S4/restarts.tsv --ref5488 server/evidence/5488/slot2/restarts.tsv` and `server/evidence/5471/mapspans.py
<inst>/logs-*/Lua.log` give F - S and the map script per map · server-host.md 22.7.

### 3.5g I want a City Screen building hover by mouse in a city of up to 91 boosted plots, stock against a release (5475, 2026-12-11, `[L]` c5h-551-a)
```
D5=server/evidence/5475/live/d5.sh   # the wrapper: cd to its worktree, REPO5475, ";;" between phases
bash $D5 claim ; bash $D5 civcheck ; bash $D5 backup ; bash $D5 snap take 1
bash $D5 putsave F:/c5-64bit-work/0771/saves/VP55-HUGE_0350-B.Civ5Save C5475-BASE ; bash $D5 launch C5475-BASE SU
bash $D5 lua 'plan()' ; bash $D5 lua 'setup(<city id>, "BUILDING_WIND_PLANT")' ; bash $D5 save C5475-SETUP ; bash $D5 stop ; bash $D5 opt on
bash $D5 install b8 ; bash $D5 launch C5475-SETUP B8 ; bash $D5 lua 'look(<id>)' ; bash $D5 replay <steps file> B8   # then cycle5475.sh
```
`plan()` ranks the player's cities by the predicted count of `City:GetPlotsBoostedByBuilding` at work distance 5;
`setup()` (set-up only, changes the game) sets that distance and the building's tech. The count is predicted from the database,
so an unfixed arm never calls the function by Lua; `real(<id>, "FIXED")` checks it on a fixed build. `opt on` sets EUI's
`HighlightBuildingBonuses` in the copy's ModUserData db with the game closed, kept by SHA-256 (`opt back`). Mouse steps are client
fractions, a picture and the EXE / box / server checks after each; `steps-B8.tsv` in the evidence holds Asyut's
(banner 0.505,0.415; UNITS header 0.0235,0.3756; rows at x 0.039). `DESKIGNORE=<START id>` lets `launch` run beside a start the MC's
GO names (START BESIDE LTO). Times: Huge t350 load about 2 min; installer 5 s, removal 3 s; one hover with its checks about 4 s.
TRAP `[L]`: a STOCK arm overflows at 90 results (Lua.log `Memory Allocation Error`) and later HANGS (no box, the channel silent):
the safe stop then needs a coordinator's `--coordinator-override` (3.7); plan the stock arm last and ask before it. A Bash
command that names the work folder's driver through `cd` + `git`-like paths can be refused by the worktree isolation check:
call the `d5.sh` wrapper · [server/evidence/5475/live/README.md](../../server/evidence/5475/live/README.md),
known-crash-causes.md K73.
A release installed OVER an earlier one, with a player's options edit and EUI's option stored 0 (5475 H1, 2026-12-11, `[L]`
c5h-551-a, about 17 min for the whole SLOT): with `W5475=<own work folder> OWNER5475=<you> INSTALLER=<a copy of the .exe>
ISHA=<its sha256>` set, `bash $D5 install b8 ";;" optfile edit ";;" upgrade h1 ";;" opt zero`, then `launch`, `lua 'eui()'`
(the option, the once-mark, the tooltip text), the mouse steps, `lua 'same(<id>, "BUILDING_WIND_PLANT", "FIXED")'` (fixed
builds only: the returned plots against the predicted ones). `upgrade` writes `opt-before/after-upgrade.ini` and their diff.
Interface Options by mouse at 1914 x 1051: menu 0.9864,0.0114; OPTIONS 0.5,0.4263; INTERFACE OPTIONS 0.4002,0.2778; the
Highlight Building Bonuses label 0.3934,0.6508 (tooltip); Cancel 0.3088,0.7812; RETURN TO GAME 0.5,0.7812. TRAP `[L]`: the game
may rewrite the copy's GraphicsSettingsDX11.ini `WindowResX/Y` at launch (2560x1440 -> 1920x1080 at 13:48, the window parked
on the 1920x1080 monitor): every row fraction changes, B8's steps file does not replay; take the rows from the arm's own
first pictures, and `backup.py restore <bk>` puts the file back by hash (the driver's `verify` shows it as `changed`). The
building outline of a 90-plot hover lies at ring 5, off screen at the City Screen's zoom: wheel the map out (-4) to see it.

### 3.5h I want the game's music state: which track plays, peace or war, stock against a release (5523, 2026-12-12, `[L]` c5h-551-a)
```
python -I tools/harness/lua.py --instance <inst> --state InGame "local t={} for i=0,40 do local s=GetSoundInstanceInfo(0,i) if s==nil or s=='' then break end t[#t+1]=s end return table.concat(t,' || ')"
python -I server/evidence/5523/musicstate.py --pid <game pid> --carry <a 4390913 EXE> <the instance's EXE> [--count N --every S]
bash server/evidence/5523/d.sh <phase> ...   # the whole two-arm check (claim, backup, save copy, launch, lua 'war(-1)', mem, stop, install, remove, verify)
```
The 2D list's music entry is the one flagged `Yes` (a file name such as `DisturbingFusion` = `SND_AMERICAREGIONS_WAR_4`);
it plays while the session is muted. `musicstate.py` reads the at-war byte, the list in use, the leader-screen player and
the poll gate by ReadProcessMemory (no write); the carried address is printed nowhere (D202). About 2 min per load on C:
· [exe-audio.md](../02-exe-internals/exe-audio.md) 15, `server/evidence/5523/README.md`.

### 3.5i I want the server's arc or path drawn live and the drawn-frame rate of a still camera per arm (5560, 2026-12-13, `[L]` c5h-551-b, about 13 min for both arms)
The server draws the ranged-attack arc and the move path only with `[Renderer] ServerArc = 1` / `ServerPath = 1` in the
copy's `VP64Options.ini` (releases ship 0: the EXE draws them). The driver lays a `build_server` out with `lay.py`, sets
both keys, takes an arm through `server_cfg_extra` (TEST ONLY), raises arcs by Lua (`Events.SpawnArrowEvent` in the
`InGame` state) with the camera still, and reads draws/s, redraws drawn/s and record-ahead lists/s per phase from
render.log's 1 s lines against its own time marks. Each step on the MC's GO, from the worktree root:
```
export REPO5560=$(pwd -W) W5560=C:/c5-64bit-work/<t>/live1     # a new W5560 per prep
bash server/evidence/5560/live5560.sh claim ; ... civcheck ; ... dry fix ; ... prep fix
bash server/evidence/5560/live5560.sh putsave "<c5h-551-a saves>/c5h-c5h-551-a-t0018-175700.Civ5Save" C5560-T18
bash server/evidence/5560/live5560.sh cfg auto ; ... launch C5560-T18 auto ; ... arcs auto 6 ; ... stop ; ... collect auto ; ... rates auto
bash server/evidence/5560/live5560.sh cfg 0 ; ... launch C5560-T18 r0 ; ... arcs r0 6 ; ... stop ; ... collect r0 ; ... rates r0
bash server/evidence/5560/live5560.sh rmsave C5560-T18 ; ... end ; ... release
python -I -X utf8 server/evidence/5560/rates5560.py --self-test      # the reader alone
```
TRAPS (5560, 2026-12-13 `[L]`): (1) from a worktree, `cli.py launch` stops with `bg_helper32.exe is missing`: set
`C5_HARNESS_BIN` to the main checkout's `tools/harness/native/bin` (the driver does); the front end is restored by itself.
(2) `lay.py prep` refuses an instance whose `<user>/VP64` exists ("not a clean start"); on 2026-12-13 c5h-551-a held
another run's `VP64/reports` (two bug-report zips of 2026-12-10), so the driver defaults to c5h-551-b; never remove another
run's folder. (3) `host 1s: draws=` is a running total (the reader takes the step). (4) Arcs raised by `lua.py --state
InGame` with `Events.SpawnArrowEvent` never reach the server (0 `arc: spawn` lines): the bridge's wrapper is in the InGame
context's own environment, and in lua.py's state the event is the stock table; a live arc needs a real ranged attack's aim.
The fix build while the owner plays (MC #42572: a plain non-LTO fast build is light: `--jobs 4`, below normal, one at a
time, inside a plain GAP): `MSYS_NO_PATHCONV=1 cmd.exe /c "start /b /belownormal /wait bash server/evidence/5560/build5560.sh"`
(gen_table with table.json back by hash, server + proxy against a copy of the lock's release-pgo deps, the composite) ·
[pan-coherence.md](../05-graphics-composition/pan-coherence.md) 5.20.10 (S1's repair).

### 3.6 I want to play turns, run Lua, take a screenshot, send keys
```
python -I tools/harness/turns.py end --instance <inst>
python -I tools/harness/turns.py wait --instance <inst> <turn_from> [--timeout T] [--stall S]
python -I tools/harness/lua.py --instance <inst> "return Game.GetGameTurn()"
python -I tools/harness/lua.py --instance <inst> --state InGame -f chunk.lua
python -I tools/harness/cli.py -i <inst> shot C:/c5-64bit-work/<t>/shots/x.png --scale 0.5 --what "DIAGNOSTIC: <what>" --result pass|fail|info --issue <t>
python -I tools/harness/cli.py -i <inst> key F6 ; python -I tools/harness/cli.py -i <inst> click 0.5 0.5
```
`turns.py end` exit 0 forced, 5 blocked, 7 not in game, 8 a box; `wait` 0 advanced, 2 stall, 3 timeout, 6 needs a
human. N turns with the leader screens and a shot at the end: `research/02-exe-internals/evidence/4967/c_drive.py <inst> --turns 10 --out <dir>`.
Lua answers only in a loaded game; never send NO_/NUM_ values · an AI turn on Huge t350 30-34 s, Tiny 4-5 s ·
0042/4778, 0626 (2026-11-21) · `[L]` help · [run-and-drive-the-game.md](run-and-drive-the-game.md) 3,
[headless-and-parallel-testing.md](headless-and-parallel-testing.md) 6.3. Account B may run `frontend.py dismiss`
and `turns.py` on test instances (D177).
Trap (0683, 2026-11-22, `[L]`): UI.LookAt does not move the camera to an UNREVEALED plot, nor does a minimap click there; use
`server/evidence/0683/look_near.lua` (nearest revealed plot, a one-shot LocalMachineAppUpdate handler). Observer on/off as a player
does it: `python -I tools/harness/lua.py --instance <inst> --state InGame -f server/evidence/0683/mt_observer.lua`, read the result
with state.lua; the 'off' toggle misses while no major is turn-active: retry until `Game.GetAIAutoPlay()` reads 0.
Reveal, then un-reveal, a block of plots and read what the EXE's minimap keeps (0552, 2026-11-24, `[L]` on c5h-a, build 4390913;
claim owner impl-0552 in the driver, edit it for another owner): `bash server/evidence/0552/drv_0552.sh <inst> snap|new|reveal|
unreveal|cells 4390913 <label>|shot <label> <result> "<what>"|save <name>|put <name>|load <name>|stop|install|remove` (install/remove =
the beta 3 release installer; `inputs` first fetches the VP 5.4.8 tag DLL from the fork clone and the installer, by hash); the reader
alone, read only: `python -I server/evidence/0552/mm_cells.py --pid <game pid> --build 4390913 [--block X0 Y0 W H]` (another build:
`--addrs SLOT_VA LIST_VA` from the local address map) · reveal/unreveal 5 s each, the reader 2 s · research 05
[observer-switch-minimap.md](../05-graphics-composition/observer-switch-minimap.md) 6. Trap: `saves_snap.py snap` refuses a second
snap in the same work folder; `put` uses the first snap, and the driver's `stop` restores from it.
Quick Combat / Quick Movement switched as the in-game options menu does, read back by PreGame (0718, 2026-11-23, `[L]`; claim owner
in `C5_POOL_OWNER`): `python -I server/evidence/0718/arm_0718.py quick --instance <inst> --qc 0|1 --qm 0|1`. Trap: `Game.IsOption(
GAMEOPTION_QUICK_MOVEMENT)` can read false while PreGame's is true; read PreGame. The live check of the D165 options against the quick
modes (D246): `bash server/evidence/0718/smoke_0718.sh build|dry|check|prep|run|base|end [inst]` (4986's form; about 25 min for run +
base on Tiny).
Quick options and a seat change, as a player does it (0716, 2026-11-23, `[L]` stock and beta 3): `bash server/evidence/0716/drv_0716.sh
<inst> put|launch|state <label>|obs|send <QC> <QM>|move|attack|stop`. `send` = OptionsMenu.lua's commit (Network.SendGameOptions on
the main thread; PreGame reads the new values a frame later); `move` / `attack` count the walk/teleport and RunCombatSim/EndCombatSim
events of the active player's unit; `launch` dismisses the load screen itself.

A whole-map reveal against the server's fog, patch on and off, on a VP 5.5 instance (0865, 2026-11-28, `[L]` on c5h-55-a; claim
owner impl-0865 in the driver, edit it for another owner): `bash server/evidence/0865/drv_0865.sh <inst> putsave|install|launch|dismiss|
lua <chunk>|shot <tag> "<what>" <result>|stop|collect <tag>|remove|rmsave` (the 0.1b5 VP 5.5 release installer, checked by SHA-256);
chunks in `server/evidence/0865/`: `ige_reveal.lua` / `ige_restore.lua` (InGame Editor+'s Reveal map / Cover map), `tuner_refresh.lua`
(FireTuner's Reveal/Refresh Map), `debug_toggle.lua`, `listen.lua` (a counter on `Events.HexFOWStateChanged`), `state.lua`; the stock
load in one go: `bash server/evidence/0865/stock_arm.sh <inst>` · a load about 2 min on F:, each chunk 1-2 s · [fog-of-war.md](../05-graphics-composition/fog-of-war.md) 13.
Traps on c5h-55-a (0865, `[L]`):
- its `config.ini` keeps `[DisableSystems]` FluidFOW, FOW, Forest, Decal, DistanceFog and YieldIcons = 1 at rest (the installer's
  removal returns to that), so a "patch removed" picture there is not stock (the map flat red, unexplored plots grey): copy
  `config.ini` aside and record its SHA-256, set those six keys to 0 for the stock arm, put the copy back and check the hash after;
- its VP 5.5 release DLL has no Lua channel (`frontend.py ingame` stays "channel silent"): for a Lua-driven stock arm
  `python -I tools/instances/provision.py set-dll <inst> --dll C:/c5-64bit-work/keep/vp-release/dlls/vp55-ia/CvGameCore_Expansion2.dll`,
  and `set-dll <inst> --previous` before the next installer run (the installer wants the release DLL); a load already started
  without the channel: `python -I tools/harness/stop_nolua.py -i <inst> --settle 60`, then `python -I tools/harness/frontend.py -i <inst> restore`;
- a whole-map reveal through the DLL meets every major and finds the natural wonders: first-contact leader screens (Goodbye under
  EUI: `python -I tools/harness/cli.py -i <inst> click 0.945 0.953`; the Lua channel is silent while one is up) and wonder popups
  (Close: `cli.py -i <inst> click 0.4996 0.643`), each one at a time.
The fix of 0865 (step 2, 2026-11-28): every builder and test of its sources, `bash server/evidence/0865/allb_0865.sh small|builders|suites`
(small = the ui_bridge, ui record, feed and proxy-rt tests and run_all fow-scene against a `build_server.py` out in `S0865`
(default `F:/c5-64bit-work/0865b/srv`); builders = the R13 builders that the suites do not build, on F:; suites = rule A
with `--sb-timeout-scale 2`, only in MC-B's slot). The live check on the dev layout: `OWNER0865=<you> bash server/evidence/0865/drv_0865.sh <inst> setproxy <build out>`
(`provision.py set-proxy`), then `launch`, `dismiss`, `lua listen.lua` and `lua order_main.lua` (IGE's Cover map on the main
thread at the next frame, the counter read after each step: which events the EXE raises inside the call), `lua reveal_main.lua`
(IGE's Reveal map on the main thread), `shot`, `stop`, `original` (the instance's DLL back, its runs into the evidence folder).
The product layout for it (the server's picture): `OWNER0865=<you> [MPK0865=1] ROOT0865=<root> PP0865=<new work folder>
bash server/evidence/0865/product_0865.sh <inst> prep|run|panel|stats|restore` (lay.py with `S0865` = a `build_server.py`
out and `SH0865` = a shell build; `panel` = the '~' panel's Reveal All, `config.ini` `DebugPanel = 1` set and put back by
hash around it) · a run about 2 min on Tiny · 0865, 2026-11-28, `[L]` on c5h-55-c.
Trap (0865, `[L]`): the EXE raises `FOW_SetAll`'s and the DLL's fog events from a queue a frame later, so a chunk that counts
`Events.HexFOWStateChanged` right after the call reads 0 (`order_main.lua` / `order_chan.lua`); read it from a later chunk.
Trap (0865, `[L]`): `lay.py` (both copies) knows only the MODS form (`<user>/MODS/(1) Community Patch`); on a modpack instance
its prep fails after its set-proxy step (vp64helper.exe has no MODS folder to go to) and its restore then fails at
set-proxy "not the recorded proxy"; recovery: `provision.py set-proxy <inst> --original`. For a modpack instance use
`python -I -X utf8 server/evidence/0865/laympk.py prep|helper|collect|restore ...` (lay.py unchanged, the Community Patch
folder pointed at `install/Assets/DLC/VP_MODPACK/Mods/(1) Community Patch`).
Trap (0865, `[L]`): on c5h-55-mpk the composite never inserts (shell_composite.log `hook IDXGISwapChain::Present: target ...
is in steam_api.dll ... NOT hooked`, then `WARNING: ... no Present seen`; render.log `terrain state=NO_CAMERA`; a grey world):
the test copy's own steam_api.dll wraps Present (a player's install, with Valve's steam_api.dll, does not). Product-layout pictures need a mods-form instance (c5h-55-c, c5h-55-a).
Trap (0865, `[L]`): `provision.py set-proxy` alone (the D28 layout, `drv_0865.sh setproxy`) loads no composite: the EXE draws
the world and the server does not render (no render.log); never a picture of the server's fog.

VP's "43 Civ Community Patch only" install on a VP 5.5 mods-form instance (no EUI, CP's own LUA, the (3b) folder, the
release 43-civ DLL), the 0.1b5h1 installer on it, a 43-major new game, all plots visible, the camera on a player's unit (0900,
2026-11-29, `[L]` on c5h-55-a; claim owner `OWNER0900`, default impl-0900):
```
bash server/evidence/0900/drv_0900.sh <inst> prep ; ... cponly ; ... install          # by SHA-256; CP's LUA from `git -c core.autocrlf=true archive Release-5.5` into C:/c5-64bit-work/0900/cplua first
bash server/evidence/0900/drv_0900.sh <inst> new 42 20 WORLDSIZE_HUGE ; ... dismiss     # 42 AIs + the human = 43 majors, 20 city states (slots 43-62)
python -I tools/harness/lua.py --instance <inst> --state InGame -f tools/instances/evidence/0766/found.lua
bash server/evidence/0900/drv_0900.sh <inst> lua seeall.lua ; bash server/evidence/0900/goodbye.sh <inst> ; bash server/evidence/0900/close_popups.sh <inst>
bash server/evidence/0900/survey.sh <inst> <tag> 22 30 42 43                           # camera to each player's first unit, a picture each
bash server/evidence/0900/drv_0900.sh <inst> lua created_listen.lua UnitFlagManager     # before dismiss; created_read.lua later
bash server/evidence/0900/drv_0900.sh <inst> turns N | save NAME | load NAME | stop | remove | stockdll | cfgoff | cfgback | rmsave NAME | cpfull | unprep
```
New 43-major Huge game to the load screen about 3 min with the patch, about 2 min stock; `seeall.lua` meets every major, and
closing the 42 first-contact leader screens (`goodbye.sh`, Goodbye at 0.944 0.953 without EUI) takes about 10 min. A turn
of 43 majors is about 10-20 s. Traps: `UI.IsPopupUp()` does not see VP's NaturalWonderPopup or the CityStateGreetingPopup
(`close_nw.sh` reads those contexts' `IsHidden`); `sha256sum *` skips CP's `LUA/Includes` (use `find -type f`).

### 3.7 I want to stop the game safely
```
python -I tools/harness/cli.py -i <inst> stop --human-turn-hook tools.harness.turns:stop_readiness
python -I tools/harness/stop_nolua.py -i <inst> [--settle 60]          # a DLL without the Lua channel (cli.py picks it itself)
```
Safe only when the newest save under `Saves/` and `ModdedSaves/` is unchanged for the settle time and the human turn is
active (or the front end idle); never `taskkill`. Prefer an in-game exit through the channel first (`UI.ExitGame`,
0626's `g0626.py exit <inst>`). The server child ends by itself · settle 10 s + up to 60 s · exit 0 ok, 2 refused,
4 timeout (left running), 6 needs a coordinator, 7 orphans, 9 front end not restored · 0626, 0635 (2026-11-21) ·
`[L]` help · [tools/harness/README.md](../../tools/harness/README.md) "Stop safety (issue 1115)". A coordinator's
override (typed by a coordinator only, never from a cleanup path): `cli.py -i <inst> stop --coordinator-override "<who> <time>: <reason>"`.

TRAP (5225, 2026-12-05): the server's end-of-run lines (`units totals: ... | pos exe p= a= in= out= w= mv= arr= idle= ...`,
`positions totals`) are written only when the server ends in order. After `cli.py stop` the server ends on "the engine is
gone" (PeerDied) and they are missing. To read them, exit in game once the newest autosave has settled:
`python -I tools/harness/lua.py --instance <inst> --state InGame "UI.ExitGame() return 'exit asked'"` (the EXE and the
server end within 20 s; `server.log` ends with "remote: shutdown complete, exiting"), then read
`Logs/VP64/run/<newest>/render.log` · `[L]` c5h-55-d, 0.1b7 · ticket 5225.

TRAP (0673, 2026-11-22): a save made by an AI-autoplay run (for example `C5H-0167-TINY_0008`: the active player is an
observer, `Game.GetAIAutoPlay()` 2147483455) keeps playing turns after the load, one autosave every few seconds, so
`stop` never finds a settled save (it ran into a 200 s timeout). Stop the turns first, then stop:
`python -I tools/harness/lua.py --instance <inst> "Game.SetAIAutoPlay(0) return Game.GetAIAutoPlay()"` (answers 0;
the turn then stays put) · `[L]`.

TRAP (5087, 2026-12-02): on a loaded box the Lua channel answers only now and then, so `cli.py stop` (and the tier stages' stop)
times out or refuses (exit 4/6) while the game is fine. At the load screen with the channel silent, `frontend.py dismiss` cannot act:
one posted click on "Continue Your Journey" (`cli.py -i <inst> click 0.8677 0.6889`, a 2554 x 1411 client; from a `cli.py shot`)
brings the game into play. Then retry the in-game exit until stop_readiness holds (it sends nothing before):
`python -I -X utf8 tools/release/evidence/0626/g0626.py exit <inst>` every ~15 s (exit 2 = not ready, 0 = the EXE ended by itself),
then `frontend.py -i <inst> restore` and `cli.py -i <inst> leftovers`. A sweep killed at its bound leaves its HI session open
(the next `sweep.py run` refuses "an HI session is active"): `python -I tools/hi/hi.py -i <inst> --by <owner> session end` · `[L]`.

TRAP (0679, 2026-11-22): a stock arm with Vox Populi's own released DLL has NO Lua channel: `frontend.py ingame` and
`dismiss` never answer ("the channel is dead ... no process had created the events"), the load screen stays up, and an
AI-autoplay save cannot be stopped from Lua once dismissed (a safe stop would then never settle). Stop on the load screen
with `stop_nolua.py -i <inst> --settle 60` (60 s is its minimum), then `frontend.py -i <inst> restore` (stop_nolua left
the front end prepared: `verify --quick` fails until restored). Use a save without autoplay for stock arms, driven by
mouse and keyboard only · `[L]`.
`cli.py stop` after its TerminateProcess waits until the EXE has ENDED (up to 600 s, `stop_end_wait` every 15 s). Exit 4 with a
line starting `LOUD:` means it has not ended: run the same stop again later, which resumes the wait without the gates. Never
taskkill (0700, 2026-11-23, `[L]`).

### 3.8 I found a box (D155, COMMON rule 29): check, close, stop, collect
```
python -I tools/harness/dialogwatch.py marker --instance <inst>      # exit 8 when a box is open; each turn you hold a game
python -I tools/harness/cli.py -i <inst> status --json               # the box's title, text, buttons
python -I tools/harness/cli.py -i <inst> dismiss --button OK --fatal --requested-by "<owner>: <why>"
python -I tools/harness/cli.py -i <inst> stop --after-fatal
python -I tools/harness/cli.py -i <inst> dismiss --button "Close program" --fatal --requested-by "<owner>: <why>"   # WER box
python -I tools/harness/cli.py -i <inst> dismiss --button Close --patch-popup --requested-by "<owner>: <why>"     # the patch's own popup
python -I tools/harness/crash.py collect --instance <inst> --since <launch epoch seconds> [--pid PID]
python -I tools/harness/dialogwatch.py ledger                        # signatures with their bug (read; --fill writes)
```
The watcher is started by every launch; do not start it by hand. Any other box: a coordinator decides. `crash.py
collect` copies into `<run_dir>/crash/<stamp>_pid<pid>/` and writes a full dump with `cdb -pv` while a box holds the
game · `--fatal`/`--after-fatal` no run found 2026-11-11..21; `marker` 0643 (2026-11-21) · `[L]` help ·
[run-and-drive-the-game.md](run-and-drive-the-game.md) 17, [crash-ledger-audit.md](crash-ledger-audit.md),
[known-crash-causes.md](known-crash-causes.md).
A crash at exit with no box (0678, 2026-11-22, `[L]`): before the exit, start
`python -I shell/evidence/0164/cdb_watch.py start --pid <game pid> --out <F: folder>`; it writes a full dump (about 1.5 GB,
about 20 s) when the process faults. Write it to F:, not C:.
A crash with no box at a menu click or a mod change, under cdb with NO breakpoint (0545's form), first-chance AVs logged
with module and stack, module loads and unloads timed to the ms (5158, 2026-12-03, `[L]`, reproduced twice):
`ROOT5158=<inst root> DWELL5158="90 90 290 120 140 60" bash server/evidence/5158/try_5158.sh <inst> <TAG> setup` (claim, GO,
the save copy put in and touched newest first: `drv_5158.sh <inst> snap take|putsave <src> <name>|touchsave <name>`; one try
about 15 min with those dwells, 4 min without; dump in `F:/c5-64bit-work/5158/cdb-<TAG>/`; the route clicks are named in
`drv_5158.sh` `pos`). TRAP: 5134's driver's "loadgame" (y 0.4383) is SET UP GAME in the single-player menu; LOAD GAME
there is y 0.4709. TRAP: a crash line's address (`run/gbe/crashes.txt`) cannot be placed by today's module map: 32-bit
images move between sessions of one boot (quartz.dll 0x513F0000 in two games, 0x77290000 in another); match the low 16
bits against a module's offset instead. Reading such a dump offline: `cdb.exe -z <dmp> -cf <commands>` with `.exr -1`,
`.ecxr`, `!heap -x <addr>` (free / decommitted = a use-after-free), `s -d 00010000 L?7ffe0000 <ptr>` to find who points
at an object (5158 walked an SQLite cursor to its statement's SQL this way: `server/evidence/5158/README.md`).
A fix of the installer for a hotfix cut that lags `main` (5158, 2026-12-03, `[L]`): `git diff <base> -- tools/installer`
into a patch, a copy of the cut's `tools/installer` and `tools/harness/tests` with CRLF made LF, `patch -p1`, the rejects
by hand, the fix table regenerated by the cut's own generator (`python -I <copy>/tools/installer/vp_lua_fixes.py --fork
<clone> --out <copy>/tools/installer/vp_lua_fixes.tsv`, from a script: the clone path names GitHub), the suites run in the
copy (`P64TEST_WORK=C:/c5-64bit-work/<t>/tests-h2`), then the patch and the patched files with their SHA-256
(`C:/c5-64bit-work/5158/h2-row/README.txt` is the model).
A box held on purpose and pressed under a coordinator's box grant (5109, 2026-12-01, `[L]`, about 55 min on a cold F:
mods55 instance): `TEXBOX_OVERRIDE="<the grant's words>" bash server/evidence/5109/live_5109.sh claim|snap|begin|aside|prep|run
TAG HOLD|end` from the worktree root (the WorkerPlanner load box with cp + vp, then a box in play from
`server/evidence/5109/inplay_box.lua`; `FOLLOW=1 ... run TAG HOLD` follows a game whose launch's window wait ran out).
TRAP: an AI leader or trade screen holds the Lua channel silent (`frontend.py ingame`: "Lua channel silent"): look with
`cli.py shot --no-record` and refuse it with `cli.py click` · [terrain-bake-slow-first-use.md](../05-graphics-composition/terrain-bake-slow-first-use.md) 7.8.9.

### 3.9 I want to hear the game's sounds (raise the Effects volume for a sound check)
No tool raises a volume: `audio.py` only mutes and measures, and every instance has `Effects.Volume = 0`. Launch with
`--audible` (no mute watch) if a person must hear it; raise the knob in game through the channel (nothing is saved):
```
python -I tools/harness/lua.py --instance <inst> --state InGame "local id = GetVolumeKnobIDFromName('USER_VOLUME_SFX') local b = GetVolumeKnobValue(id) SetVolumeKnobValue(id, 1) return id, b, GetVolumeKnobValue(id)"
python -I tools/harness/audio.py meter --out C:/c5-64bit-work/<t>/meter.tsv --seconds 90 --exe-under <inst root>/<inst>/install
```
The chunk is `VOL_LUA` of `server/evidence/0042/4734/pair_4734.py`, sent by the drivers through `lua.run_lua`; this CLI
form is NOT VERIFIED · 0042/4779 (2026-11-21) `[I]` · [unit-combat-server.md](../05-graphics-composition/unit-combat-server.md) 10.8,
[exe-audio.md](../02-exe-internals/exe-audio.md) 12-13, [silent-start.md](silent-start.md).

### 3.10 I want to drive by mouse and keyboard (human-input testing) or replay a journey
`-i` and `--by` go BEFORE the subcommand:
```
python -I tools/hi/hi.py -i <inst> --by <addr> session start --ticket <t> --route product|stock
python -I tools/hi/hi.py -i <inst> --by <addr> step <ACTION ...> ; python -I tools/hi/hi.py -i <inst> --by <addr> session end
python -I tools/hi/hi.py -i <inst> --by <addr> replay tools/hi/journeys/release-basic.jsonl --route product --ticket <t>
python -I tools/hi/judge.py -i <inst> state
```
Part of a journey on a game you launched and loaded yourself (cand4's reload, 2026-11-23 `[L]`): `replay <trace> --route
product --ticket <your claim's ticket> --from N --until M` with NO `session start` before it (the replay opens its own:
exit 2 "a session is active"); without `--ticket` it takes the trace's ticket and refuses a claim of another (exit 2);
it checks the trace's checkpoints from `--from` on (exit 6 when the save is not the journey's: replay a copy of the
trace without its `"t": "checkpoint"` lines). Worked form: `server/evidence/0673/reload/reload_check.sh <inst> prep|run|end`
(`TRACE=<copy>`; release-basic steps 52-63 = save, load that save, wait 30 s; renderer-in-server-design.md 3.2.2).
The D162 release journeys through the take's runner (claims the instance itself; release your claim first):
```
C5_RELEASE_HI_INSTANCE=<inst> C5_RELEASE_HI_TICKET=<t> C5_RELEASE_HI_ADDRESS=<addr> C5_RELEASE_HI_BY=<owner> python -I tools/release/take_release.py Release-5.4.8 --tier validated --only hi_journey --work <work folder with state.json>
```
(installer-laid instance: `C5_RELEASE_HI_INSTALLED=<inst> C5_RELEASE_HI_ROUTES=product C5_RELEASE_HI_JOURNEYS=release-basic,release-large`) ·
After ticket 0671 the command above, with neither `C5_RELEASE_HI_INSTALLED` nor `C5_RELEASE_HI_ROUTES` set, plays the
tier's way (installer test build from the take, install on the clean instance, product route with the composite,
removal, stock route fresh on the stage-laid layout; `C5_RELEASE_HI_STAGE_LAID=1` = the old layout, diagnostic) and
needs a 26577625 instance; unset `C5_POOL_OWNER` and `C5_RELEASE_INSTANCE` in its shell (0671's form:
`C:/c5-64bit-work/0671/scripts/run_live.sh`, run from the worktree root). Start it with the tool's background mode, never as a
foreground call under a shell timeout: 0671's first live run died 12 min in with no traceback and left the game and the
installed layout on the instance (2026-11-22 14:42, `[I]`; recovery: 3.4a) ·
both journeys both routes about 40 min; installed, product route about 20 min · `<work>/hi_journey/report.md` ·
0643, 2026-11-21 `[I]`; by hand 4609, 2026-11-18 · `[L]` help · [human-input-testing.md](human-input-testing.md),
[docs/briefs/hi-tester.md](../../docs/briefs/hi-tester.md), [tools/release/README.md](../../tools/release/README.md) 5a.
The journey set is chosen by the take's VP release (0770): `Release-5.5` plays the index entries with `"vp": "5.5"`
(their own traces `*-55.jsonl` and start saves), `Release-5.4.8` the entries without `vp`; force one with
`C5_RELEASE_HI_VP=5.5` (a `--base-commit` take whose tag names no version takes it from its descriptor's tag) ·
`[C]` 2026-11-25 · [human-input-testing.md](human-input-testing.md) 8.12.
One stock replay of a journey by hand on a game you launched to the main menu (the start save the newest file of
`ModdedSaves/single`, the made saves absent, cp,vp,eui prepared): `python -I tools/hi/hi.py -i <inst> --by <addr> replay
tools/hi/journeys/<journey>.jsonl --route stock --ticket <t> --out <dir on a disk that is not saturated>` · 7.5-10 min
on C:, two to three times longer with the output on a busy F: (0770, 2026-11-25, `[L]`) · re-recording a journey on a
new save (the old trace's steps issued through `hi.py step` in an open session, map steps by hand after `judge.py
plot-pixel X Y`): [human-input-testing.md](human-input-testing.md) 8.6, 8.12.

One HI sweep by hand on a VP 5.5 mods55 instance, either route (0916, 2026-11-29, `[L]` on c5h-55-a), the kit save
`C:/c5-64bit-work/keep/vp55-saves/HI-KIT-MEDIEVAL-LARGE-55-T200` copied into `ModdedSaves/single` first, the stock route
with the take's instance-aware DLL laid by `provision.py set-dll` (VP 5.5's release DLL has no channel), the product route
with the take's TEST installer laid by `run_installer.py` (3.4) and `tools/harness/native/wrapper.py install <inst>/install`:
`C5_POOL_OWNER=<claim owner> python -I -X utf8 tools/hi/sweep.py -i <inst> --by <owner> run --ticket <t> --route stock|product
--save HI-KIT-MEDIEVAL-LARGE-55-T200 --out <dir> --launch [--silence-budget S]` (run in the background; the log on stderr
names every channel silence and every Continue try; add `--resume` with the same `--out` to sweep again only the screens
not done) · stock 85 min on a quiet workstation, product about 3 h with 9-11 heavy jobs beside it · `<dir>/sweep.json` (`silences`,
`screens.*.status`), `sweep.md` · driver `research/06-tooling-and-workflows/evidence/0916/drv.sh` (paths for 0916's claim; edit INST, W, the owner; see
[human-input-testing.md](human-input-testing.md) 13.7). The channel's silences of a running game, measured:
`python -I -X utf8 research/06-tooling-and-workflows/evidence/0916/probe_silence.py -i <inst> --out <dir> [--reload]`
(Civilopedia right clicks and map hovers; about 5 min) · 13.7. The tier's phase verdict over such a sweep, by hand (plan,
record, verdict, then `sweep.py compare` with the stock arm and the verdict with it):
`bash research/06-tooling-and-workflows/evidence/0916/phase.sh <product sweep dir> <stock sweep dir>` (writes
`C:/c5-64bit-work/0916/phase` and `/compare`: edit `W` for another ticket) · under 1 min · 0916, 2026-11-29 `[L]`.

Is the laptop's desktop fit for the real-input lane (no lock screen shown, input desktop "Default")? Read-only, no game,
no input, about 1 s; book the laptop first (desk 0136):
```
python -I -X utf8 tools/testbed/tb.py --host laptop submit --headed --slots 1 --name "<t> lock-state" --timeout 300 -- "%TESTBED_PYTHON%" tools/hi/realinput.py lock-state
python -I -X utf8 tools/testbed/tb.py --host laptop logs <JOB> --tail 120
```
`desktop.lock_ui` False and `refusal_without_game` null = the lane would not refuse for the lock; `session.lock_windows`
lists the LockApp/LogonUI windows (visible, cloaked). A resident LockApp.exe alone is not a lock screen (0732). Exit 2 on
the workstation (the fence) · 0732, 2026-11-24 `[L]` (job 20261124-234104-a00a) · [human-input-testing.md](human-input-testing.md) 10.2, 10.5.

### 3.11 I want the headless save-identity test (D10) or a headless game
```
python -I tools/d10/run_d10.py --out C:/c5-64bit-work/<t>/d10
python -I tools/d10/run_d10.py --out <new dir> --x86-dll <dll> --srv-bin <build>/bin --jobs 8
python -I tools/d10/run_d10.py --out <new dir> --games tiny --allow-subset
```
Defaults from the `release` keys of `deps/i0.lock` and `deps/dll.lock`; needs the civ5-headless checkout
(`%USERPROFILE%/Documents/civ5-headless`); gated by the quiet lock · tiny 150 s; standard + huge 25.5 min at
`--jobs 10` · `<out>/report.txt` · 4813, 2026-11-20 · `[L]` help · [d10-save-identity-test.md](d10-save-identity-test.md).
One save re-saved by both sides: `python -I tools/humanplay/resave.py <save> --out C:/c5-64bit-work/<t>/resave --srv-bin <build>/bin`.
A single c5h game (from the civ5-headless checkout): [headless-and-parallel-testing.md](headless-and-parallel-testing.md) 1.
Lua bindings called in a short headless game, x64 and x86 alike, VP 5.5 Tiny (0902, 2026-11-29, `[L]`: 5 turns x64 6-18 s,
x86 45 s host; account B under D325): `sh server/evidence/0902/run_probe.sh x64 <layout bin> <run dir> [turns]` or
`... x86 <x86 DLL> <run dir> [turns]` (run_server.py or c5h with `--lua-probe server/evidence/0902/probe_0902.lua`; the probe
prints `P0902|` lines into `<run dir>/Logs/Lua.log`, the last one `P0902|SUMMARY|PASS|...`); a 43-major arm is the x64 line
with a layout whose DLL is a `--major-civs 43` build (city states from slot 43); a layout of the pin
`server/build_server.py --src C:/c5-64bit-work/keep/pins-5.5-8459e414d/src-x64-8459e414d --deps
C:/c5-64bit-work/keep/pins-5.5-8459e414d/deps-x64-release --config release --no-proxy --out <out>` (300 s, `[L]`) with the
DLL and PDB swapped; any other probe file the same way (copy run_probe.sh and change the file name, as
`server/evidence/0902/diag_where.lua` was run) · Trap: a DLL binding's `luaL_where(L, 1)` is the DLL's C wrapper, not
the Lua caller; use level 2 · [player-limits.md](../03-dll-engine-boundary/player-limits.md) 9.1.
The same on VP 5.5.1 with a 43-major release bin and no layout build (5504, 2026-12-11, `[L]`, 5-9 s per run, a SLOT):
copy a take's m43 layout `bin` (beta 8's `F:/c5-64bit-work/5381/take/m43/inter/layout/x64-22a12e2b-m43-pfa640f4-pgo/bin`,
187 MB) twice, put the fix's `build.py --unlocked --config fast --major-civs 43` DLL and PDB into one copy, then per arm
`sh server/evidence/5504/run_probe.sh <bin copy> <run dir> 2` (`C5_RELEASE=Release-5.5.1` inside; `grep "P5504|"
<run>/Logs/Lua.log`); a DLL stop ends the run with exit 2 and `<run>/crashlogs/CvAssert.log` names the check. Trap: a
binding called through `pcall(Game.X, ...)` logs its caller as "(unknown)" (level 2 is `pcall`) · known-crash-causes.md K76.
A DLL take's game identity on a save, VP 5.5.1, pin against take, both x64 FAST DLLs, no layout build (5544, 2026-12-12, a
SLOT on the MC's GO): build both with `build.py --unlocked --config fast --shorten` (`server/evidence/5544/gap_build.sh`,
a plain GAP), then `bash server/evidence/5544/ident.sh prep <work>` (two copies of 0986's pin server bin
`C:/c5-64bit-work/0986/arms/pin/bin`, server.exe `ee255619...`, with each DLL and PDB; a copy of the reference save
HUGE_0350 checked by SHA-256), `ident.sh run <work> [turn]` (desk SLOT, START/--after-start/END inside;
`run_server.py --load` per arm with `--save-out end` and the read-only census probe `probe_5544.lua`) and `ident.sh cmp
<work>` (final-summary, `end.body.bin`, `end.pregame.bin` and the probe lines byte for byte) · upstream-dll-takes.md 26.6
(was "25.6" before 5544's section was renumbered; corrected 2026-12-12 by 5552).
One upstream commit taken onto the current VP 5.5.1 pins end to end, with D24 of the take itself (5563, 2026-12-13,
`[L]`, scripts in `server/evidence/5563/`, README there): `mkfork.sh` (pins from the locks, upstream master and the PR
head read only), `read.sh`, `pick.sh`, `privacy.sh`, `push.sh` (new take branches only), `gap_build.sh` (x64 fast take +
pin, i0 debug take; about 7 min), `ident.sh prep|run|cmp` (no probe), then `lto.sh <work> rel i0rel` (x64 release-pgo of
the take with `build.py --unlocked --config release-pgo`, which takes `deps/dll.lock`'s profile by default; i0 release
through `perf/evidence/5562/x86_rel_5562.py`'s link place) and `d24.sh <work>` (run_d10 tiny + standard, x64 against i0
of the take) · upstream-dll-takes.md 28.
An upstream commit taken with some hunks LEFT OUT (a hunk that does not apply on a pin) (5552, 2026-12-12, `[C]`):
`bash server/evidence/5552/pick.sh <work>` = `git cherry-pick --no-commit <commit>`, `git checkout <pin> -- <file>` for a
left-out file, `resolve_5552.py` for a conflict whose pin side is empty (refuses any other), `git commit -C <commit>`
(author, date, message kept) then `--amend -F` adding one line naming what was left out, and the `#line` numbers commit
(`line_check_0986.py --fix`) only for files whose check passes at the pin; then `python -I server/evidence/5552/compare_5552.py
<git> <upstream commit> <pin> <pick commit>` checks the changed lines as multisets (a patch id does not work where the pin's
context differs). Identity of such a take: `server/evidence/5552/ident.sh prep|run|cmp <work> 360 <GO id>` (5544's form,
no probe, the `IsGameCoreThread` counter of server-report.txt compared) · upstream-dll-takes.md 25.4, 25.6.
A DLL visibility leak, pin against a fix, headless (5119, 2026-12-02, `[L]`, about 6 s per run, MC-B's grant first): two
copies of one layout `bin` (0981's `srv-pgo3/bin` = the pin's release-pgo), the fix's DLL and PDB put into one; then per arm
`sh server/evidence/5119/run_5119.sh probe <layout bin> <run dir> 4` (Continents Standard 1001/2002; `SEEDS5119="1111 2222"`
other seeds, `SPEC5119=<spec>` another spec), `grep -a "P5119|" <run dir>/Logs/Lua.log`, one `SUMMARY` per read (A, B = the
leak cases, CA, CB, CJ = controls, all leaked-plot counts). The fix's DLL from a fork branch:
`bash server/evidence/5119/build_fix.sh` (release-pgo with the pin's locked profile, one LTO link place, about 7 min). The
20-turn smoke: `sh server/evidence/5119/run_5119.sh smoke <bin> <run dir> <copy of VP55-HUGE_0350-B> 370`. Traps `[L]`:
`Plot:GetVisibilityCount` returns the turn's maximum under VP's `CORE_DELAYED_VISIBILITY`, so read a leak at a later
turn (`GameEvents.PlayerDoTurn`); an ice plot is water that needs no embarkation (a sea test site must have no ice); a
unit made by `InitUnit` on water is not embarked (the embark promotion comes after its first `setXY`): `Unit:Embark()`
embarks it with a sight refresh; `continental-drift-standard-fixed-seed.json` does not start on the 5.5 game folder (exit 2);
the smoke (20 huge turns, about 140 s) ended without `final-summary.txt` ("summary:19 ... 'f' (a nil value)" in Lua.log, both
DLLs) on server builds before 5126: `--dll-logs` filled the C runtime's 512 streams (5126 `[L]`, fixed: limit 8192; a run
of an older server.exe still shows it, and loses the DLL logs past about 506). Open streams of a running server and the
io.open check per turn (5126, 2026-12-02, `[L]`, MC-B's grant, about 4-5 min): `sh server/evidence/5126/run_5126.sh <layout
bin> <new run dir> <save copy> 370` (`<run>.open-files.tsv`, `P5126|` lines in Lua.log; server.log and server-report.txt
say `dll log files: ... could not be opened; C runtime stream limit ...`)
· [upstream13740-embarked-sight-leak.md](../03-dll-engine-boundary/upstream13740-embarked-sight-leak.md) 4, 6.
The same probe and #13801's reveal probe on the CURRENT pin's layout (5286, 2026-12-06): `sh server/evidence/5286/probe.sh
probe5119|probe5286 <layout bin> <run dir> 4` through `quietlock.py run` (pin layout `F:/c5-64bit-work/0960/r2/srv-pgo/bin`,
read only); `P5286|SUMMARY|D n|CD n` (D = plots revealed 3 or more from the land plot after a water-to-land `SetXY`,
CD = sea-to-sea control). D24 of an x64 + i0 take against the pins' D24 run: `bash server/evidence/5286/d24.sh run`
then `d24.sh cmp` (statscmp per game and arm against `F:/c5-64bit-work/0960/r2/d24-v1`, 0960's PASS of 2026-12-05).
TRAP (5286, 2026-12-07 `[L]`, 2 min lost): run_d10 of 5.5 DLLs needs `C5_RELEASE=Release-5.5` in its environment; without
it every game stops in the cache phase within seconds ('no such table: UnitPromotions_TerrainHeal', x86 host exit
0xC000001D, x64 run_server exit 2), the report reads FAIL with every input missing. d24.sh sets it since then.
A DLL fix that needs changed game data, pin against fix, headless x64 and x86 (5120, 2026-12-02, `[L]`, MC-B's grant):
a test copy of the release database with your rows, `python -I server/evidence/5120/mkdb.py
C:/c5-64bit-work/keep/release-5.5-db/Civ5DebugDatabase.db F:/c5-64bit-work/<t>/db-x` (here: `UNITCLASS_MISSIONARY`
NULL for every civilization; the source is checked unchanged by SHA-256), then
`sh server/evidence/5120/run_5120.sh x64 <layout bin> <run dir> <db copy> 10` (run_server.py, Continents Standard fixed
seed) or `... x86 <x86 DLL> <run dir> <db copy> 10` (c5h called as 0771 does, `python -m civ5headless` with `PYTHONPATH`;
`cmd //c c5h.cmd` mangles the arguments); the 20-turn smoke `... smoke <bin> <run dir> <save copy> 370`. A stop on x64 is
in `<run>/server-symbolized.log` ("EXCEPTION ... in Update", symbolized frames; the server catches it, so no
`crashlogs/crashes.log`), on x86 in `<run>/crashlogs/crashes.log` (the host writes `nopopups.please`, so no box) · about
10 s to a stop, 20 s x86 · builds: `bash server/evidence/5120/build_5120.sh x64|x86` (release-pgo with the pin's
profile; the x86 release inside the link place, `server/evidence/5120/x86_rel_linkplace.py`) ·
[upstream-dll-takes.md](../03-dll-engine-boundary/upstream-dll-takes.md).
Lua bindings of a DLL fix read on a loaded save, pin against fix, headless (5124, 2026-12-02, `[L]`, MC-B's GO, about
5 s per arm after the load, 40 s with it): `sh server/evidence/5124/run_5124.sh probe <layout bin> <run dir> <save copy>`
(run_server.py `--load` + `--lua-probe server/evidence/5124/probe_5124.lua`, one turn; `grep "P5124|" <run>/Logs/Lua.log`;
a probe that stops the game shows as `EXCEPTION ... in arm autoplay at CvGameCore_Expansion2.dll+0x...` in `server.log`:
symbolize with `"C:/Program Files/LLVM/bin/llvm-symbolizer.exe" --obj=<that arm's DLL> --relative-address 0x...`, the PDB
beside it); the smoke `... smoke <bin> <run dir> <save copy> 370`. TRAPS: the server's Lua has no `PreGame` setters (the
PreGame table is the EXE's), so setup-side fixes need a live client; a probe's loop over every civ's cities reaches
city-states' cities, where `City:CanBuyPlot` stops the game in `GetBorderPromiseState` (mod-only path): loop majors
first. Fork branches of merged upstream commits: `bash server/evidence/5124/fork_setup.sh` (own clone, origin and
upstream master), `fork_branch.sh` (picks without -x, range-diff, merge-tree against other beta branches),
`fork_push.sh` (task branches only) · [upstream-dll-takes.md](../03-dll-engine-boundary/upstream-dll-takes.md) 7.
An open pull request's head onto such a branch (5124, 2026-12-02, `[L]`): in the clone `git fetch
https://github.com/LoneGazebo/Community-Patch-DLL.git +refs/pull/<n>/head:refs/pr/<n>` (read only), then in the task
worktree `git -c user.name=<handle> -c user.email=<noreply> cherry-pick <head>` (the worktree guard refuses the
`GIT_COMMITTER_*` environment form and `git -C <computed path>`), `git range-diff <parent>..refs/pr/<n> <old head>..<branch>`.
The live look of a DLL fix on a VP 5.5 mods-form copy with a TEST installer and the DLL swapped by manifest hash
(`[L]`, 5124, about 40 min with the clean-up): `bash server/evidence/5124/drv_5124.sh <inst> snap`, `install`, `dllswap`,
`new L2 "cp,vp,eui"`, `look L2`, `counsel L2`, `stop`, `dllback`, `remove`, `saves-back --remove-new`, then
`provision.py verify <inst> --quick`. TRAP: `new ... "cp,vp"` on an EUI instance raises the WorkerPlanner texture box
at the load (a coordinator's override to press OK); `look`'s `Exe.CanScheduleResync` answer comes off the UI thread
(`not_ui_thread`).
The arguments the DLL sends with GameEvents, pin against fix, headless (5154, 2026-12-03, `[L]`, about 2-3 min per arm for
20 turns): `sh server/evidence/5154/run_5154.sh probe pin|fix <layout bin> [turns]` (`RUNTAG=b` for a second run of an
arm); `GameEvents.<Name>.Add(f)` in a `--lua-probe` file stays registered for the autoplay turns that follow (the
server's own GameEvents, `srv_lua.cpp` `LuaDispatch`); a listener that returns nothing changes no accumulator. Stimuli
that raise an event on demand from Lua: `Player:SetAnarchyNumTurns` (PlayerAnarchyBegins), `Player:DoEventChoice(<id>)`
of an `EventChoice_FreeUnitClasses` row (EventUnitCreated). Per-turn totals: a `GameEvents.PlayerDoTurn` listener.
`grep "P5154|" <run>/Logs/Lua.log`. TRAP: never edit a shell script while `sh` runs it (sh reads it as it goes: the
running copy ended in "unexpected EOF"). Two upstream picks that change ADJACENT lines stop `cherry-pick` with a conflict
in either order: resolve keeping both (`server/evidence/5154/resolve_13766.py`, which refuses any other shape); the
range-diff then shows `!` in one context line only.
Merging main into a branch that was built on an older branch of another ticket, after main took that ticket as a revised
squash (5124 on 5120, 2026-12-02, `[L]`, about 2 min instead of 12 hand-merged files): `git merge --no-commit --no-ff
origin/main`; list the files the branch changed since the merge base that main has (`git diff --name-only <base> HEAD`,
`git ls-tree -r --name-only origin/main`, `comm -12`) and `git checkout origin/main --pathspec-from-file=<list>`; then
`git diff <old dependency head> <branch head> -- <those files> > own.diff` and `git apply -3 --index own.diff`; fix
what conflicts, regenerate generated tables with their generator, and check `git diff --numstat MERGE_HEAD` against
`git diff --numstat <old dependency head> <branch head>` (equal when only the branch's own changes remain).
A long start save on a new VP release, headless with the 32-bit DLL, loadable by the client (0771, 2026-11-25, `[L]`):
database `cd ~/Documents/civ5-headless && ./c5h.cmd dbcache --snapshot cache/db/snapshot/4DF730138BA1F0EE/snapshot.db
--mods-dir <release tree>/user/MODS --mod <CP>:<v> --mod <VP>:<v> --mod <EUI>:1 --dll <DLL>` (12 s); a game folder WITHOUT
VT and the modpack (a copy of the toolkit folder: an instance's install has VT and the header then lists 16 DLC, not
13); then `DLL=... DB=... LOC=... GAMEDIR=... sh tools/hi/evidence/0771/scripts/c5h_run.sh NAME SPEC TURNS` (quietlock,
below-normal priority; a 43-slot spec through `scripts/resolve43.py`; put the run folders on C: with `RUNS=` and pass
`--stall-seconds 3600`: on a saturated F: two boots stalled 15 min) · Large T200 28-37 min, Huge T350 35 min (run folder on
C:) to 74 min (on a busy F:) · `<run>/saves/Final_<turn>*.Civ5Save` (player 0 human) · a huge reference must then be
played to the save test's last turn (`scripts/huge_chain_runs.sh`: 350 -> 400 about 20 min): one 5.5 game ended at 394 · Trap: `cmd //c c5h.cmd` from Git Bash fails on a DLL
path with parentheses; the driver calls `python -m civ5headless` · [human-input-testing.md](human-input-testing.md) 8.11.
A kit save with a required era (0836, 2026-11-27, `[L]`): the same inputs through `tools/hi/evidence/0836/scripts/c5h_kit55.sh
NAME SPEC 200` (run from the repository root, `RUNS` default `C:/c5-64bit-work/0836/runs`), several seeds side by side
(3 Large games T0 -> T200 in 14 min on the workstation, 2026-11-27 13:06-13:20); the script prints player 0's era and
cities from `final-state.json`; same seeds give the same game, so a wrong era needs new seeds. The sweep's kit per VP
release: `tools/hi/kit/kit.json` (5.4.8), `tools/hi/kit/kit-55.json` (5.5), picked by the tier stage sweep from the
take's release or `C5_RELEASE_SWEEP_KIT`; live check `python -I tools/hi/kit/kit.py --kit tools/hi/kit/kit-55.json verify
-i <mods55 instance> --out F:/c5-64bit-work/0398/kit/verify-55` · [validation-tiers.md](validation-tiers.md) 26.
Identity job against the 0.1b pin (4808, 2026-11-23, `[L]`): first a pin layout, `python -I -X utf8 server/build_server.py --src
<keep src> --deps <keep deps> --config release --no-proxy --out F:/c5-64bit-work/<t>/pin-layout` (169 s), then
`idjob.py --layout-bin <that>/bin`. Trap: idjob's default layout is still batch 5's.
A DLL package on against off (0730, 2026-11-25, `[L]`): two copies of one layout `bin`, the package's DLL and PDB put
into one; then per arm, one after the other,
`python -I tools/d10/run_d10.py --out <w>/d10-<arm> --srv-bin <w>/<arm>/bin --order-exception none --d18-x86 yes --d18-x64 yes --jobs 4`
(26 min each on the workstation; `perf/evidence/5038/run_d10_0730.sh`). Across the two runs compare statistics, not
save files: `python -I tools/d10/statscmp.py <w>/d10-on/<game>/x64-direct/cache/stats.db <w>/d10-off/<game>/x64-direct/cache/stats.db`.
New-game saves of two runs differ even with one DLL (per-game GUIDs), and a resave's pregame holds the run folder's
path; only the huge input's resaves compare (`tools/d10/savecmp.py`, body equal under exception (a)).
run_d10 does not run on a test machine by itself (c5h from the home folder's checkout, the descriptor's workstation paths:
quiet-testbed.md 14.3). D24 on a test machine (5320, 2026-12-06, `[L]` PASS on the laptop, job 20261206-121913-2914; details in
speedup-trade.md 5.8): `perf/evidence/0562/5320/tjob5320.py --mode d24` runs run_d10 unchanged in a child with a copy of
the Release-5.5 descriptor whose paths point into the job's bin (`C5_RELEASE`), `run_d10.C5H = %TESTBED_C5H%`, the specs
from `server/specs` and a c5h toml; inputs `pgo5320.py inputs d24` (the arm layout, `x86/`, `db/`, `saves/`, `game55/`),
submit `python -I -X utf8 perf/evidence/0562/5320/pgo5320.py submit d24 --host laptop --grant <entry> --name <name>
--expect-min 75 -- --mode d24 --jobs 1` (`d24mem` adds an L memory series to turn 212). On the laptop use `--jobs 1`:
at `--jobs 4` run_d10's per-host gate refuses starts below 8 GB free commit (the laptop has ~9.3 GB idle; speedup-trade.md
5.8). For another DLL, copy the two files and change the arm paths.
A headless x64 game on a map of any size (Tectonic with a forced size factor, the 5.5 pin; 0594, 2026-11-26, `[L]`): the
layout `bash research/07-architecture-decisions/evidence/0594/build_layout.sh` (550 s), the map
`python -I tools/stressmap/tectonic_stress.py --game-dir "<Release-5.5 game dir>" --factor F --out F:/c5-64bit-work/<t>/maps`
(floor(150 F) x floor(94 F) plots), then `bash research/07-architecture-decisions/evidence/0594/run_one.sh F 50 <timeout s>`
(`C5_RELEASE=Release-5.5` inside; memory sampled every 5 s; 75 s at 20,160 plots, 10 min map generation at 502,095); a
scratch DLL built from a local fork branch: `setup_fork.sh`, edit, `kb_wide.sh --config release` (546 s) and `LAYOUT=... SUFFIX=...`
on run_one.sh · past 32,767 plots the pin's DLL crashes (tactical AI) · [idea-0594-massive-maps-stage1.md](../07-architecture-decisions/idea-0594-massive-maps-stage1.md) 9.

Which EXE-to-DLL interface methods stored runs saw the EXE call (5301, 2026-12-02, `[C]`, offline, about a minute)
`python -I tools/ifcat/stored/stored_counters.py [--local-list FILE]` writes `tools/ifcat/evidence/5301/` (seen, via, per-interface, gaps, runs, unmatched .tsv, meta.json, summary.md); `--local-list` adds the local run folders to the `*_local` columns only.
Live coverage (5303, epic 5300 W2, 2026-12-02, `[L]`; interfaces-and-traffic.md 12.6): `bash tools/ifcat/live/s8_mp.sh up|menus|lobbyhost|lobbyjoin|start|orders <list>|turns N|exit|collect TAG|down`;
`python -I tools/ifcat/live/cfg_fix.py <config.ini> <manifest sha256> --write`; `python -I tools/ifcat/live/collect_live.py collect --runs <runs file>`.
Traps: `python -I proxy/tools/proxy_snapshot.py --pid <EXE pid> --label <class>:<words> --log-dir <run folder>` before every launcher stop;
`touch <W5303>/inst-<inst>/STOP` before relaunching a game a `run_chunks.py` run fed; never pipe a `drv_5303.sh` phase into `tail -0`; UI callbacks
only armed on `Events.LocalMachineAppUpdate` or clicked, never through the Lua channel (a deadlock). Lines from lead-5300 (#28034).

The static pass over EXE build 4390913: which DLL interface methods the EXE has call sites for (5302, 2026-12-02, `[C]`, Ghidra headless on a COPY of the project)
The recipe, steps, timings and traps are in `exe-interface-static-pass.md` (this section); the scripts are `tools/ifcat/static/`, the output `tools/ifcat/evidence/5302/`. Build 26577625 output goes only to the private folder (`carry.py` refuses anything else, D363).

A crafted test save for a DLL state no setup makes, headless, failing-first (5386, 2026-12-08, `[L]`; VP 5.5.1 `testdata551`):
```
bash tools/release/evidence/5386/arms_5386.sh C:/c5-64bit-work/<t>/arms           # file copies by SHA-256: b7m43, b8m43 bins
bash tools/release/evidence/5386/ff_5386.sh gen <arm bin> <W>                    # new 43-civ game, 22 majors, to turn 25, gen.Civ5Save
python -I server/tools/civ5save.py unpack <W>/gen/gen.Civ5Save <W>/u/gen         # header/pregame/body .bin
python -I tools/release/evidence/5386/patch_team.py <W>/u/gen <W>/u/patched 14 41 # your edit of pregame + body (length kept)
python -I server/tools/civ5save.py pack <W>/u/patched.header.bin <W>/u/patched.pregame.bin <W>/u/patched.body.bin <W>/patched.Civ5Save
DLL_LOGS=1 bash tools/release/evidence/5386/ff_5386.sh load <arm bin> <W> <tag>  # RESULT STOP/PASS; SAVE=<other save> to load another
bash tools/release/evidence/5386/probe_5386.sh <arm bin> <save> <new run> 26      # a --lua-probe read of the loaded state
```
Traps `[L]`: a spec's `slots` `team` does not survive the server's pregame (`setWorldSize` after `setTeamType` resets the
slots), so a team layout is made by the save patch; a stop is caught by the server (`server.log` EXCEPTION + frames,
`server-symbolized.log` with the arm's PDB), and the DLL's check text is in `<run>/crashlogs/CvAssert.log`, not in
`server.log`; the first VFS scan of `testdata551`'s game folder on a busy F: took 569 s (phase boot), later runs about 4 s.
A git path that contains `GitHub` (for example an absolute repository path) makes a worktree-isolated agent's command
"name git": run repository scripts by relative path from the worktree.
A player's minidump read without a PDB (5386, `[C]`): copy the exact DLL under the dump's module name into an image
folder, then `cdb -z <dmp> -y <empty sym dir> -i <image dir> -c ".symopt+0x100; .ecxr; kn 30; .frame /r 1; q"` with
`_NT_SYMBOL_PATH` and `_NT_ALT_SYMBOL_PATH` empty (no symbol server); frames come from the DLL's `.pdata`, functions
are named by their code (player stride, record sizes, assert line in `r8d`); a VP64 dump holds stacks only.

### 3.12 I want to run something on oldpc or the laptop (the testbed queue)
Runs there go only through the testbed queue, with a `headless@H`, `game-instance@H` (`--headed`) or `quiet@H`
(`--quiet --expect-min N`) queue place; commit first (the job runs your HEAD). Never start anything over plain SSH.
Every `submit` needs MC-B's grant: `--grant <the GO entry on desk 0136>` or `TB_GRANT=<entry>` (ticket 0977,
2026-11-30; a claim is not a grant; quiet-testbed.md 35).
```
python -I -X utf8 tools/testbed/tb.py --host oldpc status
python -I -X utf8 tools/testbed/tb.py --host <H> submit --name "<t> <what>" --timeout 1800 --file <x64 build>/bin=x64/bin -- "%TESTBED_PYTHON%" <script in the repo> <args>
python -I -X utf8 tools/testbed/tb.py --host <H> wait <JOB> --timeout 170        # re-arm in a loop (COMMON 21)
python -I -X utf8 tools/testbed/tb.py --host <H> logs <JOB> --tail 50
python -I -X utf8 tools/testbed/tb.py --host <H> fetch <JOB> --out C:/c5-64bit-work/<t>/<H>-<JOB> [--include "<glob>" | --all]
python -I tools/visualcheck/visualcheck.py pull --host <H>                       # before the hand-back
python -I -X utf8 tools/testbed/tb.py --host <H> cancel <JOB> [--grant <entry>]  # ends the job, then its game by the in-game exit (5578)
```
`cancel` (ticket 5578, 2026-12-13, `[C]` offline tests with a fake runner, no host run yet) waits up to 180 s for the job's
own processes to end, then submits `tools/testbed/jobs/cancel_exit.py` as a headed `--no-game` job on the cancelled job's
grant (or `--grant`), moved ahead of any waiting job: it finds the job's game (a game EXE inside the host's instances
folder, created after the job started, on an instance the job named or with no other game job meanwhile; never the Steam
install), waits until the instance's newest save has kept path, size and mtime for 10 s, sends `UI.ExitGame()` through
the instance's Lua channel and waits up to 120 s for that pid (with its creation time) to be gone. It never kills.
`CANCEL DONE` (exit 0) only when no game of the job runs; else `CANCEL INCOMPLETE ... (game pid N)` (exit 6): kill
nothing, post it to MC-B, and run the same `cancel` again once the cause is gone (it repeats the game check; also for a
job already ended). Before 5578 a cancel ended only the job's python and cmd and printed `{"ok": true}`: the game went on
(laptop 2026-12-13 19:21, pid 7272, quiet-testbed.md 45). The game's instance is NOT restored by the cancel: repair it by
hash afterwards (the `fix0909.py` trap in 4.36, `--from-job <the cancelled job>`). Tests, offline, under 1 s:
`python -I -X utf8 -m unittest discover -s tools/testbed/tests -p test_tb_cancel_game.py`.
`status` lists a job as `submitting` from its submit until it is queued. The laptop takes ONE game job at a time
(`max_game_jobs` in `tools/testbed/hosts/laptop.json`): `submit` exits 5, nothing uploaded, beside another one that runs,
waits or is being submitted. Submit after its end, or queue behind it with `--slots 2` (runs alone); a job that starts no
game, server or headless game (config peek, firewall check, clean-up) adds `--no-game`. Merge main first: an older `tb.py`
has neither (5411, 2026-12-10, `submitting` `[L]` laptop, the refusal `[C]` offline tests, quiet-testbed.md 41). Its tests, no host, 25 s (3 min on a busy machine):
`python -m unittest discover -s tools/testbed/tests -p "test_tb_submit_limit.py"`.
Are a fetched quiet job's games outside its tree exactly its own launches (5550, 2026-12-12, `[L]` on 5531's six
fetched jobs, under 1 s): `python -I tools/testbed/quietown.py <fetched job> [...] [--own PID@START@END ...] [--json]`
(own launches from `out/result*.json` arms + `out/<arm>/meas0904.json` unless `--own`; exit 0 all read True, 1 one does
not; `retro` = a pre-5550.1 record read by the job-CPU rule, quiet-testbed.md 42). Its tests, offline, about 1 s:
`python -I -X utf8 -m unittest discover -s tools/testbed/tests -p test_quiet_own_games.py`.
Import-check your driver first (`python -I -c "import <name>"` from its folder or its `--dry-run`): a driver that dies
on import after an hour's queue cost 12 min + 98 testbed min (4553). Grep `job.log` for "refused" (the laptop's commit
floor). Reorder with `tb.py move JOB --before JOB2`. oldpc runs Python 3.8 (`%TESTBED_PYTHON%`); `%C5H_PYTHON%` is 3.12 ·
shipping builds 21-24 s · 0042/4778, 2026-11-21 (`server/evidence/0042/4778/submit_4778.sh`) · `[L]` help and status ·
[quiet-testbed.md](quiet-testbed.md), [tools/testbed/README.md](../../tools/testbed/README.md),
[tools/testbed/RECIPE-queue-place.md](../../tools/testbed/RECIPE-queue-place.md). Ready-made jobs: `tools/testbed/jobs/`
(`headless_series.py`, `product_path.py`, `live_session.py` with `tools/testbed/live.py`).
A quiet laptop job's foreign load is known only after it ends (5586, 2026-12-15, `[L]`): `status` prints
`undisturbed=False` whenever foreign cores exceed the scheduler's own limit (0.1 core in the job's quiet record), so
under a grant that counts jobs below 0.40 with `disturbed_by` empty read `foreign_cores` and `quiet/summary.json`'s
`disturbed_by`, not that flag. A job over 0.40 is discarded and repeated whole: 5586's Large job 5 ended at 0.418 after
17 min and its repeat cost about 25 min. MISSING TOOL: a laptop job that reports its foreign load while it runs and
stops early (between launches) when it is over 0.40 would have saved that time; until one exists, read the series log
after each job and keep the last job's slot in the plan for a repeat.

**A copy's `[DisableSystems]` before a stock arm: `provision.py verify` checks it (5230, 2026-12-05, `[C]` unit tests,
not yet run on a host).** verify FAILS a copy without the proxy layout whose `config.ini` `[DisableSystems]` sets any of
the patch's session keys to 1, in one error naming each key and the fix (back up `config.ini` with its SHA-256, then set
those keys to 0 while the game is not running; 5226's cfgstock job does both). The keys are read, not copied:
`proxy/src/proxy_session_keys.h` `VP64_D33_KEYS_A2` without `VP64_STOCK_OFF_KEYS` (OverlayDebug and ColorKeyEdit stay
1 in a stock config), plus `shell/tools/darkred.py` `D33_OFF`'s River and Arrows (the River render crash at file offset
0x4cc892, VA 0x8CD492). A proxied copy is not checked. This corrects 5226's tb1-55 trap note in this section ("verify passes
anyway"), which held until 5230.

A testbed host's disk: the runner's retention (issue 0187; ticket 5141, runner 5141.1, 2026-12-02). Every 30 min it
removes finished jobs' `src/ bin/ work/ tmp/` after 72 h and the image files of their `out/` (png jpg jpeg bmp dds)
after 168 h, both after 12 h while the disk is under `min_free_gb`; a job never fetched keeps its frames. A pass now,
a hold, a release, and the roll-out of a runner change (no job running on the host; jobs that run are adopted):
```
python -I -X utf8 tools/testbed/tb.py --json --host <H> prune --dry-run   # what would go; --json adds the frames counts
python -I -X utf8 tools/testbed/tb.py --host <H> prune [--max-jobs N]   # a real pass; runner/last-prune.json keeps it
python -I -X utf8 tools/testbed/tb.py --host <H> retention <JOB> [--keep --why "<t> ..." | --release]
python -I tools/testbed/commission.py --host <H> --scratch C:/c5-64bit-work/<t>/ship ship-tooling   # after a change to tools/testbed/remote/ or hosts/<H>.json
python -I -X utf8 tools/testbed/tb.py --host <H> prune --dry-run        # the NEW code already (ctl starts the shipped runner.py)
python -I tools/testbed/commission.py --host <H> restart-runner         # the new runner prunes at once
```
Host keys (in `hosts/<H>.json` or the host's `<root>/host-local.json`): `job_retention_h`, `job_retention_low_space_h`,
`out_frames_retention_h`, `out_frames_exts`, `out_frames_need_fetch`, `prune_max_jobs_per_pass`, `min_free_gb` ·
laptop 2026-12-02: ship-tooling 2 min, restart 26 s, a pass 7 s with nothing to remove · 5141 `[L]` ·
[quiet-testbed.md](quiet-testbed.md) 22 and 38,
[tools/testbed/README.md](../../tools/testbed/README.md) item 6.

A job on the host's **VP 5.5 copy** instead of its 5.4.8 slot instance (0802, 2026-11-26): name the copy and the 5.5
saves; without these two the job runs on 5.4.8 as before. Copies: `tb1-55` (laptop, oldpc), `tb2-55` (oldpc); roots
laptop `C:/c5-testbed`, oldpc `E:/c5-testbed`.

**TRAP: a copy left in the proxy layout (5226, 2026-12-05 `[L]`).** Jobs that lay the proxy layout (`provision.py
set-proxy`) and end without `--original` leave the copy's `MODS/(1) Community Patch` DLL as the proxy AND the patch's
`[DisableSystems]` keys in the copy's own `config.ini` (River = 1, Arrows = 1, Decal, Forest, FOW, ...). Then a stock arm
either runs the old proxy layout (never in game) or, once the DLL is back, crashes at the first world frame at file offset
0x4cc892 (the River render, research/02-exe-internals/disable-systems-and-masks.md); `set-dll-player` refuses ("runs the proxy layout");
`provision.py verify` passes anyway (it does not read `[DisableSystems]`). The laptop's tb1-55 was so from 0994/0997/5087
until 2026-12-05. Check before a stock arm and put back (each by a job, under a grant; the before hashes are recorded):
```
python -I -X utf8 tools/testbed/tb.py --host laptop submit --name "<t> cfgpeek tb1-55" --timeout 900 -- "%TESTBED_PYTHON%" perf/evidence/5226/cfgpeek.py --instance tb1-55     # read only: [DisableSystems] + verify
python -I -X utf8 tools/testbed/tb.py --host laptop submit --name "<t> restore tb1-55" --timeout 1800 -- "%TESTBED_PYTHON%" perf/evidence/5226/restore_tb155.py --instance tb1-55   # set-proxy --original + verify
python -I -X utf8 tools/testbed/tb.py --host laptop submit --name "<t> cfgstock tb1-55" --timeout 900 -- "%TESTBED_PYTHON%" perf/evidence/5226/cfgstock.py --instance tb1-55 --expect-sha <config.ini sha now>   # every [DisableSystems] key to 0
python -I -X utf8 tools/testbed/tb.py --host laptop submit --headed --name "<t> recover <job>" --timeout 3600 --file tools/harness/native/bin=native -- "%TESTBED_PYTHON%" perf/evidence/5226/recover5226.py --job <job> --instance tb1-55 --save <save>   # a job0904 stock arm's fatal box: evidence, dismiss --fatal, stop --after-fatal, stock_restore
```
About 1-2 min each · 5226 `[L]`.

**TRAP: units made by Lua in the middle of a turn are not auto-cycled (5226, 2026-12-05 `[L]`).** `job5226.py --spawn N`
(`InitUnit` warriors on an early save) gave four jobs in which every skip left the same unit selected (meas0904's `A` =
`B`, `plot_distance` 0): no auto pan, so no drag, and `an5226.py` printed "no pans found" after about 1 h 45 min of laptop
time. Before a cycle series on a save you changed, read one launch's `meas0904.json` cycles (`B.id` differs from `A.id`,
`plot_distance` > 0); use a save whose units are the game's own (research/08-performance/auto-cycle-pan-cost.md 11.4).
```
python -I -X utf8 tools/testbed/tb.py --host <H> submit --headed ... --env TESTBED_SAVES=<root>/base/saves55 -- \
  "%TESTBED_PYTHON%" tools/testbed/jobs/live_session.py --instance tb1-55 --load REL55-TINY_0008 --idle 900   # or capture_job.py / product_path.py --instance tb1-55
HOST=oldpc SAVE=VP55-HUGE_0350-B OUT=F:/c5-64bit-work/<t>/loads bash server/evidence/0802/stockload0802.sh   # one stock load, read, stop, restore
VP=5.5 HOST=laptop SHIP=... OUT=... bash server/evidence/0790/lap0790.sh                                     # 0790's flash check on tb1-55
SHIP=... OUT=F:/c5-64bit-work/<t>/lap bash server/evidence/0810/lap0810.sh; python -I -X utf8 server/evidence/0810/series0810.py <OUT>   # record ahead's three arms on tb1-55 (0810)
SHIP=... OUT=... bash server/evidence/0817/lap0817.sh   # walk clip props stock vs product crops and the props cost A/B on tb1-55 (0817; check one still frame of job 1 shows props live > 0 before letting the series run; research/05-graphics-composition/unit-server-scene.md 19.17)
python -I -X utf8 tools/testbed/tb.py --host laptop submit --headed ... --env TESTBED_SAVES=C:/c5-testbed/base/saves55 -- \
  "%TESTBED_PYTHON%" tools/hi/realinput.py job --ticket <t> --instance tb1-55 --load HI-0766-BASIC55-T0 --idle 900   # an HI journey's laptop job on 5.5
python -I tools/testbed/commission.py --host <H> set-dll tb2-55 --dll <root>/base/vp-release/dlls/vp55-ia-m43/CvGameCore_Expansion2.dll   # 43 civs on a copy (seals again)
```
5.5 saves on the hosts (`base/saves55`): REL55-TINY_0008, VP55-HUGE_0350-B, HI-0766-BASIC55-T0, HI-0766-BASIC55-M43-T0,
HI-4506-LARGE-SCENE-55, HI-0580-LARGE-M43-SCENE-55; the 43-civ -ia DLL is `<root>/base/vp-release/dlls/vp55-ia-m43`.
Making a copy: [tools/testbed/COMMISSIONING.md](../../tools/testbed/COMMISSIONING.md) section 6 (about 2.5 min a copy) ·
TRAP: two 5.5 jobs at once must name different copies (the runner's slot mapping knows only the 5.4.8 instances) ·
TRAP: each copy's first game raised Windows' firewall alert for its new EXE path (2026-11-26), which stays over the game
until the owner answers it: grabs record it and the real-input lane refuses points under it; check a first grab before a
picture round or a journey · stock load about 4-5 min a job · [quiet-testbed.md](quiet-testbed.md) 34.
Before a game in a testbed instance, keep COPIES of the instance's ModdedSaves/single/auto and auto/prev, not only
hashes: loading a save writes autosaves at once, and `provision.py verify` does not cover them. For walk-clip effects,
run `PreGame.SetQuickMovement(false)` with `--state InGame` first (the instances run with quick movement on). Arm a
timed action in the game, then capture; a move ordered from the workstation reaches the game seconds before the
capture does (W255, 4791, 2026-12-06, [L]; [quiet-testbed.md](quiet-testbed.md) 40).

**A branch's server against stock, one walking unit, frames by dupcap, on oldpc (4791 live look, W271, 2026-12-06,
`[L]`):** the submit line in `render/evidence/0042/4791/look_4791.py`'s docstring (capture_job wrapped in the saves
rule's two halves), plus `--grant <entry> --by <address> --wait` and, for the 5.5 copies, `--env
TESTBED_SAVES=E:/c5-testbed/base/saves55` (without it the job exits 2 before any launch: the save is looked up in
`base/saves`). The probe: `capture_job.py --probe --arm stock --instance tb1-55` (`--arm` is required even with
`--probe`). About 6 min a walk job (2 repeats, about 140 s to in-game); `tb.py fetch` brings back every frame under 5 MB
(about 900 MB, about 3 min). The frames are 512 x 411 PNGs: enough for "is the tread drawn", not for its scroll or
alpha. TRAP: a third-party updater window on oldpc's desktop ('Apple Software Update', 2026-12-06) sat above the game
and covered the middle of every frame of a whole job; look at one frame before judging, and close such a window only on
the coordinator's OK (closed by its Quit button at 21:45:06 on MC-B's OK).

**A branch's server against stock in spawned FIGHTS, on oldpc (4790 live look, W284, 2026-12-07, `[L]`):** the submit
lines in `render/evidence/0042/4790/look_4790.py`'s docstring (fights_0799.py with the cases `cannon` / `artillery`
added, in look_4791's saves wrapper; `--extras QuickCombatAnimations=0` keeps the product at 1x like stock; my wrapper:
`C:/c5-64bit-work/0042/w284/job.sh GRANT 1|2`). About 6 min a job (two fights), `tb.py fetch` about 1 min (1,250 files,
200 MB); frames under `out/cap/<case>/`. Which units' effects a case shows: read the unit's `fx_triggers_*.ftsxml` and the
VisEffect definitions of the 4786 extraction (`F:/c5-64bit-work/0042/w7/extract`) with
`C:/c5-64bit-work/0042/w284/fxpick.py <extract> <install> <ftsxml names>` (names and classes only). TRAP: wait for
another worker's oldpc END by reading 0136 (`ticketq show`), never by `ticketq wait --for MC` or another's address: a
wait takes the entries it delivers away from that address's own wait (W284 took one of the MC's, 2026-12-07).

**Stage B against stage A per effect class: the 4794 tools (W291, 2026-12-08):** census of the fights' particle-only
VisEffects and their emitter classes `python -I -X utf8 render/evidence/0042/4794/classes_4794.py --triggers
F:/c5-64bit-work/0042/w7/extract --out <dir>` (2 s) `[L]`; the EXE-vs-EXE spread of the 4788 a3 sweep `python -I
render/evidence/0042/4794/an_4794.py sweep-spread --sweep <J1> <J2> <J3> --out <dir>` (53 s for 472 .ptz) `[L]`; the server's
TEST ONLY per-emitter stats: env `VP64_TEST_PARTICLE_STATS=<abs path>` with server.cfg `render_particles=1` (one F line a
frame, I / E per instance, S per emitter; cap 200,000 lines with a LOUD line), `VP64_TEST_PARTICLE_NODRAW=1` keeps the
set running but draws nothing (the control arm); the test is `test_scene_units.exe particles_instance_line` `[L]`. The
oldpc job: `job_4794.py --arm4794 a|b|control --arm product <look_4790's fight args>` (adds the tap's `.ptz`, the QPC and
perf_counter marks and the `tankkill` case; my wrapper `C:/c5-64bit-work/0042/w291/job.sh GRANT ARM RUN`); the verdict
`an_4794.py fights --a <A dirs> --b <B dirs> --ref <control dir> --out <dir> --game <install>` `[C]` (selftest only so far).
TRAP: a failing-first stub kept as an older commit's file stops compiling once the header moves on; make the stub from
the current file instead (`C:/c5-64bit-work/0042/w291/mkstub.py`, W291 lost about 5 min) `[L]`. TRAP: `std::min` /
`std::max` in server code that sees windows.h need parentheses `(std::min)(a, b)` `[L]`.

**Map drags with the yield icons off and on, stock against an installer, on the laptop (5242, 2026-12-05, `[L]`):**
one job = a stock and a product launch on `tb1-55` (job5226's install / restore steps), blocks off on on off at two
zooms, slow and fast drags, Lua counters of `PlotEnterView` / `ShowHexYield`, the composite's lockstep CSV, LUA_MICRO;
each job lays the installer and puts every file back by hash; a STOP file in OUT ends the series at a job boundary:
```
TB_GRANT=<GO entry> ORDERS="sp ps sp ps sp ps" OUT=F:/c5-64bit-work/<t>/series SAVE=C5226-LARGE-T200   SAVEFILE=<save copy> INSTALLER=<VP64-Patch-...-for-VP5.5.exe> JOBARGS="--csv --drags 4" bash perf/evidence/5242/series5242.sh
python -I -X utf8 perf/evidence/5242/an5242.py <job folder> [...] --json F --tsv F   # per launch, n an arm, on-off, extra over stock
```
About 21 min a job (two loads of the Large T200 save, 64 drags an arm) · `tools/harness/native/bin` is a build output:
copy it into the checkout first · TRAP: `LuaEvents.X.RemoveAll()` from the harness's Lua state returns true but does not
remove other contexts' listeners (CP's yield icons kept rendering) · TRAP: `Exe.Can...` called from the harness answers
`not_ui_thread` (the channel is not the EXE's main thread) · research/08-performance/yield-icons-scroll.md.
**Camera moves on VP 5.5.1, stock against an installed release and against main's build laid over it, on the laptop
(5522, epic 0686 C1, 2026-12-12, `[L]`):** main's build at the DLL lock (`build_all.py --config release-pgo` at the lock
when no kept deps folder exists, an LTO turn on 0136; then `build_server.py` with the proxy against it), then the m set
(the build's files by their installed paths under `(1) Community Patch`, a purity file derived for its x64 DLL and
`mset.txt`), then the series (job5226's form on `tb1-551`: 16 auto pans, 16 drags and one far jump a launch; the m arm
lays the set by hash and rewrites the old hashes in `VP64/manifest.json` and `shell_composite.sha256`, and puts back and
checks all of it before the installer's removal), then the analysis:
```
BUILD=<build_server out> SRC=<x64 source at the lock> OUT=<new folder> bash perf/evidence/0686/c1/mset5522.sh        # seconds; last line names mset.txt's SHA-256
TB_GRANT=<grant entry> ORDERS="shm hms msh smh mhs hsm" OUT=F:/c5-64bit-work/<t>/L SAVE=<name> SAVEFILE=<save copy> INSTALLER=<VP64-Patch-...-for-VP5.5.1.exe> MSET=<OUT>/m bash perf/evidence/0686/c1/series5522.sh
python -X utf8 perf/evidence/0686/c1/an5522.py <job folder> [...] --arms stock,h1,main --base stock --tsv F --json F --long-tsv F   # F1-F6 per launch, Welch and job-paired
```
About 27 min a job on the Large T200 save (three loads) · the job runs the submitting HEAD (push first) · the x64 DLL,
purity file and proxy must each be named by their installed hash in a manifest, else the m arm stops with exit 9 before
the launch (the proxy would refuse the pack or leave the compositor unloaded) · F1 for stock comes from the Lua frame
hook's clocks (frames.tsv, 1 ms steps) put on the QPC clock by one shift a launch fitted to cam0748's rows (the report's
`spread_p90_ms` should stay under about 1 ms) · tests `python -I -X utf8 perf/evidence/0686/c1/test_job5522.py`,
`python -X utf8 perf/evidence/0686/c1/test_an5522.py` · research/08-performance/auto-cycle-pan-cost.md 14 · arm letter
`z` (folder h0) = the installed release with `[Extras] FixUnitPlacement = 0` written into the instance's own
`VP64Options.ini` (kept, put back and checked by hash; the server's line for the key in result5522.json `options_read`);
another key: a new ARMS row in job5522.py · about 25 min a job on VP55-HUGE_0350-B · per-job check
`python -I perf/evidence/0686/c1/jobcheck5522.py <fetched job>` (the #41658 count rule's fields).
**A branch's own server build as an arm of that job (5531, 2026-12-12, `[L]`):** `build_server.py --src <copy of a lock
source> --deps <copy of a release-pgo build_all at the lock> --config release --offline` (117 s), `mset5522.sh` on it, then
`series5531.sh` (= series5522.sh with `perf/evidence/0686/5531/job5531.py`: job5522 plus arms `a` / `n` (the m set laid,
folders a / n) and `y` (n with the key off, folder n0), the m-set hash check for any letter that lays it): `TB_GRANT=<entry>
ORDERS="hnz nzh zhn hzn znh nhz" OUT=<F: folder> SAVE=<name> SAVEFILE=<copy> INSTALLER=<0.1b8h1 VP 5.5.1> MSET=<mset>/m bash
perf/evidence/0686/5531/series5531.sh` · a `touch <OUT>/STOP` right after job 1's submit holds jobs 2-6 for a check (resume
with `N0=1 ORDERS="..."`) · FixUnitPlacement's own counters and clock from render.log: `python -I -X utf8
perf/evidence/0686/5531/place5531.py <job>/out/<arm>/render.log ... [--tsv F]` (`--self-test`) · extras-units.md 4982.12.
The units stage per arm with Welch and job-paired differences: `python -I -X utf8 perf/evidence/0686/5531/partA5531.py
<job> ... [--arms h1,n,h0] [--pairs n-h1,n-h0] [--tsv F]` (`--self-test`); whether a series' paired deltas trend with the
jobs' foreign load: `python -I -X utf8 perf/evidence/0686/5531/trend5531.py --an <an5522 --json> --jobs <job> ...` · 5531.
The unit-extras tests under MSVC x64 ASan (the builder has no `--asan`): `python render/build.py --asan --target c5render
--build-dir <R>`, then `python -I perf/quietlock/quietlock.py run --who <t> --what asan -- python -I shell/tools/memcap.py
--mb 8192 -- python -I perf/evidence/0686/5531/asan5531.py --out <dir> --c5render-asan <R> [--test <name> ...]` (a heap
overflow canary must be caught first) · 5531. A unit extra's output with its key on, the branch's player against main's
(the bundles' dumps are no reference for a key recorded off): `bash perf/evidence/0686/5531/rulea5531.sh src|build|shot|cmp`
(players from git archives, every library bundle with `--option FixUnitPlacement=1`, `.png` and `.depth.f32` byte-equal;
`KEY=` another key; in a RULE A slot) · 5531.
**Main and a branch as the two arms of one job (5537, 2026-12-13, `[L]`):** both server builds in one plain GAP, below normal at 4 jobs (`MSYS_NO_PATHCONV=1 cmd.exe /c "start /b /belownormal /wait bash <CR-stripped copy of perf/evidence/0686/c2b/build5537.sh>"`: gen_table for both EXE builds, `build_server.py --jobs 4`, the shared table.json files put back by hash, 206 s; main's from a `git archive` copy of the merge base with `.repo-commit` by `buildmain5537.sh`, 212 s), `mset5522.sh` on each, then `series5537.sh` (job5537.py = job5522 with a second laid set: arm `m` lays `MSET`, arm `b` lays `BSET`, folders main / b, both sets checked by hash): `TB_GRANT=<entry> ORDERS="mb bm" OUT=<F: folder> SAVE=C5522-HUGE_0350 SAVEFILE=<copy> INSTALLER=<0.1b8h1 VP 5.5.1> MSET=<main mset>/m BSET=<branch mset>/m bash perf/evidence/0686/c2b/series5537.sh` (about 17.5 min a job). The predraw split from the `predraw split 1s:` lines: `python -X utf8 perf/evidence/0686/c2b/split5537.py <job> ... --arms b [--tsv F]` (`--self-test`). A render unit-test case failing-first against a stub of its accessor, then green: `test5537.sh red|green|both` (`stub5537.py apply|remove`, the file back by hash; the residency test binary about 25 s; `CMAKE_BUILD_PARALLEL_LEVEL=4` limits render/build.py's ninja) · auto-cycle-pan-cost.md 20.
The server pass's stages per moving present from those jobs, read-only (5532, epic 0686 C2, 2026-12-12, `[L]`): E, S
(wake, pass, post), the wait, the stages of each present's `pass long:` line, the counterfactual frame gains of each
cut (join-aware), and the draw stage's stretches moving against still:
```
python -X utf8 perf/evidence/0686/c2/split5532.py <job folders> --arms h1,h0 [--base h1] --tsv perf/evidence/0686/c2/tables/split-<save>.tsv [--json F]
python -X utf8 perf/evidence/0686/c2/drawsplit5532.py <job folders> --arms h1,h0 > perf/evidence/0686/c2/tables/drawsplit-<save>.tsv
python -X utf8 perf/evidence/0686/c2/test_split5532.py
```
Run without -I (an5522's helpers import OpenCV from the user site) · inputs: 5522's job folders,
D:/c5-64bit-evidence/0686/c1/{L,H}/20261212-* (or the F:/c5-64bit-work/0686/w1 copies until 5532's merge) · about 1 min
a save of 6 jobs on the workstation · only exact presents inside the pans; `pass long:` lines exist only for passes over
render_pass_long_ms (8, TEST ONLY) and at most 20 a second, so about a third of the presents get stages · a cut before
the units' join counts only above that frame's join wait (`*_joinaware`) · research/08-performance/auto-cycle-pan-cost.md 15.
What the server's render thread did at each moving camera's publish (the wake: a tap pass's prepare, the previous pass's
tail, or the wait), the prepare per tap pass, the wake's counterfactual gains, and the long prepares' poll steps with the
`models:` line's copy_ms (5539, epic 0686 C2d, 2026-12-12, `[L]`):
```
python -I -X utf8 perf/evidence/0686/c2d/wake5539.py <job folders> --arms h1,main --tsv perf/evidence/0686/c2d/tables/wake-<save>.tsv
python -I -X utf8 perf/evidence/0686/c2d/splits5539.py <job folders> --arms h1,main,h0 > perf/evidence/0686/c2d/tables/splits.tsv
```
Stdlib only · inputs: 5522's job folders, D:/c5-64bit-evidence/0686/c1/{L,H}/20261212-* · about 1 min a save of 6 jobs
on the workstation · "moving" = the camera moved more than 0.5 world units since the present before (pans, drags, the
far jump) · the tap pass's start is exact only after a logged drawn pass (about 40 % of the presents) ·
research/08-performance/auto-cycle-pan-cost.md 16.
**A server config key as an arm of that job, on main's m set (5536, epic 0686 C2a, 2026-12-12, `[L]`):** job5536.py =
job5522 plus arms `r` (folder ra0: the m set + `render_record_ahead=0`) and `b` (folder bb2: the m set +
`render_bake_budget_ms=2`), both lines written into the job's own server_cfg_extra.cfg beside `render_pass_long_ms=8`,
named in the laptop copy's vpproxy.ini and put back by hash after the launch (another key: one row in `EXTRA_LINES`);
the m set from `build_server.py --src <copy of the lock source> --deps <copy of a release-pgo build_all at the lock>
--config release --offline` (140 s) and `mset5522.sh`. **The lock source** (5589, 2026-12-14, `[L]`): the kept folder
`C:/c5-64bit-work/lock-source/<first 9 hex of deps/dll.lock's commit>/src`, today `C:/c5-64bit-work/lock-source/4035ac846/src`
(a detached depth-1 git checkout with its own objects; `git -C <it> rev-parse HEAD` = the lock's commit; fingerprint
"matches deps/dll.lock"; README.txt beside `src/`; read only, so copy it or `git archive` from it for a writable tree).
It replaces hunting for a ticket's worktree (W13 and W14 lost 15 and 20 min on 2026-12-14; until 5589's merge
`C:/c5-64bit-work/5563/wt-pin551` held the same commit). After a lock change, from the repository root (about 70 s,
492 MB a commit; exit 0 made or already there, 3 a wrong folder of that name left as it is, 4 fetch or check failed):
`bash research/06-tooling-and-workflows/evidence/5589/lock_source.sh [--from <fork clone holding the commit>]`
(default `--from` the lock's `repository`). A fresh worktree first needs `tools/harness/native/bin` (built,
or copied from a worktree built after the last change under `tools/harness/native/`), else the series stops with
exit 2 before any submit:
```
TB_GRANT=<entry> ORDERS="mrb rbm bmr mbr brm rmb" OUT=<F: folder> SAVE=C5522-HUGE_0350 SAVEFILE=<copy> INSTALLER=<0.1b8h1 VP 5.5.1> MSET=<mset>/m bash perf/evidence/0686/c2a/series5536.sh
python -I -X utf8 perf/evidence/0686/c2a/test_job5536.py
python -I -X utf8 perf/evidence/0686/c2a/grays5536.py <job folders> --arms main,ra0,bb2 --tsv F   # gray-tile and bake counters per launch, the keys as the server took them
python -X utf8 perf/evidence/0686/c1/an5522.py <job folders> --arms main,ra0,bb2 --base main --tsv F --json F
python -X utf8 perf/evidence/0686/c2/split5532.py <job folders> --arms main,ra0,bb2 --base main --tsv F
python -I -X utf8 perf/evidence/0686/5531/trend5531.py --an <an5522 json> --jobs <job folders> --pairs ra0-main,bb2-main --tsv F
```
About 25 min a job of three loads on the huge save · research/08-performance/auto-cycle-pan-cost.md 17.
The models stage's split line, the layer's accepts by caller and phase and the model tap's instance count, from a server
with 5538's counters (render.log: `models split:` beside each `pass long:` with a models stage, `models accepts:` 1 s
cumulative with stage and refl parts, `polls split: ... | models: ... inst=`) (5538, epic 0686 C2c, 2026-12-12, `[L]`):
```
# the build: gen_table for both EXE builds first (table.json back by hash), then server + proxy against a COPY of a
# release-pgo build_all at the lock (W5's of 623567bc1, copied whole), 131 s; the m set
python -I perf/quietlock/quietlock.py run --who <t> --what "server build" -- python -I -X utf8 server/build_server.py --src <copy>/src-623567bc1 --deps <copy>/deps-623567bc1 --config release --offline --out <W>/srv
BUILD=<W>/srv SRC=<copy>/src-623567bc1 OUT=<W>/mset bash perf/evidence/0686/c1/mset5522.sh
# failing-first of a counter test: put the module of the commit before into the work tree, build, run the case, restore
git checkout HEAD~1 -- server/src/render/landmarks/srv_models_scene.cpp    # then build_models_tests.py, models_test.exe <case> <dir>, git checkout HEAD -- <file>
# the laptop: series5531.sh (arms n = the m set, y = n with FixUnitPlacement = 0, folder n0), then
python -X utf8 perf/evidence/0686/c2c/split5538.py <job folders> --arms n,n0 --tsv F --json F   # without -I: an5522's pans import OpenCV
python -I -X utf8 perf/evidence/0686/c2c/split5538.py --self-test
```
`--no-windows` reads the whole launch only (stdlib, -I works) · research/08-performance/auto-cycle-pan-cost.md 19.
A server change against main as two laid sets in one laptop job (arm m = the merge base, arm i = the branch), and the
build GAP that makes both, when NO build_all exists at the current DLL lock (5555, epic 0686 C2e, 2026-12-13, `[L]`):
```
# inputs: a copy of a source at the lock (fingerprint "matches deps/dll.lock"), a copy of an OLDER release-pgo build_all
# (both arms then carry that build's x64 DLL: runbook 1.2's compile-check route, same DLL in both arms), its own source
# (for derive_purity), and a git archive of the merge base
git archive -o <W>/main-<base>.tar <base>
W=<W>/gap MAINTAR=<W>/main-<base>.tar SRC=<copy of C:/c5-64bit-work/lock-source/<c9>/src, the lock source above> DEPS=<build_all copy> PURSRC=<the DLL's source> \
  bash perf/evidence/0686/c2e/gap5555.sh tables ffmain ffoff models asan srvi srvm msets back
# steps: gen_table both builds (table.json kept and put back by hash at 'back'); failing-first on main's header (a compile
# failure on the new API) and with KeepOptions::index defaulting to false; models tests plain and ASan; build_server
# branch (259 s) and merge base (138 s, --repo-commit); mset5522.sh for both; log <W>/gap/gap.log (STEP name rc s)
# the laptop, one job at a time (about 17 min a job of two launches on the huge save), on a TB_GRANT:
TB_GRANT=<entry> N0=<n-1> ORDERS="mi" OUT=<F: folder> SAVE=C5522-HUGE_0350 SAVEFILE=<copy> INSTALLER=<0.1b8h1 VP 5.5.1> \
  MSET=<W>/gap/mset-m/m ISET=<W>/gap/mset-i/m bash perf/evidence/0686/c2e/series5555.sh
python -X utf8 perf/evidence/0686/c2c/split5538.py <job folders> --arms main,index --base main --tsv F --json F
```
TRAP `[L]`: `far` (and `near`) are empty macros of the Windows headers: a member named `far` fails to compile in every
unit that includes `windows.h` first ("expected member name or ';'"). TRAP `[L]`: models_test's `scene_full_path` fails
under ASan about one run in three on main as on the branch (`block.word == 0` after 30 loops: timing) · auto-cycle-pan-cost.md 18.
The deferred residency rings (5586, epic 0686, 2026-12-15, `[L]`): the same route as 5555 above with a render unit-test
failing-first step instead of the models steps, rule A, the series with an owner-plays and Defender-window pause, and the
reading. GAP (from the worktree root; a CR-stripped copy `tr -d '\r'` of the script; log `$W/gap.log`, STEP name rc s;
15 min on 2026-12-15 with both server builds 197 s and 176 s):
```
W=<W>/gap FF=<the failing-first commit> MAINTAR=<W>/main-<base>.tar PINSRC=<C:/c5-64bit-work/lock-source/<c9>/src> DEPS=<release-pgo build_all copy> PURSRC=<the DLL's source> WHO=<address> \
  MSYS_NO_PATHCONV=1 cmd.exe /c "start /b /belownormal /wait bash <copy of perf/evidence/0686/ringcut/gap5586.sh> tables red green srvi srvm msets back"
# red = FF's residency.{h,cpp} with the branch's test (exit non-zero, the new cases FAIL), both files back by SHA-256; green exit 0
W=<work folder> MSYS_NO_PATHCONV=1 cmd.exe /c "start /b /belownormal /wait bash <copy of perf/evidence/0686/ringcut/rulea5586.sh>"   # RULE A place only; exit = run_all's, C5_P1_TOLERANCE=0:0
TB_GRANT=<entry> N0=<jobs done> ORDERS="mi im mi im mi im" OUT=<F: folder> SAVE=C5522-HUGE_0350 SAVEFILE=<copy> INSTALLER=<0.1b8h1 VP 5.5.1> \
  MSET=<W>/gap/mset-m/m ISET=<W>/gap/mset-i/m DESK_SLOTS=<main's tools/queue/desk_slots.py> bash <copy of perf/evidence/0686/ringcut/series5586.sh>
python -E -P -X utf8 <worktree>/perf/evidence/0686/c2b/split5537.py <jobs> --arms main,index --json <F> --tsv <T>
python -I -X utf8 perf/evidence/0686/ringcut/sum5586.py --split <F> --label <label> --tsv <T>      # --self-test
python -E -P -X utf8 <worktree>/perf/evidence/0686/c1/an5522.py <jobs> --arms main,index --base main --tsv <T> > <txt>
python -I perf/evidence/0686/ringcut/model5586.py [seeds] [--no-seed]      # the design's Python model, eager against deferred; exit 0 no mismatch
```
series5586.sh exits: 0 all ended and fetched, 2 a file missing, 5 a submit failed, 6 a job not rc 0 (stops), 7 paused
near 06:00-06:30 (D414), 8 paused for an owner-plays hold (checked by `DESK_SLOTS --launch` before each job), 9 the stop
file `OUT/STOP`; resume with `N0=<jobs done>` and the remaining orders (about 19 min a job on the huge save, 17-20 on the
Large one). TRAP `[L]`: split5537.py and an5522.py import OpenCV from the user site, which `-I` turns off; run these two
only as `python -E -P <full path to the script>` (Python 3.11 or newer: `-P` puts neither the script's folder nor the
current folder on the path, `-E` ignores the PYTHON* variables, the user site stays; MC-B's ruling, 2026-12-15), every
other call with `-I` · terrain-bake-residency.md 11, auto-cycle-pan-cost.md 21.
TRAP `[L]` (5555, 2026-12-13, laptop): `tb.py --host laptop cancel <job>` on a job5522-form job kills only the job's
python and cmd processes (exit.json `killed`, `left_running: []`): the GAME IT LAUNCHED KEEPS RUNNING (seen by a
read-only `ssh laptop "tasklist /FO CSV /NH"`), and no restore runs. Close the game by the in-game exit, never a kill,
then repair by hash (each a no-game `--headed` job on a grant):
```
python -I -X utf8 tools/testbed/tb.py --host laptop submit --grant <entry> --headed --name "<t> exit" --timeout 600 -- "%TESTBED_PYTHON%" perf/evidence/0686/c2e/exit5555.py --instance tb1-551 --pid <the job's exe pid, in its log>
python -I -X utf8 tools/testbed/tb.py --host laptop submit --grant <entry> --headed --name "<t> fix" --timeout 1800 --file <the job's installer>=inst/installer.exe -- "%TESTBED_PYTHON%" perf/evidence/0686/c2e/fix5555.py --instance tb1-551 --from-job <job> --save <save>
python -I -X utf8 tools/testbed/tb.py --host laptop submit --grant <entry> --headed --name "<t> fix ini" --timeout 900 -- "%TESTBED_PYTHON%" perf/evidence/0686/c2e/fix5555.py --instance tb1-551 --from-job <job> --composite-ini-only
```
exit5555: saves settled 10 s, `UI.ExitGame` through the channel, the pid gone (9 s). fix5555: the laid set back from
`<work>/m-installed` by hash, `server_cfg_extra` unset, then fix0909's steps; its verify fails on `shell_composite.ini`
when the job ran with `--csv` (the remove leaves the file "changed since the install"), which the third job removes
(kept in its out) before `provision.py verify` (ok). About 1 min each.
TRAP `[L]` (5555 and 5553, 2026-12-13): two plain GAPs that each run `gen_table` keep and put back the SAME shared
`C:/c5-64bit-work/exe-builds/<build>/table.json`. W10 kept the pristine file (661b5cea..., 15:33:38), its gen wrote a new
one (15:33:40), W12 then kept that one, W10 put the pristine back at 15:53, and W12's restore at 16:39 (a copy that keeps
the mtime) put the generated one back over it: found at 21:2x by checking the hash again, restored to 661b5cea. Before
a hand-back, check every shared file you restored once more by hash; with a GAP beside yours that also runs gen_table,
say in GAP START which table.json hash you keep.
The pacing gate, one launch of 5522's h arm read into the six `pacing.*` ids, a verdict and a c5-run/1 record (5533,
epic 0686 C3, 2026-12-12, `[C]`; in a take it is the intermediate tier's stage `pacing`):
```
TB_GRANT=<grant entry> python -I tools/release/tiers/stages/pacing.py run --test-only --tag Release-5.5.1 --who <who> --installer <VP64-Patch-...-for-VP5.5.1.exe> --player-dll "C:/c5-64bit-work/keep/vp-release/vp-Release-5.5.1/user/MODS/(1) Community Patch/CvGameCore_Expansion2.dll" --out <dir>
python -I -X utf8 perf/pacing/pan_gate.py judge <fetched job> --out <dir> [--ledger-root <root>] [--limits <file>]   # exit 0 PASS, 1 FAIL or NOT JUDGED, 2 arguments
python -I -X utf8 perf/pacing/pan_read.py <job>/out/<arm> [--json F]                       # the six values of one launch
python -X utf8 perf/pacing/pan_parity.py <job folders> [--arms stock,h1,main]            # against an5522 (plain python: OpenCV)
PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -m pytest -q perf/pacing/tests/test_pan_gate.py tools/release/tests/test_tier_pacing.py
```
One headed quiet laptop job, 10.3 min in the check run of 2026-12-12 (validation-tiers.md 32.1), on tb1-551 (the installer laid silently, the kit save
HI-KIT-MEDIEVAL-LARGE-55-T200 by its path and SHA-256 from tools/hi/kit/kit-55.json as C5522-LARGE-T200) · HEAD pushed
first (the job runs it) and `tools/harness/native/build.bat` run in the worktree · the reader is standard library
(runs under -I); only pan_parity needs plain python · report-only until the owner sets limits (`C5_RELEASE_PACING_LIMITS`);
fails on a freeze over 50 ms, F5 below 1.000 or when it cannot judge · research/06-tooling-and-workflows/validation-tiers.md
32, research/08-performance/metrics-ledger.md 9.
A live game on oldpc with one mod Lua file swapped for a candidate (backup and restore by SHA-256 inside the job), and a
scripted Lua-channel dump of an interface panel's controls in both forms (0750, 2026-11-25, `[L]`): `perf/evidence/0750/README.md`
(`tp0750_job.py --form eager|deferred` submitted `--headed` with `--file <checkout>/tools/harness/native/bin=native` (that folder is created by `tools/harness/native/build.bat`, section 0), the
vp-dll-dev assets as `frontend-assets` and the save as `saves/<NAME>.Civ5Save`; `live.py ready`; `drive0750.py`; `live.py stop`;
`compare0750.py`) · in game about 2 min on M, the 20 steps about 15 min (a `lua` call is 3-5 s through the transport) ·
traps: the channel runs on the game-core thread, so interface actions go through a main-thread `LocalMachineAppUpdate`
job; `lua.py` prints a string result in Lua's `%q` form; `rawget`/`rawequal` are nil in a context's environment
([ui-lua-lock-holds.md](../03-dll-engine-boundary/ui-lua-lock-holds.md) 7.6.5).
The same check on VP 5.5.1 with a release's shipped files and an installer own fix's file (5415, 2026-12-10, `[L]`): in a
worktree with `tools/harness/native/build.bat` run and HEAD pushed, `GRANT=<entry> HOST=oldpc bash
perf/evidence/5415/submit5415.sh ident` through `quietlock.py run` (tb1-551; beta 8's payload, the save and the vp-dll-dev
assets as named in the script) · 10 min for both launches · `time` instead of `ident` is the quiet interleaved series (6
launches a file, `--expect-min 110`), its statistics `python -I perf/evidence/5415/analyze5415.py <fetched out>` · the
installer suites an own-fix row can touch: `bash perf/evidence/5415/suites_5415.sh [OUT]` (one plain GAP, 12.5 min) ·
[upstream-lua-fixes.md](../03-dll-engine-boundary/upstream-lua-fixes.md) 21.3.

An import-slot probe in a live oldpc game, per-frame counts and an in-process A/B with every frame logged, uncapped and
with `WaitForVSync = 0` for the job only (5041, 2026-11-25, `[L]`; a pattern for any EXE import worth counting per frame):
```
cmd //c "$(cygpath -w "$PWD/perf/evidence/5041/build.bat")" 'C:\c5-64bit-work\<t>\probe'     # through quietlock run; seconds
python -I -X utf8 tools/testbed/tb.py --host oldpc submit --headed [--quiet --expect-min 20] --name "<t> ..." --timeout 3600 \
  --file <checkout>/tools/harness/native/bin=native --file <vp-dll-dev skill>/assets=frontend-assets \
  --file C:/c5-64bit-work/<t>/probe/anchor_probe.dll=a5041/anchor_probe.dll \
  --file F:/c5-64bit-work/0438/saves/TS0438-H-T300.Civ5Save=saves/TS0438-H-T300.Civ5Save -- \
  "%TESTBED_PYTHON%" perf/evidence/5041/anchor_5041.py job --load TS0438-H-T300 --idle 900 [--vsync-off] [--script perf/evidence/5041/script_quiet.json]
python -I -X utf8 tools/testbed/live.py --host oldpc send <JOB> '{"op": "a5041", "args": ["--site", "122B8B", "--cls", "9C 40 2 38", "--fps", "0", "--ab-reps", "2"], "timeout": 900}'
python -I -X utf8 tools/testbed/tb.py --host oldpc fetch <JOB> --out C:/c5-64bit-work/<t>/oldpc-<JOB> --include "out/live/*"
python -I perf/evidence/5041/report_5041.py C:/c5-64bit-work/<t>/oldpc-<JOB>/out/live
```
In game about 2.7 min on the H save; the quiet script about 12 min in all. `--fps 0` (the harness cap's `set_fps`, put
back after) alone is not uncapped on oldpc: `WaitForVSync = 1` holds a window on screen at 60 Hz (smoke job
20261125-111247-bd64, every frame 16.667 ms); `--vsync-off` on the job sets 0 and restores the file by SHA-256 before
live_session's restore. `bg_helper32 inject` of the same DLL path a second time in one game only counts up (the slots
stay hooked once). TRAP: a probe that writes no "switch" mark lets a window's label run into the next block's settle;
the report filters such frames by the frame's own state · [camera-and-picking.md](../02-exe-internals/camera-and-picking.md) 12.3.

Real input (SendInput) on the laptop: before planning a series, read the lock state in a live session; `lock_ui: true`
(a lock window of `LockApp.exe`/`LogonUI.exe` in the session) refuses every real input even when a grab shows the game (5042, 2026-11-24 22:53 `[L]`;
`camera-and-picking.md` 11.3a); a resident `LockApp.exe` without a window reads `lock_ui: false` and the lane runs (0732; 5042's
series 2026-11-25 07:19, job 20261125-071644-7c6c `[L]`). 5042's wheel series: the submit is in `perf/evidence/5042/wheel_5042.py`'s
docstring (without `--script`, `--idle 900`), then the ops `w5042` with `"args": ["--lane", "real"]` and `["--lane", "posted"]` (about
200 s each), `stop`; table: `python -I perf/evidence/5042/report_5042.py <fetch>/out/live/w5042-real/wheel_5042.json --probe-tsv
<fetch>/out/live/w5042-probe/wheel_probe.tsv` (the taken deltas per arm). The session below is realinput.py's job (any driver built on `RI.job_main`, e.g.
`perf/evidence/5042/wheel_5042.py job`), which serves the op `realinput`:
```
python -I -X utf8 tools/testbed/live.py --host laptop ready <JOB>
python -I -X utf8 tools/testbed/live.py --host laptop --out C:/c5-64bit-work/<t>/live-<JOB> shot <JOB> --method grab --scale 0.5 --what "<probe frame>" --result info --issue <t>
python -I -X utf8 tools/testbed/live.py --host laptop send <JOB> '{"op": "realinput", "args": ["state"], "timeout": 60}'   # read-only: lock_ui, input_desktop, game_foreground
python -I -X utf8 tools/testbed/live.py --host laptop stop <JOB>
```
The strategic view and an in-game reload on a testbed host (0874, 2026-11-28, `[L]` on the laptop, tb1-55; the scripts in
`server/evidence/0874/`): `SHIP=<bin/ proxy/ composite/> SAVE=<own save copy> TAG=<t> SEQ=first,reload
bash server/evidence/0874/lap0874.sh` (`svjob_0874.py` is capture_job's product arm with its own sequence; about 5-10 min per
job). A game a job left running: `tb.py submit --headed ... svjob_0874.py --recover <job> --instance tb1-55`. TRAPS:
`tools/hi/actions.py` takes the harness's Instance object (`Instance.load(name)`), never the name (`'str' object has no attribute
'refresh'`); the Lua channel is dead while an AI leader screen is up: close it with `actions.key(<Instance>, '{ESC}')` · 0874 ·
[city-renderer.md](../05-graphics-composition/city-renderer.md) 11.15.
Does a given save load and play on a given product SET (proxy + server + x64 DLL + composite, e.g. an old release's
against a candidate's; 5282, 2026-12-06, `[L]` oldpc tb1-55, about 7 min a job on a Large T200 save): put the set in a
ship folder `bin/` (server.exe, the x64 DLL as `CvGameCore_Expansion2.dll`, the three x64 libraries), `proxy/`, `composite/`,
then `bash server/evidence/5282/submit5282.sh <worktree, Windows form> <arm label> <ship folder>` (MC-B's grant; the save
copy and its SHA-256 are at the script's top) and `tb.py fetch`; verdict in `out/result5282.json` (`LOADED_AND_PLAYED`,
`LOAD_FAILED` with the save-read lines, `OTHER`). TRAP `[C]`: never mix a proxy from before ticket 5248 (every release
up to 0.1b7h1) with a server from after it: every `Write*` call fails "bad arguments" and the next load ends in a
save-read failure (cut-saves.md 5).
A product job on a testbed host with a release's server + x64 DLL and YOUR proxy and composite, an option written into the
prep's VP64Options.ini, the view at rest and one AI turn timed (0959, 2026-11-30; on MC-B's grant per series):
```
python -I -X utf8 proxy/build_proxy.py --src C:/c5-64bit-work/<t>/fork --out C:/c5-64bit-work/<t>/proxy   # fork = a --shared clone at deps/dll.lock's commit (runbook 1.1)
SHIP=C:/c5-64bit-work/<t>/ship PROXY=C:/c5-64bit-work/<t>/proxy/bin SHELL_BIN=<C5_SHELL_BUILD>/bin bash server/evidence/0959/mkship_0959.sh   # 0.1b5h3 payload by hash + yours
GRANTED=1 SHIP=C:/c5-64bit-work/<t>/ship OUT=F:/c5-64bit-work/<t>/oldpc ARMS="P0 P60 P30" AITURN=1 bash server/evidence/0959/series_0959.sh
```
The proxy build takes 47 s with the purity test cached; the job is `server/evidence/0959/job_0959.py` (job0754 + `MaxFrameRate =
C0959_MAXFPS` in the options' [Performance] block, `C0959_AITURN=1` = `turns.end_turn` + `wait_turn` timed). The fork clone
needs `git fetch https://github.com/artemigkh/Community-Patch-DLL.git x64-vp55-defer-render-events x64` when the owner's
clone lacks the pin (it did for 79e4e8100) · `[L]` the build, `[C]` the job until its runs (idle-frame-rate.md 5.3).

AI turns timed with Quick Combat off, an [Extras] value per arm, the shown fights counted (air or not), in the human seat or
in observer mode (every AI fight shown), on oldpc's huge 5.5 save; a take's candidate layout copied by SHA-256 (5197,
2026-12-04, `[L]`):
```
SHIP=F:/c5-64bit-work/<t>/ship bash server/evidence/0455/5197/mkship_5197.sh          # LAYOUT= / PACK= another take's; edit the hashes
GRANT=<GO entry> SHIP=... OUT=F:/c5-64bit-work/<t>/explore ARMS="C0" bash server/evidence/0455/5197/series_5197.sh   # human seat, 3 AI turns
GRANT=<GO entry> SHIP=... OUT=... TURNS=1 OBSERVER=1 EXPECT_MIN=12 bash server/evidence/0455/5197/series_5197.sh     # observer, 12 interleaved jobs
python -I -X utf8 server/evidence/0455/5197/an_5197.py <OUT>                            # per run, per arm, Welch 95 %, same-game check
```
An arm `C<N>` writes `[Extras] EnableVisualAdditions = 1`, `AirAnimationMaxSeconds = N`; change the job's [Extras] line for
another key. A shown fight = Lua `Events.RunCombatSim` to `EndCombatSim` 0.5 s or longer (the not-visualised ones end in the
same frame). Times on oldpc: load about 4.5 min; a human-seat AI turn of turn 350 31-51 s; an observer AI turn 179-215 s;
a job 8 min (human, 3 turns) or about 9.5 min (observer, 1 turn). The auto-only snapshot (ModdedSaves/single/auto and
auto/prev) is taken and put back inside the job by `tools/harness/backup.py`; the run overwrites existing `AutoSave_0350..`
names, which come back by hash · TRAP: the Lua channel can be dead for 30 s at an observer turn change (a leader screen);
the job's reads then answer `fail|LuaTimeout` and go on · extras-units.md 4988.5.

### 3.13 I want 4779's live fight sessions (route S cases on a Tiny or huge save), two instances at once
ONE work root per instance: `run_4779.py` keeps the armed options, the server.cfg extra and the pictures in
`C5_4779_ROOT`, so two games under one root read each other's options (0042 W44, 2026-11-21 22:13: a 26577625 game
took an old-build session's cases and its Miles logger). The driver now records instance + EXE build in the root at
first use and refuses another (`LOUD: 4779 root guard`, exit 2), and injects the Miles logger only into build 4390913
(`LOUD: 4779 miles guard`). `--miles` only on an old-build instance; `--evidence` writes the unit dump and timeline to
`C5_4779_BIG` (put it on C: while any game runs from F:).
```
export C5_POOL_OWNER=<addr> C5_4779_WHO=<addr>
python -I tools/harness/pool.py claim --owner <addr> --name <inst> --hours 2 --ticket <t> --address <addr>
C5_4779_ROOT=C:/c5-64bit-work/<t>/s4779-<inst> C5_4779_BIG=C:/c5-64bit-work/<t>/big INSTANCE=<inst> sh server/evidence/0042/4779/chain_4779.sh <S1..S16> <layout> <tag> [--miles <folder with mss_log.dll>] [--evidence]
python -I server/evidence/0042/4779/check_4779.py --out <root>/live-<S>-<tag>/out-<arm>-<S>-<tag> --pics <root>/pics/<arm>-<S>-<tag> --arm p [--ref <stock verdict-4779.json>]
python -I server/evidence/0042/4779/sounds_4779.py --install <inst install> --side route <mss_log.tsv> <verdict> <probe.json> --side stock ...   # one-shots per kind
python -I tools/instances/provision.py verify <inst> --full      # after anything went wrong, before the next use
```
`run_4779.py plan` lists the sessions · Tiny session 10-15 min, launch checks about 2 min · chain exit 0 ok, 2 prep,
4 run, 7 mode, 8 a box (left for its owner), 9 a grant check · 0042 W44 (2026-11-21) `[L]` ·
[unit-combat-server.md](../05-graphics-composition/unit-combat-server.md) 15.5, 15.12.
Reform cases (W55, 2026-11-22): `run_4779.py` session S17 = melee, rf_gwi, rf_crossbow, rf_cannon, rf_lancer, ranged on
c5h-b; the rf_ cases turn a unit by `Unit:RotateFacingDirectionClockwise` (a Lua-made unit reads facing 7 = no heading =
no reform); `C5_4779_ISSUE=<t>` sets the pictures ticket; driver `server/evidence/0042/4745/w55/run_s17.sh [SID TAG]`,
`EXTRA=--evidence` for the per-figure timeline · 6-7 min per launch on c5h-b · `[L]` · unit-combat-server.md 18.19.
New cases without editing run_4779.py (ticket 0886, 2026-11-29, `[L]`): a driver that loads `run_4779.py` as a module,
adds to its `CASES`, `SETUP` (by `land_case`), `BURST` and `SESSIONS`, and calls its `main()`
(`server/evidence/0042/0886/a886/run886.py`: seven chariot cases, sessions S0886u / S0886p), with a copy of
`chain_4779.sh` whose `R=` names that driver (`chain886.sh`). The whole 5.4.8 live row from main in one go:
`sh server/evidence/0042/0886/a886/build886.sh` (fork tree at 1b87dd185 made first by `git clone --shared --no-checkout`
+ `checkout`; harness 15 s, server + proxy `--unlocked --offline` 159 s, tables 50 s, shell 116 s, layout; 6 min in all
on 2026-11-29), then claim the instance and `INSTANCE=<inst> sh server/evidence/0042/0886/a886/live886.sh [TAG] ["u p"]`
(`msslog/mss_log.dll` copied in first). Per figure clips of route S from the dump: `python -I -X utf8
server/evidence/0042/5050/w70/dumpseq_w70.py <BIG>/dump-<S>-<tag> --anim <BIG>/anim-<S>-<tag>/server.c5anim --types
UNIT_IRON_CHARIOT --figures 0,1`. `pool.py list` takes about a minute per call; the chain calls it twice before the prep.
Naval melee pair with stock's sampler (ticket 0987, 2026-11-30, `[L]`): claim, then `INSTANCE=<inst> sh
server/evidence/0987/run0987.sh <TAG> "u p"` (W208's layout copied to F:/c5-64bit-work/0987/live/layout, `msslog/` with
mss_log.dll; arm u starts `simreq206.py` beside the launch) · 13 min for both arms on c5h-b. Stock's per-figure states,
requests and positions per case: `python -I -X utf8 server/evidence/0987/nav0987.py <raw>/sim-<tag>u.jsonl --order
<cases> [--skip N]` (prints the attacker's move, speed and distance at the removal). A unit's drawn plot per dump frame
(a snap after a fight): `python -I -X utf8 server/evidence/0987/unitline0987.py <BIG>/dump-<S>-<tag> --anim
<BIG>/anim-<S>-<tag>/server.c5anim --ids <unit ids> [--from F --to F]` (seconds; a bash loop over the 7000 dump files
with `grep -P` took over 2 min and failed under the locale). Sounds per case with positions: `sndline_5057.py
<named tsv> <verdict> <probe> case,case`.
City melee cases (W63, 2026-11-22, `[L]`): `run_4779.py` session S19 = melee, cy_lancer, cy_gwi, cy_sword, cy_knight,
cy_rifle, cy_lancer_b, cy_gwi_b, wh_sword_warrior on c5h-b; a cy_ case attacks the nearest city-state capital at war and
keeps it from capture by the DLL prediction (defence buildings, then attacker damage); driver
`sh server/evidence/0042/4748/w63/run_s19.sh [SID TAG]` (`C5_4779_ISSUE=4748`, `--miles` a copied mss_log.dll folder);
collect `python -I -X utf8 server/evidence/0042/4748/w63/collect_w63.py <root> <table json> <sounds json>` (redacts user
and instance user-folder paths) · about 8 min per launch, build 4 min · unit-combat-server.md 18.21.
Knob arms of a 4779 session (W70, 2026-11-22, `[L]`): `C5_4779_EXTRA_CFG="key=1;key2=1"` puts TEST keys into server.cfg
(the proxy LOUD-logs each); with `EXTRA=--evidence` also add `render_test_units_dump_max=30000` (the default 4000 changed
frames does not cover 7 cases). Driver `sh server/evidence/0042/5050/w70/run_s22.sh S22|S23 TAG` (`KNOBS=1`,
`EXTRA=--evidence`). After each launch move `<msslog>/mss_log.tsv` into its own folder before the next launch (no START
split needed): `sh server/evidence/0042/5050/w70/analyse_w70.sh SID ARM TAG`. Live phase times of route S:
`python -I -X utf8 server/evidence/0042/5050/w70/timeline_w70.py <big>/anim-<S>-<tag>/server.c5anim --json OUT`; the unit
dump's scene time does not advance live; the timeline's frame lines map a dump frame id (field 5) to its wall time
(field 4): `dumpseq_w70.py --anim`. `pool.py release` takes the name positionally:
`python -I tools/harness/pool.py release --owner <addr> <inst>` · unit-combat-server.md 18.23.1.

4779 sessions on a test machine (W60b, 2026-11-22, `[L]`): `sh server/evidence/0042/4742/w60b/submit_tb4779.sh dev|s18|pair [TAG]` (`LAYOUT=<layout with SHA256.txt>`, `MSSLOG=<folder with mss_log.dll>`; build 4390913 only, never the Miles logger on 26577625); the job is `tbjob_4779.py --session S13|S18 [--arms p,u0] [--cases a,b] --tag T --miles --check-exe-stamp` (`--dry-run` first); fetch with `tb.py fetch JOB --out DIR` (`--include` does not filter: 1.2 GB with bursts); table: `python -I server/evidence/0042/4742/w60b/table_4779.py <out>/s4779/live/out-<arm>-<tag> <out>/s4779/pics/<arm>-<tag>`; resid/tier from the last units trigger 1s line (no totals line after a harness stop). Dev job 15 min, S18 10 min, the pair 12 min. `run_4779.py` itself cannot run on a test machine (pool claims, c5h prep).
Per-case counts of a 4779 session (W79, 2026-11-23, `[L]`; driver `sh server/evidence/0042/charge_any_w79/run_s26.sh SID TAG`,
`CHARGE=1` puts `render_test_units_charge_any=1` into server.cfg, `EXTRA=--evidence` adds the dump bound): every fight with
both units' damage before -> after, AI turns included, from the Lua listener (run.log's readlog lines are cut at ~300
characters; probe.json's `lualog` is whole): `python -I server/evidence/0042/charge_any_w79/fights_w79.py <root>/pics/<arm>-<S>-<tag>`;
one-shot stems and the run-charge vox (`runchrgvox*`) per case window, also when split_w64 finds one position group:
`python -I -X utf8 server/evidence/0042/charge_any_w79/stems_w79.py --install <inst install> <mss_log.tsv> <out>/verdict-4779.json <pics>/probe.json`;
route S's 1120 / 1140 / 1100 requests per case (`charge`, `attack_charge`, `attack` in the timeline):
`python -I -X utf8 server/evidence/0042/charge_any_w79/timeline_w79.py <big>/anim-<S>-<tag>/server.c5anim <pics>/probe.json`.
The same save and case order give the same DLL dice in every arm (S27-S30): put the cases you compare in the same order.
Edit a running driver script only by a new file: `sh` reads it while it runs (W79's edit broke the script's last lines).
The S18 product/stock pair with Miles on oldpc (4747 W87, 2026-11-23, `[L]`, 18 min plus a 2.4 GB fetch of about 13 min):
`VPDEV_ASSETS=<vp-dll-dev assets folder> sh server/evidence/0042/4747/w87/submit_w87.sh dry|s18pair [TAG]` (LAYOUT, MSSLOG; wraps
`tbjob_4779.py --session S18 --arms p,u0 --miles --check-exe-stamp`). The arm folders are `out/s4779/live/out-<arm>-<arm>-<tag>` and
`out/s4779/pics/<arm>-<arm>-<tag>` (the arm twice). After the fetch: `sh server/evidence/0042/4747/w87/analyse_w87.sh <fetched job
folder> <tag>` (per-arm tables, the first shot heard, per-kind p/u0). Trap: `tb.py fetch --include` re-downloads the whole job; a
plain fetch leaves only the two meter.tsv on the host. Trap: the job record and run.json carry the testbed instance's user-folder
paths, which the privacy grep flags: redact them before committing.
5063's city-melee cases (city_attack, cm_e0_sword, cm_e1_horse, cm_e3_spear, cm_e3_sword) on a test machine, with an optional
server environment variable for arm p (5079, 2026-11-30, `[L]` laptop `tb1`, 7 min for one arm and 14 min for p + u0, plus a
350-500 MB fetch of 4-6 min): `sh server/evidence/0042/5079/submit5079.sh base|main|fix [TAG] [HOST]` (the layout folder is
named in the script; it ships pp/bin without the PDBs). It wraps `server/evidence/0042/5079/tbjob_5079.py --trace --session S2
--arms p[,u0] --cases ... --tag T --miles --check-exe-stamp`, which is `tbjob_4779.py` with run_5063's cases loaded and, with
`--trace`, `C5_RENDER_UNITS_LIST_TRACE=1` in arm p's `--env`. A variable exported in the job's shell does not reach the EXE on a
testbed launch: pass it through the arm's env (`run_4779.TEST_ENV` and `ALL_TEST_VARS`). After the fetch:
`bash server/evidence/0042/5079/tables5079.sh <fetched job folder> <tag> "p u0"` (the Miles log named against
`F:/c5-64bit-work/golden/civ5-steam-build4390913-ws`, melee_answer_w104 per case, answer_summary_w106, and the server's 5063 /
5079 lines; melee_answer_w104 reads run.json's "probe", which the port keeps in `pics/<arm>-<tag>/probe.json`: the script wraps
it). The arm folders are `out-<arm>-<tag>` for one arm and `out-<arm>-<arm>-<tag>` for two.
Stock combat simulations with figure positions every 33 ms, the sampler beside a 4779 launch (5060 W91, 2026-11-23, `[L]`, build
4390913 only): `python -I -X utf8 server/evidence/0042/5060/w91/simphase91.py --instance INST --out F:/c5-64bit-work/T/sim.jsonl --seconds
2700 --wait-pid 300` (waits for the harness game process and ends when it exits). One prep, two arm u0 launches with the sampler, one
restore: `sh server/evidence/0042/5060/w91/run_w91.sh TAG` (claim first; LAST_START=HHMM bounds the second launch). Offsets per type
and kind: `stock_offset_w91.py --sim S1 --sim S2 --cases a,b,... --mounted c,d --json OUT --fights OUT.csv [--no-pos]`; route S
against it: `table_w91.py --stock OUT --route-frames <w90 route-frames.csv> --route-index <w90 runs/main/index.json> --db DB_COPY`;
phase times: `phases52.py --csv` per launch, then `phases_w91.py --csv P1 --cases ... --csv P2 --cases ... --mounted ...`. A 4779
arm u0 Tiny launch with 12 melee cases takes 9 min.
Melee hit reactions per unit from a named Miles log (5055 W97, 2026-11-23, `[L]`; each impact paired with the death vox at the
same position within 0.1 s, plus the beds): `python -I -X utf8 server/evidence/0042/5055/w97/scripts/melee_w97.py
<miles>/mss_log.named.tsv [--cases a,b] [--json OUT]`; `server/evidence/0042/5055/w97/scripts/analyse_w97.sh SID ARM TAG` runs
table, split, stems and it after each launch. Trap: `pool.py claim` refuses a done ticket: claim a follow-up live check under the
epic id (`--ticket 0042`).
Builds of main for a live same-dice pair, with a quietlock-refusal retry (5059 (c), 2026-11-25, `[L]`, about 9 min):
`sh server/evidence/0042/5059/w147/build_w147.sh h s sh l` (harness, server 1.2, shell 1.5, layout). A 4743 same-dice triple
with one server.cfg knob arm: `sh server/evidence/0042/5059/w147/run_w147.sh TAG "u p v0"` (waits for the quiet lock before each
launch, retries a refused launch under a new tag; about 11 min an arm), then `python -I server/evidence/0042/5059/w147/vox_w147.py
A=split.json B=split.json --want-equal B` (exit 1 when victory vox differ). Trap: under load `pool.py list` takes about 55 s.
Relink after a change to `render/include/c5r/unitanim/combat.h` (a CombatMotion member; 0743, 2026-11-25, `[L]`): from the
worktree, `C5_ALLB_OWNER=<addr> C5_0743_ALLB=<own folder> bash server/evidence/0042/0743/w140/allb140.sh 1`, then `... 2` (phase 1
builds the render tree with `C5_0743_RENDER_BUILD=1`, 3-10 min; phase 2 15-25 min; logs in `<folder>/allb.log`); rule A is phase 3
(about 41 min) and runs only in MC-B's rule A turn. A live stock-vs-product frame strip of a fight on a c5h instance: claim
through `pool.py claim`, build a layout with `server/evidence/0042/0743/w140/mklayout_w140.sh [SRC layout] [server bin] [OUT]`, then
`sh server/evidence/0042/0743/w140/run_strip_w140.sh <tag> [u p]` (about 11 min an arm, restore by hash in the chain); reader
`python -I server/evidence/0042/0743/w140/strip_w140.py --pics <root>/pics/<arm>-<SID>-<tag> --label <case>_burst --json J --montage M`,
table `python -I server/evidence/0042/0743/w140/table_w140.py <dir>`; pictures DIAGNOSTIC outside git. Trap: one projection per case
measures the camera pan, not the figures. Trap: a CMake render build tree names its build folder and its SOURCE worktree in
CMakeCache, so a tree copied from another folder, or a build folder reused from another worktree, refuses to configure ('is
different', 'does not match the source'): delete the render trees (render, srv/render, ra/rt/c5render) and build fresh.
The 5061 defender strip (5061, 2026-11-25, `[L]`): `STRIP_OUT=<own folder> STRIP_WHO=<address> sh
server/evidence/0042/5061/w143/run_strip_w143.sh <tag> [u p p0]` (p0 = the product with `render_units_defender_step=0`); layout
and claim as the 0743 strip above; about 12 min an arm. Which library bundles hold fights (5061, 2026-11-25, `[L]`, seconds):
`python -I server/evidence/0042/5061/scan_combats.py <library>/bundles` (counts the feed.bin COMBATS records per bundle; the
scene.json manifests name no fights).
The same figures across two heads (0042, W122/W166, `[L]`): run each trigger_scene runner into tag-named work folders on both
heads, then `python -I server/evidence/0042/5067/w122/scripts/cmp_logs.py DIR_A DIR_B` (prints `RESULT same n/m`). Under load the
scene-bundle `sceneshot_test` needs a long timeout: `build_scenebundle_tests.py --out DIR --c5render RB --run --only sceneshot_test`
now gives it 7200 s by default; add `--timeout-scale 2` beside heavy jobs (3600 s was not enough beside 9 heavy jobs on
2026-11-25; a timeout is NOT A RESULT, reported as `TIMEOUT`/`NO VERDICT`, exit 4; `run_all.py` forwards `--sb-timeout` and
`--sb-timeout-scale` since ticket 0800, 2.3; replaced "`--timeout 7200`; run_all forwards no `--timeout`"). Trap: a `build_trigger_scene.py --out` folder reused after its source worktree was removed and re-added
fails with only `FAILED: render/build.py --target c5render` (the CMake cache names the old source folder): give a new main
reference worktree a fresh `--out`. Lines from lead-0042 (#16774), 2026-11-26.
Live 4779 runs on an old-build instance with `--miles`: the work folder's `msslog/` must hold 4797's `mss_log.dll` (copy it
from a previous worker's `msslog/`, local only, never committed); without it the arm stops at its options step, before any
launch. The 4779 chain refuses an F: instance while F: latency is over 50 ms (rc 9, before any launch): on a busy F: ask MC-B
for a C: instance. `trigger_scene` does not create its `--out` folder: `mkdir -p` it first, or it exits 5 at the trigger log
(`triggers.log: Io: cannot create`). `trigger_scene --clip-times` prints every animation of both sides' members with the
length the core reads (`clips:`). Lines from lead-0042 (#17363, 5074's W174), 2026-11-26.
Fog cases (5139, 2026-12-02, [L]): `sh server/evidence/0042/5139/live_5139.sh snap | arm F5U|F5P TAG | unsnap` (INSTANCE=<claimed>;
about 11-14 min an arm); reader `python -I -X utf8 server/evidence/0042/5139/an5139.py <root>/pics/<arm>-<S>-<tag> [--render <out>/render.log]`.
Traps: a K answer value must not contain ';' (the channel splits answers on it, and a readlog with one such line loses the rest);
a Lua set-up that returns early loses all its K answers (answer `{}`); a barbarian attacker from the fog moves only if its team
sees and has revealed the path; a 4779 defence-path burst is 40 s at 1 s unless the driver recompiles phases (`run_5139.py`).
Lines from W231 (#27871), 2026-12-02.

### 3.14 I want a live land/water check with the land/water step OFF (`C5_RENDER_LIVE_LANDWATER=0`)
```
C5_RENDER_LIVE_LANDWATER=0 python -I render/evidence/0615/4912/scenes_4912.py reload -i <inst> --save <save> --log C:/c5-64bit-work/<t>/reload.log [--no-stop]
python -I server/evidence/0615/4914/wait_producer.py --instance <inst> --since <epoch before the reload> --timeout 180 --out C:/c5-64bit-work/<t>/producer.jsonl   # exit 1 = made without the step: expected here
python -I tools/scenario/mods/liveterrain/lt.py -i <inst> --out C:/c5-64bit-work/<t>/setup.json setup
python -I tools/scenario/mods/liveterrain/lt.py -i <inst> --out C:/c5-64bit-work/<t>/lw.json apply lw      # then wl, coast_land, 20 s apart
python -I tools/harness/frontend.py -i <inst> ingame                                                       # exit 8 = a box (3.8)
```
The variable reaches server.exe through the harness launch (server.log: "land/water changes wait for the reload
(C5_RENDER_LIVE_LANDWATER=0)"); expect "map seed not read (C5_RENDER_LIVE_LANDWATER=0 ...)", each change "wait for
reload: Water", no Ice_Reload · a Tiny load about 3 min, the changes 1 min · the instance's
`Logs/VP64/run/<folder>/server.log` · 0615 W9, 2026-11-21 (c5h-b, t13) · `[L]` 2026-11-21 ·
[live-terrain.md](../05-graphics-composition/live-terrain.md) 11.4 ("The c5h-b smokes"), 8.17's switch-off.

A look check of a live terrain change at a close camera (zoom 11.0) is also made after a zoom far out and back in: a
near pair the old rule could not re-bake kept its old colours (0667); `server/evidence/0667/diag_job_0667.py` does both
in one oldpc job. Ordinary changes for a look check (road, farm, forest chop, pillage) by Lua through the harness channel:
`server/evidence/0667/ordinary_job_0667.py` (every id checked before the call, the game never saved) · 0667
(2026-11-22, oldpc) · `[L]` · [live-terrain.md](../05-graphics-composition/live-terrain.md) 11.11.

A live flat-to-mountain change (what IGE does) on an installer payload, with the camera at a chosen distance AT the
change (0908, 2026-11-29, `[L]` on c5h-new-a, beta 5 VP 5.4.8): a look check made only at the closest camera misses the
middle-camera case (zoom 13-14.26, the near-pair up-res pass starving; one wheel tick is 2 zoom units from 11.0).
```
export C5_0908_OWNER=<t>      # the claim's owner; C5_0908_BASE / _OUT for other folders (default C:/ and F:/c5-64bit-work/0908)
bash server/evidence/0908/live_0908.sh mklayout <label> <installer payload>/std      # a lay.py layout from VP64/, proxy, composite
bash server/evidence/0908/live_0908.sh dry <label> ; ... check <inst>                # EXPECT_BUILD (default 26577625)
bash server/evidence/0908/live_0908.sh prep <inst> <label>                           # saves snapped, lay.py prep (by SHA-256)
C5_0908_CAM=default bash server/evidence/0908/live_0908.sh run <inst> <label>        # setup + save P00, then the case (cam: default | closest | wiggle | N = +8 then -N)
C5_0908_CAM=1 C5_0908_PLOTS="D:51,18 K:52,20" bash server/evidence/0908/live_0908.sh arm <inst> <label> <tag> [render_bake_near=0 ...]   # a later process on P00, server.cfg keys via server_cfg_extra (TEST ONLY)
bash server/evidence/0908/live_0908.sh end <inst> <label>                            # stop, collect, restore by hash, saves back
```
Stills `F:/c5-64bit-work/0908/<label>[/<tag>]/` (Visual Checks issue 0908); a process about 2.5 min to load, 1.3 min a plot;
`C5_0908_CYCLE` sets the zoom cycle's ticks (12 ends at the closest camera). Offline, the near-pair machine on four tiles
(`nearcache.cpp` as it is): `python -I perf/quietlock/quietlock.py run --who <t> --what "near_starve" -- cmd //c
"$(cygpath -w "$PWD/server/evidence/0908/near_starve.bat")" "C:\\c5-64bit-work\\<t>\\near"` (under a minute, prints
`RESULT: as described`) · [live-terrain-mountain-partial.md](../05-graphics-composition/live-terrain-mountain-partial.md) 10.

### 3.15 I want a save on an instance only for one run (put in, then taken out by hash)
```
python -I server/evidence/0615/4914/saves_snap.py snap    --instance <inst> --work C:/c5-64bit-work/<t>/pp
python -I server/evidence/0615/4914/saves_snap.py put     --instance <inst> --work C:/c5-64bit-work/<t>/pp --file <local>.Civ5Save --as <C5H-name> --sha256 <hex>
python -I server/evidence/0615/4914/saves_snap.py restore --instance <inst> --work C:/c5-64bit-work/<t>/pp     # after the run's end
```
`put` never overwrites; `restore` moves every save the run made (and the put copy) to `<work>/saves_moved/` and puts
back by hash any save the run overwrote (the loads overwrite `AutoSave_*`) · seconds · 0615 W8/W9, 2026-11-21 ·
`[L]` 2026-11-21 · [live-terrain.md](../05-graphics-composition/live-terrain.md) 11.2.

**A save a headless tool wrote (civ5-headless, a server direct-mode save) gets its header DLC list checked first**:
```
python -I server/evidence/5112/dlc_header_5112.py check <save>.Civ5Save <a save the EXE wrote on that install>.Civ5Save
python -I server/evidence/5112/dlc_header_5112.py swap <save>.Civ5Save <that reference> <new copy>.Civ5Save   # exit 1 above
```
Exit 1 names the missing or extra DLC; such a save crashes the EXE at load (K49). `swap` rewrites only the header's DLC
block (body and pregame byte-identical, checked) · under 1 s · 5112, 2026-12-01 · `[L]` 2026-12-01 (four loads) ·
[save-mod-mismatch.md](../03-dll-engine-boundary/save-mod-mismatch.md) 7.

### 3.16 I want to prove an instance is back as I claimed it, before I release it
```
python -I render/evidence/0615/4915/restore_check.py C:/c5-64bit-work/<t>/pp/std-backup/manifest.json [C:/c5-64bit-work/<t>/stock/backup/<inst>/manifest.json]
python -I tools/instances/provision.py verify <inst>        # rc 0
```
The first manifest is the backup of the session's first prep (`run_3308.py prep`; `runner.py prepare` writes the
second): every file must be hash-equal now, or absent if it was absent then; exit 1 lists the differences · seconds ·
0615 W9, 2026-11-21 (c5h-a, c5h-b) · `[L]` 2026-11-21 · [live-terrain.md](../05-graphics-composition/live-terrain.md) 11.4 "Release".

### 3.17 I want the logs of every process of a long session (the harness keeps only the newest 10 run folders)
`cp -r "<user dir>/Logs/VP64/run/<folder>" C:/c5-64bit-work/<t>/runs/` after each process ends (a folder still in use
cannot be copied whole) · seconds · a 4-hour I3 session lost its first reload processes' logs this way (0615 W9,
2026-11-21) · `[L]` · [live-terrain.md](../05-graphics-composition/live-terrain.md) 11.4.

### 3.18 I want the farm buildings off (bisecting a report) or the farm area event timed
In `[composite]` of `shell_composite.ini` beside the proxy (the installer lays one), right under the `[composite]` line,
or as the environment variable of the EXE:
```
farm_end_post=0        # VPSHELL_FARM_END_POST=0: no farm-end post, no farm building with ServerFarmFields = 1
farm_area_probe=1      # VPSHELL_FARM_AREA_PROBE=1: DIAGNOSTIC, the builder object's area listener timed per call
```
Read by the proxy every second; vpproxy.log `farm_guard: proxy keys: ... farm_end_post=0 (ini) ...` and per load
`farm-end posts N (...)`, `area probe: N calls ...` (every value in `farm-area-calls.log` in the run folder) · 0655
(2026-11-21) · `[L]` · [farm-builder-guard.md](../02-exe-internals/farm-builder-guard.md) 13.3, 13.4.
The farm manager's pending list (4390913 only, read only): `python -I shell/evidence/0655/farm_pending.py <game pid>` · `[L]`.
Where the EXE put each farm building against its field curves (4390913 only, read only; exit 0 when every record sits on
the placer's rule): `python -I shell/evidence/0657/farm_records.py <game pid> [--rows N]` · about 3 s on the huge save ·
0657 (2026-11-22, a stock load on c5h-b) · `[L]` · [cities-and-landmarks.md](../05-graphics-composition/cities-and-landmarks.md) 2.6.2.
A headless Ghidra read of build 4390913 (decompile, references, a listing), read only, on your own copy of the project:
`cp -r "$USERPROFILE/tools/ghidra-projects/civ5/." C:/c5-64bit-work/<t>/ghidra/` (249 MB, seconds), a `Dec.java` post
script (copy one from a scratch folder that has it, e.g. `C:/c5-64bit-work/9078/scripts/`; items `d:ADDR`, `r:ADDR`,
`x:ADDR:N`, `o:HEX` without `0x`), then `JAVA_HOME="$USERPROFILE/tools/temurin-jdk-21.0.13+9" cmd //c
"%USERPROFILE%\tools\ghidra-12.1.4\support\analyzeHeadless.bat" "C:\c5-64bit-work\<t>\ghidra" civ5 -process
CivilizationV_DX11.exe -readOnly -noanalysis -scriptPath "C:\c5-64bit-work\<t>\scripts" -postScript Dec.java <out.txt>
<items...>` · about 25 s for ten functions · output never committed (D83) · 0657 (2026-11-22) `[L]` ·
[reverse-engineering-setup.md](reverse-engineering-setup.md) 2.
In that read, `x:ADDR:N` prints nothing unless ADDR starts an instruction; to read backwards from a call site in code outside any function (a `REF ... in ?`), pass several 16-byte-aligned starts in one call (`x:004b3e00:150 x:004b3e10:150 ...`) and keep the ones that print; a float or an import name at a VA is read from the golden copy `F:/c5-64bit-work/golden/civ5-steam-build4390913-ws/CivilizationV_DX11.exe` through its PE section table · 5383 (2026-12-08) `[L]` · [effects-server.md](../05-graphics-composition/effects-server.md) 5.19.
Whole-program reachability in that project (who can reach an instruction, which vtable slots reach it): do NOT use
Ghidra's function bodies or call graph: the project has no functions at many vtable targets (some are undisassembled
data) and folds tail-jump targets into callers' bodies (0x542260 sits inside 0x5AA160's), so a function-based search saw
a fraction of the callers. Walk instruction flow instead, and add callers from a raw rel32 index of `.text` (E8/E9),
disassembling in memory: 5457's `QcRev2.java` (backward from instructions naming an address range, to N call levels,
listing vtable slots reached) and `Qc2.java` (forward per slot with virtual call sites), kept with helpers and a
README in `C:/c5-64bit-work/keep/5457-ghidra-scripts/` (the address range is a constant at the top of each script); from
your worktree `bash C:/c5-64bit-work/keep/5457-ghidra-scripts/gh.sh '<your project copy>' '<out dir>' <who> QcRev2.java
rev.txt 12 0x9EA718:260 0xA04240:152 x0x7052B0` (through `quietlock.py run`, so it waits out priority windows) · about
1 min of Ghidra · output local only (D83) · 5457 (2026-12-10) `[L]` for the scripts; the kept `gh.sh` is 5457's
scratch driver with its paths made arguments, and was stopped while waiting for a window before it ran (`[I]`) · [message-queue-and-fixed-buffers.md](../02-exe-internals/message-queue-and-fixed-buffers.md) 1c.
The same read of build 26577625 (there is no analysed project of it): import a scratch copy of the golden EXE into a new
local project WITHOUT analysis, then decompile single functions (Dec.java's `d:` creates the function at the address):
`cp F:/c5-64bit-work/golden/civ5-steam-build26577625-ws/CivilizationV_DX11.exe C:/c5-64bit-work/<t>/g26/bin/`, then
`cmd //c "%USERPROFILE%\tools\ghidra-12.1.4\support\analyzeHeadless.bat" "C:\c5-64bit-work\<t>\g26\proj" civ5n -import
"C:\c5-64bit-work\<t>\g26\bin\CivilizationV_DX11.exe" -noanalysis` (JAVA_HOME as above; about 1 min, through
`quietlock.py run`), then the `-process CivilizationV_DX11.exe -noanalysis -scriptPath ... -postScript Dec.java <out> d:<VA>`
line on `civ5n` (about 30 s). The VA comes from `tools/exebuild/addr_match.py` (`match_code`) and stays local (D202). Without
analysis the decompile has no callee names and some `unaff_` registers, but offsets and constants read as usual. Scripts
of 0727: `C:/c5-64bit-work/0727/g26/import.sh`, `dec.sh` (scratch) · 0727 (2026-11-25) `[L]` ·
[observer-switch-minimap.md](../05-graphics-composition/observer-switch-minimap.md) 6.6.
Whether a function of build 4390913 is byte-equal in build 26577625 (an addr_match carry is only a 16-160 byte match): see
`proxy/tests/minimap_fog/layout_check.py` (whole-function masked compare and the relocated operands; prints verdicts only) ·
0727 (2026-11-25) `[L]`.
How much of each farm's own hex the server's farm fields leave bare (offline, synthetic farms, the producer's own code):
`python -I perf/quietlock/quietlock.py run --who <t> --what "farm coverage" -- python -I server/evidence/0889/farm_coverage.py
--exe <render build>/tests/farmfields/c5r_farmfields_layout.exe --work C:/c5-64bit-work/<t>/cov [--seeds 0,12345]` · about
4 min for three arrangements x three seeds (Python sampling) · prints a table only · 0889 (2026-11-29) `[L]` ·
[farm-fields-layout.md](../05-graphics-composition/farm-fields-layout.md) 18.1.
A worker builds a farm on a chosen plot, watched turn by turn, then a save and its load (Lua channel DLL; claim owner in
`C5_POOL_OWNER`; `C5_HARNESS_BIN` when the worktree has no harness build): `bash server/evidence/0889/drv_0889.sh <inst>
put|prep <save>|launch|dismiss|lua pick.lua|lua build.lua X Y|look X Y|shot <tag> "<what>"|turns N X Y|save <name>|stop|restore`
· 10 Tiny turns about 1 min · 0889 (2026-11-29, c5h-new-b) `[L]`. Traps (`[L]`): `turns.py end` sets every unit's moves to 0,
so a worker's build does not progress (three turns stuck): `drv_0889.sh turn` uses `endturn.lua`, which spares a unit with a
build; on that instance's DLL the city and unit bindings refuse a Lua boolean where a number is expected (`CanTrain`,
`PushOrder`, `PushMission`, `CanStartMission`: "number expected, got boolean"), so `0766/choose.lua` pushes nothing there
and production blocks the turn (ENDTURN_BLOCKING_PRODUCTION): pass 0 / 1; a farm is not built on a plot outside the borders
(`build.lua` gives an unowned plot to the capital).

The old build's headless Ghidra read for your own ticket (5101, 2026-12-01): copy `$USERPROFILE/tools/ghidra-projects/civ5` to your own folder (249 MB) and W221's `Dec.java` + `dec.sh` with your paths, 25-40 s per call, items d:/t:/r:/s:/o:/x:; vtables and constants by reading the input copy's bytes (a PE section map script). Nothing it prints is committed (D83).

The EXE's name hashes (an effect's or an event's name, e.g. `PROJECTILE` 0xC89BA0AD, `ProjectileEnd` 0xDC1F9F07) are the CRC-32 of the text without the final xor: `python -I -c "import zlib; print(hex(zlib.crc32(b'ProjectileEnd') ^ 0xFFFFFFFF))"`; a float constant at a VA is read from the project's input copy with a few lines of Python (the PE section table; e.g. 0x9E4B24 = 0.14) · 5095 (2026-12-01) · `[C]` · effects-server.md 1.1.1.

---------------------------------------------------------------------------------------------------------------------

### 3.19 I want the release's installer-laid layout at a chosen graphics setting, with a composite swapped in by hash
```
export ROOT0804=C:/Users/<you>/c5-instances                                # skips the slow pool list in every phase
bash shell/evidence/0804/drv_0804.sh <inst> install                         # the release installer (EXE0804= to change), player DLL set first
LEADERAA=1 bash shell/evidence/0804/drv_0804.sh <inst> msaa 8               # GraphicsSettingsDX11.ini backed up by SHA-256 once, then MSAASamples (+ AllowLeaderAA)
bash shell/evidence/0804/drv_0804.sh <inst> composite <dll>                 # composite + its manifest rewritten (proxy/tools/shell_manifest.py write), both by hash
PLAY=1 bash shell/evidence/0804/arm_0804.sh <inst> <tag> <save> <seconds>   # launch, trace + .shot triggers, pans/zooms, safe stop, collect, summary
bash shell/evidence/0804/accept_0804.sh <inst> <save> <seconds> 8:1 8:0 4:1 2:1 1:1   # a series of arms, "samples:AllowLeaderAA"
bash shell/evidence/0804/drv_0804.sh <inst> compositeback|msaarestore|remove # each by hash; remove = the installer's removal + tree diff + verify
```
An arm takes about 7 min plus its play. TRAPS: the harness refuses `FullScreen = 1` (`launch.check_launchable`), so
exclusive full screen cannot be armed on any machine; `cli.py -i <inst> wheel X Y -- -1` is refused ("ticks required"):
zoom out with `cli.py -i <inst> wheel X Y -1` and check each step's exit code; a graphics report needs the player's whole
`GraphicsSettingsDX11.ini` (MSAA reproduced only with `AllowLeaderAA = 1` as well). `research/02-exe-internals/evidence/4967/lay.py` does not
lay the modpack form (it writes the helper into `MODS/(1) Community Patch`); use a mods-form instance for it ·
0804 impl-0804 (2026-11-26, c5h-55-c, EXE 26577625 and 4390913) · `[L]` ·
[shared-texture-and-compositor.md](../05-graphics-composition/shared-texture-and-compositor.md) 16.

### 3.20 I want a multiplayer LAN staging room on one instance (host, Ready), with server.exe and the proxy swapped in by hash
```
bash server/evidence/0864/drv_0864.sh <inst> install|remove|stop|collect <tag>   # through 0860's driver; W0864 work folder, C5_OWNER0864 owner
bash server/evidence/0864/drv_0864.sh <inst> swap <build_server out>             # server.exe + proxy into the installed modpack layout, SHA-256 first, manifest rewritten
bash server/evidence/0864/drv_0864.sh <inst> swapback                            # both back by hash
bash server/evidence/0864/drv_0864.sh <inst> menu                                # the game to its main menu (no front-end patch, no load)
bash server/evidence/0864/host_lan.sh <inst> <tag> "<what>"                      # MULTIPLAYER, LAN, host; hovers Ready, clicks it, two diagnostic pictures
bash server/evidence/0864/gbe_lan.sh <inst> on <other port> [<steamid> <name>] | off   # the instance's networking on a loopback LAN, its settings by hash
```
`host_lan.sh` posts clicks at client fractions read for a 2560x1440 window; the pictures go to the Visual Checks feed (issue 0864). A
lone host already shows the Ready block of fork issue 10 (the check is local to each player). TRAP: two test instances on ONE
machine do not complete a LOCAL NETWORK join: the joiner lists the host's game, then "Error joining multiplayer session." (its
`Logs/net_connection_debug.log`: `JoinRoomFailed ... Error Code: 0`; the host logs no attempt); why is not established. Corrected
2026-11-29 (0915): an INTERNET game joins between the same two instances on one machine (3.20a); was "use two PCs for a join" ·
0864 (2026-11-28, c5h-55-mpk and c5h-55-mpk2, 0.1b5h1, EXE 26577625) · `[L]` ·
[multiplayer-missing-dlc.md](../03-dll-engine-boundary/multiplayer-missing-dlc.md) 5.

### 3.20a I want a two-human multiplayer game on ONE machine (two test instances, INTERNET join) with the installed product
```
python -I -X utf8 tools/queue/desk_slots.py --kind SLOT --plain --who <you>      # exit 0; the two game places granted
C5_JOB_OWNER=<you> C5_POOL_OWNER=<you> python -I perf/quietlock/quietlock.py run --who <you> --what "<t> run_pair" -- \
  python -I tools/mp/run_pair.py --host c5h-55-mpk --join c5h-55-mpk2 --build <installer.exe | layout folder> \
  [--installer <installer.exe>] --map tiny --to-turn 1 --out C:/c5-64bit-work/<t>/<new folder> \
  --owner <you> --ticket <t> --address <you> --hours 2
python -I tools/mp/run_pair.py --restore <out> --owner <you>    # only when pair.json lists to_restore
```
One command claims both, backs up by SHA-256, installs, sets the network and the map size, launches, hosts, joins, starts,
plays to the turn, exits, puts everything back by hash and releases. Exit 0 and `<out>/pair.json` (build hashes, steps,
times, clicks, restore rows); 7 = the join failed, 12 = something is not restored (claims kept). 8 to 12 min. A file
`STOP` in `--out` ends it at the next check through the same teardown. `--fail-join <joiner>` is the negative test.
TRAPS: the INTERNET button resets a network game to the Small world, so a size set at the main menu is lost (`--map`
changes the host's multiplayer defaults file); about one picture in ten lacks the interface (capture artefact, 5224) ·
5429 impl-5429 (2026-12-10, c5h-55-mpk + c5h-55-mpk2, 0.1b7h1 on VP 5.5, EXE 26577625) · `[L]` ·
[multi-client-on-one-machine.md](multi-client-on-one-machine.md) 12.

The older recipe, still used for the host's fog result (join_arm.sh, waitfog.sh):

#### 3.20a-old I want a two-human multiplayer game on ONE machine (two test instances, INTERNET join), and the host's fog result
```
bash server/evidence/0860/drv_0860.sh <inst> install                       # on both (EXE0860 = the release installer; W0860 work folder)
bash server/evidence/0860/drv_0860.sh <host> swap <server bin> <shell bin> # optional: a branch's server.exe + composite on the host, by hash
ROOT0864=<host root> bash server/evidence/0864/gbe_lan.sh <host> on <joiner port>
ROOT0864=<joiner root> bash server/evidence/0864/gbe_lan.sh <joiner> on <host port> <steamid> <name>
W0864=<work> bash server/evidence/0915/join_arm.sh <host> <joiner> <tag> "<arm text>"   # menus, INTERNET host + join, Ready, waitfog
bash server/evidence/0915/waitfog.sh <inst> [seconds]                      # the newest run's fog install or failure, bounded
```
`join_arm.sh` clicks client fractions of a 2560x1440 window (INTERNET 0.500 0.407; in the INTERNET staging room Fill with AI is
0.542 0.977, where LOCAL NETWORK's 0.480 is Save Game; the list's first row 0.40 0.264, its Join Game 0.643 0.264); about 4 min
from launch to the game. Afterwards: `drv_0860.sh <inst> stop` on both, `gbe_lan.sh <inst> off` on both (originals by hash),
`drv_0860.sh <host> swapback`, `drv_0860.sh <inst> remove` (ROOT0860 = the instance's root for the F: pair member). The host
waits, drawing nothing, until the joiner has loaded (c5h-55-mpk2 on F: loads about 12 s after c5h-55-mpk on C:) · 0915
impl-0915a (2026-11-29, c5h-55-mpk host + c5h-55-mpk2 joiner, 0.1b5h2, EXE 26577625) · `[L]` ·
[multiplayer-host-fog.md](../03-dll-engine-boundary/multiplayer-host-fog.md) 4a.

#### 3.20a, part 2: scripted turns, the oracles and the verdict (5430, 2026-12-10, `[C]` fakes only; live after the MC's hold #39025)
```
C5_JOB_OWNER=<you> C5_POOL_OWNER=<you> python -I perf/quietlock/quietlock.py run --who <you> --what "<t> mp_sanity" -- \
  python -I tools/mp/run_pair.py --host c5h-551-mpk --join c5h-551-mpk2 --build <installer.exe> --map tiny \
  --turns 10 --script sanity --out C:/c5-64bit-work/<t>/<new folder> --owner <you> --ticket <t> --address <you> --hours 2
PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -m pytest tools/mp/tests -q      # 88 tests, about 50 s
```
`pair.json` `verdict`: PASS exactly at exit 0. 14 oracle 1 (game's own desync signs), 15 scripted step or save, 16 oracle 2
(`<out>/statscmp-<host>-<joiner>.txt`), 17 unclean end. `--oracles none|gamesigns|statsdb|all`. `--profile` other than
`none`: exit 2 until 5428 adds netshape's pairglue script (not on main yet). The `statslog` step sets `SQLITE_LOGGING` to 1 in each test
copy's installed Community Patch options by hash (stats.db is off by default) · 5430 impl-5430 · `[C]` ·
[multi-client-on-one-machine.md](multi-client-on-one-machine.md) 12.5.
Oracles 3 and 4 (5432 impl-5432, 2026-12-10, `[C]` fakes and 5431's recorded host-test output; live after the hold):
```
python -I tools/mp/digestcmp.py <host run>/mp-digest.tsv <joiner run>/mp-digest.tsv --dump-a <host run>/mp-digest-dump.tsv \
  --dump-b <joiner run>/mp-digest-dump.tsv --sync-src <DLL source of the server's pin: CvGameCoreDLL_Expansion2 or its parent> [--json out.json]
PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -m pytest tools/mp/tests -q      # 149 tests (with test_digestcmp.py), about 30 s
```
digestcmp: exit 0 equal over N turns, 3 first difference (turn, kind; with both dumps the object and the variable by name), 4
malformed or truncated, 5 not lined up, 2 usage. In run_pair, oracle 3 (`digest`, exit 18) runs by default and is skipped
while `mp_turn_digest` is off on every instance (set it per instance with vpproxy.ini `server_cfg_extra`, see the turn digest
entry in section 2); oracle 4 (`savediff`, exit 19) runs only when named: `--oracles all,savediff` ·
[mp-oracles.md](../03-dll-engine-boundary/mp-oracles.md) 2.

### 3.20b I want VP's Modpack Maker calls on a patched game, and where their files land (0879, 2026-11-29, `[L]`)
```
export ROOT0879=<instance root> W0879=C:/c5-64bit-work/<t>/run C5_OWNER0879=<claim owner>   # ROOT0879 skips the slow pool.py list (minutes under load)
bash server/evidence/0879/drv_0879.sh <inst> install            # EXE0879 = the installer (default 0.1b5h2's)
bash server/evidence/0879/drv_0879.sh <inst> pre                # records the installed server.exe and the modpack's UI/Override listing
bash server/evidence/0879/drv_0879.sh <inst> putsave <save> <NAME> ; ... launch <NAME>
bash server/evidence/0879/drv_0879.sh <inst> checkp P1 "<arm>"  # release server only: Delete/Create/Write/AddUIAddin/DeleteMPMP, run vs game folder
bash server/evidence/0879/drv_0879.sh <inst> stop ; ... swap <build>/bin/server.exe ; ... launch <NAME>
bash server/evidence/0879/drv_0879.sh <inst> checkf F1 "<arm>" [full]   # branch server only; modpack form: one WriteMPMP of a new test file, removed by content
bash server/evidence/0879/drv_0879.sh <inst> stop ; ... swapback ; ... collect <tag> ; ... rmsave <NAME> ; ... remove
```
TRAP: on a modpack-form instance (VP itself in `Assets/DLC/VP_MODPACK`) never run `Game.CreateMPMP`/`DeleteMPMP` with a
server that uses the game folder (the fixed one, or stock): CreateMPMP overwrites the modpack's UI files and empties
every `<GameData>` file in its `Override`, DeleteMPMP removes VP. The driver refuses both there (`checkp` only with the
installed release's server.exe, whose calls land in the run folder; `checkf full` only without a VP_MODPACK) ·
[multiplayer-missing-dlc.md](../03-dll-engine-boundary/multiplayer-missing-dlc.md) 8.1.

### 3.20c I want frame rate and the proxy's calls per frame in a host-alone multiplayer game against single player (one modpack instance)
```
export H0910=<inst> J0910=<inst> W0910=C:/c5-64bit-work/<t>/ws      # H = J: the host alone (c5h-55-mpk2 on 2026-11-29)
bash perf/evidence/0910/ws0910.sh begin ; bash perf/evidence/0910/ws0910.sh lan on   # gfx/user ini backed up, WaitForVSync 0; loopback LAN networking on
bash perf/evidence/0910/ws0910.sh install                 # 0.1b5h2 by its installer (drv_0860.sh); `remove` takes it out
INGAME0910=1800 bash perf/evidence/0910/ws0910.sh mp1 P1  # host-alone INTERNET game, meas0910 rest + pan, its AutoSave_Initial kept
bash perf/evidence/0910/ws0910.sh spnew P1-spn            # a NEW single-player game with the same settings (another map)
bash perf/evidence/0910/ws0910.sh remove ; bash perf/evidence/0910/ws0910.sh lan off ; bash perf/evidence/0910/ws0910.sh finish
python -I -X utf8 perf/evidence/0910/an0910.py $W0910/P1-spn $W0910/P1 --json out.json --tsv out.tsv   # copy the drv logs-<tag> folder into each arm first for the split
```
`mp1` clicks client fractions of a 2560x1440 window: MULTIPLAYER 0.500 0.438, STANDARD and INTERNET 0.500 0.407, then
**12-15 s** before the lobby's Host Game (0.622 0.973; a click 5 s after the lobby opened was ignored, the list was
refreshing), the setup screen's Host Game at the same place 8 s later, "Retrieving Host Information" then the staging
room after 12-30 s, Fill with AI 0.542 0.977, Ready 0.549 0.269; the game starts by its countdown (Continents, Small,
Quick, 6 majors: the copy's saved MP settings). TRAPS `[L]`: on a loaded workstation `frontend.py menu-ready` passed
about 9 min before the front end was up and the clicks went to the start-up screen: `menu()` now waits for
`MainMenu: Restoring MainMenu UI` in Lua.log; a load took 9-11 min. The multiplayer game's `AutoSave_Initial` loaded
through the harness's single-player loader comes up as a NETWORK game again (`ws0910.sh sp`: net_mp=true): use `spnew`.
PrintWindow pictures time out while the EXE loads (its thread does not pump messages). `TaskStop` of a running
`ws0910.sh` does not stop its loop or children (EFFECTIVENESS item 7): use `$W0910/STOP` between arms of
`series0910.sh`. Every number from the workstation is an indication (D106) · 0910 impl-0910b (2026-11-29/30,
c5h-55-mpk2, EXE 26577625, 0.1b5h2) · `[L]` · [frame-rate-multiplayer.md](../08-performance/frame-rate-multiplayer.md)
4, 5.4. The laptop's mods-form copy cannot host (the mods form has no multiplayer UI; a scripted host crashed the stock
EXE, same file 5.1).

### 3.20d I want 0962's observer-mode arm (huge t350, both quick modes, the AI drain keys) with a branch's server.exe
```
python -I tools/harness/pool.py claim --owner <you> --name c5h-55-c --hours 2 --ticket <t> --address <you> --note "<grant>"
python -I tools/instances/provision.py set-dll c5h-55-c --dll "C:/c5-64bit-work/keep/vp-release/vp-Release-5.5/user/MODS/(1) Community Patch/CvGameCore_Expansion2.dll"
bash server/evidence/0971/drv0971.sh c5h-55-c install                     # the 0.1b5h3 installer by SHA-256 (W0971 = work folder)
bash server/evidence/0971/drv0971.sh c5h-55-c swap <build_server out>/bin # ONLY VP64/server.exe, the installed one kept by hash
python -I server/evidence/0615/4914/saves_snap.py snap --instance c5h-55-c --work <W>/saves
python -I server/evidence/0615/4914/saves_snap.py put --instance c5h-55-c --work <W>/saves --file "<MG>/ModdedSaves/single/C5H-0673-D237-VP55-HUGE_0350-B.Civ5Save" --as C5H-0971-D237-HUGE_0350
C5_HARNESS_BIN=<main checkout>/tools/harness/native/bin SHOTS_S=150 bash server/evidence/0971/arm0971.sh c5h-55-c K1 "AiDrainUnordered=1 AiSkipVisualDrain=1 AiUpdateTickMs=0 GameEventsOneCrossing=1 HiddenEmbarks=1" 0
bash server/evidence/0971/drv0971.sh c5h-55-c optback ; ... iniback ; saves_snap.py restore ... ; ... swapback ; ... remove
python -I -X utf8 server/evidence/0971/an0971.py holds <W>/inst-c5h-55-c/logs-K1/VP64/run/<run>/render.log
```
A server built at the lock pin 79e4e8100 (= 0.1b5h3's x64 DLL) swaps in with the installed proxy (the proxy does not check
server.exe's hash). The arm script reads the main checkout's harness binaries through `C5_HARNESS_BIN` (a fresh worktree
has none); a command line naming that path is refused by a worktree-isolated session's checker: put it in a script file.
The game is the same as 0962's (33,365 position calls in K1). Set-up 10 min, the arm 17 min, restore 5 min on a loaded
workstation · 0971 (2026-11-30, c5h-55-c, EXE 26577625) · `[L]` · [unit-server-scene.md](../05-graphics-composition/unit-server-scene.md) 17.6.3.

### 3.20e I want the Force Resync pressed in a two-human multiplayer game with the patch, and turns after it (5125, 2026-12-02, `[L]`)
```
W5125=<work> bash server/evidence/5125/setup_5125.sh up <proxy dll>   # saves snapped (incl. multi/auto), 0.1b6h1 on both, host proxy + #13706 DiploCorner by hash, the test copies' LAN settings
W0864=<work> bash server/evidence/0915/join_arm.sh c5h-55-mpk c5h-55-mpk2 <tag> "<arm>"   # menus, INTERNET host + join, Ready, waitfog (3.20a)
bash server/evidence/5125/drv_5125.sh <inst> button                      # ForceResyncButton hidden/disabled in the DiploCorner state
python -I tools/harness/cli.py -i c5h-55-mpk click 0.9029 0.1566        # the host's button (2554x1411 client; take a picture first, it moves with the corner's buttons)
bash server/evidence/5125/drv_5125.sh c5h-55-mpk logs                    # 's_wantForceResync set (was 0)'
bash server/evidence/5125/turns_5125.sh c5h-55-mpk c5h-55-mpk2 6        # turn 0 (the resync at its end) + 5 turns, both humans
python -I tools/harness/lua.py --instance <inst> --state InGame "UI.ExitGame()"   # joiner first, after the newest multi/auto save settled
W5125=<work> bash server/evidence/5125/setup_5125.sh down               # everything back by hash; then provision.py verify <inst> --quick
```
The resync shows in the EXE's `Logs/net_message_debug.log` (`NetForceResync`, then the host's save in chunks) and as
`Saves/multi/auto/AutoSave_Resync.Civ5Save`; each server loads the session again in the same run (`server.log`: `save variant:`,
`units: load setup 2 ended`). `Exe.CanScheduleResync()` through the Lua channel answers `not_ui_thread`: read the button. The
first picture after the load lacked the interface; take a second. `C5_HARNESS_BIN` in a fresh clone (3.20d's note; put it in a
script file). Set-up 1 min, menus to game 9 min, press to turn 6 about 6 min, restore 2 min · 5125 impl-5125b (2026-12-02,
c5h-55-mpk + c5h-55-mpk2, EXE 26577625, 0.1b6h1, proxy 48a6dabf) · `[L]` ·
[multiplayer-missing-dlc.md](../03-dll-engine-boundary/multiplayer-missing-dlc.md) 4.4.

### 3.20f I want an imperfect network between two local programs (netshape; stand-ins only so far)
```
python -I tools/netshape/netshape.py run --profile broadband --seed 7 --out <new folder> --pair-a 127.0.0.1:<port A is told>,127.0.0.1:<A's own port> --pair-b 127.0.0.1:<port B is told>,127.0.0.1:<B's own port> --control
python -I tools/netshape/netshape.py run --again <run folder> --out <new folder> --pair-a ... --pair-b ...   # same seed and profile
python -I tools/netshape/netshape.py replay <run folder>      # rebuilds the event logs, exit 1 on a difference
python -I tools/netshape/netshape.py profiles                 # checks and lists the profiles
C5_JOB_OWNER=<you> PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I perf/quietlock/quietlock.py run --who <you> --what "netshape suite" --minutes 3 -- python -I -m pytest tools/netshape/tests -q
```
Needs Python 3.11, no game and no rights. Ready in about 1 s; ends on the line `stop`, when its standard input closes, or
after `--max-seconds` (14400). Output: `<folder>/events/*.log`, `outcomes.log`, `report.json`. Suite 65 to 90 s. Not yet run
between two game instances (5426, 5428) · 5427 (2026-12-10) · `[L]` with stand-ins · [netshape.md](netshape.md).

### 3.20g I want a test copy on oldpc or the laptop on Valve's steam_api.dll, a D162 journey on it, or one side of a two-machine network game (5545, 2026-12-13)
```
GRANT=<MC-B's entry> HOST=oldpc bash server/evidence/5545/submit5545.sh j0       # read only: Steam runs? signed in yes/no, build, DPI, numpy
GRANT=<entry> HOST=oldpc bash server/evidence/5545/submit5545.sh convert         # provision.py set-steam tb2-551 --api valve, verify
GRANT=<entry> HOST=oldpc bash server/evidence/5545/submit5545.sh smoke           # one client to the main menu and back
GRANT=<entry> HOST=oldpc bash server/evidence/5545/submit5545.sh journey         # release-basic 5.5.1, product route, 0.1b8h1 by its installer
GAME=Game-$(openssl rand -hex 3)   # one new neutral name per game, the same on both machines (no project or ticket name, MC-B #43108)
python -I tools/testbed/commission.py --host H ship-bases --only vpmodpack551        # once per host, under a grant
python -I tools/testbed/commission.py --host H create-instances --profile modpack551 --names tb1-551mpk   # tb2-551mpk on oldpc
GRANT=<entry> HOST=laptop GAME=$GAME bash server/evidence/5545/submit5545.sh mp-host   # tb1-551mpk hosts, start it first
GRANT=<entry> HOST=oldpc  GAME=$GAME bash server/evidence/5545/submit5545.sh mp-join   # tb2-551mpk joins
GRANT=<entry> HOST=oldpc bash server/evidence/5545/submit5545.sh back            # set-steam back (byte-identical by hash), verify --full
PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -m pytest tools/mp/tests server/evidence/5545/test_job5545.py -q   # offline, about 25 s
```
Needs MC-B's per-job grant on desk 0136, a commit pushed (the job runs it) and `tools/harness/native/build.bat`; for
everything after `j0` a Steam client the owner started and signed in on that machine (no agent starts, signs in or
operates it, D200/D404; the jobs refuse with exit 3 without `steam.exe` in the session); never on the workstation
(D334; the harness refuses). The laptop runs the owner's account: its MP side only while the owner does not play
(one account, one computer [I]). A network game needs the modpack copies (`*-551mpk`, profile modpack551): the game
turns mods off in multiplayer, and run_pair refuses the mods551 copies. run_pair's own form: `--role host --host <copy> --game-name <name> --peers 1` or
`--role join --join <copy> --game-name <name>` (gamesigns only; no `--fail-join`, no `--profile`). j0 about 1 min,
convert about 5 min, journey 30-60 min, each MP side 15-30 min. Output: the job's `out/job5545.json`, `out/pair/pair.json`.
Live 2026-12-13 (5545 live part, `[L]`): `j0` about 1 min, `hashlist` 1-3 min, `ship-bases --only vpmodpack551` 38 s
to oldpc, `create-instances` about 3 min a copy, `convert` 1 min, `smoke` 1.5 min (PASS on oldpc under the second
account). **oldpc's game floor:** with the owner's Steam client signed in, oldpc had 5.2 GB free commit (floor 6 GB,
16 GB RAM), so every game launch there is refused (rc 2, "free commit ... below the floor") until the owner frees
memory; agents never override it for a whole game (MC #42834). See the free commit first with a read-only probe under a
grant: `python -I -X utf8 tools/testbed/tb.py --host oldpc submit --grant <entry> --by <you> --no-game --name memprobe
--timeout 300 --wait -- "%TESTBED_PYTHON%" server/evidence/5545/memprobe.py 15` (about 1 min; free commit, commit
limit, the 15 largest processes by private bytes, image names only). Compare two hash lists of a copy (`hashlist`
before and after) with `python -I server/evidence/5545/cmp_hashlists.py <before>/out/job0934.json
<after>/out/job0934.json`. J2 (journey) PASSED on oldpc 2026-12-13 (job `20261213-181421-2706`, 64/64 steps; the job now waits until the game window answers before the replay, `--ui-ready-s`). After a journey, `back` leaves `instance.json` not byte-identical (set-dll's history): restore it with `restore_file.py --dst N --src N --rel instance.json --src-rel gbe-off/instance.json.pre --want <J0 hash> --have <now> --drop-pre`, then `job0934.py --phase autosaves-back --from-job <J0 hashlist job> --names N` (removes the journey's autosaves, verifies, lists). J3 (MP) NOT VERIFIED live yet (2026-12-13: not run, oldpc's free commit 5.87 GB). Never wrap a `tb.py submit` in `timeout`: a cut upload leaves `incoming/<id>/` on the host, shown as `submitting` and counted against the laptop's `max_game_jobs` for 15 min; remove it with `tbclient.host_submit(cfg, tr, "release", cfg["root"], ID)` (`python -I -c` in `tools/testbed`, `cfg = tbclient.load_host(H)`, `tr = tbclient.transport_for(cfg)`) ·
[multi-client-on-one-machine.md](multi-client-on-one-machine.md) sections 13.5-13.6.

### 3.21 I want a test instance whose Documents folder has a non-ASCII name (and a release laid into it)
```
export DOCS=$(printf 'Docs T\xc3\xa9st 0920') TAGD=cp1252      # or $(printf 'Docs \xe6\x96\x87\xe4\xbb\xb6 0920') TAGD=cjk (outside CP1252)
bash server/evidence/0920/drv_0920.sh <inst> prep               # Documents copied to <inst>/$DOCS, instance.json pointed there (backup by SHA-256)
bash server/evidence/0920/drv_0920.sh <inst> install            # the 0.1b5h2 installer into the copy (EXE0920= another, edit EXE_SHA)
bash server/evidence/0920/drv_0920.sh <inst> launch REL55-TINY_0008 cp,vp,eui   # then dismiss / stop / collect <tag>
bash server/evidence/0920/drv_0920.sh <inst> swap <build_server out> ; ... unswap   # server.exe, proxy, helper by hash
bash server/evidence/0920/drv_0920.sh <inst> remove ; bash server/evidence/0920/drv_0920.sh <inst> unprep
```
`docs_0920.py` points the manifest's `env.C5_DOCUMENTS` and `user_dir` at the copy, so the shim, the harness, frontend.py
and lay-style tools all use it; the instance's own Documents is never touched; `unprep` puts instance.json back by hash and
removes the copy (only a folder with its marker). Run the installer's Python with `-X utf8` (cp1252 console: a
UnicodeEncodeError before the installer starts, 2026-11-29). A swap needs binaries of the release's x64 pin: a plain source
copy that is not the lock's is refused even with `--unlocked`, which wants git: `cp -r` the keep copy, `git init`, commit,
then `build_server.py --src <that> --deps <keep deps> --unlocked` (`C:/c5-64bit-work/0920/mk_src8459.sh`'s steps; 133 s).
The game's own `Logs.lnk`, `Saves.lnk`, `Config.ini.lnk` in the install folder are rewritten at each start to the current
Documents: the next normal start puts them back. Prep 5-8 s, install 15 s, a Tiny load about 90 s · 0920 (2026-11-29, c5h-55-c,
VP 5.5 mods form, EXE 26577625) · `[L]` · [known-crash-causes.md](known-crash-causes.md) K38.
~~TRAP (0920, 2026-11-29, `[L]`): at main's pin ac472986a (0914) a plain `build_server.py` ends `build_proxy: FAILED: the pin drops
1 audited purity row(s) not in the allow-list` (lua Player.IsMinorCivDisplayedQuestForPlayer); the server is built. For a
functional build: `proxy/build_proxy.py --src <src> --gen <server out>/gen --out <server out>/proxy --config release
--no-purity-test` (36 s; not for release checks); the re-audit is the MC's.~~ *Closed 2026-11-29 by 0923: the row was
re-audited at ac472986a and the lists re-baselined there (proxy-design.md 17.5c); a plain build passes step 7 again.
The re-audit after a pin move: 1.11.*

### 3.22 I want an upstream UI/window pull request's Lua on a modpack copy with a release laid, and the in-game Options screen driven (5400, 2026-12-10, `[L]` c5h-551-mpk)
```
bash tools/release/evidence/5400/fetch5400.sh                       # the PR's files at a head, by gh api, into C:/c5-64bit-work/5400/pr (never into git)
D=tools/release/evidence/5400/drv5400.sh; I=c5h-551-mpk
bash $D $I claim ; bash $D $I stamp ; bash $D $I rest ; bash $D $I snap take
python -I perf/quietlock/quietlock.py run --who <you> --what "<t> installer" -- bash $D $I install     # 0.1b8 for VP 5.5.1, by drv_0860
bash $D $I luain ; bash $D $I putsave "<My Games>/Saves/single/MPK55-STD-T0019.Civ5Save" <NAME>
bash $D $I build                                                     # the window-watcher stand-in (seconds)
python -I -X utf8 tools/release/evidence/5400/observe5400.py --instance $I --config "<My Games>/config.ini" --out <dir>   # run_in_background, BEFORE the launch
bash $D $I launch <NAME> ; bash $D $I opt open|untick|tick|"res 1600 900"|yes|close ; bash $D $I read ; bash $D $I win <tag> ; bash $D $I min|restore
bash $D $I stop ; bash $D $I collect <tag> ; bash $D $I luaout ; bash $D $I remove ; bash $D $I rmsave <NAME> ; bash $D $I snap restore ; bash $D $I final ; bash $D $I release
```
The in-game Options screen's Lua state is `OptionsMenu` (context id `OptionsMenu_InGame`, EUI's file when EUI is there); its
own globals (`OnFullscreen`, `OnApplyRes`, `OnCountdownYes`, `OnCancel`) are called from a one-shot
`Events.LocalMachineAppUpdate` handler (main thread: a resolution change from the channel's thread deadlocks). Install
about 10 s, load about 1.5 min, the whole run 8 min. TRAP: `cli.py shot` (PrintWindow) of a borderless (popup, full
monitor) window gives the world without the interface every time: touch `shell_composite.shot` beside the composite
and take the BMP from `Logs` · [upstream-13828-borderless-fullscreen.md](../03-dll-engine-boundary/upstream-13828-borderless-fullscreen.md) 5.

## 4. Capture

Rules: an ACCEPTANCE picture only from the full shipped system, everything else labelled `DIAGNOSTIC:` (D112); close
EXE popups before a world-renderer picture (D114); name the asset set (D94); never commit pictures (COMMON 27).
[visual-checks.md](visual-checks.md).

### 4.1 I want a validation screenshot in Visual Checks
From a harness game: `cli.py shot` (3.6) records it itself (`--no-record` only for a picture that validates nothing).
A picture made another way (RenderDoc, sceneshot, a crop):
```
python -I tools/visualcheck/visualcheck.py record PICTURE.png --what "DIAGNOSTIC: ..." --result info|pass|fail --issue <t> --instance <inst> [--reference STOCK.png --ref-how same|approximate] [--comparison DIFF.png]
python -I tools/visualcheck/visualcheck.py amend <vc-id> --what "..." --result pass       # or --image C:/x.png, --source C:/... (not /c/)
# TRAP (4985, 2026-11-22): `amend --source <folder>` rewrites EVERY entry recorded from that folder; amend one entry by its id
python -I tools/visualcheck/visualcheck.py list --issue <t> --result undescribed          # before the hand-back: must print nothing
python -I tools/visualcheck/visualcheck.py pull --host oldpc                              # test machines' pictures
```
An acceptance pair: `--what "ACCEPTANCE: <build>, <settings>: ..."` with the stock picture of the same save and camera
as `--reference ... --ref-how same` · about 0.3 s · the store `D:/c5-64bit-work/visual-checks/` (allowed on D:) ·
many pictures: copy the `rec()` function of `server/evidence/0455/4980/s09_vc.sh` (4980, 2026-11-20) · `[L]` help,
`where`, `list` · [tools/visualcheck/README.md](../../tools/visualcheck/README.md).

### 4.2 I want the scene player (sceneshot) and a replay of a bundle
```
python -I perf/quietlock/quietlock.py run --who <t> --what "sceneshot build" -- python -I server/tools/sceneshot/build_sceneshot.py --out C:/c5-64bit-work/<t>/ss [--asan] [--smoke]
C:/c5-64bit-work/<t>/ss/bin/sceneshot.exe --bundle C:/c5-64bit-work/scene-library/bundles/<id> --dumped --compare --tolerance 1:1 --asset-root C:/c5-64bit-work/scene-asset-root/mods548-vt --out C:/c5-64bit-work/<t>/shots
```
Build time NOT VERIFIED; a Tiny replay 7-12 s for 8 shots · `<out>/<frame>.png`, `sceneshot.json`; exit codes in the
README · lead-0042, 2026-11-21 · `[L]` build help, player `[C]` ·
[server/tools/sceneshot/README.md](../../server/tools/sceneshot/README.md), [offline-scene-harness.md](offline-scene-harness.md) 16, 34.
A frozen asset root (the source instance must be free): `python -I server/tools/sceneshot/assetroot.py make --from <inst> --out C:/c5-64bit-work/<t>/asset-roots/<inst>-<date>`,
then `verify <root>`; the shared one is `C:/c5-64bit-work/scene-asset-root/mods548-vt` (`C5_SCENE_ASSET_ROOT`).
Pixels with equal depth but different colour between an off and an on run are the shadow cast by added figures
(4983, 2026-11-22, `[L]`): `python -I server/evidence/0455/4983/shadowcheck.py <off> <on> <camera>`.
Does a unit an extra shows (stock hides it) cast the server's unit shadow, offline (5195, 2026-12-04, `[L]`): `bash
server/evidence/0455/5195/p1_5195.sh build|syn|shots|e9b|cmp|tonga` (synhide copies of the format-10 air bundles; per case
the recording with the flag 1, the synthetic copy with the flag 0 and 1, shadowcheck of each pair; `C5_5195_WORK` the work
folder) · a sceneshot replay about 40-50 s, the six modes about 25 min · [extras-units.md](../05-graphics-composition/extras-units.md) "4985 shadows".
TRAP (5195 and 4986's W14, 2026-12-04, `[C]` `perf/quietlock/quietlock.py`): `quietlock.py run` without `--take` and
`quietlock.py wait` look only at the lock, never at other owners' registered heavy jobs (`--job-wait` acts only with
`--take`); a step that must hold while a take's stages run reads `quietlock.py check`'s job list itself first.
Per-frame split of the units module (5056, 2026-11-23, `[L]`, diagnostic, never merged): `git apply server/evidence/0042/5056/diag5056-v2.diff`,
build sceneshot, run with `C5_DIAG_5056=1` (one diag5056 line per drawScene on stderr), then
`python -I server/evidence/0042/5056/diag_stats.py ERR.log --skip 20`. A/B: `bash server/evidence/0042/5056/bench5056.sh BASE NEW OUT 6`,
then `bench_stats.py OUT` (a HUGE_0350 run takes 75 s).
A bundle frame that has no named camera (4983, 2026-11-23, `[L]`): `sceneshot --frame <id>`; example driver
`server/evidence/0455/4983/frames_4983.sh`.

### 4.2a I want offline road-layout preview sheets (the road generator in a bundle's decal member, then sceneshot)
```
python render/build.py --config Release --target c5r_roadgen --build-dir C:/c5-64bit-work/<t>/render-build
sh render/evidence/0454/4940/shots.sh --part 1|1b [--record]     # sheets to <work>/previews or <work>/previews1b
c5r_roadgen --plots P.bin --style line --fillet 22 --merge 22 --connect all --junction cross --jitter N   # the generator alone; N 0..7
python -I render/evidence/0454/4940/linesdiagram.py OUT.png X0,Y0,X1,Y1 LABEL=LINES.bin [LABEL=LINES.bin ...]
```
`shots.sh` runs `previews.py` per scene (dense, tiny, huge) through `quietlock.py run`: plots from the bundle
(`render/evidence/0454/4933/plotsbin.py`, `tinyplots.py`, `render/evidence/0454/4940/denseplots.py`), the working copy and
cameras (`4933/bundlecams.py prep`, `aim`, `use`), `c5r_roadgen ... --dtap stock.dtap --out V.dtap` per variant, one
sceneshot per case and variant, a 3 x 2 sheet per case; `--record` puts each sheet into Visual Checks. Edit the paths at
its top (work `F:/c5-64bit-work/4940`, `bin/` holds copies of `c5r_roadgen.exe` and a sceneshot build, `--install` a
test copy's install, `--mods` a MODS folder) · needs PIL and the scene library on F: · a huge shot about 2.3 min, a
Tiny one about 40 s; the roadgen step under 1 s · sheets in `<work>/previews/`, a log per scene `<work>/<scene>/previews.log` ·
4940, 2026-11-22 · `[L]` · stops before 01:38-04:00 and on `<work>/STOP`, resumes with `--resume` ·
[docs/extras/roads.md](../../docs/extras/roads.md) 4e, [extras.md](../05-graphics-composition/extras.md) X3.10.
Part 2's sheets (4940, 2026-11-22, `[L]`, 24 min): `sh render/evidence/0454/4940/shots.sh --part 2 [--record]` makes 3x3 sheets
with a legend in F:/c5-64bit-work/4940/previews2 (reuses parts 1 and 1b's shots, 4 more per case; Huge limited to rc11, rc13,
rc14).
Pillaged plots with the rubble silhouette (0979, 2026-11-30, `[L]`, 9 shots about 9 min): `W=<bundlecams working copy of
bundle 140930 with 0892's cameras> SS=<sceneshot.exe> RG=<c5r_roadgen.exe> INST=<pure_vp install> ALBEDO=<a copy of the
install's RoadsandRails_new_D.dds> PLOTS=<plots.bin of the bundle> OUT=<dir> bash server/evidence/0979/shots_0979.sh
[case ...]`, then `python -I server/evidence/0979/sheets_0979.py <OUT> [case ...]`; variants stock / plain (keep-outs alone)
/ sil (`c5r_roadgen --albedo FILE`; `--rubble-cell N --rubble-alpha A` before `--albedo` for studies). 0892's working copy
`C:/c5-64bit-work/impl0892a/cams/work` (cases.json beside it) copies to your folder (555 MB). The albedo is BC2 (DXT3) in
pure_vp; PIL reads it (`Image.open(...).convert("RGBA")`) for the alpha studies · extras.md X3.15.

### 4.3 I want a checked working copy of the scene library on C:
```
python -I -X utf8 tools/scenelib/scenelib.py sync
python -I -X utf8 tools/scenelib/scenelib.py check [--deep]
```
Rule A runs read the C: copy, never the F: master concurrently; whoever writes the master (a recording, a baseline)
runs `sync` afterwards · first copy 7.81 GB in 55 s, refresh 13 s; check 0.85 s · last line `scenelib: OK` ·
0611 (2026-11-20) · `[L]` help · [d-drive-load.md](d-drive-load.md) 12.3.
Before a sync after a bundle swap, C: needs about 40 GB free (the copy is rewritten beside the old one; 5191, 2026-12-05) · a one-bundle offline-equals-live run needs only `C5_SCENE_LIBRARY` set to a plain folder holding that bundle (server/evidence/0042/5191/oel5191.sh, BUNDLES) · `[L]` 5191.

### 4.4 I want every bundle and camera with a report (scenerun), here or on oldpc
```
python -I perf/quietlock/quietlock.py run --who <t> --what "scenerun" -- python -I server/tools/scenerun/scenerun.py --library C:/c5-64bit-work/scene-library run --player C:/c5-64bit-work/<t>/ss/bin/sceneshot.exe --out C:/c5-64bit-work/<t>/run --issue <t> --no-baseline-write
python -I server/tools/scenerun/scenerun.py report <run dir>
```
`--library` goes BEFORE the subcommand; on the C: copy run `scenelib.py check` first and pass `--no-baseline-write`;
fidelity (`stock/`) only on the F: master. On oldpc: `scenerun.py copy --host oldpc ...` then a `tb.py submit` (the
README's form) · library pass 52-69 s without pictures · 0614, 0617 (2026-11-20) · `[L]` help ·
[server/tools/scenerun/README.md](../../server/tools/scenerun/README.md), [offline-scene-harness.md](offline-scene-harness.md) 17.
Trap (5056, 2026-11-23, `[L]`): scenerun without `--asset-root` fails a bundle (exit 9, Install) when its recorded install is a pool
instance claimed at that moment: rerun those bundles with `sceneshot --asset-root C:/c5-64bit-work/scene-asset-root/mods548-vt`.

### 4.5 I want to record a scene bundle from a live game
Set `C5_RECORDER_OWNER` to the owner of your claim first (else `C5_POOL_OWNER` is taken; with neither it refuses, exit 2):
the recorder writes it into `C5_POOL_OWNER`, `C5_JOB_OWNER`, `C5_QUIETLOCK_WHO`. `--help` prints the usage (both since
5413, 2026-12-10, `[C]` offline tests; before it the owner was "3904" by default and `--help` crashed):
```
export C5_RECORDER_OWNER=<t>
python -I server/tests/render/scenebundle/recorder_live.py prep --save tiny --instance <inst> --work C:/c5-64bit-work/<t>/rec --bin <layout>/bin --proxy <build>/proxy/bin/CvGameCore_Expansion2.dll --composite <shell build> --bundle F:/c5-64bit-work/scene-library/bundles/<save>_<yyyymmdd-hhmmss>_<machine> --after 900 --frames 8 --dump all
python -I server/tests/render/scenebundle/recorder_live.py run --save tiny --instance <inst> --work C:/c5-64bit-work/<t>/rec --checker <test build>/recorder_test.exe
python -I server/tests/render/scenebundle/recorder_live.py restore --save tiny --instance <inst> --work C:/c5-64bit-work/<t>/rec
```
Then `scenerun.py index` and `scenelib.py sync` · one live cycle about 2 min; Tiny bundle 281 MB · 4980 via
`server/evidence/0455/4980/rec_kit.py` (2026-11-20) · `[C]` docstring · [offline-scene-harness.md](offline-scene-harness.md)
"Commands a worker uses" 1, sections 9, 15.

A bundle recorded with `ServerUnits = 1` (the kit recipe, `rec_kit.py`) is recorded with the units' shadows on (the
default; no `server_cfg_extra`) by a server of main from 4749 on (format 10: shadow.bin carries the unit-mask-dropped
flag); the replay prints `N with the unit mask dropped (form 2)` with N > 0 and is byte-equal at 0:0. Recipe:
`bash server/evidence/0042/4749/w66/rec66.sh` (kit cases), `check66.sh` (staging, notes, 0:0 replay, feed kinds, index,
swap dry run) · 8 kit bundles 2026-11-22, two instances about 26 min, checks 6 min · 4749 W66 `[L]` ·
[offline-scene-harness.md](offline-scene-harness.md) 41. (Corrected 2026-11-22 by 4749 W66; it said: "needs
`render_units_shadow=0` in the run's `server_cfg_extra` until shadow.bin carries the unit-mask-dropped flag (ticket
4749)", 0670.)
The render-events x64 DLL the kit recipe records with (feed.bin keeps kinds 1000 x35 / 1001 x2): a pinned build is kept
at `C:/c5-64bit-work/pinned/render-events-addd57b8b/` (fork x64-render-events addd57b8b, `--config fast`, no LTO; its
README names the hash, readers and remover). To build one again, without an LTO link:
```
git clone --depth 1 --branch x64-render-events --single-branch <the fork's remote URL (the origin of the local fork clone)> C:/c5-64bit-work/<t>/fork-re
python -I perf/quietlock/quietlock.py run --who <t> --what "x64 DLL fast, render events" -- python -I tools/x64-dll/build.py --src C:/c5-64bit-work/<t>/fork-re --unlocked --config fast --stubs C:/c5-64bit-work/keep/pins-5.5/deps-x64-release/stubs --out C:/c5-64bit-work/<t>/dll-on
```
`build-summary.json` says `"render_events": "on"` · compile 190 s, link 1.2 s, 214 s in all · `--config release` is
an LTO link (needs the link grant) · 4749 W66 2026-11-22 `[L]` · `server/evidence/0042/4749/w66/build66.sh` (the
server, readers and layout too).

Recording a library bundle again by its original recipe after a renderer change moved its replay (0978, 2026-11-30,
`[L]`): `bash server/evidence/0978/build_0978.sh all` (C5_VP_RELEASE=5.4.8 server + proxy against a 5.4.8 build_all,
shell, readers; 6 min, no LTO link), claim, then `C5_HARNESS_BIN=<a copy of the main checkout's
tools/harness/native/bin> INST=c5h-a TAG=r1 bash server/evidence/0978/rec0978.sh` (one cycle 5.5 min), `bash
server/evidence/0978/check_0978.sh <bundle>` (checker + sceneshot 0:0, about 2 min), `python -I
server/evidence/0978/notes_0978.py <bundle>`, then with no scene-library run in progress (quietlock check)
`python -I server/evidence/0978/swap_0978.py --new <bundle> [--dry|--undo]` (15 s) and `bash
server/evidence/0978/baselines_0978.sh <bundle id>` (scenerun passes, sync, check; 4 min). TRAP: under
`C5_VP_RELEASE=5.4.8` call `recorder_live.py` through a wrapper that reads `deps/vp-5.4.8/` locks (`rec0978.py`),
or the stamp names main's 5.5 pin.
`C5H-0742-OVERTAKE_0009` again on main's current code (5486, 2026-12-11, `[L]`): build once with
`bash server/evidence/5492/build5492.sh all` (5492's branch; main's server, proxy, shell and readers with `C5_VP_RELEASE=5.4.8`,
the 5.4.8 pin's source and build_all deps copied into `C:/c5-64bit-work/5492`, no LTO; 11 min, a plain GAP), then, from
the repository root, `bash server/evidence/5486/live5486.sh c5h-a claim|stamp|snap take|rec|snap restore|release`
(`rec` 5.5 min: the bundle into `W/bundles-ov`), `python -I server/evidence/5486/notes5486.py <bundle> <head> <server
sha> <dll sha> <date>`, `bash server/evidence/5486/oel5486.sh check <bundle>` (checker + sceneshot 0:0, 1 min) and
`... new` (offline-equals-live on it alone, 1 min); the master write (never while a RULE A reads the library):
`python -I server/evidence/5486/swap5486.py --new <bundle> [--dry|--undo]`, `bash server/evidence/5486/baselines5486.sh
<bundle id>` · offline-scene-harness.md 45.
The same again after a later units change (5505, 2026-12-12, after 5391, `[L]`), every script from this ticket's own
folder, so nothing reads another ticket's tree (5492's `C:/c5-64bit-work/5492` was gone): `bash
server/evidence/5505/build5505.sh all` (adds `native`, the worktree's harness build, and `tables`, runbook 1.14's two
gen_table runs, in front of 5492's phases; W = `C:/c5-64bit-work/5505`; 9 min, a plain GAP), then
`DESK5505_SINCE=<your SLOT START id> bash server/evidence/5505/live5505.sh c5h-a claim|stamp|snap take|rec|snap
restore|release` (`rec` runs `deskguard5505.sh` first: an MC or MC-B entry on 0136 after the START naming a HOLD, a STOP
or the address, or main's `desk_slots --launch` refusing, touches W/STOP and nothing launches), `notes5505.py`,
`oel5505.sh check|new|all`, `swap5505.py`, `baselines5505.sh` as 5486's · offline-scene-harness.md 45.
`C5H-0301-HUGE_0350` again by its own recipe on main's current code (5492, 2026-12-11, `[L]`), from the repository root:
`bash server/evidence/5492/build5492.sh all` (main's server, proxy, shell and readers with `C5_VP_RELEASE=5.4.8`: the
instances c5h-a/b/c are mods548; the 5.4.8 pin's source and build_all deps copied into `C:/c5-64bit-work/5492`, no LTO;
11 min, a plain GAP), `bash server/evidence/5492/live5492.sh c5h-a claim|stamp|snap take|rec|snap restore|release`
(`rec` 6.5 min: `rec5492.py` = `rec_4883.py --save huge` with the 5.4.8 locks stamped; the bundle into `W/bundles`),
`python -I server/evidence/5492/notes5492.py <bundle> <head> <server sha> <dll sha> <date>`, `bash
server/evidence/5492/oel5492.sh check <bundle>` (checker + sceneshot 0:0, 1 min) and `... new` (offline-equals-live on
it alone, 1 min); the master write (never while a RULE A reads the library): `python -I server/evidence/5492/swap5492.py
--new <bundle> [--dry|--undo]`, `bash server/evidence/5492/baselines5492.sh <bundle id>` · offline-scene-harness.md 46.

### 4.6 I want to read the decal tap, the model tap, or the trigger log
Live, from a running game (decal tap and cut tap, read only; start right after the launch): 
`python -I shell/evidence/0655/taps_live.py . <game pid> 400 C:/c5-64bit-work/<t>/<label>.dtap` prints the EXE's own
farm-field and farm-track records of the newest decal image and the field / margin / object cells of the newest cut grid ·
the game's pid from `python -I tools/harness/cli.py -i <inst> status --json` · 0655 (2026-11-21) · `[L]` ·
[farm-builder-guard.md](../02-exe-internals/farm-builder-guard.md) 13.6.
No standing tool reads the taps; they are bundle members (`decals/load<NNNN>.dtap`, `modeltap/frame<NNNNNN>.mtap`) read
by evidence scripts: `python -I render/evidence/0454/4930/dtap.py FILE.dtap`,
`python -I render/evidence/0166/4106/dtap_ties.py FILE.dtap X,Y` · `[C]` · [terrain-decals.md](../05-graphics-composition/terrain-decals.md) 9-10,
[city-renderer.md](../05-graphics-composition/city-renderer.md) 10-11.
Each tapped model instance's anchor and ground footprint (convex hull as drawn) in the decal tap's sample frame, resolved
against the model library: `sh render/evidence/0454/4936/build.sh <build dir>`, then
`<build dir>/tools/fp4936/fp4936.exe --game <install> --mod "<MODS>/(2) Vox Populi" --mod "<MODS>/(1) Community Patch" --mod "<MODS>/(3a) VP - EUI Compatibility Files" --db <a units db copy> --ox <cut ox> --oy <cut oy> --out fp.tsv <bundle copy>/modeltap/frame*.mtap`
(ox / oy: `forest.bin`'s cut origin, floats at byte 80; road strips crossing them: `count4936.py`) · under 1 min for 150
frames · 4936 (2026-12-01) · `[C]` · [extras.md](../05-graphics-composition/extras.md) X4b.1.
A top-down picture of the decals around one decal kind from a `.dtap` (draw order, tile seams in red; textures read from
the install's packs, pictures outside git; an approximation of the decal pass, not the server's bake):
`python -I server/evidence/0887/decal_stack.py FILE.dtap --game-dir "<install>/Assets" --game-dir "<install>/Resource" --mods "<My Games>/MODS" --match landmark_decal_afr --out C:/c5-64bit-work/<t>/stack`
· about 30 s on 0366's huge tap · 0887 (2026-11-29) · `[L]` · [terrain-decals.md](../05-graphics-composition/terrain-decals.md) 22.
An improvement appearing live on a product layout, Lua-set or built by a worker over turn ends, with stills and a reload
reference (0888's lay.py driver form): `bash server/evidence/0887/live_0887.sh mklayout|dry|check|prep|run|runw|end ...`
(header lists the environment) · about 17 min per `run`, about 20 min per `runw` on Tiny · 0887 (2026-11-29) · `[L]` ·
[terrain-decals.md](../05-graphics-composition/terrain-decals.md) 22.
Fight switches as the product runs them (5185, 2026-12-04, `[C]`): add `--product` to any trigger_scene run that is compared
with stock or with the server (every parity calibration; for rs5184.sh `TSX=--product`); it sets every switch the server sets
from `srvunits::UnitsOptions`' defaults, an explicit switch still wins. `trigger_scene --print-switches [--product ...]` prints
`switch NAME 0|1` and exits. The check: `python -I server/tests/effects/test_product_switches.py [--exe <ts>/bin/trigger_scene.exe]`
(seconds; pytest form with `C5_TRIGGER_SCENE_EXE`); it fails when a server fight default and `--product` part. TRAP:
trigger_scene's default arm is the library's (CombatParams), not the product's · [unit-combat-server.md](../05-graphics-composition/unit-combat-server.md) 18.91.

The trigger log is offline only (written by `trigger_scene.exe`; no live server key writes it):
```
python -I perf/quietlock/quietlock.py run --who <t> --what "trigger scene build" -- python -I server/tests/effects/build_trigger_scene.py --out C:/c5-64bit-work/<t>/ts
python -I perf/quietlock/quietlock.py run --who <t> --what "trigger scenes" -- python -I server/tests/effects/run_trigger_scenes.py --exe C:/c5-64bit-work/<t>/ts/bin/trigger_scene.exe --game <render_game_dir> --db <db copy> --work C:/c5-64bit-work/<t>/ts-run [--effects] [--geometry]
```
`WORK/<case>/triggers.log`, `RESULT PASS|FAIL n/m` (19 cases) · 0042 (2026-11-21) · `[L]` help ·
[unit-combat-server.md](../05-graphics-composition/unit-combat-server.md) 7.5-7.6.
A strike whose clip has no hit trigger (VP's Scout 1140, the Mobile SAM 1160 on a city), the regression runner on the same
`trigger_scene.exe`, with a base built without 5121 (main before it, or the switch flipped off by hand):
`python -I perf/quietlock/quietlock.py run --who <t> --what "hitless scenes" -- python -I -X utf8 server/tests/effects/run_hitless_scenes.py --exe <ts>/bin/trigger_scene.exe [--exe-base <base ts>/bin/trigger_scene.exe] --game <render_game_dir> --db <db copy> --work <dir> [--seeds 1,...,6] [--cases scout,sam] [--base-only] [--key0]`
`--key0` (ticket 5159, 2026-12-03): adds an arm with `--no-hitless-city-strike` (`[Extras] FixHitlessCityStrike = 0`): the sam case must hold to 12.000 s with no 1160 landed, the scout case must land; the server's test key is `render_units_hitless_city_strike=0|1` in server.cfg (wins over the options file) · `[C]` 5159.
· 24 runs about 1 min · `RESULT PASS 24/24` · 5121 (2026-12-02) · `[L]`. Every attack code of an install copy whose clip
lists no Action and no Transfer under that code: `FPKSCAN=<render build>/tools/fpkscan/fpkscan.exe bash
server/evidence/5121/extract_art.sh <install copy> <scratch>` (about 4 min), then `python -I -X utf8
server/evidence/5121/hitless_census.py <scratch> [--db <db copy>]` (seconds; game files stay in scratch, D83) · 5121 ·
`[L]` · [unit-combat-server.md](../05-graphics-composition/unit-combat-server.md) 18.79.
Zero-length run charges (1120, t0 = t1) on one `trigger_scene.exe` (5157, 2026-12-03), from the repository root through
`quietlock.py run`: `[DBF=<db copy>] [TURNS="0 1 2 3"] [SEEDS="1 2"] bash server/evidence/0042/5157/ties5157.sh
<ts>/bin/trigger_scene.exe <out dir>` (six foot pairs, `--dump-core`; about 2.5 min for 48 runs) · last line `RESULT runs=N
zero1120 att=a def=d; 1140 right after a zero 1120 att=.. def=..; shortest real 1120 ..; at limit ..` (main 819401ff6: 42
and 30; with `charge_tie_in_reach` 0 and 0) · per figure request sequence, a zero-length 1120 marked (0): `python -I
server/evidence/0042/5157/ties5157.py <out dir> --seq` (seconds) · 5121's Scout fight over turns 0-3 x seeds 1-6 the same
way: `bash server/evidence/0042/5157/scout5157.sh <ts>/bin/trigger_scene.exe <out dir>` (about 1 min; 12 s holds take
longer) · `[L]` · [unit-combat-server.md](../05-graphics-composition/unit-combat-server.md) 18.85.
One long frame at every frame F of a fight, the count held to the 12 s limit (5122, 2026-12-03): from the repository root
`EXE=<ts>/bin/trigger_scene.exe OUT=<dir> DB=<db copy> [CASE=knb|s15] [SEED=1 FROM=60 STEP=1 TO=110 LEN=0.7 EXTRA=...]
bash server/evidence/5122/sweep5122.sh` (through `quietlock.py run`) · knb = 5088's kn_kill_b on the live facings, s15 =
4743's Pathfinder (FROM=20) · one line per F, last line `RESULT <case> seed S len L: N of M at the 12 s limit` · about 3-4 min
for 51 runs · main's rider path 24 of 51, main 1 of 51, with 5122's fix 0 of 51 · `[L]`. Which figure such a fight leaves
stuck, and the request that took its state's exit away: `git apply server/evidence/5122/trace-controller.patch` in your
worktree (`render/src/unitanim/controller.cpp`; a diagnostic build only: `git restore` the file before any commit or
product build), build render lib (`--target c5render`) + trigger_scene into their own folders, run the case with `C5R_TRACE_5122=<player>:<unit id>` and its stdout kept, then `python -I -X utf8
server/evidence/5122/stuck5122.py <run dir> [...]` (seconds) · 5122 · `[L]` ·
[unit-combat-server.md](../05-graphics-composition/unit-combat-server.md) 18.81.
A fight cut at a chosen limit (5136, 2026-12-03): `trigger_scene.exe ... --limit SECONDS` (CombatParams::limit; not given,
12 s). The figures a limit leaves on a run or walk request over a limit sweep of 5127's Warrior-on-Brute fight, from the
repository root through `quietlock.py run`: `EXE=<ts>/bin/trigger_scene.exe OUT=<dir> DB=<db copy> [SEEDS="1 2 3"]
[TURNS="0 1 2 3"] [FROM=2.6 TO=4.3] bash server/evidence/0042/5136/lim5136.sh <tag>` · one line per limit and run (5127's
ts5127.sh line), last line `RESULT <tag>: N runs, K at the limit, M figures left moving` · 104 runs (the default: seed 1,
facings 0-3, 2.6-4.3 s every 2/30 s) about 5-6 min · with `limit_cut_walker_refaces` off (main's rule) 456 figures in 46
runs, on 0 · 5136 · `[L]` ·
[unit-combat-server.md](../05-graphics-composition/unit-combat-server.md) 18.82.
A main reference `trigger_scene.exe` for a byte identity, without a second worktree (0798, 2026-11-27): archive only the
folders the builder compiles from main and link against your own branch's `c5render` (valid when the branch changes no
compiled render source; say so). A whole-tree `git archive` stalled 18 min in `shell/evidence` on a loaded F:, and a
partial one without `proxy/` fails `render/build.py`'s EXE address header (an empty pattern catalogue):
```
git archive -o F:/c5-64bit-work/<t>/ref.tar <main sha> server/src server/tests/effects render/include shell/common shell/frame options/include models/include perf/quietlock tools/x64-dll tools/release deps
tar -xf F:/c5-64bit-work/<t>/ref.tar -C F:/c5-64bit-work/<t>/ref      (an empty folder made first)
python -I perf/quietlock/quietlock.py run --who <t> --what "ref trigger_scene" -- python -I F:/c5-64bit-work/<t>/ref/server/tests/effects/build_trigger_scene.py --out F:/c5-64bit-work/<t>/ref-ts --c5render <your ts>/c5render
```
about 2 min · 0798 (2026-11-27) · `[L]` · [quick-combat-extra.md](../05-graphics-composition/quick-combat-extra.md) 13.4.
The trigger emitter's failing-first on a stub commit (5378, 2026-12-08, `[L]`, about 40 s): `git archive --format=tar -o
<F>/stub.tar <stub> server/src server/tests/effects render/include render/src shell/common tools/x64-dll tools/release`,
`tar --force-local -xf` into an empty folder, then from inside it `python -I <worktree>/perf/quietlock/quietlock.py run --who
<t> --what <t> -- python -I server/tests/effects/run_trigger_emitter_test.py --out <dir>` (rc 1 expected). TRAP: the
archive's own `perf/quietlock/quietlock.py` exits at once with `FileNotFoundError ... tools\exebuild\builds.py` (it reads
`tools/exebuild/`): run the worktree's quietlock, as above. TRAP: a `test_trigger_emitter.cpp` case on a Movement clip
(1400, 1440, ...; sent in a fight by `movementInFight`) must call `trigchecks::checkStream(recs, true)`: without
`movementSent` every such start is a fault. Scripts: `C:/c5-64bit-work/0042/w297/gap5378b.sh` (scratch, W297).
The sound records of a fight at the quick rate (Quick Combat Animations, 0798): `server/evidence/0798/sounds_0798.py`
(ten pairs x arms off / V2 / V2raw, burst, doubled, cut, the bed's end per run; `sounds_0798: N runs, PASS`) and
`server/evidence/0798/allb0798.sh` (phases t, m, q, 2, x, s, u) · about 11 min for 90 runs · `[L]`.
`run_trigger_scenes.py` also takes `--no-turn-first` (4735), `--no-reform-first` (4745; `run_charge_scenes.py` too), `--charge-any` / `--no-charge-any` (4743 / 4737),
`--no-tier-gate`. The turn before a ranged, siege or naval fight (4735) on the same `trigger_scene.exe`:
```
python -I perf/quietlock/quietlock.py run --who <t> --what "turn scenes" -- python -I server/tests/effects/run_turn_scenes.py --exe C:/c5-64bit-work/<t>/ts/bin/trigger_scene.exe --game <render_game_dir> --db <db copy> --work C:/c5-64bit-work/<t>/turnw [--before-only] [--csv OUT.csv]
```
`RESULT PASS 9/9` with the core's rule; `--before-only` (the rule before 4735) `FAIL 1/9` by design (since 4745 both arms
run with `--no-reform-first`: the reform replaces the turn of a reforming unit) · about 20-40 s ·
4735 (W45, W47, 2026-11-21) · `[L]` · [unit-combat-server.md](../05-graphics-composition/unit-combat-server.md) 10.11.
The reform before a fight (4745 + 4747, `CombatParams::reform_first`) on the same `trigger_scene.exe`: regression cases
R1-R4 (R4 needs a `trigger_scene.exe` built without 4745 as `--exe-base`), and the fight lengths per kind on / off:
```
python -I perf/quietlock/quietlock.py run --who <t> --what "reform scenes" -- python -I server/tests/effects/run_reform_scenes.py --exe C:/c5-64bit-work/<t>/ts/bin/trigger_scene.exe [--exe-base <base trigger_scene.exe>] --game <render_game_dir> --db <db copy> --work C:/c5-64bit-work/<t>/reformw [--before-only --cases r1,r2a] [--csv OUT.csv]
python -I perf/quietlock/quietlock.py run --who <t> --what "reform lengths" -- python -I server/tests/effects/run_reform_scenes.py --lengths --exe C:/c5-64bit-work/<t>/ts/bin/trigger_scene.exe --game <render_game_dir> --db <db copy> --work C:/c5-64bit-work/<t>/lenw [--seeds 1,2,3] [--turns 0,1,2,3] --csv OUT.csv
```
`RESULT PASS 8/8` with `--exe-base` (4/4 without); `--before-only --cases r1,r2a` `FAIL 0/2` by design · about 20 s; the
lengths 168 runs in about 4 min · `trigger_scene.exe --dump-core` writes the core's `steps.csv`, `moves.csv`, `hits.csv`
into `--out` · 4745 (W53, 2026-11-22) · `[C]` · [unit-combat-server.md](../05-graphics-composition/unit-combat-server.md) 18.17.
Route S's melee fight by phase offline (approach end, each side's first landing, last landing, end; 13 cases x seeds) and the fight length per arm (main, `--charge-any`, `--no-turn-first`), then a live series' melee fights grouped by stock's fight type (W44's 082e arms):
```
python -I perf/quietlock/quietlock.py run --who <t> --what "melee phases" -- python -I server/evidence/0042/4745/melee_phases51.py <rb>/tests/unitanim/c5r_unitanim_combat_scene.exe <render_game_dir> <db copy> C:/c5-64bit-work/<t>/ph C:/c5-64bit-work/<t>/ph.csv 1,2,3,4,5,6 live
python -I perf/quietlock/quietlock.py run --who <t> --what "melee arms" -- python -I server/evidence/0042/4745/ts_melee51.py C:/c5-64bit-work/<t>/ts/bin/trigger_scene.exe <render_game_dir> <db copy> C:/c5-64bit-work/<t>/tsm C:/c5-64bit-work/<t>/tsm.csv
python -I server/evidence/0042/4745/types51.py
```
`--live` makes `combat_scene` agree with `trigger_scene` to the hundredth (without it the core runs on fixed clip times, 1-2 s longer) · about 1 min and 4 min · 4745 (W51, 2026-11-22) · `[C]` · [unit-combat-server.md](../05-graphics-composition/unit-combat-server.md) 18.15.
Stock's combat simulations per fight, live (phase, fight type, each figure's state and position; build 4390913 only,
`ReadProcessMemory` only), on a claimed instance in game with Quick Combat off (section 3.5; Quick Combat by
`cost_4778.py`'s chunk): install the listener, start the sampler in the background (run_in_background, bounded by
`--seconds`), play turns, stop the game (3.7), then analyse:
```
python -I tools/harness/lua.py --instance <inst> --state InGame -f server/evidence/0042/4745/listen52.lua
python -I -X utf8 server/evidence/0042/4745/simphase52.py --pid <pid from cli.py status> --out C:/c5-64bit-work/<t>/sim.jsonl --seconds 1800
bash server/evidence/0042/4745/turns52.sh <inst> 10 C:/c5-64bit-work/<t>/lua
python -I tools/harness/lua.py --instance <inst> --state InGame --json -f server/evidence/0042/4745/units52.lua > C:/c5-64bit-work/<t>/units.json
python -I -X utf8 server/evidence/0042/4745/phases52.py --sim C:/c5-64bit-work/<t>/sim.jsonl --lua C:/c5-64bit-work/<t>/lua --units C:/c5-64bit-work/<t>/units.json --csv C:/c5-64bit-work/<t>/phases.csv
```
`--probe` prints the vector once (empty `begin == end` before any fight). After the load the Huge save waits at its load
screen: `frontend.py dismiss` (3.5), or `ingame` stays exit 1. Stop the sampler before its bound with TaskStop once the
game is stopped (a single process, no children) · Huge t350: 10 AI turns 17 min, 174 shown fights, 5.6 MB · 4745 (W52,
2026-11-22) · `[L]` · [unit-combat-server.md](../05-graphics-composition/unit-combat-server.md) 18.15.1.
The charge fight held to the limit (4743, S15's Pathfinder on a barbarian Warrior, one long frame) on the same
`trigger_scene.exe`, and the probe of what a figure's machine does with a 1140 request (`unitanim play` on hand-made
timelines; the start scene from `c5r_unitanim_combat_scene --live --positions --out DIR`, its `DIR/start.c5units`):
```
python -I perf/quietlock/quietlock.py run --who <t> --what "charge scenes" -- python -I server/tests/effects/run_charge_scenes.py --exe C:/c5-64bit-work/<t>/ts/bin/trigger_scene.exe --game <render_game_dir> --db <db copy> --work C:/c5-64bit-work/<t>/charge [--no-charge-any] [--csv OUT.csv]
python -I server/evidence/0042/4743/machine_1140.py --unitanim <render build>/tools/unitanim/unitanim.exe --start DIR/start.c5units --attacker 2:1041 --game <render_game_dir> --db <db copy> --work C:/c5-64bit-work/<t>/m1140
```
33 cases (S15's Pathfinder steady + 14 long frames, two rush pairs steady + 8 long frames each) in about 50 s;
`RESULT PASS|FAIL n/m`; the probe about 5 s, one line per case A-D · at the default since 4743 (charge_any off): PASS
33/33; with `--charge-any` (4737's rule) the Pathfinder's long-frame cases FAIL without 4743's fix (0042 W46,
2026-11-21 23:13-23:19), PASS 33/33 with it (`charge_wait`, branch `w48-4743`, W48 2026-11-22 08:52) ·
`[L]` · [unit-combat-server.md](../05-graphics-composition/unit-combat-server.md) 18.13.
Since 4744 the bar has 39 cases: also `hm-kill-s1..s6`, a horseman's kill of a barbarian Warrior created at 50 damage
(5 of 10 figures drawn), steady, seeds 1-6. Default (a fight's standing figures are the drawn ones): PASS 39/39, the kills
8.03-8.40 s; `--all-held` (every held figure stands, the rule before 4744, also a flag of `trigger_scene.exe` and of
`c5r_unitanim_combat_scene`): FAIL 33/39, the six kills at 12.000 s (0042 W49, 2026-11-22 09:03) · `[L]` ·
[unit-combat-server.md](../05-graphics-composition/unit-combat-server.md) 18.16. The cavalry cases of 18.16 one by one
(trigger_scene, seeds 1-6; or `combat_scene --live --positions` with each case's summary and death times):
```
C5R_GAME_DIR=<render_game_dir> CASES="hm kn" bash server/evidence/0042/4744/cases_4744.sh <trigger_scene.exe> <out dir> [--all-held]
C5R_GAME_DIR=<render_game_dir> CASES="hm kn h1 m1" SEEDS="1 2" bash server/evidence/0042/4744/cs_4744.sh <render build> <out dir> [--all-held]
```
Every one-shot sound of a 4779 case with its time from Run and its 3D position, either arm (5057 W80, 2026-11-23, `[L]`):
`python -I -X utf8 server/evidence/0042/5057/sndline_5057.py <mss_log.named.tsv> <out>/verdict-4779.json <pics>/probe.json
kn_kill,kn_kill_b [--stems ...] [--json OUT]`. Route S's controller timeline of one fight:
`python -I -X utf8 server/evidence/0042/5057/figline_5057.py <server.c5anim> <attacker id> <defender id>`.
Figure offsets of route S against stock, offline (4779 W90, 2026-11-23, `[L]`): build the scene tool (about 1 min) `python -I
perf/quietlock/quietlock.py run --who <t> --what combat_scene -- python render/build.py --config Release --target
c5r_unitanim_combat_scene --build-dir <rb>`; then `server/evidence/0042/4779/w90/route_offset_w90.py extract --anim
S1=<big>/anim-S1-r1/server.c5anim [...] --out <work>/fights.json`, `route_offset_w90.py run --fights <work>/fights.json --with-0557
--exe <rb>/tests/unitanim/c5r_unitanim_combat_scene.exe --game <render_game_dir> --db <db copy> --work <work>/runs` (102 runs about
1 min, through quietlock), `route_offset_w90.py measure --work <work>/runs --db <db copy> --csv ... --json <work>/route-summary.json`;
stock: `stock_offset_w90.py --sim F:/c5-64bit-work/0042/evidence-4745/w52-run/sim52.jsonl.gz --phases
server/evidence/0042/4745/w52-run/phases52.csv --json <work>/stock-summary.json`; table: `table_w90.py <route> <stock> [--px 8.5]`.
Trap: c5r_unitanim_combat_scene exits 5 (cannot write summary.txt) when `--out` does not exist. The W52 sampler is the only stock
figure-position source (dumps, timelines and 0557 carry none).

The ProjectileEnd children's scale on the install's art, with a main reference build (5095, 2026-12-01): `python -I perf/quietlock/quietlock.py run --who <t> --what "child scale" -- python -I -X utf8 server/tests/effects/run_child_scale_scenes.py --exe <branch ts>/bin/trigger_scene.exe --exe-base <main ts>/bin/trigger_scene.exe --game "<render_game_dir>" --db <units.db copy> --work <dir> [--off] [--cases b1,...] [--expect-fail]` · about 90 s for 9 cases with a base · prints the landing one-shots per case (`pin NAME scale=S n=N`), `moved NAME n=N` with a base, `RESULT PASS|FAIL n/m` · whether two trigger-log folders differ only by landing one-shots 1 -> 0.14: `python -I server/evidence/5095/diff_landing.py <dir A> <dir B>` (seconds) · TRAP: the game path has spaces; a runner command kept in a shell string variable splits it (`unrecognized arguments: Meier's Civilization V`): use a bash array · 5095 (2026-12-01) · `[L]` · effects-server.md 4.

A landing's ProjectileEnd child at the identity rotation, one entry per landing, with a base reference build (5106, 2026-12-02): `python -I perf/quietlock/quietlock.py run --who <t> --what "end one" -- python -I -X utf8 server/tests/effects/run_end_one_scenes.py --exe <branch ts>/bin/trigger_scene.exe --exe-base <base ts>/bin/trigger_scene.exe --game "<render_game_dir>" --db <units.db copy> --work <dir> [--off] [--cases b1,...] [--expect-fail]` · about 50 s for 9 cases with a base · prints the landing one-shots per case (`pin NAME scale=S identity|frame n=N`), `moved N dropped D` with a base, `RESULT PASS|FAIL n/m` · how many ProjectileEnd entries each VisEffect of an install has: `fpkscan extract <install>/Resource/Common/EffectData.fpk <scratch> civ5artdefines_viseffects.xml` then `python -I -X utf8 server/evidence/5106/census_end.py <scratch> <install>` (seconds) · a base build from a commit without a worktree: `git archive --format=tar -o <scratch>/base.tar <commit>`, `tar --force-local -xf` into a folder, `build_trigger_scene.py` run from inside it · 5106 (2026-12-02) · `[L]` · effects-server.md 4.1.

Every `.dge` node value and the hint 7 census of an install copy (5101, 2026-12-01, `[L]`): `FPKSCAN=<render build>/tools/fpkscan/fpkscan.exe sh server/evidence/5101/dge_census.sh <install> <scratch out> [<MODS folder>]` (about 4 min; game files in scratch only, D83). A live negative arm with an older layout: `INSTANCE=<inst> sh server/evidence/5101/live/live5101.sh TAG <layout>`; a 'not refused' live row needs such a pre-fix arm. TRAP (5101): a script's bare `server/build_server.py --out` fails at once on the default `--src` against deps/dll.lock: link server.exe through the live layout build (`--src` the D293 fork tree `--unlocked --offline`). TRAP (5101): `test_liveterrain_build.py` takes `--hook-run <c5render dir>`, not `--c5render`.

Route S's fight on both clocks, each event stamped by its OWN frame (fight clock = sum of dt, figure clock = sum of
min(dt, 0.2)), with the frames over 0.2 s that made the figures drop time (5085 W219, 2026-12-01, `[C]`):
`python -I -X utf8 server/evidence/5085/clock5085.py <server.c5anim> <attacker id> <defender id> [--max-dt 0.2]`;
figline_5057's times against own-frame stamps: `python -I -X utf8 server/evidence/5085/refig5085.py <server.c5anim> <a> <d>`.
Trap: `figline_5057.py` stamps an ev record with the frame line BEFORE it, but the timeline writes a frame's events
before their own frame line: its times are short by a long frame's dt where a hitch carries an event.

*5060 (W215, 2026-12-01, `[C]`/`[L]`, unit-combat-server.md 18.66):* the gun-strike runner pin, the offset rerun and the live gun-attacker pair:
`python -I perf/quietlock/quietlock.py run --who <t> --what "gun strike scenes" -- python -I server/tests/effects/run_gun_strike_scenes.py --exe <trigger_scene.exe> --game <render_game_dir> --db <db copy> --work C:/c5-64bit-work/<t>/gun [--before-only | --after-only] [--csv OUT.csv]`
(5060 W215, 2026-12-01: PASS 16/16 on main; the knob-off arms fail by design). The offset rerun:
`EXE=<rb>/tests/unitanim/c5r_unitanim_combat_scene.exe OUT=<work> sh server/evidence/5060/run_off5060.sh` (612 runs, about
9 min). The live gun-attacker pair with stock's sampler (5060 W215, 2026-12-01, `[L]`): `sh server/evidence/5060/build5060l.sh`
(6 min), copy 4797's `mss_log.dll` into `C:/c5-64bit-work/0042/w215/live/msslog/` (the script refuses without it), claim, then
`INSTANCE=<inst> sh server/evidence/5060/live5060.sh <TAG> "u p"` (15 min both arms); per-figure stock moves:
`python -I -X utf8 server/evidence/5060/figmove5060.py --sim <raw>/sim-S5060u-<tag>.jsonl --cases g_rifle,g_inf,g_tank,g_mech,g_inf_t,hm_warrior`;
route S's actions per unit: `python -I -X utf8 server/evidence/5060/actions5060.py <BIG>/anim-S5060p-<tag>/server.c5anim 0:<id>=<name> ...`.

### 4.7 I want a RenderDoc capture of the EXE's own drawing, and its export
```
python -I tools/harness/cli.py -i <inst> launch --preload %USERPROFILE%/tools/renderdoc-1.47/x86/renderdoc.dll --capture-dir C:/c5-64bit-work/<t>/captures
python -I tools/harness/cli.py -i <inst> capture [--frames 8]
python -I tools/harness/cli.py rdc-export <capture>.rdc C:/c5-64bit-work/<t>/exports/<name> --xml-dir C:/c5-64bit-work/<t>/xml --select terrain|water|all
```
The capture folder on C: or F:, never D: (the harness refuses it); only the allowlisted renderdoc.dll; a small save
(address space); never qrenderdoc on the desktop · 91-148 MB per capture; `rdc-export --select all` 54-180 s ·
0585 export (2026-11-20) `[I]` · `[C]` · [renderdoc-capture.md](../05-graphics-composition/renderdoc-capture.md),
[tools/harness/README.md](../../tools/harness/README.md) "Preload and RenderDoc captures".
Rebuild a lost export without the `.rdc` (5389, 2026-12-08 `[L]`): the exporter reads only the zip.xml conversion
(`<stem>.xml` and the zip `<stem>` beside it); copy both to C:, make an empty stand-in `<stem>.rdc`, then
`rdc-export C:/c5-64bit-work/<t>/captures/<stem>.rdc <new folder on C:> --xml-dir <the copy> --select all`: 3907's
c_ancient came back with the same 916 draws and 326,479,314 bytes in 91 s. Never export straight to F: (6-25 draws a
minute there, about 100 min); copy the finished folder. Check a reference set with
`python -I render/tests/forest/check_refset.py <root>` · [trees.md](../05-graphics-composition/trees.md) 11.6.

### 4.7a I want to read an EXE shader's code (a captured DXBC), or a scene bundle's ice fields, without a game
```
python -I server/evidence/5153/disasm_dxbc.py <export>/shaders/<id>_<sha8>.dxbc C:/c5-64bit-work/<t>/<name>.txt
python -I server/evidence/5153/icefields.py <bundle>/ice/gen0000000001.ice [...]
```
The first disassembles with the system's `d3dcompiler_47.dll` (`D3DDisassemble` through ctypes; no SDK, under a second);
the text is decompiler-like EXE material: keep it outside git and describe behaviour only (D83). Captured blobs: an
`rdc-export` folder's `shaders/` (4301's ice set: `F:/c5-64bit-work/0169/4301/ref/stock_load1/shaders/`). The second prints
the ice object's fields an ice member carries (IceFrame rows 4-27: water height, box, light directions, repeats, subsurface
and underwater colours; `polar-ice.md` 7), to compare two bundles or builds · 5153 (2026-12-02) · `[L]`.

Every EXE blob's declarations at once (constant-buffer slots and sizes, the registers read, textures, samplers), to check
which slots a server pass must bind (K60, ticket 5235, 2026-12-05, `[L]`):
```
python -I perf/quietlock/quietlock.py run --light --who <t> --what "shaderdump (read-only)" -- <render build>/tools/shaderdump/shaderdump.exe F:/c5-instances/c5h-55-a/install/CivilizationV_DX11.exe --out C:/c5-64bit-work/<t>/sd
```
Seconds; `<out>/shader_index.csv` has one row per blob (`va`, `model`, `cbuffers` like `cb0[1] cb2[96]dyn`, `cb_used`,
`resources`, `samplers`), plus `reflect/`, `asm/`, `blobs/` (game data: scratch only, never committed, D83). Any
`<render build>/tools/shaderdump` works (1.6); the VAs of a pass are in its source (`render/include/c5r/bake/post.h`,
`blend.h`, `decal/decal.h`, `render/src/terrainsets/sets.cpp`). Reads the EXE only; an instance's copy of build 26577625 is enough.

### 4.8 I want a full memory dump of a live game (it keeps running)
`python -I tools/harness/cli.py -i <inst> dump --out F:/c5-64bit-work/<t>/dumps [--child server.exe]`, or any process:
`python tools/harness/dump.py PID OUT_DIR` (no `--help`) · a 3.6 GB EXE dump about 60 s · 3603 (2026-11-14) · `[C]` ·
[run-and-drive-the-game.md](run-and-drive-the-game.md) 14.
Read a dump offline (0678, 2026-11-22, `[L]`): `cdb.exe -z <dump> -y <pdb folder> -cf <commands file>` with `lmvm`,
`ub <addr>`, `!dh -i <module>`, `q` in the commands file. To name an offset inside a DLL that was already unloaded in the
dump: `cdb -z <that DLL> -y <its folder>`, then `.reload /f` and `ln <module>+<offset>` · known-crash-causes.md K24.
The EXE's registers AT A CRASH, from a dump: with the patch ON the EXE usually ends before any dump (the proxy's filter
chains on, no WER hold: `wer_dump.state no_wer`); with the patch OFF (`vpproxy.ini mode=off`, VP's own DLL) VP's "Game
Crash" box holds the EXE, and `python -I tools/harness/cli.py -i <inst> dismiss --button OK --fatal --requested-by <you>`
takes the full dump first (`<inst>/run/crash/<stamp>_pid<pid>/full.dmp`, reason `fatal_box`). In that dump `.ecxr`
gives the box's thread, not the fault: search the main thread's stack for the faulting EIP (`!teb` for the range, then
`s -d <stack low> L?0x40000 <EIP>`), take the hit followed by `00000023` (SegCs) and an EFlags value, and `.cxr <hit -
0xB8>`; then `r`, `kb`, `da @esi`, `.writemem <file> @esi L?0x30000` · cdb about 20 s a call · TRAP: a hand edit of
`mode=off` is refused once by the patch's off-mode config.ini check (popup, config.ini put back; launch again) · 5464
(2026-12-10) `[L]` · known-crash-causes.md K72.3.

### 4.9 I want to replay bundles that live on F: only in quiet F: windows (a rule A slot)
```
f=C:/c5-64bit-work/<t>/diskwatch_$(date +%H%M%S).jsonl
python -I -X utf8 tools/diskwatch/diskwatch.py run --drive F: --out "$f" --interval 5 --minutes 1
python -I -c "import json,sys; v=[json.loads(l).get('rlat_ms') for l in open(sys.argv[1])]; v=[x for x in v if x is not None]; print(max(v) if v else -1)" "$f"
# only when that max is under 50 ms:
C:/c5-64bit-work/<t>/ss/bin/sceneshot.exe --bundle F:/<bundle> --out C:/c5-64bit-work/<t>/replay/<id> --dumped --compare --tolerance 1:1 --asset-root C:/c5-64bit-work/scene-asset-root/mods548-vt
```
Loop it per bundle (retry the window each minute, a STOP file, no start after the slot's deadline); count
`grep -c "colour EQUAL.*depth EQUAL"` against `grep -c "COMPARE frame"` in the log. A build-26577625 bundle is refused
with exit 9 (`Install`: the only install outside the pool is 4390913); `--allow-other-exe` draws it as DIAGNOSTIC,
never P1. A bundle with two water copies (a `Waves_Reload` inside the span) answers exit 8 "water clock ... refused"
or exit 10 (9.4's gap) · 1-2 min a bundle + the 1-min window · output on C: · 0615 W9 R1/R2, 2026-11-21 · `[L]` ·
[live-terrain.md](../05-graphics-composition/live-terrain.md) 11.4 "R1", "R2".


### 4.10 I want to know whether a picture is a presented frame (PrintWindow against the composite's dump)
`Session.shot` (PrintWindow) can catch the back buffer part-way through a frame: the EXE's models are then missing
while the server's layers are there. Judge models from the composite's dump (`tools/hi/capture.py`), not from
PrintWindow. Check shots against the composite's per-second counters:
`python -I server/evidence/0662/shotcheck.py <out dir> <dir with the on/off/reload shell_composite logs>` (seconds).
A live series of PrintWindow shots and back-buffer dumps at the seam views and after camera jumps:
`bash server/evidence/0662/live_0662.sh tree|check|prep|arm <inst> beta|exe|end` (about 8 min per arm; output
`C:/c5-64bit-work/0662/out1`) · 0662 (2026-11-22) · `[L]` ·
[city-renderer.md](../05-graphics-composition/city-renderer.md) 18, 18.1.
On the product path PrintWindow gave all-black strategic-view pictures (5 of 9 in the shipped arm), and `cli.py shot` does not
retake a black one: take the composite's back-buffer dump instead (touch `shell_composite.shot` beside the composite; the BMP lands
in Logs) · 0866, 2026-11-28 · `[L]`.
Every presented frame's interface rectangles (not a picture: mean colour, luma spread, FNV-1a hash, frame index and QPC per
Present) to pair PrintWindow captures with the presents they fell between: write `shell_composite.uiprobe` beside the
composite with `[uiprobe]` `frames=N` `rects=x,y,w,h;...` (negative x/y from the right/bottom, -1 w/h to the edge)
`step=S`; lines `uiprobe f=... qpc=... r<i>=R,G,B/sd10/hash` in the composite log, then `uiprobe: done`. Series driver and
analysis: `python -I -X utf8 server/evidence/5224/pair5224.py <inst> series --cpdir <composite folder> --clog <its log>
--out <dir> --cases cy_knight,...`, `python -I -X utf8 server/evidence/5224/ana5224.py --clog <log copy> --cases <dir>`.
Stand-in test: `PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 C5_SHELL_BUILD=<build> python -m pytest shell/tests/test_uiprobe.py`
(2 cases, about 15 s; without the variable this machine's user-site `dash` plugin breaks pytest's start) · 5224
(2026-12-04) · stand-in `[L]` ·
Live (2026-12-05, c5h-55-c, `[L]`): the session is `server/evidence/5224/live5224.sh` run as `REPO5224=<worktree>
INST=<instance> PROBE_DLL=<probe shell_composite.dll> bash live5224.sh <phase>` (its work folder `W` is
C:/c5-64bit-work/5224; the fights: `series5224.sh`; coverage and hash checks: `gaps5224.py`, `noexact5224.py`), phases in order
`claim`, `backup`, `snap take`, `savelist before`, `install 0.1b7r`, `swap`, `putsave kit`, `launch kit cp,vp,eui`
(about 2.5 min to in game), `fightsetup`, `series <cases> --frames 300` (about 2 min a fight: the PNG writes; 20 fights
41 min), then `exit`, `unswap`, `remove 0.1b7r` (the tag is required: a bare `remove` reads the absent GO-LIVE file and
fails with CreateProcess 87, harmless), `gfxback`, `rmsave kit`, `snap check`, `mgdiff end`, `verify`, `release`.
At the 30 fps cap 300 frames cover the 1.5 s lead and the 5 s window; a new trigger restarts the probe, so overlap
between fights is harmless. Analysis: `ana5224.py` as above (its verdict is on the lost interface, `ui_lost`) ·
[terrain-surface-verification.md](../05-graphics-composition/terrain-surface-verification.md) 13.1.

A notification jump by Lua (pans like `UI.LookAt`): `local id = Players[Game.GetActivePlayer()]:AddNotification(
NotificationTypes.NOTIFICATION_GENERIC,'t','t',x,y) UI.ActivateNotification(id)` · 0659 (2026-11-22, c5h-a) `[L]`.

### 4.11 I want a per-frame record around a camera jump (which frame a picture is)

NOT VERIFIED as a whole (proposed by impl-0663 under rule 32, taken by the MC at merge 2026-11-22; ticket 0665's live
step is its first use) `[I]`: set `lockstep_csv=1` in the instance's `shell_composite.ini` (writes
`shell_composite.lockstep.csv`, re-read each second); request back-buffer dumps in a loop by writing
`shell_composite.shot`; each dump's frame index is in the composite log line "shot: wrote ... frame N". Offline reader:
`python -I server/evidence/0663/offline_0663.py colour|dumps|lines` · 0663 (2026-11-22) ·
[fog-after-camera-jump.md](../05-graphics-composition/fog-after-camera-jump.md).
TRAP `[L, 2026-11-22, 0674's live check]`: `shell_composite.lockstep.csv` keeps appending across launches of the same
instance with no new header row, and the frame index starts again at each launch: cut the file per launch (by the
launch times, or move it away between launches) before reading it. TRAP: `tools/harness/cli.py wheel` did nothing in either
direction on a parked window (-4680, 0); `tools/hi/actions.py` `wheel` zooms (z 424 -> 572 per tick)
`[L; cause not checked]` · 0674 (2026-11-22) · [pan-coherence.md](../05-graphics-composition/pan-coherence.md) 3.2.
Per-frame placement of PrintWindow pictures without a composite change (0668, 2026-11-23, `[L]`, an arm about 8-15 min on Tiny):
build with `bash server/evidence/0668/build_0668.sh` (about 4 min), then `bash server/evidence/0668/live_0668.sh tree|check|prep|arm
<inst> beta|betapw|pair|stock|end <inst>`; each capture is stamped with QueryPerformanceCounter and given the last lockstep CSV row
at or before it: `python -I -X utf8 server/evidence/0668/live_0668.py analyze --out <out> --arm <arm>` (classes OLD/NEW/ODD/FLAT/NOUI);
fog counters per jump: `python -I -X utf8 server/evidence/0668/counters_0668.py <render.log> <arm>/jumps.json`. Trap: PrintWindow of a
HIDDEN patched instance returns the flat scene clear (84,84,84) in 41-57 % of captures (stock 1 %): drop them (clear >= half the
picture) before judging. Trap: a driver started with a trailing `&` in a Bash call goes on invisibly and a second start is refused
at frontend prepare: use run_in_background, never `&`. On main 81baa8966 the composite's .shot trigger gives runs of
consecutive-frame dumps, not one per 500 ms.
A player's save on a hidden VP 5.5 workstation instance with a built product (the C5 builds), wheel zooms over one plot,
the scene recorder, and back-buffer dumps (0736, impl-0736, 2026-11-27, `[L]`; c5h-55-c, EXE 26577625):
```
INST=<inst> B=<build_server out> SH=<shell build> SRCSAVE=<save copy> SAVE=C5H-<t>-NAME bash server/evidence/0736/ws0736.sh prep   # lay.py prep + helper on + the owner's options + the save by hash
[REC=1 AFTER=<published count> FRAMES=<n>] LAUNCHOPT=--timing bash server/evidence/0736/ws0736.sh launch <TAG>   # recorder bundle into RECROOT (C: by default)
bash server/evidence/0736/ws0736.sh drive <TAG> find                                       # the plots with revealed ruins / barbarian camps
bash server/evidence/0736/ws0736.sh drive <TAG> run --plot X,Y --phases last,mid,far,pan [--cycles 6]   # or --phases loop --until-file <REC>/scene.json --max-s 240
bash server/evidence/0736/ws0736.sh stop <TAG> ; bash server/evidence/0736/ws0736.sh end   # logs to $W0736/<TAG>; end = cfgextra off, save out by hash, restore, verify, release
python -I server/evidence/0736/tapseq0736.py <bundle> --texid <cityscene texid tsv> [--match ruin,camp] [--all]   # the model taps per frame by texture and class (D/P)
python -X utf8 server/evidence/0736/shots0736.py "<inst Logs>" <out> --log <shell_composite.log> --move           # back-buffer dumps (.shot written again each time the composite took it) as sheets
```
TRAPS `[L]`: `server/evidence/0673/setopts.py` writes a new `[extras]` (lower case) header per key when the section is
missing (the INI then holds the section several times and the game reads only the first): check the file after it;
the recorder's span counts the host's published frames, which rise at about 150 per second uncapped and about 10 per
second while the recorder's history runs before the span: pick AFTER from a published count read in the same launch or
use `--phases loop --until-file`; one back-buffer dump per 2-10 frames slows a 30 fps game to about 7 fps (276 dumps in
150 s, about 4 GB of BMP in the instance's Logs: `--move` them out); F: took 40 s for one mkdir on 2026-11-27 (outputs
on C:).

### 4.12 I want to read a player's screen recording frame by frame (which layer moves when)
```
python -X utf8 server/evidence/0673/vidframes.py info <video.mp4>
python -X utf8 server/evidence/0673/vidframes.py extract <video.mp4> --start S --end S --out C:/c5-64bit-work/<t>/frames [--scale 0.25]
python -X utf8 server/evidence/0673/vidframes.py sheet C:/c5-64bit-work/<t>/frames --out <sheet.png> --cols 4 --first N --last M
python -X utf8 server/evidence/0673/vidframes.py track <video.mp4> --start S --end S --roi x,y,w,h --roi x,y,w,h
```
Plain `python`, not `-I` (OpenCV lives in the user site; no ffmpeg on the workstation). `frames.csv` holds each frame's
mean difference to the previous one: large values find the moments of change. Pictures stay under C:/c5-64bit-work,
never in git · seconds per few hundred frames · 0673 (2026-11-22) · `[L]` ·
[pan-coherence.md](../05-graphics-composition/pan-coherence.md) 1.

### 4.13 I want the release installer's layout with the player's options on an instance, and a live A/B of a composite setting
```
bash server/evidence/0673/drv.sh <inst> install          # set-dll to VP 5.4.8's DLL, the installer, tree lists
bash server/evidence/0673/live1.sh <inst> launch         # SAVE=<name> LAUNCHOPT=--timing for uncapped
ARMS="3400 8000 3400" bash server/evidence/0673/ab_bound.sh <inst> <tag>    # lockstep_bound_us switched live
python -X utf8 server/evidence/0673/lkcsv.py <arm>.lockstep.csv
bash server/evidence/0673/drv.sh <inst> csvoff ; bash server/evidence/0673/drv.sh <inst> remove
```
Edit the paths at the top (`EXE`, the player DLL in `$W/player/`) for another release. `drv.sh csv` turns on
`lockstep_csv`; the composite re-reads its ini on change, so `bound` acts within a second on a running game. The
shipped default of `lockstep_bound_us` is 8000 us since ticket 0675 (2026-11-22; was 3400). TRAP (ticket 0691,
2026-11-23 `[C]`): since 0691 the shipped `lockstep_mode` is `exact` (no bound, no give-up), and `lockstep_bound_us` /
`lockstep_giveup` act only with `lockstep_mode=bounded`: an A/B of the bound sets `lockstep_mode=bounded` in the same
ini write, else both arms run exact. A window
for the player's own check: `cli.py -i <inst> guard off`, `cloak off`, `park 0,0` (D237 acceptance only) · install
25 s, an A/B arm about 50 s · 0673 (2026-11-22) · `[L]` · [pan-coherence.md](../05-graphics-composition/pan-coherence.md) 1-2.

### 4.14 I want every displayed frame of a visible game window, with time stamps
```
cmd //c "$(cygpath -w "$PWD/tools/capture/build.cmd")"            # -> tools/capture/bin/dupcap.exe (created by the command), git-ignored, x64, static CRT
tools/capture/bin/dupcap.exe --list                              # (created by the command) outputs in desktop pixels; pick K
dupcap.exe --out <new or empty dir> --seconds S [--frames N] --output K --rect x,y,w,h --start-file <flag> [--stop-file <flag>] [--max-mb M] [--format png|bmp] [--only-dirty]
python -I -X utf8 -m unittest discover -s tools/capture/tests -p test_dupcap.py
```
DXGI Desktop Duplication: one row per desktop update in `frames.csv` (QPC at acquire, `LastPresentTime`,
`AccumulatedFrames`; above 1 = frames missed, counted in the SUMMARY line), images written only after the recording.
Driver order: start dupcap, wait for `dupcap: READY`, create the start file, wait for `dupcap: start file seen,
recording`, then send inputs (row 0 = `kind=base`, the picture before them). Exit codes 0 ok, 2 usage, 3 duplication
unavailable, 4 buffer cap, 5 access lost twice. The window must be visible: on the workstation game windows stay hidden
(D63), so game recordings are for the laptop or oldpc (copy the exe; it needs nothing else). Recordings to F: or the
test machine's disk, never git. Through the quiet lock give cmd with backslashes:
`python -I perf/quietlock/quietlock.py run --who <t> --what "dupcap build" -- 'C:\Windows\System32\cmd.exe' //c "<build.cmd>"`
(`C:/Windows/System32/cmd.exe` prints "The syntax of the command is incorrect" and builds nothing) · build about 20 s,
tests 9 in about 6 s (25 s with a build) · 0673 worker-0673d (2026-11-22) · `[L]` on the workstation, NOT VERIFIED on a
game window or the laptop · [tools/capture/README.md](../../tools/capture/README.md).
*(Corrected 2026-11-22 by 4.15: dupcap recorded the game window on the laptop.)*

### 4.15 I want stock against product with the same scripted inputs, every displayed frame (laptop)
```
python -I -X utf8 tools/testbed/tb.py --host laptop submit --headed --name "<t> capture probe" --timeout 600 --expect-min 2 \
    --file <dupcap.exe built by tools/capture/build.cmd>=cap/dupcap.exe -- "%TESTBED_PYTHON%" tools/capture/capture_job.py --arm stock --probe
python -I -X utf8 tools/testbed/tb.py --host laptop submit --headed --name "<t> capture stock" --timeout 3000 --expect-min 25 \
    --file <dupcap.exe built by tools/capture/build.cmd>=cap/dupcap.exe --file <copy of tools/harness/native/bin>=native \
    --file <vp-dll-dev skill>/assets=frontend-assets -- "%TESTBED_PYTHON%" tools/capture/capture_job.py --arm stock --repeats 1
#   product: the same plus product_path's three --file lines (pp/bin, pp/proxy/CvGameCore_Expansion2.dll,
#   pp/composite/shell_composite.dll) and --arm product (--options overrides the [Renderer] set)
python -I -X utf8 tools/testbed/tb.py --host laptop fetch <JOB> --out F:/c5-64bit-work/<t>/cap/<arm> --max-mb 0.5
python -X utf8 server/evidence/0673/capcmp.py summary F:/c5-64bit-work/<t>/cap/<arm>
python -X utf8 server/evidence/0673/capcmp.py track <arm>/out/cap/keys0300_r1 --elem banner:x,y,w,h [--elem ...] --brief --json <f>
python -X utf8 server/evidence/0673/capcmp.py sheet <arm>/out/cap/walkfoot060_r1 --box x,y,w,h --every 2 --out <png on F:>   # walk ids before 2026-11-23: walkfoot_r1
```
TRAP `[L, 2026-11-22]`: on the laptop `DuplicateOutput` is refused (`E_ACCESSDENIED`, exit 3) while the console's display
is idle-off (10 min without input). Since 0710 (2026-11-23, `[L]`, jobs 20261123-172453-1665 and -174118-474e) `capture_job.py`
wakes it itself: one SendInput mouse move of 1 px and back through `tools/hi/realinput.py`'s fenced site, then 3 s, and holds it
for its run (SetThreadExecutionState ES_CONTINUOUS|ES_SYSTEM_REQUIRED|ES_DISPLAY_REQUIRED, cleared on every exit); a recording
refused anyway gets one more wake and one retry. Read capture.json `before_wake`, `wake` (sent, idle_before_s, input_desktop) and
each case's `refused_first`/`attempt`; the job log's `awake_end` line shows the clear. `--probe` (about 1 min, no game) still says
whether duplication works (exit 0) and records before and after the wake. If `wake` shows an error (SendInput refused: a locked
desktop), a job cannot wake the display: post it to the MC (quiet-testbed.md 21.3). `--max-mb 0.5` on the fetch brings back only the reduced grey frames (`out/cap`, about 100 KB
each); the full-size PNGs stay in the job's `out/raw` on the laptop. Lua results come back quoted (`"ok|..."`):
strip them. The analysis needs OpenCV: plain `python`, not `-I`. TRAP `[L]`: `tb.py cancel` on a running headed
job kills it without its restore (job `3e82`). The next job's backup then holds the prepared front end and puts it
back (verify `size MainMenu.lua`). Let a job end, or submit `capture_job.py --repair` (stops a game left behind
through the harness, front end back to the install manifest, `provision.py verify`). TRAP `[L]`: in the keys/drags
setup `UI.LookAt` sent over the Lua channel did not move the camera; recordings stay at the load's view (on TB-HUGE_0350:
the city Asyut and its selected unit, not the capital). Cause `[I, from overlay-system.md 9.2 L]`: the setup's
`UI.ClearSelectionList()` selects the next unit that needs orders and pans to it (the machine gun at Asyut), and it
calls `UI.LookAt(plot, 0)` (two arguments: did not move the camera on another save, terrain-decals.md). The keys/drags
cases keep that view on purpose (their earlier runs are compared with it). The `walk` case (rewritten 2026-11-23,
worker-0673u, for 0685) does it the knowledge base's way, once before the first walk: auto unit cycle off, every unit of
the player asleep, then the clear; per walk `UI.LookAt(B)` with one argument, 3 wheel ticks in, again, and a check by the
EXE's camera read (`camera_pixel` in `tools/hi/uimap.py`, read only): B within 12 % of the client's centre, else
`UI.SelectUnit` + the centre-on-selection key `C`. Walks get their own job (`--cases walk`): the quiet step changes the
camera of keys/drags run after it. 0685's arms after 0691's run (same grant, same SHIP; stock, then product once the
stock job has ended; 4 walks an arm with the laptop line below: foot and mounted, 60 degree bends by the pathfinder, 2
repeats):
```
EXTRA="--walk-crop 1700x1200 --walk-at 0.553,0.36 --walk-order path --walk-bends 60" MINUTES=10 bash server/evidence/0673/acc0685_laptop.sh   # in the background; the laptop line of 2026-11-23 (pan-coherence.md 5.4); SHIP, LOG (<SHIP>/../probe_loop_0685.log); exit 0 = both submitted, "STOCK <id>" / "PRODUCT <id>" in LOG
python -I -X utf8 tools/testbed/tb.py --host laptop wait <JOB> --timeout 170    # re-arm until done (load 194 s + about 5 min an arm)
python -I -X utf8 tools/testbed/tb.py --host laptop fetch <JOB> --out F:/c5-64bit-work/0673/cap/w0685-<arm>-<JOB> --max-mb 1    # the colour walk frames (out/cap/walk*, about 0.3-0.8 MB each), not out/raw
python -X utf8 server/evidence/0685/turn0685.py jobs <stock fetch> <product fetch> --tsv F:/c5-64bit-work/0673/cap/turn0685.tsv --strips F:/c5-64bit-work/0673/cap/strips0685
python -X utf8 server/evidence/0685/turn0685.py case <fetch>/out/cap/walkmounted060_r1 --csv <f> --strip <png on F:>   # one case: per frame root, axis, members, change
python -I -X utf8 tools/testbed/tb.py --host laptop fetch <JOB> --out C:/c5-64bit-work/0673/jobs_d/<arm>_raw --include "out/raw/walk*060_r1/*"   # full-size frames (2026-11-24: brought back the whole job, about 2,280 files, 3 GB, 5 min each)
python -X utf8 server/evidence/0685/zoom0685.py walkmounted060_r1 350 1000 1 --stock <stock raw fetch> --prod <product raw fetch> --out <dir>   # every-frame crops around the root, both arms: read the facing by eye (unit-server-scene.md 19.8)
ARMS=product PENV="C5_RENDER_UNITS_WALK_LOG=1" SHIP=<ship> LOG=<log> REPEATS=2 MINUTES=20 EXTRA="--walk-crop 1600x1100 --walk-order path --walk-bends 60" bash server/evidence/0673/acc0685_laptop.sh   # the product arm alone with the walk diagnostic (unit-server-scene.md 19.9); fetch with --include out/server.log, then grep "walk (0685)"
SHIP=<ship> ARM=product|stock REPEATS=3 CASES=keys,drag|zoom EXTRA="[--look-at X,Y] [--reveal] [--zoom-ticks 3 --zoom-steps 4]" bash server/evidence/0736/lap0736.sh   # one arm of every-frame pans / drags / wheel zooms (0736); --look-at uses the one-argument UI.LookAt
ARM=stock|product SAVE=<local .Civ5Save under your own name> [SHIP=<ship>] [PENV="C5_RENDER_FOW_PARTICLES=0"] [NAME=<tag>] bash server/evidence/0736/lapzoom0736.sh   # 0736 (2026-11-27): a player's save shipped with the job (--save-file), tb1-55 (VP 5.5), --look-at 15,44 --zoom-in-first 30 --zoom-ticks 1 --zoom-steps 6, 3 repeats; waits, fetches to C:/c5-64bit-work/0736/lap/<job>; purity loaded on product; about 7 min a job; PENV reaches server.exe through the job's environment
ARM=product SAVE=<save> SHIP=<ship> OUT=F:/c5-64bit-work/<t>/lap EXTRA="--pdump" bash server/evidence/0736/lapzoom0736.sh   # 0736 phase 2: the server's per-frame fog particle dump (C5_FOW_PARTICLE_DUMP into the job's out/pdump, on only during a zoom case's inputs; about 56 MB for 3 repeats); the cases come out marked void ("inputs ended 0.5 s after the recording's end"), the frames are complete to about f225
ARM=product SAVE=<save> SHIP=<ship> LOOK=setup EXTRA="--setup-lua server/evidence/0736/plop0736.lua" bash server/evidence/0736/lapzoom0736.sh   # a barbarian camp put by Lua two plots from the capital in unfogged land (test instance only); the cases look at it
python -I server/evidence/0736/pdump0736.py <job>/out/pdump/particles_<pid>.c5ps --frames <job>/out/cap/<case>/frames.csv [--jump 20] [--tsv F]   # per record: footprint, particles kept / entered / left, moves above --jump, the displayed frame after it
git worktree add --detach <dir> <commit> && (cd <dir> && git apply F:/c5-64bit-work/0736/diag0736-views.patch) && python -I -X utf8 server/build_server.py --src <pins src> --deps <pins deps> --config release --no-proxy --out F:/c5-64bit-work/<t>/srv-diag   # 0736 TEST ONLY (never shipped, never laid, never committed: MC-B #19776): server.exe writes views_<pid>.tsv beside the particle dump (camera / pair / drawn views, each view's footprint and window, particles emitted); copy a SHIP, swap bin/server.exe, run lapzoom0736.sh with EXTRA="--pdump"; 48 s incremental after a full build
bash server/evidence/0736/rulea0736.sh builders ; bash server/evidence/0736/rulea0736.sh suites   # 0736's rule A and every builder of srv_fow_scene.{h,cpp} (R0736 = a build_server.py out's render/, W0736 the run_all out on C:, B0736 the builders' outs on F:)
python -I -X utf8 tools/testbed/tb.py --host laptop fetch <JOB> --out <dir> --include "out/raw/<case>/f00016*.png"   # a few full-size frames: a large job comes back as one tar first (about 15 min through oldpc, 2026-11-27)
ARMS="stock product" PENV="C5_RENDER_UNITS_WALK_LOG=1" SHIP=<ship> LOG=<log> REPEATS=3 MINUTES=45 EXTRA="--walk-crop 1600x1100 --walk-order path --walk-bends 60" bash server/evidence/0673/acc0685_laptop.sh   # both arms, the log in the product arm (pass 4, 2026-11-25: about 8 min an arm); a plain tb.py fetch then brings back the whole job with out/raw (about 2.9 GB, 5 min)
ARMS="stock product" PENV="C5_RENDER_UNITS_WALK_LOG=1" SHIP=<ship> LOG=<log> REPEATS=2 MINUTES=45 EXTRA="--walk-kinds armour --walk-crop 1600x1100 --walk-order path --walk-bends 60,120" bash server/evidence/0673/acc0685_laptop.sh   # 0784: a spawned landship (UNIT_WWI_TANK, else UNIT_TANK) instead of foot and mounted (--walk-kinds foot,mounted,armour in any order; default foot,mounted); ids walkarmour060_r1 ...; armour only with --walk-units spawn
SHIP=<ship with purity.tsv beside bin/> OUT=<F: folder> bash server/evidence/0784/lap0784b.sh vp|product   # 0784b (2026-11-26): vp = a read-only job printing the laptop instance's VP version (vpver.py: the modinfo versions, the Community Patch DLL's SHA-256 head); product = the product armour arm alone with the purity file loaded: provision.py set-proxy copies only a fixed list into VP64\, so purity_wrap.py sets VP_PROXY_PURITY=<shipped purity.tsv>|<VP64 x64 DLL> for the job and its game; commit first (the job runs the submitting HEAD)
python -X utf8 server/evidence/0685/arrive0685.py --stock <stock fetch> --prod <product fetch> [case ...]   # leave A, A -> C and the settle at C per case from full-size frames (unit-server-scene.md 19.10): the walk's timing where turn0685's readers fail
bash server/evidence/0782/ship0782.sh                                    # 0782: a product SHIP from this checkout (shell build, server + proxy of allb0782.sh 1, purity.tsv in bin/) on F:
ARMS=product SHIP=<ship> LOG=<log> REPEATS=1 PENV="VP_PROXY_PURITY=C:/c5-testbed/jobs/<earlier product job>/bin/pp/bin/purity.tsv|C:/c5-testbed/jobs/<earlier product job>/bin/pp/bin/CvGameCore_Expansion2.dll" EXTRA="--walk-crop 1600x1100 --walk-order path --walk-bends 60" bash server/evidence/0673/acc0685_laptop.sh   # the product arm WITH the purity list (MC-B's standing check 'purity: loaded' in out/vpproxy.log): the product path's set-proxy copies only PROXY_VP64_FILES, so a purity.tsv in SHIP/bin never reaches VP64; the proxy's test variable takes '<purity.tsv>|<x64 DLL>' (the DLL whose SHA-256 the list is bound to; the file alone is refused). Use the copies an earlier product job of the same SHIP left on the laptop; check them first with: tb.py --host laptop submit --no-src --name "<t> purity file check" --timeout 120 --expect-min 1 --file <checkout>/server/evidence/0782/purity_check.py=pc.py --wait -- "%TESTBED_PYTHON%" "%TESTBED_BIN%/pc.py" <path>   (0782, 2026-11-26, [L])
python -X utf8 server/evidence/0782/legs0782.py <fetch> walkmounted060_r2 200 640 --out <png on F:> --fixed 1300,520 --w 600 --h 400 --cols 3   # 1:1 every-frame crops of the horses (the legs by eye; unit-server-scene.md 19.12); --fixed is the raw pixel centre, else the root from turn0685 + --dx/--dy
python -X utf8 server/evidence/0736/flash0736.py <fetched job> [--min 6] [--sheet <dir>]   # one-frame transients per case (a flash, a camera jump); baseline on walks: top score about 1.5
SHIP=<ship> OUT=F:/c5-64bit-work/<t>/flash bash server/evidence/0790/lap0790.sh   # 0790, in the background, inside MC-B's laptop grant: stock-rest, product-rest, stock-ai, product-ai one after the other, fetch, then prints the gate line
VP=5.5 TAG=laptop SHIP=<ship with bin/purity.tsv> OUT=<dir> ARMS="stock-rest product-rest product0-rest stock-ai product-ai product0-ai" bash server/evidence/0790/lap0790.sh   # 0790 C5 run (2026-11-27): tb1-55 + VP55-HUGE_0350-B; product0 = [Renderer] ModelStore=0; purity by VP_PROXY_PURITY (check 'purity: loaded' in out/vpproxy.log); PAUSE (90 s) between jobs; prints one gate line per product arm
VP=5.5 HOST=laptop ISSUE=0831 DRAGS=4 SHIP=<ship> OUT=<C: dir> ARMS="stock-ai product-ai product0-ai" bash server/evidence/0790/lap0790.sh   # 0831 (2026-11-27, [L]): the AI-turn flash check; DRAGS = capture_job's --fast-drags (default 4), ISSUE names the jobs and --issue (default 0790)
python -I -X utf8 server/evidence/0790/ai0831.py <fetched job> [<fetched job> ...]   # read only: one line per AI-turn case (recorded or refused, inputs against the recording, screens open after); exit 0 when every AI case was recorded and none is void
python -X utf8 server/evidence/0790/flash0790.py gate --stock <stock job> --product <product job> --composite <job>/out/shell_composite.log --render <job>/out/render.log   # one product job per gate: lap0790's printed gate line expects rest and AI jobs together (pan-coherence.md 5.23)
python -I -X utf8 tools/testbed/tb.py --host oldpc submit --headed --name "<t> firewall alert check (read only)" --timeout 300 --expect-min 1 --file <fwcheck0790.py>=fw/fwcheck0790.py -- "%TESTBED_PYTHON%" "%TESTBED_BIN%/fw/fwcheck0790.py" E:/c5-testbed   # server/evidence/0790/fwcheck0790.py, read only: 'Security Alert'/'Firewall' windows with owner and start time, civilizationv processes, each instance's newest Documents/run files (its last launch)
python -I -X utf8 tools/testbed/tb.py --host <H> submit --headed --no-src --grant <post> --name "<t> firewall alert Cancel (D397)" --timeout 120 --expect-min 1 --file tools/instances/evidence/5384/fwcancel.py=fw/fwcancel.py -- "%TESTBED_PYTHON%" "%TESTBED_BIN%/fw/fwcancel.py" [--dry]   # D397: presses only a single Button "Cancel" (keep blocked) on a firewall alert naming Civilization V; never "Allow access"; --dry presses nothing; prints pressed and left (5384, 2026-12-08: oldpc tb1-551's alert pressed, left [])
python -I tools/instances/evidence/5384/fwcancel.py --selftest   # offline, nothing pressed: the fence refuses a listed host name and no name; press_cancel fences before user32 (D397 site in test_safety_static REAL_INPUT_OFF_WORKSTATION, fence-first checked; refuses on the workstation)
python -I -X utf8 tools/testbed/tb.py --host oldpc submit --no-src --name "<t> Lua.log tail (read only)" --timeout 120 --expect-min 1 --file <fwcheck0790.py>=fw/fwcheck0790.py -- "%TESTBED_PYTHON%" "%TESTBED_BIN%/fw/fwcheck0790.py" --tail "E:/c5-testbed/instances/<inst>/Documents/My Games/Sid Meier's Civilization 5/Logs/Lua.log" 80   # why a game is not in game (a refused load, a mod activation loop)
python -X utf8 server/evidence/0790/flash0790.py gate --stock <J1>,<J3> --product <J2>,<J4> --composite <J2>/out/shell_composite.log,<J4>/out/shell_composite.log --render <J2>/out/render.log,<J4>/out/render.log --json <f> --tsv <f>   # PASS/FAIL per move class (exit 0/1)
python -X utf8 server/evidence/0790/flash0790.py scan <fetched job or frames folder> [...] [--sheet <dir on F:>] [--frames-tsv <f>] [--jobs 6]   # per case t1 t2 st | wf ui g1; a player's video: vidframes.py extract (4.12), then scan the folder
python -X utf8 server/evidence/0790/flash0790.py counters --composite <shell_composite.log>[,...] --render <render.log>[,...] [--from HH:MM:SS --to HH:MM:SS]   # the retained-world proposal's section 9 rows 2-6; exit 1 when one is not zero
python -X utf8 -m unittest discover -s server/evidence/0790 -p test_flash0790.py   # synthetic, about 30 s
python -X utf8 -m unittest discover -s server/evidence/0790 -p test_flash0832.py   # 0832 tooltip mask: 5 synthetic tests always (about 26 s); 2 more on recorded frames when FLASH0832_C5_MS1=<fetched job 20261127-072129-e5c7> and FLASH0832_B4_KEYS=<fetched job 20261125-003902-b4db> are set (workstation 2026-11-27: F:/c5-64bit-work/0790/lap2/20261127-072129-e5c7, C:/c5-64bit-work/0673/j0736/b4-keys; about 67 s), skipped otherwise
python -X utf8 server/evidence/0790/gens0790.py <fetched product job> <frames tsv of a scan>   # the identity set generations (render.log) placed on the recorded frames, with their scores
```
TOOLTIP MASK `[C]` (0832, 2026-11-27): scan/gate mask the leader and plot tooltips' text panels (`TIP_*`, `tip_mask()`;
pan-coherence.md 5.22 "The tooltip mask") and print `tip` = pictures masked; `--no-tip` gives 0790's scores. A tooltip
mostly outside the crop is not masked: read a FAIL frame before believing it.
INTERPRETER `[L]` (lead-0673, 2026-11-26): flash0736 / flash0790 / gens0790 and their tests need OpenCV, which is installed in the user site of the default Python 3.11 (`%APPDATA%\Python\Python311\site-packages`, cv2 4.9.0): run them with plain `python` (no `-I`: `-I` drops the user site and gives `No module named 'cv2'`); run the tests with the `unittest` line above (9 tests, about 25 s); `python -m pytest` on test_flash0790.py fails at collection on this machine (NotImplementedError) 
TRAPS `[L]` (0790's C5 run, 2026-11-27): (1) a product job's `--env VP_PROXY_PURITY=%TESTBED_BIN%/...` reached the game unexpanded before c57cccf91 (capture_job expanded it after `pp.setup_env()` copied the launch environment): such runs crossed every call (vpproxy.log `purity: not loaded`; 0788's pic0788 jobs too); (2) `--mods` must not name one mod twice (`eui` IS `(3a) VP - EUI Compatibility Files`): the prepared front end then re-activates the mods every ~100 ms for ever, the harness refuses the stop (mods journal hot) and only the MC's override ends it (ticket 0826; the one-off of 2026-11-27 is logged in server/evidence/0790/README.md, no reusable script); (3) `--ai-turn` cases on VP55-HUGE_0350-B are void: a technology popup or a leader tooltip covers the crop and the camera does not move (read capture.json `dup` counts and the frames before any AI-turn verdict); (4) a drag start at x 1530 on that save opens a leader tooltip whose one-frame ghosts score t1/t2/st 20-43 in BOTH arms (the `ui` detector misses it): read every frame above the floor; (5) oldpc's tb1-55/tb2-55 recordings carry two stale firewall alerts (2026-11-26 04:00, 0802) until the owner answers them (pan-coherence.md 5.22). 0790's every-frame flash check (impl-0790, 2026-11-26; tools `[C]` and calibrated offline on recorded jobs, NOT yet run live
on a candidate). capture_job.py's new cases: `still` (`--still-seconds`, default 4 s at rest), `jump` (two far jumps by the
one-argument LookAt, `--jump-hold` 1.5 s each; the far plot from LUA_FAR, the farthest revealed foreign capital, or
`--jump-to X,Y`; capture.json `jump_plot`) and the switch `--ai-turn` (keys/drag/fastdrag/zoom/still/jump recorded during an
AI turn, ids `ai...`: the recording starts, `turns.end_turn`, 1 s, the inputs, `LUA_AI_ACTIVE` before and after the inputs in
the case's `ai` record (which AI players' turn it covered), then `turns.wait_turn`, `--ai-wait` 300 s; one game turn per
case). flash0790.py's scores per frame: `t1` (per 16 px tile at 320 px wide: min(dA, dB) - dAB, each tile matched in the
neighbours around the global motion, a shift and a zoom scale found by phase correlation over 11 scales, with half-pixel
copies), `t2` (two-frame rule), `st` (the settle after a cut); shown, not gated: `wf` (more than 70 % of tiles transient: a
picture from another camera), `ui` (a dark interface panel, the plot tooltip) and `g1` (flash0736's whole-frame score). Gate:
a product class FAILs when its top t1/t2/st exceeds max(stock's top, floor 6.0) + margin (`--floor 0`: the literal rule).
Calibration (TB-HUGE_0350 on the laptop, recorded 2026-11-25, tables in server/evidence/0790/calibration/): 0738's fast drags
stock (jobs 015002-2ad6, 020345-87ce) t1 1.6-3.2, t2 0.9-2.1; beta 4 product (015651-a4c2, 021037-6730) t1 0.2-3.1, t2 0.4-2.5;
0736's beta 4 keys/drags/zoom (jobs 003902-b4db, 004844-4cd3) t1 0.9-5.0 except the frames below; the owner's video of 0788
(vidframes frames, C:/c5-64bit-work/0788/vf) t1 14.4 (the star fort missing in frames 5 and 7), t2 9.1, while flash0736's g1
reads 0.36 there. FOUND `[L, recorded]`: beta 4 product, job 20261125-003902-b4db `keys1200_r1` frame 48, t1 18.8: the obelisk
landmarks, the Great Wall and farm buildings missing for one frame while terrain and smoke stay, presented 13 ms after
render.log's "the compositor applied identity set generation 12 (5548 keys)" (gens0790.py); zoom3x4_r1 frame 28 (t1 10.7,
112 ms after generation 8) is not clear by eye; 0753's smoke build (job 20261125-192003-574a) `drag1000r_r1` frame 18, t1 22.8,
the harbour piers fade for a frame, no generation near. TRAPS `[C]`: OpenCV 4.9's `phaseCorrelate` with a window writes the
window into its inputs (pass copies); the plot tooltip at a drag's start scores about 100 in both arms (hence `ui`); a hidden
workstation instance cannot be recorded (dupcap), so the check runs on the laptop and oldpc (`HOST=oldpc`); about 40 s per
110-frame case on one core (`--jobs 6`: a 32-case gate about 10 min). Counters `[L, logs]`: `no_shadow` (section 9 row 4) is
not zero after the first live minute on 0753's smoke (514, in bursts in the seconds of identity set generations) and 0719's
oldpc runs (8): the gate's counters fail on today's builds until the MC rules on row 4 · 0790 · [pan-coherence.md](../05-graphics-composition/pan-coherence.md) 3.3.
Read `capture.json` `walk_quiet`, `walk_plots` and each case's `camera` (`method`, `verified`) first: `verified` false
means the camera read failed and the crop is the fallback (centred, 1400 x 900). TRAPS `[L]` (2026-11-23): the
laptop's queue runs two jobs at once, so two arms submitted back to back put two games at 0,0 and void both recordings
(the runner now waits for the stock job); `--walk-crop auto` at 3 zoom ticks on the laptop's 3825 x 2087 client is
about 2342 x 2056 and fills dupcap's 1,500 MB buffer after ~3 s (rc 4): use the fixed crop above; `--walk-order
waypoints` (the appended second MOVE_TO) never ran in either arm (the unit stopped on B with moves left): use `path`
with 60 degree bends. Check `walk.json` `where_after` = C's plot. TRAPS `[L]` (0685, 2026-11-24): on oldpc an
"Apple Software Update" window on the interactive desktop came up over the game a few hundred ms into every walk (both
arms of jobs 155454-bf92 / 160220-550d void; it is the owner's session: never close it remotely, tell MC-B); read the
strips before any number (and for the facing, the full-size frames through zoom0685.py: turn0685's axis reader gave stock 0-36 ms against the eye's ~2-frame turn and no reading on 6 of 6 mounted walks, 2026-11-24) (the laptop, 17:07-17:24 the same day: a Windows Settings "Power & sleep" window over
the game voided jobs 170718-4977 / 171630-a4c3 the same way; the capture probe does not see it). oldpc's Python 3.8 `time.perf_counter()` counts from the process start, not raw QPC: the
marks (about 230 s) and `frames.csv` (about 654,885 s) are on different bases; `turn0685.py` rebases frame 0 on the case's
`start_file_t` (capture.json) when they differ by more than 100 s. Stopping the harness task that runs
`acc0685_laptop.sh` did not end the script's bash (it went on and submitted probes 25 min later): find it with
PowerShell `Get-CimInstance Win32_Process | ? CommandLine -like '*acc0685_laptop*'`, stop by exact pid (its `tb.py wait`
child too), then `tb.py --host <h> cancel <job>` for what it queued. Tests:
`python -I -X utf8 -m unittest discover -s tools/capture/tests -p test_capture_job.py`,
`python -X utf8 -m unittest discover -s server/evidence/0685 -p test_turn0685.py` (synthetic walks).
0689 step 1 from a product run: `python -X utf8 server/evidence/0673/lat0689.py <render.log> <lockstep.csv>`.
F5 per recording (0691, 2026-11-23, `[L]` on last night's jobs): `python -X utf8 server/evidence/0673/caplock.py --job
<fetched job> [<job> ...] [--tsv <file on F:>]` (the share of displayed frames in a camera move whose newest present is
`exact`; also fps, waits, ready - publish, the job's `hung_ends`).
0691's laptop acceptance (worker-0673r, 2026-11-23; replaces the acc-0691 line of 02:30): a probe every 3 min, then
the product arm at once: keys + drags x 3 (lockstep_mode=exact from the load, lockstep_csv=1, pacing=1), then the `wide`
case once (zoomed out 60 s, not recorded: 0692's particle figure), then `out/pacing.json` + `pacing.txt`
(pacing_report.py on the laptop), with the TEST ONLY server.cfg line `render_pass_long_ms=8` (a `pass long` line per
pass over 8 ms, 0689): `capture_job.py --server-cfg-extra KEY=V` (repeatable, product arm) writes the lines to
`<work>/cap/server_cfg_extra.cfg`, sets vpproxy.ini `server_cfg_extra=` after product_path's prep and unsets it before
its restore (the restore-by-hash holds; `capture.json` prep.server_cfg_extra). Builds of ec19daa90 in `C:/c5-64bit-work/0673/acc-0691b/ship` (the default `SHIP`).
Submit from a checkout whose HEAD has capture_job.py's `wide` case (the job runs the submitting HEAD), inside MC-B's grant:
```
sh server/evidence/0673/acc0691_laptop.sh     # in the background; SHIP, MINUTES (30), LOG (<SHIP>/../probe_loop.log); exit 0 = product submitted, its id in LOG
python -I -X utf8 tools/testbed/tb.py --host laptop wait <JOB> --timeout 170    # re-arm until done (load 194 s + about 12 min)
python -I -X utf8 tools/testbed/tb.py --host laptop fetch <JOB> --out F:/c5-64bit-work/0673/cap/acc0691b-<JOB> --max-mb 0.5 --include out/render.log --include out/shell_composite.log --include out/shell_composite.lockstep.csv --include out/pacing.json --include out/server.log
python -X utf8 server/evidence/0673/caplock.py --job <J> --tsv F:/c5-64bit-work/0673/cap/f5-acc0691b.tsv          # J = the fetched folder; F5 per recording, hung_ends
python -X utf8 server/evidence/0673/capbatch.py exact=<J> --tsv F:/c5-64bit-work/0673/cap/batch-acc0691b.tsv      # k, d0 per element (5.2's table)
python -I -X utf8 perf/pacing/pacing_report.py --composite <J>/out/shell_composite.log --csv <J>/out/shell_composite.lockstep.csv --render <J>/out/render.log   # = the job's out/pacing.txt
python -X utf8 server/evidence/0673/lat0689.py <J>/out/render.log <J>/out/shell_composite.lockstep.csv           # 0689: wake / submit / ready - publish
python -I -X utf8 server/evidence/0692/an0692.py <J>/out/render.log --from <HH:MM:SS> --to <HH:MM:SS>           # 0692: the `wide` case's "hold" mark (from, to) in <J>/out/capture.json
```
`--max-mb 0.5` leaves render.log and the composite log on the laptop unless named (`--include`; the 2026-11-22
fetch of the r2-r3 job, `F:/c5-64bit-work/0673/cap/product-r23`, has neither). TRAP `[L]`: testbed job ids end in hex (`20261123-020725-70ac`): a script that reads `submitted <id>` with `[0-9-]*` misses
them and submits the job again. A whole arm (TB-HUGE_0350, 10 recordings) takes about
9 min of game time after the 194 s load · 0684 worker-0673f (2026-11-22) · `[L]` ·
[pan-coherence.md](../05-graphics-composition/pan-coherence.md) 5.

The walk case's product arm with the proxy's purity list loaded (0783, 2026-11-26; MC-B accepts a product pass only with
`purity: loaded` in vpproxy.log, #16715): the job runs `server/evidence/0783/purity_job.py` (shipped with the job), which
sets `VP_PROXY_PURITY=<%TESTBED_BIN%/w0783/purity.tsv>|<%TESTBED_BIN%/pp/bin/CvGameCore_Expansion2.dll>` and runs
`capture_job.py` with the job's arguments; the purity file for the SHIP's x64 DLL from
`python -I -X utf8 proxy/tools/derive_purity.py --src <pin src> --dll <deps dll> --out <dir> --commit <pin>` (seconds):
```
ROOT=<checkout whose HEAD the jobs run> SHIP=<bin/ proxy/ composite/> PURITY=<purity.tsv> OUT=F:/c5-64bit-work/<t>/lap PASSES="1 2" \
    bash server/evidence/0783/lap0783.sh     # pass 1 foot + mounted (REPEATS 3), pass 2 armour (REPEATS2 2); each stock then product
python -I -X utf8 server/evidence/0783/walklog0783.py --log <product fetch>/out/server.log --stock <stock fetch>/out/cap/<case>/walk.json
```
TRAP `[L, 2026-11-26]`: a SHIP must match the laptop's VP release (tb1 is 5.4.8 while main is on 5.5): build it from a commit
before the pin move, on `keep/pins-0.1b`.

0738's fast drags from rest, stock against product, uncapped, quick modes on (impl-0738, 2026-11-25, `[L]`; about 6.5 min a
job on TB-HUGE_0350 with 8 drags; pan-coherence.md 5.18):
```
python -I -X utf8 tools/testbed/tb.py --host laptop submit --headed --name "<t> foreground check" --timeout 300 --expect-min 1 -- "%TESTBED_PYTHON%" server/evidence/0738/fg0738.py
SHIP=<a folder laid out as laptop0738.sh's header says> OUT=F:/c5-64bit-work/<t>/laptop ARMS="stock product stock product" DRAGS=8 \
    bash server/evidence/0738/laptop0738.sh      # in the background: submits each job only after the one before ended, then fetches
python -X utf8 server/evidence/0738/drag0738.py --arm stock=<J1>,<J3> --arm product=<J2>,<J4> --tsv <f> --json <f>   # first arm = base
python -X utf8 -m unittest discover -s server/evidence/0738 -p test_drag0738.py                                     # synthetic checks
"%TESTBED_PYTHON%" server/evidence/0738/fatal0738.py tb2 "<owner>: <why>"     # as a headed job: a fatal box left by a cancelled job
```
TRAPS `[L, 2026-11-25]`: submitting several headed jobs at once let the laptop's runner run two at once (two games at 0,0: all
void); TaskStop of the background Bash does not end the script (find it with `/proc/<pid>/cmdline` and `kill <pid>`); a
drag from 15 % of the width starts on EUI's left panel on this save (no camera move): `--fast-span` default 0.35,0.75; the
drag's window and guard set-up take 0.5-1.2 s before the first move (the recording now covers it).

The same fast drags on a HIDDEN workstation instance, stock against product, where dupcap cannot record (impl-0748,
2026-11-25, `[L]`; c5h-new-b, EXE 26577625; about 4.5 min a stock launch, 5 min a product launch, on the huge save, with
10 drags; pan-coherence.md 5.19). It needs MC-B's grant, the harness natives built in the worktree, and the owner's
Steam game not running:
```
NOTE="<grant>" bash server/evidence/0748/ws0748.sh claim      # INST (default c5h-new-b), W (default C:/c5-64bit-work/0748/ws: use your own)
bash server/evidence/0748/ws0748.sh begin                     # save copy C5H-0748-HUGE_0350, GraphicsSettingsDX11.ini WaitForVSync=0 (SHA-256 backup)
DRAGS=10 bash server/evidence/0748/ws0748.sh series           # in the background; ARMS="stock product stock product", N0=<label offset>,
                                                              # each arm under quietlock run --take --minutes 12 (QL_EXTRA=--overlap when the take is refused)
bash server/evidence/0748/ws0748.sh finish                    # ini back by hash, save copy out, verify --quick, leftovers, release
python -I -X utf8 server/evidence/0748/an0748.py --arm stock=<W>/s3,<W>/s5 --arm product=<W>/p2,<W>/p4 --tsv <f> --json <f>
python -I -X utf8 -m unittest discover -s server/evidence/0748 -p test_an0748.py   # synthetic, about 2 s
```
Product arms lay beta 4's cand6 layout and composite (`B`, `COMP`, `CI`), the owner's options (`OPTS`), and the pack's
`purity.tsv` beside the x64 DLL (`PUR`). Without that file a pack=0 proxy answers nothing locally (MC-B #14000). Check for
`purity: loaded` in `<W>/<label>/vpproxy.log`. The camera sampler `cam0748.py` reads the EXE's view matrix read only
(gt_reader, the local EXE table; no address printed). It writes one row per change and gives one row per EXE frame with
a new camera.

TRAPS `[L]`:
- `lua.py` without `--state InGame` runs where `PreGame` is nil.
- A `--take` is refused after its 20-minute job wait while other owners keep starting heavy jobs; account A's jobs count
  too.
- `ws0748.sh` refuses an existing label folder: give `N0` for a second series.

### 4.16 I want the lockstep's numbers on a hidden workstation instance (key pans and drags, CSV only, exact against bounded)
```
bash server/evidence/0691/live0691.sh <inst> prep                     # lay.py prep (B=, SH=, INI= the composite ini) + helper on, the reporter's options, lockstep_csv=1
bash server/evidence/0691/live0691.sh <inst> ini lockstep_mode=bounded   # the LOAD must run bounded (TRAP below)
ROOT=<instance root> ARMS="bounded exact" bash server/evidence/0691/live0691.sh <inst> run <LABEL> [--timing]
bash server/evidence/0691/live0691.sh <inst> end                      # collect, restore by hash, leftovers
python -I -X utf8 server/evidence/0691/an0691.py --marks <W>/marks.tsv --run <LABEL>-exact=<W>/<LABEL>.lockstep.csv=<W>/<LABEL>.composite.log [--run ...] [--tsv <f>]
```
`run` = prepare, launch (hidden, guard on), dismiss, autoplay off, then per arm `lockstep_mode` set live in the laid ini
and `drive0691.py` (0684's inputs: LEFT/RIGHT held 150/300/600/1200 ms, drags 40 % <-> 65 % over 300 and 1000 ms, 3
repeats, each input's QPC in `marks.tsv`), bounded again, the safe stop, the CSV moved out of Logs (one header per
launch). W = `W0691` (default `C:/c5-64bit-work/0673/live-0691`); `ROOT` skips `pool.py list` (2 min with the pool
busy). A Tiny launch with two arms about 6.5 min · 0691 worker-0673k (2026-11-23, c5h-c, EXE 4390913) · `[L]`.
TRAP `[L]`: with `lockstep_mode=exact` in the ini at launch the first map frame of the load deadlocks (the server holds
it for the feed's plot table, which later EXE frames bring); 30 s later the hung route ends the game (exit 3 in a test
session). Load bounded, switch live. (Builds before the hold report only: from ticket 0691's hold report, design
3.2.1, 2026-11-23, the composite skips a held frame; live 04:42: the load with exact passes, so `ini lockstep_mode=exact` before `run` is fine on such builds.) TRAP `[L]`: TaskStop (or killing the shell) of a background Bash call does not end
a Git Bash script it started: the script went on and drove a second launch's game in parallel. Find it by command line
(`Get-CimInstance Win32_Process | Where-Object { $_.CommandLine -match '<script>' }`) and end that tree by its pid ·
[pan-coherence.md](../05-graphics-composition/pan-coherence.md) 5.7.

### 4.17 I want the fog particles' live cost in a wide view (render.log `fog 1s` + `pass 1s`, the pacing lines) on a hidden instance
```
python -I server/evidence/0615/4914/saves_snap.py snap --instance <inst> --work <W>/saves     # before prep; restore after end
B=<build_server --out> SH=<shell build> bash server/evidence/0692/live0692.sh <inst> prep    # 0691's prep (W0692, default C:/c5-64bit-work/0673/live-0692)
ROOT=<instance root> [SAVE=<name>] [REPEATS=1] [HOLD=60] bash server/evidence/0692/live0692.sh <inst> run <LABEL> --timing [--env C5_RENDER_PARTICLE_THREADS=1]
bash server/evidence/0692/live0692.sh <inst> end                                                # 0691's end: collect, restore by hash, leftovers
python -I -X utf8 server/evidence/0692/an0692.py <W>/<LABEL>.render.log --from HH:MM:SS --to HH:MM:SS   # the hold's window ("hold 60 s from" in live0692.log)
python -I -X utf8 server/evidence/0691/an0691.py --marks <W>/marks.tsv --run <LABEL>=<W>/<LABEL>.lockstep.csv=<W>/<LABEL>.composite.log   # the run label = the marks' tag
python -I -X utf8 perf/pacing/pacing_report.py --composite <W>/<LABEL>.composite.log --csv <W>/<LABEL>.lockstep.csv --render <W>/<LABEL>.render.log
```
`run` = prepare (default save `C5H-4773-TINY_0018`, on the mods548 instances), launch, dismiss, autoplay off, 0691's key
and drag series (`REPEATS`), then `wide0692.py`: `actions.wheel` -30 at the client's centre (negative = zoomed out),
3 s settle, `HOLD` s still, both as QPC rows in `marks.tsv` (series `wheel`, `hold`); the safe stop; CSV, composite log,
render.log and vpproxy.log cut to W. `--env` reaches server.exe (the EXE's environment is inherited: the 1-thread
control's particle cpu doubled). One Tiny launch about 6 min (load 2.5-4 min on a loaded workstation). The particle
call is inside the `draw` stage of `pass 1s` (`afterWorld`), not `fog` (the mask) · 0692 worker-0673p (2026-11-23,
c5h-new-a, EXE 26577625) · `[L]` · [fog-of-war.md](../05-graphics-composition/fog-of-war.md) 12.6.

### 4.18 I want the server's pass split by stage and the publish-to-ready time per frame, in camera moves and at rest (read only)
```
python -I -X utf8 server/evidence/0689/split0689.py --log <W>/<LABEL>.render.log --csv <W>/<LABEL>.lockstep.csv --marks <W>/marks.tsv --tag <LABEL> [--slow-ms 8] [--json OUT]
python -I -X utf8 server/evidence/0689/split0689.py --csv <shell_composite.lockstep.csv>     # a run before 0688 (CSV only, e.g. the laptop's)
```
Needs a server with 0688 (`pass 1s:` / `pass long:` lines) for the stage tables; without `--marks` the whole run counts
(the load included). Prints per class (camera moving, still, the marks' `hold`): the CSV's wake / draw / ready / insertion
/ wait percentiles and the share of server frames over 6.06 / 8 / 16.7 / 33.3 ms; per stage ms per drawn frame, share of
the pass, per-second mean and maximum percentiles; every `pass long:` with its class and the composite's present around
it; slow frames named by stage. `pass 1s:` has per-second means and maxima only: for per-pass stage percentiles run the
game with the test-only server.cfg line `render_pass_long_ms=8` (3.3 `cfgextra`) · 0689 worker-0673q (2026-11-23) ·
`[L]` · [pan-coherence.md](../05-graphics-composition/pan-coherence.md) 5.8.
Per second, the residency's bakes, pre-draw bakes, idle slices, yields, the near pairs' up-res and moving frames beside
pass 1s's predraw / idle / wake maxima (read only, any render.log with 0688's lines):
`python -I -X utf8 server/evidence/0703/persec0703.py <render.log> [--min-predraw MS] [--all]` · seconds · 0703, 2026-11-23 ·
`[L]` · terrain-bake-residency.md 8.1.

### 4.19 I want the server's `terrain` stage split into its parts (live logs, then offline per draw)
```
python -I server/evidence/0707/terrain_join.py <render.log> [-v]     # per second: stage, the terrain draw's cpu/gpu, unit shadow apply, rest
python -I server/evidence/0707/terrain_fit.py <render.log>           # the terrain draw's CPU = fixed + us per tile drawn
git worktree add --detach C:/c5-64bit-work/<t>/wt HEAD && git -C C:/c5-64bit-work/<t>/wt apply server/evidence/0707/diag0707.diff
python -I perf/quietlock/quietlock.py run --who <t> --what "diag sceneshot" -- python -I C:/c5-64bit-work/<t>/wt/server/tools/sceneshot/build_sceneshot.py --out C:/c5-64bit-work/<t>/ss
bash server/evidence/0707/bench0707.sh C:/c5-64bit-work/<t>/ss/bin/sceneshot.exe C:/c5-64bit-work/<t>/b RUNS REPEAT [1]   # 1 = GPU timestamps waited for
python -I -X utf8 server/evidence/0707/diag0707_stats.py C:/c5-64bit-work/<t>/b/run*/err.log --skip-rep0 [--by-frame]
```
The diff is diagnostic only (never merged): `C5_DIAG_0707=1` prints one `diag0707` line per scene draw (stages under a
pass timer, the terrain draw's parts and API counts, the units' `beginFrame` parts); `C5_DIAG_0707_REPEAT=N` draws each
shot's frame N more times after its comparison (the shots stay byte-equal). Edit `--who` in `bench0707.sh` and run it
from the repository root. The `terrain` stage of these lines includes the diagnostic cull replay (`dp_cullonly`):
subtract it. Offline the units' frame is begun under `units` (no unit-shadow merge from a version-9 bundle); live under
`terrain`. Build 7 min from nothing, a relink with `--c5render <ss>/c5render --common-objs <ss>/obj/common` 66 s; a
HUGE_0350 run with 30 repeats about 60 s · 0707 worker-0673w (2026-11-23) · `[L]` ·
[pan-coherence.md](../05-graphics-composition/pan-coherence.md) 5.12.

### 4.20 I want the server's model taps over a live drag span, and which instances its frames miss (the one-Present-old tap)
```
bash server/evidence/0709/rec0709.sh claim                              # pool claim (INST=c5h-c default, owner lead-0673; edit for yours)
bash server/evidence/0709/rec0709.sh prep                               # lay.py prep (B=, SH= acc-0691b defaults; NEW W0709/pp) + helper on, the reporter's options, lockstep_csv=1
AFTER=3000 FRAMES=600 bash server/evidence/0709/rec0709.sh run <TAG>    # TEST-ONLY recorder keys (RECROOT/<TAG> on F:), launch hidden, dismiss, autoplay off, drive0709.py drags, safe stop
bash server/evidence/0709/rec0709.sh end                                # server_cfg_extra unset, collect, restore by hash, verify --quick, leftovers, release
<cityscene.exe> texid <instance install> .dds > <W>/texid_all.tsv     # the t0 identities -> texture names (any render build's cityscene tool, e.g. C:/c5-64bit-work/<t>/render/tools/cityscene/cityscene.exe)
python -I server/evidence/0709/holes.py <RECROOT>/<TAG>[/.partial] <W>/holes.json --texid <W>/texid_all.tsv
python -I server/evidence/0709/entering.py <RECROOT>/<TAG>[/.partial] --texid <W>/texid_all.tsv
python -I server/evidence/0709/mtap.py <bundle>/modeltap/frame000000.mtap      # one line per tap: present, draws, set generation, targets
```
`holes.py` prints per member pair the camera shift (px), the visible dropped instances and the holes (instances of tap
P inside the view at camera P that tap P-1 lacks), split absent / passed in P-1, first entry / re-entry, farm / other,
by leading-edge distance and by camera speed; `entering.py` the entering instances covered by tap P-1 against the holes,
with their off-screen distance at P-1. One huge launch with 240 s of drags about 12 min; analysis about 20 s.
TRAP `[L]`: with a unit selected the overlay animates and the recorder writes 22.4 MB per frame: under exact lockstep
the game drops from about 19 to 4-5 frames per second inside the span (the camera moves 4-5 times farther per frame),
and 600 frames did not finish in 240 s of drags, leaving an INCOMPLETE bundle under `<TAG>/.partial` (its taps are whole).
The published count at the first drag on the huge save was about 320 and rose about 19 per second while dragging (pick
`AFTER` from that; `drive0709.py --render-log` prints it every 10 s) · 0709 worker-0673x (2026-11-23, c5h-c, EXE
4390913) · `[L]` · [pan-coherence.md](../05-graphics-composition/pan-coherence.md) 5.13.
Since the 0709 fix (5.14) the server also draws the re-entering instances from an older tap; the TEST switch to turn
that off for an A/B is the environment variable `C5_RENDER_MODELS_KEEP=0` in the harness launch's environment
(it reaches server.exe like 3.14's variable; server.log: "models: the keep of instances the EXE culled ... is OFF by
C5_RENDER_MODELS_KEEP"; the `models:` line's `keep_on=0`). `holes.py` reads only the taps and counts the same holes either
way; the rule replayed on a bundle's taps in order: `python -I C:/c5-64bit-work/0709/impl/keep_sim.py [MAXAGE] [CULLEDBY]`
(outside git; edit its bundle path; `holes_kept` against `holes`, `kept_not_in_B_onscreen` must be 0) · 0709 impl-0709
(2026-11-23) · `[C]` · pan-coherence.md 5.14.
The A/B in one go and the picture proof (lead-0673, 2026-11-23):
```
INST=<inst> W0709=C:/c5-64bit-work/<t>/rec B=<build_server out> FRAMES=150 bash server/evidence/0709/rec0709.sh claim   # then prep, run keep1,
C5_RENDER_MODELS_KEEP=0 INST=<inst> W0709=... B=... FRAMES=150 bash server/evidence/0709/rec0709.sh run keep0          # (same env for all phases) end
<ss>/bin/sceneshot.exe --bundle <RECROOT>/keep0 --span <first_id>:<first_id+149> --asset-root C:/c5-64bit-work/scene-asset-root/mods548-vt --out <W>/k0-on
C5_RENDER_MODELS_KEEP=0 <ss>/bin/sceneshot.exe --bundle <RECROOT>/keep0 --span <first_id>:<first_id+149> --asset-root C:/c5-64bit-work/scene-asset-root/mods548-vt --out <W>/k0-off
python -I server/evidence/0709/cmp_onoff.py <W>/k0-on <W>/k0-off       # the frames on/off differ in, and the changed box
```
`first_id` is `scene.json` `frames.first_id`; the replay must start at the span's first frame (the keep needs the
earlier sightings). Two launches with 240 s of drags each about 22 min; each 150-frame replay with pictures 3-5 min
(about 300 MB of PNG + depth). Expect: exactly the hole pairs' P frames differ, inside a leading-edge band · c5h-a
(EXE 4390913) · `[L]` + `[C]` · pan-coherence.md 5.14.1.
The owner's eye check of a build on one visible instance (D237 acceptance: guard and cloak off, parked at 0,0; lead-0673,
2026-11-23):
```
export W237=C:/c5-64bit-work/<t>/eye B=<build_server out> SH=<shell build> STOCK_INST=<inst> PROD_INST=<inst>
python -I tools/harness/pool.py claim --owner <you> --name <inst> --hours 1 --ticket <t> --note "<grant>"
bash server/evidence/0673/d237/d237.sh prep            # lay.py prep (NEW $W237/pp-d237) + helper on + the reporter's [Renderer] set
bash server/evidence/0673/d237/d237.sh launch product  # prepare, launch --timing (uncapped), in game, dismiss, autoplay off, guard/cloak off, park
bash server/evidence/0673/d237/d237.sh stop product    # the harness's safe stop
bash server/evidence/0673/d237/d237.sh end             # lockstep CSV out, collect, restore by hash, verify --quick, leftovers, release
```
TRAP: if the player closes the game from inside it, the harness's stop never runs and the front end stays prepared:
`end` then fails (`restore exit 7`, verify: "front end left patched"). Run `python -I tools/harness/frontend.py -i <inst> restore`,
then `end` again. With one instance (STOCK_INST = PROD_INST) the second release prints an error; harmless · c5h-a (EXE
4390913) · `[L]` · pan-coherence.md 5.14.1.
The landmark vis listener on the EXE's views list and its box, read only (lead-0673, 2026-11-24): on a claimed instance in
game (stock is enough: frontend prepare, launch, ingame, dismiss as above; hidden, guard on), optionally with drags beside it:
```
python -I -X utf8 server/evidence/0709/listread0709.py --pid <pid from cli.py status> [--samples 400] [--gap-ms 5]
python -I -X utf8 server/evidence/0709/drive0709.py --instance <inst> --marks <W>/marks.tsv --until-file <W>/never --max-s 40 --tag lr   # in the background, for a moving camera
```
Prints the module base (the EXE loads relocated; every VA is rebased), the channel, every node of the list (THE NODE: object
0xDB13D8, function 0x6025F0) and the system box against the snapshot box over the samples, with the count of distinct
view-0 boxes. Exit 0 when the node is found · about 2 s still, 25 s for 4000 samples · build 4390913 only · c5h-a ·
`[L]` · landmark-renderer.md 7.7.

### 4.21 I want stock against product pictures of an interface element on one hidden workstation instance (a garrisoned city's flag)
```
python -I tools/harness/pool.py claim --owner <t> --name <inst> --hours 1 --ticket <t> --note "<why> (MC-B #<grant>)"
cp "<inst root>/<inst>/Documents/My Games/Sid Meier's Civilization 5/ModdedSaves/single/C5H-VP8P-HUGE_0350.Civ5Save" "<same folder>/C5H-<t>-HUGE_0350.Civ5Save"
SAVE=C5H-<t>-HUGE_0350 N=3 bash server/evidence/0673/g0679.sh <inst> run stock      # the instance's own DLL, nothing laid
bash server/evidence/0673/g0679.sh <inst> prep                                      # lay.py prep + helper on + the reporter's [Renderer] set
SAVE=C5H-<t>-HUGE_0350 N=3 bash server/evidence/0673/g0679.sh <inst> run product
bash server/evidence/0673/g0679.sh <inst> end                                       # collect, restore by hash, verify --quick, leftovers, release
```
`run` prepares the save, launches hidden and frame-capped, dismisses, sets autoplay off, then for k = 1..N runs
`garrison_look.lua` (the k-th visible garrisoned city, the active player's first; UI.LookAt on the main thread) and takes a
full-size shot to `$W679/shots/<arm>-<k>.png` (default `C:/c5-64bit-work/0673/g0679`), then the safe stop. Env: `B`, `SH`
the product build (default 0709's allb/srv and acc-0691b's shell build), `W679`. About 4 min per arm on the huge save, 10 min
in all with prep and end · c5h-new-a, build 26577625 (0679, 2026-11-24) · `[L]` · city-renderer.md 20. Compare the same
crop of both arms; the world under the flag differs (the server draws it), the interface must not.
TRAP: a shot taken 8 s after the LookAt can catch a frame without the interface (stock, Memphis): take N >= 3 and
check each shot has its interface before comparing.

---------------------------------------------------------------------------------------------------------------------


### 4.22 I want an A/B of a server environment switch on a hidden workstation instance (same build, the switch per launch)
0689's keys + drags + the wide zoom-out, uncapped (0703, 2026-11-23, `[L]`, about 7 min a launch on Tiny):
```
python -I tools/harness/pool.py claim --owner <t> --name <inst> --hours 2 --ticket <id> --address <addr> --note "<what>"
python -I server/evidence/0615/4914/saves_snap.py snap --instance <inst> --work <W>/saves
W0703=<W> OWNER=<t> INST=<inst> B=<build_server --out> SH=<shell build> ARMS="0 1 0 1" LAST_START=HH:MM bash server/evidence/0703/ab0703_ws.sh   # background
python -I server/evidence/0615/4914/saves_snap.py restore --instance <inst> --work <W>/saves
python -I -X utf8 server/evidence/0703/ab0703.py --dir <W> --marks <W>/marks.tsv fit0-1 fit1-2 fit0-3 fit1-4 [--list-ms 5] [--json OUT]
```
Each launch is prep, one launch per arm with `--env C5_RENDER_BAKE_FIT=<arm>`, end (restore by hash + verify). Out:
`<W>/<label>.{render,composite,vpproxy}.log`, `.lockstep.csv`, `marks.tsv`; ab0703.py prints per arm and pooled wake and ready -
publish by class and input kind (terrain-bake-residency.md 8.4). TRAP `[L]`: a `shell_composite.lockstep.csv` left in the
instance's Logs by an earlier run makes `run` exit 4 after prep; move it aside (not delete) and start again with a NEW W (prep
refuses an existing work folder). TRAP `[L]`: `C5H-4773-TINY_0018` is only on c5h-new-a; elsewhere pass `SAVE=C5H-0167-TINY_0008`.
On the laptop (inside MC-B's laptop grant): `SHIP=<a folder with bin/, proxy/ and composite/> ARMS="0 1"
[CASES=keys,drag,wide] [REPEATS=1] LOG=<file> bash server/evidence/0703/laptop0703.sh` (tb.py submit --env per arm; `ARMS="0 1 0 1 0 1"`
for PERFORMANCE.md's interleaved series); `bin` = `<build_server out>/bin`, `proxy/` = `<out>/proxy/bin/CvGameCore_Expansion2.dll`,
`composite/` = `<shell build>/bin/shell_composite.dll`; dupcap first: `MSYS_NO_PATHCONV=1 python -I perf/quietlock/quietlock.py run
--who <t> --what dupcap -- cmd /c "tools\capture\build.cmd"` (its bin folder is git-ignored, created by the command).
A server.cfg key A/B (not an environment switch), the drags + wide hold + city view windows of 0713, with the units' job and
record-ahead numbers per window (0753, 2026-11-25; scripts `[C]`, the series itself `[I]` until it has run): workstation
`INST=c5h-new-a B=<build_server out> SH=<shell build> W=<new dir> [ARMS="0 1 1 0 0 1 1 0 0 1"] [LAST_START=HH:MM] [SMOKE=1]
bash server/evidence/0753/ws_series0753.sh all` (the arm is `render_record_ahead=<arm>` through `vpproxy.ini
server_cfg_extra`, issue 0307; each launch under `quietlock run --take`, `SMOKE=1` registers without the hold for a
functional check), then `python -I -X utf8 server/evidence/0753/mk_jobs0753.py W` and `python -I -X utf8
server/evidence/0753/series0753.py W/jobs` (per window: ready - publish p50/p90, the composite's wait, busy, the join wait,
job_ms, record / execute ms, the `units` / `draw` / `draw_end` stages; ABBA pairs with 95 % t intervals and the ticket's
bar line). Laptop: `SHIP=<bin/ with the x64 DLL the purity list is bound to, <bin>/proxy/CvGameCore_Expansion2.dll,
<bin>/composite/shell_composite.dll, purity.tsv> OUT=<dir> bash server/evidence/0753/laptop_series0753.sh` (job0753.py =
capture_job.py with the pack's purity.tsv beside the x64 DLL; all jobs submitted at once, then fetched), then
`series0753.py OUT`. The x64 DLL of beta 4's pack (4c5da20e, cand6) is the one its purity.tsv names; a server.exe of
another build of the same pin runs with it (0753's SHIP: cand6's bin with the branch's server.exe).

### 4.23 I want the EXE's side of an exact-lockstep frame (head / E / wait / tail, E against S, the model capture per present)
From one run's lockstep CSV and composite log (0715, 2026-11-23, `[L]`, about 5 s): `python -I -X utf8 shell/evidence/0715/split0715.py
--csv <Logs>/shell_composite.lockstep.csv --log <Logs>/shell_composite.log --marks <marks.tsv> [--json OUT]` · frame-cost-exe-side.md 1.
Stock-like against product arms with the UpdateViews probe, key-off and server-slowed arms, in a quiet hour (`[L]`): build with
`shell/evidence/0715/m1-diag.diff` applied (diagnostic only, never merged), then `bash shell/evidence/0715/m1arms.sh claim|prep|arms|end`
(12 arms about 60 min; `ARMS=` picks; `<W>/STOP` ends after the running arm), then `python -I -X utf8 shell/evidence/0715/an0715.py <W>`
· frame-cost-exe-side.md 2-3. Read-back speed of mapped D3D11 dynamic buffers on a machine: `shell/evidence/0715/mapread/build.cmd`
through `quietlock.py run`, then `mapread.exe 300` (on a test machine: `tb.py submit --headed --no-src --file <exe>=mr/mapread.exe --
"%TESTBED_BIN%/mr/mapread.exe" 300`) · frame-cost-exe-side.md 1.6.
The copy's parts after 0719 (tail read, direct maps, cached bytes) from launch folders' composite logs, no game (0757, 2026-11-25, `[L]`,
seconds): `python -I -X utf8 shell/evidence/0757/split0757.py <launch dir> ...`. Read speed of write-combined mapped memory by
instruction (memcpy, SSE2, SSE4.1 / AVX2 streaming loads) and a worker reading while the map is open: `shell/evidence/0757/tailread/build.cmd`
through `quietlock.py run` (`cmd //c "shell\\evidence\\0757\\tailread\\build.cmd"`), then `tailread.exe 300 [-1|<adapter index>] [<buffer KB>]`
(about 10 s; on a test machine `tb.py --host <H> submit --quiet --headed --no-src --expect-min 1 --timeout 300 --file <exe>=tr/tailread.exe --
"%TESTBED_BIN%/tr/tailread.exe" 300 <adapter>`; the output is in the job's `job.log`) · frame-cost-exe-side.md 7.
The same table on a release candidate with NO build (0754, 2026-11-25, `[L]`): the stock-like arm is the product
layout with `[Renderer] ServerRenderer = 0`, the stock config.ini, and the candidate's composite loaded by
`crashlogs\shell.helper` (path of a copy outside MODS, its ini `mode=passthrough camera=0`, taps and hooks off,
`lockstep_probe=1`): `bash shell/evidence/0754/ws0754.sh claim|begin|series|finish` (9 launches about 6 min each,
Latin square; `ORDER=` resumes), then `python -I -X utf8 shell/evidence/0754/an0754.py <W>`; the laptop at rest
`OUT=<F:...> bash shell/evidence/0754/series0754.sh`, then `an0754l.py <OUT> --stock5043 <5043 jobs>` ·
frame-cost-exe-side.md 6, `shell/evidence/0754/README.md`.

**The direct maps' streaming read (0878):**
```
unit_filter_host.exe --directread 300 [--tr-adapter N] --log <file>     # through quietlock.py run; about 10 s; lines DR / DK (protect, vq_ns) / DC (med_ns per kind and level)
HOSTB=<shell build bin> OUT=<dir> [HOST=laptop] [ADAPTERS="0 1"] bash perf/evidence/0878/bench0878.sh   # the same as quiet testbed jobs, one per adapter
W=C:/c5-64bit-work/<t> bash perf/evidence/0878/make_h1.sh             # a 0.1b5h1 tree + this branch's composite diff, built (h1's ring protocol)
SHIP=<dir> COMP=<h1 build>/bin/shell_composite.dll bash perf/evidence/0878/mkship0878.sh   # 0.1b5h1's payload by hash + that composite
SHIP=<dir> OUT=<dir> HOST=<laptop|oldpc> ARMS="D0 DA DA D0 ..." bash perf/evidence/0878/series0878.sh   # D0/DA/DL, N0/NA/NL (model_map_cache=0), V (verify)
python -I -X utf8 perf/evidence/0878/an0878.py <OUT> [<OUT> ...] [--json F]
```
The composite's switches (TEST ONLY, `[composite]` or `VPSHELL_MODEL_DIRECT_STREAM`): `0` memcpy everywhere, `all`
streaming loads on every direct map, `verify` (as all + compare: `direct_diff`), `sse41` / `avx2`; the counters
`map_direct_wc direct_kb direct_ms direct_read direct_vq direct_vkb direct_diff` in `modelfilter 1s:`; a player's report
shows `model_filter: direct maps: the first write-combined/uncached one: protect 0x...` when its driver hands out such
memory. TRAP `[L]`: `VirtualQuery` costs 1-42 us a call on the laptop; keep its answer per buffer (0878's first form, a
per-region cache emptied every second, still called it about 14 times a present). · 0878 (2026-11-28).

### 4.24 I want stock's own fights recorded frame by frame (laptop), and videos made from them (retimed variants)
```
python -I -X utf8 tools/testbed/tb.py --host laptop submit --headed --name "<t> fights stock" --timeout 3000 --expect-min 25 \
    --file <worktree>/tools/capture/bin/dupcap.exe=cap/dupcap.exe --file <worktree>/tools/harness/native/bin=native \
    --file <vp-dll-dev skill>/assets=frontend-assets --file <a TB-TINY_0008 copy>=saves/TB-TINY_0008.Civ5Save -- \
    "%TESTBED_PYTHON%" server/evidence/0785/fight_capture_job.py --save TB-TINY_0008 --uncapped --instance tb1 [--fights melee,ranged,...]
python -I -X utf8 tools/testbed/tb.py --host laptop fetch <JOB> --out F:/c5-64bit-work/<t>/<JOB> --all
python -X utf8 server/evidence/0785/make_videos_0785.py info  --cap <fetched>/out/cap
python -X utf8 server/evidence/0785/make_videos_0785.py sheet --cap <cap> --case melee --out <sheet.jpg> --from 0 --to 8 --step 0.25
python -X utf8 server/evidence/0785/make_videos_0785.py video --cap <cap> --cuts <cuts.json> --out <folder> [--variants stock,V1,V2,V3]
```
A headed testbed job on capture_job's prep, launch, dupcap and restore by SHA-256 (4.15): five fights spawned by Lua
on a save copy (melee, ranged, mounted, city, gunmelee), Quick Combat sent off, a listener for RunCombatSim /
EndCombatSim / the damage events; colour JPEG frames (`--reduce 1.6`), the full PNGs deleted on the machine. TRAP: the
laptop has no `TB-TINY_0008` in `%TESTBED_SAVES%` (job 20261125-231805-9f49: FileNotFoundError at the save copy,
restored): ship it as `saves/` (a copy is `C5H-3600-TINY_0008` of c5h-c, sha256 b2ceb663...). The video maker needs
plain `python` (OpenCV); the cut points come from the sheets by eye; MP4s to the owner's deliverables folder, never git ·
about 15-25 min a job · 0785 (2026-11-25) · [quick-combat-extra.md](../05-graphics-composition/quick-combat-extra.md) 8.
The prototype's offline fight lengths (trigger_scene with `--quick-rate R [--quick-skip-lineup]`, branch
`impl-0785-quick-combat` only): `python -I server/evidence/0785/quick_scenes_0785.py --exe <ts>/bin/trigger_scene.exe
--game <pure_vp install> --db F:/c5-64bit-work/0327/db/Civ5DebugDatabase.db --work <dir> --csv <csv>` through
`quietlock.py run` (120 runs about 14 min on a loaded workstation) · quick-combat-extra.md 9.

### 4.24a I want route S's fights live against stock with a product key, every displayed frame (laptop, VP 5.5)
```
SHIP=<folder: <ship>/bin/ (server.exe, the x64 DLL and its libraries), <ship>/proxy/CvGameCore_Expansion2.dll, <ship>/composite/shell_composite.dll> \
  OUT=F:/c5-64bit-work/<t>/lap ARMS=q1 bash server/evidence/0799/lap0799.sh arms      # ONE arm per call: stock | q1 | q0
python -I -X utf8 server/evidence/0799/an0799.py table --arm stock=<job dir> --arm q1=<job dir> --arm q0=<job dir> --json <json>
python -X utf8 server/evidence/0799/an0799.py video --arm "STOCK (no patch)"=<job dir> --arm "PATCH, QuickCombatAnimations = 1"=<job dir> \
  --arm "PATCH, QuickCombatAnimations = 0"=<job dir> --out <mp4 in the owner's deliverables folder>
```
Headed testbed jobs on tb1-55 (`TESTBED_SAVES=<root>/base/saves55`, save REL55-TINY_0008) of `server/evidence/0799/fights_0799.py`
(on 0785's fight capture): eight cases (melee, ranged, mounted charge, city, kill, two fights in a row on one unit, reforming
melee, an AI turn), the same save and order in every arm (the same DLL dice); arm q1 = the product with `[Extras]
EnableVisualAdditions = 1, QuickCombatAnimations = 1`, q0 the key at 0 (`--extras K=V,...` sets any `[Extras]` keys). Commit
first (the job runs HEAD). About 10-11 min a job, then 3-4 min of fetch (`--max-mb 0.5`, about 0.3 GB). `table` checks per
fight: Run -> End, the damage and death events against their fight's End, the holds (OwnerEnd / watchdog), the limit lines,
the quick combat log lines, and `hold_clock` (each hold's take and drop in vpproxy.log against RunCombatSim / EndCombatSim
on one clock). `video` needs plain `python` (OpenCV); the pictures are DIAGNOSTIC and never go into git.
TRAP: submit the next arm only after the previous job ended and was checked; never chain arms in one call (0799's chained
call submitted a stray job 1 s after a failed one). TRAP: a case set-up that reveals plots can meet a major civ; its
first-contact greeting silences the Lua channel and the harness stop refuses (rc 6, the game left running, nothing restored):
take a read-only grab first (`tb.py submit --headed ... -- "%TESTBED_PYTHON%" server/evidence/0799/unstick_0799.py --mode grab`),
then, on the coordinator's word only, `... unstick_0799.py --mode unstick --from-job <JOB>` (Escape while silent, the harness
stop, the product prep undone over the stuck job's work/cap, provision verify); `capture_job.py --repair` alone is the stock
arm's repair and leaves the proxy layout in place. TRAP: `tb.py fetch --include` on a running job downloads everything and
leaves a partial tar: fetch after the job ended. · 0799 impl-0799, 2026-11-27 · `[L]` ·
[quick-combat-extra.md](../05-graphics-composition/quick-combat-extra.md) 14.

### 4.24b I want stock's fight length for a chosen unit pairing on a workstation copy (Lua clock, patch off)
```
OWNER5156=<claim owner> bash server/evidence/0042/5156/drv5156.sh <inst> pre      # saves snapshot, vp55-ia DLL in by hash, save copy in
bash server/evidence/0042/5156/drv5156.sh <inst> launch ; ... ingame ; ... dismiss
cd server/evidence/0042/5156 && python -I -X utf8 s5156.py <inst> opts off && python -I -X utf8 s5156.py <inst> scene
python -I -X utf8 s5156.py <inst> case <LABEL> land|river|city <ATTACKER> <DEFENDER|-> [OWNER DMG DIR SHOTS]   # or: batch scout|sam|tank|ref
bash server/evidence/0042/5156/drv5156.sh <inst> stop ; ... post                  # DLL back by hash, saves restored, verify
python -I -X utf8 server/evidence/0042/5156/table5156.py                         # the table of cases/*.json
```
0557's melee driver with a direction filter (DIR 0-5 = attacker -> defender; city: city -> attacker): a fresh pair placed by
Lua, the attack as the interface's move order, RunCombatSim -> EndCombatSim by the Lua clock (12 s = the EXE's limit),
DIAGNOSTIC shots into Visual Checks. A VP 5.5 mods-form copy whose at-rest DLL is the release DLL (fd2fc01f); `pre`
refuses any other. TRAP: the scene's reveal brings popups (natural wonder, ruins, city-state greeting) over the shots;
no popup callback through the Lua channel: close them by `cli.py -i <inst> click X Y` on their Close button (positions
from a `cli.py shot`). About 15 min from launch to release on C: (load about 4 min) · 5156, 2026-12-03 · `[L]` on
c5h-55-c · [unit-combat-server.md](../05-graphics-composition/unit-combat-server.md) 18.79.

### 4.24c I want video and picture pairs of unit walks on the shipped release, an [Extras] key 0 against 1 (workstation copy)
```
export REPO5546=$(pwd -W) START5546=<SLOT START id>; D=server/evidence/5546/live5546.sh
bash $D claim; bash $D civcheck; bash $D backup; bash $D savesnap take; bash $D putsave; bash $D install   # 0.1b8h1 for VP 5.5.1
bash $D opts A0; bash $D launch <TAG>; bash $D walks <TAG> A0 --no-record --meet [--cases short,long,group]; bash $D stop; bash $D collect <TAG>
bash $D opts A1; ... the same with A1 ...
python -I -X utf8 server/evidence/5546/walk5546.py record --instance c5h-551-a --out <live>/walks-<TAG> --arm A0|A1 --cases <c>
python -X utf8 server/evidence/5546/vid5546.py video --a0 <walks A0> --a1 <walks A1> --case <c> --crop 0.1,0.1,0.9,0.88 --gif <out>.webp [--mp4 <out>.mp4]
python -X utf8 server/evidence/5546/vid5546.py sheet ... --out <sheet>.jpg --times 0,0.15,...
python -I -X utf8 server/evidence/5546/feed5546.py record --out <out dir> --live <live> --pairs short=<A0 tag>:<A1 tag>,...
bash $D optsback; bash $D remove; bash $D savesnap check; bash $D rmsave; bash $D verify; bash $D release
```
Each walk out is a PrintWindow series back to back (about 14 a second; a capture kept only when not flat and the top bar is
there), each walk back a series of back-buffer dumps (the stills). Videos as animated WebP: the feed takes no MP4, and a
GIF of this footage is 28-33 MB. TRAPS `[L]`: a selected unit's move order pans the camera after it (the units stay
unselected, orders by PushMission); `MISSION_MOVE_TO` plans turns by the maximum moves (a long walk needs +move
promotions); a walk into a city-state's sight opens its first-contact popup (`--meet` meets them silently first); one
`walks` per launch for a clean pair (the placement is deterministic only from a fresh load). About 4 min a launch ·
5546, 2026-12-13 · [extras-units.md](../05-graphics-composition/extras-units.md) "5546".

### 4.25 I want a player's save with the player's extra mods on a hidden instance, small drags in an AI turn, and the model frames the server lacks (per frame)
```
bash server/evidence/0788/rep0788.sh claim                                     # INST (c5h-a), W (C:/c5-64bit-work/0788/ws: use your own)
SAVE_SRC=<copy on F: with SHA256.txt beside it> SAVE=<own name> bash server/evidence/0788/rep0788.sh begin
KEEP_DIFF=1 bash server/evidence/0788/mods0788.sh add                          # the player's extra mods (SRC=<the MC's copy>) into the instance's own MODS
PTAG=<a> B=<layout with bin/ and proxy/bin/> bash server/evidence/0788/rep0788.sh prep
C5_DIAG_0788=1 C5_DIAG_0788_MIN=10 PTAG=<a> SAVE=<own name> MODS="cp,vp,eui,<substrings of the extra mods>" LAUNCHOPT=--timing PRE_S=30 MAX_S=180 \
    bash server/evidence/0788/rep0788.sh run <TAG>                             # in the background; logs to W/<TAG>/
grep "diag0788: frame" <W>/<TAG>/render.log                                   # frames with >= MIN missing instances, by cause
bash server/evidence/0788/mods0788.sh remove ; bash server/evidence/0788/rep0788.sh end
```
A save made with mods whose `AffectsSavedGames` is 0 loads only with them (else the server's `save mods: ... game data
mismatch` and exit 3: `../03-dll-engine-boundary/save-mod-mismatch.md`); workers never read the player's folders, the MC
copies them. The `diag0788` lines need a server built with `server/evidence/0788/diag0788.diff` applied (diagnostic only,
never merged; runbook 1.2 in a scratch worktree), `C5_DIAG_0788=1` reaches server.exe through the launch's environment.
TRAPS `[L]`: the scene recorder on a late huge save stalls the load past `lockstep_hung_ms` (30 s: the game ends, exit 3) and
ends its span at the end turn (a redraw of one frame id), so it cannot record an AI turn; the human-turn poll of
`drive0788.py --until-human` (Lua `IsTurnActive`) once ended after 9 s (`UNTIL_HUMAN=0` drags for MAX_S). A launch with
load about 2.5-3 min, an AI turn of the 0788 save 25-45 s · 0788 impl-0788 (2026-11-26, c5h-a, EXE 4390913) · `[L]` ·
[lategame-model-flash.md](../05-graphics-composition/lategame-model-flash.md) 2.
### 4.26 I want the model store's rule replayed offline, its counters read, or a 5.4.8 layout with a branch's model server
```
python -I server/evidence/0789/store_sim.py <bundle with modeltap/> [--mode store|keep|none] [--refute K] [--cut N] [--flip N]   # holes and ghosts per tap pair; --cut N: every Nth tap empty, --flip N: every Nth tap without 30 % of its draws
python -I server/evidence/0789/storelines.py <render.log> [--all]           # the 'models store:' lines: per-second deltas, the seconds the residual-flash counter 'missed' rose, totals
python -I server/evidence/0789/modelsstage.py <render.log> [<render.log> ...]   # the 'pass 1s' models stage (max/mean ms per second), runs side by side: an indication on a shared machine
OUT=<dir on F:> bash server/evidence/0789/sizes.sh                          # sizeof the store's entry types (clang-cl x64), for the memory ceiling
bash server/evidence/0789/src548c.sh                                        # unpack 482ce16 + the branch's model files into C:/c5-64bit-work/0789/src548 (T, D in the script)
bash server/evidence/0789/mklayout0789.sh build                             # build_server.py --no-proxy from src548 on the 0.1b pins
bash server/evidence/0789/mklayout0789.sh layout                            # cand7's 5.4.8 layout with that server.exe/.pdb
bash server/evidence/0789/live0789.sh claim|begin|prep|run|end              # the live pass (0788's rep0788.sh phases, 4.25) with that layout; mods0789.sh as mods0788.sh
```
The offline replay uses the keys seen DROPPED in place of the published identity sets (a bundle has none): it differs
from live only in hand-over frames. The live pass compares arms by server.cfg `render_models_store=0|1` on the same save
and drive; `missed` counts the owner's flash in the server, `known` what the store held · 0789 impl-0789 (2026-11-26,
c5h-c, EXE 4390913) · `[C]` offline, `[L]` live · [model-store.md](../05-graphics-composition/model-store.md) 2, 4.

**The same with entries of the geometry section freed (ticket 0791, 2026-11-26/27, `[L]`):**
```
bash server/evidence/0791/src548_0791.sh <main commit the branch started from>   # 482ce16 + 0789's live model files (ca051aba8) + the branch's diff, into C:/c5-64bit-work/0791/src548
#   patch -F3 applies hunks to wrong places without a reject: grep the branch's ticket number in the tree and move each hunk by hand
bash server/evidence/0791/mklayout0791.sh build ; bash server/evidence/0791/mklayout0791.sh layout   # out and layout on F: (481 s)
INST=c5h-c bash server/evidence/0791/live0791.sh claim ; INST=c5h-c KEEP_DIFF=1 bash server/evidence/0791/mods0791.sh add ; INST=c5h-c bash server/evidence/0791/live0791.sh begin
INST=c5h-c GEOMKB=1024 bash server/evidence/0791/live0791.sh prep               # model_geom_kb in the laid composite ini: the LRU frees the meshes out of view
MODS="<the save's nine mods by exact name>" INST=c5h-c EXTRA=render_models_geom_keep_mb=0|256 TOUR=1 ROUNDS=2 DWELL=4 MAX_S=60 \
    bash server/evidence/0791/live0791.sh run <TAG>                             # in the background, about 10 min an arm
python -I -X utf8 server/evidence/0791/read0791.py <W>/<TAG> ...                # the step E counters per arm
INST=c5h-c bash server/evidence/0791/mods0791.sh remove ; INST=c5h-c bash server/evidence/0791/live0791.sh end
```
TRAPS `[L]`: with `MODS` left at cp,vp,eui the T305 copy does not load (`save mods: ... game data mismatch`, exit 3 after
about 50 s, no box): name the nine mods 0789's working arms enabled (ids in its live0789.log `modsToEnable`), resolved to
names from the instance's MODS (never written into git). Never edit `live0791.sh` while an arm runs it: bash reads the
script as it goes and ran fragments of the `end` phase (an `r: unbound variable` stop; nothing was restored or deleted).
TaskStop on the run's wrapper does not stop the bash under it (two drivers on one game, arm k0 / k0b). `tour0791.py` moves
the camera by Lua (`UI.LookAt`), a diagnostic driver · 0791 impl-0791 · [city-renderer.md](../05-graphics-composition/city-renderer.md) 13.12.
### 4.27 I want stock against product pictures of bridges at river crossings
```
python -I tools/harness/pool.py claim --owner <t> --name <inst> --hours 2 --ticket <t> --note "0806 bridges"   # a hidden game instance (D226)
cp <the huge T350 save> <instance's saves>/C5H-<t>-HUGE_0350.Civ5Save        # a copy with its own name, never the owner's save
bash server/evidence/0806/b0806.sh <instance> run stock                     # then: prep; run product; opts Section.Key=V; run <label>; collect <label>; end
python -I -X utf8 server/evidence/0806/cmp0806.py <W>/shots <out> stock product roads   # joins per crossing, side by side
```
About 4 min per arm. A stock picture is no reference for one bridge: the EXE lays routes and bends bridges at random per
session, so compare joins within one session; one arm's shot may come back grey (a capture artefact, take it again) · 0806
impl-0806 (2026-11-26, c5h-new-a, EXE 4390913) · `[L]` · [city-renderer.md](../05-graphics-composition/city-renderer.md) 13.11.

### 4.28 I want a live bridge check of RoadLayout on main's build
```
python -I tools/harness/pool.py claim --owner <t> --name <inst> --hours 2 --ticket <t> --note "bridges"   # a mods55 instance (c5h-55-*)
cp <instance saves>/VP55-HUGE_0350-B.Civ5Save <instance saves>/C5H-<t>-HUGE_0350.Civ5Save   # a copy with its own name
bash server/evidence/0808/b0808.sh <inst> prep                              # then: run base; opts Extras.EnableVisualAdditions=1 Extras.RoadLayout=1;
                                                                            # N=10 ... run roads; collect roads; end
```
About 8 min per arm. Main's server build carries the VP 5.5 DLL: a mods548 instance stops in 10 s on
`CvDatabaseUtility.cpp:350`. TRAPS: build `tools/harness/native` first in a fresh worktree; a launch that dies leaves the
front end patched: `python -I tools/harness/frontend.py -i <inst> restore` before the lay restore (else exit 7); a driver
still looping on a dead instance interleaves its lines into the same log · 0808 impl-0808 (2026-11-26, c5h-55-c, EXE
26577625) · `[L]` · [extras.md](../05-graphics-composition/extras.md) X0.2.

### 4.29 I want the census of the units' model-effect props (the Effect triggers of the non-fight clips that draw an FX model)
```
python -I tools/harness/pool.py claim --owner <t> --name <inst> --hours 1 --ticket <t> --profile mods55 --note "read-only census"
cp "<instance>/Documents/My Games/Sid Meier's Civilization 5/cache/Civ5DebugDatabase.db" C:/c5-64bit-work/<t>/db.db
python -I server/evidence/0795/census_walk_fx.py "$PWD" <instance>/install "<instance>/Documents/My Games/Sid Meier's Civilization 5/MODS" \
    F:/c5-64bit-work/0374/4402/dups/dups.csv C:/c5-64bit-work/<t>/db.db --tsv C:/c5-64bit-work/<t>/census.tsv > C:/c5-64bit-work/<t>/census.txt
python -I tools/harness/pool.py release --owner <t> <inst>
```
Reads only (no launch). Needs a database copy the instance's game wrote (its cache). About 2 min (it reads each clip's
`.gr2` for its length). Output: per VisEffect name its clips, bones, lasting or one-shot and the unit art defines; then
one line per trigger (ec, bone, time, duration, clip length); "several copies" lines name a file whose chosen copy came
from the dups file (fpkscan's of the 5.4.8 install). Run it through a script file in a worktree-isolated agent (the
command names the repository path) · 0795 impl-0795 (2026-11-26, c5h-c mods548 and c5h-55-c mods55: the same 12
names) · `[L]` · [unit-server-scene.md](../05-graphics-composition/unit-server-scene.md) 19.16.

### 4.30 I want pictures of the city-connection looks (RoadConnectionLook / RailConnectionLook), offline and live
Offline sheets (nine pictures per case: stock, no connection look, values 0-6), DIAGNOSTIC, into Visual Checks:
```
python -I perf/quietlock/quietlock.py run --who <t> --what "previews" -- python -I render/evidence/0807/previews.py \
    --roadgen <render/build.py build dir>/tests/extras/c5r_roadgen.exe --sceneshot <build_sceneshot.py out>/bin/sceneshot.exe \
    --install "<a pure_vp install outside the pool (the asset root's asset-root.txt names it)>" \
    --mods "C:/c5-64bit-work/scene-asset-root/mods548-vt/Documents/My Games/Sid Meier's Civilization 5/MODS" \
    --work F:/c5-64bit-work/<t> --record [--resume]
```
Needs `c5r_roadgen` (`render/build.py --config Release --target c5r_roadgen --build-dir <dir>`), the 5.4.8 huge bundle in
`F:/c5-64bit-work/scene-library/archive-huge-before-4888/` and 4930's city dump; about 2.5 min per sceneshot on the huge
bundle, 27 shots (3 cases x 9) about 65 min; sheets in `<work>/previews/` · 0807 impl-0807 (2026-11-27) · `[L]`.
Live (the product with the compositor, lay.py; DIAGNOSTIC; MC-B's instance grant on a mods55 instance first):
```
python -I tools/harness/pool.py claim --owner <t> --name <inst> --hours 3 --ticket <t> --note "0807 connection looks"
cp F:/c5-64bit-work/0771/saves/VP55-HUGE_0350-B.Civ5Save "<instance>/Documents/My Games/Sid Meier's Civilization 5/Saves/single/C5H-0807-HUGE_0350.Civ5Save"   # 87fbdfec..., a copy with its own name
B=<build_server.py --out> SH=<shell build> bash render/evidence/0807/live0807.sh <inst>          # prep, base, look0..look6, end
```
`render/evidence/0807/c0807.sh` is 0808's driver (4.28) with `conn_look.lua` (counts by kind and connection set, then
three deterministic camera centres: most railroad connections, most road connections, both). Some arms only:
`W807=<a new work folder> LOOKS="3 4 6" SUFFIX=-r2 bash render/evidence/0807/live0807.sh <inst>` (prep, those arms, end).
Contact sheets: `python -I render/evidence/0807/livesheet.py --shots <W807>/shots --out <dir> --counts <W807>/counts-base.txt
--record`. About 6 min per arm on a C: instance (c5h-55-c), about 12 min on F: (c5h-55-a); one capture of 27 came back flat
grey (runbook 4.27's artefact: retake it) · 0807 impl-0807 (2026-11-27) · `[L]` · [extras.md](../05-graphics-composition/extras.md) X3.13.
### 4.31 I want the landmark cull box's live check (a 5.4.8 layout with a branch's server AND composite, landmark_box A/B)
```
git diff HEAD -- <the branch's changed server, render tap, shell and exebuild files> > <work>/0792-548.patch   # tracked files; new files are copied whole
cp -r C:/c5-64bit-work/0791/src548 <work>/src548   # 0791's 5.4.8 tree (482ce16 + 0789/0791's model files); SRC, PATCHF, OUT, SHB, LAYOUT of the script name the folders
bash server/evidence/0792/mklayout0792.sh src ; bash server/evidence/0792/mklayout0792.sh tables   # patch -F3 (check the fuzzed hunks), the tree's own local tables
bash server/evidence/0792/mklayout0792.sh build ; bash server/evidence/0792/mklayout0792.sh layout # build_server --no-proxy (0.1b pins, no LTO) + the tree's shell build; cand7 + both
INST=<inst> bash server/evidence/0792/live0792.sh claim ; INST=<inst> bash server/evidence/0792/live0792.sh begin ; INST=<inst> bash server/evidence/0792/live0792.sh prep
INST=<inst> LBOX=1|0 [ENVX=C5_RENDER_MODELS_EXACT_BOX=0] TOUR=1 ROUNDS=2 DWELL=3 DRAG_S=40 bash server/evidence/0792/live0792.sh run <TAG>   # background
python -I -X utf8 server/evidence/0792/read0792.py C:/c5-64bit-work/<t>/ws/<TAG> ...   # landmark_box lines, the store line's box part, missed (landmarks) per second
INST=<inst> bash server/evidence/0792/live0792.sh end
```
`live0792.sh prep` sets `ServerCities = 1` and `ServerLandmarks = 1` in the instance's VP64Options.ini (in lay.py's backup,
restored by hash): the box acts only while the server draws the landmark class. The save is a copy of the instance's own
`C5H-VP8P-HUGE_0350` (stock VP mods). TRAP `[L]` 2026-11-27: on a saturated F: (MC-B #18778, #18829) the 5.4.8 server build
took 1,978 s and the tree's shell build (its own c5render) about 25 min; put `<work>` on C: (the layout is 242 MB) · 0792
impl-0792 (2026-11-27) · `[C]` (scripts written; the live result in
[landmark-renderer.md](../05-graphics-composition/landmark-renderer.md) 7.7.2).
The same check on the PRODUCT layout of a branch on VP 5.5 (a mods55 instance; no 5.4.8 tree, no patch): build the
branch's server and shell (1.2 with `keep/pins-5.5`, 1.5), then from the worktree root
```
bash server/evidence/0792/smoke55_0792.sh claim ; bash server/evidence/0792/smoke55_0792.sh begin ; bash server/evidence/0792/smoke55_0792.sh prep
LBOX=1|0 bash server/evidence/0792/smoke55_0792.sh run <TAG>    # background; ~7.5 min a launch on the VP55 huge T350 copy
python -I -X utf8 server/evidence/0792/read0792.py <W>/<TAG> ; python -I -X utf8 server/evidence/0792/window0792.py <W>/<TAG> HH:MM:SS HH:MM:SS
bash server/evidence/0792/smoke55_0792.sh end                   # collect, restore by hash, save copy out by hash, verify, release
```
Env `INST` (c5h-55-c), `W` (`C:/c5-64bit-work/0792b/ws`), `B`/`SH` (the build_server `--out` and shell build folders); `prep`
lays lay.py's product layout with the beta's `[Renderer]` set; `run` drives settle, key pans, wheel zooms, 0791's tour and
0789's drags with ten Visual Checks pictures (DIAGNOSTIC). The phase times for `window0792.py` are the `==` lines of
`<W>/smoke55.log` · 0792 successor (2026-11-27 20:43-20:57, two launches, server 143 s, shell about 4 min) · `[L]`.
### 4.32 I want R5's rule for CPU-built records checked live (a small geometry section, the old rule against the fix)
From the worktree root (Git Bash), inside a grant, after `allb0845.sh 2` built `F:/c5-64bit-work/0845/allb/{srv,shell}`
(or name your own with `B=`/`SH=`/`W=`):
```
bash server/evidence/0845/live0845.sh claim ; bash server/evidence/0845/live0845.sh begin ; bash server/evidence/0845/live0845.sh prep
ARM=old bash server/evidence/0845/live0845.sh run old1    # background; the server's environment gets C5_RENDER_MODELS_R5_CPU_PASSED=1
ARM=fix bash server/evidence/0845/live0845.sh run fix1    # background; the default rule
python -I -X utf8 server/evidence/0845/read0845.py <W>/old1 <W>/fix1   # r5cpu skipped/drawn/holes, cpu_nogeom, missed, nogeom_dropped, hold lines
bash server/evidence/0845/live0845.sh end                 # collect, restore by hash, save copy out by hash, verify, release
```
`prep` = 0792's smoke55 prep plus `model_geom_kb=1024` in the instance's shell_composite.ini (0791's small section: the
LRU frees the CPU-built meshes out of view); `run` = settle, key pans, wheel zooms, 0791's tour (`ROUNDS` 2, `DWELL` 3 s),
0789's drags (`DRAG_S` 60). `C5_RENDER_MODELS_R5_CPU_PASSED=1` is a DIAGNOSTIC environment switch of the server (no config
or options key): R5's old rule for CPU-built records, LOUD at the layer's open. The every-frame flash check (flash0790)
cannot record a hidden workstation instance (dupcap, 4.15's flash0790 notes): the missing-model check here is the server's counters.
Every builder of `srv_model_layer_c5r.cpp` / `srv_model_r5.h` and the models tests: `bash server/evidence/0845/allb0845.sh
1|2|2b|3|4` (1 run_all render-host + scene bundle, 2 server + shell + models normal/ASan, 2b sceneshot --smoke, 3 rule A,
4 ASan render-host; build trees on F:). The models case on the old rule: `bash server/evidence/0845/before0845.sh <commit>
C:/c5-64bit-work/<t>/before` (exit 0 = old FAILS, fix PASSES; about 2 min) · 0845 impl-0845 (2026-11-27) · `[L]`.

### 4.33 I want a player's diagnostic report (no failure: a wrong picture, a stutter), or to make one myself
The player: close the game, double-click `vp64helper.exe` in the patch's folder (`MODS\(1) Community Patch`) and answer
Yes. From a console in that folder (the player); an agent, on a test instance or any copy, ALWAYS names the files
(ticket 5198: a copy's helper refuses the default Documents paths with exit 6; never run a copy's helper without them):
```
vp64helper.exe report --config <My Games>/config.ini --options <patch folder>/vpproxy.ini --vp64-options <My Games>/VP64Options.ini [--no-ui]
python -I proxy/tools/test_vp64helper.py --scratch C:/c5-64bit-work/<t>/helper [--asan]   # its tests (report_cases); 517/517 with --asan in under 2 min
```
The helper's suite (every popup stage, 873/873 with `--asan` in about 2 min on 2026-12-08, ticket 5371): leave
`--outside` at its default, the system temp folder; a folder under `C:/c5-64bit-work` is a copy tree, where the copy
cases refuse the installed layouts `[I]` from the suite's docstring, and a folder that does not exist ends the suite at
its start (FileNotFoundError) `[L]`.
Best with the game closed (a running game's logs are taken as they stand, without the end-of-process totals) · seconds ·
`<My Games>\VP64\reports\<yyyymmdd-hhmmss>-diagnostic\` and `<that folder>.zip` (stored, the same files), Explorer opens
with the zip selected (`--no-ui`: the line `open: explorer /select,<zip>`, nothing opened); exit 0, 1 not written, 2
usage · 0861 (2026-11-28) · `[L]` (the test suite, `--no-ui`; the double-click's message boxes `NOT VERIFIED`, no
window on the workstation) · [diagnostic-report.md](diagnostic-report.md). On a test instance give `--config` (the
instance's config.ini), `--options` and `--vp64-options`. Corrected 2026-12-04 (ticket 5198; replaced "or copy the
helper into the instance's patch folder: the defaults are found from the helper's own folder and Documents
(C5_DOCUMENTS honoured)"): a helper under c5-instances, c5-64bit-work or c5-testbed, or anywhere but the installed
patch's folder, refuses the default Documents paths (C5_DOCUMENTS included) with exit 6 and one `refused:` line
(installer-notes.md 9). `tools/harness/tests/test_safety_helper_paths.py` fails on any call in the repository, and on
any code line here, that runs the helper without them.

### 4.33b I want a player's bug report zip (logs, saves, game logs in one zip), or to make one myself
The player: close the game, then the Start-menu entry "Vox Populi 64-bit patch - make a bug report", a double-click on
`vp64helper.exe` in the patch's folder, or the error popup's "Make bug report zip"; answer Yes (a second box asks for the
crash dumps, default No). An agent, on a test instance or any copy, ALWAYS names the files (5198, as 4.33):
```
vp64helper.exe bundle --config <My Games>/config.ini --options <patch folder>/vpproxy.ini --vp64-options <My Games>/VP64Options.ini [--with-dumps] [--max-mb N] [--report <error report folder>] [--no-ui]
python -I perf/quietlock/quietlock.py run --who <you> --what "test_vp64helper" -- python -I -X utf8 proxy/tools/test_vp64helper.py --scratch C:/c5-64bit-work/<t>/helper [--asan]   # bundle and bundleunit cases
```
Seconds (a 12 MB log deflates in well under a second) · `<My Games>\VP64\reports\<yyyymmdd-hhmmss>-bugreport.zip`
(report.txt first; under 24,000,000 bytes by default), Explorer opens with it selected (`--no-ui`: the line `open:
explorer /select,<zip>`); exit 0 (also "not made" when the player said no), 1 not written, 2 usage, 6 a copy without
paths · 5456 impl-5456 (2026-12-10) · `[C]` offline suite; a live bundle of a real game `NOT VERIFIED` yet ·
[bug-report-bundle.md](bug-report-bundle.md) section 4. The suite's build needs zlib 1.3.1 in the deps cache
(`python -I tools/x64-dll/thirdparty.py zlib-helper`, deps/third-party.lock `[zlib-helper]`). Under `--no-ui` the boxes
print `box: ...` and take their defaults; the test seam `VP64HELPER_TEST_ANSWERS=yes,no` answers them in order.

### 4.33c I want to know why a player's save does not load (save-mods, "Save data hash mismatch"), without their mods

(5490, 2026-12-11, `[C]`/`[L]` offline, no game; research `../03-dll-engine-boundary/save-mod-mismatch.md` 9.) The
player's VP64 run-folder zip carries the engine database of the failing session (`db/Civ5DebugDatabase.1.db`); the
save carries the hash of the database it was written with (body offset 4).
```
python -I -X utf8 server/tools/civ5save.py unpack SAVE OUT/s            # OUT/s.body.bin; bytes 4..19 = the save's game data hash
python -I server/evidence/5490/gamehash.py <db>                         # the DLL's game data hash of a database (seconds)
python -I server/evidence/5490/tablediff.py <player db> <release db>    # the hashed tables that differ (mods, newer VP data)
python -I server/evidence/5490/combos.py <player db> <release db> <the save's hash>   # which mod effects give the save's hash
python -I server/evidence/5490/dropsearch.py <player db> <the save's hash>            # every single-row removal and tail
bash server/evidence/5490/offline_arm.sh <arm> <turns>                  # the player's save in the release's own server,
                                                                        # direct mode, with C:/c5-64bit-work/5490/db/<arm>.db
```
`gamehash.py` gave exactly the DLL's logged hash from fork #81's database; the release databases of VP 5.5 and 5.5.1
(CP + VP + EUI) all give `0x7a94aee6-...`. `combos.py`'s effects are the ones `tablediff.py` printed for #81; edit
`EFFECTS` for another player. The offline load needs the release's bin (beta 8 m43: `F:/c5-64bit-work/5381/take/m43/
inter/build/x64-22a12e2b-m43/bin`, x64 DLL 4973efca..., VP64Server.exe da4ba8db..., copied, never run in place) and
`C5_RELEASE=Release-5.5.1` (its game folder); each arm 3-21 s (a 43-civ huge turn-615 save, one AI turn 16.9 s),
through `quietlock.py run`, a plain GAP on 0136. Read `server.log`: `used up exactly` = loaded, `save mods: LOUD` +
`EXCEPTION` = the misread.

### 4.34 I want frame rate at rest, VSync on against off (oldpc's visible window), and stock against an installed beta (hidden workstation instance)
oldpc, quiet headed jobs on the VP 5.5 copy, one at a time (0686 m1440, impl-0686m, 2026-11-28, `[L]`):
```
SHIP=C:/c5-64bit-work/<t>/ship bash perf/evidence/0686/m1440/mkship_m1440.sh            # a release's payload/std -> bin/ proxy/ composite/ purity.tsv, by hash
SHIP=<ship> OUT=C:/c5-64bit-work/<t>/oldpc ARMS="S1 S0 P1 P0 P0 P1 S0 S1 ..." bash perf/evidence/0686/m1440/series_m1440.sh   # background
python -I -X utf8 perf/evidence/0686/m1440/an_m1440.py <OUT> [--json F]                 # per arm: fps, refresh-multiple shares, head/E/wait/tail, Present call, S by stage, ring
```
S = stock, P = product (`--arm idle`), C = product with `ring_sync=cpu`; the digit is `WaitForVSync`. The job
(`job_m1440.py`) writes the options menu's High keys + `WaitForVSync` after the prep's backup (restored by SHA-256), the
display mode and HAGS (read only) into `out/m1440.json`; about 5.5 min a job on the huge 5.5 save; stops at a failed job.
Workstation, one hidden instance, the release installer laid and removed per product launch (MC-B's grant first):
```
export ROOT=$(cygpath -m "$USERPROFILE")/c5-instances INST=c5h-55-c     # W=C:/c5-64bit-work/<t>/ws (edit SAVE_*_SRC, WHO for another ticket)
bash perf/evidence/0686/m1440/ws_m1440.sh claim|begin|series|finish   # series in the background; W/STOP, W/DEADLINE
python -I -X utf8 perf/evidence/0686/m1440/an_ws_m1440.py <W> [--json F]
python -I -X utf8 server/evidence/0748/an0748.py --arm stock=<W>/SH1,... --arm product=<W>/PH2,...   # the drags' new pictures a second
```
About 6 min a launch (huge load 2.5 min); the product launch puts the player's release DLL in first (the installer
refuses the -ia DLL) and the -ia DLL back after the removal; tree diff after every removal.
TRAPS `[L]`: (1) `perf/evidence/5043/job5043.py` (and 0754's job on it) fails at the launch since 0788 with
"'Namespace' object has no attribute 'mods'": `job_m1440.py` sets capture_job's defaults (`mods=cp,vp,eui`, ...);
(2) on oldpc the job Python (3.8.5) gives `time.perf_counter()` from its own start, not QPC / 10^7, so a window's
`t0`/`t1` in result5043.json do not match the lockstep CSV's QPC; `an_m1440.py` maps the window's epoch `e0`/`e1`
through the composite log's `qpc_now=` lines (the laptop's 3.12 is QPC-based, as an0754l.py assumed) ·
[frame-rate-1440p-vsync.md](../08-performance/frame-rate-1440p-vsync.md).
The product's head and tail split by part (hook + Present, return -> UpdateViews, take, after, the publication) (0876,
2026-11-28, `[L]`):
```
python -I -X utf8 perf/evidence/0876/an0876.py <testbed job folders with out/run/shell_composite.{lockstep,lsprobe}.csv | ws_m1440.sh launch folders> [--json F]
SHIP=<mkship_m1440.sh folder> OUT=<new folder> [ARMS="P N N P P N"] [N0=n] bash perf/evidence/0876/series0876.sh   # oldpc, about 5 min a job
```
Arms P (the shipped ini) and N (taps off, diagnostic). TRAPS `[L]`: `overlay_tap=0` ends the game on purpose (server-fatal
render-fog), and capture_job then polls the closed game for 1500 s; beta 5's shipped ini has no `landmark_box` line. A fresh
worktree needs `tools/harness/native/build.bat` first (1 min, through `quietlock.py run`) · 0876 ·
`perf/evidence/0876/README.md` section 9.

### 4.35 I want the post-load bake-ahead against the slack between cameras, or a server switch A/B on an installed beta (laptop)
Read only, from any product run folder (render.log + shell_composite.log; 0867's jobs, a player's report) (0882,
2026-11-28, `[L]`):
```
python -I -X utf8 perf/evidence/0882/step0_0882.py <arm folder> [--from-meas] [--quiet] [--json F] [--tsv F]   # per second from the first drawn frame: E, Df, idle, slack, yields
sh perf/evidence/0882/step0_all.sh [OUTDIR]                       # every product launch of 0867's fetched laptop jobs (F:/c5-64bit-work/0867/*)
python -I -X utf8 perf/evidence/0882/steps_0882.py <render.log> ...  # the bake kinds' step times (pipeline steps 1s) during the bake-ahead
```
A few seconds each. Product-only laptop jobs on beta 5 laid by its installer (0867's job without its stock arm), the
server's environment per arm (MC-B's grant first):
```
ARMS="f0p0 f2p1:C5_RENDER_BAKE_FIT=2,C5_RENDER_PREP_AHEAD=1 ..." OUT=F:/c5-64bit-work/<t>/laptop-env [SAVE=VP55-HUGE_0350-B] [INSTALLER=<.exe>] bash perf/evidence/0882/series0882.sh   # background; OUT/STOP between jobs
python -I -X utf8 perf/evidence/0882/ab0882.py <OUT> [...] [--json F] [--tsv F]   # per arm: early / rest / pan ms, early - rest, the bake-ahead's end, fit and prep totals, gray in the pan
```
About 7 min a job on the Huge T350 save with `--early-s 30 --settle 90` (the default JOBARGS); the env reaches server.exe
through the EXE and the proxy (render.log's init lines name the modes). The server's switches on main since 0882:
`C5_RENDER_POST_LOAD_FIT` (0 off, 1 the default: the bake-ahead fitted between cameras with prep ahead, 2 the fit
only; TEST ONLY) · [terrain-bake-residency.md](../05-graphics-composition/terrain-bake-residency.md) 10. TRAP `[L]`:
never `ticketq.py wait --for dispatcher-B` from an implementer: a wait takes the entry from the dispatcher's own wait
(0882 took one, 2026-11-28 19:46); read threads with `ticketq.py show` (`perf/evidence/0882/thread0882.py <since id>`).
0867's own commands (one stock + beta 5 pair a job, `series0867.sh`, `an0867.py`) are in
[frame-rate-triage.md](../08-performance/frame-rate-triage.md) 11.

### 4.36 I want the server's units stage against the units drawn, split by part, or an A/B of two server.exe builds (oldpc, installed beta)
From a worktree with the harness built (section 0), the beta installer and VP 5.5's own DLL at the defaults of
`series0909.sh` (or `INSTALLER=`, `PLAYER_DLL=`), one quiet headed testbed job at a time, each fetched:
```
OUT=F:/c5-64bit-work/<t>/setA CASES="HI-0771-LC21B55-T200:sp HI-0771-LC21B55-T200:ps ..." bash perf/evidence/0909/series0909.sh
SERVER_EXE=<server.exe> OUT=F:/c5-64bit-work/<t>/setB [ORDER="auto fj0 fj1 fj1 fj0 auto"] bash perf/evidence/0909/setb0909.sh
EXE_A=<base server.exe> EXE_B=<other server.exe> OUT=F:/c5-64bit-work/<t>/ab [NAME_A=.. NAME_B=..] bash perf/evidence/0909/ab0909.sh
python -I -X utf8 perf/evidence/0909/an0909.py <OUT> --tsv <OUT>.tsv --json <OUT>.json     # per window and arm, means and 95 % CI
python -I -X utf8 perf/evidence/0909/sum0909.py <OUT>.tsv [--cols units_ms,job_ms,...]     # every column, mean sd and CI
```
A job (`job0909.py`) is stock and/or the installer-laid product on tb1-55 (the save `HI-0771-LC21B55-T200`, 1920 x 1080,
vsync off, uncapped): windows `rest` and `pan` (30 s each) at the load's view after 60 s, then `rest_d` and `pan_d` at the
most units-dense view the active team sees; with `--server-exe` the installed server.exe is swapped and put back by
SHA-256, `--cfg k=v` gives TEST ONLY server.cfg lines. About 14 min a stock + product job, 7-8 min a product-only job
(oldpc, 2026-11-29). The stage split needs a server with the TEST ONLY timers: `git archive` the beta's source commit,
`git apply perf/evidence/0909/diag0909.diff` (and `diag0909b.diff` on top: the controller's parts), then section 1.2's
`server/build_server.py ... --config release --no-proxy --out F:/c5-64bit-work/<t>/srv-<name>` (365 s on F:, 2026-11-29);
its render.log has a `units diag0909 1s:` line that `an0909.py` prints as `diag:`. Never ship or merge those diffs.
TRAP: a cancelled job0909 (MC cancel, a stop file does not cancel) leaves the product laid on tb1-55 and the next job
stops at its provision verify (exit 7). Repair, about 1 min, functional and not quiet:
`python -I -X utf8 tools/testbed/tb.py --host oldpc submit --name "fix tb1-55" --timeout 1800 --file <the beta installer>=inst/installer.exe -- "%TESTBED_PYTHON%" perf/evidence/0909/fix0909.py --instance tb1-55 --from-job <the cancelled job>`
(exit 0 = verified). A series' end re-fetches every job of `<OUT>/jobs.txt` that lacks a result: take a job you set
aside out of jobs.txt too.
0909, 2026-11-29 · `[L]` · [units-stage-cost.md](../08-performance/units-stage-cost.md) 4-8.

### 4.37 I want the unit flags against the server's figures in observer autoplay (the drain keys bisected, where the EXE posts positions)
On a claimed hidden workstation instance, from a worktree with the harness built (section 0); set the VP release DLL
first (`provision.py set-dll`): the installer refuses a non-release DLL (exit 7). One arm is about 15 min on a huge save:
```
bash server/evidence/0962/drv0962.sh <inst> install            # the release installer, by hash
python -I server/evidence/0615/4914/saves_snap.py snap|put|restore --instance <inst> --work <W>/saves ...
SHOTS_S=150 bash server/evidence/0962/arm0962.sh <inst> K1 "AiDrainUnordered=1 AiSkipVisualDrain=1 AiUpdateTickMs=0 GameEventsOneCrossing=1 HiddenEmbarks=1" 0
bash server/evidence/0962/arm0962.sh <inst> K0 "AiDrainUnordered=0 AiSkipVisualDrain=0 AiUpdateTickMs=0 GameEventsOneCrossing=0 HiddenEmbarks=0" 1   # 1 = the busy-wait probe
python -I -X utf8 server/evidence/0962/an0962.py probe <W>/arm-K1           # frames with unit positions, the gaps between
python -I -X utf8 server/evidence/0962/an0962.py stretch <lockstep.csv> --from-qpc Q --to-qpc Q --period 60
python -I -X utf8 server/evidence/0962/an0962.py render <run>/render.log <run>/vpproxy.log   # prepare 1s camera hits
bash server/evidence/0962/drv0962.sh <inst> optback|iniback|remove        # put back by hash
```
The arm sets both quick modes in game and turns observer autoplay on (`mt_observer.lua`). The composite's dumps come
about one a second: diagnostic pictures, not single frames; the laptop (4.15) pictures a single frame. TRAP: after
`Game.SetAIAutoPlay(0)` an AI leader screen can hold the Lua channel and `cli.py stop` waits; `arm0962.sh` sends Escape
while the channel reads dead. Full command list and the `posspin` reader: `pan-coherence.md` 7.6.
0962, 2026-11-30 · `[L]` · [pan-coherence.md](../05-graphics-composition/pan-coherence.md) 7.

**Whether the server draws the EXE's unit positions in the same frame (0970), and a server.exe of your own in that run.**
Since 0970 the server's render.log has a `positions 1s:` line (and `positions totals:` at an orderly end; a harness stop
ends the server first, so read the last `positions 1s:`): the bridge's positions and frame marks by the drain that took
them (`poll`, `prep`, `cam`, `campoll`) and, per site of the newest mark, each drawn frame's camera id minus that mark.
The reader prints the on-time / one-frame-late split (c = the value of the camera passes' own marks). The switch is
server.cfg `render_camera_drain=0|1` (through vpproxy.ini `server_cfg_extra`, `drv0970.sh drain`), or the TEST ONLY
environment `C5_RENDER_CAMERA_DRAIN=0|1`, which wins (the testbed's `--env`). On a claimed hidden VP 5.5 instance holding
the VP 5.5 release DLL (`F:` instances load the huge save in about 13 min; one arm about 20 min):
```
bash server/evidence/0970/setup0970.sh <inst> up "<a VP 5.5 huge t350 save>" [<build_server.py --out>/bin]   # snap, save copy, 0.1b5h3 by hash, ONLY server.exe swapped
. server/evidence/0970/env0970.sh && NOSHOTS=1 SHOTS_S=150 bash server/evidence/0970/arm0970.sh <inst> K0d1 "AiDrainUnordered=0 AiSkipVisualDrain=0 AiUpdateTickMs=0 GameEventsOneCrossing=0 HiddenEmbarks=0" 1
python -I -X utf8 server/evidence/0970/an0970.py <W0970>/inst-<inst>/logs-K0d1     # the split, prepare totals, stages, lockstep kinds
bash server/evidence/0970/drv0970.sh <inst> swap <other build>/bin                 # another server.exe between arms (the installed one stays kept)
bash server/evidence/0970/setup0970.sh <inst> down                                 # everything back by hash, remover, saves restored
```
The laptop cost series (MC-B's rules: a SHA-256 list of the copy before, the Steam state checked around every job):
`OUT=F:/c5-64bit-work/<t>/laptop SWAP=<build_server.py --out with the proxy> ARMS="d1:C5_RENDER_CAMERA_DRAIN=1 d0:C5_RENDER_CAMERA_DRAIN=0 ..." bash server/evidence/0970/series0970.sh`,
then `python -I -X utf8 server/evidence/0970/cost0970.py <OUT> --a d0 --b d1`. TRAP `[L]`: a bash line that names the
main checkout's path (`.../GitHub/c5-64bit-patch/...`) beside a git command is refused in an isolated worktree session;
`env0970.sh` builds `C5_HARNESS_BIN` from `%USERPROFILE%` instead.
0970, 2026-11-30 · `[L]` · [pan-coherence.md](../05-graphics-composition/pan-coherence.md) 7.7.

### 4.38 I want the EXE's minimap render switched off live, or the minimap click, panel and ping probes (ticket 5200, epic 0377)

- **Live view-bit toggle** (the EXE's Minimap render on or off without a restart): write `crashlogs/viewmask.enabled` = `clear=0x0`
  before the launch (the test switch is then on); later `clear=0x<bit>` clears the bit and `clear=0x0` sets it back, each taking
  effect within 2 s. `server/evidence/5200/drv_0377_r1.sh` does it with its `marker zero|on|restore` step. Back up and restore
  the `crashlogs` marker files by SHA-256 (AGENTS.md 4).
- **Minimap probes**: `ROOT377=<pool root> bash server/evidence/5200/drv_0377_r1.sh INST probe clicks|panel|ping ARM LABEL [X Y]`;
  `run_arm.sh` and `run_mid.sh` beside it run a whole arm end to end. Results and verdicts: research/05-graphics-composition
  minimap-server.md section 1. A T0 save for it: `C5H-0377-R1-T0` (Small Continents 66x42) in `C:/c5-64bit-work/0377/w1/inputs`
  (0552's `C5H-0552-T0` is gone).

*5200 R2 and 5203 (2026-12-01, `[L]`):* `ROOT5200=<pool root> bash server/evidence/5200/drv_5200_r2.sh INST inputs|snap|install|swap|ini on|marker on|load NAME|setup|request L|probe ...|log L|stop|swapback|ini restore|marker restore|remove|restore`; the mid arm `bash server/evidence/5200/run_mid_r2.sh INST`. Composite back-buffer dumps where PrintWindow gives grey or cloud panels: `bash server/evidence/5200/r2_dumps.sh INST ARM N GAP` (each BMP moved from Logs to F:, the panel checked by `r2_bbcrop.py`). TRAP: on the installer-laid mods layout the composite's log is `Documents/My Games/Sid Meier's Civilization 5/Logs/shell_composite.log`, not the run folder. The minimap copy's offline test: `C5_SHELL_BUILD=<build> PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I perf/quietlock/quietlock.py run --who <t> --what minimap_copy -- python -I -m pytest -q -p no:cacheprovider shell/tests/test_minimap_copy.py` (or `<build>/bin/minimap_copy_host.exe [-v]`; 133 checks after 5203, about 2 s). A proxy build at the lock without a new source copy: `python -I proxy/build_proxy.py --src <existing x64 src copy> --out <dir>` (53 s). TRAP: Git Bash rewrites clang-cl slash flags as paths: use dash flags or `MSYS_NO_PATHCONV=1`. `test_overlay_tap.py` needs `C5_OVERLAY_READER`, built by `python -I server/tests/render/overlay/test_reader_build.py --out <dir>` (about 1 min; the suite about 8 min). 5203's live smoke and builders: `server/evidence/5203/` (`drv_5203.sh`, `run_smoke`, `mmlive_read`, `allb_5203.sh`); `test_proxy_rt.py --only-shell` needs the proxy's `bin`. TRAP: raising the scene bundle's `format_version` breaks `bundle_format_test.cpp` and `sceneshot_test.cpp`, which hold the literal (5203 raised 11 -> 12).

### 4.39 I want the terrain pool free ([Memory] FreeTerrainReserve) checked live: E1 on/off, loads, memory A/B, a second game in one session (ticket 5297, 2026-12-07, `[L]`)
```
export VP=548   # or 55: which layout (C:/c5-64bit-work/5297/srv$VP + shell-build) and saves; the copy's EXE build is checked
D=server/evidence/5297/drv_5297.sh                                     # from the worktree root, Git Bash, the copy claimed
bash $D check <inst> ; bash $D prep <inst>                             # build + the DLL against instance.json's dll.sha256; lay.py prep
bash $D e1 <inst> on ; bash $D e1 <inst> off ; bash $D statscmp <inst> # 10 turns each (acceptance.py), D164 identity
bash $D load <inst> on|off <NAME> <TAG>                                # a save copy loaded, 60 s, one memory sample (mem.jsonl)
bash $D load2 <inst> <NAME> <TAG>                                      # in game: the game menu's load of another copy
bash $D live <inst> ; bash $D lines <inst> <TAG> [--want-live]         # a plot raised to hills; the lines and the arm's verdict
bash server/evidence/5297/newgame_5297.sh menu|playnow <inst>          # Exit to Main Menu + boot 2, then PLAY NOW (the last setup)
bash $D stop <inst> ; bash $D end <inst>                               # everything back by hash, verify; then pool.py release
```
A 26577625 copy with a leftover user `VP64` folder (every c5h-55-* copy on 2026-12-07): `bash server/evidence/5297/aside_vp64.sh
<inst> list|aside|back` with a coordinator's yes (MC #34938 for c5h-55-c). Since 5343 `provision.py verify` names such a folder in a
`warning:` line (run-and-drive-the-game.md 11.11). Proxy-only rebuild after a proxy change (30 s):
`python -I -X utf8 proxy/build_proxy.py --out <srv>/proxy --src <the same source copy> --gen <srv>/gen --config release
[--unlocked]`, then a new `prep`. One E1 arm about 5 min, a load 3-4 min on C:. TRAPS `[L]`: (1) `acceptance.py run` puts
its save under the source file's own name and removes it by hash at the end, so a copy of the same name that `prep` put
in is gone after `e1`: put it back (`saves_snap.py put`) before a `load` of it. (2) `frontend.py ingame` stays `NOT IN
GAME [load_screen_ready]` until the load screen's Continue is taken (`frontend.py dismiss`); the driver does that while
it waits. (3) `server/evidence/0600/lay.py` needed the D366 name (`bin/VP64Server.exe`); fixed by 5297. (4) the copy's DLL
record is `dll.sha256` (what `provision.py verify` holds it to), not `dll.original_sha256`. (5) PLAY NOW after a load on a
bigger map ends in K66's `render-decals` fatal (5342), with the option on or off (fixed by 5342 in the composite, 4.40). (6) A status check by `grep '"running":
true'` on `cli.py status --json` can miss while a proxy boots: newgame_5297.sh's `menu` ended early once; read the
picture before PLAY NOW · [upstream-13810-terrain-memory.md](../03-dll-engine-boundary/upstream-13810-terrain-memory.md) 8.5.

### 4.40 I want a new game after a load in ONE EXE session, live, on a lay.py layout or an installed release (K66, ticket 5342, 2026-12-07, `[L]`)
```
export REPO5342=$(pwd -W) INST=<inst> ROOT=<pool root> ARM=lay|inst     # from the worktree root, Git Bash
D="bash server/evidence/5342/live5342.sh"
$D claim ; $D backup ; $D snap take 1 ; $D putsave STD <save file>       # copies as C5H-5342-<NAME>, by hash
SRV=<build_server out> COMP=<shell-build>/bin/shell_composite.dll $D lay # ARM=lay (lay.py prep + helper on)
INSTALLER="<installer.exe> <sha256>" $D install ; COMP=<dll> $D comp lay  # ARM=inst (and a composite over it, by hash)
$D load STD ; $D census old ; $D menu ; $D playnow ; $D verdict TAG 90 ; $D census new ; $D collect TAG ; $D stop
$D unlay | comp restore + remove ; $D rmsave STD ; $D snap restore 1 ; $D verify ; $D release
```
or the whole session `INST=.. ROOT=.. ARM=.. bash C:/c5-64bit-work/5342/scripts/arm.sh TAG SAVE - "" census` (scratch copy;
the steps above are the driver's). One session (load, Exit to Main Menu, MODS NEXT BACK, PLAY NOW, 90 s) about 6-7 min on
C:. `verdict` = the EXE alive, a decal set READY since `playnow`, no `FAILED`, no `server-fatal.txt` in the newest run
folder. The inverted records of a census pair: `python -I server/evidence/5342/k66_census.py OLD.json OLD_VERTS NEW.json
NEW_VERTS`. FACTS `[L]`: (1) the Lua channel is dead in the front end ("no answer within 15 s ... The channel is dead in
the front end"), so `PreGame.SetWorldSize` cannot be sent there: PLAY NOW plays the instance's stored setup, today c5h-a
Duel 40 x 24, c5h-c Huge 128 x 80, c5h-55-a 97 x 66; choose the instance (and the save) for "smaller" or "larger".
(2) `shell/tools/decal_probe.py` refuses on 26577625 (`0xA26D58 is no catalogue anchor`): census on 4390913 only.
(3) One `cli.py status --json` can fail under load: the driver's `running` tries three times (one false "EXE gone" verdict
before that). (4) K66's record is not laid in every new game: 1 of 4 Standard -> Duel games on c5h-a. ·
[terrain-decals.md](../05-graphics-composition/terrain-decals.md) 24.

## 5. Measurement

A claim of speed follows [PERFORMANCE.md](../../docs/briefs/PERFORMANCE.md): grade A = at least 6 interleaved runs per
arm (12 for under 1 %), quiet lock held, builds of the current pins named on the command line (COMMON 18), timing
for a claim on the testbed (COMMON 23); a workstation number outside an MC window is "an indication". Every number
is `<id>@<version>` of `perf/ledger/registry.json`.

Minimap acceptance live (5204, 2026-12-01): a live minimap acceptance on an F: 26577625 copy: server/evidence/5204/prep_w9.sh INST prep|restore, run_w9_early.sh INST ARM [N] [K], INGAME5204=1 run_w9_late.sh INST ARM, run_w9_obs.sh INST ARM, run_w9_mem.sh INST ARM LABEL N, mem_series_w9.sh INST A3:0 B4:1 ..., finish_w9.sh INST (restore + DLL hash + leftovers + verify), cmp_w9.sh, mem_table.py, pulse_scan.py; W7's drv_5204.sh phases, turns_5204.py, cmp_panels.py (5204, 2026-12-01, [L], minimap-server.md 5.6/5.13).

TRAP: composite back-buffer dumps on an F: instance hold the Present 5-16 s and take route (a) out of LIVE; set shot_dir on C: with server/evidence/5204/compini.sh INST shotdir DIR (restore by hash).

TRAP: the composite's shot trigger is polled every 500 ms: no frame-exact dump.

An in-game load of a save copy (drv_5204.sh reload, Events.PlayerChoseToLoadGame) takes 1.5-5 min against 6-18 min for a launch of an F: copy.

Minimap, observer toggle to another player (5206, 2026-12-01, `[L]`): on a copy of the VP 5.5 kit T200 save, a fresh load + 5 AI turns, then 0683's mt_observer.lua on and off hands control to player 14 (with 2 AI turns, back to player 0): `server/evidence/5206/run_5206_obs.sh INSTANCE 5 3`. `bash server/evidence/5206/drv_5206.sh INSTANCE mmlive LABEL` prints slot, block size, box state, box, boxGen, pulses, live losses, picBoxGen and the compositor's state, then camgrid.py the grid map size the proxy reads. TRAP (5206): in a worktree-isolated session read another branch's folder with `git archive -o TAR BRANCH FOLDER` then `tar --force-local -x` (git show in a shell loop is refused).

### 5.1 I want to run a long command under the quiet-machine rules, hold the lock, or end my stale job
```
python -I perf/quietlock/quietlock.py run --who <t> --what "<text>" -- <absolute command ...>
python -I perf/quietlock/quietlock.py wait
python -I perf/quietlock/quietlock.py run --take --who <t> --what "timing" [--minutes N] [--job-wait MIN | --overlap] -- <command>
python -I perf/quietlock/quietlock.py release --who <t>
python -I perf/quietlock/quietlock.py check --quiet --who <t>              # exit 0 QUIET, 1 NOT QUIET; before EACH arm
C5_JOB_OWNER=<t> python -I perf/quietlock/quietlock.py stop --pid <pid>
python perf/quietlock/linkplace.py status
# release take: since 5253 take_release.py / take_tier.py open the take's window THEMSELVES (below); by hand only for
# a take started by older code (5210): open it bound to the take driver's pid, end it after
python -I perf/quietlock/quietlock.py window --who <take> --what "<tag> take" --until HH:MM --by <take> --pid <driver pid>
python -I perf/quietlock/quietlock.py window --end --who <take> --by <take>
python -I perf/quietlock/quietlock.py run --who <t> --what "<text>" [--window-wait MIN] [--light] -- <command ...>
```
**A take opens its own window (5253, 2026-12-06, `[C]` tests `tools/release/tests/test_take_release_window.py`, 17
pass).** Every `take_release.py` / `take_tier.py` run (serial or `--places`) opens `window --who <its --who> --what
"<tag> <tier> take" --minutes N --by <its --who> --pid <driver pid>` at its start (after the driver.pid check) and
ends it at its end (normal end, STOP file, stop, failed stage, gate refusal, an exception); a killed driver's window
closes by the pid binding; a resume opens it again. N: `--window-minutes N`, default by tier (candidate 240,
validated 600, hotfix 180, intermediate 360, full 1680, other 480). `--no-window` opens none (a light dry run); neither
option is recorded in the state. An open window of the same `--who` bound to another process, or opened by hand
without `--pid`, is left alone (one line; neither replaced nor ended). A window tool failure is one line and the take
goes on. The ordinary open and end lines go to `<work>/driver.log` only; `quietlock.py window` lists the window.
A Driver built in code with a config without `window` (the tests) opens none. The new tests alone:
`python -I -X utf8 -m unittest discover -s tools/release/tests -p test_take_release_window.py -v` (about 1-2.5 min).
`run` (with or without `--take`) first waits while another owner's priority window is open (one stderr line naming
it; its own `--who`'s window and a window bound to its own ancestor do not count), then checks as before; `--window-wait
MIN` refuses at the cap (exit 2, "refused, command not started"); `--light` or `C5_JOB_CLASS=idle` is not held and
registers an idle job; a window with `--pid` closes when that process ends (5210, 2026-12-04, `[C]` tests
`perf/quietlock/tests/test_5210.py`). Plain `take` does not read windows; the gated launch points (`gate.require()`:
builds, `run_server.py`, the harness's game start) wait as `run` does since 5254, cap `C5_WINDOW_WAIT_MIN` (exit 3),
`C5_JOB_CLASS=idle` or `--quietlock-override` pass (2026-12-06, `[C]` tests `perf/quietlock/tests/test_5254.py`).
The quietlock tests: `PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -m pytest -q -p no:cacheprovider perf/quietlock/tests`
through `quietlock.py run` (`server/evidence/5254/run_5254.sh all`; counts in `server/evidence/5254/acceptance.txt`).
`run` refuses (exit 2) while another owner holds the lock, exit 3 below 8 GB free commit; it checks once at start.
`run --take` also refuses at once (exit 2, "the queue is not empty and it is not your turn") while another waiter is
queued: first `quietlock.py queue --who <t> --what "<text>"`, then `quietlock.py wait --who <t> --timeout <seconds>`,
then the take (0754, 2026-11-25, `[L]`).
A hold lasts at most 30 min; `--overlap` takes at once and marks the hold DISTURBED. `check` is not purely read-only
(it clears stale waiters) · 0626, 0658 (2026-11-21) · `[L]` help · [perf/README.md](../../perf/README.md) "quietlock",
COMMON rules 16, 23.

### 5.2 I want seconds per AI turn (turn benchmark)
```
python perf/turnbench/turnbench.py --out C:/c5-64bit-work/<t>/tb-huge --game huge --x64-bin <pin layout>/bin --x86-dll <i0 pin>/CvGameCore_Expansion2.dll [--runs 6]
python perf/turnbench/turnbench.py --out <dir> --game huge --arm base=x64:<bin> --arm fix=x64:<bin> --arms base,fix
python perf/turnbench/turnbench.py --out <dir>/out --game huge --turns 355 --summarize-only
```
Takes the quiet lock itself; on the workstation only in an MC window (claims go to oldpc, 5.3) · Huge one run x64
about 60 s, x86 about 85 s; 6 rounds of both about 30 min · `<out>/turnbench.txt`, `turnbench.json` (`--ledger-root`
writes ledger records) · 0504/4809 (2026-11-20) · `[L]` help · [perf/README.md](../../perf/README.md) "turnbench",
[turn-time-baselines.md](../08-performance/turn-time-baselines.md).

### 5.3 I want a timing series on oldpc (quiet testbed), or a D178 pair of two DLLs
```
python tools/testbed/tb.py --host oldpc submit --quiet --expect-min <N> --name <t>-series --file <pin layout>/bin=x64/bin --file <i0 pin>/CvGameCore_Expansion2.dll=x86/CvGameCore_Expansion2.dll -- "%TESTBED_PYTHON%" tools/testbed/jobs/headless_series.py --arms x64-off,x86-off --runs 6 --rotate --to-turn 355 --x64-bin "%TESTBED_BIN%/x64/bin" --x86-dll "%TESTBED_BIN%/x86/CvGameCore_Expansion2.dll"
python -I perf/speedkit/pair.py --a pin=<pin DLL> --b on=<define-on DLL> --scenario M|H --runs 3 --turns 15 --issue <t> [--dry-run]
python -I perf/tbjobs/analyze.py C:/c5-64bit-work/<t>/oldpc-<JOB>/out --ref <arm>
```
`--quiet` needs `--expect-min N` (refused without, 0481); then `tb.py wait/fetch` (3.12). `perf/tbjobs/series.py`
is the per-arm form with `%C5H_PYTHON%` · 0042/4778 (2026-11-21), pair 4807 (2026-11-19) · `[L]` help ·
[tools/testbed/README.md](../../tools/testbed/README.md), [speedup-test-kit.md](../08-performance/speedup-test-kit.md).
Epic 0562's PGO arms on oldpc, pair then grade A (5323, 2026-12-06, `[L]`; pair 6 min, grade about 35 min): RTSS read only
first, `ssh oldpc "powershell -NoProfile -Command -" < <script.ps1>` with `Get-Process -Name RTSS,RTSSHooksLoader64,EncoderServer
-ErrorAction SilentlyContinue` (the file `C:/c5-64bit-work/5323/scr/rtss.ps1`); then `python -I -X utf8
perf/evidence/0562/5323/pgo5323.py submit time --host oldpc --quiet --grant <GO> --name "<t> PGO pair" --expect-min 10 -- --mode
pair` (`--mode grade --expect-min 35` after its PASS); a read-only waiter for a place after another worker's series:
`python -I -X utf8 perf/evidence/0562/5323/place5323.py --after <last post id> --job <their job> --hours 3` (0136 and
`tb.py status` only; stop file `C:/c5-64bit-work/5323/STOP-PLACE`); after `tb.py fetch`: `bash perf/evidence/0562/5323/post5323.sh
<fetched job folder> pair|grade` (analyze.py per window, `mem5323.py`, profile_delta.py G and L). TRAP `[L]`: in tjob5320/5323's
series `memAfter10MB` is None in every run: tbpair takes the 10th timed turn and drops the last turn played as possible teardown,
and G times 5 turns, L 10 (turn 210 = 0.1 MB); `mem5323.py <series.json>` gives the last kept sample (L after 209, G after 354)
instead. A true memAfter10MB needs a series one turn past the 10th timed turn (L to 212, MC-B #33095).
`tb.py --json status` prints the JSON and then the text table: read it with `json.JSONDecoder().raw_decode`.
The instruments' own cost on oldpc (0688, 2026-11-23, `[L]`, ~3 min): `tb.py --host oldpc submit --quiet --expect-min 10 ... --
"%TESTBED_PYTHON%" perf/pacing/bench_pacing.py --rounds 24 --exe-x86 ... --exe-x64 ...`.
Human seat against observer frame split on oldpc (5030, 2026-11-22, `[L]`, ~4.5 min per M run, 7.5 per H run; arm S4f's layout
from `bash perf/evidence/5030/build.sh`): `python -I -X utf8 perf/turnstudy/runner/submit.py run --host oldpc --scenario M|H --arms
S4f:f5030_human,S4f:f5030_observer --runs 3 --order williams --turns 10 --quiet --expect-min 50 --grade D --series-id <id> --issue
<t> --keep-going --no-rerun --timeout 5400`; analysis: `python -I -X utf8 perf/evidence/5030/framesplit.py <fetched job>/out --out
<dir>` (seconds).
5030's S4f layout again, with a composite change, after its folder is gone (5031, 2026-11-30, `[L]`): `bash
perf/evidence/5031/build_layout548.sh` (a `git archive` copy of branch `task-5030-frame-between-updates` + 5030's measuring proxy
from `perf/evidence/5030/*.txt` + `git diff 4ff084d36 HEAD -- shell/composite` patched in; server+proxy 183 s, composite about 4 min;
`C:/c5-64bit-work/5031/layout`), then `python -I -X utf8 perf/evidence/5031/make_arm.py --commit <sha>` (arm S4w). A composite key per
variant: the runner's variant key `composite_keys` (`{"ai_gap_nowait": "1"}`, product arms only), as `f5031_off`/`f5031_on` in
`scenarios/M.json`. Series: `python -I -X utf8 perf/turnstudy/runner/submit.py run --host oldpc --scenario M --arms
S4w:f5031_off,S4w:f5031_on --runs 6 --order williams --turns 10 --quiet --expect-min 70 --grade A
--series-id 5031-M-framesplit --issue 5031 --keep-going --timeout 6000`; then `bash perf/evidence/5031/analyse_set.sh <JOB>` (fetch,
analyze.py, framesplit.py, `compare.py` on - off with Welch, statscmp per run). TRAPS: `--treatment` takes only `stats_logging`
or `ai_logging` (perf/ledger/record.py): any other value is refused by the job at its start (exit 2, seconds; the dry-run does not
catch it; 5031's first submit 2026-11-30 05:50); a test machine's instance with a leftover
`Documents/My Games/Sid Meier's Civilization 5/VP64` folder refuses product arms at prep ("not a clean start", seconds): the laptop's
tb1 on 2026-11-30; `--instance tb2` goes through `tb.py submit` with the job line `--dry-run` prints. Every laptop and oldpc job,
smokes included, needs MC-B's grant per job (a claim's machine is not a grant; 5031 lost a smoke run to another job's prep).
Interface Lua per file and function with a human seat on oldpc (5034, 2026-11-25, `[L]`; ~6 min per M run of 12 turns, the
smoke's 3 turns 4 min): build the scratch layout with `bash perf/evidence/5034/build.sh` from a checkout of branch
`scratch-5034-luafile` (server+proxy 146 s, composite 4 min through the quiet lock; the harness natives need
`tools/harness/native/build.bat` in the submitting worktree, or the submit refuses), `python -I perf/evidence/5034/mk_arm.py`,
commit, then `python -I -X utf8 perf/evidence/5034/ts5034.py submit run --host oldpc --scenario M|H --arms S4x5034:x5034_human
--runs 3 --turns 12|6 --quiet --expect-min 25|35 --grade D --series-id <id> --issue <t> --keep-going --no-rerun --timeout 3600`
(`--dry-run` first: it prints the runner's own job line; the wrapper swaps in `ts5034.py series` only at the real submit);
fetch with `tb.py --host oldpc fetch <JOB> --out <dir> --all`; reader `python -I perf/evidence/5034/analyze.py <dir>/out/runs/<run>
[...] --json <file> --top 40` (per file and file:linedefined, self ms per turn interval, the hidden part; EXE sites as VA at 0x400000).
Decal loader before/after on oldpc, quiet and under disk load (0642, 2026-11-23, `[L]`, ~70 min): `tb.py --host oldpc submit --headed
--quiet --expect-min 100 --file <ship>/before=before --file <ship>/after=after -- "%TESTBED_PYTHON%" render/evidence/0642/job_0642.py
--arms before,after --conds quiet,load --rounds 2 --turns 3`; analysis `job_0642.py analyse <fetched out>`. `tb.py fetch` reads a
running job partly. A before-arm server build from a git-archive tree needs `deps/local-settings.ini` copied in.
Layer texture and style reads in bakes, before/after on oldpc (0698, 2026-11-23, `[L]`, ~48 min for 8 runs): build both arms with
build_server.py (the before arm from `git archive <main sha>` unpacked with `tar --force-local -xf ... -C ...`), ship them in
product_path's layout, then `python -I -X utf8 tools/testbed/tb.py --host oldpc submit --headed --quiet --expect-min 80 --name
"<id> ..." --timeout 14400 --file <ship>/before=before --file <ship>/after=after -- "%TESTBED_PYTHON%" render/evidence/0698/job_0698.py
--arms before,after --conds quiet,load --rounds 2 --turns 3`; fetch with `--include "*/render.log"`; then `python -I
render/evidence/0698/job_0698.py analyse <fetch>/out` (writes summary_0698.txt; `lines_capped` says when the first-use counts are lower
bounds). Trap: the residency's `bake_cpu_max_ms` on the terrain 1 s line is a running maximum since the field: use the run's last
value as its longest bake. Trap: Git Bash's tar reads `C:/...` as a remote host: use `tar --force-local`.

Route S's cost series on oldpc (ticket 4778, 2026-12-01, `[L]`): `HEADSHA=<sha> sh server/evidence/0042/4778/build_4778b.sh` (about 5 min through the quiet lock), then `GRANT=<GO id> sh server/evidence/0042/4778/submit_4778b.sh` (13 arms, about 18.7 min per arm on the huge t350 save, 4.1 h). `python -I server/evidence/0042/4778/eq_4778.py <fetched job>` gives the in-job D164 verdict; `python -I server/evidence/0042/4778/why_4778.py <job> [<older job>]` the load, cores, server thread ranks and the lockstep waits (fetch `out/arms/R*/shell_composite.log` with `--include` first). `tb.py fetch` may serve an old job of the same name: check the job id.

The unit scene's memory by stage, offline, and the 5105 before/after arms (TEST switches C5_RENDER_UNITS_KEEP_CPU_COPIES, C5_RENDER_UNITS_DRAW_OWN_ENV; the 'units mem 60s' render.log line): the commands and traps are in `../05-graphics-composition/unit-combat-server.md` 14.10.5 (5105, 2026-12-01).
The DLL's heap calls per turn and per call site for a candidate DLL (5181, 2026-12-04, `[L]`, about 1 min per window plus
3 min of symbolizing each): `bash server/evidence/5181/scripts/count.sh <name> <folder with the DLL and PDB> [G L]` (a copy
of 5177's hooked `srv-hc2` bin, VP64_HEAPCOUNT=1), then `python -I -X utf8 server/evidence/5181/compare_sites.py <before
analysis.txt> <before smallsites.txt> <after analysis.txt> <after smallsites.txt>`; the before side is 5177's G2/L2 with
`smallsites.py --top 400` (`server/evidence/5181/scripts/before.sh`). A 5.5 grade A pair of two DLLs on oldpc:
`server/evidence/5181/tb5181.py arm|inputs|submit` (TB_GRANT=<MC-B's GO id>) and `scripts/analyze_job.sh <job>` · 5181 · `[L]`.
An upstream DLL pull request's turn time on VP 5.5.1 (pin vs pin + the pick, both release-pgo with the same profile), its
profiles, counting builds and D24 (0986, 2026-12-11, `[L]`): the commands in order are in
[turn-time-0986.md](../08-performance/turn-time-0986.md) section 6 (`perf/evidence/0986/`: clone, pick, `#line` check
`line_check_0986.py`, builds `build_0986.sh pin on x86 cpin con` about 30 min in an LTO slot, `tb0986.py saves|arms|inputs|submit
--grant <GO>`, `job0986.py --mode all` on oldpc about 20 min, `analyze_0986.sh <job>` about 5 min, `d24ws_0986.sh <GO>` on the
workstation). TRAPS: a testbed arm (any shipped folder) named `con` (or another reserved Windows name: aux, nul, prn, com1)
is refused by the runner's `materialize` (WinError 267) before the job starts; run_d10's 8 GB free-commit floor refuses D24
on oldpc (6.8 GB free there on 2026-12-11; MC-B #38859: oldpc and the laptop sit at or under it): D24 goes on the workstation as a SLOT on the MC's GO (corrected 2026-12-12 by 5513 on MC-B's word: a headless D24 is a game run; was "as a plain GAP"); build.py's
`--profile <file> --profile-unlocked` builds release-pgo with a profile that is not the lock's (0.1b8h1's pin with beta 8's
`vp64-077dc9808`).
The same with THREE arms and several upstream picks stacked on one base (5513, 2026-12-12, `[L]`): base = pin + an earlier
take the new picks need, the candidate, and one pick alone. The commands are in
[ai-turn-time-5513.md](../08-performance/ai-turn-time-5513.md) section 6 (`perf/evidence/5513/`): `trypick_5513.sh` (does
a pick apply on a base: a throwaway worktree), `branches_5513.sh` (take branches + arm trees + `#line` commits + patch
ids), `slot_5513.sh GAP|LTOB "<what>" <kinds>` (desk START, recheck, builds, END; fast builds about 85 s each, release-pgo
links 370-463 s each, the x86 twin 336 s), `tb5513.py` / `job5513.py --mode all` (about 28 min on oldpc for 72 timed runs,
4 profiles and 4 counting runs), `analyze_5513.sh <job>`, `d24ws_5513.sh` (24 min). TRAPS: `ticketq.py post` prints
`posted #<id>` on STDERR, so a script that needs its START id captures `2>&1`; a headless D24 on the workstation is a game
run, so it is a SLOT that needs the MC's GO, not a plain GAP (MC-B, 2026-12-12 20:1x).
Several upstream PRs, each ALONE on the pin, measured as one plan with one shared base arm (5583/5585/5587, 2026-12-14,
`[L]`): `server/evidence/5583/` (README there): `mkfork.sh`, `pick.sh` (take branches, `#line` fix only for files whose
check passes at the pin), `count_trees.sh`, then ONE waiter `bash <copy of chain.sh> <max min>` that takes the GAP (fast,
counting, i0 debug and x64 debug pairs, 20 min), pushes the branches (`privacy.sh`, `push.sh`), takes the LTO (four
release-pgo links, 5 min each) and the identity SLOT (`ident.sh`: fast DLLs 350 -> 358 against 5563's pin run, 47 s each;
debug pairs 350 -> 360, 200 s each), renewing the claim; then `tb5583.py arms`, `inputs`, commit, and `oldpc_go.sh` (MC-B's
grant checks: a fresh memprobe >= 6 GB, `tb.py status` empty, RTSS not running over ssh, the branch pushed; then the
submit of `job5583.py --mode all`, about 60 min) and `analyze.sh <job>`. An x64 DEBUG run headless: `build_all.py
--config debug --offline --unlocked` + `server/build_server.py --config debug --no-proxy --unlocked --deps <that>`, then
`run_server.py --bin <out>/bin` (the program is `VP64Server.exe` since D366; asserts land in `<run>/crashlogs/CvAssert.log`).
TRAPS: `tb.py submit --grant` takes the grant POST's id (`43569`), not a name like `5583-O1`; a `... | tail` after a
background script holds every line until the end.
The same plan for two PRs, with the untimed parts run early while the owner plays (5598/5597, 2026-12-15, `[L]`):
`server/evidence/5598/` (README there). Light builds under an OWNER PLAYS hold, no desk slot, on the MC's word: `bash
server/evidence/5598/bn.sh build.sh fast75 fast74 cbase c75 c74 dbgbase dbg75 dbg74` (below normal, `--jobs 4`, 24 min
for the eight); counters at the support search, the dead-end searches and the danger discount: `count_patch_5598.py`; a
COUNT-ONLY oldpc job before the LTO place: `tb5598.py arms count`, `tb5598.py inputs count`, commit and push, then
`oldpc_go.sh <grant post id> count 15` (memprobe, status, RTSS, submit of `job5598.py --mode count`; 4 min of play for
three arms on G and L) and `analyze.sh <job>` + `count_table.py <evidence dir>`; later `tb5598.py arms` / `inputs`
(all arms) and `oldpc_go.sh <grant> grade 40`. TRAP: `oldpc_go.sh` refuses (exit 5) when anything under
`server/evidence/<t>` is uncommitted, AFTER its memprobe job ran: commit before starting it, or submit by hand with the
fresh reading.
The size of an EXACT speed change before any timing, on the workstation (5614, 2026-12-15, `[L]`, about 25 min from the
pick to the table): `server/evidence/5614/` (README there). Pick, then `count_trees.sh` (the pin and the take with the
same added lines: plain counters and `__rdtsc` sums around the changed statements, an empty rdtsc pair as the timer's
cost, cumulative rows written at each tactical search's end through VP64SpeedVerify.h; `count_patch_5614.py`), then ONE
build at a time on one core below normal (`JOBS=1 bash server/evidence/5614/bn.sh build.sh cbase c24 fast24`, about 5.7
min each), `count_run.sh prep cbase c24` and, in one desk place (a plain GAP, 4 runs, about 4 min of play),
`bash server/evidence/5614/bn.sh count_run.sh run <arm> <G|L>` (headless `run_server.py --load` on copies of HUGE_0350 and
LC21B55-T200, `VP64_SPEED_DIR` = the run folder), then `python -I server/evidence/5614/count_table_5614.py <pin run>
<take run>`: per-site counts, net cycles, the share of the run's TSC span, and "counts paired" (equal counts = the same
game). A share far below oldpc's resolution (0.4-0.7 % of a turn) ends the work before any LTO, oldpc or D24 step.

### 5.4 I want per-turn memory of a live game, or a release acceptance run into the ledger
```
python perf/memsampler/memsampler.py run --out C:/c5-64bit-work/<t>/mem-<name> --instance <inst> [--server] --autosave-kind post
python perf/memsampler/memsampler.py analyze <dir>
python -I perf/profilekit/acceptance.py run <inst> --save <save> --client "Stock 32-bit" --map "<map>" --config stock-32 --client-build "<build name>" --out F:/c5-64bit-work/<t>/runs/<name> [--turns 10] [--issue <t>]
python -I perf/profilekit/acceptance.py record F:/c5-64bit-work/<t>/runs/<name>
```
The sampler sits beside a running game and needs no lock. The acceptance run (D151: 10 turns of memory, one ACCEPTANCE
picture per turn) needs the instance claimed with the client installed; exit 8 = a box is open (3.8), then `record` ·
acceptance about 25 min stock, 12 min i2-rc1 · 0559 (2026-11-18) · `[L]` help ·
`--client-build` is refused before launch unless 1-80 characters with no comma or newline; a worktree without
`tools/harness/native/bin` (created by the command) ends with exit 3 at launch (build it first: section 0) · longer series: `--turns 50 --turn-timeout 3600`
with `--pins <rev>` naming the commit whose lock attests the DLL · 9079 (2026-11-22) `[L]` ·
A patched arm without an installer (9079's Increment 2.5, 2026-11-23 `[L]`): `provision.py set-dll <inst> --dll <32-bit fallback>`,
`lay.py prep <inst> --build <build_server out> --work <W> --composite-dll <shell build>/bin/shell_composite.dll --composite-ini <shell build>/bin/shell_composite.ini` (3.3),
`python -I -X utf8 perf/evidence/9079/write_options.py --descriptor <release descriptor .json> --out "<My Games>/VP64Options.ini"`
(the installer's file from the descriptor's option set), `lay.py helper <inst> --work <W> on`; after it `lay.py restore`, `set-dll --previous`.
A crash box ends the run with exit 8 and leaves the front end patched: `python -I tools/harness/frontend.py -i <inst> restore`
before `provision.py verify` · 9079 (2026-11-22) `[L]` ·
[memory-sampler.md](../08-performance/memory-sampler.md), [metrics-ledger.md](../08-performance/metrics-ledger.md) 8.1, 8.5.

### 5.5 I want to write, ingest or query ledger records, and rebuild the ledger page
```
python -I perf/ledger/ledger.py validate <run folder>
%USERPROFILE%/c5-ops/venvs/ledger/Scripts/python.exe -I perf/ledger/ledger.py ingest [--root R]
%USERPROFILE%/c5-ops/venvs/ledger/Scripts/python.exe -I perf/ledger/ledger.py query runs|outcomes|ingested
%USERPROFILE%/c5-ops/venvs/ledger/Scripts/python.exe -I perf/ledger/page/build.py --db F:/c5-64bit-work/ledger/index.duckdb --out F:/c5-64bit-work/ledger/page/
%USERPROFILE%/c5-ops/venvs/ledger/Scripts/python.exe -I perf/ledger/page/acceptance.py freeze|verify|show ...
```
`ingest` takes only runs with an `acceptance` block (D151); back up `index.duckdb` first. Two files are named
`acceptance.py`: `perf/profilekit/acceptance.py` (run, record) and `perf/ledger/page/acceptance.py` (freeze, verify,
show). Ingest, query and the page need the ledger venv (duckdb) · 0559/0564 (2026-11-18) · `[L]` help ·
[perf/ledger/README.md](../../perf/ledger/README.md), [metrics-ledger.md](../08-performance/metrics-ledger.md) 6.1, 8.1.

### 5.6 I want disk load records (diskwatch)
```
python -I -X utf8 tools/diskwatch/diskwatch.py run --drive F: --out C:/c5-64bit-work/<t>/diskwatch.jsonl --interval 5 --minutes 1
python -I -X utf8 tools/diskwatch/diskwatch.py report %USERPROFILE%/c5-ops/diskwatch [--since 2026-11-21T10:00] [--disk F:]
python -I -X utf8 tools/scenelib/diskwindow.py %USERPROFILE%/c5-ops/diskwatch/diskwatch-<yyyymmdd>.jsonl --from <iso> --to <iso> --disk F:
```
The standing instance (MC) writes `%USERPROFILE%/c5-ops/diskwatch`. A window with a record above 50 ms does not count
for a measurement on F: · 0615/4914, 0646 (2026-11-21) · `[L]` help · [tools/diskwatch/README.md](../../tools/diskwatch/README.md),
[d-drive-load.md](d-drive-load.md) 6, 12-13.

### 5.6a I want a save's load time (or a new game's) under an installed release, and where it goes
A released installer on a claimed test copy (one game at a time, the MC's GO; `provision.py verify <inst> --quick`
must pass first: 5230's config.ini check), from the worktree root:
```
I5209=<inst> bash server/evidence/5209/drv_5209.sh <inst> claim     # then snap take, install, putsave SRC NAME
I5209=<inst> bash server/evidence/5209/series_5209.sh std|m43|m43loads   # timed loads, a new game, remove, all back by hash
python -I -X utf8 server/evidence/5209/metrics_5209.py <run>/inst-<inst>/logs-<TAG> --tag <TAG> --times <run>/inst-<inst>/times.tsv --out <run>/inst-<inst>/metrics.tsv
python -I -X utf8 server/evidence/5209/phases_5209.py <run>/inst-<inst>          # launch -> boot -> reads -> ready
```
`EXE5209` names the installer (default 0.1b7), `W5209` the run folder (default F:/c5-64bit-work/5209/run); a STOP file
in it ends the series at the next step · about 3 min a huge load, 2.5 min a new Huge game, 22 min the std arm · 5209
(2026-12-05) · `[L]`. Traps: `metrics_5209.py`'s pulled bytes are an upper bound (each read rounded to 4 bytes on the
wire); a VP 5.5 load with `cp,vp` on an EUI copy raises the WorkerPlanner texture box (take `cp,vp,eui`); the stop
after a load waits for the server's `proxy-calls.tsv` (written as the server ends) · [save-load-time.md](../03-dll-engine-boundary/save-load-time.md) 3.

### 5.7 Studies and series (pointers)
| I want | Command | Explains |
|---|---|---|
| the turn-time study's four-way series | `python -I -X utf8 perf/turnstudy/runner/submit.py run --host laptop --scenario M --arms S1i,S2i,S3,S4 --runs 12 --quiet --expect-min <N> ...` | [perf/turnstudy/README.md](../../perf/turnstudy/README.md), [turn-time-study.md](../08-performance/turn-time-study.md) |
| the capacity series | `python -I perf/capacity/series.py --root C:/c5-64bit-work/<t>/<set> --levels 4,8,12` (an MC decision) | [capacity-series.md](capacity-series.md) |
| the giant stress game | `python -I tools/stressmap/mappack.py apply -i <inst>` then `python -I tools/stressmap/calibrate.py <inst> --pack --out F:/c5-64bit-work/<t>/<run> --turns 30` then `mappack.py remove -i <inst>` | [giant-stress-game.md](../08-performance/giant-stress-game.md) |
| a sampling profile (attribution, never timing) | `python perf/sampler/sampler.py --out <dir> --target VP64Server.exe,server.exe --focus "CvGame::update" -- python server/run_server.py <spec> --turns 50 --run <dir> --bin <bin>` | [perf/README.md](../../perf/README.md) |
| one function's samples split by its source lines (which line of the function spent the cycles, its callees charged to the call site; workstation, light: one llvm-symbolizer call over the profile, about 6 min for 5 profiles) | `python -I -X utf8 perf/evidence/0562/5331/vs7_lines.py --dll <the profiled DLL, PDB beside it> G=<profile dir>,<profile dir> L=<profile dir>` (each dir holds the sampler's `samples.json` and `window.json`; `--root REGEX` selects stacks by a caller, `''` = all; the function is `CvDangerPlotContents::GetDanger` in the script's `QUERY`: change it in a copy for another function) · 5331, 2026-12-08, `[L]` | [speedup-danger.md](../08-performance/speedup-danger.md) 10 |
| CPU topology / CPU per turn | `python perf/cputime/cputime.py topology` ; `turnbench.py ... --cputime` | [cpu-time-and-affinity.md](../08-performance/cpu-time-and-affinity.md) |
| a player's session logs per run and per second (older frames, waits, give-ups, server draw, fog particles, gaps, slow writes; read only, no build) | `python -I server/evidence/0687/p0read.py "%USERPROFILE%/Documents/My Games/Sid Meier's Civilization 5/Logs" --runs <yyyymmdd> [--csv C:/c5-64bit-work/<t>/seconds]` (`[L]` 2026-11-23, 0687). TRAP: the composite's logs are NOT in the run folder: `Logs\shell_composite.<yyyymmdd-hhmmss>.log` beside `Logs\VP64\`, named by the launch's date and time; join them to a run by that time or by the EXE pid in their first lines | [pan-coherence.md](../05-graphics-composition/pan-coherence.md) 6 |
| the fog particle call's per-stage split (join's wait, step and its passes, emit, sort, upload, draws, GPU) on recorded bundles, in a scratch build outside git (0692, 2026-11-23, `[L]`) | `sh server/evidence/0692/run_series.sh build` then `run` (about 11 min, 64,800 frames) and `est` (about 1 min), then `python -I server/evidence/0692/split.py C:/c5-64bit-work/0692/runs/series.csv --est C:/c5-64bit-work/0692/runs/est.csv`; `run_series.sh clean` removes the scratch tree. Each step goes through quietlock; the timing points exist only in the copy | [fog-of-war.md](../05-graphics-composition/fog-of-war.md) 12 |
| the fog particle call before and after each 0692 cut (step 2): one bench build per revision in scratch trees outside git, on the workstation and on oldpc's quiet place (0692, 2026-11-23, `[L]`) | `sh server/evidence/0692/run_cuts.sh build` (about 2 min a revision; `ARMS="<rev>:<name> ..."` picks them, default base 8535c8787 and the cuts), `run_cuts.sh run 6` (5 arms about 12 min), `run_cuts.sh pack`, then `python -I -X utf8 tools/testbed/tb.py --host oldpc submit --quiet --expect-min 10 --name "<t> cuts bench" --file C:/c5-64bit-work/<t>/bench/pack=p0692 --file <render_exe>=p0692exe/CivilizationV_DX11.exe -- "%TESTBED_PYTHON%" server/evidence/0692/oldpc_cuts.py --bins "%TESTBED_BIN%/p0692" --exe "%TESTBED_BIN%/p0692exe/CivilizationV_DX11.exe" --out "%TESTBED_OUT%" --rounds 8 [--arms base,BCAD,final]` (5 arms x 6 rounds about 5 min there; the exes run on oldpc, which has no compiler), then `python -I server/evidence/0692/cuts_stats.py <cuts.csv> [--md OUT]`. TRAP: the bench holds `cuts.csv` open while it runs (a read is refused: wait for the end). The particle step's threads for a diagnosis: `C5_RENDER_PARTICLE_THREADS=1..16`; the off-screen cull off: `C5_RENDER_PARTICLE_CULL=0` (both read at the renderer's init) | [fog-of-war.md](../05-graphics-composition/fog-of-war.md) 12.5 |
| a stock against product frame-time pair on a quiet workstation, the same game Lua per-frame hook in both arms (0673, 2026-11-23, `[L]`) | inside MC-B's held quiet hour (START-REQUEST on desk 0136, start after its quiet post): `bash server/evidence/0673/quietpair/quietpair.sh claim`, `prep`, `run stock`, `run product`, `end` (env `STOCK_INST` c5h-b, `PROD_INST` c5h-a, `B`/`SH` the product build, `WQP` a NEW work folder; about 11 min for both arms), then `python -u -I -X utf8 server/evidence/0673/quietpair/an_pair.py <WQP> > <WQP>/an_pair.txt` (per arm: fps and percentiles; the product's pacing report and split). TRAP: do not pipe it into `tee ... | head`: head's exit kills tee and the per-arm lines are lost | [pan-coherence.md](../05-graphics-composition/pan-coherence.md) 5.15 |
| the DLL's database cache pass per helper: a scratch timer build of the fork (`VP64_DBPROF`) against the pin's DLL, loads timed on quiet oldpc (5036, 2026-11-24, `[L]`) | `python -I perf/speedkit/kitbuild.py --fork <shared clone> --branch <scratch branch> --stubs C:/c5-64bit-work/keep/pins-5.5/deps-x64-release/stubs --out C:/c5-64bit-work/<t>/kb-instr --config release --define VP64_HIDDEN_EMBARK --define VP64_SPEED_DANGER --define VP64_SPEED_DANGER_DG7 --define VP64_DBPROF` (557 s, one LTO link), the layout by `server/build_server.py --src <keep src> --deps <keep deps> --config release --no-proxy --out C:/c5-64bit-work/<t>/pin-layout` (79 s), then `bash perf/evidence/5036/submit_5036.sh <layout>/bin <kb-instr>/dll/CvGameCore_Expansion2.dll 12 15` (the job about 3 min), `tb.py --host oldpc fetch <JOB> --out <dir> --all`, `python -I -X utf8 perf/evidence/5036/analyze_5036.py <dir>/out --host-alias oldpc --md <file>`. TRAP: kitbuild builds with only the defines you pass; the 0.1b pin's DLL carries the three marker defines, so pass them too or the arms differ (one 13-min build lost). A one-load functional smoke on the workstation first: `bash perf/evidence/5036/smoke_local.sh <layout>/bin <instr DLL>` | [speedup-p0-shares.md](../08-performance/speedup-p0-shares.md) "The DLL's database cache pass per helper" |
| the auto unit cycle's pans with a changed VP Lua file against VP's own, stock and product, on the laptop (0917, 2026-11-29, `[L]`) | the fixed file once: `vp_own_fixes.apply` on the clone's release file, CRLF, to `C:/c5-64bit-work/<t>/UnitPanel.fixed.lua`; then (harness natives built, HEAD committed) `ORDERS="spft fps pfs sfp psf fsp" OUT=F:/c5-64bit-work/<t>/series FIXED=<file> FIXED_SHA=<its SHA-256> JOBARGS="--cycles 16 --csv --pass-long-ms 8" bash perf/evidence/0917/series0917.sh` in the background (letters: s stock, p product, f product + fixed file, t stock + fixed file; about 9 min a launch on the huge T350 save), then `python -X utf8 perf/evidence/0917/an0917.py F:/c5-64bit-work/<t>/series/2026* --tsv <f> --json <f>` (plain python; exit 1 when a LUA_EQUIV row differs). On 0904's series it gives 0904's numbers (product - stock auto first interval +37.43 [32.90, 41.95]) | [auto-cycle-pan-cost.md](../08-performance/auto-cycle-pan-cost.md) 8 |

All `[L]` help 2026-11-21.

---------------------------------------------------------------------------------------------------------------------

## 6. Coordination

### 6.1 I want to use the queue (`tools/queue/ticketq.py`)
```
python -I tools/queue/ticketq.py list                                  # live tickets; --all for done too; --json goes BEFORE the verb
python -I tools/queue/ticketq.py show <t> [--text]                     # --text = the implementer's whole brief
python -I tools/queue/ticketq.py post <t> --by <me> --kind question|answer|note [--to MC] [--reply-to 408,409] [--blocking] --text "..."
python -I tools/queue/ticketq.py wait --for <me> --since <id that post printed> --minutes 30
python -I tools/queue/ticketq.py handback <t> --who <holder> --branch <b> --commit <sha> --acceptance-file <file> --research <files...> --lost "<one line each, or none>" --actual-h <hours>
python -I tools/queue/ticketq.py publish <t> --ref <branch>@<sha> --by MC   # manual override (a branch; switch off)
python -I tools/queue/ticketq.py claim <t> --account B --who dispatcher-B    # prints the reality check after the claim
python -I tools/queue/ticketq.py check <t>                             # the reality check alone (implementer, first step)
python -I tools/queue/ticketq.py return <t> --by <holder> --why "<one line>"   # holder: stale ticket -> withdrawn
python -I tools/queue/ticketq.py accept <t> --by MC --note "merged <sha>: ..."
python -I tools/queue/ticketq.py done <t> --commit <sha> [--actual-h H]   # MC, in the merge before the commit: file done + staged, accepts
python -I tools/queue/ticketq.py sync --dry-run                        # what auto-publish from main would change
python -I tools/queue/ticketq.py sync --enable --by MC                 # the switch; then next/claim/wait sync first
```
Auto-publish (one-off 9085): with the switch on, an issue file on `main` that is ready for an agent is on the queue
within about 30 s and leaves it when it stops being ready; `depends_on` is read live, so a ticket whose blockers are
done is offered with nobody marking it. `done` keeps a squash merge from leaving the file at `ready` · `[L]` sync,
next, claim, check, done on a throw-away repository and store 2026-11-24 (9085) · [tools/queue/README.md](../../tools/queue/README.md)
"Auto-publish from main".
Every answer names each question it answers with `--reply-to`, or the question stays "waiting" (D115). A long `wait`
runs as its own call with the Bash tool's `run_in_background`, never with `&` or output to NUL (refused, exit 2);
the dispatcher's short loop runs in the foreground (`--minutes 2.8`). A ticket whose work is merged but still claimed:
the holder runs `handback` only and the MC `accept`s; `release` is for abandoned work (it makes the ticket ready
again). After widening a ready ticket's `touches` or `machines`, nothing changes until a new `publish` (with
auto-publish on: until the change is on `main` and the next sync, about 30 s).
`capacity`, `owner` and `next` write (they expire leases); `list`, `show`, `places`, `capabilities`, `accounts`,
`desk`, `addresses` only read · about 0.3 s · store `%USERPROFILE%/c5-ops/queue.sqlite` · daily ·
`[L]` help, list, show 2026-11-21 · [tools/queue/README.md](../../tools/queue/README.md),
[epic-task-queue.md](epic-task-queue.md), [docs/briefs/dispatcher.md](../../docs/briefs/dispatcher.md).
The MC's desk wait (a loop over `ticketq.py wait --for MC --minutes 600`) is not in the repository; grep its output
first: `grep -nE 'handback|question|MERGE-REQUEST|FOR YOU' <output file>`.
A stderr line `lock retry: <verb>: the queue store is busy (database is locked); attempt N again in S s ...` means
another process held the store's write lock past the 15 s busy wait; `wait` and the read verbs (also `capacity`,
`check`) retry by themselves (back-off 1-30 s, the wait's own deadline kept) and print one line per retry: leave it
running. Only `lock retry: <verb> gives up` after 600 s of failures ends it with exit 1 (`error: database is locked`).
Writing verbs (`post`, `claim`, `renew`, `handback`, ...) do not retry: exit 1, nothing written, run it again · 0819
(2026-11-26) · `[L]` tests `LockRetry` in `tools/queue/tests/test_ticketq.py` · [epic-task-queue.md](epic-task-queue.md)
section 2p (the cause: `next` held the lock 15 s; fixed in the same ticket).

Trap (5350, 2026-12-07, `[L]`): on desk 0136 the MC addresses many orders to `MC` (a broadcast, e.g. #35516 "hold at the end of your current step and post 'HOLD 5350'"), so `ticketq.py wait --for <me>` never returns them, and a worker in a GAP misses a hold that names its ticket (one LTO turn waited 45 min on 5350). While a GAP or RULE A of yours is open, also watch the desk for MC / MC-B posts that name your ticket or address: `server/evidence/0042/5350/deskwatch5350.py <since id> <minutes> <ticket> <address>` (bounded, polls `ticketq.py --json show 0136` once a minute, prints the matching posts and exits 0; exit 5 at the deadline; run it in the background beside your build).

### 6.1a I want to know which workstation slots are open on desk 0136 (RULE A, GAP, SLOT, LTO), before a heavy step
```
python -I -X utf8 tools/queue/desk_slots.py --kind GAP --who <my address> --plain    # a plain build gap; exit 0 clear, 3 blocked, 2 desk unreadable
                                                     # (also blocked when 3 plain GAPs are open: --max-plain N, 0 = no cap)
python -I -X utf8 tools/queue/desk_slots.py --kind "RULE A" --who <my address>       # a rule A: anything open blocks
python -I -X utf8 tools/queue/desk_slots.py --kind LTO --who <my address>            # an LTO link: anything open blocks
python -I -X utf8 tools/queue/desk_slots.py --kind LTO --who <my address> --beside-plain --ticket <t>  # an LTO beside at most two plain GAPs
python -I -X utf8 tools/queue/desk_slots.py --quoted                                 # everything open, plus markers only quoted in posts
python -I -X utf8 tools/queue/desk_slots.py --json-file <dump> --upto <id>           # replay a saved 'ticketq.py --json show 0136'
python -I -X utf8 tools/queue/desk_slots.py --kind GAP --who <my address> --plain --account B   # also honour MC desk orders for account B (5458)
                                                     # and their plain-GAP 'cap N' (5474); always pass --account
python -I -X utf8 tools/queue/desk_slots.py --launch --who <claimant> --account B   # 5500: may a game launch go ahead now (the launcher asks it itself)
python -I -X utf8 tools/queue/desk_slots.py --kind GAP --who <my address> --plain --account B --after-start <my START's id>
                                                     # 5516: the recheck right after posting your START (the read's own options plus
                                                     # --after-start); exit 0 go on, 3 crossed or held: stand down, 2 no such START
python -I -X utf8 tools/queue/desk_slots.py --kind GAP --who <my address> --plain --account B --mine <my START's id>
                                                     # 5524: before each later step inside my open slot; an LTO opened
                                                     # --beside-plain while my plain GAP was open is beside me; exit 3 when
                                                     # blocked or when my START is no open slot (ended, ignored, stale)
# 5573, MC only, on 0136 (one line): the ordered hold and its lift; every read above then exits 3 'WAIT #<id>' except
# the next entry's
#   MC: DESK HOLD A+B order w8-0686 RULE A 5560, w8-0686 SLOT 5560, (2) impl-5567 GAP 5567: <free text>
#   MC: DESK LIFT #<id>                                (or a bare 'DESK LIFT': the ordered hold only)
python -I -X utf8 server/evidence/0042/deskguard.py --who <my address> --start <my START's id> --work <my work folder>
                                                     # 5524: epic 0042's shared step guard (the call above plus free-text
                                                     # MC/MC-B HOLDs); exit 0 go on, 3 stop (touches <work>/STOP), 2 usage
```
**The desk step (5516, 2026-12-12) `[C]` (tests `DeskStartRecheck` in `test_desk_slots.py`):** read, post START,
recheck, then the first step. (1) Read: `desk_slots.py --kind <k> --who <me> [--plain] --account A|B`, exit 0. (2) Post
`KIND START <t>` on 0136; `ticketq.py post` prints the new entry's id (`posted #<id>`). (3) Recheck: the same command
plus `--after-start <id>`. (4) On exit 0 the first step goes ahead; on any nonzero exit nothing starts: post
`KIND PAUSED <t>` naming the blocking entry, then `KIND END <t>` (its own post: PAUSED is no slot marker and leaves the
slot open), and begin again at (1) after the blocking slot's END. Why: two starts can cross between a read and the
post. On 2026-12-12 06:37 EST GAP 5515's START (#41480) was posted one entry after RULE A 5505's START (#41479); both
had read CLEAR, and 5515's own desk guard stopped it before its first step (#41481 END, #41483 PAUSED; MC-B #41482,
#41485). A plain re-read after posting is no recheck: each start sees the other and both stand down (on account B,
where every worker posts as `dispatcher-B`, a re-read with `--who impl-<t>` even counts the caller's own START).
`--after-start` counts only the slots opened BEFORE the caller's START entry, so the later of two crossing starts is
blocked and the earlier goes on; holds and desk orders count whenever they were posted (no step has run yet). Kind
and ticket come from the START post (`--kind`, if given, must agree, else exit 2); the caller's own slot is that
post's (kind, ticket, author). The plain-GAP cap counts only earlier plain GAPs: of two plain GAPs crossing as the
third and fourth, the third goes on and the fourth stands down. Slots posted after the caller's START are printed as
`later`; their own recheck decides for them. Exit 3 prints `desk_slots: CROSSED after your <KIND> START <t> by
<author> #<id> by <blocking slot>` (`BLOCKED after ...` when only holds or orders block). Not verified live: the
tests replay #41479-#41483 offline; no desk step was run with it (2026-12-12).
**Steps inside an open slot, and an LTO beside plain GAPs (5524, 2026-12-12) `[C]` (tests `LtoBesidePlainGaps` in
`test_desk_slots.py`, `SharedDeskGuard` in `test_deskguard_0042.py`):** before each later step inside your slot, read
`desk_slots.py --kind <k> --who <me> [--plain] --account A|B --mine <your START's id>`. `--mine` names your own open slot:
it never blocks you, is not counted in the plain-GAP cap, and the read exits 3 when it is no open slot (ended,
`--ignore`d, stale). With `--kind GAP --plain` it also carries the one rule for an LTO beside plain GAPs: at each LTO
START desk_slots replays the desk as it stood then; if `--kind LTO --beside-plain` allowed it (only plain GAPs of others
open, fewer than the cap: 3, or the smallest `cap N` of an open desk order), the plain GAPs open then are beside that LTO
and their next steps read CLEAR (`beside    LTO <t> ... (opened --beside-plain while your plain GAP #<id> was open)`).
A plain GAP that STARTS after the LTO is still blocked (its read and its `--after-start` recheck), so is a GAP beside an
LTO that broke the rule (2026-12-06 #33474, beside seven plain GAPs), a read without `--plain` or without naming its own
slot, and every other kind. Why: on 2026-12-12 08:43 LTO 5522 (#41610) opened with `--beside-plain` CLEAR beside the
plain GAPs 5515 (#41524) and 5517 (#41591), and both GAPs' step guards then read it as BLOCKING (#41612, W338 08:46; MC-B
#41614, the MC's order #41615 let them skip it by `--ignore 41610`). Epic 0042's workers call the shared guard
`server/evidence/0042/deskguard.py` (command above) instead of copying 5501's `deskguard.sh`: one desk_slots call with
`--mine` decides slots, holds, orders and DESK STOP; it adds only a stop on an MC or MC-B entry after the START with the
word HOLD in capitals (not a quoted `HOLD #<id>` or `HOLD <ticket>`), which desk_slots does not read. It needs a
desk_slots with 5524 (main after its merge): an older copy refuses `--mine` (exit 2) and the guard stops. Replayed over
the whole desk dump of 2026-12-12 08:49 EST (15,092 entries, 555 START posts) against main 540cc33b1's reader `[L]`:
46,620 verdicts of each START's own read and of steps inside it (every kind, both accounts, `--who --ticket`, and
`--mine` against main's `--ignore <START>`), 0 differences; 79 LTO STARTs, 70 allowed beside plain GAPs, 26 plain-GAP
steps open beside them (from #33576 of 2026-12-06 on): main blocked all 26, 5524 clears all 26 (#41610's two among
them). Limit `[I]`: the rule reads the desk's shape, not the LTO's flag, so an LTO posted beside one or two plain GAPs
without `--beside-plain` (a breach the tool would have refused) also counts as beside them. Not verified live: no desk
step has used it yet (2026-12-12).
**MC desk orders and holds (5458, 2026-12-10, form confirmed by the MC #39521 on 5458's #39520) `[C]` (tests
`DeskOrders` in `test_desk_slots.py`).** Every gate passes `--account A|B` (its own account); without it every open
desk order blocks and the tool prints a note. How the MC posts and lifts one, on 0136:
- Post: an MC entry that OPENS (after any `[address]` tags, an optional `MC:` / `MC-B` and an optional time such as
  `20:3x EST:`) with `DESK ORDER <acc>[ <kinds>][ except <address> ...]: <free text>` or `DESK HOLD <same head>:`.
  `<acc>` = `A`, `B` or `A+B`; the kinds (`RULE A`, `GAP`, `SLOT`, `LTO`) limit what it blocks (none = every start);
  the `except` addresses (the next one in line) are not blocked, matched against `--who` in any case. Examples:
  `MC: DESK ORDER A+B GAP except impl-5396: 5396's RULE A goes next ...`, `MC: DESK HOLD B GAP SLOT: no MP pair games
  on the workstation ...`.
- Lift: a later MC entry opening with `DESK LIFT #<id>[ #<id> ...]`. Until then the order blocks; orders never go
  stale (unlike slots and holds, `--hours`).
- Cap (5474, 2026-12-11, `[C]` tests `DeskOrderCap`): the head may carry `cap N` once, after the kinds or after the
  except list: `MC: DESK HOLD A+B RULE A LTO SLOT cap 2: the owner plays ...`. While it is open, `--kind GAP --plain`
  (and `--kind LTO --beside-plain`) for the named account(s) is capped at min(N, `--max-plain`): an explicit
  `--max-plain` only lowers it, `--max-plain 0` does not lift it, two capped orders give the smaller cap, `except`
  does not lift it, `cap 0` lets no plain GAP start. The kinds still decide what the order blocks, so a cap on an order
  without kinds or with `GAP` changes nothing (a warning says so). A `cap 2` written after the colon is prose and is
  NOT read (the MC's #39734 of 2026-12-10 23:07: a third plain GAP opened under it, MC-B #39839). The `BLOCKED` /
  `CLEAR` lines name the cap's source: `cap 2 (DESK HOLD #<id>; --max-plain 3)`; `--json` adds `order_cap`,
  `order_cap_ids`, `effective_max_plain`. Replayed over the whole desk dump of 2026-12-11 00:05 EST (#1-#39873, 14,382
  entries) against 2edbc7442's reader: 3 order heads (#39664, #39734, #39735), none with a cap, 0 parse differences,
  0 verdict differences in 17,370 checks at 579 replay points (every kind, account and `--plain`) `[L]`.
- MC-B may post and lift an order only for `B` alone and cannot lift the MC's; any other author's marker is ignored, and
  a marker later in a post is not an order. `BLOCKED` names `DESK ORDER|HOLD <acc> ... by <author> #<entry>`.
- The owner-plays hold and stop orders (5500, 2026-12-11, `[C]` tests `tools/harness/tests/test_launch_desk_hold.py`):
  an MC entry opening (same lead) with `HOLD (owner plays` (the words of #40888: `MC, HOLD (owner plays, from now until
  ...`) is read as an open order of A+B (MC-B's: B) blocking RULE A, SLOT and LTO starts (not plain GAPs: "light builds
  only") and every game launch on the workstation; `DESK STOP <address>[ <address> ...]: ...` by MC or MC-B blocks every
  start and game launch of the named addresses (`--who`). Both end with a post by MC (MC-B: only its own) opening
  with one of `DESK LIFT #<id>`, `LIFT of HOLD #<id>` (the words of #40941), `LIFT of OWNER PLAYS HOLD #<id>` or
  `LIFT of OWNER PLAYS #<id>` (the MC's #43170, not read until 5582, 2026-12-13, `[C]` tests
  `tools/queue/tests/test_desk_lift_5582.py`); a post that only names the id, or quotes a lift later in its text, is
  no lift. `--launch` (no `--kind`) answers the launcher's question: holds, the owner-plays hold, a DESK STOP
  naming `--who`, desk orders for `--account` that block SLOT or RULE A; open slots never block it.
- Free-text orders such as #39222 (desk order) and #39025 (MP HOLD) of 2026-12-10 are NOT read (on that day
  impl-5438 started a GAP against #39222 because the tool said CLEAR, MC-B #39267); an open one is reposted in the form.
  Replayed over the whole desk dump of 2026-12-10 20:19 EST (#1-#39517, 14,250 entries): 0 entries read as orders.
- The ordered hold (5573, 2026-12-13, form posted on 5573 #42988, `[C]` tests `tools/queue/tests/test_desk_hold_5573.py`):
  an MC entry opening (same lead) with `DESK HOLD <A|B|A+B> order <who> <KIND> [<ticket>], <who> <KIND> [<ticket>], ...:
  <free text>`. Entries: the full posting address (`w8-0686`, not `W8`), `RULE A`, `GAP`, `SLOT` or `LTO`, an optional
  ticket (none = any); `,` `;` or `then` between them; an optional label `(4b)` or `1.` before one; the colon ends the
  list. While it is open every read for the named account(s) (and every read without `--account`) exits 3 with
  `desk_slots: WAIT #<id> for <kind>: the MC's DESK HOLD A+B order #<id> by MC <time>: next k/n <who> <KIND> <ticket>`,
  except the next entry's: the first entry without a run, a run being its START posted after the hold and that slot's
  END (`KIND PAUSED` before the END makes it a stand-down, no run; each run counts for one entry). The next entry still
  waits for open slots by the usual rules. Slots open when the hold is posted run to their END: their steps
  (`--mine <START id>`, or `--who` with `--ticket`) are not held, nor are the steps of a START posted as the next entry;
  a START posted against the hold is held at its `--after-start` and at every step. A new ordered hold by MC while one
  is open replaces it (list, accounts) and keeps the runs and the slots that may run (the MC's #42972 case). A list
  piece that is no entry (`W8 RULE A 5560`) holds every start, the next entry's too, with a warning naming it: post it
  again. Lift: `DESK LIFT #<id>` (any id of the chain) or a bare `DESK LIFT` (the ordered hold only, other orders stay)
  by MC; MC-B can neither post nor lift one (warning). Once every entry has run, all reads WAIT for the lift. `--launch`
  is refused unless `--who` is the next entry's address or holds a slot that may run. `--json` adds `wait` (the hold's
  id or null); the hold is listed in `orders` with `sequence`, `entries`, `next`, `running`, `free`, `ids`, `first`.
  Free-text holds (`MC: DESK HOLD from now ...` #42912, `DESK HOLD (MC, ...)` #42404) are still NOT read; every read
  prints `warning   #<id> DESK HOLD by MC is free text: not read`. Why: on 2026-12-13 15:35 the free-text #42912 put
  W8's RULE A 5560 first; impl-5563's LTO (#42938 16:00, #42945 16:06) read CLEAR with `--kind LTO --beside-plain
  --account A` (#42948) and impl-5564 opened two new GAPs (#42954, #42956) after its open one ended; W8 started at
  16:40 (#42974). The tests replay #42901-#42974 with #42912 and #42972 written in the form: all four starts WAIT
  #42912, W8's read and recheck are CLEAR. Replayed against main a99b46d2e's reader over the real desk
  (#1-#42998, 15,524 entries, read-only copy of the queue, 2026-12-13 17:43 EST) at the 132 START posts from #41000 on:
  2,112 verdicts (each START's read for A, B and no account, with and without `--plain` and `--who`, its
  `--after-start` and `--launch`), 0 differences; the only new output is the warning on #42404 and #42912 `[L]`. Not
  verified live: no MC hold in the form has been posted yet (2026-12-13).
TRAP for account-B implementers (4989, 2026-12-08/09, `[L]`): their posts are authored by `dispatcher-B`, so
`--who impl-<t>` counts the run's own START as blocking (a run gated per phase stopped itself at its second phase), and
`--who dispatcher-B` hides EVERY account-B worker's open slot (it said CLEAR at 01:27 beside impl-5276's RULE A #37515).
Use `--who impl-<t> --mine <your START's id>` (corrected 2026-12-12, 5524; it replaced `--who impl-<t> --ignore <your
START's id>`, which also hides your own GAP from the LTO-beside-plain rule: GAP 5515's guard paused on LTO 5522, #41612).
One shared reader of desk 0136 for every gate (5275, 2026-12-06); it replaces the per-worker regexes, among them
`server/evidence/0042/5160/rulea_open.py`, `server/evidence/5256/rulea_gate.py` and `server/evidence/5262/rulea_open.py`
(kept, no longer recommended). Read only: it runs `ticketq.py --json show 0136` (about 1 s) and prints each open slot
(`BLOCKING` or `beside`: kind as written, ticket, holder, start entry and time), MC or MC-B holds without their RESUME,
stale ones, warnings and unmatched ENDs · `[L]` 2026-12-06 on a dump of #1-#33162 · tests: 109 (5524, 2026-12-12; 97 at 5516; 88 at 5474, 2026-12-11) in
`python -I -X utf8 -m unittest discover -s tools/queue/tests -p "test_desk_slots.py"` (10-14 s, real 0136 posts copied in)
· the tool's docstring has the full rules.
**The fixed form** (COMMON rule 16): a slot post OPENS with `KIND START <ticket>` or `KIND END <ticket>` (KIND = RULE A,
GAP, SLOT, LTO; any case). "Opens": after any leading `[address]` tags and an optional time (`07:46`, `07:5x`). One
marker per post: a later marker in a post is QUOTED and never counted (`--quoted` shows them).
Findings from #32400-#33162 of 2026-12-06 and older forms back to #12736 `[C]` (read from the dump, replayed by the tool):
- Forms in use: `[impl-x] RULE A START: 5234 v4`, `RULE A START 5183 [W262]`, `GAP START 5272 [impl-5272]`,
  `[impl-5256] RULE A GAP START 5256` (MC's name for account A's gaps inside the rule A queue: read as GAP, printed
  as RULE A GAP), `[W263] SLOT START 0042`, `[impl-5320] LTO START: 5320 ...`; older: `rule A START 15:17 for 5159`,
  `[impl-5169] rule A START 17:09 on 5169`, `[W230] rule A START 18:20` with no ticket and `rule A END 5138` later
  (closed, with a warning), `LTO END impl-0960r (3/3)` (no ticket: closes the author's newest open LTO).
  14 `RULE A START` posts of 2026-11-24 to 2026-12-02 without a ticket never got a matching END (stale, not counted).
- Not slots: `START-REQUEST`, `GAP REQUEST 5271 ...: RULE A START 5240 (08:37) is open` (#32798), the MC's
  `Post RULE A START 5250 when ...` (#32996), the correction `[impl-5250] correction: my GAP END 5250 and GAP START
  5250 just now were at 10:30` (#32956), `[W264] 11:09 START 5265 fit run` (no kind; MC-B #33051 asked for GAP),
  `[W261] 4788 a3 J1 START` and `[impl-5320] START 5320 D24` (test machine jobs, not workstation slots).
- One post of 2026-12-05 ended an LTO and started the next (#30794 `LTO END i0 ... LTO START -ia`): only its opening
  counts, so post the second marker on its own.
- Pairing (MC-B #33185): an END closes the newest open slot of the same kind and ticket by the same author, else by
  another author (warning: posts made for someone else, e.g. dispatcher-A for impl-5191), else the author's open START
  without a ticket. A second START of an open slot keeps the first. An END posted too early and reopened
  (#32911 -> #32913) leaves the slot open.
- What blocks (MC-B #33185): a RULE A or LTO start is blocked by anything open; an open RULE A or LTO blocks every
  start; an open GAP or SLOT blocks every start, except that with `--plain` a GAP or SLOT runs beside open GAPs and
  SLOTs, up to the plain-GAP cap below. Own slots (`--who`, the posting address) never block by kind. Holds: an MC or MC-B post saying `until ... RESUME after
  <id with a digit>` blocks until MC or MC-B posts `RESUME after <id>`; `--ignore <entry>` drops a superseded one (MC-B
  #32060's hold for 5234 was never resumed: #32465 superseded it). Slots and holds older than `--hours` (8) are stale.
- The day's misreads, each a test: W262 at 07:49 read `RULE A GAP START` as no slot (its gate matched only `RULE A START`
  and `GAP START` at the opening; about 35 min lost, MC-B #33132); impl-5324 at 09:56 held for a side-by-side GAP and
  posted its END too early; impl-5254's rule-A grep matched an older END (5254 #32595); `rulea_open.py` (5160) misses
  upper-case `RULE A` and a trailing `[address]`; reading a marker "anywhere in the line" opens slots from quoted posts.
- TRAP (4986, 2026-12-07 21:46; the event `[L]`, the cause `[I]` from MC 21:5x): a worker's own `HOLD <ticket>` post closes its GAP for the tool, and a later
  `RESUME` by that worker does not reopen it: `--kind "RULE A"` said CLEAR while 5350's plain steps ran again since its
  20:53 RESUME (#35543 HOLD, MC #35650 named the right condition). Before a RULE A or LTO start, read the newest post of
  every ticket the MC's START names (`ticketq.py show 0136`), not the tool's verdict alone.
- TRAP (5359, 2026-12-08 09:45 `[L]`): a grant that says "starts after 'RULE A END <t>'" is not met by desk_slots
  alone while the lane is still EMPTYING for that RULE A: no RULE A is open yet, so `--kind GAP --plain` says clear.
  W294's wrapper waited for a post "carrying" `RULE A END 5196` and matched the MC's grant #36283 itself, which quotes
  it, so its re-run started before RULE A 5196 (86 s, reported #36289). A wait for a named END post must skip the
  MC's and MC-B's posts and look only at the post's opening (the fixed form above), like the tool's own reading.
- **The plain-GAP cap (5278, 2026-12-06) `[C]`** (replayed from #33386-#33500 by the tests in `PlainGapCap`): MC-B
  #33435 (15:14) let a plain GAP start without a GO when `--kind GAP --plain` was CLEAR and "fewer than three plain
  GAPs" were open, but the tool checked kinds only: by 15:26 eight plain GAPs (5250, 5265, 5135, 5243, 5321, 5264,
  5273, 5324) and impl-5324c's LTO 5324 were open (#33475 OVERLOAD STOP), and impl-5252's #33496 at 15:40 was again the
  fourth. With `--max-plain N` (default 3; `0` = no cap) `--kind GAP --plain` is blocked when N or more plain GAPs are
  open and not stale; replayed, 10 of the afternoon's 17 plain GAP STARTs would have been blocked (#33419, #33421,
  #33455, #33464, #33466-#33469, #33496, #33497) and 7 clear. Counting (MC-B #33523): only slots posted as `GAP START`
  (a `RULE A GAP` and a SLOT are not counted); the caller's own other open plain GAPs count (two GAPs of one worker are
  two loads); only the slot being opened is left out, named by `--who` and `--ticket` together. An LTO start keeps
  blocking on every open slot unless `--beside-plain` is given: then plain GAPs do not block it unless N or more are
  open (default: an LTO beside at most two), and an open LTO, RULE A, RULE A GAP, SLOT or hold still does.
  `--beside-plain` with another kind exits 2. Not changed: a plain GAP or SLOT start still runs beside an open SLOT or
  RULE A GAP (MC-B #33435 lists those as blocking a plain GAP; not asked in 5278). Evidence:
  `server/evidence/5278/` (failing-first output on main@0f3bf7508: 12 of the 13 new tests red; then 46 of 46 green).

A desk guard handed to a driver as one string variable that the driver word-splits (allbNNNN.sh's RULEA_WAIT / DESK_CHECK) must spell the kind `RULEA`, not `'RULE A'`: quotes inside the variable are not parsed (5519, W341, 2026-12-12).

### 6.2 I want to check the issue files, or rebuild the tracker page
```
python -I -X utf8 tracker/build.py --check [--owners]
python tracker/build.py && git add tracker/index.html tracker/closed.js        # cmd/PowerShell: tracker\rebuild.cmd
python -I -X utf8 tracker/server/server.py status                              # MC: start | restart | stop | log --since 2h
```
`--check` writes nothing: 2.6-2.9 s for 1,215 issues, exit 1 on a parse error; from 2026-11-22 a done ticket without
`actual_h` is an error. The page is rebuilt on every issue change; the tracker server (`http://127.0.0.1:8642/`)
rebuilds within 2 s · 0660 (2026-11-21) · `[L]` check, status · [tracker/README.md](../../tracker/README.md),
[tracker-server.md](tracker-server.md).

### 6.2a (removed 2026-12-05) A release on the tab Releases
The tab Releases and the tracker's `releases/` folder were removed on the owner's word on 2026-12-05: there is no release file
to edit. History: [tracker-server.md](tracker-server.md) section 7.

### 6.3 I want to hand back, or send a merge request
- Task hand-back: `ticketq.py handback` (6.1) with `--acceptance-file`, `--research`, `--lost`, `--actual-h`; push the
  branch; `python -I tools/visualcheck/visualcheck.py list --issue <t> --result undescribed` prints nothing; COMMON
  rule 31's monitor line (6.5); rule 32's runbook line in "time lost".
- MERGE-REQUEST (lead to MC): the template in [MASTER-COORDINATOR-HANDOFF.md](../../docs/MASTER-COORDINATOR-HANDOFF.md)
  section 4.6, posted with `ticketq.py post <epic> --by lead-<epic> --kind note --to MC --text "MERGE-REQUEST ..."`;
  its gates, run on the branch head: the last line of
  `python -I tools/export/check.py --rev HEAD --since main --require-terms --no-env-terms` (about 45 s; exit 0 merge,
  1 private content, 2 setup wrong) and, when `tools/` changed,
  `PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -m pytest -q -p no:cacheprovider tools/harness/tests/test_safety_static.py`
  (pytest only: `unittest discover` runs 0 tests and prints OK) · `[L]` export gate 2026-11-21 ·
  [upstream-export.md](upstream-export.md).
  Rule `emulator-name` (0937, 2026-12-18, D356): the name of the test copies' Steam emulator in an exported file (notes,
  code, data) fails the check; write "test copy" or "test instance". Evidence folders, the tracker and the decision log
  are private and may name it; command names such as `--gbe-dir` are no finding.
  **A hotfix cut from a commit before 0937** (0.1b9 and 0.1b9h1's line) fails the whole-tree check that `package.py` runs:
  `check.py --rev 8bc96ff34` gives 40 such findings in 22 files `[L]`, all already public in that export. The cut takes
  0937's commit of the exported files with it (notes and two comments of proxy tests, no product code; on `8bc96ff34` it
  conflicts in `headless-and-parallel-testing.md` 3.8 and the cut has no `mt-ai-c12.md`), never a weaker check.

### 6.4 I want to check every commit of my branch for private details before pushing
Grep every commit, not only the final diff; any hit means squash (the MC decides). Machine names are Windows default
names in capitals with a digit; the words `desktop-`, `laptop-` and `LAPTOP-REQUEST` are not hits:
```
git log -p --no-merges main..<branch> | grep -nE '(^|[^A-Za-z0-9_])(DESKTOP|LAPTOP|WIN)-[A-Z0-9]{7,11}([^A-Za-z0-9_]|$)' | grep -E '(DESKTOP|LAPTOP|WIN)-[A-Z]*[0-9]'
git log -p --no-merges main..<branch> | grep -niE '[a-z]:[\\/]+users[\\/]+[a-z0-9]' | grep -viE 'users[\\/]+(public|default)\b'
P=$(awk '!/^#/ && NF>=2 {print $2}' "$USERPROFILE/c5-ops/export-private-terms.txt" | paste -sd'|'); git log -p --no-merges main..<branch> | grep -niwE "($P)"
```
Read the hits of the third line, do not count them (the repository URL carries the handle). Never paste raw matches
into a note. `grep -F -f <(...)` crashes Git Bash's grep: use the `-E` form · seconds · `[L]` on main's last 20
commits, 2026-11-21 · rules from `tools/export/check.py` (user-path, machine-name, terms) and
[upstream-export.md](upstream-export.md) 2.2.
A branch that merged main also needs its merges read, per parent (the MC's check is "every commit, -m per parent"):
`git log -p -m --format='COMMIT %h %p' main..<branch>` through the same patterns, then sort each hit by its commit. A
hit in a merge commit's diff against one parent, in a file the branch's own (`--no-merges`) commits never touch, is
main's own text: say so in the request. A hit in an own commit means SQUASH · seconds · 0615 (2026-11-21,
epic-0615-lw-2: 0 own-commit hits; 113 merge-diff hits, all in main's tracker files) · `[L]`.

### 6.4a I want a fork clone that commits as the handle and cannot push the owner's private identity (D329, 5288)
Right after every `git clone` of the Community-Patch-DLL fork the project makes (a `--shared` clone of your own, a take's
clone, a release or export clone; its git worktrees share the setting), before the first commit in it:
```
python -I -X utf8 tools/fork/fork_identity.py set <fork clone>        # handle identity in the clone's own config + pre-push check; prints the state
python -I -X utf8 tools/fork/fork_identity.py status <fork clone>     # read only; exit 0 = handle identity, hook current, no unpushed private commit
python -I -X utf8 tools/fork/fork_identity.py check <fork clone> [--remote <name>] [<rev>...]   # the push check by hand (default HEAD)
```
Without it a clone inherits the workstation's global identity (the owner's private one): test build 2's tag commit and
five P5/P6 commits of 2026-12-05/06 were pushed that way. The hook refuses a push whose new commits (or annotated tag)
carry the owner's private e-mail or real name as author, committer or tagger; outside authors keep their names (D346),
history already on a github.com remote passes, nothing pushed is ever rewritten. It reads the private identity at run
time only (environment `VP64_PRIVATE_EMAIL`/`VP64_PRIVATE_NAME`, the global git config, the canonical clone's config)
and fails closed when none is known. Never push a fork clone with `--no-verify`. `set` refuses this repository (exit 2),
a non-repository (3) and a clone that already has another pre-push hook (4, left untouched) · seconds · 5288,
2026-12-06 · `[L]` on temporary clones (tests: `PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -X utf8 -m pytest -q
tools/fork/tests/test_fork_identity.py`, 22 tests, about 50 s) · [fork-commit-identity.md](fork-commit-identity.md).

### 6.4b I want a GitHub post under <handle> to carry the AI footer (D388, COMMON 34, 5355)
Before any permitted `gh issue comment`, `gh pr create`, `gh issue create`, `gh pr edit` or `gh api` write:
```
python -I -X utf8 tools/github/footer.py text <draft.md> --who mc|agent > <draft-signed.md>   # --who mc only for the MC on VP64 items
gh issue comment <N> --repo <owner/repo> --body-file <draft-signed.md>
python -I -X utf8 tools/github/footer.py check <post URL> [...]     # read only; exit 0 = every post ends with one of the two lines
python -I -X utf8 tools/github/footer.py edit <post URL> --who mc|agent --originals <dir> --log <file> [--dry-run]   # an older post: original JSON kept first
python -I -X utf8 tools/github/footer.py inventory --out <file outside git>   # every text by <handle>, read only (about 30 s)
```
`text` and `edit` leave a post that already ends with either line unchanged and replace an older free-form AI signature
(D388 point 3) instead of doubling it; `edit` refuses a post by another login (exit 2) and stops on a GitHub refusal
(exit 3) · seconds · 5355, 2026-12-07 · `[L]` 16 edits (tests: `python -I -X utf8 -m unittest discover -s
tools/github/tests -p "test_footer.py"`, 19 tests, under 1 s) · [github-post-footer.md](github-post-footer.md).

### 6.4c I want to replay the fork's lure moderation rules, or regenerate and check its workflow (5353)
```
python -I ops/fork-moderation/fetch_dataset.py --repo <fork owner>/Community-Patch-DLL --out C:/c5-64bit-work/5353/fork      # read-only GETs through gh; whole fork
python -I ops/fork-moderation/fetch_dataset.py --repo VoxPopuliTeam/Vox-Populi --out C:/c5-64bit-work/5353/upstream --pages 10   # newest 1000 of each list
python -I ops/fork-moderation/replay.py --data C:/c5-64bit-work/5353/fork --label fork --data C:/c5-64bit-work/5353/upstream --label upstream-sample --out ops/fork-moderation/replay-results.md --csv ops/fork-moderation/replay-results.csv
python -I ops/fork-moderation/make_workflow.py [--check]      # after any change to lure_rules.py
PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -m pytest ops/fork-moderation/tests -q
```
The `--repo` value for the fork is written out in `ops/fork-moderation/README.md` ("Commands").
Keep the downloaded data outside the repository (untrusted text, never committed). The replay exits 1 on a fixture
mismatch or on a hit in the full fork data without a "lure" verdict in the replay's `--verdicts` file (default
`verdicts.json` beside `replay.py`, made by hand when a hit needs one; none exists yet). Fetches
about a minute together, replay and tests under a second each · 5353, 2026-12-07 · `[C]` · install steps (the MC,
D389): `ops/fork-moderation/README.md`; design and results:
`research/07-architecture-decisions/architect-2026-12-07-issue-tracker-lures.md` section 9.

### 6.5 I want to stop my own background watches (COMMON rule 31)
```
python -I -X utf8 ops/monitors/orphan_monitors.py list --mine          # from your worktree: only its monitors
python -I -X utf8 ops/monitors/orphan_monitors.py stop --mine          # stops exactly those
python -I -X utf8 ops/monitors/orphan_monitors.py list --mine <scratch folder | ticket | worktree name | session id>
```
`stop --dead` across the machine is the MC's (MC-B on the MC's word). Stops only `tail.exe`, by exact pid · about
1 s · `[L]` list 2026-11-21 · the script's docstring and COMMON rule 31.
`--mine` (ticket 5231, 2026-12-05): with no value it is the caller's worktree (`git rev-parse --show-toplevel` of
the current directory, else the directory), and `list --mine` prints only the monitors that belong to it. Before
5231 `--mine` needed a value and `list --mine X` printed every tail (5224 got the same 5 tails, all 5219's, for
`5224` and for its worktree; 28 leftover tails were stopped by hand the same day). A monitor belongs to a folder when
its working directory, the file it follows, or a path in its own command line or in its starting shells' (bash, sh,
up to 4 levels) lies under the folder, not inside another git worktree nested in it (the main checkout does not own
`.claude/worktrees/*`). A ticket value means the worktrees whose branch or folder carries it as a token
(`task-5231-x`) plus any path with a folder name carrying it (`C:/c5-64bit-work/5231/...`); a UUID means a session's
folder name; another word must name a worktree or branch from `git worktree list`, else exit 2.
The working directory is read from the target's PEB (`NtQueryInformationProcess` → `ProcessParameters` +0x38
`CurrentDirectory.DosPath`, read-only `OpenProcess`); `[L]` 2026-12-05 on a stand-in Git `tail.exe` started with a
set working directory (the test suite). Not checked: whether an msys `tail` started after a `cd` inside `bash`
carries the new directory in its Windows working directory (the starting shell's command line names it in any
case), and no live `list --mine` against the workstation's real monitors: the implementer's permission system
refused running the tool live and a direct process-table query (5231, 2026-12-05) `[I]`.

### 6.6 I want to size, then remove, a worktree; clean a branch
```
du -sh <worktree>
git -C <worktree> status --porcelain --ignored | sed -n 's/^!! //p' | (cd <worktree> && xargs -d '\n' du -sh 2>/dev/null) | sort -h | tail
git worktree remove <path>
git branch -d <branch>
```
`git worktree remove` deletes git-ignored build output without asking (26 agent worktrees held 195 GB, 2026-11-21): size
it first. Merge alone, verify the merge's two parents in a second command, only then clean up. Never
`git checkout --`, `reset --hard` or `clean` in a worktree you do not own · `[L]` sizing on this worktree, 2026-11-21.
KEPT by every disk clean-up (D284/D365 checks), beside `keep/`, `pinned/` and `cand*`: `C:/c5-64bit-work/lock-source/`
(the lock source of 3.12, one `<c9>/` sub-folder per DLL lock commit, about 0.5 GB each; README.txt there). An older
`<c9>/` goes only when the MC names it · 5589, 2026-12-14.

Many agent worktrees at once (a clean-up of `.claude/worktrees`): squash-merged branches never look merged to git, so
prove per path that the content is on main, dry run first, then remove from the dry run:
```
python -I -X utf8 research/06-tooling-and-workflows/evidence/5418/wt_prove.py --repo <main checkout> --out C:/c5-64bit-work/<t>/dry.json \
  --skip-name <own agent id> [--skip-name <live agent id>] [--protect <folder name>]                 # read only, about 25 min
python -I -X utf8 perf/quietlock/quietlock.py run --who <me> --what "worktree removal" -- \
  python -I -X utf8 research/06-tooling-and-workflows/evidence/5418/wt_prove.py ... --from-dry C:/c5-64bit-work/<t>/dry.json --remove
```
Proofs, keep rules (locked, local changes, newest file under 2 h, open ticket under 24 h), the empty
`.implementer-worktree` marker that makes `git worktree remove` refuse, and every pass's counts:
[worktree-cleanup.md](worktree-cleanup.md) · 5418 (2026-12-10) · `[L]`.

### 6.7 I want hours per issue, the agents tree, or a query on the session log (read only)
```
python -I ops/measured.py [--days]
python -I ops/agents_view.py --text --no-tracker --out C:/c5-64bit-work/<t>/agents.html
python -I -c "import sqlite3,sys; c=sqlite3.connect('file:'+sys.argv[1]+'?mode=ro',uri=True); [print(*r,sep='\t') for r in c.execute(sys.argv[2])]" "$USERPROFILE/c5-ops/sessions.sqlite" "SELECT issue_id, role, started_at FROM sessions ORDER BY started_at DESC LIMIT 3"
python ops/report.py --no-timings --no-graph > report.md
```
`ops/db.py --sql` opens the database read-write and migrates it: prefer the `mode=ro` form. `ops/report.py` rewrites
the timings table unless `--no-timings` · seconds · `[L]` 2026-11-21 · [ops/README.md](../../ops/README.md),
[session-log-hooks.md](session-log-hooks.md).

### 6.8 I want the time for a log line
`date '+%Y-%m-%d %H:%M %Z'` (PowerShell: `Get-Date -Format 'yyyy-MM-dd HH:mm'`); never estimate a time (COMMON rule 11).
Project times are EST.

### 6.9 I want the upstream export (MC; nothing leaves without the owner's word, D168, D174)
`python -I tools/export/check.py --list`, `--rev main --require-terms --summary`;
`python -I tools/export/export.py --target <folder> --rev <rev> --dry-run` · `[L]` help ·
[upstream-export.md](upstream-export.md) 2-3, 9, 13.
A headless game from an export (0855, 2026-11-28): in the export folder `python -B 64bit/server/run_server.py
64bit/server/tests/specs/communitu79a-large-5005-6006.json --turns 2 --run <dir> --bin <server build>/bin --db <test db>
--loc-db <Localization-Merged.db or none> --game-dir <game folder>` (no descriptors there: `--db` and `--game-dir` are
required, or `C5_RELEASE=<descriptor file>`); start it through this checkout's `quietlock.py run --who <t>`, since the
export has no gate; about 10 s; three warning lines are expected · `[L]` · [upstream-export.md](upstream-export.md) 22.
The export's launcher check alone: `python -I -X utf8 -m unittest discover -s tools/export/tests -p
"test_exported_launcher.py"` (3.4 s).
The export's dependency guard (0856, 2026-11-28): `python -I tools/export/tests/export_deps.py [--rev <rev> | --worktree]
[--keep <new folder>]`: every exported argument-parsing script with `--help` in a copy of the exported files, and every
reference from an exported script to an unexported repository file against `tools/export/tests/export_refs_allow.tsv`;
last line `export_deps: PASS` (exit 0) or `FAIL (n)` with `HELP-FAIL`, `NEW-REF`, `STALE` lines; about 9 s; as a test:
`python -I -X utf8 -m unittest discover -s tools/export/tests -p "test_export_deps.py"` (12 tests, about 12 s, on HEAD:
commit first; `--rev` takes the export allow-list from REV but `export_refs_allow.tsv` from the working tree, so a
failing-first run of an older revision needs its list checked out) · `[L]` 2026-11-28, 2026-12-04 · [upstream-export.md](upstream-export.md) 23, 30.
The export commit on the public tip, the export tag, the ledger lines and the sync check (0873, D306, 2026-11-28,
`[C]` tests only, never run on the real fork). Since 5114 (2026-12-01) the public tip is `origin/master` (the fork's
default branch, where outside pull requests go) and `origin/x64` is a lockstep branch: `--fetch` fetches both, the sync
check refuses when `x64` has a commit `master` lacks, and the push moves both to the same commit (`summary.txt` prints
the one command); `--no-lockstep` on all three commands once `x64` is retired (upstream-export.md 28):
```
export C5_EXPORT_AUTHOR="<the owner's name> <<id>+<login>@users.noreply.github.com>"   # never committed
python -I -X utf8 tools/export/package.py --rev <rev> --fork-clone <own clone> --fetch --dll-branch <the pin's branch> --author-file C:/c5-64bit-work/keep/fork-author.txt --out C:/c5-64bit-work/<t>/package [--last-export <public commit>] [--landed <S>=<import commit>] [--drop <path>] [--keep-tip-outside <file outside 64bit/> ...]
python -I tools/export/sync_check.py before --fork <clone> --export-commit <E> --rev <rev> --manifest <out>/files.tsv   # again right before the push, after a fetch of master and x64
git -C <clone> push <remote> <E>:refs/heads/x64-export-<rev7> <E>:refs/heads/x64 <E>:refs/tags/export/x64-<rev7>  # MC only, then the pull request into master (runbook 1.13a, 5407)
python -I tools/export/sync_check.py after --fork <clone> --export-commit <E> --manifest <out>/files.tsv            # after the owner's merge, fetched back: master = the merge commit with E as second parent, x64 = E
python -I tools/export/import_patch.py --upstream <clone> --commit origin/master [--dll-out <file>]                  # an outside commit of master into a branch here
```
The first package on today's `master` needs `--last-export` (the ledger `ops/export/public.tsv` (created by the command) has no line of the earlier
pushes); exit 1 = a check refused (`<out>/sync-check.txt`), 2 = usage or "nothing to commit"; a release names the export
commit only once it is pushed · `--keep-tip-outside <path>` (5381, 2026-12-09, repeatable) when `sync-check.txt` says
"the export would revert its change to <path> (outside 64bit/)" for a fork-only file on the tip (`.github/...`) that the
pin lacks: the tip's entry is laid over every made commit (upstream-export-package.md 9.8; beta 8's three `.github`
files of fork master a8ccba471); name the SAME files again at every later export until the pin carries them, the
sync check does not ask twice (5408, 2026-12-10, 9.9 there; never `--squash-dll` then) · from the next export on, also the fork's root `README.md` (VoxPopuliTeam/VP64 PR 75, 2026-12-10: the root README becomes the `64bit/README.md` text with `64bit/` links; once merged, name `--keep-tip-outside README.md` at every export, or the export reverts it to upstream's old readme) · to run a newer package.py on a cut checkout: `<abs>/tools/export/package.py --root <cut
checkout> ...` (the take's export.sh: `PKG=<abs package.py> PKGARGS="..."`) · the tests: `PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -X utf8 -m unittest discover -s
tools/export/tests -p "test_[pi]*.py"` through `quietlock.py run` (about 8 min; one case: add `-k <name>`; `python -m
unittest tools.export...` fails under `-I`) ·
[upstream-export-package.md](upstream-export-package.md) 9, [upstream-export.md](upstream-export.md) 9.4. TRAP: the evidence
scripts `tools/export/evidence/0852/run_package.sh`, `tools/release/evidence/0759/export.sh` and `0853/export.sh` call the
old form: since 0873 they need `--from-base` (the default is now the tip).
The export package for the owner's read, and the two public commits made locally (4707, 2026-11-25), one command (since
0873 with `--from-base`):
```
export C5_EXPORT_AUTHOR="<the owner's name> <<id>+<login>@users.noreply.github.com>"   # never committed
python -I -X utf8 tools/export/package.py --from-base --rev <rev> --dll-branch export-e5-dll-one --fetch --out C:/c5-64bit-work/<t>/package
```
Needs the fork's `export-e5-dll-one` (0762) and `Release-5.5`; nothing is pushed (since 0873 the tag and the ledger lines
are written here) · about
51-70 s · `<out>/summary.txt` (the two commit hashes, checks, NOT AN EXPORT if the check found content), `owner-read.md`,
`pr.md`, `commit-1.txt`, `commit-2.txt`, `files.tsv`, `stage/64bit/`, the branch `x64-export-<rev7>` in `<out>/fork` (push
disabled) · 4707, 2026-11-25 · `[L]` · [upstream-export-package.md](upstream-export-package.md) 3-4. On the beta 5 cut C5
(0759): the two printed hashes go to `tools/installer/build_installer.py --source-commit <commit-2> --source-dll-commit
<commit-1>` (D261); the branch is never remade before 0760 pushes it (another date gives other hashes).
The pull request with the DLL fixes one commit each (D292, 0852, 2026-11-27): the local DLL branch `pr-dll` in a fork
copy of your own (D293's clone form), then the package keeping its commits:
```
C5_EXPORT_AUTHOR="<name> <<id>+<login>@users.noreply.github.com>" python -I -X utf8 tools/export/evidence/0852/make_branch.py --fork <copy> --variant scrub --branch pr-dll --fixes-branch pr-dll-fixes
C5_EXPORT_AUTHOR_FILE=<file holding that line> bash tools/export/evidence/0852/run_package.sh <copy> <new out folder> [--allow-findings]
```
Seconds, then 44 s · `run_package.sh` passes `--keep-dll-commits` and the two `--credit-author` e-mails of the open
upstream pull requests' authors · a worktree-isolated agent's guard refuses a command line holding a no-reply address
(the word in its domain): use the `_FILE` form · `[L]` · [upstream-export-package.md](upstream-export-package.md) 8.
The same branch on a new DLL pin, and the `64bit/` commit of a release's export on top of it (0885, 2026-11-28; D313/D314:
the MC pushes pr-dll with every x64 push):
```
git clone --shared --no-checkout <local fork clone> C:/c5-64bit-work/<t>/fork          # then fetch the pin if the clone lacks it
python -I -X utf8 tools/fork/fork_identity.py set C:/c5-64bit-work/<t>/fork            # D329 handle identity + push check (6.4a)
gh api repos/LoneGazebo/Community-Patch-DLL/compare/Release-5.5...master                # upstream re-check; and pulls/<n> of the credited three
C5_EXPORT_AUTHOR_FILE=<file> bash tools/export/evidence/0885/run_make_branch.sh <copy> <credit dir> [<pin, default 8459e414d>]
C5_EXPORT_AUTHOR_FILE=<file> bash tools/export/evidence/0885/run_package.sh export/x64-<rev7> <copy> <new out folder>
```
`<credit dir>` holds `up-<fork pick>.txt` = `gh api repos/LoneGazebo/Community-Patch-DLL/commits/<upstream sha> --jq
.commit.message` of the four credited commits · seconds, then the package · the fixes repeat 0852's hashes; the 64-bit
commit's message is `tools/export/drafts/commit-1.txt` (update it for a new pin first) · x86 builds `tools/export/evidence/0885/x86build.py
--repo "$(pwd -W)" ...` (an absolute `--repo`: a relative one is resolved in the fork copy and fails at once) · `[L]` ·
[upstream-export-package.md](upstream-export-package.md) 10.
The clean build of that package's commit 2 (4706's check; 0773, 2026-11-26): a local clone of `<out>/fork` checked out at
commit 2 (push URL disabled; a plain `git archive` copy is refused, since the builders take `--unlocked` only for a git
source), then in its `64bit/` (the export has no `perf/quietlock`, so `--link-place` names this checkout's: cleanbuild.py hands it to
`tools/x64-dll/build.py` as `C5_LINKPLACE_DIR`, which holds the one LTO link place for the DLL link alone (0848; 0824 had held
it from the server step until the DLL link ended); never wrap the whole build in a held place, as 0773-0777 did, which made
beta 5's links wait 37 min):
```
python -I tools/export/cleanbuild.py --out <new folder> --exe <golden 4390913 DX11 EXE> --exe <golden 26577625 DX11 EXE>
  --db <the descriptor's test_db Civ5DebugDatabase.db> --hand-review 26577625=<exe_tables>/26577625/hand-review.tsv
  --third-party <folder with deps/third-party.lock's 3 archives> --offline --repo-commit <main commit> --unlocked
  --link-place <this checkout>/perf/quietlock
```
About 10 min (609 s on 2026-11-26) · `cleanbuild: OK <out>/release` and its `SHA256.txt` · `[L]` ·
[upstream-export-clean-build.md](upstream-export-clean-build.md) 2, 4, 11.
The clean build as upstream would run it, without `deps/dll.lock` (0777, 2026-11-27): a plain copy of the fork branch
(`git --git-dir=<fork>/.git archive --format=tar -o <t>/dll.tar origin/export-e5-dll-one`, then
`tar --force-local -x -f <t>/dll.tar -C <folder>`), the export into `<folder>/64bit/`
(`tools/export/export.py --target <folder> --rev <rev> --groups product --dry-run --allow-findings`), then
`rm <folder>/64bit/deps/dll.lock`; in `<folder>/64bit/` the command above without `--unlocked` (git or a plain copy
both work). Step 2b regenerates the proxy model (about 3 min; LOUD when it writes `proxy/model`), `cleanbuild.log`
names the purity result (`skipped (upstream source drops N audited rows ...)` on export-e5-dll-one). The proxy model
alone: `python -I proxy/build_proxy.py --model-only --src <DLL source> --out <dir>` (only without the lock) ·
`[L]` · [upstream-export-clean-build.md](upstream-export-clean-build.md) 12.

### Flash scorer edge rule (ticket 0906, 2026-11-29)

- The edge tests, about 30 min with recorded frames: `PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I perf/quietlock/quietlock.py run --who <t> --what 'flash edge tests' -- python -I -m pytest -q -rs perf/flash/tests/test_flash_edge_0906.py`
- `FLASH0906_SCORES=<file>` writes every scoring's numbers to a file; `FLASH0906_0868`, `FLASH0906_C5D` and `FLASH0794_D5CB` point the test at the recorded frames.
- `flashscore.py ... --no-edge` scores the pre-0906 way.

### Focused vs unfocused frame-time job on oldpc (ticket 0945, 2026-11-29)

1. `SHIP=<dir> bash server/evidence/0945/mkship0945.sh` lays out a release payload's files (hash-checked).
2. `SHIP=<dir> OUT=<dir> ARMS='P S' BLOCKS='N20,F30,f20,n20,F30' [WHEEL=-30] bash server/evidence/0945/submit0945.sh` (about 10-12 min a job plus queue; the proxy's counter snapshot every 100 ms in the f/n blocks; focus switched with tools/hi/realinput.py focus_game and a decoy window, guard off, off the workstation only).
3. `bash server/evidence/0945/derive_oldpc.sh $PWD`, plus `burst0945.py RUNDIR f3`.
Trap: editing submit0945.sh while a series runs breaks that series' tail.

### Input delay of another program while the game runs (ticket 5229, 2026-12-05)

- The owner's own session, read only (D380, facts only): `python -I -X utf8 perf/evidence/5229/owner_session_focus.py
  "<My Games>/Logs/VP64/run/<run folder>" ["<My Games>/Logs/shell_composite.log"]` (under 10 s): frames a second, the
  server's render-thread CPU and the EXE's lockstep waits, split by the focus that the proxy's kbhook lines give. Pass
  the paths as `C:/...`: a `/c/...` path with an apostrophe is not converted by Git Bash.
- The probe: `python -I -X utf8 perf/evidence/5229/inputprobe.py run --out <dir> --seconds 60 [--watch
  CivilizationV_DX11.exe --watch server.exe]` (a window takes the foreground, SendInput from a second process: mouse
  moves at 125 Hz and F13 every 100 ms; then the analysis line per measure; exit 0 data, 1 a step failed, 2 arguments).
  `run --dry-run` checks the analysis without a window or input (under 1 s). SendInput reaches the input desktop:
  oldpc or a workstation window MC-B scheduled, never while the owner is at the workstation. `DWM_TIMING_INFO`'s
  `cbSize` is 292 (pack 1); 288/296/300 give E_INVALIDARG.
- The oldpc series (game arms through 5197's chain): `SHIP=<new dir> bash perf/evidence/5229/mkship_5229.sh` (0.1b7
  from take 5083r's layout, hash-checked, seconds), build `tools/harness/native` in the worktree first (the series
  refuses without `bg_helper32.exe`), then `GRANT=<MC-B's entry> SHIP=<dir> OUT=<dir> REPS=3 [ARMS="nogame stock b7
  b7cap30 b7fj0 ..."] bash perf/evidence/5229/series_5229.sh` (run_in_background; a nogame job about 4 min, a game job
  about 9 min on tb1-55 with VP55-HUGE_0350-B; ten jobs 84 min, 2026-12-05), then `python -I -X utf8
  perf/evidence/5229/an_5229.py <OUT> --json <file>`. Traps met: `Map.GetGridWidth` does not exist in the game's Lua
  (`Map.GetGridSize()` returns both); the huge save's AI phase lasts only about 25-30 s, so the probe must start before
  `turns.end_turn`; `turns.turn_state` right after `end_turn` still reads the human's turn.
- The passive census (2026-12-06, read-only: no visible window, no input, no admin): `python -I -X utf8
  perf/evidence/5229/census.py --out <dir on C:> --seconds 600 [--watch server.exe CivilizationV_DX11.exe] [--rawinput]`
  (one JSON line a second: hooks with owner process, CPU, busiest processes, DWM compositions, timer resolution, per-disk
  latency and queue, dirty pages, free space, a NORMAL thread's wake-up lateness); `--summary <dir>` prints one line a
  minute; `--once` prints the hook census. `--rawinput` observes the owner's input timing (no key codes): only on MC-B's
  GO. Trap: `DWM_TIMING_INFO`'s frame counters advance one per call on build 26100 (use DwmFlush). A run under 10 s
  gave only 1-2 rows (interpreter start and the first full process pass); use 15 s or more.
- Census options added 2026-12-06: `--hookthreads` (each hook owner thread's state every 250 ms), `--gpu` (GPU engines
  per process), `--drives CD` (free space; leave F: out while it must stay quiet). No process is opened.
- Calibrate the raw-input sink on a test machine (never the workstation: it injects input and installs test hooks):
  `TB_BY=<you> python -I -X utf8 tools/testbed/tb.py --host oldpc submit --grant <entry> --headed --name "5229 hook
  calibration" --timeout 1200 -- "%TESTBED_PYTHON%" perf/evidence/5229/hookcal_5229.py job` (about 4 min), fetch, then
  `python -I -X utf8 perf/evidence/5229/hookcal_5229.py summary <fetched>/out`.
- Which processes hold files open on a drive (read-only, no admin): `python -I -X utf8 perf/evidence/5229/fhandles.py F`
  (about 30-60 s with 670 k handles; disk files only, so it does not block on pipes).



4781 (2026-12-02, `[L]`, W225): an options default live, and four traps met on the way
(a) A live check of an options DEFAULT (the file without the key): `sh server/evidence/0042/4781/build_live_4781.sh` (the 5.4.8 product layout, about 9 min), then per session `INSTANCE=<inst> sh server/evidence/0042/4781/live_4781.sh K1D|K1U|K2|K3 <tag>` (run_4781.py's arm d: the release set with the ServerUnits line removed; 15-20 min for the Tiny sessions, 70 min for 30 huge AI turns). TRAP: run_4757's check_arm refuses any options file without a ServerUnits line ('ServerUnits unset, arm d wants 1') before the launch; run_4781.py replaces that check for arm d.
(b) TRAP: a city's ranged strike cannot be re-armed within one turn by City:SetMadeAttack(false): the second and third DoTask(TASK_RANGED_ATTACK) give no RunCombatSim. One bombard-then-melee case per turn.
(c) The dead-entry repair count (5102) of a whole live timeline: `python -I render/build.py --config Release --target unitanim --build-dir <F: dir>`, then `unitanim play --timeline <big>/anim-<S>-<tag>/server.c5anim --game <render_game_dir> --db <the instance's cache/Civ5DebugDatabase.db copy> --out <F: dir> --no-c5units`; the count is 'dead_entry_repairs N' at the end of stdout, the lines on stderr. A 30-turn huge timeline: 149,695 frames, 88 min, about 67 GB of CSV (programs.csv): out on F:, delete programs/status/masks.csv after. The replay's dice differ from the live run's (18.73).
(d) After a pin move on main, an all-builders phase 1 on the new pin from copies (no LTO of one's own): the take's `C:/c5-64bit-work/<take>/src-x64-<pin>` and `F:/c5-64bit-work/<take>/std/hot<N>/build/x64-<pin>/deps` (build_all release-pgo output), e.g. 5087's for d351d20b3; `C5_4781_SRC=... C5_4781_DEPS=... bash server/evidence/0042/4781/allb_4781.sh 1` (503 s beside other jobs).
(e) A huge AI-turn session overwrites the copy's AutoSave_Post_<turn> files of earlier sessions on the same save: snapshot ModdedSaves/single/auto (and Saves/single/auto) with SHA-256 first and put the overwritten files back by hash after (W225's snap.py / snapcmp.py / snaprestore.py in C:/c5-64bit-work/0042/w225, not committed).

5088 (2026-12-02, W223): two route S rider tools
(a) A one-long-frame stall sweep, offline `[C]`: `sh server/evidence/5088/hitch5088.sh` runs kn_kill_b with ONE frame of 0.7 s at frame F = 60..110 (seed 1) and writes `hitch-sweep.txt`; on main 4593ba249, 24 of 51 end at the 12 s limit (ticket 5122).
(b) Per-phase rider times from a live controller timeline `[L]`: `python -I server/evidence/5088/live/phases5088.py` (the last rider at its line after the charge starts, per case; compares two runs, as `phases-w223bp-vs-w212bp.txt`).

TRAP (5303, wB-5300, 2026-12-02): before a launcher stop, signal a proxy snapshot (`python -I proxy/tools/proxy_snapshot.py --pid <EXE pid> --label <label> --log-dir <run folder>`) or the proxy's per-method totals of that session are lost; touch a chunk driver's STOP file before any relaunch · `[L]`.

5146 (2026-12-02, `[L]`): a road extra's live off / on smoke and a feed-side option
(a) Product-path smoke of a road look on a mods55 instance, off and on arms with the camera on the plots that differ:
`INST=<inst> bash server/evidence/5146/live_5146.sh claim | begin | prep | opts Extras.<Key>=<v> | run TAG | end` from the
worktree root (begin snapshots ModdedSaves/single/auto + auto/prev with copies and SHA-256, end puts them back by hash and
moves new files out; the save is a copy of `keep/vp55-saves/HI-KIT-MEDIEVAL-LARGE-55-T200`; about 3 min a launch, 10 min in
all). The root comes from `pool.py list` (c5h-55-c is on C:). Needs the worktree's harness bin (the fresh-worktree build
above); without it `cli.py launch` stops on `bg_helper32.exe is missing`. `conn_any.lua` lists the connection plots the
DLL hands over as plain (that save: 3, all on nobody's land).
(b) A new feed bit and its option, with every unit test that needs no game copy: `bash server/evidence/5146/allb_5146.sh
1 | 2a` (1 = build_server on copies of the pin's source and deps, 80-253 s; 2a = extras, feed and remote feed tests plain +
ASan, test_options x86 / x64 + ASan, the schema test, options boot, ui record, about 10 min); `run_remote_feed_test.py
--fork <a fork clone holding the lock's commit>` instead of `--src`.
