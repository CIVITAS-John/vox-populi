# options/ - the patch's options file (one-off 9042, decisions D89 and D88)

The loader of `VP64Options.ini`, shared by the x86 proxy and the x64 server. Players' description: `docs/OPTIONS.md`.
Design, rules with reasons and the census of older settings: `research/07-architecture-decisions/options-file.md`.

| Path | What |
|---|---|
| `include/vp64_options.h` | The API: the option ids and their table (`Definition`), `Options` (values in force), `Parse`, `DefaultFileText`, `LoadFile`, `CreateDefaultFile`, `DefaultPath`, UTF-8 conversions. No STL type, no C++11 library header |
| `src/vp64_options.cpp` | The implementation and the table of options (key, section, default, range, help text written into new files) |
| `tests/test_options.cpp` | Unit tests, 2231 checks on 2026-12-23 (ticket 6046: `TestSyncCheck`, `[Multiplayer] SyncCheck` id 75, default 0, group E, must match; a quick x64 clang-cl run, 2231 passed, 0 failed); 2128 checks the same day (ticket 5645: `TestMtAiKeys`, ids 70 to 74, default 0; EndTurnQuickTick group A, the others E; x86 and x64 2128 passed, 0 failed, `test_asan.py` OK); 2050 checks the same day (x86 and x64 2050 passed, 0 failed, `test_asan.py` OK; ticket 5605: `TestLeanLuaCrossing`, `[Performance] LeanLuaCrossing` id 69, default 0, group E, must match; 31 options in A, 6 in D and 9 in E); 2025 checks on 2026-12-22 (ticket 5924: LeaderWarThemeAtWar and FixMusicKeptSound group A, 30 options in A; x86 and x64 2025 passed, `test_asan.py` 562 passed); 2025 checks on 2026-12-21 (ticket 5701: `TestTerrainFactor2Grid`, id 68, default 0, group A, picture only; x86 and x64 of `ipc/build.py` 2025 passed, 0 failed; `test_asan.py` 555 passed); 1999 checks the same day (ticket 5905, D433: `TestFixMusicKeptSound` for the default 1 and an update's file; a quick clang++ run 1999 passed, 0 failed; against main cb8e1ea49's table 10 failed, the negative control; the GAP's counts in `server/evidence/5905/README.md`); 1993 checks the same day (ticket 5899, D432: `TestFixWallBuffers` for the default 1 and an update's file; x86 and x64 of `ipc/build.py` 1993 passed, 0 failed, ASan 548 green; 1987 on main 09ed5837d by a quick clang++ run); about 1990 checks on 2026-12-20 (ticket 5874 `TestFixMusicKeptSound` id 67, default 0; the count of the GAP run in its evidence); 1968 the same day (ticket 5872 `TestFixWallBuffers` id 66, default 0); 1949 the same day (ticket 5549 `TestLeaderWarThemeAtWar` id 65; 1918 on 2026-12-19: tickets 5780 `TestPackTerrain` id 63 and 5822 `TestLeaderScenesKept` id 64, default 0 = automatic; x86 and x64 of `ipc/build.py` 1918 passed, 0 failed, ASan green); 1639 checks on 2026-12-08 (ticket 5270: `TestProtonDescriptorHeapOff` for the range 0-2 and the value line of 2; x86 and x64 through `server/evidence/5270/run_tests_5270.py`: 1638 passed, 1 failed, the same `TestDescribeExtra` check; under ASan 1639 passed); 1584 checks on 2026-12-06 (ticket 5242: `TestPlotYieldsOneCrossing`, `[Performance] PlotYieldsOneCrossing` id 57, default 0, 22 checks; x86 and x64 through `server/evidence/5260/run_tests_5260.py --options-only`: 1583 passed, 1 failed, the same `TestDescribeExtra` check as below); 1562 checks on 2026-12-05 (ticket 5260: `TestProtonDescriptorHeapOff`, `[Compatibility] ProtonDescriptorHeapOff` id 56, 23 checks; plain MSVC /O2 x86 and x64 through `server/evidence/5260/run_tests_5260.py`: 1561 passed, 1 failed, the same one check as on main f26e37cf1 (1538 passed, 1 failed): `TestDescribeExtra`'s `DescribeExtraOf(...) == strlen(buf)`, whose two operands C++ may evaluate in either order [I]); 1441 checks on 2026-12-01 (ticket 4988: `TestAirAnimationMaxSeconds`, `[Extras] AirAnimationMaxSeconds` id 50, x86 and x64 trees); 1399 checks on 2026-11-30 (ticket 0896, D316: `TestHideTreadEffect` rewritten, id 39 a reserved row and an old `HideTreadEffect` line an unknown option; `TestDocs` checks the document's note; both trees; default file text 21,467 B); 1398 checks on 2026-11-30 (ticket 0959: `TestMaxFrameRate`, `[Performance] MaxFrameRate` id 49, both trees; the count before 0959 was not recorded here after 0925); 1170 checks on 2026-11-26 (ticket 0808: the `RoadLayout` help line's bridge sentence of ticket 0806 removed again, bridges now follow the layout; no check added; x86 and x64 trees); 838 checks since one-off 9081 (`TestTitles`, `UiDrawListGrowth` made a reserved row; 2026-11-22 EST, both trees, not ASan); 749 checks since ticket 4783's `ServerCombat` (row 28: its range, default 1, warnings, the default file and the documentation; 2026-11-20 19:59 EST, both trees and ASan); 724 checks since epic 0455's rows 23-27 (2026-11-20 11:20 EST, both trees, the 0455 landing: `FixUnitPlacement`, `GarrisonVisible`, `ShipsMoored`, `FixAirBases`, `AirInterceptPatrol`, their states, ranges, `Needs ServerUnits = 1` in the help, the block's order, `GarrisonVisible`'s log lines; 716 with rows 23-26 only, in 4983's scratch copy); 681 since ticket 4934's `FixRoadLayout` (2026-11-20, both trees: the first bugfix row, its states and log line); 673 since ticket 4938's `VisibleAreaOutline` (2026-11-19, both trees: the first extra row, its states, warnings and log line; 639 since ticket 4931's `[Extras]` (2026-11-19, both trees and ASan: the extras table rules with 24 broken-table negatives and a control, the two switches (both off or on leave every other option at its default), `ExtraOf`, `Extra`, `DescribeExtra`, the `[Extras]` block of the default file; every default-text buffer 32768, the bound `n < 30000`); this file said 164 checks before (160 until issue 0185 made `WhiteFogMask` default to 1, D136, 2026-11-14; 143 until issue 0172 added `[Renderer] WhiteFogMask`, 2026-11-14; 126 until issue 3305 added `[Renderer] ServerRenderer`, 2026-11-13); arguments: `docs/OPTIONS.md` (every key must be described) and a scratch folder |
| `include/vp64_ini_writer.h`, `src/vp64_ini_writer.cpp` | Ticket 5668 (D426 step 3): the live path's pieces: the one-line writer (`EditText`, `WriteOption`), the live read (`LiveCompare`: a value that cannot be used keeps the value in force) and the message of one revision (`EncodeLive`, `DecodeLive`; vp_wire.h `kRt_Options`). research/06-tooling-and-workflows/live-options.md section 3 |
| `tests/test_ini_writer.cpp` | Ticket 5668: the writer on the shipped file (every option set and set back) and on hand-edited ones, the file cases (read-only, locked, UTF-16LE), the live read and the message; argument: a scratch folder; 513 checks on 2026-12-17 (MSVC x64) |
| `CMakeLists.txt` | Library `vp64options` and `test_options` in both trees of the root `CMakeLists.txt` |
| `test_asan.py` | The tests under MSVC `/fsanitize=address`, with a canary that must be caught |
| `evidence/0185/acceptance.txt` | Issue 0185 (D136): `WhiteFogMask` on by default, the acceptance and the test output |

Who compiles `src/vp64_options.cpp`: `proxy/build_proxy.py` (with the proxy's flags), `server/build_server.py`
(`obj/options`, /W4 /WX), and the CMake trees for the tests. Callers: `proxy/src/proxy_options.cpp`,
`server/src/srv_options.cpp` (and, for the live path's message, `server/src/render/srv_render_options.cpp` reads only
the table).

## Tests

```
python ipc/build.py --target test_options
build/x86/Release/options/test_options.exe docs/OPTIONS.md build/x86/Release/options/scratch
build/x64/Release/options/test_options.exe docs/OPTIONS.md build/x64/Release/options/scratch
python ipc/build.py --target test_ini_writer          # ticket 5668
build/x86/Release/options/test_ini_writer.exe build/x86/Release/options/scratch-writer
build/x64/Release/options/test_ini_writer.exe build/x64/Release/options/scratch-writer
python -I perf/quietlock/quietlock.py run --who <id> --what "options ASan" -- python options/test_asan.py
```

`python ipc/build.py --test` runs them through ctest with the rest of the tree. Start the executables through
`quietlock.py run` (COMMON rule 16) with absolute paths. Result 2026-11-13: 126 passed in both trees and under ASan.

## Adding an option

1. An id before `kCount` in `include/vp64_options.h`.
2. Its row in `kDefs` in `src/vp64_options.cpp` (section, key, type, default, range, help lines under 100 characters,
   category, needsKey, title). An option outside `[Extras]` has `kCatNone, NULL` and its key does not start with
   `Enable`, `Fix` or `Experiment`. Every row with a key has a short `title` (one-off 9081, the owner 2026-11-21: 1-45
   characters, no trailing period; `TestTitles`): the label of the installer's options page, which takes it from
   `server.exe --write-options-schema` (`tools/installer/options_schema.py`); it is not written into the options file.
   Write the help's value lines as `  <n> = ...` or `  <a> to <b> = ...` covering the whole range (an option that is
   not 0-1 is refused by the installer build otherwise), and "needs <Key> = 1" when it only works under a 0-1 option.
2a. An extra (ticket 4931, epic 0454; `docs/extras/flags-and-messages-design.md` section 1): it fills one of the ids the
   MC reserved (an empty-key `[Extras]` row; ids 19 and 21 today: 20 became `RoadClearance`, ticket 4936) or takes a new one from the MC (K4). Section `Extras`;
   `category` `kCatBugfix` (key starts with `Fix`) or `kCatVisual` (key starts with neither `Fix` nor `Enable`); an
   `Experiment...` key is either, defaults to 0 and is renamed before the maintainer approves it; `needsKey` names the extra it
   needs (an `[Extras]` bugfix, visual or gameplay row, no cycle), or `NULL`. Default 0, and a range that holds 0 (0 = stock),
   until the maintainer accepts it: only then its key goes into `kApprovedDefaults` in `tests/test_options.cpp` with the decision
   number (E4). Its consumer asks `Vp64Opt::Extra(o, id).on` (never the raw value) once, at start. The default file
   writes it in the `[Extras]` block, after the switches and by category; the start log names its state by itself.
   `TestExtra` pins the extra rows that exist (since epic 0455: `FixRoadLayout` (now `RoadLayout`), `RoadClearance` (id 20, ticket 4936, reserved as `FixRoadClearance`, a visual addition), `VisibleAreaOutline`, `FixUnitPlacement`,
   `GarrisonVisible`, `ShipsMoored`, `FixAirBases` and `AirInterceptPatrol`; ids 23-26 by MC #7491 and #7901, 27 by
   MC #8114; 28 is `[Renderer] ServerCombat`, ticket 4783, MC #8627; 29 `GuardsWhenOff`; 30-31 `RoadJunction` and
   `RoadJitter`; 32 `PerimeterGarrisons`, ticket 4983, MC #11877; 33-40 as `vp64_options.h` lists them; 41 `DeferAIDiplomacy` (ticket 0787) and 42 `QuickCombatAnimations`, ticket 0797, MC #18618; 43 `EnableGameplayChanges`, the third category's switch (ticket 0787, MC #19072); 44-45 `RoadConnectionLook` and `RailConnectionLook`, ticket 0807, MC #19459; 46 `FixPillageAtOnce`, ticket 0891, MC #22209; 47 `AirRebaseFlight`, ticket 4987; 48 `[Performance] ModelCaptureStaging`, ticket 0925; 49 `[Performance] MaxFrameRate`, ticket 0959; 50 `AirAnimationMaxSeconds`, ticket 4988; 51 `[Renderer] ServerMinimap`, ticket 5203; 52 `RoadConnectionAnyOwner`, ticket 5146; 53 `FixHitlessCityStrike`, ticket 5159; 54 `FixFieldsOverRoads`, ticket 5175; 55 `ExperimentBriefMovement`, ticket 5213; 56 `[Compatibility] ProtonDescriptorHeapOff`, ticket 5260; 57 `[Performance] PlotYieldsOneCrossing`, ticket 5242; 58 `[Performance] SaveStreamReadAhead`, ticket 5252; 59 `[Memory] FreeTerrainReserve`, ticket 5297; 60 `AircraftDamageSmoke`, ticket 4989; 61 `WonderPlacement`, ticket 5512; 62 `WarSongsOnly`, ticket 5548; 63 `[Memory] PackTerrain`, ticket 5780; 64 `[Memory] LeaderScenesKept`, ticket 5822; 65 `LeaderWarThemeAtWar`, ticket 5549; 66 `FixWallBuffers`, ticket 5872; 67 `FixMusicKeptSound`, ticket 5874; 68 `[Renderer] TerrainFactor2Grid`, ticket 5701; 69 `[Performance] LeanLuaCrossing`, ticket 5605; the next free id 70): each new one changes that pin.
   A test value that players are not offered sets `Def::testOnly` = 1 (ticket 4983, D243: `GarrisonVisible`): it is
   read and logged like any row but left out of the default file and the installer's page.
3. Its section in `docs/OPTIONS.md`, with the line `Key = default` (the unit test checks it).
4. Its consumer reads `SrvOptions()` (server, `server/src/srv_options.h`) or `ProxyRtInt::ProxyOptions()` (proxy).
5. A row in `research/07-architecture-decisions/options-file.md` section 2.
