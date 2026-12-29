# The x64 server, first slice: services, new-game sequence, measurements (epic 1500)

Written 2026-11-10 by the team-1500 coordinator. Code: `server/` (README there); evidence: `server/evidence/`. DLL: fork
`x64` @ e9d0c4837 (`deps/dll.lock`), x64, built by `server/build_server.py` (debug: SHA-256 `cd1bc388...be519e`;
release, full LTO: `015ef785...905782`). Database: VP 5.4.8 cdrift copy (`bd9b8aa1...addfadd6f`, `SQLITE_LOGGING` = 1).
Game data: the toolkit game folder (`...\headless_data\game\VP_MODPACK_5_4_8_NEUTRALS\Sid Meier's Civilization V`),
read in place. 32-bit reference: civ5-headless (`c5h`) run read-only as a tool with the official VP 5.4.8 x86 DLL
(`4e91c58a...3c3f82`), `--no-mods` (issue 1505, `server/evidence/1505/`). No civ5-headless code was used: the server
is written from `research/sources/civ5-headless/` and the DLL's headers; the 32-bit host's run outputs
(`newgame-report.json` steps, include logs) were read as data.

## 1. Result

| Item | Result (2026-11-10) |
|---|---|
| New game, headless, AI only | Tiny Continents (seeds 30017/40017) 10 and 50 turns; Standard Continents 80x52, 8 majors, 16 city-states (seeds 1001/2002) **200 turns**, 0 Lua errors, no exception [L] |
| Speed (release DLL) | Tiny 0.265 s/turn (50 turns 13.2 s); Standard **1.505 s/turn** (200 turns 301 s; 5,008 Updates); 32-bit host on the same specs: 0.22 and 1.48 s/turn [L] |
| Speed (debug DLL) | Tiny 0.55 s/turn; boot `CacheGameDatabaseData` 17-21 s debug, 11.5 s release [L] |
| Memory | peak working set 166 MB Tiny, 249 MB Standard 200 turns (32-bit host: 279 and 368 MB) [L] |
| A/A (same spec, seeds, build) | release: `stats.db` **identical** (15 tables, 9,257 rows, Tiny 50 turns). debug: identical except `ReligionBeliefYields.IsReligionOwner` from turn 36, caused by an uninitialised DLL member (section 5) [L] |
| x86 vs x64 behaviour | the games agree turn for turn until a combat result differs: **Tiny turn 34** (`MapUnitsState.unitCurrHP`, Persian Warrior 73 x86 vs 72 x64), **Standard turn 101** (American Spearman 37 vs 11); identical before that in all 15 tables (text keys compared as en_US text) [L]. Cause, corrected 2026-11-10 (epic 1800, measured [L]): NOT CRT maths. A stray `;` in `AttackKey::operator==` (`CvTacticalAI.h:1071`) lets the tactical attack cache return entries for a different prior damage on bucket collisions, and bucket placement differs between the builds; see `x64-dll-port.md` 9.5-9.6. (Replaced: "Cause [I]: CRT math in combat damage".) Drift reported, not fixed |
| Save written by the x64 DLL | yes (`--save-out`): pregame + body through the DLL's own writers; packed into a `.Civ5Save`, **the 32-bit host loads it and plays turns 50-55** with the official x86 DLL, no warning, no Lua error [L] |
| Round trip (headless-save-comparison.md part 1) | one input save (x86 Tiny turn 50) loaded and saved at once by the x86 build of the same sources (c5h) and by the x64 server: **pregame identical** (14,170 B); body 13,592,775 vs 13,592,883 B, differing only in the DLL version string, one localized string, and three values the two hosts' post-load sequences set differently (section 6) [L] |

## 2. Services the server supplies (contract)

Engine contract: `research/sources/civ5-headless/engine-contract.md` (sections in brackets). Every other method of the
six interfaces is a generated typed override that returns zero / NULL / empty (`tools/x64-dll/smoke-host/gen_ifaces.py`,
slots from the compiler); `server-report.txt` lists every method the DLL called with "server" or "stub", and since
issue 9007 (section 11) logs the first call of each stub and lists the stubs called under a heading of their own.

| Service | Contract as implemented | Source |
|---|---|---|
| 22 host exports | `GetLogFileMgr`, `GetFileSystemMgr`, `FStringA/W_GetStringInitData`, `GetTempHeap` (8 MB block, x64 layout), the FSBA set (`FSBAAllocate` NULL = use malloc), `_Init_locks::operator=` under its x64 decoration | `srv_exports.cpp` (from the smoke host) |
| Lua | one main state in the shared `lua51_x64.dll` (checked: the DLL's import binds the same module); `CreateLuaThread`: registry-anchored thread, globals `{StateName}` over `_G`, `Threads[thread]`; the DLL's libraries registered nested in the first thread (VP_LUAAPI) and once in the main state after boot (the engine's InGame state), so later threads (Map Script) find them through `_G` [6.7, 10.4] | `srv_lua.cpp` |
| EXE Lua extras | `ipairs` visits index 0 [10.5]; `debug` removed after boot [10.5]; `include(name)` runs the file found through the VFS in the caller's environment (every call, as the 32-bit host), returns `{path}` [10.3]; `IncludeFileList` = the Lua winners; `table.fill(v, n)` and `table.fill(t, v, n)` (indices 1..n), `table.count`, `math.clamp` (found missing by scanning the game's Lua, 2026-11-10; not in the contract) | `srv_lua.cpp` |
| Standalone save data | `Modding.OpenSaveData()` supplies `GetValue` and `SetValue` over `SimpleValues`, and `Query(sql, ...)` with bound parameters and the same row iterator as `DB.Query`. Each call opens the existing cache copy of `Civ5SavedGameDatabase.db`, materializes results and closes before Lua resumes. No transactions across calls. The DLL replaces this file on reset/load and embeds it when saving (CvGame.cpp). The path is fixed (the run folder's cache copy, never the player's `.Civ5Save`), opened without the create flag: a missing file is an error. Remark: SQL given to `Query` can name another file (`ATTACH`), but a script in this host has Lua's `io` and `os` and `DB.Query` already, so nothing new is reachable, and the connection closes with the call [C impl-5617, 2026-12-19]. Run `--lua-probe server/tests/save_data.lua` on a new game and on its save in a fresh run directory. Both pass, a separate new game starts without the key, the loaded save's SHA-256 is unchanged, and 4,000 calls (half failing) leave no handle or journal (about 18 s: each `SetValue` is its own disk commit); D24 tiny and standard PASS and equal to the server before [L impl-5617, 2026-12-19, x64 f3ecf56a4, `server/evidence/5617/`]. | `srv_lua.cpp` |
| Engine Lua tables | `GameInfo.T` (rows by ID or Type; `T()`, `T("sql where")`, `T{col=val}` iterate in rowid order; booleans for `boolean` columns; `#GameInfo.T` = row count, needed by VP's `AssignStartingPlots.lua`, so each table is a userdata), `GameDefines` (Defines), `DB.Query`, `DB.CreateQuery`, `Locale` (since 2026-11-10, epic 1700: `Lookup`/`ConvertTextKey` with arguments over the real CvLocalization, whole numbers pushed as int, others as double, as the 32-bit host; `HasTextKey`, `ToUpper`/`ToLower`, `Length`, `Compare`, `ToNumber`, `GetCurrentLanguage`, `IsNilOrWhitespace`/`IsNilOrEmpty` [I: the EXE's own behaviour of these is not decompiled]; was: keys returned unchanged), `MapModData`, `Modding` (no mods; `GetActivatedModEntryPoints` returns an empty iterator), `Events`/`LuaEvents` (no-op) | `srv_lua.cpp` |
| Standalone trade inspection | `UI.GetNumCurrentDeals(player)` counts current agreements. `UI.LoadCurrentDeal(player, index)` copies one (zero-based) into the deal created at boot. `UI.GetScratchDeal()` pushes that object through the DLL's Lua binding. Editing it leaves the agreement alone. Call ResetIterator before reading items. This partial Lua table is separate from the ICvUserInterface1 stub below [C, 2026-12-15]. Run `--lua-probe server/tests/current_deals.lua` on a new game and a save with active trades. New game: 0; Release-5.5-HUGE_0350: 66 views, each read, edited and read again [L impl-5617, 2026-12-19]. | `srv_main.cpp`, `srv_lua.cpp` |
| `LoadFile(L, path)` | relative path (`Assets\Maps\Continents.lua`) or name, through the VFS **by file name first** (the highest-priority package's copy wins; the literal relative path only when the index has no such name; an absolute path as it is); runs the chunk in the thread. *Corrected 2026-11-13 (bug 0100, section 14); was: a relative path that existed under the game folder was taken literally before the name lookup, so the server ran the base game's `Assets\Maps\Communitu_79a.lua` where c5h runs VP's* | `srv_lua.cpp`, `srv_vfs.cpp` |
| VFS | read-only index of the game folder: base `Assets` (rank -1) < DLC packages by their `.Civ5Pkg` `<Priority>`; inside a package the file found last in a case-insensitive walk wins (VP over CP, `UI` over `Mods`); `DLC\Expansion` (G&K) and `DLC\Tablet` left out. Same winners as the 32-bit host for every include of the map script (`server/evidence/1505/*/include-resolution.log`) [10.3] | `srv_vfs.cpp` |
| `CallFunction`, `CallCFunction` | protected calls; errors logged to `Logs\Lua.log` with a stack trace and counted (a Lua error during map generation fails the run) | `srv_ifaces.cpp` |
| `GameEvents` dispatch | `CallHook` value always false; `CallTestAll` / `CallTestAny` / `CallAccumulator` with the measured semantics; handled = at least one listener; never-indexed name: false [10.1]. No listeners exist in these runs (no add-ins with a modpack and `--no-mods`, as the 32-bit host) | `srv_lua.cpp` |
| Args object | `Push` returns the 0-based index [10.1]; typed getters | `srv_lua.cpp` |
| Game-core lock | a real recursive lock; `HasGameCoreLock` = this thread's depth > 0 [1.3]; `TryGameCoreLock` | `srv_ifaces.cpp` |
| Thread role | the new game on the main thread, every `Update` on a separate core thread; `IsGameCoreThread` true only on the core thread inside `Update`; `IsGameCoreExecuting` false [1.2, 2] | `srv_main.cpp`, `srv_ifaces.cpp` |
| Net loopback | **Corrected 2026-11-10 (issue 9007, section 11): every `send*` the DLL calls that has a `Response*` (36 methods) is looped back**, through `ICvNetMessageHandler3`; was: `sendPlayerOption` -> `ResponsePlayerOption(active player, ...)`; `sendMinorPledgeProtection`, `sendMinorBullyGold`, `sendMinorBullyUnit`, `sendMinorGiftTileImprovement`, `sendMinorBuyout` -> their `Response*` (ICvNetMessageHandler2) only, other sends counted as "unhandled" or dropped by stubs (`sendMoveGreatWorks`, epic 2200). Queued, delivered on the main thread after the current top-level call (after each Update, after `SendPlayerOptions`, after arming) [1.4, 1.5, 6.4] | `srv_ifaces.cpp` |
| Player options | the `PlayerOptions` default, plus `PLAYEROPTION_SAFE_AUTOMATION` true (the 32-bit host's reference profile) [1.4] | `srv_ifaces.cpp` |
| Turn signalling | `CanAdvanceTurn` true; `SendAICivsProcessed` / `allAICivsProcessedThisTurn` (false in the same Update, true from the next) [6.3] | `srv_ifaces.cpp` |
| New-game answers | `GetEvaluatedMapScriptPath` copies the path [5.3]; `GetDone` true from shutdown [8]; `GetAutorun` false; `IsLoadedGame` (UI) true after a load | `srv_ifaces.cpp` |
| File system | `FIFileSystem::Create` opens a real file, only inside the run folder: `CvGame::readSaveGameDB` writes the save's embedded `Civ5SavedGameDatabase.db` through it; with the zero stub every section after the game section is read misaligned (`CvMap::InitPlots` bad_alloc) [C source, L]. Since ticket 0488 (2026-11-17, section 18) the check compares normalised paths (separators, case, 8.3 names), and a write create that is refused or fails ends the load (headless: exit 2 with the reason in `server-report.txt`; remote: `ReportAndExit(1)`, the D118 path). (Was: only the file's path was normalised, so a `run_dir` with `/` refused every file and the load asked for 115 GB.) | `srv_ifaces.cpp` |
| Log files | `GetLog` returns per-name log objects; `CvAssert.log`, `Database.log`, `Gamecore.log`, `CustomMods.log`, `xml.log` are written, the AI logs only with `--dll-logs` (the logging flags are set as the reference, 15, either way) | `srv_ifaces.cpp` |
| Cache folder | `<run>\cache\` (stats.db, `Civ5SavedGameDatabase.db`) | `srv_main.cpp` |

**Stubbed and why it is fine for this slice** [L counts, Standard 200]: the `Gameplay*`, `Publish*`, `TradeVisuals_*`
renderer notifications, `DoTurn`, advisor getters, `AutoSave` (no file), `sendPlayerInfo`, `openSlot`, `FlushTurnReminders`,
all `ICvUserInterface2` except `IsLoadedGame` (nothing selected, no popups). This is the 32-bit host's known-harmless
set (its `stubCalls` lists the same names, `server/evidence/1505/*/host-report.json`). `stripSpecialCharacters` (927 calls)
is a stub in both. **CvLocalization is real since 2026-11-10 (epic 1700, `x64-dll-port.md` section 11)**: at boot, before
`Init`, the server opens a run copy of `Localization-Merged.db` and calls `Localization::Initialize(<game>\Locale\icudt44l.dat,
db, "Languages", "en_US", false)` as the 32-bit host does (`server/src/srv_loc.cpp`, `Logs\Localization.log`,
`--loc-db`); the x64 `stats.db` holds no `TXT_KEY_` value any more. (Was: stubbed, `Lookup` returned the key, `compare_stats.py
--loc-db` translated.) Not done: `setDLCAllowed` (the reference
allows 11 DLC; pregame only, no effect on these games), the NetInitInfo `Write`/`Read` round trip (`Commit` on a fresh
info, which snapshots pregame in its constructor), the UI frame and the 32-bit host's UI emulation profiles (proved
result-neutral for these specs by issue 1505: profiles on/off give identical `stats.db`).

## 3. New-game sequence as implemented

The 32-bit host's steps for a plain VP DLL (its `newgame-report.json` `steps`, `server/evidence/1505/tiny-a/`), which
follow `engine-contract.md` 5.4. `srv_main.cpp`, phases in `server.log`:

1. **Boot** [3]: VFS; Lua; load `CvGameDatabase_x64.dll`, `Connection::Open(run copy, READWRITE)`; `LoadLibrary(DLL)`;
   `DllGetGameContext`, `SetDLLIFace`, `SetGameDatabase`, `Init`, `SetEngineUserInterface`, `GetScriptSystemUtility`;
   `setVersionString("403694 FINAL_RELEASE")`; `SetLogging` + AI, AI perf, builder AI, player/city split (flags 15);
   scratch deal; pregame reset; `FlushGameDatabaseData`, `PerformDatabasePostProcessing`, `CacheGameDatabaseData`.
2. **Lua**: engine tables, the DLL's libraries in the main state, `debug` hidden.
3. **Pregame**: `resetGame`, `resetPlayers`, `setPlayable` 0..62, `setGameType(SINGLE_PLAYER, NEW)`, both pregame seeds =
   the map seed, `setActivePlayer(0)`, game name, nickname, `clearDLCAllowed`, slot 0 taken/claimed/empty names,
   `setCivilization(-1 or spec)` + `setTeamType` for 0..21, world size (resets slots), city-state count, no WB scenario,
   no random script, map script, speed (twice), era, handicap of slot 0, victories, max turns, `ResetGameOptions`,
   `ResetMapOptions`, spec game/map options, slot status 0 taken, 1..majors-1 computer, rest closed.
   *(Note 2026-11-15, issue 4253: the slot loops above no longer stop at a compiled 22 ("0..21"). They run to the DLL's
   `MAX_MAJOR_CIVS`, which the server reads from `Defines` in the database phase, right after
   `PerformDatabasePostProcessing`; 43 with the 43-major DLL. The same step checks the player totals against the
   server's compiled values; a mismatch is `FAILED`, exit 2. `majors=` above the DLL's major slots is now a loud
   failure; before, those slots were silently left closed. Remote mode makes the same check in its post-processing
   hook. Details: `player-limits.md` 8.2.)*
4. **Start**: `setPersistSettings(false)`, `VerifyHandicap(0)`, `setActivePlayer(0)`, NetInitInfo create/`Commit`/destroy
   (`GetEvaluatedMapScriptPath`), world size (no reset), climate 0, sea level 1, era, `CacheGameDatabaseData`, pregame
   seeds = spec (map, sync), **`closeInactiveSlots`** (VP draws civs and city-states from the map seed here),
   `Game.Init(handicap)`, `CacheGameDatabaseData`, leader per major (the civ's `Civilization_Leaders` row).
5. **Init2** (map generation on the main thread, Lua map script), then `LaterInit` 0..63, `InitTacticalAnalysisMap`,
   pregame `DYNAMIC_TURNS`/`SIMULTANEOUS_TURNS`/`PITBOSS` = 0, `SetGraphicsInitialized(true)`, `SetupGraphical` 0..63,
   `DoGameStarted`, `NetMessageStaticsReset`, `SendPlayerOptions(true)`, `Clear*Deltas`, deliver 12 responses,
   `SelectSettler`, player 0 `RebroadcastNotifications`, `SetPausePlayer(0)`.
6. **Arm** [7]: Lua `Game.SetOption(QUICK_COMBAT/QUICK_MOVEMENT, true); Game.SetAIAutoPlay(N, 0)` (observer slot
   becomes active), deliver 12 responses, `SetPausePlayer(-1)`.
7. **Turn loop** [6]: `Update` on the core thread (the `CvDllGame` wrapper takes the lock), net delivery on the main
   thread, until the target turn; then 10 idle Updates (the reference's default). Updates per turn: Tiny 14 at turn 0,
   13 after; Standard 5,008 for 200 turns: the same counts as the 32-bit host [L].
8. **Shutdown** [8]: `setGameStarted(false)`, `Game.Uninit`, `GetDone` true, context `Uninit`; the process exits.

Checks that the sequence reproduces the reference [L]: same civs and leaders per slot (Tiny: 35/29, 13/6, 39/35, 37/41;
Standard: Shoshone, Maya, Babylon, America, Venice, Songhai, Japan, England), the same net traffic on Tiny (36 player
options + 1 pledge; Standard: 36 + 77 pledges + 1 bully gold against the reference's 36 + 75 + 1, the games having
diverged after turn 100), the same Update count (Standard 5,008), `stats.db` identical to turn 33 (Tiny) / 100 (Standard).

**Load** (`--load SAVE.Civ5Save`; saves.md section 4): `resetGame`, `resetPlayers`, `clearDLCAllowed`,
`PreGame::read(stream, true)`, `setGameType(SINGLE_PLAYER, LOADED)`, `setLoadFileName(save path)`,
`CacheGameDatabaseData`, `Game::Read`, `Map::Read`, 64 teams, 64 players, **`Map::RecalculateLandmasses`** (since issue
0452, 2026-11-16, section 17), `ReadSupportingClassData` (the body must be used up exactly; it is: 13,553,328 of
13,553,328 bytes), then step 5's game-started steps without `SelectSettler`. *(Corrected 2026-11-16, issue 0452: the
list had no `RecalculateLandmasses`; the server and c5h never made the call, so every headless game from a save played
with the plots' water flags all false. The EXE makes it at this point [C]; section 17.)*

## 4. How a turn costs (release, Standard, 2026-11-10) [L]

`turn-times.tsv`: turns 1-100 about 0.6-1.3 s, 100-200 about 1.3-2.4 s; boot 16.6 s (of which `CacheGameDatabaseData`
11.5 s, map generation 4.75 s). Calls per 200 turns: `IsGameCoreThread` 8.9 M, `GetScriptSystem` 6.0 M,
`HasGameCoreLock` 4.9 M, lock pairs 1.87 M, `CreateArgs` 1.86 M, `CallTestAll` 1.71 M, `CallHook` 132 k
(`server/evidence/1503/std200/server-report.txt`).

## 5. A/A determinism and a DLL bug it found

- Release, Tiny 50 turns, two processes: `stats.db` identical, all 15 tables [L] (`server/evidence/1504/aa-tiny50-release.txt`).
- Debug, same: identical except `ReligionBeliefYields.IsReligionOwner` from turn 36 (30 rows); debug vs release differ in
  the same column only [L]. Cause [C source]: `CvReligion::CvReligion(eReligion, eFounder, pHolyCity, bPantheon)`
  (`CvReligionClasses.cpp:185`) leaves `m_iHolyCityX/Y` uninitialised when `pHolyCity` is NULL (every pantheon);
  `PlayerOwnsReligion` (`CvEconomicAI.cpp:2245`) then looks up `plot(garbage)`. The fields are serialized, so the bytes of
  a save holding a pantheon are not deterministic either [I]. Pre-existing in the upstream DLL, on x86 too [I]; not fixed
  (one-line initialiser; a DLL change for the fork's `x64` branch and the increment-0 branch, MC's call).

## 6. Saves

- **Writer**: `--save-out NAME` writes `NAME.pregame.bin` (`ICvPreGame1::write`) and `NAME.body.bin` (Game, Map, 64
  teams, 64 players, supporting data) through the closed library's replacement `FMemoryStream` (linked from
  `FireWorks.lib`, the code the DLL itself uses). `server/tools/civ5save.py pack` adds a header and the zlib body
  (Z_SYNC_FLUSH, no final block, as saves.md 2). The header is taken from a save of the same game (the server does not
  write one yet).
- **Cross-load** [L]: the x64 Tiny turn-50 save, packed with the x86 turn-50 save's header, loads in the 32-bit host
  (official x86 DLL) and plays turns 50-55: status passed, no load warning, 0 Lua errors
  (`server/evidence/1506/x86-loads-x64-*`).
- **Self round trip** [L]: an x64 save (Tiny turn 2) loads in the server; the body is used up exactly.
- **Round trip x86 vs x64** (headless-save-comparison.md part 1): input `Final_0050` of the 32-bit Tiny run. Arm A: the
  32-bit host with the x86 release build of the D18 sources (issue 1008's `src-sorted`, SHA-256 `356d9c5f...cb92`,
  version string `w1004-saveident`), `--lua-probe server/tools/probes/save-now.lua`. Arm B: the x64 server, `--load`,
  `--save-at-start`. Result [L] (`server/evidence/1506/`): pregame identical (14,170 B). Body 13,592,775 vs 13,592,883 B;
  **re-run 2026-11-10 with the real CvLocalization (`server/evidence/1704/`): 13,592,775 vs 13,592,880 B, 49 differing
  regions (was 50); the replay text difference is gone, the 105 B left are the version string and the option list;
  the save must be loaded from its original path, the pregame stores the load file name.** Epic 1500's result: the 108-byte difference is the version string (+17), one replay text (+3: "Session 2 starts" vs
  `TXT_KEY_MISC_RELOAD`, CvLocalization stubbed) and player 0's option list (+88: 23 entries vs 12, i.e. the x64 load
  delivered the 12 `ResponsePlayerOption` hash entries, the 32-bit host's resave holds one); everything else differs only
  in values of equal length: one int per player (50 vs 0) and one flag [L]. **Corrected 2026-11-10 (issue 2402,
  section 12) [L]: all three are host-made and now attributed: the option list = the server delivered hash keys where the
  EXE and the 32-bit host deliver the engine index (server fixed); the flag = `CvUnit::m_iEverSelectedCount` of the unit
  the 32-bit host selects after a load (server now selects it too); the per-player int = `m_iTurnSliceMightRecomputed`,
  set by the 32-bit host's Demographics profile (c5h `--no-profiles`). Same-source x86/x64 resaves are now whole-file
  identical across the two hosts.** (Replaced: "Attribution ... is [I] ...; a writer-identity test with one host for
  both builds is still to do.")
- Loading in reach: yes. Missing for a full product save: the `.Civ5Save` header writer (type names, DLC list, mods,
  DLL GUID; saves.md 2.1) and zlib in the server (no zlib in `deps/third-party.lock`; `civ5save.py` uses Python's).
  **Done 2026-11-10 (issue 2001, section 9):** the server reads and writes the whole `.Civ5Save` natively, with a header
  it builds and zlib 1.2.3; the paragraph above described the state before.

## 7. Next blocker (named exactly)

For the server as a product slice, none in the DLL boundary: a 200-turn Standard game plays. The next items, in order:
(1) ~~**CvLocalization** is still a closed-library stub~~ done 2026-11-10 (epic 1700): `stats.db` text equals x86 up to
the combat drift, the replay text in the round trip is gone (`server/evidence/1704/`); (2) **x86/x64 combat drift** from turn 34 (Tiny) / 101
(Standard), corrected 2026-11-10 (epic 1800): the cause is the tactical attack cache key bug (`x64-dll-port.md` 9.5-9.6), not CRT maths; the one-character fix is the owner's decision (tracker 0077) because it changes today's 32-bit AI;
(3) the **uninitialised pantheon holy-city coordinates** (section 5); (4) ~~the `.Civ5Save` header writer and zlib for
saves written without a reference header~~ done 2026-11-10 (issue 2001, section 9); (5) the transport (epic 1200) to attach the shell: the server keeps the
two-thread model and the lock for it; (6) added 2026-11-10 (epic 2000, section 10): the huge save plays 350 -> 400
in the server, but x86 and x64 first differ in turn 354 (`MilitarySummary.RecNavyOffensive`, Spain) **with and without
the cache-key fix**: the cause is not attributed yet (host post-load state or a second build difference).
**Resolved 2026-11-10: epic 2200 found the server's missing `sendMoveGreatWorks` loopback; issue 9007 put it and
every other loopback into `server/` and measured x86 = x64 for 350-400 with the key fix (section 11).**

## 8. Not verified

- The x86/x64 drift cause is [I] (combat HP is the first differing value in both maps; no instrumented comparison of the
  damage formula was run).
- The real game's load sequence and therefore which host's post-load state is "right" (section 6).
- Map scripts other than Continents; Small, Large and Huge maps; game options; more than 200 turns; bug 0078 (not met:
  no turn-160 save was loaded).
- `IsGameCoreThread`/lock semantics against UI-thread calls during an Update (no UI thread calls the DLL in this slice).

## 9. Native container reader and writer (issue 2001, 2026-11-10)

Code: `server/src/srv_civ5save.{h,cpp}` (container + zlib, no DLL dependency), `server/src/srv_save.cpp` (header from
the game, native load), `server/src/civ5save-tool/` (`civ5save.exe`, built by `build_server.py`, also alone with
`--civ5save-only`). Evidence: `server/evidence/2001/`. Measured 2026-11-10 08:30-08:51 EST. DLL for the live tests:
the THROWAWAY team-2000 build `srv-fixes` (fork x64 e9d0c4837 + bug-fix cherry-picks, release, SHA-256
`6a44abb7...2b486a`); `server.exe` `d944252f...10183`, `civ5save.exe` `7d3b606f...85efdd` (release).

- **zlib version, level and call sequence** [C] (corpus, and zlib 1.2.3 `deflate.c`): the game's body is zlib **1.2.3**
  (the EXE imports the install's `zlib1.dll`, SHA-256 `b0953725...1d9dde`, version 1.2.3, measured by the coordinator
  08:22), `deflateInit` level 6 (Z_DEFAULT_COMPRESSION), windowBits 15, memLevel 8, Z_NO_FLUSH on each write call of
  the save stream as the DLL's Write calls fill it (*corrected 2026-12-05, ticket 5245, from the EXE's code:
  `cut-saves.md` 2; was "all input at once with Z_NO_FLUSH", which gives the same bytes*),
  then Z_SYNC_FLUSH, no `Z_FINISH` (no final block, no Adler-32), into **one 64 KiB output buffer that is written out
  as a piece only when full** (and the rest at the end). The Z_SYNC_FLUSH call continues in the buffer the Z_NO_FLUSH
  calls left partly filled. When the last data block does not fit into what is left of that buffer, 1.2.3's
  `FLUSH_BLOCK` returns `need_more` before the sync marker; the next Z_SYNC_FLUSH call then runs `deflate_slow` with
  nothing pending and `FLUSH_BLOCK` emits an **empty static block (10 bits)** before the empty stored block (1.2.3's
  own comment, `deflate.c` around line 800: "we don't have to output an empty block here, this will be done at next
  call"). Example `Saves\single\auto\AutoSave_Post_0001 BC-3960`: the game's stream ends `type 2 data block, type 1
  10-bit block, type 0 stored block`; a fresh-buffer flush gives no type 1 block and one byte less
  (`autosave1-blocks-*.txt`). This explains the 29 one-to-two-byte tail differences the coordinator saw with Python's
  zlib 1.2.13 (which cannot set the output buffer; newer zlib also skips the empty block when no symbols are pending
  [I]). With a fresh output buffer for the flush call, zlib 1.2.3 gave exactly the same 125/155 as 1.2.13.
- **Corpus** [C]: all 155 `.Civ5Save` under `My Games\...\ModdedSaves` and `...\Saves` (read in place, read only):
  native unpack + repack (header re-serialised from the parsed fields, pregame, body inflated and deflated) is byte
  identical for **154**; the header re-serialisation is identical for all 155 (`corpus-155.txt/.json`).
  The one left, `Saves\single\auto\prev\AutoSave_Post_0026 BC-2960.Civ5Save` (277,320 B, 2026-09-06), is a **truncated
  file**, not a deflate difference: its body is exactly 4 x 65,536 B, has no sync marker and ends in the middle of a
  match symbol (the last block's distance code is cut off); its last block starts at the same bit as ours
  (2,077,669) but holds more symbols than the inflatable data, so the game had more body after the cut. No writer can
  reproduce it from what it holds (`autosave26-blocks-*.txt`). How it was cut (process ended after the 4th full
  buffer was written, before the rest) is [I].
- **Pregame length** [L]: the reader finds the pregame as before (the first u32 2 after the header followed by a
  piece chain to the end of the file whose first piece starts with 0x78). The server's load now also requires that
  `PreGame::read` uses up exactly those bytes; it did for the huge save (13,798 of 13,798), the server's Tiny save and
  a 32-bit host save (14,005 of 14,005).
- **Header writer** [L]: turn = `ICvPreGame1::gameTurn`, game type = `gameType`; types = the active player's
  civilization and handicap (pregame), start era (pregame `era`), the active player's `GetCurrentEra`, `gameSpeed`,
  `GetWorldInfo`, `mapScriptName`; names = `leaderNameKey` / `civilizationDescriptionKey` of the active player (empty
  unless set; which pregame field the EXE writes for a custom name is [I]); colour = the player's `GetPlayerColor`
  type; DLL GUID and version string = `ICvGameContext1::GetDLLGUID` / `GetDLLVersion`; constants `1.0.3.279 (403694)`,
  `403694`, save version 8. DLC and mods: a loaded game carries the loaded header's lists. **Huge save test**
  (`E2000-HUGE_0350.Civ5Save`, SHA-256 `c499d3c6...5188c3`, loaded and saved at once with `--save-at-start`): the
  generated 884-byte header equals the original **byte for byte**, DLL version string included (both `1.0.0`)
  (`huge-*.header.json`, `huge-load-resave.server-report.txt`).
- **New-game DLC rule** [C] for the list, [I] for the reason: the packages `Assets\DLC\<folder>\*.Civ5Pkg` **with a
  `<SteamApp>` element and without `<Upgrade>`**, folder then file name order (case-insensitive), minus the DLC the
  active mods block (VP: DLC_SP_Maps); each GUID, 1, the en_US `<Name>`. From the Steam install (read only) this gives
  exactly the huge save's 13 entries, the two expansions and "Upgrade 1" included (`dlc-rule-steam.json`).
  **Correction of saves.md 2** (a verbatim source, not edited): its rule "keyed packages" would add the three
  "Vibrant Textures" packages (`Assets\DLC\VT`, keyed but no `<SteamApp>`), which the real game leaves out; the
  saves.md rule described the toolkit folder, where it lists 18 (the 32-bit host's saves). The server applies the
  SteamApp rule to its game folder with `save_dlc_exclude` (run_server `--dlc-exclude`); on the toolkit folder that is
  the 13 plus "VP Modpack" (the modpack package carries `<SteamApp>235580`), mods empty (filled by run_server since
  0303, below). **run_server default since
  0197 (2026-11-14)**: DLC_SP_Maps and the "VP Modpack" GUID `{b5932ae4-0f4f-498f-9333-e2d31b20e095}` (every modpack
  folder seen, 5.2.3 / 5.4.7 / 5.4.8, carries it; VT shares it but has no `<SteamApp>`), so a direct-mode new game's
  save lists the 13 only; a save that lists the modpack is refused by the front end, `CanLoadSavedGame` 2 (0175,
  `release-driver.md` W5.11). Overridable (`--dlc-exclude ""` lists all). Test `server/tests/tools/test_dlc_exclude.py` [L, 2026-11-14 20:00,
  server.exe `543ed459...` from 0196's release build, the descriptor's toolkit folder, Tiny Continents 30017/40017
  `--turns 0 --save-at-start`]: default 13 entries, no "VP Modpack"; `--dlc-exclude <DLC_SP_Maps>` 14, "VP Modpack"
  last (`evidence/0197/test-live.log`). Not checked in a front end (no instance place on 0197).
  (Replaced 2026-11-14: "default DLC_SP_Maps".)
- **New-game mod list, written by the server since ticket 5709 (fork PR #106, 2026-12-21)** [C, impl-5709, source of
  `srv_main.cpp` `LoadConfig` and `srv_save.cpp` `SrvAddSaveMod` / `SrvBuildSaveHeader`]: `server.cfg` takes one
  `save_mod=GUID|version|name` line per mod, in load order (UTF-8; repeated lines are kept, unlike every other key,
  which keeps its last value). The GUID is exactly 36 characters, hex digits with dashes at 8, 13, 18 and 23 (upper or
  lower case accepted and written as given); the version decimal digits only, non-empty, at most 4294967295; the name
  is everything after the second `|` (it may hold `|`) and must not be empty. A bad line ends the server inside
  `LoadConfig`, before any DLL is loaded: `invalid save_mod: expected GUID|version|name` on stderr, then the usage text,
  exit 1. A new game's header lists those entries (none: an empty list, as before); a loaded game keeps its loaded
  header's list, also an empty one. Remote mode: the player's saves are the EXE's, and the remote `server.cfg` has no
`save_mod` lines (`write_remote_config`), so a remote server's own header, if any, lists none, as before [I].
  `run_server.py` writes the descriptor's mods as these lines for a new game unless `--save-mods none` (and never with
  `--load`). **Compatibility** [C]: a server built before 5709 puts `save_mod` into its key map (last line wins) and
  never reads it, so it still writes an empty list; for that case `run_server.py` keeps 0303's fill below when
  `server/tools/civ5save.py` is present (it is not exported), and prints `header mods: same` for a 5709 server (the
  header is read, nothing written) or `set after the run: this server ignores save_mod (built before 5709)`. An old
  `run_server.py` with a 5709 server writes no lines, the server writes an empty list and the old launcher fills it
  after the run as before. The PR removed the fill; ticket 5709 kept it for the pinned layouts that testbed and
  turn-time jobs run through the repository's launcher (their saves feed `tools/testbed/hostruns.py`, which reads the
  header's mods for the x86 arm). Minor [C]: with `CIVBG_GUARD=1` and a failed guard, `LoadConfig` runs twice
  (srv_main.cpp, the guard-failed path), which would list each mod twice; that path ends the process before any save,
  as it already did for `lua_probe` lines.
  Live [L, 2026-12-21 13:40-13:45 EST, impl-5709, GAP #54302]: the branch's VP64Server.exe (`73222712...`, build_server
  release --no-proxy against the lock's pin 90095357a, 5876's release-pgo build_all), `C5_RELEASE=Release-5.5.1`,
  `server/specs/continents-tiny-fixed-seed.json`: `test_save_mods.py` 17 tests OK, none skipped
  (`server/evidence/5709/tests.log`): the new game's `s0.Civ5Save` lists `['d1b6328c-...', 152, '(1) Community
  Patch']`, `['8411a7a8-...', 17, '(2) Vox Populi']` and run_server prints `header mods: same` (written by the server);
  its load plays 0 -> 2 and the `--save-out` keeps both; `--save-mods none` lists none, and that save loaded with the
  default launcher (no `save_mod` lines, as `--load` writes none) plays 0 -> 1 and its save still lists none; eight bad
  lines (GUID 35 characters, a `g` digit, a dash replaced, empty version, `1a`, 4294967296, empty name, no second `|`),
  each after one good line with version 4294967295, end the server with exit 1 and the line, no `server.log`.
  The two mixes [L, 14:41-14:42 EST, `server/evidence/5709/gap-runs-2026-12-21.txt`]: the lock's release layout
  VP64Server.exe (`818bca6b...`, built at main 764206abc, before 5709) with the branch's launcher: `server.cfg` has the
  two `save_mod` lines, the server ignores them and the launcher prints `header mods: set after the run: this server
  ignores save_mod (built before 5709)`; the header then lists both. The branch's server with main's launcher (git
  archive of eeab00745): no `save_mod` lines, the server writes an empty list, the old launcher fills it (`header
  mods: set`). Every run `result: passed`. The DLC list of these 5.5.1 headers is the 13 entries of 0197.
  **The desktop game loads such a save with the mods kept** [L, 2026-12-21 14:46-14:52 EST, SLOT #54323, c5h-551-a: VP
  5.5.1 as mods, EXE build 26577625, stock route (the copy's vp551-ia DLL, patch off), mods ticked cp,vp,eui by
  `frontend.py prepare`]: the branch server's Tiny `t2.Civ5Save` (turn 2, `4ea7e6d8...`) loaded in about 2 min to the
  load screen's Continue, no box at any point, in game at turn 2; `Modding.GetActivatedMods()` in game: CP v152, VP v17
  and `(3a) VP - EUI Compatibility Files` v1. So the EXE did not turn off the active (3a) mod that the header does not
  list; that mod is presumably one with AffectsSavedGames 0, which a header never lists [I] (the 32-bit game's own VP
  saves list only CP and VP, as the descriptor's reference save shows). The CP-only 'Texture Load Error ...
  DC45_WorkerPlanner.dds' box expected in question #54272 therefore did not come. First EXE check of a server-written
  new-game save with mods (0303's was header-only, see below). Evidence `server/evidence/5709/acceptance.txt`,
  `slot-2026-12-21.txt`; picture in the Visual Checks feed (5709, 14:50).
- **New-game mod list (issue 0303, 2026-11-14)** [C for the server, L for run_server]: *(corrected 2026-12-21, ticket
  5709: the next sentence is true of servers built before 5709 only; see the item above)* the server itself still writes a
  new game's mod list **empty** (`srv_save.cpp`, "a new game: the DLC rule below, no mods"; unchanged, no server
  rebuild). The real game with Vox Populi as mods, loading such a save, turns the mods off and aborts (0175,
  `release-driver.md` W5.11). **`run_server.py` fills it since 0303**: after the server ends, a new game's
  `--save-at-start` / `--save-out` `NAME.Civ5Save` gets the release descriptor's mods, `[guid, version, name]` =
  `['d1b6328c-ff44-4b0d-aad7-c657f83610cd', 151, '(1) Community Patch']`, `['8411a7a8-dad3-4622-a18e-fcc18324c799',
  17, '(2) Vox Populi']` for 5.4.8 (name = the descriptor's mod folder; the same triples as 0175's `refsave.py`
  `release_mods`, so that stage finds them equal and copies the save unchanged). Method: the header is uncompressed
  and nothing in the file points into it, so the file is rewritten as the old header with its mod block (u32 count;
  per mod string id, u32 version, string name) replaced, then the old pregame and body bytes as written: no unpack and
  re-deflate (0175 used `civ5save.exe unpack`/`pack`, byte-exact too; the splice needs no `civ5save.exe` and cannot
  change the body). Only an empty list is filled (a header that already lists mods is kept); a loaded game keeps its
  header's list; `--save-mods none` keeps the empty list; exit 5 when the header cannot be read. Proof [C]: the
  descriptor's 32-bit `E2000-HUGE_0350.Civ5Save` (`c499d3c6...`) lists exactly these triples, and with its mod block
  emptied and filled again by `set_save_mods` it equals the original **byte for byte** (`test_save_mods.py`
  `test_reference_save_round_trip`). Live [L, 2026-11-14 20:48-20:49 EST, pinned layout `x64-04b1211b-pa803776`
  bin, the descriptor's toolkit folder, `server/specs/continents-tiny-fixed-seed.json` 30017/40017 `--turns 0
  --save-at-start s0`]: `s0.Civ5Save` 182,676 B (`c9f2566c...`), header 888 B with the two mods (mod block 680..813;
  the same game with `--save-mods none`: header 759 B, block 680..684, 4 bytes), DLC list the 13 entries of 0197 (no
  "VP Modpack"); the save's pregame and inflated body equal the server's own `s0.pregame.bin` / `s0.body.bin`; that
  save loaded by the server (`--load`, native reader: pregame 12,648 B and body 12,272,765 B used up exactly) plays
  0 -> 2, `result: passed`, Lua errors 0, and its `--save-out` keeps the two mods (`evidence/0303/test-live.log`).
  **Not checked in a game instance** (the ticket had no instance place): whether the EXE with VP as mods now loads such
  a save is [I] from 0175's cause; 0175's own run of its refsave fix is the first EXE check. *(2026-12-21, ticket 5709:
  checked [L] for a server-written list on VP 5.5.1, see the item above.)* Side observation [L, not
  investigated]: the `none` and the default run of the same seeds wrote pregames equal and bodies of equal length
  (12,272,765 B) that differ from byte 5,835; so two direct-mode new games of one spec are not byte-identical saves.
- **32-bit host loads a server save** [L]: Tiny Continents 30017/40017, x64 server to turn 5, `--save-out t5`
  (`t5.Civ5Save` 240,597 B, header 793 B, written entirely by the server), then `c5h run t5.Civ5Save --turns 8
  --no-mods --dll <official VP 5.4.8 x86 DLL 4e91c58a...3c3f82> --game-dir <toolkit>`: status passed, turns 5-8, no
  load warnings, 0 Lua errors (`x86-loads-x64-t5.*`). The reverse: the server loaded the host's `Final_0008` natively
  (pregame and body used up exactly) and played to turn 10 (`x64-loads-x86-final8.server-report.txt`).
- **zlib 1.2.3 CVEs** (note, no fix) [I], not checked against NVD in this issue: inflate-side CVE-2016-9840/9841/9842
  (pointer arithmetic and shifts in inftrees/inffast/inflateMark, fixed in 1.2.9) and CVE-2022-37434 (only through
  `inflateGetHeader`, which the server does not call); deflate-side CVE-2018-25032 (fixed 1.2.12) concerns our own
  bodies. Inflating untrusted `.Civ5Save` files is therefore a residual risk, the same the game itself has (it ships
  1.2.3). Bounds in the container reader: strings over 1 MiB, short headers and piece lengths past the end are rejected.
- **Not verified**: the real game loading a server-written `.Civ5Save` (only the 32-bit host); a header for a game
  with a custom leader or civilization name; a new game's header against a real-game new game (the huge-save test
  used the loaded lists); the server on a game folder other than the toolkit copy; Python's zlib behaviour above
  (1.2.13 inferred from its source history, not run with a controlled buffer).

## 10. The huge late-game save in the x64 server (epic 2000, issues 2002-2007, 2026-11-10)

Measured 2026-11-10 08:53-09:15 EST by the team-2000 coordinator. Evidence: `server/evidence/2003/` (runs), `2004/`
(x86 comparison and the scripts used), `2005/` (round trip, cross-load). Input: a copy of the owner's `VP8P-HUGE_0350.Civ5Save`
(Huge Continents 128x80, turn 350, Community Patch + Vox Populi, 2,227,934 B, SHA-256 `c499d3c6...5188c3`) as
`%TEMP%\claude\e2000\inputs\E2000-HUGE_0350.Civ5Save` (the round trip needs the same path on both sides, section 6).
**Every run here used THROWAWAY DLL builds** (fork branches, never pushed): `throwaway/2000-fixes` = `x64` e9d0c4837 +
the i0-bugfixes commits 040b063ea (0080) and 27176dbfe (0078) cherry-picked (dca293967, 31dc8e774);
`throwaway/2000-fixkey` = that + the epic 1800 `AttackKey::operator==` fix (1c0f10f1d). Release builds: x64 through
`build_server.py --unlocked` (DLL in `e2000\w2001\srv\bin`, SHA-256 `6a44abb7...`, and `e2000\srv-fixkey\bin`), x86
through the fork's `build_vp_clang.py --config release` (clang-cl, LTO; fixes `cc908616...73ab`, fixkey `9379abe6...7cfd`).

- **Database (issue 2002)** [L]: the pinned VP 5.4.8 database `vp548-cdrift-Civ5DebugDatabase.db`, SHA-256
  `bd9b8aa1...addfadd6f` (= civ5-headless `pinned\vp-modpack-5.4.8-cdrift\Civ5DebugDatabase.db`), the server's default.
  Why: it is the database the 32-bit host used in one-off 9005 to load and play this save (`hh-command.json` of
  `c5-i0\runs\9005-0080-huge-fix`), the save carries the VP DLL GUID, and both hosts here use it, so the comparison has
  one database. It was built from VP 5.4.8 in **modpack** form; the save was made with the **mods** form (EUI only for
  the UI). That both forms give the same gameplay rows is [I], not compared row by row. The owner's game-built
  `My Games\...\cache\Civ5DebugDatabase.db` (6.8 MB, 2026-11-10 02:05) is too small to be a VP database and was not used.
- **The 32-bit host needs the save's mods** [L]: `c5h run SAVE --no-mods` refuses this save ("the save's mods ... are
  not the activated mods that affect saved games"). The reference runs therefore use `--mod
  d1b6328c-ff44-4b0d-aad7-c657f83610cd:151 --mod 8411a7a8-dad3-4622-a18e-fcc18324c799:17`, `--mods-dir` a scratch copy of
  `MODS\(1) Community Patch` and `(2) Vox Populi`, `--no-addins` (the server runs no add-ins), `--db` the database above,
  `--game-dir` the toolkit copy (the server's), `--detail summary` (`server/evidence/2004/c5h.sh`). The host generates a
  mods registry in its own cache (`civ5-headless\cache\db\modsdb\A2AD77E09F369ECB\`).
- **Load and play (issue 2003)** [L]: the x64 server loads the save natively (pregame 13,798 B and body 37,694,481 B used
  up exactly; `CacheGameDatabaseData` 10.0 s; load 0.35 s) and **plays 350 -> 400**: 0 Lua errors, no exception, 1,488
  Updates (29-30 per turn), through turn 355, where bug 0080 ends the stock DLL in the 32-bit host (fixed in these
  builds). Not tried: the pinned, unfixed DLL past turn 355 in the server.

| Huge save, release, 2026-11-10 | x64 server | 32-bit host (x86 build, same source) |
|---|---|---|
| quiet pair, 350 -> 360, one process at a time (09:11-09:15) | 90.1 s, **9.0 s/turn**, peak working set **323 MB** | 104.2 s, **10.4 s/turn**, 340 MB |
| `fixes` pair 350 -> 400 (08:53-09:06; in parallel with each other, other runs and a DLL build) | 544.1 s, 10.9 s/turn, 366 MB | 666.9 s, 13.3 s/turn, 445 MB |
| `fixkey` pair 350 -> 400 (08:58-09:09; in parallel) | 537.6 s, 10.8 s/turn, 396 MB | 630.0 s, 12.6 s/turn, 376 MB |

  One-off 9005's 32-bit run of the same save (DLL `i0-bugfixes`, release, 350 -> 361, alone): 15.8 s/turn, 445 MB.
  Until issue 2003 the server's result line divided the loop time by the target turn, not by the turns played
  ("1.361 s/turn" for this run); fixed in `srv_main.cpp`.
- **x86 vs x64, turn by turn (issue 2004)** [L]: `compare_stats.py` (`IsReligionOwner` excluded). **Both pairs agree on
  turns 350-353 in all 15 tables and first differ in turn 354**: `MilitarySummary` for Spain, `RecNavyOffensive` -27
  (x86) vs 0 (x64), hence `RecTotal` -6 vs 21, the same values in the `fixes` and the `fixkey` pair; in the `fixes` pair
  also Aksum and Samarkand `Danger` 115 vs 114 and two Germany "Won Battle" instant yields only on x86 (a combat); from
  turn 355 every table differs (`2004/*-t354.txt`, `*.compare.json`). So **the epic 1800 cache-key fix does not move the
  first difference on this save**: something else differs. `RecNavyOffensive` is `m_iRecNavalUnits`
  (`CvMilitaryAI.cpp:1822`); 0 on x64 means its numerator (naval defence weight from `IsExposedToEnemy(.., ARMY_TYPE_NAVAL)`
  per city, offence weight from `HavePreferredAttackTarget`, `iNavalPercent`) was 0 there and not on x86 [C source];
  which input differs was not instrumented. **Correction 2026-11-10 (epic 2200, `x64-dll-port.md` 9.7) [L]: the cause is a
  server gap, neither candidate below: the server drops `sendMoveGreatWorks`, through which VP sends Egypt's turn-353
  vassal tax on Spain (NetMessageExt case 1004); the 32-bit host delivers it. With the loopback added (trial patch) and the
  key fix, x86 and x64 agree on every table 350-400.** (Replaced: "Attribution, not settled".) Earlier text, kept:
  Attribution, **not settled** [I], two candidates: (a) the hosts' post-load
  state differs (round trip below: player 0's option list, one per-player int the 32-bit host sets to the turn, one
  flag; a new game has none of these, and new games agree 0-200 with the key fix, `x64-dll-port.md` 9.6); (b) a second
  x86/x64 difference that new games up to Standard turn 200 do not reach (late-game AI on a Huge map). Next step:
  instrument the turn-354 `CvMilitaryAI::UpdateRecommendedArmySize` inputs for Spain in both builds (the
  `tools/drift/instrument.py` method), or make the server's post-load sequence equal the 32-bit host's and rerun.
- **Round trip (issue 2005; headless-save-comparison.md part 1)** [L]: the save loaded and saved at once by the x86 build
  in the 32-bit host (`--lua-probe save-now.lua`) and by the x64 build in the server (`--save-at-start`). **Pregame
  identical (14,227 B).** Header 1,038 vs 884 B: only the DLC list differs (the 32-bit host writes its own game folder's
  17 packages, the server carries the save's 13; host policy, not the DLL). Body 37,733,945 vs 37,734,033 B: with the
  88-byte insertion aligned, **18 same-length runs**, the same three kinds as epic 1500's Tiny round trip (section 6):
  player 0's option-list count 12 vs 23 plus the 88 bytes of the 11 extra entries (the server delivers the 12
  `ResponsePlayerOption`s after the load), one flag (2 vs 1), and per major player one int = 350 (the turn) in the
  32-bit host's save and 0 in the server's, one player with a second int (5 and 350 vs 0 and -1)
  (`2005/x86-vs-x64-afterload.shiftdiff.txt`). **Corrected 2026-11-10 (issue 2402, section 12) [L]: the attribution
  is now measured (option keys, `m_iEverSelectedCount`, `m_iTurnSliceMightRecomputed` and `m_iEconomicMight` of the
  might cache; the DLC list = c5h's game-folder rule), and with two server changes, c5h `--no-profiles` and a c5h game
  folder holding the save's DLC set, the same-source x86 and x64 resaves of this save are whole-file identical.**
  (Replaced: "Attribution ... is [I] as in section 6; ... Writer identity with one host for both builds: still not
  possible.")
- **The 32-bit host loads the server's huge save** [L]: the server's `--save-at-start` `.Civ5Save` (header generated,
  section 9) in `c5h run` with the x86 `fixes` DLL: passed, turns 350-352, 0 Lua errors, no load warning (`2005/`).
- **The two diplomacy asserts (issue 2007)** [L, C]: `CvAssert.log` of every server run holds `CvGame.cpp:5975` "Failed
  to generate diplo response query" and `:6069` "Could not find diplomacy response" (in release builds too: VP's `ASSERT`
  is on in release). **The 32-bit host logs the same two** on the same save (9005's run and `2003/x86-*.CvAssert.log`),
  so it is not a server gap against the reference. Cause [C]: `CvGame::GetDiploResponse` joins `Diplomacy_Responses` with
  `Language_en_US`, a view that exists only in `Localization-Merged.db`; the EXE attaches that database to the game
  database (`ATTACH ? AS Localization`, "Attach Loc Database": strings of the DX11 EXE); neither headless host does, so
  AI diplomacy response text is empty in both. Attaching it in the server would follow the EXE but move the server
  away from the 32-bit reference; not done (decision for the epic owner).

## 11. Net loopback for every send, and the audit of unserved engine calls (issue 9007, 2026-11-10)

Written 2026-11-10 by the one-off 9007 agent (background agent of the MC). Code: `server/src/srv_ifaces.cpp` (loopback,
three host answers, first-call log), `server/src/srv_main.cpp` (report section), `server/run_server.py`
(`--fail-on-unserved`, `--unserved-allow`), `server/unserved-allowlist.txt` (allow-list, one reason per entry),
`server/tools/audit_engine_calls.py` (the static audit). Evidence: `tools/drift/evidence/9007/`. DLL sources read: the
fork at the locked commit e9d0c4837 (file:line below are at that commit). [C] below = read in the DLL source.

### 11.1 What changed in the server

- **Loopback** [C]: every `send*` of `ICvEngineUtility1-4` that the DLL calls (or that the server already overrode)
  and that has a matching `Response*` in `ICvNetMessageHandler1-3` is queued with its arguments and delivered through
  the DLL's handler (queried as `ICvNetMessageHandler3`, which derives from 1 and 2) in send order, on the main thread,
  after the current top-level call returns and before the next `Update` (engine-contract 6.4; the timing of the six
  pairs epic 1500 had, unchanged). The sender of a message without a player argument is the local player: the active
  player at send time (the 32-bit reference does the same for `sendMinorGiftGold` and `sendDoTask`); `sendPlayerOption`
  keeps epic 1500's active player at delivery. 36 send methods are looped back now (35 names, `sendPurchase` has two
overloads; was 6): the six, plus
  `sendMoveGreatWorks` (VP's NetMessageExt channel, epic 2200), `sendSetSwappableGreatWork`, `sendSwapGreatWorks`,
  `sendDoTask`, `sendLaunch`, `SendFaithPurchase`, `SendFoundPantheon`, `sendGreatPersonChoice`,
  `sendFaithGreatPersonChoice`, `sendMayaBonusChoice`, `sendGoodyChoice`, `sendMinorGiftGold`, `sendPushMission`,
  `sendSwapUnits`, `sendAutoMission`, `sendDoCommand`, `sendPushOrder`, `sendPopOrder`, `sendSwapOrder`, both
  `sendPurchase`, `sendFromUIDiploEvent`, `sendResearch`, `sendChangeWar`, `sendUpdatePolicies` and the five
  `SendLeague*` votes/proposals. Before, 18 of these were overridden only to be counted as "unhandled" and
  `sendMoveGreatWorks`, `sendDoTask`, `sendLaunch`, `SendFaithPurchase`, `sendSetSwappableGreatWork`,
  `sendSwapGreatWorks`, the selection sends and the purchase sends fell to generated stubs. The trial patch of epic
  2200 (`tools/drift/server-2200-sendMoveGreatWorks.patch`) is replaced by this and deleted.
- **Three host answers** [C for the DLL use, I for the EXE value]: `IsHost` true (the EXE of a local game is the
  host; was the stub's false), `IsPlayerConnected(p)` = pregame slot `p` is `SS_TAKEN` (the 32-bit reference's
  measured answer), `getTurnsPerMinute` 240 (Civ4's value, as the 32-bit reference): `CvGame::getMinutesPlayed`
  (`CvGame.cpp:4997-4999`) divides by it when a game ends (`CvGame.cpp:7881`), so **the stub's 0 was an integer
  division by zero at any victory**; no server run had reached a game end.
- **Loud stubs**: the first call of any method the server does not implement writes `engine call not served by the
  server (generated stub, answers zero/NULL): <Class::method>, first call` to `server.log`; every call is counted;
  `server-report.txt` gets the line `engine calls not served by the server: N methods` and, at its end, one
  `unserved<TAB>Class::method<TAB>calls` line per such method. `run_server.py` prints those outside
  `server/unserved-allowlist.txt` as `UNEXPECTED`, and with `--fail-on-unserved` exits 3 when there is one. The
  generated code is unchanged: `HostIfaceHit`, which every generated override calls, logs when the method is not
  marked implemented (marking is by vtable comparison at start, as before).

### 11.2 Audit: every send method of the engine's net interface [C]

The list to audit against is `proxy/model/model.json` (epic 2100) plus a scan of the DLL for calls through local
interface pointers, which the model misses (11.3). "Who": AI = reachable for a computer player; human = only for the
local human (UI selection, `isHuman(...)` guards, Lua UI functions); both. "Server now": loop = queued and delivered to
the named `Response*` (H1/H2/H3 = the handler interface level); stub = generated, logged on first call and counted.
Sends without a `Response*` have no message coming back in the engine contract (6.3, 6.4).

| Method | What the DLL uses it for | Who, where (DLL file:line) | Server now (was) |
|---|---|---|---|
| `sendPlayerOption` | player options at game start / autoplay switch | both, `CvGame.cpp:6269` | loop H1 `ResponsePlayerOption(active at delivery)` (loop) |
| `sendMinorPledgeProtection` | pledge to protect a city-state | both, `CvGame.cpp:11812` | loop H2 (loop) |
| `sendMinorBullyGold`, `sendMinorBullyUnit` | bully a city-state | both, `CvGame.cpp:11851`, `:11867` | loop H2 (loop) |
| `sendMinorGiftTileImprovement` | improvement gift | both, `CvGame.cpp:11834` | loop H2 (loop) |
| `sendMinorBuyout` | buy out a city-state | both, `CvGame.cpp:11880`, `:11902` | loop H2 (loop) |
| `sendMoveGreatWorks` | great-work moves (human) and VP's NetMessageExt channel: vassal tax 1004, liberate vassal 1005, minor bully annex, event choices, faith purchase flag, deal renewal | both: AI tax `CvDiplomacyAI.cpp:26869-27120`, liberate `:35348`, annex via `CvGame::DoMinorBullyAnnex` `:36737`; sends `CvDllNetMessageExt.cpp:107-144`, `CvCultureClasses.cpp:2323` (human) | loop H3 (stub: **dropped, epic 2200's turn-354 cause**) |
| `sendDoTask` | city task: city screen (human), capital relocation annexes a puppet capital / AI stops razing it | both: `CvGame.cpp:2910` (human), `CvPlayer.cpp:11645` (any player), `:11650` (AI) | loop H1 `ResponseCityDoTask(active player, ...)` (stub). Note [C]: the send carries no player, so the response acts on the *active* player's city with that id; for an AI capital move that is a DLL bug (no-op in autoplay, the observer has no cities; possibly a wrong city in a human game). The 32-bit reference loops it back the same way |
| `sendLaunch` | launch the spaceship when the last part is built | both, `CvCity.cpp:30333`; AI also launches itself (`CvPlayerAI::AI_launch`, `CvPlayerAI.cpp:150`, `:1283`) | loop H1 `ResponseLaunchSpaceship` (stub). The 32-bit reference drops it: a spaceship launch may happen one AI turn-step earlier in the server than in the reference [I] |
| `SendFaithPurchase` | clears the automatic faith purchase when it became invalid | human (`CvReligionClasses.cpp:743` returns for non-humans), `:880` | loop H2 (stub) |
| `sendSetSwappableGreatWork`, `sendSwapGreatWorks` | great-work swap offers | human (`isHuman(ISHUMAN_AI_TOURISM)`), `CvCultureClasses.cpp:1545-1590`, `:2386-2439` | loop H3 (stub) |
| `sendPushMission`, `sendSwapUnits`, `sendAutoMission`, `sendDoCommand` | unit orders of the local player | human: selection `CvGame.cpp:2816-2860`; Lua `EndTurnsForReadyUnits(true)` `CvPlayer.cpp:10959-10984`; linked units `CvUnit.cpp:15549-15691`; scenario map units `CvWorldBuilderMapLoader.cpp:730` | loop H1 with the active player (`sendPushMission`, `sendDoCommand` counted; others stub) |
| `sendPushOrder`, `sendPopOrder`, `sendSwapOrder`, `sendPurchase` (both overloads) | city production orders of the local player | human, `CvGame.cpp:2898-2949` | loop H1 / H2 with the active player (`sendPushOrder` counted; others stub) |
| `sendMinorGiftGold` | gold gift to a city-state | human (Lua `Game.DoMinorGiftGold`), `CvGame.cpp:11822` | loop H1 with the active player (counted) |
| `sendFromUIDiploEvent` | diplomacy screen choices | human, `CvGame.cpp:5667` | loop H1 with the active player (counted) |
| `SendFoundPantheon`, `sendGreatPersonChoice`, `sendFaithGreatPersonChoice`, `sendMayaBonusChoice`, `sendGoodyChoice`, `sendResearch`, `sendChangeWar`, `sendUpdatePolicies`, `SendLeagueVoteEnact/Repeal/Abstain`, `SendLeagueProposeEnact/Repeal` | — | not called by the DLL (the UI Lua sends these through the EXE's `Network.*`) | loop (counted): kept because the arguments map one to one (the reference loops the first five back) |
| `sendPlayerInfo` | pregame slot broadcast | engine, `CvPreGame.cpp:831` (63 per new game) | stub, allow-listed: no response |
| `sendPlayerInitialAIProcessed` | turn signalling | `CvPlayer.cpp:49326` (active player only) | stub, allow-listed: no response (6.3) |
| `BeginSendBundle`, `EndSendBundle` | batching around player options / slot broadcast | `CvGame.cpp:6260/6272`, `CvPreGame.cpp:813/833` | stub, allow-listed: the queue keeps the order |
| `sendTurnComplete`, `sendTurnUnready`, `sendAutoMoves` | end of the local human's turn, unit automation | human (`isLocalPlayer`), `CvGame.cpp:2257-3821`, `:8979`, `:9123`, `:9154`, `CvPlayer.cpp:33913`, `:49462` | stub, **not** allow-listed: no response; the EXE's turn machinery (with `HasReceivedTurnComplete`, `HasSentTurnComplete`); never called in autoplay (engine-contract 6.3); a human game needs it from the EXE through the proxy |
| `sendNetDealAccepted`, `sendNetDemandAccepted` | the AI accepts a human's deal / demand | human (`isHuman(ISHUMAN_AI_DIPLOMACY)` at `CvDealAI.cpp:224`), `:231`, `:428` | stub, not allow-listed: how the EXE turns this into `ResponsePlayerDealFinalized` (which player acts, accepted flag) is not known; **the riskiest stub for a human game without the proxy** |
| `sendUnitSyncCheck`, `sendPlotSyncCheck`, `sendCitySyncCheck`, `sendPlayerSyncCheck` | multiplayer out-of-sync checks | only under `isNetworkMultiPlayer()` (`CvPlayer.cpp:78`, `CvCity.cpp:64`, ...) | stub, not allow-listed: no response; multiplayer |
| `sendChat`, `sendTurnReminder`, `netDisconnect`, `sendPbemTurn` | chat, hot-seat / PBEM, multiplayer | `CvGame.cpp:14530`, `CvPlayer.cpp:33268`, `:33580` (MP only), `CvGame.cpp:1820`, `:8622` | stub, not allow-listed: multiplayer |
| `sendGameInfo`, `sendExtendedGame`, `SendFoundReligion`, `SendEnhanceReligion`, `SendMoveSpy`, `SendStageCoup`, `sendPing`, `sendPause`, `sendIgnoreWarning`, `SendPledgeMinorProtection`, `SendMinorNoUnitSpawning`, `SendLiberateMinor`, `SendDiploVote`, `sendAdvancedStartAction`, `sendMinorCivQuestNoInterest`, `sendMinorCivQuestCompleted`, `sendMinorCivIntrusion`, `sendMinorCivEnterTerritory`, `sendBarbarianRansom`, `sendGiftUnit`, `sendReturnCivilian`, `SendUpdateCityCitizens`, `SendSellBuilding`, `SendRenameCity`, `SendRenameUnit`, `sendPlayerHurry`, `sendCityBuyPlot`, `sendSetCityAIFocus`, `sendSetCityAvoidGrowth`, `sendChangeIdeology`, `SendLeagueEditName`, `sendRandomNumberGeneratorSyncCheck` | — | not called by the DLL (scan of `gDLL->` / `GC.getDLLIFace()->` and local `ICvEngineUtility*` pointers) | stub, not allow-listed: a call would be a new DLL path and fails `--fail-on-unserved` |
| `SendAICivsProcessed` | turn signalling | `CvGame.cpp:13945` | server (6.3), unchanged |

For the human game through the proxy (D21, `proxy-design.md`): the model's policy is to *post* every send to the
EXE, whose own net layer answers through `Response*`; the server's loopback is the headless replacement of that layer
and must be off (or become the post queue) when the shell is attached, or a message would be applied twice [I].

### 11.3 Audit: the other engine methods the DLL calls that the server leaves to generated stubs [C]

`python server/tools/audit_engine_calls.py --out FILE` lists them with every call site (the per-method table:
`tools/drift/evidence/9007/engine-calls.tsv`). At the locked commit the DLL calls **285 engine-side methods**
(`ICvEngineUtility1-4` 165, `ICvUserInterface1-2` 105, file system and log files 15; 269 with a call site found by the
scan, the other 16 reached through macros such as `FFILESYSTEM` or only listed by the model); the server serves **52**
(was 37 before this issue), the other **233 are generated stubs** (224 of them with a call site). **The model misses
11 methods** the DLL calls through local pointers (`ICvUserInterface2* pkIFace = ...`): `HasReceivedTurnAllComplete`,
`GameplayUnitCreated`, `GameplayUnitGarrison`, `isPopupQueued`, `getLastSelectedUnit`, `setLastSelectedUnit`,
`SetSelectedUnitRevealingNewPlots`, `updateEndTurnTimer`, `waitingForRemotePlayers`, `setForcePopup`,
`IsModalStackEmpty` (`CvDiplomacyRequests.cpp:620`); the model marks them unused, so `proxy/model` would answer them
with a default (a note for the proxy, not changed here).

| Group | Methods (stub answer) | DLL use, who | Verdict |
|---|---|---|---|
| Renderer and sound | `Gameplay*` (49, incl. `GameplayDiplomacyAILeaderMessage`, 108 call sites), `TradeVisuals_*` (5), `DoMapSetup`, `DoTurn`, `PublishActivePlayer`, `NotifySpecificAILeaderInGame`, `DoClearDiplomacyTradeTable`, `FlushTurnReminders` | graphics, leader scenes, AI-to-human diplomacy screen; both | stub, allow-listed headless; human game: posted to the EXE (proxy) |
| Steam | `UnlockAchievement`, `IsAchievementUnlocked`, `GetSteamStat`, `SetSteamStat`, `IncrementSteamStat*`, `RecordVictoryInformation`, `RecordLeaderboardScore`, `IsDLCValid` (false) | achievement code only (`CvAchievementUnlocker.cpp`, `CvBuildingClasses.cpp:7180-7220`, `CvCity.cpp:34135`, `CvPlayer.cpp:28839`, `:49305`) | stub, allow-listed |
| Scenario mods | `IsModActivated` (false) | only the official scenario ids `CIV5_*_SCENARIO*_MODID` (25 sites, e.g. `CvGame.cpp:6757-6769`) | stub, allow-listed: none is active |
| Host and network | `IsHost`, `IsPlayerConnected`, `getTurnsPerMinute` | sync checks (MP), `readPlayerSlotInfo` (`CvPreGame.cpp:3099`), notifications (`CvNotifications.cpp:181`), `getMinutesPlayed` at game end | **now served** (11.1) |
| Network, multiplayer | `IsPitbossHost`, `IsPlayerKicked`, `IsPlayerHotJoining`, `getAssignedNetworkID`, `HasReceivedTurnComplete`, `HasReceivedTurnAllComplete`, `HasReceivedTurnAllCompleteFromAllPlayers`, `HasSentTurnComplete`, `ReseatConnectedPlayer`, `openSlot`, `closeSlot`, `getPassword` | MP, pitboss, turn handshake | stub; false/0 is right for a local AI game; the first five and the slot calls allow-listed |
| Saves and front end | `AutoSave`, `SaveGame`, `LoadGame`, `QuickSave`, `QuickLoad`, `saveReplay`, `RestartGame`, `GameplayOpenOptionsScreen`, `GameplaySearchForPediaEntry` | autosave (both), the rest human UI | `AutoSave`, `saveReplay` allow-listed (the server writes saves on request); the others not (human) |
| Engine housekeeping | `InitGlobals`, `UninitGlobals`, `stripSpecialCharacters` (string unchanged), `getSecsPerTurn` (0.0) | boot/shutdown; names of cities and units (TXT keys); combat mission time `CvUnitCombat.cpp:3563` | allow-listed; the 32-bit reference answers the same |
| Settings and input | `GetAdvisor*Interrupt` (false), `SetAdvisor*`, `GetTutorialLevel`, `TunerEverConnected`, `IsProcessingGameCoreMessages`, `altKey`, `shiftKey` | user settings; Lua UI | allow-listed |
| The active player's screen | 104 `ICvUserInterface1-2` methods: selection (`getSelectionPlot`, `GetHeadSelectedUnit`, `IsUnitSelected`, `isCitySelected`, ...), messages, popups, notifications, dirty flags, end-turn button, camera, `GetScratchDeal` (NULL; `CvDealAI.cpp:6157`), `GetOfferTradeRepeatCount`, `GetStartDiploRepeatCount` (0), `IsModalStackEmpty` (false: no diplomacy request is shown, `CvDiplomacyRequests.cpp:620`) | the local human's UI; in autoplay the active player is the observer | stub; allow-listed by name where an AI-only run calls it (the 32-bit reference's harmless set); human game: forwarded by the proxy (D21) |
| File system, logs | `FIFileSystem::Exist/GetLength`, `FILogFile::Open/Close`, `FILogFileMgr::DeleteLog` | not called in these runs | stub, not allow-listed |

Riskiest stubs left [I]: (1) `sendNetDealAccepted`/`sendNetDemandAccepted` and the turn-complete family for any
human game that is not routed through the EXE; (2) `IsModalStackEmpty` = false in a human game would hold AI
diplomacy requests forever if the proxy answered it with the model's default (the model marks it unused); (3)
`GetScratchDeal` = NULL is dereferenced at `CvDealAI.cpp:6159` when the AI offers peace to the active human (a crash,
not a wrong answer, if a headless human game ever reached it). None of them is reachable in an AI-only game; all are
logged, and all except the screen getters fail `--fail-on-unserved`. `GetScratchDeal` is deliberately not
allow-listed.

### 11.4 Measurements (2026-11-10 10:24-10:41 EST) [L]

Server release build of this branch from a `git archive` of e9d0c4837 (`server.exe` `13b4e7a9...a486e2`, locked DLL
`829c84e9...c61366`); evidence `tools/drift/evidence/9007/` (README there has every hash). Huge-save pairs with
`tools/drift/run_huge.py --srv-arg=--fail-on-unserved` on a copy of the save (`c499d3c6...5188c3`) and THROWAWAY DLLs
(the epic 2000 builds of fork commits 31dc8e774 `fixes` and 1c0f10f1d `fixkey`, branches `throwaway/9007-*` as local
aliases, never pushed). Runs were made in parallel; the times are not speed measurements.

| Run | Result | Net loopback delivered | Unserved methods (all on the allow-list) |
|---|---|---|---|
| Tiny Continents 50, locked DLL | passed, 0 Lua errors | 37 (36 PlayerOption, 1 Pledge) | 77 |
| Standard Continents 200, locked DLL | passed, 0 Lua errors | 114 (36, 77 Pledge, 1 BullyGold) | 89 |
| Huge 350-400, `fixkey` | passed | 64 (36, 24 Pledge, 1 BullyGold, **3 MoveGreatWorks**) | 85 |
| Huge 350-400, `fixes` | passed | 69 (36, 28 Pledge, 2 BullyGold, 3 MoveGreatWorks) | 88 |

- **x86 vs x64, huge save 350-400, key fix: all 14 stats tables identical (682,731 rows each)**: epic 2200's trial
  result reproduced with the loopback in `server/` (no patch). Without the key fix: first difference turn 354 (Aksum
  `Danger` 115/114 and a German "Won Battle" yield only on x86, the `AttackKey` mechanism of `x64-dll-port.md` 9.5);
  Spain's `RecNavyOffensive` agrees.
- **This server vs main's server**, same locked DLL: Tiny 50 identical (9,257 rows), Standard 200 identical
  (369,127 rows). The new loopbacks and host answers change nothing in these new games (no new send fired in them).
- The unserved lists (`unserved-*.txt`): the union is the renderer, Steam, settings, screen and lobby groups of 11.3.
  The loads add `closeSlot`, `getAssignedNetworkID`, city capture / wonder / golden-age visuals, trade-route visuals and
  messages; only new games call `sendPlayerInfo`, `InsertIntoSelectionList`, `makeSelectionListDirty`. No send with a
  `Response*` and no unexpected method was hit in any run.
- **Builds** [L]: `server/build_server.py --src <git archive of e9d0c4837> --out <new dir> --config release --offline`
  (10:33-10:41): build_all steps stubs, cvgamedatabase, cvlocalization, dll, host, smoke all rc 0 (476 s; dll 422 s),
  0 unresolved, narrowing gate 798 = baseline, then the server step: OK in 496 s. (The first such build, 10:16, failed
  at the server step on a compile error of this change, `ResponseCityPurchase` hidden by the H2 overload; fixed.)
- One allow-list fix during the runs: the first Tiny run failed `--fail-on-unserved` on
  `ICvUserInterface1::AddPlotMessage` (the pattern `Add*Message` only matches a prefix); now listed by name.

### 11.5 Not verified

- The EXE's own behaviour for each loopback (that it delivers every one of these in single player, and the sender id
  for sends without a player): from the engine contract and the 32-bit reference, not traced in the EXE.
- Of the 30 newly looped sends only `sendMoveGreatWorks` fired in these four runs; the other 29 are compiled and
  type-checked against the headers, not exercised. A human-driven run (proxy) or a Lua probe would exercise them.
- `sendLaunch` loopback against the 32-bit reference (which drops it): no game here reached a spaceship.
- `IsHost` true, `IsPlayerConnected`, `getTurnsPerMinute` 240: only shown not to change these games; no game end was
  reached.
- The UI methods the model misses (11.3) were found by the scan for `ICvUserInterface2* x =` locals; other indirections
  (members, function arguments) are not scanned; the run-time log would still name them.
- Correction 2026-11-10 (epic 2300, worker 2301) [C]: of the 11 methods in 11.3, `HasReceivedTurnAllComplete`
  (`CvPlayer.cpp:34130`), `isPopupQueued` and `setForcePopup` (`:34283-34285`) occur only in commented-out code; 8 are
  real calls. The same local-pointer scan also finds `ICvEngineUtility1::Destroy` (through `pOldDll`). The proxy
  generator crosses every engine method regardless.

## 12. Remote mode: the server behind the proxy (epic 2300, 2026-11-10)

`server.exe --remote --section <name> --config <cfg>` (code `server/src/remote/`, README "Remote mode"; design and
results `proxy-design.md` sections 11-12). Differences from headless mode [C code, L runs]:
- The DLL's engine interfaces are the generated `RemoteGen_<I>` objects that forward to the proxy; hand-written
  subclasses keep server-local: the game-core lock (the same recursive lock per thread), `IsGameCoreThread` (true only
  inside the dispatch of `Update`), `IsGameCoreExecuting` (false). File system, log files and the 22 host exports are
  the headless ones; the engine's cache folder (`GetCacheFolderPath`, forwarded) is a second write root of the file
  system (a load writes the save's database there).
- The net loopback of section 11 does not run: the `send*` calls cross and the engine loops them back.
- The database: the server copies the file the proxy names (`vpproxy.ini db=`) into `<run>\db\` and opens it
  (`proxy-design.md` 11.7).
- Lua: one scratch `lua_State` per service thread with the DLL's libraries; the DLL's own threads (`CreateLuaThread`)
  are scratch threads whose globals come from the engine thread (`proxy-design.md` 11.5).
- Reports: `server-report.txt` (unserved and unimplemented methods), `proxy-calls.tsv`, `proxy-calls-per-turn.tsv`;
  `fail_on_unexpected=1` exits with code 4. No `turn-times.tsv` (the host times turns).
- Allow-list (issue 9008): `unexpected_allow=<file>` (written by `run_server.py --remote-config --remote-allow FILE`;
  the harness passes `proxy/tools/remote-allowlist.txt`): an unserved method the list names is logged ("allow-listed
  by ...") and does not end the run under `fail_on_unexpected=1`; the entries are printed at the top of the report.
  A key matches the method's key, the key without its signature, or with a trailing `*` a prefix. Before 9008 the
  harness never set `fail_on_unexpected=1` (it passed the direct mode's `--fail-on-unserved`, which `--remote-config`
  ignored; `run_server.py` now refuses the other mode's flag).
- Result: the headless host through the proxy and this mode gives `stats.db` identical to the direct server for Tiny
  0-50, the Tiny turn-50 save 50-60 and the huge save 350-360 (`server/evidence/2300/`); strict re-runs of the Tiny
  proofs: `server/evidence/9008/`.

## 13. The first call of a delay-loaded import loses float arguments (issue 9008, 2026-11-10) [C disassembly, L run]

The server links `lua51_x64.dll`, `CvGameDatabase_x64.dll` and `CvLocalization_x64.dll` with `/DELAYLOAD`
(`server/build_server.py`; lld-link **19.1.7**, `delayimp.lib` of MSVC 14.43). LLD's x64 delay-load thunk
(`__tailMerge_<dll>`, disassembled in the 9008 `server.exe` at 0x1400d8762) is `push rcx, rdx, r8, r9; sub rsp, 0x48;
movdqa [rsp], xmm0; movdqa [rsp+0x10], xmm1; ... [rsp+0x30], xmm3; call __delayLoadHelper2; movdqa xmm0..3 back; ...;
jmp rax`. It reserves no 32-byte home area for the callee, so `__delayLoadHelper2` (MSVC code, which may spill
registers into its home area) can overwrite the saved xmm0 and xmm1 [the spill itself is inferred from the observed
value, not traced]. The first call of each delay-loaded
function therefore reaches the function with xmm0/xmm1 replaced by whatever the helper spilled; later calls go straight
through the bound IAT and are correct.

Seen [L, 2026-11-10, runs `diag-t1*` of 9008]: in remote mode the server's first `lua_pushnumber(S, 1.0)` (the engine
thread id stored as the upvalue of a scratch thread's `__index`, `srv_remote_lua.cpp` CreateLuaThread) stored the bits
of the `lua_State*` the caller kept in a non-volatile register (read back as 1.06e-311 = 0x000001F3'04E30A60, the
thread's address); a second `lua_pushnumber` right after stored 7.0 correctly; a warm-up call earlier moved the
corruption to the warm-up. The scratch thread's globals then asked the proxy for engine thread id 0: the "served call
failed: status 16: LuaGetGlobal: unknown engine Lua thread id" of every epic 2300 run (proxy-design 12, corrected).

Fix in remote mode (9008): `RemoteMain` calls `__HrLoadAllImportsForDll` for each of the three libraries right after
loading it, so the thunk never runs (`server.log`: "delay-loaded imports of ... bound up front"). **Open, not in 9008's
files: the direct server (`srv_main.cpp`) has the same latent bug** for the first call of any delay-loaded function
with a float or double argument (`lua_pushnumber`; CvLocalization's number formatting); the fix is the same three calls
after its `LoadLibraryExW` of each library. Whether a direct run ever pushed a wrong first number was not checked
(direct runs matched the 32-bit reference and the proxied runs on every stats.db table, so if it happened it did not
reach game state there) [I]. The x86 proxy imports `lua51_Win32.dll` normally (no delay load). A newer LLD may reserve
the home area; not checked.

## 12. Cross-host writer identity: the 32-bit host and the server resave alike (issue 2402, 2026-11-10)

Measured 2026-11-10 12:20-12:42 EST by team-2400 worker A. Evidence: `tools/d10/evidence/2402/` (its README has every
hash and command; the tool is `xhost.py`). This is D24 part 1 (writer identity): the x86 DLL in the 32-bit host (c5h,
used as a tool) against the x64 DLL in the server. Both DLLs are built from the same source, so only host differences
can remain.

**Result [L]: with the changes below, the two builds' resaves of the same input are whole-file identical on all three
inputs.** Header, pregame and inflated body all match, the SHA-256 is the same, and nothing is masked. The inputs:
Tiny Continents turn 20 (13,135,893 B body), Standard Continents turn 20 (16,877,579 B) and the huge save at turn 350
(37,733,946 B). Both builds carry the same version string (`1.0.0`), so no exception was needed.

Builds: fork 3cfa98347 (x64 merged with i0-ship) **plus a one-line DLL fix** (12.1), on the THROWAWAY branch
`throwaway-2400-a-fix`, never pushed. x86 `d0d4d405...3ebea2` (`build_vp_clang.py --config release`); x64
`8a52094a...b2015d` (`tools/x64-dll/build.py --unlocked --shorten`); server.exe with the two server changes
`06058acb...dc1111`.

### 12.1 A DLL format break in 3cfa98347 (found here; not a host difference) [C, L]

The x64 build of 3cfa98347 cannot load a save written by the x86 build of the same commit: `CvPlayer::Read` throws in
`m_ReplayData` (`unfixed-x64-loads-x86-tiny.server.log`). Cause: i0-ship's `CvReplayTurnData` serializer
(`CvPlayer.cpp:42575-42611` at 3cfa98347, `operator<<` and `operator>>`) streams the entry count as `size_t`. That is
4 bytes on x86 and 8 bytes on x64 (`FDataStream::Write(const UINT64&)`). The x64 port keeps every container count at
32 bits (`FStlContainerSerialization.h`, "32-bit in the save format"), and this new type bypassed that. It is the only
`size_t` count the merge added (diff e9d0c4837..3cfa98347). The fix used here is `unsigned int count` in both operators,
which leaves the x86 bytes unchanged. The real fix belongs on the fork's x64 and ship branches (coordinator informed
2026-11-10 12:27).

### 12.2 The four host differences: cause, which value the EXE writes, fix

| Difference (epics 1500, 2000) | Cause | The EXE | Fix |
|---|---|---|---|
| Player 0's option list `CvPlayer::m_aOptions`: 12 entries vs 23 (+88 B) | Both hosts answer `SendPlayerOptions(true)` with 12 `ResponsePlayerOption` calls (`CvGame.cpp:6249-6274` sends `FStringHash(type)`). c5h delivers the **engine's option index** for the 11 options the EXE knows (PlayerOptions rows 0..10) and the hash only for row 11 (`host/engine/HHEngineServices.cpp:191-205`, measured in trace S3b). The server delivered the hash for all 12 (`server/src/srv_ifaces.cpp`, `sendPlayerOption`). `CvPlayer::setOption` (`CvPlayer.cpp:38199-38213`) updates by key, so the saved index keys stayed and 11 hash keys were appended [C] | **Index keys** [C by dump]: the real-EXE huge save holds `{0..10, -542730216}` in both its option lists (body offsets 14,784,263 and 25,620,289). With hash keys, the server's `isOption(PLAYEROPTION_SAFE_AUTOMATION)` and the other enum-index lookups never matched | **Server change** (`srv_ifaces.cpp`): deliver `GetInfoTypeForHash(hash)` when it is 0..10, else the hash |
| One `CvUnit::m_iEverSelectedCount`, 2 vs 1 (the "flag") | After a load, c5h's first in-game frame calls `UpdateSelectionList` (`host/setup/HHNewGame.cpp`, `HHGameStartedSteps`; its UI answers `DoAutoUnitCycle` true). `CvGame::updateSelectionList` (`CvGame.cpp:2011-2057`) calls `cycleUnits(true)`, then `findUnit(0,0,active,true)`, then `selectUnit`, then `IncrementFirstTimeSelected` (`CvUnit.cpp:29780-29789`). For a loaded game the server called nothing (`srv_main.cpp`, `PhaseGameStarted`), and its UI stub answers `DoAutoUnitCycle` false [C, L] | Selects a unit after a load [I]: the UI shows a selected unit. c5h's load sequence is reconstructed, not traced (saves.md 4) | **Server change** (`srv_main.cpp`): for a loaded game, `SelectSettler` on turn 0 and `CycleUnits(true)` otherwise. That is what `updateSelectionList` does when nothing is selected |
| One int per player = the turn (350, 20) vs the saved value; one player also 5 vs 0 | c5h's UI emulation profile `base-demographics` runs Demographics.lua `BuildTables` behind the load screen. That calls `GetMilitaryMight` for every major. The lazy cache `CvPlayer::updateMightStatistics` (`CvPlayer.cpp:32556-32563`) then sets the serialized `m_iTurnSliceMightRecomputed` to the turn and recomputes the mights (one player's `m_iEconomicMight` goes from 0 to 5). The server runs no UI Lua [C; L: gone with `--no-profiles`] | The EXE's Demographics context does the same behind the load screen [I] (c5h's profile). With the shell attached, the EXE's UI Lua would do it through the proxy | **c5h option** `--no-profiles`: neither host runs UI Lua |
| Header DLC list: c5h 17 entries vs the save's 13 | c5h writes the keyed, non-upgrade packages of its game folder (`host/setup/HHSaveGame.cpp:382-456`). On the toolkit folder that adds "VP Modpack" (`Assets/DLC/VP_MODPACK_5_4_8_NEUTRALS`) and the three "Vibrant Textures" packages (`Assets/DLC/VT`). The server keeps the loaded save's list (section 9). Inputs that c5h wrote on the same folder already carry its list, so only foreign saves differ [C, L] | Not established for a loaded game [I]. The real game leaves VT out (no `<SteamApp>`, section 9), so on the owner's install both readings give the save's 13 | **c5h input**: for the huge save, `--game-dir` = a copy of the toolkit folder without `Assets/DLC/VT` and `Assets/DLC/VP_MODPACK_5_4_8_NEUTRALS` (125 MB, in scratch) |

Control [L] (`tiny-origsrv`): the unchanged server, with the fixed DLL and c5h `--no-profiles`, still shows exactly the
first two rows (count 12 vs 23 with the 88 B, and one byte 2 vs 1). The changed server shows neither (`tiny-2`). With
profiles on, the might values are the only difference left (`tiny-1`). On the huge save with the toolkit folder, the DLC
list is the only difference (`huge-2`: pregame and body identical).

Side effect of the option fix [L]: a new Tiny game played to turn 50 by x86 and x64 with the changed server still gives
identical `stats.db` files (15 tables, 9,257 rows, `pair-tiny50-compare.txt`). A human player's `isOption` answers now
match the EXE's.

### 12.3 Commands (for `tools/d10/run_d10.py`)

Both arms load the input from the **same absolute path**: the pregame stores the load file name, and c5h and
`run_server.py` both pass `Path.resolve()`.

- x86, c5h (working directory `%USERPROFILE%/Documents/civ5-headless`): `cmd /c c5h.cmd run --load SAVE --turns T+1
  --no-save-final --lua-probe tools/i0/save-now.lua --dll X86 --detail summary --run-dir RUN --game-dir GAMEDIR
  --no-profiles`. For a save without mods, add `--no-mods`. For a save with mods, add `--mods-dir MODS --no-addins --db
  civ5-headless/pinned/vp-modpack-5.4.8-cdrift/Civ5DebugDatabase.db` and `--mod <id>:<version>` for each mod in the
  header. The resave is `RUN/saves/AfterLoad.Civ5Save`, and T is the header's turn. GAMEDIR is the toolkit folder for
  c5h-made inputs and the 13-DLC copy for the huge save (a game folder whose DLC rule yields the input's list).
- x64, server: `python server/run_server.py --load SAVE --turns T --run RUN --bin BIN --save-at-start AfterLoad`.
  `--turns T` means no turn is played. The resave is `RUN/AfterLoad.Civ5Save`.
- Compare: `python tools/d10/evidence/2402/xhost.py diff A B`, or `xhost.py resave` to run both arms and the diff.
- Mods: the fork's source-tree folders `(1) Community Patch` (v151) and `(2) Vox Populi` (v17) give a mods registry
  identical to epic 2000's MODS copy in every file and md5 (2,134 `ModFiles` rows; only the evaluated path differs)
  [C]. With the pinned database they only provide the registry and the VFS.

### 12.4 Not verified

- The EXE's own load sequence (the selection after a load, Demographics behind the load screen, the DLC list it writes
  for a loaded game): taken from c5h's reconstruction and from source, not traced.
- Saves with a human player whose `PLAYEROPTION_*` settings matter, other map sizes, saves with D18 against a DLL
  without it, debug builds.
- Standard and huge play with the changed server (only Tiny 50 was compared).

## 14. The map script and every relative path resolve by file name (bug 0100, 2026-11-13)

**Defect [C, L].** `VfsResolve` (`server/src/srv_vfs.cpp`) took a relative path that existed under the game folder
literally and used the index only as a fallback. The pregame's map script `Assets\Maps\Communitu_79a.lua` (spec
`{"map": {"script": "Assets/Maps/Communitu_79a.lua"}}`) therefore loaded the base game's old copy, which calls
`Plot_GetFertility` from VP's `AssignStartingPlots.lua` and fails map generation (one-off 9034, 2026-11-11, quiet
testbed job `20261111-140107-9729`), while c5h loaded VP's `Assets\DLC\VP_MODPACK_5_4_8_NEUTRALS\Mods\(2) Vox
Populi\Mapscripts\Communitu_79a.lua` and played the game. Given the package path instead, the server ran VP's copy but the
two hosts still had different maps from turn 0 (`../06-tooling-and-workflows/quiet-testbed.md` 14.7). Scripts that exist
once (Continents, Pangaea, Fractal) did not show it. `GetEvaluatedMapScriptPath` (`srv_ifaces.cpp`) copies the path, as
c5h's does; it was not the cause and is unchanged.

**The rules compared.**

| Who | Relative path such as `Assets\Maps\X.lua` | Bare name | Absolute path | Source |
|---|---|---|---|---|
| The engine (EXE) | through the VFS with `include` precedence: one file per name, the higher package wins [M in the source] | same | - | `research/sources/civ5-headless/engine-contract.md` 10.3 and the new-game trace ("`LoadFile` resolves the relative path through the VFS (`include` precedence)") |
| c5h | 2. VFS by name (key = file name, lower case, `.lua` dropped) before 3. the literal path under the game folder; its comment: the real game loads the activated mods' `Highlands.lua` for `Assets\Maps\Highlands.lua` | VFS | as it is (re-rooted to `--mods-dir`) | `~/Documents/civ5-headless/host/lua/HHScriptSystem.cpp` `ResolveFile`, `host/setup/HHVfs.cpp` `Key` (read 2026-11-13) [C] |
| c5h's spec | `map.script` must equal a `MapScripts.FileName` or be a unique path suffix of one; the pregame keeps that string and `LoadFile` resolves it | - | - | `python/civ5headless/spec.py` `_find_file` [C]; why a package path is refused there (`SpecError: ... matches 0 entries`) |
| Server before 0100 | literal path if the file exists, else by name | index | as it is, else by name | `srv_vfs.cpp` at 0388c13 |
| **Server since 0100** | **by name through the index first, the literal path only when the index has no such name** (a file outside `Assets`, or in `DLC\Expansion`/`DLC\Tablet`, which the index leaves out) | index | as it is, else by name (unchanged) | `srv_vfs.cpp` |

**Which callers changed, and why all of them.** `VfsResolve` serves `LoadFile` (the map script; the world-builder loader's
`WorldBuilderRandomItems.lua`, a bare name) and `include`. The rule changed for every relative path, not only the map
script, because the knowledge base states the engine's rule for `LoadFile` as a whole (engine-contract 10.3: relative
paths through the VFS, include precedence) and c5h, which matches the real game turn for turn, applies it to every
`LoadFile`. Bare names (all includes seen so far) resolve as before; only a relative path whose name a package also
holds now gets the package's copy. `run_server.py` passes `map.script` unchanged, so a spec may name the script by base
path (as c5h's spec requires) or by package path; both now load the same file.

**Unit test [C, 2026-11-13].** `python server/tests/run_vfs_test.py [--vfs-src FILE] [--out DIR]` compiles
`srv_vfs.cpp` alone (a stand-in `srv_common.h`, clang-cl x64) against a fake game folder with `Communitu_79a.lua` in the
base game, a priority-5 and a priority-10 package, and runs 17 cases (11 positive, 6 negative: a name only in a
left-out package, missing relative/bare/absolute names, empty and null). Unfixed `srv_vfs.cpp` (0388c13): 14 passed, 3
failed, first failure `FAIL relative base path, name in two packages + base name="Assets/Maps/Communitu_79a.lua"
want=vp got=base`; fixed: 17 passed. About 5 s with the vcvars cache. Output kept in
`D:/c5-64bit-work/4000/0100/vfs-test-{unfixed,fixed}.txt`.

**Live check [L, 2026-11-13 02:44-02:46 EST, workstation].** Spec `server/tests/specs/communitu79a-large-5005-6006.json`
(Large, `Assets/Maps/Communitu_79a.lua`, seeds 5005/6006), one turn, AI logging off, toolkit game folder
`VP_MODPACK_5_4_8_NEUTRALS`, default pinned databases. `python tools/drift/run_pair.py --spec SPEC --turns 1 --out OUT
--tag large-communitu --only x86` (c5h, x86 DLL pin `i0ship-bbfacca1`), then `--only x64 --srv-bin` the pin's `bin`
(`x64-76992d23`, server.exe `3a35330a...`, unfixed) and a copy of it with only server.exe replaced by the fixed build
(`D:/c5-64bit-work/4000/0100/build/bin/server.exe`, SHA-256 `4cd69816b804223737c61797c2b68362688ed625d95e69f29f7e3ecde052bdfb`,
built 2026-11-13 02:44 from this branch with `--deps` of 9036's pin build; DLL `fa75f483...` in both), each through
`quietlock.py run --who 4000`; then `python server/tests/check_map_script_pair.py --x64-run OUT/large-communitu-x64
--x86-run OUT/large-communitu-x86`. Results (`D:/c5-64bit-work/4000/0100/checks.txt`, `compare-{fixed,unfixed}.txt`):
- c5h loaded `Assets\DLC\VP_MODPACK_5_4_8_NEUTRALS\Mods\(2) Vox Populi\Mapscripts\Communitu_79a.lua` (`host-report.json`).
- Unfixed server: `LoadFile("Assets\Maps\Communitu_79a.lua") -> <game>\Assets\Maps\Communitu_79a.lua`, then
  `CallFunction error: Assets\Maps\Communitu_79a.lua:547: attempt to call method 'Plot_GetFertility' (a nil value)`,
  run_server exit 2; checker FAILED (checks 2-5).
- Fixed server: `LoadFile` -> VP's copy, the same file as c5h's; exit 0; `MapUnitsState` turn 0 (30 starting units with
  their plots) and `MapPlotsState` turns 0-1 (191 rows) equal; `server/tools/compare_stats.py` on the two stats.db:
  IDENTICAL in every table (302 rows). Same map on both hosts.
- `MapPlotsState` logs only changed plots: turn 0 is one sentinel row for any map (the unfixed run, which generated no
  map, has the same row), so it is no map comparison by itself; the checker uses the starting units of turn 0.
Not verified: the game played past turn 1 in the server (the 9034 pair rerun is quiet-testbed.md 14.8 item 3).

## 15. Remote mode: a failure before the attach is reported and the server exits (bug 0128, issue 3309, 2026-11-13)

**Defect [L, C code].** In remote mode (section 12) `RemoteMain` (`server/src/remote/srv_remote_main.cpp`) loads the
allow-list, Lua, the database layer and the localization, then attaches to the proxy's section, and only then calls
`SrvRemote::Init` (`srv_rt.cpp`), which initialises the critical sections of the call counters (`s_csCount`), the
unserved-method table (`s_csUnserved`) and the stream sessions. Every failure before that point ends in
`SrvRemote::ReportAndExit(1, ...)`, whose `WriteReport` called `UnservedCount()` (enters `s_csUnserved`), `ReportCounts`
and `WriteCallTables` (enter `s_csCount`). On a zeroed `CRITICAL_SECTION` that faults: server.log shows `EXCEPTION
0xC0000005 in remote mode at ntdll.dll+0x1a12d (write of 0x24)` [L]. The unhandled-exception filter then called
`ReportAndExit(2, ...)`, which sees the exit already in progress and sleeps forever (it waits for "the other thread"),
so the server never exited and wrote no report, and the proxy waited out its attach timeout (60 s; one-off 9045 met
it as 42 of 55 `test_proxy_rt` failures after 0123 made `loc_db` default to the game's database, whose fake game folder
has no `Locale/icudt44l.dat`). The same held for every pre-attach failure, not only the localization.

**Fix.** `srv_remote_main.cpp`: a flag set right after `SrvRemote::Init`; before it, `WriteReport` writes the report
without the Init-owned parts (no unserved count, no `ReportCounts`, no `proxy-calls.tsv` / `proxy-calls-per-turn.tsv`)
and says so in the line `report: written before the attach (SrvRemote::Init did not run): no call counts, no call
tables`. Second, the filter: an exception on the thread that is already inside `ReportAndExit` ends the process at once
with exit 2 and the line `remote: LOUD: an exception while writing the report; exit code 2 without the report`, so a
future fault in the report can no longer hang the server. Nothing after the attach changed.

**Test [L, 2026-11-13 11:50-11:54 EST].** `python server/tests/run_preinit_report_test.py --bin <build>/bin --out DIR`
(started through `quietlock.py run`) runs `server.exe --remote` without a proxy, with a server.cfg that fails at each
pre-attach point: `loc_icu` (loc_db an SQLite file, ICU data missing: 0128's own case), `loc_db` (missing), `lua`
(lua_dll missing), `allow` (unexpected_allow missing), `attach` (no section; connect_timeout_ms 1500). Per case it
checks exit code 1 within 30 s, `result: FAILED: <reason>` and the "before the attach" line in server-report.txt,
`remote: exit code 1 (` and no exception line in server.log, and no proxy-calls.tsv.
- Unfixed (team-3300 wave-2 build `D:/c5-64bit-work/3300/w6/b-b1`, server.exe SHA-256 4461958a...a874): **0 of 5**;
  every case faulted (the line above, 0.05-1.5 s after the start), hung, was killed at 30 s, and wrote no report.
- Fixed (build `D:/c5-64bit-work/3300/w9/b1`, the sources of commit e126aba; its build id says b0d001f dirty because the build started just before that commit; DLL pin 76992d235 from 9036's
  `src-76992d23` and `deps`, server.exe SHA-256 faacf2b9...b172): **5 of 5**, exit 1 in 0.2-1.8 s, e.g. `result:
  FAILED: localization: Localization::Initialize failed (ICU data ...\Locale\icudt44l.dat, language en_US)`.
Outputs: `D:/c5-64bit-work/3300/w9/preinit-{control,fixed}.txt` and the run folders beside them (not committed).
The proxy side of 0128 (the test's fake game folder, `test_proxy_rt.py`) is one-off 9045's. The proxy notices a server
that exits before it attaches (`proxy_rt.cpp`: "boot FAILED: the server exited with code ... before it attached"), so
with the fix the 60 s wait becomes the server's own start-up time [I: not run through the proxy here].

## 16. Remote mode: the server's RETURN ring releases large payloads (issue 0119, 2026-11-13)

**Defect [C code, 2026-11-13].** `KeepReturn` (`server/src/remote/srv_rt.cpp`, called by `SrvRt::End` for every call the
server makes to the proxy that returns Ok) copies the RETURN payload out of the channel's data area into the next of 64
per-thread `std::vector<uint8_t>` slots (the payload must survive a nested call made while it is decoded). It did
`b.assign(payload)`, and `assign` never gives capacity back: a slot that once held a large RETURN kept that capacity for
the life of the thread, and a slot that grew by a little grew to 1.5 times its old capacity (MSVC growth). The 64 slots
were a `new[]` array that was never freed when the thread ended. The same pattern as the proxy's ring before issue 9041
(`proxy-design.md` section 18.7). It is the server's own 64-bit memory, not the EXE's address space. Which RETURNs the
server receives that are large is not measured [I]: they are engine answers and `kRtE_StreamRead` chunks (a pull
session fetches exactly what the DLL reads, `PullStream::Ensure`), so the huge-save pattern of the unit test below is the
proxy's pattern, used as a stress case, not a measurement of the server.

**Fix.** `KeepReturn` applies the rule of `ProxyLogic::ReturnRing` (`proxy/src/proxy_rt_logic.h`; not linked into the
server, which does not build the proxy's logic file): a slot whose buffer is above 64 KB is released before it is reused,
and a payload above 64 KB gets a buffer of exactly its size. The slots are a function-local `thread_local` array of 64
vectors, destroyed when the thread ends. A payload stays valid for the next 63 calls of its thread, as before.

**Unit test [C, offline, 2026-11-13].** `python -I server/tests/run_rt_ring_test.py [--rt-src FILE | --rev REV] [--out
DIR]` (about 10 s; started through `quietlock.py run`) copies `KeepReturn` out of `srv_rt.cpp` (from its signature line to
the first lone `}`), compiles it with `server/tests/test_rt_ring.cpp` and `ipc/src/marshal.cpp` (the real
`vpipc::Reader`), clang-cl x64 /O2, and counts the live bytes of a replaced global `operator new`/`delete`. Each scenario
runs on a new thread (a fresh ring); the counter is read again after the thread has ended. Results:

| Check | Fixed (this branch) | Unfixed (`--rev b1d9198f`) |
|---|---|---|
| one 12,662,545-byte RETURN (the huge save's map body), then 64 small: held bytes at most 64 x 64 KB | 0.001 MiB | **12.078 MiB** |
| 20 AI turns of the huge-save RETURN pattern (proxy unit test `RingSim`), then 64 small: at most 64 x 64 KB | 1.152 MiB | **476.8 MiB** |
| peak during the 20 turns below 64 MB | 13.4 MiB | **476.8 MiB** |
| a slot that held 4 MiB takes a 5 MiB payload: buffer of exactly 5 MiB; released when the slot is reused | 5,242,880, then 1,000 B held | **6,291,456** (1.5x), 6,293,939 B held |
| bytes left allocated after the thread ended (scenario 1 / scenario 2) | 0 / 0 | **12,664,836 / 499,955,415** |
| every copy intact for the next 63 calls; reader on the copy, length unchanged; empty payload gives NULL | pass | pass |
| total | **10 pass, 0 fail (exit 0)** | **3 pass, 7 fail (exit 1)** |

Build and suites [C, 2026-11-13 21:03-21:07 EST]: `server/build_server.py --src D:/c5-64bit-work/9045/src-x64f --deps
D:/c5-64bit-work/9045/bF/deps --out D:/c5-64bit-work/0119/b1 --config release --offline` (D96 pins) OK, server and proxy;
on that build `proxy/tools/test_proxy_rt.py` 79/79 (unit 76/76, shell unit 152/152; its loader cases load and unload the
proxy, so they pass through the new `DLL_THREAD_DETACH`/`DLL_PROCESS_DETACH` code), `run_vfs_test.py` 17/17,
`run_power_test.py --server-exe` OK. Not run: a game or a live server session with the fix [I: no live measurement of the
server's memory].

`proxy_local.cpp` (same issue): the per-thread `ThreadLocal` (the local-wrapper free lists, the thread's own wrappers,
the canonical-handle cache) was never freed when an EXE thread ended (`proxy-design.md` 18.7, "Not changed"). Now
`ProxyLocal::FreeThread()` deletes it on `DLL_THREAD_DETACH` and on the unloading thread at `DLL_PROCESS_DETACH`, after
`FreeReturnRing` and `FreeThreadState`. No behaviour changes: no other thread can reach a thread's `ThreadLocal`; the
pooled wrappers in its free lists stay registered in `g_local` as before (wrappers are never freed); a wrapper the ended
thread still held is released, if ever, on another thread, which takes the foreign-release path with or without this.
Not measured live [I]: the size this saves per ended thread (maps of a few entries).


## 17. A load recalculates the landmasses: the EXE's body reader, the server and c5h (issue 0452, 2026-11-16)

Found by ticket 4655 (epic 0437, branch `epic-0437-turn-study`, `research/08-performance/turn-time-study.md` there,
section "Why the headless hosts and the clients diverge"): the plots' water flags (`CvPlot::m_bIsAdjacentToLand`,
`m_bIsLake`, `m_bIsFreshwater`) are not in the save; `CvMap::recalculateLandmasses` (CvMap.cpp at 26234371e) starts with
`updateWaterFlags` on every plot; the EXE calls `ICvMap1::RecalculateLandmasses()` once per load, and neither headless
host did. Readers with the default `bUseCachedValue = true` then read false everywhere, and the game diverged from the
client's at turn T's first AI moves. New games are not affected (map generation runs `recalculateAreas`) [C].

### 17.1 Where the EXE makes the call [C, disassembly of the DX11 EXE, 2026-11-16]

The EXE's save-body reader (one function, DX11 build TimeDateStamp 0x546CD0A8, at 0x71BFE0) calls, in this order:
`ICvGame1::Read` (vtable +0x12C), `ICvMap1::Read` (+0x44), `ICvTeam1::Read` (+0x40) for teams 0-63, `ICvPlayer1::Read`
(+0xBC) for players 0-63, **`ICvMap1::RecalculateLandmasses` (+0x40 on the map)**, `ICvGame1::ReadSupportingClassData`
(+0x134; taken when a version value of the body is at least 2, or is 1 with a flag set; otherwise a second
`ReadSupportingClassData` from another stream follows below), `ICvMap1::Validate` (+0x4C), then
`ICvGame1::LogGameState(true)` (+0xD8). Slots from `proxy/model/interfaces.json` (`slot.x86`). The map object of the
`Read` and of the `RecalculateLandmasses` call is the same one; `Validate` is called on a map pointer fetched again.
This matches the counts of 0438's S4 run (c5h-b `Logs/VP64/run/20261116-165806-31924-1/proxy-calls.tsv`: one call each of
`RecalculateLandmasses`, `Validate`, `LogGameState`). Method: `llvm-objdump -d` of the analysed copy
(`%USERPROFILE%/tools/ghidra-projects/bin/CivilizationV_DX11.exe`, never the installed EXE), windows where the four vtable
offsets appear together (one hit). Nothing of the listing is kept (D83).

`LogGameState(true)` writes the load-time statistics rows (MapPlotsState, MapUnitsState, WorldStateLog, civ_turn_era at
turn T): the reason a headless run's turn-T rows are missing against a client's (4655). `Validate`, `LogGameState`,
`InitScoreCalculation`, `SetFinalInitialized` and `SetBusyUnitUpdatesRemaining` stay unmade by both hosts; they did
not change identity on these saves (4655; below).

### 17.2 The change

- **Server, direct mode** (`server/src/srv_save.cpp` `LoadParts`): `GetMap()->RecalculateLandmasses()` after the 64
  player reads and before `ReadSupportingClassData`, as the EXE. Remote mode (S4, the product) never runs `LoadParts`:
  the EXE makes its own call through the proxy.
- **c5h** (MC #3279): one line in `host/setup/HHSaveGame.cpp` at the same point (`HH_STEP("Map.RecalculateLandmasses()",
  ...)`) and the load steps in its `docs/saves.md`; branch `fix-recalculate-landmasses-after-load` (60716ff, on 00ce9f6,
  the source of the in-use build) in `%USERPROFILE%/Documents/civ5-headless` and on the fork only. Built with the
  in-use toolchain (VC9) into a new folder beside the in-use one:
  `%USERPROFILE%/Documents/civ5-headless/out/Release/20261116-0452-landmasses/civ5headless.exe`, SHA-256
  `bb8d35426b1f9b7a1bcf9e662a3175d366b42bc83fdbdbc69e0d5c5d976165f7`. `out/latest.txt` still names the in-use build
  `20261027-120431` (`76237943...F361`); the switch is the MC's (17.5). Until then a run picks the fixed host with
  `c5h run --exe <that path>`.
- **Fallback for builds without the call** (old server builds, the in-use c5h): pass 4655's probe
  (`perf/evidence/4655/probe-waterfix.lua` on branch `epic-0437-turn-study`: `Plot:IsAdjacentToLand(false)` on every
  plot, which runs `updateWaterFlags`) as `--lua-probe` to `server/run_server.py` or c5h; it does not redo the landmass
  ids.

### 17.3 Results [L, 2026-11-16 23:35-00:10 EST, workstation]

Inputs: 0438's scenario saves `TS0438-M-T150` (Standard Communitu, `98fc454a...`) and `TS0438-H-T300` (Huge Continental
Drift, `308a96bb...`) from `F:/c5-64bit-work/0438/saves/`; the client database of 0438
(`F:/c5-64bit-work/0438/clientdb/stats-on/Civ5DebugDatabase.db`), the toolkit game folder, AI logging off. Server: the
x64 pin's layout `x64-04b1211b-pfdee656` with this ticket's server.exe (`fc68b75b...`, repository a91e0c3b3, release,
build `F:/c5-64bit-work/0452/layout-new`) and its proxy (`9afb4f30...`); c5h: the fixed exe above with i0-ship
`i0ship-26234371` (`f92881a3...`), `--no-addins --no-profiles`. References: 4650's windowed runs (F:/c5-64bit-work/4650/runs)
`S2i-M-1` (stock EXE, i0-ship instance-aware, 150 -> 175), `S4-M-1` (the patch, pin layout, 150 -> 175), `S2i-H-1` and
`S4-H-1` (300 -> 310). Comparison: `tools/d10/statscmp.py --from-turn T+1 --expect-turns T END` (the turn-T rows are
the client's `LogGameState(true)` at the load, 17.1, which neither host makes). Run folders and reports:
`F:/c5-64bit-work/0452/runs/`, `F:/c5-64bit-work/0452/cmp/`.

| Headless run (no probe) | against | result |
|---|---|---|
| server new, M 150 -> 175 (1.39 s/turn) | S2i-M-1 (windowed, x86) | IDENTICAL, 15 tables, 87,956 rows |
| server new, M 150 -> 175 | S4-M-1 (windowed, the patch) | IDENTICAL, 87,956 rows |
| server new, H 300 -> 310 | S2i-H-1 / S4-H-1 | IDENTICAL, 14 tables, 210,707 rows (each) |
| c5h fixed, M 150 -> 175 | S2i-M-1 | IDENTICAL, 87,956 rows |
| c5h fixed, H 300 -> 310 | S2i-H-1 | IDENTICAL, 210,707 rows |
| c5h fixed, M / H | server new, M / H, **from turn T** | IDENTICAL, 89,290 / 224,383 rows (headless = headless including the load turn) |

Before the change (4655): the same headless runs differed from the clients at turn T's 11th unit move.

Cached water flags at the arm (`server/tests/load/run_load_water_test.py`, read without recomputing): server new M
712 / 15 / 392 (adjacent to land / lake / fresh water, of 4,187 plots), H 1,907 / 62 / 796 (12,320 plots): the
client's counts (4655); the pin's server.exe (`5b254430...`) M 0 / 0 / 0.

**A load-then-save changes in the map section** [L]: the server loads M and saves before any turn
(`--save-at-start`): new and pin bodies (21,495,002 B each) differ in 7 bytes in 5 regions (body offsets 6,748,499,
6,838,527, 7,018,185, 7,063,034, 7,152,157). At those 5 offsets the save's own body (written by the client) equals the
pin's resave, not the new one. So the recalculation changes saved map values (the landmass part of the call, which
4655's probe did not do: the ids or counts it renumbers [I]). Not verified: whether the EXE's own load-then-save shows the
same 5 regions (a client resave of M would tell); play is unaffected over 25 / 10 turns (the table). Consequence: a
writer-identity test of a loaded save (D10 part 1) passes only when both hosts make the call or neither does.

**The product path is unchanged (parity pair)** [L, 23:48-23:57 EST]: S4 (the stock EXE on instance c5h-b, the proxy
and server.exe remote mode) with this ticket's layout (server `fc68b75b...`, proxy `9afb4f30...`, the pin's x64 DLL
`29f58e17...`; `provision.py set-proxy`, removed again with `--original`, `verify --quick` rc 0), 4650's recipe
(`perf/turnstudy/premises/clientrun.py channel --stats`, cp,vp,eui, M 150 -> 175, no dialog), against 4650's `S4-M-1`
(pin layout, server `5b254430...`, proxy `75c40cec...`): **IDENTICAL from turn 150 on, 15 tables, 90,457 rows**, the load
turn's rows included; and equally against `S2i-M-1`. Remote mode never runs the changed code (17.2); this shows it.

Suites (2026-11-17 00:07, `server/evidence/0452/suites-summary.txt`): `server/tests/load/run_load_water_test.py` new M
and H pass with the client's counts, the pin's server.exe fails it (exit 1, the negative case), a missing bin exits 2;
vfs, rt-ring, preinit, stdout, power, crashdump plain and ASan, player limits plain and ASan, feed plain and ASan, remote
feed plain and ASan: all pass. Not under ASan: `srv_save.cpp` itself (server.exe has no ASan build; the call is one DLL
call on objects the load already uses).

### 17.4 Which earlier headless results this touches (for the MC) [C for which runs load a save; I for the effect]

Every headless run that **loads a save and plays turns** (server direct mode `--load` / `load_save`, c5h `run --load`
or `loadgame`) played without the water flags until something refreshed a plot (readers with `bUseCachedValue =
false` refresh single plots). New games (map generation) and load-then-save without a turn are not affected in play;
a load-then-save does change in 5 regions of the map section (17.3). Both hosts lacked the call alike, so headless x86
= x64 identity results stay true as identity statements; the games were not the player's game from that save.

- **D10 save tests (`tools/d10/run_d10.py`)**: the huge game (350 -> 400 from `E2000-HUGE_0350`) and every continuation
  of an early save (tiny 25 -> 100, standard 50 -> 200, huge 375 -> 400). **Re-run** after the switch (17.5). Until
  both hosts switch together, a new server against the in-use c5h fails the continuations and the huge game (one plays
  with the flags, one without), and writer identity of loaded inputs (17.3's 5 regions).
- **Turn-time baselines and testbed series on the huge save**: `perf/turnbench` `--game huge` (350 -> 355), the
  testbed's `hostruns.py` / `headless_series.py` / `perf/capacity` on `TB-HUGE_0350`, the ledger's backfilled
  headless-x64 (42) and headless-x86 (78) runs (moved to `superseded/d151/` by 9071; `metrics-ledger.md` 8). A/B
  verdicts inside one series stay valid (both arms the same host); absolute huge-save numbers and their history in
  `docs/briefs/PERFORMANCE.md` describe the flagless game. **Re-take** the huge reference series after the switch.
  `standard` and `tiny` (new games) are not affected.
- **The x86/x64 drift on the huge save** (`tools/drift/run_huge.py`; section 10's first difference at turn 354):
  both hosts flagless; **re-run** if the drift numbers are used again.
- **Saves made by headless play from a loaded save**: 9073's stress save `TSstd-deity-T200` (played in 25-turn
  segments, each from the previous segment's save; `metrics-ledger.md` 8.4) and the superseded 43-player Earth TSL t400
  (8.2). Their histories after turn 25 (9073) / 0 (Earth TSL) were played mostly without water flags; a client that
  loads them recalculates, so the acceptance turns played from them are the player's game from that save. Remaking
  them is the MC's call (not needed for a stress input). The 0438 scenario saves (`TS0438-M-T150`, `TS0438-H-T300`)
  were new games and are not affected.
- **Epic 0437's S1/S3 arms** (the turn-time study): already traced by 4655; with the fixed hosts S1/S3 play the
  clients' game without the probe (17.3).
- Not affected: new-game runs of both hosts (`turnbench` standard/tiny, `run_pair.py` from specs, D10 direct new-game
  plays), `tools/i0/roundtrip.py` load-then-save identity between two DLLs in the same host.

### 17.5 Switching c5h (the MC's step at the merge) [C, grep of main at 41aff1983, 2026-11-16]

No tool passes c5h an `--exe`; the host is chosen in two places:
- **`%USERPROFILE%/Documents/civ5-headless/out/latest.txt`** (c5h's `config.find_exe`; today
  `...\out\Release\20261027-120431`): every workstation c5h run reads it: `tools/d10/run_d10.py`,
  `tools/drift/run_huge.py`, `tools/drift/run_pair.py`, `tools/i0/ab.py`, `tools/i0/roundtrip.py`,
  `perf/turnbench/turnbench.py`, `tools/release/stages/testdata.py` (snapshot and database build through `c5h.cmd`),
  `tools/release/stages/wholegames.py` (`c5h_exe()` reads the same file and hands the exe to the testbed job as
  `TESTBED_C5H_EXE`). Switch: write `%USERPROFILE%\Documents\civ5-headless\out\Release\20261116-0452-landmasses` into it
  (and, if wanted, check out the branch in the checkout; the exe folder does not depend on it).
- **`tools/testbed/bases.json`** (the `civ5-headless` base, `"map": {"out/Release/20261027-120431/civ5headless.exe":
  "bin/civ5headless.exe"}`): the exe the test machines get as `<base>/bin/civ5headless.exe`, used by
  `tools/testbed/jobs/hostruns.py` and `longgames.py`. Switch: the map's source path, then the base pushed again to oldpc
  and the laptop by the testbed's base sync.

## 18. A refused file create made a load ask for 115 GB; the run-folder check and the memory cap (ticket 0488, 2026-11-17)

**The incident** [L, lead-0437 #3791]: on 2026-11-17 05:34-05:38 EST a headless S3-on-H run of ticket 4664 on the
workstation (server.exe of 0452's layout, the pin's x64 DLL `29f58e17...`, save TS0438-H-T300) grew to about 131 GB
private and 37.8 GB working set in the load phase and ended after 230 s in a C++ exception. Its `server.cfg` had mixed
separators (`run_dir=C:/c5-64bit-work/4664/fc/work\host-r01-p1-S3`, from forward-slash `TESTBED_*` paths); the same load
with backslash paths takes 0.5 s. The machine recovered (commit 82.5 GB free of 127.2 GB at 05:42).

### 18.1 The chain [C, source of the server and of fork 04b1211b8, the incident's server.log, the pin's PDB]

1. **The run-folder check refused the create.** `SrvFile::InsideRun` (srv_ifaces.cpp before 0488) put only the file
   through `GetFullPathNameW`, which turns every `/` into `\`, and compared it with `_wcsnicmp` against `run_dir` as
   written. `C:\c5-64bit-work\...` never equals `C:/c5-64bit-work/...`, so every file inside a `/` run folder was
   refused. server.log: `FIFileSystem::Create(L"C:/c5-64bit-work/4664/fc/work\host-r01-p1-S3\cache\Civ5SavedGameDatabase.db")
   refused or failed (only files inside the run folder)`.
2. **The DLL went on.** `CvGame::readSaveGameDB` (CvGame.cpp:11110-11145) reads the database's u32 size, and only if
   `FFILESYSTEM.Create(..., modeWrite)` returns a file does it read the `size` bytes that follow; on NULL it asserts
   ("Cannot open Civ5SavedGameDatabase.db for write! Does something have this opened?", `CvAssert.log`) and returns with
   the database still in the stream. It is the DLL's only `FFILESYSTEM.Create` call.
3. **The map read the SQLite header as its size.** The server's load reads `Map::Read` from the same stream right after
   `Game::Read` (srv_save.cpp `LoadParts`). `CvMap::Serialize` (CvMap.cpp:1776-1800) reads `m_iGridWidth` and
   `m_iGridHeight` first: the bytes `SQLi` and `te f` of "SQLite format 3\0", i.e. 1,766,609,235 and 1,713,399,156;
   their product as a 32-bit int is **252,352,668 plots**.
4. **InitPlots asked for 115 GB.** `CvMap::InitPlots` (CvMap.cpp:597ff) does `FNEW(CvPlot[iNumPlots])` first;
   `sizeof(CvPlot)` is 456 B (llvm-pdbutil on the pin's PDB), so **115,072,816,608 B (115.1 GB)**. The workstation's
   commit limit (127.2 GB) let it through; the constructors then touched it plot by plot (working set to 37.8 GB, the
   rest paged: the 230 s) [I for the timing]. The next allocations follow: `NUM_YIELD_TYPES * iNumPlots` bytes, then
   `uint8[MAX_TEAMS * iNumPlots]` with 64 x 252,352,668 overflowing int to -1,029,298,432, which `new[]` cannot satisfy:
   the bad_alloc. The incident's frames symbolized with the pin's PDB: `__scrt_throw_std_bad_alloc` <- `operator new` <-
   `CvMap::InitPlots` (CvMap.cpp:609 of the build tree, the MAX_TEAMS array) <- `CvMap::Serialize` <- `CvMap::Read` <-
   `CvDllMap::Read`. The reported 131 GB against about 118 GB computed here is not explained [I: measured as a
   different counter].

The same chain follows from any failed create in a load (a locked or unwritable cache folder), not only from separators.
Possible upstream hardening, out of scope here (MC #3809): the DLL could fail loud when `readSaveGameDB` cannot write
the database (skip its bytes, or stop the load), and `CvMap::Serialize` could refuse implausible dimensions.

### 18.2 The fix

- **Normalised comparison** (`runfolder::Normalise` / `Inside`, the block "0488 RUN FOLDER" of srv_ifaces.cpp): both the
  file and each root go through `GetFullPathNameW` (separators, `.`/`..`, repeated separators), then `GetLongPathNameW`
  on the longest existing prefix (8.3 short names; a file not yet created keeps its own last parts), trailing
  separators removed, and are compared without case (`CompareStringOrdinal`, as the file system). Inside means the root
  is a whole-component prefix: `run` does not contain `runner\x`, the root itself is not inside.
- **A refused or failed write create is fatal** (srv_ifaces.cpp `CreateFailed`): the reason (refused: not inside the run
  folder nor the cache folder; failed: the `CreateFileW` error) goes to server.log as a LOUD line and is kept. Headless:
  `LoadParts` checks it right after `Game::Read`, before `Map::Read`, and the load fails (server-report.txt `load:
  FIFileSystem::Create("...Civ5SavedGameDatabase.db") failed: CreateFileW error 5; ... the load stops here (ticket
  0488)`, `FAILED: the save could not be read...`, exit 2). Remote mode: the hook ends the server with
  `SrvRemote::ReportAndExit(1, why)` inside the create, as the 4253 boot guard does: the proxy's failed call takes the
  D118/D119 path. A failed read-mode open stays an answer (no caller in the DLL today). [C]

### 18.3 The memory cap for headless runs (`tools/harness/jobcap.py`)

Every headless server.exe our tools start runs in a Windows job object with `JOB_OBJECT_LIMIT_PROCESS_MEMORY`: default
**16 GB per process**, else `C5_JOBCAP_GB` (GB; 0 = no cap, with a line), or the starter's own option. The child starts
suspended, joins the job, then runs (never a moment uncapped; if it cannot join it is ended before it ran and the start
fails). Children of the command join the job too. At the cap every further commit fails (bad_alloc), Windows posts
`JOB_OBJECT_MSG_PROCESS_MEMORY_LIMIT`, and jobcap gives the process 10 s to end by itself (server.exe writes its report
and exits 2), then ends it with exit 0xC0000017 (STATUS_NO_MEMORY). A game EXE (`CivilizationV*`) is never ended by it
(AGENTS.md 4): its allocations fail at the cap and the event is logged. Use: `python -I tools/harness/jobcap.py
[--cap-gb N] [--grace S] -- COMMAND`, or `jobcap.popen` / `jobcap.run` (Python 3.8, standard library only; loaded by path).

Starters changed (2026-11-17): `server/run_server.py` (`--mem-cap-gb`; every direct run, and so
`server/tests/load/run_load_water_test.py`), `tools/testbed/jobs/hostruns.py` (opts `mem_cap_gb`; the x64 server and
c5h; the record's `memCap`). Not changed here, named for their owners: `perf/turnstudy/runner/headlessarm.py` (0437's,
on its branch: `subprocess.Popen(cmd, ...)` -> `jobcap.popen(cmd, None, ...)`), `proxy/tools/hutest/build_hutest.py`
(0463's: the `hutest_host.exe` run under `jobcap.run`; the proxy's remote server.exe is its child and joins the job).
A cross-reference line in `research/06-tooling-and-workflows/run-and-drive-the-game.md` follows when 0486 has merged.

### 18.4 Results [L, 2026-11-17 06:04-06:09 EST, workstation; server.exe of this branch `d791f34b...` with the pin's DLL `29f58e17...`, save TS0438-M-T150, one turn]

`python -I server/tests/runfolder/run_runfolder_test.py` (evidence `server/evidence/0488/`):

| Case | Server | Result |
|---|---|---|
| unit, clang-cl and MSVC ASan | the block | 28 cases each: mixed separators both ways and the incident's exact form, trailing and repeated separators, case, dots, a new file, 8.3 names both ways accepted; a `runner` sibling, `..` out, the root itself, another folder, empty and NULL refused; no ASan report; the canary caught |
| L1 `run_dir` and save with `/` | fixed | exit 0, passed, 13.9 s, the database written, no create line |
| L1s `run_dir` 8.3 and lower case | fixed | exit 0, passed |
| L2 the create fails (a folder named `Civ5SavedGameDatabase.db`) | fixed | exit 2 in 13.0 s, the report names the create and "the load stops here", no exception, peak working set 158 MB, job peak commit 174 MB |
| L3 `run_dir` with `/`, cap 4 GB | pin (before) | the create refused, the DLL's assert, `new CvPlot[...]` refused at once by the cap (`CvMap::InitPlots`, CvMap.cpp:600), exit 2 in 12.1 s, job peak commit 174 MB: the incident reproduced and held |

`tools/harness/tests/test_jobcap.py`: 9 passed (a child past a 256 MB cap is ended with 0xC0000017 after the grace, one
that ends itself keeps its code, a grandchild is capped, cap 0, the variable, a child that cannot join never runs, the
command line).

**Not verified:** the remote-mode hook live (built, not exercised: no remote load with a refused create was run); the
L3 reproduction used the M save (the H save of the incident fails in the same place: the dimensions come from the
SQLite header, not the save).

## 19. Remote mode: an EXE crash that ends with exit code 255 is proven by the proxy's crash record (ticket 0519, 2026-11-17, account B)

The EXE-crash report of ticket 0418 (`error-report-exe-crash.md`) decides on the EXE's exit code alone. On a machine
where Windows Error Reporting shows its "has stopped working" box, a crashed EXE stays alive and frozen until the
player presses "Close program", and then ends with **exit code 255** (0x000000FF), which `IsCrashCode` calls "not a
crash code": no report and no popup, although the proxy's chained filter (0419) had already written
`<run>\exe-crash.txt` (found by 0515 on the laptop, `research/02-exe-internals/crashes-huge-load.md` 8.1 and 8.4).

### 19.1 What the server does now (as built, `server/src/remote/srv_exe_crash.cpp` Work()) [C]

- An exit code that is a crash code: unchanged (0418).
- Any other exit code: the server reads `<run>\exe-crash.txt` (the run folder `SrvRunDir()`, the folder the proxy's
  filter writes into and the report already copies from). The record is **proof of a crash** when all of these hold:
  - its `process:` line is a decimal pid equal to the EXE's pid (the pid the server attached to);
  - its last-write time is not earlier than the EXE's creation time (`GetProcessTimes` on the handle kept since the
    attach). A record of an earlier EXE that had the same pid, or of another EXE, is "a stale record";
  - the exit code is **not 0**. Exit code 0 is the game's own clean end; a record with it means an exception the
    process survived (a filter returned "continue"), not a crash. This is logged and not reported.
- With proof, the report is the 0418 report (same folder, same helper start, same switch `exe_crash_report` /
  vpproxy.ini `pack=1`), with these differences:
  - `[failure]` `code:` is the record's exception code and name, read from its `code: 0x<hex> <name>` line; when that
    line is missing, from its first line `exception 0x<hex> <name> at ...`; when neither has a code, the exit code with
    the name "(the crash record names no exception code)".
  - Two lines follow it: `exit code: the EXE ended with 0x000000FF (255), not an exception code (after a crash, Windows
    Error Reporting's "has stopped working" box ends the EXE so when the player presses "Close program")` and
    `proof of the crash: the proxy's crash record: exe-crash.txt names this EXE (process <pid>), written <time> (local
    time, <s> s after the EXE started) (ticket 0519)`.
  - `[exe]` says `exit code: 0x000000FF (255; not an exception code: the crash is proven by the proxy's crash record,
    see [failure])`.
  - The clause returned to `ReportAndExit` (server-report.txt's `result:`) is `the EXE ended with exit code 0x000000FF
    (255) after a crash its proxy recorded: exception code 0xC0000005 (EXCEPTION_ACCESS_VIOLATION)`.
  - server.log: `remote: the EXE (pid N) ended with exit code 0x000000FF (255): not a crash code, but the proxy's crash
    record proves a crash: 0xC0000005 EXCEPTION_ACCESS_VIOLATION (<why>; ticket 0519)`, then the 0418 LOUD line.
- Without proof the old line stays, with the reason added: `...: not a crash code; no exe-crash report (ticket 0418;
  <why>; ticket 0519)`, where `<why>` is one of "no exe-crash.txt (the proxy's crash record) in the run folder",
  "exe-crash.txt names process N, not this EXE (pid M): a stale record, not taken as proof", "... was written <t>,
  before this EXE started <t>: a stale record ...", "exe-crash.txt has no "process:" line with a pid ...", or the
  proof followed by ", but exit code 0 is the game's own clean end".
- The record is read with the report's own capped reader (256 KB); every text from it is scrubbed (the report's
  privacy rule) and the code name is cut at 80 printable characters.

### 19.2 The optional "peer hung" trigger: not taken (decision of this ticket) [C for the code, I for the cost]

The ticket left open a second trigger: on vpipc's "peer hung" event (no heartbeat for 5 s, which is what the server sees
while WER's box holds the EXE frozen), write the report and start the popup at once when a record of the peer exists, so
the player would see the patch's popup beside Windows' box. Not taken, because:
- The player already gets the patch's popup: after "Close program" the EXE ends, the channel fails and Work() now
  reports. What the hung trigger would add is the popup some seconds to minutes earlier, beside a box that already says
  the game stopped working.
- A report written while the EXE is still alive is less complete: the run's logs (vpproxy.log, the DLL's logs inside
  the server) can still grow, and the report's times would read "still running".
- It needs state shared between the vpipc event thread and the exiting thread (one report per session, the EXE's end
  after the hung report must not write a second), in `srv_remote_main.cpp`, outside this ticket's files; the "peer hung"
  event is also raised by long legitimate stalls (0515's huge loads logged it), where only the record keeps it quiet.
- WER's box itself is not the patch's to decide; on machines without it (the workstation and oldpc, 8.1) the EXE ends at
  once and the hung trigger would never fire.
If a later ticket wants the earlier popup, the guard is ready: the same `RecordProvesCrash` check, plus a once-flag that
Work() reads.

### 19.3 Tests [L offline, 2026-11-17, workstation]

`server/tests/remote/test_exe_crash_report.py` (0418's suite) gained 11 unit cases and 3 end-to-end cases. In the unit
cases the child "EXE" runs 4 s; once the peer prints its pid, the test (standing in for the proxy) writes the record in
the proxy's format (`proxy_crash_filter.cpp` FormatRecord's lines, CRLF) into the run folder:

| Case | Exit | Record | Result checked |
|---|---|---|---|
| rec-255 | 255 | this pid | one report, `code: 0xC0000005 EXCEPTION_ACCESS_VIOLATION`, the exit-code and proof lines, `[exe]` exit code 255, the record copied and quoted, nothing unscrubbed, the helper once with `--options`, the three service threads return the clause |
| norec-255 | 255 | none | no report, no helper, "no exe-crash.txt" |
| stale-pid | 255 | pid + 4 | none, "not this EXE (pid" |
| stale-time | 255 | this pid, written 1 h before | none, "before this EXE started" |
| rec-nopid | 255 | `process: (none)` | none, "has no "process:" line" |
| rec-0 | 0 | this pid | none, "but exit code 0 is the game's own clean end" |
| rec-firstline | 255 | no `code:` line | the code from the first line (0xC0000409 STATUS_STACK_BUFFER_OVERRUN) |
| rec-nocode | 255 | no code at all | `code: 0x000000FF (the crash record names no exception code)` |
| rec-pack-off | 255 | this pid, pack=0 | no report, no popup, LOUD "says pack=0", the clause still returned |
| rec-c5 | 0xC0000005 | this pid | as before: the exit code's code, the record quoted |

End to end (the real server.exe of this branch, `exe_crash_standin.cpp` as the EXE): `rec255` (the stand-in's new
`record <run dir>` mode writes the record with its own pid, then `TerminateProcess(255)`): server exit 3, one report with
the record's code, the proof lines and the record copied, the helper once, `result:` names exit code 255 and the
recorded crash; the real `vp64helper.exe popup --no-ui` reads that report as "The game itself crashed ...". `norec255`
and `rec255-pack0`: no report, no helper.

Build `C:/c5-64bit-work/0519/build`: `server/build_server.py --src` a `git archive` of the fork at the pin 4f4daac70,
`--deps` a copy of 0516's release deps of that pin, `--config release --offline` (140 s; server.exe `00677901...`,
proxy `f3a0743d...`, vp64helper.exe `917f87d9...`). Run through `quietlock.py run`:
`python -I server/tests/remote/test_exe_crash_report.py --out C:/c5-64bit-work/0519/e2e --build-out C:/c5-64bit-work/0519/build --asan`
(22:52-22:56 EST): **185/185**: 3 builds, 74 unit checks under clang-cl, 24 end-to-end checks,
4 real-helper checks, and 80 ASan checks (the same 74 unit checks under MSVC `/fsanitize=address`, the canary caught,
no AddressSanitizer report). The unit part alone before it (22:47): 76/76. Output:
`server/evidence/0519/test_exe_crash_report-e2e-asan.txt`.

### 19.4 Live check (the laptop, through the testbed) [see 19.5]

Driver `server/evidence/0519/live_0519.py`, a headed testbed job on the laptop (the host where WER shows its box): the
D33 product path from `product_path.py`'s prep (not changed), the real `vp64helper.exe` beside the proxy, vpproxy.ini
`server_cfg_extra` with `exe_crash_report=1` (TEST ONLY: the test layout says `pack=0`; the switch takes the same branch
of `ReportEnabled` as the shipped `pack=1`), the save `TB-TINY_0008`. The fault: a thread created in the EXE's process
at address 0 (`CreateRemoteThread` from the job's process), an execute access violation that nothing handles, so the
process's top-level filter (the proxy's, 0419) writes the record and hands on, and WER follows. No byte of the EXE is
changed (D4). The mechanism was checked on the workstation first [L, 2026-11-17 23:05 EST, hidden desktop, error
boxes off]: a 64-bit Python's `CreateRemoteThread(start = 0)` into a 32-bit process **without CFG** (a probe built like the
EXE: `CivilizationV_DX11.exe`'s DllCharacteristics are 0x8140, no `GUARD_CF`) gives an access violation at 0x00000000
that the process's top-level filter sees ("filter ran: code 0xC0000005 at 0x00000000"), and the process ends with
0xC0000005. Into a 32-bit process **with** CFG (SysWOW64 `PING.EXE`, 0xC140) the same call ends the process at once with
0xC0000409 (CFG's fail fast on the thread's start address), which no filter sees: the method only works because the EXE
has no CFG. Then WER's box (copied evidence first, a picture), "Close program" under the MC's standing word for this
ticket's own test crash (D155), the EXE's exit code read from a handle the job opened before the fault, the report
folder, the patch's popup (window class `VP64HelperPopup`, a picture), its Close (`cli.py dismiss --patch-popup`), the
restore by hash.

### 19.5 Results of the live check

**First run failed at the prep (2026-11-18 04:22 EST):** laptop job `20261117-225838-5f71` stopped with exit 2 because
`C:\c5-testbed\base\saves\TB-TINY_0008.Civ5Save` does not exist on the laptop. The laptop's base holds only
`TB-HUGE_0350` (`tools/testbed/bases.json` "saves"); the jobs that used a Tiny save there shipped their own copy. tb1 was
restored and verified. **Rerun:** the driver's `--saves-from-bin` takes the save from the job's own files (`saves/`,
`REL548-TINY_0008` = `TB-TINY_0008`, SHA-256 `b2ceb663...`, checked before the prep). Shipped: server.exe `00677901...`
(built from 7061200ac) and proxy `f3a0743d...` of this branch, vp64helper.exe `917f87d9...`, the pin's x64 DLL
`2d737bd5...` and libraries (layout `x64-4f4daac7-pf8e9f42`), a composite built from this branch.

**Rerun: 9/9 facts, exit 0** [L, laptop, job `20261118-051814-ea8b`, 2026-11-18 06:04-06:07 EST, instance tb1 (the
laptop's own Steam EXE), D33 product path, save copy `TBPP-TINY_0008`]:

| Time (EST) | What happened |
|---|---|
| 06:04:44.231 | The EXE (pid 1772) started; in game 104 s after the launch; server.exe ran under it. |
| 06:06:43.356 | The job's remote thread at address 0 (thread 16188). |
| 06:06:43.360 | The proxy's `exe-crash.txt`: `exception 0xC0000005 EXCEPTION_ACCESS_VIOLATION at an address in no module (0x00000000), thread 16188`, `process: 1772`. |
| server 62.377 s | `vpipc: peer pid 1772 hung: no heartbeat for 5026 ms` (WER holds the EXE; no report yet: fact checked while the box was up). |
| 06:07:00 | The dialog watcher's marker: `WerFault.exe`, title "Sid Meier's Civilization V", the one button "Close program" (kind `unknown`). Evidence copied, picture taken, then "Close program" pressed (`cli.py dismiss` with the MC's word). |
| 06:07:13.060 | The EXE ended with **exit code 0x000000FF (255)** (read from the job's own handle). |
| server 87.353 s | `remote: the EXE (pid 1772) ended with exit code 0x000000FF (255): not a crash code, but the proxy's crash record proves a crash: 0xC0000005 EXCEPTION_ACCESS_VIOLATION (exe-crash.txt names this EXE (process 1772), written 06:06:43.360 (local time, 119.1 s after the EXE started); ticket 0519)`, then the LOUD exe-crash line. |
| server 87.758 s | `exe-crash: report: written to ...\VP64\reports\20261118-060713 (report.txt and 12 attachment line(s))`; 87.766 s the helper started; the report took 413 ms. |
| 06:07:14.846 | The patch's popup (window class `VP64HelperPopup`) up, about 1.8 s after the EXE's end; its text: "The game itself crashed (the game's own process, not the 64-bit server), so the game had to end.", the summary line, the report folder, the hand-in and public-issue lines, buttons "Open folder" and "Close". Closed with `cli.py dismiss --button Close --patch-popup` (rc 0, no popup left). |

- report.txt `[failure]`: `stage: exe-crash`, `code: 0xC0000005 EXCEPTION_ACCESS_VIOLATION`, the exit-code line (255),
  the proof line (process 1772, 119.1 s after the EXE started), the EXE ran 148.8 s, the save load began 58.2 s and
  kRt_Boot 86.4 s before the EXE was seen gone, the record's first line quoted; `exe-crash.txt` copied with 11 more
  attachments (tails of server.log, vpproxy.log, render.log, stubcalls.log, Lua.log; vpproxy.ini, server.cfg,
  VP64Options.ini, popup-summary.txt).
- server-report.txt `result: FAILED: the engine is gone: channel 2 serve() returned PeerDied; the EXE ended with exit code
  0x000000FF (255) after a crash its proxy recorded: exception code 0xC0000005 (EXCEPTION_ACCESS_VIOLATION)`; server exit 3.
- Restore: server_cfg_extra unset, the helper copy and the report folder removed (moved into the job's output),
  `product_path.py` restore ok, `provision.py verify` rc 0.
- Pictures (Visual Checks, issue 0519, both DIAGNOSTIC: a TEST ONLY fault and switch): `vc-20261118-060701-laptop-87e1`
  (WER's box) and `vc-20261118-060715-laptop-eaa3` (the patch's popup on the laptop's desktop after the EXE's end).
- Evidence: `server/evidence/0519/live-laptop-ea8b/` (live_0519.json with the facts, steps.jsonl, the marker at the box,
  server.log, vpproxy.log, exe-crash.txt, server.cfg, server-report.txt, the report folder).

### 19.6 Not verified

- A natural EXE crash (0515's weld-loop sites) through this path live: the live check used an injected fault; the server's
  path after the EXE's end does not depend on the fault's kind [I], and the record's format is the same filter's.
- The shipped `pack=1` layout live: the live run turned the report on with `exe_crash_report=1` (same branch of
  `ReportEnabled`); `pack=1` was covered offline (unit and end to end).
- The hung trigger (19.2) is not built.
- dialogwatch.py's ledger still counts WER's box with exit 255 as `crash: false` (left to a follow-up after epic 0398,
  the MC's log line on 0519).

## 20. The DLL's log files and the C runtime's 512-stream limit (ticket 5126, 2026-12-02, account B)

**Result:** with `dll_logs=1` (run_server's `--dll-logs`, or in remote mode the player's `LoggingEnabled = 1`) a huge
late game asks for more than 500 log files; before this fix the server ran out of C runtime streams, so every DLL log asked
for after that was silently not written and any later `fopen` / Lua `io.open` in the process failed with EMFILE ("Too many
open files"), which is why the headless final summary (`final-summary.txt`) was missing in 5119's and 5124's smokes.
The server now raises the limit to 8192 at start.

### 20.1 Who holds the files [C, source of main at fe890afc6]

- The DLL opens no log file itself: it asks the host's `FILogFileMgr::GetLog`. The server's `SrvLogFileMgr`
  (`server/src/srv_ifaces.cpp`) makes one `SrvLogFile` per distinct name, `fopen_s(..., "w")` in its constructor, and
  closes it only in `CloseAll` (`SrvLogFilesClose`, at the end of `main` and of `RemoteMain`). One open C runtime stream per
  log name for the whole run. With `dll_logs=0` only five names are written (`cvassert.log`, `database.log`,
  `gamecore.log`, `custommods.log`, `xml.log`), so normal runs never come near the limit.
- server.exe, the DLL and `lua51_x64.dll` are all built `/MD` (`server/build_server.py`, `tools/x64-dll`), so they share one
  UCRT and one stream table. Its default limit is 512 (`_getmaxstdio`), stdin/stdout/stderr included. The server's own
  streams (`server.log`, `turn-times.tsv`, `render-events-per-turn.tsv`, `Logs/Lua.log`, `Logs/Localization.log`) and
  the DLL's logs fill it; Lua's `io.open` in the summary chunk (`srv_main.cpp` `kSummaryLua`) then gets nil.
- run_server.py only passes `dll_logs=1` into `server.cfg`; it opens nothing in the run.
- Remote mode: the proxy writes `dll_logs=1` when `vpproxy.ini` has `dll_logs=1` **or the player's config.ini has
  `LoggingEnabled = 1`** (`proxy/src/proxy_rt_logic.cpp` 379-380), so the shipped server had the same limit for a player
  with logging on: later DLL logs missing and later server `fopen`s (the server report, `proxy-calls.tsv`, the DLL fatal
  report `srv_dll_fatal.cpp`) failing on a large enough game [C for the path; I for the effect: not run live].

### 20.2 Measured [L, 2026-12-02 18:53-19:01 EST, workstation, MC-B GO #28063]

`sh server/evidence/5126/run_5126.sh <bin> <run> <save copy> 370`: a copy of `VP55-HUGE_0350-B` (`87fbdfec...`, Huge 128 x 80,
turn 350), `--dll-logs`, 350 -> 370, with `count_open.py` (psutil `open_files()` of server.exe every 5 s, read only) and
`probe_5126.lua` (one `io.open` of a scratch file at each turn start of player 0). Tables:
`server/evidence/5126/A-pin.open-files.tsv`, `B-fix.open-files.tsv`.

| Arm | server.exe / DLL | Files open (max), under Logs | DLL logs asked / open | Lua io.open | final-summary.txt | Lua errors |
|---|---|---|---|---|---|---|
| A, 5119's layout-pin (0981 `srv-pgo3`) | `b8f9e18b` / `c67b360e` (126d6de1a release-pgo) | 514, 506 (506 from turn 351 on) | not reported (pin) / 506 files in Logs | ok at 351, "Too many open files" from 352 to 370 | missing (`summary:19 ... 'f' (a nil value)`) | 1 |
| B, this branch | `8b21bf4c` / `15989bad` (d351d20b release, 5134's deps) | 839, 831 | 834 / 834, 0 failed; stream limit 8192 | ok at every turn 351-370 | written | 0 |

Both arms exit 0, reach 370, no dump. The fix arm's DLL is newer (the lock's d351d20b); the log code in srv_ifaces.cpp is
unchanged since 2026-11-28, before both server builds [C]. 834 against 506: the pin arm lost about 328 DLL logs without
a word. Of arm B's 836 files, 382 are per-city (`CityStrategyAILog_*`, `...ProductionLog_*`, `...HurryLog_*`), 101
`CitySites*`, 72 `DiplomacyAI*`, 25 without a player or city in the name: the count grows with the cities in the game.

### 20.3 The change (ticket 5126)

- `srv_main.cpp`: `_setmaxstdio(8192)` (the UCRT maximum) before `server.log` is opened, in both modes; server.log says
  `server: C runtime stream limit 8192 (was 512; ticket 5126)` (LOUD if the call fails). The summary chunk now raises
  `io.open <path>: <reason>` instead of indexing nil. `server-report.txt` (headless) gets one line `dll log files: the DLL
  asked for N, N open now, F could not be opened[, the first <name> (error e)]; C runtime stream limit 8192 (dll_logs=1;
  ticket 5126)`; remote mode prints the same line after issue 2800's list.
- `srv_ifaces.cpp`: `SrvLogFile` keeps its `fopen_s` error; the first log that cannot be opened is said once in server.log
  (`server: LOUD: the DLL's log <name> could not be opened (error e, <text>)`), the rest are counted for the report line.
- Not done: closing and reopening logs (an LRU). 8192 streams cover about 2,600 cities at three per-city logs each plus the
  per-player logs [I]; a massive-map game (idea 0594) past that would show the LOUD line and the count, not fail silently.

## 21. Remote mode: a map script's Lua error and its text (ticket 5369, fork issue #69, 2026-12-08, account B)

**Where the map script runs in remote mode [C code].** The DLL's `CreateLuaThread(Map Script)` makes the engine thread T
in the EXE (forwarded) and the server's scratch thread S (`srv_remote_lua.cpp`); `LoadFile` is forwarded, so the EXE
loads the script and resolves its `include`s through the EXE's own VFS, as in stock. The DLL's `CallFunction(S, ...)`
runs on S locally and calls `GenerateMap` and the other entry points as engine-value stubs (`kRtE_LuaCall`), which the
proxy serves with the engine's own `ICvEngineScriptSystem1::CallFunction` on T (`proxy_lua.cpp` `ServeLuaCall`). So the
map script's Lua runs in the EXE's 32-bit VM, and only its `Map`, `Plot`, `Fractal`, `Game`, ... calls cross to the
server's DLL.

**Why the report had no text [C].** The engine's `CallFunction` takes its handler (`quicktraceback`, else
`debug.traceback`), writes the handler's result (the message and the stack) into the player's `Lua.log`
(`Runtime Error: ...`) and pops it; the proxy then found nothing on the stack and returned the fixed text
`CallFunction failed`, which the server logged as `scratch Lua error: CallFunction: CallFunction failed` with its own
frames (`[C]:-1 ?`, the stub's). `Lua.log` is written only with `LoggingEnabled = 1` in `config.ini`, so most players have
no copy of the text at all.

**The fix [C code and offline test].** `proxy/src/proxy_luamultret.h` `HookErrorText` / `UnhookErrorText`, called by
`ServeLuaCall` around the engine's call: for the call only, the thread's global `quicktraceback` (raw) is a closure that
calls the handler the engine would have found (the global `quicktraceback` through any `__index`, else
`debug.traceback`, which it calls with level 2 so the closure's own frame is not in the traceback), keeps the result in a
per-call box and returns it unchanged; afterwards the global is put back as it was. `Lua.log` gets the same text as
before; the proxy returns the kept text (cut at 4000 bytes) instead of `CallFunction failed`, so server.log and the VP64
report's server.log tail carry `scratch Lua error: CallFunction: <file>:<line>: <message>` and the stack. A nested call
(the map script calls the DLL, which calls back into the engine) finds the outer hook and calls the outer hook's handler,
so each call keeps its own text. Failing-first: `proxy/tests/luamultret/luamultret_test.cpp` (the engine's
`CallFunction` stood in for as `proxy_luamultret.h` describes it): the kept text equals the engine handler's own, the
global is put back after a failure, a success and nested hooks. Costs per `kRtE_LuaCall`: one table, one closure, a
registry reference and four raw table operations on T (next to an IPC round trip).

**Fork #69's map script error [C: the report; I: its cause].** Communitu_79a (VP 5.5's), Huge (97 x 66), map seed
4628795: the script ran 12.4 s (33.6 s to 45.97 s) and stopped after `AddFeatures` (forests placed) and before
`DetermineContinents` (no land plot with a continent art type), that is in `StartPlotSystem` or `AddGoodies` (VP's
`MapGenerator.lua` order, CP's Includes copy). Without start plots no player got units, and the human was defeated at the
first update (fog-of-war.md 16). The same stop is known on stock 32-bit: VP issue #13365 (VP 5.4.6 + EUI + Squads for VP,
Communitu_79a line 1695 `attempt to index global 'RegionDivision' (a nil value)`; CP's `AssignStartingPlots.lua`, which
has no `RegionDivision` (5.5's copy has none either [C]), won the include over VP's on that player's machine). The
include is the EXE's, so the patch does not choose the copy. Whether fork #69's stop is that one needs the player's
`Lua.log` (asked) or the next build's report.

**Checked [L, 2026-12-08].** Headless (server/evidence/5369/sweep.sh, VP 5.5 release database and game folder copy, one
turn each): Communitu_79a Huge, map seeds 4628795 (the reporter's), 1111, 2222, 3333, 4444 on x64 (run_server.py, beta
7's layout `F:/c5-64bit-work/0960/r2/b7bin`, 16-39 s each) and 4628795, 1111 on x86 (c5h, VP 5.5's own DLL fd2fc01f,
28-29 s): every run reached `StartPlotSystem` and `DetermineContinents`, no map script error (the only error line in both
hosts is the known headless `!VPDLL ... GamecoreInit.lua:30: attempt to index local 'core'`). Live on the workstation
(c5h-55-c, VP 5.5 mods + EUI, 0.1b7h1 + the fix): the unmodified Communitu_79a on Huge with 7 AIs generated without error;
a copy with VP #13365's error put into it gave, through the fixed proxy, server.log's `scratch Lua error: CallFunction:`
with the file, line, message and the stack equal to Lua.log's, where 0.1b7h1 logged `CallFunction failed`
(fog-of-war.md 16.4). So the map script does not fail on the patch as such; fork #69's stop is in the player's setup
(the include of `AssignStartingPlots`, VP #13365, is the known candidate `[I]`), and the next build's report will name it.

## 22. Restart Game and every new map: where the time goes in remote mode (ticket 5471, 2026-12-10, account B)

**The report.** The owner, 2026-12-10 23:3x, from their own play on 0.1b8: Restart Game at turn 0 (the in-game menu's
first button; it makes a new map) takes much longer than on stock.

**What Restart Game does [C].** The in-game menu's button calls `Game.DoControl(ControlTypes.CONTROL_RESTART_GAME)`
(`Assets/UI/InGame/Menus/GameMenu.lua` 98-103, read in a VP 5.5.1 test copy's install; no mod overrides it); the DLL's
`CvGame::doControl` calls `gDLL->RestartGame()` (`CvGame.cpp` 4099-4101 of the x64 tree), an `ICvEngineUtility1` method
(slot 141) that the server forwards to the EXE (`proxy/model/policy-table.tsv`, a sync call). The EXE then starts a new
game with the same setup: in the proxy's log two `CacheGameDatabaseData` calls, then `CreateLuaThread(Map Script)` and
the whole new-game sequence of section 1 (Init2 with the map script, the InGame UI, the EXE's terrain build, the
server's field). So a restart costs what a new game from the setup screen costs, minus the front end; nothing in it is
specific to the restart [L, the owner's logs below: the first map of a session and each restart show the same phases].

**The owner's timings [L, read-only from the owner's own VP64 run folders under D380, 2026-12-10 23:3x; 0.1b8 =
proxy build fa640f42e, VP 5.5.1 mods form, VP's `Continental_Drift.lua`, Huge 140 x 88; earlier builds for contrast].**
Proxy clock in seconds; the server's marks moved onto it by the `CreateLuaThread(Map Script)` pair. CGDD = the first
`CacheGameDatabaseData` of the new game (the earliest mark the VP64 logs carry; the click itself is not logged there);
InGame = the InGame state's `RegisterScriptLibraries` (74 globals); tap = the EXE's terrain tap READY; draw = the
server's first draw of the load (`server/evidence/5471/owner_runs.py`, output `owner-logs-summary.txt`):

| Map (0.1b8, one EXE session 23:16) | CGDD -> map thread | map thread -> InGame | InGame -> tap | tap -> draw | CGDD -> draw |
|---|---|---|---|---|---|
| first game, from the setup screen | (front end) | 72.3 | 14.9 | 3.7 | - |
| restart 1 | 0.5 | 74.6 | 19.1 | 4.1 | 98.3 |
| restart 2 | 1.0 | 79.4 | 18.4 | 3.9 | 102.6 |
| restart 3 | 2.0 | 94.4 | 23.5 | 3.6 | 123.5 |
| restart 4 | - | 85.9 | 17.2 | 4.0 | - |

So **76-80 % of a restart is the span from the map script's thread to the InGame state** (Init2: the map script and the
DLL's new-game work); the EXE's InGame load and terrain build 15-24 s, the server's field and first draw 3.6-4.1 s (field
3.3 s: setHeightField 1.56, tile source 0.89, trees 0.50, water 0.35; the first draw's 104-108 bakes 0.3 s).

**Why the map phase is slow [L counts and times; C code].** In remote mode the map script runs in the EXE's 32-bit Lua VM
and each of its `Map`, `Plot`, ... calls crosses to the server's DLL (section 21). The proxy's `proxy-lua-calls.tsv` of
the owner's run of 2026-12-10 01:51 (0.1b8, one Continental_Drift Huge map, then play) counts, in phase `in_flight` (the
calls made while the EXE's `ICvGame2` call that runs Init2 is in flight): **9.84 M crossings, 43.5 s of round trip,
2,537 MB sent**; `proxy-calls-per-turn.tsv` turn -1: one `ICvGame2` span of 74.8 s holding `runtime` engine->dll 10.2 M
calls / 46.4 s. Of the 43.5 s, **35.4 s are two functions: `Map.IsWrapX` 955,943 calls, 17.90 s, 1,177 B sent per call,
18.7 us per call; `Map.IsWrapY` 920,595 calls, 17.49 s, 1,222 B per call, 19.0 us**. Every other hot getter costs 0.6-1.5
us per call with 12-48 B (`Map.GetGridSize` 1.11 M calls 0.65 s, `Plot.CalculateYield` 1.49 M 1.43 s, `Map.GetPlot`
1.13 M 1.21 s).
- The cause [C]: Continental_Drift's `AddLakes` (`ApplyHexAdjustment`, lines 1401-1415 of VP 5.5.1's copy) calls
  `Map.GetGridSize()` and then `Map:IsWrapX()` / `Map:IsWrapY()` **with a colon**, so the `Map` library table itself is the
  first argument. The proxy's encoder (`proxy/src/proxy_lua.cpp` `EncTable`) sends a plain table by value: every pair,
  here every function of the `Map` library as a key string and a `kLCFunc` id (about 1.2 KB); the server
  (`server/src/remote/srv_remote_lua.cpp` `DecodeValue` `kLTable`) builds a new table for it and pushes each function
  again in its wrapper closure (`PushFunc`), per call; the DLL's `IsWrapX` never reads the argument. On stock the same
  call passes a table reference in-process. CP's `AssignStartingPlots.lua` uses the same colon form 24 times, but once
  per function, not per plot. The same encoding shows on `Game:IsNetworkMultiPlayer()` (6,270 B, 156 us per call).
- The count of colon calls depends on the map (the lake loop's tries): the owner's run of 2026-12-08 (proxy build 7345445b8,
  the same script and size) crossed `Map.IsWrapX` only 82,634 times at 13 B average and its map phase took
  21.5 s; the encoder did not change between the two builds (`git diff 7345445b8 fa640f42e -- proxy/src/proxy_lua.cpp`
  adds only the 5242 sweep, which encodes arguments the same way) [C]. So the restart time varies with the rolled map
  (74.6-94.4 s above) [L], and the colon-form calls are the variable part [I: per-map counts for the restarts are written
  only at the EXE's exit].
- The rest of the map phase: about 8 s of the other 8 M crossings (about 0.6-1.5 us each, where an in-process call costs a
  fraction of that) and about 31 s outside the crossings. Stock spends about 10 s on the same map script (22.1 below), so
  most of those 31 s are the patch's too [I: the proxy's per-call work outside the timed round trip, e.g. the by-value
  encoding of the `Map` table, is the likely part; not profiled]. (Corrected 2026-12-11 by the live series; replaced
  "which stock spends too [I: stock not yet measured]".)

### 22.1 Stock against 0.1b8 on the same map, by mouse [L, 2026-12-11 01:04-02:09 EST, account B]

**Setup.** c5h-551-mpk2 (F:, VP 5.5.1 modpack form, EXE 26577625), one game at a time, hidden through the harness.
Stock = the copy at rest (VP 5.5.1's instance-aware DLL `5b131612...`, for the Lua channel); P = the 0.1b8 installer for
VP 5.5.1 (proxy build fa640f42e, the owner's) laid and removed by its own installer. Map: VP's `Continental_Drift.lua`
(an exact copy in the copy's Maps folder, the same bytes as the mods form's `c3635475...`: a modpack copy's front end
lists no VP map script), Huge (140 x 88), 11 AIs, quick speed, Prince; MapRandSeed = SyncRandSeed = 5471, so every launch's
first map is the same in both arms (the minimap pictures of both arms match); the restarts' maps are not (corrected
2026-12-11 by 5482, 22.3: the rifts of the restarts differ between launches of one arm; both arms draw from the same
spread; replaced "every game and restart rolled the same map"). Launches S P S P, each a new game
then 4 Restart Game clicks (Esc, a posted click on the menu's first button); time from the click to the load screen's
Continue button (Lua channel, 0.5 s poll). Commands: runbook 3.5f; data `server/evidence/5471/series-results.txt`,
`restarts.tsv`. A workstation series without the quiet lock, so an indication under COMMON 23, not a grade-A result; a
gap of this size (3x) is far above the workstation's 5-15 % spread. Load: no other registered job during the stock arms
and P1 (quietlock check 01:02); impl-5472's game on c5h-551-b ran beside P2 from 01:57. The C: write stalls of
2026-12-10 (#38979) do not touch this F: copy; the runs began 10 min after the owner's game had closed (00:52, DESK LIFT
#39990).

| Restart Game, click -> Continue | n | mean | sd | median | min-max | 95 % interval of the mean |
|---|---|---|---|---|---|---|
| stock | 8 | **39.4 s** | 7.4 | 38.9 | 30.0-48.4 | +-6.2 |
| 0.1b8 | 8 | **122.0 s** | 18.7 | 117.1 | 103.5-160.4 | +-15.6 |
| 0.1b8 - stock | | **+82.6 s** (95 % CI 66.5-98.6, Welch df 9.2), ratio 3.10 | | | | |

New game from the launch to Continue (front end included): stock 147.0 / 160.0 s, 0.1b8 229.1 / 237.1 s.

**The slow phase [L].** The map script's span in `Lua.log` ("Generating Map" to "Determining continents", the same lines
in both arms; on stock it equals `stopwatch.log`'s `CvMapGenerator - GenerateRandomMap()` within 0.1 s): stock restarts
10.4, 8.5, 12.6, 8.8, 8.8, 9.7, 8.4, 10.9 s (mean **9.8 s**); 0.1b8 restarts 116.9, 109.8, 85.2, 91.7, 84.3, 82.4, 76.6,
81.5 s (mean **91.1 s**, 9.3x stock). The difference, 81.3 s, is 98 % of the restart's 82.6 s gap; the rest of a restart
(click to Continue minus the map script: the EXE's teardown, the DLL's new-game work, the InGame load, the terrain and the
server's field) is 29.6 s on stock and 31.0 s on 0.1b8, equal within the noise. Inside the patch's map script, per map
(each launch's run folder, 5 maps): Lua crossings 61.3 s (P1) and 47.4 s (P2), of which `Map.IsWrapX` + `Map.IsWrapY`
50.3 s and 38.6 s (about 1.9 M calls a map at 1,177 / 1,222 B, 20-27 us each); every other crossing 9-11 s. So: **the slow
phase is the map script, and half of it is `Map:IsWrapX/Y` sending the `Map` table by value**; 0.6 us calls from the
other 8 M crossings and about 30 s per map outside the timed round trips make up the rest of the gap.

### 22.2 Expected effect, fix plan, open points

**Expected effect of a fix [I, from the counts above; to be confirmed live].** A `Map` table that crosses as a reference
instead of by value brings `IsWrapX/Y` to the 0.6 us of `GetGridSize`: about 1.1 s instead of 35.4 s for the owner's map,
so the map phase from about 75 s to about 41 s, and a restart from about 100 s to about 65 s; on 22.1's map about -40 to
-50 s of the 82.6 s gap (a restart about 122 -> 75-80 s against stock's 39 s), more if the by-value encoding outside the
timed round trip is part of the unattributed 30 s. Answering the map's dimensions
(`GetGridSize`, `IsWrapX`, `IsWrapY`) in the proxy would save about 2-3 s more. The fix plan and its options are in the
5471 hand-back to the MC (tracker/issues/5471).

**Fix plan (proposed 2026-12-10 to the MC on thread 5471; no code before the MC's OK).**
1. *A registered library table crosses as a reference.* (Done by ticket 5482 on 2026-12-11 as planned here, with one
   narrowing: only the server's non-empty tables are recorded; 22.3.) Proxy: when `RegisterScriptLibraries` sets or merges a global
   table from the server's `kRt_LuaRegister` answer (`Map`, `Game`, `Players`, ... 72 in the InGame state; not
   `LuaTypes`, not the `Team`/`Player` type aliases, not instance tables), it records that table in a weak-keyed table in
   the engine registry (table -> name). `EncTable` looks there first (after the `__instance` check): a recorded table is
   sent as a new value tag `kLLib = 11` with `str name`, 11 bytes for `Map` (u32 tag, u32 length, 3 bytes) instead of
   about 1,177 bytes; an unrecorded table goes by value as today. Server: `DecodeValue` `kLLib` pushes the global of that
   name from the calling scratch state's registered globals (`RegisteredCtx()`, `globalsRef`), i.e. the table the DLL's
   own registration built there; a name it does not hold (none is expected) pushes an empty table and is counted LOUD;
   `DescribeValue` names it. The proxy's decoder accepts the tag too (the server does not send it in this step).
   Wire: `kWireProtocol` 1 -> 2 with its History line, `proxy/tests/wire_protocol/test_wire_pin.py --repin`,
   `wire_pin.json` committed; a proxy and a server of different steps refuse each other at boot (5283's handshake), as
   every release ships both. How a library method called with a colon behaves:
   - stock: the DLL's C function gets the EXE VM's own `Map` table as argument 1 and ignores it;
   - today's patch: argument 1 is a new table on the server, a by-value copy of the EXE's `Map` (each key a DLL function
     pushed again in its wrapper closure), built and dropped per call; the result is the same, at about 19 us; an engine
     Lua function inside such a table would also leave an engine registry reference per call (proxy-design.md 11, known
     gap 3) [I: whether `Game` carries one is not checked];
   - after: argument 1 is the server's own library table (the DLL's registration on that state), the same relation as on
     stock; no copy. The one difference from today's copy: keys a script adds to the EXE's `Map` after the registration
     are not in the server's table. **The grep the MC asked for (2026-12-10 23:5x, `[C]` on the source copy of the
     0.1b8 pin 22a12e2bc, `C:/c5-64bit-work/4989/src-22a12e2bc/CvGameCoreDLL_Expansion2/Lua`):** in the non-instance
     libraries (`CvLuaMap.cpp` 39 functions, `CvLuaGame.cpp` 376, `CvLuaFractal.cpp`, `CvLuaGameInfo.cpp`,
     `CvLuaExe.cpp`, `CvLuaEnums.cpp`, `CvLuaSupport.cpp`, `CvLuaArgsHandle.cpp`), searched for every read of a table's
     contents or identity (`lua_getfield`, `lua_gettable`, `lua_rawget`, `lua_rawgeti`, `lua_next`, `lua_objlen`,
     `lua_rawequal`, `lua_topointer`, `lua_istable`, `lua_type`, `luaL_checktype`, `lua_getmetatable`): **no Map or Game
     function reads its argument 1 as a table**. The only table reads of arguments are `Game.CanHandleActions` (a list at
     index 3), `Fractal.Create` / `CreateRifts` / `BuildRidges` (a flags table at index 4 / 4 / 3, its `FRAC_*` keys) and
     `vputils.vpnewproxy` (`CvLuaSupport.cpp` 168: index 1 must be a table and becomes a new userdata's metatable; no
     call of it in VP 5.5.1's Lua). Positional reads of index 1 (`lua_tointeger`, `luaL_check*`, `lua_toboolean`) in a
     colon call give the same result for the EXE's table, today's copy and the server's own table (each a table).
   Tests: proxy codec unit tests (a recorded table -> `kLLib`, an unrecorded one by value, a recorded table nested in a
   table argument -> `kLLib`), a server decode test (rawequal to the scratch global; an unknown name -> empty table and
   the LOUD count), the wire pin test, then the live arm of `plan.txt` 3 (same seeds, `Map.IsWrapX` bytes per call and
   the map phase). Expected: about -34 s on this map [I].
2. *Map dimensions answered in the proxy, only if exact.* `Map.GetGridSize`, `Map.IsWrapX`, `Map.IsWrapY` change only
   inside an engine -> DLL call (map init in Init2, a load, a World Builder map) [I]. Pure-listing them
   (`proxy/model/lua-pure-bindings.tsv`) helps no player today: the UI-Lua mirror is shadow-only in releases
   (`lua_mirror=0`). An always-on answer for these three would need the pure cache's epoch rule (any crossing that is not
   a pure read drops it) applied to them alone, as 5242's sweep is applied to its functions. Gain after step 1 about
   1.5-1.8 s on this map [I]; worth it only if the measured map phase after step 1 still leaves a gap to stock.
3. *The map script in the server's own Lua VM* (direct mode, as headless: Tiny map generation 1.45 s against 4.15 s
   through the proxy, proxy-design.md, epic 2300's calls table) removes the crossings altogether but changes which VM and which `include` resolution runs the
   script: the Architect's question (MC #39821), not now.

### 22.3 Step 1 done: a library table crosses by reference (ticket 5482, 2026-12-11, account B)

**What changed [C].** `vp_wire.h` value tag `kLLib = 11` (`str` global name); `kWireProtocol` 1 -> 2 (History line,
`wire_pin.json` repinned): a proxy and a server of different steps refuse each other at `kRt_Boot` (5283), so both ship
together. Proxy (`proxy/src/proxy_libref.h`, used by `proxy_lua.cpp`): `RegisterScriptLibraries` records, per global of
the server's reply, the resulting global table when the server sent a NON-EMPTY table and the name is not `LuaTypes`,
`Team` or `Player` (the server sends every type table empty, so `LuaTypes.*` and the UID-form type tables are never
recorded; an instance table never is). The record is a weak-keyed table in the engine registry (table -> name), so a table
that stops being a global (the `Exe` table the proxy replaces) is collected. After a merge (an engine global table that
existed before) the engine's own table is the one recorded. `EncTable` looks there right after the `__instance` check: a
recorded table goes as `kLLib(name)` (12 bytes; a colon call's arguments 16 bytes with the count), any other table by value
as before, also when nested (a recorded table inside a table, or as a key, goes as `kLLib`). The proxy's decoder accepts
`kLLib` (the global of that name when it is the table recorded under that name, else an empty table and a LOUD line); the
server does not send it in this step. Server (`server/src/remote/srv_lua_libref.h`, used by `srv_remote_lua.cpp`
`DecodeValue`): `kLLib(name)` pushes the global `name` of the scratch MAIN state's globals (`LuaCtx::globalsRef`, a raw
read, never a scratch thread's own globals or their `__index`), i.e. what the DLL's own registration made there: a table,
or on VP 5.5.1 the `Map` / `Game` userdata static, which is what the DLL's own VM holds as `Map` on stock; a name that is
neither there pushes an empty table, counted and a LOUD line (the first 20); `DescribeValue` names "the
library table <name>"; the Lua report line "library tables by reference (kLLib)" counts both. The registration log line
of the proxy says how many tables were recorded and how many `kLLib` were sent so far.

**The map script's `Map` is a COPY of the library [L, 2026-12-11 05:49-05:56, c5h-551-mpk2, first build of 5482].** With
only the step above, the first live launch (arm F, Huge Continental_Drift, seeds 5471) sent 0 `kLLib` (the proxy's
registration lines: 70 tables recorded in each of three registrations, `0 sent as kLLib so far` after two map scripts) and
`proxy-lua-calls.tsv` still showed `Map.IsWrapX` 1,896,669 calls, 2,232,730,588 bytes in = 1,177 B a call, 22.2 us; one
restart 99.8 s. So the `Map` table the map script's colon call passes is not the table `RegisterScriptLibraries` set (the
VP 5.5.1 registration of 22a12e2bc runs in the `!VPDLL` thread at boot, about 13 s; the map script's thread
`CreateLuaThread(Map Script)` comes at 34.7 s; the EXE's InGame registration only after the map script) but another table
holding the same DLL functions [L by the byte count: a by-value copy of a table of 38 thunks]. Why [L, diagnostic build
of 2026-12-11 06:24, its vpproxy.log]: on VP 5.5.1's DLL (pin 22a12e2bc, upstream master's instance form, issue 0314)
`Map` and `Game` are userdata statics on the server, so `RegisterScriptLibraries` brings no `Map` or `Game` TABLE (of its
75 globals, 70 non-empty tables are recorded: enum and info tables; the DLL functions they hold are 10); the engine's `Map`
(38 entries, no metatable) and `Game` (381 entries) are tables built per Lua state from the function names the server
sends (`kLuaFuncNamesKey`, 3,608 names) and the mirrored types (issue 0315). The same diagnostic showed the UI's
`Game:GetActivePlayer()`, `Game:IsNetworkMultiPlayer()` and `Game:GetWinner()` sending the 381-entry `Game` table by value
(5471's 6,270 B per call). Second step (same ticket): the self of a colon call. the proxy keeps, per DLL function id, the library and key it was
registered under: from its registered name `<library>.<key>` (`NoteFuncName` -> `SplitLibName`: exactly one dot, not
`LuaTypes`, `Team`, `Player`; this is where VP 5.5.1's `Map.IsWrapX` comes from) or, for a function first seen in a
library table of the registration, from that table (`NoteLibrary`); the first name wins. `SendLuaCall` sends argument 1
of a call of DLL function `id` as `kLLib(<its library>)` when it is a table (not an instance table) whose raw field
`<its key>` is that very function (the proxy's thunk of `id`): exactly a colon call on the library or on any copy of it.
Every other argument, and argument 1 of any other call, is encoded as before. The DLL reads argument 1 of no library
function as a table (22.2's grep), so which library table it gets makes no difference; a function registered in two
libraries (`Rand` is not: Map's and Game's are different functions) would get the first one.

**Offline evidence [L, 2026-12-11, workstation, through `quietlock.py run`].** `proxy/tests/libref/test_libref.py`
(stock Lua 5.1.4 from source, the proxy's toolchain clang-cl -m32 with VC9 headers, MSVC ASan x86): 14/14 (47 checks); its
failing-first arm (`-DLIBREF_TODAY`, the encoder and `SendLuaCall` without the `kLLib` steps, as before 5482) fails exactly
the 10 checks marked `[5482]`: `Map:IsWrapX()`'s arguments, on the recorded table, on a copy and on a table built from the
names, are a `kLTable` of 1,268 bytes (39 functions of `CvLuaMap` with their names), 16 bytes after; encoding argument 1
2.37 us -> 0.08 us in the test's model encoder. `server/tests/remote/libref/test_libref_server.py` (x64 clang-cl and MSVC
ASan x64): 13/13 (17 checks); failing-first arm (the decoder without the `kLLib` case, as the server before 5482: "Lua
value tag unknown", a nil) fails its 10 `[5482]` checks; end to end (the recorded table and a copy as the self), the DLL's
`IsWrapX` stand-in gets the server's own `Map` as argument 1 (rawequal) and the same result as with a by-value copy; a
userdata library global is pushed as it is; decoding `Map` as argument 1 by value
6.7 us (944 bytes, the test's plain C functions; the server's `PushFunc` wrapper closures not modelled) against 0.04 us by
reference. Outputs: `server/evidence/5482/test_libref_proxy.txt`, `test_libref_server.txt`. Branch compile check
(`build_5482.sh branch`: lock 623567bc1, deps of pin 22a12e2bc) of the final form `build_server: OK in 132 s` with the
proxy (07:10). Four builds of the live arm were needed (05:46 first form, 06:02 copy self, 06:12 and 06:21 diagnostics, 06:33
final): the first two sent 0 `kLLib` live.

**Live series [L, 2026-12-11 06:36-07:05 EST, workstation, MC SLOT GO #40371/#40375].** 5471's setup (22.1: c5h-551-mpk2,
VP 5.5.1 modpack, EXE 26577625, VP's Continental_Drift.lua copy, Huge, 11 AIs, quick, Prince, seeds 5471); arm F = the 0.1b8
installer laid, then its proxy DLL and `VP64/VP64Server.exe` swapped by SHA-256 for 0.1b8's cut fa640f42e + 5482's final
form (`build_5482.sh b8`; `shell_composite.sha256` rewritten by the cut's `shell_manifest.py`; back by hash after each F
launch); launches F S F S, each a new game and 4 Restart Game clicks; data `server/evidence/5482/restarts.tsv`,
`series-results.txt`. Beside impl-5480's headless LTO release take and two plain GAPs (5470, 5098) on the same machine
(the arms alternate, so the load hits both; a workstation indication under COMMON 23, not grade A).

| Restart Game, click -> Continue | n | mean | sd | min-max | 95 % interval |
|---|---|---|---|---|---|
| stock (S) | 8 | **30.2 s** | 1.3 | 28.8-32.2 | +-1.1 |
| 0.1b8 + 5482 (F) | 8 | **53.8 s** | 2.6 | 51.3-58.5 | +-2.2 |
| F - S | | **+23.6 s** (95 % CI 21.3-25.9, Welch df 10.3), ratio 1.78 | | | |
| 5471's 0.1b8 (P, 01:04-02:09, another session) - F | | -68.1 s (95 % CI 52.4-83.9) [indication] | | | |

New game, launch to Continue: S 105.6 / 102.2 s, F 121.6 / 126.6 s (0.1b8 229-237 s in 5471). The map script's span
(Lua.log, 5471's `mapspans.py`): F 29.3-36.9 s (mean 31.3 over 10 maps), S 7.2-8.7 s (mean 7.8); the rest of a restart is
22.5 s in F and 22.4 s in S. So **the whole remaining gap (+23.6 s) is the map script**, and the rest of a restart is equal.
Inside it, per F launch (5 maps): 9,179,204 and 9,234,858 `kLLib` selves sent, 0 LOUD (`server-report.txt`: "9179213
library tables by reference (kLLib, ticket 5482), 0 of them with no such table"); `Map.IsWrapX` + `Map.IsWrapY` 9.4 M calls
in 7.7-8.3 s at 23.7 B a call (0.8 us; 0.1b8: 20-22 us at 1,177-1,222 B); all crossings 48.6-49.3 M calls in 52.4-57.2 s, so
about 10.5-11.4 s of a map's 31 s are timed round trips (`Plot.CalculateYield` 7.5 M, `Map.GetPlot` 5.7 M,
`Map.GetGridSize` 5.6 M, ... each 0.8-1.2 us) and about 20 s are outside them (the proxy's per-call work outside the timed
round trip and the map script itself in the EXE's VM, which stock spends in 7.8 s) [L counts; I split]. (Corrected
2026-12-11 by 5488, 22.4: those "timed round trips" are the server's handler time; measured per map, the script in the
EXE's VM is about 4.7 s, and the rest is per-crossing cost: proxy 10.4 s, transport 3.5 s, server around the DLL call
9.6 s, the DLL calls 5.8 s.) No Lua error in the
F arm's Lua.log (the S arm's 4 are EUI's TopPanel `os` global, stock only). The restarts' maps are NOT the same map in either
arm: the first map of each launch is (rift x 18, 109 in every launch), the restarts' rifts differ between launches of the
same arm (S2 59/111, 22/74, ...; S4 75/0, 137/62, ...), so seeds 5471 fix the first map only [L, Lua.log "First Rift at x"];
both arms draw from the same spread, and 5471's minimap check covered the first map.

**What remains (5482's acceptance: within 15 % of stock or the remaining gap explained).** Not within 15 % (ratio 1.78);
the remaining 23.6 s are explained above: about 10-11 s of ~9.7 M per-call crossings per map at about 1 us each, and about
13 s more of map-script time outside the timed round trips. (Corrected 2026-12-11 by 5488, 22.4: the whole gap is
per-crossing cost, about 2.3 us a crossing over about 10 M crossings a map; the EXE's VM time is not part of it.) Step 2 (map dimensions answered in the proxy: `GetGridSize`,
`IsWrapX`, `IsWrapY`, 15.0-15.1 M calls in 12.0-13.0 s per launch, about 2.4-2.6 s a map) would take a part; the bulk needs fewer
crossings per map (step 3, the map script in the server's VM, the Architect's question) or a cheaper crossing [I].

**Not verified after 5482.** A save made, loaded and played on with 5482 (no wire change to saves: D239 holds by
construction, `kLLib` crosses only in Lua call arguments) [I]; other map scripts and the UI's colon calls on `Game` timed
(the diagnostic saw `Game:GetActivePlayer()` and others send 381 entries by value; they now go as `kLLib`, untimed); the
release build with PGO (the live arm's proxy and server were plain release builds of the cut, not the installer's).

**Not verified yet.** (The stock comparison was measured on 2026-12-11: 22.1.) The phases outside the map script one by
one in the stock arm (22.1 gives their sum, equal in both arms); a grade-A series on the testbed or in an MC window; the
patch's 30 s per map outside the timed crossings (a sampling profile of the EXE during map generation would split it);
how much other map scripts lose this way (the owner's Crescent maps of 2026-12-01..06 crossed `IsWrapX`
at 12 B per call, so without the colon form; their map phases took 17-48 s).

### 22.4 Where the remaining map-script time goes after 5482: a per-call profile (ticket 5488, 2026-12-11, account B)

**What `proxy-lua-calls.tsv` times [C, 2026-12-11, `server/src/remote/srv_remote_lua.cpp` kRt_LuaCall].** Its
`seconds` column is the SERVER's handler time (q0 at the case's entry to q1 before `LuaStatAdd`: the callee's and the
arguments' decode, the protected call into the DLL's function, the result write), not the proxy's round trip. So 22.3's
"10.5-11.4 s of a map's 31 s are timed round trips" is server handler time; the "about 20 s outside them" holds the
transport both ways, the server's `OnCall` around the handler, the proxy's own per-call work and the map script in the
EXE's VM.

**Method [C].** A diagnostic build (never shipped; `server/evidence/5488/build_5488.sh`: the 0.1b8 cut fa640f42e + 5482's
merged fix 1de42391b + `diag/inject.py`, which puts `diag/luaprof5488_proxy.inl` and `diag/luaprof5488_server.inl` into a
build copy) stamps every Lua call with the TSC at its outermost thunk only (a call nested in another's wait is part of that
wait): proxy p0 thunk entry, p1 `SendLuaCall` before `ProxyRt::Begin`, p2 before `ProxyRt::End`, p3a/p3b around
`ch.end_call` in `ProxyRt::Finish`, p4 after the reply's copy, p5 thunk exit; server o0 `OnCall` entry, h0 the
kRt_LuaCall case, h1 callee decoded, h2 arguments decoded, h3 after `LuaPCall` + `FlushReleases`, h4 result written,
o1 `OnCall` exit. Each side logs cumulative sums per thread every 1024 calls at most every 100 ms (`LUAPROF5488` lines in
`vpproxy.log` and `server.log`) with `GetTickCount` (the clock of Lua.log's `[seconds]`); `server/evidence/5488/luaprof.py`
cuts each map script's span (5471's `mapspans.py` lines) out of them. The stamps cost about 14 TSC reads and 8 calls per
crossing (both sides); their cost is measured against 5482's F spans below.

**The profile launch [L, 2026-12-11 07:57-08:07 EST, MC SLOT GO #40481; data `server/evidence/5488/F1/`].** 5482's
setup (c5h-551-mpk2, VP 5.5.1 modpack, EXE 26577625, VP's Continental_Drift.lua copy, Huge, 11 AIs, quick, Prince,
seeds 5471): the 0.1b8 installer laid, its proxy and `VP64Server.exe` swapped by SHA-256 for the diagnostic build (proxy
f485e03f..., server 18e57e03...), one new game and 4 Restart Game clicks (58.1, 54.3, 54.9, 55.8 s; 5482's F 53.8 s
mean), so 5 maps; beside impl-5480's game on c5h-new-a (SLOT 5480). Workstation, no quiet lock: an indication, but the
split below is a share of each map and its five maps agree within a few per cent. `kLLib` 9,537,783 sent, 0 LOUD. Clocks:
Lua.log's stamps and the lines' `tick` are the same uptime clock [L: "Generating Map" at 60324.390, lines at 60373.890
s]; TSC 3.1872 GHz against QPC in both processes. **Stamp cost:** 3.32 us of span per call here against 3.19 us in
5482's F launches (31.3 s for about 9.8 M calls a map), so about 0.13 us a call, 1.3 s a map (4 %) [L]; it sits inside
the segments it brackets.

| Per map (mean of 5; min-max) | seconds | us per call | share of the span |
|---|---|---|---|
| map script span (Lua.log) | **34.04** (32.36-36.74) | 3.32 | 100 % |
| crossings, all on one EXE thread (0 nested, 0 other) | 10.24 M (9.76-11.03 M) calls | | |
| **EXE outside the thunks** (the script in the EXE's VM, its GC, the EXE's own functions) | **4.75** (4.52-5.13) | 0.46 | 14 % |
| thunks inclusive | 29.28 (27.84-31.61) | 2.86 | 86 % |
| - proxy, before the send: `pre` (LuaCallImpl's prelude: mode, PhaseWord, FlushReleases, OnLuaEntry) | 1.92 | 0.19 | |
| - proxy `enc` (ProxyRt::Begin's bookkeeping + the arguments, kLLib self included) | 2.91 | 0.28 | |
| - proxy `send` (End before the wait: CallsBlocked, budget test, begin_call, the copy into the channel) | 0.64 | 0.06 | |
| - proxy `recv` (Count's QPC, KeepReturn's ring copy, End's epoch destructors, the reply's copy into a std::string) | 2.56 | 0.25 | |
| - proxy `post` (PushReply: decode and push the results, instances included) | 2.32 | 0.23 | |
| - **proxy's own work, sum** | **10.35** | **1.01** | 30 % |
| - wait (`ch.end_call`) | 18.93 | 1.85 | |
| -- transport both ways and the server's channel loop (wait minus the server's OnCall) | **3.53** | **0.34** | 10 % |
| -- server `OnCall` | 15.41 | 1.50 | |
| --- `din` (OnCall's prelude: budget scope, Now(), the argsCopy vector, LockSync, scopes, HandleRt's miss) | 1.91 | 0.19 | |
| --- `dfn` (the callee: RegisteredCtx, FuncOf under its SRW lock, PushFunc's new C closure per call) | 2.71 | 0.27 | |
| --- `dargs` (the arguments' DecodeValue, the kLLib self included) | 2.00 | 0.20 | |
| --- **`pcall`** (StaleArgs, LuaPCall with its traceback handler, the DLL's wrapper and function, FlushReleases) | **5.79** | **0.57** | 17 % |
| --- `res` (SrvLuaResult::Write) | 0.69 | 0.07 | |
| --- `dout` (LuaStatAdd, OnCall's tail, Count's Now()) | 2.30 | 0.22 | |
| - **server's own work around the DLL call (din + dfn + dargs + res + dout)** | **9.61** | **0.94** | 28 % |

So of a map's 34 s, the patch's own per-crossing machinery is **23.5 s** (proxy 10.35 + transport 3.53 + server around
the DLL call 9.61; 2.29 us a crossing, 1.3 s of it the stamps), the DLL's calls on the server 5.8 s and the script in the
EXE's VM 4.75 s [L]. Stock's 7.8 s for the same script hold the same VM work plus the DLL's functions in-process, which
fits 4.75 + about 3 s [I: stock not stamped; the server's 5.8 s `pcall` includes its own Lua call machinery]. **Correction
(2026-12-11, 5488) to 22.3's split:** "about 10.5-11.4 s of a map's 31 s are timed round trips ... and about 20 s are
outside them (the proxy's per-call work outside the timed round trip and the map script itself in the EXE's VM)" read the
server's handler time as the round trip; measured, the map script in the EXE's VM is about 4.7 s and everything else is
per-crossing cost (above). The gap to stock is therefore the crossings' count times about 2.3 us, not VM time.

Per map, by function (`F1/proxy-lua-calls.tsv`, phase `in_flight`, 10.25 M calls a map): `Map.GetGridSize` 1.17 M,
`Map.IsWrapX` 0.99 M, `Map.IsWrapY` 0.96 M (together 3.12 M, 30 %); `Map.GetPlot` 1.18 M, `Map.PlotDirection` 0.25 M,
`Plot.GetX`/`GetY`/`GetIndex` 0.18 M, `Map.PlotXYWithRangeCheck` and `GetPlotByIndex` 0.03 M (structure, together
1.65 M, 16 %); the plot's state reads (`GetTerrainType` 0.76 M, `GetPlotType` 0.61 M, `GetFeatureType` 0.48 M,
`IsImpassable`, `IsLake`, `IsFreshWater`, `GetResourceType`, `IsWater`, ...: 3.54 M, 35 %), `Plot.CalculateYield`
1.64 M (16 %), `Map.Rand` 0.13 M [L].

### 22.5 Plan after the profile (ticket 5488, proposed to the MC 2026-12-11; nothing built yet)

Every crossing the proxy does not make saves about 2.3-2.5 us of the 2.86 us (the stamps' 0.13 us out; what a local
answer costs instead is not measured) [I from 22.4]; every 0.1 us taken off a crossing saves about 1 s a map.
1. **Step 2a, map dimensions in the proxy (exact).** `Map.GetGridSize`, `Map.IsWrapX`, `Map.IsWrapY` answered from a
   per-function reply kept in the proxy and checked against the server in a `local_verify` run. 3.12 M crossings a map:
   **about 7-8 s a map** [I]. Independent of the UI-Lua mirror (shadow-only in releases) and of its epoch rule (any
   impure call drops it; the map script interleaves `Set*` calls). **Open point, the drop rule [C on
   `proxy/src/proxy_local.cpp` `PlotGenBefore`]:** the proxy's existing plot-generation mark moves at the start and end of
   the engine's Init/Read/Uninit, map Init and database calls and keeps nothing while one is in flight, but the map script
   runs INSIDE the in-flight `ICvGame2::Init`, after the DLL's own `CvMap::init`, which the proxy does not see. So an
   exact answer needs a map signal from the server: a word (grid size, wrap flags and the plot array's address, or a
   counter) that the server writes after every served call (into the shared block beside the turn block, or appended to
   every Lua reply) and the proxy compares before it answers. DLL code runs only inside a served call, so a word read
   after each one is current [I: the design to be checked]. A wire or shared-block change: both sides ship together (5283).
   (Resolved 2026-12-11 by 22.6, replacing the map word: DLL code also runs between the nested calls of one served
   engine call, and the server cannot read the plot array's address cheaply; the rule is a proxy-side generation.)
2. **Step 2b, map structure in the proxy (exact).** `Map.GetPlot(x, y)` (the plot instance of a cell, or nil),
   `Map.PlotDirection`, `Map.PlotXYWithRangeCheck`, `Map.GetPlotByIndex`, `Plot.GetX/GetY/GetIndex`: functions of the
   map's dimensions and wrap only, constant for a map's life (plots are made at map init); the same drop rule as 2a.
   1.65 M crossings a map: **about 3-4 s** [I; a GetPlot answer still pushes the instance, about the `post` cost].
   The same map word as 2a (the plot array's address covers a re-made map of the same size).
3. **Step 2c, a cheaper crossing (every Lua call, UI and turns too).** From 22.4's table, the parts that are bookkeeping
   rather than work: the server's OnCall prelude and tail for kRt_LuaCall (an argsCopy vector per call, two `Now()`,
   budget and served scopes: 0.41 us), the callee's decode (a new C closure pushed per call; a cached one per id: up to
   0.27 us), the proxy's `recv` (QPC, ring copy, a heap `std::string` per reply: 0.25 us), `enc`'s Begin bookkeeping and
   `pre`'s PhaseWord and FlushReleases (0.47 us together). A guess of 0.6-1.0 us off each crossing [I]: 3-5.5 s a map
   on what 2a and 2b leave (5.5 M), 6-10 s a map without them. Larger change on the hot path of every Lua call; each
   part needs its own failing-first test and the 5242/0313 epoch behaviour kept. (The MC, #40501: its own ticket 5491.)
4. **Step 3, the map script in the server's own Lua** (direct mode; removes every crossing of the map script, so the
   whole 23.5 s): the Architect's question through the MC (MC #39821), not started.
Expected after 2a + 2b: the map script about 34 -> 22-24 s on this map (stamps out: about 31 -> 20-21 s), a restart
about 54 -> 43 s against stock's 30 s [I]; with 2c too, about 37-40 s. The acceptance stays 5471/5482's series (runbook
3.5f, n >= 8 per arm, S and F alternating) and D239 (no save change: these answers are Lua-call replies only).

### 22.6 Steps 2a and 2b built: the map answers (ticket 5488, 2026-12-11, account B; MC OK #40501)

**What [C, `proxy/src/proxy_mapanswer.h`, `proxy_lua.cpp` `MapAnswer` / `MapKeep`, `proxy_rt.cpp`].** Proxy only; no wire,
server or save change. By the name the proxy learns for a DLL function id (`NoteFuncName`):
- `Map.GetGridSize`, `Map.IsWrapX`, `Map.IsWrapY` (kDims): the DLL reads no argument (CvLuaMap.cpp of the pin 22a12e2bc:
  lGetGridSize, lIsWrapX/Y only push the map's values), so a call with no argument or with one plain table (the colon
  call's library self, kLLib) is one key; an instance or any other argument crosses.
- `Map.GetPlot`, `Map.PlotDirection`, `Map.PlotXYWithRangeCheck`, `Map.GetPlotByIndex` (kCoords): kept only when 1-5
  arguments are all integral numbers in int32 (the key is those values); a colon call (the DLL would read the table as x)
  or a fractional, string, nil or missing argument crosses.
- `Plot.GetX`, `Plot.GetY`, `Plot.GetIndex` (kPlotSelf): one plot instance, keyed by its token (one (type, server pointer)
  for the process, never reused).
Only a status-0 reply of at most 40 bytes is kept (never an error or a table); a hit pushes the kept bytes exactly as the
crossing's reply (`PushReplyBytes`). One direct-mapped table of 16,384 slots (80 bytes each, 1.25 MB) per EXE thread
that asks these functions, made on its first such call, freed at thread detach and at unload. On only with
`local_answers=1` (vpproxy.ini, the default; `0` makes every call cross as before). With `local_verify=1` every answer
is also asked of the server (a pure read: `ForcePureNext`) and compared; a difference is a LOUD line (the first 20) and
the server's reply is used. The report line `local: map answers (ticket 5488): answered here N, kept N, misses N, not
keyable N, another thread's engine call in flight N; local_verify checked N, mismatches N` is in vpproxy.log at exit.

**When an answer is exact: the generation rule [C on the pin, I on the reasoning].** The map's size, wrap and plot array
change only in C++ paths: `CvGame`'s init (`kMap.init`, CvGame.cpp 540-589, after the map script's `GetMapInitData`
crossing at 586), `CvMap::reset/uninit/init/Read`, reached from the engine's game, map and World Builder calls; no Lua
function of the DLL reaches them (grep of `CvGameCoreDLL_Expansion2/Lua` for the map's init, reset, uninit, read: none).
DLL code runs only while an EXE thread waits in a call into the server. So:
- the generation moves when an engine call (every method but `kRt_LuaCall`, `kRt_LuaSweep`, `kRt_LuaRelease`,
  `kRt_LuaDescribeType`) is sent and when it returns (`ProxyRt::End`, also on unwinding), and at the start and end of
  every call the DLL makes out to the EXE (`OnCall`): DLL code of an engine call in flight may have changed the map before
  it called out, and runs again after;
- an answer is kept and given only in the generation it was read in, and only while no OTHER thread has an engine call
  in flight (that thread's DLL code could be changing the map right now); the asking thread's own engine call in flight is
  waiting on this very thread, so its DLL code is not running. The map script runs inside the served `CallCFunction`
  while `ICvGame2::Init` is in flight on its own thread: it is answered.
- a reply read during a crossing in which the generation moved (the DLL called out meanwhile) is not kept.
**Across Restart Game:** the restart's engine calls (the game's Uninit and Init, the map's Init) move the generation at
their start and end and at every call out in between (the map script's `GetMapInitData`, then the map script after
`kMap.init`), so nothing read before the new map is answered after it, even when the new map has the same size and its
plot array the same address. **Across a load:** the same through the engine's Read calls. **Across threads:** an answer
is never given while another thread has an engine call in flight [I: a UI-thread read racing the main thread's map init
would be a race on stock too]. Offline evidence: `proxy/tests/mapanswer/test_mapanswer.py` (below).

**Offline evidence [L, 2026-12-11, workstation, `quietlock.py run`].** `proxy/tests/mapanswer/test_mapanswer.py`
(stock Lua 5.1.4 from source; a model of LuaCallImpl's call path and a fake map server): 13/13, 40/40 checks under
clang-cl -m32 (the proxy's toolchain) and MSVC ASan x86; its failing-first arm (`-DMAPANSWER_TODAY`, every call crosses
as before 5488) fails exactly its 9 `[5488]` checks (one crossing for two calls of GetGridSize, Map:IsWrapX, IsWrapX
after Map:IsWrapX, GetPlot, PlotDirection, GetPlotByIndex, Plot.GetX, inside the thread's own engine call, and not
keeping a reply read across a served call) and no other. The exactness checks hold in both arms: Map.Rand, fractional,
colon-call, string, out-of-range and missing arguments, an instance as GetGridSize's argument, Lua errors and replies
over 40 bytes always cross; after an engine call that resized the map, after a Restart-like engine call that re-made the
plot array at the same size, and after a served call, the next call crosses and gets the new value; another thread's
engine call in flight stops every answer and keep; a slot collision replaces the old key. Output
`server/evidence/5488/test_mapanswer.txt`. Fix build (0.1b8 cut + 5482 + 5488: `build_5488.sh prepfix` / `fix`, 120 s,
proxy 96fccab7...) and the branch's proxy against the DLL lock (`branch_check.sh`, 43 s) both compile.

**Live [L, 2026-12-11 08:49-09:22 EST, MC SLOT GO #40545; data `server/evidence/5488/slot2/`].** 5482's setup
(c5h-551-mpk2, VP 5.5.1 modpack, Huge Continental_Drift copy, seeds 5471), beside impl-5480's SLOT on c5h-551-a; a
workstation series without the quiet lock: an indication under COMMON 23. **Verify launch (V):** the fix with
`local_verify=1`, a new game and 2 restarts (3 maps): the server answered every map answer again with the would bit; its
`proxy-lua-calls.tsv` `would_hit` column counts the checked answers: GetGridSize 3,355,483, IsWrapX 2,849,161, IsWrapY
2,771,937, GetPlot 2,862,872, PlotDirection 639,628, GetX 113,403, GetY 113,436, GetIndex 45,203 (12.75 M), 0 LOUD
lines, so 0 mismatches. (The proxy's own counter line is written only at an orderly exit, which the harness's stop does not
give; the LOUD line is written at once.) PlotXYWithRangeCheck and GetPlotByIndex were answered 0 times in this script
(every key read once). **Series F S F S** (F = the fix, `local_verify` off), each a new game and 4 Restart Game clicks:

| Restart Game, click -> Continue | n | mean | sd | min-max | 95 % interval |
|---|---|---|---|---|---|
| stock (S) | 8 | **29.0 s** | 1.3 | 27.5-30.8 | +-1.1 |
| 0.1b8 + 5482 + 5488 (F) | 8 | **41.4 s** | 1.9 | 39.8-45.4 | +-1.6 |
| F - S | | **+12.4 s** (95 % CI 10.6-14.1, Welch df 12.5), ratio 1.43 (was +23.6 s, 1.78 with 5482 alone) | | | |
| 5482's F (53.8 s, 06:36-07:05, another session) - this F | | 12.4 s (95 % CI 9.9-14.9) [indication] | | | |

The map script's span (Lua.log): F 20.4-25.2 s (mean 21.6 over 10 maps; 5482: 31.3), S 6.8-8.3 s (mean 7.5). Crossings per
launch (F1, 5 maps; 5482's F1 in brackets; the restarts' maps differ between launches): GetGridSize 450 (5.58 M), IsWrapX
46,279 (4.79 M), IsWrapY 249 (4.61 M), GetPlot 0.93 M (5.68 M), PlotDirection 0.16 M (1.20 M), GetX 0.19 M (0.38 M), GetY
0.19 M (0.38 M); so about 21 M crossings fewer per 5 maps, about 4.2 M a map, and the map script 9.7 s shorter: about
2.3 us a crossing, as 22.4 measured [L counts, I per-crossing]. The 12.4 s left: the 6.1 M other crossings a map (plot
state reads and CalculateYield) at about 2.3 us: ticket 5491 (a cheaper crossing) and step 3 (the Architect). D239: no
save, wire or server change (the server binary of the F arm is 5482's code; only the proxy changed).
**Not verified:** other map scripts (Crescent, Pangaea, ...) and other sizes; a load of a save (the rule is argued, not
run: a load's engine calls move the generation); the UI's calls of these functions during play (answered only while no
other thread has an engine call in flight); the release build with PGO.

### 22.7 Step 2c built: a cheaper crossing for every Lua call (ticket 5491, 2026-12-11, account B)

**What [C, branch task-5491-cheaper-lua-crossing].** Bookkeeping taken off each crossing on both sides; no wire, save or
answer change (the same bytes reach the DLL and come back):
- **Server, the callee (`dfn`):** `DecodeCallee` (srv_remote_lua.cpp, for kRt_LuaCall and kRt_LuaSweep) pushes a DLL
  function's closure kept in the scratch state's registry (`srv_lua_callee.h` Cache: one `lua_rawgeti` by a ref per id)
  instead of `FuncOf` under the function table's SRW lock and `PushFunc`'s new closures (1 for a plain C function, 2 for
  upstream master's wrapped form, 4 for an aux method; 40, 96 and 208 bytes of Lua heap per call in the unit test). Exact
  because an id's (f, wrapper, aux) never changes, `protectedWrapperAux` only reads its upvalue, and no DLL function
  touches its environment (no `LUA_ENVIRONINDEX`, `lua_getfenv`, `lua_setfenv` in CvGameCoreDLL_Expansion2 at the pin
  22a12e2bc [C, grep 2026-12-11]). A function passed as an argument is still built per value.
- **Server, the error handler (`pcall`):** `LuaPCall` (srv_lua.cpp) pushed a new C closure of `LuaTraceback` for every
  protected call; now one per Lua universe, kept in the registry under a light-userdata key (`PushKeptCFunction`); the
  handler and its text are the same.
- **Server, OnCall (`din`, `dout`):** the private copy of a served call's arguments (srv_rt.cpp) is on the stack up to
  256 bytes (`ArgsCopy`; every map-script call is a few dozen bytes) instead of a `std::vector` per call; `Count` finds
  kRt_LuaCall's totals by a kept pointer (an `std::map` node, never erased) instead of a map lookup per call.
- **Proxy, the reply (`recv`):** `SendLuaCall` copies the reply into `ReplyBuf` (proxy_luacrossing.h: 256 bytes inline)
  instead of a `std::string`; the VC9 string holds 15 bytes inline, so a number's reply (20 bytes) or a boolean's (16)
  allocated and freed a heap block per crossing.
- **Proxy, the release flush (`pre`):** `FlushReleases` reads the channel's queued count first and takes the Lua lock only
  when something is queued (`ReleaseQueue`); a count read just before another thread's push delays that release to the
  channel's next call, as if the push had come just after the flush.
- **Proxy, an instance argument (`enc`):** every instance (the plot of each plot read) is encoded through `TokenLookup`,
  which read the token's (type name, server pointer) from a `std::vector` under the Lua lock. Tokens are never removed or
  changed, so they now live in chunks that never move (`TokenStore`): `TokenFor` appends under the lock and publishes the
  count after the entry; `TokenLookup` reads the count, then the entry, with no lock. (A store of 16.7 M tokens; a full
  store gives token 0, an unknown instance, where the vector had no bound: never reached by a game.)
Not changed, and why: `PhaseWord`'s `IsCanonHandle` (a critical section and a set lookup) runs only while no impure call
is in flight, so never during the map script (ICvGame2::Init is in flight); it is in proxy_local.cpp, outside the ticket.
(Taken off by ticket 5501, 22.8, with LuaStatAdd's interlocked adds; the wrapper's nested protected call was tried
there and dropped for no gain.)
ProxyRt::Begin/End's per-call steps (TLS, role, epoch and generation marks, QPC) are each a few nanoseconds and carry the
5242/0313 epoch rules; left as they are.

**Offline evidence [L, 2026-12-11 09:4x EST, workstation, `quietlock.py run`].** `server/tests/remote/luacrossing`
(callee_unit.cpp against stock Lua 5.1.4, x64): 13/13; its failing-first arm (`-DLUACALLEE_TODAY`, the code before 5491)
fails exactly its 10 `[5491]` checks (the same closure on the second call and no heap for it, for each of the three shapes;
100,000 calls keep 3 closures; the handler made once and kept; 1,000 argument copies of 60 bytes with no allocation) and
no other: the results, a Lua error's message, the traceback text and the stack are the same in both arms; 26/26 under
clang-cl x64 and under MSVC ASan x64. `proxy/tests/luacrossing` (luacrossing_unit.cpp): 12/12; the failing-first arm
(`-DLUACROSSING_TODAY`) fails exactly its 5 `[5491]` checks (replies of 16, 20 and 40 bytes with no allocation; empty
flushes and token lookups without the lock); the bytes of replies of 0 to 300,000 bytes, a reused buffer, two threads
pushing 200,000 releases against a taker (each taken exactly once), 10,000 tokens over two chunk boundaries, and lookups
racing 100,000 appends (never an incomplete entry) hold in both arms; 19/19 under clang-cl -m32 and MSVC ASan x86. Outputs
`server/evidence/5491/test_luacrossing_server.txt`, `test_luacrossing_proxy.txt`.

**Verify launch [L, 2026-12-11 12:40-12:59 EST, MC #40728, data `server/evidence/5491/live/`].** 5482's setup
(c5h-551-mpk2, VP 5.5.1 modpack, Huge Continental_Drift copy, seeds 5471), the 0.1b8 installer laid and its proxy and
server swapped by SHA-256 for `build_5491.sh fix` (the 0.1b8 cut + 5482 + 5488 + 5491; proxy b3c46d23..., server
a4d37ef4...), `local_verify=1`, a new game and 2 Restart Game clicks (3 maps); beside two other games and a render build
(no quiet lock). The server answered every map answer again: `would_hit` 12.89 M (GetGridSize 3,385,857, IsWrapX
2,857,295, IsWrapY 2,780,352, GetPlot 2,889,115, PlotDirection 690,947, GetX 117,945, GetY 118,035, GetIndex 53,557), 0
LOUD lines in vpproxy.log and server.log: 5488's map answers stay exact with 5491. The map script took 25.0, 26.7, 23.7 s
against 5488's V1 32.0, 32.0, 31.4 s (the same verify setup and seeds, a quieter machine then) [L, indication]. The
server's handler time per kRt_LuaCall (`proxy-lua-calls.tsv`, the kRt_LuaCall case from entry to result, not OnCall's
prelude and tail) fell by 0.45-0.51 us for each of the nine functions with over 100,000 calls, call-weighted 0.940 ->
0.463 us (`luacalls_cmp.py`, `live/luacalls-V1-vs-5488-V1.txt`): more than 22.4's `dfn` (0.27 us), because the
handler's span also holds LuaPCall's handler closure and the garbage collection of the closures no longer made [I: the
profile below splits it]. The first launch at 12:34 hung before its main window (no box, the harness stopped it at
12:36); the same build launched normally at 12:40 [L: the shim log stops at the driver's start-up, before the proxy is
loaded, while two other games started; not this change].

**Live, per-crossing profile [L, 2026-12-11 16:20-16:44 EST, MC GO #40878/#40883, data `server/evidence/5491/live/`
(`luaprof-P*.txt`, `profcmp.txt`, `restarts-P*.tsv`, `mapspans.txt`)].** c5h-551-a on C: (VP 5.5.1 mods form, EXE
26577625, 2560x1440), seeds 5471, the Huge Continental_Drift copy, the 0.1b8 installer laid and swapped per launch;
B = `srv-base-diag` (0.1b8 cut + 5482 + 5488 + 5488's LUAPROF5488 stamps), A = `srv-fix-diag` (the same + 5491).
Machine: F: saturated (not used), C: idle, W328's render build on F: beside. Launches B A B A; the run was cut at
16:44 by the owner-plays HOLD #40888 (B3 kept 2 maps, A4 1 map), so B has 7 maps, A 6. 5488's analyzer
(`luaprof.py`) and `profcmp.py` (mean over maps, Welch 95 % interval), us per crossing:

| segment | B (before) | A (after) | A - B (95 % CI) |
|---|---|---|---|
| proxy own (pre+enc+send+recv+post) | 1.069 | 0.823 | -0.246 (-0.262 .. -0.230) |
| of which recv (the reply copy) | 0.262 | 0.169 | -0.094 |
| of which pre (token lookups, releases) | 0.215 | 0.162 | -0.053 |
| transport | 0.381 | 0.367 | -0.014 (-0.028 .. 0.000) |
| server around the DLL call (din+dfn+dargs+res+dout) | 1.025 | 0.814 | -0.211 (-0.235 .. -0.188) |
| of which dfn (the callee) | 0.272 | 0.208 | -0.064 |
| of which dout (OnCall's tail, the args copy freed) | 0.243 | 0.146 | -0.097 |
| pcall | 0.706 | 0.700 | -0.006 (-0.133 .. +0.122) |
| whole crossing (incl) | 3.463 | 2.978 | -0.485 (-0.657 .. -0.313) |
| map span per crossing | 4.257 | 3.757 | -0.500 (-0.705 .. -0.294) |

The map script took 23.6 s per map in B and 20.2 s in A (-3.4 s, -14 %, CI -4.9 .. -1.9). Restart Game, click to
the load screen's Continue, in the same launches: B 42.7 s (sd 1.3, n 5) against A 38.1 s (sd 0.3, n 4), -4.6 s
(-10.8 %, Welch CI -6.2 .. -3.0) [L, stamped builds, small n; B3's second restart, ended by the owner's kill, is left
out]. Why it moved: every part 5491 changed fell (the reply copy into a fixed buffer: recv -0.09; lock-free token
lookups and the empty release queue: pre -0.05; the kept callee: dfn -0.06; the args copy without a heap block: dout
-0.10 and din -0.03), while the parts it did not touch stayed (transport, pcall: the kept traceback handler is within
pcall's noise, sd 0.12). The whole crossing fell 0.49 us, about 14 %, the same share as the map span. dfn kept 0.21 us:
the callee's peek and `lua_rawgeti` are cheaper than a fresh closure but not free.

**Live, 5482's series S/F [L, 2026-12-11 20:14-20:44 EST, impl-5491b, MC SLOT GO #40994, START #41030, END #41032;
data `server/evidence/5491/live/restarts-series.tsv`, `series-results.txt`, `mapspans-series.txt`].** c5h-551-a on C:
(VP 5.5.1 mods form, EXE 26577625), seeds 5471, the Huge Continental_Drift copy, 11 AIs, quick, Prince; arm F = the 0.1b8
installer laid, its proxy and `VP64Server.exe` swapped by SHA-256 for `srv-fix` (0.1b8 cut + 5482 + 5488 + 5491, no
stamps; proxy b3c46d23..., server a4d37ef4..., built 10:13 with catalogue hash d4846b03693a089f, the one main had before
e9f8d4d19), put back and removed after each F launch; arm S = stock. Launches F S F S, each a new game and 4 Restart Game
clicks; `stats5491.py`. Machine: no registered job and no other SLOT or GAP open on the desk the whole time, C: 99.6-99.9 %
idle, F: 99.3 % idle at the start (typeperf); no quiet lock taken (a workstation series: an indication under COMMON 23,
the arms alternate).

| Restart Game, click -> Continue | n | mean | sd | min-max | 95 % interval |
|---|---|---|---|---|---|
| stock (S) | 8 | **27.7 s** | 1.1 | 25.9-29.1 | +-0.9 |
| 0.1b8 + 5482 + 5488 + 5491 (F) | 8 | **36.0 s** | 1.3 | 34.3-38.0 | +-1.1 |
| F - S | | **+8.2 s** (95 % CI 6.9-9.6, Welch df 13.6), ratio 1.30 (22.6, 5488's series: +12.4 s, 1.43) | | | |
| 5488's F (41.4 s, 08:49-09:22, c5h-551-mpk2 on F:, modpack form) - this F | | 5.5 s (95 % CI 3.7-7.2) [indication: another copy and session; its S was 29.0 s, this S 27.7 s] | | | |

New game, launch to Continue: F 129.5 / 121.3 s, S 108.5 / 107.9 s. The map script's span (Lua.log, 5471's
`mapspans.py`): F 15.7-18.1 s (mean 16.5 over 10 maps; 5488's F 21.6 on c5h-551-mpk2), S 6.8-7.9 s (mean 7.4). Over the
restarts' maps only, F 16.5 s and S 7.3 s, so the rest of a restart is about 19.5 s in F and 20.4 s in S: **the whole
remaining gap (+8.2 s) is still the map script** (+9.2 s), the rest equal within the series' noise [L spans, I split].
Why it moved: the gap fell by 4.2 s against 5488's series (+12.4 -> +8.2 s, the stock arms of the two sessions within
1.3 s), in line with the stamped profile above (map script -3.4 s a map from 0.49 us off each of about 7 M crossings);
the unstamped map script fell more (21.6 -> 16.5 s, -5.1 s) than the stamped one, partly the other copy (C: and the mods
form here, F: and the modpack in 22.6) [I: not separated; a same-copy B/A series without stamps would split it]. The 8.2 s
left are the crossings that remain (about 7 M a map, each about 2.98 us with the DLL call in the stamped profile) against
stock's in-process calls [I]: step 3 (22.5).
Seen in every F launch, not caused by 5491 [L, 2026-12-11]: after each Restart Game, the render's live reload refuses
the new map's terrain window ("the EXE's field: ... GridHeightmap object: BadLayout: grid object: ready byte +0x09 is 0")
and the proxy's ice reload answers "ice GRID MISMATCH ... the grid differs from the request in 247-267 plots ... nothing
written" (one per restart; 12 and 15 LOUD lines in F1's and F3's render.log). impl-5491's B launches (no 5491) at 16:20
show the same 4 ice lines per launch. Not investigated here (outside the ticket); the server then keeps drawing the ice it
has (D118 line in render.log). A follow-up candidate for the restart path of the live reload.
*Also at a new game, 2026-12-20 [L] (ticket 5872, job 20261220-161242-616e, oldpc, 0.1b9h1's set):* a NEW GAME on a smaller map after a save of 180 x 94 in the same session (over the main menu) gives
one "ice GRID MISMATCH ... the ice grid is 66 x 42, the request's map 180 x 94" (56 x 36 for the second new game) and two farm-decal lines (`../06-tooling-and-workflows/live-options.md` 6.12) under the load's
screen, each time. Whether the player sees wrong ice or waves in that new game was not looked at; no ticket has this case yet.
*The farm-decal lines (ticket 5919, 2026-12-21):* the order read from this job's `server.log` and the fix (the farm producer holds the new map's table until its field) are in `../05-graphics-composition/farm-fields-layout.md` 21; the ice line is not that ticket's.
*The new-game case read (ticket 5888, 2026-12-20, impl-5888, account B; code at main 8c9c6e8a7; the 5872 job's logs
`C:/c5-64bit-work/5872/live2/server.log` and `vpproxy.log`, 0.1b9h1's set + 4b929ecba).* Verdict: **a harmless line; the
player sees no wrong ice from it** [C for the code path, L for the order of events in that job, and L by the picture check
below].
- *The live check [L, 2026-12-20 17:05-17:16 EST, account B, SLOT #53679 under DESK OVERRIDE #53678; c5h-551-b (VP 5.5.1
  mods form, EXE 26577625) with the 0.1b9h2 installer laid; `server/evidence/5888/drv5888.sh`, `ice5888.lua`; data
  `server/evidence/5888/live-20261220.txt`].* No big save is needed: session 1, a new Small Continents game (66 x 42; its
  ice: 2 chunks, 130,396 triangles), then a NEW Tiny Pangaea game over the main menu (56 x 36) gave the same line:
  "request 1 (server load seq 3, map 66 x 42, 392 ice plots): ice GRID MISMATCH (0 set, 0 cleared, Ice_Reload 0.0 ms) ...
  the ice grid is 56 x 36, the request's map 66 x 42" (posted 5.3 s before, during the new map's script, "23 to flip"). The
  Tiny map's ice tap mesh in that session: 1 chunk, VB 494,328 B, IB 590,298 B, 98,383 triangles. Session 2, a fresh EXE
  with the Tiny game's save loaded first: the SAME mesh (1 chunk, 494,328 / 590,298 B, 98,383 triangles) and no GRID line.
  Pictures of the same polar plot (28,33, chosen by the script, revealed in both): the same floes; mean absolute
  difference over the ice band 2.73 of 255, 0.12 % of its pixels over 24 (water and cloud animation). So the condition is
  only "a game of another size before a new game in the same EXE session", any sizes.
- Which grid keeps the big size [C]: neither. The line is the proxy's (`proxy/src/proxy_livereload.cpp` `WriteIce`): "the ice
  grid" is the EXE's ice object's W x H (Ice + 0x94 / + 0x98), already the NEW map's (66 x 42); "the request's map" is the
  server's request (`vplr::Section::mapW/mapH`, from `IceWaves::onLoad` of the OLD load, seq 3, 180 x 94). The request is old,
  not a grid.
- Why an old request exists [C + L]: the server kept load 3's field until the new map's field came (268.0 s). At 258.565 s the
  new game's map script started in the hosted DLL (`CreateLuaThread(Map Script)`); at 258.880 s load 3's ice follower posted
  "710 ice plots, 112 to flip" (map B: 778, 186). The DLL's `GameplayFeatureChanged` for the NEW map's plots goes through
  `srv_remote_objects.cpp` -> `SrvRemoteFeed::OnFeatureChanged` -> `SrvFeed::UpdatePlot(new map's plot index)`, which writes
  into whatever table is current: still load 3's 180 x 94 table until the new snapshot at `SetupGraphical` (264.356 s,
  `srv_feed.cpp` `UpdatePlot`: only `index < t.size()` is checked). So load 3's table took the new map's features at the new
  map's indices [C path; I that the map script's feature calls are what fired, from the timing; the decal set of load 3 also
  re-baked tiles at 258.9 s]. The proxy serves a request only on an InGame frame (`ReloadFrame`, the bridge's
  `LocalMachineAppUpdate`), so it waited through the load screen and was served on the new game's first frame (264.618 s).
- What the proxy did [C, L]: `Serve` probes `Ice_Reload` without calling it, then `WriteIce` compares W x H FIRST and returns
  `kGridMismatch` before any byte of the grid is read or written; `Ice_Reload` is called only on `kOk`. The log says it: "0 set,
  0 cleared, Ice_Reload 0.0 ms". The EXE's ice for the new map is the one its own CreateTerrain built from the new map.
- What the server did after [C, L]: `IceWaves::answered` keeps `m_exeIce` (0 + 0 != 112 flips) and sets `m_iceFailed` for
  load 3 only (LOUD line at 265.142 s); load 6's `IceWavesLoad` (268.08 s) runs `onLoad`, which clears `m_iceFailed`,
  `m_inFlight` and the request, and the link's `m_posted` was already 0 after `poll`. So ice following is NOT switched off in
  the new game. The ice the server draws is a copy of the EXE's own mesh (the ice tap, `../05-graphics-composition/polar-ice.md`
  9): "ice: generation 2 (load 6) applied: 2 chunks, 126246 triangles" at 267.05 s (map B: 1 chunk, 93,058), a new mesh for
  the new map; the big save's mesh was byte-for-byte the same size at each of its loads (2,352,088 B, 212,540 triangles).
- Edge cases [C]: had the answer come after the new load's `IceWavesLoad`, `answered` returns an empty line (not in flight),
  and a new post in between is refused once with "a request is unanswered" (LOUD) until the answer is taken: still nothing
  written. Restart Game (same W x H, 22.7 above) passes the size check and is stopped by the flip count ("differs in 247-267
  plots"): a stale request writes only if the proxy's count of differing plots equals the server's expected count by chance
  [I: same root, the new map's feature messages in the old table at the same indices; not proven live].
- Fix (design only, none built; for the MC; BUILT 2026-12-20 by ticket 5891 as the root fix, next paragraph): the root is the feed, not the ice: plot messages of a new game reach the
  previous game's table between the new game's start and its snapshot. Proposal: the feed marks its table stale when a new
  game's map generation begins (the server sees `ICvGame1::Init` / the map script's `CreateLuaThread`), and `UpdatePlot`
  then counts and drops (or keeps in `g_pending` as before a first table) every write until the next snapshot. That removes
  the stale ice request, the 22.7 Restart Game ice and terrain-window lines (same path, [I]) and load 3's decal re-bakes under
  the load screen. Estimate 3-4 h with a feed test (a write between the stale mark and the snapshot does not change the
  table) and one live new-game pair. Smaller alternative (cosmetic, 1 h): the proxy answers a W x H mismatch with a new plain
  result "another map's grid" and the server logs it without LOUD when a newer table is already in the feed; it keeps the
  root.

*The fix: the feed's stale mark (ticket 5891, 2026-12-20, impl-5891, account B; MC YES #53851 and #53858; branch
task-5891).*
- *Root [C, DLL at the pin's source b44ba16e5, server at main ffdde0559].* `CvGame::init` (CvGame.cpp 193) runs `InitMap`
  (583-593: `CvMap::init`, then `CvMapGenerator::GenerateRandomMap`, the map script, or the World Builder map) INSIDE the
  one EXE call `ICvGame1::Init`. Its `GameplayFeatureChanged` (only from `CvPlot::setFeatureType`, CvPlot.cpp 7710) and
  `GameplayPlotStateChange` notifications reach `SrvFeed::UpdatePlot`, which wrote into the published table whenever
  `index < size` (only an empty table kept layout in the pending set). Those writes marked `changedPlots`; the render host
  passed them to `Scene::liveTerrainStep` (srv_liveterrain_scene.cpp 519-526) while it still held the previous load, so
  `IceWavesPoll` posted a request of the previous game's W x H (another size: GRID MISMATCH; the same size, Restart Game:
  the flip count) and `m_live->onTable` built a window under the load screen (the BadLayout refusals above: the same
  step, [I] until the live run below). Also [C]: on a same-size snapshot `BeginSnapshot` carried the previous game's
  layout fields (routes have no getter) into the new table. A save load (`ICvGame1::Read`) restores plots raw (CvPlot's
  serializer reads `m_eFeatureType`, CvPlot.cpp 14019): no feature write and no ice request from a load; layout
  (`ICvMap1::UpdateLayout`) and fog (`GameplayFOWChanged`, only while graphics are initialised) writes may still come
  before the load's snapshot [I: when the EXE calls them is not read].
- *What changed [C].* `SrvFeed::MarkTableStale()` / `TableStale()` (srv_feed.cpp, srv_feed_server.h): from a mark until a
  snapshot that BEGAN after it ends, `UpdatePlot` outside a snapshot acts as before a first table (layout fields kept per
  index and applied by `EndSnapshot`; getter fields dropped, counted `Counters2::staleDropped`; no record and no
  `changedPlots` change), `SetPlot` outside a snapshot is dropped, and `BeginSnapshot` carries nothing over
  (`staleCarrySkipped`); a mark during a snapshot keeps the table stale for the next one. `SrvRemoteFeed::OnNewGame(what)`
  marks it and logs "feed: a new game or a load begins at ICvGame1::Init|Read: the W x H plot table is the previous game's
  and is marked stale ..."; called by a new hand-written `ServerHook_ICvGame2_Init` (srv_remote_main.cpp; no wire or
  catalogue change) and at the start of the existing `ServerHook_ICvGame2_Read` (srv_remote_savevariant.cpp).
  `AtLeaveUpdateBody` takes a snapshot while `TableStale()`, so a game whose load snapshot never came (no active team, a
  failed grid read, `feed_load_snapshot=0`) gets one at its first Update, ONE per mark; with no Update (menu, a failed
  Init or Read) nothing writes plots and the readers keep the last published table; the next mark simply marks again.
  The snapshot that ends a mark logs "feed: the new game's snapshot (W x H, under the load screen | at an Update) ends the
  stale mark: cleared; since the start N marks, ... getter writes dropped, ... layout writes kept for it, ... applied".
- *Offline [L, 2026-12-20 22:00-22:05 EST, GAP START #53886 / END #53891 under DESK OVERRIDE #53880,
  `server/evidence/5891/gap5891.sh`, outputs `C:/c5-64bit-work/5891/b/`].* `run_feed_test.py --asan`: 348 checks (351 with
  --no-winsqlite3), ASan clean; its new failing-first arm (`-DFEED_STALE_TODAY`: the mark a no-op, the code before 5891)
  fails exactly 16 checks, all in `TestStaleMark` ([5891]: the new map's ice reaches the old table, its layout too, the old
  game's layout is carried into a same-grid snapshot, a mark during a snapshot, two marks). `run_remote_feed_test.py
  --asan`: 442 checks, ASan clean; arm fails 11, all in `TestNewGameMark` (the stand-in game: a feature write after the
  mark leaves the table; the first Update snapshots on the same turn and grid; three more Updates do not; a mark whose
  grid cannot be read is kept until an Update can read it; the load's snapshot under the load screen ends it).
  `run_ui_record_test.py`, `run_rt_ring_test.py` OK. VP64Server.exe for the live swap: 0.1b9h2's cut `51ff1e4a6` + the
  branch's `server/src` diff against `src-cd49e5a20` (fingerprint 965bd0ba = the pin) and 0.1b9h2's release-pgo deps,
  `--no-proxy --jobs 4`, 158 s, sha256 f9c0eacc63bd9c0b...; its generated dispatch calls `ServerHook_ICvGame2_Init`.
- *Live [L, 2026-12-20 22:12-22:24 EST, SLOT START #53909 / END #53913 under DESK OVERRIDE #53906; c5h-551-a on C: (VP 5.5.1
  mods form, EXE 26577625), the 0.1b9h2 installer laid and the branch's VP64Server.exe f9c0eacc swapped in by SHA-256;
  `server/evidence/5891/slot5891.sh` with `drv5891.sh`; logs `C:/c5-64bit-work/5891/run/inst-c5h-551-a/logs-s1`, `logs-s2`;
  record `server/evidence/5891/live-20261220.txt`].* Session 1: a new Small Continents game (66 x 42), then a NEW Tiny
  Pangaea game over the menu (56 x 36): **0 GRID MISMATCH, 0 LOUD** (5888's same sequence on 0.1b9h2: 1); the mark at
  Init held "1045 getter writes dropped" until the Tiny snapshot. Session 2 (fresh EXE): the Tiny save's ice mesh equals
  session 1's last (1 chunk, VB 493,880 B, IB 584,538 B, 97,423 triangles); the Small save loaded over the menu (another
  size), then again (the same size): 0 GRID, 0 LOUD, and its mesh equals session 1's Small (2 chunks, 126,369 triangles).
  Every save load: the Read mark ended by the load's snapshot with **0 getter and 0 layout writes** between them, so a
  load makes no stale write today [L] (the Read mark is harmless, kept as a guard). Marks = ends in both sessions (3, 3).
  No BadLayout line, also after Restart Game (22.7's 2026-12-11 runs had one per restart).
- *Restart Game still gives ONE GRID MISMATCH [L, same run]: a second window, not the map script.* At Restart Game (the
  same 56 x 36, another map) the mark held the map script's writes (158.378-163.918 s, 1524 dropped), but the new game's
  LOAD snapshot is published at SetupGraphical(63) (163.918 s) while the EXE hands over the new field only at 167.130 s
  (load seq 8). Between them `Scene::liveTerrainStep` still holds load seq 6 (the old map); a table of the same size fits
  it (`tableFits`), so the new game's table is taken as a live change of the old load: "request posted: ice (273 ice
  plots, 92 to flip ...)" at 163.939 s, answered against the new map's grid at 163.962 s ("the grid differs from the
  request in 63 plots, the server expected 92: nothing written", LOUD in render.log and the proxy's log), plus plain
  "change 4/5: wait for reload: TooLarge" lines of live terrain. Another size never fits, so only same-size new games
  (Restart Game; Tiny then Tiny) and [I] a same-size load of ANOTHER map meet it. The fix for it (the scene holds a table
  from a load snapshot newer than its field's baseline until the next field load) is ticket 5895 (p3, MC #53926, 2026-12-20; BUILT 2026-12-21 and proven live, next paragraph); 5891 merged with this item written as FAILED by its judge.

*The second window closed: the load snapshot's hold (ticket 5895, 2026-12-20/21, impl-5895, account B; MC-B #53915 design;
branch task-5895).*
- *What changed [C].* The feed publishes, in the same lock acquisition as the table, the generation of the newest snapshot
  taken under the load screen: `SrvFeed::MarkLoadSnapshot()` (the remote feed calls it in `AtLeaveUpdateBody` only when
  `bAtLoad`, just before `EndSnapshot`) and `SrvFeed::LoadSnapshotGen()` (srv_feed.h; 0 before the first). An Update's,
  an overflow's or a turn-jump's snapshot does not move it. `Scene::liveTerrainStep` now asks
  `liveterrain::PlanLiveStep` (new header `server/src/render/srv_liveterrain_scene.h`, header only) which steps run:
  each field load (step 2) takes the load snapshot generation in force as its baseline (`LoadSnapshotHold::onFieldLoad`);
  while the feed's generation differs from it, the poll holds step 3 (`onTable`) and passes `tableFits = false` to
  `IceWavesPoll`, which still takes an answer to an earlier request but posts none; the next field load ends the hold.
  Lines: "live terrain: load seq N: the feed published a load snapshot (generation G, table generation T, W x H) newer
  than this field's (B): ... wait for its field (ticket 5895)" once per hold, and "the field of the load snapshot the
  scene waited for (generation G; the previous field's B): ... N polls held (ticket 5895)" at its end. The generation is
  read after the residency's table, so a table of a newer load snapshot is never taken without it. The hold's state is
  kept per scene in srv_liveterrain_scene.cpp (as `IceWavesHolds`), so srv_render_scene.h is unchanged.
- *Why only a load's snapshot [I, from the code and the live order].* A hold ends only at a field load, so a snapshot
  that came after its own load's field would hold live terrain for the rest of that game (corrected 2026-12-21 by 5898,
  next paragraph: a hold now also ends at a 120 s bound; was "ends only at a field load"). Every load snapshot seen live
  (5891's 6 loads, 5895's 14) came 1.9-3.2 s BEFORE its field. A load whose snapshot is not taken under the load screen
  (no active team, no grid, `feed_load_snapshot=0`: the first Update takes it, 22.7's 5891 paragraph) moves nothing and is
  not held: there the field load can still take the previous game's same-size table as its baseline and the Update's
  snapshot is a step-3 change, as before 5895 (not met live; the test's "no load snapshot" case pins that behaviour).
- *Offline [L, 2026-12-20 23:49-23:55 EST, GAP START #53987 / END #53990 under DESK OVERRIDE #53979,
  `server/evidence/5895/gap5895.sh`, outputs `C:/c5-64bit-work/5895/b/`].* New
  `server/tests/render/liveterrain/scenehold/run_scenehold_test.py --asan` (the plan on the real srv_feed.cpp, driven as
  the remote feed and the render host drive it: 5891's Restart Game, a same-size save load, another size, two load
  snapshots before one field, an overflow snapshot, a load without a load snapshot): 28 checks, ASan clean; its two
  failing-first arms, each the code before 5895 in one place: `-DLIVE_HOLD_TODAY` (the scene never holds) fails 7 checks
  and `-DFEED_LOADGEN_TODAY` (the feed records no load snapshot) 9, all of them [5895]. `run_remote_feed_test.py --asan`:
  445 checks (3 new [5895]: an Update's snapshot is not a load's; the load's snapshot under the load screen publishes its
  generation with its table; the first Update's re-read is no snapshot); `run_feed_test.py --asan` 348/351, `run_ui_record_test.py`,
  `run_rt_ring_test.py` OK; 5891's arms unchanged (16 and 11 FAIL lines, all [5891]). VP64Server.exe for the live swap:
  0.1b9h2's cut `51ff1e4a6` + 5891's server/src diff + the branch's (patch -F3: the cut's liveTerrainStep lacks 5850's
  lines beside the change, the result read by hand), 0.1b9h2's release-pgo deps, `--no-proxy --jobs 4`, 142 s, sha256
  b1551513f5defbcd...; main's arm: 5891's f9c0eacc (main's server/src since 5891).
- *Live, failing-first on main's server [L, 2026-12-20 23:56 - 2026-12-21 00:10 EST, SLOT START #53991 / END #53992 under
  DESK OVERRIDE #53980; c5h-551-a on C: (VP 5.5.1 mods form, EXE 26577625), the 0.1b9h2 installer laid, f9c0eacc swapped
  in by SHA-256; `server/evidence/5895/slot5895.sh` pass m with `drv5895.sh` and the window reader `win5895.py`; logs
  `C:/c5-64bit-work/5895/run/inst-c5h-551-a/logs-m-s1..s3`; record `server/evidence/5895/live-20261221.txt`].* Three Tiny
  Pangaea maps (56 x 36; map seeds A 75084053, B 75156034, C 75223666). Session 1: new game A, then a NEW Tiny game B
  over the menu (Tiny then Tiny): "request posted: ice (256 ice plots, 76 to flip)" 22 ms after B's load snapshot, GRID
  MISMATCH "differs in 67 plots, the server expected 76", B's field 3.2 s later; Restart Game to C: the same (254, 93 to
  flip; 63 plots differ). Session 2 (fresh EXE): C loaded first, then A and B over the menu: each same-size load of
  ANOTHER map met the window too (the [I] above now [L]): 1 request and 1 GRID MISMATCH each. 4 stale requests, 4 GRID
  MISMATCH, 4 LOUD lines in all, every one inside a window; session 3 (B loaded fresh): none. The proxy refused each by
  its plot count, so the ice of each map still equalled its fresh load (A 93,532, B 91,994, C 94,445 triangles, 1 chunk).
- *Live, the fix [L, 2026-12-21 00:27-00:42 EST, SLOT START #53998 / END #54002 under DESK OVERRIDE #53995; the same copy
  and steps, the branch's b1551513 swapped in (pass f); logs `C:/c5-64bit-work/5895/run-f/inst-c5h-551-a/logs-f-s1..s3`;
  the same record].* Every same-size window held: Tiny then Tiny ("the feed published a load snapshot (generation 2, table
  generation 2, 56x36) newer than this field's (1)" 22 ms after the snapshot; its field 3.1 s later ended it, 426 polls
  held), Restart Game (861 polls), and both same-size loads of another map over the menu: 4 holds begun, 4 ended, **0 ice
  requests in any window, 0 GRID MISMATCH** in server.log, render.log and vpproxy.log, and the ice of each map equal to its
  fresh load (A 99,429, B 92,365, C 96,671 triangles, 1 chunk). The first load of each session was not held (no field
  before it). Two LOUD lines, both the models tap's R3 detector (ticket 0789: "drew 6 instance(s) the drawn tap should have
  held") in one map, unrelated. The pass m run's first try ended after pass m by a fault of the script's reader (fixed;
  END #53992), so pass f ran in its own SLOT.
- *Not proven live:* a live terrain change or ice request AFTER a held load's field (no session changed terrain; the
  offline test's "B in play" case covers step 3 after the hold), and the snapshot-after-field order (never seen).

*The hold's bound (ticket 5898, 2026-12-21, impl-5898, account B; branch task-5898).*
- *What changed [C].* `LoadSnapshotHold::hold` (server/src/render/srv_liveterrain_scene.h) takes the poll's monotonic
  clock (`LiveStepIn::nowMs`, `std::chrono::steady_clock` in ms, set in `liveTerrainStep`) and ends a hold when it has
  waited `kLoadSnapshotHoldBoundMs` = **120,000 ms** for a field since the first poll that saw its load snapshot (a newer
  load snapshot under the same screen starts the count again; a clock that goes back never ends a hold). At the bound the
  held snapshot becomes the field's baseline, `LiveStepPlan::holdBoundEnded` is set, and the same poll runs step 3 on its
  table and the ice/waves request (`iceTableFits`). One LOUD line per such end: "LOUD: live terrain: load seq N: the load
  snapshot the scene held for (generation G, table generation T, W x H; the field's B) had no field of its own after M ms
  (P polls held; the bound 120000 ms): taken as this field's own (a load snapshot after its field?); live changes and the
  ice/waves requests follow it again (ticket 5898)". The other end, the next field load, is unchanged and asked first.
- *Why 120 s, and why it cannot end a real hold early [L figures, I conclusion].* `PlanLiveStep` takes a new field load
  (step 2) before it asks the hold, so the bound is reached only on a poll at which no field has come for 120 s since
  the load snapshot. Measured snapshot-to-field gaps: 1.9-3.2 s in all 20 Tiny loads (5891's 6, 5895's 14; workstation),
  3.6 s for 5888's 66 x 42 new game on oldpc (264.356 -> 268.0 s, the paragraph on 5888's read above). No Huge gap is
  measured, but its upper limit is: on Huge the load snapshot comes 32.2-36.7 s before the load screen's dismissal
  (research/05-graphics-composition/terrain-surface-verification.md 14.4, ticket 0529 R2) and the field is handed over under the load
  screen, so before it. 120 s is 37x the longest measured gap and 3.3x the Huge limit; scaling that limit by plots to a
  180 x 94 map (1.65x Huge's) gives about 61 s [I]. A polls bound was not taken: the poll rate follows the frame rate
  (426 polls in 3.1 s in 5895's pass f, fewer when the window is hidden or capped).
- *A real load slower than 120 s (a Huge or larger map on a slow machine, a stalled disk) [I from the code and 5895's
  pass m, which is that behaviour on main].* The hold ends by the bound with its one LOUD line, and for the rest of that
  load screen the scene behaves as before 5895: step 3 takes the new game's table as a change of the old field (in
  pass m: plain "wait for reload: TooLarge" lines of live terrain, nothing drawn) and `IceWavesPoll` posts one ice request
  of the old map; the proxy serves it only on an InGame frame, compares it with the EXE's new grid and refuses it with
  GRID MISMATCH (its own LOUD line in render.log and vpproxy.log), writing nothing, so the EXE's ice stays its own. No
  freeze and no crash: nothing waits on the hold, and the poll goes on every frame. The field load then resets the hold
  and the live state as in every load. Only a map of another size cannot meet even that (its table never fits the old
  field). The cost of the bound in the case it guards: live changes and ice requests of that load start up to 120 s
  late, none lost (step 3 then takes the whole table, its generation differs).
- *What the bound does not fix [I].* In the snapshot-after-field order of a same-size load the field load takes the
  previous game's table (the only one there) as its live baseline, so after the bound step 3 sees the new game's whole
  table as a change of that baseline (the 5891/5895 window's "wait for reload" result, now after 120 s instead of never).
  Another size cannot meet it: the field load waits for a table of its size, which is the new load snapshot, and takes
  it as its baseline (no hold). Never seen live; if the LOUD line ever appears, that order is real and needs its own fix.
- *Offline [L, 2026-12-21, workstation, impl-5898; no desk place: 11 s].* `run_scenehold_test.py --asan --out
  C:/c5-64bit-work/5898/t-hold`: **52 checks** (5895's 28 unchanged, 24 new), ASan clean. New cases: "snapshot after its
  field [5898]" (a same-size load whose field comes first: held, 1 ms short of the bound still held, at the bound the hold
  ends with one LOUD line and step 3 takes the table in the same poll; ten minutes later no second line; the next load's
  snapshot is held and ended by its field as before) and "bound, real hold" (held at 3.2 s and 1 ms short of the bound;
  its field at the bound itself wins, 0 bound ends), "bound, a newer load snapshot starts it again [5898]", "bound, a
  clock that goes back". New failing-first arm `-DLIVE_HOLD_UNBOUNDED` (the hold of 5895 without the bound, main's
  behaviour; main's header has no clock input, so the arm stands for it): exit 1, **10 FAIL lines, all [5898]**. 5895's
  arms unchanged: `-DLIVE_HOLD_TODAY` 7 and `-DFEED_LOADGEN_TODAY` 9 FAIL lines, all [5895] (5898's cases are left out of
  those builds: they need the hold). The scene unit `srv_liveterrain_scene.cpp`: a syntax-only clang-cl compile with the
  server's render flags (`/W3 /WX /std:c++14`, release and debug) passes; no VP64Server.exe was built (a desk place) and
  no live run was made: 5895's live cases are met offline by 5895's checks, unchanged, and a live run cannot show the
  bound (the order it guards was never seen in 20 loads).


**Three failed timing tries, 2026-12-11 13:48-15:27 EST [L], lessons for the next Restart Game series.**
- The game rewrites `WindowResX/Y` in the copy's `GraphicsSettingsDX11.ini` at launch when the window does not fit:
  at 13:49 c5h-551-mpk2 came up 1920x1080 (client 1914x1051) though the file had 2560x1440 (client 2411x1345 at
  12:40), and the fixed Restart Game click at (0.4996, 0.349) hit the menu's frame; Restart Game sat at y 0.298. The
  in-game menu keeps its pixel size around the client's middle: `drv5491.sh restart ... auto` now takes
  y = 0.5 - 208 / client height (0.345 at 1345, 0.302 at 1051) and ends with exit 5 when no new "Generating Map" line
  comes within 90 s, instead of waiting 900 s. The copy's file goes back by hash at `final`.
- From about 14:15 the F: drive was saturated (typeperf: F: 0-3 % idle, 0.03-0.33 s per transfer; C: 98-99 % idle;
  Steam patching an app in D:/SteamLibrary and Chrome's storage service were the biggest writers seen). On
  c5h-551-mpk2 the 0.1b8 install took 4 min (13 s at 13:49), `CvLocalizationDatabaseFactory::GenerateMergedLocalizationDatabase`
  52-57 s, launch to Continue 22+ min (113 s at 13:49). A start-up that writes only "Initializing Lua 5.1.4" to
  Lua.log for 10 min with an idle EXE is this slowness, not a hang: its VP64 run folder appeared 11 min after the
  launch. The driver's start-up hang rule is now "no log in Logs written for 300 s" (one more launch then). Check
  `typeperf "\LogicalDisk(F:)\% Idle Time"` before a timing SLOT on an F: copy.
- The 12:34 launch's "no main window after 120 s" (the harness's own limit) fell in the same window of F: load [I].
- 16:2x-16:44: the MC posted an owner-plays HOLD (#40888) and stopped the SLOT's game (#40893); desk_slots kept saying
  CLEAR (it does not read a HOLD written as text), the MC's `cli.py stop` waited for a human turn while the restarts
  went on, and the SLOT's driver launched two more games; the owner ended one with Task Manager. `deskguard.sh` now runs
  before each launch and each restart (DESK5491_SINCE = the SLOT START's id; slot5491.sh refuses without it) and stops
  the SLOT on any MC or MC-B entry naming a HOLD or impl-5491. A long SLOT script must read the desk itself.

### 22.8 The three steps 5491 left: PhaseWord's lookup, LuaStatAdd's interlocked adds, the wrapper's nested pcall (ticket 5501, 2026-12-11, account B)

**Result (2026-12-12).** The profile (below) took 0.031 us off each crossing for LuaStatAdd (kept: significant), showed
no gain for the flat call (dropped: the branch's end state has none of its code; it is kept for the record in branch
commit 79cb102a0), and cannot see PhaseWord's change (no lookup happens in the map script; kept as exact, 80.6 -> 20.5
ns per open-phase call offline, for the MC to decide). All three were exact in the verify launch.

**What [C, branch task-5501-lua-crossing-followups].** No wire, save or answer change; each part keeps the bytes that
reach the DLL and come back:
- **Proxy, `PhaseWord` (proxy_lua.cpp, before every kRt_LuaCall):** it calls `ProxyLocal::MirrorBegin` with the null
  handle only for its epoch, in-flight and engine reads (it sets `ok` itself), and while nothing impure was in flight
  MirrorBegin looked the null handle up with `IsCanonHandle`: `g_cs` (the critical section of the canonical table, the
  local wrappers and the mirror) and a `std::set` lookup among every canonical handle ever made (every plot's handle
  included), for a token thrown away. `MirrorBegin` (proxy_local.cpp) now skips the lookup for (0, 0). Exact: no
  canonical handle is (0, 0) (`Canon` and `AddPermanent` store real handles); only a plot batch's null reply could put
  one there, and then only MirrorBegin's miss count differed (PhaseWord counted a miss). **Where it runs:** only in the
  phase "open" (nothing impure in flight: the UI's reads during the human's turn). The map script runs inside the
  in-flight `ICvGame2::Init`, so 5491's crossing profile cannot show this part: 5491's verify launch had 48,529 open
  calls against 29.3 M in flight (`server/evidence/5491/live/proxy-lua-calls-V1.tsv`), while a played huge save had
  1.27 M open calls of Unit and City functions against 2,861 in flight (`server/evidence/0576/live-huge/`) [L counts].
- **Server, `LuaStatAdd` (srv_remote_lua.cpp, after every kRt_LuaCall and every value of a kRt_LuaSweep):** 4-5
  `lock`-prefixed 64-bit adds per call into the (function, channel, phase) cell of proxy-lua-calls.tsv. A channel's
  cells have one writer: `chan` is the scratch state's channel, set once from the thread's own (`Ctx`, `BindThread`),
  and each of the three channels has exactly one service thread (srv_remote_main.cpp `ServiceThread`, one per
  `channel_count()`, 3 by `default_channels`). So rows 0-2 take plain adds; a reader (the report) reads each aligned
  64-bit field whole on x64, as before. A thread without a channel (its scratch state's channel 15, logged LOUD by
  `Ctx`) had been counted under aux with interlocked adds; it now has its own row 3, still interlocked, and
  `LuaStatRead` adds it to aux in the report, so proxy-lua-calls.tsv is the same.
- **Server, the wrapper's nested protected call (srv_lua.cpp, every DLL function the crossing calls; built, measured,
  DROPPED for no gain: commit 79cb102a0):** every DLL Lua
  function is a closure of the DLL's wrapper W (`CvLuaSupport.cpp` `protectedWrapperAux`, pin 22a12e2bc: push upvalue
  1, copy the arguments, `lua_pcall` with no handler, return the results or re-raise with `lua_error`; a C++ exception
  becomes "A c++ exception was raised while executing lua!"; `!CvLuaApi.h` redirects every `lua_pushcclosure` of the DLL
  to it). The server calls it through `LuaPCall`, a protected call already, so W's `lua_pcall` (a `setjmp`, the call
  info saved and restored, the arguments copied) only catches the error to raise it again. `DecodeCallee` now keeps a
  DLL function's W closure as `LuaFlatCall`'s closure around the same function (one new closure per function id, then
  the callee cache of 5491): `LuaFlatCall` does the rest of W's work (the function runs with the same arguments and
  upvalues, its results are returned, a C++ exception gives W's message) without the nested protected call. What would
  differ is only where `LuaPCall`'s handler stands when it runs (at the error instead of at W's re-raise): for a flat
  callee `LuaPCall` uses `LuaTracebackFlat`, which starts the stack text at the innermost `LuaFlatCall` frame, where W's
  frame stood (both "[C]:-1 ?"), so the text is W's; a memory error (Lua calls no handler for one, W re-raised it as a
  runtime error) gets W's text and status in `LuaPCall`. `LuaFlatProbe` checks this on the real DLL once per process,
  on the first such callee: W and `LuaFlatCall` around probe functions (results; a C function's error; a non-string
  error; a Lua function's error with its frames; a memory error; each also nested in another function's frame) must
  give the same status and text, else W is kept for the whole process with a LOUD line. The probe's result is in
  server.log ("DLL functions are called flat (ticket 5501)") and in the report ("flat calls of the DLL's functions
  (ticket 5501): on, N callees kept flat"). Not run flat: callees that are not a W closure (plain C functions, kLSRef
  values), W closures passed as arguments, the Modpack Maker's calls run through `GameFolderPCall` (they reach
  `LuaPCall` too and are flat when their callee is).

**Offline evidence [L, 2026-12-11 22:57-23:28 EST, workstation, `quietlock.py run`].** Both suites compile the
product's own text: `proxy/tests/luacrossing` copies `PhaseWord` (proxy_lua.cpp) and `IsCanonHandle`, `EngineCalls`,
`MirrorBegin`, `StillValid` (proxy_local.cpp) into the test by signature; `server/tests/remote/luacrossing` copies
srv_lua.cpp's block between its `[luacrossing unit: begin]` and `end` markers and srv_remote_lua.cpp's kRt_LuaCall table
(`kLuaStatIds` to `LuaStatRead`), with the 64-bit interlocked adds counted and the DLL's `protectedWrapperAux` taken
over line for line as the wrapper. Proxy: 14/14; its failing-first arm (`-DLUACROSSING_TODAY`) fails exactly 5491's 5
and 5501's 3 checks (PhaseWord with nothing in flight takes no lock, once and over 10,000 calls; it counts no miss with
a null handle in the canonical set), the phase word in every state and MirrorBegin of real handles hold in both arms;
27/27 under clang-cl -m32 and MSVC ASan x86. Server: 15/15; the failing-first arm (`-DLUACALLEE_TODAY`) fails exactly
5491's 10 and 5501's 3 (3,000 calls on the three channels make no interlocked add, where the arm before made 13,500;
the wrapper closure becomes the flat one and 1,000 calls never run the wrapper; the probe accepts the DLL's wrapper);
in both arms: a thread without a channel still adds interlocked, five threads (one per channel, two without) of 300,000
calls each give exact totals, and the flat call gives the wrapper's status and text for results, no results, 30
results, a C error, a Lua error with its frames, a table as error, a memory error and a protected call of its own, each
direct, nested once and twice; an aux method flat; the probe refuses a wrapper that tags the error it re-raises;
61/61 under clang-cl x64 and MSVC ASan x64 (ASan with `allocator_may_return_null=1` for the 2^60-byte requests; its 10
warnings for them are expected, any other ASan line fails); output `server/evidence/5501/test_luacrossing_server-all3.txt`.
After the drop (2026-12-12 00:4x) the server suite no longer copies srv_lua.cpp: 15/15, the failing-first arm fails
exactly 5491's 10 and 5501's 1 (LuaStatAdd), 31/31 under clang-cl x64 and MSVC ASan x64 (`test_luacrossing_server.txt`).
Proxy output `server/evidence/5501/test_luacrossing_proxy.txt`. **Cost per call, an indication (single thread, a loaded workstation):** PhaseWord with
nothing in flight 80.6 ns before, 20.5 ns after (20,000 canonical handles; the set lookup and the critical section);
`LuaPCall` of a DLL-shaped function, median of 21 alternating rounds of 200,000 calls, through the wrapper 96.0 ns, flat
84.0 ns (ranges 73-133 and 67-113; the arm before 5501, where both run the wrapper, 154 and 162: the rounds' noise is
about 8 ns). So the nested protected call costs about 10 ns of a crossing's 2,980 [I], LuaStatAdd's 4-5 locked adds
about 20-40 ns uncontended [I: the usual 18-20 cycles a locked add at 3.2 GHz, not measured here], and PhaseWord's
lookup 60 ns but only in the open phase.
Build copies (never shipped; `server/evidence/5501/build_5501.sh`): 5491's `cut-fix` (0.1b8 cut fa640f42e + 5482 + 5488 +
5491) + 5501: srv-5501 (proxy 412ec806..., server b70683f6...), with 5488's stamps srv-base-diag (94da2763...,
e4e06a13...) and srv-5501-diag (c1d4c5c1..., 092ddf3e...); srv-base = 5491's srv-fix by hash (a4d37ef4..., b3c46d23...).

**Verify launch [L, 2026-12-11 23:31-23:38 EST, MC GO #41091, SLOT START #41144; data `server/evidence/5501/live/`].**
c5h-551-a on C: (VP 5.5.1 mods form, EXE 26577625), seeds 5471, the Huge Continental_Drift copy, 11 AIs, quick, Prince;
the 0.1b8 installer laid, proxy and server swapped by SHA-256 for srv-5501-all3 (all three changes; the end state is a
subset), `local_verify=1`; a new game and 2 Restart
Game clicks (3 maps). `would_hit` 13,019,735 (every map answer asked of the server again), 0 mismatches, 0 LOUD lines from
Lua, the map answers or the local answers; the only LOUD lines are the live reload's ice GRID MISMATCH and terrain window
refusal after each restart (22.7, not this change). The probe ran on the real DLL at 24.7 s: "DLL functions are called
flat (ticket 5501)"; the report: 30,102,610 kRt_LuaCall, 0 scratch Lua errors, "flat calls ... on, 337 callees kept
flat"; proxy-lua-calls.tsv (through `LuaStatRead`) 30.27 M calls in rows, 48,318 of them open, the shape of 5491's V1.
The SLOT was then stopped at the first profile launch's boundary by the owner-plays HOLD #41157 (the desk guard refused
the launch at 23:38:55; no game had started; SLOT PAUSED #41162) and resumed after the LIFT #41187 (#41191). A restart
of `run_slot5501.sh` refused at once because the first session's rest record (`rest.done` in the instance's work folder)
was still there: move the old `live/inst-<I>` folder aside before a second session on the same work folder.

**Live, per-crossing profile [L, 2026-12-12 00:07-00:40 EST, SLOT #41191, END #41209; data `server/evidence/5501/live/`
(`luaprof-P*.txt`, `profcmp.txt`, `restarts-P*.tsv`)].** The same copy and setup; B = srv-base-diag (0.1b8 cut + 5482 +
5488 + 5491 + 5488's stamps: 5491's A), A = srv-5501-diag (the same + all three 5501 changes); launches B A B A, each a
new game and 4 Restart Game clicks, 10 maps per arm; no box, hang or guard stop; no quiet lock (an indication under
COMMON 23; the arms alternate). 5488's `luaprof.py` and `profcmp.py` (mean over maps, Welch 95 %), us per crossing:

| segment | B (before) | A (after) | A - B (95 % CI) |
|---|---|---|---|
| pre (PhaseWord, releases, tokens) | 0.160 | 0.162 | +0.002 (-0.004 .. +0.007) |
| proxy own | 0.819 | 0.831 | +0.012 (-0.010 .. +0.034) |
| transport | 0.355 | 0.366 | +0.011 (-0.003 .. +0.024) |
| pcall (the DLL's wrapper and function) | 0.652 | 0.685 | +0.033 (-0.020 .. +0.085) |
| dout (LuaStatAdd, OnCall's tail) | 0.149 | 0.118 | **-0.031 (-0.032 .. -0.029)** |
| server around the DLL call | 0.815 | 0.783 | -0.032 (-0.051 .. -0.013) |
| whole crossing (incl) | 2.913 | 2.936 | +0.023 (-0.080 .. +0.126) |
| map span (s per map) | 20.8 | 21.8 | +1.0 (-0.6 .. +2.6) |

Why it moved: dout lost 0.031 us, about 100 cycles at 3.19 GHz, what four or five uncontended locked 64-bit RMWs cost,
which LuaStatAdd no longer makes on a channel's rows; pcall did not move beyond its spread across maps (sd 0.04-0.07 us:
each map's mix of DLL functions differs), against the flat call's offline 10 ns; pre did not move because the map
script never reaches PhaseWord's lookup. The whole crossing and the span stay inside their noise: 0.03 us is about 1 %
of a crossing, about 0.2 s of a Huge map's 7 M crossings [I]. The comparison with 5491's own B and A is across
sessions (5491's A, 2.978 us, against this B, 2.913: the same build, another hour and copy state) [indication].
Not verified: the UI's open-phase calls timed live (PhaseWord's only effect); the flat call's behaviour for a C++
exception thrown by a DLL function (its probe did not throw; moot after the drop).

## 23. Direct mode: games held and closed by Lua, and a time limit per turn (ticket 5710, fork PR #107, 2026-12-21, account B)

[C, source of `server/src/srv_main.cpp` and `server/run_server.py` on this branch.] The keys are read by the direct mode
only; the proxy writes none of them, and without them a run is as before.

- **Keys.** `managed_shutdown=1` calls the global Lua function `StandalonePoll(gameOver)` (defined by a `lua_probe`) on
  the main thread between two Updates; the core thread waits meanwhile. `start_paused=1` implies it and leaves the game paused
  (`SetPausePlayer(active player)`) after autoplay is armed. While the poll returns true or `ICvGame1::IsPaused()` is true,
  no Update runs and the next poll comes after about 10 ms. `run_server.py`: `--managed-shutdown`, `--start-paused`.
- **Close.** In managed mode `Events.UserRequestClose()` ends the run at the next Update boundary: `result: closed`, exit 0,
  summary and `--save-out` written. Each `Events` entry has its own metatable (`srv_lua.cpp` `noOpEventTable`), so no
  other event is touched. Idle Updates do not run in managed mode, also at the turn limit.
- **Victory.** After the Update that ended the game (section on bug 0094) a managed run polls with `gameOver` true until
  the close. No Update runs then.
- **`turn_timeout_seconds`** replaces `max_updates_per_turn` (0: no limit at all; not given: the Update count as before). The held
  time does not count; it is checked between Updates, so an Update that never returns is not caught.
- **Changed here against the PR:** a paused game without a `StandalonePoll` (e.g. the probe file has an error, which is only
  reported) could never be resumed and waited for ever: it now fails at once (exit 2). After a victory without one the run
  ends as an ordinary one.
- **Error paths.** An error in the poll: exit 2, no final save. A pause that a controller never lifts: only the launcher's
  `--timeout` ends it (default 7200 s); a server started by hand waits for ever. `turn-times.tsv` includes the held time.
- **`--load` inside `--run`** (a fault of ours, found here): `run_server.py` empties `--run` at every start, so it deleted
  the save before the server read it. It now refuses that before anything is deleted (resolved paths, letter case ignored).
- **Live** [L, 2026-12-21 18:44-18:49 EST, impl-5710, GAP #54717, workstation; VP64Server.exe `29615644...` built from the tree of af13e136d, the
  lock's DLL `0aed11ea...` (pin 90095357a), Release-5.5.1 data, Tiny Continents 30017/40017]: `test_managed.py` 12 OK (held before
  the first turn, resumed, closed on turn 1; a victory inside an Update on turn 2, then 50 polls without an Update or a changed
  unit; a hold of 6.3 s under a 3 s limit goes on; a stopped turn ends at the limit; the error paths above), `test_save_mods.py`
  17 OK. **Ordinary runs unchanged:** the pinned server (`818bca6b...`) with main's launcher against this pair, turns 0 to 30: the
  same Updates per turn, 5,056 statistics rows identical, the same `final-summary.txt` and save body; a stopped turn ends after
  2,015 Updates with both. **Holds change nothing:** a game held at 6 of every 7 polls equals the one that ran through, in the same
  ways. A pause nobody lifts: `--timeout 45` ended the server. Not run: a large map, the 43-civ DLL.
- **Two runs of one game never write the same save bytes** [L, the four pairs above]: the body holds two random GUIDs, 36
  characters before the embedded database and 16 bytes behind it. `server/evidence/5710/cmp_runs.py` compares without them.
  Evidence: `server/evidence/5710/acceptance.txt`, `runs-2026-12-21.txt`.

## 24. Direct mode: rotating autosaves (ticket 5711, fork PR #108, 2026-12-21, account B)

- **Keys** [C, `srv_main.cpp` `Autosaves`]: `autosave_dir` turns it on; `autosave_prefix` (AutoSave), `autosave_interval` (1; 0: victory
  only), `autosave_keep` (5), `autosave_victory` (1). `run_server.py`: `--autosave-dir`, `-prefix`, `-interval`, `-keep`,
  `--no-autosave-victory`. The proxy writes none of them.
- **Slot** = `(turn / interval - 1) % keep + 1`, so a loaded game goes on in the same ring. The save is made between two Updates, right after
  the turn changed. The end of the game goes to `<prefix>-Victory.Civ5Save` and leaves the slots alone.
- **A failed write** is a warning in `server-report.txt` and the game goes on (read-only slot, open slot). A bad folder ends the run
  before the first Update. `Civ5WriteFile` writes a temporary file and renames it: killed three times in the middle of a write, the
  slot was the complete older save each time [L].
- **Two games with one prefix** in one folder overwrite each other's slots; no slot was torn [L]. Each game needs its own prefix.
- **Saving does not change the game** [L; Tiny T0-30, Huge T400-406]: Updates, statistics and save body the same, but for one byte: offset 200
  of the body, `CvGame::m_bSavedOnce`. A game resumed from a slot has all the statistics rows of the uninterrupted one; the order
  of rows and the limits of a `--save-out` save are in [save-determinism.md](save-determinism.md).
- **The last turn's slot:** when the target turn begins the autoplay is already 0 and player 0 a human again, so a save of that turn should
  part from an uninterrupted game as a `--save-out` save does. Earlier slots do not. `--save-continuable` mends both [L, 5914, 2026-12-22].
- **Ours on top:** `run_server.py` refuses an `--autosave-dir` inside `--run`, which every start empties.
- Not tried: a power cut, a full disk. Evidence: `server/evidence/5711/acceptance.txt`, `runs-2026-12-21.txt`.

## 25. The ends of the server process and server.log's last lines (ticket 6016, 2026-12-23, account B)

Since ticket 5054 a log line is queued and one writer thread writes it. Whoever ends the process has to wait for that thread, or the last lines
are lost. `srvrender::LogSync(ms)` is that wait: bounded, none without a writer, on the crash path or on the writer's own thread.

- **The loss** [L, 2026-12-23 09:59-10:12 EST, workstation]: `FailClosed` (`srv_guard.cpp`, exit 0xC5F00033) queued its line and ended the process at once. The line
  was in server.log in 0 of 40 ends of the unit, and with the released `VP64Server.exe` (layout `x64-90095357-p764206a-pgo`) in 1 of 9 headless and 0 of 9 remote ends.
  It always reached stderr and the guard's own log (`%TEMP%\civbg_guard_<pid>_*.log`).
- **The mend**: `GuardLogSink` (`srv_main.cpp`) calls `LogSync(2000)` after its line. `FailClosed` is the only caller of that sink. The call is not in `srv_guard.cpp`
  because three test programs link that file without the log writer.
- **With the mend** [L, 2026-12-23 10:33 EST, `VP64Server.exe` `af5d94f6...` of 197f516fc, pin 90095357a]: the line is there in 20 of 20 headless and 20 of 20 remote ends, each
  with 0xC5F00033. The remote runs start the server directly, without the proxy or a game: the end comes while it loads lua_dll, before the attach.
- **Where FailClosed is reached from** [C]: one call, in `EnsureThreadHooked`, from two places. Each was run in the unit [L]:

| Reached from | Waiting there |
|---|---|
| `NtUserCreateWindowEx`'s detour, any thread that makes a window | safe: the window does not exist yet; the line is there |
| the same inside a DllMain (loader's lock held) | safe: the writer already runs and needs no loader lock; the line is there |
| the same inside an exception filter, writer running | safe; the line is there |
| the same after `LogFlushForCrash` | no wait: lines are written at once; the line is there |
| the same with a lock the writer needs (stdout's) | ends after 2 s, line lost |
| the same with a writer that hangs (disk) or is dead | ends after 2 s, line lost |
| the same on the writer's own thread (it makes no window) | no wait, line lost |
| the guard's watchdog thread | safe; the line is there. The window it found exists already and stays up to 2 s longer when the disk hangs [C] |
| two threads at once | the second waits for `g_csHooked`, held until the end; the line is there |

- **Limits** [C]: a full queue (4,096 lines) drops the line before the wait begins. During the 2 s another thread can end the process first, with its own code.
  A thread that faulted while it held the queue's lock would hang in `SrvLog` itself, before the wait: as before this ticket.
- Test: `python -I server/tests/failclosed/test_failclosed.py --out <dir> --bin <bin>`; `--count` only counts. Evidence: `server/evidence/6016/`.

**The other ends of the process** (read in the source [C], not run, nothing changed):

| End | server.log's queue |
|---|---|
| guard not installed (`srv_main.cpp`, two places) | no loss: before the writer starts (the first even before server.log exists: stderr and guard log only) |
| direct mode's normal end; `ReportAndExit`; kRt_Shutdown's exit (`srv_remote_main.cpp`) | no loss: `LogShutdown(5000)` |
| an exception while the report is written (`Unhandled`) | no loss: the crash path writes at once |
| the DLL's failed check (0xC000001D), remote mode | no loss: `LogSync(2000)` in `srv_dll_fatal.cpp` |
| the DLL refuses a save | no loss since 5997 |
| **any other unhandled exception once the DLL is loaded** (an access violation on a service thread) | the DLL's `CustomFilter` has replaced `Unhandled` ([error-report-exe-crash.md](error-report-exe-crash.md) 9.1) and never calls the log. *Corrected 2026-12-23 (6028, run):* the lines were kept in 9 of 9 planted crashes; they are lost when the log writer is held up at that moment (section 26). Before: "can lose the queue", read in the source only |
| **the C runtime's fail-fast** (invalid parameter, pure call, heap corruption, `abort`) | **lost the queue** until 6034 (section 28; heap corruption still does): no filter runs and the server set no handler of its own *Counted 2026-12-23 (6041's place, for 6034), 1,000 lines queued:* lines missing in 5 of 9 ends by an invalid parameter (8 to 62 lines), 3 of 9 by a pure call (2 to 296), 0 of 9 by `abort` |
| a fatal owner check of the frame jobs (`srv_frame_jobs.cpp` `Loud`, `srv_render_scene.cpp`) | can lose lines, its own is on stderr; only with a TEST key |
| ended from outside (the proxy, a job object, a launcher's `stop`) | loses what is queued; nothing in the server can help |

## 26. A real crash after the DLL is loaded: server.log's last lines (ticket 6028, 2026-12-23, account B)

**In an ordinary crash the last lines are not lost** [L, 2026-12-23 11:44-11:48 EST, workstation, headless, the released `VP64Server.exe` 14ccb12a... and DLL 7b751bf3...
of the layout `x64-19783300-p6a15bb9-pgo`; its log code is main's, only 6016's `GuardLogSink` came later]. `CustomFilter` does replace the server's filter and never calls the log, as section 25 read, but the
writer thread is woken by the first queued line and goes on running while that filter works.

| Planted crash, on a thread of its own | Lines queued just before | In server.log | The DLL's report |
|---|---|---|---|
| access violation, 3 crashes | 1, 1, 3,000 | all, 3 of 3 | crashes.log and minidump |
| the same without a minidump (`VP_CRASH_MINIDUMPS=0`), 2 crashes | 1, 3,000 | all, 2 of 2 | crashes.log |
| C++ throw nobody catches, 2 crashes | 1, 3,000 | all, 2 of 2 | crashes.log and minidump |
| stack overflow, 2 crashes | 1, 3,000 | all, 2 of 2 | **none at all**, exit 0xC0000005 |
| access violation while the writer is held up, 1 crash | 500 | **50 of 500** | crashes.log and minidump |

- **When lines are lost:** only when the writer is held up at the crash. In the last row its stdout was a pipe that nobody read any more. A disk that stalls holds the same thread (5054 measured
  stalls of seconds), but a stalled disk was not run. Under the proxy the server writes no stdout (0417).
- **Stack overflow:** no `crashlogs` folder appears. Mended by 6041 on 2026-12-23: section 27 (this line named the cause as inferred; it is confirmed there).
- **Not run:** remote mode behind the proxy, a loaded machine, a crash inside the DLL's own code, a crash that holds the heap's lock.
- **How to plant it:** `server/tests/crashlog/crash_dll.cpp`, built `/LD`, loaded by a `--lua-probe` of `run_server.py` (5 s a crash, `C5_RELEASE=Release-5.5.1` for this pin):
  `local f = function(n) return package.loadlib(LIB, n) end`, N listeners `GameEvents.TeamSetHasTech.Add(function() error("mark") end)` (each error is one `SrvLog` line), a last listener that calls
  `f("Go")()`, then `f("ArmAv")()` (or `ArmThrow`, `ArmStack`) and `Teams[0]:SetHasTech(GameInfoTypes["TECH_WRITING"], true, 0, false, false)`. Without the right release the DLL
  stops earlier on a missing table (0xC000001D).

## 27. A stack overflow leaves the usual crash report (ticket 6041, 2026-12-23, account B)

**Cause** [L]: Windows runs the unhandled-exception filter on the thread that faulted. After an overflow that thread has too little stack left, the filter faults itself, and the process ends with
0xC0000005 and no report. The phase guard of direct mode (`Guarded`, `srv_main.cpp`) fails the same way. **Mend:** `server/src/srv_stack_reserve.cpp`, a TLS callback of the server's EXE that calls
`SetThreadStackGuarantee` (128 KB) on the main thread and on every new thread, whoever starts it. It replaces no handler: ticket 5143's StackOverflowHandler stays held back as before.

Measured 2026-12-23 12:51-13:10 EST, workstation, headless, DLL pin 197833007, this branch's release server (no PGO). The control is the same objects linked without the new file. Raw lines:
`server/evidence/6041/result.txt`.

| Planted overflow | Control | With the mend |
|---|---|---|
| remote mode: a service thread, the main thread, a new thread, 9 each | no report, 0 of 27 | 27 of 27: crashes.log names the stack overflow, one dump with the code and the thread, server.log's last line |
| direct mode, a new thread, 3 | no report, 0 of 3 | crashes.log and dump, 3 of 3 |
| direct mode, main thread in a phase and core thread in `Update`, 3 each | no report, 0 of 6 | the guard's usual report, 6 of 6: exit 2, server.log's EXCEPTION line, server-report.txt; no crashes.log and no dump, as for every crash there |

- **How much stack the report needs:** with 8, 12 and 16 KB kept there is nothing, with 24 and 32 KB an empty dump file and no crashes.log, with 40, 48 and 64 KB the whole report (1 end each). An access
  violation used 36 KB from the fault to the filter's end (1 run). 128 KB is about three times the need; with a graphics driver loaded it was not measured. The DLL's message box does not count: it is always off
  in the out-of-process build [C, source].
- **What it takes from the threads:** every thread that runs the DLL has at least 16 MB (service and core threads 64 MB; main, and every thread made without a size, 16 MB, the EXE's own reserve), so under 1 %
  [C, source and the EXE's header]. The render thread has 8 MB and runs no DLL code. This pin's DLL starts no worker threads for the simulation, only its 64 KB window watch.
- **Memory:** about 120 KB of commit charge a thread (157 KB against 34 KB, mean of 200 threads).
- **Not reached:** threads that reserve under 1 MB (vpipc's monitor thread, 64 KB) and threads started with the skip-attach flag. TRAP: `CreateThread` with 64 KB and no
  `STACK_SIZE_PARAM_IS_A_RESERVATION` commits 64 KB but reserves the EXE's 16 MB, so `BusyWatch`, the prefetch and the window watch are reached.
- **Other crashes:** an access violation and a throw on a service thread have their report in both builds, with the same crashes.log text up to the stack scan but for the numbers (1 each).
- **Game results:** the tiny fixed-seed game over 30 turns is the same in both builds: 5,056 statistics rows, the final summary, and the save body without its random GUIDs.
- **The dump's size:** the whole stack is in it: 67 MB for a service thread, 17 MB for the others (67 MB deflates to 0.4 MB). The bug zip read dumps up to 64 MiB only, so this one was left out: ticket 6042.
- **Not run:** behind the real proxy with the renderer, and a real recursion in the DLL's own code.
- **TRAPS of the plant:** a thread sent into the overflow with `SetThreadContext` must stand in a system call's stub, else its frames cannot be walked, no filter is called and every build shows no report; a
  thread that waits without a limit does not run the new code before its wait ends. The remote test needs no game: `exe_crash_standin.cpp stay` holds an engine call inside `CvGlobals::init` open.

Test: `server/tests/crashlog/test_stack_overflow.py --out DIR --build ROOT [--old ROOT]`, in the servertests list. The control: `server/evidence/6041/without.py`.

## 28. The C runtime's own ends write server.log's queued lines first (ticket 6034, 2026-12-23, account B)

`abort()` (a pure virtual call and `std::terminate` end in it) and an invalid parameter end the process inside the C runtime, past every exception filter, so the lines still queued for the log writer
were lost and nothing said why the server ended. **Mend:** `CrtEndInstall` (`srv_main.cpp`, both modes, right after the log writer's start) sets a SIGABRT handler and an invalid-parameter handler. Each waits
for the writer, adds `server: FAILED: the C runtime ends the process: <kind>, thread N`, waits again, 2 s for both at most, and lets the runtime end the process as before: exit 3 and 0xC0000409.

| End | Lines kept before | With the mend, first place [L, 2026-12-23 13:36-14:04 EST, build of 01e1ceeb5, pin 197833007] |
|---|---|---|
| in a game, 1,000 lines queued, 9 ends each | all of them in 9 (abort), 4 (invalid), 6 (pure) of 9 ends | all of them in 9 of 9 ends each |
| unit, 100 lines queued, writer held up 0.5 s | 0 of 100 lines, all four kinds | all, 9 of 9 ends each |
| built server, the end inside a DllMain, 9 ends each | no line that names the end (one run each) | last line in 9 (abort), **8 (invalid)**, 9 (pure) of 9 ends |

**The gap that place found, and its mend.** The one end without its line has only what was written before the log writer started: even "log writer started",
the first queued line, is missing [L]. A new thread needs the loader's lock to begin; when a library that is being loaded ends the process before the writer's thread has run, the writer cannot run and the
queue is lost after the 2 s [I for that end; shown in the unit with the lock held]. In the same state a planted `abort()` did not end the process at all within 6.5 to 8 s, with the handlers and without them
[L, one counted end each, unit only]. **Mend:** `CrtEndInstall` waits (`LogSync(2000)`) until the writer has written its first line, before anything is loaded; no wait without a writer; a LOUD line when the
2 s run out. The start's line in server.log names the wait in ms.
**With it** [L, second place, 2026-12-23 14:21-14:39 EST, build of b68c64b87]: the last line in 9 of 9 ends each of the built server; every line in 9 of 9 ends each in a game; the wait in 27 starts of the
built server: 1.0 ms at most, median 0.2 ms. Again on the head merged with main (15:00-15:16 EST, build of af97e37ff, START #57824): 9 of 9 each, 0.2 ms at most, the whole test 58/58. The window was hit once in 27 ends before, so clean ends alone prove little; the unit's case that holds the loader's lock during the writer's start does.

**Open:** in the first place one end on the writer's own thread took 1.69 s (limit of the test 1.5 s), exit code right; 0.14 to 0.24 s in six ends after it, 0.11 to 0.40 s without the handlers. Cause not shown.
The test now prints the time inside the handler (0.000 s in single runs).

- **Covered** [C, import tables and source]: the server, the DLL, the database and localization libraries and Lua: all use the runtime's DLL, and none sets a handler of its own. Not covered: a module with a
  runtime of its own (a graphics driver), and ends that ask no handler (heap corruption, a stack cookie).
- **Two threads at once:** the runtime takes the SIGABRT handler off when it calls it. It is set again first thing, else the second thread's abort ends the process during the first one's wait. Neither waits
  for the other. A failure inside the handler ends the process at once.
- **Nothing is written** when the disk or the writer hangs, or when the failing thread holds the queue's lock (the end comes after 2 s), and when the writer itself is the failing thread (at once).
- **`LogSync`'s limit holds for the queue's lock too** (`srv_render_common.cpp`): before, a caller could wait for that lock forever. This also serves the waits of 6016 and of the crash reports.
- **What is left** [C, source; the player's view I]: if ANOTHER thread fails while it holds the queue's lock during the wait, the wait does not end, and the server process stays. Every thread that logs then
  stands too, the render thread included. The player sees a frozen world: the compositor calls the server hung after `lockstep_hung_ms` (30 s by default), writes the report (stage `server-hung`) and the game
  ends; at the latest the proxy's limit for an answer, 600 s ([proxy-design.md](proxy-design.md), `clientCallTimeoutMs`), ends it with exit 3. That lock is held only to push or take lines.

Test: `server/tests/crtend/test_crtend.py --out DIR [--bin BIN]`, in the servertests list; seven planted faults; each test program ends itself after a limit (`watchdog.h`). Raw lines: `server/evidence/6034/result.txt`.

## 29. Started by civ5-headless: the game folder is the runner's (ticket 6049, fork issue 122, 2026-12-23, account B)

**Case.** Patch 0.1b9, VP 5.5.1, the host process `civ5headless.exe` (the public civ5-headless, the tool of our own headless tests; its release kit keeps the EXE in `kit/bin`).
The server ends at 0.051 s: `Localization::Initialize failed (ICU data <kit>/bin/Locale/icudt44l.dat ...)`; the proxy goes on with VP's 32-bit DLL and a popup [C, the report].

**Cause** [C, source]: the server takes the game folder from `game_dir=` in server.cfg. The proxy writes it from `game_dir=` in vpproxy.ini, else the folder of the process's EXE (`ParseSettings`,
proxy_rt_logic.cpp). No registry, no search. civ5-headless gets its game folder as an argument (`--game-dir`), which the proxy does not see.
**Reproduced** [L, server alone, 0.1b9h3, workstation, one run]: an empty game folder gives that line, exit 1; `game_dir=` or `icu_dat=` naming the install passes the localization (then the attach limit: no proxy).

**What the server reads under `game_dir`** [C]: at start `Locale/icudt44l.dat` only. With `render=1`, later: `Assets/` and `Resource/` (gamefs: the .Civ5Pkg packages, the .fpk packs, loose files such as
TerrainDef.csv, UnitFormations.xml, UnitVisConfig.ini, ArrowSettings.xml, forests.xml; `Io` when either folder is missing) and `Resource/Common/TerrainPiecesLibrary.fxsb`. Also file-exists answers without the
EXE, relative map names, and the working folder of some Lua calls. Not from there: the game database (the proxy names it), the localization database and mods (the player's Documents), the patch's shaders (built in).

**Why our tests do not meet it** [C]: `run_server.py` and `run_proxy_game.py` name the game folder themselves; `run_proxy_game.py` also writes its own server.cfg, `host=headless`, `pack=0` and no renderer.

**The shipped files under civ5-headless** [L, 2026-12-23 16:06-16:07 EST, START #57928, workstation; 0.1b9h3's files beside VP 5.5.1's DLL, Tiny, 5 turns, one game per arm, `live_headless.py`]:

| Arm | Exit | Proxy | Report |
|---|---|---|---|
| the host given `CvGameCore_Expansion2_x86.dll` | 0 | not loaded | none |
| as shipped | 0 | server ends, falls back to the 32-bit DLL | `server-start/server-exit`: the reporter's case |
| `mode=off` | 0 | 32-bit DLL | none |
| `game_dir=<install>` | 0xC0000005 | 64-bit game, 5 turns, renderer started | `pacing/install-exe` |
| the same with `host=headless` | 0xC0000005 | the same | the same |

The first three played alike: of 168 log, checkpoint and map files only 9 host-side logs and a time stamp differ, every AI log is equal.
**So the right folder is not enough:** the pacing check reports (and would show a popup) on any host that is not a known game EXE, and the runner crashes at shutdown, after a clean end of the server.
**The crash:** `lua51_Win32.dll+0x321F`, read of freed memory, host phase `shutdown`, called from the proxy. That fits K35 (known-crash-causes.md): this host build (20261027-120431) closes Lua before `SetDLLIFace(NULL)` [I: the
offset differs from K35's +0x21D5, not symbolized; a run on our host build of 2026-11-27 with the right order would confirm it]. The real game keeps Lua open. The public kit 0.4.1 is older than that fix.

**D118:** the end is as designed for a process that is not the game (`SessionKind`: stock, assumed): report, popup, VP's 32-bit DLL whole, nothing drawn, so nothing degraded. The real game with the patch's
config.ini never takes that path (D125).

**Decided (MC #57918) and changed:** no support for the 64-bit part under civ5-headless. With `pack=1`, a process named `civ5headless.exe` (any case) and no `host=headless`, the proxy loads VP's 32-bit DLL at once, as with
`mode=off`: one log line that says why, no server, no notice, no report, no popup (`ShippedUnderHeadlessRunner`, proxy_rt.cpp). `run_proxy_game.py`, a vpproxy.ini without `pack=1` and the game itself keep their path [C]; a runner
under another name gets the box as before. On a released build without the change: give the runner `CvGameCore_Expansion2_x86.dll` (`dll =` in `civ5headless.toml`, or `--dll`).
**Shown** [L, 2026-12-23 16:09-16:18 EST, START #57925's place, build of cfb1f024b, DLL pin 197833007]: the released proxy fails the new case of `test_proxy_pack.py` (server start, fallback, notice, report), the changed one
passes it (80/80, with the two controls); `test_proxy_session.py` 266/266, `test_proxy_rt.py` 273/273; the reporter's case under the real civ5-headless, one 5-turn game: exit 0, no server start, no notice, no reports folder.
Scripts and raw state: `server/evidence/6049/`.
