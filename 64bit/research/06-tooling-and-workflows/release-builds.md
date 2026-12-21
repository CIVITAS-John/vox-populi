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
`tools/release/series/carry.tsv` after batch 5 (72 rows, was 57):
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
