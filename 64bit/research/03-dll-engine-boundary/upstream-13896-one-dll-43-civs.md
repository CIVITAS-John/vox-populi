# Upstream #13896 (one DLL for 22 to 43 major civilizations) under VP64: what it changes, per area take, adapt or wait

Ticket 5727, account B, impl-5727, 2026-12-18 02:2x-02:38 EST, branch `task-5727`. Reading only: no build, no test suite,
no game. Marks: `[C]` read by impl-5727 on that day in the pull request, in the fork's source or in this repository's
code; `[L]` seen live (none here); `[I]` inferred, with what would confirm it; "author's claim" = text of the pull
request, not checked. The EXE symbols that #13894 adds are not named (D202/D218). Nothing was posted upstream (D344).

**Read at head `340b2c6bd8dd637a153525c8e8d02120a8c6eeb7`** of VoxPopuliTeam/Vox-Populi #13896. It is a draft: check the
head again before acting on a line of this file.

## 0. In short

1. **What it does** `[C]`: the DLL is built once. Every array sized by the major-civ count gets 43 entries, and the
   count itself becomes a value set per game, 22 to 43, when a game starts, loads or is joined. The (3b) mod, its DLL and
   the installer's three 43-civ choices are removed. No save of an earlier build loads.
2. **It is what idea 0469 called option (3)** `[C]`: the one route that also serves the stock game and the patch-off path.
   When it ships, VP64 needs one x64 DLL, one purity list and one payload for that VP version, not two.
3. **Taken unchanged, VP64 would refuse every save, 22-civ ones included** `[C reading; effect I]`: the server's save
   check (ticket 0354) reads the count from the size of two arrays, finds 43, and compares it with the 22 it read at boot
   (section 3.2). This is the one change that must be made in the same step as the take.
4. **Three more parts need work** `[C]`: the server's stored count goes stale (3.2); the pull request's refresh of the
   interface's `GameDefines` does not cross our Lua bridge (3.3); every build's smoke step fails, because the log line it
   looks for is gone (3.4).
5. **The layered rebuild is not disturbed** `[C]`: its own three commits merge onto 5718's trial stack with no conflict in
   any DLL source. Five of our rows touch the same functions and are due a re-read under the D429 rule (3.7).
6. **Recommendation: WAIT, then adapt.** Take it only with the VP release that contains it, together with #13690 (the H2
   hold of ticket 5143), never ahead of that release. Section 4 has the recommendation per area, section 5 the questions.

## 1. The pull request `[C]`

- "Use one DLL for 22 to 43 major civs", author JohnsterID (trusted, D358), created 2026-12-18 05:53 UTC; draft, open,
  no comment or review when read. Base: master `1301e9ec563e6e325cbd6c7212a73aa18ac753ec`. 70 files, +3846/-692.
- Nine commits, three of them its own:

| Commits | What | Where else |
|---|---|---|
| `c4d82e776`, `ca9e8e19a`, `2b772a3d5`, `f5e354905`, `8199978ba` | multiplayer with Mods-menu mods | #13894 at its current head (ticket 5704); since 5704's reading it is no longer a draft |
| `83a615a09` | observers kept off the teams of civs in play | #13876, the same patch as its head `396f34cc6` (equal patch id) |
| `8a0a6dcf4` | arrays sized by a capacity of 43 | own, 34 files, +329/-325 |
| `7170cdc90` | the count as a run-time value | own, 14 files, +1651/-56 |
| `340b2c6bd` | the 43-civ version removed | own, 12 files, +43/-1785 |

- Author's claims, not verified: the same game state as the old builds at 22 civs (40 turns) and at 43 (20 turns); LAN
  games with 30, 43 and 22 civs and forced resyncs without a desync; about 40 MB more memory at 22 civs with the same turn
  time; old saves refused without a crash.

## 2. What it changes

### 2.1 Array sizes `[C]`

- `CvDLLUtilDefines.h`: `STANDARD_MAJOR_CIVS` 22, `MAX_MAJOR_CIVS_CAPACITY` 43, `MAX_MINOR_CIVS_CAPACITY` 41 (63 - 22).
  `MAX_MAJOR_CIVS` is now the global `g_iNumMajorCivs`, `MAX_MINOR_CIVS` is 63 minus it, and `OBSERVER_TEAM` (count - 1)
  follows it too. The totals 63 and 64 are unchanged.
- All arrays per major civ are sized by the capacity: `CvDiplomacyAI.h` (most of them), the minor-civ, military, grand
  strategy, culture, trade, deal, team and city-espionage classes, the goody-hut table. Resets clear the whole capacity.
  A search of the merged tree (section 3.7) finds no live array still sized by the run-time name; only three comments.
- Two vectors keep the run-time size and are resized at each reset: `CvPlayer::m_aiWarWeariness` and
  `CvCity::m_abIgnoredForExpansionBickering`.
- `MOD_GLOBAL_MAX_MAJOR_CIVS` is gone: `/DMOD_GLOBAL_MAX_MAJOR_CIVS=43` has no effect on this source. Its three uses in
  code (start regions, reuse of pantheons, the minor-civ type) are now run-time questions or removed. The known-players
  bit array is always 64 bits wide.

### 2.2 Where the count is set `[C]`

- `PerformDatabasePostProcessing` always sets 22 and writes it into `Defines`, with a new row `MAX_MAJOR_CIVS_CAPACITY`.
- `CvPreGame::setNumMajorCivs(n)` clamps to 22..43 and returns if nothing changes. Else it logs "This game has slots for
  %d major civilizations and %d City-States", updates the two `Defines` rows in the game database, and clears the two
  cached values in the interface's shared `GameDefines` table (through the metatable of the global).
- It is called from four places:
  - `resetGame()`: back to 22.
  - `onGameStarted()`: the highest slot from 22 up that a player, an AI or an assigned observer holds, plus one; else 22.
  - `CvGame::Read`: the save's count.
  - `CvDllNetInitInfo::Commit`: the host's count.
- The start-up log line "Supporting %i major civilizations" is removed.

### 2.3 Advanced Setup `[C]`

- The (3b) `AdvancedSetup.lua` becomes a Community Patch override. It offers slots up to `MAX_MAJOR_CIVS_CAPACITY` (a
  scenario keeps 22) and limits the City-States to 63 minus the highest slot in use. The DLL caps the number the same way.
- `StagingRoom.lua`: six loops run to the capacity instead of the count.

### 2.4 Saves and the multiplayer handshake `[C]`

- Save: the count field of #13690 stays at the same place (after the version string), but its tag changes from
  `0x4D434300` to `0x4D434400`. A save without the new tag, or with a count outside 22..43, gets a message box and the DLL
  ends its process. So every earlier save is refused, those written with #13690 alone included.
- Join: the joiner takes the host's count before it applies the settings, and takes the host's City-State number. A count
  outside 22..43 disconnects with a message. #13690 refused every host whose count differed.

### 2.5 What is removed `[C]`

- The folder `(3b) 43 Civs Community Patch` with its DLL; in `VPSetupData.iss` the three 43-civ components and types. VP's
  installer still deletes an old (3b) folder from MODS.
- `scripts/release.py` builds one pair of DLLs. The debug archive's layout becomes `Debug/Release` and `Debug/Debug`.

### 2.6 Relation to #13690 (ticket 5143) and #13894 (ticket 5704)

- **#13690** `[C]`: merged on master (`d3dd28603`, 2026-12-08), after the tag Release-5.5.1 and in no release. #13896
  builds on it and changes its tag. If both reach players in one VP release there is one save break; if #13690 ships
  first, #13896 is a second break `[I: from the tag change]`. 5143's take is the same step as this one, so 5143 should
  wait for whichever release carries both, or be taken first if 6.0 carries only #13690.
- **#13894** `[C]`: contained whole. All of 5704's findings apply: eight out-of-process stubs, and the staging-room edits of
  ticket 5437 cut again. #13896 changes more lines of `StagingRoom.lua` (`CheckGameAutoStart` among them), so 5437's
  anchors must be checked against this version, not #13894's. The join-data length guard of ticket 5705 comes with it.
- **#13876** `[C]`: contained whole; our two rows for it are in section 3.7.

## 3. What it means for VP64, per area

### 3.1 The x64 DLL: memory and array layout

- It needs no 64-bit work of its own `[I: nothing compiled]`: the changed code is plain arrays and loops.
- The server reads the DLL through its interface and the database, not by member offsets that depend on the count; the
  proxy and server sources cannot name the macros at all (issue 4253) `[C]`. Pre-game and join data cross as opaque bytes
  `[C]`, so a wider bit array changes nothing there.
- Memory: the author names about 40 MB more at 22 civs. `player-limits.md` 2.2 estimated 2-3 MB for the fixed arrays `[I]`.
  The two do not agree and neither is measured by us. In the server's 64-bit space 40 MB does not matter; on the stock
  and patch-off route it is in the 32-bit EXE's space, where it does. Confirm by one memory reading of both DLLs.
- A count that changes at run time weakens one recorded argument: `proxy-design.md` grades a city-state binding `pure` with
  "`MAX_MAJOR_CIVS` a build constant" `[C]`. It changes only between games, so the grade should hold if the proxy's cached
  answers are dropped at a game's start, load and join `[I: to be checked at the take]`.

### 3.2 The server's reads of DLL data

- **The save check refuses every save** `[C reading; effect I]`, `server/src/remote/srv_remote_savevariant.cpp`. An
  unmarked save's count comes from the size N x N of `CvGameTrade`'s two arrays. The pull request declares them 43 x 43
  and still writes them whole (`CvGameTrade::Serialize`), so N is 43 for every save. `SrvMajorCivs()` is 22. The result is
  exit code `0x20562B16` (43 against 22) and the D118 popup, on each load.
  - Change: for this DLL read the tagged field after the version string and accept 22..43.
  - Keep a refusal of our own for a save without the new tag. Otherwise the DLL shows its message box and ends the server
    process from inside, where nobody sees the box and the report names a dead server instead of an old save (D118).
- **`SrvMajorCivs()` goes stale** `[C]`: it is set once, after `PerformDatabasePostProcessing`, which now always says 22.
  Besides the save check, the headless host uses it (`server/src/srv_main.cpp`): it refuses more than 22 majors in
  `server.cfg`, and its leader loop and slot report stop at 22. They need the capacity row as the slot limit and
  the live value after the game start. The boot guard itself passes (22 + 41 = 63).

### 3.3 The interface's copy of the count

- The database part works `[C]`: `srv_remote_db.cpp` replays a prepared `UPDATE` on the game database to the EXE's
  database at once. That each of the four callers runs on a thread with a channel is `[I]`.
- **The `GameDefines` part does not** `[C reading; effect I]`. In the server, `lua_getglobal(L, "GameDefines")` on a scratch
  thread returns a copy of the table made by `proxy/src/proxy_lua.cpp` (`EncTable`), which carries no metatable. The pull
  request then treats the copy itself as the table and clears the values there. The EXE's table keeps its old values, and
  its "not available" log line does not appear, because the copy is a table.
- Who is affected: only games with more than 22 majors (and the first game after one). Interface scripts that read
  `GameDefines.MAX_MAJOR_CIVS` keep 22 if it was read before the start: lists leave out majors 22-42, and City-State loops
  start at 22 instead of after the majors.
- Change: under `VP_OUT_OF_PROCESS` clear the two values by a small chunk of Lua run in the EXE's Lua state, a path the
  bridge already has, or by a hook in the proxy. Proof: a 30-civ game on the product path whose diplomacy list and
  City-State list are complete.

### 3.4 Build and release tools `[C]`

| Tool | What happens on this source | Change |
|---|---|---|
| `tools/x64-dll/build_all.py` smoke step | no "Supporting N major civilizations" line: **every build fails the step** | accept the source without the line; check the capacity row |
| `build.py --major-civs 43` | a define without effect: a 22-43 DLL stamped `+m43` | refuse the switch on such a source |
| `tools/release/pack.py --major-civs 43` | no (3b) DLL in the tag: stops | no 43 take for such a release |
| second take, 43 purity list, 43 parity baseline | not needed | one take; run the 43-civ parity game on the one DLL |
| 43-civ journeys and whole games | rely on the variant build | run on the one DLL with 43 slots chosen |

The tools must keep both forms as long as hotfixes for VP 5.5.1 or 5.4.8 are built.

### 3.5 Installer payloads and the launcher package format (epic 5672)

- Today the installer carries `std` and `m43` and picks one by the SHA-256 of VP's DLL. For a release with this pull request
  there is one VP DLL, so one `std` payload. `build_installer.py` already builds without `--work43`, and
  `vp_releases.py` skips a tag's missing 43 DLL `[C]`.
- Launcher format 1 needs no change `[C, branch origin/lead1-5672]`: `package.py` requires `std` first and accepts it alone,
  and `package_reader.py` judges each package by itself. Section 31 of that branch's `release-builds.md` speaks of two zips
  per release; that text becomes "one per variant the release has". `m43` stays a legal name for older releases.
- The meaning of `std` changes from "22 civilizations" to "the only one". Player texts that say "the 43-civilization
  variant" (installer, notices, `docs/OPTIONS.md`) need a pass for that release `[C: the texts exist]`.
- **Trap for players** `[I]`: after the VP update a 43-civ player gets the `std` patch, which is right but looks wrong.
  One line in the notes settles it.
- **Idea 0469**: its steps S1 to S3 (both packs in one install, an option to choose) have no purpose on such a release.

### 3.6 Saves (D239, D240) and multiplayer (D398)

- D239 says builds of one VP version are save compatible. Taken with its own VP release, the break falls on the version
  boundary and D239 holds. Taken early, VP64 and the stock game of one version could not read each other's saves, and
  "Remove 64bit patch" (D240) would strand a player's game `[I from 2.4]`.
- Every save of VP 5.5.1 or earlier and of every VP64 build so far is refused on the new version, with and without the
  patch `[C: the tag]`. The release notes and the installer's save note must say so.
- A 22-civ game's save body grows by about 972 KB before compression `[I: arithmetic of player-limits.md 5.1]`.
- Multiplayer: both sides run the same patch and modpack, so both have the same DLL. The joiner's server takes the host's
  count through 3.3's path and inherits its gap. Human players sit only in slots 0-21 (`player-limits.md` 3.1), so a
  bigger count means more AI players, not more humans.

### 3.7 The layered rebuild's carry rows (D429)

Method `[C]`: `tools/release/series/carry.tsv` (172 rows) against the functions named in the hunk headers of the three own
commits, and a read-only `git merge-tree` onto 5718's trial stack (`layered-rebuild-trial-5718.md`, final tip `9112f6f95`). A change in a function
that git's hunk header does not name would be missed.

- **The three own commits: no conflict in DLL source**, only the file hashes in the Community Patch `.modinfo`.
- **The whole pull request** onto the same stack: conflicts in `CvTeam.cpp` (#13876 against our row `22a12e2bc`) and in
  `Exe/CvExe.cpp` and `Exe/CvExeApi.cpp` (#13894).
- On the current 5.5-based pin the own commits also conflict in four DLL files and the removed (3b) files. That is one
  more reason not to take it ahead of a release.

| Row | Layer | Meets | Expected verdict `[I]` |
|---|---|---|---|
| `2b70ae03d` danger-map cache | speed | `CvTeam::setHasTech` | keep: another problem |
| `b3932ad6c` deferred AI diplomacy (and merge row `25c0e3808`) | feature | `CvDiplomacyAI::DoSendStatementToPlayer` | keep: another problem; its loop over majors is right with a run-time count |
| `af7e1a681`, `126d6de1a` team array resets | fix | `CvTeam::uninit` | keep: the pull request widens only the two vassal-tax arrays, ours widen others |
| `992940fa9`, `79e4e8100` Lua guards on a major's index | fix | use the count only | keep: the bound now follows the game |
| `22a12e2bc` observer team status | fix | #13876, same problem | upstream's part decides: drop if the 5386 save passes without it |
| `0ad1ec653` #13876's `CvGame.cpp` part | picked | contained | drops once the base has #13876 |
| `02c20cc10`, `2a5c7d3cd`, `bb7f8c276` | picked | same files | already on upstream master; they drop with the base |

By the D429 rule none of the five rows of the first three lines is put back unread, although all apply without a conflict;
`22a12e2bc` is judged with #13876, whichever of the two pull requests brings it.

## 4. Recommendation per area

| Area | Verdict | What |
|---|---|---|
| The take as a whole | **wait** | only with the VP release that contains it and #13690 (H2); nothing early, the arrays commit included, since it alone breaks saves |
| x64 DLL source | **take as is**, one addition | plus the `GameDefines` refresh for the out-of-process build (3.3) and 5704's eight stubs |
| Server | **adapt**, in the same step | save check, live count, headless slot limit (3.2) |
| Build and release tools | **adapt** | section 3.4; both forms supported |
| Installer, launcher format | **adapt** | one `std` payload; format 1 as it is |
| Saves | **accept the break** at the VP version | notes for players |
| Carry rows | **keep, read five, drop what the base holds** | section 3.7 |
| Idea 0469 S1-S3 | **do not build** | unless upstream closes #13896 |

## 5. Questions for the MC

1. Hold #13896 under H2 together with #13690 (ticket 5143) until a VP release contains it? Recommended: yes.
2. File one ticket now for sections 3.2 to 3.4, blocked by "#13896 merged upstream"? Recommended: yes, and name it in
   5720, so that a 6.0 tag that contains the pull request does not surprise the rebuild.
3. Drop the `m43` payload from the first VP64 release on such a VP version, and keep it for 5.5.1 and 5.4.8?
   Recommended: yes.
4. Park idea 0469's steps S1 to S3? Recommended: yes, until #13896 is merged or closed.
5. Tell the author anything (the 40 MB on the 32-bit side, the silent case of the `GameDefines` refresh)? Recommended:
   no (D344), unless someone upstream asks.

## 6. Not verified

- Nothing was compiled or run. The effects in 3.2 and 3.3 follow from the code on both sides and were not seen.
- The author's test results, the 40 MB figure and turn times.
- Whether the pull request will be in VP 6.0; it is a draft of 2026-12-18 and may change.
- How the 43-civ option `[Proxy] LeaderScenes` should be chosen when the count is a run-time value.
- The 43-count's effect on AI turn time in a 22-civ game (resets and saves now cover 43 entries).
