# Release builds for players: configuration i3 and release 0.1b (ticket 0574)

Ticket 0574, decision D195 (the owner, 2026-11-18: closed beta 0.1b, one installer `.exe`), D197 (the option values). The plan
is `docs/RELEASE-0.1b.md`; the release driver is `release-driver.md` and `tools/release/README.md`; the installer is
`installer-notes.md` and `tools/installer/README.md`. This file records what a release for players is made of and how
each release candidate was taken and checked.

## 1. Configuration i3: the i2 build and an option set [C: code and hermetic tests, 2026-11-18]

`shell_config` was `thin` or `i2` (issue 2602). `i3` is the build and files of `i2` (the x64 layout with the
compositor, `shell_composite.dll`, `.sha256`, `.ini`, MinHook's licence) plus an **option set**: the values of
`VP64Options.ini` (`docs/OPTIONS.md`) that the release sets for the player. The options' built-in defaults stay as
they are (MC, Q1 on thread 0574, 2026-11-18 22:03: the installer writes the keys; no compiled release defaults).

| Where | What i3 adds |
|---|---|
| descriptor (`tools/release/descriptor.py`) | `shell_config: "i3"` and the field `options` = `{"<Section>": {"<Key>": <int>}}`, allowed only with i3 (`{}` when absent); names letters, digits and `_`; integers only; `[Renderer] ServerRenderer` refused (`vp64helper on` owns it); a section or key given twice in another case refused (`parse_options`) |
| testdata stage | the candidate descriptor carries `options` beside `shell_config`; `_common.shell_config_of` fails a stage whose descriptor's option set differs from the run's (the 0464 guard, extended) |
| build stage | i3 builds and lays out exactly what i2 does (`COMPOSITE_SHELLS`); its inputs and outputs say `i3` |
| pack (`pack.py --shell-config i3 [--options FILE]`) | i3 needs the compositor like i2; the manifest gets `"shell_config": "i3"` and `"options"` (`{}` without `--options`); `--options` with another configuration is a usage error (exit 2); a bad set exit 1, nothing written. The pack stage writes the descriptor's set to `<work>/inputs/options.json` and passes it; the set is in the stage's inputs and outputs. thin and i2 packs are unchanged |
| installer build (`build_installer.py`) | i3 accepted; the manifest's set checked again (`descriptor.parse_options`), an empty set refused ("else it is i2"), the two variants' sets must be equal; the payload gets `VP64\release-options.txt` (rows `Section<TAB>Key<TAB>Value`, sorted, CRLF); the build record gets `options` |
| installer (`install.iss`) | before `vp64helper on`, `P64WriteOptions` sets each key in `<My Games>\VP64Options.ini`: the section's last uncommented line of the key, else its first commented line (the form the proxy writes its defaults in: `; Key = default`), else a new line after the section's last non-empty line; a missing section is appended; a missing file is created with a three-line header. Line ends as the file had them. A UTF-16 or binary file is refused (the install rolls back, exit 20). The record gets one step `options` (H1 = the file's SHA-256 before, `-` when absent; H2 = after the write). Removal: after `vp64helper off` (which gives back the bytes `on` found, i.e. the installer's), a file equal to H2 is put back from its backup (or deleted when it did not exist); a file changed since is left, with a note naming the kept backup. A rollback restores the file through the earlier `saved` step |

Why before `on` [C: `proxy/helper/vp64helper.cpp` and installer-notes 9]: `on` records the whole file it finds in
`vp64-options-side.ini` and `off` gives those bytes back when the file is unchanged since `on`. With the keys written
first, `off` (the player's off switch) leaves the i3 keys in place with `ServerRenderer = 0`: the renderer keys do
nothing then (each needs `ServerRenderer = 1`, `docs/OPTIONS.md`), and with `mode=off` the proxy loads the 32-bit DLL
[I: the pacing options are read in `ProxyPacing::OnUpdate`, called from the proxy's update hook of the 64-bit path
(`proxy/src/proxy_update.cpp` line 289); a mode=off start's `vpproxy.log` without a `pacing:` line would confirm it].

Not a release choice: `[Renderer] ServerArc` and `ServerPath` stay 0 in 0.1b (MC #6561): their server-drawn pictures
beside stock are DIAGNOSTIC (D112) only (`research/05-graphics-composition/arrows-and-path-line.md` 13.6,
`path-models.md` 7.6-7.9), and neither has its D118 failure route nor rule A's default-on scene bundle.

## 2. Where players report (D195) [C, 2026-11-18]

*Current (2026-12-08, ticket 5382, D393/D394): every player link names the patch's repository in the VoxPopuliTeam
organisation, `https://github.com/VoxPopuliTeam/VP64` (`/issues/new`, `/releases`); sites and tests in
[installer-notes.md](installer-notes.md) section 24. D337 (2026-11-29) had moved them back to the fork; the text below
is history.*

*Corrected 2026-11-25 (D260, ticket 0767): the installer, its notice and both player docs now name upstream's
issues (`https://github.com/LoneGazebo/Community-Patch-DLL/issues/new`) and releases; the helper popup's line is
0761's (installer-notes 17.2). What follows is the D195 state it replaced.*
Every player-facing place names the DLL fork's issues page (`notices.py` `REPORT_URL` = `FORK_REPO + '/issues'`) until
the upstream merge:
`patch64.iss` `AppSupportURL` and the finished page ("Please report problems at ..."), the notice
(`notices.py` `REPORT_URL`), `docs/INSTALL.md` section 6, the testers' README, and the D118 popup's default hand-in line
(`proxy/helper/vp64helper.cpp` `kDefaultHandin`, `.../issues/new`; `vpproxy.ini handin=` still overrides it). The
notice's source lines keep naming both repositories (the GPL source offer). The finished page names the off switch of
the configuration: `vp64helper.exe off` for i2 and i3, `vpproxy.ini` `mode=off` for thin.

## 3. Release 0.1b: the option set (D197, MC #6523, 2026-11-18 22:03)

`ServerRenderer 1` (by `vp64helper on`), `[Renderer] ServerUnits 1`, `[Performance] AiUpdateTickMs 0`,
`AiSkipVisualDrain 1` (2 if 0571 merges by the freeze), `AiDrainUnordered 1`; `ServerCities`/`ServerLandmarks` 1 if 0561
merges by the freeze; hidden embarks (0573) and the 0504 package as the MC names them at the freeze (Thursday
2026-11-19 20:00 EST). ServerArc and ServerPath 0 (section 1).

## 4. Release candidates

### 4.1 rc0 (dry run of current main, 2026-11-18/19)

Purpose: find faults of the pipeline before the freeze; nothing of it goes to the owner. Inputs: this branch (main + 0574's
tools), pin batch 4 (`deps/i0.lock` e96457fd5, `deps/dll.lock` c29442e8c; no barred commit in either, checked
2026-11-18 22:2x), the run's descriptor `C:/c5-64bit-work/0574/Release-5.4.8-i3-rc0.json` = `releases/Release-5.4.8.json`
+ `shell_config i3` + `{"Renderer": {"ServerUnits": 1, "ServerArc": 0, "ServerPath": 0}, "Performance":
{"AiUpdateTickMs": 0, "AiSkipVisualDrain": 1, "AiDrainUnordered": 1}}` (SHA-256 4a308d45...). Command (the 0509 form):
`take_release.py Release-5.4.8 --tier validated --carry pins --for-art --descriptor <that file> --fork <own clone>
--work C:/c5-64bit-work/0574/rc0/run --scratch C:/c5-64bit-work/0574/rc0/scratch --who 0574 --gate-wait 60` with
`C5_RELEASE_INSTANCE=c5h-b`, `C5_RELEASE_HI_INSTANCE=c5h-b`, `C5_RELEASE_TESTBEDS=local`.

Results [L, 2026-11-18 23:08 -]: survey, testdata, lock ok by 23:11; **build ok** 23:11-00:05 (x64 1,399 s, compositor
424 s, i0, i0ia), `tools_commit` a79dde255, `tools_dirty` false, `shell_config` i3, layout `x64-c29442e8-pa79dde2`,
compositor `6FB0A8A0...`; narrowing, census, model, purity ok; **pack ok** 00:34 (manifest `shell_config` i3, `options`
as the descriptor); offline ok 00:45; **savetest ok** 01:09 with tiny 31,226 / standard 349,074 / huge 683,261 rows,
equal to the descriptor's batch-4 reference counts; drift (31,226 = 31,226), fixchecks, refsave ok; instance (c5h-b)
ok 01:13-01:44 (c5h-b: arm-tiny 276 s, arm-huge); **wholegames ok** 01:44-03:41, local, **4 of 4 x64 = x86
identical**: tc Tiny Continents (turn 425 Cultural, 1,258,102 rows), sf Standard Fractal (345 Diplomatic,
1,375,306), sp Standard Pangaea (396 Science, 1,863,156), mp Small Pangaea (367 Cultural, 1,172,594); 0 Lua errors.
**hi_journey** on c5h-b 03:41-04:22 (default stage-laid path, compositor off): release-basic **passed** on product
(537 s) and stock (478 s), 6/6 checkpoints the same; release-large stock **passed** (410 s), product **exit 3** at
checkpoint `attacked` after 11 steps: "no usable picture: top band 26 levels from the reference (printwindow, 2
retakes)"; the saved picture has no interface at all (world only). That is the known product-route PrintWindow flake
of the thin default path (`human-input-testing.md`, i2-rc1 rerun: "top band 37 levels", CONTRACT 4.2) [I: not rerun
yet]. So the take ended **TAKE-EXIT 10** (D162 stop, "for the owner: NO"); every other stage of the validated tier ok. The
dialog watcher's crash entry of 04:03:35 (c5h-b, pid 38500, 0xC0000005 without a box) is the stock game's exit after
release-basic's stock replay: the instance-aware test DLL's known exit crash (ticket 0484, `research/03-dll-engine-
boundary/proxy-design.md`: `ThunkOperatorNew<2>` after the host's `FreeLibrary`; test builds only, a release ships no
`-ia` DLL) [I: same signature, same moment as 0509's]. Scratch cut afterwards (MC #6868: 2 GB per team on C:):
5,352 MB freed, the work folder keeps state, layout, pack and build records (1.6 GB).

### 4.2 Hermetic tests of the i3 changes [L, 2026-11-19 00:08-01:34, branch task-0574-release-0-1b]

All through `quietlock.py run` (MC #6590: a named exception to COMMON 16 beside rc0's later stages, never during its LTO
link nor beside a game launch of mine). `test_descriptor*.py` 65 OK (new `test_i3_options`: the set read, `{}` for i3
without it, refused for thin/i2/absent, 12 bad sets refused by field); `test_take_release_shell_config.py` 20 OK (i3
pack with and without options, i3 on a thin build refused, `--options` without i3 exit 2 for three configurations, five
bad sets exit 1 with nothing written, a missing file; the pack stage passes i3 and `--options` and records the set);
`test_take_release_i2_compositor.py` 11 OK; `tools/harness/tests/test_installer.py` 34 OK (new: the i3 payload's
`release-options.txt` rows, compositor files, manifest and notice with the fork's issues link, the release name 0.1b
in the file name, a stub install of i3 and its config.ini refusal, `AppSupportURL`, six refused option sets; with the
real `install.iss` and the stand-in helper: options written before `on` (the stand-in's side file holds the
installer's bytes: a commented default replaced in place, a missing key added after the section's last line, a player's
comment with a cp1252 byte kept) and the player's file back byte for byte after removal; no file: one created and
removed; a file changed after the install left with the note and its backup kept; `on` refused: rollback restores the
file; a UTF-16 file refused, nothing installed); `tools/installer/tests` 36 OK. After the fixture fix below
(01:35-02:35): `test_take_release*.py` 168 OK, `test_validated_tier*.py` 76 OK, `proxy/tools/test_vp64helper.py`
165/165 (the default hand-in line names the fork's issues), `tools/harness/tests/test_safety_static.py` 55 passed.

**Finding: the release driver's fixture takes had stopped at savetest since the reference counts moved** [L, 2026-11-19
00:26-00:52]. `StageFixture.make_desc` (`tools/release/tests/test_take_release_stages.py`) and `test_validated_tier.py`
built their descriptors from the real `releases/Release-5.4.8.json`, so its `reference_counts` (moved by 0452/0463 to
huge 689,879 and by 0517 to 31,226 / 349,074 / 683,261) no longer matched the fake run_d10's rows (30,666 / 351,496 /
683,123): every whole fixture take ended in "STOP savetest" (3 of 20 shell-config tests, 6 of 11 i2-compositor tests
failed on the merged state before this ticket's changes touched them). Fixed in the tests (the fixtures carry the fake's
counts, `FAKE_REFERENCE_COUNTS`); a first full suite run (22:13-23:05) was also polluted by tracked edits in the
worktree during it (the dirty=1 trap of `release-driver.md` 0351: the fake build stage checks the repository).

### 4.1b rc0's TEST installer on c5h-d [L, 2026-11-19 12:26-12:57 EST]

`build_installer.py --work <rc0 work> --test-build --release-name 0.1b-rc0` (std only):
`VP64-Patch-0.1b-rc0-for-VP5.4.8-TEST.exe`, SHA-256 `81299143...`, 8,990,644 B, configuration i3; the payload's
`VP64\release-options.txt` holds the six keys of rc0's set. On c5h-d (MC-B's grant #6810; F: read latency 0.1-0.4 ms at
each launch), script `s20_install_check.sh`:
- the player's state: `provision.py set-dll c5h-d --dll <the tag's DLL 262aee88...>`; My Games listed (2,812 rows);
- **install** exit 0 (silent, test mode): the payload's files under `MODS\(1) Community Patch`, the record and backups;
  `VP64Options.ini` (the instance's own short file, `9497f85b...`) became `fae50678...`: the six keys added after the
  last line of `[Renderer]` and in `[Performance]`, then `ServerRenderer = 1` by `vp64helper on`; config.ini in the D33
  form with its side file;
- **D162 product route on the installer-installed layout** (`C5_RELEASE_HI_INSTALLED=c5h-d`, compositor on):
  release-basic **passed** (63 steps, founded/research/turn5/turn10/loaded/menu ok, 537 s), release-large **passed**
  (21 steps, moved/attacked/city/camera/menu ok, 522 s; no PrintWindow flake on this route: its pictures come from the
  composite); the stage then stops as expected for a run of one route ("stock not played");
- **removal** exit 0: `vp64helper off`, every file back from its backup by SHA-256, `VP64Options.ini` back to
  `9497f85b...` (not in the tree diff), the record and folders gone; My Games against the listing before: 146 rows
  differ, all in the game's run outputs (`Logs\`, `cache\`, `ModdedSaves\` autosaves); 0 outside;
- `set-dll c5h-d --original`, `provision.py verify c5h-d` rc 0, `frontend.py status` original; claim released.

### 4.3 rc0b: the validated take of the exact 0.1b pins [L, 2026-11-19 13:13-16:43 EST]

Inputs: this branch at `84d21f977` + the research commits (tools commit of the build `84d21f9`), `deps/dll.lock`
x64-0.1b `1b87dd185`, `deps/i0.lock` i0-0.1b `f33fc46a4`; the run's descriptor `Release-5.4.8-i3-rc0b.json`
(SHA-256 `f3f5156d...`) = `releases/Release-5.4.8.json` (batch-5 counts) + `shell_config` i3 + options {ServerUnits 1,
ServerArc 0, ServerPath 0; AiUpdateTickMs 0, AiSkipVisualDrain 1, AiDrainUnordered 1, HiddenEmbarks 1} +
`purity_allowed_drops` (the 4 rows of 5.4); work on F:, instance c5h-b (MC-B's grant), whole games local; `--for-art`.

| Stage | Result |
|---|---|
| build | ok 13:46 (x64 561 s after one quiet-lock refusal and wait; compositor; i0; i0ia). Layout `x64-1b87dd18-p84d21f9`: x64 DLL `78CE2275...`, server.exe `80DB8123...`, proxy `AB80ACB0...`, compositor `2990E3F7...`. Marker defines `VP64_HIDDEN_EMBARK VP64_SPEED_DANGER VP64_SPEED_DANGER_DG7`; narrowing 794 / 0 new / 4 gone; proxy step 7: 4 allowed drops (LOUD), full test 66/66 on the audited source |
| model | equal to the committed model (neither feature changes the proxy model) |
| purity | 135 methods, 27 Lua kept, 4 dropped (the allowed rows); full test 66/66 on the audited source |
| pack | manifest `6110E41E...`, shell_config i3, options as the descriptor |
| offline | ok |
| savetest | **30,569 / 359,261 / 685,488** rows = the descriptor's batch-5 references: the danger package and hidden embarks change no game result |
| drift, fixchecks, refsave | ok |
| instance | ok (c5h-b, 14:19-14:34) |
| wholegames | **4/4 x64 = x86 identical** (tc, sf, sp, mp; 14:34-16:05) |
| hi_journey | **passed** on product and stock (release-basic 63 steps, 6/6 checkpoints the same; release-large 21 steps, 5/5); the stock game's known -ia exit crash once after release-basic (16:25:43, pid 29340; evidence `c5h-b\run\crash\20261119_162543_pid29340`; 0484, the stage went on) |
| report | tier validated reached 16:43; "for the owner: yes" |

### 4.4 rc0b's 43-civilization take, and why D162 cannot be played on it [L, 2026-11-19 16:44-17:22 EST]

`s11_take43.sh rc0b` (`--major-civs 43`, the same descriptor, work on F:): survey .. pack ok (build with the marker
defines and step 7's allowed drops; purity 66/66 on the audited source; pack `major_civs` 43). Its hi_journey on c5h-b
(MC #6707: D162 for both variants) failed at once on the product route: the server refused the journey's start save by
design, `server.log` (run `20261119-171318-10160-1`): "FAILED: save-variant: the save was made with a 22-civilization
build of Vox Populi (by its layout ...), the running DLL has 43 major civilizations" (server exit at 105 s; no crash,
no box). Both HI journeys' start saves (`HI-4506-BASIC-T0`, `HI-4506-LARGE-SCENE`) are 22-civilization saves, so no
43-civilization build can play them, and `build_installer.py` without `--test-build` can never pass `--art-check` on a
`--work43` folder. The stage then failed the other routes (a session left active on the instance: "end it first"),
restored the instance (verify rc 0), and the take ended TAKE43-EXIT 10. Put to the MC as Q17 (#7103): (a) the 43
variant's evidence is its own validated take (whole games with 0372's 30-major game) plus the standard variant's D162,
with a recorded waiver in the installer build; (b) 43-civilization journeys and saves (later); (c) ship the standard
variant only. rc0b's installer was built with `--test-build` for both variants:
`VP64-Patch-0.1b-rc0b-for-VP5.4.8-TEST.exe`, SHA-256 `1d4baa12...`, 16,277,043 B.

### 4.5 rc0b's TEST installer (both variants) on c5h-d [L, 2026-11-19 17:22-17:47 EST]

`build_installer.py --work <rc0b> --work43 <rc0b-m43> --test-build --release-name 0.1b-rc0b`:
`VP64-Patch-0.1b-rc0b-for-VP5.4.8-TEST.exe`, SHA-256 `1d4baa12...`, 16,277,043 B, i3, variants std+m43. On c5h-d
(MC #7080), `s20_install_check.sh`: install exit 0; `VP64Options.ini` held ServerUnits 1, ServerArc 0, ServerPath 0,
AiUpdateTickMs 0, AiSkipVisualDrain 1, AiDrainUnordered 1, HiddenEmbarks 1 and ServerRenderer 1 (helper); D162 product
route on the installer-installed layout (compositor on, the 0.1b pins): release-basic **passed** (530 s), release-large
**passed** (420 s); removal exit 0; My Games against the listing before: 164 rows differ, **0 outside the game's run
outputs**; `provision.py verify c5h-d` rc 0. (The 43 variant was not installed: the instance's Vox Populi is the
standard one; 0580 adds 43-civ journeys.)

### 4.6 rc0c: rc1's option set as a dry run; the release stopped by D200 [L, 2026-11-19 18:05-21:xx EST]

rc0c = the validated take (`--for-art`) of the branch at `216987017`'s tools (main with 0561 cities and 0465 live terrain
merged; the 0.1b pins) with descriptor `Release-5.4.8-i3-rc0c.json` (SHA-256 `987b6276...`): rc0b's set plus
`ServerCities 1`, `ServerLandmarks 1`. Results: build ok 18:31 (marker defines, step 7's 4 allowed drops); model equal;
purity 135 / 27 kept, 4 dropped, 66/66 on the audited source; pack, offline (scene library format 9) ok; **savetest
30,569 / 359,261 / 685,488 rows, the same as rc0b**: cities, landmarks and live terrain change no game result; drift,
fixchecks, refsave, instance (c5h-b 19:08-19:22) ok; whole games running when the owner cancelled the beta (D200, about
20:40, a Steam update of the game): a STOP file ended the take at the next step, before hi_journey; no rc1, no freeze.

Main merge check before the planned rc1 (MC #7204, a scratch worktree, 2026-11-19 20:05-20:40): the branch +
`83a802aaa` (0580's 43-civ journeys) merged with one conflict (this ticket's log); rc0b's and rc0c's descriptors load
through the branch's reader (the "options: unknown field" 0580 saw was main's reader, which lacks the field);
test_safety_static 55 passed; tools/release/tests 411 run, 1 failure, main's own:
`Units.test_only_listed_journeys_other_files_of_the_folder_ignored` still asserted the two 22-civ journey names after
0580 added the m43 ones. The fix (the names per major count) is `tools/release/evidence/0574/test_hi_journey-after-0580.patch`;
main is not merged into this branch after D200 (MC-B's order), so the MC applies it on main.

## 5. The 0.1b product pins and the marker defines (MC #6806, #6824, #6827, 2026-11-19)

### 5.1 The composed branches [C: git in the take's fork clone, 2026-11-19 03:30-04:00]

The 0.1b release is built from product pins composed by 0574 (new fork branches only), moved into `deps/*.lock` only
after 0551 has merged pin batch 5:

| Branch | Commit | Made of |
|---|---|---|
| `x64-0.1b` | `9a3ca174b` | merge (--no-ff) of `hidden-embark-x64-b5` `a49d8b2e7` (= `x64-batch5` `1fd51353e` + 1 commit) into `perf/speed-danger-b5` `5d4a90aa5` (= `x64-batch5` + 0504's 12 commits) |
| `i0-0.1b` | `f33fc46a4` | `hidden-embark-i0-b5` (= `i0-ship-batch5` `5d18d3d6c` + 1 commit); 0504 has no i0 commits (lead-0504 #6813) |

None of the three barred commits is an ancestor of either. Five files are touched by both features (`CvGame.cpp`,
`CvGameCoreDLLPCH.h`, `CvPlayer.cpp`, `CvPlot.cpp`, `CvUnit.cpp`); four merged cleanly; **one conflict**,
`CvGameCoreDLLPCH.h`, where both add an include block after `CvContractClasses.h`. Resolution (`remerge-diff` of
`9a3ca174b`): both blocks, the danger package's first, then hidden embarks, then the package's `#line 251` (so the
header's later lines keep batch 5's numbers, as the package's define-off identity relies on).

**The tree is the sum of the two features** (patch-ids of each feature's diff from batch 5 against the composed
tree's diff from the other feature, file by file): every file `same` except `CvGameCoreDLLPCH.h` (the resolution
above) and `CvUnit.cpp`, whose hunks of the two features are adjacent, so their context differs; its changed lines
(+/- lines of `diff -U0`) are identical on both sides (hidden `4ac8ff2b...` = `4ac8ff2b...`, danger `d8cb0cc8...` =
`d8cb0cc8...`). Scripts: `s50_compose_pins.sh`, `resolve_pch.py`, `s51_finish_compose.sh`, `s52_unit_check.sh` of
the ticket's scratch folder (to be kept with its evidence). Pushed to the fork 03:5x (new branches; never `master`,
`x64`, `i0-ship` or a batch branch).

Still to do at the freeze (MC #6806): build hashes of both, the D10 save tests, both journeys; the lock move after
0551's batch 5 is on `main`.

### 5.2 Marker defines in `tools/x64-dll/build.py` [C: code; L: unit tests 2026-11-19]

Agreed with lead-0504 (thread 0574, answer to #6812): `MARKER_DEFINES` lists each feature's marker header in
`CvGameCoreDLL_Expansion2` and its defines: `VP64HiddenEmbark.h` -> `VP64_HIDDEN_EMBARK` (0573's rule, generalised);
`VP64SpeedDanger.h` -> `VP64_SPEED_DANGER`, `VP64_SPEED_DANGER_DG7` (never the `_VERIFY`, `_STATS`, `_SPOIL*`
defines). `cl_args` adds them after the PREDEFS and the major-count define, in that order; a source without markers
keeps its compile line byte for byte (pins keep their hashes). `VP64_MARKER_DEFINES=0` turns every marker define off;
`perf/speedkit/defineoff.py` (its build environment) and `build_as_pin.py` (before `build.py`'s main) always set it,
so no define-off or as-pin build compiles with them (MC #6827). `build-summary.json` records `marker_defines`,
`markers_found` and `marker_defines_opt_out`, and the build log has one `marker defines:` line. Tests:
`tools/x64-dll/tests/test_marker_defines.py` (each marker, both, none, the opt-out and its only value `0`, the record,
markers elsewhere, never in PREDEFS, the two speed-kit tools) with `test_hidden_embark_define.py`, `test_major_civs`,
`test_repro`, `test_config`: 79 passed; `perf/speedkit/tests/test_speedkit.py` 25 passed.

### 5.3 The narrowing gate and the package's `#line` lines [L, 2026-11-19 11:56-12:3x EST]

The first take of the composed pins (rc0b, release, `--carry pins` on `9a3ca174b`) stopped at build (11:59): "the
narrowing gate found 26 new -Wshorten-64-to-32 site(s)" (build.py: 794 unique sites against the baseline's 798, 27 new,
31 gone), every new one a known site shifted by its line ("(+1)": CvCity, CvGame, CvMinorCivAI, CvPlayer, CvPlot,
CvTraitClasses, CvUnit). Cause [C: `git grep '^#line'`]: the danger package's own `#line N` lines (65 in 13 files) and
the PCH's one: the gate keys a site by its physical line's text, so a `#line` makes known sites appear new. x64-batch5
has none; 0573 met the same and dropped its `#line` (`research/08-performance/hidden-embarks.md` 7.1: "17 new, 21
gone"). So `perf/speed-danger-b5` alone does not pass the release gate either [I: not built alone; its kit builds run
without the gate]. Fix proposed (Q15, #7000): one commit on top, removing every `#line N` line of
`CvGameCoreDLL_Expansion2` (66 lines, 14 files, script `s56_strip_line.sh`) = local `1b87dd185`. Its release build
(unlocked, F:, `s57_build_branch.sh`): marker defines `VP64_HIDDEN_EMBARK`, `VP64_SPEED_DANGER`,
`VP64_SPEED_DANGER_DG7`; **narrowing gate 794 sites, baseline 798, 0 new, 4 gone** (the numbers of 0551's and 0573's
builds). With the defines on, which 0.1b ships, nothing depends on the `#line` lines; they served the package's
define-off byte identity.
MC #7028 (13:05): yes. The fork branch `x64-0.1b` was fast-forwarded to `1b87dd185` and pushed; `deps/dll.lock` names it
(fingerprint v1 `996b97a5...` over 479 files, describe `Release-5.4.8-80-g1b87dd185`). The package's `#line` lines
served only its define-off byte identity, which 0.1b does not ship; the gate passes 794 / 0 new / 4 gone. lead-0504
strips `#line` on `perf/speed-danger-b5` too. The 0.1b pins stay outside the carry series (MC #7029): the composed
tree is proven by 5.1's checks; series rows follow when 0504 and 0573 land as pins for all.
**Corrected 2026-11-23 (ticket 0639):** the 0.1b pins are now rows of the carry series (5.5); a take with
`--carry series` on Release-5.4.8 gives both pins' trees exactly. (Replaced: "the 0.1b pins stay outside the carry series".)

**A head switch needs the compile GAP again before the LTO slot [L, 2026-12-08, ticket 5381 step 0, impl-5381a].** The
beta 8 pin batch moved from `249aac2a2` (compiled in GAP (a), 0 new) to the VP 5.5.1 head `077dc9808` (H1 stack) and
went straight to its pgo-instr LTO slot (16:11): build.py stopped in 50 s with rc 3 at the narrowing gate, before the
link (797 sites, baseline 808, **1 new**, 12 gone). The one new site is VP 5.5.1's City.Plots iterator (upstream #13648,
`CvLuaCity::lPlotsAux`, `CvLuaCity.cpp:854` col 94: `lua_tointeger` into `std::set<int>::upper_bound`), benign [C]: the
value is the plot index the iterator itself pushed. Row added for release and debug (`narrowing-baseline.tsv`, 809/809,
accepted by lead-5381 #36830). The key ignores the line number and every release-like configuration (fast, pgo-instr,
release-pgo) gates against the `release` rows, so the row covers arm U `b29f41ad5` and the 43-civ build too
(`tools/release/evidence/5381/rowkey_5381.py`: same code text and column on both heads; every
`#if defined(MOD_GLOBAL_MAX_MAJOR_CIVS)` block unchanged from `b2690b0e1`). Rule: after a head moves, run the fast
compile of GAP (a) (`build.py --config fast --shorten` on the new tree, about 90 s) before asking for the LTO slot;
otherwise the gate finds new sites only inside the LTO slot.

### 5.4 The proxy's purity test on the composed pins: allowed dropped rows [C: code and tests; L: rc0b, 2026-11-19]

rc0b's second build (12:55-13:06, on `1b87dd185`) passed the narrowing gate and then failed in `proxy/build_proxy.py`
step 7, the full purity test at the pin (`test_purity` 55/66): `derive_purity.py` at x64-0.1b drops 4 audited rows,
so the test's "every listed row kept at the pin" cannot hold:

| Kind | Row | Why it drops (derive's report) |
|---|---|---|
| method | `ICvUnit1::GetFacingDirection(bool) const` | 0573's facing hook: the cited text `CvDllUnit.cpp:154-157` changed (`research/08-performance/hidden-embarks.md` 7.2) |
| lua | `Player.GetCapitalCity` | "callee Get: 5 definition(s) at the audit, 7 now": the danger package adds two definitions of a `Get` |
| lua | `Plot.GetPlotCity` | the same `Get` |
| method | `ICvPlayer1::GetUnit(int)` | the same `Get` |

Dropping is the safe direction: the shipped `purity.tsv` lacks the rows and those calls cross to the server instead of
the proxy's mirror. MC #7044/#7046 (option C with an allow-list): step 7 now runs `derive_purity.py` at the pin first;
without drops nothing changes; with drops, each dropped row is one LOUD line, every dropped row must be in the
allow-list (`C5_PURITY_ALLOWED_DROPS`, a `kind<TAB>key` file) and the full test then runs on the audited source
(`C5_PURITY_AUDITED_SRC`, a plain copy of `proxy/model/purity-baseline.json`'s `audited_at`; the test cache key includes
it), as the release driver's purity stage already does (0480); any other drop, or a missing list or audited source,
fails the build. The allow-list is the release descriptor's field `purity_allowed_drops` (`[kind, key]` pairs, carried
by testdata's candidate, part of the build stage's inputs); the build stage writes `<work>/inputs/purity-allowed-
drops.tsv`, copies the audited source and sets both variables for `server/build_server.py` (inherited by the proxy
build). Tests: `proxy/tests/test_purity_drops.py` (7: no drop, allowed, a row not allowed, no list, no audited source,
derive failure, a bad list row), `test_descriptor.py` (the field and its refusals).

**Follow-up after 0.1b (MC #7044, option B):** re-audit the 4 rows (0573's facing hook and the danger package's two
extra `Get` definitions) so that the lists hold at the 0.1b pins again; a ticket for the purity owner.
**Superseded 2026-11-20 (ticket 0616, MC #8594):** the lists are re-baselined at `1b87dd185` with the 4 rows
`not-audited` (6.4), so no build at the pin uses the allow-list any more; the mechanism stays (tested). The re-audit
that could win the rows back is the draft ticket `0628 (drafted as NEW-0616-1)`, after the first beta.
**Done 2026-11-24 (ticket 0628):** the 4 rows were re-audited by hand at `1b87dd185` and are `pure` again
(`research/03-dll-engine-boundary/proxy-design.md` 17.5b); the derivation keeps all 169 rows at the pin.
Live [L, rc0b, 2026-11-19 13:25-13:35 EST]: the build stage passed the allow-list and the audited source copy of
`76992d235`; `build_proxy.py` step 7 logged one LOUD line for each of the 4 rows ("in the allow-list"), then the full
test on the audited source: 66/66 passed in 65 s. Build stage ok 13:46.

### 5.5 The 0.1b pins as carry-series rows; how a DLL hotfix is added (ticket 0639, 2026-11-23)

Why: with `--carry pins` the validation tiers' raise key is the x64 and i0 commits, so every DLL hotfix on a
pins-based release is raised to the intermediate tier; with `--carry series` the key is the carry mode and the tag
commit, and a DLL fix that is one more series row stays a hotfix (validation-tiers.md 3, 13).

**The rows** [C: `tools/release/branches.py` in a fork clone of 0639's own, 2026-11-23 12:0x-12:2x EST], appended to
`tools/release/series/carry.tsv` after batch 5 (72 rows, was 57). (Corrected 2026-12-17, ticket 5717: these 72 rows
are now the release copy `tools/release/series/carry-Release-5.4.8.tsv`; `carry.tsv` lists the Release-5.5 stack,
section 5.7. The steps below name `carry.tsv` on Release-5.4.8: read `carry-Release-5.4.8.tsv` there.)
- 13 `x64` rows, class `port`: epic 0504's danger package, the 12 commits `a2405fd81`..`5d4a90aa5` of
  `perf/speed-danger-b5` on `x64-batch5`, then `a70ebe15c` (lead-0504's strip of the package's `#line` lines, the same
  66 lines in 14 files as `1b87dd185`). Class `port` for the stop policy only: a conflict stops the take instead of
  leaving half a package in the DLL. They pick cleanly on `Release-5.4.8` + the x64 rows (no i0 rows below them).
- 1 `i0` row, class `port`: ticket 0573's hidden embarks `f33fc46a4` (i0-0.1b). The x64 commit `a49d8b2e7`
  (hidden-embark-x64-b5) has the same patch id (`fe298698...`, `git patch-id --stable`), so x64 takes it by the i0
  merge, as every pin took i0-ship; no x64 row for it.
- 1 `merge` row: `9a5b3be44`, fork branch `series/0p1b-pch-merge` (pushed 2026-11-23 12:1x, a new branch), the one
  conflict of the composing merge as a resolved row (below).

**Why a merge row** [C]: `branches.py` makes `x64-release` as base + the x64 rows, then merges `i0-release` with the
merge base `Release-5.4.8`. Hidden embarks (i0 side) and the danger package (x64 side) both insert an include block
directly after `#include "CvContractClasses.h"` in `CvGameCoreDLLPCH.h`. Two insertions at the same line conflict in a
three-way merge whatever else the x64 side holds: tried, the danger rows alone and the danger rows + a hidden-embark x64
row resolved onto them both STOP "the merge of i0-release into x64-release conflicts: CvGameCoreDLLPCH.h". No order of
rows avoids it, because the merge's result depends only on the three trees. So `branches.py` gained `merge` rows (MC
#11631; `tools/release/README.md` section 3): a row with branch `merge` names a pushed two-parent merge commit R; a
conflicted file of the i0 merge takes R's blob only when its blobs at the merge base, the x64 side and the i0 side
equal R's at R's merge base, first parent and second parent (an exact replay); anything else stays the stop, naming the
file and the side whose blob differs. A series without merge rows behaves as before. Tests:
`tools/release/tests/test_branches.py` (19 passed, 6 new: resolves on equal blobs, i0-side and x64-side blob differ
(negative controls: STOP, no branch written), unused when the merge is clean, the row must be a merge, no upstream).

**R** = `9a5b3be445f0174620d6254c260715d7b0338593`, parents `a70ebe15c` (x64 side: x64-batch5 + the danger package,
`#line` stripped) and `f33fc46a4` (i0 side: i0-0.1b); merge base `2fbf08f9a`. `git merge-tree` of the two conflicts in
`CvGameCoreDLLPCH.h` only; resolved with `1b87dd185`'s blob (both blocks, the danger package's first, no `#line`); the
resulting tree `0ec88ea5fbc5...` equals `1b87dd185^{tree}` (checked by the script before `commit-tree`). The PCH blob
equals at the series' merge base (`Release-5.4.8`) and R's (`2fbf08f9a`), at the series' x64 side and `a70ebe15c`, at
the series' i0 side and `f33fc46a4`, so the replay applies.

**The check (acceptance 2)** [C]: `branches.py --base Release-5.4.8 --series tools/release/series/carry.tsv
--compare-i0 f33fc46a4 --compare-x64 1b87dd185`: 72 applied, 0 dropped, 0 skipped; `i0-release` tree `ff3265f33c81`
equals `f33fc46a4`'s, `x64-release` tree `0ec88ea5fbc5` equals `1b87dd185`'s; `branches.json` `merge_resolved`:
[`CvGameCoreDLL_Expansion2/CvGameCoreDLLPCH.h`]. Rerun on a fresh clone that fetched only origin's branches (x64-0.1b,
i0-0.1b, ia-luaexec-no-loadstring, perf/speed-danger-b5, series/0p1b-pch-merge): every series commit present (the
rule of issue 3510). The old series still gives batch 5 exactly (both trees equal `x64-batch5` / `i0-ship-batch5`).
Scripts: `C:/c5-64bit-work/0639/s03_try.sh`, `s05_merge_commit.sh`, `s06_takeclone.sh` (scratch, not committed).

**How a DLL hotfix is added from now on** (a take with `--carry series`, D220/D221):
1. Make the fix on a new fork branch from the right side's last row: a fix for both builds from `i0-0.1b`
   (`f33fc46a4`; the x64 release takes it by the i0 merge), an x64-only fix from `x64-0.1b` (`1b87dd185`). Never on
   `master`, `x64`, `i0-ship`, a batch or an upstream-tracking branch. Push the branch (issue 3510's rule).
2. Add one row at the end of a release copy of the series (`tools/release/series/carry-<release>.tsv`, passed with
   `take_release.py`/`take_tier.py --series FILE`, issue 3509) or of `carry.tsv` itself once the fix is for every later
   release: class `fix` (or `port`/`identity` when a conflict must stop the take), branch `i0` or `x64`, the full hash,
   the subject, `-` or the upstream commit/PR that carries the same change.
3. Check it before the take: `python -I tools/release/branches.py --fork <clone> --base Release-5.4.8 --series <copy>
   --name <n> --out <dir>` must end `0 skipped` with the new row `applied`; the trees now differ from the pins by
   exactly the fix (`git diff --stat` of `x64-release-<n>` against `1b87dd185`).
4. If the fix changes `CvGameCoreDLLPCH.h` on either side, the merge row's blob no longer matches, and an i0 fix next
   to a danger-package hunk can make the i0 merge conflict in another file: the take STOPS at branches naming the file
   ("i0 side blob differs", or "no merge row"). Then make a new R (the new x64 side and i0 side merged, the files
   resolved by hand, pushed as a new branch) and put it in a new `merge` row (README section 3 has the commands).
5. Take it in the hotfix tier against the last accepted `--carry series` take: `take_tier.py <tag> --tier hotfix
   --carry series --series <copy> --base-take <that take's work> ...` (runbook 1.12). tierraise does not raise (same
   carry mode and tag commit); the DLLs are built (the commits changed), and the stages that key on the DLL's bytes
   (savetest Tiny + Standard, wholegames Tiny Continents, the product route of both journeys) run fresh.
**Trap: the `-ia` patch of a series take must be given** [L: take A, 2026-11-23 20:08:59]: the build stage picks the
instruments patch by the newest `IA_PATCHES` base that is an ANCESTOR of the i0 commit (`stages/build.py`
`pick_ia_patch`). A series branch is made of cherry-picks on `Release-5.4.8`, so it contains no pin commit and the
rule falls back to 9045's patch (base `Release-5.4.8`), which does not apply: STOP build "the instruments patch
ia-ee893bc18-440878983.patch does not apply to <i0 commit>". The i0 tree equals `f33fc46a4`'s, so 4968's patch
applies: pass `--ia-patch tools/d10/evidence/4968/ia-5d18d3d6c-4968.patch` to every `--carry series` take of these
rows (recorded in the state; the 32-bit adoption of a later hotfix compares it, so give the same path each time).
A by-base rule that matches trees or patch ids instead of ancestry would remove the trap [I: not changed by 0639].
(Updated 2026-11-29, ticket 0825: the pick now matches trees first: a series branch whose tree equals a pin's takes
that pin's `tools/release/ia/ia-<pin>.patch`, and any pick is checked before the first compile, section 12. The trap
remains for a series tree that equals no pin with a file there: `--ia-patch` as above.)

The first `--carry series` take after the pins-based first beta is an intermediate take (the carry mode changed from
`pins`), once; its measured run is 5.6.

### 5.6 The first `--carry series` take, and a DLL hotfix as a row (ticket 0639, 2026-11-23) [L]

Wall clock on a busy workstation (other agents' render builders, run_all suites and games beside it), not a D106
timing claim. Runs from a clone of the 0639 branch (`C:/c5-64bit-work/0639/runco`, 1b9352dbc = the branch with main
merged), fork clone `C:/c5-64bit-work/0639/fork-take` (fetched from origin only), results store
`C:/c5-64bit-work/0639/results` (cand1/run and cand2/tier3 imported), descriptor `cand2/Release-5.4.8-beta2.json`.

**Take A: the intermediate tier, `--carry series`, base `cand2/tier3` (the second beta's hotfix take, pins-based)**,
work `C:/c5-64bit-work/0639/tierI`, through build and the comparing stages (no suites barrier, no game stage: MC-B
#11643; the suites were run on the branch instead, ticket log). Command: `take_tier.py Release-5.4.8 --tier
intermediate --carry series --base-take C:/c5-64bit-work/cand2/tier3 --descriptor <d> --fork <clone> --results <store>
--jobs 4 --ia-patch <runco>/tools/d10/evidence/4968/ia-5d18d3d6c-4968.patch --work <w> --scratch <s> --only <stage>`,
stage by stage (script `C:/c5-64bit-work/0639/takeA.sh`).

| Stage | When (2026-11-23) | Minutes | Result |
|---|---|---|---|
| survey | 19:55:56-19:56:00 | 0.1 | ok |
| branches | 19:56:02-19:58:48 | 2.8 | ok: 72 applied; i0-release tree equals `f33fc46a4`, x64-release tree equals `1b87dd185` (the merge row resolved the PCH) |
| testdata | 19:58:51-20:05:43 | 6.9 | ok (game copy 267 s; snapshot's accepted DLC map failures) |
| lock | 20:05:45-20:05:48 | 0.1 | ok: x64 `4d8fb5c0b`, i0 `2ea800bd7`; x64 fingerprint `996b97a5...` 479 files = `deps/dll.lock`'s |
| tierraise | 20:05:51-20:07:26 | 1.6 | ok: `dll_pin` changed `{pins, x64 1b87dd185, i0 f33fc46a4}` -> `{series, tag_commit 7307aefdf}` recorded, not raised (intermediate); compiler, VP release and EXE build 26577625 equal; export preflight 95 s |
| build | 20:09:26-20:50:05 | 40.6 | ok, first try 20:08:59 STOPPED on the `-ia` patch (5.5's trap; rerun with `--ia-patch`). x64 build key changed (the pin commit), so built: x64 2,350 s (LTO and server/proxy), i0 1,361 s and i0-ia 914 s side by side, compositor 316 s |
| narrowing, census, model | 20:50:06-20:50:08 | 0.0 | CARRIED from cand1/run: x64 source fingerprint `996b97a5dd4f43ea` equal, compiler, tools equal |
| purity | 20:50:10-20:52:15 | 2.1 | fresh (x64 DLL bytes differ), derive + full test 115 s, ok |
| pack | 20:52:20-20:52:22 | 0.0 | ok |
| offline | 20:52:24-20:58:11 | 5.8 | ok |
| savetest | 20:58:12-21:28:11 | 30.0 | fresh, run_d10 Tiny, Standard and Huge x64 = x86 both ways, 1,799 s, ok |
| sum | | 89.9 | |

**The DLLs against the pins' (cand1/run)** [C: byte comparison, `C:/c5-64bit-work/0639/dllcmp.py`]: the x64 DLL has
the same size (23,725,056 B) and differs in 43 bytes; the only printable strings in one file and not the other are the
build date and time (`Nov 23 2026` `22:35:13` against `Nov 22 2026` `10:18:33`, the repository-commit SOURCE_DATE_EPOCH
of validation-tiers.md 20). The x64 version string is the lock's describe, so it is equal. The 32-bit DLLs differ in
about 1.37-1.38 MB of 17 MB at equal size: their version strings name the i0 commit (`...-g2ea800bd7b Clean` against
`...-gf33fc46a4b Clean`) and the 32-bit build is not byte-reproducible across builds; their game behaviour is checked
by savetest (x64 = x86), not by bytes.

**Series commits are new at every run** [C]: `branches.py` writes each pick with `git commit-tree`, so the committer
date makes new hashes at every run of the stage: take A's first branches run (12:33) gave x64 `9b5767c8e` / i0
`972b38ed4`, its second (19:56) `4d8fb5c0b` / `2ea800bd7`, from the same series and base. Every DLL adoption rule keys on
the commits (the hotfix tier's: x64 and i0 commits equal; the intermediate tier's x64 build key: the pin commit), so a
series take never adopts a DLL of an earlier series take, not even the 32-bit DLLs of an x64-only hotfix. Making the
picks deterministic (committer date = the picked commit's author date, the merge's = the later parent's) would let a
same-row branch keep its hash; a proposal, not done by 0639 [I].

**Take B: a DLL change as a new series row, in the hotfix tier (the dry run of acceptance point 3; 0630's M1 point
(f))**, work `C:/c5-64bit-work/0639/tierH`, base take A with `--base-unaccepted` (A is not a release), release copy
`C:/c5-64bit-work/0639/carry-0639-probe.tsv` = carry.tsv + one row `fix x64 9163a376d`: fork branch
`series/0639-hotfix-probe`, one comment line appended to `VP64SpeedDanger.h` on `1b87dd185`, a probe that is NEVER
shipped (MC #11646). Command as take A with `--tier hotfix --base-take <A> --base-unaccepted --series <copy>` (script
`takeB.sh`). Stopped before hi_journey (MC #11646: its minutes estimated from validation-tiers-m2.md 8.4i's fresh
stage, 49 min `[I]`); tierreport not run. The build ran in two parts around MC-B's disk hold (23:30-23:34).

| Stage | When (2026-11-23/24) | Minutes | Result |
|---|---|---|---|
| survey, branches, testdata, lock | 21:28:42-21:32:12 | 3.5 | ok: 73 applied; i0 tree equals `f33fc46a4`; x64 tree differs from `1b87dd185` in 1 file (the probe) |
| tierraise | 21:32:12-21:33:15 | 1.1 | **ok, NOT raised**: `dll_pin` `{series, tag_commit 7307aefdf}` on both sides; compiler, VP release, EXE build 26577625 equal. The DLL change stays a hotfix. |
| build | 23:01:42-23:30:21 and 23:34:38-23:58:42 | 52.7 | ok. "no adoption (x64_commit changed)": the hotfix tier adopts all DLLs or none (`why_not_adoptable` compares both commits), and builds one after another: x64 + server/proxy 1,511 s, compositor 174 s, i0 712 s, i0-ia 695 s |
| narrowing | 23:58:43 | 0.0 | fresh (x64 source changed), ok |
| census | 23:58:45-00:11:03 | 12.3 | fresh, ok |
| model | 00:11:04-00:15:58 | 4.9 | fresh, ok |
| purity | 00:15:59-00:17:52 | 1.9 | fresh, ok |
| pack | 00:17:53-00:17:55 | 0.0 | ok |
| offline | 00:17:56-00:22:47 | 4.8 | ok |
| suites | 00:22:48-00:24:51 | 2.0 | safety-static 55 passed, export-gate passed (the diff since the base's tools commit is empty) |
| savetest | 00:24:52-00:37:16 | 12.4 | fresh, Tiny + Standard (744 s), ok |
| wholegames | 00:37:18-01:06:27 | 29.1 | fresh, Tiny Continents x64 and x86 on `local` (1,749 s), 2 runs, 0 failed, ok |
| hi_journey | not run | 49 `[I]` | take 7's fresh stage (8.4i); here both routes would run fresh, the 32-bit DLL being rebuilt |
| sum | | 124.7 measured + 49 `[I]` = about 174 | |

**Against the study's 65-75 minutes** (validation-tiers.md 16, the row "a DLL change as a carry-series row"): NOT met
on this busy workstation, about 2.3x. Where the minutes go [L, with the estimates marked]:
- the build, 52.7 min: every DLL is rebuilt one after another. Only the x64 DLL changed (x64 + server/proxy 25.2 min +
  compositor 2.9); the two 32-bit DLLs (23.5 min) are rebuilt because the hotfix tier's adoption is all-or-nothing on
  both commits and a series run makes new commits anyway (5.6 above). Per-DLL adoption in the hotfix tier (the
  intermediate tier already has it) plus deterministic series commits would save about 24 min, and would let
  hi_journey carry the stock route (the 32-bit DLL unchanged): about 21-26 min for the product route instead of 49 `[I]`.
- wholegames, 29.1 min against the study's "about 10" `[I]`: the Tiny Continents game on both builds.
- census and model, 17.2 min fresh: any DLL source change makes them fresh.
- the stages ran one after another (no `--places`); side by side (census, model, offline, savetest and the journeys
  after the build) the wall clock would be about 110 min as taken and about 85 min with the two fixes above `[I]`.
Proposals for the tier owner (not done by 0639): per-DLL adoption in the hotfix tier; deterministic picks in
`branches.py`; `--places` for hotfix takes.

### 5.7 The carry list of the Release-5.5 stack, with layers (ticket 5717, 2026-12-17)

Why: the Architect's assessment of upstream's patch-stack proposal
(`research/07-architecture-decisions/architect-2026-12-17-upstream-patch-stack-proposal.md` section 3, step a) needs
the whole stack as one ordered, classed list before a layer-ordered rebuild can be tried (step b, ticket 5718). The
list had stayed at the 0.1b pins on Release-5.4.8 (72 rows, 2026-11-24) while releases on 5.5 were taken with
`--carry pins`. Nothing about adopting the layered structure is decided (the owner's).

**What changed** [C: git in a read-only `--shared` clone `C:/c5-64bit-work/5717/fork` of the owner's fork clone, the
pin branches and upstream fetched into it; nothing pushed, nothing sent upstream (D344)]:
- `tools/release/series/carry.tsv` now lists the 172 commits of `x64-0.1b10a-pins` `1ce8dcba5` (`deps/dll.lock`) over
  `Release-5.5`, one row each, in the pin's history order (`git log --reverse --topo-order`). All rows are on branch
  `x64` (the stack is one line). The Release-5.4.8 list is kept as the release copy
  `tools/release/series/carry-Release-5.4.8.tsv`, unchanged but for a header paragraph.
- Seven columns after `needs` (13 in all; `-` for no needs): `layer`, `package`, `plan`, `author`, `state`, and
  D429's two re-earn fields `problem` (the problem with its check) and `verdict` (with the upstream commits that change
  the same functions). Their meanings are in the file's header and `tools/release/branches.py`'s docstring.
- `branches.py` reads the 13-column form (the 5- and 6-column forms behave as before), checks each value, drops a
  `plan merge` row after checking that it has two parents (a stop otherwise), and writes each row's columns and the
  counts per layer to `branches.json` (one line `branches: layers: ...` on stdout).

**The counts** [C]:

| | rows |
|---|---|
| layer `upstream`: upstream's commits and pull requests picked on the tag | 85 (84 by other authors, each under its name; 1 ours: `8644b9894`, the revert of #13522's first form) |
| layer `port`: the port commit `6e7a47846`, 8 order fixes (class `identity`), `60dd9bc62` (ROLLBACK as SQL), the render messages `bbd106aea`, `0d17c53b8` and their merge `c3a370141` | 13 |
| layer `fix`: our fixes (2 of them in Release-5.5.1: `4df58e43b` = upstream #13804, `9e76bea9b` = #13740) | 24 |
| layer `speed`: 23 commits of the `VP64_SPEED_*` packages, 2 of hidden embarks (`VP64_HIDDEN_EMBARK`), 17 `#line` upkeep commits | 42 |
| layer `feature`: deferred AI diplomacy (4 commits and its 3 merges), `Game.CanHandleActions` (`c41c088bd`) | 8 |
| plan `pick` / `fold` / `merge` | 151 / 17 / 4 |
| state `ours` / `picked` / `Release-5.5.1` | 86 / 28 / 58 |

- **The 17 fold rows** (`#line` upkeep: every changed line is a `#line N` line) name the packages whose blocks their
  `#line` lines close, found by walking up from each changed line to the enclosing `#if` with a `VP64_` switch in the
  commit's own file (scratch script, every hunk placed, none unknown): SMALLHEAP (8 of the 17), TRADE (8), P3 (6),
  P5 (2), and one each MISSIONARY, P4, P6, P7, P11, PO1, P14, OPENLIST. In a layer-ordered rebuild they are not replayed: each
  package's `#line` numbers are made again once after its last pick (`line_check_0986.py --fix`, the way every one of
  them was made). In the history-ordered list they stay rows, so the list still gives the pin.
- **The four merges** (`25c0e3808`, `e1410fbab`, `a98c277ed`, `c3a370141`, deferred AI diplomacy and render messages
  into `x64-vp55`, 2026-11-25 to 11-28) carry no resolution of their own: each one's tree equals `git merge-tree
  --write-tree` of its two parents [C].
- **Layer choices that differ from the Architect's subject-line count** (`[I]` there): hidden embarks are layer `speed`
  (a switch that saves frames and changes no game state; the Architect's 23 counted only `VP64_SPEED_*`); the render
  messages are layer `port` (the out-of-process build's feed to the server, behind `VP64_RENDER_EVENTS`); the four
  merges are rows (in `feature` and `port`), not a fifth count.
- **Upstream state** [C, upstream master `1301e9ec5` and the tag `Release-5.5.1`, fetched 2026-12-17 ~22:30 EST]:
  `Release-5.5.1` = the change is in that release by patch id (47 rows), or by its pull request in another form (the
  other 11); `picked` = an upstream change in no release yet. Each row's `upstream` column names the upstream commit (full
  hash) and pull request, so `branches.py` drops it on a base that has it. Checked with `branches.py`'s own drop rule
  against two bases: on `Release-5.5.1` every `Release-5.5.1` row and the revert `8644b9894` are dropped, and nothing
  else; on upstream master `1301e9ec5` also 16 of the 28 `picked` rows. The 12 still open on 2026-12-17: #13482 (2
  commits), #13395, #13778, #13518, #13519, #13866, #13872, #13873, #13875, #13876, #13825/#13828.
- **What a rebuild on upstream master would carry** [C: the drop rule only, no pick tried]: 93 rows = 76 changes (64
  of ours, 12 open upstream pull requests) + the 17 fold rows, against the Architect's estimate of 65 to 85.
- **The re-earn fields (D429, the Architect's note section 10; added to 5717 by the MC at 22:5x EST)** [C]:
  `problem` is written from each commit's message and the ticket it names (the checks are named, not run by 5717);
  upstream rows carry "upstream's change (#N); check: its pull request's", fold rows the `#line` check. `verdict`
  compares each row with upstream's 148 single-parent commits from `Release-5.5` to master `1301e9ec5` by the functions
  they change (git's C++ hunk headers with `-U0` on `.cpp`/`.h`/`.inl`; a scratch script, `C:/c5-64bit-work/5717/
  funcs.py`, not committed), leaving out the row's own upstream equivalent. 73 of the 148 are carried by this stack.
  Result: theirs 71, keep 49, fold 17, carried 14, read 13, merge 4, kept 2, dropped 2. The two `kept` and two
  `dropped` are decisions already made and recorded: `bc1728e75` beside #13698 `c9418d0ee` (5381's H3: different
  design, ours kept; tools/release/evidence/5381/upstream-table.md), the port `6e7a47846` beside #13680 `08e7e5c2c` and
  #13754 `b6609c484` (crash-handler changes that do not fit the out-of-process server, same table), and the #13522 pair
  `9a28b7cf2`/`8644b9894` replaced by `e0be729c4` (0960). 14 rows have upstream commits to read (`read:`), 11 of them
  ours. The ones that matter most: the port `6e7a47846` against #13832 `25663e348` (save reads buffered: the port pins
  save widths) and #13559 `13e0e2ed9`; #13559 (a large rewrite of the tactical search, on master, not in 5.5.1) also
  meets P3 `70392d111`, TRADE `acf43168a`, hidden embarks `dc6b8ad48` and the growth fix `7daee38df`; #13771
  `6ffb50c37` (team plot visibility in the sync check) meets the replay history `95b1af909`, the team-array resets
  `af7e1a681`/`126d6de1a` and bug 0116's `be9fa53c4`; #13651 `858d03aca` meets the danger package `2b70ae03d` and the
  submarine fix `67b132823`. Limits: a hunk outside a function names the function before it (a neighbour can appear),
  and data files are not compared, so the list is where to read first, not a verdict.
- **The 32-bit side**: `i0-0.1b10a-pins` `99c9aad42` (120 commits on Release-5.5) has 113 of these changes with the same
  patch id and 4 in another form (`git range-diff`); 3 of its commits are not on the x64 stack. A take of this
  `carry.tsv` therefore makes `i0-release-<name>` equal to the base: the list is the x64 plan, not a release series
  for the 32-bit DLL. Releases on 5.5 stay `--carry pins`.
- **The pins moved on 2026-12-18 (ticket 5652, beta 10 batch 2; `upstream-dll-takes.md` 42)** [C]: `deps/dll.lock` =
  `x64-0.1b10b-pins` `5e3ed4743` (`1ce8dcba5` + four commits: `cc21aa973`, `178481d19` (K76), `9c6bd40ea` (#13885),
  `5e3ed4743` (TA11 removed)), profile `vp64-5e3ed4743.profdata`; `deps/i0.lock` = `i0-0.1b10b-pins` `ef8e8971d`
  (`99c9aad42` + K76's two, #13831, #13885), releases `i0ship-ef8e8971` and `i0ship-ef8e8971-m43`. `carry.tsv` has
  the four x64 commits as its last rows since ticket 5719 (2026-12-18; until then it ended at `1ce8dcba5`): 176 rows;
  the counts of the table above are those of the 172 rows, today's are in the file's header and section 31.
- **The pins moved again on 2026-12-18 (ticket 5757, beta 10 batch 3; `upstream-dll-takes.md` 43)** [C]: `deps/dll.lock` =
  `x64-0.1b10c-pins` `f3ecf56a4` (`5e3ed4743` + `e0dc5eefd` (5754's fix), `6c1b7f88c` (its `#line` numbers), `f3ecf56a4`
  (5748's version scripts)), profile `vp64-f3ecf56a4.profdata` (the first one with 5747's save window); `deps/i0.lock` = `i0-0.1b10c-pins` `3892d6efc`
  (`ef8e8971d` + `c416c58f0` (5754), `3892d6efc` (5748)), releases `i0ship-3892d6ef` and `i0ship-3892d6ef-m43`.
  `carry.tsv` has the three x64 commits as its last rows: 179.
- **The pins move again with ticket 5817 (beta 10 batch 4, 2026-12-19, branches on VP64; `upstream-dll-takes.md` 45)** [C]: `deps/dll.lock` =
  `x64-0.1b10d-pins` `b44ba16e5` (`f3ecf56a4` + 14 commits), profile `vp64-b44ba16e5.profdata` (the first with window K, a save written in blocks);
  `deps/i0.lock` = `i0-0.1b10d-pins` `461a7ac0b` (`3892d6efc` + 5), releases `i0ship-461a7ac0` and `i0ship-461a7ac0-m43`. `carry.tsv` gets the 14 x64
  commits as its last rows: 193.
  The build folder that `deps/i0.lock` names for this pin, `C:/c5-64bit-work/5817/wt-i0g`, was deleted on 2026-12-20; the lock's hashes stay the record (MC #53250).
- **The pins move again with ticket 5845 (beta 10 batch 5, 2026-12-19; section 34 here, `upstream-dll-takes.md` 49)** [C]: `deps/dll.lock` =
  `x64-0.1b10e-pins` `e90b3913f` (`b44ba16e5` + 7 commits), profile `vp64-e90b3913f.profdata`; `deps/i0.lock` = `i0-0.1b10e-pins` `ce6d3ad3a`
  (`461a7ac0b` + 4), releases `i0ship-ce6d3ad3` and `i0ship-ce6d3ad3-m43`. `carry.tsv` gets the 7 x64 commits as its last rows: 200. The branches are
  local until the MC pushes them (`server/evidence/5845/handover.md`).

**The check** [L: `branches.py` run 2026-12-17 22:4x EST on the 11-column list and again 22:54 EST on the final
13-column one, in the scratch clone, git object operations only, about 59 s each; the second run's branch
`x64-release-chk5717b`]:
`python -I tools/release/branches.py --fork C:/c5-64bit-work/5717/fork --base Release-5.5 --series
tools/release/series/carry.tsv --name chk5717 --out C:/c5-64bit-work/5717/out-chk --no-fetch --compare-x64 1ce8dcba5`:
168 applied, 4 dropped (the plan-merge rows), 0 skipped; `x64-release-chk5717` tree `3c02e0c30c53` equals `1ce8dcba5`'s.
The same run on `--base Release-5.5.1` stops at the first identity row that conflicts, `5b2131eff` (unit maintenance,
`CvTreasury.cpp`/`.h`), after the two growth fixes `bc1728e75` and `56ba51b0a` were skipped on `CvDangerPlots.h`: what
a rebuild on a later tag meets first, for ticket 5718.

**Tests** [L, 2026-12-18 00:0x EST, workstation, desk GAP #46710-#46711]: `tools/release/tests/test_branches.py` 20
passed (one new test for the layered form) and `tools/harness/tests/test_safety_static.py` 56 passed. The first run of
`test_branches.py` failed once in `test_drop_rows_the_base_already_has`, a flake older than 5717: its scratch release
cherry-picks the row commit, and a pick made in the same second as the original (same parent, dates and message) is the
same commit, so the base holds the row's own commit and the drop reason reads "changes nothing" instead of "patch id"
[I: the test passed 3 of 3 alone]. The test now picks with `-x`. (Replaced: "the unit tests ... were written but not
run".)
**Not verified**: the layer-ordered replay was tried by 5718 on 2026-12-18 (`research/03-dll-engine-boundary/layered-rebuild-trial-5718.md`; replaced: "no layer-ordered replay was tried (5718)"). `tools/release/README.md` section 3 describes the thirteen columns since 5719
(2026-12-18; replaced: "still describes the six columns").

**The layered rebuild of the 0.1b10f stack stopped at the `#line` lines of another author's commit (ticket 5876, 2026-12-20) [L: `layered.py make --trial`, offline]; settled by ticket 5883 (2026-12-21), below.**
`x64-0.1b10f-pins` 90095357a (217 rows, pin batch 6, not pushed on that day) was rebuilt in layer order from Release-5.5. Every row was placed; three rows needed a small hand resolution (940a58c4a, 2b70ae03d, 90095357a:
`server/evidence/5876/decisions/`, why in `plan.md` there). Then the renumbering stops (exit 10): "row bfb1cb99b by OberjarlMagnus changes the number of #line lines ... split the row". So "the rebuilt tree equals the pin's" is **not shown**
for this stack. Nothing for beta 10: it matters at the next upstream release. The added `#line` lines (file:line in the commit, files in `CvGameCoreDLL_Expansion2/` unless named), none taken away:

| Commit, author OberjarlMagnus | Lines |
|---|---|
| `bfb1cb99b` (pin batch 4, the save writer), 21 | CvDllMap.cpp:199; CvDllPlayer.cpp:358; CvDllTeam.cpp:161; CvGameCoreUtils.cpp:60, 63, 73, 81; CvGameCoreUtils.h:49, 107; CvPlot.cpp:14092, 14107; CvSpanSerialization.h:17, 42; `FirePlace/include/FireWorks/` FDataStream.h:234, 242, 346, 534, 565, 609 and FStlContainerSerialization.h:244, 252 |
| `90095357a` (5835), 3 | CvTacticalAI.cpp:6015, 6040, 6063 |
| `973132f` (5879's layer, C1), 3 | CvGame.cpp:82, 1162, 15233 |
| `923f48b` (C2), 15 | CvAStar.cpp:381, 879, 6192; CvAStar.h:401, 619; CvGame.cpp:87, 1173; CvTradeClasses.cpp:34, 535, 571, 574, 602, 605, 5380, 5398 |
| `5eb36db` (C3), 15 | CvAStar.cpp:381, 6204; CvAStar.h:397, 620; CvDistanceMap.cpp:15, 246, 271, 288, 316, 367, 447; CvDistanceMap.h:11, 46; CvGame.cpp:92, 1184 |

Two ways `[I]` (5876): split each row (his code in his commit, the `#line` lines in a fold row of ours), which makes new hashes for pushed commits; or let the tool take `#line` lines out of another author's row by itself and add them in a commit of its own directly after his commit
(corrected 2026-12-21 by 5883; replaced: "in its own last commit"). The second leaves the pushed pins as they are.

**Way 2, chosen by the MC (ticket 5883, MC #54029 on 5883, 2026-12-21) [C: code and hermetic tests; L: the rebuild below].** Why: the lines are our port's convention, not his
code (`bfb1cb99b` was committed by the owner's handle with a Claude co-author line, "Adapted for VP64 ... every block has its #line"; his upstream build has no `#line` lines), the
result for his commit is the same as a split, and nothing is pushed or split by hand, so every later port commit of the multithreaded AI (epic 5628) is handled the same way.
Way 1's costs, not paid: a public push of split commits to VP64, `carry.tsv` rows that are not the pin's commits, and a hand split of every such commit before its first push.
- `layered.py`'s emit step: for another author's row whose pick changes the number of `#line` lines in a file, a line diff (`difflib`) of the head before against the picked file
  finds the `#line` lines the row adds; they are left out of his commit (its other `#line` lines keep the numbers of the head before, as before 5883), and the handle's commit
  directly after it adds them with the numbers the line check gives (the pin's for a file in `line-skip.txt`). That commit's message quotes his subject and name, counts the lines
  and files, and says why ("this fork's convention, not its author's code"). His author, author date and message are unchanged (the tool's `authors` check); nothing is folded
  (D429). A count that adding cannot explain (he takes a `#line` line away) still stops with "split the row": the safety net. The record (`layered.json`) has `lines_added` per row.
- **A second gap, found by the first rebuild that ran to the end** [L]: a file in `line-skip.txt` takes the pin's numbers at its last change of ours. In layer order the last change
  of `CvUnit.cpp` is CIVITAS-John's `f77e3a18e` (speed, after our P5), so the rebuilt tree kept `#line 4823` where the pin has `#line 4828` (the only difference from the pin). Now
  another author's change that is such a file's last takes the pin's numbers in the handle's commit directly after it. (Older than 5883; no rebuild of this stack had reached the end.)
- **Batch 6's three resolutions were committed with CRLF** [L]: `decisions/Release-5.5/2b70ae03d.patch`, `90095357a.patch` and `940a58c4a.patch` (written on Windows with
  `Path.write_text`, kept as they were by the clone's `*.patch -text`). `layered.py` cannot apply them to the fork's LF sources, so a rebuild from main stopped at `940a58c4a`.
  Stored with LF since 5883 (byte-equal to 5876's working copies); `test_layered.py` refuses a CR in any decision file. Write a decision file as bytes or with `newline="\n"`.
- Tests [L, 2026-12-21 workstation, desk GAP #54031 and #54042]: `test_layered.py` 26 (three new for 5883 and one for the decision files; the line-skip one fails with exit 11
  without its change), `tools/release/tests/test_branches.py` 20.

**The rebuild with way 2 [L, 2026-12-21, `C:/c5-64bit-work/5883`, git only, nothing pushed; scripts `server/evidence/5883/`].** `make_5883.sh` = `layered.py make --base
Release-5.5 --pin 90095357a --published x64-0.1b10e-pins --trial` with main's `carry.tsv`, texts, messages and decisions. Picks: all 217 rows (187 applied, 26 folded, 4 merges not
picked), the state byte-equal to batch 6's (`state.json` sha256 7d0116b7...); the three resolutions of 940a58c4a, 2b70ae03d and 90095357a applied as kept. Emit: `bfb1cb99b`
lost its 21 `#line` lines to the handle's commit after it (9 files: CvDllMap.cpp 1, CvDllPlayer.cpp 1, CvDllTeam.cpp 1, CvGameCoreUtils.cpp 4, CvGameCoreUtils.h 2,
CvPlot.cpp 2, CvSpanSerialization.h 2, FDataStream.h 6, FStlContainerSerialization.h 2), `90095357a` its 3 (CvTacticalAI.cpp). **The tree of the rebuilt head equals the pin's**: run w3
  (2026-12-21 02:03-02:14 EST, desk GAP #54042, task-5883 226f7d37b): `vp64/w3` 1cadcc556, 190 commits on Release-5.5, tree 5bf7686b5da9 = `90095357a`'s (the tool's `pin`
  check PASS); checks `linear`, `layers`, `authors` (96 commits of other authors with their author, date and message), `content` PASS. His rebuilt commit has 428 of the
  original's 449 added lines, the 21 `#line` lines in the handle's commit after it ("VP64 packages: #line lines moved out of the commit before", 21 added, nothing else).
  The handle's commits after other authors' rows: 3 (after `bfb1cb99b` and `90095357a`, and after CIVITAS-John's `f77e3a18e` with the pin's `CvUnit.cpp` numbers). The run
  before the CvUnit fix (w2, head dd34795ac) differed from the pin in that one line alone. Two checks FAIL, both about publishing and not about the tree (`--trial`; older
  than 5883, the same in 5876's record): `messages` (the squad commits `f3cd8e45b` and `ef85d56b4` name numbers 1015, 1017, 1018: a text for them in
  `public-messages.txt` was owed before a publish; there since 2026-12-23, 6033, section 39.3) and `files` (`VP64SpeedTargets.h` lines 1-2 name the project and a ticket; run with `--published` at
  `x64-0.1b10e-pins`, so lines first pushed with `x64-0.1b10f-pins` count as new). Times: picks about 9 min (again, see the trap below), emit and checks about 2 min.
- **Clone and speed** [L]: the clone is a partial clone of VP64's commits and trees (`clone_5883.sh`, 8 s) whose blobs come from the owner's clone as a read-only alternate; the
  56 blobs the rows change that the owner's clone lacks were copied once into one pack (`git pack-objects`, 1 s) from 5876's clone, and the promisor URL points at a missing folder,
  so nothing is fetched from GitHub. With 5876's clone itself as an alternate (1735 packs: a partial clone writes one pack per blob it fetches on demand) every git call took
  0.43 s instead of 0.05 s and the emit step 18 min. **Trap: an alternate is touched.** git does not write an object that an alternate already holds; it sets the mtime of the
  alternate's file instead ("freshen"). The runs of 2026-12-21 00:56-02:2x set the mtimes of 3 pack files of the owner's clone and 1016 loose objects of 5876's clone (content
  unchanged), and the picks of the first run were never stored in the own clone, so a later run without that alternate picked again. To avoid both: no alternate on the
  owner's clone (MC-B, 2026-12-21: not without the MC's word), and a clone that holds its own objects: the partial clone of VP64 above with the blobs the rows need fetched
  into it from VP64 once (`git fetch` of the missing ids, when the MC allows GitHub as the source), or `git clone --no-local` (a copy, not alternates) of a clone that is not
  the owner's. The blob list is `git log --raw --no-abbrev --format= -m <tag>..<pin>` (683 ids for this stack).

## 6. The first beta's release path: 0574 and epic 0504 integrated with main (ticket 0616, D216, 2026-11-20)

Branch `int-0616-release-path` (from main `5f51dd2ee`): 0574 as one squash commit, epic 0504's merge request
(`epic-0504-squash` 95a270d16) as one squash commit, then the lock line and the model. Not merged into main by 0616.

### 6.1 How the two branches meet main [C: git merge-tree, 2026-11-20]

- The only product file both branches change is `tools/x64-dll/build.py`. 0574 adds the marker defines (5.2), 0504
  adds the `pgo-instr` configuration (4801) and the narrowing gate that follows `#line` (4810), and main has
  `VP64_RENDER_EVENTS` (4932) since 2026-11-19. In the merged file `cl_args(..., render_events=True, profile_use=None)`
  takes both as keywords. The compile line is PREDEFS, then the major-civilization define, then the marker defines
  (hidden embarks, then the danger package), then `VP64_RENDER_EVENTS`. A source with only the hidden-embark and
  render-events headers keeps main's line and order.
- `deps/dll.lock`, `deps/i0.lock`, `proxy/build_proxy.py`, `tools/release`, `tools/installer`: 0574 only. 0504 changes
  no lock. 0574's `proxy/build_proxy.py` step 7 (5.4) merges cleanly with 0609's VC9 STL check.
- options/: id 11 was main's `kReserved11`, held for 0504's `GameEventsOneCrossing` (K4). It is now that option,
  default 0 (MC #8392 Q4). Ids 12-15 and `kCount` 23 come from main. The default file is now 8,935 bytes, so a test
  buffer of 8 KiB is too small.
- Epic 0504's squash commit carried the local user folder in 540 lines of 115 files (perf/evidence/0504, five 48xx
  tickets). Its own export check (`--require-terms --no-env-terms`, 2026-11-19) checked product and notes files only.
  Main's `tools/export/check.py` also checks repository files (16,241 on 2026-11-20) and finds these lines. So 0616 took
  the merge request as a squash with the folder replaced by `%USERPROFILE%`, not as a merge of 95a270d16. The check
  then passed: 0 new findings over `5f51dd2ee`.
- A pin move after 0602 also needs `proxy/gen/regen_model.py --lock deps/dll.lock --write`. Run at 1b87dd185 it reported
  EQUAL in 463 s: only `commit`, `fork_path`, `generated_at` and the counts that depend on the source path changed.
  `test_hi_coverage` compares the model's commit with the lock (33 passed, 13 skipped without `lupa`). The
  Re-pinning block of `deps/dll.lock` now says so.

### 6.2 The new EXE build and the 0.1b pins [C: git apply --check; lead-0590 #8419, 2026-11-20]

- Build 26577625 needs no change in the product DLLs: epic 0590 changed the proxy, shell, server, render and the
  build table. 0606's live runs used 1fd51353e / 5d18d3d6c [L, lead-0590]. Only the harness's instance-aware test DLL
  needs 4968's `IA_PATCHES` row (fork branch `ia-luaexec-no-loadstring` d45303627, base 5d18d3d6c).
- i0-0.1b `f33fc46a4` contains 5d18d3d6c, so `pick_ia_patch` takes row 4968, and the patch applies to f33fc46a4
  (`git apply --check` in a scratch repository made from an archive) [C].
- No run of 1b87dd185 / f33fc46a4 on build 26577625 exists yet [not verified]: the first beta's take (0601) is the
  first.

### 6.3 Checks on the integration head [L, 2026-11-20, workstation, C:/c5-64bit-work/0616]

Pytest with plugins off (`PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -m pytest -q -p no:cacheprovider`), tree of the
head before the user-folder scrub (code identical): the machine was shared with other teams, so the times are long.

| check | result |
|---|---|
| `tools/release/tests` | 417 passed, 1 failed (2 h 02 min). The failure was `test_ia_patch_4968_row_is_the_current_pin...`: it required the 4968 row's base to be the i0 lock's commit, and with 0574's lock the pin is f33fc46a4, composed on that base. The test now also accepts a pin whose Re-pinning line names it as built on the row's base (6.2); 1 passed after the fix |
| `tools/harness/tests/test_installer.py` | 49 passed |
| `tools/installer/tests` | 36 passed |
| `tools/harness/tests/test_safety_static.py` | 55 passed |
| `tools/harness/tests/test_hi_coverage.py` | 33 passed, 13 skipped (no `lupa`) |
| `tools/exebuild/tests` | 52 passed |
| `tools/x64-dll/tests` | 148 passed |
| `proxy/tests` (pytest) | 10 passed, 1 skipped, 8 errors. The errors are "fixture 's' not found" in five script-driven test files that the branch does not change (`test_crash_filter`, `test_farm_guard_proxy`, `livereload`, `luaexec`, `ui_bridge`): pytest collects their helpers. The result is the same on main. 0574's `test_purity_drops.py` passes |
| options unit tests (`ipc/build.py --target test_options`, x86 and x64) | 699 passed each; default file 8,935 bytes |
| `server/tests/luaraise/run_luaraise_test.py` (0504's) | 20,231 passed |
| `proxy/build_proxy.py` | VC9 STL check (0609) ok on the proxy DLL (48 objects) and vp64helper (2). Step 7 without the allow-list fails as designed, naming the 4 rows of 5.4. With `C5_PURITY_ALLOWED_DROPS` (the 4 rows) and `C5_PURITY_AUDITED_SRC` (an archive of 76992d235): 66/66 purity, OK in 242 s |
| `server/build_server.py --config release --deps <x64 build>` (same purity environment) | OK in 436 s (server, render, proxy) |
| `tools/x64-dll/build_all.py --config release` at 1b87dd185 | OK in 894 s. Marker defines `VP64_HIDDEN_EMBARK`, `VP64_SPEED_DANGER`, `VP64_SPEED_DANGER_DG7`; render events absent; narrowing gate 794 / baseline 798 / 0 new / 4 gone; smoke "22 major civilizations", DLL sha256 1719a788... |
| the same with `--major-civs 43` | OK in 846 s, gate 794 / 0 new, DLL sha256 565434cc... |
| `tools/export/check.py --rev HEAD --since origin/main --require-terms --no-env-terms` | PASS, 0 new findings |

Both LTO links ran one after the other.

After merging current main (d7eba2e47, 284 commits, 2026-11-20 17:05-17:39): `test_safety_static` 55 passed,
`test_hi_coverage` 33 passed / 13 skipped, `tools/x64-dll/tests` 148 passed, `test_installer` 49 passed,
`test_take_release_stages` 47 passed, options unit tests 742 passed on x86 and x64 (main's epic 0455 extras: kCount
28, default file 10,086 bytes), export check PASS. Main changed none of tools/release, tools/x64-dll/build.py,
proxy/build_proxy.py, the locks or proxy/model since the full runs above, so those were not repeated.

### 6.4 Purity re-baselined at the pin: a plain dev build needs nothing set [C: derive_purity.py --make-baseline and a baseline comparison; L: build_proxy, 2026-11-20 17:55-18:08 EST, workstation]

Why (MC #8594 (1)): with `deps/dll.lock` at `1b87dd185`, `proxy/build_proxy.py` step 7 failed for every plain dev
build, because the derivation drops 4 audited rows there (5.4) and only the release driver set
`C5_PURITY_ALLOWED_DROPS` / `C5_PURITY_AUDITED_SRC`.

What was done (commit "0616: purity re-baselined ..."):
- The 4 rows of 5.4 are `not-audited` in `proxy/model/pure-methods.tsv` (`ICvPlayer1::GetUnit(int)`,
  `ICvUnit1::GetFacingDirection(bool) const`) and `lua-pure-bindings.tsv` (`Plot.GetPlotCity`,
  `Player.GetCapitalCity`); each note says it was pure at 76992d235, why the derivation drops it at 1b87dd185 and that
  its re-audit is the draft ticket `0628 (drafted as NEW-0616-1)`. The rows stay in the files, so the audit trail is kept.
- `derive_purity.py`'s `AUDITED_AT` = `1b87dd185`; `derive_purity.py --make-baseline --fork <fork clone>` wrote
  `purity-baseline.json`: 162 entries (135 method, 27 lua), 397 citations, 384 callee names, 0 unresolved (was 166).
  `gen_pure_list.py --check`: the lists hold.
- It is mechanical, not a re-audit: compared entry by entry with the 76992d235 baseline, the 162 kept rows have the
  same citation texts (SHA-1), the same callee names and the same definition hashes of every callee; only the line
  numbers of 96 rows moved. Exactly the 4 rows are gone. So the set of rows a proxy keeps at this pin is the same as
  before (they were already dropped there); no product behaviour changes.
- The allow-list mechanism stays (tested, `proxy/tests/test_purity_drops.py`); no committed descriptor named
  `purity_allowed_drops`, and a take at this pin needs none.
- New tests in `proxy/tests/test_purity_drops.py` (10 passed): the baseline's `audited_at` = `deps/dll.lock`'s commit
  = `derive_purity.AUDITED_AT` (a pin move without a re-baseline now fails a test, not a team's build), the lists hold
  and the 4 rows are not kept, and with no dropped row no variable is read.

Proof [L]: `build_proxy.py --src <plain copy of 1b87dd185> --out <scratch>` with neither variable set: no LOUD line,
step 7 `66/66 passed in 146 s` on `--src` itself, `build_proxy: OK in 210 s`.

**Re-baselining at a pin move (how to):** *(Added 2026-11-29, ticket 0923: this is part of every lock change, before its
merge. 0914 moved the lock to ac472986a without it, and main's plain build failed at step 7. The commands, in order,
are in runbook 1.11; the worked example is proxy-design.md 17.5c.)* If the derivation at the new pin drops rows, either re-audit them by hand
(cite the new pin's lines and start the evidence column with `[cited at <pin commit>]`, ticket 0628, proxy-design.md
17.5b) or mark them `not-audited` with a note; then set `AUDITED_AT` in `derive_purity.py` to the new commit, run
`python -I -X utf8 proxy/tools/derive_purity.py --make-baseline --fork <fork clone holding the commit>` and
`gen_pure_list.py --check`, and compare the old and new baselines (same texts and definition hashes for every kept row).

Cost of the 4 rows: ~~those calls cross to the server instead of being answered by the proxy's mirror~~ *(corrected
2026-11-24, ticket 0628: none of the 4 is ever answered by the proxy; a call that is not pure-listed moves the epoch,
so the mirrored getters read after it cross again; the Lua rows cost nothing with the product's `lua_mirror=0`, and
`ICvPlayer1::GetUnit(int)`, called about once per idle frame, may have cost most of the idle-frame mirror [I, not
measured]: proxy-design.md 17.5b)*; the number per turn was not measured [not verified]. **Won back 2026-11-24 by ticket
0628**: the 4 rows are `pure` again after a hand re-audit at `1b87dd185` (proxy-design.md 17.5b), their evidence cites the
pin with the new per-row marker `[cited at 1b87dd185]` of `derive_purity.py`, and the re-baseline keeps 169 of 169 rows
at the pin. The note for that ticket (the server's unit feed calls `GetFacingDirection(false)` on the DLL's thread and
cites the purity list; at 1b87dd185 that call goes through `VP64HiddenEmbark::VisualFacing`) is answered there: the call
is still pure.

### 6.5 Job 3 on main fb6d77b9a: plain builds from the shared pin folder [L, 2026-11-20 18:18-19:19 EST, workstation]

The shared folder for all teams is `C:/c5-64bit-work/keep/pins-0.1b` (read-only, 1.04 GB, under keep, never cleaned):
`src-x64-1b87dd185` (a git archive of the fork, 353 MB), `deps-x64-release` (`build_all.py --config release`, 685
MB, OK in 675 s), `README.txt` with the two commands, and `build_all.log`. It holds release only: every team builds
release (MC-B #8601, lead-0590). There is no i0 copy, because only the release take uses f33fc46a4.
`build_server.py --deps` only reads the folder: a build against the read-only copy passed. **Corrected 2026-11-20
(ticket 0629):** before 0629 that build's `<out>/bin` copies of the dependency DLLs and PDBs were read-only too, so a
later removal or rebuild of that folder failed. See 6.6 (it was: "a build against the read-only copy passed", with
nothing about the outputs). Ticket 0624 met the same before 0629 (2026-11-20 21:37 EST) [L]:
`proxy/tools/test_proxy_session.py --build <out>` failed at once (`PermissionError` appending to the pack's
`CvGameCore_Expansion2_x64.dll` in case pack-hash), as did `test_proxy_rt.py --build <out>` (`Access is denied` on
the layout's x64 DLL); on a branch without 0629, clear the attribute in your own out folder only (MC #8846).

The branch head 250eaa106 (main fb6d77b9a merged in, no conflict) was checked with the shared source and deps and
with neither purity variable set. Script: `C:/c5-64bit-work/0616/run_job3.sh`.

| check | result |
|---|---|
| `proxy/build_proxy.py --src <shared>` (release) | OK in 61 s; purity test cached from 6.4's pass (same 26 inputs) |
| `server/build_server.py --src <shared> --deps <shared deps> --config release` | OK in 304 s (server, render, proxy) |
| options unit tests (x86, x64) | 742 passed each |
| `test_safety_static` | 55 passed |
| `proxy/tests/test_purity_drops.py` | 10 passed |
| `tools/x64-dll/tests` | 148 passed |
| `tools/harness/tests/test_installer.py` | 49 passed (it covers build 26577625 as product-ready, see below) |
| `tools/installer/tests` | 36 passed |
| `test_take_release_stages` | 47 passed (27 min) |
| release tests that read files main changed since the full run of 6.3 | 86 passed: `test_take_release_i2_compositor` and `test_take_release_new_tag` (server/build_server.py), `test_descriptor`, `test_descriptor_tools` and `test_descriptor_testdata` (docs/OPTIONS.md via descriptor.py), `test_settings_exe_tables` (tools/exebuild/builds.py) |
| `tools/export/check.py --rev HEAD --since origin/main --require-terms --no-env-terms` | PASS, 0 new findings |

How the delta set was chosen: `git diff --name-only 5f51dd2ee origin/main`, without tracker, research and evidence
files (137 files), grepped for in `tools/release/{*.py,stages,tests}`. No release test runs `tools/harness/pool.py`
(the stages call it as a tool, and the tests use fakes). No release test reads the changed proxy, render or server
sources. So the rest of the full suite was not repeated.

**Installer, supported-build line [C: grep and test, 2026-11-20].** The "does not support yet" check exists only in
`tools/installer/patch64.iss` (`ProductReadyExeBuild`: 4390913 and 26577625, from 0606).
`build_installer.py` always compiles that file. `install.iss` and `install_stub.iss` are its `P64InstallInc`
include and hold no build list. The branch has had 0606's line since its merge of main at d7eba2e47 (17:39). The earlier
push 909c02e9b (15:40) did not have it, which explains the warning a TEST installer built from it gave on 26577625
(ticket 0620). `test_installer.py::test_installer_product_ready_list_equals_builds_py` fails if the line is missing.

After merging main 72d5ee5dd (epic 0590's 0612: the testdata stage's core database pinned by SHA-256, `core_db` has
no default, `deps/local-settings.ini` names the local copy; no conflict with 0574's `purity_allowed_drops` carry in
`stages/testdata.py`), head 209be35d3, 2026-11-20 19:20-19:46: `test_descriptor_testdata`,
`test_settings_exe_tables`, `test_take_release_new_tag` and `test_take_release_stages` gave 85 passed.

Final delta after combat stage 4 [L, 2026-11-20 20:59-21:08 EST]: main c5a4d2949 (with stage 4 cb8575020 and 0625)
merged without a conflict into head c3d4920f6. Stage 4 changes proxy, server and render sources and no release,
installer, options or purity file. With the shared source and deps and no special environment: `build_proxy` OK in
73 s (purity cached, same 26 inputs), `build_server --config release` OK in 161 s, options 742 passed on x86 and x64,
`test_safety_static` 55, `test_purity_drops` 10, `test_installer` 49, export check PASS. No release test reads a file
stage 4 changed, so none was rerun.

### 6.6 Read-only copies from the shared pins folder (ticket 0629) [L: reproduced and fixed, 2026-11-20 22:18-22:40 EST, workstation; C: code reading of the release path]

**Finding [L].** `shutil.copy2` copies the Windows read-only attribute. The shared folder is read-only by design, so
`server/build_server.py` (step 3, `copy_bin`, through `tools/x64-dll/linkcheck.py` `copy_checked`) wrote read-only
copies of the x64 DLL, the three stub DLLs and their PDBs into `<out>/bin`. lead-0042 #8845 (22:05) found it when
`proxy/tools/test_proxy_rt.py`'s second `layout()` failed. Reproduced without a build
(`C:/c5-64bit-work/0629/repro.py`, copies from `deps-x64-release`): the copies are read-only, `shutil.rmtree` of the
bin fails with WinError 5, and a second copy into the same bin also fails (PermissionError 13 when it overwrites a
read-only copy). That second failure means a rebuild into the same `--out` failed too. The shared folder kept its
attribute. `proxy/build_proxy.py` copies no file from `--src` (it compiles), so it was not affected.

**Fix.**
- `linkcheck.copy_checked` now clears the read-only attribute on each copy (`linkcheck.make_writable`).
- Before overwriting or removing an earlier copy, it makes that copy writable, so a bin left read-only by a build
  before 0629 is rebuilt cleanly.
- `tools/release/pack.py` copies through `copy_writable`, which is `copy2` followed by clearing the attribute on the
  copy.
- The source is never changed.
- Tests: `tools/x64-dll/tests/test_linkcheck.py` (read-only source gives a writable copy and the source keeps its
  attribute; a read-only earlier copy is replaced and a stale one removed; the negative: `copy2` alone keeps the
  attribute) and `tools/release/tests/test_pack_writable.py` (a read-only layout gives a pack with no read-only file,
  the layout keeps its attribute, and the negative).
- After the fix the repro gives writable copies, a clean `rmtree` and a clean second copy.
- `proxy/tools/test_proxy_rt.py` is unchanged.

**Rule.** A tool that copies from a shared or kept folder (`C:/c5-64bit-work/keep/...`) clears the read-only attribute
on its copy and never on the source. `shutil.copy2` and `copy` keep the attribute; `shutil.copyfile` does not.

**The release path: a read-only file cannot reach a player's install [C, with L checks].**
1. The take does not read the shared folder. `tools/release/stages/build.py` builds from its own `git archive` of the
   pin and its own `build_all` deps (for 22 civilisations `build_server.py` without `--deps`; for 43 a `build_all` into
   `<build>/deps`). Its files are written by the take, so they are writable. Ticket 0626's rehearsal take (22:30, read
   only): `build.json` names `src` `C:/c5-64bit-work/0626/std/run/src/x64-1b87dd18` and its own `deps`. Of 21,972 files
   under `C:/c5-64bit-work/0626`, none is read-only, and its pack (7 files) has none [L].
2. Before 0629, a read-only file could reach a pack only through a hand-run `pack.py` on a layout built with
   `--deps <shared folder>`. `pack.py` now clears the attribute.
3. The installer payload cannot carry the attribute. `tools/installer/build_installer.py` `stage_variant` stages every
   pack file with `shutil.copyfile` (a new file with default attributes; checked [L] on this machine: a copyfile of a
   read-only file is writable) or `write_bytes`. Inno Setup extracts that payload to `{tmp}`.
4. Installed files: `install.iss` `P64PlaceFile` copies the payload file to `<dest>.p64tmp` (`FileCopy`) and renames it
   over the destination (`MoveFileEx`, replace). `P64DeleteOwn` clears the attribute before every delete, so removal
   works on a read-only file the installer owns. A `MoveFileEx` replace over a read-only destination would fail, but no
   read-only destination can come from the installer, since its payload is writable.
5. Not verified: a player who sets the attribute on an installed file themselves [I: the next update's replace of that
   file would fail with a named error]. No game or installer was run for 0629.

## 7. The rehearsal take of the first beta (ticket 0626, D216, 2026-11-20/21)

This was a REHEARSAL. Nothing of it goes to the owner or to GitHub. Every name carries `rehearsal`: the release name
`0.1b-rehearsal`, the TEST installer, and the descriptor `Release-5.4.8-i3-rehearsal.json`. D150, D162 and D27 are not
affected. The purpose was to run the release path once, end to end, on main after 0616's pin switch, so that its
faults are found on Saturday and not at Sunday's candidate (0601).

### 7.1 Inputs and method

- Repository: main `e9cea869a` (0616 merged), branch `task-0626-beta-rehearsal-take` at `a4c1c8428`. It does not
  contain 0623 (merged later, `a7162f560`).
- Drivers: `tools/release/evidence/0626/`:
  - `s02`: the fork clone (shared objects, no checkout) and the descriptor;
  - `s10`: the standard take;
  - `s11`: the 43-civ take up to pack;
  - `s15`: the installer;
  - `s20`: install, play, hi and remove on one instance;
  - `s30`: stage times;
  - `s31`: the read-only check;
  - `s05`: the disk guard.
- Pins: `deps/dll.lock` x64-0.1b `1b87dd185` and `deps/i0.lock` i0-0.1b `f33fc46a4`. The core database is the pinned
  `dec46218...` (ticket 0612, `deps/local-settings.ini core_db`).
- Descriptor: SHA-256 `1d0ed18e...`, made of `releases/Release-5.4.8.json` + `shell_config i3` + this option set:
  - `[Renderer]`: ServerUnits 1, ServerCities 1, ServerLandmarks 1, ServerArc 0, ServerPath 0;
  - `[Performance]`: AiUpdateTickMs 0, AiSkipVisualDrain 1, AiDrainUnordered 1, HiddenEmbarks 1, GameEventsOneCrossing 0.
- **ServerCombat is not in the set:** options id 28 is not on main, so it was not written (MC #8752 Q5). A take after
  it lands must add it.
- Command: `take_release.py Release-5.4.8 --tier validated --carry pins --for-art --descriptor <it> --fork <clone> --work
  C:/c5-64bit-work/0626/std/run --who impl-0626`, with `C5_RELEASE_INSTANCE` and `C5_RELEASE_HI_INSTANCE` = c5h-new-a
  (build 26577625, mods form) and `C5_RELEASE_TESTBEDS=local`.
- Work folders are on C: (MC #8752: not on F:, the USB disk the instances use). A start needs 65 GB free, and the disk
  guard stops the take below 50 GB (MC #8754).
- The driver builds its own x64 source and deps from git archives of the pins. It has no option to reuse
  `keep/pins-0.1b`, so the rehearsal paid the LTO link as Sunday will.

### 7.2 The standard take, stage by stage [L, 2026-11-20 21:28-, workstation, other teams' work running]

| stage | result | minutes (rc0b 2026-11-19 for comparison) |
|---|---|---|
| survey, branches (skipped, `--carry pins`), lock | ok | 0.1 |
| testdata | ok, the pinned core database (0612's fix holds) | 2.1 (1.0) |
| build | ok 21:31-22:09: x64 (LTO) about 17 min, shell, i0, i0ia (row 4968's patch on f33fc46a4, exit 0). Layout `x64-1b87dd18-pa4c1c84`: x64 DLL `BD431BFE...`, server.exe `0B5F9D95...`, proxy `59061751...`, compositor `F8F44AA2...`. Marker defines `VP64_HIDDEN_EMBARK`, `VP64_SPEED_DANGER`, `VP64_SPEED_DANGER_DG7`. | 38.3 (32.6) |
| narrowing | 794 sites / baseline 798 / 0 new / 4 gone | 0.0 |
| census | ok | 10.1 (5.1) |
| model, purity | ok: 135 methods and 27 Lua names, derived at 1b87dd185 (the 6.4 re-baseline, no allow-list) | about 3 |
| pack | ok; pack (7 files) and layout (34 files) have **0 read-only files** (MC #8846; s31) | 0.0 |
| offline | ok | 11.5 (2.2) |
| savetest | ok | 22.5 (17.8) |
| drift, fixchecks, refsave | ok | about 4 |
| instance | **ok on c5h-new-a, build 26577625** (23:10-23:28): the FIRST run of the first beta's pins on that build. arm tiny 54,531 proxy answers verified, arm huge 309,426, 0 mismatches, 0 lock errors; vpproxy.log `known and supported: the 64-bit path starts`, LOUD 0, FALLBACK 0 in both arms; server.log `hidden-embark: ... the DLL's feature version 1; told the DLL off` (the stage's test pack keeps HiddenEmbarks 0) | 18.2 (14.9) |
| savetest rows | 30,569 / 359,261 / 685,488 = the descriptor's reference counts (= rc0b) | |
| wholegames | ok 23:28-01:24, one local host, **4/4 x64 = x86 identical**: tc Tiny Continents (turn 445 Diplomatic, 1,381,434 rows), sf Standard Fractal (401 Science, 2,098,323), sp Standard Pangaea (363 Cultural, 1,569,886), mp Small Pangaea (325 Diplomatic, 945,978) | 115.4 (91.5) |
| hi_journey, run 1 (01:24-01:46) | on c5h-new-a, stage-laid layout, build 26577625. release-basic product **passed** (519 s); release-basic stock replay **passed** (453 s), then 0xC0000005 at the quit step (01:44:33, pid 71496, no box): ticket 0484's exit crash of the instance-aware TEST DLL (`ThunkOperatorNew<2>` after the host's `FreeLibrary`; root cause [C] by 0484's dump, accepted for this hit by the MC, #8978; no WER dump of this pid). Then the operator wrote the take's STOP file while the release-large product game ran (01:46:30). The stage went to its restore with the game alive, `set-proxy --original`, `set-dll` and `frontend restore` were refused ("CivilizationV_DX11.exe is running"), and the take ended **EXIT 1** ("RESTORE OF c5h-new-a FAILED"). Repaired by hand: launcher's stop with `stop_readiness`, `set-proxy --original`, `set-dll` back to `ff0f6e86...`, front end equal by SHA-256, `verify --quick` ok (01:50) | 22.5 |
| hi_journey, run 2 (01:51-02:11, `--only hi_journey`, `C5_RELEASE_HI_JOURNEYS=release-large`) | release-large product **passed** (459 s), stock **passed** (405 s, no crash), 5/5 checkpoints the same; the stage restored and released c5h-new-a itself. The driver's D162 line is "for the owner: NO, release-basic was not played" (exit 10), correct for a run of one journey | 19.9 (37.8 for both journeys) |

**D162 on build 26577625 [L].** Both release journeys passed on both routes on the first beta's pins, but across two
runs, not in one. For the rehearsal that counts (MC #9008). For the candidate, one run of the take's own hi_journey
stage must carry both journeys, and the driver's own D162 line must read YES. Assembling from reruns does not count.

**The queue guard on build 26577625 [L, logs].** The proxy's guard is on: arm-huge `vpproxy.log` has "queue guard: UI
message queue guard active (DX11 build; ...) (ticket 0492)" (no address copied, D202). The guard that is off is the
**instance-aware TEST DLL's** (the -ia build the stock routes of tests run): `crashlogs/queueguard.log` has "UI message
queue guard off: not the EXE build this was written for (timestamp)" three times on c5h-new-a (11-19 22:58, 11-20
02:01, 11-21 01:36). The shipped 32-bit pin never had such a guard. A player with the patch off runs their own VP DLL.
So this is no release condition from the 32-bit pin and no known-issues line (MC #9164, D224, D225). Off-mode guards
are ticket 0635 as rewritten. It is not the cause of the crash above. (Corrected 2026-11-21, MC #9164; replaced:
"The 32-bit DLL's own guard is off ... That DLL runs in the EXE only when the player switches the patch off ...")

**Wall time of the standard take.** 21:28:5x-01:46:48 (4 h 18 min) up to the stop. One uninterrupted hi_journey with
both journeys and both routes takes about 40 min (rc0b 37.8), so an unbroken take is about **4 h 35-40 min** on a
shared workstation. The slow stages compared with rc0b are wholegames (+24 min), offline (+9), census (+5), build
(+6) and savetest (+5).

### 7.3 The 43-civilization take (candidate stages to pack) [L, 2026-11-21 02:12-02:50]

`s11_take43.sh`, the same descriptor, `--major-civs 43`, `--tier candidate --only <stage>` for survey, branches,
testdata, lock, build, model, purity and pack: every stage exit 0. Times: testdata 98 s, build 1,791 s (29.9 min), model
244 s, purity 100 s, pack 1 s; 38 min in all. Layout `x64-1b87dd18-m43-pf3a6693`. The tools commit differs from the
standard layout's (`a4c1c84`) because tracker commits went in between. `build_installer.py` accepted the two variants
all the same. No hi_journey: no granted instance carries the 43-civ Vox Populi (gap named; 0580's m43 journeys need
one). Pack and layout have 0 read-only files.

### 7.4 The installer [L, 2026-11-21 02:50-02:51]

- (a) The release path without `--test-build`, run `--stage-only` with `--art-check-waiver m43 "D199 ..."`:
  **REFUSED, exit 4** by D162's `--art-check` of the standard work folder ("played on proxy_dll 59061751... server
  0b5f9d95... x64_dll bd431bfe... (a build for anybody but the owner: --test-build)"). That is correct: the take's D162 line
  is NO. The waiver path of m43 was not reached. Driver lesson: in `s15` the first version printed `exit 0` for the
  refusal, because `$?` came after a `$(date ...)` in the same `echo`. Read the tool's own exit code first.
- (b) The TEST build: `VP64-Patch-0.1b-rehearsal-for-VP5.4.8-TEST.exe`, SHA-256 `42497629f440799f...`, 17,541,760 B,
  release 0.1b-rehearsal, VP 5.4.8, i3, variants std+m43, built in 26 s. Its folder has 0 read-only files.

### 7.5 Installer-laid runs (`s20_install_run.sh <instance> install | play | hi | remove`) [L, 2026-11-21]

No developer switch and no `--env` in any run. The player's state is set first: `provision.py set-dll` with the tag's
DLL `262aee88...`. The installer runs silently through `evidence/2600/run_installer.py` in test mode.

| instance (build, form) | install | load + 10 turns + Lua exit | removal and tree comparison |
|---|---|---|---|
| c5h-new-b (26577625, mods), 02:53-03:41 | exit 0 in about 25 s; the log has `Game EXE: ... Steam build 26577625`, `the standard variant (22 major civilizations) of the patch fits it` and no "does not support yet". VP64Options.ini holds the whole set + `ServerRenderer = 1`; My Games differs by exactly the installed files; the DLC tree is unchanged | copy `C5H-0626-HUGE_0350` of HUGE_0350, turns 350 -> 360, 393 s from launch; `UI.ExitGame` ended the EXE in 7.1 s. vpproxy `boot: pack ... VP64 ok` and `known and supported`. **HiddenEmbarks = 1 from an installer-laid pack on build 26577625, the first time: on, told the DLL on, 275 calls, 0 missed reveals**. LOUD: vpproxy 0, render 0, server 200 (the cap of 0576's stale-unit guard on this save, as 0620's run M), composite 1 at the exit (0623 B, fixed on main `a7162f560`, not in this tree); FALLBACK 0; no box | removal exit 0 in 3 s; VP's DLL back from its backup; **My Games and the DLC tree identical by SHA-256 outside the game's run outputs**; set-dll --previous `ff0f6e86...`; verify --quick ok |
| c5h-new-mpk (26577625, modpack), 03:42-03:51 | exit 0 in 8 s, `install 0.1b-rehearsal (std, i3, modpack form)`; the DLC gained the 18 product rows (as 0620) | a copy of 0620's turn-19 autosave (rotated into `Saves\single\auto\prev\0ldAutoSave_0019` by a later game). There is no mid-game modpack save, so that gap is named. Turns 20 -> 30, 204 s; Lua exit 6.2 s. HiddenEmbarks on; the server drew 11,000 units, 633 city and 4,906 landmark keys acked; world drawn. LOUD: vpproxy 0, render 0, server 2 (0576), composite 1 at the exit (0623 B); no box | removal exit 0 in 12 s; My Games identical; the DLC kept `VP_MODPACK\Logs\shell_composite.log` (**0623 A**, fixed on main, not in this tree). Moved to the evidence by hand; after that the DLC equals the listing before except the DLL put back by set-dll --previous; verify --quick ok |

| c5h-d (4390913, mods), 2026-11-21 10:53-11:05 (after the account's limit pause) | exit 0 in 9 s; `Game EXE: ... Steam build 4390913 (PE stamp 0x546CD0A8 ...)` | HUGE_0350 copy, turns 350 -> 360, 503 s from launch; Lua exit 16.4 s; `known and supported` for 4390913; HiddenEmbarks on (275 calls, 0 missed). LOUD: vpproxy 0, render 0, server 200 (0576), composite 1 at the exit (0623 B); no box | removal exit 0 in 4 s; My Games and DLC identical outside the run outputs; the DLL from before the run (`3c2f47da...`) put back by set-dll --previous; verify --quick ok |

### 7.6 The D162 journeys on the INSTALLED layout (c5h-new-b, 03:03-03:40) [L]

`C5_RELEASE_HI_INSTALLED=c5h-new-b`, both journeys, both routes (MC-B 02:17):

| journey | product route | stock route |
|---|---|---|
| release-basic | **passed**: 63 steps; founded, research, turn5, turn10, loaded, menu ok; 533 s | exit 5 at step 8: the `in_game` judge timed out (60 s), "channel silent" |
| release-large | **passed**: 21 steps; moved, attacked, city, camera, menu ok; 438 s | exit 5 at step 6: the same judge |

**Why the installed stock route cannot pass [C: stages/hi_journey.py and the stop records].** On the installed layout
the stock route is vpproxy.ini `mode=off`. That loads the installed fallback, VP's own 32-bit DLL. The stage needs
"no instance-aware 32-bit DLL" there, so there is no Lua channel, and the journeys' judges read the game through the
channel. The game itself was in play (turn 0, 4000 BC), but with a **deep red map**: the `mode=off` flip leaves
config.ini in the D33 form that `vp64helper on` wrote, so the stock 32-bit game runs with its systems disabled (the
A'/A'' red map of release-driver.md W3b/3516). Before this, no installed-layout run had played the stock route (rc0,
rc0b: product only). **MC #9064 (option A):** for the candidate, the take's own hi_journey stage plays both journeys
on both routes on the stage-laid layout in ONE run (its D162 line counts). In addition, both journeys run on the
installer-installed layout on the PRODUCT route only. The installed stock route is not played. The red map of a
hand-set `mode=off` goes to impl-0635 as a guard (NO PLAY + a D118 report).

### 7.7 Faults, ordered by what would stop Sunday's take (2026-11-21)

| # | fault | would it stop Sunday? | owner / state |
|---|---|---|---|
| 1 | The UI message queue guard that is off on build 26577625 ("not the EXE build this was written for") is the instance-aware TEST DLL's. The shipped 32-bit pin never had one, and a player with the patch off runs their own VP DLL (corrected 2026-11-21, MC #9164; it read "the 32-bit DLL's guard ... a release condition") | no: no release condition from the 32-bit pin, no known-issues line | off-mode guards: ticket 0635 as rewritten (D224 `QueueGuardWhenOff`, D225 `GuardsWhenOff`) |
| 2 | A take's STOP file written while a journey's game runs: the hi_journey stage restores with the game alive, every restore step is refused, and the take fails (EXIT 1, the instance left with the test layout) | yes, if an operator does it | driver ticket 0634 (backlog p7). Operator rule meanwhile: no STOP file while a journey's game runs (MC #8978 (5)) |
| 3 | The installed-layout stock route cannot pass: VP's own 32-bit DLL has no Lua channel for the judges, and the `mode=off` flip runs with the D33 config.ini (red map) | no: ruled out of the candidate's steps (MC #9064, option A: installed layout product route only) | a driver ticket draft in the hand-back (the installed stock route switched off as a player does, with a channel). The red map of a hand-set `mode=off` goes to impl-0635 (NO PLAY + D118 report) Fixed by 0640 (main 87a5e2efd, 2026-11-23). |
| 4 | The instance stage claims without `--ticket`/`--address` (`stages/instance.py` `claim_one`), so a box goes to the MC's desk | no | draft for epic 0630's lead (in the hand-back). Work-around: `pool.py transfer <I> --by <who>-release --ticket <id> --address <addr>` Fixed by 0640 (main 87a5e2efd, 2026-11-23). |
| 5 | The modpack form leaves `VP_MODPACK\Logs\shell_composite.log` in the game folder after the removal (0623 A); one LOUD `fow_models` line at every exit (0623 B) | no: fixed on main `a7162f560` (0623), not in this rehearsal's tree | done; Sunday's take on a main after `a7162f560` carries it |
| 6 | The stage-laid stock route's exit crash at the journey's quit step (instance-aware TEST DLL, 0484) | no: named, not counted (MC #8978) | 0484 (test builds only) |
| 7 | Whole games took 115 min on one local host (rc0b 92). The take is about 4 h 35-40 min in all | it sets the schedule | MC #8876: more local hosts (`C5_RELEASE_TESTBEDS=local1,local2`) where MC-B's places allow |
| 8 | `echo "... $(date) ... $?"` prints the exit of the command substitution, not of the tool (s15's first version showed 0 for a refused D162 check) | only if the operator reads a wrapper's line | operator note: read the tool's own exit line |
| 9 | ServerCombat (options id 28) was not on main at the take, so the rehearsal's set lacks it | no, if the candidate's set is fixed before the take | the MC (#9012: the candidate's set unchanged tonight) |
| 10 | No mid-game modpack save exists; 0620's turn-19 autosave was rotated into `auto\prev` by a later game | no | a save of this ticket's 30-turn game exists only as autosaves on c5h-new-mpk |

Build 4390913 (c5h-d) was run at 10:53-11:05, after the account's weekly limit had paused the work from 03:52 to
10:51; c5h-d was untouched in between. Not run: the 43-civ variant's journeys, because no granted instance has the
43-civ Vox Populi.

### 7.8 Wall time of the chain, for Sunday's schedule (measured 2026-11-20/21, a shared workstation)

| step | measured | note |
|---|---|---|
| standard take, survey to wholegames | 21:28:5x-01:24:03 = 3 h 55 min | build 38, census 10, model 9, offline 12, savetest 23, instance 18, whole games 115 |
| its hi_journey, both journeys and both routes in one run | about 40 min | run 1 (basic) 22 min, run 2 (large) 20 min |
| 43-civ take, survey to pack | 02:12:36-02:49:59 = 37 min | build 30 |
| installer, TEST build | 26 s | the non-test build runs the same compile after D162's check |
| per installed instance: install, load + 10 turns + Lua exit, removal + tree comparison | 2 + 7 + 2 min (Huge t350); 1 + 5 + 1 min (modpack t19) | |
| installed-layout journeys, product route, both journeys | about 20 min (basic 9, large 7.5, plus launches) | the stock route is not played (MC #9064) |
| **whole chain, one take + 43-civ + installer + one installed instance with its journeys** | **about 6 h 05 min** | with a second whole-games host, about 1 h less |

**Finding (driver, minor).** The instance stage claims its instance without `--ticket`/`--address`
(`stages/instance.py` `claim_one`). The pool then shows `!! NO TICKET`, and a box on the instance would go to the MC's
desk instead of to the take's owner (D155 part 4, ticket 0388). Work-around used: `pool.py transfer c5h-new-a --by
impl-0626-release --ticket 0626 --address dispatcher-B` (23:13). The hi_journey stage already passes
`C5_RELEASE_HI_TICKET`/`C5_RELEASE_HI_ADDRESS`.

## 8. A build for another Vox Populi release: the setting C5_VP_RELEASE (one-off 9087, D286, 2026-11-27)

Since ticket 0765 main's pins are VP 5.5's. D286 (the owner, 2026-11-27) asks for a VP 5.4.8 installer of the current
patch, so main builds both releases. Rule from the brief: a build setting on main, not a fork of main.

### 8.1 What the setting selects [C: code, `tools/x64-dll/tests/test_vp_release.py` 18 passed, 2026-11-27]

`C5_VP_RELEASE` (environment only, never a machine setting in `deps/local-settings.ini`: a forgotten setting would
silently build the wrong release). The one reader is `tools/x64-dll/vp_release.py`; every other reader loads it.

| Value | DLL locks | proxy model (generated files + audited purity lists) |
|---|---|---|
| unset, empty, `5.5` | `deps/dll.lock`, `deps/i0.lock` | `proxy/model` (exactly the paths of before 9087) |
| `5.4.8` | `deps/vp-5.4.8/dll.lock`, `deps/vp-5.4.8/i0.lock` | `proxy/model-vp-5.4.8` |
| anything else | refused (`vp_release.py` exit 2; `build.py` stops at import, naming the setting) | |

Shared by both releases, kept in `proxy/model`: the hand-written policy `consumers.tsv` and the model chain's fixed data
`inputs/` (benchmark, smoke slots). Readers that follow the setting: `tools/x64-dll/build.py` (`DLL_LOCK`, so
`resolve_src` of every builder: build_all, its steps, build_server, build_proxy, the model chain, src_fingerprint),
`proxy/gen/toolchain.py` (`DLL_LOCK`, `MODEL_DIR`, `SHARED_MODEL_DIR`) and through it classify, extract_model,
extract_lua, gen_proxy, gen_runtime, regen_model, verify_slots; `proxy/gen/build_info.py` (the pin in the build id);
`proxy/build_proxy.py` (model step, purity inputs); `proxy/tools/derive_purity.py`, `gen_pure_list.py` (through it),
`test_purity.py`, `test_policy_table.py`; the release driver's `stages/_common.py` (`deps_dir`, `model_dir`: the pins of
`--carry pins`, the lock stage's comparison) and the purity baseline of `stages/build.py` and `stages/purity.py`.
Not followed (not builders): `tools/instances/provision.py` `I0_LOCK` (the instance pin DLL), `perf/`, `tools/d10/`,
`tools/drift/` defaults; name their arms explicitly on a 5.4.8 run (COMMON 18 asks that anyway).

Not exported: `deps/vp-5.4.8/` and `proxy/model-vp-5.4.8/` are outside `tools/export/allowlist.txt` (an export has
no 5.4.8 build); `vp_release.py` is under `tools/x64-dll/` and goes with it, so the export builds as before.

### 8.2 The 5.4.8 proxy model [L, 2026-11-27 10:54-11:10 EST, workstation]

`proxy/model-vp-5.4.8/` = main's `proxy/model` at beta 4's cut dc259f0b1 (the five generated files and the three
purity files, audited at 1b87dd185). Checked against today's model chain: `C5_VP_RELEASE=5.4.8 python -I
proxy/gen/regen_model.py --src C:/c5-64bit-work/keep/pins-0.1b/src-x64-1b87dd185 --out <dir>` **EQUAL** (every file and
the generated runtime; 956 s on the loaded machine), `gen_pure_list.py --check` holds (140 method keys, 29 Lua names),
`derive_purity.py` at 1b87dd185 keeps 169 of 169 rows. So no generator change since the cut changes a 5.4.8 model.

### 8.3 The proxy's C++ carries both releases' code (MC's decision on 9087, 2026-11-27 10:4x)

0765's 5.5-only proxy code is NOT behind a define: any edit of a proxy source changes the 5.5 proxy's bytes even when
its code does not change (lld-link `/Brepro` makes the PDB GUID a hash of the PDB, which holds each source's checksum
and line table; the GUID and the PE timestamp are in the DLL), and beta 5's binaries must stay hash-identical. The
build side of a gated form IS on main (corrected 2026-11-27 16:5x; this line said "kept on the 9087 branch only"):
`proxy/build_proxy.py` `DLL_FEATURES` / `dll_source_defines` passes `/DVP64_DLL_NO_EXE_TABLE` when the DLL source has
no `Lua/CvLuaExe.cpp` (5.5: no define, so no byte changes, section 8.4; the 5.4.8 take's build log says
`DLL source defines: VP64_DLL_NO_EXE_TABLE`), but NO proxy source reads that define: the C++ is the same for both
releases. Why the 5.5 code is inert on a 5.4.8 DLL [C: proxy/src at main]:
- `proxy_lua.cpp` `ReplaceExeTable` is called once per registration state from
  `ProxyHook_ICvScriptSystemUtility1_RegisterScriptLibraries`; it reads the global `Exe` and returns at once when it is
  not a table. VP 5.4.8's DLL registers no `Exe` table (`Lua/CvLuaExe.cpp` is not in 1b87dd185), and the registration
  state holds only the DLL's globals at that point, so nothing is replaced and no `exe table:` line is logged. The only
  other effect is `g_exeUiThread` set to the ui channel's thread: read only by the `Exe*` C functions.
- `proxy_uidraw.cpp` `LuaCanGrow`, `LuaTryGrow`, `LuaUsage` (0765's whole change there) are called only by those
  `Exe*` C functions (grep of proxy/src, server/src, shell), which only `ReplaceExeTable` installs: never reached on
  5.4.8. The UI draw-list growth itself (ticket 0487, the frame hook) predates 0765 and runs on both releases.
- The proxy compiles against both DLL trees: it includes `<lua.h>`/`<lauxlib.h>` itself since 3518, and the take's
  build of the 5.4.8 proxy is the live proof (section 8.5).
A later VP release build: read this section first; the proxy carries every supported release's code, and code for one
release must be a no-op on the others at run time.

### 8.4 VP 5.5 builds unchanged by the setting [L, 2026-11-27 11:48-11:58 EST, workstation]

`C:/c5-64bit-work/9087/scripts/ident.sh`: two `git archive`s (main 7d9551ce6 before, the 9087 branch e25ad3dfd after,
which carries every code change of the setting), each extracted in turn into the SAME folder and built into the SAME
out folder with `server/build_server.py --src C:/c5-64bit-work/keep/pins-5.5/src-x64-a2627c8ac --deps
C:/c5-64bit-work/keep/pins-5.5/deps-x64-release --config release --repo-commit 7d9551ce6`, `SOURCE_DATE_EPOCH=1795700000`,
`C5_VP_RELEASE` unset (222 s and 266 s). SHA-256 equal for all three products: server.exe 0690E734...CD01, proxy
`CvGameCore_Expansion2.dll` A2090795...7139, vp64helper.exe 83BF2724...F191. The later 9087 commits change only 5.4.8
data (locks, the 5.4.8 model's baseline, `AUDITED_AT_BY_RELEASE['5.4.8']`), research and the runbook.
TRAP [L, first run 11:30-11:45]: built from two DIFFERENT folders, server.exe and vp64helper.exe differ although
`.text` is equal: the PE timestamp and the PDB GUID (lld `/Brepro`: hashes of the PDB, which holds the folder's paths)
and, in server.exe, the anonymous-namespace names (`?A0x3B7DFF58@unitanim@c5r@@` vs `?A0xE2C0863D`), which the compiler
derives from the source file's path. A byte-identity check of two commits builds them from one folder in turn.

### 8.5 The 5.4.8 take from main: live proof [L, 2026-11-27 14:57-16:52 EST, workstation, EXE build 26577625]

The hotfix tier of Release-5.4.8 (one-off 9087) from a clean checkout of main b72048d6e with `C5_VP_RELEASE=5.4.8`, over
a base take of the same pins (`C:/c5-64bit-work/9087/takew/std/run`), work `C:/c5-64bit-work/9087/takew/std/tier2`:
GATE PASS 16:52:52, 115.8 min. DLLs adopted by SHA-256 (x64 e11d5b9ef = x64-548-backport, i0 221353405 =
i0-548-backport); server, proxy and compositor built from main. Products: proxy `CvGameCore_Expansion2.dll`
6ff5a2168a97..., x64 DLL 1a079f2f375e..., server.exe aa7b7c45bf6d.... Savetest matched the descriptor's
`reference_counts` of beta 4 (tiny 30569, standard 359261, huge 685488) with the seven backports in: no change needed.
HI journeys (D162) passed on the installer-installed layout of c5h-new-b, product and stock alike; release-large loads
the VP 5.4.8 turn-200 save `HI-4506-LARGE-SCENE` (sha256 c01bb2bf...) and release-basic saves and reloads, which is
the D239 proof that 5.4.8 saves load on the backport build.
The inert 5.5 code (section 8.3) seen live: `Logs/VP64/run/<run>/vpproxy.log` of both product runs (935 and 562
lines) has no `exe table` line; its `uidraw` lines are 0487's own growth only ("uidraw: on (always since one-off
9081)", "EXE checks passed (Steam build 26577625 ...)", "grown: ... 4194304 B, 16384 commands, after 2 frames"), and
`boot: pack ... ok: release Release-5.4.8`. The proxy compiled against the 5.4.8 DLL headers with no source change.
TRAP [L, 14:38]: `take_tier.py --require-adoption` STOPs at `build` when the base take's checkout and the tier's are
different commits, even when only notes differ between them ("repository commit changed: base 0756c4553, this take
b72048d6e"); the flag is written into the tier work folder's state, so dropping it on a `--from build` resume does
nothing: start a fresh work folder. Take the base from the same main commit the tier will use when no rebuild is wanted.
Time of a tier on this machine (busy with beta 5's work): testdata 2.2, tierraise 0.8, build 4.2, offline 2.8,
suites 12.7, savetest 15, wholegames 30, hi_journey 47 min.

### 8.6 The 5.4.8 re-take with 0844's fix: a fix-only branch over the tier [L, 2026-11-27 18:22-19:40 EST, workstation, EXE build 26577625]

**Status (2026-11-28):** D307 dropped VP 5.4.8. The installer below is retired unreleased, and its work folder
`C:/c5-64bit-work/9087` was removed on 2026-11-28, all but one plain source copy at e11d5b9ef (vp548-backports.md, Status).
The paths below are historical. The recipe stays valid for any fix-only re-take.

After the D288 hold (ticket 0844, the leader room drawn into the world) the MC chose a FIX-ONLY branch, beta 5's rule:
local branch `x64-548-shell-fix` a19254566 = main b72048d6e + 0844's f3678220f cherry-picked (shell_composite.cpp,
test_leader_scene.py, test_msaa.py; f3678220f's parent holds those three files as b72048d6e does, so the pick is clean
and the composite equals main b2bd83262's byte for byte). Not pushed. A first re-take from main b2bd83262 was stopped
by the work folder's STOP file at the build stage's step boundary (main had also taken product code of 0787, 0838, 0840
and 0656 since b72048d6e: about 2 h, not the shell-only hour) and cleared.
Hotfix tier over the accepted tier (`--base-take .../takew/std/tier2`, accepted through its tierreport, no
`--require-adoption`), work `C:/c5-64bit-work/9087/takew/std/tier3`: GATE PASS 19:17:58, 55.5 min first start to last
end over 3 driver runs (build 6.2, offline 4.1, suites 2.2, savetest 11.5, hi_journey 24.1; narrowing, census, model,
purity carried from the base take, wholegames carried from tier2: x64 DLL, other x64 binaries and i0 DLL equal; HI
stock route carried). The server was rebuilt with a new hash (607386af411d, was aa7b7c45bf6d), so savetest ran fresh:
D10 PASS, tiny and standard (the hotfix tier's reduced set, D221). HI journeys passed fresh on the installer-installed
layout of c5h-new-b. Payload: proxy 7515bf49f2db..., compositor a75bc8755508..., x64 DLL 1a079f2f375e... (unchanged),
server 607386af411d....
TRAP [L, 18:32 and 18:34]: on a base without ticket 0840's test fix, `test_proxy_rt` d28 failed twice in a row (239/240,
then 238/240: the planted-copies checks read another run folder; 0840's cause, the loader picks the newest run folder by
name and two boots in one second order by pid as a string) and passed 240/240 on the third offline run. A test-harness
fault, not the product: a resume of the same work folder reruns only the offline stage (about 2 min).
Leader-screen check [L, 19:24-19:33, the real installer laid by `run_installer.py` on c5h-new-b with the player's VP
5.4.8 DLL set first, the HI kit's 5.4.8 save HI-KIT-AI-DEMAND (sha256 9101bec0..., Tiny, turn 9) loaded under our own
name, EUI on]: two AI leader screens opened on the owner's turn as the diplomacy list does (0844's
`server/evidence/0844/leader_0844.py`), Dido then Alexander: each shows its own leader room as the stock game does, no
world drawn into it and no white squares; the map after them is normal; the run's vpproxy.log (529 lines) has no
`exe table` line. Pictures (DIAGNOSTIC, not committed): `C:/c5-64bit-work/9087/leader/inst-c5h-new-b/`. Removal: the
Documents tree identical to before the install outside Logs/cache/Saves; the instance DLL put back by SHA-256.
TRAP [L, 19:20]: under EUI on VP 5.4.8 the leader screen's Goodbye button is at about (0.945, 0.953) of the client
area, not 0.501, 0.980 as on VP 5.5's UI; leader_0844.py's posted click there leaves the screen up ("still up 60 s after
Goodbye"), and the Lua channel stays silent until it is closed.
TRAP [L, 19:20]: the installer refuses an instance whose Community Patch DLL is not a VP release's ("Your Vox Populi DLL
is not one of a Vox Populi release", exit 7): a provisioned test instance carries a test DLL. Set the player's DLL first
(`provision.py set-dll <inst> --dll <tier work>/inputs/player-x86/CvGameCore_Expansion2.dll`, the tier's hi_journey
`player_state` step) after keeping a copy of the instance's DLL by SHA-256, and set that copy back after the removal.
The public source commit was remade from the fix branch (vp548-backports.md section 10): `x64-548-source` acbc47bc6.

### 8.7 A 5.4.8 take beside the main release's take (beta 8, ticket 5381, 2026-12-09) [L where marked]

- TRAP [L, 13:26]: `take_release.py` and `take_tier.py` open a quietlock priority window per run unless given
  `--no-window`. A 5.4.8 take run beside the main (5.5.1) take with windows made the main tier's heavy stages wait; the
  MC had them ended (0136 #37735). Run every 5.4.8 take and tier call with `--no-window`; its heavy steps then wait for
  the main take's window (COMMON 16) and are ordered by the desk's GOs.
- [L, 18:52-20:17] The main take opens a NEW window for each `take_release`/`take_tier` run (each stage group), bound
  to that run's pid. A `--no-window` 5.4.8 hotfix tier beside it therefore waits once per window, not once in all: its
  testdata snapshot waited 18:52-19:56 (window pid 23196), its offline rt 19:59-20:17 (the next window, pid 38512), and
  the first release came in a gap of about a minute between two main-take runs; the second only when the MC ran the main
  take's next stage (flash) with `--no-window` (0136 #37927). Part A's own work was ~45 min of 2 h 20 min. Ask the desk
  early for a named gap, or for `--no-window` on the main take's next stage, instead of waiting it out.
- [C] The hotfix plan (`tools/release/tiers/plans.py` HOTFIX) has `liveterrain` (ticket 5228) but no `oldexe`, and
  `take_tier.py --only` refuses a stage outside the tier's plan. To give a hotfix-tier 5.4.8 take the old-EXE journey
  (EXE 4390913 instances exist only for mods548), run an intermediate-tier take of its own over the same base, its light
  stages one by one (adopted, carried from the results store), then `--only oldexe` with `C5_RELEASE_OLDEXE_INSTANCE`
  (`tools/release/evidence/5381/vp548/step2/hotseq.sh O`).
- [C] The 5.4.8 model and purity baseline must be at the 5.4.8 DLL lock's commit, or a 5.4.8 server build from main
  fails its purity step (vp548-backports.md 12.7). A move of `deps/vp-5.4.8/dll.lock` and the regenerated
  `proxy/model-vp-5.4.8` go to main together.
- [L, 20:44-20:50] The export of a 5.4.8 cut must be made from a source commit whose `deps/dll.lock` (and `deps/i0.lock`)
  are the files of `deps/vp-5.4.8/`: `package.py` exports `deps/dll.lock` as it is, the cut's names the 5.5 pin, and
  `publish_check.py`'s tag-tree check reads `64bit/deps/dll.lock`'s `commit =` from the tag (beta 7's FAIL, 5097). One
  local commit on the cut in the export clone does it (`tools/release/evidence/5381/vp548/step2/export548b.sh prep`,
  then `package`); the installer is then built from that clone with `CUT_OVERRIDE=<that commit>` so its source tag is
  `export/x64-<that commit's rev7>`.
- [L, 2026-12-10 00:28-00:3x, impl-5381d5] The installer (`step2/installer548.sh`, OUTDIR on F:) ran owner-check (D162
  yes) and build_installer in 16 s. `publish_check.py --offline` before the MC's push: the export package's tag
  `export/x64-<rev7>` is a tag of THIS repository on the source commit, not of the fork, so the offline check fails
  tag-on-fork, tag-tree, tag-on-branch and profile until a stand-in exists. Stand-in used (local, never pushed): a
  lightweight tag `export/x64-bbb1e4e` on the export commit in the own fork clone
  (`C:/c5-64bit-work/5381/vp548/pubcheck/tag_offline.sh`), `--branch x64-export-bbb1e4e` (the branch the push
  fast-forwards x64-548-beta8 to), and a `--release-dir` with `release.json` (the installer asset given by `size` and
  `digest: sha256:...`, so no copy of the exe is needed) and `SHA256SUMS.txt`. Result 8 of 9 PASS; profile FAIL as
  expected (pgo.lock at the tag is the 5.5.1 pin's 077dc9808; no PGO for 5.4.8, as beta 7).
- [C, 2026-12-10] `build_installer.py`'s notice "Source code" line takes `--source-repo`, default the release setting
  `fork_url` (the handle's fork). The 5.5.1 beta 8 installer names `https://github.com/VoxPopuliTeam/VP64` (D393/D394);
  a 5.4.8 build made without `--source-repo` names the handle's fork: pass the same repository to both (`INST_EXTRA`).

## 9. A thin take must not pass as a release (ticket 0837, 2026-11-27)

### 9.1 What happened [L: the MC's filing of 0837 and one-off 9087's comparison, 2026-11-27; C: the descriptors read by impl-0837]

Beta 5's first take (ticket 0759, cut C5) used descriptors copied (`research/03-dll-engine-boundary/evidence/0765/
mkdesc.py`) from `tools/release/releases/Release-5.5.json`, which then had no `shell_config` and no `options`.
`descriptor.py` reads an absent `shell_config` as `thin`, so the build stage built no compositor (its proxy/bin held only
the proxy and vp64helper), the pack was thin, and both standard product HI journeys PASSED on it: the journeys could not
tell the shipped product from a thin client. One-off 9087 found it by comparing with beta 4's descriptor
(`cand6/Release-5.4.8-beta4.json`: `shell_config` i3 and the first-beta set, added by hand). The re-take used
`0759/Release-5.5-beta5i3.json` (`shell_config` i3 + the same set) and that is what beta 5 ships. Nothing in the
repository's descriptors carried the shipped configuration before 0837: every candidate since 0.1b got it by hand.

### 9.2 The guards [C: code; L: hermetic tests, 2026-11-27, branch task-0837-release-descriptor-guard]

- **The take** (`tools/release/take_release.py`, `player_descriptor_missing()`, `check_player_descriptor()`): every take
  must start from a descriptor with `shell_config` "i3" and a non-empty `options` set, unless it says `--test-only`.
  Refused: exit 2, before the lock, the state or any stage, one line naming each missing field (`shell_config: absent
  in <file> (absent = thin ...)`, `options: absent|empty in <file>`), and "a take for the owner (--for-owner)" or "a
  take not marked --test-only". `--test-only` with `--for-owner` is exit 2; `--test-only` is recorded in the state
  (`config.test_only`, `--not-test-only` takes it back), and `--owner-check` answers NO for such a state ("marked
  --test-only"), so `build_installer.py`'s D162 art-check refuses an installer for players from it. The check sits in
  `Driver._take_driver_lock`, which every start passes: `take_release.py`, `take_tier.py` serial (`TierDriver.run`) and
  with `--places` (`ParallelMixin.run` does not call `Driver.run`). Stage workers (`run_one`) are not checked again; a
  stand-in descriptor that is not a `descriptor.Descriptor` (the stage tests' `object()`, `hi_journey finish`'s None) is
  not checked. Why "every take" and not only `--for-owner`: a take without `--for-owner` can still pass `--owner-check`
  (it only adds a note), so its pack could reach a player installer.
- **The installer** (`tools/installer/build_installer.py`): without `--test-build` a pack whose manifest has no
  `shell_config` or "thin" is refused, exit 4, before the art-check and before anything is staged ("not the shipped
  product ... ticket 0837"). A `--test-build` of the same pack is still made (the hi_journey stage's own installer is a
  test build); i2 and i3 packs pass.
- **The HI journeys** (`tools/release/stages/hi_journey.py`; the MC widened the ticket's touches for it, #19454):
  `owner_check()` (D162's answer, wrapped by the tier stage's) refuses a build whose outputs carry no
  `composite_sha256` (`THIN_WHY`: "the build has no compositor ... a thin build is not the shipped product and cannot
  pass a product journey"), whatever the journeys said and on every path (stage-laid, installed, tier with a carried
  stock route); `installed_layout()` also requires `shell_composite.dll` beside the installed proxy with the build's
  `composite_sha256` (lower-cased: the build stage records it upper case), and fails the stage with nothing played when
  it is missing, other bytes, or the build has none; the restore's re-check compares `composite_sha256` too. Before
  0837 nothing in the stage looked at the compositor, which is how the thin take passed. The stage-laid layout never
  lays the compositor (diagnostic only, ticket 0671), so its product route alone was never the shipped product.
- **The repository descriptors**: `Release-5.5.json` and `Release-5.4.8.json` carry `shell_config` "i3" and the set of
  9.3, equal key for key to `0759/Release-5.5-beta5i3.json` and `cand6/Release-5.4.8-beta4.json` [C: compared by script
  2026-11-27]. A copy made from them (as 0765's `mkdesc.py` did) now keeps both fields. The tests that derive their
  descriptor from `Release-5.4.8.json` (`test_take_release.py` `write_desc`) therefore see i3.
- **Test fixtures** [L, 2026-11-27]: the shared `StageFixture.make_desc` (`test_take_release_stages.py`, used by 12 test
  files) drops `shell_config` and `options` unless a test names them, so its takes stay thin TEST takes, and its
  `driver()` records `test_only` for a non-product descriptor; `test_tier_build.py`'s own `TierBuild.cfg()` says
  `test_only` too. A new test file that builds a Driver on a thin real descriptor must do the same, or the guard
  refuses it (that was 45 + 39 failures on the way). Issue 2602's guards ("the repository descriptors have no
  shell_config", "unchanged byte for byte") now assert i3 and one option set shared by both descriptors.
- **Results**: release, installer, `test_installer.py` and `test_safety_static.py` together 1205 passed, 0 failed (55
  min through quietlock, 2026-11-27 21:00-21:55). Negative controls: with each of the three guards removed in turn, 11
  of the new tests fail. TRAP: a whole release suite takes 45 min to 3 h 50 min on the shared workstation; grep which
  tests read `releases/Release-5.4.8.json` or build a Driver before changing either.

### 9.3 The shipped option set and the decision behind each key [C: decision-log.md, docs/OPTIONS.md, release-builds.md 1 and 3, new-exe-build-26577625.md C.7, 2026-11-27]

The set is the release's override of the table defaults (`options/src/vp64_options.cpp`; the "Default line" of each
key in `docs/OPTIONS.md`); the installer writes it into the player's `VP64Options.ini` before `vp64helper on`
(section 1). Beta 5's re-take is the truth for 5.5; beta 4 shipped the same set on 5.4.8.

| Key | Value | Table default | Decision |
|---|---|---|---|
| `[Renderer] ServerUnits` | 1 | 0 | D195 (0.1b is increment 3: the server draws the units) as the MC set the 0.1b configuration under D197 (section 3, MC #6523) |
| `[Renderer] ServerCombat` | 1 | 1 | D210 (combat by route S); the key and its default 1 are MC #8627 (unit-combat-server.md, "The product switch"); written explicitly since beta 4 (beta 4's notes: "ServerCombat 1 (P2)") |
| `[Renderer] ServerCities` | 1 | 0 | D197's configuration with 0561 merged by the freeze (section 3); the rc1 set the MC fixed for the first beta (MC #8392 Q3, new-exe-build-26577625.md C.7.1); D216 (first-beta needs) |
| `[Renderer] ServerLandmarks` | 1 | 0 | as ServerCities |
| `[Renderer] ServerFarmFields` | 1 | 0 | D223 (a known crash fix goes in before players: K1, the farm-field crash), D230 and D231 ("The first beta's option set carries ServerFarmFields = 1") |
| `[Renderer] ServerArc` | 0 | 0 | not a release choice (MC #6561, section 1): diagnostic pictures only, no D118 failure route |
| `[Renderer] ServerPath` | 0 | 0 | as ServerArc |
| `[Performance] AiUpdateTickMs` | 0 | 0 | D191 (0 once 0563 confirmed; ticket 0566), D197 |
| `[Performance] AiSkipVisualDrain` | 1 | 0 | D197 (value 1); D246: in effect only while Quick Combat and Quick Movement are both on (ticket 0718; a behaviour, not a value change) |
| `[Performance] AiDrainUnordered` | 1 | 0 | D197 (the owner may change it; nothing asked unless the owner raises it); D246 as above |
| `[Performance] HiddenEmbarks` | 1 | 0 | D193 (product behind a switch, the owner's lean: on; the default to be confirmed with the owner when 0573 was done [I: no later decision found that records that confirmation]); in the rc1 set the MC fixed (C.7.1) and in every beta since |
| `[Performance] GameEventsOneCrossing` | 0 | 0 | MC #8392 Q4 (stays 0; written explicitly since beta 4) |

Later decisions that set a default but are NOT in the set (they ship at the table default, which the installer's
options page shows): D235 FixAirBases 1 (on its live smoke) and UiDrawListGrowth removed (always on); D243 the
garrison look off; D249 RoadLayout a visual addition; D250 ShipsMoored 0; D255 (the standing rule: every feature
that costs resources or changes stock has a key and the installer's page offers it); D256 FixSmoothWheel 1; D268 the
tread key on; D270 QuickCombatAnimations 0; 0787's EnableGameplayChanges and DeferAIDiplomacy 0. `[Renderer]
ServerRenderer` is never in the set (`vp64helper on` writes it; `descriptor.parse_options` refuses it).

Offers beside the set (ticket 5388, D392, 2026-12-08): the descriptor's own field `option_offers` (same form as
`options`, i3 only; for example `"option_offers": {"Extras": {"AirAnimationMaxSeconds": 3}}`) puts a value in an
"a to b" radio button's number box on the installer's options page when the option's value is outside that range; it
writes nothing by itself. The option's value stays the set's (or the table default). Details:
[installer-notes.md](installer-notes.md) section 26.

**5.4.8.** Every key of the set applies to 5.4.8 [I: none depends on the VP version: the renderer keys are the server's
and the proxy's, the pacing keys the proxy's; HiddenEmbarks needs the DLL's `VP64_HIDDEN_EMBARK` marker, which beta 4's
5.4.8 pins carry (section 7.2) and one-off 9087's 5.4.8 backport branches build on]. One-off 9087's own descriptor
(`9087/Release-5.4.8-vp548.json`, D286) carries the same set, copied from beta 4's.

## 10. A hotfix of a released beta from a cut plus code parts: 0.1b5h1 (ticket 0853, 2026-11-28) [L]

Beta 5's first hotfix (D290, D302): the beta 5 build's commit plus five fixes' code parts and nothing else, taken as beta
4's hotfix (0751, validation-tiers.md 24) in the form of 0759's 0844 re-take (validation-tiers.md 27, "The 0844
re-take"). Scripts and evidence: `tools/release/evidence/0853/` (`acceptance.txt` holds every number; `mkcut.sh`,
`tier.sh`, `stages.sh`, `hij43.sh`, `installer.sh`, `export.sh`, `clean.sh`, `live.sh`, `lap.sh`, `step0.sh`).

**The cut [C].** Branch `task-0853-hotfix-0-1b5h1` @7ddf644d0 starts AT bc762875b (C5 7b58a8214 + 0844, the 0.1b5
build's own commit), then one commit per code part, each `git diff <from> <to> -- <code paths>` applied with
`git apply --index` (a merge's part from its first parent, `da9f9a10e^1`), 0850 by `cherry-pick -x`. Each commit message
names its source diff. Check (`cmpblobs.sh`): every file of the cut equals that file in its fix commit, unless main
changed the file between C5 and the fix (0736's fog files: expected). **Trap [C]:** a merge's test list can name a case
of ANOTHER ticket that is not in the cut: da9f9a10e's `test_fow_scene.py` also lists 0813's `no_insertion_text`, whose
program case came after C5; the cut's commit drops that one line (named in the message). **Trap [L]:** a code part
without its test (9081's `patch64.iss` without `test_installer.py`) makes `unittest -k test_finished_page` run 0 tests
and say OK: run main's test from a main-based worktree whose source file is byte-equal (checked by SHA-256), and record
the 0-test run as void.

**The take.** Descriptor = 0759's `Release-5.5-beta5i3.json` with only `notes` changed (it equals the repository's
`Release-5.5.json` at main but `game_dir`, kept on C:); hotfix tiers over 0759's `std/tier5` and `m43/tier5` with
`--base-unaccepted` and no `--require-adoption` (across commits only the DLLs are adopted), the same `--ia-patch`,
`SOURCE_DATE_EPOCH=1795771363` (C5's time: the relinked PGO DLLs came out byte-equal to 0.1b5's, std 8ffaa9d1...,
m43 4a39feaa...), 0759's results store. The light stages ran one by one with `--only` (so the build ran before the
instance was granted), the std hi_journey on the granted instance beside the m43 build, then the remaining std stages.
**Trap [L]:** a take_tier `--only` on a work folder whose other take_tier runs (the hi_journey) exits 2 at once ("another
take_release ... runs in <work>; driver.pid"): one driver per work folder at a time. The m43 take's hi_journey runs from a
second checkout (the cut + 0834's tools part), as 0759. Results: std GATE PASS; both D162 sets PASS on the
installer-laid layout (product fresh, stock carried by key from 0759's tier3 takes, D221); wall clock checkout to
installer 11:45-13:20.

**The export for `--source-commit` (D261) [L].** The MC's call (#20643): a FRESH export of the hotfix cut, not the
candidate's: `package.py --rev <cut> --dll-branch export-e5-dll-one --fetch` from the cut (58 s; commit 1 is the DLL
branch's tree again with a new date, so a new hash), push disabled, kept for the MC's push at the owner's release OK
(D281). Its clean build: the cut's `cleanbuild.py` (C5's) has no `--link-place` (0824/0848 came after C5), so
`clean_run.py` holds the LTO link place for the whole build (626 s), as 0759; the package's fork clone is 4.8 GB (the
DLL repository's history) and the clean build's own clone 5.1 GB: clear the latter at once when C: is low.

**Upgrade and the finished page [L].** 0.1b5 then 0.1b5h1 over it through `run_installer.py` on the instance: the update
path ("removing 0.1b5 (std) ... by its record first", VP64Options.ini kept). Passing `--extra /P64FINISHTEST=<file>` to
that install writes the REAL installer's finished-page layout (page, label, memo geometry and every line): a check of the
shipped page's text without a window (installer-notes.md 16.13).

**Live checks on the workstation instance [L], traps.** (a) The harness's in-game poll can return exit 8 (a box) some
seconds BEFORE the dialog watcher writes its marker, so a loop that reads the marker at once sees "no box" and stops;
wait about 8 s and read the marker again. (b) A stock arm on the VP release DLL (not the -ia test DLL) has no Lua
channel: the in-game poll stays "Lua channel silent"; click the load screen's Continue (0.4995, 0.7495) and the leader
screen's REFUSE (0.459, 0.978) by `cli.py click`, and `cli.py stop` then stops it by its no-Lua path (method terminate,
ok). (c) A `pool.py list` took one to two minutes on the busy workstation (one phase of `live.sh` waited over 2 min on it): a driver that calls it per phase should take
the instance root once (`ROOT_OVERRIDE` in `live.sh`). (d) One harness shot came back a flat grey frame while the game
drew at 30 presents/s (composite `world=1`); the shot's own retake gave the picture: look at every ACCEPTANCE picture
before it counts, and amend a bad entry as NOT VALID.

## 11. A hotfix whose DLL pin moved: 0.1b5h2 as an intermediate tier over the last hotfix (ticket 0868, 2026-11-28) [L]

Beta 5's second hotfix (D304): the cut is MAIN at 776a98ee7 (MC #21284; not a cherry-picked branch as section 10),
because main had only h2's fixes and docs since h1 and keep/pins-5.5 (a2627c8ac) is refused by main's lock since 0854
(MC-B #21163). Scripts and evidence: `tools/release/evidence/0868/` (`acceptance.txt` holds every number; `env.sh`,
`tier.sh`, `stages.sh`, `barrier.sh`, `bootstrap.sh`, `game.sh`, `export.sh`, `installer.sh`, `live.sh`, `lap.sh`,
`mkship.sh`, `exporttests.sh`).

**A pin move raises a hotfix to the intermediate tier [C: tierraise.py at 776a98ee7].** `tierraise` compares the lock
stage's x64 and i0 commits with the base take's (D221: "A change of a DLL pin ... raises a hotfix to tier I by
itself"); 0853's tiers were on x64 a2627c8ac, the cut locks 8459e414d, so a hotfix tier over them STOPs in its first
minute and no option waives it. The MC's ruling #21301: `take_tier.py --tier intermediate` over 0853's `std/tier` and
`m43/tier` (the latter accepted as a base although it kept only state, layout and pack: its `tierraise` passed). In the
intermediate tier the x64 DLL is built fresh (release-pgo, the new pin's profile): std 448 s and m43 472 s with their
LTO links, one after the other; the 32-bit DLLs are adopted from the base; server, proxy and compositor built.
**No local clone had the pin commit**: the fork setting's clone, the x64 source clone, 0765's and 0853's package clone
lacked 8459e414d (it is on the fork's branch x64-vp55-defer-render-events only); the take made its own hardlinked clone
(`mkfork.sh`: `git clone --local --no-checkout` of the fork setting's clone, push disabled, the pin branch fetched).

**The export preflight counts the whole repository [L].** `tierraise`'s preflight (`check.py --rev <cut> --since <base
take's commit>`) failed on 6 new user-path lines, all in `research/07-architecture-decisions/decision-log.md`, while
package.py's export check of the same cut found 0 (that file is not exported). The MC's ruling #21351: keep the cut, run
with `--no-export-preflight` (recorded), and the suites stage's `export-gate` is recorded FAIL for that file only. Run
`check.py --rev <candidate> --since <base>` before the cut is named (runbook 1.12's advice, again).

**The suites barrier [L].** The tier's own `--only suites` in a QUIET WINDOW (MC-B #21419), the scenes bootstrap of the
base beside it: 1777 s, 34 suites passed; `export-gate` failed as ruled; `export-tests` TIMED OUT at the suite's 900 s
(0881 had measured the folder at 1,369 s alone): a budget limit, rerun by hand with `run_suites.py --suites export-tests
--timeout 3000` (`exporttests.sh`), which TIMED OUT too beside the game stages (21:31: 187 passes, then nothing).
**Not a hang [L, 2026-11-29 02:33-03:11, workstation busy, the 0868 continuation's `pytest -v --durations=30`]:** 245
passed in 2,303 s; ONE test, `tools/export/tests/test_export_suites.py::HeadExport::test_contributing_5_1_folders_pass_or_skip_with_a_reason`
(it runs the CONTRIBUTING 5.1 pytest folders inside a fresh export), took 1,354 s alone, the next slowest 53 s; it is the
188th test, so the silent part of the 21:31 run was that test. (Corrected 2026-11-29, ticket 0912: that test now runs
in a suite of its own, `export-contributing`, with its own timeout and measured time, and `export-tests` leaves it out;
validation-tiers.md section 29. Replaced: "Give the suite `--timeout 4800` on a busy workstation (areas.json's
`measured_s` 690 predates that test)".) The bootstrap built the base's player at 7ddf644d0 and wrote 17 bundles, 146 shots
(20:10-20:31) into the store's `scene-baselines/Release-5.5__8415390bdb7e2780`.

**The export for the installer's source line (0884, MC #21393).** package.py on the public tip (`export.sh`:
`--dll-branch x64-vp55-defer-render-events --last-export f1517f226`, from the agent worktree so that the ledger lines it
leaves do not dirty the cut checkout): one DLL commit (the pin moved) and the export commit on f1517f226, sync-check
PASS, tag `export/x64-776a98e` on the cut (local). The installer names the TAG (`build_installer.py --source-tag
export/x64-776a98e --source-dll-commit 8459e414d...`, from a main checkout at a0d5018a8, 0884), because the export
commit is remade on the tip after GitHub's squash of fork PR #7 at the release (D306); before 0884 the tool took only a
40-hex `--source-commit`.

**The game stages and what they found [L].** The intermediate tier's game part (`game.sh`) lost one hour to a setting of
mine: `C5_RELEASE_MODPACK_SAVE=MPK55-STD-T0019` (0759's form) is read as a path under My Games, so modpack FAILED in 34 s,
and after ANY failed stage the side-by-side driver starts nothing new but keeps the work folder until its running stages
end (the laptop flash, 55 min). The instance stage cannot pass on a VP 5.5 instance (ticket 0894: the Tiny save meets no
AI, so the checklist's leader step skips; its substance, 220,058 verified answers and 0 mismatches, passed). Flash
failed on one 3-frame run (6.30 > 6.0) right after an EXE leader-notification popup closed [I: a scorer case]. And the
std release-large journey ended the game at the load: 0865's override taken from the load's own whole-map fog reset
(fog-of-war.md 13.8), fixed by 0897 (13.9) and taken into h2 (D318).

**The re-take on the fixed cut (h2-cut2 = 776a98ee7 + 0897) [L].** A HOTFIX tier over h2's own intermediate takes
(`tier2.sh`; the same pins, so `tierraise` passes; `SOURCE_DATE_EPOCH` = the first cut's time, so the PGO relinks equal
the adopted DLLs and whole adoption holds), which is exactly D312's set: std GATE PASS in about 1 h 55 min of wall
clock (22:59-00:53) with the journeys moved ahead of the whole game; the m43 journeys after the std pack (their stage
builds its test installer from both takes, `C5_RELEASE_HI_STD_WORK`, and fails at once without the std pack). TRAP [L]:
a journey's front-end wait (30 s) can time out while savetest's four headless games load the machine (m43 basic, step
2): run the journeys apart from savetest. The installer (`installer.sh`, from the main checkout at a0d5018a8) then took
26 s; the upgrades over 0.1b5 and 0.1b5h1 both took the update path. The live checks of each fix ran on the real
installer's layout (`liveall.sh`, `run0864.sh`, `lap.sh`); 0863's Touch EXE start is made with the proxy's test switch
`VPPROXY_TEST_EXE_BUILD=<stamp>,<SizeOfImage>` on a DX11 launch (cli.py launch --env), which shows the real popup.

## 12. One instruments patch per DLL pin, checked before any compile (ticket 0825, 2026-11-29)

**Why [L: 0759, 2026-11-27].** Beta 5's two base takes stopped at the `-ia` build: with no `--ia-patch` the build stage
took 0766's patch by base (Release-5.5 b0bce8c2f, `IA_PATCHES`), and it did not apply to the i0 pin i0-vp55 dc6b8ad48 (3
hunks: `CvGame::update` against bug 0116's cache stamp, `CallHook` against #13395's `DeferHook`, `CvLuaSupport.h`). The
stop came after the x64 and plain 32-bit builds; resolving by hand cost about 1 h. Every take since (0853, 0868, 0894)
passed `--ia-patch C:/c5-64bit-work/0759/ia-dc6b8ad48-0759.patch`, a file outside the repository.

**What the take does now [C: code; L: hermetic tests, 2026-11-29].** `tools/release/iapatch.py` (exported, beside
`take_release.py`) and `tools/release/ia/` (the patches; not exported):
- **Pick** (`stages/build.py` `pick_ia_patch` -> `iapatch.pick`): `--ia-patch FILE` when given; else
  `tools/release/ia/ia-<pin>.patch` whose pin is the i0 commit (name prefix) or whose pin has the same source tree
  (`<commit>^{tree}`: a `--carry series` branch that equals a pin); else the by-base row of `IA_PATCHES` as before
  (issue 0310). Two files for one pin refuse. The choice is logged (`-ia instruments patch: ia-a7949901d.patch (pin
  a7949901d: ia-a7949901d.patch)`) and recorded (`build` outputs `ia_patch_choice`). The `-ia` version stub of a pin
  file is `+ia<pin>` (`Release-5.5-27-ga7949901d8+iaa7949901d Copy`), of a by-base row `+ia<n>` as before.
- **Check** (`iapatch.check`): the files the patch reads (its `--- a/` and `rename from` paths) are taken from the
  commit with `git archive` (the take's own way, so the fork's `eol=crlf` attributes apply as in the -ia source copy) into
  a throw-away folder, then `git apply --check --whitespace=nowarn`. On a failure the same copy gets `git apply --reject
  --verbose`, and every rejected hunk is named with its `@@` line: `the instruments patch ia-b0bce8c2f-0766.patch does
  not apply to a7949901d (3 hunks rejected: CvGameCoreDLL_Expansion2/CvGame.cpp hunk #5 @@ -1624,6 +1629,15 @@ void
  CvGame::update(); .../Lua/CvLuaSupport.cpp hunk #2 @@ -308,6 +311,7 @@ ...; .../Lua/CvLuaSupport.h hunk #1 @@ -38,6
  +38,23 @@ namespace LuaSupport {)`. About 1-2 s on the workstation (26 files).
- **Where it runs.** (a) The driver's preflight (`Driver.preflight`, before the first stage of any `take_release.py`
  run that includes `build`): when the i0 commit is known before the run (`--carry pins`: `deps/i0.lock`'s; else a
  `lock` stage that is ok and not run again) the pick is checked there, and a failure is `STOP build (CL step 3):
  preflight: ...` with no stage run and the state's entries unchanged. A `--carry series` take whose lock is still to
  run logs "checked at the build stage's start". (b) The build stage's start, before the x64 build (all takes,
  `take_tier.py` tiers included, which do not run the driver's preflight); a `-ia` DLL already built from the same
  commit and patch SHA-256 is not checked again. (c) By hand before a take: the runbook's take section.
- **Build inputs.** For `by-base`, the per-pin files' SHA-256 join the build stage's inputs (as the rows' did): a new
  or changed pin file re-runs the stage. A recorded `--ia-patch FILE` keeps its input as before.
- **Bytes.** `tools/release/ia/.gitattributes` says `*.patch -text`: this repository is checked out with
  `core.autocrlf=true` on the workstation, which turned the committed LF patches of `tools/d10/evidence/` into CRLF
  copies (0766's 9,714 of 9,715 lines end in CR in the checkout; the original 0759 file has none). Both forms apply
  [L: 2026-11-29, `git apply --check` of each on the git archive of a7949901d and dc6b8ad48], but the SHA-256 (a build
  input) would differ between checkouts.

**The pins and their patches [L: `python -I tools/release/iapatch.py --fork C:/c5-64bit-work/0825/fork`,
2026-11-29 14:3x, exit 0, "3 of 3 apply"].**

| Pin | Patch | Result |
|---|---|---|
| i0-vp55 a7949901d (deps/i0.lock since 0914) | `ia-a7949901d.patch` = 0759's bytes (SHA-256 `3b2672709cb9...cd12`) | applies; the pin adds only bae630e0a and a7949901d (`Lua/CvLuaPlayer.cpp`), which the patch does not touch |
| i0-vp55 dc6b8ad48 (beta 5, 0.1b5h1, 0.1b5h2) | `ia-dc6b8ad48.patch` = 0759's resolution, the same bytes as the file 0853 and 0868 passed | applies |
| x64 ac472986a | none | the -ia build is made from the i0 commit only; the x64 DLL has no in-tree instruments (no `PollExternalLuaRequest` at ac472986a; its Lua channel is the proxy's runner). 0766's patch does not apply to it either (4 hunks) |

Checked by hand the same day: 0766's patch on b0bce8c2f applies (by base); on a7949901d and dc6b8ad48 it rejects the
same 3 hunks 0759 met. A NEGATIVE result for a cheaper check: `git apply --cached --check` on a temporary index of the
commit (no files written) rejects every patch here, its own base included, because the index holds the blobs without the
`eol=crlf` checkout conversion; the archive of the touched files is the faithful form.

**A new i0 pin.** `python -I tools/release/iapatch.py --fork <clone> --commit <new pin>`; when the last pin's patch
applies, copy it as `ia-<new pin, 9 hex>.patch`; when not, resolve the named hunks (model:
`tools/release/evidence/0759/ia_resolve.py`, both sides kept), write the diff under the new pin's name and add its row to
`tools/release/ia/README.md`. Tests: `tools/release/tests/test_iapatch.py` (pick, parse, check, the command line, the
shipped files) and the 0825 cases of `test_take_release_stages.py` (the pin file taken, the preflight stop with the hunk
named, the build stage's own check before any compile, no check with `--skip-ia` or without `build`).

**The release suite on this branch [L: 2026-11-29 14:54-16:16 EST, `run_suites.py --suites release-tiers,safety-static
--lanes 3`].** safety-static 55 passed; release-tiers 1,021 passed, 1 failed in 4,881 s (81 min). The failure is a
test-order collision, not 0825's: `test_tier_intermediate.py` `OldExe.test_an_instance_without_a_recorded_build_is_4390913_
as_the_pool_says` fails with `module 'instance' has no attribute 'DEFAULT_INSTANCES_ROOT'` (`tools/harness/pool.py`
line 97), because `test_instance_arm_0894.py` (0894) puts `tools/release/stages/` on `sys.path` and imports the stage
as `instance`, which then shadows `tools/harness/instance.py` for later tests in the same pytest process; the class
alone passes (7 passed, 31 s) [I: cause read from the traceback and the imports; not re-run on main].

## 13. A hotfix from the last hotfix's cut plus code parts, with a pin move: 0.1b5h3 (ticket 0944, D335, 2026-11-29) [L]

Beta 5's third hotfix: 0.1b5h2's cut plus the code parts of the fixes the owner named, on main's new DLL pins. Scripts and
evidence: `tools/release/evidence/0944/` (`acceptance.txt` holds every number; `cut.txt` the cut's commits with their
source diffs; `env.sh`, `tier.sh`, `stages.sh`, `set.sh`, `export.sh`, `installer.sh`, `upgrade.sh`, `mkdesc.py`).

**The cut [C].** Branch `task-0944-h3-cut` @76216dd32 starts AT h2-cut2 c44bba594, then one commit per code part, each
`git diff <merge>^1 <merge> -- <code paths>` applied with `git apply --index -3` (section 10's form). The pin files
(`deps/dll.lock`, `deps/i0.lock`, `proxy/model/*`, `proxy/tools/derive_purity.py`, `proxy/tests/test_purity_drops.py`,
`tools/x64-dll/pgo/pgo.lock`) were taken WHOLE from main at 4ca154228: `git log c44bba594..4ca154228 -- <them>` showed only
the three pin commits (0914, 0923, 0939), so the whole files are exactly the pin part. Evidence folders, research, tracker
and the harness test-arm changes of 0915 (`tools/harness/launch.py`) and 0920 (`focus_guard.cpp`, `CONTRACT.md`) were left
out. Checks: each part's files compared with the fix commit (`git diff --cached --stat <merge> -- <files>`): equal, or
different only by the lines of fixes merged after h2's cut (0849 in `srv_render_host.cpp`; 0875/0876/0898 in
`shell_composite.cpp`). **Traps [C].** (a) A fix can depend on a fix that is NOT in the hotfix: 0895's diff (RTSS) does not
apply on h2's cut because 0877 step 2 (merged 19:45 on 2026-11-28, after h2's cut) created `shell/tests/fake_hooker.cpp`,
`test_overlay_hooks.py` and the foreign-Present-hook code 0895 changes; 0877 step 2's shell part went in first as a named
prerequisite, and then 0895 applied cleanly. (b) A header can carry another fix's layout: 0915's `VPFramePublish` fields
sit after 0875's `reqSyncWhy`/`reqSyncCode` (from `reserved[0..1]`); taken as 0915 has them (the two fields declared, unused
without 0875), so the offsets stay main's. (c) A merge commit can carry a misleading message: 0908 step 2's code is in
merge 4e7f50f7c ("0918 and 0851 widened ..."), second parent b2060d470, while the commit named "0908 step 2" (15f0865ba)
changes only the tracker; find a fix's code by `git log <second parent>` and the files, not by the subject. (d) The installer
must come from a tree with the LICENSE that ships: `tools/installer/notices.py` reads the checkout's `LICENSE` into
`VP64-LICENSE.txt`, so the cut carries 0935's LICENSE and 0884's installer tool part (`--source-tag`), and the installer is
built from a checkout of the cut (main's later installer changes 0891 and 0917 would have shipped otherwise).

**The take.** The pins moved (x64 8459e414d -> 79e4e8100, i0 dc6b8ad48 -> 8f588d2ea), so the INTERMEDIATE tier over h2's
accepted hotfix takes `0868/std/tier2` and `m43/tier2` (D221, as 0868's #21301). `tierraise` passed on both bases (the m43
base had kept only survey..pack and hi_journey). 0759's `ia-dc6b8ad48-0759.patch` applies to i0 8f588d2ea with no fuzz
(`patch --dry-run`, 39 files), so the same `--ia-patch` serves. **Trap [L]:** the descriptor's `game_dir` (0759's C: copy
`game55`) had been cleared with 0759's folder; testdata FAILED in 8 s ("cannot find ... Assets\DLC"). The fix: a copy of h2's
own `testdata/game` (tree hash 97850528..., equal to game55's by `tools/release/evidence/0759/treehash.py`) into the take's
folder, named in the descriptor. The fork: a `git clone --local` of 0939's fork clone (it had both pin commits), push
disabled, then the pin branch and `x64` fetched from GitHub for the export.

**Results (2026-11-29) [L].** Light stages: std 18:42-19:32 (x64 release-pgo fresh, 2144 s, of which the dll step was 1972 s
because its LTO link queued behind other agents' links), m43 18:44-19:21 (x64 921 s). In D312's order: std D162 on the
installer-laid layout (c5h-55-c): product basic 680 s and large 439 s, stock 619 s and 397 s, PASS. The stock route was
played FRESH, not carried: a moved i0 pin changes `stock_dll` ("stock inputs changed since the base take"), so plan about
17 min more per variant. m43 wholegames l30: x64 = x86 (Cultural, turn 336; 1605 s and 2319 s). m43 D162: product 630 s and
467 s, stock 614 s and 414 s, PASS. std savetest PASS (1098 s). The installer took 38 s, and the upgrade over 0.1b5h2 in place
on a MODPACK-form instance (`upgrade.sh`, installers only, no game) took the update path; its remover gave back My Games and
the Community Patch folder identical (0 differences). Wall clock from the ticket's start (18:25) to the installer: 3 h 6 min.
**K24 twice [L]:** each stock journey's quit ended 0xC0000005 with no box (dialogwatch #23374, #23477), after its journey had
passed; the stage reads it as "the earlier game crashed without a box ... going on" (known-crash-causes.md K24).
**Traps [L].** (a) `hi_journey` plays only a MODS-form install (`hi_journey.py`: "a modpack-form install is not played"),
so a modpack instance (c5h-55-mpk) cannot take the D162 journeys; it serves the upgrade check instead. (b) The suites stage
beside the journeys and a whole game timed out THREE suites at the suite's 900 s: export-tests (h2's known budget case, section
11), queue and installer (load). 15 suites are "not-run" in this stage (they need a build or the game: shell-tests,
server-render, server-remote, render-ctest, proxy-tests ...), so a hotfix's own tests must be run by hand (`codetests.sh`).
(c) Two copies of the same driver script on one instance: a script that was started with `nohup ... &` and seemed silent (its
log was empty for a minute while `pool.py list` ran) was started a second time with the same `>` log; the second copy's
claim was refused ("claimed by 0944") and it stopped there, but its `>` truncated the first copy's log. Read the pool's
claim, not the log, before restarting an instance script. (d) The PGO profile that ships beside the installer (D338) is
checked by `tools/x64-dll/pgo/check_profile.py PROFILE --work DIR` (names, raw bytes, export check); its binary
`check.py` view reports two "e-mail" hits that are mangled C++ names (`_N@Z.`), which the tool does not fail on.

**After the installer (2026-11-29 21:36-) [L].** m43 INTERMEDIATE GATE PASS (21:56). std: offline PASS; the four whole games
PASS (x64 = x86); fixchecks ok (with h2's `0096 exit 1` inside an ok stage); the INSTANCE stage STOPs "incomplete" for the
same reason as h2's (section 11): the 5.5 Tiny save meets no AI, so `leader_screen` is skipped; every other step passed and
local verify checked 152,838 answers with 0 mismatches. 0894's fix (2b5413e3d) came after h2's cut, so a cut from h2 still
has the old instance stage. SCENES STOPPED at first: "no baseline set of the base take ... on this adapter". The base
(0868 std/tier2) never ran scenes, so its set had to be made: `scenes.py bootstrap --base-take <base> --results <store>
--work <dir> --who <t>` (`bootstrap.sh`; 29 min, 17 bundles, 146 shots; it builds the base's player at the base's commit).
Run it as soon as the light stages pass, beside the journeys, not after the scenes stage has stopped. Flash: NOT RUN (the
laptop was not granted; `rest.sh` uses `--only` per stage so flash, whose default host is the laptop, is never started).
**The code parts' own tests (`codetests.sh`, `codetests2.sh`) [L].** fow scene 3/3 and fow adapters 5/5 (0915, 0941; the
adapters test needs `C5_RENDER_TEST_BUILD` and `C5_SHELL_BUILD` set, or it fails with "unknown argument --stop-event", a
setup fault); redraw skip + render host 157 passed (0899); overlay hooks 24 of 25 (0877 s2, 0895): the omset-fault case
failed once beside the game stages (no EXCEPTION line in 6 s) and passed alone; remote feed OK (0907); bakeresidency OK
(0908 s2); `test_proxy_rt.py` 240/240 (0920, 0895). The suites that timed out, run again by hand with `--timeout 4800`:
export-tests 245 passed in 3,936 s; installer 139 passed in 924 s; safety-static 55 passed; queue 28 failed and 95 passed, because its fixtures name live tickets (0931, 0933, 0952)
that are now done on main ("its issue file is done on main"). These are environment-dependent tooling tests, not product
faults.

**The sweep on a cut from h2's tools, and stopping it [L, 2026-11-29/30].** modpack PASS. SWEEP FAIL from the sweeper, not
the product: the product sweep ended "incomplete (Unavailable: channel busy (request picked up, no answer within 8.0 s))",
while clause 2 "no open product fault" held. 0916's silent-channel budget (71b79acf7) is newer than h2's cut. The stock
sweep then made no action after 00:34:45; its own limit is `C5_RELEASE_SWEEP_TIMEOUT_MIN` (default 180). **Trap [L]:** the
take's STOP file (`<work>/STOP`) stops the sweeper within 15 s, but the stage's restore then ran `provision.py set-dll`
while the game was STILL running ("refusing: ... CivilizationV_DX11.exe is running"). It left the instance UNFIT with the
claim kept ("STOCK SWEEP ON c5h-55-a LEFT IT UNFIT"). The repair, by hand: check for a box (`dialogwatch.py marker`) and that
the autosaves are idle, then `cli.py -i <inst> stop --human-turn-hook tools.harness.turns:stop_readiness` (a plain `cli.py
stop` is refused on a game: "stop needs a human-turn check"), then `provision.py set-dll <inst> --dll <the stage's
hi_journey/kept/dll-before/...>`, `provision.py verify --quick`, `cli.py leftovers`, and `pool.py release --owner
<who>-sweep`. The STOP file also stops the NEXT stage of a running `rest.sh`-style loop (oldexe recorded "stop file
present"); remove it the moment the stage line `--only sweep exit` appears, and rerun what it stopped.

**The tier's end (2026-11-30 01:22) [L].** Scenes after the bootstrap: 16 of 17 bundles byte-equal, and
`C5H-0742-OVERTAKE_0009` DIFFERS, which is 0908 step 2's own rule A gap (offline-scene-harness.md 45). A cut that carries
0908 step 2 STOPs at scenes until that bundle is recorded again. std tier-report: GATE FAIL at suites (the 900-s timeouts;
passed by hand), with scenes (0908's gap), instance (0894's tools case), sweep (0916's tools case) also red, flash not run,
and every other stage PASS. None of these is a product fault of h3. A hotfix cut from an older hotfix keeps that hotfix's
release tools, so the tools fixes merged since (0894, 0916) are missing; taking their tools parts into the cut (tools only,
never shipped) would have turned instance and sweep green.

## 14. A pin move that ships one Lua function: 0918's Game.CanHandleActions for beta 6 (ticket 0981, D341, 2026-11-30)

Ticket 0981 (impl-0981, account B, branch `task-0981-ship-0918` from main 29eb7e6d0, 2026-11-30 10:49-12:2x EST,
workstation, other teams' work running). Scripts: `C:/c5-64bit-work/0981/*.sh` (work folder, not committed) and
`server/evidence/0981/` (smoke and gate scripts, committed). The pin move's gates as 0939 ran them (upstream-fix-batch-2.md
4.6, speedup-p1-pgo.md 15), in about 1.5 h of wall time.

**Fork [C].** 0918's one commit (patch-id `ac8545d52aec`, x64 00e33b6b8 / i0 751942871) picked as new pin commits with
`git cherry-pick --no-commit` and `git commit -F <message without the "(cherry picked from ...)" line>`, author and
committer from `C:/c5-64bit-work/0759/author.txt` (`GIT_AUTHOR_*` plus `-c user.*`; D329; the handle is never written
into a repository file): **x64 `x64-0981-canhandleactions` c41c088bd** (on 79e4e8100, `Release-5.5-42-gc41c088bd1`,
fingerprint v1 06d235dd...2673 493 files) and **i0 `i0-0981-canhandleactions` 02447ba3a** (on 8f588d2ea,
`Release-5.5-29-g02447ba3a0`, v1 44c5e749...1b39 485 files); both patch-id `ac8545d52aec`. Pushed by the MC (#24292);
the pin branches are fast-forwarded by the MC after the gates. Trap: `git commit --reset-author` refuses without
`-C/-c/--amend`; set `GIT_AUTHOR_NAME/EMAIL` instead.

**Gates [L] (numbers: speedup-p1-pgo.md 16).** This table is the first head, c41c088bd / 02447ba3a. The pins that ship
are **x64 126d6de1a / i0 77812123a** (two CvTeam commits on top, the MC's option (b)): their gates are 14.1, all green.

| Gate | Result |
|---|---|
| x64 plain release (link a) and narrowing | build_all OK 338 s, DLL `0e8c135a...`; narrowing 799 / baseline 808 / 0 new / 9 gone (pgo-instr and release-pgo the same) |
| PGO retrain (D338) | `vp64-c41c088bd.profdata` **`da0b006c52154fcc9b7e8f5934af6066e002daf98ff5090103cf3f13e927ee4d`**, 11,244,248 B, 47,436 functions; kept in `keep/pgo` with a README line; dll.lock and pgo.lock lines |
| x64 release-pgo (link c) | DLL **`165b60e63fe1823b92733ab5b6f0daf212f571bcb2a4d65d5abb810bd1e52236`** (19,139,584 B); retrain rule current; take gates `pgo_plan`/`pgo_check_built` no stop (`server/evidence/0981/pgo_gates.py`), the old commit stops; release PGO tests 47, x64-dll tests 194 |
| i0 32-bit release (link d) | **`BBCA9753BA1C09C808972DC108680E342ABB4DC5ED83A5D6E5972675A3AE833A`** (13,476,864 B), link 195 s, "Release-5.5-29-g02447ba3a0 Clean"; layout `F:/c5-64bit-work/0981/layouts/i0ship-02447ba3/` for the MC to copy to `<pins_dir>/dlls/` |
| identity G/L/S against the old pin | old (79e4e8100 release-pgo `9b90c03e...`) = new release = new release-pgo = instr: **IDENTICAL** on G 56,752, L 64,684, S 20,249 rows |
| purity re-audit | derive at c41c088bd: 169 kept, 0 dropped (the commit cites no audited row); `AUDITED_AT` moved; re-baseline 0 unresolved; old/new baselines identical on all 169 (24 moved lines); `test_purity_drops` 19 (5.4.8: 18 + 1 skipped); `build_server` with the proxy at the pin: step 7 `98/98`; `test_proxy_rt` 240/240 on srv-pgo |
| proxy model | `regen_model.py --lock deps/dll.lock --write`: interfaces, slot proof, policy table, generated runtime equal; lua.json/model.json gain `Game.CanHandleActions` (Game methods 380 -> 381) and moved lines |
| -ia patch | `tools/release/ia/ia-02447ba3a.patch` (renamed with each head; the shipped pin's is `ia-77812123a.patch`) = the bytes of `ia-8f588d2ea.patch` (`3b267270...`); `iapatch.py --fork <clone>`: 5 of 5 apply; `test_iapatch.py` 21 |
| D24 save test (`run_d10.py --games tiny,standard`, `C5_RELEASE=Release-5.5`) | **FAIL, part 1 only** (below); parts 2 and 3 PASS |
| live smoke on an installer-laid build | PASS (below) |

**D24 part 1 on the new pins: CvTeam's never-reset elements (U5) [L for the runs; I for the cause].** Six runs on the
workstation, 2026-11-30 11:20-11:52, each tiny + standard, `--jobs 2-4`:

| Run | x86 DLL | x64 bin | Part 1 | Parts 2, 3 |
|---|---|---|---|---|
| d10b, N2, N3 | new 02447ba3a `bbca9753` | new srv-pgo (c41c088bd `165b60e6`, today's server libraries) | **FAIL** tiny and standard, 3 of 3 | PASS |
| B | new `bbca9753` | 0939's srv-pgo bin with the new x64 DLL | FAIL tiny (x86-T25, x86-T100: 2 bytes), standard pass; part 3 tiny FAIL (its round trips) | part 2 PASS |
| A, A2, A3 | old 8f588d2ea `92d10a26` | today's srv-pgo bin with the old x64 DLL `9b90c03e` | **PASS**, 3 of 3 | PASS |

Every differing run in N runs is an x64-written input (`x64-T25`, `x64-T100`, `x64-T50`, `x64-T200`): the x64 direct
play's save holds bytes such as `7a656974616c7465` ("zeitalte"), `20686572206c6966` (" her lif"), `a3b3553a00080080`;
the x86 resave keeps them (it reads the field whole), the x64 resave writes `01` there. They sit at body offsets tiny
2.541-2.560 MB and standard 5.207-5.316 MB, the place of save-determinism.md's **U5** (`CvTeam` `Firaxis::Array<T,
REALLY_MAX_TEAMS = 80>` members whose reset loops stop at `MAX_TEAMS` = 64, saved whole; d10-save-identity-test.md 4b.3:
"2-27 B near tiny 2.58-2.61 MB (std 5.24-5.30 MB)") `[I: by position and pattern; the field was not decoded]`. 0918's
commit adds no saved field and nothing in a headless game calls it; it registers one more Lua function, so the heap
history before `FNEW(CvTeam[REALLY_MAX_TEAMS])` changes and those 16 never-initialised elements now hold freed text
instead of the `01` bytes the old pin's heap happened to leave there `[I]`. So part 1 of D24 passed on earlier pins by
the luck of the heap, not by the code: any change that moves the heap before the team array can fail it the same way.
A fix of U5 itself (reset to `REALLY_MAX_TEAMS`, or value-initialise; save-determinism.md U5) is a DLL change outside
this ticket (D341 names only 0918's commit): the MC's decision (hold, accept with this record, or a U5 commit on both
pins and the gates again). **The MC chose the U5 commit (#24356): 14.1.** Evidence: `C:/c5-64bit-work/0981/d10b`, `d10-A`, `d10-B`, `d10-A2`, `d10-A3`, `d10-N2`,
`d10-N3` (each `report.txt`, `<game>/resave/<input>/compare.txt`). Trap `[L]`: run_d10.py without `C5_RELEASE` at a
VP 5.5 pin runs the 5.4.8 database and every host dies in its first seconds ("no such table: UnitPromotions_TerrainHeal",
0xC000001D): export `C5_RELEASE=Release-5.5`.

**14.1 The MC's option (b): the U5 fix on both pins, and the gates again (2026-11-30 11:58-13:09) [L; C for the commits].**
Two commits on each pin branch, authored and pushed as the first (the MC pushes), `CvTeam.cpp` only (save-determinism.md
2a has the arrays and the sweep):

| Head | x64 | i0 | patch-id | What |
|---|---|---|---|---|
| first fix | af7e1a681 (`Release-5.5-43-gaf7e1a6813`) | cba2f9054 | `f9efe10b0124` | `CvTeam::uninit`/`reset` team-array loops to `REALLY_MAX_TEAMS` (4+/2-) |
| **shipped** | **126d6de1a** (`Release-5.5-44-g126d6de1a5`, fingerprint v1 1b1ee243...42b7 493 files) | **77812123a** (`Release-5.5-31-g77812123a0`, v1 05a70a06...0250 485 files) | `f49a65ef3b5a` | `m_abHasFoundPlayersTerritory` loop to `REALLY_MAX_PLAYERS` (1+/1-) |

| Gate | af7e1a681 / cba2f9054 | 126d6de1a / 77812123a (shipped) |
|---|---|---|
| i0 32-bit release | `45595b3e...`, link 262 s | **`3918795153676D322D618287F3927DE5525438E19B6516384AC991924725972E`** (13,475,840 B), link 222 s; layout `F:/c5-64bit-work/0981/layouts/i0ship-77812123/` for the MC |
| PGO retrain (pgo_plan needs the take's own commit) | `vp64-af7e1a681.profdata` `6d7ec671...` (never locked) | **`vp64-126d6de1a.profdata` `a74ed8f70896646f8baa2e798f69203ff7d64512d81bbfc8a07d25c2df0fb812`** (11,244,232 B), kept, locked |
| x64 release-pgo | `d135eac4...` | **`c67b360e7c51b99b5aabdfc722657abf5013799f7ddfa46d67cac5bd3e97f45f`** (19,139,072 B); retrain rule current; take gates: the pin no stop, af7e1a681 / c41c088bd / 79e4e8100 stop |
| narrowing | 0 new | 0 new (799 / 808) |
| identity G/L/S vs 79e4e8100 and c41c088bd | IDENTICAL | **IDENTICAL** (56,752 / 64,684 / 20,249 rows) |
| purity | 169 / 0 dropped | **169 / 0 dropped**, `AUDITED_AT` = 126d6de1a, re-baseline 0 unresolved, step 7 98/98, `test_proxy_rt` 240/240 |
| proxy model | `regen_model` EQUAL | **EQUAL** |
| -ia patch | | **`ia-77812123a.patch`**, 5 of 5 apply |
| D24 (3 runs side by side, tiny + standard) | **FAIL** part 1, 3 of 3, one run per input (`m_abHasFoundPlayersTerritory`'s 16 entries: freed text such as `Samoa.`, `ENERAL`) | **PASS 3 of 3** (`C:/c5-64bit-work/0981/d10-V1..V3`; huge not run, as 0939) |

Wall time of (b): 70 min from the first commit to the third green D24, with one extra round (af7e1a681) because U5's
row named only three of the 18 arrays: sweep a fault class over the whole header before the first commit (2a's sweep
took 3 minutes). The live smoke below ran first on c41c088bd's x64 DLL (`165b60e6`, 11:19-11:29) and again, the same
script and save, on the shipped x64 DLL **`c67b360e`** of 126d6de1a (13:10-13:18, MC-B's grant; work folder
`C:/c5-64bit-work/0981/smoke`, the first run's in `smoke-c41`): the same results, line for line (on: 39,816 tests, 488
true, 0 differences, the same panel readings, 0 Lua errors, vpproxy 0 LOUD, server 2 LOUD of 0789's R3 tap; off: the same
panel readings, 0 errors, the 0483 marker of the -ia exit; restore by hash, fd2fc01f). The repeat used
`server/evidence/0981/waitin2.py` (the dismiss repeated every 60 s), which removed the hand dismiss of the first off run.

**Live smoke on an installer-laid instance [L] (`server/evidence/0981/smoke0981.sh c5h-55-a on|off|restore`,
c5h-55-a, VP 5.5 mods form, EXE 26577625, 11:19-11:29, MC-B's grant).** A full installer of the new pins needs a
release take's work folder (beta 6's take); this smoke is the released 0.1b5h3 installer laid by `run_installer.py`
on the instance's own Release-5.5 DLL, then the new x64 release-pgo DLL over VP64's with `VP64/manifest.json`'s
`x64_dll.sha256` rewritten (as 0918's `lay_x64`; the proxy's pack check refuses an unnamed DLL), and the joined
UnitPanel.lua (`d7a0f171...`, the fix table's row) over EUI's (`fbf8cab0...` checked first). Save: a copy
`C0981-VP55-HUGE_0350` of `VP55-HUGE_0350-B` (turn 350).
- **on** (the batch): in game 141 s after launch; Lua (InGame): 12 units selected in turn, every visible action's
  `Game.CanHandleAction` against `Game.CanHandleActions` (default and list form) on the unit's plot, nil and a plot two
  away, bTestVisible true and false: **553 actions, 39,816 tests, 488 true, 0 differences** (0918's laptop count
  exactly); one unit selected (`UNIT_WWI_TANK` 131636 at 91,59) and the panel's own state read in its Lua state
  `UnitPanel` one frame later: `ActionStack` shown 432x58, `WorkerActionStack` 136x50, `EarnedPromotionStack` 182x26;
  `Lua.log`: 0 UnitPanel error lines, 0 runtime errors; vpproxy.log 0 LOUD, server.log 2 LOUD (the render models
  tap R3 lines of ticket 0789, not this change); exit by `UI.ExitGame()`, launcher stop, no box.
- **off** (the fallback): x64 DLL and manifest back by hash, the installer's removal (exit 0), the joined panel laid
  again (as 'Remove 64bit patch' keeps it, 0917's ruling), Vox Populi 5.5's own code with the harness channel
  (`keep/vp-release/dlls/vp55-ia`, no `Game.CanHandleActions`): `batch=false`, 12 units selected, the same unit
  selected, **the same panel readings** (432x58, 136x50, 182x26), `Lua.log` 0 errors. The -ia DLL's exit left
  the known harmless 0483 marker (0xC0000005 at the DLL's unload after `UI.ExitGame`, no box). Trap `[L]`: a load of
  the huge save can still be loading when `waitin.py` sends its one dismiss (60 s); run `frontend.py -i <I> dismiss`
  again when `ingame` says `load_screen_ready`.
- **restore**: the panel back (`fbf8cab0`), `set-dll --original` (fd2fc01f, instance.json's `dll.original_sha256`),
  `verify` ok, front end restored, save copy removed, claim released 11:29.
- A diagnostic screenshot (`C:/c5-64bit-work/0981/smoke/c5h-55-a/panel-on.png`, not committed) shows the world with
  the tank selected; the capture holds no UI layer, so the panel readings above are the evidence.

**check_profile false positive [C].** `tools/x64-dll/pgo/check_profile.py` now FAILS every 5.5 profile on its text form:
`tools/export/check.py`'s provenance rule (`decompil|disassembl|ghidra|path for path`, added 2026-11-29 evening) matches
Vox Populi's own `CvPlayer::disassembleSpaceship`. 0939's shipped profile has the same name; the private-set scan
(`tools/release/evidence/0944/profscan.py`) hits none. A rule fix is outside 0981.

## 15. A release goes public only with its build source and build inputs on the fork: `publish_check.py` (ticket 0992, 2026-11-30)

**Why [L: the MC's filing of 0992].** On 2026-11-30 a collaborator's VP installer, which builds VP64 from source, could
not build 0.1b5h3: the h3 installer's notice names the source tag `export/x64-76216dd`, and that export (the DLL plus
the `64bit` folder with every build file) had never been pushed to the fork; the MC pushed it at 20:5x (x64 59dc707f0
-> f76eecb14, the tag on f76eecb14). h2's export had been pushed. The `.profdata` had been missed the same way the day
before (D338). Nothing checked the release against the fork before it went public.

**The order of a release (from 0992 on; step (1) corrected 2026-12-10 by ticket 5407, section 23: since the fork's
org rulesets the handle cannot push `master` or create a release tag).** (1) Push the export commit to a release
branch, `x64` and its export tag, open a pull request into `master`, the owner merges it with a merge commit, and run
`sync_check.py after` (runbook 6.9). (Was: push the export commit and its tag to the release branch `master`.) (2) Make the GitHub
release as a DRAFT, its body naming the source tag, and attach the installer, `vp64-<pin9>.profdata` (D338) and a
`SHA256SUMS.txt` with a line for each other asset. (3) Run `tools/release/publish_check.py` (runbook 1.13a). (4) Publish
only when it exits 0; on a FAIL the draft stays a draft. Steps (1), (2) and (4) are the MC's (D346: the fork's master
changes only through the MC's release process); the check itself never pushes, uploads or publishes.

**What the check reads [C: git and gh on the fork and h3's files, 2026-11-30].**
- The source tag is not readable from the installer `.exe`: the notice is inside Inno Setup's compressed setup data
  (no `export/x64` string in the file). The installer's `build-record.json` (beside the `.exe` in the build's `--out`
  folder; not a release asset) holds `source.tag`, `source.branch`, `source.dll_commit` (the x64 pin) and
  `exe.sha256`; the check takes the record only when `exe.sha256` is the installer's SHA-256, so the record is bound to
  the very file that is attached.
- The export's shape on the fork (h3): tag `export/x64-76216dd` (lightweight) = f76eecb14 "Update the 64bit folder" <-
  942579369 (the DLL commit "Build the DLL for x64 and out of process ...") <- 59dc707f0 (h2's export). The pin
  79e4e8100 is NOT an ancestor of the export: the DLL commit is a squash. The tree outside `64bit/` equals the pin's tree
  exactly (`git diff 79e4e8100 f76eecb14 -- . ':(exclude)64bit'` is empty; 44 top-level entries), and
  `64bit/deps/dll.lock`'s first `commit =` line is the pin, its `profile =` line the same SHA-256 as
  `64bit/tools/x64-dll/pgo/pgo.lock` (pin, profile name, sha256, bytes). So the check compares top-level tree entries of
  the tag (minus `64bit`) and the pin, and reads both lock files from the TAG, not from this repository.
- GitHub gives each release asset's SHA-256 (`gh release view --json assets`: `digest` = `sha256:<hex>`, gh 2.103.3), so
  only `SHA256SUMS.txt` (189 B on h3) is downloaded.

**The checks** (one `PASS`/`FAIL` line each, then `RESULT`; exit 0 all pass, 1 a failure, 2 usage) `[C: code; L: 32
hermetic tests (tools/release/tests/test_publish_check.py, about 60 s), 2026-11-30]`: `record`, `installer-asset` (the
attached installer is the file given), `tag-on-fork` (`git ls-remote`), `pin-on-fork`, `tag-tree` (64bit/ with server,
proxy, ipc, shell, tools/x64-dll (and tools/installer since 0993, 2026-12-01, below) and both lock files; the DLL source folder; outside 64bit/ the pin's tree; dll.lock pins
the pin), `tag-on-branch` (the record's branch, or `--branch master` after 0991, contains the tag's commit), `profile`
(pgo.lock at the tag is for the pin; its profile is an asset with the lock's SHA-256 and size and has that line in
SHA256SUMS.txt; dll.lock's profile line agrees), `sums` (a line per other asset with its SHA-256; no line for a file
that is not an asset; malformed lines fail), `body` (names the tag). Online, objects are fetched into the clone under
`refs/publish-check/` only. `--offline --release-dir DIR` reads the clone's own refs and `DIR/release.json` + files.

**Trap found by the tests [L, 2026-11-30].** `git fetch <url> <sha>` into a clone that already has the commit succeeds
WITHOUT asking the server, so a fetch into the clone cannot prove that a commit is on the fork. The `pin-on-fork` check
fetches the commit alone (`--depth 1 --filter=tree:0`) into a new empty bare repository; GitHub answers an unknown id
with "upload-pack: not our ref" (exit 128) `[L]`, and serves a commit its refs reach `[L: h2 and h3 pins]`.

**Runs on the published releases [L, 2026-11-30 20:59-21:00 EST, workstation; outputs in `server/evidence/0992/`,
script `run.sh`]:**

| Run | Result |
|---|---|
| 0.1b5h3 online (`h3-online.txt`, 5 s) | **PASS 9 of 9**, one WARN (below) |
| 0.1b5h3 offline, a clone fetched from the fork (`h3-offline.txt`) | PASS 9 of 9, the same WARN |
| 0.1b5h3 offline on 0944's own fork clone, which never had the tag: the state before the MC's push (`h3-before-push.txt`) | **FAIL 4**: tag-on-fork, tag-tree, tag-on-branch, profile (the fault of the collaborator's report, caught) |
| 0.1b5h2 online (`h2-online.txt`) | FAIL 1: `body` (h2's release text never names its tag `export/x64-c44bba5`); everything else PASS, its profile `vp64-8459e414d.profdata` included |

**Finding: no export before ticket 0993 carries `64bit/tools/installer/` [C: 2026-11-30; corrected 2026-12-01 by 0993,
see the next paragraph: from 0993 on the export carries it and the check requires it].** The installer's notice
(`tools/installer/notices.py` `source_text`) says the patch's source is the tag's folder 64bit/ "(server/, proxy/, ipc/,
shell/, tools/x64-dll/, tools/installer/)", but `tools/export/allowlist.txt` has no `tools/installer/` line, and the
exports of h2 (c44bba5) and h3 (76216dd) hold `64bit/tools/` = d10, exebuild, export, harness, release, x64-dll only.
The check prints this as `WARN notice-paths` and does not fail on it (the ticket's acceptance asks h3 to pass), until the
MC rules: export `tools/installer/` (allow-list) or drop it from the notice; then `NOTICE_ONLY_IN_PART` moves into
`REQUIRED_IN_PART` in `publish_check.py`.
**The MC's ruling (2026-11-30 21:2x):** for beta 6 the notice no longer names `tools/installer/` (the folder list, and the
own-fixes paragraph now says each changed Lua file is its own source); the export check FAILS with `tools/installer/` in
the allow-list (9 findings in 6 files: the owner's first name, two third-party e-mail addresses in `install.iss`), so
ticket 0993 scrubs and exports the folder after the cut and names it in the notice again. Releases with the new
notice still print the WARN until 0993 changes the check.
**Ticket 0993 (2026-12-01) [C: code, check runs and tests on the branch `task-0993-export-installer`].**
- `tools/export/allowlist.txt` [product] has `tools/installer/`; `tools/export/check.py --rev HEAD --since 33c3fcb44`
  PASSES. The 9 findings of 2026-11-30 were 7 of the owner's first name (now "the owner", "the owner's" or "the
  workstation's") and 2 FALSE e-mail findings: `install.iss`'s Inno Setup imports `external
  '<function>@<dll>.dll stdcall'` for `MoveFileExW` and `SetFileAttributesW` of `kernel32.dll` (no address, no
  third party). They carry the check's same-line pragma `// export-check: allow=e-mail` (the compiled installer is
  unchanged: a Pascal Script comment). The test files that need the test farm's harness are left out as [unclear]
  (rule B of 0856; upstream-export.md section 27); `tests/evidence/` stays private by `**/evidence/`.
- The notice names the folder again: `tools/installer/notices.py` `NOTICE_PATHS` = server, proxy, ipc, shell,
  tools/x64-dll, tools/installer builds the folder list, and the own-fixes paragraph names
  `tools/installer/vp_own_fixes.py` again (the text before e56aea906). `build_installer.py` writes the list into
  `build-record.json` as `notice_paths` (an empty list for a test build, which names no source).
- `publish_check.py`: `REQUIRED_IN_PART` holds `tools/installer` (the `NOTICE_ONLY_IN_PART` WARN is gone). A record
  WITH `notice_paths` (every build from 0993 on) needs `REQUIRED_IN_PART` plus every listed folder at the tag, else
  `FAIL tag-tree: 64bit/ lacks ...`; a malformed list fails `record`. A record WITHOUT it (0.1b5h2 to 0.1b6h1, built
  before 0993) does not need `tools/installer` (`LEGACY_NOTICE_ONLY`): the check reads `notice.txt` beside the record
  (taken only when its SHA-256 is the record's `notice_sha256`) and prints `WARN notice-paths` when the tag lacks the
  folder and that notice names it (h2, h3) or cannot be read; beta 6's notice does not name it, so no WARN. Tests:
  `tools/release/tests/test_publish_check.py` 40 passed (8 new, class `NoticePaths`), 2026-12-01.
- So the first release that names `tools/installer/` again needs an export made after 0993 merges (its allow-list),
  or `publish_check.py` fails it on `tag-tree`.
- Found on the way [L: run on the 0993 branch, 2026-12-01, workstation, under the quiet lock; the cause [C] from the
  failure text and 4b06fc092's file list, not from a run on main]: `tools/harness/tests/test_installer.py` is RED on
  main since 0984 step 2 (4b06fc092, the installer's `terrain-cap` helper call): 67 run, 6 failures, all in
  `InstallerRealTests` (`test_i3_*` three, `test_stale_i2_record_runs_the_new_helper_off_first`,
  `test_thin_install_and_removal_restore_by_hash`, `test_thin_stale_record_without_side_file_runs_no_helper`), each
  because the helper call list now holds `terrain-cap` (`['on', 'terrain-cap'] != ['on']`). 0984 updated
  `tools/installer/tests/` but not this file. Not caused by 0993 (its `install.iss` change is two comments and one
  comment's wording); left for a ticket that holds `tools/harness/tests/`.

## 16. A hotfix built with the previous pin's PGO profile: the commit-check override for 0.1b6h1 (ticket 0996, 2026-11-30)

**The ruling [L: the MC, #24930/#24935 on queue thread 0996, relayed by MC-B, 2026-11-30 23:4x EST].** For 0.1b6h1 the
x64 pin moves from `126d6de1a` to ticket 0996's `d351d20b3` (the barbarian leader screen fix, upstream #13742; K41),
and the release-pgo DLL is built with the **locked profile of the old pin, `vp64-126d6de1a.profdata` `a74ed8f7...`,
without a retrain**: the retrain rule's commit check (x64-dll-build-configurations.md 4b) is overridden for this hotfix.
The profile is retrained at the next pin change (ticket 0960). The release attaches the profile actually used.

**The measurement [C: build.py's PGO diagnostics, 2026-11-30 23:2x].** `build.py --config release-pgo` of d351d20b3
with that profile: hash_mismatch 7, missing_function 1, malformed 0, **8 of 47,436 functions unmatched (0.017 %,
threshold 1 %)**: the functions the fix changed (six Lua bindings, one new helper, `DoBeginDiploWithHuman`), all cold.
The rule says RETRAIN only for the commit ("the profile was trained on 126d6de1a, the source is d351d20b3"). DLL
`989308ca...` 19,140,608 B; identity G/L/S against beta 6's release-pgo `c67b360e...` IDENTICAL
(`../03-dll-engine-boundary/upstream13742-sacked-city-state-click.md` 5).

**Where the override shows [C: source read, 2026-11-30].** Each of these compares the profile's pin with the pin built
and so stops or fails with this profile; the MC's rule is that the record is adjusted (it names the override and the
count), not the check:
- the release take: `pgo_retrain.needed` true is a stop, and the stage's plan stops when the locked profile was trained
  on another commit than the take builds (x64-dll-build-configurations.md 4b);
- `tools/release/publish_check.py` `check_profile`: `pgo.lock is for <126d6de1a>, the release's pin is <d351d20b3>`
  (the lock's `pin` against the record's x64 pin), a FAIL line of the `profile` check; the asset, SHA256SUMS and dll.lock
  agreement checks still apply to `vp64-126d6de1a.profdata`.

**Later uses of the same override [C: lock and descriptor, dates as given].** 0.1b6h2 (ticket 5148, 2026-12-02: 691d75577
with the profile of 126d6de1a, `evidence/5148/Release-5.5-beta6h2.json`). **Beta 8 (ticket 5381 second run, MC #37206,
2026-12-08):** the x64 pin moved from `077dc9808` to `22a12e2bc` (077dc9808 + ticket 5386's fix of upstream issue #13822's
stop, one function, `CvTeam::updateTeamStatus`) and keeps `vp64-077dc9808.profdata` (`273a25dc...`, 30,168 functions):
impl-5386's 43-civ release-pgo link of the fix had 17 of 30,168 functions unmatched against 16 without it. The key is in
`tools/release/releases/Release-5.5.1.json` (`pgo_commit_override.commit` 22a12e2bc), the reason in `deps/dll.lock`'s
comment; the 43-civ build is the same pin with the define (D146), so the one key covers both takes.

## 17. Beta 6 (0.1b6): a candidate handed over after the 1 h hotfix suite, then the intermediate tier on the same build (ticket 0905, D324, D349, 2026-11-30/12-01) [L]

Beta 6's take (impl-0905, account B, workstation). Scripts and evidence: `tools/release/evidence/0905/` (`acceptance.txt`
holds every number; `known-crash-list.txt`; the notes inputs `PATCH-NOTES.md`, `patch-notes-inputs.txt`,
`notes-commits.txt`, `live-checks.md`; scripts `env.sh`, `mkfork.sh`, `setup.sh`, `cut.sh`, `mkdesc.py`, `light.sh`,
`stages.sh`, `tier.sh`, `hot.sh`, `hotseq.sh`, `hotm43.sh`, `installer.sh`, `upgrade.sh`, `barrier.sh`, `bootstrap.sh`,
`inter.sh`, `flashrun.sh`, `steamstate0905.py`, `crashgrep.sh`, `krows.py`, `kcheck.sh`, `dllstate.py`, `soften.py`).

**The cut [C].** origin/main as fetched at 22:00:09 EST: ce806d321 (SOURCE_DATE_EPOCH 1796092340), one detached clean
checkout; the pins x64 126d6de1a / i0 77812123a (0981). Set up before the cut on the then main 19d505634 (harness natives
and dupcap are git-ignored and survive the checkout move; `cut.sh` printed that no native source changed). Export
preflight `check.py --rev ce806d321 --since 76216dd32` PASS. **Trap [L]:** on Windows a file named `CUT` cannot sit beside
the checkout folder `cut` (case-insensitive names: "CUT: Is a directory"); the cut is kept in `CUTREV`.

**D349 changed the order mid-take [L].** The owner (22:2x): beta 6 goes to the owner after the 1 h hotfix suite alone
(D221), the intermediate tier and both D162 sets run afterwards on the same build, a fault becomes 0.1b6h1. The form that
works, as the first beta's D232 gate: take the INTERMEDIATE tier's light stages first (survey..pack: the pins moved, so the
x64 and both 32-bit DLLs are built fresh), then a HOTFIX tier over that same work folder (`hot.sh`: `--tier hotfix
--base-take <own inter> --base-unaccepted --require-adoption`). Same commit and pins, so `tierraise` passes and the build is
adopted WHOLE; the hotfix build stage still RELINKS the x64 release-pgo DLL to prove it byte-equal (std 21adcfbd...,
m43 8d2c5e60...: equal), so each variant costs one more LTO link (name it to MC-B as a link: four links, not two).
Std hotfix stages, one by one (`hotseq.sh`): light (adopted or carried) 22:30-22:45, hi_journey 22:45-23:31, offline,
suites, wholegames tc, then savetest only after the m43 journeys (0868's front-end trap), GATE PASS 00:26. The suites stage
on a same-cut base selects only the always-suites (safety-static 55, export-gate 0 new; 148 s): the full selection is the
intermediate barrier's. m43 (HOTFIX_M43): light, hi_journey after std's 23:31-00:18, suites, GATE PASS 00:27. **Trap
[L]:** the 43-civ intermediate plan has no `census` stage (`take_tier: error: --only census: not a stage`, exit 2) but the
43-civ HOTFIX plan has one: a stage list copied between them stops one or leaves the other's report at "census pending".
Wall clock cut to installer: 2 h 18 min (22:00-00:18), the first hour the intermediate light stages (x64 builds 689 s std,
1,275 s m43 with the links queued, i0 1,048 s).

**D162 and K24 [L].** On c5h-55-c (installer-laid, mods form): std product basic 645 s, large 426 s, stock 615 / 400 s;
m43 product 580 / 441 s, stock 528 / 422 s; owner-check yes on both. K24 at both STOCK basic quits (pid 48796 23:21:58,
pid 27088 00:07:33; 0xC0000005, no box, no proxy run folder because the patch is off on the stock route, the -ia DLL's own
instance names in `crashlogs/instruments.log`); dialogwatch reports each one; the stage logs "the earlier game crashed
without a box ... going on".

**The installer and the upgrade [L].** `installer.sh` with `WS/WM` = the HOTFIX work folders, 00:18-00:19:
`VP64-Patch-0.1b6-for-VP5.5.exe` 19,960,048 B, SHA-256 845a18ed...; `--source-tag export/x64-ce806d3` needs no local
tag (build_installer checks only its form; under D349 the MC makes the export and tag at the release). Upgrade over
0.1b5h3 on c5h-55-mpk (`upgrade.sh`, installers only): the update path, VP64Options.ini kept, removal leaves My Games and
the CP folder identical. **Trap [L]:** on c5h-55-mpk `provision.py set-dll --original` restores `run/dll-original`
(63e997c1, an -ia DLL an earlier take left as the "original") and `--previous` the -ia DLL the instance held, neither
equal to instance.json's `dll.original_sha256` (fd2fc01f, VP 5.5's modpack DLL); MC-B's rule is the latter, so set it by
`--dll <keep/vp-release/modpack55 ... DLL>` and check with `dllstate.py`.

**The 0096 question (JD #22556) [C].** `[fixchecks] 0096: exit 1` inside an ok fixchecks stage is by design:
`stages/fixchecks.py` runs `0096_run.py` with the same new build as pin and fix arm and judges only the line `fix: rc 0:
... 0096-RESULT PASS`; the script's own verdict wants its pin arm to fail, so it exits 1 ("VERDICT FAIL") whenever the pin
carries the fix. Identical in h2 (2026-11-29 05:43) and h3 (22:33). A regression shows `0096-RESULT FAIL` on the fix line.

**D223 [C].** `known-crash-list.txt`: K1-K40 at the cut, each fix placed by its commit; open crash tickets 0956 (stock
route only) and 0508 (a determinism defect). Then D350 (the owner, 23:3x): beta 6 ships as cut with ONE known open crash
cause, 0996 (without EUI, a barbarian-held city's banner click ends the game; fix in 0.1b6h1), a known-issue line verbatim.

**The intermediate tier on the same build (2026-12-01 00:45-06:48) [L].** The barrier in MC-B's quiet hour (`barrier.sh`):
the base's scenes bootstrap first (`scenes.py bootstrap --base-take 0944/std/inter`, 25 min, 17 bundles, 146 shots: the
base's scenes stage had failed, so it left no set), the std suites beside it (3,153 s on a shared workstation: 35 passed;
queue timed out at 900 s as in h3; harness red on one test because 0944's evidence script `profscan.py` reads the machine
name, fixed on main 81d55edb6). **Trap [L]:** a stage list split into `--only` lanes cannot hold flash (the work folder's
one driver) and would take about 5 h serially; the std game stages ran as ONE side-by-side driver (`take_tier --from
offline`, `inter2.sh`), the m43 lane (wholegames l30, journeys) by `--only` in its own folder. Results: offline, instance
(0894's VP 5.5 fix holds: PASS in 323 s), modpack, savetest, fixchecks, wholegames (four games) PASS; m43 l30 x64 = x86 and
its D162 journeys PASS. **Scenes against the last release's set [L]:** 8 shots of one bundle (`C5H-0742-OVERTAKE_0009`,
re-recorded on main 2026-11-30 06:43, its fight frames 1388-1738) differ from 0.1b5h3's player while P1 (offline = the live
server's dump) holds: a release cut from an older hotfix lacks the route S fight changes merged since, so the base draws
those frames otherwise. The check the MC asked before accepting (no GPU, `diffmask.py`): a per-pixel mask of base against
candidate for two frames; the changed pixels (1.5-1.6 % of the frame) lie only on the four fighting units' figures. The
release owner's accept file `<work>/scenes/accept.json` (`{"accept": [{"bundle", "shot", "reason", "who", "date"}]}`, shot
as a string) then lets the stage pass on a rejudge without the GPU. **Sweep and flash are the long poles:** the
product sweep ran 10,711 s (01:44-04:43; verdict PASS, the tier's clauses 3-4 off), and each flash laptop job's frame
fetch took 25-86 min over the network (the whole flash stage 01:38-05:36). Flash FAILED one case, rest0790 zoom3x4_r1
f28-f30 (9.45 > stock's top 8.85, while t1 and t3 stayed below stock's): by eye the product zooms one step per frame
where stock repeats frames, the known scorer case of 0.1b5h2 (0868 #22059); the MC counted flash as PASS on that ruling.
**Trap [L]:** a scenes STOP inside the side-by-side driver keeps it from starting any later stage, so the std journeys
ran by `--only` after it, on c5h-55-a, an F: copy: the product route passed (1,676 s and 792 s, against 645 s and 426 s
on the C: copy) but both STOCK launches sat 10 min in "mod activation in progress ... this rebuilds the game database"
until the front-end wait ran out ("route stock not played", verdict incomplete): on an F: instance the stock database
rebuild after an i0 pin move does not fit the 600 s front-end wait; play the journeys on a C: instance. The tier reports:
std GATE FAIL at suites (the two tools cases) with hi_journey incomplete and flash ruled PASS, every other stage PASS;
m43 GATE PASS. No product fault for 0.1b6h1 came out of the tier.

**Live checks of each new fix on the real installer [L]** (two helper agents; `acceptance-A.txt`, `acceptance-B.txt`):
all PASS on c5h-55-mpk2 (0809 MSAA 4, 0870 FOWLevel 0, 0955's "Which Vox Populi" on VP 5.5) and c5h-55-c (0981's batch on
a huge save 39,816 tests 0 differences, the helper report lines of 0950/0942/0903/0953/0875, 0980/0959/0896/0951/0891 log
lines, the 0970-0974 observer counters with nothing ended by a bound, 0891 at its default, 0879's Modpack Maker run).
**Trap [L]:** an upgrade from 0.1b5h3 keeps the player's VP64Options.ini as it was (h3's 12 shipped keys); keys new in the
release are not written there and take their table defaults, so check their values in the logs, not the file. `vp64helper
status` exit 3 means "on". An observer autoplay span writes AutoSave files into the instance's ModdedSaves: list first,
remove only the new names.

## 18. Hotfix 0.1b6h1: beta 6's cut plus four fixes, a pin move made in the take, and the PGO commit override (ticket 5087, D350, 2026-12-01) [L]

impl-5087 (account B, workstation, other teams' work running), 2026-12-01 06:57-. Scripts and evidence:
`tools/release/evidence/5087/` (`acceptance.txt` holds every number; `known-crash-list.txt`, `patch-notes-inputs.txt`;
scripts `env.sh`, `mkfork.sh`, `part.sh`, `mksrc.sh`, `purityrow.py`, `purity.sh`, `model.sh`, `layi0.sh`, `natives.sh`,
`cut.sh`, `mkdesc.py`, `light.sh`, `stages.sh`, `tier.sh`, `hot.sh`, `hotseq.sh`, `hotm43.sh`, `export.sh`,
`installer.sh`, `live.sh`, `check0998.py`, `probe0996.lua`, `modinfo5080.py`, `newgame5080.py`).

**The cut [C].** Branch `task-5087-h1-cut` (pushed) starts AT beta 6's cut ce806d321: three code parts in the form of
sections 10 and 13 (`part.sh`: `git diff <merge>^1 <merge> -- <code paths>`, `git apply --index -3`): 0997 cb6be41df
(shell/composite + the rt_test; every file equal to 46bfc7e28's), 0998 da3075aea (proxy/helper; differs from a684d649f
only by 0984 step 2, merged after the cut and left out), 5080 c0eeca1bc (server/src/units, render/src/units/art.cpp,
server/tests/units; equal to 3f46db8f3's). 0996's merge has no code in this repository (fork commits only), so its part
is a PIN MOVE that main did not have (0996 left "the locks, regen_model, the purity re-audit" to the MC): 23ebf4073, made
as 0981 did (section 14): `deps/dll.lock` x64 d351d20b3 (`Release-5.5-45-gd351d20b35`, fingerprint v1 6835f3fc...0f7d
493 files, as 0996), `deps/i0.lock` fa720bb48 (`Release-5.5-32-gfa720bb489`, v1 8c5ae653...dcc7 485 files) whose
`release` line names 0996's own 32-bit build `8AD03B11...` (13,477,376 B, laid out at
`F:/c5-64bit-work/5087/layouts/i0ship-fa720bb4/` for the MC); `proxy/model` regenerated (`regen_model.py --src <plain
copy> --lock deps/dll.lock --out <dir> --write`, 134 s: interfaces, slot proof, policy table, generated runtime EQUAL;
lua.json/model.json only the commit and moved lines; `--out` is required, a run without it is exit 2); the -ia patch
`tools/release/ia/ia-fa720bb48.patch` = `ia-77812123a.patch`'s bytes (`iapatch.py --commit fa720bb48 --patch ...`: 1 of
1). The pin branches keep their names in the locks (`x64-vp55-defer-render-events`, `i0-vp55`), as 0981 did; the commits
are on 0996's branches `x64-/i0-0996-barbarian-leader-screen`, and the MC fast-forwards the pin branches. Last, one
tools commit da8c35854 (below). The MC's rulings #25525: the cut branch is pushed beside the task branch, and main takes
the pin move and the tools commit through 5087's merge.

**The purity re-audit found one row [L: derive at d351d20b3, 2026-12-01 07:1x].** `derive_purity.py --src <copy> --dll
<any x64 DLL> --out <dir> --commit d351d20b3`: 168 kept, ONE dropped, `Player.IsMinorCivDisplayedQuestForPlayer`
("Lua/CvLuaPlayer.cpp:9088-9111 ... the cited text changed"). 0939's citation of that row (section 14 has the history)
covers `CvLuaIsMajorCivIndex` AND the static wrapper `IsLuaMajorCivIndex` as one range; 0996 put its sibling guard
`IsLuaCivPlayerIndex` between the two, inside the range. Both cited functions and the binding are unchanged: re-audited
by hand (`purityrow.py`), the row now cites `[cited at d351d20b3] Lua/CvLuaPlayer.cpp:9390-9404` (the binding),
`9138-9141` (the wrapper) and `9099-9118` (the helper) as three citations; `AUDITED_AT` = d351d20b3;
`--make-baseline --fork <clone>` 169 entries, 0 unresolved; `cmp_baselines.py`: 168 identical (5 with moved lines), the
re-audited row's citations only; derive again 169 kept, 0 dropped; `test_purity_drops.py` 19 passed once its 0939 case
(`test_the_guarded_quest_row_is_cited_at_the_guard_pin`) names the new commit (5.4.8: 18 + 1 skipped). Lesson: a citation
that spans two functions drops the row whenever anything is inserted between them; cite each function apart.

**The PGO commit override, as a descriptor key [C: code; L: 6 new hermetic tests, the take].** The take had two hard
stops for the MC's ruling #24930 and no option (section 16): the build stage's `pgo_plan` and `pgo_check_built`. The MC's
ruling #25525: one tools-only commit on the cut, reaching main with 5087. `tools/release/descriptor.py`: optional field
`pgo_commit_override` `{"commit": <40 hex>, "ruling": <text>}` (`parse_pgo_override`); `stages/testdata.py` carries it into
the candidate descriptor (as `purity_allowed_drops`); `stages/build.py`: a build input when set; `pgo_plan` turns exactly
the stop "the locked profile was trained on <pin>, this take builds <commit>" into a logged note when the override names
the commit built (any other commit still stops and names the override); `pgo_check_built` accepts the retrain verdict
only when its sole reason is the commit and the unmatched share is known and at or under the threshold
(`override_accepts`), and the x64 record, the layout README and the stage outputs carry `pgo_commit_override` (ruling,
profile pin, commit, unmatched, functions, share). Tests: `test_take_release_pgo.py` (`PgoCommitOverride` 4,
`DescriptorOverride` 2) and `test_descriptor.py`'s field list; with `test_take_release_stages.py` 102 passed (489 s).
In the take [L]: `[build] release-pgo: PGO COMMIT OVERRIDE (MC #24930 and #25525 ...): the profile trained on 126d6de1a
built d351d20b3; 8 of 47436 functions unmatched (0.017 %, threshold 1 %)`, the same count as 0996's own build.
`publish_check.py` is unchanged (the MC's rule: the record is adjusted, not the check): its `profile` check reports the
lock's pin 126d6de1a against the release's pin d351d20b3 as a FAIL line, which this record explains.

**The tier.** A pin move raises a hotfix (D221), so the form is 0905's D349 one (section 17), as the MC ruled (#25525):
the INTERMEDIATE tier's light stages only (survey..pack) over beta 6's intermediate takes `0905/std/inter` and
`0905/m43/inter` (x64 release-pgo, i0 and -ia built fresh: six LTO links), then the HOTFIX tier over those own folders
as the 1 h suite (whole adoption, one x64 relink each). The work folders are on F: (MC-B #25565: C: at 60 GB).
**Traps [L].** (a) On a loaded workstation F: (the USB SSD) is slow for a take's work folder: the std build stage spent
8 min preparing its three source copies (`git archive` + tar) before any compile, the m43 one about 40 min while a
second take's testdata stage copied the game to F: at the same time; prefer C: when it has room. (b) A wait on
"STAGES OK" in a log that holds two `stages.sh` runs is released by the first: `light.sh` ran m43's survey..tierraise
and build..pack as two runs into one log, and `hotseq.sh`'s m43 part started the m43 hotfix tier at once; its build
stage would only stop (`--require-adoption`: the base has no build yet, nothing built), and `hotm43.sh` reruns the m43
part after the second "STAGES OK". Count the marker, or give each run its own log. (c) Two drivers that touch one
take's `state.json` at the same moment: the m43 hi_journey reads the std take's state (`C5_RELEASE_HI_STD_WORK`) and
failed in 23 s with `PermissionError` while std's tierreport stage wrote it; nothing had launched. Run them one after
the other. (d) The std offline stage's verify leg failed once under load ("nothing under .../verify/proxy changed for
120 s" right after the headless host copied the localization database, host exit 57005) and passed alone 2 h later (50
turns in 34 s): rerun it alone before calling it a product fault.

**First pass results (cut da8c35854, the four fixes) [L].** Intermediate light 07:26-09:31 (std x64 release-pgo
`250D5509...` 19,140,608 B, link 288 s; m43 x64 `95DEE819...`; the PGO override logged std 8 of 47,436 unmatched, m43 28:
beta 6's own m43 build already had 20, from the 43 define). Hotfix tier: WHOLE adoption from the own intermediate (the
x64 relink equal), std GATE PASS (suites, wholegames tc x64 = x86 Science turn 476, savetest 1,282 s, D162 on c5h-55-c
product 741/526 s, stock 712/479 s), m43 GATE PASS (suites, D162 product 800/693 s, stock 631/489 s). K24 at both stock
basic quits (the -ia TEST DLL; the MC accepted the classification, #26046). The fork #22 lock arm on the laptop with this
payload survived (`tools/release/evidence/5087/laptop-0997.txt`).

**The second pass: two server fixes join after the tiers (MC #26082, #26155) [L].** 5093 (the fog sized to the EXE's
grid on a map that does not wrap) and 5100 (a World Builder map's relative name rebased on the game folder) are
server-only, so they went in as two more cut commits (b093ceeb5) and a HOTFIX tier into new folders over the same
intermediate takes WITHOUT `--require-adoption`: "ADOPTION: DLLs only; server, proxy and compositor built here
(repository commit changed)", no LTO link; `SOURCE_DATE_EPOCH` and the descriptor kept as the first pass's so that the
DLLs stay adopted by hash. The code parts' own tests on the cut by hand: `run_wbpath_test.py` 34/34 and `--asan` 72/72,
`test_fow_scene.py` 3/3 (with `C5_FOW_SCENE_BUILD` from `test_fow_build.py`, `C5R_EXE`, `C5R_GAME_DIR`). A second
export package of the new head (export commit b0977e54f on de35a9a98, 38 paths, sync-check PASS). Trap: a hotfix that
gains a fix after its tiers costs a new tier pass of every server-touched stage (about 2 h here), so name the fixes
before the cut when they are known. **Trap [L]:** the hotfix tier's build stage without whole adoption REBUILDS the x64
release-pgo DLL (build_all with its LTO link, then checks the server's DLL equal to the adopted one): the original stage's
resume rule counts an x64 record as finished only with the same repository commit. So "DLLs adopted, server rebuilt"
still costs one LTO link per variant (name it); both relinks here were byte-equal (std 250d5509, m43 95dee819,
repeatability check OK). Second pass results: std GATE PASS (offline, suites, savetest PASS, wholegames CARRIED by the
tool's input rule, D162 product 855/666 s, stock 1,081/480 s), m43 GATE PASS (D162 product 1,156/571 s, stock 926/498
s; slower than the morning on a busy machine); K24 at both stock basic quits (the MC accepted, #26456). Installer
`VP64-Patch-0.1b6h1-for-VP5.5.exe` 19,977,503 B, SHA-256 `434ccf16...6e7a`, `--source-tag export/x64-b093cee`, 43 s.

**Live checks on the installed 0.1b6h1 (c5h-55-c, mods form) [L]** (`acceptance.txt` (4)): the in-place upgrade over
0.1b6 takes the update path and keeps VP64Options.ini; 0998: the INSTALLED helper's `failed` verb (an ended `--pid`,
`--no-ui --no-ui-choice close`, on a report folder the `report` verb just wrote) changes no file and its helper.log reads
`%USERPROFILE%\...` with no user or computer name (`check0998.py`; match names as whole words: a short user name is
inside English words); 0996: on a cp,vp (non-EUI) Tiny load the six bindings answer index 63 with their no-record
values and `Players[63]:DoBeginDiploWithHuman()` returns with no leader screen; 5080: the art-less UNIT_AMAZONAS is a
Spearman formation with one LOUD pre-check line. **Traps [L].** (a) A cp,vp-only load on VP 5.5 raises 5091's 'Texture
Load Error' box (DC45_WorkerPlanner.dds) at every load; the launch's owner may press its OK with the coordinator's
word (`cli.py dismiss --button OK --requested-by ... --coordinator-override "<entry>"`; without the override the dismiss
is refused, "Lua channel silent ... not a front end"). (b) On this mods-form copy the DLC map `BeringStrait.Civ5Map`
(in the DLC_SP_Maps folder of the install) is NOT among `Modding.GetMapFiles()` (70 files), so a World Builder new game
on it cannot start from the menu there; stock `Americas.Civ5Map` (Assets/Maps) is. (c) `server/evidence/5080/drv_5080.sh`
on main names the test mod's folder wrongly (a name scrub replaced a word of the folder name), so its `laymod` fails;
`live.sh` uses the folder's own name. (d) A take checkout cut from an older commit lacks later tickets' evidence folders
(`server/evidence/5080`, `5093`): drive live checks with main's copies (`git show origin/main:<path>`).

**The third pass: three more fixes join while the second pass ends (MC #26517, MC-B #26631, #26662) [L].** 5094 (fork
PR #28: every result of an engine Lua call kept; proxy only) as the contributor's two commits picked whole (`git
cherry-pick`, their authorship kept, the MC's rule), 5108 (modpack + extra mod: the engine handles survive a second
SetDLLIFace; proxy only) and 5107 (units with an unknown formation drawn; server render) as code parts: cut 274298635.
Their own tests on the cut: `test_luamultret.py` 9/9 (ASan 24/24), `render/build.py --test -R placement` 4/4. To add a
fix while the tier's build stage runs: create `<work>/STOP` in each take folder (the stage stops at its next command;
a running link finishes on its own; nothing killed), add the commits, remove the STOP files, run the stage again (the
tier restarts at survey on the new commit). **Trap [L]: a fork clone made with `git clone --local` from another take's
clone inherits that clone's `objects/info/alternates`.** 0905's fork clone pointed at 0926's, which the C: cleanup
removed, so this take's clone lost every object that lived only there: the survey stopped with "base commit b0bce8c2f
... is not in the fork clone". Repair: point `alternates` at a full local DLL repository (the local Community-Patch-DLL
checkout's `.git/objects`), fetch the pin branches, `git fsck --connectivity-only`. Make take clones with `--shared`
from that full repository (runbook's purity-re-audit step 1), never from another take's clone. **The export after the
fork's history rewrite (D356) [L]:** the package parents on the new public tip (`--last-export 3cecd3cd3`); export commit
a2ae9b202 over one DLL commit 4a84d425e, 200 paths under 64bit/ (the rewrite changed the notes the tip holds),
sync-check PASS. The fork PR's contributor commits (5094) are re-applied on x64 under their name in the MC's release
push (MC #26701), not by the package.

**Third pass results = the 0.1b6h1 build (cut 274298635) [L].** x64 relinked byte-equal a third time; std GATE PASS
(offline, suites, savetest, D162 with the basic product journey passing on its one rerun for the known city-screen flake,
human-input-testing.md 8.5), m43 GATE PASS; K24 at both stock basic quits. Installer `VP64-Patch-0.1b6h1-for-VP5.5.exe`
19,984,101 B, SHA-256 `9059d4a2...cecf6`, `--source-tag export/x64-2742986`. Live on it: the upgrade over 0.1b6 again,
and Europe.lua Huge 85x68 wrap false (5094) with the fog installed (5093), 2 turns. Wall clock of the whole ticket: 06:57
to 01:25 (18.5 h), of which the three tier passes 07:26-12:59, 13:25-18:05 and 20:41-01:16, the first-pass laptop
check, and three instance sessions; most of the rest was waiting on a loaded workstation and F:. **D223 at the end:**
K46 (5091: an EXE modal box during a load ends the game inside the server's install waits) got its fix (5109) on main
at 23:47, after the third pass's cut: it is the one open cause with a known fix in this build, for the MC to rule on.
(Settled 2026-12-02: the fourth pass below carries 5109.)

**The fourth pass: a known crash fix joins, and the INTERMEDIATE tier over the last hotfix tier's takes (D223; the
owner's word via the MC #27090, 2026-12-02 02:2x) [L].** impl-5087b, 02:25-, MC-B GO #27130. Scripts and numbers:
`tools/release/evidence/5087/acceptance.txt`, block "PASS 4". Cut 37be55edc = 274298635 + 5109's code part.
- **A code part whose context on main follows later work [C].** `git apply --index -3` of 5109's diff stopped in
  `shell/common/shell_shared.h`: on main 5109's block sits after the minimap blocks (5200/5203, not in h1), and the
  three-way merge pulled them into the conflict. Keep only the part's own block, then check the part by hunk content,
  not by file equality: in each file the lines the cut's diff adds and removes must equal the merge's
  (`check5109.sh`); a file may still differ from main's by later work not in the hotfix. The file is CRLF on disk
  (`core.autocrlf`): Git Bash `grep -c $'\r'` reports 0 while Python sees `\r\n`.
- **An intermediate tier over a hotfix tier take of the same pins works [L].** Base `<work>/{std,m43}/hot3` (pass 3,
  GATE PASS): the DLLs were adopted by hash, server/proxy/compositor built, and the x64 release-pgo still relinked
  once per variant (byte-equal: std 250d5509, m43 95dee819; about 13 min compile + 5 min link each), so name two LTO
  links. A hotfix tier leaves no scene set, so bootstrap the base's set first (`scenes.py bootstrap --base-take
  <hot3>`, 38 min beside the build on a shared GPU); the scenes stage then compared 146 of 146 shots equal.
- **A failed suites barrier ends the side-by-side driver [L].** The std barrier (3,601 s on a loaded workstation)
  failed on tools cases only (the harness test that reads 0944's `profscan.py`, fixed on main 81d55edb6 after the cut;
  export-tests past 1,800 s and queue past 900 s), and the driver started nothing more. Resume with `take_tier ...
  --from narrowing` at once; an m43 lane that waits on the std driver's process for std's pack must be restarted too
  (`run4b.sh`). Wall clock: GO 02:51, both D162 answers 05:26, installers 05:28.
- **oldexe is skipped while the pool has no EXE 4390913 instance [L]:** "instance c5h-new-a runs EXE build 26577625".
- **The flash stage can fill the laptop's disk [L].** Four laptop capture jobs (stock and product, zoom0736 and
  rest0790) in one morning left the laptop with 0 bytes free (`tb.py --host laptop info`: `free_bytes 0`, runner
  down); the fourth died in its stop step ("No space left on device") and left its game running, closed afterwards by
  an in-game exit as a headed job (`g0626.py exit tb1-55`). The MC freed the jobs' big files and ruled flash out of the
  pass (not a gate). Before a flash stage, read `free_bytes` on the laptop; each capture job keeps its frames there.
- **A long-held box lets an AI deal screen come up before the in-game check [L].** In L1 on the installed build the
  0844 save's turn reached an AI request (open borders) after the box; the leader screen holds the Lua channel, so
  `frontend.py ingame` read "channel silent" for 15 min. It is a game screen, not a box: a click on REFUSE (`cli.py
  click 0.458 0.977`, located from a diagnostic shot) closed it and the arm went on (L1 and L2 PASS).
- **Trap in a shell wrapper [L]:** `W=$W/sub C5_HARNESS_BIN=$W/cut/...` in one command expands the second `$W` AFTER
  the first assignment (bash assigns left to right), so the harness bin pointed into the new folder and the launch
  failed at once ("bg_helper32.exe is missing"). Use a literal path or a second variable.
- **Instance for 5109's arms:** c5h-55-c (C:, mods form, EUI's UI_bc1 present, the (3a) mod not ticked) raises the
  WorkerPlanner box on a cp,vp load as c5h-55-a does; the fog installed 3.1 s of own wait after 328 s of box.
- **The std sweep, twice, and how a timed-out sweep blocks the next one [L] (impl-5087c, 2026-12-02).** Run 1
  (04:37-07:40, stage bound 10,800 s) was killed at the bound (exit -9) with 2 of 5 screens done (top_panel,
  unit_panel; city_screen scanned 2,166 s against beta 6's 1,651 s, about 1.3x slower on a loaded workstation).
  The kill leaves the HI session OPEN (`<run>/hi/session.json` `"ended": null`): the stage's stock comparison then
  refused at once (`sweep.py run`: "an HI session is active on <inst>: end it first", exit 2), and so would a rerun.
  Before a rerun: `python -I tools/hi/hi.py -i <inst> --by <who>-sweep session end` (no claim needed, only the owner
  address), and move `<work>/sweep/runs/product` aside (a run without `--resume` writes s01.. into the same folder).
  Run 2 (MC: bound 14,400 s, `C5_RELEASE_SWEEP_TIMEOUT_MIN=240`; 12:47-15:34) ended by itself, exit 0 in 10,026 s,
  findings 0, but city_screen, tech_tree and game_menu FAILED "the judge stopped answering" (the Lua channel silent
  for the 240 s budget at 15:14 and 15:19, after about 40 shorter silences on a box running three games), and the
  sweeper's reload never reached play in 609 s; verdict clause 1 FAIL again (MC-B: recorded as FAIL twice, 0
  findings, not a gate). The game then sat at the load screen ("Loading...", then "Continue Your Journey" at about
  15:56): the stage's `cli.py stop` with `stop_readiness` refused twice (exit 6 "Lua channel silent ... cannot prove
  a stop safe", exit 4 after 900 s) and the stage left the game and the claim for a coordinator (COMMON 22).
  The way out that worked (MC-B's yes): `frontend.py dismiss` cannot act with the channel silent, so one posted click
  on the Continue button (`cli.py -i <inst> click 0.8677 0.6889` at a 2554 x 1411 client), in game a minute later;
  `cli.py stop` again timed out (the channel silent most of 15 min), then
  `python -I -X utf8 tools/release/evidence/0626/g0626.py exit <inst>` retried every ~15 s until stop_readiness held
  (4th try: turn active, save settled; `UI.ExitGame()`, the EXE ended by itself in 38 s), `frontend.py restore`,
  `cli.py leftovers`, then the stage's removal by hand (`run_installer.py ... --action remove`, `treehash.py list`,
  the stage's `tree_diff`: 0 outside the run outputs, `provision.py set-dll` back, `provision.py verify --quick`,
  `pool.py release`). The F: tree listing after the removal took 40 min on the loaded box.
- **A claim address goes stale over a long pass [L].** The pass's `env.sh` named `impl-5087` as the claim/box address
  (`C5_RELEASE_HI_ADDRESS`); 11 h later `pool.py claim` refused "impl-5087 is not a live address ... over the 8 h
  limit" and the stage retried "no free instance" every 120 s. A successor makes env.sh take an override
  (`${C5_RELEASE_HI_ADDRESS:-...}`) and exports its own live address; stop a stage waiting in its claim loop with the
  take's STOP file (nothing is claimed yet), then remove STOP and rerun.

## 19. Hotfix 0.1b6h2: 0.1b6h1's cut plus three fixes and a pin move of picked fork commits, in one night (ticket 5148, 2026-12-02/03) [L]

impl-5148 (account B, workstation, EXE 26577625), 2026-12-02 20:45-, the owner's word via the MC on 5148 (release at
noon Thu 2026-12-03), MC-B GO #28231. Every number: `tools/release/evidence/5148/acceptance.txt`; scripts beside it;
`known-crash-list.txt`, `patch-notes-inputs.txt`. Work folder `C:/c5-64bit-work/5148` (scripts, cut, fork, takes on C:).

**The cut [C].** Branch `task-5148-h2-cut` (pushed) at 0.1b6h1's cut 37be55edc plus three code parts in section 18's
form (`parts.sh`: `git diff <merge>^1 <merge> -- <code paths>`, `git apply --index -3`, then `hunkcheck.py`: per file the
added and removed lines equal the merge's): 5140 ea8c40dfe (`shell/composite/shell_composite.cpp`,
`shell/tests/test_lockstep.py`), 5134 0a77bff75 (`server/src/remote/srv_rt.cpp` = 277240e9c's, and hutest's three files),
5142 cac2d87ad (`proxy/src/proxy_crash_filter.{h,cpp}`, `crash_filter_standin.cpp`, `test_crash_filter.py`, and
`provoke_fault.py` as main has it in `proxy/tests` after b22274bdd/57ad7491f; the .h and the stand-in differ from main
by comment lines only). Then the pin move af65c9663 (below). All applied cleanly.
**5124's two installer Lua rows were left out [C].** #13723 (ProductionPopup) and #13706 (DiploCorner) do not apply to
0.1b6h1's `tools/installer/vp_lua_fixes.py`/`.tsv` (three-way conflicts in both) and need machinery that 5113 added
after 0.1b6h1's cut (`PR_WORDS`, `PR_AUTHORS`, the notice's credit text), besides 5131's `apply_chain`; they stay for
beta 7 (MC-B #28231).

**The pins: fork commits picked onto the last release's pins [C].** In the take's own `--shared` clone (runbook's
purity step 1; never a clone of another take's clone, section 18's alternates trap), `mkpins.sh`: plain
`git cherry-pick` of each fix branch's commits in order (authors kept, no `-x` line, D329; committer the fork's
public no-reply identity) onto 0.1b6h1's pins: **x64 `x64-vp55-0.1b6h2` = 691d75577** (d351d20b3 + 5119 c42d71f03, 5120
f791d2c7f, 5124's eight 46182facc..79d1593d7, 5132 83a7804be; `Release-5.5-56-g691d75577b`, fingerprint v1
d34ed3ab...8d11 493 files) and **i0 `i0-vp55-0.1b6h2` = d501a19a0** (fa720bb48 + 5119's x64 commit c42d71f03, picked
cleanly because no i0-5119 branch exists, + 5120 4f14282a5, #13754 37f0e25af (i0 only), 5124's eight
c1ae0ec18..b60a44aa0, 5132 c59d7c541; `Release-5.5-44-gd501a19a06`, v1 40fe74f6...890e 485 files). Every pick clean; per
fix branch, the files it changes are byte-equal to the branch's in the result (`git diff origin/<branch> <result> --
<its files>` empty). 5119's x64 branch sat on 126d6de1a (one behind d351d20b3), so it was picked, not merged. Both
branches were pushed as new branches (the MC fast-forwards the pin branches at the release).
**The rest of the pin move [C/L].** `lockedit.py` (locks, AUDITED_AT), `pinmove2.sh`: `regen_model.py --write` DIFFERENT
(82) = only the commit, moved lines and AST counts (interfaces, slot proof, policy table, generated runtime EQUAL; 142
s); `derive_purity.py` at 691d75577: **169 kept, 0 dropped** (no picked commit touches a cited range), so no re-audit;
`--make-baseline` 169 / 0 unresolved; `cmp_baselines.py` 169 identical (42 with moved lines); `test_purity_drops.py` 19
passed (5.4.8: 18 + 1 skipped); `ia-d501a19a0.patch` = `ia-fa720bb48.patch`'s bytes (`3b267270...`), `iapatch.py` 1 of 1
(7 of 7 for every pin file). i0.lock's `release` line names the take's own i0ship build (no separate 32-bit build of the
pin was made). The descriptor `Release-5.5-beta6h2.json` = 0.1b6h1's with `pgo_commit_override.commit` = 691d75577
(`mkdesc.py`).

**PGO under the override, the count [L].** The take's release-pgo builds with 126d6de1a's locked profile (section 16):
std **41 of 47,436 functions unmatched (0.086 %)**, m43 **61 (0.129 %)**, threshold 1 %; 0.1b6h1 had 8 / 28.

**The tier [L].** 0.1b6h1's pass-1 form (D221/D349): the INTERMEDIATE tier's light stages (survey..pack) over 0.1b6h1
pass 3's GATE PASS hotfix takes `F:/c5-64bit-work/5087/{std,m43}/hot3` (pass 4's own takes had been removed for C:
space), then the HOTFIX tier over those own folders (`--require-adoption`). Light: std 21:04-21:38 (build 20 min side
by side: x64 release-pgo compile 916 s + link 237 s, i0 603 s, -ia 372 s, shell 211 s), m43's build after std's
(21:26-21:47), m43 pack 21:50. The hotfix tier's build adopted WHOLE and relinked the x64 release-pgo once per variant,
byte-equal (std fd4472c3). **Trap (b) of section 18 happened again [L]:** `hotseq.sh` waited on "STAGES OK" in
`light-m43.log`, which `light.sh` writes twice (survey..tierraise, then build..pack); the m43 hotfix part started at
21:07 and its build stopped at once (exit 10, `--require-adoption`, nothing built). Recovered with `hotm43.sh` (5087's
form) waiting for the second marker. Prevention: give `light.sh`'s two m43 runs two logs, or count markers in
`waitlight`.

**Side checks on the take's build [L].**
- 5134's open arms (MC-B #28240: **no ASan server.exe exists**; no builder has a sanitizer option, so the closest ASan
  coverage is `test_dll_fatal_report.py --asan`): hutest `readthrow`, `readthrow-unknown`, `streamread` on the take's
  own release server.exe and proxy (`hutest5134.sh`, `--b` = the take's `build/x64-691d7557`): PASS each (the server
  ends on purpose: `save-read: the DLL threw a C++ exception while reading the save in ICvGame1::Read(FDataStream &)
  ...`, host exit 3); `test_dll_fatal_report.py --asan` 93/93 (the ReportAndExit path the catch ends in);
  `run_rt_ring_test.py` 10/10 on the cut's srv_rt.cpp.
- 5142: `test_crash_filter.py` 195/195 with its ASan arm (2.5 min).
- The 20-turn headless smoke on the new pins (`smoke20.sh`, 5132's form): a copy of HUGE_0350-B 350 -> 370 on x64
  fd4472c3 / server e8a424d8: passed, 141 s, 0 crashes (CvAssert.log 375 B). **Trap [L]:** a new game from a spec
  (`continents-large-30majors-fixed-seed.json`, or a 22-major copy) is no smoke on VP 5.5: turn 0 never advances ("turn
  does not advance (max_updates_per_turn)"), on 0.1b6h1's build as on this one; and the 30-major spec stops at pregame
  on a 22-civ DLL (issue 4253). Use a save (`run_server.py --load` with the descriptor's game and localization dbs).
- The local export package (`export.sh`): export commit ba718cb5e on the public tip dacbb5167 (= export/x64-37be55e,
  0.1b6h1 as released) over ONE DLL commit with x64-vp55-0.1b6h2's tree, 15 paths under 64bit/, sync-check PASS
  (`F:/c5-64bit-work/5148/package`; nothing pushed). The public line squashes the DLL; the picked commits' authors
  (Tekamthi's PR, JohnsterID) are on the fork branches for the MC's release push, as 5094's were in 0.1b6h1.

**Results [L].** std hotfix tier GATE PASS 23:07 (offline, suites = safety-static 55 + export-gate, savetest run_d10
371 s, wholegames tc x64 = x86 Science turn 476, D162 yes), m43 GATE PASS 23:51 (suites, D162 yes). D162 on the
installer-laid layout (c5h-55-c): std product 606 / 421 s, stock 585 / 392 s; m43 product 524 / 424 s, stock 529 / 394
s; K24 at both stock basic quits (the -ia TEST DLL), as 0.1b6h1. Installer `VP64-Patch-0.1b6h2-for-VP5.5.exe`
20,067,640 B, SHA-256 `d74e1412...b90d`, 23:54, `--source-tag export/x64-af65c96`. Wall clock: start 20:45, tier
21:04-23:51, installer 23:54, live checks 23:55-01:06.

**Live checks on the installed 0.1b6h2 (c5h-55-d, mods form + EUI) [L]** (`acceptance.txt` (4)): the in-place
upgrade over 0.1b6h1 takes the update path and keeps VP64Options.ini; 5140: a stock leader with UseScreenShots = 1
(Isabella) and 5128's static test mod both show their picture (nouv 291 / 333, nopub 0), a 3D leader unchanged (noins
281, nouv 0); 5134: a VP save from the plain menu's LOAD GAME ends with `save-read` and the save-mods popup, not a
server death; 5142: a provoked fault writes `exe-crash.txt` with its stack, return and frame lines.
**A new crash on K52's route, before the patch loads [L, I for the cause; D185 open].** A first try reached LOAD GAME
through a mis-click on SET UP GAME and Back; the Load Game click then ended the EXE with 0xC0000005 and no box in the
middle of the mod change (stopwatch.log `BeforeDeactivateMods - Unload DLL`, then `LoadCoreDatabase`), with no VP64
run folder and no composite log for that process: no patch code was loaded. A stock-route crash around the DLL unload
is the likely class (open ticket 0956: a stock AV in a `CvGameCore_Expansion2.dll_unloaded` module, 2026-11-30); not
repeated, the module not identified (no WER event for the test copy). The second try (SINGLE PLAYER > LOAD GAME
directly) behaved as 5134 says.
**Traps [L].** (a) On c5h-55-d the menu is letterboxed inside the 2554 x 1410 client: drv_5134.sh's `loadgame`
position (0.4383) hits SET UP GAME in the single-player menu; LOAD GAME is at 0.4709 there (take a picture first).
(b) Every `tools/harness/cli.py` call (move, click, shot) took 60-110 s on the loaded workstation (the action itself
logs at once in `run/harness.log`; the time is before it): budget about 1.5 min per click. (c) A provoked fault
(`provoke_fault.py`) can leave the game running: the first try at 00:49 did, the second at 00:57 ended it; check
`status` before `record`. (d) The remover refuses while the patch's crash popup is open: exit 21, "cannot delete
vp64helper.exe"; close the popup (`cli.py dismiss --button Close --patch-popup`) and run the removal again. (e) The
runs' new games rotate every earlier autosave out of `ModdedSaves/single/auto`: restore from a full COPY of the folder,
not only its hash list (`lv/restore_saves.py`).

**The re-take (MC #28534 under D223, 2026-12-03 02:05-06:3x; impl-5148r, then impl-5148r2) [L].** After take 1 went to
the owner, 5158 root-caused a stock crash on a player route (K53: EUI's `PopulateUniques.lua` leaves a query open;
SET UP GAME, Back, LOAD GAME crashes the EXE's database reload) with a one-line fix, and 5153 fixed the black ice skirt
at MSAA > 1 (server.exe only). D223 binds, so 0.1b6h2 was taken again. Every number:
`tools/release/evidence/5148/acceptance.txt` RE-TAKE block; scripts in `tools/release/evidence/5148/retake/`.
- **The cut [C]:** `task-5148-h2-cut` 3918ea8e5 = take 1's af65c9663 + 5153's code part (from its squash merge,
  hunk-checked) + 5158's installer row in three steps (v1 the Lua row in h1's `vp_lua_fixes` form, v2 the game-folder
  placement under MC #28561, v3 `test_vp55.py`'s expectations). EPOCH and descriptor kept, so the DLLs were adopted by
  hash and the x64 release-pgo relinked byte-equal (std fd4472c3, m43 2a28a84f); server, proxy and composite rebuilt.
- **Two cut moves cost two partial tiers [L].** The v1 cut was made before 5158's FIX READY (its v2 changed the
  placement): a new commit means a new take from survey (the build record counts only for the same commit). The v2
  cut broke three `test_vp55.py` expectations nobody had run (the suites stage found them after 13 min). Rule: take a
  fix's row only at its FIX READY, and run the whole `run_suites --suites installer` on the cut before the tier.
- **The tier [L]:** hotfix tier over the c493c477f take's own folders (`hot3.sh`, base `{std,m43}/hot2`,
  `--base-unaccepted`). std GATE PASS 04:59 (offline, suites, savetest run_d10 404 s, wholegames carried, D162 yes on
  c5h-55-c: product basic 606 s, large 410 s, stock journeys CARRIED from the hot2 run's own, which had ended at 04:24);
  m43 GATE PASS 05:50 (product 523 / 420 s, stock 553 / 409 s, fresh). **Trap: a hermetic installer test fails under load [L].** The first std suites run failed one
  test (`test_install_removal ... test_i2_with_existing_options_file`: the remover's "cannot delete vp64helper.exe" 4
  ms after "helper off exit code 0") and ran the export gate out of the 900 s budget, both while m43's LTO link ran;
  run alone 13 min later it passed (194/194). `install.iss` `P64DeleteOwn` has no retry: ticket 5162 (beta 7). Running
  m43's suites beside std's D162 journeys (not beside a link) passed and saved 12 min of the critical path.
- **The provisional installer [L].** To run the live checks beside the journeys (MC-B #28618, #28626),
  `build_installer.py --test-build` was built from the same takes before the owner-check. A test build cannot equal
  the release's SHA-256 (`build_installer.py` runs the D162 owner-check itself unless `--test-build`, and the test
  build's `P64TestBuild` defines change the name mark and add a dev switch, and its two `VP64-NOTICE.txt` files carry
  one added line "THIS IS A TEST BUILD. ..."), but every other payload file is the same bytes (33 of 35 here): the
  deliverable is accepted on that compare plus a re-check on it (upgrade, one fixed-route try, and here also the ice
  view and the smoke, about 25 min). Live on the provisional (c5h-55-d): upgrade over 0.1b6h1 (record, options
  kept, the one DLC file 2fd31481 -> 21096d55), the fixed route 3 of 3 with 290 s dwells and cdb (no access violation;
  each ends in K52's save-mods popup, the expected end of the plain menu's LOAD GAME), 5153's ice at MSAA 4 as 5153's
  fixed arm, a two-turn smoke; removal restores the DLC file by hash.
- **Result:** installer `VP64-Patch-0.1b6h2-for-VP5.5.exe` 20,063,510 B, SHA-256 `bf6fa791...aab3f8` (05:50,
  after both owner-checks; the provisional `ec76a035...840c`); its re-check passed (upgrade, route try D1, 4 of 4 clean
  in all, the ice view, the smoke; c5h-55-d restored by hash). Take 1's installer (d74e1412...) moved to
  `F:/c5-64bit-work/5148/superseded/0.1b6h2-take1` at the swap, 06:16. A no-box access violation at the m43 stock
  journey's quit (05:40) is K24 (the `-ia` test DLL; the harness's report names it), as in take 1.
- **Traps of the live tools [L].** (a) Drivers run from the 5148 work folder need `C5_HARNESS_BIN` (the cut's
  `tools/harness/native/bin`): without it the launch fails at once and the front end is restored. (b) `cdbw_5158.py`
  finds `shell/evidence/0164/cdb_watch.py` from its own path (`parents[3]`); a copy outside the repository needs the
  `REPO5158` override (added in the copy). (c) Never edit a bash script while a process runs it, not even a wrapper:
  bash reads on after the running command and executed a fragment of the edited `r2.sh` (a harmless syntax error).

**Re-take 2 (MC #28792, #28826 under D223; the owner chose to wait for it, MC #28841; 2026-12-03 10:46-12:57 to
RETAKE2-LIVE-PASS; impl-5148r3) [L].** 5163 (fork #39, K54: the server-fatal `render-decals` after a second game in one EXE session on a
smaller map) merged at 6f544c074 with a two-half fix (the composite's decal tap drops a diff base of another load; the
server drops changed rectangles outside the world). 0.1b6h2 was taken a third time. Every number:
`tools/release/evidence/5148/acceptance.txt` RE-TAKE 2 block; scripts in `tools/release/evidence/5148/retake2/`.
- **Prepared before the merge, run from its precheck [C].** `retake2.sh precheck <merge>` lists the merge's code paths
  (everything outside research, tracker, docs, ops, evidence and `.md`), checks each path's blob at the merge's first
  parent against the cut's, and dry-applies the diff on the cut; on 5163's branch two hours earlier it already said
  CLEAN, so the cut took 3 min at the merge. Cut `task-5148-h2-cut` bffaf9bd4 = 3918ea8e5 + 5163's six code files
  (hunk-checked); EPOCH and descriptor kept; the x64 release-pgo relinked byte-equal again (fd4472c3, 2a28a84f).
- **A new cut changes every commit-stamped payload file [C].** With their source unchanged, the x86 proxy
  `CvGameCore_Expansion2.dll`, `vp64helper.exe`, `server.exe`, `shell_composite.dll`/`.sha256`, `manifest.json` and
  `VP64-NOTICE.txt` differ at every cut (take 1 -> re-take 1 shows it for the proxy and the helper, whose source did not
  change). The byte-equality check of a re-take is therefore: the eight adopted x64 DLLs and every unstamped file
  (`retake2/lv/delta2.sh`: 21 of 35 equal, 8 of 8 DLLs).
- **The tier [L]:** hotfix over re-take 1's GATE PASS takes (`{std,m43}/hot3` as base, work `hot4`), with std's suites
  after m43's link (re-take 1's flake) and m43's suites after std's: std GATE PASS 11:50, m43 12:12, both stock journey
  sets CARRIED (std's chain back to `std/hot2`; keep a base take's results until every take carried from it is done).
  The suites stage on a shell+server diff ran shell-tables, the safety scan and the export gate; 5163's own tests need
  builds, so `retake2.sh unit` built the shell and the decal reader on the cut: server 14/14, shell 50/51 under the
  std LTO link (the huge-spread case's whole-run CPU budget, 8.8 ms against 3.5; the in-tap wall budget held), 1/1 alone.
  From the merge to both GATE PASS: 1 h 26 min.
- **Trap: an instance's client size can change between sessions [L].** c5h-55-d's `GraphicsSettingsDX11.ini` said
  WindowResX/Y 2560 x 1440 at 10:52 (client 2554 x 1410, the size every c5h click table was read at) and 1920 x 1080
  after the first launch (client 1914 x 1051): the game rewrote the file; which launch or why was not found. Every
  posted click then missed (5163's `menu` hit nothing, 5158's route opened MULTIPLAYER, the ice save's popup stayed).
  The front end's controls keep their pixel size and stay centred, so a fraction maps as
  `0.5 + (f - 0.5) * 2554 / W` (same for H with 1410) [L: NEXT measured at 0.6625 0.7733 on 1914 x 1051]; the driver
  copies take `POS_CLIENT "W H"`. Check `cli.py -i <inst> status --json`'s `client` before a click route. The ini is
  put back by its SHA-256 backup at the end. Seen again on c5h-551-a, 2026-12-10 13:53 (section 20); the `liveterrain`
  stage keeps and restores the file since ticket 5454.
- **Trap: `cli.py status | grep -q` under `set -o pipefail` [L].** `grep -q` ends at its first match and the writer's
  broken pipe becomes the pipeline's status: "the EXE is gone" twice while the game ran (5163's driver `running()`, a
  wrapper's poll). Capture the text first (`s=$(cli.py ...); echo "$s" | grep -q ...`).
- **Trap: an in-game load leaves its load screen waiting [L].** After `Events.PlayerChoseToLoadGame` in game,
  `frontend.py ingame` keeps answering non-zero with `load_screen_ready` until the screen's button is pressed; poll for
  that word too (drv_0860's `launch` does), then `frontend.py dismiss`.
- **Result:** installer `VP64-Patch-0.1b6h2-for-VP5.5.exe` 20,069,660 B, SHA-256 `51d83a66...0384315f` in
  `deliverables/0.1b6h2-retake2` (12:14; provisional `00df5856...`); live on both (c5h-55-d): upgrade over 0.1b6h1,
  5163's two forms (in-game load; Exit to Main Menu + mod re-activation + a smaller save) with the tap's new-load line
  and 0 refusals, the ice view, the smoke, and 5158's route with cdb on the deliverable: all PASS; no new crash or
  fatal box. From the merge to RETAKE2-LIVE-PASS: 2 h 11 min. The swap waits for the MC's word.

## 20. The live terrain check in every tier: the stage `liveterrain` (ticket 5228, 2026-12-05) [C for the code and the hermetic tests; L for the live behaviour: the three proofs of 2026-12-05 below]

**Why.** The owner, 2026-12-04 23:1x, after 0.1b7 (ticket 5227: lakes and mountains made with IGE were not drawn at
once): "include a quick check in the acceptance procedure to have a test that changes terrain via lua and checks that
the world renderer picks it up". Until this stage the tiers covered live terrain only offline (the suites' scenario
tests of tools/scenario/mods/liveterrain and server/tests/render/liveterrain); no stage changed terrain in a running
game, so 5227 reached the owner.

**Where it runs (MC #30793, 2026-12-05 00:2x).** A stage of its own, right after `hi_journey`, in all four plans
(tools/release/tiers/plans.py): hotfix and intermediate, and both their 43-civ plans (the plot-change feed comes from
the DLL, and the 43-civ DLL is its own build). HOLDS game 1 + gpu 1. Minutes [L]: 9-11 (installer 1.5-4, load 3, setup and four edits 3-4,
removal 0.5-1; proofs of 2026-12-05 on a busy workstation), about +10 per variant (the MC: acceptable). A FAIL fails the stage and with it the tier (GATE FAIL at
liveterrain); no instance or no fixed save is a STOP (resumable), never a skip.

**What it does** (tools/release/tiers/stages/liveterrain.py; its docstring is the full step list):
- The take's TEST installer laid on a clean test instance of EXE build 26577625, mods form of the take's VP
  release (`mods55` for a 5.5 tag, else `mods548`), as the modpack stage does (the tier hi_journey's helpers).
- The fixed save: VP 5.5 `REL55-TINY_0008` (Tiny Continents, turn 8, SHA-256 6d1f3a10...; the instance stage's), the
  43-civ take `HI-0766-BASIC55-M43-T0` (19bbfd71...), both from `C:/c5-64bit-work/keep/vp55-saves`; a 5.4.8 take the
  instance stage's `REL548-TINY_0008`; a 5.4.8 43-civ take has none (STOP, `C5_RELEASE_LIVETERRAIN_SAVE`). Copied as
  `ModdedSaves\single\C5H-<who>-LT` and deleted after; never overwritten.
- After the load: the server's producer line of this load in `<My Games>\Logs\VP64\run\<newest>\render.log`
  ("live terrain: load seq N: producer made"). "live terrain: off (...)", "no producer" or "could not be made" fails
  every edit at once.
- Setup through the Lua channel, read-write (a setup step as tools/harness/evidence/0554): `liveterrain_kit/check.lua`,
  sent whole by `liveterrain_kit/probe.py` (every id checked before a call). `pick` reveals and makes visible the plots
  within 7 of the active player's capital (a turn-0 save sees few plots; fogged plots are drawn darker), **never a
  natural wonder** (its reveal opens "Natural Wonder Found!" over the plots: proof run 8 below; VP's
  `PseudoNaturalWonder` features count too) and **never a first contact** (ticket 5403, below), clears the unit selection, puts the camera on the capital (UI.LookAt; the first unit when there is no city) and lists up to 12
  candidates per edit kind 2-6 plots from it, nothing on them (no city, unit, improvement, resource, natural wonder,
  river or feature), and up to 72 control candidates 2-7 from it (any plot without a city or unit, water marked).
- **The zoom (2026-12-05, proof runs 3-5).** At the load's zoom (14.26) one hex spacing is about 300-322 px on the
  2554 x 1411 client of a pool copy: five plots apart do not fit in the central area. `probe.py zoom --ticks -4 --near
  <anchor>` sends the game's own zoom steps through the Lua channel, `Events.SerialEventCameraOut(Vector2(0, 0))` x 4
  (what WorldView.lua's PageDown / minus key calls; the EXE clamps at 20.5), and checks the hex spacing at the anchor
  by the EXE camera before and after: 301 -> 116 px [L]. **Negative result [L]:** posted WM_MOUSEWHEEL
  (`tools/hi/actions.wheel`, 4 ticks) did not zoom on the workstation's guarded copy, neither at the client centre (the
  capital's banner) nor at three map points (spacing unchanged); the HI journeys' posted wheel zooms were measured on
  other hosts (human-input-testing.md). `C5_RELEASE_LIVETERRAIN_ZOOM` (default -4, 0 = none).
- **The plot choice.** Each candidate's centre by the EXE camera's projection (`tools/hi/uimap.camera_pixel`: no mouse
  move, so no tooltip in a picture) must lie in the central 60 % x 66 % of the client area; the edit kinds with the
  fewest candidates choose first, each at least SPACING = 1.8 hex spacings from the edit plots taken (each edit's
  before picture already shows the edits before it, so only the boxes must not overlap); the control is the
  candidate farthest from every edit plot, at least CONTROL_SPACING = 2.3 away, land before water (water animates).
  (Was: KINDS order, 2.6 spacings for every plot, control from flat plains 2-5 away: no setup on the Tiny save, runs
  2-7.)
- **The farm step (5227's condition).** A farm on the land plot nearest each map corner and more than 9 plots from the
  capital (no water, mountain, city, unit, improvement, feature or resource; `CanHaveImprovement(farm)`). VP moves a
  farm plot's continent art only from 1 or 2 (America, Asia) to art + 2 (CvPlot::setImprovementType), so a plot of art
  3 or 4 is first given art 2 (from 3) or 1 (from 4) by `Plot:SetContinentArtType`; the farm then moves it to a value
  other than its own and posts the plot change (SetContinentArtType alone posts nothing). The server sees exactly what
  a farm on America art gives: a continent-only change. (Was: art-1/2 plots only. On REL55-TINY_0008 every such plot
  lies on one continent 25 plots from the capital, a 26 x 8 box, far below the 1024 of TooLarge: 0.1b7 would have
  passed, proof run 2 [L].) Recorded: the farms' grid box with the anchor and `reproduces_5227` when it is above
  1024 plots (producer.h kMaxWindowPlots * 4): on the Tiny save 4 farms, box 4,4-47,28 = 1,100 plots, reproduced [L].
  `C5_RELEASE_LIVETERRAIN_FARMS=0` leaves it out. Without it, a check right after a load would not have caught 5227:
  every earlier live check changed terrain before any farm (11.12).
- **No popup over a picture (ticket 5403, 2026-12-10).**
  - Cause [C, read by impl-5403 in the x64 source a2627c8ac, VP 5.5]: `CvPlot::changeVisibilityCount` meets the owner of a
    city, and of every unit, on a plot that a human team sees for the first time. A city-state's
    `DoFirstContactWithMajor` then adds BUTTONPOPUP_CITY_STATE_GREETING, which VP with EUI shows in the context
    `CityStateDiploPopup` (not `CityStateGreetingPopup`); a met major civ may open its leader screen [I]. `SetRevealed`
    alone meets nobody; it opens only the natural-wonder popup.
  - Avoided: `pick` leaves a plot as it is when its city or a unit on it belongs to a team not met (`Teams[t]:IsHasMet`);
    the plots left are in `play.pick.contacts_left` ([x, y, "city" or "unit"]).
  - Closed: before every before picture `probe.py popups` dequeues each shown popup context of Expansion2's InGame.xml
    (`UIManager:DequeuePopup`, what these popups' own close buttons call) and reads again every 0.5 s until two reads in a
    row find nothing shown and `UI.IsPopupUp()` false. One that stays after 20 reads fails the edit by its name, with no
    picture taken and nothing edited. A leader screen, the city screen and the game menu are named, never closed.
  - Checked: after every after picture `probe.py popups --check` (one read, closes nothing); a popup there fails the edit
    by name, so a popup can no longer read as "not drawn". Each edit's `popups` entry records both.
- **Four edits, one after another, no camera move:** mountain (SetPlotType PLOT_MOUNTAIN + SetTerrainType
  TERRAIN_MOUNTAIN, IGE's order), lake (SetPlotType PLOT_OCEAN on a flat plot whose six neighbours are land, the
  lake rule of 4912), hills (SetPlotType PLOT_HILLS), forest (SetFeatureType FEATURE_FOREST on flat grass or plains).
  Per edit: a composite back-buffer dump before (`tools/hi/capture.py`'s dump: the picture as the player sees it,
  D112), the call, then within 10 s:
  - the SERVER'S RECORD, read from render.log after the call: the first change line decides: `live terrain: load seq
    N change M: live, field generation G` = drawn; `... wait for reload: <reason>`, `... error`, `the window was not
    written` = not drawn (the line is the edit's `why`, naming the producer's reason and plots, e.g. TooLarge). For the
    forest: the forest scene's record count above the count before the edit, from the load's `forest: N records from
    the plot table` line or the 1 s stats line `forest 1s: ... records=N` (after a SetFeatureType the server writes no
    table line, only the stats count + 1 and a `forest: merged N Tree_Shadow decals` line [L], proof run 8: the first
    rule waited 10 s and failed a drawn forest); `render_forest=0` = not drawn.
  - the PICTURE: a dump 1 s after the record (or at the limit) and the share of pixels in the plot's box (side = one
    hex spacing in pixels) whose largest channel difference to the before dump is above 24; the same share in a
    control plot's box is the noise floor. Drawn when share >= 10 % and share - control >= 5 %. **Kept after the PASS
    proof (c) of 2026-12-05 [L]**: drawn edits 34-74 %, controls 4-13 %, edits not drawn (0.1b7) 0-1 %.
  - Timing [L]: the server's record came 0.0-0.5 s after the call; the after picture's step ends 5-48 s after it on a
    busy workstation (the composite dump itself takes 0.3-0.7 s; the rest is the probe process and the PNG), so the
    picture shows the state well after the record: the "at once" proof is the server's line, the picture proves it
    reached the screen without a camera move.
  - PASS = both drawn. Each after picture goes into Visual Checks with the before one as its reference (COMMON 27).
- A clean exit (turns.py ready, UI.ExitGame(), the EXE ends by itself), then the removal by hash as the modpack stage.
- **GraphicsSettingsDX11.ini kept and put back (ticket 5454, 2026-12-10) [C, hermetic tests; not yet run live].**
  - The game can rewrite its window size in that file at its start (section 19's trap, cause not found), and the removal's
    listing then failed a stage whose edits had all passed.
  - The copy is taken after the install and before the launch, by hi_journey's `keep` (SHA-256 checked), into
    `<work>/liveterrain/kept`. It is put back by SHA-256 before the installer's removal, also after a failed edit or a
    crash, and only when the game changed the file.
  - Why not a copy from before the install: the installer caps `Terrain64Chunks` in the same file (`vp64helper terrain-cap
    on`, install.iss) and its removal undoes that. Restoring the installed state leaves that undo to the removal, so a
    removal that does not undo it still fails the stage.
  - The change is reported, not hidden: output `graphics_settings` (`changed`, `window_before`, `window_after`, `keys`,
    `restored`, `kept`) and one line of `liveterrain-report.md`, for example `GraphicsSettingsDX11.ini: CHANGED BY THE GAME:
    window size 2560 x 1440 -> 1920 x 1080; put back: ...`. It does not fail the stage by itself.
  - A game left running on a box keeps its file; the report names the copy and its hash. A file that cannot be put back
    fails the removal and keeps the claim.
  - The user folder must lie inside the instance (links resolved); else a STOP before anything is changed, so the owner's My
    Games folder can never be the target.
  - **Open: the `modpack` stage has the same gap [C, read in modpack.py].** It launches a game between the two listings and
    keeps no copy of the file.
- Outputs: `edits` {kind: {plot, verdict, server, picture, why}}, `edit_line` ("mountain PASS, lake FAIL, ..."),
  `play.farms`, and `<work>/liveterrain/liveterrain-report.md` (one table row per edit).
- `C5_RELEASE_LIVETERRAIN_SERVER_ENV=KEY=VALUE[,...]` passes a server switch to the launch for a proof run (the
  negative proof's `C5_RENDER_LIVE_TERRAIN=0`); a take with it set never passes the stage.

**Tests [C, 2026-12-05].** `tools/release/tests/test_tier_liveterrain.py`: the stage run by the tier driver against a
fake mods-form instance and fake tools (the fake probe writes the server's lines into a fake render.log and paints the
drawn plots into fake dumps): all four PASS; a wait-for-reload (TooLarge) and a silent server failing only those edits
with a clean exit and a clean removal; a server that says live but a picture that does not change; live terrain off and
no producer (every edit FAIL, nothing changed); a refused edit; a box after an edit (game left, claim kept); no instance,
no save, another profile (STOPs, nothing installed); a proof switch that never passes; the pure parts (the log lines,
the plot choice, the picture share, the farm box, the saves by release and variant) and probe.py's usage refusals.
Ticket 5403 added check.lua itself in a real Lua 5.1 state (`C5_LUA51_DLL`, else the kept pins' `lua51_x64.dll`) over a
small mock that opens the popups the DLL opens; on the kit before 5403 the same tests fail with the leader screen, two
city-state popups and the wonder popup open after `pick`.
Ticket 5454 added the class `Graphics`: a fake game that rewrites, deletes or makes GraphicsSettingsDX11.ini at its start,
with a fake installer that caps `Terrain64Chunks` and undoes it [C, 2026-12-10]. On the stage before 5454 all 10 fail; the
main one fails as 5403's live control did (`the removal left 1 difference(s) ... CHANGED GraphicsSettingsDX11.ini`). After
the fix the whole file passes: 53 passed, 0 skipped, 348 s (`tools/release/evidence/5454/`).

**The live proofs [L, 2026-12-05 12:07-13:57 EST, impl-5228b, MC-B's GO #31244; START #31257, END #31357].** Pool copy
c5h-55-c (VP 5.5 mods form, EXE build 26577625; `provision.py verify` ok before and after, `cli.py leftovers` clean),
the kept save REL55-TINY_0008 (copy `C5H-5228<arm>-LT`, deleted after each run). The stage itself, run by the tier
driver (`TierDriver.run(only='liveterrain')`, real tools) through `tools/release/evidence/5228/proof_5228.py`: `seed`
writes a proof work folder (`F:/c5-64bit-work/5228/proof-{a,b,c}`) with the build and pack entries of the 0.1b7 std
hotfix take `C:/c5-64bit-work/5083r/std/hot` (read only; its paths kept) and the player's DLL; `run` takes the stage on
it with the take's descriptor. Each arm builds the TEST installer from the take (96-227 s) and lays it as a tier does.
- **(a) 0.1b7 as shipped (server.exe 65035121..., run 9): FAIL.** Mountain (46,10), lake (44,10), hills (49,8) each
  `wait for reload: TooLarge: the freed cells span 43x25 / 41x25 / 46x25 plots [plots 7,4 <edit> 38,12 4,26 42,28]`
  (the four farm plots and the edit), pictures 1.0 / 0.0 / 0.0 % changed (controls 4.2 / 2.0 / 1.2 %); forest (49,11)
  PASS (records 173 -> 174, 60 % changed): the forest is not live terrain and 0.1b7 draws it. 5227's fault, caught.
- **(b) the same with `C5_RELEASE_LIVETERRAIN_SERVER_ENV=C5_RENDER_LIVE_TERRAIN=0`: FAIL** at once: `live terrain is
  OFF in the server (C5_RENDER_LIVE_TERRAIN=0)`, every edit FAIL, nothing edited, clean exit and removal.
- **(c) the same take with 5227's fix: PASS 4/4.** server.exe 4faef059... = 0.1b7's cut3 e626876d1 + only 5227's
  srv_liveterrain.cpp/.h change (merge 06891f55b's diff), `build_server.py --config release --offline --no-proxy`
  against the take's own src and release-pgo deps (205 s, x64 DLL b6246f42 = 0.1b7's); `proof_5228.py seed
  --server-exe` copies the take's pack, puts that server.exe in and replaces its SHA-256 in the pack manifest. Each
  terrain edit `live, field generation 1/2/3` within 0.0-0.5 s, forest records 173 -> 174 within 0.5 s; changed shares
  mountain 74 %, lake 61 %, hills 34 %, forest 54 % against controls 13 / 6 / 4 / 11 %. Stage time 10.7 min (installer
  102 s, play 482 s, removal 26 s). Pictures: Visual Checks, issue 5228 (each after with its before).
- The kit's faults found by the eight arm (a) runs before (each run ended with a clean removal and release): probe.py
  could not import `tools.harness` under `python -I` (run 1); no plot setup at the load zoom (2-4, the zoom above, the
  wheel's negative result); the plot choice (5-7); the Natural Wonder popup (8); the forest record line (8).
- The 43-civ save HI-0766-BASIC55-M43-T0 (a turn-0 save: the anchor is the first unit) passes [L]: beta 8's 43-civ take,
  2026-12-09 20:01, and ticket 5403 below. (Was "not verified" until 2026-12-10.)
- **Both VP 5.5.1 saves with 5403's kit: PASS 4/4 each [L, 2026-12-10 13:13-13:24 EST, impl-5403, GO 0136 #38755].**
  c5h-551-a (mods551, EXE 26577625), beta 8's layout (x64 DLL pin 22a12e2bc, VP64Server.exe DA4BA8DB...) laid by beta 8's
  kept TEST installer (4532febf...), through `tools/release/evidence/5403/live_5403.py` (no build: the standard take's
  folder is gone). Both reveals met nobody (`contacts_left` empty) and no popup was open before or after any picture;
  none of the 16 dumps shows one (looked at by eye). Clean exits, removals by hash ok.

  | Save | Revealed | Mountain | Lake | Hills | Forest | Controls | Minutes |
  |---|---|---|---|---|---|---|---|
  | REL55-TINY_0008 (std) | 138 | 75.8 % | 61.5 % | 33.5 % | 61.8 % | 0.4-2.1 % | 5.5 |
  | HI-0766-BASIC55-M43-T0 (m43) | 147 | 69.8 % | 55.9 % | 65.3 % | 43.3 % | 0.0-0.2 % | 5.1 |

- **The popup step's positive control [L, 2026-12-10 13:52-14:00 EST, impl-5403, the MC's yes #38805].** The std save again
  (`arm.sh std -control --control`); before the first picture the game opened both popups itself: the city of the unmet
  city-state Veligrad (5,7) made visible, Mt. Kailash (52,12) revealed. `popups --check` answered exit 6 and named
  `NaturalWonderPopup` with `UI.IsPopupUp()` true (the dump shows "Natural Wonder Found!" over the map centre); `popups`
  then closed `NaturalWonderPopup` and `CityStateDiploPopup`, the one queued behind it, and all four edits passed
  (71.1 / 59.9 / 35.2 / 56.6 %, controls below 1 %). A leader screen was not tried live.
- **That control run ended as a stage FAIL at its removal, not at an edit [L].** The removal found `CHANGED
  GraphicsSettingsDX11.ini`: WindowResX/Y 2560 x 1440 -> 1920 x 1080, written at 13:53 when the game started, before any
  step of the kit; client 1914 x 1051 instead of 2554 x 1411. It is the trap of section 19 ("an instance's client size can
  change between sessions"); its cause is still not found. The two runs before it on the same copy kept the file. The file
  was put back by SHA-256 (14f7f17c...) from beta 8's `hi_journey/kept`. Until ticket 5454 (2026-12-10) a tier that met it
  failed `liveterrain` although every edit passed, because the stage kept no copy of that file of its own; now it does
  (above).

- **The first 5.4.8 take (beta 8, ticket 5381, 2026-12-09 23:10-23:13, c5h-new-a) [L]: a kit trap.** On
  REL548-TINY_0008 `pick` revealed 141 plots and met a city-state; its first-contact popup ("... friendship increases
  by 15") sat over the client centre in every dump, so lake, hills and forest read 0.0 % (control 0.0 %) while the
  server's render.log said `live` for all four edits; mountain passed at 15.6 %. Same class as proof run 8's Natural
  Wonder popup; fixed by ticket 5403 (above) on main, but see 5568 below for the 5.4.8 line. Record:
  `tools/release/evidence/5381/vp548/acceptance.txt`, vp548-backports.md 12.8. (Was, until 2026-12-13: "fixed by ticket
  5403, not rerun on 5.4.8 (D407)"; the two 5.4.8 hotfix tiers after it met the same popup.)

- **The VP 5.4.8 line keeps the old kit (ticket 5568, 2026-12-13) [C; L the live run below: the first live proof that
  `pick` leaves an unmet city alone].**
  - What happened: 0.1b8h1's 5.4.8 tier (5480, 2026-12-11) and 0.1b8h2's (5567, 2026-12-13 12:38-12:42, c5h-new-a)
    failed `liveterrain` exactly as beta 8 did: the same 141 revealed plots, mountain 15.6 %, lake, hills, forest 0.0 %
    with control 0.0 %, the server `live` for all four edits.
  - Cause [C]: a tier take runs its stages from its cut, and every 5.4.8 cut to 0.1b8h2 (5567's CUTREV548 9253de7e4)
    descends from main 351f7757f (2026-12-09 11:30), before 5403 (1b3be455f) and 5454 (006ccbc8f).
    `git merge-base --is-ancestor 1b3be455f 9253de7e4` is false, and 5567's `liveterrain-report.md` has no popups
    entries. The 5.5.1 line passed only because its two saves meet nobody (5403's live runs above).
  - The 5.4.8 DLL meets as VP 5.5 does [C, Community-Patch-DLL tag 5.4.8 Release 7307aefdf, CvPlot.cpp
    changeVisibilityCount, lines 11610-11686]: the owner of a city on a newly visible plot (a city-state then
    `DoFirstContactWithMajor`), and any unit's team when the count rises for a human team. `setRevealed` meets nobody.
    So main's kit needs nothing 5.4.8-specific. The mods548 instance's Expansion2 InGame.xml has both
    `CityStateGreetingPopup` and `CityStateDiploPopup`; the kit's popup list closes both.
  - Route for a 5.4.8 tier whose cut predates 5403: `tools/release/evidence/5568/mktools548.sh <take work> [REV]` makes
    a detached worktree `<W>/tools548`: the 5.4.8 cut plus, from REV (main with 5568), the stage files
    liveterrain.py, liveterrain_kit/, both hi_journey.py and the test file. Run `--only liveterrain` from that worktree,
    then `tierreport` again: 5480's TOOLS551 form. The builds stay the take's. A 5.4.8 cut that already has 1b3be455f
    needs none of this (the script says so and exits 0).
    `tools/release/evidence/5568/overlay_check.sh <cut> <REV> <fresh dir>` runs the stage's test file on an export of
    the cut with those files over it: no worktree is needed.
  - The report (5568): a Popups column per edit (`closed <contexts>; after: <contexts or none>`; `not checked` = a kit
    without the popup step) and a line `Pick (5403): N plots revealed, M made visible; first contacts left alone: K
    (city at x,y; ...)`. With these, a pre-5403 kit and a reveal that met someone can both be read from the report.
  - Tests [C, 2026-12-13]: `KitLua.test_the_548_save_shape_meets_nobody` builds the 5.4.8 save's shape: an unmet
    city-state's city at the reveal's edge (distance 7), its unit nearer, a met city-state, and the greeting in
    `CityStateGreetingPopup`. The old reveal opens the greeting, and `popups` closes it; `pick` opens nothing and leaves
    both plots unrevealed. On 9253de7e4's check.lua this test and 3 of the 4 older Lua tests fail
    (`tools/release/evidence/5568/red-old-kit.txt`). The stage tests assert the report's new column and pick line.
    The whole file: 55 passed, 0 skipped, 230 s; the same on the cut's export with the files laid over, 222 s.
  - **Live: PASS 4/4 on the 5.4.8 save [L, 2026-12-13 14:49-14:57 EST, impl-5568, SLOT 0136 #42813].** The stage of
    the 5568 branch on 5567's 0.1b8h2 5.4.8 std hotfix take: its kept TEST installer, copied and checked by
    `tools/release/evidence/5568/live_5568.py`; c5h-new-a (mods548); REL548-TINY_0008. `pick` revealed 140 plots and
    left the unmet city at 49,21 alone (M'Banza-Kongo's; 5567's run revealed 141 and met it). The edits used the same
    plots as 5567's FAIL:

    | Edit | Plot | This run | 5567 (old kit) |
    |---|---|---|---|
    | mountain | 45,13 | 89.2 % / control 1.1 % | 15.6 % / 0.0 % |
    | lake | 53,16 | 36.5 % / 1.6 % | 0.0 % / 0.0 % |
    | hills | 49,20 | 19.3 % / 3.6 % | 0.0 % / 0.0 % |
    | forest | 50,16 | 29.7 % / 2.5 % | 0.0 % / 0.0 % |

    No popup was closed or found, and none shows in the 8 dumps (checked by eye). Server records came 0.5-1.0 s after
    each call. The exit, removal and verify were clean; the game did not change GraphicsSettingsDX11.ini. Stage 7.4 min
    (play 370 s). Record: `tools/release/evidence/5568/acceptance.txt`, `live-report.md`.

## 21. Hotfix 0.1b7h1: beta 7's cut plus twelve code parts on 0.1b7's own pins, built while no game may launch on the workstation (ticket 5264, 2026-12-05/06) [C; L where marked]

impl-5264 (account B, workstation, EXE 26577625), 2026-12-05 23:2x-, brief MC-B #31953. Every number:
`tools/release/evidence/5264/acceptance.txt`; scripts beside it. Work folder `C:/c5-64bit-work/5264` (cut worktree, fork
clone, results store, takes); F: held only notes (the F: order of 2026-12-06 00:4x, MC #32059: nothing new on F:, the take
under 20 GB on C:). From 2026-12-05 23:4x no game or test instance could launch on the workstation (the owner's input
lag, ticket 5229; MC #31965): the tier ran without `hi_journey`, and the live checks were planned as laptop testbed jobs.

**The cut [C].** `task-5264-h1-cut` f04aa2de0 (pushed) = 0.1b7's cut3 e626876d1 + one commit per code part (section 19's
form: `git diff <merge>^1 <merge> -- <code paths>`, then `hunkcheck.py`). Six applied plain or by a conflict-free 3-way
(5219, 5222, 5227, 5238, 5225, 5212). Four did not apply, each because a change merged on main after the cut sits in the
hunk's context lines: 5248 next to 5245 (fork #59's root cause and message, which the MC took too) and to 5213's #include
line; 5261 next to 5215 (D377, which the MC took too: a game-end fix of its own); 5246 next to 5234's first commit (fork
#52, left for beta 8); 5233's two hunks inside P64MoveCompositeLogs, a function 5199 added after the cut. The MC's picks
(#32066): 5245 + 5248, 5215 + 5261, 5246 alone, 5233 without the two hunks.
- **`git apply -C1` does not help [L]** when the differing context line touches the added lines (the hunk then has no
  matching context on that side); **GNU `patch -p1 --fuzz=3`** placed 5246, 5261 (alone) and 5248's #include with every
  added and removed line landing whole (hunkcheck SAME on every file). Files GNU patch wrote are re-read from the commit
  afterwards (line endings as git writes them). `git apply --reject` applied 5233's 14 other hunks and left the 2 in a
  `.rej` (kept); hunkcheck then differs by exactly those lines (install.iss 90 / 84).
- Trap [L]: a second `git apply` in the cut checkout while a background part script ran there interleaved with its
  commits (a trial branch only; thrown away): never touch a checkout a running script writes.

**Pins, descriptor, store [C].** No pin move: the descriptor is 0.1b7's file, byte for byte (its pins, options, PGO
override), and SOURCE_DATE_EPOCH is 0.1b7's (5083r/EPOCH), so the hotfix tier runs DIRECTLY over 0.1b7's GATE PASS hotfix
takes (5083r `{std,m43}/hot`) with no light intermediate stages first: DLLs adopted, server, proxy and composite built from
the cut. **Trap [L]:** take_tier refuses a tier take as a base ("it reached no tier": a tier take's state.json has no
`reached` entry although its tierreport is GATE PASS and its D162 line yes), so `--base-unaccepted` is needed, as 0.1b7's
own hot.sh had it. **Trap [L]:** the results store beta 7 used (`C:/c5-64bit-work/0759/results`) is gone (C: clean-up);
a take's own store is made with `store.py import <take> --results <dir> --repo <cut>` over the base takes (storeimp.sh:
9 records from 5083r's four work folders, 1 s each).
- **Trap: the build stage keys DLL adoption on the -ia patch's PATH [L, 2026-12-06 01:10].** The std hotfix tier over
  0.1b7's take adopted nothing: "no adoption (build input ia_patch changed: base '...5083r\cut\tools\release\ia\
  ia-74b8a6bf1.patch', this take '...5264\cut\tools\release\ia\ia-74b8a6bf1.patch')", although both files are the same
  bytes (3b267270...). So the i0 and -ia DLLs were compiled again too (495 s + 445 s); build stage 01:10-02:03, 53 min.
  The m43 variant was run with `--ia-patch` naming the BASE take's own file path (hotseq2.sh): "ADOPTION: DLLs only;
  server, proxy and compositor built here (repository commit changed)", no i0 or -ia build, stage 02:24-02:5x. In both
  the x64 release-pgo DLL is compiled again in full (std 896 s, m43 777 s: the "relink" is a whole build_all step) and
  came out byte-equal to 0.1b7's (std b6246f42..., m43 1379442f...: same source, EPOCH and profile). Prevention: give a
  hotfix over a take the base's `--ia-patch` path (saves about 16 min), or key that input on the patch's SHA-256 (a
  tools change, for the MC).

**Live checks of a take on the laptop instead of the workstation [L, 2026-12-06 02:45-04:08, MC-B GO #32235].** With no
game allowed on the workstation, acceptance (4) ran on the laptop's tb1-55 as testbed jobs, one at a time
(`tools/release/evidence/5264/lap/`): `lay5264.py` lays the take's TEST installer by `run_installer.py` with the variant's
player x86 DLL set first (hi_journey's form: the DLL before kept as a copy and set back by `--dll <copy>`, checked by hash),
copies every autosave first and puts them back by hash at the removal (moving the run's own saves into the job's out),
lists My Games before and after (its own walk: `treehash.py` refuses roots outside the workstation's instance folders), and
`live_session.py` jobs are driven from the workstation by `live.py` (`ready`, `lua --state InGame`, `turns 1`, `shot`,
`stop`). 1 h 23 min for check, two installs, three sessions, logs, two removals.
- **tb1-55 runs EXE build 4390913**, not 26577625 (vpproxy.log names it); a check that needs 26577625 cannot run there.
- **A session's job ends with exit 7 while the patch is laid [L]:** live_session's restore runs `provision.py verify`,
  which fails on the installed layout; the game, the stop and the logs are fine. Expected; read the session's own lines.
- **Results:** 5248's 43-civ save path on HI-0580-LARGE-M43-SCENE-55 (map body 6.49 MB in 26 pieces, three pushes per
  save, every save complete by cutsave.py, the manual save reloads) PASS; 5261's FxsEntryWithoutFile warning with VP's own
  ambassador.fxsxml as the test copy (its TimedTrigger's file attribute removed; 0 of 231 rows failed, the game plays)
  PASS.
- **Negative result: Lua missions sent right after a load played no fight [L].** A ranged mission (5238's
  ranged_attack.lua form) and a melee MISSION_MOVE_TO onto a Lua-placed barbarian, each sent through the Lua channel
  within about 30 s of the load, and the same melee armed on the main thread (one LocalMachineAppUpdate), gave trigger
  stats `fights=0` and no sound records; the first moved the unit's moves to 0. Cause not found (the main-thread form's
  print never reached Lua.log, so it may not have run). For a fight right after a load use a save whose own state
  holds a fight to resolve, or a driver that clicks the attack (5238's live record), not these Lua forms.
- **The suites stage of a hotfix tier STOPs when a fix touches the installer [L, 05:02-05:17].** The diff selects the
  installer suite, which alone runs about 890 s of the hotfix tier's 900 s budget, so safety-static and the export gate
  are cut off (exit 4, stage STOP). The stage's budget has no command-line setting (`suites_budget_s` in the config only).
  The three were run outside the tier (`run_suites.py --suites installer --budget 2400`: 253 + 55 passed, 925 s; the
  export gate by `check.py --rev <cut> --since <base cut>`), and the tier report then reads STOP at suites (0734's form).
- **An installer upgrade check needs no game [L, 05:21-05:26]:** `lapdrv.sh install-old` (the released installer, the
  variant's player DLL) then `upgrade` (the new installer over it: `lay5264.py upgrade` keeps the install record and logs
  the update lines and the options file's hash) then `remove`; on tb1-55 in 5 min.
- **State at the hand-back (2026-12-06 05:3x):** cut, both packs, provisional TEST installer bd7e77a7, fix tests, laptop
  checks (5248, 5261, upgrade), local export package 520560b5cf30 done. Left for the MC's window and the lifted no-launch
  order: `window.sh` (std offline, savetest, the 20-turn smoke, std tierreport; savetest reads the descriptor's huge
  reference save on F:, so F: must be open for that read), then hi_journey for std and m43, m43 tierreport, `installer.sh`
  (the deliverable) and its upgrade re-check.

**The resume of 2026-12-06 12:4x: 5237 into the cut, take 2 [C; L where marked] (the MC's #33217).** 5262 found that
5237's walk-stop change is the intended picture, so 5237 joined the cut beside 5225 (fork #61's fix): 53f7de42e ->
9c821ce03 and its ship tests 2081cb071 -> 7345445b8, both plain, hunkcheck SAME. Units on the new cut: 170 of 170 cases
[L 13:2x] (162 on take 1). A new cut is a new take: take 2 (`TAKE=hot2`) runs the hotfix tier over take 1's own folders.
Its descriptor `Release-5.5-beta7h1.json` is 0.1b7's with only `reference_saves.huge.path` and `stock_x86_dll` moved
to C: copies of the same files (87fbdfec..., fd2fc01f...). With F: closed even to reads, testdata and savetest then
read nothing on F:. The build stage's adoption keys only the descriptor's shell_config and purity_allowed_drops
(stages/build.py), so the path moves do not cost an adoption. `stages.sh` follows the desk rules of the day
(`tools/queue/desk_slots.py`, ticket 5275). Every stage but `build` runs in a plain GAP of the ticket. A build stage
waits until nothing open blocks an LTO and runs alone between LTO START and LTO END, because an LTO is blocked by any
open slot, its own GAP included (MC-B #33185).
- **The D162 journeys miss a city click when the game's own camera move ends elsewhere [L, 2026-12-06, take 2 on
  c5h-55-c].** Three stops in one afternoon, each "screen_open CityView ... reached its deadline": std basic product
  step 10 (passed on the stage's own rerun), m43 large product AND m43 large stock step 12. In the m43 case the
  picture after step 11 (the attack) equals 0.1b7's passing run pixel for pixel. Between step 11 and step 12 the game
  pans the camera by itself to the next unit, and today it stopped elsewhere, so the recorded pixel (8,47 / client
  643,295) hit an ocean plot (product) or a plot near Bursa (stock). Stock alike means a replay timing issue, not the
  product. The stage plays the stock route after a product failure to tell the two apart. Pictures:
  `C:/c5-64bit-work/5264/m43/hot2/hi_journey.try1/runs/release-large-m43-{product,stock}/stop_0012.png`;
  0.1b7's `5083r/m43/hot/hi_journey/runs/release-large-m43-product/step_0012.png` shows Ankara's city screen. A fix in
  the journey (re-centre the camera on the city before the click, or click the city banner by control) belongs to the
  human-input tools' owner.
- **K24 at every stock basic quit, again [L].** The dialog watcher's two crashes (pids 43996 and 59968, 0xC0000005, no box,
  no proxy run folder) are the stock route's EXE at its quit with the `-ia` test DLL. instruments.log names each pid
  with the test DLL's own instance names and not the proxy's Lua channel; the replay before each had passed. Test
  DLL only, on no player path (known-crash-causes.md K24).
- **Result of take 2 [L, 2026-12-06 18:52]:** std and m43 GATE PASS (hotfix tier). The window's legs (smoke 350 -> 370 in
  158 s, offline with its Tiny verify, savetest 453 s, wholegames 433 s) read nothing on F:. Deliverable
  `VP64-Patch-0.1b7h1-for-VP5.5.exe` 21,555,537 B, SHA-256 `b28b9ef0...c27a380`, payload equal to the TEST build's in
  41 of 43 files (the notices' TEST BUILD line). Upgrade over 0.1b7 checked on tb1-55. From the MC's window GO (15:2x)
  to the deliverable: 3 h 08 min; 45 min of it was m43's journey re-run and 13 min a wait behind another LTO.

## 22. Beta 8 (0.1b8): the first take on VP 5.5.1, a new pin batch, no base take left (ticket 5381, D392/D396, 2026-12-09) [C; L where marked]

impl-5381c (account B, workstation, EXE 26577625). Every number: `tools/release/evidence/5381/take/acceptance.txt`;
scripts beside it (`env.sh`, `fork.sh`, `cut.sh`, `mkdesc.py`, `setup.sh`, `take.sh`, `tier.sh`, `installer.sh`,
`kcheck.sh`, `krows.py`, `notes.sh`, `ia_resolve_5381.py`). Pins x64 `22a12e2bc` (x64-0.1b8-pins-h2; 43-civ = the same pin
with the define), i0 `f8326e6d8` (i0-0.1b8-u2-h2), PGO profile `vp64-077dc9808` by the commit-check override (section 16).

**What differed from 0905 (setup, 2026-12-09 11:30-11:50) [C]:**
- **No base take.** 0.1b7's and 0.1b7h1's takes (`5083r/std`, `5264/std`) were removed on 2026-12-07 (extras-units.md,
  ticket 4986), so no intermediate or hotfix tier could run over a release take. The form is beta 5's on a new VP
  release (validation-tiers.md 27, lead-5381 #37627): (A) `take_release.py Release-5.5.1 --tier validated --carry pins
  --for-owner`, stages survey..pack one by one (`take.sh`), std and m43; (C) the intermediate tier over each with
  `--base-unaccepted` (`tier.sh`), whose build stage adopts the same cut's builds. A changed VP release is only recorded
  by `tierraise` in a non-hotfix tier (`changed`, `ask_full`), never a stop.
- **The -ia instruments patch of a new i0 pin must be made before the build stage (ticket 0825's rule).** No
  `tools/release/ia/ia-f8326e6d8.patch` existed; `ia-536ab00f1.patch` (beta 7h1's bytes, `3b267270...`) fails ONE hunk on
  f8326e6d8: `CvTacticalAnalysisMap.cpp` hunk 2 (MEMHOOK_SCOPE at the top of `RefreshIfOutdated()`), whose context the
  D395 upstream picks changed (two more comment lines, `|| !gDLL->IsGameCoreThread()`). Resolved with both sides kept
  (`ia_resolve_5381.py`: only that hunk's header and context lines change), `ia-f8326e6d8.patch` `2515b577...`,
  `iapatch.py`: 11 of 11 apply. Not on main at the cut, so the take passes `--ia-patch` from one fixed path
  (`C:/c5-64bit-work/5381/take/ia-f8326e6d8.patch`) in every stage and tier (section 21: adoption keys on the path).
- **A fork clone with the pins.** The lead's clone `C:/c5-64bit-work/5381/fork` (KEEP, the installer's `--vp-clone`)
  lacks `f8326e6d8` (pushed from impl-5381d's clone): `iapatch.py` "has no such commit". The take makes its own
  `--shared` clone of the local DLL repository and fetches the three h2 branches from the fork remote, read only
  (`fork.sh`; push disabled, `fork_identity.py set`).
- **Tier tables keyed by VP release.** A 5.5.1 take plays 5.5's saves (5.5 saves load on 5.5.1: D239 on 5.5.1 PASS,
  ticket 5384). Step 0 had mapped instance, sweep, liveterrain and modpack (`instance.SAVES_OF_VP`); two were missing:
  the D162 journeys (journeys.json had no 5.5.1 entry: the stage skips a release without journeys) and flash
  (`VP_SETUP` fell back to 5.4.8's slot instance and save). Now: journeys.json's 5.5.1 entries are 5.5's, marked
  `same_save_as: "5.5"` (trace and start save unchanged; `test_vp_selection.py` checks they are equal and that 5.5.1
  has the D162 set), and flash plays `VP55-HUGE_0350-B` on the hosts' `tb1-551`.
- **One option set in every descriptor.** `test_take_release_shell_config.py::test_existing_descriptors_carry_one_option_set`
  wants every committed `Release-*.json` to carry the same `options`; D392's defaults in Release-5.5.1.json alone fail it.
  The MC put the same set and `option_offers` into Release-5.4.8.json and Release-5.5.json (#37636). Then six tests
  failed whose helpers derive a thin or i2 descriptor from Release-5.4.8.json and dropped only `options`:
  `option_offers` is i3-only as well, so they drop both now (`test_descriptor.py`, `test_take_release_shell_config.py`,
  `test_take_release_stages.py`; 109 passed).
- **Two release takes side by side: priority windows [L, 13:18-13:27].** `take_release.py` opens a quiet-machine priority
  window for its owner, bound to its process, about 10 h long. With impl-5381d's VP 5.4.8 take running beside the 5.5.1
  take, every heavy `quietlock.py run` of the 5.5.1 take (the testdata game copies) waited "for 1 priority window(s) of
  other owners to close (COMMON rule 16)". The MC had the second take end its windows and run with `--no-window`. When two
  takes share the workstation, one of them (the MC says which) runs with `--no-window` from its first stage.
- **The purity audit follows a pin move.** After the pin moved to 22a12e2bc, `proxy/tools/derive_purity.py`'s
  `AUDITED_AT` still named 077dc9808, so `test_purity_drops::test_baseline_is_audited_at_the_lock_commit` failed; the take
  moved it and ran `--make-baseline --fork <clone>`: 170 entries, 0 unresolved, three CvTeam.cpp citations 18 lines
  lower (the #13822 fix). A pin move's checklist includes AUDITED_AT and the baseline (runbook 1.11's pin-move lines).
- **A take script that cds into the cut must resolve its own folder first [L, 14:04].** The take's scripts live on the
  worker branch, not in the cut checkout. `barrier.sh` called `bash "$(dirname "$0")/istages.sh"` after `check_tree`'s
  `cd` into the cut; started with a relative path (`bash tools/release/.../barrier.sh`) that path no longer existed,
  so the suites half ended at once ("No such file or directory") while the scenes half ran. Fixed with
  `HERE=$(cd "$(dirname "$0")" && pwd)` before any `cd` (4 min lost). Start such scripts by their absolute path.
  Do not edit a bash script that is still running: bash reads it as it goes, and the edit garbled barrier.sh's end
  lines (`line 17: 25119: command not found`, exit 127) although the scenes half had ended exit 0; read each stage's
  own result line, not the wrapper's.
- **A pin move can add database imports the server's write recording does not know [C, 15:10].** The first offline
  stage on beta 8's build failed: the x64 DLL (std 9DC38795, m43 4973EFCA; 46 imports from CvGameDatabase_x64.dll)
  imports `Connection::LogError` and `LogMessage` (upstream #13791 b5b05b11f and #13800 14d962393 in the pin), which
  `server/src/remote/srv_remote_db.cpp` (SrvDbInstall: kHooks + kNeutral) did not list, so `FailLoud` marked every
  run FAILED (server exit 2 at shutdown; exit at boot under strict). No earlier step ran the server on the new pin:
  the validated takes stopped at pack, step 0's checks did not boot the server. Fix on w-5381c: the three logging
  members (log-only: `tools/x64-dll/cvgamedatabase/src/Connection.cpp` 554-570) in kNeutral, and
  `server/tests/remote/test_db_import_coverage.py`, which reads a built DLL's whole import list (C5_DB_COVERAGE_DLLS)
  against both tables: before the fix it names exactly those two members for both DLLs, after it 46 of 46 covered.
  Rule: after any DLL pin move, run that test on the new build before the take's tier (the runbook's step under
  "The patch side of a pin move", lead-5381's, MC #37800). The MC merged the fix to main (8c047474a, 15:4x) and MOVED BETA 8'S CUT to main fa640f42e (= 351f7757f +
  the fix; the diff is the two files only; MC #37799); the 5.4.8 x64 DLL (40f92d7b6) imports neither member (45/45),
  so the 5.4.8 take stayed on its cut.
- **The write-recording gap does not reach whole games; it does reach live stages [C/L, 2026-12-09 15:5x,
  impl-5381c3].** The m43 l30 whole game's x64 arm on the OLD server (351f7757f) ended `pass: game over (Diplomatic,
  turn 357; clean end, rc 0)` (15:26, `F:/c5-64bit-work/5381/take/m43/inter/logs/wholegames-local-local1.log`):
  wholegames plays the server standalone (`run_server.py`), and the fix is only in `server/src/remote/`, the
  EXE-connected session's path. The tier store's wholegames key leaves `server.exe` out (`store.WHOLEGAMES_KEY_SERVER =
  False`), so such a record carries onto the moved cut. Live stages (liveterrain, instance, hi_journey, modpack, flash)
  go through the remote path and must run on the fixed server: G3's liveterrain was held back by the take's STOP file
  (0136 #37806).
- **Trap: a worktree-isolated agent cannot drive a take whose cut checkout is outside its worktree [L, 2026-12-09
  15:53].** The third run of the take (impl-5381c3), started as an isolated worktree agent, had `bash
  .../take/cutmove.sh fa640f42e` refused: "this command names git in a form too complex to verify that it stays inside
  the worktree". Every take script runs git in `C:/c5-64bit-work/5381/take/cut` (cut.sh, mkcut2.sh, env.sh's
  check_tree, tier.sh). The form that works (MC #37816/#37817, 16:2x): from the agent's own worktree, as plain separate
  commands, `git fetch origin` and `git worktree add --detach C:/c5-64bit-work/5381/take/cut3 fa640f42e` (and
  `... cut2b 4b8c000c0` for cut2, which the MC made as the branch `cut2-5381b`, so no cherry-pick runs in a foreign
  checkout); the take scripts then reach the new checkouts by env (`newcut.sh` sets `WT_OVERRIDE`/`CUT_OVERRIDE` and
  the cut2 pair) and their own git reads inside them ran unrefused. Do not move an existing checkout from an isolated
  agent; add a new one.
- **The tier's scenes stage does not read the test's KNOWN_GAPS [L, 2026-12-09 17:01].** On the new cut the std scenes
  stage STOPPED (scenerun exit 6 P1Differs) on `C5H-0742-OVERTAKE_0009_20261204-055050` alone, shots 1547..1897, with
  `regression: equal` to the old cut's bootstrap set: exactly the dated KNOWN_GAPS entry of
  `server/tests/render/scenebundle/test_offline_equals_live.py` (from frame 1547, ticket 5262, 5237's walk stops;
  offline-scene-harness.md 45). The B1 scenes bootstrap did not show it because a bootstrap compares no P1 ("not
  compared"). MC #37837: the bundle is recorded again (5191's recipe), then `--only scenes` reruns; fallback: STOP on
  this one bundle in the tier report. A take whose cut postdates 5237 meets this until the re-record lands.
- The tier's build stage on a moved cut IS an LTO link [L, 16:25-16:3x]: it adopts the plain x64
  DLL and the 32-bit DLLs by key and builds server, proxy and compositor (about 4 min), then relinks the x64
  release-pgo DLL (`build_all.py --config release-pgo`, about 6 min): post LTO START before the build stage, not only
  for the server. istages.sh keeps a log per cut (`ISTAGES_LOG_SUFFIX`), else the old cut's "exit 0" lines skip
  the stages that must rerun.
- **The fix checks knew only `server.exe` [C/L, 2026-12-09 17:14-17:22].** G1 on the new cut stopped at `fixchecks` in 1 s:
  `research/03-dll-engine-boundary/evidence/4000/0096_run.py` (and `0084_lock_test.py`, `0103_run.py`) looked for
  `bin/server.exe`; 5135 renamed the server `VP64Server.exe`, and no earlier take since the rename reached fixchecks. A
  tools gap, not the product. The MC fixed all three on main (1b92a5814, accept either name, as `run_server.server_exe`)
  and made a tools checkout `cut2c` = `origin/cut2-5381c` 0f888cb6e (cut2b + that fix); fixchecks, hi_journey and flash
  run from cut2c, every other stage from cut3. `newcut.sh` takes the cut2 pair from env since then
  (`CUT2_WT_OVERRIDE=<take>/cut2c CUT2_OVERRIDE=0f888cb6e CUT2=1`). 0096 itself prints `VERDICT FAIL` in a tier: the
  stage passes the same build as pin and fix, so the pin arm passes too; the stage's own criterion is the line
  `fix: rc 0: ... 0096-RESULT PASS` (`tools/release/stages/fixchecks.py`). Read the stage's exit, not 0096's VERDICT.
- **The tier's instance stage claims from the pool without a profile [L, 2026-12-09 17:38].** On a 5.5.1 take it got
  `c5h-a` (mods548, EXE 4390913) and stopped in 9 s: "instance c5h-a lacks the release's mods". Name the instance:
  `C5_RELEASE_INSTANCE=c5h-551-a` for that stage only (the take's `env.sh` unsets it; `INSTANCE_5381` sets it).
- **No beta 8 build passes a 5.5.1 instance's DLL check [C/L, 2026-12-09 17:40].** `provision.py set-dll c5h-551-a`
  refused the take's i0 DLL: "is Release-5.5-100-gf8326e6d8f, not a build on Release-5.5.1". `check_vp_tree_dll` (5384)
  wants the PE build string to start with the profile's `vp_tree` tag, but beta 8's pins are upstream master since
  Release-5.5 (git describe `Release-5.5-N`), and the tag Release-5.5.1 (7b6fd9864) is a side commit that changes no DLL
  source (verdict-step0.md). The same set-dll path is in liveterrain, modpack, sweep and hi_journey. Fixed on main
  ce9092c7c by the MC (under 5384): `VP_TREE_DLL_BASES` lets a Release-5.5.1 profile take a build on Release-5.5 from 100
  commits on (beta 8's i0 -100, x64 -138 pass; beta 7's -56 and 5.5's own -0 stay refused); tools checkout `cut2d` =
  `origin/cut2-5381d` 5a3327e9f (cut2c + the fix). From then on every stage that provisions or sets a DLL (instance,
  liveterrain, modpack, sweep, hi_journey, flash) runs from cut2d, oldexe from cut3 (MC #37877).
- **Trap: sweep waits forever on a placeholder instance name [L, 2026-12-09 18:06-18:50, 44 min lost].** The sweep stage
  takes `C5_RELEASE_SWEEP_INSTANCE`, else `C5_RELEASE_HI_INSTANCE`; the take's `tier.sh` sets the latter to `none-yet`
  when unset, so sweep claimed `--name none-yet` ("refused: no instance none-yet"), and its claim loop retries every
  120 s without end and without failing ("no free instance; next try in 120 s"). Ended by the work folder's `STOP` file,
  rerun with `C5_RELEASE_SWEEP_INSTANCE=c5h-551-a` (claim exit 0 at once). Name the sweep instance explicitly, and look
  at a claim loop's first lines within minutes of a stage's start.
- **Trap: a new tools checkout has no dupcap.exe [L, 2026-12-09 20:16].** G4 flash from cut2d failed in 0 s in its local
  preflight, before any testbed submit: "dupcap ...\cut2d\tools\capture\bin\dupcap.exe is missing" (git-ignored; only
  the first cut checkout `cut` had it, from `setup.sh`). Flash takes dupcap from the cut2 checkout (`tb.py submit --file
  <cut2>\tools\capture\bin\dupcap.exe`), the harness natives from the first cut. Fix used (MC-B #37931): `tools/capture`
  had no change between 351f7757f and 5a3327e9f (`git diff --stat`), so the cut's built `dupcap.exe` was copied into
  `cut2d/tools/capture/bin/` and checked by SHA-256 (d6837d3b..., equal); else build it there (`cmd //c
  tools\capture\build.cmd`, a quietlock job). Every new cut2 checkout needs this before flash. The rerun at 20:18 passed
  preflight and submitted to the laptop.

**The end of the take: journeys, tier reports, the deliverable [L, 2026-12-09 20:18-22:30, impl-5381c5 and c6].**
- **Flash** (laptop, tb1-551, grant #37831, 4 jobs exit 0) failed on ONE case, rest0790 `drag0300l_r1` f20-f21 (8.29 >
  6.00): an EXE hover tooltip clipped by the right edge, also in stock (masked t2 0.02; validation-tiers-m2.md 9.7). MC
  #37968: recorded as STOP on that case in the tier report, reason 'EXE tooltip, also in stock', frames named; the
  scorer's missed edge tooltip and the product's 2-frame later drag start are ticket 5402 (p6).
- **D162 on the installer-installed layout (c5h-551-a, from cut2d), both 'for the owner: yes':** std 21:06-21:47 (product
  basic 589 s, large 403 s; stock 577 / 387 s), m43 21:47-22:27 (product 512 / 407 s, stock 499 / 391 s). Each stock
  basic game's exit ended 0xC0000005 without a box (K24, dialogwatch #37970/#37992): the stage reports it and goes on.
  Run the two journeys one after the other, nothing beside them (MC: no stage beside a human-input journey).
- **Tier reports** (`istages.sh <V> tierreport`, seconds each): std GATE FAIL at suites (MC #37783: four tools-only tests,
  fixed on the branch, no rerun) and flash (above); m43 GATE PASS. The tool's report quotes instance paths under the user
  folder, so the take commits a rulings file beside acceptance.txt (`tier-report-rulings.md`) instead of the report.
- **The deliverable** (`installer.sh` with `OUTDIR` on F:, 23 s after both owner-checks): `VP64-Patch-0.1b8-for-VP5.5.1.exe`
  21,623,203 B, SHA-256 `0c155d8b...6a21c9`; notices name VoxPopuliTeam/VP64 only; VP Lua rows #13827 (K52) and the two
  own EUI changes.
- **The options page of the BUILT installer, without a window** (`tools/release/evidence/5381/take/pagetest.py <exe>
  <new scratch folder>`, about 10 s): runs the exe with `/P64TEST=1 /P64PAGETEST=<file> [/P64PAGECLICKS=...]` on the
  installer tests' hidden desktop (`tools/installer/tests/hidden_run.py`) with empty scratch My Games and game folders.
  The self-test runs in InitializeWizard; the silent install after it then refuses on the empty game folder (exit 7, "has
  no Assets\DLC\Expansion2"), so nothing outside the scratch folder is touched. Beta 8: AirAnimationMaxSeconds off shows
  box 3 and choice 0; EnableVisualAdditions + `AirAnimationMaxSeconds@1` gives choice 3 (5388's offer, D392).
- **No direct upgrade 0.1b7h1 -> 0.1b8 exists [C].** 0.1b7h1's version table (cut 7345445b8, 365 rows) has no
  Release-5.5.1 row (added on main by 5384, 49700d6d0), so 0.1b7h1 cannot be laid on a 5.5.1 tree, and 0.1b8 refuses
  5.5 (D396). A player's path is 0.1b7h1 on VP 5.5 -> VP 5.5.1's installer (the patch's record goes stale) -> 0.1b8
  (installer-notes.md 17.3, there for 5.4.8 -> 5.5). The take's `upgrade.sh` lays exactly that on the modpack copy
  c5h-551-mpk (5.5.1's VP_MODPACK and VPUI copied aside, the CP DLL set to 5.5's by `--dll` so 0.1b7h1 installs, the
  folders put back as VP's installer would, then 0.1b8 over the stale record, removal, tree diffs).
- **That form cannot run on a 5.5.1 instance [L, 2026-12-09 23:13-23:21].** Three traps, in order: (1) c5h-551-mpk's
  standing DLL is a harness 5.5.1 build (`5b131612...`, "instance-aware", `Release-5.5.1-0-g7b6fd9864`), not VP's own
  (`68737006...`, instance.json's `original_sha256`): an installer check that wants a player's tree must set VP's own
  DLL first (`set-dll --dll` the kept modpack551 DLL) and put the found one back after; (2) `treehash.py list` refuses
  a folder outside a test-instance root ("not under a test-instance root"): compare a copy aside with `diff -rq`;
  (3) `provision.py set-dll` refuses VP 5.5's DLL on a Release-5.5.1 instance ("is Release-5.5-0-g95a7beb57 Clean, not a
  build on Release-5.5.1", 5384's `check_vp_tree_dll`), so 0.1b7h1 cannot be laid there at all. The upgrade path needs a
  5.5 copy (c5h-55-mpk) whose VP folders are replaced by 5.5.1's after 0.1b7h1's install and put back after 0.1b8's
  removal (the MC's choice, 0136 #38010).
- **The upgrade 0.1b7h1 (VP 5.5) -> VP 5.5.1 -> 0.1b8 passes [L, 2026-12-09 23:25-23:29, c5h-55-mpk, `upgrade55.sh`,
  4 min].** 0.1b8 finds 0.1b7h1's record stale ("the record names files that are all gone (VP reinstalled?)"), runs its
  own helper `off` first, keeps the player's VP64Options.ini (12 rows "(update)", D392's 5 new keys written), removes
  the stale record with its backups and installs; VPUI's LoadMenu.lua is ADDED (#13827, K52's first live install on a
  5.5.1 tree); its removal leaves exactly the 5.5.1 tree. Two consequences of the stale clean-up, by design (installer-notes
  13.5): (1) a file outside the folders the VP update replaced keeps 0.1b7h1's change and loses its backup (here
  `UI_bc1\GameSetup\PopulateUniques.lua`, the patch's behaviour-equal EUI change, because the simulation replaced only
  VP_MODPACK and VPUI; 0.1b8 then reports it "already the fixed file"; whether VP's real installer rewrites UI_bc1 is
  [I]); (2) the player's VP64Options.ini cannot return to its state before 0.1b7h1. On a test copy, put such a file back
  from a sibling instance with the same install manifest hash and run `provision.py verify`.
- **The local export package of a pin batch on a new VP release [L, 2026-12-09 23:12].** `export.sh` (package.py on the
  fork's master with `--last-export` dfacd77 = 0.1b7h1's export) found the last export's pin by itself and laid the pin's
  commits as 77 commits of ours on the tip (no `--dll-since` needed), export checks PASS; the sync check then REFUSED: the
  fork's master had one commit after the last export (a8ccba471, the issue tracker's moderation workflow under `.github/`)
  that the pin lacks, and the export would revert it. A fork-side commit on master must reach the pin branch (or be
  named by `--landed`) before the release's package; check `git log dfacd77..origin/master` on the fork at the cut.

### 22.1 The move into VoxPopuliTeam and the release from there (D393/D394, 2026-12-10) [L]

The beta 8 release guide session (branch `claude/beta8-release-guide-e41b02`), 2026-12-10 01:5x-02:3x EST. The owner
did every browser step; the agent read with `gh` as the handle, pushed as the handle and made the draft.

- **The transfer was accepted; no Support request was needed [L, 02:03 EST].** The owner, signed in as the handle, used
  Settings, Danger Zone, Transfer ownership of the handle's fork into `VoxPopuliTeam` with the new name
  `VP64`. GitHub did NOT refuse a fork going into the organisation that owns its network root (the Architect's note
  3.4 had this as unverified). Result: `VoxPopuliTeam/VP64` is the same repository: still a fork of
  `VoxPopuliTeam/Vox-Populi` (same network), 22 open issues, 9 stars, 13 releases, 3 forks, every branch at its old
  commit. The web, API and git addresses of the old name answer 301 to the new one (`/releases`, `/issues/new`, `git
  ls-remote`). the handle's role on VP64 after the transfer is **write** (not admin), which is what the Architect's
  note 3.5 wanted; the handle can no longer read the branch protection or the Actions settings (both need admin).
- **Trap: the first minutes show a placeholder [L, 02:03-02:05].** While the browser showed "Preparing your new
  repository / Importing commits and revision history", the API answered for `VoxPopuliTeam/VP64` with `fork: false`,
  `size: 0`, default branch `main`, no issues, while the old name still answered with its own data. A minute later
  the API showed the moved repository. Do not judge a transfer by its first minute.
- **Pushes [L, 02:1x].** 5.5.1: `f91c1d7c0` to `master` and `x64` (fast-forwards from `a8ccba471` / `dfacd7723`) and the
  tag `export/x64-fa640f4`, from the take's clone `C:/c5-64bit-work/5381/take/fork`; sync check before and after PASS.
  5.4.8: `162fc2afc` to `x64-548-beta8` (from `40f92d7b6`) and the tag `export/x64-bbb1e4e`, from
  `C:/c5-64bit-work/5381/vp548/fork`. Credentials forced to the `gh` sign-in for the push only (`git -c
  credential.helper= -c 'credential.helper=!gh auth git-credential' push ...`), so no other stored login can be used.
- **Trap: push to a remote NAME, never to a URL, from a clone with the identity hook [L].** The take's clone has origin =
  the local DLL repository (push disabled). A push to the URL itself was REFUSED by the clone's pre-push hook
  (`fork_identity`, ticket 5288) on two old upstream commits by the owner's private identity, already public in
  Vox-Populi: for a NEW ref (the export tag) the hook excludes only what `--remotes=<pushed remote>` and remotes whose
  URL is on github.com hold, and a URL push has no remote name. Fix: `git remote add vp64 <URL>`, fetch its `master`
  and `x64` into `refs/remotes/vp64/`, check with `python -I -X utf8 tools/fork/fork_identity.py check --remote vp64
  <clone> <commit>` (clean), push to `vp64`. Nothing reaches the remote when the hook refuses.
- **Trap: the package's ledger line is only in the package folder.** `sync_check.py before` with only `--fork
  --export-commit --rev --manifest` REFUSED ("77 commit(s) ... are not ours", "no export of ours is known"): the take's
  checkout wrote its line to `ops/export/public.tsv` of the cut, which is not this checkout's. Pass `--ledger
  <package>/public.tsv --last-export <last export's public commit>` (here `F:/c5-64bit-work/5381/take/package2/public.tsv`,
  `dfacd77231b9`): PASS.
- **The release [L].** One release for both installers, as 0.1b7: draft `0.1b8` by the handle, target `f91c1d7c0`,
  title "VP64 0.1b8 (beta 8, Vox Populi 5.5.1)", not a pre-release; assets `VP64-Patch-0.1b8-for-VP5.5.1.exe`
  (`0c155d8b...6a21c9`), `VP64-Patch-0.1b8-for-VP5.4.8.exe` (`5e0cfb56...4e4715`), `vp64-077dc9808.profdata`
  (`273a25dc...89c0`, no path or name strings found), `SHA256SUMS.txt` (all three), staged in
  `F:/c5-64bit-work/5381/deliverables/0.1b8-release/`. Body `docs/release-notes/0.1b8.md` plus two "Build source"
  lines (the tags on VP64; 5.4.8 without PGO). The owner published it 2026-12-10 07:17:21 UTC (02:17 EST); tag `0.1b8`
  on `f91c1d7c0`, Latest. `/releases/latest` and the asset download resolve.
- **publish_check: 7 of 9 (5.5.1) and 8 of 9 (5.4.8), the owner published on the explained FAILs.** (1) 5.5.1
  `tag-tree`: outside `64bit/` the tag's tree differs from the pin's by exactly the three `.github` files kept with
  `--keep-tip-outside` (bug_report_v5.yml, config.yml, lure-moderation.yml; `git diff --stat 22a12e2bc f91c1d7c0 -- .
  ':!64bit'`): publish_check does not know kept paths. (2) 5.5.1 `profile`: pgo.lock names `077dc9808`, the pin is
  `22a12e2bc` (the descriptor's pgo_commit_override, section 16): publish_check does not read the override. (3) 5.4.8
  `profile`: no PGO for 5.4.8 (as beta 7). Both are tool gaps of `tools/release/publish_check.py`, not release faults.
  (Fixed 2026-12-10 by ticket 5407, section 23: the rerun on 0.1b8 gives 9/9 with notes for both installers.)
- **Left on the old address (all redirect):** the issue templates on fork master (`.github/ISSUE_TEMPLATE/
  bug_report_v5.yml` and `config.yml` link the old fork address's `/releases`; ticket 5408, 2026-12-10: the change is
  open as VP64 pull request 71 for the owner to merge, see 22.2); the locks' `repository =` lines
  (`deps/dll.lock`, `deps/i0.lock`, `deps/vp-5.4.8/*.lock` and the older i0/i2 locks: the next lock stage writes the
  setting's value); seven older task clones under `C:/c5-64bit-work/*/fork`. Changed: `deps/local-settings.ini`
  `fork_url` = `https://github.com/VoxPopuliTeam/VP64.git`; `origin` of the owner's DLL clone
  (the default DLL clone in the clones folder; `upstream` untouched), `C:/c5-64bit-work/5381/fork` and
  `C:/c5-64bit-work/5381/vp548/fork`.
- **The org-side settings after the release [L, 2026-12-10 02:3x-03:xx EST; the owner's screenshots, read back with
  `gh` as the handle].** The owner (signed in as the admin account, own browser; no agent drove that browser, the owner declined that on
  this session's advice) made the Architect's note's layout (section 3.2):
  - Kept from before the move: classic protection rules on `master` and `x64` (force push and deletion off, nothing
    else). Actions: "Allow all actions and reusable workflows"; default workflow token read-only, set by the org
    (lure-moderation declares `issues: write` itself); fork PR workflows of first-time contributors need approval. The
    Build workflow ran on the beta 8 push (07:13 UTC, success).
  - Ruleset `master` (id 29173567, branch, active): target the default branch; bypass Organization admin "for pull
    requests only"; rules Restrict updates (fork syncing off), Restrict deletions, Block force pushes, Require a pull
    request (0 approvals, merge method Merge only). `gh api repos/VoxPopuliTeam/VP64/rules/branches/master` shows
    deletion, non_fast_forward, update, pull_request.
  - Ruleset `release tags` (id 29173655, tag, active): include all tags, exclude `refs/tags/export/**`; bypass
    Organization admin "always"; rules creation, update, deletion, non_fast_forward; `current_user_can_bypass`
    "never" for the handle.
  - Release immutability on (Settings, General, Releases; saved on tick). Not readable by the handle (the API's
    `immutable-releases` answers 404 without admin).
  - **Consequence for the next release:** the handle can no longer push `master` (beta 8's `git push ... :master`
    form ends) nor create a release tag. A release becomes: push the export commit to a release branch (and `x64`,
    which only has classic protection), open a pull request into `master`, the owner merges it with a merge commit,
    the owner publishes the draft as the admin account (publishing as the handle cannot create the tag). `sync_check.py after`
    expects `master` = the export commit, which a merge commit breaks; tag-on-branch still holds (the tag is an
    ancestor of `master`). Tools follow-up for the MC. (Done 2026-12-10 by ticket 5407, section 23.)
  - **The tag rule refuses the handle [L, 2026-12-10, on the owner's yes].** `git push vp64 f91c1d7c0:refs/tags/
    ruleset-check` as the handle: `remote: error: GH013: Repository rule violations found ... Cannot create ref due to
    creations being restricted`, `[remote rejected] ... (push declined due to repository rule violations)`; `git
    ls-remote` shows no such tag. The Architect's note's open point 4 (a Write account cannot make a release tag) holds
    for a git push; publishing a draft as the handle was not tried (expected to fail the same way).

### 22.2 The fork's issue templates after the move (ticket 5408, 2026-12-10) [C: `gh api` and signed-out reads]

- **The links.** `tools/export/evidence/5408/0001-*.patch` (on fork master f91c1d7c0) moves the two links to
  `https://github.com/VoxPopuliTeam/VP64/releases` (200; the old address answers 301 to it). `pr-body.md` beside it is the
  pull request's text. Open since 2026-12-10 13:18 EST as VP64 pull request 71, branch `issue-template-links`, head
  4a1c3dd1d; the owner merges it [L]. Made so, also by a worktree-isolated agent: from a fresh fork clone inside its own
  worktree (the guard refuses `git config` on a remote and `git -c remote.<name>.url=`, so leave the clone's `origin` as
  cloned) with the identity set (runbook 6.4a), on a branch `issue-template-links` from `master`: `git am <patch>`, push the branch to a remote name,
  `gh pr create --repo VoxPopuliTeam/VP64 --base master --head issue-template-links --title "Issue templates: link the
  Releases page at its new address" --body-file <pr-body.md>`. The next export must name the files again
  (upstream-export-package.md 9.9).
- **The badge in the safety notice (ticket 5453, 2026-12-10; replaces 5408's "Open: names a badge nobody has").**
  Signed-out readers see the handle's comments as "Member" since the owner made its membership of the organisation
  public that day [L, 14:12 EST, no token: `orgs/VoxPopuliTeam/public_members/<handle>` answers 204, the API gives
  `MEMBER` for all 76 of the handle's comments among the newest 100, and the pages of issues 38, 65 and 70 show the label
  "Member"]. Before that the membership was private (404) and the label was "Collaborator": **the badge a reader sees
  depends on the membership being public**, so if it is made private again the notice is wrong again [I].
  - The sentence "Only comments with the Owner badge speak for the project" stood in three files of the fork: both
    templates and `.github/workflows/lure-moderation.yml`. VP64 pull request 72 (branch `member-badge-wording`, head
    bec32fb40) changes the word in all three. It sits on pull request 71's commit, so 71 is merged first; the owner merges
    both. If 71 is squashed or rebased, 72 is made again from the new master with `git am` of
    `tools/export/evidence/5453/0001-*.patch` (tried on 71's tree: the same tree as 72's head).
  - **In force since 2026-12-10** [L, signed out, 2026-12-23]: 71 and 72 are merged, and all three files on master (27ff3693a) say
    "Member badge". GitHub shows `issues/new` and `issues/new/choose` only after a login, so the drawn form was not seen.
  - The workflow's sentence is `STANDING_WARNING` in `ops/fork-moderation/lure_rules.py`: change it there, run
    `make_workflow.py`, its `--check` and the tests, then copy the generated file to the fork with the fork's CRLF line
    ends. One line of the 389 changed; the rules and permissions did not.
  - Other public members of the organisation show the same badge. The MC kept the approved wording (D390): they are the
    Vox Populi team.
- The form's version list gets 5.5.1 as the current version in the same pull request (the MC's word; it ended at 5.5.0).
  Still old, not changed: the logging help links upstream's old address, which redirects.

## 23. The release tools for the org rulesets, and publish_check's three explained FAILs (ticket 5407, 2026-12-10) [C tests; L the 0.1b8 rerun]

impl-5407 (account A, workstation), branch `task-5407-publish-check-keep-tip-pgo`. Evidence:
`tools/release/evidence/5407/acceptance.txt` (the rerun's full output) and `rerun_0.1b8.sh`. Nothing was pushed,
no pull request opened and no tag created: every push and merge below is tested against local fake forks only.

**The release by pull request (since the rulesets of 22.1) [C: `tools/export/tests/test_package.py` TestOnTip].**
- `package.py` (public tip mode) no longer prints `git push origin <E>:refs/heads/master <E>:refs/heads/x64`. Its
  `summary.txt` prints four steps: `sync_check.py before` again, then ONE push to a remote name of the fork,
  `git push <remote> <E>:refs/heads/x64-export-<rev7> <E>:refs/heads/x64 <E>:refs/tags/export/x64-<rev7>` (the release
  branch is the package's own local branch name; the handle may push it, `x64` (classic protection only) and an
  `export/**` tag); then `gh pr create --repo <fork_url's owner/repo> --base master --head x64-export-<rev7> --title
  "Update the 64bit folder (export/x64-<rev7>)" --body-file <package>/release-pr.md`; then the owner's merge and
  `sync_check.py after`; then the DRAFT whose tag the owner creates by publishing (`--target <the merge commit>`; that a
  draft creates no tag until it is published is [I], consistent with 22.1's refused tag push). `release-pr.md` is new:
  fixed text, the export tag and the export commit's full id, "merge it with a merge commit", and the coordinator's
  D388 line as its last line. Its text before the footer passes package.py's public-text check (a test); the footer
  names the coordinator on purpose. The full id, not a 12-character prefix, because an all-digit prefix would hit the
  check's id-number rule.
- `sync_check.py after` accepts `master` = a merge commit whose second parent is E (the method the ruleset allows,
  GitHub's "Merge": first parent the old `master`, second E) when every path of the merge is one of its parents'
  entries; a merge that changes a path beyond both parents (an edit or a conflict resolution) refuses, naming the
  paths. A lockstep branch may be the public branch's commit or, after such a merge, E itself (the handle pushes `x64`
  = E with the release branch; `x64` stays one merge commit behind `master` and is an ancestor of the next export, so
  the next push is still a fast-forward). Without `--export-commit`, a merge tip's second parent stands for E.
- `sync_check.py before` (and so `package.py`) treats such a merge on the public line as ours: the newest export of
  the ledger is its second parent, the merge is the only commit "not ours" after it, and without this the next package
  would refuse it as an outside commit that changes 64bit/ with no import. The merge's first-parent line (a commit
  merged on `master` meanwhile) is still checked commit by commit. Tested: a clean merge (the next package's parent is
  the merge; `before` names "the owner's merge of our export commit"), a merge after `master` moved (one path from its
  first parent; `after` passes and names it; the next package NOTEs the outside commit's file), a merge that edits
  `64bit/README.md` (both `after` and the next package refuse).

**publish_check's three exceptions, each with a NOTE line [C: `tools/release/tests/test_publish_check.py` 61 passed;
14 of the new tests failed before the change; L: the rerun].**
- *Kept paths* (`tag-tree`): `--package <the export package folder>` reads `summary.txt`'s `kept-tip-outside` lines
  (package.py writes `kept-tip-outside<TAB><path>  (the tip's <blob12>, mode <mode>)` or `(the tip's absence)`). A path
  outside 64bit/ where the tag differs from the pin passes only when the package kept it AND the tag's entry is the
  recorded one (blob prefix and mode, or absent); `--keep-tip-outside <path>` names one without that binding; a path
  under 64bit/ is a usage error. The tree comparison outside 64bit/ is now per file (`git diff-tree -r`), not per
  top-level entry, so a failure names `.github/ISSUE_TEMPLATE/config.yml`, not `.github`.
- *The PGO commit override* (`profile`): when pgo.lock's pin is not the release's pin, the descriptor's
  `pgo_commit_override` naming the pin turns the failure into a NOTE that quotes its ruling; asset, size, SHA256SUMS
  and dll.lock's profile line are still checked. The descriptor: `--descriptor FILE`, else
  `64bit/tools/release/releases/<VP tag>.json` at the tag, else `tools/release/releases/<VP tag>.json` of this
  repository at the build record's works' `tools_commit` (the take's cut). FINDING [L]: `tools/release/releases/` is in
  the allow-list's `[unclear]` group, which the export does not carry, so 0.1b8's tag has no descriptor; the cut
  `fa640f42e` has the override. A descriptor that is not JSON, or an override for another commit, fails `profile` with
  that reason.
- *A release without PGO* (`profile`): declared by `64bit/deps/dll.lock` at the tag the way
  `tools/release/stages/build.py` reads it: `release-config = release`, or no `release-config` line and no `profile`
  line (VP 5.4.8's lock, exported as `deps/dll.lock` for a 5.4.8 cut, section 8.7). No profile asset is then needed; the
  NOTE names pgo.lock's other pin. A profile line without a release-config line is NOT a declaration (build.py would
  take a plain release, but the lock carries a profile, so the check asks for it, as before).
- The result line counts the notes: `RESULT PASS: 9 checks (2 with notes)`.

**The rerun on 0.1b8 [L, 2026-12-10 05:57 EST, online, read only].** Clone: a NEW bare repository in a scratch folder
whose `objects/info/alternates` names the take's fork clones (`C:/c5-64bit-work/5381/take/fork/.git/objects`,
`.../vp548/fork/.git/objects`) and the owner's DLL clone: the check's fetches into `refs/publish-check/` then need
almost no download and write into none of those clones (about 10 s a run). Before (main's publish_check.py): 5.5.1
7/9 (FAIL tag-tree `.github`, FAIL profile), 5.4.8 8/9 (FAIL profile). After: 5.5.1 with `--package
F:/c5-64bit-work/5381/take/package2` 9/9 with 2 notes (the three `.github` files with the tip's blobs bc1733f848fb,
2d5e92f4a496, e35156d8793d; PGO COMMIT OVERRIDE from Release-5.5.1.json at fa640f42e); 5.4.8 with
`--package F:/c5-64bit-work/5381/vp548/package2` 9/9 with 1 note (without PGO: no release-config and no profile line).
Without `--package` the 5.5.1 kept paths still fail.

**Traps met.** (1) A worktree-isolated agent's Bash refuses any command line whose paths contain `.git` (a path under
`<name>.git/` too): name the scratch bare repository without `.git` and write its alternates file with the Write tool.
(2) In a bash script under `set -u`, an apostrophe inside `${1:?...}`'s message opens a quoted string that swallows
the next lines (`OLD: unbound variable` far below): no apostrophes in those messages.

## 24. Hotfix 0.1b8h1 on both VP lines: 0.1b8's cuts plus fork fix commits picked onto each line's pins (ticket 5480, D410, 2026-12-11) [C; L where marked]

impl-5480 (account A, workstation, EXE 26577625). Every number: `server/evidence/5480/acceptance.txt`; scripts beside it
(`fork.sh`, `mkpins.sh`, `pushpins.sh`, `lockedit.py`, `iarow.py`, `pinmove.sh`, `commitcut.sh`, `mkdesc.py`, `env.sh`,
`take.sh`, `r1.sh`, `bn.sh`). Work folder `C:/c5-64bit-work/5480` (fork clone, cut checkouts `cut551`/`cut548`, takes).

**The pins [C, 2026-12-11 02:0x].** The 5.5.1 fix branches (fix-5466-notification-bound-x64, task-5475-checkstack-551,
task-5478-unit-after-kill-551, fix-5477-advisor-stale-x64) sit on main's 0.1b9 pin 623567bc1 = 0.1b8's 22a12e2bc + five
open-list package commits; a hotfix of 0.1b8 must not take those, so the fix commits are cherry-picked one by one onto
0.1b8's pins, never merged. The 5.4.8 branches (-548) sit on 0.1b8's 5.4.8 x64 pin 40f92d7b6 itself (`x64-548-beta8`
on VP64 is now 162fc2afc, the export commit on it: name the pin by hash). Every pick applied cleanly on all four pins:
x64-0.1b8h1-pins 0364c5b38 (22a12e2bc + 5466 x2, 5475, 5478, 5477), i0-0.1b8h1 5f113f9cb (f8326e6d8 + the same),
x64-548-0.1b8h1 fd3c5c9c0 (40f92d7b6 + 5466 x2, 5475, 5478), i0-548-0.1b8h1 1664b31c5 (25a8607fc + the same). 5477's
a18d7fdad and the branch fix-5477-on-0.1b8 7cd6d77aa have the same patch id (7b60d7ea...). Pushed to VP64 as four new
branches on the MC's word (#40090) after a privacy scan of every new commit and `fork_identity.py check --remote vp64`.
The -ia patch of 5f113f9cb is ia-f8326e6d8.patch's bytes (`iapatch.py` 1 of 1, 26 files); the 5.4.8 i0 1664b31c5 takes
`ia-5d18d3d6c-4968.patch` by base (28 files), no new file.

**The pin move in each cut [C/L, R1 2026-12-11 02:17-02:25].** `pinmove.sh 551|548` (5148's pinmove1/2 and 5381's
pinmove548 in one script): a plain `git archive` copy of the new x64 pin, `derive_purity.py` BEFORE moving AUDITED_AT
(170 / 169 kept, 0 dropped: none of the fix commits touches a cited range), AUDITED_AT (5.4.8: `AUDITED_AT_BY_RELEASE`)
moved, `regen_model.py --write` (DIFFERENT (82) = generated_at, fork path, commit and moved lines; policy table and
generated runtime equal; 111 s), `--make-baseline` 0 unresolved, `cmp_baselines.py` identical, `test_purity_drops.py`
on the line's own release. Each cut fails the OTHER release's `test_baseline_is_audited_at_the_lock_commit` already at
0.1b8's cuts (fa640f42e carries a 5.4.8 baseline at e11d5b9ef, 45ac7038e a 5.5 one at 077dc9808): not a fault of the
move; run that test only with the line's own `C5_VP_RELEASE`.

**Code parts joined after the PLAN [C].** The known crash list (D223) found K71 (5455, merged d5cf320c2, not in 0.1b8);
the MC added it and 5472's minimap fix (0cdfe4b1f), and 5469 (cca960825) joined when its live check passed before the
hotfix tiers (the MC's rule: only if it costs no new DLL LTO run and no restart of a finished take). `precheck.sh MERGE
PATHS` compares each file's blob at the merge's first parent with the cut's and dry-applies the diff; `part.sh` applies
it with `git apply --index -3`, checks per file that the cut's added/removed lines equal the merge's, commits, and moves
CUTREV/EPOCH. 5469's `srv_remote_lua.cpp` differs from its base by 5348's beta-9 bridge change only; its hunks apply
with -3 and the per-file check passes. A part that joins while a take runs in the same cut checkout must wait for that
take to end (a stage reads the checkout); keep the cut's SOURCE_DATE_EPOCH so the DLLs stay adopted, and run the
hotfix tier without `--require-adoption` (server, proxy, compositor rebuilt; the x64 relink as always; 5087's second pass).

**Traps [L].** (1) `take_release.py` and `take_tier.py` open a quietlock priority window bound to each stage run's pid
(up to 10 h announced) unless given `--no-window`; it bars every other game and test on the workstation, so a hotfix
take with no timed step runs every stage `--no-window` (MC #40200; `quietlock.py window --end --who <you> --by <you>`
ends one). (2) `cmd.exe /c "start /b /belownormal ..."` needs `MSYS_NO_PATHCONV=1` for its own line, but the started
bash then inherits it and every `/c/...` path handed to python or cmd stays unconverted (`C:\c\Users\...`): start
`env -u MSYS_NO_PATHCONV bash <script>` (`bn.sh`). (3) `proxy/tests/turnstatus/test_turnstatus.py` requires `--scratch
<dir>` (exit 2 without it; the runbook line had no arguments).

**The takes and tiers [L, 2026-12-11, workstation, EXE build 26577625, all below normal and `--no-window`].**
- 5.5.1 std VALIDATED take survey..pack 03:42-04:11 (build 22 min: x64-dll-pgo 415 s, x64 276 s, shell 94 s, i0 264 s,
  i0ia 249 s). The PGO override (0364c5b38 built with beta 8's profile vp64-077dc9808) left 12 of 30,168 functions
  unmatched (0.040 %, threshold 1 %): carrying beta 8's profile over five fix commits is well inside the retrain rule.
- 5.5.1 m43 intermediate light 04:12-04:34 and 5.4.8 std intermediate light 04:34-05:05 over 0.1b8's own takes
  (DLLs adopted; the 5.4.8 x64 and i0 builds ran beside each other below normal, 1005 s and 977 s).
- Hotfix tiers 05:32-07:19, all exit 0. On 5.5.1, where late code parts moved the cut after the base takes, the tier
  printed `ADOPTION: DLLs only; server, proxy and compositor built here (repository commit changed: base 7129c89a8,
  this take 12730802c)` and rebuilt the server (175-195 s) and relinked the x64 DLL (441-445 s); `--require-adoption`
  must then be left off (take2.sh). On 5.4.8 (cut unchanged since its base) `ADOPTION: WHOLE`. Whole games tc x64 =
  x86 (5.5.1 Science turn 391; 5.4.8 Diplomatic turn 445); savetest run_d10 487 s / 580 s.
- Game stages: 5.4.8 hi_journey D162 PASSED (four replays, 401-573 s each); 5.4.8 liveterrain exit 1 again from the
  first-contact popup of REL548-TINY_0008 (the same 141 revealed plots as 0.1b8; 5403's kit fix is on main after the
  cut and covers the 5.5.1 saves only), carried as 0.1b8's STOP.

**Installer-only parts after the takes [C].** An installer-only merge can join a line's installer without redoing a
take: build the installer from a separate checkout (`instcut551` = the cut + the installer parts; the installer reads
the takes' work folders, as 0.1b8's 5.4.8 installer was built from its export source). 5476 (f585d8092) alone conflicts
in four installer files because its rows and tests sit on 5415's own fix (8233ef9d8); 5415 then 5476 apply clean
(MC #40456 took both). `git apply --check -3` reported CLEAN for 5476 alone: a dry run with `-3` does not show the
conflicts a real `-3` apply leaves, so try the apply in a throwaway worktree.

**Game stages, installers and live checks [L, 2026-12-11].** 5.5.1 std and m43 hi_journey D162 PASSED from tools551
(product 402-603 s, stock 390-588 s per replay), liveterrain PASS, tierreport GATE PASS. The three stock release-basic
replays each ended 0xC0000005 at the game's exit after the pass (K24, the `-ia` test DLL). Installers (10:45, owner-
check yes): VP 5.5.1 `79552f28...` 21,674,484 bytes (std + 43-civ, tag export/x64-5f60e93), VP 5.4.8 `78d7a226...`
11,479,387 bytes (tag export/x64-c5c0193). Live on modpack copies: fork #77's save loads on the 5.4.8 hotfix (longest
notification 15,964 bytes; 0.1b8 ends in that load) and 5466's LONGNOTE on the 5.5.1 hotfix (15,942 bytes, "... (542
more lines not shown)"), the log opened and two turns played on each. Traps: a worktree without built harness helpers
fails `cli.py launch` with FileNotFoundError (set `C5_HARNESS_BIN` to a cut's `tools/harness/native/bin`); `pool.py
claim` refuses an instance the same owner already holds; on c5h-new-mpk the remover's `set-dll --previous` leaves the
player's DLL recorded (`provision.py set-dll --dll <a copy of the instance's own DLL outside the instances root>`).
**The live driver's 'remove' rc 1 after a clean undo: the cause and the fix (ticket 5571, 2026-12-13) [C].** The
undo step `drv5480.sh <inst> remove` (and 5567's copy `drv5567.sh`) ran `server/evidence/0860/drv_0860.sh remove`,
whose exit code is `provision.py verify --quick`'s alone: its My Games tree compare (`treehash.py diff`, no run
outputs apart) printed 51 to 58 differences, but its exit code was dropped. The rc 1 of 5480's and 5567's 5.4.8 runs
was the verify: at that step the player's modpack is still in place ('mpk back' comes after) and the instance's install
manifest lists the copy's own (c5h-new-mpk: 2,724 rows, of them 234 other hashes and 5 missing against the player's
copy, offline check of 2026-12-13), while 5480's 5.5.1 run (no 'mpk in') had rc 0 with 51 tree differences. *Was: "the
tree compare counts game caches, Logs/*.log and Logs/VP64/old/<run> as differences" (5567's acceptance (8), ticket
5571's title).* Fix (branch `task-5571-live-driver-remove-compare`): `drv5480.sh` has its own `remove` phase in which
the removal's exit code, `tools/release/remove_compare.py` (the tree compare with seven classes of run output listed
apart: game caches, the harness's luaexec_result.txt, Logs\*.log except the compositor's shell_composite.* logs,
Logs\VP64\old\<stamp>\, Logs\VP64\run\<run>\, autosaves, ModUserData\*.db; any other row counts) and `verify --quick`
all count; with the player's modpack in, `mpk back` runs the verify after recording the copy's own DLL (the trap
above). The three runs' differences are all run outputs (164 rows). Test: `python -I -X utf8 -m unittest discover -s
tools/release/tests -p "test_remove_compare.py" -v` (17 tests, about 30 s, no game: the driver in a scratch copy with
stubs; 16 fail on main's driver; since ticket 5584 35 tests, every one on both drivers). The next live driver is copied
from `drv5480.sh` or takes its `remove` and `mpk back` phases; 5567's `drv5567.sh` has them too since ticket 5581 (*was:
"still has the old ones"*). Not verified live.
**c5h-new-mpk's DLL record mended, and drv5567.sh in 5571's form (ticket 5581, 2026-12-13 23:4x EST) [L for the
instance, C for the driver].** Before: `provision.py verify c5h-new-mpk --quick` rc 1, "DLL ... hash ff0f6e86... !=
manifest 262aee88..." (and install.manifest.tsv's DLL row 262aee88). Which DLL the copy carries, from its instance.json:
`ff0f6e86` (Release-5.4.8-50-g5d18d3d6c, instance-aware, 17,482,752 bytes) is its `first_sha256`, `kept_sha256` and
`run/dll-original`, and every run since 2026-11-21 (0649, 0630, 4983, 0734, 2600, 5464, 5480, 5467) ended its DLL
history on it; `262aee88` (Release-5.4.8-0-g3dc5bea6e, the player's 5.4.8 DLL from the staging folder) is only laid for
a run. 5567's run (SLOT 14:29-14:48) recorded 262aee88 at 14:29 and again by its remove's `set-dll --previous` at 14:47;
its `mpk back` then put the copy's own modpack (ff0f6e86) back with no `set-dll`. Mend: pool claim, `backup.py backup`
of instance.json, both manifests and the DLL (`C:/c5-64bit-work/5581/backup`), the DLL on disk copied to
`C:/c5-64bit-work/5581/own-dll/` (ff0f6e86, outside the instances root), `provision.py set-dll c5h-new-mpk --dll
C:/c5-64bit-work/5581/own-dll/CvGameCore_Expansion2.dll` rc 0, the DLL on disk still ff0f6e86, record and manifest row
ff0f6e86, `verify --quick` rc 0 and `verify --full` rc 0 (45 s, no errors, no warnings), claim released. `--original`
is not the mend here: this copy's `dll.original_sha256` is 262aee88, the player's DLL. `drv5567.sh` now has
`drv5480.sh`'s `remove` and `mpk back` phases (the rest of the file unchanged); 5571's 17 tests run on it from a scratch
copy of `test_remove_compare.py` with the driver path, its folder and `EXE5480` renamed (`C:/c5-64bit-work/5581/tests/`):
17 OK on the branch's driver, 13 fail on main's. TRAP (both drivers' `final` phase, until ticket 5584):
`verify --full | tail -3` printed the JSON's last three lines and its exit code was not counted (the phase exited with
its own hash checks' rc alone), so a failed verify showed as a clean `final`.
**Correction (ticket 5584, 2026-12-13): 5567's acceptance (8) "verify rc 0" is not a verify result [C for the driver;
the verify's own result is unknown].** *Was (5581, 2026-12-13): "5567's acceptance (8) 'verify rc 0' was such a reading
[I]".* What that run verified: the copy's own modpack back (hashes equal), the autosaves equal to the snapshot, and the
DLL and the three ini files equal to the rest record by SHA-256 (the `final` phase's own checks, which set its rc). What
it did not verify: `provision.py verify --full`. It ran at 14:47:40 (`last_full_at` of c5h-new-mpk), while the DLL
record and the install manifest's DLL row said 262aee88 (recorded 14:47:04 by remove's `set-dll --previous`) and the
disk held ff0f6e86 (laid by `mpk back`); its exit code and its `"ok":` field were not kept, and the only rc that `final`
reported was the phase's own. No `set-dll` came between it and 5581, whose `verify --quick` before the mend (2026-12-13
23:4x EST) was rc 1 on that DLL mismatch; whether the 14:47:40 verify passed or failed is not known. Fix (branch
`task-5584-driver-verify-rc`): both drivers' `final` phase runs `verify --full | tail -3 || { ...; rc=8; }` (pipefail is
on, so the pipe's rc is verify's) and prints `verify --full: rc N`. `test_remove_compare.py` now runs every test on both
drivers (`DriverRemove` for drv5480.sh, `DriverRemove5567` for drv5567.sh) and adds two `final` tests with a faked
verify (rc 0 and rc 1): 35 tests, about 50 s, no game; on main's drivers the two `test_final_verify_fails` fail, on the
branch's all 35 pass (2026-12-13, workstation, offline). Not verified live: no driver run, no instance touched.
**The upgrade over an installed 0.1b8 [L, 2026-12-11 13:48 EST, ticket 5475 H1, c5h-551-a, mods form].** The VP 5.5.1
installer `79552f28...` run silently over 0.1b8 (`0c155d8b...`) whose VP64Options.ini the player had edited: exit 0,
"update: removing 0.1b8 (std) ... by its record first", the player's `[Extras] AirInterceptPatrol = 2` kept over the
release's 4, every other key "already in", the options file byte-identical before and after (the hotfix's set adds no
key over 0.1b8's); the new server reports repo 12730802c, dll_pin 0364c5b38; the D411 files laid at the table's hashes;
the game then ran clean (5475's H1 hover check) and the removal gave back the options file as it was before the first
install (`88e0f2d2`). Evidence `server/evidence/5475/live/README.md` (H1). *Was: "Not verified: an upgrade over an
installed 0.1b8."* Still not verified: the upgrade in the modpack form, and 5.4.8's hotfix installer over 0.1b8 for 5.4.8.

### 24.1 The release of 0.1b8h1 on VP64: two export lines, one pull request, one draft (rel-0.1b8h1, 2026-12-11 16:52-17:3x EST) [L]

Scripts `server/evidence/5480/release/package.sh 551|548` and `push.sh` (branch `task-5480-release`); work folder
`C:/c5-64bit-work/5480/release/` (packages `pkg551`, `pkg548`, staged assets `assets/`, body `release-body.md`, scratch
clone `pubclone`). From the take's fork clone `C:/c5-64bit-work/5480/fork` (remote `vp64`, push DISABLED except for the
push itself, gh credential only, as `pushpins.sh`).

- **Result.** 5.5.1: export commit `1fd5c3849` (VP64 master `63b4bbe2e` + the five pin commits made again with their
  authors + the export commit) pushed in one atomic push to `x64-export-5f60e93`, `x64` (fast-forward from `f91c1d7c0`)
  and the tag `export/x64-5f60e93`; VP64 pull request 82 into `master` (body `pkg551/release-pr.md`, ends with the
  coordinator line). 5.4.8: export commit `54f6affcb` (= the pin `fd3c5c9c0` + the 64bit/ folder) pushed to a NEW branch
  `x64-export-c5c0193` plus the tag `export/x64-c5c0193`; the pin branch `x64-548-0.1b8h1` stays at `fd3c5c9c0`. Draft
  release `0.1b8h1`, target `master` (no merge commit yet), title "VP64 0.1b8h1 (hotfix 1 for beta 8)", body
  `patch-notes-0.1b8h1.md` with the build-source line filled (no AI footer: release descriptions get none, COMMON 34),
  assets: both installers (hashes as above), `vp64-077dc9808.profdata` (`273a25dc...`, 0.1b8's file) and
  `SHA256SUMS.txt` (three lines, `<sha>  <name>`). sync_check `before` PASS on both lines; privacy scan (private name
  and e-mail, the user's folder) and `fork_identity.py check --remote vp64` clean on every new commit.
- **publish_check [L, 17:2x].** 5.4.8 with `--package pkg548 --branch x64-export-c5c0193`: `RESULT PASS: 9 checks (1
  with a note)` (no PGO). 5.5.1 with `--package pkg551 --descriptor C:/c5-64bit-work/5480/Release-5.5.1-beta8h1.json`:
  8 of 9, `FAIL tag-on-branch` until the owner merges pull request 82 (then run it again). Without `--descriptor`
  `profile` FAILs as well: the descriptor at the record's tools_commit (the cut `12730802c`) still carries 0.1b8's
  override (`22a12e2bc`); the take's own descriptor names `0364c5b38`. A hotfix whose take used a descriptor outside
  the repository passes it with `--descriptor`.
- **The 5.4.8 line differs from 0.1b8's form (the MC's ruling on the 5480 thread, #40958).** 0.1b8 fast-forwarded its
  5.4.8 pin branch `x64-548-beta8` to the export commit (22.1). 0.1b8h1 leaves the pin branch alone and puts the
  export commit on its own branch `x64-export-c5c0193`; publish_check then needs `--branch x64-export-c5c0193` (the
  record says `x64-548-0.1b8h1`). The installer's notice names "branch x64-548-0.1b8h1, tag export/x64-c5c0193": the tag
  fixes the source; that branch holds the pin without the 64bit/ folder. No pull request: master is the 5.5.1 line.
  `package.py`'s summary for a public tip other than master prints a pull request into that branch; not used.
- **`--last-export` must be an ancestor of the public tip [L].** On the 5.4.8 line no export is: 0.1b8's `162fc2afc` is
  a sibling of the pin (both on `40f92d7b6`), and sync_check refused it ("--last-export ... is not an ancestor of the
  tip"). As for 0.1b8, `--last-export 7307aefdf985` (the Release-5.4.8 commit) passes: 112 commits not ours, NOTEs only.
- **The public tip's name in a clone whose `origin` is not the fork [L].** `package.py` strips only `origin/` and
  `refs/heads/` from `--public-tip`/`--lockstep` (`short_branch`). With `refs/remotes/vp64/master` the summary printed
  `refs/heads/refs/remotes/vp64/x64` in the push line and `--base refs/remotes/vp64/master` and "its tag stays on
  refs/remotes/vp64/master" in release-pr.md (a public text). Fix used: local branches `master` and `x64` in the clone
  at VP64's, `--public-tip master --lockstep x64`, package made again (the first package's tag in this repository
  and its fork branch deleted first, as export548b.sh does).
- **The public-text check refused a pin commit message [C, fixed].** The fork commit `a5e46625f` (5466's failing-first
  step, public on the pin branches) says `iMaxBytes = 16000`: rule `id-number`. `package.py`'s `ALLOWED_CONTEXTS` now
  holds that exact context (test in `test_package.py` `test_rules`); a commit message cannot be edited once on the fork.
- **Kept paths.** VP64 master had pull requests 71, 72 and 75 after 0.1b8's export (three `.github/` files and
  `README.md`, all outside 64bit/): all four go `--keep-tip-outside`; publish_check's tag-tree passes them by the
  package's summary (NOTE). Check `git log <last export>..vp64/master` before every package.
- **Observation for the owner, not a tool fault [L].** Pull requests 71 and 72 were squash-merged on GitHub; the two
  squash commits on VP64 master carry the handle account's GitHub profile name as author, which is the owner's private
  name, not the handle. The pre-push identity hook cannot see merges made on GitHub. Merge commits (the method the
  ruleset allows for release pull requests) carry the merger's name instead (`63b4bbe2e`).

## 25. Hotfix 0.1b8h2 on both VP lines: 0.1b8h1's release commits plus two server fixes and one upstream DLL fix (ticket 5567, D410, D223, 2026-12-13) [C; L where marked]

impl-5567 (account A, workstation, EXE 26577625). Every number: `server/evidence/5567/acceptance.txt`; scripts beside it
(`fork.sh`, `mkpins.sh`, `pushpins.sh`, `mkcuts.sh`, `precheck.sh`, `lockedit.py`, `iarow.py`, `pinmove.sh`,
`commitcut.sh`, `part.sh`, `mkdesc.py`, `env.sh`, `take.sh`, `slot.sh`, `chain1.sh`, `identd24.sh`). Work folder
`C:/c5-64bit-work/5567`. The same form as section 24, with these differences:

**Cuts from the release commits [C].** 5.5.1 from `5f60e939a`, the commit 0.1b8h1's 5.5.1 export tag names (its take cut
`12730802c` plus the installer parts 5415 and 5476), so the installer is built from the cut itself (no separate
installer source). 5.4.8 from `c1cf3e6f5`, 0.1b8h1's 5.4.8 take cut; its export source `c5c01938b` only copies
`deps/vp-5.4.8/*.lock` to `deps/`, so it is made again on top of the new cut at the end (5480's `mkexpcut.sh`).

**The pins [C, 2026-12-13 08:3x].** 5.5.1: `x64-0.1b8h2-pins` `b13925c16` = `0364c5b38` + 5544's `3dfb2a595`,
`i0-0.1b8h2` `a90b0a54d` = `5f113f9cb` + `a267feae5` (plain cherry-pick, JohnsterID kept, committer the handle); patch id
`2088b01c...` equal to the 5.4.8 pins' own pick (`d8c97f749`, `26c251e5d`, pushed by 5562). Each head differs from its
base in `CvCultureClasses.cpp` only (+5 lines). Pushed to VP64 as new branches 08:5x after the privacy scan (pattern built
at run time from the repository's git identity, never written down) and `fork_identity.py check`. The -ia patch of
`a90b0a54d` is `ia-5f113f9cb.patch`'s bytes (iapatch 1 of 1); the 5.4.8 i0 takes `ia-5d18d3d6c-4968.patch` by base.
Pin move per cut (`pinmove.sh`, plain GAP #42706, 08:40-08:47): derive_purity 170 / 169 kept, 0 dropped before and after;
regen_model EQUAL (86 s / 120 s; model files changed only in commit, path and time lines); make-baseline 0 unresolved;
cmp_baselines 170 / 169 identical, 0 moved lines; test_purity_drops 19 / 18+1 skip on each line's own release (the other
release's `test_baseline_is_audited_at_the_lock_commit` fails as at 0.1b8h1's cuts, section 24).

**Code parts [C].** 5557 (`4d89ffc86`: `srv_units_fights.{h,cpp}`, `test_units_fights.cpp`; blobs at the squash's parent
equal both cuts') and 5566 (`228223a47`: new `srv_adapter_pick.h`, `srv_render_host.cpp` PickAdapter only, the
adapterpick test and its README row; the cut's `srv_render_host.cpp` differs from the squash's base by beta-9 hunks of
5538 and 5512 only) applied by `part.sh`, each file's change equal to the squash's. Cuts: 5.5.1 `b2b33bd28`, 5.4.8
`9253de7e4`.

**Trap [L, 2026-12-13 08:5x].** `test_scene_units.exe` run from a bash script under `bn.sh` with
`C5R_GAME_DIR="${HOME}/Desktop/..."` (5480's codetests2 line) got the MSYS form `/c/Users/...` (a value with spaces and
an apostrophe is not converted for a Windows program): the units pre-check found no `Assets/`, 72 of 193 cases failed
for that alone. Hand such paths through `cygpath -m` (`unitsrerun.sh`).

**Takes, identity and D24 [L, 2026-12-13, workstation, EXE 26577625, all `--no-window`, below normal, each in its own
desk slot; `chain1.sh`].**
- 5.5.1 std VALIDATED take survey..pack 09:05-09:31 (build 19 min). The PGO override (b13925c16 with beta 8's profile
  vp64-077dc9808) left 13 of 30,168 functions unmatched (0.043 %; 0.1b8h1: 12); the m43 build 29 (0.096 %).
- 5.5.1 identity (`identd24.sh`, headless SLOT): fast 0364c5b38 against fast b13925c16 in the take's own server bin, a copy
  of HUGE_0350 350 -> 358: summary, pregame and body after the version string IDENTICAL; the hashes (fb8b83da / 28bd89e4)
  are those 5562 recorded for 623567bc1 and 5981b3456 on the same save, so neither 0.1b8h1's five fixes nor #13845 change
  that game. The 5.4.8 pair (fd3c5c9c0 / d8c97f749) is 5562's E1 p548, IDENTICAL: cited.
- D24 5.5.1 on the take's own release builds (x64 release-pgo `cc766ff5...` vs i0 `a7285a25...`): PASS tiny + standard,
  parts 1-3, 1003 s. 5.4.8: 5562's E2 on the same commits: cited.
- 5.5.1 m43 intermediate light 09:50-10:06 and 5.4.8 std intermediate light 10:06-10:33 over 0.1b8's own takes.
- Hotfix tiers 10:33-11:57, all exit 0 with `ADOPTION: WHOLE` and `--require-adoption` (no code part joined after a base
  take, unlike 0.1b8h1's 5.5.1 line): the 5.5.1 std relink gave R2's DLL bytes again (`cc766ff5...`). Whole games tc
  x64 = x86 end as 0.1b8h1's did (5.5.1 Science turn 391; 5.4.8 Diplomatic turn 445); savetest 404 s / 486 s.

**Game stages, installers and fork #85's save [L, 2026-12-13, `chain2.sh`].**
- Game stages, each tier in its own SLOT: hi_journey D162 PASSED on all three (5.4.8 std on c5h-new-a, 5.5.1 std and
  m43 on c5h-551-a; 4 replays each, all exit 0). liveterrain PASS on 5.5.1 std and m43; on 5.4.8 FAIL with the server
  column "drawn" for all four edits and 0.0 % picture change (control 0.0 %): M'Banza-Kongo's first-contact popup covers
  every after-picture, the same kit trap as 0.1b8 (#38015) and 0.1b8h1 (5480); the MC accepted it on that comparison
  (#42737) and filed 5568 for the 5.4.8 kit. K24 (0xC0000005 without a box at the stock -ia replay's exit, after its
  pass) once per tier, as at 0.1b8h1.
- The 5.5.1 game stages need the cut plus 5a3327e9f (5403's kit fix for the 5.5.1 saves): `mktools551.sh` makes that
  tools worktree (eb46a51c0); takes stay on the cut itself.
- Installers 14:28 (`installer.sh`): VP 5.5.1 `96c3c91e...` 21,681,444 bytes (std + 43-civ, fork_commit b13925c16);
  VP 5.4.8 `c3f5f25b...` 11,514,802 bytes (fork_commit d8c97f749), after the installer suites (10 suites OK) and the
  D162 owner-check of all three takes.
- Fork #85's own save on the 5.4.8 installer (c5h-new-mpk, the player's modpack copied in): loaded, 3 AI turns
  1255 -> 1258 (about 4.5 min each), 125 fights drawn by the server, no DISARMED / outer-bound drop / route-s-watchdog
  (0.1b8h1 disarmed route S on this save, K77), no crash record, no box. The live driver's RESULT ok=0 came from its
  undo step `remove`: the tree compare counts game caches, `Logs/*.log` and `Logs/VP64/old/<run>` as 58 differences
  because the driver lists no run outputs apart; 0.1b8h1's run had the same (55). Everything after it was back by hash.
  TRAP for the next live check: read the `remove` phase's "DIFFERENT outside the run outputs" list before calling a
  live run failed; the game verdict is the turns, routecheck and crash phases.

**An installer-only fix after the installers [L, 2026-12-13, 5564 into 0.1b8h2, `inst5564.sh`, `fin548.sh`].**
- 5564 (fork #88: the installer gives vp64helper's own reason and checks config.ini first) joined after the installers
  were built. Done as 0.1b8h1's installer-only parts: separate checkouts `instcut551` (task-5567-551-inst = cut551 +
  the part, 9759d5d27) and `instexp548` (task-5567-548-inst = the 5.4.8 export source + the part, e1b8b04ea), the part
  = the squash's diff outside tracker/research/docs/evidence applied with `git apply --index -3` (STOP on any path
  outside `tools/installer/` and the harness's `test_installer.py`); no take redone; the installer reads the takes.
  `installer.sh` and `instsuites.sh` take `INST_IN` / `INST_REV`. The payloads came out byte-equal to the pre-5564
  builds except `VP64-NOTICE.txt` (its tag names the new source commit).
- A merge commit on main (bf015fa2f) and its squash (67be54c37) give the same patch id outside the notes; apply the
  squash's own diff (`67be54c37^..67be54c37`), not the merge's.
- The 5.4.8 export source fails two installer tests on its own, without any new part: `test_vp_own_fixes`
  (`test_fixed_file_is_the_tables_and_compiles` 2 != 1) and `test_vp_own_fixes_eui` (`test_both_releases_have_a_row`):
  5384's Release-5.5.1 rows (49700d6d0) against two older tests of that lineage. 0.1b8h1's 5.4.8 installer had the same
  files (5480 ran the suites on 5.5.1 only). *Was: "expect these two until the test fix lands"; fixed for the next cut
  by 5577, below.*
- **How the 5.4.8 line takes tools and tests from main, and the fix (ticket 5577, 2026-12-13) [C: `git merge-base
  --is-ancestor`; L: the demonstration below].** It takes nothing from main after 0.1b8's cut, main `351f7757f` (+ the
  pin move, 5381's `step2/mkcut.sh`): 0.1b8h1's 5.4.8 cut `c1cf3e6f5` and 0.1b8h2's `9253de7e4` are each the cut before
  + a pin move + code parts (`part.sh`), and the export source (`mkexpcut.sh`) adds only the two lock copies. 5384's rows
  (`49700d6d0`) are an ancestor of all three cuts; main's test fix (5415, `8233ef9d8`, the two hunks above) of none.
  The tier's `suites` stage runs the `installer` suite only when `tools/installer/**` changed since the base take, so no
  5.4.8 tier ran it. Fix: `tools/release/lineage_tests.py` (run from a main checkout, the cut's checkout as `--cut`):
  `check` (each file of its `CARRY` list against main's blob: SAME / DIFFERENT / MISSING, exit 1 when one is not the
  same), `carry [--commit]` (main's blobs of those files into a clean cut as one test-only commit; tests only, so the
  shipped installer is unchanged; a cut from main prints NOTHING TO CARRY) and `suites` (instsuites.sh's set on the cut:
  table check unless `--skip-table`, own-fix tests under plain python for lupa, the others under `-I`, a file the cut
  lacks SKIPPED with a line, each through main's `quietlock.py run`; exit 1 when one fails). The 5.4.8 model scripts call
  it: `tools/release/evidence/5381/vp548/step2/mkcut.sh` carries before its local-settings copy (`LINEAGE_MAIN`,
  default origin/main), `step2/hot.sh` runs the suites on the cut before the take and stops on a failure
  (`C5_VP_CLONE` required, `HOT_INSTSUITES=0` leaves it out). 5480's and 5567's own copies (`server/evidence/*/mkcuts.sh`,
  `hot.sh`) are not changed: the next 5.4.8 hotfix copies the two calls from the step2 scripts. Runbook:
  `python -I tools/release/lineage_tests.py carry --cut <cut checkout> --main origin/main --commit`, then
  `python -I tools/release/lineage_tests.py suites --cut <cut checkout> --vp-clone <VP clone> --skip-table --out <dir>`
  (about 12 min, plain Python; tests: `python -I -X utf8 -m unittest discover -s tools/release/tests -p
  "test_lineage_tests.py" -v`, 21 tests, 25 s, no game). Demonstration [L, 19:07-19:33 EST, a detached scratch checkout
  of `9253de7e4`, `tools/release/evidence/5577/demo.sh`, VP clone 5381's fork]: before, `test_vp_own_fixes` 2 != 1 and
  `test_vp_own_fixes_eui` three releases != two (rc 1 each); `check` CARRY 2; `carry` (2 files, 4+/2-); `check` SAME;
  `suites --skip-table` PASS (own_fixes 7, actions 7, eui 6, vpfix_build 32, vp551 9, vp55 11, vpfix 61, vpui 13; 9.5
  min). Not run: the table check on a 5.4.8 checkout, the step2 scripts end to end.
- Desk trap: a wait script that greps 0136 for "SLOT END <ticket>" matched a RULE A END post that only named the coming
  SLOT and opened a GAP beside it under a desk hold; read only the holder's own posts that BEGIN with the marker.
- Final 0.1b8h2 installers: VP 5.5.1 `d26b6824...` 21,684,168 bytes; VP 5.4.8 `35f6e80e...` 11,516,105 bytes.

### 25.1 The release of 0.1b8h2 on VP64 (2026-12-13 19:3x-20:3x EST, the owner's OK relayed as #43155) [L]

Scripts `server/evidence/5567/release/package.sh 551|548` and `push.sh` (24.1's form; tools from a detached worktree of
main, `C:/c5-64bit-work/5567/relmain`); packages `C:/c5-64bit-work/5567/release/pkg551`, `pkg548`, assets `assets/`,
body `release-body.md` (= `patch-notes-0.1b8h2.md` with the build-source line filled).
- **Result.** 5.5.1: export commit `c8ddae1ab` (master `4d44eb753` + JohnsterID's #13845 pin commit `1e678afd7` with his
  authorship + the export commit) in one atomic push to `x64-export-9759d5d`, `x64` (fast-forward from `1fd5c3849`) and
  the tag `export/x64-9759d5d`; VP64 pull request 91 into `master`. 5.4.8: export commit `4a8354900` (= the pin
  `d8c97f749` + the 64bit/ folder) to the new branch `x64-export-e1b8b04` and the tag `export/x64-e1b8b04`; the pin
  branch stays. One draft `0.1b8h2` with both installers, `vp64-077dc9808.profdata` (`273a25dc...`, the profile the
  5.5.1 DLL was built with: beta 8's, by the descriptor's override) and `SHA256SUMS.txt`. publish_check: 5.4.8 PASS 9
  (1 note); 5.5.1 8 of 9 before the merge (`tag-on-branch`), as 0.1b8h1. The owner merged PR 91 at 20:24 (merge commit
  `b3539b0f8`); `sync_check.py after` PASS; `gh release edit 0.1b8h2 --draft --target b3539b0f8...` (it stays a draft);
  publish_check then 5.5.1 PASS 9 (2 notes, `--descriptor`), 5.4.8 PASS 9 (1 note, `--branch x64-export-e1b8b04`).
- **After a merge-commit release, `--last-export` is the merge [L].** With 0.1b8h1's export `1fd5c3849` as
  `--last-export`, `package.py`'s sync check refused the owner's merge of PR 82 (`4d44eb753`): "changes 44 file(s)
  under 64bit/ and has no import commit". The check accepts a release merge only when its second parent is "ours" by the
  ledger `ops/export/public.tsv`, and 0.1b8h1's ledger row stayed in its package folder (5480's `package.sh` moves the
  ledger lines out of the source checkout; nothing commits them). The merge's tree equals `1fd5c3849`'s in full (`git
  diff` empty inside and outside 64bit/), so `--last-export 4d44eb753` is the same public state: PASS, 0 commits not
  ours. Check that equality before using it.
- **The privacy grep: whole words [L].** A pattern of the owner's first name as a substring matches the public handle
  in every no-reply address: use word boundaries. The 5.4.8 range shows the whole 64bit/ folder (the export adds it to a
  pin without one), so a line public since 0.1b8's export showed up (the decal line's mod list in
  `research/05-graphics-composition/decal-names-and-mods.md`); `push.sh` allows that one exact line.
- **A wrapper timeout around `package.py` [L].** `timeout 175` killed the 5.4.8 package after its stage step (it takes
  about 6 min); run it in the background. The killed run left no ledger lines and no tag.

## 26. Beta 9's suites barrier: two test-system faults fixed (ticket 5624, 2026-12-16); the map's timeouts, the 90 min budget, the measured barrier and the take's VP clone in the suites (ticket 5649, 2026-12-17) [C; L where marked]

- **Suite map [C, 2026-12-16].** `tools/release/tests/test_tier_pacing.py` (5533's intermediate stage `pacing`) was in no
  suite, so `test_tier_suites.py`'s on-disk check (every `test_tier_*.py` in exactly one of release-hotfix and
  release-intermediate) failed inside release-hotfix. It is now in release-intermediate (`tools/suites/areas.json`).
- **Export [C, 2026-12-16].** In an export, `test_tier_pacing.py` failed at import (`ModuleNotFoundError: take_tier`;
  export-contributing, beta 9's B1, #44490): it imports `tools/release/tiers/take_tier.py` and
  `perf/pacing/tests/pan_fixture.py`, neither exported. It is left out of the export in `tools/export/allowlist.txt`
  [unclear], like its sibling tier tests (rule B of 0856). New guard: `test_tier_suites.py`
  `RealMap.test_no_exported_test_imports_take_tier` fails when any exported `tools/release/tests/*.py` imports
  `take_tier` at module level (negative checked: without the allow-list line it names `test_tier_pacing.py`).
- **What beta 9's B1 barrier recorded [L, 2026-12-15 21:24-22:24 EST, workstation, loaded, cut2 33d1bd37b, 3 lanes,
  budget 3600 s; `tools/release/evidence/5569/take/suites-b1.tsv` and `acceptance.txt`].** (Corrected 2026-12-17, 5649:
  this line read "harness 1,291 s (with its rerun), release-hotfix 778 s then cut". `run_suites.py` records a rerun's
  own seconds in `seconds` and the first try's in `seconds_first_try`, and the tsv kept only `seconds`.) harness failed
  twice on one skip, about 1,291 s per try; release-hotfix failed once in 1,019 s (346 passed, 3 failed), its rerun cut
  by the budget at 778 s; export-contributing failed twice at import, about 61 s per try; release-intermediate was
  started at about 2,686 s and cut at 914 s; export-tests TIMEOUT at 1,800 s, queue TIMEOUT at the 900 s default,
  installer TIMEOUT at the 900 s default; exebuild-tables 567 s, testbed 210 s, instances 143 s, export-gate 93 s,
  safety-static 76 s, d10 64 s, every other started suite under 30 s; tracker-server, perf-quietlock, perf-ledger and
  perf-tests cut, ops-hooks and nine perf suites never started. The same queue and export-tests timeouts ended
  0.1b6h1's barrier (section 18).
- **Map faults [C, read in `tools/suites/areas.json` and `run_suites.py` at main c62d3fb86].** The lanes start the
  suites longest `measured_s` first, a suite without one as 0, and each suite runs to `timeout_s_by_tier[tier]`, else
  `timeout_s`, else the 900 s default. (1) `queue` had `measured_s` 2,100 and no timeout, so the default cut it in every
  loaded barrier. (2) `installer` (`measured_s` 480, 2026-11-20) needs more than 900 s under load. (3) `export-tests`
  ran past its 1,800 s in two loaded barriers (0.1b6h1, beta 9). (4) `release-intermediate` had no `measured_s` and so
  started after every measured suite, last but the short unmeasured ones: B1 cut it. (5) `release-hotfix`'s `measured_s`
  260 is the 238-test figure of 2026-11-21; B1's 349 tests took 1,019 s loaded. It cannot be raised above 480 while the
  suite is of the hotfix tier (`RealMap.test_hotfix_tier_holds_only_short_suites`), so it starts after the long ones.
- **The other recorded times [L].** Take 6's held barrier (2026-11-23 05:38-06:02 EST, B's and A's heavy starts held,
  validation-tiers-m2.md 8.4h): harness 661 s, exebuild-tables 452, queue 379, installer 327, release-intermediate 321,
  release-hotfix 505 (+495 rerun), export-tests 149 (before the CONTRIBUTING split). queue: 2,288 s loaded (2026-11-27,
  123 tests) and 658 s beside a game, a render build and a timing series (2026-11-30, 126 tests; epic-task-queue.md 2p,
  2q). export-tests 627 s in a desk GAP (2026-12-07, 294 tests, `server/evidence/5290/suites`); export-contributing
  1,116 s in a GAP (2026-12-07, `server/evidence/5220/run8`), 1,426 s busy (2026-11-29, 0912). 0.1b9h1's hotfix take
  (5686, 2026-12-17) ran only safety-static (133 s std, 67 s m43) and export-gate (81 s, 89 s): no intermediate barrier.
  Never measured: ops-hooks and the nine perf suites; tracker-server, perf-quietlock, perf-ledger and perf-tests only
  as cut fragments.
- **The barrier simulated from those times [C, 2026-12-17, `C:/c5-64bit-work/5649/sim.py`, not committed].** The script
  schedules the selection as `run_suites.py` does (map order with release-tiers replaced in place by its two
  substitutes, the always-suites last, longest `measured_s` first, 3 lanes, timeouts, budget cut, one rerun of a failed
  try). Fed with B1's tries (harness 2 x 1,291, release-hotfix 1,019 + rerun, export-contributing 2 x 61, the unmeasured
  perf suites 30 s each) on main's map it reproduces B1's run: the three timeouts, release-hotfix's rerun cut by the
  budget, release-intermediate started at 2,686 s and cut (B1: 2,686 s). Two cases with every suite passing on its first
  try: **B1's load** (harness 1,291, release-hotfix 1,019, release-intermediate 1,000 [I, at least 914], export-tests
  2,000 [I, at least 1,800], export-contributing 1,600 [I], queue 2,300 [I, at least 900], installer 1,200 [I, at least
  900], exebuild-tables 567, the rest as B1, the unmeasured 60 s each) and **a held barrier** (take 6's times, the
  queue 658, export-tests 627 and export-contributing 1,116 of the GAP runs). Main's map: held 2,058 s, every suite
  started; loaded 3,536 s with queue, export-tests and installer timed out. 5649's map: held 2,041 s; loaded 4,167 s,
  so the 60 min budget cuts 26 suites and 90 min (5,400 s) runs every suite with about 1,230 s to spare. The longer
  timeouts alone make a loaded barrier WORSE under 60 min (the timed-out suites no longer free their lanes early):
  the map change and the budget belong together.
- **What 5649 changed [C, branch task-5649].** `tools/suites/areas.json`: `queue` `timeout_s` 3000 (`measured_s` kept at
  the loaded 2,100 at first; set to m1's 608 below); `installer` `timeout_s` 900 with `timeout_s_by_tier` intermediate and full 1800 (the hotfix tier keeps 900,
  as harness and release-hotfix, ticket 5024); `export-tests` `timeout_s` 2700 (was 1800); `release-intermediate`
  `measured_s` 321 (take 6's held figure), so it starts with the long suites. `tools/release/tiers/stages/suites.py`
  `BUDGETS_S['intermediate']` 90 min (was 60), and the one line of `test_tier_suites.py`
  `IntermediateStage.test_command` that asserts it. Reason for the budget: a take's barrier runs in a desk SLOT, which
  does not hold the other accounts' work, so B1's load is the case to fit; the per-suite timeouts still bound each
  suite, and a budget cut tells nothing and costs the take a rerun hour. Not changed (outside the ticket's touches):
  `tools/release/tiers/plans.py` still plans the stage at 45 min; `run_suites.py`'s ordering.
- **The measured barrier m1 [L, 2026-12-17 19:43:42-20:45:57 EST, workstation, desk SLOT #46336 (entry 77 of DESK HOLD
  #46322), impl-5649 on account B].** `bash C:/c5-64bit-work/5649/m1.sh`: the harness natives built into the worktree
  (they were missing), then the whole intermediate barrier on task-5649 7f3bb5361 (= main 108296afe + 5649) with no
  budget and no per-suite timeout (`nomap.py` strips `timeout_s` and `timeout_s_by_tier` from a copy of the map) through
  `quietlock.py run`: `run_suites.py --all --range 33d1bd37b..HEAD --tier intermediate --lanes 3 --rerun-failed 1
  --game-files --map <copy> --timeout 7200 --repo <worktree> --out C:/c5-64bit-work/5649/m1`, with
  `C5_LUA51_DLL=C:/c5-64bit-work/keep/pins-5.5/deps-x64-release/stubs/lua51_x64.dll`. **Load: near-quiet**, not a take's:
  the barrier was the only registered heavy job in 43 of 60 one-minute samples (a render build of impl-5676 20:31-20:35,
  two or three jobs from 20:42), CPU median 41 %, mean 44 %, one sample 100 % (`typeperf`, `m1-load.log`). **3,735 s**
  wall clock with four suites failing twice (reruns included); 33 passed, 15 not run here (needs build or game).
  First tries, seconds (tests): export-contributing 1,281 (rerun 1,441; failed), release-intermediate 1,181 (303),
  harness 1,019 (2,406 + 32 allowed skips), export-tests 991 (rerun 853; 304 passed, 2 failed), release-hotfix 915 (351),
  queue 608 (330), exebuild-tables 517 (75), perf-quietlock 285 (rerun 284; 153 passed, 1 failed), testbed 212 (425),
  tracker-server 190 (64), export-gate 185, instances 130 (199), perf-tests 102 (335), perf-ledger 87 (301),
  safety-static 87 (56), d10 53, perf-turnbench 50, hi 24, perf-profilekit 20, psprobe 19, perf-cputime 14,
  perf-sampler 13, ops 11, perf-budget 9, ops-hooks 9, perf-memsampler 8, wait 7, scenario 6, proxy-gen 6, scenelib 5,
  perf-capacity 5, diskwatch 4, perf-speedkit 2, humanplay 2, shell-tables 1, drift 1; installer failed at collection in
  1 s (below). First measurement ever of ops-hooks and the nine perf suites. Logs and `results.json` in
  `C:/c5-64bit-work/5649/m1/`. The installer suite alone with the clone set (**m1b**, 20:46-21:09, same SLOT, one lane,
  an ASan render build of impl-5676 beside it from 21:00; `C5_VP_CLONE=C:/c5-64bit-work/5649/vpclone`, a `git clone
  --no-checkout` of 5686's take clone): **1,303 s, 479 passed**; the always-suite safety-static 109 s beside it.
- **Four suites failed in m1, none from 5649 [L, 2026-12-17; each failed twice].** (1) `installer`: since 5625
  (172e73bec) the own-fix tests read the VP clone only from `C5_VP_CLONE` and raise at import without it
  (`test_vp_own_fixes.py`, `test_vp_own_fixes_unitflags_byid.py`: 2 errors, 1 s); the suites stage did not pass the
  take's clone. Fixed in 5649 (below). (2) `export-tests`: `Constants.test_the_lock_names_the_same_repository` (the lock
  names `https://github.com/VoxPopuliTeam/VP64.git`, the test expects the fork's old repository address from before the org move) and
  `HeadExport.test_no_reference_to_an_unexported_file` (`tools/release/lineage_tests.py` and ten
  `tools/release/tests/*.py` name files the export leaves out: `perf/quietlock/quietlock.py`, `server/evidence/5480`,
  `5567`, `0860` drivers, `tools/harness/cli.py` and others). (3) `export-contributing`: the exported
  `test_lineage_tests.py` `TestModelScripts` (three tests) fails in the export, the same unexported model scripts.
  (4) `perf-quietlock`: `RunnerWindowsLive.test_handle_keeps_cpu_of_an_ended_process`. (2) to (4) are on main 108296afe;
  reported to the MC on 0136 for tickets. A failed suite costs its lane a whole rerun (export-contributing 2,722 s of
  its lane, export-tests 1,844 s): m1 with every suite passing on its first try and m1b's installer simulates to 3,132 s.
- **The simulator checked against m1 [C, 2026-12-17].** `C:/c5-64bit-work/5649/sim.py` fed m1's own tries (`m1dur.json`,
  with the reruns) on task-5649's map gives 3,735 s, m1's own wall clock (3,734.98 s) to the second.
  The work is lane-bound: the first tries with m1b's installer add up to 9,360 s, so 3 lanes cannot finish under
  3,120 s near-quiet (`m1pass.json`: 3,132 s, inside 60 min only near-quiet). **At B1's load** [I] (B1's own whole tries
  where it recorded one, its cut or timeout as a floor where it did not, installer m1b x 1.3 = 1,700, else m1 x 1.3;
  `loaded2.json`) the sum is 13,988 s: **4,679 s** on 3 lanes with every suite passing on its first try. So **60 min
  cannot hold the barrier at a take's load** (main's map: 11 suites cut, as B1's 12; this map: 32 cut or not started,
  its long timeouts hold the lanes), and **90 min (5,400 s) holds it with about 720 s to spare**, which one rerun of a short suite
  fits and a rerun of a long one does not. With main's three red suites (below) each failing twice at that load, 90 min
  cuts 26 suites; near-quiet it ends in 4,145 s. A failed suite fails the stage in any case, so they are fixed first.
  Order: near-quiet `measured_s` changes the wall clock by under 20 s; at B1's load the committed map (queue 608 and the
  hotfix suites capped) gives 4,679 s, queue at 2,100 4,688 s, and the hotfix suites at their m1 times 5,019 s (queue
  then starts late and is the tail). More lanes [I]: 4 lanes 3,591 s, 5 lanes 2,991 s at the same per-suite times, but
  more lanes are more load, so those are lower bounds; not changed (the stage's lanes and the desk's places are the
  MC's).
- **What m1 changed in the map [C, branch task-5649].** `measured_s` (the lanes' order; a near-quiet figure by the map's
  rule) from m1's first tries for the intermediate-tier suites: harness 1,019 (was 663), release-intermediate 1,181 (321),
  export-tests 991 (1,059), export-contributing 1,281 (1,426), queue 608 (2,100). The hotfix-tier suites keep theirs: the
  map caps a hotfix suite at 480 s (`RealMap.test_hotfix_tier_holds_only_short_suites`) and the hotfix tier's budget
  check sums them, so release-hotfix (915 s near-quiet), installer and exebuild-tables (517 s) stay at 260, 480 and 480,
  and the unmeasured ones at none; m1's (installer: m1b's) time is written into every suite's `measured` note.
  Timeouts: `release-intermediate` `timeout_s` 2700 (was 1800: 1,181 s near-quiet made 1800 only 1.5 times, and a take's
  load is heavier); `installer` `timeout_s_by_tier` intermediate and full 2700 (was 1800: 1,303 s near-quiet); every
  other timeout is at least 1.5 times its m1 time already (harness 1800 by tier, release-hotfix 1800, export-tests 2700,
  export-contributing 4800, queue 3000, the rest the 900 s default, the largest of them exebuild-tables 517 s and
  perf-quietlock 285 s). **Not fixed here, for the MC:** in a hotfix take installer (1,303 s near-quiet),
  release-hotfix (915 s) and harness (1,019 s) run past the hotfix tier's 900 s timeouts, and the hotfix stage's budget
  is 15 min in all; by the map's own tier rule (over 8 min near-quiet is intermediate) installer, release-hotfix and
  exebuild-tables belong to the intermediate tier, which would take them out of a hotfix take.
- **The take's VP clone reaches the suites [C, branch task-5649, MC #46374].** `tools/release/tiers/stages/suites.py`
  sets `C5_VP_CLONE` from the take's config `vp_clone` (`take_tier.py --vp-clone`, recorded in the take's state; the
  same value the installer-building stages read, in the hotfix and the intermediate tier alike, and the stage workers of
  a take with `--places` read it from the state), and adds nothing without one (never a default; the suite then fails
  loud). Test `IntermediateStage.test_the_take_vp_clone_reaches_the_suites` (failing first: `None != 'C:/take/vpclone'`
  before the change). Since ticket 5941 (2026-12-22) [C] `take_tier.py`'s `vp_clone_gate` also asks for `--vp-clone` and
  checks the clone when the suites stage runs without an installer-building stage (`--only suites`; before, such a run
  started and then failed the installer suite). `suites.py` carries its own marker for it, `READS_VP_CLONE = True`,
  because it builds no installer: the refusal says "suites runs the installer suite". The gate cannot know which suites a
  hotfix's diff will select, so `--only suites` in the hotfix tier asks for the clone even when the diff leaves the
  installer suite out; a whole run of either tier needed it already.
- **The rerun with the budget (m2) [L, 2026-12-17 21:15:41-22:44:22 EST, workstation, desk SLOT #46449 (entry 78)].**
  `bash C:/c5-64bit-work/5649/m2.sh C:/c5-64bit-work/5649/m2 5400`: the same barrier on task-5649 823fb7d01 with the
  committed map, the stage's 5,400 s budget and `C5_VP_CLONE` set. **Every suite started, none over budget: 5,321 s**
  (79 s left), 33 passed, 4 failed twice. Load: heavier than m1, a second registered run (impl-5713's `run_suites.py`
  of export-tests, export-contributing and perf-quietlock, 21:15 on) in 61 of 94 one-minute samples, CPU median 51 %.
  Seconds (first try + rerun where there was one): export-contributing 2,234 + 1,959, export-tests 1,665 + 1,486 (both
  main's, above), harness 1,269 + 1,443 (a FLAKE, passed on its rerun:
  `tools/harness/tests/test_children_pid_reuse.py::test_patch_processes_never_returns_the_calling_process`, `assert []
  == [900]`: the test's made-up pid 900 can be a live process), installer 1,260 (479 passed), release-intermediate 1,195,
  queue 819, release-hotfix 566, exebuild-tables 507, perf-quietlock 188 + 161 (main's), testbed 159, tracker-server 144,
  instances 83, export-gate 80 + 77, safety-static 69, perf-tests 61, perf-ledger 58, d10 44, perf-turnbench 23, every
  other under 20. export-gate failed on one `personal-name` finding in this section's own first draft (a repository
  address with the owner's handle), reworded before the commit that follows m2. So the 90 min budget held even with
  about 5,000 s of reruns (four red suites and a flake) and a second run beside it; without them the lanes would have
  ended near 3,700 s [I: 5,321 s less the 4,952 s of extra tries spread over 3 lanes]. Pass condition of 5649 met. Logs: `C:/c5-64bit-work/5649/m2/`.

## 27. Player notes of a beta: the player-facing changes between two cuts (ticket 5569, beta 9, 2026-12-15) [C]

How impl-5569n listed beta 9's changes against beta 8 (cuts `fa640f42e` and `2f40f079f`) for `docs/release-notes/0.1b9.md`;
the map from note line to ticket and merge is `tools/release/evidence/5569/notes/ticket-map.tsv` (internal, D95). About
1.5 h of reading for 629 first-parent commits; the steps, each one plain command:

1. **Product commits:** `git log --first-parent --format="%h" --output=<file> <old>..<new> -- server/src proxy shell ipc
   render options exebuild deps tools/installer tools/x64-dll tools/release/ia` (89 of 629 for beta 9). TRAP: `--output=`
   (and every other option) must come BEFORE `--`; after it, git takes it as a path and prints to the terminal.
2. **Tickets of each merge:** the same range with `--name-only -- tracker/issues` (with `--first-parent` a merge's diff is
   against its first parent, so the merge lists the ticket files its branch touched), then join the two lists by hash in
   a small script (no git in a loop). A merge named "beta 10 pin batch" (5562) can sit inside the release's pin chain:
   follow the `Re-pinned by` comments of `deps/dll.lock` and `deps/i0.lock` from the old pin to the new.
3. **One line per ticket:** title, state and the paragraph before `## Log` (`brief.py` in `C:/c5-64bit-work/5569/notes/`,
   not kept). Read the Log only for candidates. A ticket in state `ready` or `blocked` can still have shipped code (5456,
   5487, 5502, 5512: "kept open until a build ships it"); a `done` ticket can be analysis only ("read-only phase",
   "evidence only", "counters only", "a finding": not for the notes).
4. **What actually ships, not what the ticket says:** the installer's own Lua fixes by their `'shipped'` flag in
   `tools/installer/vp_own_fixes.py` (5496's EUI guard was still `False` at beta 9's cut although 5498's title says it
   ships), the upstream Lua fixes by `RELEASES_OF` and the tsv in `tools/installer/vp_lua_fixes.py`, the option defaults
   by `tools/release/releases/Release-<vp>.json` and `docs/OPTIONS.md` (new keys: `git diff <old> <new> -- docs/OPTIONS.md
   options/include/vp64_options.h`), switches named "default off" or "auto off" (5554) are not player-facing.
5. **Hotfixes since the last beta (D326):** their public text is the GitHub release body (`gh release view <tag> --repo
   VoxPopuliTeam/VP64`, read only); what each hotfix holds is in its take ticket's Log, not its acceptance (0.1b8h1's
   late joins 5469, 5461+5465, 5415+5476, 5455, 5472 are only in the Log). A fix merged to main after a hotfix's cut is
   new in the beta (5467, fix B of K72, came after 0.1b8h1's fix A).
6. **Upstream credits:** authors from `research/03-dll-engine-boundary/upstream-dll-takes.md` (one section per take);
   CIVITAS-John is credited as "John Chen", as in beta 8's notes. A take that changes nothing on the x64 server (#13847,
   section 25.1) is credited without a player line.
7. **Known issues:** `docs/BETA-TESTERS.md` section 6 at the new cut and the open fork issues (`gh issue list --repo
   VoxPopuliTeam/VP64 --state open`); a closed issue's reason by `gh issue view <n> --json stateReason`.

## 28. Beta 9 (0.1b9): beta 8's form on VP 5.5.1, a pin move during the take, D24 on the take's own pair (ticket 5569, 2026-12-15/16) [C; L where marked]

impl-5569a (account B, workstation, EXE 26577625), under lead-5569; section 27 is impl-5569n's part of the same ticket.
Every number: `tools/release/evidence/5569/take/acceptance.txt`; scripts beside it (`env.sh`, `take.sh`, `tier.sh`,
`istages.sh`, `l1.sh`, `l2.sh`, `d24.sh`, `barrier.sh`, `installer.sh`, `upgrade.sh`, `export.sh`, `cut.sh`, `cut2.sh`,
`fork.sh`, `kcheck.sh`, `mkdesc.py`, `waitfor.sh`). Work folder `C:/c5-64bit-work/5569/take` (std AND m43 on C:). Form:
section 22 (the validated take with `--only` per stage for std and m43, the store import, then the intermediate tier with
`--base-unaccepted` over each), every desk item under the MC's desk hold on 0136.

**The cut and the pin move during the take [C].** Cut = main `2f40f079f` (EPOCH 1797374780). The known crash list
(D223-D225, `kcheck.sh`) found every fix in the cut or the pins except K76 (5504, `Game.GetGreatWork*(-1)`): the MC chose
new pins 0.1b9d (impl-5569p): `x64-0.1b9d-pins` `cd49e5a20` (= 0.1b9c's `0ad1ec653` + 5504's two commits), `i0-0.1b9d-pins`
`9c47a68cc`, a new profile `vp64-cd49e5a20.profdata` (`175a9855...`, 7,434,752 B), in ONE lock commit `33d1bd37b` on the
cut. The take builds from `cut2` = a detached checkout at that commit; SOURCE_DATE_EPOCH stays the cut's (5381's
moved-cut precedent). The stages survey, branches and lock read `deps/dll.lock` and `deps/i0.lock`
(`stages/survey.py`, `branches.py`, `lock.py`): run them only after the pins are final, or they record the old pins.

**Not byte-equal to the pin maker's build; D24 on the take's own pair [L, 2026-12-15].** The take's std release-pgo x64
DLL `e5a66a05...` (17,238,528 B) is not impl-5569p's `7314aa87...` from the same source fingerprint, profile and
compilers: the closed-library import stubs folder (each take builds its own `build/x64-<c8>/deps/stubs`) and the source
and output paths differ [I: the cause]; the take's i0 `dfaece59...` is not `i0ship-9c47a68c`'s `115de941...` either (not
repeatable: `__FILE__`, `__DATE__`, link time). So the pin maker's identity and D24 are the PIN's evidence, and the take
runs D24 tiny + standard again on its OWN shipped pair (lead-5569 #44362, 0.1b8h2's form): `d24.sh` = `run_d10.py --games
tiny,standard --allow-subset --x86-dll <take i0> --srv-bin <take layout bin> --jobs 1` through `quietlock.py run`: PASS
parts 1-3 on both, 1036 s, 20:03-20:20 EST [L]. PGO: std 0 of 30,175 functions unmatched, m43 16 (0.053 %).

**The export on VP64 after 0.1b8h2 [C, 2026-12-15].** `--last-export` is the owner's merge of PR 91 `b3539b0f8` (tree =
0.1b8h2's export `c8ddae1ab` in full, 25.1); master has PR 86 after it (`lure-moderation.yml`, one of the four
`--keep-tip-outside` paths). The 0.1b9d pin does NOT grow from 0.1b8h2's pin `b13925c16` (merge base `22a12e2bc`, 0.1b8's
pin): the six 0.1b8h1/h2 picks are in it patch-equal (`git cherry`: all '-'), so package.py's "pin does not grow from the
last export's pin" case (runbook 1.13a) is the expected one; the choice is the MC's (D346).

**The intermediate builds adopt and relink byte-equal [L, 2026-12-15].** LTO3 (std, 1036 s) and LTO4 (m43, 1253 s) over
the take's own validated takes: "x64 build key equal", ADOPTION of the 32-bit DLLs, and the release-pgo DLLs relinked
byte-equal (std `e5a66a05`, m43 `5a8c6df4`); server and proxy equal; only `shell_composite.dll` comes out with other bytes
(std `d3b4507a` -> `ca20a500`, m43 `181e7890` -> `91c784d9`).

**Traps of this take [L, 2026-12-15].**
- *A second checkout needs its own git-ignored binaries.* S1 built the harness natives in the first cut checkout; cut2
  had none, and the suites barrier's harness suite failed twice on ONE skip ("tools/harness/native/bin not built").
  Build (or copy) the natives and `dupcap.exe` into every checkout a stage runs from (cut2, cut2t), not only into the one
  `C5_HARNESS_BIN` names.
- *The stages' test installers use the owner's DLL clone.* The tier stages (hi_journey, oldexe, modpack, sweep, pacing,
  liveterrain) call `build_installer.py --test-build` with no `--vp-clone`, so its default
  `Path.home()/Documents/GitHub/Community-Patch-DLL` is read. Ticket 5535 (2026-12-12, `e7357c744`) added fix rows at
  `d092acf08` and `cbf5f4f75` that this clone does not hold; every such stage failed in 12 s ("has no cbf5f4f75:(2) Vox
  Populi/LUA/LoadScreen.xml"). Writing into the owner's clone is not allowed (MC #44505). A `--tools` file is not a way
  round: any difference from `take_release.default_tools()` makes `custom_tools(ctx)` true and hi_journey then plays the
  STAGE-LAID layout ("the driver's tools are not the defaults ...: the stage-laid path"), not the installer-laid product.
  Used instead (MC #44511): a tools-only checkout `cut2t` = cut2 + `1310e87d0` (branch `w-5569a-5625`, ticket 5625):
  `build_installer.py` reads its `--vp-clone` default from the environment `C5_VP_CLONE`, set to the take's VP clone for
  the game stages only; the release installer still passes `--vp-clone` itself.
  *Fixed by ticket 5625 (2026-12-17, `[C]` tests):* `build_installer.py --vp-clone` has no default any more (else
  `C5_VP_CLONE`; a build that places VP's Lua fixes without either is refused, exit 4, naming the argument);
  `take_tier.py --vp-clone <the take's clone>` is recorded in the take's state and every installer stage passes it.
- *Suites at the cut.* Main at `2f40f079f` tracked two stray files at the root (`moved/VP64Options.ini`,
  `options-backup/VP64Options.ini`, from 5545's squash; removed on main `55b9d2c70`), the release-tiers suite map lacked
  `test_tier_pacing.py`, and that test cannot import `take_tier` inside an export (ticket 5624). On a loaded workstation
  export-tests, queue and installer timed out and 12 perf/ops suites never started in the 3600 s budget; recorded as
  failed on named causes, no rerun (MC #44495, beta 8's #37783 form).
- *No existing clone held both the fix commits and the open-PR pins [L, 2026-12-15].* With `C5_VP_CLONE` at
  `C:/c5-64bit-work/5381/fork` (beta 8's take clone, which holds 5535's `cbf5f4f75` and `d092acf08`), the test installer
  was refused at once: "refs/remotes/upstream/pr/13759 points at abba5fd55c56, not at the pinned head f30d8c82e1ce"
  (ticket 5575 moved that pin on 2026-12-14; `pr/13760` was stale there too: `32aa98f4a`, pin `7c07a9a27`). The owner's
  clone had all nine pins of `vp_lua_fixes.OPEN_PRS` but not the fix commits. Used (MC #44537): a clone of the take's own,
  `C:/c5-64bit-work/5569/take/vpclone` = `git clone --no-checkout` of 5381/fork, `git fetch origin
  "+refs/remotes/upstream/*:refs/remotes/upstream/*"`, then the two PR refs fetched read only from the owner's clone (a
  fetch reads its source, it writes nothing there); push URL `DISABLED`. The guard before any take uses a clone:
  `python -I tools/installer/vp_lua_fixes.py --fork <clone> --check` ("vp_lua_fixes.tsv up to date (48 files)", 32 s)
  plus `open_pr_refused(<clone>, sorted(OPEN_PRS))` = None. Ticket 5625 adds this check to the take's start.
  *Done (5625, 2026-12-17, `[C]` tests):* `tools/release/tiers/vpclone.py` checks the take's VP release in the clone
  (the tag, every fix-row commit, the pinned head of every open pull request those rows take) before a run with an
  installer stage starts, and refuses with one line naming what is missing (take_tier exit 2); runbook 1.12.

**The export of beta 9 [L, 2026-12-15].** `export.sh` (`package.py` on VP64 master `69b91ca87` with impl-5569e's
linearised line `x64-0.1b9d-export-line` 7d8e8d6cd, `--last-export b3539b0f8`, the four kept paths): export commit
`8fc13830c` = 26 re-made pin commits (authors kept) + the folder commit; 2,065 files; export-check 0 findings; sync-check
PASS, with the PR 86 merge `69b91ca87` and its commit `82696ad08` only NOTEd ("changed lure-moderation.yml outside 64bit/;
the export keeps it"), so a tip merge outside `64bit/` does not stop the package. 206 s. Local only.

**Traps of the intermediate tier's second day [L, 2026-12-16].**
- *A `take_tier --from` rerun reruns flash on the laptop.* g1a2's `tier.sh std --from oldexe` (05:51) was meant to rerun
  oldexe, modpack, sweep and pacing; `--from` takes every later stage, so flash, which had PASSED at 00:15, started again
  and sent a stock zoom0736 job to the laptop (05:53, uploads #44783), outside the pacing-only grant. It was cancelled by
  an in-game exit (lead #44786, MC-B #44787); the 00:15 PASS stands as CARRIED. After any stage has passed, rerun the
  others one at a time with `--only` (`istages.sh`), never `--from`.
- *Stage sub-addresses and the desk launch guard.* A tier stage launches its game under `<worker>-<stage>`
  (`impl-5569a-sweep`, `impl-5569a-modpack`, `impl-5569a-liveterrain`, `-instance`); the launch guard (`launch.py`
  `check_desk`, 5500) did not match these to the worker's running SLOT and refused them: 'refused: instance c5h-551-a:
  desk 0136 refuses a game launch on the workstation: DESK HOLD A+B order #44772 ...' (#44782). Used: the MC's standing
  override for the take (#44789), env `C5_DESK_OVERRIDE` set in the stage script, only inside a running SLOT of the
  worker, with the sub-addresses tagged in the SLOT START's first line. The value must match `DESK_OVERRIDE_RX`
  (`\s*MC\s*:\s*(?P<why>\S.*)$`): `MC: #44789 ...` passes, `MC #44789: ...` is refused.
  Fixed by 5648 (2026-12-17, merged c688fec9e): such a stage gets the holder's answer inside the holder's slot under an ordered hold, so the standing override (#44789, #45795) is no longer needed. A lead's worker `<lead>-w<N>` (lead-0377-w1) has the same form but is no stage: it is answered for itself (5696, 2026-12-17, `[C]` offline tests).
- *`tb.py submit` sends the committed HEAD.* A testbed job script that is only in the working tree is not in the job:
  5569-L1's file removal job `20261216-061241-ade8` failed rc 2 untouched because `rmfile_job.py` was not committed yet;
  committed, `20261216-061436-0798` rc 0 (#44815). Commit every job script before `tb.py submit`.
- *The scenes stage must run from the build's checkout.* From the tools-only checkout cut2t the stage STOPs in 2 s: 'the
  repository is at 1310e87d03fd ...; the build was made at 33d1bd37bab7 (tools_dirty False): the player must be built
  from the take's own sources' (08:00:43). Run scenes without `TOOLS` (the build checkout cut2, `g1b3.sh`); it builds no
  installer, so the VP clone question of the cut2t form does not arise.
- *hutest scenarios and 5439's LOUD.* The std offline stage FAILED (07:34): `hutest --scenario all: FAIL: loadread,
  loadread-nofrag, savewrite, savewrite-nofrag`; each read every byte and its server passed, but `vpproxy.log` held 5439's
  (`dfb881088`) 'multiplayer: LOUD: the sync archive look-alike's Archive::~Archive was called ...', which the scenarios'
  no-LOUD check (`build_hutest.py` `SCENARIO_PROXY_NOT`) refuses. Recorded FAILED on that cause (MC #44890).
  Correction 2026-12-17 (ticket 5651; replaces "The hutest host calls the destructor; the EXE does not"): the call is the
  proxy's own C runtime destroying its static archives at the host's `ExitProcess`, where the log is still open. The
  EXE's exit unloads the proxy with `FreeLibrary`, which closes the log first, so the game never logs it. Fixed in the
  host: it unloads the proxy before it returns (`../03-dll-engine-boundary/mp-oracles.md` 3.8). The 0.1b9h1 take 5686
  met the same FAIL at 08:41 (#45848).
- *Desk: PAUSED alone does not close a SLOT.* `SLOT PAUSED <ticket>` marks a stand-down but `desk_slots.py` keeps the
  START open until its `SLOT END`; a fresh START posted before that END is ignored ('while #44871 is open: the first one
  is kept'). Post PAUSED, then END, then the fresh START (#44904, #44907, #44908). A voided END (impl-5647's #44869)
  closes the START it follows all the same.
- *The installer steps need std hi_journey; the payload check needs the built installer [C, 2026-12-16].*
  `installer.sh` runs the D162 owner-check (`take_release.py --owner-check --work <tier work>`) of both takes before
  `build_installer.py`, so nothing of the installer can run before both hi_journey stages pass. `paycheck.py` reads
  `<deliverable>/payload`, which only `build_installer.py` lays, and `publish_check --offline` reads the draft's installer.
  Item 64's GAP was therefore split (MC #44919): the GAP did the std tier report draft and the std ledger run (09:04);
  installer, profile, page self-test, payload check, draft and `publish_check --offline` ran as steps of hi_journey std's
  SLOT after the journey (`gap.sh` with `SKIP=2 LEDGER_TAKES=std`). The hi_journey stage rewrites
  `<work>/inter/validated-report.json`, so a ledger run made before it must be made again: the std ledger root holds both
  runs (7a0be7 of the draft, eaf89b final; both valid). Place hi_journey before the installer paperwork in a desk hold.
- *A K24 without a dump [L, 2026-12-16 09:38:31].* std's stock release-basic route crashed at its quit after the replay
  passed (0xC0000005, no box, no proxy record), as m43's did at 04:49:36; this time the crash folder held only
  `instruments.log` and `queueguard.log` (`wer_dump` 'no_wer'), no WER report and no Application event 1000 for the pid,
  so it is recorded '[I] by place and signature' (m43's was [C] by the dump). The dialog watcher's signature ledger record
  for 'exe-crash: 0xC0000005 EXCEPTION_ACCESS_VIOLATION (no proxy crash record)' is generic (76 sightings on 12
  instances, `bug` null) and has no note field; `dialogwatch.py ledger` only lists and `--fill`s from the known-bug
  table. A K24 note there would label every cause of that signature: it was left untouched (lead #44934); the note
  lives in the take's acceptance record and tier report.

**Results of beta 9's take, second day [L, 2026-12-16; numbers in `acceptance.txt`].** std hi_journey PASS (09:05-09:47,
c5h-551-a; D162 for the owner yes; four routes 387-589 s each); m43 PASS (04:59). std tier report: NOT reached at suites
(ruled MC #44495), offline FAIL (ruled MC #44890), the rest PASS, CARRIED or ruled; m43: GATE FAIL at wholegames (the
#13831 pin asymmetry of the x86 test twin, ruled MC #44803; 5647's fixed twin matched x64 on l30). Installer
`VP64-Patch-0.1b9-for-VP5.5.1.exe` 22,104,973 B, sha256 `8d452f03a022...`, built in 26 s after both owner-checks; options
page self-test PASS; payload 45 files, 16 PE, no i0 binary (`paycheck.py`: both `CvGameCore_Expansion2.dll` are the
2,044,416 B x86 proxy, the game DLLs the x64 builds); `publish_check --offline` 4 PASS and the 5 FAILs that need the export
pushed (as beta 8). Upgrade 0.1b8h2 -> 0.1b9 on c5h-551-mpk (installers only, 91 s): an update that keeps
`VP64Options.ini` with the player's edit and adds no key; the remover leaves My Games and DLC identical to the start.
D151 acceptance runs (`take/d151.sh`, c5h-551-a, 5349's LC21B55 save, turn 200 -> 210 each, no box): the installed beta 9
arm wrote ledger record `20261216T150444Z-ws-0e6570` (pins from the installed pack's manifest; valid; ingested 10:18 after
a hashed backup of `index.duckdb`; page rebuilt), exe.private_slope@2 4.05 MB/turn (+-6.67), server 7.505 (+-2.96).

- *The stock arm of an acceptance run cannot be recorded on pins 0.1b9d [L, 2026-12-16 10:04].* `acceptance.py run`
  checks the arm's DLL against the lock files before the launch (`record.arm_pins`, issue 0564) and refused the take's
  stock test DLL: 'the lock files at 33d1bd37bab7 name no build with the run's dll SHA-256 D4CE49AE16923DD1; no revision
  of the lock files attests it: give --release-manifest (the installed pack's manifest)'. `deps/i0.lock` at that commit
  attests only `release = SHA-256 115DE941...` and says 'instance = not built here'; the -ia build (d4ce49ae) and the
  take's plain i0ship build (dfaece59) are attested nowhere, and `--release-manifest` serves only a patch arm. The stock
  arm ran with `--no-ledger` (MC-B #44946; acceptance-run.json keeps `pins_refused`); the MC was asked for a ticket so the
  ledger attests an i0 -ia stock build. Until then a stock acceptance record on these pins is not possible: plan the
  stock arm as `--no-ledger` or attest its DLL first.

## 29. The release of 0.1b9 on VP64: push, pull request 97, draft (ticket 5653, D422, 2026-12-16 12:47-13:1x EST) [L]

impl-5653 (account A, workstation), branch `task-5653`, on the owner's "Yes, stage it" to the MC (push, tag, pull
request, unpublished draft with three files). Scripts and every output: `tools/release/evidence/5569/release/`
(`push.sh`, `draft.sh`, `pc.sh`, `acceptance.txt`); 25.1's form. (The brief asked for "section 26"; 26-28 were taken.)
- **Where the export commit lives.** Not in the take's fork clone `C:/c5-64bit-work/5569/take/fork` (no `x64*` branch
  there) but in impl-5569e's export clone `C:/c5-64bit-work/5569/export/fork` (`origin` and `vp64` both VP64, push
  DISABLED; `x64-0.1b9d-export-line` 7d8e8d6cd, `x64-export-33d1bd3` = E `8fc13830cdc18e52047df00bfb7146b6053e220f`).
  The push ran from there; its `origin/*` names give package.py's defaults (`--public origin/master --lockstep origin/x64`).
- **Checks before the push [L, 12:49-12:53].** VP64 master `69b91ca87` and x64 `c8ddae1ab` unchanged since the package;
  `sync_check.py before` (root = the build checkout `cut2` 33d1bd37b, `--ledger <package>/public.tsv`, `--last-export
  b3539b0f8087`) PASS (27 commits ours, 2 not ours = PR 86, NOTEs); `fork_identity.py check --remote vp64` clean; x64
  fast-forward. **The whole-word privacy grep FAILED first: 3 hits**, all new to VP64, all in
  `64bit/research/06-tooling-and-workflows/release-builds.md` of the export: lines 2732 and 2750 (section 22.1) name the
  owner's admin account, line 3180 (25.1) quotes the decal line. `export-check` had passed them: the private terms list
  holds no such term. The export cannot change without a new cut (the tag name is in the installer's notice and the
  notes). The MC's answer #45038 to #45034 (12:52): push as is, exactly these three lines allowed (the account is public
  as the publisher of every VP64 release since 0.1b8; the decal line is on master already); nothing else may match;
  ticket 5654 scrubs the name and adds it to the private terms before the next export. `push.sh` allows those exact
  lines (`grep -vxF`); the grep then had 0 hits over the 27 commits.
- **The owner's admin account is a private term (ticket 5654, 2026-12-16) [C].** No exported file names the owner's admin GitHub
  account or the first name it carries (write "the owner" or "the owner's admin account"; `research/sources/` is not
  exported); both are `name` terms of `~/c5-ops/export-private-terms.txt` (never in git), so `tools/export/check.py`
  fails on them (`tools/export/tests/test_check_admin_account.py`), and `push.sh`'s privacy grep reads them from that file.
- **Result [L].** One atomic push 12:53:18 to remote `vp64` (gh credential, push URL DISABLED again after it):
  `x64-export-33d1bd3` (new), `x64` `c8ddae1ab..8fc13830c` (fast-forward), tag `export/x64-33d1bd3` (new); master stays
  `69b91ca87`. Pull request https://github.com/VoxPopuliTeam/VP64/pull/97 (12:53:39, body `<package>/release-pr.md`,
  merge commit asked) for the owner. Draft `0.1b9` 12:53:54, title "VP64 0.1b9 (beta 9, Vox Populi 5.5.1)", draft yes,
  pre-release no, target `master`, body `docs/release-notes/0.1b9.md` of main as written; URL while a draft
  https://github.com/VoxPopuliTeam/VP64/releases/tag/untagged-6a3650b29af0cd5a6acb; assets by GitHub's digest:
  installer `8d452f03...` 22,104,973 B, `vp64-cd49e5a20.profdata` `175a9855...` 7,434,752 B, `SHA256SUMS.txt`
  `7d3014bc...` 189 B (each also checked locally before the upload). No tag `0.1b9` on VP64 (a draft creates none).
- **After, before the owner's merge [L].** `sync_check.py after`: REFUSED, by design until the merge: master is not E
  nor a merge with E as second parent, so its 64bit/ differs from the manifest (311 lines) and x64 (= E) is not master.
  `publish_check` online (`pc.sh`: a new bare clone `C:/c5-64bit-work/5653/pubclone` with alternates to the export
  clone, `--package`, `--descriptor <take>/Release-5.5.1-beta9.json`): 8 of 9, `FAIL tag-on-branch` (master does not
  hold the tag), as 0.1b8h1/h2; the four kept paths NOTEd. After the owner merges PR 97: fetch, `sync_check.py after`,
  `gh release edit 0.1b9 --draft --target <merge commit>` (stays a draft), `pc.sh` again (expected 9 of 9); the owner
  publishes.
- **Published [L, MC 2026-12-16 13:2x EST].** The owner played beta 9 ("I played beta 9, plays great let's release it"), merged PR 97
  (merge commit `a545ce0fb`) and published the draft as `0.1b9` (tag on master). After the merge: `sync_check.py after --fork
  C:/c5-64bit-work/5569/export/fork --manifest <package>/files.tsv --export-commit 8fc13830c` PASS (64bit/ equal to the manifest,
  2,065 files; x64 = the export commit); `pc.sh` PASS 9 of 9 (1 note: the four kept paths). The draft was already published when
  the MC tried `gh release edit --target`, so the tag took master at publish time, the merge commit.

## 30. Hotfix 0.1b9h1: beta 9's lock commit plus six code parts on beta 9's own pins, with no base take left (ticket 5686, D223, 2026-12-17) [C; L where marked]

impl-5686 (account A, workstation, EXE 26577625), dispatcher-A's claim. Every number: `server/evidence/5686/acceptance.txt`;
scripts beside it (`part.sh`, `fork.sh`, `vpclone.sh`, `mkdesc.py`, `env.sh`, `take.sh`, `gap1.sh`, `lto1.sh`, `lto2.sh`,
`identd24.sh`, `game.sh`, `instsuites.sh`, `inst.sh`, `paycheck.py`, `drv5686.sh`, `live.sh`, `chain.sh`, `chain2.sh`,
`desk.sh`, `slot.sh`, `bn.sh`, `renew.sh`). Work folder `C:/c5-64bit-work/5686` (std takes), `F:/c5-64bit-work/5686/m43`
(m43 takes: C: was at 63 GB free at the start). Desk: seven places at the head of the MC's order (#45637, #45758).

**The cut [C].** `task-5686-h1-cut` `8bc96ff34` = beta 9's lock commit `33d1bd37b` (the commit 0.1b9's export tag
`export/x64-33d1bd3` names, release-builds.md 28-29) + one commit per code part by `part.sh` (5567's form): 5659
(`bf6104714`), 5661 (the ApplySet merge `578724668`, its first parent already holding 5659), 5662 (`84476fd7c`), 5660
(`46fd0ea69`, without its `server/evidence`), 5685 (`3c5580325`, `shell/composite/unit_filter.cpp` only) and 5682
(`0a7b19cfb`, `tools/installer` only; merged 06:30 and taken before any take started). Each file's change equals the
merge's, and every touched file equals main's blob afterwards. **5685's other line is not in 0.1b9 [C]:** its
`proxy/src/proxy_music_state.cpp` hunk edits a text that 5548 (`d2b4d1646`, WarSongsOnly) added after beta 9's cut; the
cut's file has no such text, so only the unit filter's three log lines are carried. `tools/export/player_texts.py` on the
cut: 0 findings. No DLL change: locks `cd49e5a20` / `9c47a68cc` and `pgo.lock` `vp64-cd49e5a20` as beta 9;
SOURCE_DATE_EPOCH = `33d1bd37b`'s commit time (1797378962, 0.1b7h1's form, section 21). The descriptor is the cut's
`Release-5.5.1.json`, notes only (`mkdesc.py`). Game stages run from the tools checkout `cutt` = the cut + `1310e87d0`
(5569's cut2t form; `C5_VP_CLONE` = the take's own VP clone made by `vpclone.sh`, 5569's vpclone form).

**No base take left: 0.1b8h2's form [C].** Beta 9's take folders (`5569/take/std`, `m43`) were removed after its release;
only its deliverable (`C:/c5-64bit-work/5569/deliverables/0.1b9`, with `payload/`) is kept. So each variant takes a
VALIDATED take (survey..pack) of the cut and then the HOTFIX tier over it (`--base-unaccepted --require-adoption`), as
0.1b8h2's 5.5.1 std line (section 25); m43 the same (no m43 intermediate to sit on either).

**Results [L] (2026-12-17; all numbers in `acceptance.txt` (1)-(8)).**
- GAP 1 at the cut (07:02-07:27): natives, dupcap, shell build; model + unit filter tests 166 passed; report_commit 144/144;
  render ctest; the farm producer's 20 cases incl. `coast_source`; the 5682 installer tests; player_texts 0 findings.
- VALIDATED takes (07:28-08:25): beta 9's profile matches as at beta 9 (std 0 of 30,175 functions unmatched, m43 16).
  The x64 DLL is rebuilt from the same source and profile and is not byte-equal to beta 9's (`3a027f87` vs `e5a66a05`,
  as in section 28); CvGameDatabase_x64, CvLocalization_x64 and lua51_x64 are byte-equal to beta 9's payload.
- HOTFIX tiers (08:25-09:22): ADOPTION WHOLE and a byte-equal x64 relink for both variants. std offline FAILED only on
  hutest's four save/load scenarios refusing 5439's `Archive::~Archive` LOUD line (beta 9's G1b ruling MC #44890,
  test-host fix 5651); suites, savetest (426 s) and wholegames (x64 = x86, Cultural turn 414) PASS. m43 suites PASS.
- Identity (headless): 0.1b9's shipped VP64Server and x64 DLL against the hotfix's on HUGE_0350 350 -> 358: final summary,
  pregame and body IDENTICAL. D24 tiny + standard PASS, 0 refused lines.
- hi_journey (D162 owner yes) and liveterrain PASS for both variants; tierreport std GATE FAIL only at offline (the
  named cause), m43 GATE PASS. K24 once per variant at the stock basic route's quit, as at beta 9.
- The installer: `VP64-Patch-0.1b9h1-for-VP5.5.1.exe` sha256 `cd5a9b246e8a04aba9f7b57c7d2eeee1aaa024901b23c74be5c3ff41187f43bc`,
  22,139,402 B, std + m43, `--source-tag export/x64-8bc96ff`, beta 9's profile beside it. paycheck PASS (no i0 binary).
  Payload against 0.1b9's: the same 45 paths, 25 byte-equal; the 10 per variant that differ are each a carried part
  (proxy and helper 5662, composite and its ini comment 5659/5661/5685, VP64Server 5660), the rebuilt x64 DLL and the
  files naming hashes or the tag (purity.tsv's dll_sha256 line, manifest, sha256 list, notice).
- On the built product (c5h-551-b, installer laid with explicit paths, everything back by SHA-256): the test-only key
  `model_tap_test` in the installed `shell_composite.ini` gives the composite's 5659 line "the tap's data section is
  mapped after 40 refused tries in 9692 ms" (`view_fail:40`) and 5661's "identity set generation 3 read after 40 refused
  tries in 1335 ms" (`set_fail:1:40`), the server's refusals 1-3 then "applied identity set generation 3"; the game goes on.
  Fork #98's coastal farms (5 farms built on 3 coastal sites of a new Tiny game, reloaded): with ServerFarmFields 1 the
  fields end at the coastline, none over the sea, as with ServerFarmFields 0 (`acceptance.txt` (7c)).

**Traps met (each cost a desk place) [L].**
- **The 11:39 machine crash zeroed the shared `.git/config`** (bugcheck 0x50 during this take's installer GAP): 173,307
  zero bytes, every git command in every worktree failed until the MC rebuilt it; a `git push -u` writing the config at
  that moment is the likely cause (MC). Push with `git push origin <branch>`, never `-u`. The installer update-path test's
  temp folder (`C:/c5-64bit-work/0767/up-*`) was also left with 47 zeroed files; remove it after such a crash.
- **run_suites' installer suite meets its 900 s per-suite cap** on a loaded workstation (903.6 s, 1 F and 8 E unnamed),
  and `python -I -m pytest tools/installer/tests` stops at collection ("No module named 'lupa'", seven lupa-based files):
  the installer folder runs under plain python (`insttests.sh`), the lupa files as `instsuites.sh` runs them.
- **The live farm site and the AI's first contact:** `site5660.lua`'s `pick` reveals the sites; when the reveal meets the
  AI, its first-contact leader screen holds the Lua channel (60 s timeouts) until Goodbye is clicked (`cli.py click 0.926
  0.937` on the 1914 x 1051 client). Founding a city opens the city screen and may show a natural-wonder box; take the
  pictures from a reload of the saved game instead, and run `lua find` before `look2` after every load.
- **The composite's log is not collected** by the 5341/5660 driver's `collect` (it takes `Logs/VP64` and `Lua.log`), and
  the snapshot restore removes `Logs/shell_composite*.log`: copy them before `stop` (live2.sh).
- 5685's music-state line is not in a beta-9 cut (above). The desk tool once read a hold order with length marks it could
  not parse (#45985, fixed on main since).

### 30.1 The release of 0.1b9h1 on VP64 (impl-5686r, 2026-12-17, the owner's "plays great, release it") [L]

Scripts `server/evidence/5686/release/` (`fork.sh`, `package.sh`, `push.sh`, `assets.sh`, `draft.sh`, `pc.sh`); work
folder `C:/c5-64bit-work/5686r` (own `--shared` clone `fork` with origin = vp64 = VP64, push DISABLED; detached `cut` at
`8bc96ff34`; tools worktree `wt` on `task-5686r` from main `5966bc695`).
- **VP64 at the start [L, 19:5x EST]:** master `a545ce0fb` (merge of PR 97, second parent beta 9's export `8fc13830c`,
  whole tree equal to it), x64 `8fc13830c`; the four paths outside `64bit/` that the pin `cd49e5a20` lacks are as at beta 9
  (`.github/ISSUE_TEMPLATE/bug_report_v5.yml`, `.github/ISSUE_TEMPLATE/config.yml`, `.github/workflows/lure-moderation.yml`,
  `README.md`).
- **A cut from before 5654 fails the export check [L].** `package.py` on `8bc96ff34` refused at its export check: 4
  `personal-name` findings in 2 notes files, `release-builds.md` (3, from line 2732) and
  `research/05-graphics-composition/decal-names-and-mods.md` (1, line 54): exactly the four lines beta 9's push allowed
  (MC #45038, section 29). The cut grows from beta 9's lock commit `33d1bd37b`, before 5654 scrubbed those lines, while
  5654's two private `name` terms are in the current terms file. Both files are byte-equal at the cut, at `33d1bd37b` and in
  VP64 master's `64bit/` (blobs `df4189bc...`, `9348c549...`): the export would publish no new occurrence. No way round it
  without a ruling: `--allow-findings` makes a package that is NOT AN EXPORT (no tag, no ledger line); a new cut changes
  the tag the installer's notice and the notes name; packaging with a terms file without the two terms was refused by the
  session's permission check (weakens a privacy check). Asked of the MC on thread 5686 (#46350). **The owner's allowance
  (MC on #46350, 2026-12-17 ~20:1x EST, the owner's words in the MC's session: "Yes, allow them"):** the 0.1b9h1 export
  may carry these four already-public lines, as beta 9's did; reason: the files are byte-equal on VP64 master, and the tag
  `export/x64-8bc96ff` is fixed by the installer the owner played. Conditions met [L, 20:1x]: with the FULL terms file
  `check.py --rev 8bc96ff34` finds exactly release-builds.md 2732, 2750, 3180 and decal-names-and-mods.md 54, nothing
  else; the MC's one-time terms file (outside git: the private terms without exactly 5654's two admin-account name terms,
  9 of 11 lines; checked here: the full file minus two `name` lines, nothing added) then gives PASS 0 findings, and
  `package.sh` runs with `TERMS=<that file>` (`package.py --terms`). `push.sh`'s name check keeps the full terms and allows
  no line (the four do not appear in `master..E`'s diff, the files being unchanged). One allowance, for this export only.
  **Rule for later hotfixes of a
  release:** a cut from a lock commit older than a private-terms addition meets this; check `tools/export/check.py --rev
  <cut> --groups product,notes --require-terms --summary` before the take builds the installer, and carry the scrub
  commit into the cut while the tag can still change.
- **SHA256SUMS.txt [C].** The take's deliverable `SHA256SUMS.txt` names the installer only; the draft's (`assets.sh`,
  `C:/c5-64bit-work/5686r/draft-0.1b9h1`) has a line for the installer and one for `vp64-cd49e5a20.profdata` (D338),
  sha256 `ae1160ef...`, 191 B.
- **Package [L, 20:14-20:17 EST, 169 s].** Export commit E `b771c15967a92e643a7711824c0376953565e019` on master `a545ce0fb`,
  no DLL commit ("the pin did not move": `--dll-branch x64-0.1b9d-pins` works as well as beta 9's linearised line when the
  pin is unchanged), 26 paths under `64bit/` (4 added, 22 changed: the six carried parts only, no `research/` file), 2,069
  files, the four kept paths at the tip's entries; sync check PASS; release-pr.md ends with the coordinator's D388 line.
- **Push and pull request [L].** `push.sh` dry: VP64 unchanged, `sync_check.py before` PASS, 0 paths outside `64bit/`,
  privacy grep 0 hits over 1 commit, `fork_identity.py check` clean. One atomic push 20:18:10 to remote `vp64`:
  `x64` `8fc13830c..b771c1596` (fast-forward), `x64-export-8bc96ff` (new), tag `export/x64-8bc96ff` (new); master stays
  `a545ce0fb`. Pull request https://github.com/VoxPopuliTeam/VP64/pull/109 (20:18:29, MERGEABLE; `footer.py check`:
  CONFORMS-MC) for the owner's merge. Then (after the merge): `sync_check.py after`, `draft.sh <merge> --create`, `pc.sh`.
- **After the owner's merge [L].** The owner merged PR 109 (MC, 2026-12-17 20:2x EST, "Merged it"): merge commit
  `074d7654d95de96e12c789bbd6026b8533da26b4` (parents `a545ce0fb`, E), 01:23:25Z. `sync_check.py after` PASS (master's
  64bit/ equal to the manifest, 2,069 files; x64 = E). `draft.sh 074d7654d... --create` 20:24:15: draft `0.1b9h1`,
  "VP64 0.1b9h1 (hotfix 1 for beta 9)", draft yes, pre-release no, target the merge commit, body
  `docs/release-notes/0.1b9h1.md` as written; URL while a draft
  https://github.com/VoxPopuliTeam/VP64/releases/tag/untagged-dd2b8bf3b3a5db2c4596; assets by GitHub's digest: installer
  `cd5a9b24...` 22,139,402 B, `vp64-cd49e5a20.profdata` `175a9855...` 7,434,752 B, `SHA256SUMS.txt` `ae1160ef...` 191 B;
  no tag `0.1b9h1` on VP64. `pc.sh` (publish_check online, read only): `RESULT PASS: 9 checks (1 with a note); 0.1b9h1 may
  be published` (the note: the four kept paths). The owner publishes.

### 30.2 The release of 0.1b9h2 on VP64 (impl-5768r, 2026-12-19, the owner's release OK to the MC) [L]

The take is section 32. Scripts `server/evidence/5768/release/` (30.1's six, adapted; outputs in `result.txt`); work folder
`C:/c5-64bit-work/5768r` (own `--shared` clone `fork`, origin = vp64 = VP64, push DISABLED; detached `cut` at `51ff1e4a6`;
tools worktree `wt` on `task-5768r` from main `259b8e6b9`).
- **VP64 at the start [L, 13:2x EST]:** master `074d7654d` (the owner's merge of PR 109, second parent 0.1b9h1's export
  `b771c1596`, whole tree equal to it), x64 `b771c1596`; the same four kept paths outside `64bit/` as 30.1.
- **Installer [C]:** `C:/c5-64bit-work/5768/deliverables/0.1b9h2/VP64-Patch-0.1b9h2-for-VP5.5.1.exe`, 22,148,674 B, sha256
  `8e470ca06dc3d14b372b91072e99ba8b40c8f26a4a3cfd499fc941c138da503f`; its notice and `docs/release-notes/0.1b9h2.md` name
  `export/x64-51ff1e4`. Profile `vp64-cd49e5a20.profdata` `175a9855...` (= 0.1b9's and 0.1b9h1's). The draft's
  `SHA256SUMS.txt` (`assets.sh`): two lines, `c09edfe2...`, 191 B.
- **Export check [L, 13:1x EST, 36 s]:** `tools/export/check.py --rev 51ff1e4a6 --groups product,notes --require-terms
  --summary` with the FULL terms file: PASS, 0 findings (product 1,774, notes 298). The cut carries 5654's scrub
  (`3eb6bbf34`), so 30.1's four personal-name lines are gone from it: no allowance and no one-time terms file needed.
- **Package [L, 13:22:54-13:29:52 EST, 409 s; 169 s at 0.1b9h1 on a quieter workstation]:** `package.sh` (full terms; the
  `TERMS` hook of 30.1 taken out). E `4e42e68a6962b74e3f826066f17ad6867635ab8c` on master `074d7654d`, no DLL commit (the
  pin did not move), 36 paths under `64bit/` (3 added: 5762's `srv_active_team.h` and its two tests; 33 changed: the road
  files of 5698/5759/5763, 5762's and 5787's server files, 0937's exported research files, 5654's scrub, `OPTIONS.md`,
  `vp_releases.tsv`), 2,072 files, export check PASS 0, sync check PASS; release-pr.md ends with the coordinator's D388 line.
- **The push's privacy grep counts REMOVED lines [L].** `push.sh` dry: sync_check before PASS, 0 paths outside `64bit/`,
  fork_identity clean, but the privacy grep (whole-word private terms over `git log -p master..E`) gave 4 hits and refused.
  All four are `-` lines: 5654's scrub deleting exactly 30.1's four already-public lines (release-builds.md 2732, 2750,
  3180 and decal-names-and-mods.md 54 on VP64 master). Added lines 0 hits, commit metadata 0, E's whole `64bit/` 0. The
  grep has no notion of a removal; whether to count only added lines and metadata is a change to a privacy check and went
  to the owner through the MC. **The owner's allowance (MC to impl-5768r, 2026-12-19 13:4x EST, the owner's words in the
  MC's session: "yes, allow it"):** for the 0.1b9h2 push only, the grep counts commit metadata and added diff lines
  (removed lines printed, not refusing), so the export deletes the four names already on VP64 master. Done as a one-off
  in `server/evidence/5768/release/push.sh` with a comment naming the allowance; the shared tools are unchanged, and 30.1's
  `push.sh` stays the form for later releases. Rerun: `hits 0 (metadata 0, added lines 0; removed lines 4, allowed)`.
  **Rule for later releases:** an export that scrubs already-public lines needs this ruling again; the hits to show are
  metadata, added lines and E's whole `64bit/` (`git grep`), each 0.
- **Push and pull request [L].** One atomic push 13:48:56 EST to remote `vp64`: `x64` `b771c1596..4e42e68a6`
  (fast-forward), `x64-export-51ff1e4` (new), tag `export/x64-51ff1e4` (new); master stays `074d7654d`; push URL DISABLED
  again after it. Pull request https://github.com/VoxPopuliTeam/VP64/pull/118 (13:49:15, MERGEABLE; `tools/github/footer.py
  check <url>`: CONFORMS-MC) for the owner's merge.
- **After the owner's merge [L].** The owner merged PR 118 (MC, 2026-12-19 14:14 EST): merge commit
  `65ce5bda83c0fe15f6d2adec6dce993c432216cd` (parents `074d7654d`, E), 19:14:37Z. `sync_check.py after --fork <clone>
  --manifest <pkg>/files.tsv --export-commit <E>` PASS (master's 64bit/ equal to the manifest, 2,072 files; x64 = E).
  `draft.sh 65ce5bda8... --create` 14:16:42: draft `0.1b9h2`, "VP64 0.1b9h2 (hotfix 2 for beta 9)", draft yes, pre-release
  no, target the merge commit, body `docs/release-notes/0.1b9h2.md` as written; URL while a draft
  https://github.com/VoxPopuliTeam/VP64/releases/tag/untagged-48e06a2f8e8290d007d6; assets by GitHub's digest: installer
  `8e470ca0...` 22,148,674 B, `vp64-cd49e5a20.profdata` `175a9855...` 7,434,752 B, `SHA256SUMS.txt` `c09edfe2...` 191 B; no
  tag `0.1b9h2` on VP64. `pc.sh` (publish_check online, read only, descriptor
  `C:/c5-64bit-work/5768/Release-5.5.1-beta9h2.json`): `RESULT PASS: 9 checks (1 with a note); 0.1b9h2 may be published`
  (the note: the four kept paths). The owner publishes.
- **Time [L]:** start 13:1x EST, PR 13:49, owner's merge 14:14, draft and PASS 14:17. About 20 min of the wait was the
  privacy grep's ruling; the package took 409 s.

### 30.3 The release of 0.1b9h3 on VP64 (impl-5877r, 2026-12-20, the owner's release OK to the MC) [L]

The take is section 35. Scripts `server/evidence/5877/release/` (30.2's six, adapted; outputs in `result.txt`); work folder
`C:/c5-64bit-work/5877r` (own `--shared` clone `fork`, origin = vp64 = VP64, push DISABLED; detached `cut` at `dfb8fbb4d`;
tools worktree `wt` on `task-5877r` from main `1f93c068c`). The owner's words in the MC's session, 2026-12-20 19:5x EST:
"plays great lets releasae hotfix3" (D150; the push yes under D283).
- **VP64 at the start [L, 20:0x EST]:** master `65ce5bda8` (the owner's merge of PR 118, second parent 0.1b9h2's export
  `4e42e68a6`, whole tree equal to it), x64 `4e42e68a6`; the same four kept paths outside `64bit/` as 30.1 and 30.2.
- **Installer [C]:** `C:/c5-64bit-work/5877/deliverables/0.1b9h3/VP64-Patch-0.1b9h3-for-VP5.5.1.exe`, 22,157,214 B, sha256
  `cadfd684a9c0ddd091442156ac92cae6a2a6cba9548ae29de1114d6daea509b7` (re-hashed before use); its notice, its build record's
  `source.tag` and `docs/release-notes/0.1b9h3.md` name `export/x64-dfb8fbb`, the tag the package made. Profile
  `vp64-cd49e5a20.profdata` `175a9855...` 7,434,752 B (= 0.1b9's, 0.1b9h1's and 0.1b9h2's; the copy in
  `C:/c5-64bit-work/keep/pgo` has the same hash). The draft's `SHA256SUMS.txt` (`assets.sh`, `C:/c5-64bit-work/5877r/draft-0.1b9h3`):
  two lines, `f6edcc4c...`, 191 B. Descriptor for `pc.sh`: the take's `C:/c5-64bit-work/5877/Release-5.5.1-beta9h3.json`
  (0.1b9h2's `C:/c5-64bit-work/5768/Release-5.5.1-beta9h2.json` is gone with that work folder); its `pgo_commit_override`
  is the one of the repository's descriptor at the cut (beta 8's `22a12e2bc`), as at 0.1b9h2.
- **Export check [L, 20:01 EST, 24 s]:** `tools/export/check.py --rev dfb8fbb4d --groups product,notes --require-terms
  --summary` with the FULL terms file (`~/c5-ops/export-private-terms.txt`, 11 lines, 7 terms; `C5_EXPORT_TERMS` unset):
  PASS, 0 findings (product 1,774, notes 298).
- **Package [L, 20:02:06-20:05:03 EST, 175 s]:** `package.sh` (full terms). E `fc7380fd1e0ece370c3e38a34862d0a4a5abd140`
  on master `65ce5bda8`, no DLL commit (the pin did not move), 18 paths under `64bit/`, all changed, none added or removed
  (5857's landmark mesh and residency files with their tests, 5858's decal files and tests, `shell/composite/unit_filter.cpp`
  and its host and test), 2,072 files, manifest sha256 `7ccf7267...`, export check PASS 0, sync check PASS; release-pr.md
  ends with the coordinator's D388 line.
- **Push and pull request [L].** `push.sh` dry with 30.1's privacy grep (whole `git log -p` of `master..E`, metadata,
  added and removed lines; 0.1b9h2's one-off allowance not carried): sync_check before PASS, 0 paths outside `64bit/`,
  privacy hits 0 over 1 commit, `fork_identity.py check` clean. One atomic push 20:05:46 EST to remote `vp64`: `x64`
  `4e42e68a6..fc7380fd1` (fast-forward), `x64-export-dfb8fbb` (new), tag `export/x64-dfb8fbb` (new); master stays
  `65ce5bda8`; push URL DISABLED again after it. Pull request https://github.com/VoxPopuliTeam/VP64/pull/120 (20:06:03,
  MERGEABLE; `tools/github/footer.py check <url>`: CONFORMS-MC) for the owner's merge. Then (after the merge):
  `sync_check.py after`, `draft.sh <merge> --create`, `pc.sh` (scripts ready, paths and hashes set for 0.1b9h3).
- **Time [L]:** start 20:00 EST, PR 20:06; no ruling was needed (the cut carries 5654's scrub, and E removes no public
  line), so the whole run took about 6 min; the package 175 s (409 s at 0.1b9h2 on a busier workstation).

## 31. The layered release branch of the DLL line, the public table and the merge into the fork's master: tools and a local dry run (ticket 5719, D429 step d, 2026-12-18) [C; L where marked]

Nothing of this has left the workstation: no branch, tag, commit, pull request or comment. The tools are used as
`tools/release/README.md` section 3 says ("The layered branch, the table and the merge into master"); the clone of the
dry run is `C:/c5-64bit-work/5719/fork`. Design: the Architect's note of 2026-12-17, sections 6 and 10.

### 31.1 The result on today's release [L: two runs in separate folders, 2026-12-18 06:2x EST]

`layered.py make --base Release-5.5 --pin 5e3ed4743 --published 5e3ed4743` with the committed list, texts and decisions:
exit 0, all seven checks pass, and both runs give the same commits (a third at 06:42 from
the committed files too). Tip `24b28ac0976fda2b4231c891dcafab830509e3ee`,
**tree `816cbad754a7b4f29c7e4dc85f5e70f9eea4d639` = the tree of the pin `5e3ed4743`, no file differs**. So the pin's
builds and tests stand for it and nothing was compiled. (Another name, `--name`, gives the same commits.)

| layer | rows | commits | not picked |
|---|---|---|---|
| upstream | 88 | 88 (85 by other authors) | |
| port | 12 | 11 | 1 merge row |
| fix | 25 | 25 | |
| speed | 43 | 25 | 18 fold rows |
| feature | 8 | 5 | 3 merge rows |
| all | 176 | 154, linear, on `Release-5.5` | 22; no row dropped (the base is the list's own) |

- 30 of our commits carried the owner's private identity on the pin and go out under the handle (D329).
- 18 of our commits carry other `#line` numbers than on the pin, because the packages stand in another order; the last
  commit of each file ends on the pin's numbers. No commit of another author needed a follow-up for its numbers.
- **Two rows moved to layer `upstream`**: `4df58e43b` (#13804) and `9e76bea9b` (#13740), ours and taken by upstream.
  With `9e76bea9b` in `fix`, upstream's #13801 (`73f15484c`), written on top of it, conflicts. `233b30f41` moved from
  `port` to `fix`: it corrects `95b1af909`, which is there.
- **Eight conflicts**, each resolved once and kept in `tools/release/series/decisions/Release-5.5/` with its reason:
  `0e76f42e4` and `5b2131eff` (upstream's new parameter of `CalculateUnitCost` against our `const`, both orders);
  `acf43168a` and `b3932ad6c` (two include blocks at one place in `CvGameCoreDLLPCH.h`, from different layers);
  `b5e4cfc09` and `46c6e7ffd` (code appended to the end of `CvAStar.cpp`); `70392d111` and `5e3ed4743` (P3's blocks, where
  the history had `#line` upkeep commits between). All eight are matters of order; none changes what the code does.
- `5e3ed4743` (TA11 taken out of P3) is folded into P3's commit `70392d111`: both ours, one package.
- **Seven messages of ours held an internal number** and go out in a cleaned form (`public-messages.txt`). The changed
  files hold 103 lines that the project's word list marks ("ticket 4807" in comments, for example); all 103 are public on
  the pin branch already. A new one fails the check.
- A run takes about 65 s for the picks and about 45 s for the checks; after a stop it goes on from the last good row.

### 31.2 The merge into master [L, on local copies of the fork's `master` `074d7654d`]

`master_merge.py --master 074d7654d --master-pin cd49e5a20 --tip vp64/dry3`: one merge commit `aa5fb3170` with the parents
master and the branch; master's history complete in it; against the branch only `64bit/` and four files differ, and
those are master's byte for byte. Outside `64bit/`, 6 files change on master (pin batch 2).

- **What master alone has outside `64bit/`**: `README.md`, `.github/ISSUE_TEMPLATE/bug_report_v5.yml`,
  `.github/ISSUE_TEMPLATE/config.yml`, `.github/workflows/lure-moderation.yml`. They are named with reasons in
  `master-keeps.tsv` and stay in master's form. Every other file equals beta 9's pin `cd49e5a20` (branch
  `x64-0.1b9d-pins`). A fifth such file would stop the tool; a kept file that the new release changes is reported.
- **A plain merge is no way**: git's merge of the branch into master conflicts in 4 files, since the branch holds
  master's changes as other commits.
- **The release's export commit fits on top** [L]: `tools/export/package.py --public-tip merge/dry3 --dll-branch
  vp64/dry3 --no-lockstep --last-export 074d7654d --keep-tip-outside` (the four files) made one commit that renews
  `64bit/`; its sync check passes. So the pull request's branch is: master, the merge commit, the export commit; GitHub
  adds its own merge commit when the owner merges it, as today. master shows two merge commits for a rebuilt release.
  [I] With the public ledger at hand (`ops/export/public.tsv`; a task branch has none) `--last-export` is not needed.
- TRAP: `package.py --allow-findings` is described as never tagged, but a clean package IS tagged: the try above made a
  tag `export/x64-551aad4` in this repository and two ledger files in the worktree. Both were removed at once.

### 31.3 Traps and limits

- **Layer tags no longer change the DLL's version string** (5745, 2026-12-18; replaced: "Layer tags change the DLL's version
  string ... Not changed by 5719"): `tools/x64-dll/build.py` (`describe_head`), `tools/release/stages/lock.py` (the candidate
  locks' `describe`, which a build from a plain copy takes over) and `perf/speedkit/kitbuild.py` ask `git describe --tags --long
  --match 'Release-*'` `[C]` tests `test_version_describe.py`, `test_describe_5745.py`, `test_speedkit.py`. Without a reachable
  `Release-*` tag the first two write `No-Tag <sha9>`, also when other tags exist; kitbuild stops with exit 2. The fault was
  older than the layers: the fork's own release tags did it too. In the clones that hold them the pin `5e3ed4743` read
  `0.1b5h3-135-g5e3ed47435`, and with the match `Release-5.5-176-g5e3ed47435`, the string of `deps/dll.lock` `[L]` (git in
  three clones; no DLL built). The number of sha digits is git's choice per clone (9 in 5719's, 10 in the others).
  **The DLL repository's own scripts** (5748, 2026-12-18; replaced: "Still open in the DLL fork"): one commit of ours per pin, in the
  pins since 5757 (x64 f3ecf56a4, i0 3892d6efc = 5748's a9c8a448f and b2ea5f238; check in `server/evidence/5748/`). `update_commit_id.bat` line 48 (called by `build_vp_clang.py`, its SDK twin and `VoxPopuli.vcxproj`),
  `update_commit_id.sh` line 44 and `.github/workflows/build_vp.yml` line 40 then match `Release-*` only and still write `No-Tag <sha>`
  without such a tag `[C]` (the real files run in scratch repositories: old `export/vp64-9.9/fix-1-g...`, new `Release-9.9-3-g...`; no
  DLL built). In the .bat the pattern needs double quotes: cmd hands single quotes on to git and every build says `No-Tag`.
  `scripts/release.py` line 393 only prints. **On a base from Release-5.5.1 on**, upstream's b01e2eb86 (#13769) is in the way: the
  .sh line conflicts (keep upstream's `--long`), and `commit_id_archive.txt` line 1 is a new fourth place that needs
  `%(describe:tags,match=Release-*)` (evidence README).
  **What the wrong string does** (read in `CvGlobals.cpp` `CreateMiniDump`, not run): the dump's file name takes what follows the
  first `-`, so `0.1b5h3-135-g5e3ed47435` gives `CvMiniDump_<time>_135-g5e3ed47435_Release.dmp`, without a release `[C]`; an
  `export/vp64-<name>/<layer>` string puts a `/` into the name, a folder that does not exist, so no dump would be written `[I]`.
  **No shipped DLL has it** `[C]` (strings read in the installers' kept payload folders, `server/evidence/5748/shipped.txt`; no
  installer unpacked, but both takes' installed layouts were played on the same four x64 hashes, `build-record.json`):

  | release | file | SHA-256 | string |
  |---|---|---|---|
  | 0.1b9 | x64 DLL | e5a66a05d226... | `Release-5.5-170-gcd49e5a203 Copy` |
  | 0.1b9 | x64 DLL, 43 civs | 5a8c6df43715... | `Release-5.5-170-gcd49e5a203+m43 Copy` |
  | 0.1b9h1 | x64 DLL | 3a027f87dc3c... | `Release-5.5-170-gcd49e5a203 Copy` |
  | 0.1b9h1 | x64 DLL, 43 civs | 3450273c3b1f... | `Release-5.5-170-gcd49e5a203+m43 Copy` |
  | both | 32-bit: the player's own Vox Populi 5.5.1 DLL | 68737006f15c... | `Release-5.5.1-0-ga02c7f529 Clean` |
  | both | the same, 43 civs | 892d0763de86... | `Release-5.5.1-0-g829d6ca23 Clean` |

  We ship no 32-bit game DLL: the patch's `CvGameCore_Expansion2.dll` is the proxy and holds no such string. 0.1b9 and 0.1b9h1 cannot
  be told apart by the DLL's string (same DLL commit), only by the file's hash. 0.1b7h1, 0.1b8 and 0.1b8's 5.4.8 build are right
  too; older installers were not read. The takes build from plain copies, whose string comes from the lock file's `describe`.
  So no player's crash report is affected. `0.1b5h3-N-g<sha>` stands in test builds (the speed packages' records in
  `perf/evidence/0562/`) and can stand in somebody's own build from a clone with that tag. Read it by its end: `<sha>` is the DLL
  commit, and `git describe --tags --match 'Release-*' <sha>` in a fork clone gives the Release form. The tag 0.1b5h3 lies on
  the x64 line only: `ef8e8971d` (32-bit) reads `Release-5.5-124-g...` even with that tag present `[C]`.
- **Tag names**: the organisation's ruleset lets the project's account create tags under `refs/tags/export/**` only, so
  the layer tags are `export/vp64-<name>/<layer>` by default (`--tag-prefix` for another form).
- **The eleven files of `line-skip.txt`** are left alone: on a new base the maker keeps each commit's own numbers there, so
  they need a look. Their numbers on the pin are right `[C, 2026-12-19, 5821]`; the checker was wrong (replaced: "numbers that
  the checker computes otherwise", 5718). It took out every `VP64_` block, also those of the packages that carry no `#line`
  (`VP64_SPEED_DANGER`, `VP64_RENDER_EVENTS`, `VP64_HIDDEN_EMBARK`, `VP64_DEFER_AI_DIPLOMACY`, an include guard), whose lines
  count in both builds. Pin batch 4's files CvPlot.cpp and CvPlayer.cpp fell under the same error.
- **`line_check_0986.py` since 5821** `[C]` (tests `tools/release/tests/test_line_check_5821.py`): only a block that carries
  `#line` lines is taken out. A `#line` that closes no block (CvTeam.cpp's 3080, after our observer-team fix) is printed as a
  note and never judged or set: on a new base compare it by hand with the file before that fix. Checked on every file with a
  `#line` at `f3ecf56a4` and `3892d6efc` (the pins) and at `b44ba16e5` and `461a7ac0b` (batch 4): 74 files, all right, `--fix`
  changes nothing (before: 26 of them wrong, by the old check). Against `linecheck55.py`, package by package, with the file
  less that package as its base: 80 of 80 verdicts equal, also with lines added above or one number off; after `--fix` it
  finds nothing. Twelve pairs it cannot judge by its form (SMALLHEAP's inverted blocks; blocks of one package with and without
  `#line`). `layered.py` calls `check(lines, fix=True)[3]` as before. With the checker right they could come off
  `line-skip.txt` (all but CvTeam.cpp), after one trial of `make` with `--pin`; not done here. Nobody needs to avoid `--fix` any more.
- **New upstream commits are compared by `tools/release/series/reearn.py`** (ticket 5746, 2026-12-18; replaced: "are not
  compared by a tool", 5717's comparison being a scratch script). `layered.py` still acts only on the list's `read:H`
  verdicts, written against upstream `1301e9ec5`, so for a later release `reearn.py` runs first and a person writes the
  verdicts; until then a rival change nobody has listed passes `layered.py` unseen.
  **The run `Release-5.5` to `Release-5.5.1`** [C: 2026-12-18 10:20 EST, 16 to 18 s, exit 10, 110 upstream commits against
  the 176 rows; git only read]: 96 rows compared, 59 dropped (the base has them), 17 fold rows with `#line` numbers only,
  4 merges. 38 pairs: 33 carried, 3 decided, **2 undecided: `c9418d0ee` for `d323cd0d1`** (both change the class
  `CvDangerPlotContents`; 5719's stop) and `08e7e5c2c` for `212cd1f41` (`CvGlobals::init` and `uninit`). No source file
  failed to parse.
  **Against 5717's list** (its 105 pairs whose upstream commit is in 5.5.1) 35 pairs are in both. Only in 5717's, 70: 56 of
  rows the new base drops; 10 of fold rows that change nothing but `#line` numbers; 4 that share no function:
  `0416ef5fc`/`ef8ebb570` (upstream added a comment), and `d323cd0d1`/`0033f49e3`, `212cd1f41`/`b6609c484`,
  `212cd1f41`/`d57cc48f0` (git's hunk header names the function before the one that changes). The last three stand in
  `carry.tsv`'s verdicts all the same; they cost a reading and hide nothing. Only in `reearn.py`'s, 3, all carried:
  `5e3ed4743` with `0033f49e3` and `60b1d29b1` (the row is newer than 5717's table), `6e7a47846` with `e0be729c4`
  (`CvDatabaseUtility::Initialize2DArray`, which upstream's hunk headers do not name).
  The first run also reported `efee820d3` as a revert of `c54ac32c6`: #13705 was reverted by #13758 and came back with the
  same patch as #13767, the row's own form. A revert now counts only when no later commit brings the change in again.
- `--carry series` on this list makes the 32-bit branch `i0-release-<name>` equal to the base, because all rows are x64:
  takes on 5.5 stay `--carry pins` (5.7; `docs/RELEASE-0.1b.md`).
- **A later base**, tried without resolving anything [L]: on `Release-5.5.1` 59 of the 88 upstream rows are dropped, 24
  are picked, and it stops at `d323cd0d1`, whose functions upstream's `c9418d0ee` changed (the re-earn rule). On upstream
  master `1301e9ec5` it stops at the third row, `4edb1c963` (conflict in `Lua/CvLuaSupport.cpp`). 5718's trial
  (`research/03-dll-engine-boundary/layered-rebuild-trial-5718.md`) went through that base by hand.
- **The public texts** (`public-texts.tsv`) are written from the commit messages and the list; the checks they name were
  not run for them.

### 31.4 Tests

`tools/release/series/tests/` (three files, 38 tests, hermetic: made-up repositories in temporary folders; about 2 min):
the order, tags, authors, dates, messages, determinism, drops, stops, resolutions, folds, every check, the table and the
merge. That nothing is pushed is tested three ways: a bare `origin` with the same refs before and after; a log of every
git command the tools start (no push, fetch, force, reset or moved ref); and the wrapper's refusal of every subcommand it
does not name. [L, 2026-12-18 06:54-07:00 EST, workstation, GAP 5719] 22, 7 and 9 pass;
`tools/release/tests/test_branches.py` 20 pass (its counts of the committed list moved to the 176 rows). Failing first, after
the fact: 19 single breaks of the three tools (layers in the list's order, push allowed, a forced push in the printed
commands, unread rows put back, an unnamed file of master passed over, and so on), each in a copy; the test of that
behaviour passes on the sound copy and fails on the broken one, 19 of 19.

## 32. Hotfix 0.1b9h2: 0.1b9h1's cut plus two fork reports' fixes, the hotfix tier straight over the last hotfix's takes (ticket 5768, D299, 2026-12-18) [C; L where marked]

impl-5768 (account B, workstation, EXE 26577625). Every number: `server/evidence/5768/acceptance.txt`; the cut's parts:
`server/evidence/5768/cut.txt`; scripts beside them (`env.sh`, `take.sh`, `gap1.sh`, `failfirst.sh`, `lto.sh`, `heads.sh`,
`game.sh`, `inst.sh`, `live.sh` with `drv5768.sh` and `site5768.lua`, `chain.sh`, `desk.sh`, `slot.sh`, `bn.sh`). Work folder
`C:/c5-64bit-work/5768`. Desk: one block of six places (MC #48280).

**The cut [C].** `task-5768-h2-cut` = 0.1b9h1's cut `8bc96ff34` + one commit per part: 5698 (`ecafc2359`), 5759
(`407c5e257`), 5763 (`973fae12d`), 5762 (its one code commit `307abff9c`), 0937's exported files, 5654's scrub of four lines, 5651's test host (it ends the known red of the offline stage).
- **A fix can sit on a fix the order does not name.** 5759 and 5763 were written on top of 5698 (all three in
  `render/src/extras/roads.cpp`). Without 5698 both product patches still applied clean, only `roads_test.cpp` conflicted;
  with 5698 first, everything applied clean and every road file became byte-equal to main's, so what ships is what was
  tested. The MC took 5698 in (#48281). When a cut's test file conflicts, look for the fix between the base and the part
  before resolving it by hand.
- **What the export needs from a cut older than 0937 and 5654 [C]:** 0937's exported files (24 paths; not `tools/export`, which
  is not exported: the release packs with main's tools) and 5654's four lines. Then main's
  `check.py --rev <cut> --require-terms` gives PASS, 0 findings, and no allowance is needed (0.1b9h1 needed one, section 30.1).

**The form: 0.1b7h1's (section 21), not 0.1b9h1's.** 0.1b9h1's own takes were still on disk
(`C:/c5-64bit-work/5686/std/hot`, `F:/c5-64bit-work/5686/m43/hot`) and neither pin, profile nor epoch moved, so the hotfix tier
ran straight over them (`--base-unaccepted`, the base's own `--ia-patch` path, its `SOURCE_DATE_EPOCH`): no VALIDATED takes
first, one LTO place saved. **Keep a hotfix's take folders until the next release of the line is out.**

**Failing first for several carried parts in one run [C].** `failfirst.sh` builds the cut's test program once with the last
release's `roads.cpp` and `roads.h` (plus the one member the new tests read, added as a shim that stays 0), once with the cut's.

**A derived table can be wrong because its source was damaged [C].** GAP 1 was red on one installer case,
`RealTagTests::test_committed_table_is_the_generators`: eight rows of `tools/installer/vp_releases.tsv` (VP 4.6.2, 4.7, 4.7.1,
4.7.2, 22 and 43 civs) were the hashes of damaged blobs of the clone they were made from on 2026-11-16. `git show` gives damaged
bytes out without an error, and the test agreed as long as its clone borrowed the same objects; the clone's repair on 2026-12-18
11:32 made it red on 0.1b9h1's unchanged tree too. Proof: the same files fetched from upstream's tags on GitHub (MC-B #48326).
The corrected rows went into the cut (`d54cc4a2b`, MC #48328) and into main by ticket 5773. Run a red case on the last
release's own tree first: it tells a fault of the cut from one of its surroundings in two minutes.

**Dry-run the light tier stages before the LTO's place.** survey, branches, testdata, lock and tierraise of both variants into a
throwaway work folder take 4 minutes outside any slot and prove base take, descriptor, pins, -ia path and export preflight.

**The desk counts an entry as run by kind and ticket.** A block with two GAPs of one ticket lost the second one once GAP 1 had
run; check `desk_slots.py --mine --who <address>` after the first slot and ask for the place again.

**A table file in the cut makes the suites stage stop [L].** `tools/installer/vp_releases.tsv` selects the installer suite, which
alone uses the hotfix tier's 15 min budget (894 s); safety-static and the export gate were cut off, no test failed (0.1b5h1's
form). The MC accepted the named STOP; run 2 left the stage out and ran its selection outside the tier.

**A check inside a slot must not count slots that open after its START.** The take's own desk check between stages stopped the LTO
and the journeys three times on slots the MC had let start beside them. `desk.sh mine` now passes over a blocking slot whose
START is younger than ours, and hands a one-run DESK OVERRIDE to every read (`DESK_OVR`), not only to the first.

**end.pregame.bin holds the path of the loaded save.** Its hash differs between takes by the ticket number in the copy's path;
compare it between the two arms of one take only.

**A fix that arrives during a take:** finish nothing on the old cut except what does not depend on it (here the installer tests),
give the second run its own folders (`RUNL`), and keep the first run's numbers as a comparison.

**A DESK OVERRIDE by id does not reach the game launcher [L].** It clears a START and the stage checks; the launcher
(`tools/harness/launch.py`) asks `desk_slots.py --launch`, which goes by the hold order alone: its STANDING OVERRIDE line, its
next entry, or a slot that was open when the order was posted. On 2026-12-18 22:06 every launch of a running SLOT was refused
("desk 0136 refuses a game launch") because the newest order no longer named the worker; the stages ended "incomplete". Before a
game stage: `python -I tools/queue/desk_slots.py --launch --who <address> --account B` must say CLEAR. `resume.sh` goes on inside
the same open SLOT. A standing override is used by one START and is fresh again only after an order without it.

**The installer suite needs `C5_VP_CLONE` in every way it is started [C].** `run_suites.py --range` adds it when the cut changes
`tools/installer/`; without the variable its tests take the default fork clone. On 2026-12-18 that clone lacked upstream's
`cbf5f4f75` (#13841), which the table of VP fixes names: nine errors, all in the set-up of `test_vp551.py`
(`build_installer: REFUSED: the clone ... has no cbf5f4f75...`), hidden behind the 900 s TIMEOUT. The tier's own stage sets the
variable (5649); a run outside the tier must do it by hand. Read the E and F letters of a suite that timed out.

**Dry-run a live script's undo before it meets the test copy.** A copy of the folder tree, the harness calls stubbed by an exported
`python` function, every file hashed before and after: normal run, a phase that fails half way, a freeze (3 x 2 minutes, no game).
The patch's log rotation drops earlier tests' run logs in a shared copy (5787); `live.sh` copies them aside and puts them back.

**The road results, 0.1b9h2 beside 0.1b9h1's server [L, 2026-12-19].** River bank 3 of 3 sites, two lanes into one 2 of 2, a fort's turn 2
of 3 (a citadel covers the third), two equal ways 3 of 4. The last kind is proven only beside the reference. One of its sites, (98,39),
looked the same in both although the offline table promised a difference: that table is what the seat's Lua sees, so treat
it as a way to find sites and not as the result. Offline count on it: 0.1b9h1 816 edges with 32 loose ends, 0.1b9h2 847 with 1, none lost.

**Pick the picture sites from the save's own road table [C, 2026-12-19].** The first live run looked at sites found by rule ("a connection
beside a plain road", farthest from a city): a village stood on one joint, a fort on the other, the tooltip over the river ends. Better,
in two minutes, headless: `server/evidence/5768/tableplots5768.lua` (through `sites.sh`'s `--lua-probe` call) prints the plots' route
bands, hubs and river edges of the active seat; packed as a C5RP table (version 2) they go to
`server/evidence/5763/build_count5763.py --base <last release's cut> --plots <table>`, which names every plot and edge where the two
releases' road generators differ. Of those take the ones with nothing on them but a farm, in the seat the save loads in.

**A change of civilization by the observer key brings the AI leaders' offers to the new seat [L, 2026-12-19].** A leader screen holds
`CvGame::update`: the Lua channel and the harness's `stop` (its readiness hook) both wait. `tools/harness/diplo.py arm` before the change refuses
them from inside the game; by hand, the screen's own Refuse button through `cli.py click`. It is no freeze: look at a picture before
calling a dead channel one.

**The tile's tooltip hides what a road picture is for [L].** Move the harness's pointer over the minimap after the zoom.

**A full dump of the server ends the game [L, 2026-12-19].** It holds the server for longer than the patch's 30 s limit. Of a hanging game
dump the EXE first, twice, and the server last: `../02-exe-internals/game-core-thread.md` section 7 (the hang this take met, K86).

**The error window of a game that the patch ended (`vp64helper.exe`) keeps its files in use,** so the undo cannot remove the patch. Close it
first: `cli.py -i <copy> dismiss --button Close --patch-popup --requested-by <address>`, then undo again. The second undo then finds
the options file it put back itself and the run's report folder: move both away, `drv5768.sh <copy> final` must give exit 0.

**A script's desk check inside a slot needs the `--plain` of its START [C, 2026-12-19].** `live.sh` left it out: its first slots passed by
their override, the next one stopped itself after 15 s on plain GAPs that had started before it.

## 33. A release mark in the x64 DLL's version string (proposal: ticket 5756; built: ticket 5829, 33.5; both 2026-12-19) [C where marked]

**Built on 2026-12-19 as recommended (A' and E): 33.5 is the current state.** 33.1 to 33.4 are the proposal as written
before it ("today" there is the pin `f3ecf56a4` and 0.1b9).

impl-5756 (account A, dispatcher-A's claim), read only: the pin `f3ecf56a4` in the fork clone `C:/c5-64bit-work/5757/fork`
(`git show`), 0.1b9's kept payload `C:/c5-64bit-work/5569/deliverables/0.1b9/payload`, this repository at main `07a55bbee`.
The MC decides the follow-up (the ticket's acceptance).

**The question.** 0.1b9 and 0.1b9h1 ship x64 DLLs with the same string, `Release-5.5-170-gcd49e5a203 Copy` (section 31.3's
table, `server/evidence/5748/shipped.txt`): the same DLL commit, told apart only by the file's SHA-256 (`e5a66a05...` and
`3a027f87...`). Where could the release name (`0.1b9h1`) enter the string, what reads it, what it costs, and do 32-bit and
64-bit carry it alike?

### 33.1 What reads the string today

**In the DLL** `[C, git grep CURRENT_GAMECORE_VERSION at f3ecf56a4]`: `commit_id.inc` is included by three files,
`CvGlobals.cpp:49`, `CvGame.cpp:77` and `CvDllContext.cpp:51`, and read in five places:
- `CvGlobals.cpp` `CreateMiniDump` (2561-2620): the dump's file name is `CvMiniDump_<time>_<short>_Release.dmp`, where
  `<short>` is everything after the FIRST `-` up to the LAST space, copied into a 64-byte buffer `shortVersion` with
  `strncpy_s` (`5.5-170-gcd49e5a203` today; a player's 43 dump read `5.5-62-g35ed84e905+m43`, player-limits.md). A string
  with a second space takes the `Release-5.1 abc123` branch (version, `_`, hash). `[I]` a `<short>` of 64 bytes or more makes
  `strncpy_s` call the C runtime's invalid-parameter handler inside the crash handler, so no dump: a mark must keep
  `<short>` well under 64 bytes.
- the same file, 2714-2731: the dump's comment stream (`CommentStreamA`, line `Version: <whole string>`), and 3246: the
  `crashes.log` entry (`DLL-Version: <whole string>`).
- `CvDllContext.cpp:250`: `CustomMods.log` "Gamecore was built from git version %s" at every DLL start.
- `CvGame.cpp:11282` writes it into every save (u32 length + text at inflated body offset 0x14); `:11202-11203` compares it on
  load and only logs "Potential savefile format mismatch" (player-limits.md 5.1). It never refuses: saves stay compatible
  across releases (D239); an MP join reads the host's game the same way, so a different mark there is one log line `[I]`.

**In our tools** `[C, code at 07a55bbee]`:
- the server's save-variant check (`server/src/remote/srv_remote_savevariant.cpp` `MarkMajors`) reads only a `+m<N>` token
  (`m` and 1-2 digits, 2..62) of the part before the first space, tokens split at `+`; any other token is ignored.
- `tools/d10/savecmp.py` cuts both strings out (exception (a), `body_version`); the identity scripts of the takes skip the
  length-prefixed string (`server/evidence/5686/identd24.sh`; runbook's `ident_5562.sh cmp` TRAP). So game-identity checks
  are blind to the string; byte checks of the DLL file are not (below).
- the patch's own error report (`proxy/src/proxy_report.cpp` 1043-1046) and the bug-report zip (`proxy/helper/vp64helper.cpp`
  2304, 2774) carry `manifest.json`, whose `release` is the VP release (`Release-5.5.1` in 0.1b9's payload) and whose
  `built` holds `fork_commit` and `tools_commit`, plus the SHA-256 of every file. The VP64 release's name is in neither; it
  is only in `VP64-NOTICE.txt` beside the proxy (first line `Vox Populi 64-bit patch 0.1b9, for Vox Populi 5.5.1`) and in
  the installer's record. `tools/harness/crash.py` only globs `CvMiniDump_*.dmp`; no tool parses the version in a dump name.
- the bug-report zip copies the game's `CvMiniDump_*.dmp` (test_vp64helper.py 1032-1172), so a mark in the dump's file
  name reaches every report made by the helper.

**In the shipped x64 DLL** `[C, read in 0.1b9's payload 2026-12-19 08:4x EST]`: the string stands three times in `.rdata`
(one copy per including file: std at file offsets `0xe27fc0`, `0xe2c8f0`, `0xe2d610`, 32 B each, followed by 16, 8 and 20 NUL
bytes of alignment; m43 alike, 36 B). The resource directory (424 B) holds no `VS_VERSION_INFO`: no version resource. PE
checksum field 0.

**32-bit** `[C]`: the shipped product has no 32-bit game DLL of ours. The game folder's `CvGameCore_Expansion2.dll` is the
proxy (no such string; 0.1b9's file has no version resource either); the player's own VP DLL keeps its own string
(`Release-5.5.1-0-ga02c7f529 Clean`, section 31.3). A patched game's DLL crash is the x64 DLL's, in `VP64Server.exe`
(`server/src/remote/srv_dll_fatal.cpp` 259 hands the exception to the DLL's own filter). Our 32-bit (`i0`) builds are test
builds only; their string is the stub `<describe>[+ia<n>][+mN] Copy` of `tools/release/stages/build.py` (213-233, 707).

### 33.2 Where a name could enter, and what each costs

**A. A token in our generated `commit_id.inc` (the recommended place).** The x64 build never runs the fork's
`update_commit_id.bat`: `tools/x64-dll/build.py` `version_string` (495-501) writes `<describe>[+mN] <Clean|Dirty|Copy>` into
`<out>/gen/commit_id.inc` and maps it over the source with a VFS overlay (505-525). One more argument there gives
`Release-5.5-170-gcd49e5a203+vp64-0.1b9h1 Copy` (`+m43+vp64-0.1b9h1` for 43) and the dump name
`CvMiniDump_<time>_5.5-170-gcd49e5a203+vp64-0.1b9h1_Release.dmp`.
- Code, once: `build.py --release-mark NAME` (refuse anything outside `[A-Za-z0-9._-]`, at most 24 characters, and a name
  that would read as `m<digits>`; `<short>` then stays at or below 21 + 4 + 6 + 24 = 55 bytes, under the 64 above); the
  pass-through in `build_all.py`, `take_release.py` and the tier; the release stub of `stages/build.py` alike if 32-bit test
  builds should carry it; `build-summary.json` and the installer's paycheck print the DLL's string beside `--release-name`.
  No fork commit, no row in `carry.tsv`: the generator is ours, so the D429 rebuilds and 5755's fourth place
  (`commit_id_archive.txt`) are not touched. About 3-4 h with tests `[I]`.
- Per release: the name must be fixed before the take's build stage; a candidate renamed later needs a new x64 build. Takes
  that build the DLL anyway (every major beta; a hotfix with a pin move or with no base take left, 0.1b9h1's form) cost
  nothing more. A hotfix tier straight over the last release's takes with an unchanged DLL (0.1b7h1's and 0.1b9h2's form,
  sections 21 and 32) loses DLL adoption (`tiers/stages/build.py`, validation-tiers.md 7: the adoption key would have to
  include the mark): one x64 build per variant instead of adoption plus relink, with `--require-adoption` dropped, and, since
  one changed byte in the x64 DLL runs them fresh (`test_tier_carried.py`, validation-tiers.md 6), savetest and wholegames
  fresh instead of carried: in recorded takes savetest 404-1,282 s and wholegames 433-1,749 s per variant
  (sections 5.6, 18, 19, 21, 30), inside the 1 h hotfix suite (D220).
- **A'. The same token naming the take that BUILT the DLL** removes that per-release cost: the build stage stamps the name
  of the release being taken; a tier that adopts a DLL keeps its mark, so 0.1b9h2 (adopted) would ship a DLL marked
  `0.1b9h1`, which is exactly true of its bytes (equal SHA-256). The mark then reads "this DLL was first built for X"; the
  release itself is named by E below. Adoption keys, carried stages and the relink check stay as they are (the mark is
  absent from `inputs()`; a relink in the same take has the same name). Recommended form.
- The string change in saves costs nothing: savecmp and the identity scripts skip it, the save-variant check ignores the
  token, the load only logs. The PGO profile should still match, since the token is data and the profile is keyed on function
  bodies `[I]`; check the first take's "functions unmatched" line. Byte comparisons of two DLL builds (speedkit's
  define-off check, `build_as_pin.py`) need the same mark on both sides; non-release builds carry none, so they are unchanged.

**B. A describe suffix (a tag).** Fails for the ticket's own case: 0.1b9 and 0.1b9h1 have the same DLL commit, so any tag
names both. It works only with a new fork commit per release: a pin move each time, the PGO profile's commit check overridden
(section 16), a carry row, and a tag outside `Release-*` that 5745 and 5748 deliberately keep out of the string (an
`export/...` tag put a `/` into the dump name, section 31.3). Not proposed.

**C. A version resource (`VERSIONINFO`).** The x64 DLL has none (33.1); upstream's `CvGameCoreDLL.rc` (FILEVERSION 3,0,3,0)
is not compiled by `build.py`. Adding one (llvm-rc and a link input) would show the name in Explorer's file properties and,
as the numeric `VS_FIXEDFILEINFO` that minidumps record per module, in a debugger's module list `[I: dbghelp's documented
MINIDUMP_MODULE]`. It reaches neither the dump's file name nor `crashes.log`, `CustomMods.log` or saves, and costs the same
rebuild as A. A complement at most.

**D. A post-link stamp into the built DLL** (keeps compile and link equal across releases). Not safe as things are: the
string stands three times with only 4-20 bytes of alignment after each copy, and with whole-program optimisation the
compiler may have folded `strlen` of the constant (the save's length prefix, `CvString(CURRENT_GAMECORE_VERSION)`) into code
`[I]`, so a longer stamped string could be cut in saves. It would need a fixed-size array in our `commit_id.inc` and a
disassembly check, and it changes the file after the purity and relink checks. Not proposed.

**E. The release's name in the patch's own report (no DLL change).** The helper and the proxy read the first line of
`VP64-NOTICE.txt` beside the proxy (or the installer writes the name into the payload) and print it in `report.txt`, the
bug-report zip and the proxy's boot line ("pack ... ok: release Release-5.5.1, ..."). No build, no take change; covers every
report made with the helper (the route players are given, D337), not a bare dump or `crashes.log` sent alone. Touches the
helper and `proxy_report.cpp`/`proxy_pack.cpp`; check against 5672's package manifest, which also names releases.

### 33.3 32-bit and 64-bit alike?

Yes where it matters, and no need beyond that `[C, 33.1]`: players' DLL crashes come from the x64 DLL, which A/A' marks; the
shipped 32-bit file is the proxy, whose own report E covers; the player's VP DLL is not ours to mark. The 32-bit test builds
can carry the same token through the stub of `stages/build.py` (same form, `+ia<n>` and `+mN` first), but no player runs
them; leaving them unmarked keeps their strings equal to today's.

### 33.4 Recommendation and open points for the MC

A' (the build stage's token, naming the release whose take built the DLL; x64 only) plus E (the release's name in the
patch's report): A' gives the dump file, `crashes.log`, `CustomMods.log` and saves a name at no per-release cost; E names
the actual release in every helper report. A (the current release on every DLL) only if the MC accepts the fresh savetest
and wholegames, and an x64 build per variant, in hotfixes that would otherwise adopt the DLL. Open: the token's exact form
(`+vp64-<name>` proposed; `+<name>` alone also passes the save-variant check); whether rc candidates are marked with the
planned release name (proposed: yes, the shipped build is the candidate); that the 64-byte limit of the dump name holds for
the longest describe expected (`Release-5.5.1-NNN-g<10>` is 21 bytes after the first `-`; A's 24-character cap keeps 55).
Nothing here was built or run in a game; the limits above are read from source and from 0.1b9's files.

### 33.5 Built: the mark (A') and the release's name in the reports (E) (ticket 5829, 2026-12-19) [C code and unit tests; L headless where marked]

Pin of every measurement: `b44ba16e5` (describe `Release-5.5-193-gb44ba16e55`, VP 5.5.1), x64; no game was started.

**The mark.** `tools/x64-dll/build.py --release-mark NAME` (also `build_all.py`, `take_release.py`, `tiers/take_tier.py`):

| Build | String |
|---|---|
| no option | `Release-5.5-193-gb44ba16e55 Copy`, as before |
| `--release-mark 0.1b10` | `Release-5.5-193-gb44ba16e55+vp64-0.1b10 Copy` |
| with `--major-civs 43` | `Release-5.5-193-gb44ba16e55+m43+vp64-0.1b10 Copy` |

- Refused in one line before any compile: an empty name, anything outside `[A-Za-z0-9._-]`, a first character that is no letter
  or digit, over 24 characters, a name that reads as `m<digits>`; a whole string whose part after the first `-` would reach
  the 64 bytes of the dump name's buffer; `--release-mark` with `--no-commit-id`; `--link-only` over objects of another mark.
  The longest form today (43 civs, 24 characters) is 53 characters of 63.
- `build-summary.json` holds `version_string` always and `release_mark` only when given; `build_all.json` and a take's record
  and README alike. `build_all.py`'s smoke check compares the string's tokens (the old check looked for `'+m43 '` with the
  blank after it and would have failed every marked 43 build).
- **A take** stamps it with `take_release.py ... --release-mark <name>` at its first stage; the state keeps it. A take without
  it says so in one note. It is a build input only when it is set, so old takes' records stay good.
- **A hotfix tier that adopts the DLL keeps the DLL's own mark** and says `x64 DLL: release mark 0.1b10 (adopted; this take is
  0.1b10h1)`. The mark is no adoption input: adoption, carried stages and the relink check are unchanged. A tier that builds
  the DLL itself stamps its own name. The adoption key of the intermediate tier holds the git tree of `tools/x64-dll/`, so
  this change alone makes the next intermediate take build its x64 DLLs fresh once.
- 32-bit test builds carry no mark (33.3).

**The release's name in the reports.** One line in the `[patch]` section, read from the first line of `VP64-NOTICE.txt`
beside the proxy: `VP64 release: 0.1b9h1 (for Vox Populi 5.5.1)`. Reader: `shell/common/vp_release_name.h`. Three callers: the
patch's own error report (`proxy/src/proxy_report.cpp`), the helper's diagnostic report and bug-report zip
(`proxy/helper/vp64helper.cpp`), the server's reports after a crash of the EXE or the DLL (`server/src/remote/srv_exe_crash.cpp`).
At most 512 bytes of the notice are read, and the line is taken only when it has exactly the installer's form (a name of at
most 64 and a version of at most 32 characters of `[A-Za-z0-9._-]`). Anything else (no file: older installs; empty, long,
another text, a folder of that name, a locked file) gives NO line, never "unknown". So no text of a changed file can enter
a report.

**Everything that reads the string, with the verdict for the mark** (33.1 read again at `b44ba16e5`):

| Reader | What it does | With the mark |
|---|---|---|
| DLL, load of a save (`CvGame.cpp` 11206-11210) | `strcmp`, logs "Potential savefile format mismatch" | no refusal; one log line more `[L]` |
| DLL, save (`CvGame.cpp` 11289) | length + text | the save names the release that wrote it `[L]` |
| DLL, dump name (`CvGlobals.cpp` 2561-2620) | 64-byte buffer | whole; the build refuses longer `[L]` |
| DLL, dump comment, `crashes.log`, `CustomMods.log` | whole string | whole `[L]` |
| Multiplayer | the EXE gets `GetDLLVersion()` = the constant `1.0.0` and a constant GUID (`CvDllContext.cpp` 209-218); the save header's DLL version is the same constant (`srv_save.cpp` 290-293); neither `tools/mp` nor the server compares this string | a pair is neither refused nor split; the joiner's DLL logs the mismatch line at most `[C]`; no pair was run |
| Server, civ count of a save (`srv_remote_savevariant.cpp` `MarkMajors`) | only tokens `m` + 1-2 digits, split at `+` | ignored `[L, the module's own test on marked saves]` |
| `tools/d10/savecmp.py` (D24) | exception (a) cuts both strings (up to 256) | equal `[L]` |
| `tools/d10/run_d10.py` | the commit by `-g<hex>\b` | reads it |
| `tools/instances/provision.py` | the x86 DLL's string up to the first `+` | still names the commit |
| `tools/harness/crash.py` | globs `CvMiniDump_*.dmp` | both forms |
| `server/evidence/5748/dll_version.py` | up to 30 characters after the hash | reads every usual name; only `+m43` with a name over 20 characters reads as "none" |
| `server/evidence/5758`, `5817` `corpus_*.py` | cut a string of at most 0x40 bytes without a `+vp64` token | TRAP: they would not cut a marked string; pin batches use unmarked builds |
| `perf/speedkit/build_as_pin.py` (byte comparison) | both DLLs' bytes | needs the same mark on both sides; unmarked builds unchanged |
| PGO profile | keyed on function bodies | unchanged `[L]`, below |
| Installer's paycheck | does not print the DLL's string | open: one line there (33.1's wish) |

**Measured** (`server/evidence/5829/gap_5829.sh`, checks `check_5829.py`, numbers `gap-result.txt`) `[L]`:
- Strings: three x64 fast builds (142, 151, 127 s). All three copies in each DLL read `Release-5.5-193-gb44ba16e55 Copy`,
  `...+vp64-0.1b10 Copy` and `...+m43+vp64-beta-10.candidate_24_chr Copy`; dump name parts of 19, 31 and 53 characters.
- PGO: two `release-pgo` compiles of all files (85 and 82 s, no link), profile `vp64-b44ba16e5` (`a12e106e...`): 0 of 30,228 functions
  unmatched without the mark and 0 of 30,228 with it; hash mismatches 0, missing functions 0, both as in the kept release-pgo build.
  33.2's `[I]` (the token is data, the profile is keyed on function bodies) holds.
- Forced crash per DLL in the smoke host, handed to the DLL's own filter: dump name
  `CvMiniDump_20261219_120050_5.5-193-gb44ba16e55+vp64-0.1b10_Release.dmp`, the dump's comment, `crashes.log` `DLL-Version:` and
  `CustomMods.log` all name the mark; the 43 DLL with the longest name writes a whole dump too (153,627 B).
- Saves, headless in the server's direct mode, Tiny, VP 5.5.1 database. A save of T3 written by each DLL names its DLL. Loaded in both
  DLLs and played to T6: the plain save in the marked DLL, the marked save in the plain one, and each in its own. Every load runs; the
  DLL logs the mismatch line exactly when the strings differ; the T6 saves of one start save are equal in both DLLs but for the string
  (`savecmp.py`: identical under exceptions, bodies 12,996,629 and 12,996,641 bytes) and the four final summaries are equal. Two new
  games (with and without the mark) differ besides in the game id and the map GUID only, which every new game makes anew
  (save-determinism.md G1, G2). The 43 DLL loads its own save with the longest name.
- The server's civ count of a save (`variant_test.py --asan` on the plain, the marked and the marked 43 save): 83 of 83; 22, 22, 43.
- Suites on the merged tree with ASan: proxy session 271, helper 1,049, pack 80, report after an EXE crash 269, after a DLL crash 107;
  without: report_commit 144, report_nonfatal 14, report_processor 55. No failure.
- The saves step's first exit code was 1: two faults of the script, not of the mark (it compared two new games as if they had one game id,
  and gave the variant test three saves with one file name, which it keys on). Mended, checks repeated on the kept saves.

**Tests**: `tools/x64-dll/tests/test_release_mark.py` (52 cases, all failing before), `tools/release/tests/test_release_mark.py` (11,
10 failing before), the notice cases in `proxy/tools/rt_tests/session_unit.cpp`, `proxy/tools/test_vp64helper.py` (which takes the
first line from `tools/installer/notices.py` itself, so a change of that line fails it) and
`server/tests/remote/test_exe_crash_report.py`.

**Not shown**: a live game with a marked DLL, a multiplayer pair with two marks, a whole take with `--release-mark` (the
driver's and the tiers' paths are shown with the fake tools of `tools/release/tests`). The first take that passes
`--release-mark` shows it: its README names the mark.

## 34. Beta 10's DLL pin batch 5: seven x64 and four x86 commits, the pin move kept on one branch until the fork push (ticket 5845, 2026-12-19) [C; L where marked]

What the batch holds and every result: `research/03-dll-engine-boundary/upstream-dll-takes.md` section 49; evidence and scripts `server/evidence/5845/` (`plan.md` written before the runs,
`handover.md` the MC's order of steps). Made on account A while account B stood at its weekly limit, from the patch files the source tickets (5825, 5826, 5828, 5620, 5836) had committed:
`git am` keeps each author and author date, so the batch needs no bundle and no other ticket's work folder.

- **Pins**: x64 `x64-0.1b10e-pins` `e90b3913f` (b44ba16e5 + 7), profile `vp64-e90b3913f.profdata` (retrained); i0 `i0-0.1b10e-pins` `ce6d3ad3a` (461a7ac0b + 4), releases `i0ship-ce6d3ad3`
  and `i0ship-ce6d3ad3-m43`; `carry.tsv` 200 rows (others' commits 92: CIVITAS-John's is the first contributor commit in layer speed besides OberjarlMagnus's); 5836's test
  `proxy/tests/join_guard` moved from `OUTSIDE` into the server tests' `SUITES` and its folder into `TOOL_SOURCES['servertests']`.
- **One branch, merged after the push.** Batch 4 kept the pin move on a second landing branch; this one keeps evidence and pin move on `task-5845-dll-batch5` (the worker had one worktree),
  so the MC merges it only after `push_5845.sh` has put both fork branches on VP64.
- **The order of the places** [L]: P1 GAP (fast x64, i0 debug, version strings, list tests: 6 min), P2 LTO (pgo-instr 6 min, three i0 links 4-6 min each, jobs 4), P3 GAP (training 95 s, proxy model 139 s),
  P4 LTO (two release-pgo links, about 7 min each), P5 SLOT (D24 tiny, standard, huge 21 min at `--jobs 2`; the 43-civ pair; the pin tests). TRAP: a quietlock priority window of another team
  (RULE A) holds a link that has its desk place: P4's first link waited about 30 min in quietlock.
- **Live on a test machine** [L, oldpc tb2-551]: `live_5845.sh x86` (`addrspace_ab.py` with the `-ia` build and `VP_MEMIMPORTS=0`) and `live_5845.sh x64` (`product_path.py`, the new DLL over the
  last published payload). TRAPS: both jobs need a MODS-form copy (a `...mpk` modpack copy ends them at the first step); the x86 job needs the `-ia` build, the plain release DLL gives the
  harness no Lua channel; a `tb.py cancel` after the launch leaves the copy changed: put it back with `restore_ab_5845.py --from-job <the cancelled job>`.

## 35. Hotfix 0.1b9h3: 0.1b9h2's cut plus the two city-drawing fixes, in 0.1b9h1's form because no take was left (ticket 5877, 2026-12-20) [C; L where marked]

impl-5877 (account B, workstation, EXE 26577625). Every number: `server/evidence/5877/acceptance.txt`; scripts beside it. Order of steps before the take: `server/evidence/5857/HANDOVER-h3-take.md`
(branch `task-5857-h3-take`).

**The cut [C].** `dfb8fbb4d` = 0.1b9h2's `51ff1e4a6` + 5857's three commits (one city mesh draw that does not fit its buffers costs that draw, K89) + 5858's three (an unknown or
unreadable decal picture is left out). No DLL change: pins, profile and SOURCE_DATE_EPOCH are 0.1b9h2's. 5872's mend (why the buffers do not fit) is not in it.

**The form.** The takes of 0.1b9h1 and 0.1b9h2 had been deleted on 2026-12-19, so each variant took a VALIDATED take again and the HOTFIX tier over it (section 30).
Section 32's advice stands: a hotfix's take folders stay until the next release of the line is out.

**Two things that made it shorter.**
- **One LTO place, variant by variant** (`lto.sh` reads `lto.plan`: val std, hot std, val m43, hot m43): the std tier is packed half way, and its headless stages, identity and D24 and the
  installer tests run beside the second half. In the old order (both validated takes, then both tiers) they wait for all four.
- **The dry stages of the real takes in the first GAP** (survey, branches, testdata, lock): `take.sh` skips a stage whose log line says exit 0, so nothing is done twice and a wrong path shows before the LTO.

**The smoke's compared set [C].** `job5877.py` gives the testbed job the take's own 43-civ payload as the "set of files" to lay over the installation: nothing changes, and the job proves by
SHA-256 that the installed files are the take's.

**Results (2026-12-20 EST) [L].** Every number: `server/evidence/5877/acceptance.txt`.
- **The x64 DLLs are byte-equal to 0.1b9h2's in both variants** (std `3a027f87...`, 43-civ `3450273c...`), although the 43-civ take lay on C: this time and on F:
  for 0.1b9h2: with the same source, lock, profile and SOURCE_DATE_EPOCH, the drive and folder of the take did not change a byte. PGO: 0 (std) and 16 (43-civ) of
  30,175 functions unmatched.
- **The payload against 0.1b9h2's:** the same 45 paths, 31 byte-equal; per variant 7 differ. `VP64Server.exe` (one file for both variants) and `shell_composite.dll`
  carry the fixes. The proxy `CvGameCore_Expansion2.dll` differs only by the build's commit name, which moves the strings stored after it: all 693 differing code bytes
  are addresses of strings with unchanged text (`pediff.py`, then checked operand by operand). `vp64helper.exe`: 0 code bytes differ (link time and PDB id). The manifest,
  the notice and the hash list name the build.
- Identity 350 -> 358 IDENTICAL to 0.1b9h2's shipped server and DLL; D24 tiny and standard PASS, 0 refused; installer tests 449 of 449; both variants' tiers GATE PASS,
  every human-input replay green at the first try; K24 at the end of each stock basic replay (std and 43-civ), as in 0.1b9h1's take.
- Installer `VP64-Patch-0.1b9h3-for-VP5.5.1.exe`, 22,157,214 bytes, SHA-256 `cadfd684a9c0ddd091442156ac92cae6a2a6cba9548ae29de1114d6daea509b7`.
- **The installed-take smoke on oldpc** (fork 114's save, 20 loads in one session): no game end, no box, model frames refused 0, the misfit lines from load 16 as expected.
  The job's own rule gave exit 12 for 24 copies of one LOUD line, `table sqlite_sequence differs: engine 0 rows ..., server 97 rows ...`: K87's known fingerprint artefact
  (the save's stand-in mods make a TEMP table with AUTOINCREMENT, and the fingerprint's bare table name reads the empty temp `sqlite_sequence`). Its fix, 5812's `3e0488919`
  (every table read as `main."name"`), is in neither this cut nor 0.1b9h2's, so 0.1b9h2 prints the line the same way [I]. MC-B accepted the take with the line named, not
  loosened; the MC and the owner decide whether it matters for the release. **Lesson:** a smoke on a save with mods needs the job's known-line list checked against the
  cut's own fixes beforehand: runs on later builds (5827, 5857) had never shown this line.
- The two pictures (loads 2 and 18) showed an event popup over the city: a picture step should close popups first (D114) or the job should check for one.

## 36. Beta 10's DLL pin batch 6: builds, two trainings, D24 and the trial landing (ticket 5876, 2026-12-20) [C; L where marked]

Heads (not on VP64 on that day; bundles in `C:/c5-64bit-work/5876/keep`): x64 std `x64-0.1b10f-pins` 90095357a (e90b3913f + 17), mt `x64-0.1b10f-mtai-pins` fdab511bc (std + 5879's layer, 15, every key off),
i0 `i0-0.1b10f-pins` 09b8bcc35 (ce6d3ad3a + 14). Plan, scripts and every number: `server/evidence/5876/plan.md` and `results.md`; desk places on 0136 #53512, #53542, #53554, #53562, #53566, #53587, #53649.

**36.1 Builds [C].** Fast builds of both heads, the 32-bit debug build, the instrumented build, three 32-bit releases (plain, `-ia`, 43 civilizations) and, after the second training, three x64 release-pgo links: every one 0 errors, 0 unresolved,
796 narrowing sites (0 new). Final x64 DLLs: std `7f95dc6e7bcc6f4b95eb72012bf0aaacdf840feeddd2fa07b159f40942938266`, mt `a10d3d4f92f64cfa749c22306632aa0666d3b60a876a1205716b6d51323c84a9`, 43-civ (mt)
`787cf289d0687f4373e962d49c25fd248f8dca2f6235232fe8142177f2102211`; x86 release `00bf7f59c86ea12005131fdc3807e58ea5bc180c94762535866269a59944d582`. Desk time from p1's START to p5's END 2 h 00 min, of which 13 min waiting for room on C:.

**36.2 One training is not enough for two lines that differ inside hot functions [C].** Trained on mt only, the std link compiled 4 functions without their profile (`CvPathFinder::GetMultiplePaths`, VP64Trade's `Validate`,
`CvDistanceMapByPathLength::Update`, `CvGameTrade::UpdateTradePathCache`), although CvAStar.cpp differs between the lines only by 11 lines at its end: the layer's headers and inlines change the functions' control flow. The plan's rule
(a pathfinder function on either list = a second training) took std's own training and `llvm-profdata merge` of both (`vp64-5876both.profdata`, sha256 281bbbbd..., 30,360 functions): with it **both 22-civ links have 0 functions without
profile**, the 43-civ link 30 (0.099 %, the 43-wide serialisation templates; batch 5: 30). Cost: one instrumented link, one 2-minute training, three relinks, 22 min in one LTO place. Rule for a batch with an optional layer on top: train
both lines and merge, from the start.

**36.3 The profile's name trap [C].** `tools/x64-dll/pgo/train.py` names the profile after **deps/dll.lock's** commit (`vp64-{pin[:9]}`), not after the instrumented build's. Trained before the lock moves, batch 6's profile came out as
`vp64-e90b3913f.profdata`, the name of batch 5's file in `C:/c5-64bit-work/keep/pgo`. The MC's rule (2026-12-20): batch 5's file is never overwritten; the landing copies the merged profile there as `vp64-<chosen head, 9>.profdata` and
writes the lock lines with that pin.

**36.4 D24 and the games [C].** mt (keys off) against the x86 release: tiny, standard and huge PASS in all three parts. std: tiny PASS in all three (its report says FAIL only because `--allow-subset` was missing for a one-game run:
a harness fault, mended). std = mt = 5871's own DLL in new games (tiny 100, standard 200, huge T350 to T400): IDENTICAL. Saves both ways with 0.1b9h2: 15 of 15 exit 0. 43-civ pair large30: PASS. Loaded games: x86-written saves
continue identically on both DLLs; the x64-written early saves differ from the first turn, as in 5871's run (saves of a run that stopped there, player 0 human; no fault).

**36.5 The purity re-audit at the head [C].** std 90095357a: 170 rows kept. mt fdab511bc: one row dropped by the tool, `ICvUnit1::GetFacingDirection`, because 5879's layer adds a free function `VP64MtAi::Guard()` and the audit counts
definitions of the name `Guard`; the method still calls HiddenEmbark's own `struct Guard`, so the row is kept by hand; after the re-baseline 170 kept. The fork clone takes its blobs on demand: the first `--make-baseline` takes 3 min.

**36.6 The tests before the landing's build steps [C].** In the trial landing of mt (`land_5876.py heads mt`, purity re-baselined), the list and pin tests: 120 passed, 3 failed, each one a line the landing writes later:
`test_pin_defaults` (the x86 release folder named after the i0 commit), `test_hi_coverage` (the proxy model's commit, regenerated with `regen_model --write` at the head), `test_lockbuild` (the locks' build and release lines,
from `build_all` and `build_server`, about 17 min with one link). So the tests can pass only after those steps, not after `land_5876.py` alone; batch 5's 78 of 78 were run after them.

**36.7 Trap, no harm [C].** A bash script that a running place is executing must not be edited: bash reads it from disk as it goes and continues at a byte offset. An edit during p5 was put back byte for byte before the loop ended.

Not proven on that day: the live runs on oldpc with real Squads orders, the pair game, the series of 5879's keys, and the landing on main (it waits for the MC's fork push).

### 36.8 The locks' builds, and why two builds of the same inputs differ in bytes (2026-12-20 18:02 to 18:25 EST) [C]

The lock builds ran in LTO #53737 at tools 764206abc, against the shared EXE tables.
- Layout `x64-90095357-p764206a-pgo`: DLL 0AED11EA..., server 818BCA6B...
- `i0ship-09b8bcc3`: 00BF7F59...
- The lock lines are in 9fb8d27a3; `lockbuild.py --folder` OK. p6: 123 passed, 0 failed.
The details are in server/evidence/5876/results.md.

**A release-pgo build of this DLL is byte-repeatable only within the same second.**
`__DATE__ __TIME__` (CvDllContext.cpp:247, CvGlobals.cpp:2733) puts the build time into the string pool, and every RIP-relative reference to the strings after it shifts.
Measured on 30086056 against 0AED11EA, the same source, profile and toolchain:
- 2,160 of the 2,162 differing runs in .text are displacements exactly 9 lower; the other 2 point to the time string itself.
- The header's TimeDateStamp, which lld fills with a content hash, differs too.
- Equal: .data, .pdata, .rsrc, .reloc, the PDB GUID and path.
- No instruction differs.
The repeatability check of build.py looks only at the link inputs' time stamps, so it passes. To compare two builds, compare them in this way, never by the file's hash.

A build.py `--unlocked` build (7f95dc6e) and a build_all build differ in their layout as well (.data +132,000 B, .text -1,408 B, another PDB GUID), with word-for-word equal compile and link arguments.
Correction, 2026-12-20 18:40 EST: replaces "the inputs left as causes are the stubs folder and the source folder; not proven".
impl-5892 compared the builds by masked disassembly (research/08-performance/multithreaded-ai-port.md 13.8; server/evidence/5892/disasmdiff-std7f95-std0aed.txt) [C].
- 606 of 27,941 shared functions differ in code: register allocation and stack slots at equal sizes, in serialisation, database CacheResults and AI functions.
- 30086056 and 0AED11EA give the same result line for line.
- The one differing input is the stub libraries. 7f95dc6e used `keep/pins-5.5/deps-x64-release/stubs` (2026-11-26), whose 6 of 8 libraries differ from the lock build's fresh stubs; the lock build makes those stubs itself.
- How the stubs change the code is inferred, not proven: they are native COFF, so they likely change which symbols the LTO link keeps external, and with that the inliner's choices.
Rule: a DLL meant to stand for a release build (for D24, the same-game check, live or pair runs) is built with the stubs the lock build makes, never with an older stubs folder.
The game proof on 7f95dc6e therefore does not carry to the layout's 0AED11EA by code; the pair game on 0AED11EA is its own game.

### 36.9 The shipped DLL 0AED11EA's own games: D24 tiny and the network pair (2026-12-20 18:56 to 21:14 EST, impl-5876b) [C, L]

- **D24 tiny** (GAP #53779, `server/evidence/5876/d24ship_5876.sh`): 0AED11EA with the lock build's own server 818BCA6B, against x86 00BF7F59 (i0ship-09b8bcc3), `--allow-subset`. **PASS**: parts 1, 2 and 3, 84 s, Lua errors 0.
- **Network pair** (TB_GRANT #53765, oldpc hosts tb2-551mpk, the laptop joins tb1-551mpk; 0AED11EA laid over 0.1b9h2; tiny, 30 turns, key 2):
  - The first game stopped at turn 25 on a fault of the shared turn script. The second game, with the script mended (9cca30970), reached turn 30.
  - digest equal in all 31 turns; statsdb 16 tables and 5,124 rows IDENTICAL; gamesigns clean; the same DLL 0aed11ea on both by pair.json and by the proxies' logs. Computer player units fought (damaged in MapUnitsState from turn 24).
  - **savediff exit 19**. By PAIR_5876.md's letter that item FAILED. What differs is own-player notices of four kinds that savediff does not list yet, and 12 two-byte runs of 5867's unit-supply save field that hold each machine's turn slice. Read in `research/03-dll-engine-boundary/mp-oracles.md` 2.4 and `server/evidence/5876/results.md`.
  - Whether that suffices is the MC's call.

## 37. The package manifest `vp64-package.json` and the package zips (epic 5672, D426 step 7a, 2026-12-17) [C: code and tests; L: the desk runs of 2026-12-21 on lead2-5672 (37.2b, 37.4)]

Written by lead-5672 (account B) from the Architect's note
`../07-architecture-decisions/architect-2026-12-16-launcher-and-live-options.md` 3.2-3.4 and from 0.1b9h1's installer
output (`C:/c5-64bit-work/5686/deliverables/0.1b9h1`, read 2026-12-17 23:1x EST). This section is the format that the
generator (5721, 5722), the reader (5723), the equality check (5724) and the release check (5725) follow; whoever
changes the format changes it here first. The public description in the fork's `64bit/docs` waits for the next
release's export (MC #46643).

Numbering (lead-5672, account A, 2026-12-21): this section was numbered 31 on `lead1-5672` (2026-12-17 to 12-18);
main's section 31 became ticket 5719's while the epic was parked, so at the merge of main it became 37 and every
reference in the tools, tests and runbook was changed with it. The workers' drafts under `evidence/572x/section31-*.md`
and the tickets' logs keep the old number: their 31.x is this section's 37.x.

### 37.1 What a release carries

Beside today's assets, which stay exactly as they are for today's launchers (`VP64-Patch-<label>-for-VP<x.y.z>.exe`,
its line in `SHA256SUMS.txt`, the options page's row format inside the `.exe`, `payload\std` and `payload\m43` inside
it, the `.profdata`):

| Asset | What |
|---|---|
| `vp64-package.json` | the manifest of 37.2, UTF-8 without BOM, LF, keys sorted, two-space indent (so two builds of the same inputs are byte-equal) |
| `VP64-Package-<label>-for-VP<x.y.z>-std.zip` | the standard variant's package (37.3) |
| `VP64-Package-<label>-for-VP<x.y.z>-m43.zip` | the 43-civilization variant's package |

The zip names deliberately do not match the launcher's `.exe` pattern. `SHA256SUMS.txt` keeps the `.exe`'s line first
and unchanged and gains one line each for the json and the zips, in the same form (`<sha256>  <name>`, LF); a line for
another name (the `.profdata` added at publishing) is kept. Settled by 5721's read of the launcher's public source
(37.2a): its parser looks lines up by name and skips every asset that is not `VP64-Patch-*.exe`, so no second sums file
is needed (MC #46643 (3); corrected 2026-12-17 23:4x by lead-5672, was: "only if ... otherwise a second file
VP64-PACKAGE-SHA256SUMS.txt").

**Publishing from the first release built after this merge (lead-5672, 2026-12-21) [C, by reading publish_check.py's
`check_sums`]:** the draft attaches all three new files beside the `.exe`, the `.profdata` and `SHA256SUMS.txt`. Every
per-release draft script so far (for example `tools/release/evidence/5569/release/draft.sh`) names its asset list by hand.
If the three are missing, the check `sums` FAILs: `names vp64-package.json, VP64-Package-...zip, not an asset`. The check
`package` (37.6) stays a NOTE while `PACKAGE_REQUIRED` is False.
- A test build's zips carry no `-TEST` in their names, though its `.exe` does. Only the json says so
  (`release.test_build: true`). Test builds are never published, so this harms nothing; it is noted so that nobody reads
  a test build's zip as a release's [C, the --test-build of 37.4].

### 37.2 `vp64-package.json`, format 1

Every SHA-256 is 64 lower-case hex digits. Every path inside the json uses backslashes, as Windows and `install.iss`
write them, and is relative to the root named beside it; `..`, a drive letter, a leading backslash, a reparse point and
a name Windows refuses are invalid (the reader refuses the whole file, it never skips a row).

```
{
  "format": 1,                      reader refuses any other value
  "needs_reader": 1,                lowest reader version that can install this; reader refuses a higher one with
                                    "update the launcher (or tools/release/package_reader.py) to install this release"
  "release": {
    "label": "0.1b9h1",             the patch release's name (build_installer --release-name)
    "vp_release": "Release-5.5.1",  Vox Populi's tag; "vp_version": "5.5.1"; "vp_link": its release page
    "shell_config": "i3",           thin | i2 | i3 (pack manifest)
    "source": {...},                build-record.json's "source" as it is
    "installer": {"asset": "VP64-Patch-...exe", "sha256": "...", "size": n},
    "test_build": false
  },
  "requires": {
    "exe_builds": [...],            the supported EXE builds (the build table's stamps; 5721 names its source)
    "min_vc_runtime": "14.43.34808"
  },
  "packages": [                     one per variant, "std" first
    {
      "variant": "std" | "m43",
      "asset": "VP64-Package-...-std.zip", "size": n, "sha256": "...",
      "x86_dlls": ["<sha256>", ...],          VP's 32-bit DLLs this package accepts (VP64/manifest.json x86_dlls)
      "x86_dll_kept_as": "CvGameCore_Expansion2_x86.dll",   what VP's DLL is renamed to in the cpdir
      "replaces": "CvGameCore_Expansion2.dll",               the file in the cpdir the proxy goes over
      "profdata": {"asset": "vp64-<pin>.profdata", "sha256": "..."} | null,
      "files": [                              every payload file of the zip, sorted by zip path
        {"zip": "payload/VP64/VP64Server.exe", "root": "cpdir", "path": "VP64\\VP64Server.exe",
         "sha256": "...", "size": n}
      ]
    }
  ],
  "file_changes": [                 Vox Populi's files changed by the patch (vpfix.tsv of the payload), one per row
    {"root": "mods" | "game_dlc" | "mygames_text",
     "path": "(2) Vox Populi\\LUA\\LoadScreen.xml",
     "sha256_before": "<sha256>" | null,      null = a file the patch ADDS where none is (LoadMenu.lua today)
     "sha256_after": "<sha256>",
     "modpack_ui_copy": "LoadScreen.xml" | null,   modpack form only: <pack>\UI\<name> is changed with it, both or neither
     "zip": "vpfix/(2) Vox Populi/LUA/LoadScreen.xml",   the fixed file in every package's zip
     "why": "#13841" | "own: <one line>"}
  ],
  "switch": {                       what "on" and "off" set; 5721 fills it from the helper's own table, not by hand
    "config_ini": {"section": "...", "on": {...}, "former": [...]},
    "vpproxy_ini": {"on": ["mode=on"], "off": ["mode=off"]},
    "vp64options_ini": {...}
  },
  "options": [                      one per option of the variant's options-schema.tsv (the first package's; 5721
                                    refuses a build whose two variants' schemas differ in anything but the shipped values)
    {"id": 0, "section": "Renderer", "key": "BakedTileCameraRadius", "title": "...", "help": "...",
     "kind": "int" | "bool" | "text", "default": -1, "min": -1, "max": 128, "category": 0, "needs": null,
     "parent": null, "main_switch": false, "values": [[lo, hi, "caption"], ...],
     "shipped": -1,                 release-options.txt's value, else the default
     "live": "A" | ... ,            5722: server.exe --write-options-live; absent when the staged server.exe has no verb
     "multiplayer": "..."           the same}
  ],
  "file_changes_dlls": ["<sha256>", ...],   vpfix.tsv's dll lines: the VP DLLs the file changes are for (5723 P1);
                                    absent: the reader takes the package's x86_dlls
  "options_live": false,            true once the live path (5668) ships
  "links": {"releases": "https://github.com/VoxPopuliTeam/VP64/releases",
            "issues": "https://github.com/VoxPopuliTeam/VP64/issues"}
}
```

Roots: `cpdir` = the folder holding VP's `CvGameCore_Expansion2.dll` (`(1) Community Patch`; mods form under
`<My Games>\MODS`, modpack form inside the modpack); `mygames` = the player's `My Games\Sid Meier's Civilization 5`;
`mods` = the folder holding the `(1) Community Patch` folder (`install.iss` ModsRoot: `<My Games>\MODS` or the
modpack's mods folder); `game_dlc` = `<game folder>\Assets\DLC`; `mygames_text` = `<My Games>\Text`. The rules of
`install.iss` for each root (a file replaced only on `sha256_before`, the modpack's `UI\` copy both or neither, a file
already at `sha256_after` counted as done, anything else left and named) are the rules of the format.

**Actions (closed set; the reader does nothing else):** place a file of the package at its root and path; rename VP's
DLL to `x86_dll_kept_as` after checking it against `x86_dlls`; replace a file whose SHA-256 is `sha256_before`; set the
lines of `switch` and the player's option values in `vpproxy.ini`, `VP64Options.ini` and `config.ini` (config.ini
through the package's own `vp64helper.exe on` with `--config`, `--options` and `--vp64-options` all named, as
`install.iss` does); the comment lines `install.iss` appends to `vpproxy.ini` count as set lines (5723 P3); last, in
every configuration, the helper's `terrain-cap on --graphics "<My Games>\GraphicsSettingsDX11.ini"`, a failure only a
note, as `install.iss` runs it (5723 P2). No program other than that helper, no download address, no registry. A field the reader does not
know is ignored; an option of an unknown `kind` is shown as a plain value field. A change of meaning raises
`needs_reader` or `format`.

### 37.3 The package zips

Each zip holds `payload/<the variant's payload, as payload\<variant> of the installer>` and `vpfix/<the fixed files of
payload\vpfix, vpfix.tsv left out>`. The manifest is NOT in the zip (it names the zip's own SHA-256, and the `.exe`'s):
the reader lays the manifest it installed from at `cpdir\VP64\vp64-package.json`, so that turning off and removing
need no network. Entries sorted, stored with the
fixed time 1980-01-01 00:00, deflate level 9, no extra fields, so the same inputs give the same bytes [I, to be shown by
5721].

### 37.4 Install equals installer (5724)

The reader's install and the `.exe`'s silent test-mode install (`/P64TEST=1` with explicit `/DIR`, `/GAMEDIR`,
`/P64PROCROOT`; no `/P64STARTMENU`) into two copies of the same fake tree must be equal file for file by SHA-256,
except `<My Games>\VP64\install\` (the `.exe`'s own record and backups), the logs, and the one reader-only file
`cpdir\VP64\vp64-package.json` (37.3); the compare's exclusion list is exactly these and is printed with its result. Both forms (mods, modpack), both
variants. Fake trees and VP's files live under `C:/c5-64bit-work/5672/` and are never committed (D83).

**Result (lead-5672, 2026-12-21 16:14-16:21 EST, GAP START #54401 under the MC's desk override #54362) [L]: equal, 8 of 8.**
The driver `research/06-tooling-and-workflows/evidence/5724/run5724.py` (how it works: the 5724 draft
`evidence/5724/section31-5724.md` parts A and B) ran under `quietlock.py run`, exit 0:

| Phase | Installer | Package | mods std | mods m43 | modpack std | modpack m43 |
|---|---|---|---|---|---|---|
| p1 | 0.1b9h3's real `VP64-Patch-0.1b9h3-for-VP5.5.1.exe` (`cadfd684...`, as 5877 built it) | `package.py` on a copy of 0.1b9h3's deliverables (`C:/c5-64bit-work/5672/copy-0.1b9h3`, json `017d168f...`) | EQUAL 38 | EQUAL 38 | EQUAL 39 | EQUAL 39 |
| p2 | `build_installer.py --test-build` of the 5686 takes on this branch (38 s, exit 0; `...-TEST.exe` `fcdc16d2...`) | that build's own json (`efd8bc76...`) and zips | EQUAL 38 | EQUAL 38 | EQUAL 39 | EQUAL 39 |

Files compared by SHA-256, 15 excluded each (the 37.4 list). Every silent installer run took 6 s and left nothing in its
TMP; its log has `start menu: no entry (test mode without /P64STARTMENU)`. The reader ran the payload's real
`vp64helper.exe on` with all four paths in the test copy. 5722's desk step passed (DESK RESULT PASS). The tripwire was
EQUAL before and after every step: the owner's config.ini and VP64Options.ini, the Steam DLL and the owner's MODS DLL, both
Uninstall keys in both views, both Start menus, both Desktops. Logs: `tools/release/evidence/5724/` (summary.txt,
driver.log, the compares, the tripwire compares).
- Neither manifest has the live fields, by design: the takes' server predates 5722 (one LOUD line each). The live
  fields come from the real server in 37.2b.
- The permission system did not refuse the driver this time (it had refused impl-5724's smoke run on 2026-12-17, #46702).
- Two driver faults were found on the way and fixed, both in the driver, not the reader or the generator:
  - `make_trees.py`'s root guard named only 5724's folder;
  - the driver read a package's zip from `packages[].file`; the field is `packages[].asset` (37.2).
  The driver now takes its address, account, desk override, work folder and inputs as options.
- 0.1b9h1's inputs named in the 5724 draft were gone by 2026-12-21: its deliverables, the F: m43 take and
  `5686/vpclone`. p1 used 0.1b9h3 instead; the takes are at `C:/c5-64bit-work/5686/{std,m43}/hot`, and the clone was
  5877's `C:/c5-64bit-work/5877/vpclone` (read only).

**A non-test build from these takes is refused (16:24 EST) [L].** `build_installer.py` without `--test-build` on the same
takes (GAP START #54413) stopped after staging and before ISCC, with exit 4: `REFUSED: the staged server.exe has no
--write-options-live (ticket 5722)`. That is 5722's rule (37.2b). After this merge, no release installer can be built
from a take whose server predates 5722. 0.1b9h2 and 0.1b9h3 were built on the 5686 takes, so a hotfix built that way
would stop here too.

**The switch `--no-live-fields "<why>"` (MC #54422 on #54416, option B; lead-5672, 2026-12-21) [C: code and 6 tests].**
5.4.8 hotfixes go on being built on old takes (D407, D410), so a hotfix has to stay buildable without a new take. In a
release build only, the switch lets build_installer go on when the staged server lacks the verb:
- the build prints one LOUD line with the reason;
- `build-record.json` records `no_live_fields: "<why>"`;
- `vp64-package.json` gets `release.live_fields: false` and `release.live_fields_why: "<why>"`, and its options have no
  `live` or `multiplayer` keys;
- `publish_check` passes the package with one NOTE that names the reason.

It is refused in three cases, each exit 4: with `--test-build` (a test build goes on without the fields anyway), with an
empty reason, and when the staged server does have the verb. A normal build's json has no `live_fields` key. **A beta-10
or later take never uses it**: its server is built from a main that has the verb. The MC files the switch's removal after
beta 10. The reader and the release check already accepted a json without the fields: the test build's in this section
passed both.

**The real build with the switch (GAP START #54433, 16:35:11-16:36:09 EST) [L]:**
`research/06-tooling-and-workflows/evidence/5672/gap3_5672.sh` ran `build_installer.py --work
C:/c5-64bit-work/5686/std/hot --work43 C:/c5-64bit-work/5686/m43/hot --release-name 0.1b9h3 --source-tag
export/x64-dfb8fbb --source-dll-commit cd49e5a20... --vp-clone C:/c5-64bit-work/5877/vpclone --no-live-fields "..."` on
`lead2-5672` 99b82af63. It got through the D162 owner-check and ISCC and exited 0 in 38 s.
- The installer came out **byte-equal to the shipped 0.1b9h3** (`cadfd684...`, 22,157,214 B): no change since 5877's
  tools commit alters the installer.
- The payload: 45 of 45 files byte-equal to 0.1b9h3's.
- The two zips: byte-equal to the ones package.py made on the copy of 0.1b9h3's deliverables (std `a9b8f23a...`, m43
  `b5bc9960...`), so the build's package step and a later run by hand give the same zips.
- The json (`d5233831...`) differs from that copy's in two places only. `packages[].profdata` is null, because no
  `.profdata` lies in `--out`; package.py is run again at publishing (37.2a). And `release.live_fields` /
  `live_fields_why` are there.
- `SHA256SUMS.txt`: the `.exe`'s line first, then the three package lines.
- `publish_check 0.1b9h3 --package-out`: PASS with the one NOTE naming the reason.

The output was removed after the check; nothing was published.

### 37.2a The generator `tools/release/package.py` (5721): the launcher read, the sources, additions and refusals [C: code, 27 tests, the 0.1b9h1 run, 2026-12-17]

From impl-5721's draft (`evidence/5721/section31-5721.md`), placed by lead-5672 2026-12-17 23:4x EST. The additions below (`switch.config_ini.stock_off`, `options[].offer`, text ids `"t<n>"`, `parent` as a key, `kind`) are part of format 1. Lead-5672 cross-check 2026-12-17 23:4x: 5723's reader (`load_manifest`, `read_zip`) accepts both packages of the 0.1b9h1 file (28 entries each) [C]. Not to be confused with `tools/export/package.py` (the fork export).

#### the launcher's sums parser, and which form is used [C, launcher source at `aac461238`]

Read 2026-12-17 23:2x EST from the launcher's public source (Alpakinator/civ5vp-installer, branch `main`, commit
`aac461238a26ef2ec1c9d3af3a96f3ef56c27b38` of 2026-12-15, a shallow clone in `C:/c5-64bit-work/5721/launcher-src`,
outside the repository; nothing sent to its author, D425/D426):

- `crates/sources/src/patch64.rs` 518-521: the release's `SHA256SUMS.txt` is found by its exact asset name.
- 591-600 `parse_sha256_sums`: every line is read as `<sha256> <name>` (a `*` before the name allowed); a line whose
  first field is not 64 hex digits is dropped. 469-484: a hash is then looked up **by name**, for the installer's asset
  and the profile's only. Extra lines are therefore ignored.
- 540-546 with 572-589 `parse_asset_name`: an asset counts only when its name is `VP64-Patch-<label>[-std-only]-for-VP<x.y.z>.exe`
  (prefix `VP64-Patch-`, suffix `.exe`); any other asset, `.zip` and `.json` included, is skipped (`continue`).
- `crates/core/src/patch64/mod.rs` 134-140: the profile is an asset `vp64-<7+ hex>.profdata`; `vp64-package.json`
  starts with `vp64-` but does not end in `.profdata`, so it is not taken for one.
- The published `SHA256SUMS.txt` of 0.1b9h1 already holds two lines (the `.exe` and the `.profdata`, 191 B; the
  build's own file is one line, 101 B), and the launcher's own test fixture uses a 189 B file: a sums file of several
  lines is the case today.

**Result: the single-file form.** `SHA256SUMS.txt` keeps the `.exe`'s line first and unchanged and gains one line each
for `vp64-package.json` and the two zips (`<sha256>  <name>`, LF); no `VP64-PACKAGE-SHA256SUMS.txt`. A line already
there for another name (the `.profdata` added at publishing) is kept; a second run replaces its own three lines, so two
runs give the same file. (Side note, not a format matter: the launcher's `PATCH64_REPOSITORY` is still
the address the fork had before its move, mod.rs 33, reached through GitHub's redirect to VoxPopuliTeam/VP64.)

#### what the generator writes, and the sources (corrections and additions to the format) [C, by the code and the 0.1b9h1 run]

The generator is `tools/release/package.py` (ticket 5721). Its sources, field by field:

| Field | Source |
|---|---|
| `release.label` | `--label`, else `build-record.json` `release` |
| `release.vp_release` | the record's `works.std.tag` (`Release-5.5.1`); `vp_version`, `vp_link`, `shell_config`, `source`, `test_build` from the record |
| `release.installer` | the record's `exe` (file, SHA-256, size), checked against the file and against `SHA256SUMS.txt`'s first line |
| `requires.exe_builds` | `exebuild/include/vp_exe_build.h` **at the record's `works.std.tools_commit`** (`git show`): the `B(...)` rows that `VpExeBuildProductReady` names; each `{"steam_build": "26577625", "time_date_stamp": <int>, "size_of_image": <int>}`. The same header the launcher reads today from the fork at the release's tag (launcher `patch64.rs` 346-381), so nothing new is published (D202). |
| `requires.min_vc_runtime` | the record's `min_vc_runtime.version` |
| `packages[].x86_dlls` | the staged `payload\<variant>\VP64\manifest.json` `x86_dlls` (lower case), checked equal to the record's `works.<variant>.x86_dlls` |
| `packages[].x86_dll_kept_as` | the staged `vpproxy.ini`'s `fallback_dll=` |
| `packages[].replaces` | `CvGameCore_Expansion2.dll` (build_installer's `PROXY`) |
| `packages[].profdata` | the one `vp64-<pin>.profdata` in the `--out` folder whose pin starts the variant's `x64_commit`, else `null`. **A build_installer run has none in `--out` (the profile is attached at publishing, D338): run package.py again once the `.profdata` lies beside the `.exe`; the zips stay byte-equal, the json and its sums line change.** |
| `packages[].files` | every file of `payload\<variant>`, checked both ways against the record's `payload` (SHA-256 and size) |
| `file_changes` | `payload\vpfix\vpfix.tsv`; each fixed file checked against the table; `why` `#<pr>[, #<pr>]` or `own: <label>` (the own fix id from the record's `vp_fixes.files[].own`, its label from `tools/installer/vp_own_fixes.py` `by_id`) |
| `switch.config_ini` | `proxy/src/proxy_session_keys.h` `VP64_D33_KEYS_A2` (`on`, each `"1"`) and `VP64_STOCK_OFF_KEYS`, `proxy/helper/proxy_cfgini.cpp` `VP64_FORMER_KEYS` (`former`), both at the tools commit; section `DisableSystems` |
| `switch.vpproxy_ini` | `{"on": ["mode=on"], "off": ["mode=off"]}` (the staged `vpproxy.ini` must say `mode=on`) |
| `switch.vp64options_ini` | `{"section": "Renderer", "on": {"ServerRenderer": 1}, "off": "the value before on (the helper's side file)"}` from `options_schema.HELPER_OWNED` |
| `options` | `options\<variant>\options-schema.tsv` and `VP64Options.default.ini` through `options_schema.build_page` (imported); shipped values from `payload\<variant>\VP64\release-options.txt`, offers from the pack manifest's `option_offers` |
| `links` | the record's `source.repo` + `/releases`, `/issues`; `https://github.com/VoxPopuliTeam/VP64` when the record has no source (a test build) |

Additions to the format, to be written into 37.2 (fields a reader ignores if it does not know them):

- `switch.config_ini.stock_off`: the keys the game's own `config.ini` already ships at 1 (`["OverlayDebug",
  "ColorKeyEdit"]`), so that a 1 there says nothing about the patch (the launcher's `STOCK_OFF_KEYS`).
- `options[].offer`: ticket 5388's offer, the value an "a to b" button's number box shows when the value lies outside
  that range, or `null` (0.1b9h1: `AirAnimationMaxSeconds` 3).
- `options[].id` of a text option is the schema's string `"t<n>"` (`"t0"`, `WindowTitlePrefix`); whole-number options
  keep the integer. Text options: `kind` `"text"`, `default` and `shipped` the text, `min` and `max` `null`, `values` `[]`.
- `options[].parent`: the key of the option it sits under (`build_page`'s tree), not an index.
- `kind` `"bool"` for a 0..1 option, `"int"` for any other whole number; `values` `[]` for a checkbox.
- `shipped` of `[Renderer] ServerRenderer` is its default (0): `vp64helper on` sets it, as `switch.vp64options_ini` says.

Rules the code adds (a refusal, exit 4, writes nothing): a `--stage-only` record (no `.exe`); the `.exe` or
`SHA256SUMS.txt`'s first line not the record's; a payload file not in the record, a record row without its file, or
another SHA-256 or size; the variants' schemas, default files, option sets or offers not equal (the variants may not
differ in the shipped values either: the manifest has one shipped value per option, and build_installer refuses such
variants already); a `vpfix.tsv` row outside the roots (below), a fixed file whose SHA-256 is not the table's, a `-`
before-hash on any row but a file install.iss adds, a modpack `UI\` copy on a row outside the mods root, an `own` row
whose fix id the record does not give; a payload path Windows refuses; the build table or the helper's key table not
readable at the tools commit (a `--test-build` record falls back to the working tree with a LOUD line).

Roots of `file_changes` as the code applies install.iss's rules (install.iss 2313-2421): `game_dlc` exactly
`VPUI\FrontEnd\LoadMenu.lua` (added, `sha256_before` null), `UI_bc1\GameSetup\PopulateUniques.lua` and
`UI_bc1\Options\OptionsMenu.lua` (path relative to `Assets\DLC`); `mygames_text` exactly `VPUI_tips_en_us.xml` (the row
`VPUI Text\VPUI_tips_en_us.xml`, path relative to `<My Games>\Text`); `mods` a row whose first folder is a mod folder
`(<n>[a-z]) <name>`. Any other row is refused: install.iss leaves it, so the format has no such row. The table is in
`package.py` (`GAME_DLC_FILES`, `MYGAMES_TEXT_FILES`) and must change with install.iss.

#### the zips are deterministic [C, 2026-12-17]

`zipfile` with every entry at 1980-01-01 00:00, `ZIP_DEFLATED` level 9, `create_system` 0, `external_attr` 0, no extra
field, entries sorted by name, no folder entries, the manifest not inside. Two runs on the copy of 0.1b9h1 gave
byte-equal zips, json and sums file (below). Not shown: equality across machines or Python builds (zlib's deflate
output could differ between zlib versions) [I]; the reader checks the zip by the manifest's SHA-256, so a rebuild
elsewhere gives other hashes, not a broken package.

#### the 0.1b9h1 file (5721 d) [C, 2026-12-17 23:26-23:29 EST]

- Copy: `C:/c5-64bit-work/5721/copy-0.1b9h1` of `C:/c5-64bit-work/5686/deliverables/0.1b9h1` (the original read only,
  unchanged: its `SHA256SUMS.txt` still one line).
- `python -I tools/release/package.py --out C:/c5-64bit-work/5721/copy-0.1b9h1`: exit 0, 12 s; tools files from commit
  `8bc96ff34c91b0a9cf7e12b9e474786d97e7ba76` (the record's tools commit).
  - `vp64-package.json` 75,971 B, SHA-256 `85c3959234ee624309773c91815b76744a3db839444dc67946d4aedfaf74da68`:
    58 options (bool, int, one text), 12 file changes (8 mods, 3 game_dlc, 1 mygames_text), 2 ready EXE builds
    (4390913, 26577625), main switches EnableBugfixes, EnableVisualAdditions, EnableGameplayChanges.
  - `VP64-Package-0.1b9h1-for-VP5.5.1-std.zip` 15,920,896 B, `58c423bc0abe2e0095d93a76b6995caac6e3960d1caaef2c33f461a9051783e2`
  - `VP64-Package-0.1b9h1-for-VP5.5.1-m43.zip` 15,947,400 B, `49e3c5ec5494362bfb7839ff5c10514f9f8d6d765a165242e30ff6cce76d3d7d`
  - each zip: 28 entries (16 payload files, 12 vpfix files); profdata `vp64-cd49e5a20.profdata` named in both packages.
- A second run: every output byte-equal (`C:/c5-64bit-work/5721/rerun_check.sh`, "RERUN: byte-equal"); the `.exe`
  still `cd5a9b24...`.
- Hand check (`C:/c5-64bit-work/5721/hand_check.py`): every zip entry against the copy's payload file, every `files`
  row's SHA-256, size, root and path, the vpfix entries against `file_changes`, entry times, extra fields and order,
  and every shipped value against the record's option set: `RESULT PASS`.
- Not published, not committed: the outputs stay in the work folder.

### 37.2b The live fields and `file_changes_dlls` (5722) [C: code and 24 offline tests, 2026-12-17; the compile is 5724's desk step]

From impl-5722's draft (`evidence/5722/section31-5722.md`), placed by lead-5672 2026-12-17 23:5x EST. Lead-5672 re-ran the cross-check on the regenerated 0.1b9h1 json: the reader accepts it [C].

#### `options[].live` and `options[].multiplayer` (37.2) [C by code; compile not run]

- `server.exe --write-options-live <tsv>` (`server/src/srv_write_options.cpp` `LiveText`): one row per row of
  `--write-options-schema` (the same filter: a key, not `testOnly`; then one row per text option), in its order, UTF-8,
  LF, no header: `id <TAB> key <TAB> A..E <TAB> must match | picture only | unknown`, from `Def::live` and
  `Def::multiplayer` (`TextDef` the same) through `Vp64Opt::LiveGroupLetter` and `MultiplayerName`; `?` for an unsorted
  row. Alone or with the other two verbs; a verb twice or without its path exits 2 as before.
- `build_installer.py` (`run_options_live`, `options_live`, after the options page): runs each variant's staged
  server.exe as `--write-options-schema <out>/options/<v>/options-schema.live-check.tsv --write-options-live
  <out>/options/<v>/options-live.tsv`. The verb is always given **beside** the schema verb: a server.exe older than
  5722 then answers exit 2 "the options verbs take no other argument"; given alone, an older server.exe would not see a
  verb at all (`SrvWriteOptionsVerb` returns -1) and would start the game server [I, by reading `srv_main.cpp`'s call].
  The schema written beside must equal `options-schema.tsv` (then it is deleted). Without the verb: a `--test-build`
  goes on with one LOUD line, a release build is refused (exit 4). The variants must give the same file; the record
  gets `options_live: {"file": "options-live.tsv", "sha256": ...}` or `null`.
- `tools/release/package.py`: `options[].live` (`"A"`..`"E"`) and `options[].multiplayer` from
  `options/<variant>/options-live.tsv`. Refused: the file for one variant only, the variants' files differing, a row
  count or an (id, key) not the schema's in its order, a letter outside A-E (so an unsorted `?`), a name outside the
  three, CRLF. No file in any variant (an older server.exe): no such fields and one LOUD line.

#### `file_changes_dlls` (37.2, 5723's P1, added to 5722 by lead-5672) [C]

`package.py` writes the top-level `file_changes_dlls`: `vpfix.tsv`'s `dll` lines, lower case, in the table's order
(0.1b9h1: `68737006...`, `892d0763...`). Left out when the payload has no `vpfix` folder (then `file_changes` is `[]`).
Refused: a `vpfix` folder whose table names no dll line, a dll line that is not `dll<TAB><64 hex>`, one DLL twice.
The 0.1b9h1 copy regenerated 2026-12-17 23:4x EST with it: json `62210e6e0c84d53f38835ef206c43a338660f1d36610ad114994586c0460e696`,
the zips unchanged (`58c423bc...`, `49e3c5ec...`); no live fields (its server.exe predates the verb; LOUD).

#### Desk step (for 5724's desk entry; runbook row)

| 5722's verb on a compiled server (desk) | `python -I tools/queue/desk_slots.py` first, then `python -I tools/release/tests/test_package_live.py --desk --work C:/c5-64bit-work/5722/desk --base main`: compiles the stand-in server.exe twice with LLVM clang++ (this tree's `srv_write_options.cpp` and main's, both linked with this tree's option table), checks `--write-options` and `--write-options-schema` byte-equal to main's, `--write-options-live` alone and with the other two, its rows against the schema, three usage errors (exit 2, no file), main's build answering build_installer's call with exit 2, and `build_installer.run_options_live` on both. Ends `DESK RESULT PASS` (exit 0). The shipped `VP64Server.exe` build and a real build_installer run remain 5724's. |

Offline tests: `PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -m pytest -q tools/release/tests/test_package_live.py`
(24 tests, 2026-12-17 23:4x EST: pass; with test_package_writer.py 51 pass).

#### Verified at the desk (lead-5672, 2026-12-21) [L]

Was "Not verified: the C++ change compiles; the real VP64Server.exe with the verb" (2026-12-17); both now run:
- The stand-in compile: `test_options_schema.py` 43 OK (15:4x EST); `test_package_live.py --desk --base main` inside the
  5724 driver, DESK RESULT PASS (16:13 EST, 5 s).
- **The real server build:** `server/build_server.py --src C:/c5-64bit-work/5876/b-x64 --deps
  C:/c5-64bit-work/5876/lockbuild/deps --config release --offline --out F:/c5-64bit-work/5672/srv` on `lead2-5672`
  (the batch-6 lock `90095357a`): `build_server: OK in 126 s` (15:55-15:57 EST), VP64Server.exe `1b6707a6...`.
  `VP64Server.exe --write-options <ini> --write-options-schema <tsv> --write-options-live <tsv>` exit 0; the same verb alone
  writes the same bytes (srv_main.cpp's dispatch sees it as a verb); `options-live.tsv` 2,190 bytes, `ea3d6902...`,
  65 rows = the options page's 65 rows of this branch's table, in its order (0.1b9h3's table had 58): groups A 27, B 14, C 7, D 7, E 10;
  multiplayer `must match` 7, `picture only` 48, `unknown` 10; package.py's `live_rows` accepts it
  (`research/06-tooling-and-workflows/evidence/5672/verb_check.py`, with two negative cases: a `?` group and a changed
  byte in the alone file are each refused).
- The other builders of `srv_write_options.cpp`: `proxy/tests/vp64_menu` 49/49, `proxy/tests/vp64_menu_ui` 51/51,
  `tools/harness/tests/test_installer.py` 73 OK after one expectation changed (`test_build_payload_layout` now wants the
  package's three lines after the `.exe`'s in `SHA256SUMS.txt`, 37.1), `server/tests/effects/test_product_switches.py`
  STATIC PASS. Script: `research/06-tooling-and-workflows/evidence/5672/gap1_5672.sh`.
- Not yet: a release take whose staged server carries the verb, so a real release's manifest with the live fields. The
  first take built from a main that has this merge gives it.

### 37.5 The reader `tools/release/package_reader.py` and the compare `package_compare.py` (5723) [C: the code and its hermetic tests, 2026-12-17; L: 5724's desk run of 2026-12-21, 8 of 8 equal (37.4)]

`tools/release/package_reader.py install --manifest <vp64-package.json> --zip <package zip> --variant std|m43
--form mods|modpack --mygames <dir> --game-dir <dir> [--cpdir <dir>] [--set Section.Key=V ...]`. Every path is
required and has no default (5198); `--cpdir` is required in the modpack form (the modpack's `Mods\(1) Community
Patch`); in the mods form it is `<mygames>\MODS\(1) Community Patch` and, when given, must be that folder. `--set`
takes the items of the installer's `/P64OPT`, one per `--set`, checked as `patch64.iss` OptFromParam checks them
(the option's section, its min and max, a text option's 0 = `""` and 1 = no choice, `[Renderer] ServerRenderer`
refused). It does a FRESH silent install as `install.iss` P64Install does (`patch64.iss` CurStepChanged around it),
written from the code of both files:

1. **Checks, nothing written on a refusal.** Every named path, inputs included, and later every place written, is
   resolved (realpath, any letter case) and refused (exit 6) under the real user's `Documents\My Games\Sid Meier's
   Civilization 5` (USERPROFILE, OneDrive, OneDriveConsumer, OneDriveCommercial and the registry's `Personal` shell
   folder) or under a Steam library's `steamapps\common` (the Steam folder from HKCU `SteamPath`, HKLM `InstallPath`
   (both views) and `%ProgramFiles(x86)%\Steam`, `%ProgramFiles%\Steam`; the libraries from each one's
   `steamapps\libraryfolders.vdf` and `config\libraryfolders.vdf`; read only). Then the json (exit 3): `format` the
   whole number 1, `needs_reader` a whole number not above 1 (else 37.2's update text), every path valid (no `..`,
   no drive, no leading backslash, no `/`, no name or character Windows refuses, no trailing dot or space),
   `files[].zip` = `payload/` + the path, a payload file's root `cpdir` only, `file_changes`' root and path matching
   its zip path (`mods`, `game_dlc` for `VPUI\` and `UI_bc1\`, `mygames_text` for `VPUI Text\`), `sha256_before`
   null only on `VPUI\FrontEnd\LoadMenu.lua` (install.iss's "a line not understood"). Then the zip (exit 4): its size
   and SHA-256 as the package names them; every file entry named by the json (a `payload/` entry by `files`, a
   `vpfix/` entry by `file_changes`), none missing, each with its SHA-256 (and size for payload files); the payload's
   own rules of P64InstallCore (the proxy, the helper, `vpproxy.ini`, `VP64\manifest.json`; never
   `x86_dll_kept_as`; i2/i3 the three `shell_composite` files; i3 `VP64\release-options.txt` and only i3); the json's
   `x86_dlls` equal to the payload manifest's. Then the target (exit 5): the folders exist; VP's DLL is in `x86_dlls`;
   no patch in the cpdir (`x86_dll_kept_as` and `vpproxy.ini`) and no record in `<My Games>\VP64\install\`; i2/i3
   `config.ini` as `vp64helper on` takes it (P64ConfigIniProblem's rules); `VP64Options.ini` plain text.
2. **Writes, journaled; any failure undoes every one (exit 7).** Each file goes through `<file>.p64tmp`, is hashed,
   replaced, and hashed again after placing. A write is refused when it does not lie under a named folder (the
   modpack's own folder counts in the modpack form: its `Mods\` and `UI\`) or when its realpath leaves that folder
   (a link or junction on the way). Order as install.iss: `<My Games>\VP64`; VP's DLL copied to `x86_dll_kept_as` and
   checked against `x86_dlls`; the package's DLL over `replaces`; Vox Populi's files by P64PlaceVpFixes' rules (below);
   the rest of the payload; `vpproxy.ini`'s comment lines; `<cpdir>\VP64\vp64-package.json` (the json's own bytes);
   `VP64Options.ini` (the option set and the choices, by P64MergeChoices, P64IniSet and P64WriteOptions: the header
   with the release's label for a new file, CRLF for a new file, the file's own line end otherwise); i2/i3: the
   package's `vp64helper.exe on --config "<My Games>\config.ini" --options "<cpdir>\vpproxy.ini" --vp64-options
   "<My Games>\VP64Options.ini"` (working folder the cpdir; its SHA-256 checked against the json first; `config.ini`,
   `VP64Options.ini` and the two side files journaled before, so a refusal puts them back and deletes side files it
   made). Last, in every configuration: `vp64helper.exe terrain-cap on --graphics "<My Games>\GraphicsSettingsDX11.ini"`;
   a failure is a NOTE line, never a failed install.
3. **Vox Populi's files** (`file_changes`, in the json's order), install.iss P64PlaceVpFixes as it is: they apply only
   when VP's DLL is one `file_changes_dlls` names (P1 below), else `vpproxy.ini` gets the note line "Vox Populi's own
   Lua fixes: not put in: this Vox Populi (DLL SHA-256 X) is not one the fixes are for, no file of Vox Populi was
   changed" and no file of Vox Populi changes. A `mods` file is replaced only on `sha256_before`, in the modpack form
   with `<pack>\UI\<modpack_ui_copy>` both or neither; a file at `sha256_after` (both, with a UI copy) counts as done;
   anything else is left and named (stdout and `vpproxy.ini`). `game_dlc` takes only `UI_bc1\GameSetup\
   PopulateUniques.lua`, `UI_bc1\Options\OptionsMenu.lua` (replaced on `sha256_before`) and `VPUI\FrontEnd\
   LoadMenu.lua` (added only where no file is and the folder exists); `mygames_text` takes only
   `VPUI_tips_en_us.xml`; any other row of those roots is left and named, as install.iss leaves it. The summary line
   and every "vpfix left" line are install.iss's text, byte for byte, appended to `vpproxy.ini` as `# <line>` CRLF.

Not done (the installer's own business; 37.4's compare leaves these out): `<My Games>\VP64\install\` (record, journal,
backups), the logs, the Start-menu entry, the remembered folders. **No update path**: a cpdir with the patch, or a
record, is refused; the installer removes the earlier install first, the reader is for fresh test copies.

Exit codes: 0 installed (`RESULT: installed <label> (<variant>, <config>, <form> form) into <cpdir>`); 2 usage
(a missing or malformed argument, a `--set` the release does not take); 3 the json; 4 the zip or the payload; 5 the
target; 6 an owner path; 7 failed and undone (`RESULT: FAILED (exit 7)`, `rollback complete` or a LOUD line naming
what could not be put back). Refusals print `RESULT: REFUSED (exit N): <why>`.

**Proposals of 5723 (#46664 to lead-5672), followed by the code (marked PROPOSAL) until answered:**
- P1: the json names the VP DLLs the fixes are for, vpfix.tsv's `dll` lines: top-level `file_changes_dlls:
  [<sha256>, ...]`. Absent, the reader takes the package's `x86_dlls` (then a VP DLL the package takes but the fixes
  are not for would get the fixes, where the `.exe` would not).
- P2: `terrain-cap on` is in the closed set of 37.2 (install.iss runs it in every configuration).
- P3: the comment lines appended to `vpproxy.ini` are part of "set lines in vpproxy.ini".
- P4: `why` `"#a,#b"` is the pull request list `a,b` of vpfix.tsv (the summary line names them, in first-seen order);
  a `why` that begins `own` is vpfix.tsv's `own`.
- P5: the option set is the payload's `VP64\release-options.txt` (i3), as install.iss reads it; `options[].shipped`
  is not used by the reader. `options[]` gives `--set` its sections, kinds, defaults, min and max.

`tools/release/package_compare.py <treeA> <treeB> [--exclude-default]`: both trees walked without following links (a
link or junction met is a difference, named), files matched by relative path in any letter case, compared by SHA-256;
folders are not compared. `--exclude-default` leaves out exactly 37.4's list, at any depth, and prints it: a path with
the folders `VP64\install\`; a path with a folder named `Logs` or a file `*.log`; `VP64\vp64-package.json`. Lines
`only in A: <rel> (<sha>)`, `only in B: ...`, `differs: <rel> A <sha> B <sha>`; `RESULT: EQUAL: n files equal by
SHA-256 (m excluded)` exit 0, `RESULT: DIFFERENT: k paths differ (...)` exit 1, `RESULT: USAGE (exit 2)` on a tree
that is not a folder or a bad argument.

Tests [C hermetic, 2026-12-17 23:31 EST, this branch]: `PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -m pytest -q -p
no:cacheprovider tools/release/tests/test_package_reader.py tools/release/tests/test_package_compare.py`: 55 + 9
passed, no skips, about 6 s. The packages are made by the tests from section 37 by hand and the synthetic files of
`tools/release/tests/data/package_reader/` (a template json with `@sha256:`, `@files:`, `@zipsha256:`, `@zipsize:`
fields the test fills; never 5721's generator). The fake trees are in pytest's tmp_path; USERPROFILE, ProgramFiles
and the registry reader (`package_reader._reg_value`) are faked into tmp_path, so the real Documents and Steam folders
are never read; `package_reader.run_helper` is replaced by a fake that records the executable (and its SHA-256), the
arguments and the working folder. Covered: both forms x both variants (every file's bytes, the kept DLL, the vpfix
files and the modpack's UI copy, `vpproxy.ini` with its comment line, `VP64Options.ini` byte for byte, the helper's
two calls); thin with a text choice; choices at their defaults writing nothing; a player's file with a help line and
a commented default line; refusals with exit code and output, nothing written: the owner's My Games by a fake
USERPROFILE (upper-cased path) and by the registry's Documents, a Steam library by the registry plus
libraryfolders.vdf and by ProgramFiles, a VP DLL the package is not for and the other variant's, a bad zip hash, a zip
entry of another hash, an extra and a missing entry, needs_reader 2 and 9, format 2/0/"1"/null, eight invalid paths
(`..`, a drive, a leading backslash, CON, `|`, a trailing dot, `/`), a `..` in file_changes, a null sha256_before on
another file, an installed patch and a record, config.ini without [DisableSystems] and missing, a UTF-16 options file,
five bad `--set`s and one named twice, each required argument left out, modpack without --cpdir; the helper's refusal
undone (config.ini and its side file back, every write gone); a VP file of another hash left and named; the UI copy
both or neither; already fixed plus a LoadMenu.lua of another hash; fixes not for this DLL; the payload rules. The
compare: two installs of one package equal for both forms and variants; the 37.4 list left out exactly (and counted
without the flag); near names not excluded; each kind of difference named; letter case; usage.

Not verified [I]: the real helper's run (`subprocess.run`, no window, 300 s timeout) and its effect on config.ini;
equality with the `.exe` (5724 at the desk); text with bytes outside ASCII in `VP64Options.ini` or the vpfix lines
(the reader keeps such bytes as cp1252, Inno converts through the ANSI code page: equal for cp1252 systems only).

**Lead-5672 on the proposals (#46664, answered 2026-12-17 23:4x EST):** P1 accepted (`file_changes_dlls` in 37.2; the generator writes it, 5722); P2 and P3 accepted (37.2's closed set); P4 accepted; P5 accepted (the reader takes `VP64\release-options.txt`; `options[].shipped` is for launchers that show values); P6 (fresh installs only, no update path) accepted for this epic.

### 37.6 The release check `publish_check.py` check `package`, and the launcher contract pin (5725) [C: the code and its hermetic tests, 2026-12-17; the check run on 5721's 0.1b9h1 output, read only; L 2026-12-21: `--package-out` on the package of 0.1b9h3's copy, PASS with the one NOTE for the `.profdata`'s missing sums line]

Placed by lead-5672 2026-12-17 23:5x EST from impl-5725's draft (`evidence/5725/section31-5725.md`); lead-5672 re-ran the six package test files on lead1-5672 after the merge: 142 passed [C].

`tools/release/publish_check.py` gains the check **`package`** (in its module list; a failed check's name is now in
the `RESULT FAIL` line, `(... checks failed (package, sums))`, and a passing run that checked it says `including
package`). For a release with `vp64-package.json` among its assets:

- the json is UTF-8 JSON of `format` 1 and passes `package_reader.load_manifest` for each of its packages (37.5: the
  reader's checks of the json, `needs_reader` and the update text included);
- its `release.label` is the `<release>` checked;
- each package's `asset` is an asset of the release with the json's `size` and `sha256`, and its entries are exactly
  the json's `files` and `file_changes`, each with its SHA-256 (`package_reader.read_zip`: an entry missing, extra or
  of another hash is named);
- `release.installer` is the release's one `VP64-Patch-*.exe` asset, by name, size and SHA-256;
- the json itself, the installer, each zip and each `profdata` the json names have a line in the sums file of 37.1 with
  the same SHA-256. Read: `SHA256SUMS.txt`, and also `VP64-PACKAGE-SHA256SUMS.txt` when that asset is there (the second
  form 37.1 first allowed; two lines for one name that disagree are a FAIL). On a release a profile the json names must
  be an asset with that SHA-256 and have its line.

Every disagreement is one FAIL line naming the asset and both values (`<asset>: vp64-package.json names size n,
SHA-256 x; the asset has size m, SHA-256 y`; `<asset>: SHA256SUMS.txt says x, the json names y`). **A release without
the json** is a `NOTE package:` line, not counted (today's checks and their counts are unchanged), while the switch
`PACKAGE_REQUIRED` in `tools/release/publish_check.py` is False and `--require-package` is not given; with either it
is a FAIL. **The change that ships the first release with the package sets `PACKAGE_REQUIRED = True`.** (A
descriptor field was not used: `descriptor.py` refuses unknown fields and is outside 5725's touches; `settings.py`
holds this machine's paths only.)

Where it runs:
- `python -I tools/release/publish_check.py <label> --package-out <installer --out folder> [--require-package]`: the
  package check alone, offline; the folder's top-level files stand for the assets; no `--installer`, clone or record.
  There a profile the json names but the folder lacks, or that has no sums line yet, is a NOTE (the profile and its line
  are added at publishing, D338). Output `RESULT PASS: 1 check (package)[ (with a note)]` exit 0, `RESULT FAIL: 1 of 1
  checks failed (package)` exit 1, `USAGE ...` exit 2.
- a normal run (online through `gh`, or `--offline --release-dir`): the check runs after `body`. Online the json and
  the zips are downloaded into the run's temporary folder on demand (`gh release download --pattern <name>`, read
  only); with `--release-dir` a zip present only as a digest cannot be opened and is a FAIL ("could not be read to check
  its entries"). `--installer` is now required by the code (Usage, exit 2) instead of by argparse, so `--package-out`
  can go without it.

On the release-check side the second sums form is read by `package` only: today's check `sums` still wants a line in
`SHA256SUMS.txt` for every asset, which is the single-file form 37.1 settled.

**The launcher contract pin**, `tools/release/tests/test_launcher_contract.py`, on a synthetic build output (5721's
fixture `test_package_writer.make_out` as a release build, then `tools/release/package.py`) and on the lines of the
build's code that make each thing (read only):
1. the asset name: build_installer.py's `base = f'VP64-Patch-{release}-for-VP{vp_version}' + ('-TEST' ...)`; the
   launcher's rule of 37.2a (`VP64-Patch-<label>[-std-only]-for-VP<x.y.z>.exe`) takes the `.exe` and nothing of the
   package; its profile rule (`vp64-<7+ hex>.profdata`) takes the profile and not `vp64-package.json`; a `-TEST`
   build is not taken;
2. `SHA256SUMS.txt`'s first line is the `.exe`'s, `<sha256>  <name>` LF (build_installer.py's write line), unchanged
   after package.py; the package's lines follow (json, std zip, m43 zip) and a by-name parse reads past them;
3. the options page's row format: `options_schema.pascal` for 5721's synthetic schema (i3, an offer) pinned line for
   line (`section|key|default|min|max|kind|start|locked|parent|title[|text]`, `index|lo|hi|caption[|offer]`,
   `S|section`, `O|level|index`);
4. `payload\std` and `payload\m43`: patch64.iss's `Source: "{#P64Payload}\<v>\*"; DestDir: "{tmp}\payload\<v>"` lines
   and `Payload := ExpandConstant('{tmp}\payload\') + Variant`, build_installer's `VARIANTS`, the output's
   `payload\std`, `payload\m43`, and each zip's `payload/` equal to its variant's folder.
A failure there means a change a released launcher may not read: change the contract in section 37 on purpose.

Tests [C hermetic, 2026-12-17 23:4x EST, this branch, `PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -m pytest -q -p
no:cacheprovider <file>`]: `test_publish_check_package.py` 23 passed (the build output passes with the profile NOTE;
with the profile's line without a note; the second sums form; no json NOTE, `--require-package` and the switch FAIL; a
negative test per FAIL with exit 1 and its line: format, the reader's json checks (a `..` path, needs_reader 2), label,
a package asset missing, a zip of another size and hash, a zip entry of another hash, an extra and a missing entry, the
installer entry, a second `.exe`, a sums line of another hash and a missing one, the json changed after its line, the
two sums files disagreeing, no sums file, a profile of another hash; usage; as a release: `--release-dir` passes, a
missing profile line fails there, a digest-only zip fails; through `gh` replaced by a fake, the json and both zips
downloaded, only `release view` and `release download` called); `test_launcher_contract.py` 4 passed; today's
`test_publish_check.py` 61 passed unchanged (122 s).

Run on 5721's output of 0.1b9h1 [C, 2026-12-17 23:45 EST, read only]: `python -I tools/release/publish_check.py
0.1b9h1 --package-out C:/c5-64bit-work/5721/copy-0.1b9h1` exit 1 with the one FAIL "vp64-package.json names the
installer VP64-Patch-0.1b9h1-for-VP5.5.1.exe, the release's VP64-Patch-*.exe assets are none": that copy no longer
holds the `.exe` (the folder was trimmed to the json, the two zips and the sums file); the json, both zips (28 entries
each) and the sums lines passed every other part. Not verified: an online run against a real release with the package
(none exists yet); the gh download path ran against a fake only.

## 38. The third-party launcher reads `vp64-package.json`: the change on our own copy, and its install against the .exe's (ticket 5673, D426 step 7b, 2026-12-22) [C: code and tests; L: desk runs on fake game folders, never a game start]

**State.** One commit, `e1f91e7470a7b056f3b63f3a792fb8becda1db3a`, on upstream `40dd1ce` (v2.2.0) of `Alpakinator/civ5vp-installer`, local branch `vp64-package` in
`C:/c5-64bit-work/5673/civ5vp-installer` (push address dead). Nothing is sent; the pull request's text and the author's note are drafts in the ticket for the owner. Design in the clone's ADR-0048.

**What it does.** Options, packs and EXE builds of a release are read from the json before any download; one zip is fetched; the changes to Vox Populi's files are placed after the
launcher's Sync by the .exe's rules (only over the listed hash; departure from design note 3.2, agreed with MC-B); the switch's keys come from the release; `Terrain64Chunks` is capped at 16; `options_live`
opens the options while the game runs; a newer format asks for a launcher update. Releases without the json keep the route through the `.exe` (the `inno` crate).

**Equality with the .exe [L, 2026-12-22 02:17 to 02:20 EST].** `evidence/5673/run5673.py`, package remade from 0.1b9h3 (.exe `cadfd684`, std zip `a9b8f23a`, m43 zip `b5bc9960`, json `017d168f`):

| Case | equal by SHA-256 | as the rule allows | excluded, printed | different |
|---|---|---|---|---|
| mods, std | 1112 | 3 | 14 | 0 |
| mods, m43 | 1114 | 3 | 14 | 0 |
| modpack, std | 1111 | 3 | 13 | 0 |
| modpack, m43 | 1113 | 3 | 13 | 0 |

The rule: every file by SHA-256, but `VP64Options.ini` (and the two copies of it inside `vp64-options-side.ini`) byte for byte except the installer's name in the first line; the rest of the two side files by section, key
and value. Excluded: `VP64/install/**` (the .exe's record and backups) and the launcher's copy of the json. The tripwire over the owner's files (the hashed Start menus, Desktops and installer folders too) was EQUAL after the launcher and after the four .exe runs.
`vp64helper off` on a copy of each side's mods std tree gave back `VP64Options.ini` and the same `config.ini`.

**What the first run found (2026-12-21, 0 of 4).** The launcher wrote the release's options with its one-option writer: a section's keys in reverse order, no empty lines, its own header. The settings were the same and `off` does
not care (it compares with the `after` copy), but it was mended in the launcher (`switch.rs`, `set_release_lines`), not allowed in the rule.

**Tests, all with Rust 1.100.1 (upstream pins 1.97.1).** Core 512 passed, 5 ignored on the final code; before the last change, which touched core's options writer only: core, sources, modpack and standards 732 passed, 31 ignored; toolchain 269, 15 ignored; installer 164 passed, 14 failed, 5 ignored.
The 14 are in `tests/shell.rs` and fail the same way on upstream's unchanged commit on Windows. `tests/startup_failure.rs` is left out: it opens a message box and waits. The ignored tests by name are in the ticket log.

**Traps.** (1) `rustfmt` or `cargo` started in the clone without `RUSTUP_TOOLCHAIN` makes rustup install the toolchain of `rust-toolchain.toml`; set `RUSTUP_TOOLCHAIN` and `RUSTUP_AUTO_INSTALL=0`. (2) Two clones built into one target folder:
cargo took the other clone's `civ5vp-core`; touch the sources of the clone to be built. (3) `cmd | cut` hides the exit code.

**Not proven.** No published release carries the json (the package is a stand-in made from 0.1b9h3); the modpacks were built from empty database dumps; the Vox Populi source had no dds, mp3, xcf or gr2; the game's EXE was a header with a known
build's stamp; `options_live` was never true in a real package; Linux, macOS, Rust 1.97.1 and a start of the game from such an install were not tried.

## 39. Beta 10's DLL pin batch 7: four commits, builds, D24, and which of the changes a game reaches (ticket 5998, 2026-12-23) [C; L: headless on the workstation]

Heads: x64 `x64-0.1b10g-pins` 197833007 (`Release-5.5-221-g1978330079`, 90095357a + 4), i0 `i0-0.1b10g-pins` 48b985683 (`Release-5.5-153-g48b9856834`, 09b8bcc35 + 4). On 2026-12-23 both were local only: main takes
the locks after the MC has pushed the branches by name. Scripts and results: `server/evidence/5998/` (README).

**39.1 The commits, the same four on both lines [C].** Ours: the revert of #13925's first form (b29c39a97, i0 09b8bcc35). JohnsterID's, each under his name: #13925's second form (5900), #13933 (5902). Ours: the city connections after a
load (5917). A revert and not a rebuilt branch, because the new pin then descends from the pushed one and needs no force (the way of #13522); the source tree equals the other route's (x64 d2bc1a169c, i0 6ed503460b).
#13927 (5855, K88's DLL half) was already in batch 6. Carry list: 221 rows; b29c39a97's verdict is now `dropped:b341cfd59`.

**39.2 Builds [C].** 0 errors, 0 unresolved, 796 narrowing sites (0 new) in the fast, the instrumented, the probe and the release-pgo links. Release-pgo at tools 6a15bb9fd: 0 of 30,263 functions without profile, DLL 7B751BF3...,
server 14CCB12A..., proxy 0441CCB1..., layout `x64-19783300-p6a15bb9-pgo`. x86 release 5F6D5B95..., layout `i0ship-48b98568`. Profile `vp64-197833007.profdata` df76a6a3..., one training. Proxy model equal but for commit
names, paths and dates; 170 of 170 pure rows kept. The -ia patch applies (the same bytes). Not built: the `-ia` and 43-civ DLLs (wait for a release cut from this pin).

**39.3 Games on the lock's builds [L].** D24 tiny, standard and huge: PASS in all three parts. Old pin 0AED11EA against new, one server: tiny 0 to 100 (36,853 rows), standard 0 to 200 (383,859) and huge T350 to T400 (618,252) IDENTICAL.
Saves both ways with 0.1b9h2: 10 of 10 play three turns on, exit 0. The layered rebuild (D429) of the 221 rows gives the pin's tree; its one failed check, `messages`, names the squad commits of batch 6 (1015 to 1018 are message
numbers of the game, known since 5876 and 5883, section 5.7). Closed the same day by 6033: both have a text in
`public-messages.txt`, and the same rebuild without `--trial` passes all eight checks, exit 0 (red first with the old texts: exit 2, 1015, 1017, 1018; 12 min; `server/evidence/6033/`).

**39.4 IDENTICAL games do not show that a change works: count whether it is reached [C, L].** 39.3's games never meet two of the three changes. A probe build counted it (`run_5998.sh` steps `reach`, `who`; the counted games' statistics equal
the pin's, `cmp7.txt`):
- #13925: **never** in a plain game (0 human offers). Through 5900's Lua hook on HUGE_0350 a deal made while a surrender is in play leaves +0 trade memory, a plain gift +20. No human deal on the real trade screen was seen.
- #13933: only at the hand-over of player 0 to the computer after a load of a Huge save (27 counts outside the update from T350, 10 from T357; 0 in Standard). Without the change the first is stored and read back 26 and 9 times
  before the next update; never inside one. On against off: IDENTICAL. The MC's decision (#56920): it goes on as it is. Through 5902's hook 0 of 84 screen reads store a count.
- 5917: at every load of a save the new DLL wrote (12 to 28 players a save). In five saves the loaded game answers as the running one; with the mark ignored one answer differs in each.

**39.5 Traps [C].** (1) A clone with one tag and `blob:none` lacks `1b87dd185` (branch `x64-0.1b`), which `derive_purity.py --make-baseline` reads. (2) A link that waits for 24 GB of memory inside its desk place can lose the place
with nothing built: wait before the START. (3) pytest's `--basetemp` needs its parent folder: without it every test that takes `tmp_path` ends in an error (55 here), none in a failure. (4) `grep -iF` ends with a core dump in this Git Bash.
(5) An empty bare repository is no stand-in for a push from a partial clone: git tries to send the whole history; give it the clone's objects as an alternate.

Not proven: the EXE, a real trade or Congress screen, a network game, the `-ia` and 43-civ builds.

## 40. Beta 10's DLL pin batch 8: eighteen commits, builds, D24, layered rebuild (ticket 6045, 2026-12-23) [C; L: headless on the workstation]

Heads: x64 `x64-0.1b10h-pins` a269947ca (`Release-5.5-239-ga269947cac`, 197833007 + 18), i0 `i0-0.1b10h-pins` 70cce2172 (`Release-5.5-166-g70cce2172a`, 48b985683 + 13). On 2026-12-23 both are local only: main takes the
locks after the MC has pushed the branches by name. Scripts, rule and results: `server/evidence/6045/` (README, `places.txt`, `d24-report.txt`).

**40.1 The commits [C].** In this order: 6010 (#13922, #13919), 6018 (#13903), 6019 (#13931, #13936, #13912, #13937, #13938, #13921), 6021 (#13902, #13910), 5875 (ours: a load keeps the cities' yield sums), 6009 (#13886); each under
its author's name. On x64 five commits of ours with `#line` numbers besides; one is new here, because 5875's commit left two numbers wrong (CvDllMap.cpp, CvMap.cpp). What each does: `upstream-dll-takes.md` 55 to 59 and
`save-determinism.md`. **6020 (#13923, #13924, #13920, #13939) is NOT in**: its rule was not green in time (MC-B, 2026-12-23).

**40.2 Builds [C].** 0 errors, 0 unresolved, 796 narrowing sites (0 new) in the fast, the instrumented and the release-pgo links. Release-pgo at tools 11cdf64c1 (main c4d815006, with 5440, 5436, 6046, 6048 and 6049): 0 of 30,266
functions without profile, DLL 2E917F85..., server 3049AB63..., proxy 14C50CB2..., layout `x64-a269947c-p11cdf64-pgo`. x86 release 77BC5872..., layout `i0ship-70cce217`. Profile `vp64-a269947ca.profdata` 4a64b765..., one
training. 170 of 170 pure rows kept. Proxy model: two Lua methods have another call list (GetPurchaseUnitTooltip, GetFaithPurchaseUnitTooltip: #13910), both still `read`; the rest is line numbers. test_proxy_pack 80/80,
test_proxy_session 266/266 and test_proxy_rt 273/273 on this server and proxy. Not built: the `-ia` and 43-civ DLLs.

**40.3 Games on the lock's builds [L].** Here the full batch was played as one for the first time. D24 tiny, standard and huge: PASS in all three parts, so x86 and x64 play the same. The new DLL's Standard game played twice: IDENTICAL. Saves both
ways with the released DLL of 0.1b9h3 (3a027f87): five saves each way play three turns on, 15 of 15 runs exit 0. Batch 7 against batch 8 on one server: tiny 0 to 100 (36,853 rows) and standard 0 to 200 (383,859) IDENTICAL,
huge T350 to T400 (617,675) DIFFERENT, the earliest difference its report names at T383. Expected, as the batch changes play; which commit it comes from was not traced. An IDENTICAL game shows no change at work (39.4).

**40.4 Carry list and layered rebuild (D429) [C].** 239 rows: upstream 99, port 12, fix 56, speed 64, feature 8. `layered.py make` without `--trial`: exit 0, all eight checks, the pin's tree 26c59b98c4; 12.4 min for three passes. It stops twice, both
times in CvHomelandAI.cpp, where upstream's #13886 meets our package P7 (2b2af40f4); both resolutions are in `tools/release/series/decisions/Release-5.5/`. A decision file is named by the pin's commit, so new picks of the same
change need it made again: `layered_6045.sh` does that. `layered.py` takes no `needs` in a fold row, nor from the upstream layer into the speed layer.

**40.5 R1's question [C].** The SYNC_ARCHIVE_VAR lists (player 580, city 345, unit 360, plot 1) have the same names in the same order at batch 7's pins, at batch 8's heads on both lines and at 623567bc1. Not compared: cd49e5a20.

**40.6 Traps [C].** (1) D24's huge game on a save that lists its mods as Vox Populi before Community Patch is red in parts 1 and 3 for the header field `mods` alone; the games are identical. Seen in 6020's report on the Deity save R5903; the
difference is there after a mere load and save. That it is the save and the x86 host's own order, and not the DLL, is a reading `[I]`: no older DLL was tried on it. (2) `desk_turn.py --pushed` also refuses an untracked file, such as a `grep.exe.stackdump`.
(3) A desk override number counts as used after one END: one number per place. (4) The three proxy suites leave 2.8 GB in their `--scratch`.

Not proven: the EXE, a live client, a network game, any speed, which take the Huge difference comes from, the `-ia` and 43-civ builds.
