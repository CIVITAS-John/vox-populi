# Save determinism: what differs between two saves of the same game

Task 1308, W6 of team 1300, 2026-11-10. This file covers why two headless runs of the same DLL on the same
fixed-seed game write different saves, and how that fits with epic 1000's "byte-identical" x86 saves. It is research
only; nothing here is fixed. (Corrected 2026-11-30, ticket 0981: U5 is fixed in the beta 6 pins, and it covered 18 arrays, not 3: section 2a.)

## Result

Two separate host processes that play the same fixed-seed game with the same DLL write saves that are never
byte-identical, even though every `stats.db` row is identical.

- **[L] Exact per-statement comparison.** Two saves of the same game written by the save-map DLL (below) were compared
  statement by statement. Of the 3,399,130 serialize statements, 417 differ, and they come from **13 writers**. They
  fall into three causes:
  1. **Two GUIDs made by `CoCreateGuid` per game** (2 writers, 44 bytes):
     - `CvGame::m_strGameId` (36-character string);
     - `CvMap::m_guid` (16 bytes).
  2. **Uninitialised memory written to the save** (6 writers, 1,177 bytes):
     - two fields of every unused notification slot;
     - the holy-city X/Y of pantheons;
     - team arrays at indices 64-79.
  3. **Great-person names, which differ between processes** (5 writers):
     - unit names (`m_strGreatName`, `m_strName`);
     - the game's born-name hash list;
     - great-work names and types.

  This is the only cause that is game content. It changes which great work a great person creates, but it does not
  reach any `stats.db` table.
- **[L] 1301's 43 A/A difference runs.** All 43 runs between `1301-aa-std200\A1` and `A2` map onto these three causes
  (table in section 3).
- **[L] What a byte-identical comparison needs.** Every difference is in game state that a save restores. So
  load-then-save of one save, in any number of processes, gives byte-identical bodies, provided the DLL version
  string is equal. That is what epic 1000 compared (section 5). A save from play is not a fixed point of
  load-then-save, though: loading and saving 1301's A1 at once gives 219 aligned difference runs against A1 itself.

## 1. How the saves were produced and compared

Common setup:

- **Host.** civ5-headless checkout `%USERPROFILE%\Documents\civ5-headless` at commit `00ce9f6`; host exe
  `out\Release\20261027-120431\civ5headless.exe`, from `crashes.log`.
- **Game dir.** The toolkit copy
  `...\verns_civ5_vp_toolkit\verns_civ5_vp_toolkit\headless_data\game\VP_MODPACK_5_4_8_NEUTRALS\Sid Meier's Civilization V`.
- **Database.** The host's pinned 5.4.8-neutrals database. Each run copies it into `<run>\db\`; the copies are
  byte-identical, `Civ5DebugDatabase.db` SHA-256 `284853f2...`.
- **Game.** Spec `%USERPROFILE%\Documents\civ5-headless\examples\specs\continents-standard-fixed-seed.json`
  (Continents, Standard 80x52, 8 majors, 16 city-states; player 0 Shoshone, human until autoplay), seeds
  `--seeds 1001 2002`, `--no-mods --detail summary`.
- **Base DLL.** Release-5.4.8 (7307aefdf), SHA-256 `9237D4CFF4C1B045D337EA98B5FDED4B72948150113249E72D65DAD577699B6D`.

| pair | command (per arm; the arms run at the same time in separate processes) | saves |
|---|---|---|
| 1301 A/A (the 43 runs) | `tools\i0\ab.py run --dll <base> --dll <base> --name A1 --name A2 --label 1301-aa-std200 --turns 200 --seeds 1001 2002` | `<pins_dir>\runs\1301-aa-std200\A{1,2}\saves\<final save>.Civ5Save`, the end-of-run final save (the save's file name replaced by a placeholder, 2026-11-18, export ruling J6) |
| 1308 A/A, autosaves | the same with `--c5h-arg=--autosave --c5h-arg=10` and a units final extra, label `1308-aa-std200-saves` | `...\1308-aa-std200-saves\A{1,2}\saves\auto\*` every 10 turns, plus the final save |
| 1308 save-map A/A | `c5h run <spec> --turns 200 --seeds 1001 2002 --dll <save-map DLL> --save-at 100`, with `VP_SAVEMAP=<dir>` (`evidence\1308\run_savemap_aa.ps1`) | `...\1308-savemap-aa-std200\M{1,2}\saves\`, plus `M{1,2}-map\savemap-00{0,1}.txt` |

All three pairs give identical `stats.db` (356,105 rows, `tools\i0\ab.py diff`). The save-map DLL also matches
base on `stats.db` (356,105 rows identical against `1301-aa-std200\A1`), so its instrumentation does not change
behaviour.

**Save layout and comparison scripts** (in `<pins_dir>\evidence\1307\` and `...\1308\`):

- `savecmp.py` splits a save as follows (layout per civ5-headless `docs\saves.md` section 2):
  - the uncompressed prefix: header, pregame and marker;
  - the inflated body: the 64 KiB pieces, joined and inflated;
  - `Game::Write` embeds the save database as `u32 size` followed by the SQLite file. The script cuts it out. "preDB"
    is the body before it, which is all of `CvGame::Serialize`. "postDB" is everything after it: the end of
    `CvGame::Write`, then `CvMap::Write`, teams 0-63, players 0-63, and `WriteSupportingClassData`.
- `savealign.py runs` aligns two bodies greedily, separately for preDB and postDB. Equal stretches are skipped. At
  a difference it resyncs on the first 32-byte anchor of A after the difference that has at least 6 distinct byte
  values, searched in B within 16 KiB (steps of one byte up to 4 KiB, then 4 KiB steps up to 2 MiB). It reports
  each difference run as (offset, length in A, length in B, the 24 bytes before it).

  The resync is heuristic. A run's length is the distance to the next good anchor, so one run can cover many small
  differences: the 8192- and 36864-byte runs are like that. Once it falls out of sync it ends in one long tail run
  (runs 42 and 43 below). **The "43 runs" are a property of this aligner, not 43 independent causes.**
- **The save map** is the exact method:
  - **DLL.** The throwaway local branch `i0-savemap-1308` (e9122636c on 7307aefdf, made by
    `evidence\1308\savemap_patch.py`, never pushed). DLL `<pins_dir>\dlls\savemap1308-e9122636\`,
    SHA-256 `B324048E5DA9753025CBC643516161BF93656690CAEC200A5E8A7BC3AE0416A9`.
  - **What it records.** Every statement that starts with `visitor` in a `.cpp` (3,020 statements) becomes
    `SAVEMAP_MARK(visitor), <statement>;`. That is one expression statement, so unbraced `if` bodies keep their
    meaning. While saving, each mark appends `body offset, file, line` to `%VP_SAVEMAP%\savemap-NNN.txt`. Marks
    also name each CvPlayer, CvTeam, CvUnit, CvCity and CvPlot object, plus the sections (CvGame::Write, the
    embedded database, CvMap::Write, supporting data). The save bytes are unchanged.
  - **Line numbers.** CvPlayer/Team/Unit/City/Plot.cpp lines after the object mark are one higher than in
    Release-5.4.8. The scripts subtract 1, so every file:line in this document is a Release-5.4.8 line.
  - **Comparison.** `exactcmp.py A MAP_A B MAP_B` checks that both maps have the same sequence of statements. This
    held for M1 and M2: 3,399,130 statements each, identical. It then compares the bytes each statement wrote.
  - **Mapping 1301's runs.** `attribute_runs.py translate` aligns 1301's A1 to M1 (same game, same turn) and names
    the M1 statement that wrote each of 1301's difference runs.

## 2. The 13 writers that differ (exact, M1 vs M2 final saves, turn 200)

Source: `<pins_dir>\evidence\1308\exact-savemap-aa-t200.txt`. File:line is the writing statement in
Release-5.4.8.

| # | writer (statement) | member | statements / bytes differing | cause | varies | cheapest way to make it deterministic (not implemented) |
|---|---|---|---|---|---|---|
| G1 | CvGame.cpp:10975 `visitor(game.m_strGameId)` | 36-char game UUID | 1 / 28 | `CoCreateGuid` in `CvGame::init` (CvGame.cpp:205-215) [C] | every new game, so within a process too [C]; kept by save/load [C] | derive it from the map and sync seeds, or write a fixed value when an option is set |
| G2 | CvMap.cpp:1789 `visitor(map.m_guid)` | map GUID, 16 B | 1 / 16 | `CoCreateGuid(&m_guid)` in map init (CvMap.cpp:883) [C] | every map init [C] | same: derive it from the seeds |
| U1 | CvNotifications.cpp:36 `m_iExtraGameData` | per notification slot | 156 / 555 | `Notification::Clear()` (CvNotifications.cpp:64-77) sets every field except `m_ePlayerID` and `m_iExtraGameData`. All 150 slots per player (`MaxNotifications`, `m_aNotifications[150]`, CvNotifications.h:39/115) are saved by `visitor(notifications.m_aNotifications)` (:123). Unused slots carry heap garbage from `FNEW(CvNotifications)` (CvPlayer.cpp:858). [C] | garbage depends on heap history: process to process [L]; within one process [I] | add `m_ePlayerID = NO_PLAYER; m_iExtraGameData = -1;` to `Clear()` |
| U2 | CvNotifications.cpp:40 `m_ePlayerID` | same | 162 / 566 | same [C] | same | same |
| U3 | CvReligionClasses.cpp:207 `m_iHolyCityX` | `CvReligion` | 4 / 16 | the constructor with a holy city (CvReligionClasses.cpp:185-199) leaves `m_iHolyCityX/Y` unset when `pHolyCity` is NULL, as it is for pantheons. The default constructor sets -1. [C] | stack garbage: process to process [L] | initialise both to -1 in that constructor's initialiser list |
| U4 | CvReligionClasses.cpp:208 `m_iHolyCityY` | same | 4 / 8 | same [C] | same | same |
| U5 | CvTeam.cpp:9227 `m_aiTechShareCount`; CvTeam.cpp:9239/9240 and 9306 `m_abAggressorPacifier`, `m_abPermanentWarPeace` | `Firaxis::Array<T, REALLY_MAX_TEAMS>` (80) | 2 / 32 here (1301 shows 9239 and 9306) | the reset loops (CvTeam.cpp:218-230) run to `MAX_TEAMS` = 64, but the arrays have `REALLY_MAX_TEAMS` = 80 entries and are saved whole. Teams come from `FNEW(CvTeam[REALLY_MAX_TEAMS])` (CvTeam.cpp:58). Only elements 64-79 differ, measured: elements 64-79 of :9240 and 66-73 of :9227. [C][L] | heap garbage: process to process [L] | loop to `REALLY_MAX_TEAMS` in reset, or value-initialise the arrays |
| N1 | CvUnit.cpp:29001 `m_strGreatName` | named units | 18 / 25 | great-person names differ, section 4 | process to process [L] | section 4 |
| N2 | CvUnit.cpp:29002 `m_strName` | same | 18 / 25 | same | same | same |
| N3 | CvGame.cpp:10950 `m_aszGreatPeopleBorn` | `std::vector<size_t>`: name hashes in birth order (`addGreatPersonBornName`, CvGame.cpp:8392; `stringHash`, CvGame.cpp:86) | 1 / 211 | same; also the count (1301: 149 vs 150, run 1) | same | same |
| N4 | CvCultureClasses.cpp:53 `m_szGreatPersonName` | `CvGreatWork` | 25 / 732 (24 change length) | a great work carries its creator's name [C] | same | same |
| N5 | CvCultureClasses.cpp:54 `m_eType` | `CvGreatWork` | 25 / 32 | the work's type follows the name: `SetGreatWork(GetGreatWorks(index))` (CvUnit.cpp:637). **Game content.** [C] | same | same |

The other 3,398,713 statements are byte-identical, including:

- all city, plot and unit-ID state;
- the random generators;
- the replay data;
- the embedded save database (its content).

**When each cause appears** [L] (base A/A, autosaves every 10 turns; `evidence\1308\aa-autosave-run-counts.txt`):

- Turn 0 (`AutoSave_Initial`) already differs, in 9 aligned runs: the GUIDs, notification and team garbage.
- The preDB difference runs grow from 1 to 2 at turn 30 and to 16 by turn 200.
- Great-person names first diverge at turn 62 in the trace runs (section 4).
- Aligned runs per save: 9 at turn 0, 23 at turn 100, 42 at turn 200.

## 2a. U5 fixed in the pins (ticket 0981, the MC's option (b), 2026-11-30) [C: the commit; L: D24 runs]

Why it mattered: D24 part 1 (writer identity, `tools/d10/run_d10.py`) compares the x86 and the x64 resave of one input
save. A `bool` entry of U5's arrays that holds a byte other than 0 or 1 is kept as that byte by the 32-bit build and
read back as `true` (written `01`) by the 64-bit build (2026-12-19, ticket 5758: only by a build whose PGO training never saved; one trained with saves keeps the byte too,
[mt-ai-c8.md](../08-performance/mt-ai-c8.md) 9.8), so part 1 fails whenever the writer of the input left such a
byte there. With 0918's Game.CanHandleActions on the pins (c41c088bd / 02447ba3a: one more Lua function registered, so
another heap history before `FNEW(CvTeam[REALLY_MAX_TEAMS])`) the x64 direct play's saves held freed text there
(`zeitalte`, ` her lif`) and part 1 failed in 3 of 3 runs, tiny body 2.541-2.560 MB and standard 5.207-5.316 MB, while
the old pins passed 3 of 3 on the same bin (research/06-tooling-and-workflows/release-builds.md section 14). Earlier
passes were the heap's luck, not the code's.

The fix, two commits on both pin branches, `CvTeam.cpp` only (patch-ids `f9efe10b0124` and `f49a65ef3b5a`):
- fork `x64-0981-canhandleactions` **af7e1a681** (on c41c088bd) / `i0-0981-canhandleactions` **cba2f9054** (on
  02447ba3a): the reset loops of `CvTeam::uninit` (`m_aiTechShareCount`, `m_paiTurnMadePeaceTreatyWithTeam`,
  `m_aiIgnoreWarningCount`, the ten `m_ab*` team arrays, `m_aiNumTurnsSinceVassalEnded`) and of `CvTeam::reset`
  (`m_aiTurnTeamMet`, `m_aiTurnWarStarted`, `m_aiNumTurnsLockedIntoWar`) run to `REALLY_MAX_TEAMS` instead of
  `MAX_TEAMS`. D24 on these heads: part 1 still failed, but on one run per input instead of 8-19 (3 of 3 runs);
- **126d6de1a** (x64) / **77812123a** (i0), the shipped pins: `m_abHasFoundPlayersTerritory`
  (`Firaxis::Array<bool, REALLY_MAX_PLAYERS>`, saved between `m_abHasMet` and `m_abAtWar`) is reset to
  `REALLY_MAX_PLAYERS` instead of `MAX_PLAYERS`. U5 above named three of these arrays; there were 18.

The sweep [C, 2026-11-30, the source at 126d6de1a]: `CvTeam.h` has 20 `Firaxis::Array` members: 18 sized
`REALLY_MAX_TEAMS` or `REALLY_MAX_PLAYERS` (80, `CvGameCoreDLLUtil/include/CvDLLUtilDefines.h:21-22`), each now reset by
a loop to its own size, `m_aiExtraMoves` (`NUM_DOMAIN_TYPES`, its own loop) and `m_aiNumTurnsSinceVassalTaxSet` /
`m_aiVassalTax` (`MAX_MAJOR_CIVS`, their own loop). No other class has a fixed array sized `REALLY_MAX_*`: the only
other uses are `std::vector` `resize`/`assign` to `REALLY_MAX_PLAYERS` in `CvCity.cpp` and `CvUnit.cpp`
(value-initialised) and preconditions; `CvPlayer`'s `Firaxis::Array` members are all `NUM_YIELD_TYPES` rows. Not swept:
arrays sized `MAX_*` whose reset loops stop at a smaller bound (another class of fault, none seen in D24).

Entries 64-79 are never read by the game, so play is unchanged (identity G/L/S IDENTICAL against the old pin on both
fixed heads); saves stay compatible both ways (an old save's garbage there loads and is never used; D239). The other
causes of this file (G1-G2, U1-U4, N1-N5) are not touched (U1/U2 since: 2b). Results of the D24 runs on the fixed pins: release-builds.md
section 14.

## 2b. U1, U2 and the trade difference tables fixed in source (ticket 5754, 2026-12-18, impl-5754, account B)

**State: in the pins since 2026-12-18 (ticket 5757, beta 10's pin batch 3: x64 f3ecf56a4, i0 3892d6efc; `upstream-dll-takes.md` 43; was: committed and
tested, not in a pin).** [C: the source at 5e3ed4743 and ef8e8971d] x64 **e0dc5eefd** (the fix) and **6c1b7f88c** (the `#line` numbers of
the trade package's blocks in `CvTradeClasses.cpp`, +2) on 5e3ed4743; i0 **c416c58f0** on ef8e8971d: the same four added lines, picked without a
conflict (the patch ids differ only because i0 lacks three neighbouring lines of #13679). Bundles and the carry row: `server/evidence/5754/README.md`.

- **The fourth cause that section 2 does not list:** `CvGameTrade::m_aaiTechDifference` and `m_aaiPolicyDifference` (2 x 22 x 22 ints). Section 2
  compared saves of turn 200; the first `CvGameTrade::DoTurn` (end of the first turn) builds both tables, so only a save before it shows them
  (mp-oracles.md 2.9, M2; first named in `research/sources/civ5-headless/dll-additions.md`, where the headless host's DLL has the same fix).
- **Value of the tables: -1**, by `ResetTechDifference` and `ResetPolicyDifference`, the two calls `DoTurn` starts with. Every reader in the DLL tests
  `> 0` (CvTradeClasses.cpp 2846-2965 and 6893-7036 at the pin + fix), so -1 and 0 read alike: no science and no culture from the difference.
  `Player:GetNumTechDifference` and `Player:GetNumPolicyDifference` return the number itself; the route tooltips ask for it only when the route's
  science or culture is above 0, which without a difference needs an influence bonus, so not in the first turn [I].
- **What changes in a game:** only a route weighed between the start and the first end of turn, with majors on both ends. It was weighed with
  whatever memory held (a large positive value reads as a huge science or culture gain, another one on each machine); now with no difference. An
  ancient start has no trade unit then; a late-era start can have one. The true difference of that moment (a civilization with a free technology)
  still counts only from the first end of turn, as before. `Reset` runs only in the constructor, `Init` and the destructor, so nothing
  is cleared in a running game.
- **Value of the slots: `NO_PLAYER` and -1**, the defaults of `Add` and the "none" of the code that reads them (`NOTIFICATION_TECH_AWARD`, the deal
  request). `Add` sets both after its `Clear`. Every reader walks the ring `[begin, end)`; the Lua getters that ignore it read neither field. The
  one more place: `RemoveOldestNotification` clears a used slot, which until now kept the old notification's two values in the save.
- **Loading:** `Serialize` reads both tables and all 150 slots in the same layout, after the object was made, so an old save loads and keeps the values
  it holds; they leave it as each slot is cleared and at the first end of turn. The format is unchanged (D239).
- **Neighbours:** none in these two functions. Every other saved or plain member of `CvGameTrade` and `Notification` is set there; the maps
  (`m_aiLongestPotentialTradeRoute`, the trade path copies) construct empty and are not saved. U3/U4 (pantheon holy city) are already -1
  at the pin, U5 is section 2a: with this fix only the two GUIDs (G1, G2) and the great-person names (N1-N5) of section 2 are left.

Failing first [L, saves of the old DLLs, `fields_5754.py set`, 2026-12-18 09:25]: D24 Tiny turn 25, x64 and x86: 6,600 of 6,600 slot ints not -1;
Standard turn 200: 6,293 of 6,294; the turn-0 saves of 5749's pair: 968 of 968 table ints and 6,600 of 6,600 slot ints.

**Results log with the fix, 2026-12-18 09:53-10:15** (GAP 5754, #47631 and #47660, workstation, headless; impl-5754; `cmp.txt`, `d24-report.txt` and
`run.txt` in `server/evidence/5754/`). VP 5.5.1 data, the 0.1b9h1 take's VP64Server.exe (01a5ccaf), DLL logging off. Arms: pin = 5e3ed4743 release-pgo
(69e7688b), fix = 6c1b7f88c fast, no LTO (efa473e6), x86 fix = c416c58f0 release without LTO (dc434465). All `[L]` unless marked:

- **Both lines compile:** x64 0 errors, 0 unresolved, narrowing gate 0 new sites; x86 built and linked.
- **Two new games of one spec** (bytes that differ between the two saves):

| saved | pin, trade tables | pin, free slots | fix, both fields | rest of the body, either DLL |
|---|---|---|---|---|
| Tiny, before turn 0 | 1,728 | 104 | 0 | 0 |
| Tiny, turn 1 | built by then | 102 | 0 | 0 |
| Tiny, Industrial start, before its first turn (250) | 1,783 | 103 | 0 | 0 |
| the same, 20 turns on (270) | built by then | 102 | 0 | 0 |

  Set values: in the pin's two turn-0 saves 968 of 968 table ints and 6,600 of 6,600 slot ints are not -1, in the fix's none. With the fix two runs
  are equal in the whole body, the process's own values (game id, map guid, update counter) aside.
- **Play is the same, pin against fix:** every table of stats.db IDENTICAL: Tiny 100 turns (36,853 rows), Standard 200 (387,196), the Industrial start
  20 turns (11,811). After one turn the bodies differ only in the free slots and in 16 bytes from offset 38, the DLL's version string. Not shown: that a
  route was weighed before the first end of turn in the Industrial game, so "no change there" holds for this seed only.
- **D24 tiny + standard, x64 fix against x86 fix: PASS**, all three parts; only the exception `dll-version-string` used. Its A/A controls (a continued
  save against the direct play, one DLL) differ as on the pins (5652's report) and do not gate. All eight saves hold only set values.
- **Old saves load:** the pin's turn-0 save and the reference save HUGE_0350 (a copy) load with the fix and keep the old values; written again at once
  they equal the pin's own second save but for the version string (40 and 42 bytes longer than the file loaded, by the pin alike). Played on (5 and 3
  turns) pin and fix end in the same game summary. The fix's save loads in the pin. Then 1,200 and 884 slot bytes differ: all in the ring of one
  player, the server's autoplay observer (active player 4 and 8 in `server.log`), whose slots are cleared again when it is set up [I: by
  `CvNotifications::Init`]; the fix writes -1 there, the pin leaves what the file held.
- **Not run:** a game in the EXE, the network pair of 5749 with the fix. (Run since by 5757, 2026-12-18: D24 huge, which loads an old save in the x86 DLL,
  and the release-pgo build; both pass, `upstream-dll-takes.md` 43.8, 43.9.)

A trap: `run_server.py --turns` is a game turn. An Industrial start on Standard speed begins at game turn 250, so `--turns 20` ends at once with exit 0
and no turn played (the first run of this case; run again with 270).

## 2c. A unit's stored path: questions of the interface no longer write it (ticket 5825, 2026-12-19, impl-5825, account B)

**State: committed and tested, not in a pin.** x64 **80b1d4bf8** on f3ecf56a4, i0 **aaf97d865** on 3892d6efc, the same patch id; four files, +18 -27; patches
and the carry row in `server/evidence/5825/`. Found by 5793 (the one differing record of a control). A fault of the stock DLL; nothing sent upstream.

**What is stored [C: the source at f3ecf56a4].** A unit keeps its last searched path (`m_kLastPath`, origin, destination, flags, time slice; saved at
CvUnit.cpp 29387-29391). `CvUnit::ComputePath` (30522) writes it whenever a caller asks through `CvUnit::GeneratePath`, a question included. Orders ask the
record's age: `HaveCachedPathTo` wants the same origin, destination, flags and time slice, so `ContinueMission` searches again on every machine, and an
overwritten record changes nothing there. Four readers do not ask its age:

| Reader | Reached | What it takes from the record |
|---|---|---|
| `SentryAlert` (30447) | `AutoMission` (CvUnitMission.cpp 77), for a unit that is no combat unit; `doTurn` (3118) for a sentry | the danger at the plot where the first turn's move ends: above the limit the order is **cancelled** |
| `ComputePath` with `MOVEFLAG_CONTINUE_TO_CLOSEST_PLOT` (30530) | squad moves only (the option SQUADS, off by default) | the **end** of the stored path becomes the destination |
| `IsDoingPartialMove` (30198) | `ContinueMission` 364, 445, 943; CvGame.cpp 9298, 9329 | whether the unit waits on its own plot for the next turn (an airlift) |
| `IsUnitInActiveMoveMission` (15737) | squads only | whether a move order still runs |

A human's `AutoMission` runs at the end of the turn (`CvGame::updateMoves`), after the player's last question.

**Who wrote it without an order [C].** Four queries, all from the interface, none called by the AI:

| Query | Asked by | Now |
|---|---|---|
| `CvGame::GetCombatPrediction` (CvGame.cpp 13867) | the enemy panel, for each enemy under the mouse pointer | a search of its own, the same flag, nothing stored |
| `Unit:GetMeleeAttackFromPlot` (CvLuaUnit.cpp 1054) | the enemy panel, before the first, also for cities | the same |
| `Player:GetRecommendedFoundCityPlots` (CvLuaPlayer.cpp 13516) | InGame.lua 1016, each time a settler is selected while the player has a city; "no tile recommendations" hides only the marks | `DoesPathExist` with the same limits |
| `Player:GetClosestGoodyPlot`, `IsAnyGoodyPlotAccessible` (CvPlayer.cpp 49425) | no Lua file of Vox Populi | the same |

`Unit:GeneratePath` of Lua, `TurnsToReachTarget` and the EXE's path queries (CvDllContext.cpp 1144-1187) stored nothing before either. Cost [C]: the panel's two
calls have different flags, so the second was never answered from the first's record: at most 2 searches per enemy plot before, 2 now. The goody query
searches once per hut and unit, before and now.

**Does a difference in the game follow? [L: headless, 2026-12-19 08:53-08:57 EST]** Two copies of one Tiny save at turn 2, played to turn 4 by a human player with
the same orders; one copy also asks the interface's questions each turn (`probe_5825.lua`; a scratch `server.exe` that lets a human end turns, never a product change).
pin = f3ecf56a4 release-pgo (4d9ff7cd), change = 80b1d4bf8 fast without LTO (97ff83b4).

| Case, question asked | On the pin | With the change |
|---|---|---|
| Melee unit, move order over several turns, forecast over an enemy | the stored path points at the enemy, the unit moves as ordered; saves differ **only in that record** | saves equal |
| Unit waiting in a city for an airlift (a partial move), the same forecast | the same: only the record | saves equal |
| Worker, the next stop threatened; the **goody query as a stand-in** for the settler query | not asked: the order is cancelled at the end of the turn and the worker stays. Asked: the danger was read at the goody path's stop, the worker walks on and is **gone** on turn 4 | saves equal, the worker stays |
| SQUADS = 1 (the mod "(4a) Squads for VP"), a squad move, the forecast over an enemy | not asked: at 7,14 on the way to 6,7. Asked: the unit took the forecast's plots for its target and stands at **8,21**, the order done | saves equal |

- **So:** with the default options the fight forecast alone changes only the record (a combat unit never reaches `SentryAlert` with an order); a settler's
  suggestions can change a decision. That the settler query writes the record is [C], that its reader then decides otherwise is [L] with the stand-in: the query
  itself needs a unit selected in the EXE, which a headless game does not have. First variable to differ: `CvUnit::m_kLastPath`. Not seen in a real network game.
- **Squads are wrong in single player too:** the forecast sends a squad's unit to the enemy. The change mends that writer. Not mended, a separate fault [C]:
  `DoSquadMovement` clears the old path only on the ordering player's machine (CvUnit.cpp 15611) before it sends the order, and the order reads the stored path.
- **Broad check [L]:** a Standard save of turn 200 played 30 turns, after every update each melee unit asks about up to two enemies within 4 plots: 2,025 forecasts (925 with
  another plot to attack from). Plot, strengths, damage and prediction of old and new code: **0 differ**. Saves asked against not asked: pin 6 path records differ, nothing else;
  change equal. Not asked, pin against change: equal (the version string aside).
- **D24 Tiny and Standard, x64 change against i0 change: PASS**, all three parts. The pin's own Tiny T100 and Standard T200 against the change's: every table of stats.db
  identical (36,853 and 387,196 rows), the same game summary. Saves both ways (turn 230): each of the two DLLs' saves loaded by both, saved at once and after 3 turns: equal.
- **Both lines compile:** x64 0 errors, 0 unresolved, narrowing 0 new; i0 release without LTO. **Not run:** D24 Huge, a release-pgo build, the EXE, a network pair.

**Other stores that a question of the interface fills (ticket 5826, 2026-12-19) [C].** The unit supply of a player (`m_iNumUnitsSuppliedCached`, not in the save: upstream #13917, waits for a pin batch) and, not
mended, the military, economic and production might (`updateMightStatistics`, once per turn, **in the save and in the sync checksum**), the found values of plots and the trade screen's item values: table in
[upstream-dll-takes.md](upstream-dll-takes.md) 48.7.

## 2d. The boredom part of the tourism modifiers: kept over a save (ticket 5828, 2026-12-19, impl-5828, account B)

**State: committed and tested, not in a pin.** x64 **f141c2df3** on b44ba16e5, i0 **f8eb23ae3** on 461a7ac0b, the same patch id (c3d3370e); three files, +34 -7; patches
and the carry row in `server/evidence/5828/`. A fault of the stock DLL (Vox Populi); nothing sent upstream. Found by 5820 (`upstream-dll-takes.md` 46.6).

**The fault [C: the source at b44ba16e5].** `CvPlayerCulture::m_iBoredomCache` was in no save. Its only writer is `CvPlayerCulture::SetBoredomCache`, called at the end of
`CvPlayerCulture::DoTurn` with `CvPlayer::GetUnhappinessFromBoredom()`; the only readers are `GetTourismModifierWith` and its tool tip: in Vox Populi the modifier of A on B grows by
max(0, B's value - A's). `CvGame::doTurn` runs `DoTurn` for the major civilizations in the order of their ids: each first counts its influence, then renews its own value. So the number written at the
end of turn T works until the end of turn T+1: for the culture screen, for every single event with modifiers (`ChangeInfluenceOnTimes100`) and for the next count. `Init` (a load too) sets 0.
After a load the first to count compares 0 with 0 and gains too little; a later one is compared with civilizations that have renewed theirs while its own is still 0 and gains too much. That is
why one lost number gives both signs (this corrects 46.6, which took it that a loss can only lower a gain).

**Shown [L: headless, 2026-12-19 10:56-11:02 EST, the pin with a probe, `cmp.txt`].** The turn after the save, influence of every player on every other one, against the game that runs on:

| Case | living civilizations | zeroed in the running game, nothing saved | saved and loaded (pin) | loaded, the running game's values put back |
|---|---|---|---|---|
| Tiny T1 | 4 | equal (nobody has met) | equal | equal |
| Tiny T31 | 4 | gains equal (no tourism yet), 2 of 4 modifiers wrong | the same | equal |
| Tiny T106 | 4 | gains equal, 3 of 4 modifiers wrong | the same | equal |
| Standard T56 | 8 | gains equal, 22 of 32 modifiers wrong | the same | equal |
| Standard T206 | 7 | 6 players wrong, -4.0 % to +5.3 % | the same six, the same numbers; single events too (170,900 for 158,600) | equal |
| Huge T357 | 7 | 7 players wrong, -19.9 % to +21.1 % | the same seven, -19.9 % to +18.9 % | 6 players equal; player 7 -1.8 % |

In every pair of players that differs in the first column nothing differs but this part of the modifier. So the value is the whole of the fault, with one rest (below).

**The other members of `CvPlayerCulture` that are not saved [C].** `m_pPlayer`: set by `Init`, harmless. `m_iBoredomCacheTurn`: 0 after a load, harmless (it only stops a second write in one turn; at the end of
turn 0 it stops the first one in every game). `m_influenceTrendCache`: the trend per player with the time slice it was worked out in; never cleared, so after a load **in the same process** an old
entry with the same slice number could be read once [I, not seen; not mended: one `clear()` in `Init` would do]. All that `DoTurn` reads from elsewhere is in the save or worked out from it on each call: the cities' kept yields,
medians and need modifiers, yields from minors, annexed minors and espionage, happiness, the bonus turns, the policy modifiers, religion, trade, war score.

**Why it is not worked out anew after a load [C, L].** The yields, medians and population it depends on have changed by the moment of the save. Worked out at the load it was off by one for one player in each of the two late games
(26 for 27, 13 for 14) and right for all others: in the first turn Standard T206 then had single events of 4 players off by 0.1 to 1 % and the counts equal, Huge T357 one player +0.5 %. Near, not equal.

**The mend.** The value plus one is kept in an entry of the save that was always 0 and that nobody reads: `m_aiLastTurnCulturalIPTTimes100[own id]`, the influence per turn on oneself. Size, order and version of the save stay
(D239 holds). 0 = not set. Written by `DoTurn` only, never by a save, so the running and the loaded game hold the same entry, and so do their turn digests.
- **Nobody reads that entry [C: every caller].** `GetLastTurnInfluenceIPTTimes100` is called by `GetInfluenceTrend` alone; that and `GetTurnsToInfluential` are asked about other players by `CvCultureClasses`, `CvTradeClasses`,
  `CvCityStrategyAI`, `CvDiplomacyAI`, `CvEspionageClasses`, `CvPlayerAI`; `CultureOverview.lua` leaves out the own player; no Lua function gives the number itself. The getter now answers 0 for oneself, as before.
- **An older DLL (Vox Populi 5.5.1 as it is, or an earlier VP64)** loads such a save, never looks at the entry and writes 0 there at the next end of turn [C]. A mod's Lua that asks there for the trend of a player on
  itself would see these few hundredths of a point of influence for one turn, against its whole culture: no change of the answer in practice.
- **A save by an older DLL** has 0: `RestoreBoredomCache`, called when the last player is read, puts the value of now (near, see above). Not at turn 0 and 1, where the running game has 0 too.
- **Other cases [C]:** a save in the middle of a turn and an autosave hold the entry as it stands, so they are equal by construction; hot seat and a rejoin load the same save by the same code; a player without cities has the value 0 (1 stored);
  a dead player is not touched; a save of turn 0 holds nothing and gets nothing.
- **If upstream ever gives that entry a meaning, or begins to read it, the value has to move.** The comment in the code and the carry row say so.

**Result [L: the change with the probe, 11:02-11:07 EST].** Running against saved and loaded, the same six cases: **influence of the first turn equal** for every player on Tiny, Standard and, but for player 7, Huge; single events
equal; modifier, influence per turn and tool tip of the culture screen equal before the save and after the load, but for the base tourism of player 0 on Huge (next paragraph).

**What still differs, not this value [L, Huge T357, the same on the pin and with the change].**
- *Player 7's gain, -1.8 %:* its own base tourism, 627.69 against 616.44 for everybody alike; at the load all its cities are equal. The turn's play between the load and the count differs (its units
  stand elsewhere, the buildings of Palenque give other yields), so the count works with other cities. A loaded game's units play otherwise than the running game's in Tiny T106, Standard T206 and Huge T357:
  the open difference of `d10-save-identity-test.md` section 2, not of this ticket; which state steers them is not established.
- *Player 0's base tourism in the culture screen, 409.25 before the save and 411.75 after the load:* one city (id 131088), 64 and 66.5, its kept number and the one worked out on the spot agree on each side, so the city itself
  differs by a small thing at the load. Equal again at the count of the same turn. (Corrected 2026-12-20, ticket 5842: not a difference of the load;
  the two numbers were read before and after the same call, section 2j.)

**A game without a load is unchanged [L, 2026-12-19 12:04-12:54 EST, workstation, headless, VP 5.5.1 data, server.exe 01a5ccaf; `d24-report.txt`, `cmp.txt`].**
- **D24: PASS**, tiny, standard, huge, parts 1 to 3: x64 fast f297697c of f141c2df3 (0 errors, 0 unresolved, narrowing 796 sites, 0 new) against the i0 release without LTO 86a80298 of f8eb23ae3.
- Against the pin's own kept plays (release-pgo): every statistics table and `final-summary.txt` the same, 36,853, 386,888 and 618,356 rows. The huge one starts from an old save, so its influence is already the mended one; that
  moves no statistic in 50 turns. With the help for old saves switched off in the probe build: the same.
- Saves, pin against change: a new Tiny game after 4 turns differs in the two GUIDs and the four entries, Tiny T34 and Standard T59 in the 4 and 8 entries alone. Games that start from an old save with tourism differ in influence too, as meant.
- Saves both ways, Huge T375, 3 turns on, each save loaded by both DLLs: the same statistics and summaries. The pin's save written again at once by both: exactly seven numbers differ, the seven entries (value + 1); the change's: equal.

**Not verified.** A release-pgo build and the 43-civ pair (the pin batch's gates); the EXE; a network game or a rejoin, hot seat, a save by hand in the middle of a turn (equal by construction, above).
**Again:** `server/evidence/5828/run_5828.sh` (steps in its head), as a desk job through `gap_5828.sh`.

## 2e. A squad's order is worked out on one machine only (ticket 5832, 2026-12-20, impl-5832, account B)

**State: shown on the pin, mended on a branch (x64 2065dd018 + 62fc8bafa, i0 000118f39), not in a pin, not for beta 10.** Row MP15 of `mp-fault-causes.md`.

**Who meets it.** Players of a multiplayer game with the mod "(4a) Squads for VP" (the DLL option `SQUADS`, off without the mod; its modinfo says SupportsMultiplayer 1). Inside the mod the option to escort civilians is ON by default (Squads.lua 21), so the first right click with a civilian and a soldier on one plot is enough. A single player never meets it: there is only the ordering machine.

**The order's way [C: the source at b44ba16e5; e90b3913f has the same lines, shifted].** `CvUnit::DoSquadMovement` (CvUnit.cpp 15686) is called by Lua `Unit:DoSquadMovement` alone, and that by Squads.lua (right click), so on the ordering machine only. The others get one PushMission message per unit.
What the ordering machine writes by itself, and what that means elsewhere:

| Written there alone | By | On the other machines |
|---|---|---|
| mission queue and stored path emptied | `DoSquadPlotAssignments` 15611 | `CvUnitMission::PushMission` keeps the path for a move order and `ComputePath` (30530) takes the END of a stored path as the target: a squad ordered anew on the march goes on to its OLD destination |
| links, equal moves, fortify of an escort | `LinkUnits`, from 15644 and 15656 | only the leader of the linked group gets an order (15704), and the leader is the CIVILIAN: the civilian marches, its escort stays where it was |
| squad number, end of movement type, squad destination | `AssignToSquad` 15339, `SetSquadEndMovementType` 15911, `SetSquadDestination` 15858 | no detour when the destination is taken (30541), another end of the move (CvUnitMission.cpp 499-557, 723) |

**The show [L: headless, 2026-12-20, two copies of one Tiny save, 5 turns; the second copy gets only the messages the first one sent].** `server/evidence/5832/cmp.txt`; the first differing turn change, on the pin e90b3913f (the same play on b44ba16e5):

| Case | The ordering machine | The other one | First variables of the DLL's sync list that differ |
|---|---|---|---|
| ESCORT: tank and worker, one order, default options | both march, linked | the worker marches, the tank stays at 3,19 | `m_iX`, `m_iY`, `m_iMoves`, `m_bIsLinked`, `m_iLinkedMaxMoves`, `m_iLinkedLeaderID` of the tank |
| AGAIN, AGAINNUM: a second target on the march (the other copy does not know, or knows, the squad number) | turns to 4,13 | goes on to 6,7 | `m_iX` |
| TAKEN: a unit stands on the target | goes round | its order ends, it stays at 5,18 | `m_iX`, `m_iY` |
| WAKE, CHANGE, REMOVE | - | places alike in these games | none; the squad fields in the save differ |

**The change.** Squads.lua stays as it is. The Lua functions send the player's choice as a message (NetMessageExt 1012 squad number, 1013 end of movement type, 1014 order), and every machine writes the state and works the order out. The interface shows a new squad number at once from a value that is not saved and that no rule reads. Clearing the path on every machine (two lines) would have mended the first row only.
With the change all seven cases are EQUAL on both copies, digests and whole saves.

**A single player's game is unchanged:** the same clicks on one machine, pin e90b3913f against the change: places, links, activity and orders of the units equal turn by turn, and the whole end saves equal byte for byte in all seven cases (only the DLL's own commit name differs); so is a march without the scratch server's network step. With the mod off: the pin's and the change's Tiny (T100) and Standard (T200) games identical (statscmp, final summary). Saves both ways equal.

**Traps.**
- The DLL fills its sync lists only for objects made in a network game (CvUnit.cpp 527, CvCity.cpp 546, CvPlayer.cpp 2319, CvPlot.cpp 128): the turn digest of a single-player game compares counts and ids only and says "equal" whatever the units do. The scratch server loads the save as a network game and goes back after the first update (`srvpatch_5832.py`, `C5_5832_SYNCVARS`).
- A headless human game of `continents-tiny-fixed-seed` stops at turn 7: a civilization meets the human and its leader screen waits for ever ("turn does not advance"). Play to turn 7 at most.
- `TryEndSquadMovement` sends a mission for the unit (alert or sleep). Once every machine runs it, only the owner's may send: the EXE sends in the name of its own player [I: the EXE's side not read].

**Beside it, mended on 2026-12-20 (ticket 5866, impl-5866, account B; x64 b1c99fa0b + 799b6d396 on 5832's 62fc8bafa, i0 1137fdf + cad74eb; not in a pin, goes into the SAME pin batch as 5832):** this replaces "beside it, not mended" of the same day.
- (a) The end type. At an order only the squad's first unit took the option's end type; units built since the option was set kept type 0, also in a single player's game. Message 1014 now carries the type (its fifth number) and every unit of the squad takes it. [L: two tanks, "wake each unit": the second one ended on alert (activity 4) before, awake (0) after. "Wake all when all have arrived", the last unit to arrive not being the first of the squad: nobody was woken before, both after.]
- (b) The Lua functions `LinkUnits`, `UnlinkUnits`, `DoGroupMovement`, and `MoveLinkedLeader` beside them, wrote on the calling machine only; no Lua file of Vox Populi calls them [C: grep], a modmod may. Shown for each on 5832's DLL [L, as above]: the first variables to differ are `m_iMoves`, `m_bIsLinked`, `m_iLinkedLeaderID` (LinkUnits, with the mod off too), `m_iX`, `m_iY` (the three others). In a network game they now send 1015 to 1018; in every other game they act at once, as before. With both options (SQUADS, LINKED_MOVEMENT) off the messages do nothing on any machine. `DoGroupMovement` read a NULL plot for a neighbour whose place in the group would be outside the map [I: by reading, the old DLL was not run there]; it now takes the next best plot [L: the change, a target in the lowest row].
- With the change all pair cases end in equal digests and whole saves; a single player's games on both DLLs are equal byte for byte but for the DLL's commit name (four functions, squads of one type, mod off), and differ for a squad of mixed types as (a) says: the type, and who is awake at the end. D24 tiny and Standard PASS. `server/evidence/5866/cmp.txt`.
- The message's frame is the EXE's "move great works" message with six numbers: no length, no version. A DLL with 5832 alone sends 1014 with -1 in the fifth number, which the new one refuses; the other way round the old one ignores it. Nothing in the message keeps two different DLLs in step.
- Wrong messages (115: a unit of another player, gone, dying or never there, another sender, plots outside, squad numbers and end types out of range) do nothing on either copy: the end saves equal the game's without them.
- A plot number from a message: `CvMap::plot` wraps x on a wrapping map, so an x beyond the edge names a valid plot (the same on every machine); only y can be outside.
- Seen and left [L, the same before and after]: with "wake all when all have arrived" and every unit set to it, a unit that arrives one turn before the last stays on alert when it was made later than the last one (case WAKE), and is woken when it was made earlier (case NEAR); its alert mission then seems to start only after the wake-up [I].

## 2f. Units play otherwise after a load: the danger plots' build turn and the builders' table (ticket 5841, 2026-12-20, impl-5841, account B)

**State: two causes shown, both mended in commits of ours, D24 (Tiny, Standard) and the saves both ways passed on 2026-12-20, not in a pin.** On e90b3913f (x64) and ce6d3ad3a (i0), the same patch ids on both lines. The commits were made anew on 2026-12-20 05:1x EST (message and committer only, the trees are the same), so the DLLs of the runs carry the hashes before that, 4195fb54b (x64) and 5e91e10ed (i0), in their version text;
patches, probe, scripts and every comparison in `server/evidence/5841/`. Faults of the stock DLL (Vox Populi); nothing sent upstream. This names the state that `d10-save-identity-test.md` section 2 left open.

**Cause 1: the danger plots count as built in this turn after a load [C: the source at b44ba16e5 and e90b3913f; L].** `CvDangerPlots` keeps the known and the vanished units (seen last turn, out of sight now)
in the save, but not `m_iTurnBuilt`, `m_bDirty` or the plots. `CvDangerPlots::Read` sets the turn to -1, `CvPlayer::gameStartInit` builds the plots at once and the turn becomes the present one. When the player's own turn
comes, `UpdateDanger` (called by `doTurnPostDiplomacy`) takes it for a change of war in the same turn and not for a new turn: no unit is found vanished, the list of the turn before stays, and the plots hold none of them.
Readers: every path and tactical decision (`GetDanger`), `CvPlayer::IsVanishedUnit` (`CvTacticalAI.cpp` 490, `CvUnit.cpp` 31345).

**Cause 2: which builder has which task is not in the save [C, L].** `CvBuilderTaskingAI::m_assignedDirectives` is emptied and filled again in each turn of the player. `CvUnit::DoFinishBuildIfSafe` (top of the unit's turn)
finishes a road that needs one more turn only if the worker stands in that table with this build on this plot; the worker then has its moves for something else. After a load the table is empty, the worker is given the same road as its
order of the turn. Second effect [C]: `RefreshPlans` (a human changes a plan) keeps the assignments it finds there. The table was also never emptied when a second game was loaded in one process [C].

**Shown [L: headless, 2026-12-20 02:05-02:17 EST, the pin e90b3913f with a probe, `cmp.txt`; cause 1 also on b44ba16e5, 2026-12-19 15:03-15:12, `cmp-b44.txt`].** Two turns from the save on; the game that runs on against the game saved
and loaded; then one switch at a time in the running game. Lines = every order given and every change of plot by every unit of every player:

| Case | orders and moves, running / loaded | danger plots "built now" in the running game | and the builders' table emptied |
|---|---|---|---|
| Tiny T31 | 338 / 338, first difference at 7 (a value read, no other move) | equal to the loaded game | equal |
| Tiny T106 | 822 / 798, at 4 | equal | equal |
| Standard T56 | 850 / 851, at 294 | equal | equal |
| Standard T206 | 3,062 / 3,139, at 1 | differs from line 372 (two workers on roads) | equal, all 3,139 |
| Huge T357 | 5,185 / 5,140, at 1 | differs from line 948 (a worker on a road) | equal, all 5,140 |

So these two are the whole difference in orders and moves of these five saves. On b44ba16e5 nine further suspects together (the cities' operation slots, `CvPlayerManager::Refresh`, yield statistics, unit supply, leadership counts,
Great Works yields, trade paths, homeland AI, closest city maps) changed no order.

**The mends.**
- **1 (x64 569c5c3b9, i0 e8c05f57d, patch id 980d6dbc; `CvDangerPlots.cpp/.h`; until 02:34 EST 2026-12-20 it was 61c245568 and aac666055, without the check of the turn below).** The turn the plots were built in, whether they hold the vanished units and whether they are dirty are kept in the save, and the load builds the plots from the saved
  known and vanished units. Form of the save unchanged (D239): the state is one more entry in the saved list of vanished units, owner NO_PLAYER, which no unit has and no code asks for [C: every reader]. An older save has no such entry and loads as before.
  The state counts only in the turn the game was loaded in: `CvPlayer::gameStartInit` (`CvPlayer.cpp` 2303) returns before the first update for a player who is dead then; if he is liberated later, his first update is a turn change like any other,
  as in the running game. Without that check he would for one turn have gone by the units he knew when he died [C].
- **2 (x64 67b401516 + 835c47bd8 for the `#line` numbers, i0 2a1318c48, patch id 32557da9; `CvBuilderTaskingAI.cpp/.h`).** Nothing new in the save: the table is made anew, when first needed after a load, from the units' own missions. Only
  `ExecuteWorkerMove` gives a build mission its second value (the kind of task); a mission counts if it was given in the last turn the player's builders got any, not older than the turn before. Units a human leads himself are left out.

**Result [L, the same run].** With both mends the loaded game gives **every order and move as the running game in all five cases** (338, 822, 850, 3,062, 5,131 lines), and units, gold and cities at the top of each turn are equal but for one
number (below). The statistics of the next turn differ only in the order of rows of `BuildingYields`, but for Standard T206. A running game without a load in it is unchanged on Tiny and Standard.
- **An old save plays a little otherwise than before, on purpose:** mend 2 works for old saves too. Standard T206 and Huge T357: the workers of cause 2, nothing before them; Tiny and Standard T56 equal. So the Huge game that
  starts from the old T350 save parts from the pin's own play at T350 already (the first difference is two workers on roads, 393504 and 393555): kept plays of the pin that start from an old save are no longer a reference for it.

**Read once more as a reviewer (2026-12-20, second worker) [C; lines of x64 835c47bd8, for 0.1b9h2 of its public source, tag export/x64-51ff1e4].**
- **A game that was never loaded.** Mend 1: the state is set only in `Read` (`CvDangerPlots.cpp` 648-654); the constructor (31-33) and `Uninit` (58-60) set it to "none". What runs: one flag kept per rebuild of the plots (254), one test of a local flag per unit in that
  rebuild (287), nothing per plot and nothing in `GetDanger`. Mend 2: the flag is true only after `Read` (`CvBuilderTaskingAI.cpp` 132); the constructor (34) calls `Uninit`, which sets it to false (99). What runs: one test of the flag when the table is asked or written.
- **Saving changes nothing [C, L]:** with every living player written as into a save at the top of every player's turn (25,000 times on Standard T50-90) Tiny T100-150, Standard T50-90 and T200-230 give the same orders (24,893, 20,841 and 49,566 lines), the same statistics (48,827, 33,157 and 172,882 rows) and the same last save, byte for byte. `GetStateForSave` (632) and `Write` (670) are const and put the entry into a copy of the list.
- **The save in 0.1b9h2, and back.** That DLL touches the list in five places: it empties it at a turn change (`CvDangerPlots.cpp` 231), puts units it has just looked up into it (312), reads and writes it whole (590) and looks in it for an
  existing unit's owner and id (`CvPlayer.cpp` 47719, asked by `CvTacticalAI.cpp` 490 and `CvUnit.cpp` 31345). No entry is ever turned into a player, so `GET_PLAYER(-1)` cannot happen. The entry is gone at the first turn change that DLL makes for
  the player. It has cause 1 itself, so his first turn after the load is none and the entry lives one turn longer [L: step `chain`, loaded at T106, saved at T107: "built in T105" still there] (put right on 2026-12-20; this said one turn at most). When such a save comes back, the new DLL believes the entry: the turn in it is one or two behind, so the player's next turn is
  a turn change, which is right and what the game that ran on does. In the rest of the present turn a forced rebuild would look for vanished units once more. It heals at the next turn.
- **When the plots are first updated after a load.** The turn of the load is `CvPreGame::gameTurn`, in the save's first part and read before the players (`CvPreGame.cpp` 1754). A save in the middle of a turn, the autosave at a turn's end and a rejoin (the joiner reads the host's save) all make their first
  update in that turn (`CvDllPlayer::LaterInit` calls `gameStartInit`) and restore. Should a first update come after the counter has moved, the plots take the saved build turn and it is a turn change; the running game, whose build turn is the same number, does the same. The entry is taken off the list in `Read`
  and the state dropped at the first update; only a player who is still dead writes it again, with the old build turn that the running game writes for him too.
- **Who reads the builders' table:** `CvUnit::DoFinishBuildIfSafe` (`CvUnit.cpp` 25021), roads only; `CvHomelandAI::ExecuteWorkerMoves` 3835 (after a human changed a plan: builders that have acted keep theirs) and 3857 (a builder that has a task already, as when a human automates a worker in the middle of his turn);
  `RefreshPlans` (6682); and for the screen `CvLuaPlayer.cpp` 13158 and `GetWorkerPlanOverview` (7024). For computer players only the first matters: `PlanImprovements` (`CvHomelandAI.cpp` 1231) empties the table before 3857 in each of their updates.
- **A human's automated workers in a network game.** The rebuilt table depends on the missions, the places, the automation and the turn, which are all in the save and the same on every machine (`CvUnit.cpp` 29304, 29368-29385), and `ExecuteWorkerMove` gives their orders on every machine; so a machine that rejoins makes the entries of the workers
  that have an order of that turn, which is what `DoFinishBuildIfSafe` asks. **Not mended, as in the stock DLL [C, not seen]:** the list of suggestions for workers a human leads himself has no mission behind it and is empty after a load in the middle of his turn, as is `m_directives`. If he then automates such a worker in the same turn, the machine that
  loaded chooses its task otherwise than the others.

**What is left.**
- **A third, small thing, new with e90b3913f: the unit supply cache [L: step `third`, 2026-12-20 05:00-05:02 EST; mended by ticket 5867 the same day: cause, mend and numbers in section 2h; until then: not mended, proposed as its own ticket].** Standard T206, top of T208, city 131096 of player 0: production 114,063 in the running game, 114,468 after the load, the player's gold +18.20; with the mends too; no order differs. Each switch alone in the running game of
  the pin: only 16, which empties `CvPlayer::m_iNumUnitsSuppliedCached` and `m_iNumUnitsSuppliedCachedWarWeariness`, gives the loaded game's two numbers; 2, 4, 8, 32, 64, 128, 256 and 512 change nothing. 1041 (the two causes and this one) gives the loaded game in every line, 3,139 orders, production and gold. So with it all that the probe sees is explained. [C: lines of x64 835c47bd8]
  The two numbers are not in the save and `GetNumUnitsSupplied` (`CvPlayer.cpp` 17292) keeps the first answer until it is emptied (`doTurn` 10163 and 20901, 29438, 42228, 42236); a load empties it in the middle, so the loaded game counts the supply anew with the cities and people of that moment. On b44ba16e5 the loaded game was equal, but the nine suspects together gave the same two numbers.
- **The rebuilt table against the running game's, roads alone (2026-12-20 04:16-04:18 EST, the mended DLL with the probe, 13 games) [L]:** **350 of 350 roads that `DoFinishBuildIfSafe` may ask for stand in both tables with the same place and build, none in one only.**
  Over all builds 1,093 of 1,210 are the same. The rest, each printed (`M` lines): 33 roads and 22 other tasks of player 0 on the two turns in which the headless run's autoplay has stopped and he counts as a human whose workers are not automated
  (left out on purpose; `DoFinishBuildIfSafe` returns for them in its first line, `CvUnit.cpp` 25012) and 62 tasks that first remove a feature (the mission names the removal, 44 times a jungle and 18 times a forest; the table names the task behind it), never a road. So the mismatch changes no road: mend 2 is right as it is. **More turns (step `roads`, 2026-12-20 04:58-05:00 EST, `cmp2.txt`; Tiny T100-150, Standard T50-90 and T200-230, Huge T350-364): 662 of 662 roads in both tables, none in one only**, 2,628 of 2,822 tasks of all kinds the same in every value, the rest as above.
- The plots between the load and the player's own turn are built from where the units stand now, not from where they stood when the running game built them; 7 to 19 players' plots differ by that. No order was seen to depend on it.
- The last saves of the two games still differ in length (1 to 4 KB); not looked at.
- **A long game still parts once [L: D24's own runs, the mended x64 DLL, 2026-12-20; explained and mended by ticket 5868 the same day: section 2i].** The save of the running x86 game, played on, against the game that was never loaded: Tiny T25 to T100 is **equal in all 32,611 statistics rows from T27 on** (only the order of the rows of `BuildingYields` differs; on x86 the same).
  Standard T50 to T200 is equal up to T88 and parts at T89: table `MilitarySummary`, city state Kumasi, column `Danger`, 26 loaded, 25 running; in the same turn the running game has one more row in `InstantYields`, Brazil, "GP Use", Culture, 5000 (a great person used), the loaded one not; units and yields from T90.
  It does not look like 5842's tourism value [I]: no tourism or influence column is among the first. Save: `C:/c5-64bit-work/5841/d24/inputs/D10-STANDARD-x86-T50.Civ5Save`. Once more: `run_d10.py --games standard --allow-subset` as in step `d24`, then
  `python -I tools/d10/statscmp.py <out>/standard/cont-x64-of-x86-T50 <out>/standard/x64-direct --from-turn 52`. The saves the server writes at the end of a run (x64-T25, x64-T50) part at once: another state, a human player 0 (`d10-save-identity-test.md` section 2), no fault.

**D24 of the mends: passed [L: 2026-12-20 04:18-04:36 EST, `d24-report.txt`; x86 f35b3573 without LTO against x64 84815038].** Tiny and Standard, all three parts (same save written, same play, each loads the other's). The report's first line and the desk's END #52538 say FAIL and exit 1 for one reason only: the huge game was not asked for and
the option that allows it (`--allow-subset`) was missing in the step; it is there now.

**A player who is dead at the load and back two turns later (step `late`, the real functions on every living player's plots) [L: Tiny T106, Standard T206].** With the check of the turn 37 of 37 players have the same plots and vanished units as the running game, without it 0 of 37: the test fails without those lines.

**Saves both ways with the released DLL (0.1b9h1 = 0.1b9h2, pin cd49e5a20) [L: 2026-12-20 04:36-04:38 EST, step `cross`, five saves].**
- The released DLL plays the save of the mended DLL and the save of the pin alike, every statistics row, on Tiny T31, T106, Standard T56 and T206 (706 to 16,483 rows): the entry does nothing there. On Huge T357 the two saves are of games that had parted before (mend 2 at T350, above), so they cannot be equal; the released DLL plays both without an error.
- A save of the released DLL in the mended one against the pin: equal on Tiny T31, T106 and Standard T56; Standard T206 and Huge T357 differ by the workers of cause 2, as said above for old saves.

**From the mended DLL into the released one and back in one turn (step `chain`, Tiny T106, Standard T206) [L].** The save of the mends, loaded and saved by the released DLL at once, plays in the mended DLL like the save itself: every order (822 and 3,062 lines) and every statistics row (1,477 and 10,896); the last saves differ by 40 bytes of length.
One turn played in the released DLL in between: the save that came from the mends and the one that came from the pin play differently in the mended DLL within the first turn, because only the first still holds the entry; the second loads as an old save does, with cause 1. Against the released DLL's own game that ran on, the units at T108 and T208
differ in 14 and 11 rows with the entry and 15 and 14 without, so the entry brings it nearer (no clean reference: the released DLL is an older pin). The way back, the last save of the mends loaded in the released DLL and one turn played there: exit 0 both.

**A second game loaded in one process (step `again`, 5843's finding #52369; Huge T350 played one turn, then T350 loaded again) [L].** On the pin e90b3913f the second load parts from a fresh process at order 1,011 of 5,338 (workers 393504 and 393555 on roads): the builders' table of the first game was still there. With the mends it equals its own fresh load: all 5,331 orders and
moves, units, gold and cities, and the last save byte for byte. So mend 2 cures this too; its commit message says so.

**Not run:** D24 huge; a save in the middle of a human's turn, with automated workers; release-pgo, 43 civilizations, the EXE, a network pair.
**Again:** `server/evidence/5841/run_5841.sh` (steps in its head) in a desk place through `gap_5841.sh`.

## 2g. The influence trend store: wrong answers are possible, none changed a game (ticket 5843, 2026-12-20, impl-5843, account B)

**Verdict.** `CvPlayerCulture::m_influenceTrendCache` can give a wrong answer in two ways: an entry of the game before, in the first turn after a load in the same process, and an entry stored by a question of the
interface, inside one turn slice. Both were met headless [L]; in none of 33 games did the play change by it. The mend (13 lines more, 4 less, one file) is **committed for both lines, built and tested, D24 Tiny and Standard pass; not in a pin** (MC: yes, 2026-12-20).
This replaces the `[I, not seen]` about this member in section 2d. Pin x64 e90b3913f, i0 ce6d3ad3a; scripts, counts and patches in `server/evidence/5843/`.

**The store [C: the source at e90b3913f, CvCultureClasses.cpp].** One entry per owner and other player: turn slice and answer. `GetInfluenceTrend` (3897) answers from it when the entry's slice is the game's (3901) and writes it
at the end (3935), only for "rising" and "falling"; "static" returns before (3922) and leaves an old entry as it is. `Init` (915) does not empty the map, so neither a load (`CvPlayer::Read` > `reset`, CvPlayer.cpp 46713, 2129)
nor a new game does. The slice is in the save (CvGame.cpp 11039), 0 in a new game (1235), and goes up by one at the end of an unpaused `CvGame::update` (1794): a loaded game starts again at the save's slice.

**Who reads it [C: every caller].**

| Caller | Decides |
|---|---|
| `DoPublicOpinion` (5032, 5033), from `DoTurn` and at a policy or ideology choice, for human players too; `ComputeHypotheticalPublicOpinionUnhappiness` (5355, 5356) | public opinion and its unhappiness; the AI's choice of ideology |
| `CvDiplomacyAI`: `SelectBestApproachTowardsMajorCiv` (17049, 17365, 19230, 19312, 19988), `DoUpdateMajorCompetitors` (21365, 21374, 21382), open borders (32111, 32128, 32255, 32272), `DoPossibleMajorLiberation` (49906), vassals (55759, 56410) | the AI's diplomacy; the open border questions also from `CvDealAI` (2397, 2471), so from the trade screen |
| `WantsDiplomatDoingPropaganda` (5438), `BuildDiplomatCityList` (CvEspionageClasses.cpp 9483, 9484, 9553) | diplomats |
| `ScoreInternationalTR` (CvTradeClasses.cpp 6818, 6842), `GetBuildingYieldValue` (CvCityStrategyAI.cpp 4312), `GetDirectiveMusician` (CvPlayerAI.cpp 1787) | the AI's trade routes, buildings, musicians |
| `CultureOverview.lua` (CP and VP) by `GetInfluenceTrend` and `GetTurnsToInfluential` (3974) | the culture screen; every pair that has met can be asked |

Most of them look at the trend only at one influence level ("popular", or "familiar"), so a wrong trend seldom meets a reader that cares.

**1. A load in the same process.** A load from inside a running game keeps the server process and its DLL (`proxy-design.md` 24.2 B4; `minimap-server.md`, "a second load generation"). An old entry is gone when the loaded game first stores an
answer for that pair (3935), and every pair that is rising or falling is asked each turn. So it lives for the loaded game's **first turn** only (no old entry was read later in any run [L]). It is read when the game before stored it at a slice the loaded game passes
in that turn before it stores one itself: in practice **a save loaded again within about a turn after it was made**. With a human playing, slices also pass while the player thinks, so the same number must come up by chance [I].

[L, workstation, 2026-12-20 02:21-02:44 EST, VP 5.5.1 data, x64 fast DLL 70793271 (the pin with `probe_5843.py`), a scratch server c368a4fd that loads a second save in the same process.] The last save of the second game against the same save in a fresh process; Standard T200 to T215, Huge T350 to T360:

| The game before the second load | Standard: old entries read, wrong, save | Huge: old entries read, wrong, save |
|---|---|---|
| none (the save loaded twice) | 0, 0, equal | 0, 0, equal |
| 6 and 4 turns, every major given 3,000 gold | 0, 0, equal | 0, 0, equal |
| 1 turn, the same gold | 40, 0, equal | 175, 0, differs (*) |
| 1 turn, culture given by hand so that every share falls | 50, 0, equal | 121, **57**, differs (*) |
| the last one, the store emptied at the load | 0, 0, equal | 0, 0, differs (*) |

(*) **Not this store:** the three Huge saves are equal to one another, with 57 wrong trends, with none, and with the store emptied. See "The second fault" below. So 57 wrong answers changed nothing in 10 turns.

**2. Inside one slice.** The fault of 5826 and 5847 applies **in its mechanism**: a question between two Updates stores an answer with the slice of the next Update, which begins with the turn change, and the game then reads it; in a network game one
machine only has it. Every pair that had met asked before every Update, against the same game not asked:

| Game | Reads by the game | Wrong, stored by a question | Wrong without questions | Statistics and last save, asked / not asked |
|---|---|---|---|---|
| Standard, new, 0 to 200 | 5,552 | **1** (turn 83: "rising" read, "static" was right) | 0 | identical (386,888 rows), equal but for the two GUIDs |
| Standard T200 to 215 | 2,391 | 0 | 0 | identical, equal |
| Huge T350 to 360 | 2,737 | 0 | 0 | identical, equal |

- Trends turn seldom, and a turn must fall between the question and a read in the same slice: hence 1 in 10,680 reads, under far more questions than a player can ask.
- The game's own entries never went stale inside a slice (0 wrong), and emptying the store at each autosave changes nothing: no difference between the running and the loaded game comes from here.
- A wrong trend **could** change a game [C]: it goes into public opinion's unhappiness and the AI's approach. Not shown. The trend is neither in the save nor a sync variable.

**The mend [C].** x64 `a94e4e2cb` on e90b3913f, i0 `a169b1015` on ce6d3ad3a, patch id 5fa23474, `CvCultureClasses.cpp` only: `Init` empties the map; outside the game's own update (`CvGame::IsGameCoreUpdate()`, the rule of #13917 and 5847) the
store is neither read nor written. It matters most in a network game, where the interface asks on one machine only. No change of the save (D239), no `#line` number (`line_check_0986.py` OK; `linecheck55.py` is for package blocks and calls any changed
line of a fix a fault).

**The mend's result [L, workstation, 2026-12-20 04:34-05:01 EST, headless, VP 5.5.1 data; `cmp2.txt`, `d24-report.txt`].** x64 fast 04fd4bfd (0 errors, 0 unresolved, narrowing 796 sites, 0 new), i0 release without LTO 62bb1a2c, and the mend
with counters (`probemend_5843.py`) dc481085.
- **D24: PASS**, Tiny and Standard, parts 1 to 3. The mend's direct x64 plays against batch 4's kept ones: every statistics table the same, 36,853 and 386,888 rows.
- Standard, new, 0 to 200: the mend, and the mend asked before every Update (155,962 questions), both as the pin not asked: statistics identical, last save equal but for the two GUIDs. Wrong answers **0** (the pin: 1), answered from the store 2,863 of 5,552 reads, as
  on the pin without questions: the store saves the game as much work as before.
- Loaded again after one turn with the trend turned by hand: old entries read 0 and wrong 0 on Standard and Huge (the pin: 50 and 121 read, 57 wrong on Huge). Standard's save equals the fresh load's, Huge's that of the pin's second load with the store emptied:
  the second fault below is not touched by this mend.

**The second fault: the builders' table outlives a load [L, C].** (Corrected 2026-12-20 03:0x EST; first written as "another store, not traced".) Huge T350 played one turn and loaded again in the same process plays otherwise than a fresh load, from
turn 351 on, first some of Persia's workers (393539 at 90,39 for 85,40; 393619 and 393759). The store is `CvBuilderTaskingAI::m_assignedDirectives`, the table of ticket 5841: at e90b3913f neither `Uninit` nor `Read` empties it, only
`UpdateImprovementPlots` does (CvBuilderTaskingAI.cpp 1797), later in the turn than its reader `CvUnit::DoFinishBuildIfSafe` (CvUnit.cpp 25021). It is not `m_influenceTrendCache`: the same with that store emptied.
- *The state [L, the save's unit records, `units_5843.py`]:* at T350 Persia's workers 393504 (92,38), 393555 (86,36) and 393602 (92,40) are on roads given in turn 349. A fresh load has an empty table: they spend the turn on the road. After a
  first game of one turn the table holds these same tasks: they end the road at the start of the turn and are free, so the tasks are shared out otherwise among all workers.
- *The proof [L, `table_5843.py`, `table.txt`]:* the pin's second load equals a **fresh** load on 5841's mends, whose mend 2 makes the table anew from the workers' orders: every statistics table, turns 351 to 356, 68,302 rows, 0 differ (the pin's
  fresh load: 253). So the fresh load is the one that departs from the game that was saved (cause 2 of 5841), and the second load is right by accident [I: the running game of that save was not at hand].
- *Why not in the other cases [I]:* after four turns the table holds other plots, and the reader asks for the same plot and build; a save loaded twice with no turn between finds it empty; on Standard T200 no worker on a road was at its last turn.
- *The mend* is 5841's mend 2: it empties the table in `Uninit` and `Read` and makes it anew, so every load plays alike. Nothing of 5843 is needed for it.
- *The other stores a worker's choice reads that no load empties [C, e90b3913f].* In `CvBuilderTaskingAI`: the planned routes (`m_plannedRoute*`, `m_bestRouteForPlot`), `m_directives`, `m_worstCityPlotValues`, `m_futureYieldBonuses`,
  `m_extraPlotsForXAdjacentImprovements`; in `CvHomelandAI`: `m_workedPlots`, `m_aWorkerRegions`, `m_greatPeopleForImprovements`, `m_automatedTargetPlots`. Each is emptied and filled by the player's `Update`, `PlanImprovements`, `PlanWorkerDistribution` or
  `RecruitUnits` before the AI reads it in that turn. `PlanWorkerDistribution` returns before it empties the regions while the player is at war, but they are read only at peace (CvHomelandAI.cpp 3872). `m_directives` is also read by
  `CvUnit::isActionRecommended` (CvUnit.cpp 3305), interface only: until the player's next update it can mark builds of the game before.

**Not verified.** D24 Huge, a release-pgo build and the 43-civ pair (the pin batch); the EXE and a live in-game load; a network game; a game with a human player; other saves than these three.


## 2h. The unit supply: kept over a load (ticket 5867, 2026-12-20, impl-5867, account B)

**State: cause shown, mended in one commit of ours on both lines on top of 5841's, D24 (Tiny, Standard) and the saves both ways passed, not in a pin.** x64 **2bb717424** (on 5841's 835c47bd8), i0 **6ec9e8508** (on 5841's 2a1318c48), one patch id, 2f9c4714; no `#line` number moves.
Patches, probe, scripts and every comparison: `server/evidence/5867/`; bundles in `C:/c5-64bit-work/5867/bundles/`. Nothing sent upstream.

**The cause [C: lines of x64 2bb717424; L: 2026-12-20 05:37-05:41 EST, the mend's DLL with a probe and a switch that takes the mend out].** `CvPlayer::m_iNumUnitsSuppliedCached` and `m_iNumUnitsSuppliedCachedWarWeariness` hold how many units a player can support,
before and after war weariness. `GetNumUnitsSupplied` (`CvPlayer.cpp` 17292) counts it once and keeps it until `doTurn` (10163), `CalculateNetHappiness` (20901), a spent Great General (29438) or a city founded or lost (42228, 42236) empties the store. What it is made of changes in between without emptying it:
war weariness, the era of the game, and whether the player counts as a human or a computer (difficulty). The store was in no save, so a loaded game counted anew. Standard T206, player 0, 51 units:

| | stored at the stop | in T208: city 131096, the player's gold |
|---|---|---|
| the game that runs on | 52 / 49, counted while he was a human at the stop (so 2 units too many) | 114,063; 4,379.78 |
| the loaded game without the mend | nothing; counted at his next question: 54 / 51, with the computer's bonus (none too many) | 114,468; 4,397.98 |
| the loaded game with the mend | 52 / 49 from the save | 114,063; 4,379.78 |

**Which change brought it: upstream #13917, our take 5826 (`upstream-dll-takes.md` 48), and it is right [L].** Before it any question filled the store, and one of the load's own questions, asked while player 0 still counted as a human, put 52 / 49 there by chance. With #13917 switched off (`C5_5867_NOTAKE`) the loaded game has 52 / 49 at its first update
and 114,063 again. Without it the number of a loaded game hangs on who asks first, so it stays.

**Who meets it in a real game.** Two kinds:
- The difference at T208 is of the test's way of playing: the autoplay stops, player 0 is a human for a moment and then a computer again. At the stop he is the only one with another number in four of the five saves. This difference says nothing about a network game.
- Computer players hold such a number too, with no stop at all [L]: in Huge T357 the city state of player 22 (17 kept, a count gives 18); in Standard from its start to T92, looked at once a turn where a save is made, 46 of 2,195 stored numbers differ from a count, in 28 of 92 turns, 16 players at once at T61; in the T200 game 15 at once at T202.
  They are city states, held one above the count (why the count fell was not looked for).
- **No effect on play seen from this second kind [L, `cmp-era.txt`].** Saves at T61 (16 city states) and T202 (15), two turns on: the loaded game with the mend and the loaded game that counts anew give the same orders (858 and 3,006 lines), cities and statistics rows (1,221 and 7,807); at T202 both equal the running game too.
  The window is short: the number counts only from the load to the next time the store is emptied, at the latest the player's own next turn.
- A player who joins a network game loads the host's save, so from that moment the host holds his old numbers and the joiner counts anew: **possible by reading [I], the differing store seen with headless copies [L], no effect on play seen.** So no row in `mp-fault-causes.md`.

**Why not otherwise.** The running game's number is the count of an earlier moment of the turn, and that moment's state is gone at the load, so it cannot be made anew. Counting at a fixed moment in both games would change play in every game (the store is emptied and filled many times a turn, and 5826 counted 365 reads of an old number in 200 Standard turns); not needed.

**The mend [C].** Form of the save unchanged (D239): both numbers ride in the place of `CvPlayer::m_iUnitGrowthMaintenanceMod` (`CvPlayer::Serialize`, 46171), an int that is written and read but that nothing else uses: `UpdateUnitGrowthMaintenanceMod`, the only one to set it, has no caller, and `GetUnitGrowthMaintenanceMod` works its answer out.
1. **0 means "nothing stored"** and is what every older save has there: the loaded game counts as before. Each number is stored plus 1, so a real supply of 0 is not taken for it.
2. **Two numbers in one int:** bits 20-30 the supply before war weariness plus 1, bits 9-19 the one after it plus 1, bits 0-8 the turn slice; always positive. Range checked when written (0 to 2,046 each): above it 0 is written and the loaded game counts anew, as today.
3. **The network check cannot see it.** The field is a `SYNC_ARCHIVE_VAR`, but the mend never writes the member: the number goes through a local variable of `Serialize`, the member is 0 on every machine, also on one that joined by loading. Counted: 0 in all 6,079 player turns of the probe's games, 29 or fewer players each [L].
   The store itself is filled only by the game's own update (5826), so it is the same on every machine, and with the mend also on one that loads.
4. **The released DLL (0.1b9h1 = 0.1b9h2) reads a number there it does not know [L: steps `cross` and `check2`, five saves].** It plays the mend's save and the same save without the number alike, every statistics row (706, 2,264, 2,028, 16,483 and 34,666); a save of its own plays alike in the mended DLL and in 5841's (706 to 34,553 rows).
   It writes the number back as it read it. So the number counts only in the turn slice it was written in (the slice is saved with the game, `CvGame` is read before the players, and every update moves it): loaded and saved at once by the released DLL all 12 (Tiny T106) and 23 (Standard T206) players get their number back, after one turn played there none does.
   What is left: 9 bits repeat every 512 updates, so a number the released DLL has carried on can pass for fresh once in 512 saves. Then that player goes on with an old supply until something empties the store, at the latest the start of his next turn, the same on every machine that loads this save. A save written by our own DLL cannot do it: it writes the number it holds, with its own slice.
5. **If upstream begins to use the field:** a comment at the place in `Serialize` and one at the member say that the supply then needs another place; a rebuild of the patch stack (D429) meets them.

**Result [L, `cmp.txt`].** The loaded game equals the running one in all five saves, two turns: every order and move (Tiny T31 338, Tiny T106 822, Standard T56 850, Standard T206 3,062, Huge T357 5,131 lines), units, gold and cities at the top of each turn, every city's production, and the stored supply of every player at the stop.
Without the mend (the same DLL, switch `C5_5867_OFF`) Standard T206 parts as in the table: the test fails first. A game without a load is unchanged: running with and without the mend equal in all five.
In the statistics the loaded and the running game hold the same rows; those of `BuildingYields` stand in another order, and a table the running game filled before the stop is missing in the loaded one.
`BuildingInstantYields` can stand in another order too [L, 2026-12-21, impl-5710, pin 90095357a, Huge T400 save, T403: 2 of the common rows moved against the running game, none between two loaded games; C: `CvCityBuildings::Read`
rebuilds the list of a city's buildings in index order, the running game has them in the order they were built]. In the same runs a save by `--save-out` at T402, made after the autoplay had stopped, parted from the running game at T403 in units and gold (the
stop described above); a save made inside the turn loop did not, over T403 to T406. So a test that plays a save on against the running game takes its save inside the loop, before the last turn (the autoplay is already 0 when the target turn begins [C, `CvGame::doTurn`]), or is made with `--save-continuable` (the last section of this file).
**D24 with both DLLs of the mend, Tiny and Standard: PASS, parts 1 to 3** (2026-12-20 05:48-06:11 EST, 36,853 rows in part 2 of Tiny; `d24-report.txt`).

**Not run:** D24 huge; release-pgo; 43 civilizations; the EXE; a network pair; a supply above 2,046.
**Again:** `server/evidence/5867/run_5867.sh` (steps in its head) in a desk place through `gap_5867.sh`.

## 2i. A long game parts after a load: the wonder AI's flavors (ticket 5868, 2026-12-20, impl-5868, account B)

**State: cause shown, mended in one commit of ours on both lines on top of 5867's, the long game equal to T200, D24 (Tiny, Standard) and the saves both ways passed, not in a pin.** x64 **7f215d9d0**, i0 **b4f4d5ec3**, one patch id, 483ebd3f; ten lines in `CvFlavorManager.cpp`, `CvFlavorManager.h` and `CvPlayer.cpp`; no `#line` number moves.
Patches, probe, scripts, comparisons: `server/evidence/5868/`; bundles in `C:/c5-64bit-work/5867/bundles/`. Nothing sent upstream. Cause list: MP18 in `mp-fault-causes.md`.

**The question.** 2f left one: the Standard game played on from its T50 save equals the game that was never loaded up to T88 and parts at T89 (Kumasi's Danger 26 / 25; Brazil uses a great person in the running game only). 5867's unit supply does not explain it [L: with that mend the games part at the same place].

**The cause [C: lines of x64 2bb717424; L: every saved value of every player, team, the map and the game compared at 13 turns from T51 to T87].** Four classes get the AI's flavors from `CvFlavorManager`:

| Recipient | Its last flavor values (`m_piLatestFlavorValues`) in the save |
|---|---|
| techs (`CvTechClasses.cpp` 928) | yes |
| policies (`CvPolicyClasses.cpp` 4146) | yes |
| each city's strategy (`CvCityStrategyAI.cpp` 320) | yes; its building, unit, project and process AIs are no recipients: it clears and fills them, and their weights are saved |
| wonders (`CvWonderProductionAI.cpp` 66) | **no**, only the weights made from them |

Whenever an AI strategy begins or ends, `ChangeFlavors` adds the change to the last values and the wonder AI then adds **all** its values to the weight of every wonder (`AddFlavorWeights`). The weights are never cleared, only added to. After a load its values are 0, so from then on it adds the sum of the changes since the load and not the flavors.
The weights are in the save, so the difference stays for the rest of the game.

How it went in this game, the running one against the loaded one:
- T51, the first turn after the load: the wonder weights of 19 of the 25 living players differ (city states too, where nobody reads them).
- T80: Brazil (player 2) wants wonder 66 in the running game, 91 in the loaded one (`CvCitySpecializationAI::m_eNextWonderDesired`); from T85 108 against 91.
- T86 to T87: its capital, city 393220, begins building 108 there and 192 here: the first thing on the map that differs.
- T89: Brazil's Great Engineer hurries that wonder in the running game only; hence the great person, the Culture, the units and Kumasi's Danger.

**Who meets it.** Every game that is loaded, in ordinary play: each computer player's choice of wonders goes another way from the load on. Nothing of the test is needed. The single player does not see it, he has no second game to compare. A player who joins a running network game loads the host's save, so the same holds between him and the host [I: by reading; not seen in a network game].

**The mend [C].** Nothing new in the save. The techs get the same messages as the wonder AI, through the same functions and from the same place (`CvPlayer.cpp` 2141-2143 for a new player, 46585-46587 after a load), and nobody else writes either's values; so after a load the wonder AI takes over the techs' values, at the place where both are hooked up again.
- The equality, looked at in every turn [L]: 9,066 looks in 17 games (2,673 at computer players, 5,981 at city states, 390 at the barbarians, 22 at the human's place while he was one, 17 of all at dead players), with and without a load and from 0.1b9h2's own saves: the same values as the techs', the policies' and the flavor manager's active ones, 0 differ. Between two looks they had changed 808 times. A new or a revived player has no run of his own: `CvPlayer::reset` makes all three anew together (2092-2143) [C].
- In time: the weights are read before, nothing updates them at that place, and the wonder AI is first asked in the city specialization's turn (`CvCitySpecializationAI.cpp` 332) [C].
- **Older saves** get the right values at their next load as well. Weights that went astray through a load in an earlier session stay in the save as they are: they cannot be told from right ones, and are only ever added to.

**Result [L, `check.txt`].** Standard from its start against its T50 save played on, T51 to T92:

| | mend off (failing first) | with the mend |
|---|---|---|
| orders and moves | part at T89 | equal, 20,857 lines |
| units, gold, cities | part at T88 | equal, 1,026 lines |
| production of the cities | parts at T87 | equal, 1,701 lines |
| saved values of 718 objects | 510 names differ | 15: the game's id, its list of replay messages (the load writes one more), the map's id, the landmasses' continent type (the load works landmasses out anew), and in the first turn after the load 5 values of units and experience |

5841's five saves, two turns on: without the mend the wonder weights differ on all five (nothing in the orders yet), with it on none. The orders are equal to the numbers of 2h.
**The whole game [L: D24's own runs, `long.txt`]: Standard's T50 save played on to T200 equals the game that was never loaded in all 365,734 statistics rows, on x64 and on x86;** before this mend both parted at T89. Tiny T25 to T100: equal, 32,611 rows, as before. (Only the order of the rows of `BuildingYields` differs.)
A game without a load is unchanged: both direct games the same rows with and without the mend.

**Saves both ways with the released DLL (0.1b9h1 = 0.1b9h2) [L, step `cross`]:** it plays a save of this mend and one without it alike, every statistics row, on all five saves (706, 2,264, 2,028, 16,483, 34,666); its own saves load and play in the mended DLL.
**D24 with both DLLs of the mend, Tiny and Standard: PASS, parts 1 to 3** (2026-12-20 06:42-06:56 EST, part 2: 36,853 and 386,888 rows; `d24-report.txt`).

**Seen beside it, not mended:** `CvPlayer::m_iAvgUnitExp100` (saved; read by `CvTacticalAI.cpp` 8407) differs for Brazil in the first turn after the load, 3268 running and 2960 loaded, and is equal again the next turn (once more at Standard T207, player 0); no effect on play seen.
Standard T206, two turns after the load, with all mends: `CvTacticalAI::m_tacticalMap` (19 times), `CvMilitaryAI::m_exposedCities` (3 times) and `CvPlayer::m_iCachedGoldRate` (once, 2394 and 2395) are saved with other contents than in the running game; every order, city and unit is equal in these two turns. **Looked into by 5871 (section 2k, 2026-12-20): it matters, the games part at T213; mended there.**
**Not run:** D24 huge; release-pgo; 43 civilizations; the EXE; a network pair.
**Again:** `server/evidence/5868/run_5868.sh` (steps in its head) in a desk place through `gap_5868.sh`; `first_5868.py <a> <b> --count` names every saved value that differs between two games.

## 2j. A city's tourism, 64.0 before a save and 66.5 after the load: no stale value (ticket 5842, 2026-12-20, impl-5842, account B)

**Result.** The load leaves nothing stale. The two numbers of section 2d were read on two sides of one call of the headless run, and the running game makes the same step from 64.0 to 66.5 in that call. Play is equal. On Standard T206 another city does differ
when the turn's influence is counted; that is the unit supply (ticket 5867, section 2h), and 5867's mend (merged here as patches, 198c388e2; not in a DLL pin yet) cures it. No change of the DLL comes out of this ticket. Evidence: `server/evidence/5842/` (`cmp.txt`, `acceptance.txt`).

**What goes into the number [C: lines of x64 e90b3913f].** `CvCity::getBaseYieldRateTimes100` adds the parts up anew at every question; the kept sum (`m_aiStaticCityYield`) is in the save (it can lag behind the parts between two counts, in both games alike). Of the parts only the Great Works are kept elsewhere and not saved (`m_GwYieldCache`, `CvCity.h` 2261);
they are empty after a load and filled at the first question: 44.00 in both games. Not in the save either: whether the city connections wait to be counted (`CvCityConnections::m_bDirty`, true after a load) and the unit supply (`CvPlayer::m_iNumUnitsSuppliedCached`).

**Huge T357, city 131088 of player 0 [L: the pin with 5841's mends and a probe, headless, VP 5.5.1 data, 2026-12-20 05:37-06:05 EST].**

| moment | running game | saved and loaded |
|---|---|---|
| the stop / end of the load | 64.00 | 64.00 (all 120 cities equal) |
| the autoplay is switched on again | 64.00 > 65.25 > 66.50 | 64.00 > 65.25 > 66.50 |
| the turn's influence is counted | 66.75 | 66.75 |

- *The call [C, L by the stack]:* `CvGame::setAIAutoPlay` makes player 0 a computer player and has each of his cities without a production, or with a process, choose one (`CvGame.cpp` 5664). The new order (`CvCity::pushOrder`, `startHeadOrder`, `CvCity.cpp` 29824) calls `OptimizeWorkedPlots`:
  tiles 7257 and 7771 are left, 7001 and 7129 worked. So Terrain 2.00 > 4.00 and "25 % of the culture from wonders and improvements" 5.25 > 5.75. Nothing else in the tool tip changes.
- 5828's probe read the running game before that call and the loaded one after it. **Compare a running and a loaded game at the end of the load, or at the next count, not at the first update.** A player's game has no such call between saving and loading.
- *Play [L]:* Huge T357, Standard T56, Tiny T106 and T31, two turns on: tourism and connections of every city at each player's turn and at each count, units, gold, production and all orders are equal, the statistics too (only the order of the rows of `BuildingYields` differs).
- *Switches in the running game [L]:* connections counted anew, Great Works emptied, lists of worked tiles rebuilt, all tiles' yields anew: no city's tourism moves, and the statistics stay the same.

**Standard T206: a real difference, the unit supply [L].** City 131076 of player 0: 62.50 in both at the stop and the end of the load, but **62.50 running and 62.00 loaded when the influence of T206 is counted**; at the count of T207 62.00 and 62.50.

- The running game keeps the supply it counted at the stop, 49 for 51 units: 2 too many, so less food and production. The loaded game has no number; the end of its load would give 49 as well, but the first question that keeps it comes after player 0 has become a computer player,
  who is granted more (`CvPlayer::GetUnitSupplyBreakdown`, `CvPlayer.cpp` 17400-17406): 51, none too many. With other food and production the same call picks other tiles (the fourth part of 2 culture gone: 0.50).
- **With 5867's mend (x64 2bb7174, merged with 198c388e2; the save made by the mended DLL): supply 49 and tourism 62.50 in both, and production, gold, yields, all 3,062 orders and all 7,996 statistics rows are equal** (`BuildingYields` in another order). Without it city 131096's production and the player's gold part at T208, as 5841 saw (section 2f).
- So here too the number 49 / 51 comes from the headless run's change from human to computer player. The kept supply also ages without that: Huge T357, city state 22, 17 kept and 18 counted anew at the load. That is 5867's case; what it means for play is written in section 2h.

**Left, small [L].** After a load the connections are counted at the first question in the middle of the turn (`GetPlotsToConnect`, asked by `CvBuilderTaskingAI::UpdateRoutePlots` 1625), in the running game at the start of the player's turn. On Standard T206 player 0's list of plots for roads then has 65 entries for 64
in that one turn; with the mark "waiting" taken away after the load 64. No order differed, at T207 the lists are equal. Ticket 5848 (upstream #13918) changes the same function. (Corrected 2026-12-21, ticket 5917; was: "Not mended, no ticket filed.") **Read and mended by ticket 5917; the loaded game now has the running game's 64, D24 tiny and standard pass; not in a pin [L, 2026-12-22]:**
- *The reading [C: lines of x64 90095357a; i0 09b8bcc35 has the same two files byte for byte, its line numbers in brackets].* The running game counts in `CvPlayer::setTurnActive` (`CvPlayer.cpp` 34547 [34534]): `GetCityConnections()->Update()` at the start of each player's turn ("we cannot rely on a lazy update"), then the connection gold and the land connection yields.
  Between two turn starts the lists are counted again only after `SetDirty` (a city founded, `CvCity::init` `CvCity.cpp` 809, every team member; a city lost, `CvCity::kill` 2254), at the next of the three questions `GetPlotsToConnect` (`CvCityConnections.cpp` 695-701), `AreCitiesDirectlyConnected` (269) and `GetDirectConnectionsFromCity` (277). `Update` clears the mark first (129); its only other caller is `CvWorldBuilderMapLoader.cpp` 575.
  All four lists are in the save (`Serialize` 78-84: plots on a connection to the capital, the same for industrial ones, the map of which cities are connected, the plots to connect), the mark `m_bDirty` is not: `CvPlayer::Read` (46742) calls `reset`, whose `uninit` (1127) and `Init` (2106) both call `CvCityConnections::Reset`, which sets the mark (74); then the lists are read (46536 > `Read` 87) and nothing clears it.
  So the loaded game counts at its first question. In 5842's case that is `UpdateRoutePlots` (`CvBuilderTaskingAI.cpp` 1674 [1669]; 1625 at e90b3913f and at 0.1b9h2's cd49e5a20) from `CvBuilderTaskingAI::Update` (183) from `CvHomelandAI.cpp` 1231; it can also be a route search (`CvAStar.cpp` 3285), `CvBuilderTaskingAI.cpp` 778, `CvPlayer.cpp` 23409 or `CvUnit.cpp` 8868.
  The count reads the map of that moment (`UpdatePlotsToConnect` 141-231: own and team cities, border plots, forts and citadels, route quests of city states, which for a human counts every active quest), and `UpdateRouteInfo` sets the cities' connection flags and the yields of plots that changed (`CheckPlotRouteStateChanges`) at that moment instead of at the next turn start. Which of these made the 65th entry is not yet read from a run [I: the probe below names it by its hash].
- *The mend [C] (x64 `6842093ba` on 90095357a, i0 `b7be95901` on 09b8bcc35, branches `fix-5917-connections-x64` / `-i0` in the local clone `C:/c5-64bit-work/5917/fork`, nothing pushed; patch id 4acb76ee; `CvCityConnections.cpp/.h`, 22 lines more, 1 less; layer: fixes).* The mark is kept over a save. Form of the save unchanged (D239): when the lists are counted, the plots to connect are written with one more entry, -1, which no plot index can be; `Read` takes it off and clears the mark. No entry (an older save, a barbarian, or lists that wait for a count at the save) loads as before.
  The plots to connect leave the shared `Serialize` and are read and written beside it, as 5841's mend 1 does with its list (section 2f).
  *Older DLLs [C: 0.1b9h2's source, cd49e5a20]:* they read that list only in `GetPlotsToConnect` after `Update` (their mark is always set after a load) and in `UpdateRouteInfo`, whose only caller `Update` refills the list first; a barbarian's `Update` returns before the refill (133), so nothing is written for barbarians. A released DLL that loads such a save and saves again before its first question writes the entry back; the mended DLL then takes the saved lists as counted, which they are (no count was made in between); a city founded or lost in between would be missed until the next turn start [C, not seen].
  *The network check:* it compares only `SYNC_ARCHIVE_VAR` members (`CvSerialize.h` 331-450), not this object, so the entry cannot raise a sync error. A joiner or a forced resync gets the host's mark with its save.
- *How it is checked (`server/evidence/5917/`):* `probe_5917.py` logs every answer of `GetPlotsToConnect` (turn, player, whether it counted, length, hash), the mark written at the save and read at the load, and `C5_5917_OFF=1` makes the load behave as the pin (failing first in the same build); `run_5917.sh` steps `bp look cmp` (five saves: the running game with 5841's split, the save at the split, loaded with and without the read), then `b64 b32 cross d24`; `cmp_5917.py` passes only when the loaded game's answers equal the running game's.
- *Result [L: headless, workstation, 2026-12-22 05:18-05:23 EST, VP 5.5.1 data, x64 fast build of the mend with the three probes, DLL 1fa3cb27, the pin layout's server 818bca6b; `cmp.txt`].* Every answer of `GetPlotsToConnect` from the split on, two turns, loaded against running:

  | Save, split | answers | with the mend | the pin's load (`C5_5917_OFF`) | player 0 in the split turn, running / mend / pin's load | orders and moves |
  |---|---|---|---|---|---|
  | **Standard T206** | 47 | equal | 1 differs | **64 / 64 / 65** (counted at the question, another plot set) | 3,062 equal in all three |
  | Standard T56 | 49 | equal | 1 differs | 31 / 31 / 31, counted at the question | 850 equal |
  | Tiny T106 | 25 | equal | 1 differs | 37 / 37 / 37, counted at the question | 822 equal |
  | Tiny T31 | 25 | equal | 1 differs | 16 / 16 / 16, counted at the question | 338 equal |
  | Huge T357 | 56 | equal | 1 differs | 75 / 75 / 75, counted at the question | 5,131 equal |

  In each case the one answer that differs on the pin is player 0's first question after the load; only on Standard T206 does the count also give another list. At the save 24, 25, 13, 13 and 29 of 64 slots had counted lists, and each load read the entry for one fewer: the barbarian (slot 63: `W 206 63 0 0` at the save, `L 63 0 1 0` at the load), whose `Update` clears the mark without counting and who gets no entry by design [L, C]. Which plot is the 65th was not looked at (the probe logs a hash, not the plots). As in 5842 (section 2j), no order or move differed even on the pin's load.
- *D24 and saves both ways [L, 2026-12-22 05:38-05:55 EST, `d24-report.txt`, `run.txt`].* D24 tiny and standard **PASS**, parts 1 to 3, with the mend's x86 release build without LTO (84779786, "b7be959 Clean") and x64 fast build (2bb4bd5e, "6842093ba Clean"); huge not run. The released DLL 0.1b9h2 plays the mend's five saves three turns on and the mend plays 0.1b9h2's five saves three turns on, 20 of 20 games exit 0 (played to the end only, no statistics compared).
- *Not run:* D24 huge; release-pgo; 43 civilizations; the EXE; a network pair; a save made while a player's lists wait for a count (it loads as before, by the code).
- *Again:* `server/evidence/5917/gap_5917.sh` with `OVERRIDE=<the MC's id>`, steps `bp look` then `b64 b32 cross d24` (README there; about 5 and 25 minutes on 2026-12-22).

**Not verified.** The EXE; a network game; a save by hand in the middle of a human's turn; the i0 DLL in a run (the code named is the same there, `CvGame.cpp` 5658, `CvCity.cpp` 29790). The probe's switch for the supply (64) showed nothing, because its own next questions filled the supply again; the proof for Standard is the mend.

## 2k. The closest city of a plot, the tactical map and three more saved values after a load (ticket 5871, 2026-12-20, impl-5871, account B)

**State: cause shown, mended in two commits of ours on both lines on top of 5868's; D24 and the saves both ways passed; not in a pin. It changes play without a load too (below), so it goes with pin batch 6 (MC-B).** x64 **5992930d6** and **86b8390f8** on 7f215d9d0, i0 **6c29a4af6** and **5a08a5d29** on b4f4d5ec3.
The form of the save is unchanged. Evidence, patches, probe, scripts: `server/evidence/5871/`. Nothing pushed to the fork, nothing sent upstream.

**The question.** 5868 saw values saved with other contents after a load of Standard T206 (end of 2i). Can a loaded game play differently because of them?

| Value | Answer |
|---|---|
| `CvTacticalAI::m_tacticalMap`, `CvMilitaryAI::m_exposedCities` | **yes**: one cause, the map of the closest city by plots. Standard T206 parts from its loaded game at T213 [L]. Mend 1 |
| `CvPlayer::m_iAvgUnitExp100` | no [C]; but its neighbour in the same function, `m_iFractionOriginalCapitalsUnderControl`, can [C, not seen]. Mend 2, for both |
| `CvPlayer::m_iCachedGoldRate` | by code yes, by at most the lag of a city's kept gold sum (here 0.14 to 0.50 gold, the rate 1 higher or the same); seen three times, play equal. The loaded number is the right one. Not mended, proposed as a ticket |

**Cause 1 [C: lines of x64 e90b3913f; L].** `CvGame::m_cityDistancePlots` (`CvDistanceMapByPlots`) holds for each plot the closest city in plots. It is made anew at the next question after `SetClosestCityMapDirty`, called only when a city is founded or lost. It is in no save, so a load makes a new one.
Between cities at the same distance `SCityTiebreak` (`CvDistanceMap.cpp` 14-46) decides **first by the plot's present owner**, then by the founding turn. So the map depends on who owns the plots, not on the cities only. After a border that grows, a tile that is bought or a citadel the running game keeps the old answer, the loaded game has the new one.
- *Made from it:* the tactical zones (`CvTacticalAnalysisMap.cpp` 734-735, P4's copy `VP64SpeedP4.h` 454, 462), anew each turn of a player; the exposed cities and attack targets (`CvMilitaryAI::ArmyPathIsGood` 682, 689, P7's copy 777, 784), anew each turn in `UpdateAttackTargets` (960). Both are saved, so the load itself brings the same values; the first rebuild after it parts them. That they are rebuilt before they are read does not help: the rebuild is what differs.
- *Read by:* the tactical AI's zones, postures and targets, the homeland AI, diplomacy, operations, trade and production; the exposed cities by `CvDiplomacyAI.cpp` 12243 and five more places, `CvCity.cpp` 16442, `CvHomelandAI.cpp` 7761, `CvMilitaryAI.cpp` 2106-2115. Direct readers of the map beside them: the cost of army steps near enemy cities (`CvAStar.cpp` 5425, 5879), settling (`CvSiteEvaluationClasses.cpp` 212, 427, 888), city states, barbarians.
- *Live:* forgetting only this map at T206 in the running game (switch 2048) gives the loaded game's tactical maps and exposed cities byte for byte (player 1: 32,692 bytes; player 7: 729 for 754 bytes, one exposed city less). Forgetting the map by path length, the Great Works, the yields or `CvPlayerManager::Refresh` does not.
- *How often [L]:* in the Standard game from its start 74 of 150 turns begin with stale plots, at most 10 at once; Tiny 63 turns, at most 4; Huge T351-T369 11 of 19 turns, at most 5; the most seen is 19 (Standard, T50 save played to T215).

**Mend 1.** When a plot changes hands (`CvPlot::setOwner`, beside `m_eOwner = eNewValue`) the closest city of **that plot** is worked out again (`CvDistanceMapByPlots::UpdatePlot`, the same loop as the full update); nothing if the map waits for a full update anyway. So the kept map always equals a new one: no stale plot at any look, with the mend, in all games of the table and the two without a load [L].

*Which owner's answer, and why.* The present one's. A load cannot know the old owner without a change of the save, the tiebreak is written for the present owner, and every new map answers so already. The other ways, as switches in a probe: two games **without a load** from their start to T150 against the same game without the mend [L]:

| Way | Standard parts at | Tiny parts at | Plots answered otherwise | Stale plots left | Full maps in Standard, time |
|---|---|---|---|---|---|
| no mend | - | - | - | up to 10 | 116, 232 ms |
| **the one plot, at once (taken)** | **T120** | **T99** | only the stale ones | **0** | 120, 236 ms, and 936 plots, **2.5 ms** |
| the owner has no say, the founding turn decides | T53 | T59 | up to 56 (Standard T206: 125, Huge: 316) | 0 | 116, 227 ms |
| a new map at the top of each turn | T120 | T99 | only the stale ones | up to 3 within a turn: a save by hand in the turn would still differ | 267, 602 ms |
| a new map after each change of an owner | T93 | T94 | only the stale ones; readers in the middle of a city's founding see the new city earlier [I] | 0 | 486, 1,219 ms |

*Price:* 3 to 7 microseconds for a plot, 6 to 9 plots in a turn of Standard; Huge 18 plots, about 0.1 ms a turn (one full map there takes 13 to 17 ms).
*It changes play without a load too*, from the first decision that used to be taken with a stale plot (T120, T99); from then on it is another game, as after any changed decision, and the statistics differ in every table (174,125 rows Standard, 85,644 Tiny). D24's own two games without a load part later: Standard (to T200) at T137, Tiny (to T100) at T96, there with 5 of 36,853 rows only. The game without a load now decides as a loaded one always did.

**Cause 2 [C].** `CvPlayer::UpdateMilitaryStats` (`CvPlayer.cpp` 47872-47907) works out `m_iAvgUnitExp100` and `m_iFractionOriginalCapitalsUnderControl`. Both are in the save. It runs in the player's own turn (`doTurnPostDiplomacy`, after 10403), for all when a war begins or ends (`CvTeam.cpp` 1239, 2187), **and for all after a load** (`CvGame.cpp` 1144 > `CvPlayerManager::Refresh`).
- The experience has one reader, the danger weight in the tactical search (`CvTacticalAI.cpp` 8407), for the player whose turn it is, after his own count. A human's units do not get there (`CvHomelandAI.cpp` 2430 leaves them out). So the difference ends before anybody reads it: no other play.
- The share of the original capitals is read by the diplomacy AI of **every** player (`CvDiplomacyAI.cpp` 21186, 43432, 43587, 45299, 45375: from 33 % on a rival for victory, fewer promises). A player who takes a capital after his own count, saves by hand and loads is judged by the new share in this turn, without the load by the old one [C; not seen in a game].
**Mend 2:** a load keeps the saved values; a war change counts as before. With it the experience agrees in every window of the table [L].

**The gold rate.** `CvPlayer::cacheAvgGoldRate` (17798, in `doTurn` 10234) keeps net gold and average income once per turn of the player. The net gold reads each city's **kept** sum (`m_aiStaticCityYield`, saved; `getYieldRateTimes100` with its default `bUseCachedValue`), which is counted anew when one of its parts reports a change. Two of the three cases, the same city (262157 of player 1; the third is Standard T180) [L, `gold.txt`]:

| Turn | Kept sum, running | Its parts at that moment, both games | Kept sum, loaded | Rate running / loaded |
|---|---|---|---|---|
| T206 | 296.10 | 296.54 | 296.54 | 2394 / 2395 |
| T150 | 62.18 | 62.32 | 62.32 | 361 / 362 |

- *Who counts anew after a load [L by the stack]:* the load works the landmasses out again (`CvDllMap.cpp` 185 > `CvMap::recalculateLandmasses`, 3022); while the tiles are added one by one a lake is for a moment another size, `CvLandmass::changeNumTiles` (463) has the yields of the whole map updated, and a city that works such a tile counts its sum, twice, the second time with the right tiles. Cities without such a tile keep the old sum. So a load cures the lag in some cities only.
- *Which side is right:* the loaded one. The running game's sum lags behind its parts from the last change of the turn before until the city's own turn, later in the same `doTurn`. Which part: the trade routes, see "The part that does not report" below (ticket 5875, 2026-12-23; was: "not looked into").
- *Who reads the rate:* diplomacy (`CvDiplomacyAI.cpp` 13581, 18414, 26889, 26934, 36059, 47445, 57013), `getTurnsToBankruptcy` (`CvPlayer.cpp` 17810) and 21184, nearly all against 0 or a round limit. A difference of 1 can tip one of them [C]; with the mends in, both games stayed equal in every order for 30 turns [L]. The same holds for a city's other kept yields.
- *Proposal, not made:* count the kept sums of a player's cities anew at the top of his turn, before the rate (then running and loaded agree), or find the part that does not report. Both change play without a load and cost turn time, so it is a ticket of its own.
- **The part that does not report (ticket 5875, 2026-12-23, impl-5875, by reading, then played).** [C: lines of x64 90095357a] `CvPlayerTrade::DoTurn` (`CvTradeClasses.cpp` 2630) calls `UpdateTradeConnectionValues` (4339), which works out the yields of all the player's routes anew
  and has no city's sum counted. The gold of a route holds a share of both end cities' present gold (`GetTradeConnectionGPTValueTimes100`, 2985), so it moves nearly every turn. In `CvPlayer::doTurnPostDiplomacy` the cities take their turn first (each ends with `UpdateCityYields`, `CvCity.cpp` 2716), the trade routes later (`CvPlayer.cpp` 10584).
  So the sum of a city with a route is behind from there until something else has the city counted, at the latest its own next turn. At T206 the 0.44 is the trade routes' [L, below].
  - *Also without a report [C]:* `CvPlayer::UpdateReligion` (10902) sets the special religion yields only; `CvCity::UpdateAllNonPlotYields` (2757) counts the sum before the religion yields it needs; a new building is in the number of buildings only after `processBuilding` has counted.
  - *Who reads the lagging sum [C]:* everybody who asks for a city's yield without `bUseCachedValue = false`: the gold in the top panel (`CalculateGoldRateTimes100`), a city's yields and poverty (`CvCity.cpp` 21273), deals and diplomacy (`calculateGoldRate`), the gold rate. A yield's tool tip counts anew (`CvLuaCity.cpp` 2345), so it can show up to about half a gold more or less than the number beside it.
    The gold paid is right: `DoGold` runs after all cities have counted.
  - *Stock does the same [C]:* these functions are the same text in Release-5.5.1 (`UpdateTradeConnectionValues`, `CvPlayerTrade::DoTurn`, `cacheAvgGoldRate`, `UpdateReligion`, `UpdateCityYields`, `doTurnPostDiplomacy`; `recalculateLandmasses` differs by one line for the kept danger tiles only).
  - *A network game [C for the parts, not seen]:* `m_aiStaticCityYield` is a `SYNC_ARCHIVE_VAR` (`CvCity.h` 2470), which the network check compares. A player who joins or takes a forced resync loads the host's save, so his cities with a lake tile hold other sums than everybody else's.
  - *Ways, for MC-B to choose:* (a) count the cities with a route after `UpdateTradeConnectionValues`: play leaves stock's in every game with trade routes, and the other unreported parts stay; (b) a load keeps the saved sums: `CvDllMap::RecalculateLandmasses` (183) puts every city's sums back after the landmasses are worked out,
    as 5867 and 5871's mend 2 keep saved values: play without a load is untouched, no turn time, the form of the save unchanged; (c) leave it. Recommended: (b).
  - **Chosen by MC-B (2026-12-23): (b).** Local commits x64 `96d753513` (on 90095357a) and i0 `90184aa2f` (on 09b8bcc35), layer fixes, for a batch after 5998's; patches in `server/evidence/5875/`. `CvMap::Read` marks the map as fresh from a save (not saved);
    the first `CvDllMap::RecalculateLandmasses` after it takes the mark and puts all cities' yield sums back. Map generation and the scenario loader (`CvWorldBuilderMapLoader.cpp` 1146) call `CvMap::recalculateAreas` and do not come through here. [C] Syntax of the changed files clean with both lines' flags.
  - **Played [L, 2026-12-23 07:27-07:34 EST, fast x64 build of the mend with the probe, DLL 46cfdc25, server 818bca6b, headless; `server/evidence/5875/check-gap1.txt`].** Rate of player 1 in the running game / after the pin's load / after the mended load: Standard T150 357 / 358 / 357, T180 1627 / 1628 / 1627, T206 2394 / 2395 / 2394.
    With the mend every rate, net gold and kept sum of two turns and all orders and moves equal the running game's, also at Tiny T31, T106 and Huge T357, where the load changes no sum. **Only the three Standard cases show the mend at work;** the other three show that it does no harm. The same arm twice (Standard T206, Tiny T31) is equal in every compared line.
    One line of the judge was corrected after the run and the judge run again offline: "cities new to their owner" had counted the human player's cities, who has no line in the load's own turn (2 to 12; right: 0, and 1 at Huge T357). No verdict changed. The cause is confirmed: the trade gold of city 262157 is 134.23 when it counts and 134.67 at the rate, all of the 0.44;
    the same at T150 (0.04) and T180 (0.60). Of 53 city turns that lag, the trade routes are the whole lag in 44; the rest are other parts, up to 16.75 gold, not looked into.
    The mend itself [L, 07:38-07:58 EST]: x64 fast DLL 23099d43 (narrowing 0 new), i0 DLL e9dd9a06 (no LTO); **D24 tiny and standard PASS**, with the row counts of 5917's and 5871's reports; saves both ways with 0.1b9h2 (Standard T206, Tiny T31), 8 of 8 runs to their end. Turn time not measured: nothing of it runs in a turn [C]. Not tested: a scenario map with cities, a network pair, 43 civilizations, release-pgo, the EXE itself, D24 huge.

**Result [L, `check.txt`].** The game that runs on against the same game saved and loaded, each with both mends off and on; rows = orders, units, gold and production:

| Game, saved at | played to | rows | without the mends | with them |
|---|---|---|---|---|
| **Standard T206** | T236 | 52,008 | **parts at T213** (a squad unit of player 7); 29 tactical maps, 4 exposed cities, the experience of player 0 differ before that | equal; of the watched values only the gold rate |
| Standard T180 | T215 | 55,952 | equal; 24 tactical maps, 2 exposed cities differ | equal, all agree but the gold rate's net gold |
| Standard T150 | T180 | 37,600 | equal; 12 tactical maps, 1 exposed city | equal; only the gold rate |
| Standard T215, T100, T56 | T245, T130, T86 | 51,737, 29,367, 16,460 | equal (T100: the experience of player 0 once) | equal, all agree |
| Tiny T106, T31 | T146, T71 | 21,596, 9,641 | equal | equal, all agree |
| Huge T357 | T369 | 28,666 | equal | equal, all agree |

So a tactical map that differs seldom reaches an order: one window of nine in 12 to 40 turns. "Standard T50 to T200 equal in 365,734 rows" (2i) does not speak against it: there the maps agree at T50, and both games then keep the same stale one.

**What stays different after a load.** The map by **path length** (`m_cityDistancePathLength`) also goes stale, by roads and by owners: 53 plots at Standard T206, hundreds in the maps of single players. That is upstream's #13871, weighed and left out for its price (5583, 5594; `upstream-dll-takes.md` 30 and 37). Seen here: `CvMilitaryAI::m_iBarbarianCampCount` of player 7, 4 and 3 at Standard T151; no order differed.

**D24 and the saves both ways [L].** With both DLLs of the mends, Tiny and Standard: PASS, parts 1 to 3 (2026-12-20 09:41-09:56 EST; x64 DLL 85393eaf, i0 d705692b; `d24-report.txt`). Its own games as the long test: **Standard's T50 save played on to T200 equals the game that was never loaded in all 363,315 statistics rows, on x64 and on x86**, Tiny T25 to T100 in all 32,813 (only the order of the rows of `BuildingYields` differs), as before the mends.
The released DLL (0.1b9h2) loads saves of the mended one and the mended one loads its saves, five saves each way, three turns on, every run to its end.

**A network game.** A player who joins, or takes a forced resync, loads the host's save, so he makes the map anew as every load does while the others keep theirs: without the mend the machines hold different closest cities from then on [C for the load; I for what follows]. **Not run with a network pair;** the loaded game of the table stands for him.
**Also not run:** the EXE; 43 civilizations; release-pgo; D24 huge; a save by hand in the middle of a turn.
**Seen, not mended [C]:** the tiebreak works the other way round than one expects: at the same distance the plot owner's **own** city loses against another player's (`CvDistanceMap.cpp` 22-26: "B wins" is returned when A owns the plot). Stock Vox Populi; every map answers so.
**Again:** `server/evidence/5871/run_5871.sh` (steps in its head) in a desk place through `gap_5871.sh`; the switches `C5_5871_OFF`, `C5_5871_RULE`, `C5_5871_STALE` and `C5_5871_TIP` are described in `probe_5871.py`.

## 3. The 43 A/A difference runs of 1301 (`1301-aa-std200` A1 vs A2, final saves, turn 200)

**Method.** `attribute_runs.py translate` (output `<pins_dir>\evidence\1308\attr-1301-aa-43runs.txt`):

- Offsets are into the inflated body: preDB offsets are body offsets; postDB offsets start after the embedded
  database, and postDB @0 = body 101,300.
- Lengths are A1 / A2.
- "Writer" is the M1 statement at the run's start; for equal-length runs, the writers of every differing byte are
  listed.
- [L] for the mapping, [C] for the cause.

| runs | where (offset, length A1/A2) | writer and object | cause (section 2) |
|---|---|---|---|
| 1 | preDB 5481, 1/1 | CvGame.cpp:10950: the count of `m_aszGreatPeopleBorn` (0x95 = 149 vs 0x96 = 150) | N3 |
| 2 | preDB 5589, 492/496 | CvGame.cpp:10950: the hash entries | N3 |
| 3 | preDB 70942, 8192/6844 | starts at CvReligionClasses.cpp:208 (pantheon holy city); the aligner span runs on into the great works | U3/U4 + N4/N5 |
| 4-9 | preDB 79173-79695, lengths 0/1304, 50/0, 0/55, 92/88, 33/33, 36/33 | CvCultureClasses.cpp:53-57, `CvGreatWork` names, types, turn and era fields shifted by the different name lengths | N4/N5 |
| 10 | preDB 98188, 36/36 | CvGame.cpp:10975 `m_strGameId` | G1 |
| 11 | postDB 30, 16/16 | CvMap.cpp:1789 `m_guid` | G2 |
| 12 | postDB 5179013, 1595/1595 (12 bytes) | CvTeam.cpp:9239 team 1, elements 64-79 | U5 |
| 13 | postDB 5197600, 16/16 (12 bytes) | CvTeam.cpp:9306 team 1, elements 64-79 | U5 |
| 14, 17, 26, 32, 35, 39, 40, 41 | postDB 6622421 (P0, 1,090 bytes), 7140698 (P1), 9072156 (P4), 9832060 (P5), 10689691 (P6), 11754891 (P7), 12778364 (P11), 13051934 (P13) | CvNotifications.cpp:36/40, notification slots of players 0, 1, 4, 5, 6, 7, 11, 13 | U1/U2 |
| 15, 16, 18-23, 28-31, 33, 34, 36-38 | postDB units of players 0-6, 1-4 bytes each | CvUnit.cpp:29001/29002, named units (IDs 6688, 6836, 4390, 5904, 5912, 3099, 6477, 3355, 6869, 3058, 5599, 5104, 6678, 5879, 6279, 6966) | N1/N2 |
| 24, 25, 27 | postDB 8829881 (0/8376), 8829964 (20480/12104), 9395716 (35/95) | CvUnit.cpp:29001 (unit 4713, P3; unit 6624, P4): a name length change, then an aligner span over the following units | N1/N2 |
| 42 | postDB 13318873, 602112/59996 | starts at CvNotifications.cpp:36 of player 15; the aligner loses sync and the run covers the rest of players 15-16 | U1/U2 [I for the bytes inside the span] |
| 43 | postDB 13921567, 319488/861604 | starts at CvDiplomacyAI.cpp:414 of player 16 (where the resync failed), then the tail of the body | U1/U2 [I] |

[I] for runs 42 and 43, the bytes inside the tail spans: the exact M1/M2 comparison of the same game and turn finds
no differing writer beyond the 13 above, DiplomacyAI included.

## 4. Great-person names

[L] Trace build (throwaway `i0-gpname-1308`, `evidence\1308\gpname_patch.py`, runs `1308-gptrace-std100` G1/G2):

- **What matches.** Unit IDs, owners, positions, cities and turn order are identical between the runs (units dump at
  turn 200 of `1308-aa-std200-saves`: 505 units, 62 cities; only 11 unit names differ).
- **Where it diverges.** The first divergence is at turn 62, `CvUnit::initWithNameOffset`, for great scientist unit
  1493 of player 1:
  - same era (1) and the same born list (3 entries);
  - `vfPossibleUnits` has 7 entries in one run and 6 in the other, so the roll `urandLimitExclusive(size,
    CvSeeder(iID))` (CvUnit.cpp:634) picks a different name;
  - every later great person of the same class then sees a different born list.
- **What the database says.** It has 1 ancient and 6 classical scientist names, and S__010 is already born, so 6 is
  the expected count.

### What the two traced runs show

- **[L] Loading is identical.** Trace with `NAMESLOAD` (commit 5368261bb, runs `1308-gptrace3-std2`): in both processes
  all 14 unit types with unique names load complete. The row count equals `count(*)` and no name is empty; for
  example UNIT_SCIENTIST has 136 of 136. All are loaded on the same thread. The database copies are byte-identical.
- **[L] The candidate lists differ later.** Trace with `CAND` lines (commit 9c73edd36, runs `1308-gptrace2-std63`):
  - At turn 52, engineer unit 1345 of player 1, one process had 4 candidates and the other had 5.
  - The extra candidate, index 38, is `TXT_KEY_GREAT_PERSON_E__020`. In the first process the debug copy of it
    (`CvString strDbg = GetUnitNames(38)`) printed as an empty string and was counted as born. In the second it
    printed the name and was not born.
  - Index 54, `S__010`, read empty in one process and intact in the other at turns 53 and 62.
- **[L] The first divergence turn varies.** In trace 1 it was turn 62; in trace 2 it was turn 52.
- [C] The DLL has no threads of its own: no `_beginthread`, `CreateThread`, `std::thread` or `concurrency::` in
  CvGameCoreDLL_Expansion2.
- [C] `CvUnit::setName` passes a copy to `gDLL->stripSpecialCharacters`, which is a no-op stub in the host
  (`HHStubs.gen.h:134`).

### Root cause

**Not found** (budget). [I] Some unit-info unique-name strings (`CvUnitEntry::m_paszUnitNames`, `FNEW(CvString[n])`
at CvUnitClasses.cpp:507), or the born check that reads them, change after load in a process-dependent way. That
points to memory corruption or a host-side race, not to game logic. The traces support only "reads empty and counts
as born"; they do not show how.

### Next step and cheapest fix

- **Next step:** a throwaway build that checksums every `m_paszUnitNames` array and `m_aszGreatPeopleBorn` at each turn
  start and at each great-person `INIT`, to find the first turn and event at which a name changes. Then a hardware
  data breakpoint on that string under a debugger.
- **Cheapest determinism fix:** none can be named until that is known. A workaround (hash the name index instead of
  the string) would hide the symptom, not the cause.
- **Varies:** process to process [L]. Within one process [I].
- **Impact:**
  - the great-work type follows the name (N5), so this is game content;
  - it reached no `stats.db` table in any pair here;
  - it does not change unit IDs, positions or cities, checked with the units dump.

## 5. Epic 1000's "byte-identical" saves (issue 1008)

Read-only from `main:tools/x64-dll/evidence/2026-11-10-save-sorted-1008/`.

**How they were made** (`loadsave.sh`, `save-now.lua`, `report.sh`, `headless-check-1008.txt`):

- A save was loaded in the headless host and saved again at once, before any turn was played (`--lua-probe
  save-now.lua`, which calls `UI.SaveGame("AfterLoad")`, with `--turns <save turn + 1> --no-save-final`). One
  process per DLL. The saves were Continental Drift, Small, Quick, seeds 1008/1808 (`cdrift-small-fixed.json`),
  turns 60 and 150.
- `savediff.py` compares the uncompressed prefix and the whole inflated body byte for byte. Its pairs:
  - **the same save and the same official DLL in two processes:** body equal;
  - **DLL builds from different source** (stock, pins): body equal at turns 60 and 150;
  - **the official DLL against a source build** (`verdiff.py`): equal after skipping the DLL version string at
    body offset 0x14. All source builds used one fixed version string, `w1004-saveident`
    (`update_commit_id.bat`).
- `attribute.py` explains the sorted-write builds' differences: every differing byte lies in a re-ordered
  `[count][records]` container with 8- or 16-byte records. That is hash-order container output, not noise.

**Reconciling the two results.** Both results hold; they test different things.

- 1008 compared **load-then-save outputs of one input save**. Every difference cause in section 2 is state the
  save restores:
  - the GUIDs are read back;
  - the garbage notification, team and religion bytes are read back verbatim;
  - the names are read back.

  So two processes that load the same save write the same body [L for 1008's pairs; C for the causes above].
- This task compared **two games played from turn 0** in two processes. These differ in the GUIDs, in uninitialised
  memory and in great-person names.
- [L] Load-then-save is not a fixed point of a played save. 1301's A1 loaded and saved at once
  (`<pins_dir>\runs\1308-resave\A1-map`) differs from A1 itself in 219 aligned runs, prefix (pregame)
  included. A load recomputes some state; one known case is the espionage lists, which grow by 22 per load
  (civ5-headless `docs\saves.md` section 6).
- **For gate D10** (x64 DLL against x86 DLL saves): 1008's method is the right one, with one input save, both DLLs,
  load then save, and a fixed version string. Two DLLs playing the same game from turn 0 can only match byte for
  byte after:
  - fixing causes G1/G2 (a seeded GUID or a test option);
  - fixing U1-U5;
  - fixing the great-person cause;
  - masking the DLL version string.

## 6. Reproduce

```powershell
$e = "<pins_dir>\evidence\1308"
# exact per-statement comparison (needs both save maps)
python $e\exactcmp.py "<M1 save>" <M1 map> "<M2 save>" <M2 map>
# 1301's runs onto the save-mapped pair
python $e\attribute_runs.py translate "<1301 A1 final>" "<1301 A2 final>" "<M1 final>" "<M2 final>" <M1 savemap-001.txt>
# a new save map: apply the patch to a Release-5.4.8 worktree, build release, run with $env:VP_SAVEMAP = <dir>
python $e\savemap_patch.py <worktree>
```

## The last save of a headless run, and `--save-continuable` (ticket 5914, 2026-12-22)

- **Cause [C, L].** The server arms the autoplay for exactly the turns to play. `CvGame::doTurn` counts it down before it raises the turn,
  so the target turn begins with player 0 a human again (`CvGame::setAIAutoPlay`), and a save of that turn holds him so. The next run makes him
  a computer player a second time, with new choices. Arming one turn more, and nothing else, removes the difference.
- **Measured** [L, impl-5710, GAP #55059, pin 90095357a, Huge T400 save 826e7db4, played to T402, saved, played on to T406, against T400 to T406]:
  without the option 12 of 15 statistics tables part from T403 on; with it all 46,647 rows are there (two tables in another order, as
  after any load), and Updates and summary are the same. The rotating autosave of the last turn is mended alike. On Tiny the
  save of T5 is byte for byte the one a longer run makes at T5, but for the two random GUIDs.
- **Not every game shows it:** D24's Standard game, played on from an early save, has equalled the running one (above).
- **Why an option and not the default:** D10's part 2 compares the server's last turn with the 32-bit host's, which arms exactly the played
  turns too. Without the option every run is as before [L, Tiny T0 to T30, the pinned server against the new one].
- **Use it whenever a save is to be played on.** It runs no idle updates. A run with it has another end state than one without it.
- Evidence: `server/evidence/5914/acceptance.txt`, `runs-2026-12-22.txt`, `references.md` (what on main depends on a run's end state).
