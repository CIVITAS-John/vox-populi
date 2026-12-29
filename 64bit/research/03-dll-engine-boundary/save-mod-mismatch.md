# A save loaded with a different set of mods (ticket 0681, 2026-11-22)

Scripts and inputs: `server/evidence/0681/`. Nothing of the owner's save or logs is committed; the save is named by its
hash only. Section 1 is the diagnosis, 2 what a header can tell, 3 the stock game, 4 the server's check (the code),
5 the commands, 6 the end at the DLL's first deserialization error (ticket 0744, K31), 7 the same failure from a
header DLC list that is not the body's (ticket 5112, c5h test saves; K49), 8 a VP save loaded from the plain main menu (ticket 5134; K52),
9 the game data hash computed offline, and fork #81: a 5.5.0 save on Vox Populi data newer than 5.5.1 (ticket 5490; K75).

## 1. The crash of 2026-11-22 20:53 and its cause

- **Report**: `%USERPROFILE%/Documents/My Games/Sid Meier's Civilization 5/VP64/reports/20261122-205321` (test build
  0.1b3-UNTESTED-main-0d3114c03, EXE build 26577625): stage server-death, code engine-exception, the failed call
  `ICvPlayer1::Read(FDataStream &)`, the EXE's `StreamRead` (served call `rtE:StreamRead` 0xFFF10010) threw a C++
  exception 76 s after the start. [C: report.txt, vpproxy.log]
- **Which save** [C]: the server's line `save variant: save "Release-5.4.8-80-g1b87dd185 Copy" ... database at 22556`
  names the body's version string and the offset of its embedded database. `save_body_id.py` over the owner's save
  folders (read-only) finds exactly one save with that pair: a `ModdedSaves/single` turn-58 save written 2026-11-22
  15:26:47, SHA-256 `f1f153f4c8baa2055ae6855b6116e587e5d2702cc055248b0b64a4ed9265c29d`, body 19,332,646 B (its
  database size field at 22552, the magic at 22556). The version string is the x64 DLL pin 1b87dd185 of 0.1b2 and 0.1b3:
  **the save was written with the patch ON**.
- **Mods** [C: the run folders' `server.log` line `decals: mods: N activated in ... Civ5ModsDatabase.db`]: the session
  that wrote it (run 20261122-152245) had 9 activated mods: (1) Community Patch v151, (2) Vox Populi v17, (3a) VP - EUI
  Compatibility Files v1, (4a) Squads for VP v1, InGame Editor+ v41, Quick Turns v10, **VernsImprovedCommanderInfluenceBorders
  v1, VernsTweaks v1, Wake All and Upgrade All Units In Military Overview v1**. The crash session (run
  20261122-205204) had the first 6. All three missing mods have `AffectsSavedGames` 0 in their `.modinfo`, so **the save
  header does not list them**: its mod list is CP v151 and VP v17 only, the same as the active set's save-affecting mods
  (`save_mods_scan.py`). The EXE therefore saw no mismatch and loaded the save with the mods that were active.
- **The database difference** [C: `db_diff.py` on the two sessions' `db/Civ5DebugDatabase.1.db`, the engine database
  the proxy snapshots at the load]: 45,334 rows (15:12 session, 9 mods) against 45,101 (crash session): UnitPromotions
  420 / 419 (VernsTweaks adds `PROMOTION_BT_MOVEMENT`), Unit_FreePromotions 950 / 735, Unit_Builds 83 / 66,
  CustomModOptions SQLITE_LOGGING 1/0, GLOBAL_PURCHASE_FAITH_BUILDINGS_IN_PUPPETS 1/0, BALANCE_RECON_ONLY_ANCIENT_RUINS
  0/1, Defines MINOR_MAX_XP_VALUE 999/70.
- **Offline reproduction** [C, 2026-11-22 21:30-21:40, `repro_offline.sh`]: the x64 server in direct mode
  (`server/run_server.py --load`) with the 0.1b3 binaries copied from the install and checked by hash (server.exe
  `b4098124...`, x64 DLL `4c5da20e...`), a copy of the save, and each engine database:
  - the 15:12 database: loads, body used up exactly (19,332,646 B, game section 27,676 B);
  - the crash session's database: `EXCEPTION 0xE06D7363 in load` (the server's memory stream raises at its end; the
    same read past the end as the EXE's `StreamRead` live).
  Bisected with `db_variants.py` (copies of the crash session's database with parts of the other): the three option
  values and the Defines value alone change nothing (all fail); **the one UnitPromotions row alone makes it load**
  (with or without the Unit_FreePromotions and FriendlyLandsPromotion rows); Unit_Builds alone fails.
- **The DLL's own check** [C: `CvGame.cpp:11004-11017` and `CvGlobals.cpp:4604` at 1b87dd185; the crash session's
  `Logs/custommods.log`]: `CvGame::Write` writes, after the u32 save version, a 128-bit **game data hash** (FNV-1a over
  the count and the `Type` names of about 75 info tables, promotions among them); `CvGame::Read` compares it with the
  running one and only logs `WARNING - Save data hash mismatch! Load will be attempted but corruption or crash is likely.
  Save Hash = [0x9b1c10f9-0xbd3db0a1-0x2727ecfe-0x06656a49] Game Hash = [0x4510836f-0x6b3aac37-0x0fa52c26-0x20ec3e4f]`,
  then reads on; a later `CheckSentinel - Deserialization Error` shows the misread, and a read past the end ends it.
  The offline arms log the same pair. The successful 15:22 load logs no mismatch.
- **Where the format depends on the promotion count**: not found by reading; the containers checked carry their own
  counts (`CvBitfield`, `std::vector`, `PromotionArrayHelpers`). Open [I]: a member sized by `GC.getNumPromotionInfos()`
  without a count, between the start of the player section and the first sentinel. What would confirm it: a debug
  build that logs the stream position at each sentinel.
- **Not a patch fault** [C]: the same binaries load the save once the database matches, and the stock game fails the
  same way (section 3, [L]). D239 (one VP version's builds interchangeable) is not touched: the save loads in a build
  of 5.4.8 with the mods it was made with.
- **The earlier report of 18:23** (0.1b2 33c3fcb44, same save, 9 mods but a different engine database: 835 tables,
  39,922 rows): the DLL logged a hash mismatch too (Game Hash `0xd35b28b0-...`), and the server ended on its database
  check (`table sqlite_stat1 differs`), code database. Same cause class, another signature. [C: that run's logs]

## 2. What a player's save header can and cannot tell

- The EXE writes the activated mods with `AffectsSavedGames` 1 into the header and re-activates them on a load. A mod
  with `AffectsSavedGames` 0 is never listed, whatever it does to the database (VernsTweaks adds a promotion and
  changes options). So the header detects version and presence differences of save-affecting mods only.
- The DLL's game data hash detects any change to the info tables it covers (count or Type names), whichever mod made
  it, but only inside `CvGame::Read` (body offset 4..19) and against the running database.

## 3. The stock game (patch off) on the same load [L, 2026-11-22 21:55-21:59]

c5h-c (EXE build 4390913, the instance's 32-bit DLL i0-ship `bbfacca1a`-ia, SHA-256 `e589306e...`, mods cp, vp, eui;
a copy of the save put in and taken out by hash with `saves_snap.py`):
- the DLL logs the same `WARNING - Save data hash mismatch!` with the **same Game Hash** `0x4510836f-...` as the owner's
  session on EXE build 26577625: the hash is the DLL's, made from the database, so the EXE build does not matter;
  then `Potential savefile format mismatch` (another DLL build string, harmless here) and `CheckSentinel -
  Deserialization Error`;
- 2.5 min after the launch VP's own **"Game Crash"** box: `0xe06d7363`, "Unhandled C++ exception - likely allocation
  failure (32-bit address space exhausted)", with advice on memory. The address space was not exhausted (largest free
  block 1.6 GB); VP's crash handler labels every unhandled C++ exception so. Nothing names the mods.
So the stock game crashes on this save as the patch did, and its box points the player the wrong way.

## 4. The server's check (ticket 0681, `server/src/remote/srv_remote_savemods.*`) [C offline, L live]

- Signal: the DLL's own mismatch warning, seen by the server's log service (`srv_ifaces.cpp`, every `CustomMods.log`
  line; that log is always written). No load is refused for the warning: a mismatch can load (a mod adding a row at the
  end of a table may not shift what the save layout reads), and stock allows it. (Corrected 2026-11-25, ticket 0744:
  was "No load is refused"; since 0744 remote mode ends the server at the DLL's first `Deserialization Error`, the
  point where the DLL itself has failed to read: section 6.)
- At each load (`ICvGame2_Read` in remote mode, `srv_save.cpp` in direct mode) the server logs `save mods: load of
  '<file>' (body version ..., game data hash ...)` with the save header's mods (read-only; the file name from the
  load path in direct mode; in remote mode the DLL's pregame `loadFileName` is EMPTY [L, arm 2 run 1, 2026-11-22
  22:26]: the EXE keeps the name, so on a mismatch the server finds the save among `ModdedSaves` and `Saves`, newest
  first, by its inflated body's first 4 KiB, inflating only each file's first zlib piece: 0.01 s on c5h-a; the 4 KiB are
  the bytes the 0354 save-variant scan reads anyway, never a byte more: a first version that read 4 KiB on its own ran
  past a short body's end and ended hutest's `streamread` scenario, `test_served_exception_text`, 2026-11-22 23:3x
  [C]), the active mods (`cache/Civ5ModsDatabase.db` through System32's `winsqlite3.dll`, with
  each mod's AffectsSavedGames), the difference in the mods a save lists, and the active mods saves never list.
- On the DLL's warning: one `save mods: LOUD:` line with both hashes and that list; on `Deserialization Error` one line.
  The mismatch stays armed for the session (no load-end mark exists in remote mode). A later deliberate end of the
  server (`WriteFatalRecord`, any code but a render module's) writes `code: save-mod-mismatch`, the player's summary
  ("This save was made with a different set of mods (or mod versions) than the mods active now, so the game could not
  load it; this is not a failure of the 64-bit patch, and the same save fails in Vox Populi without the patch too.
  Load the save with the mods it was made with.") and a reason with the detail and the original failure. The proxy
  already puts the server's summary into the popup and report.txt for a server death (ticket 0641).
- **Live, patch ON [L, 2026-11-22 22:35-22:40, c5h-a, EXE build 4390913** (no 26577625 instance in mods form was
  free), this branch's server.exe and proxy built from pin 1b87dd185 (x64 DLL `b84aa3e9...`), a pack made with
  `tools/release/pack.py` for the instance's fallback DLL (`3c2f47da...`), pack=1, mods cp, vp, eui, a copy of the save
  in and out by hash, `server/evidence/0681/arm2.sh`]: the server died as before (exit 6, `kRtE_StreamRead`), and
  report.txt says `code: save-mod-mismatch`, popup-summary.txt is the player's text above, and the reason names the
  save (`found by its body among the saves in 0.01 s`), both hashes, the header's mods (CP v151, VP v17), the active
  ones, "difference in the mods a save lists: none", the AffectsSavedGames = 0 note and "deserialization errors 1".
  The popup's own first line is still the generic "The game's 64-bit server stopped with this error: exe_exception
  ..." (ticket 0511's server reason).
- **The proxy's stage and the popup's first line** (after 0682, D240; 2026-11-22 23:00-23:15) [C hermetic]: the proxy's
  `ReportFailure` turns a server death whose `server-fatal.txt` code is `save-mod-mismatch` into the stage `save-mods`
  (its summary the server's words, the default ending "the game had to end."). vp64helper's popup (both the `popup`
  verb and D240's `failed` popup) opens with the plain line "This save was made with a different set of mods than the
  mods active now, so the game could not load it; this is not a failure of the 64-bit patch, which stays on." (the
  failed popup adds D240's Remove / Close sentence), then the server's summary, then the server's technical reason as
  "Details: " (for every other stage ticket 0511 puts that reason first; MC #10855: nothing technical before the mods
  line). Remove 64bit patch stays offered. `proxy/tools/test_vp64helper.py` 448/448 with its ASan arm (save-mods,
  look-alike stages save-modsx / xsave-mods refused, no Details line without a reason). Not yet seen live: the run on
  c5h-a predates this stage.
- Proposed, not built: a warning before the load (the front end would need the running game data hash, which only the
  DLL computes after the database is cached); a record "game data hash -> every activated mod" written at each save
  so the report can name even the AffectsSavedGames = 0 mods the save was made with; not switching the patch off
  (`failed=1`) after a mod-mismatch failure.
- Tests: `server/tests/tools/test_save_mod_mismatch.py` (the pure block compiled on its own, 14 checks; the save copy's
  body hash; the two offline load arms, the failing one checked for its exit code and lines).

## 5. Commands

```
python -I -X utf8 server/evidence/0681/save_mods_scan.py "<Saves or ModdedSaves folder>"     # header mod lists
python -I -X utf8 server/evidence/0681/save_body_id.py "<folder>"                             # body version + db offset
python -I -X utf8 server/evidence/0681/setup_repro.py C:/c5-64bit-work/0681                   # copies, by hash
python -I -X utf8 server/evidence/0681/db_diff.py A.db B.db
python -I -X utf8 server/evidence/0681/db_variants.py C:/c5-64bit-work/0681
bash server/evidence/0681/repro_all.sh with-extra-mods crash-session t-UnitPromotions ...      # 5-8 s per arm
C5_SERVER_BIN=<build_server out>/bin C5_0681_WORK=C:/c5-64bit-work/0681 \
  python -I -X utf8 server/tests/tools/test_save_mod_mismatch.py                               # about 35 s
```
`repro_offline.sh` names `C:/c5-64bit-work/0681/bin` (the copied 0.1b3 binaries); `setup_repro.py` adds the x64 DLL
there as `CvGameCore_Expansion2.dll`, the name `run_server.py`'s server.cfg uses (`FAILED: cannot load the DLL` without
it, 2026-11-22).

**Later effect, K31 (2026-11-25, ticket 0741):** a misread of this kind can also damage the server's memory before the save read fails: in the owner's beta 3 game of 2026-11-23 the server's render thread faulted in IceTapReader::poll 0.107 s after the DLL's Deserialization Error (research/05 renderer-failure-modes.md 6; research/06 known-crash-causes.md K31). Fix: ticket 0744 ends the server at the DLL's first Deserialization Error (section 6).

## 6. The end at the DLL's first deserialization error (ticket 0744, K31, the MC's ruling (c) of 2026-11-25)

**Where the line comes from** [C, the pin's source 1b87dd185, the kept plain copy `C:/c5-64bit-work/keep/pins-0.1b/
src-x64-1b87dd185`]: `CheckSentinel` (`CustomMods.cpp:613`) logs `Deserialization Error` through `CUSTOMLOG`
(`CustomMods.log`) when a read's sentinel is not `0xDEADBEEF`, and reads on. `MOD_SERIALIZE_INIT_READ`
(`CustomMods.h:1458`) is its only caller, in five save readers: `CvTeamTechs::Read` (`CvTechClasses.cpp:2226`) and the
`operator>>` of `CvEspionageSpy`, `CvPlayerEspionage`, `CvCityEspionage` and `CvEspionageAI` (`CvEspionageClasses.cpp`).
Nothing else reads with it, so the line only ever comes from a save's read, and by then the read is already out of
step (the sentinel is the word after a version: an earlier field took the wrong number of bytes).

**What the server does** [C, offline]:
- (c) `SrvSaveMods::OnDllLog` (`server/src/remote/srv_remote_savemods.cpp`): at the first such line after a load began
  (`BeginLoad`; the count resets there) it logs `save mods: LOUD: the server ends at the DLL's first deserialization
  error of the load (exit 6, code save-mod-mismatch; ticket 0744)` and calls the end hook with exit 6. Remote mode sets
  the hook to `SrvRemote::ReportAndExit` (`srv_remote_main.cpp` `RemoteMain`), so the server writes server-fatal.txt and
  ends at once, on the DLL's reading thread, inside the DLL's log call; nothing of the DLL runs after the line. The log
  service (`srv_ifaces.cpp` `SrvLogFile::Write`) now writes the line into `CustomMods.log` first and hands it on after
  (the end closes the file). A line before any load began ends nothing (one line says so). Direct mode
  (`run_server.py --load`, `srv_save.cpp`) sets no hook and reads on as before: it is a development tool, and an ASan or
  page-heap run of a misread (renderer-failure-modes.md 6, "What would confirm it") needs the read to go on.
- The record: exit 6 (FatalWords' engine-exception) is overridden to `code: save-mod-mismatch` with the player's words
  of section 4 (`PlayerSummary`, unchanged); the reason holds the mismatch detail (both hashes, the save, the mods) or,
  when the DLL logged no hash mismatch before the error, "a deserialization error ... without a game data hash
  mismatch before it ... most likely made with other mods or mod versions than the active ones" and the mods line; then
  `deserialization errors 1; the server ended at the DLL's first deserialization error (ticket 0744): ` and the end's
  own text. The proxy turns it into stage save-mods (section 4), so the popup opens with the mods line, not the generic
  server-death one.
- (a) `OverrideFatal`: after a deserialization error (the count > 0) a `render*` end is overridden too, its code kept as
  "what ended the server (code render-ice)"; with the hash mismatch alone (no deserialization error) a render end keeps
  its own code, as 0681 had it.
- (b) `WriteFatalRecord` (`srv_exe_crash.cpp`) writes a `pid: <server pid>` line after `exit:`. The proxy
  (`proxy_rt.cpp` `ReadServerFatal`) takes a record whose exit code differs from the server's when the record names this
  server's pid and the server ended by an exception code (`ProxyReport::UseFatalRecord`, `proxy/src/proxy_report.h`: the
  NTSTATUS error class but 0xC000013A, and 0x80000002..4), with the log line `server-fatal.txt names exit N and this
  server's pid P; the server then ended by exception code 0x... before its own exit: its record is used (ticket 0744)`.
  A record without a pid line (an older server) or of another pid is refused as before, with the reason in the line.
- Saves made with the same mods log neither line: nothing changes for them (D239). No load is refused before the DLL
  itself fails to read. No option key (D255): the end costs nothing on any other load and replaces a crash.

**Tests** [C, 2026-11-25, offline, no game]: `server/tests/remote/test_savemods.py` (25 checks: the end with and without
the hash line, direct mode, (a) for ice and units, the negatives render-nosentinel / noload / same, a returning hook
called once, the proxy's rule over 12 inputs); `test_exe_crash_report.py`'s fatal cases check the pid line;
`proxy/tools/test_proxy_session.py` loader cases `death-server-fatal-pid` (a record of this pid, exit 5, code
save-mod-mismatch, then 0xC0000005: used, stage save-mods, the server's words in the popup) and
`death-server-fatal-otherpid` (refused). Not seen live: no game was run for 0744; the first live sight is a mismatched
load on a build with it.

**Limit** [I]: the damage of K31 may begin before the first sentinel (the misread's earlier fields are read before the
sentinel that shows it); the end removes what the DLL would read after it, which in K31's game was 0.107 s of reading
before the render thread faulted. (a) and (b) cover a fault that wins that race.

## 7. A save whose header names other DLC than its body was written with (ticket 5112, 2026-12-01)

The same failure as section 1 by a second trigger: not the mods but the header's **DLC list**. Found by ticket 5104
(`../08-performance/memory-cache-matrix.md` section 1): saves of new VP 5.5 games played in civ5-headless (c5h) crashed
the real EXE at load four times of four. Evidence and scripts: `server/evidence/5112/` (`dlc_header_5112.py`,
`load_5112.py`, `loads/`). Instance c5h-55-d (VP 5.5 mods form, EXE build 26577625, Vibrant Textures), patch off, the
DLL beta 6's 32-bit pin `-ia` (`8ec8bc39`, i0 77812123a); runs 2026-12-01 19:32-19:44 EST.

**The difference** `[C, header bytes, server/tools/civ5save.py info]`: the c5h save of 5104's M1 T100 game (`09f596c4...`)
lists **2 DLC** (Expansion - Brave New World, Upgrade 1); the kit save `HI-KIT-MEDIEVAL-LARGE-55-T200` (also c5h-made,
0836), the x64 server's save of the same spec (`m1x-t100`, `ef41a44b...`) and every save the EXE wrote on c5h-55-d list
**13** (the 11 content DLC Mongolia, Spain and Inca, Polynesia, Denmark, Korea, Ancient Wonders, Civilization 5
Complete, Babylon, DLC_SP_Maps_2, DLC_SP_Maps_3, Expansion - Gods and Kings, plus the two). The bodies start alike: save
version 0, the same 128-bit game data hash `0x7a94aee6-0xb02f569c-0x3a3a98d4-0xc6c4409a` (body offset 4), so the
database the body was written with is the same in all three. Why 2: c5h writes the header's DLC list from its game
folder (civ5-headless `HHSaveGame.cpp` `SaveDlcList`: the keyed packages under `<game>\Assets\DLC`), and 5104's game
folder `C:/c5-64bit-work/5104/in/gamedir-novt` held only `Expansion2`, `Shared`, `Tablet`, `UI_bc1`, `VPUI` (its
`Headless.log` lines 45-53, then `save DLC list: 2 package(s), 1 blocked by mods`), while 0836's
(`C:/c5-64bit-work/0836/gamedir-novt/Sid Meier's Civilization V`) held all of them (`13 package(s)`). The database c5h
plays with is a separate input (`--db vp55-cpvpeui-c5hbuilt.db`, 45 civilisations), so the game itself had the full
rules while its header said 2 DLC. How 5104's folder came to lack the 11 is not recorded: `inputs_5104.sh` copies 0836's
folder, whose game sits one level lower; neither folder is on disk now `[I]`.

**The live A/B** `[L, four loads, server/evidence/5112/loads/]`:

| Load | Save (copy) | Header DLC | Body | Outcome |
|---|---|---|---|---|
| a | `C5112-M1C5H-DLC2-T100` = the c5h save as made | 2 | c5h M1 T100 | **crash** at 143.8 s: `Save data hash mismatch` (save `0x7a94aee6...`, game `0x435873e9-0x528a0b30-0xc99694f3-0x15b92222`), then 0xe06d7363, the same EXE frames as 5104's four |
| b | `C5112-M1C5H-DLC13-T100` = (a) with only the DLC list replaced by the kit's 13 | 13 | byte-identical to (a) | **loaded** in 112.5 s, turn 100, human's turn, 79 x 53, 45 civilisations, no hash mismatch |
| c | `C5112-KIT-DLC2-T200` = the kit save with its DLC list cut to (a)'s 2 | 2 | the kit's (loads normally) | **crash** at 139.5 s, the same hash mismatch and the same frames |
| d | `C5112-S2AUTO-T304` = 5104's `AutoSave_Post_0304 AD-1868`, written by the EXE with beta 6 on (cell S2-M2-t300-r2) | 13 | the x64 server's | **loaded** patch off in 145.6 s, turn 304, 97 x 66, no hash mismatch |

`dlc_header_5112.py swap` rewrites only the header's DLC block and checks that the other header fields, the pregame and
every compressed body piece stay byte-identical. So the header's DLC list alone decides the outcome: **the EXE loads a
save with the DLC set its header names** (the game hash it computes then differs: `0x435873e9...` with 2 DLC, equal to
the body's with 13), the DLL warns `Save data hash mismatch` (`CvGame.cpp:11121` at 77812123a) and reads on with a
database whose tables differ from the writer's, as in section 1. Which table's row count first moves the read out of
step was not bisected `[I]`; the 11 DLC add civilisations, leaders, units, buildings and wonders.

**Where it ends** `[C, the full dump 20261201_143104_pid35912 and the minidump of 14:30:53, cdb with the pin -ia PDB]`:
`TradeConnection::Serialize<.., CvStreamLoadVisitor>` (inside `CvGame::Serialize` -> `CvGameTrade`) resizes a vector
by a count read out of step (`_Insert_n` in the frames; about 1.66 GB committed below 2 GB at the box), then reads its
elements through the EXE's stream until the file ends. The EXE's save piece reader asks its inner file stream for
the next piece's 4-byte length (and checks it against the 64 KiB piece size); the file stream has no bytes left and
raises its stream exception, a `stdext::exception` with the text `unknown`. VP's handler shows "Game Crash". The three
EXE frames of every crash record of this cause are, innermost first, that throw, the file stream's exception call and
the piece reader's length read (the crash records' EXE offsets are masked in `server/evidence/5112/loads/`; no EXE
address of this build is written here). So the trade section is where the misread runs out of input, not where it
starts.

**Reach (D239)** `[C header bytes, L one load; I for the rule]`: a player's save cannot carry this mismatch. With the
patch off the EXE writes header and body against one database; with the patch on the EXE writes the save file and its
header from the player's own install and the server writes the body with the database of that same session
(`../06-tooling-and-workflows/release-driver.md` W5.11, "Can the product's saves carry it?"). Load (d) is a beta 6
patch-on save (13 DLC) loading patch off; 5104's 25 S1/S2 cells loaded saves (x64-server-written, 13 DLC) with the patch on, 25 of 25 ok.
The fault needs a writer whose header DLC list is not the DLC set of the database it played with: civ5-headless on a
game folder that differs from its database's DLC, or a hand-edited header. A player who loads a save made with fewer
DLC than they own gets the save's set, which is the set the body was written with (no mismatch) `[I]`.

**Not the same as the dialog ledger's signature** `dc63afb95ff0` (`Game Crash`, 0xE06D7363 at
`KERNELBASE.dll+0x16AEE4`, 7 sightings on c5h-c and c5h-55-d by 2026-12-01 19:40): that signature is any unhandled C++
exception through VP's handler. Its first sighting (c5h-c, 2026-11-22 21:58, VP 5.4.8, EXE 4390913) has other frames
(`+0x42b4e5` <- `+0x430d3a`, "likely allocation failure") and is not this cause.

**The tool's fault and the guard** `[C offline, L]`: the fault is civ5-headless's rule (the header's DLC list from the
game folder, `SaveDlcList`) on a game folder that does not match the database it is given; the host is unchanged here
(its own repository). The guard is a check before a game loads a headless save:
`python -I server/evidence/5112/dlc_header_5112.py check SAVE REFERENCE` (REFERENCE = a save the EXE wrote on the
target install; exit 1 and the missing DLC named; `check-real-saves.txt`: the c5h M1 save and the cut kit save fail,
the repaired M1 save and the kept kit save pass) and `swap` to repair a header byte-exact. Failing-first offline test
`server/evidence/5112/test_dlc_header_5112.py` (5 tests: a repository test save cut to 5104's 2 DLC fails the check,
the repair gives back the original file byte for byte and passes); live: loads (a)/(c) crash, (b) loads. Runbook 3.15,
`../06-tooling-and-workflows/human-input-testing.md` (TRAP: the game folder writes the header's DLC list), known-crash
row K49. A guard in the harness's `frontend.prepare` (refuse a save whose DLC list is not the install's) or in
civ5-headless (warn when the game folder's DLC are not the database's) would catch it without a step to remember;
neither is built `[I]`.

## 8. A second load in one EXE session: the DLL's own read throws (ticket 5134, 2026-12-02)

Found by epic 5300's live run (5303, wB-5300 #27546) on c5h-55-c (VP 5.5 mods form + EUI, EXE build 26577625, the
0.1b6h1 pass-4 installer, pin d351d20b3, tools 37be55edc). Evidence (local, not committed): `C:/c5-64bit-work/5300/w2/
crash-5/` (the autosave copy `AutoSave_0009 BC-3640`, SHA-256 `11cbf94de79a2d20...`, the server's minidump and
`crashes.log`) and that run's folders `logs-s2m` (boot 1) and `logs-s2a` (boot 2). Driver and README:
`server/evidence/5134/`.

**What happened** `[C, the two run folders' vpproxy.log / server.log, report.txt, custommods.log, Lua.log]`: one EXE
process, two proxy boots. Boot 1 (13:20:09): MODS, NEXT, and the copy's MainMenu loaded the newest save by itself; the
engine database had **43,679 rows after FlushGameDatabaseData** (CP + VP + EUI); the save played. `Events.ExitToMainMenu()`
at 13:23:24; the main menu's show handler ran `Modding.ActivateDLC()`, which unloaded the proxy in order (13:23:55,
`detach: after the orderly shutdown`); the same MainMenu's `SystemUpdateUI.ReloadUI` handler then loaded the newest save
again (Lua.log `Reloading MainMenu UI... Load the last game save... AutoSave_0009 BC-3640`, 13:23:56). Boot 2 (13:24:25,
`shell: boot 2 of this EXE process`) had an engine database of **33,281 rows after Flush**: only **(1) Community Patch**
was active (report.txt `[mods]` from the EXE's mods database: CP v152 alone; custommods.log `BALANCE_VP = 0`; Lua.log, in
the front end between the exit and the reload: `The specified table GreatPersons doesn't exist`, `attempt to index local
'VP'`). The save lists CP v152 and VP v17. The server's database copy was identical to the engine's (the proxy only
mirrors it), the save-variant check passed (22 majors), the DLL logged its `Save data hash mismatch` (server.log `save
mods: LOUD ... only in the save: (2) Vox Populi v17`) and read on, as upstream's `CvGame::Read` does ("Load will be
attempted but corruption or crash is likely").

**Where it ended** `[C, cdb on the minidump with the 0.1b6h1 layout's PDBs, C:/c5-64bit-work/5087/i4/std/layout/
x64-d351d20b-p37be55e-pgo, server.exe e1183816..., x64 DLL 250d5509...]`: on the server's service thread,
`SrvRemote::OnCall` > `Dispatch_ICvGame2` > `ServerHook_ICvGame2_Read` > `CvGame::Read` (CvGame.cpp:11140 at d351d20b3)
> `CvGame::Serialize<CvGame, CvStreamLoadVisitor>` at CvGame.cpp:11041, `visitor(game.m_strScriptData)` >
`FDataStream::ReadString` (the closed-library stub `tools/x64-dll/closedlib-stubs/FireWorks/fw_datastream.cpp:291`, "bad
string length in the stream") > `FDataStream::RaiseException` > `throw std::runtime_error`. The field before it is
`m_aiGreatestMonopolyPlayer`, an enum map over the resource types (`operator>><ResourceTypes, PlayerTypes>`,
CvEnumMapSerialization.h): with CP alone the resource count differs from the save's, so the read was out of step from
there `[I, strong: the next field's length is garbage]`. No `catch` stood between the throw and the thread's start, so
VP's crash filter (installed by the DLL) wrote `CvMiniDump_...` and `crashes.log` and ended the server with
0xE06D7363. No `server-fatal.txt` was written, so the proxy's report said stage `server-death`, code `PeerDied`, not
section 4's `save-mods` stage and words.

**How 5303 reached a CP-only load** `[C, Lua.log, the MainMenu file]`: the c5h copies' install `Assets/UI/FrontEnd/MainMenu.lua` is NOT stock (SHA-256 `5c525c54...`, the install manifest's copy on every c5h instance, also in `perf/capacity/evidence/0158-games/*/c5h-*-restore.json`): it is the stock menu plus an auto-load of a "newest" single-player save on the first `SystemUpdateUI.ReloadUI` of each MainMenu context (`registered` is a file-local, so the context re-created after Exit to Main Menu loads again). After the exit the stock part's `ActivateDLC()` deactivated every mod and its ReloadUI fired the auto-load at once: a load from the plain (no mods) state, which the live arms below show is the whole cause; the second proxy boot plays no part.

**The fix in the server** (ticket 5134, `server/src/remote/srv_rt.cpp`): `SrvRemote::OnCall` catches a C++ exception
that escapes a served `Read(FDataStream &)` of any interface (the game, map, players, teams, deals, ...) and ends the
server on purpose: one `remote: LOUD: save-read: the DLL threw a C++ exception while reading the save in
<interface>::Read(FDataStream &) (<what>); served calls: ... (ticket 5134)` line, then `ReportAndExit(2, ...)`, which
writes `server-fatal.txt` (code `server-exception`; when the DLL had logged a game data hash mismatch for the load,
section 4's override makes it `save-mod-mismatch`, the proxy's stage `save-mods` and the popup's mods line). An exception
of any other served call is rethrown, so its behaviour (VP's filter and minidump) is unchanged. Nothing is refused that
read in step before: the catch acts only after the DLL itself has failed (D239).
Hermetic test, failing first `[L, 2026-12-02]`: hutest's scenarios `readthrow` (the fake DLL's `ICvGame1::Read` reads 4
bytes, then throws `std::runtime_error`) and `readthrow-unknown` (throws an `int`): on 0.1b6h1's own server.exe and
proxy (the layout above, no build) `readthrow` FAILS (server-report.txt `result: FAILED: an exception (see server.log)`:
the server's own unhandled-exception filter, as no VP filter is in the fake DLL). With this branch's server
(`server/build_server.py --config release --no-proxy`, the x64 DLL deps of the pin built by `build_all.py` with
`C5_RELEASE=Release-5.5`; the proxy of the same tree): `readthrow`, `readthrow-unknown` and 0359's `streamread` PASS
(server-report.txt `result: FAILED: save-read: the DLL threw a C++ exception while reading the save in ICvGame1::Read(FDataStream &)
(hutest: ...)`, host exit 3 through on_server_death). The first fixed build still FAILED: the generated method keys carry
the interface (`ICvGame1::Read(FDataStream &)`), so a prefix match on `Read(FDataStream` never matched and the catch
rethrew; the test caught it (corrected to a `::Read(FDataStream` match). Not run live: a P arm with the fixed server
(a server.exe of a newer tools commit beside 0.1b6h1's proxy is not a supported pair [I]; the next take or a build at that commit would show it).

**Live arms** `[L, 2026-12-02 15:25-16:2x, c5h-55-d (VP 5.5 mods form + EUI, EXE build 26577625, Vibrant Textures),
hidden, one D155 watcher per launch, every step by posted clicks on the game's own screens (no Lua-channel request), save
copies T5134-AUTO-T10 (= the 5300 autosave, 11cbf94d...) and T5134-REL55-TINY-T8 (= REL55-TINY_0008, 6d1f3a10...),
driver server/evidence/5134/drv_5134.sh; MC-B GO #27666]`:

| Arm | Patch, front end | Steps | Result |
|---|---|---|---|
| S1 (void) | off (VP 5.5's own 32-bit DLL fd2fc01f), the copy's auto-load MainMenu | MODS, NEXT; the auto-load picked the copy's own `auto/AutoSave_0009 BC-3640`, a 43-civ save of another run (not our copy) | VP's "Game Crash" (CheckSentinel, a 43-civ save on the 22-civ DLL): test input, not counted |
| S2 | off, fd2fc01f, stock-acting front end (`frontend.py prepare --mods ""`) | first boot: the main menu's SINGLE PLAYER > LOAD GAME (no MODS first; the list shows the ModdedSaves), T5134-AUTO-T10, Load Game | the EXE activated only (1) Community Patch (CustomMods.log `BALANCE_VP = 0`; the DLL's `Save data hash mismatch`, Game Hash `0x5467cf54-0x25c353c2-0x73116214-0x9f0f2aa8`, the same as the 5300 crash boot's running hash), then VP's own **"Game Crash"** 0xE06D7363, 25 s into the load |
| P | 0.1b6h1 (its installer), stock-acting front end | the same clicks in the FIRST boot of a fresh EXE | the 5300 signature exactly: FlushGameDatabaseData 33,281 rows (digest `2fad0cea33363f48`), CacheGameDatabaseData 33,451 (`a5ada89fa583e7d5`), `save mods: LOUD` (only in the save: VP v17), the server died in `ICvGame1::Read` (PeerDied), report `server-death` / `PeerDied`, FATAL exit 3, vp64helper not started (CreateProcessW error 1114, ticket 5133) |
| R | 0.1b6h1, stock-acting front end | MODS, NEXT, LOAD T5134-AUTO-T10 (boot 1, 43,679 rows); Exit to Main Menu > Yes; MODS, NEXT (boot 2, "taken over"), LOAD the same save; Exit; MODS, NEXT (boot 3), LOAD T5134-REL55-TINY-T8 | all three loads in game, no mismatch line, no box; 43,679 rows in every boot |
| R-b6 | beta 6 (0.1b6, its installer, proxy c61998c7...) | MODS, NEXT, LOAD T5134-AUTO-T10 (boot 1); Exit to Main Menu > Yes; MODS, NEXT (boot 2), LOAD the same save | both loads in game, 43,679 rows in both boots, no mismatch line, no box |

**Root cause** `[L, S2 and P; C for the read path]`: not the proxy's second boot. A Vox Populi save loaded from the
**plain main menu's LOAD GAME** (a player path: that list shows the modded saves and its Load Game button is enabled)
makes the EXE activate only (1) Community Patch for the load; the DLL then reads a VP save against a CP-only database,
misreads, and throws. The stock game (patch off) crashes on it with VP's "Game Crash" box; with the patch on the server
dies in `ICvGame1::Read` and the report says only server-death / PeerDied (fixed by the catch above: the save-mods popup).
The 5300 run reached the same load by the copies' non-stock MainMenu: after Exit to Main Menu its stock `ActivateDLC()`
deactivated the mods and its auto-load then loaded at once from that plain state. Why the EXE activates CP and not VP for
such a load is not established (the save's header lists both) `[I: the EXE's load-time mod activation; not read]`. The
player's normal route (MODS, NEXT, LOAD) loads the same save any number of times in one EXE (arm R: three boots).
**The copies' MainMenu** (test tool): every c5h copy's install `Assets/UI/FrontEnd/MainMenu.lua` (`5c525c54...`, the
manifest's) auto-loads the newest single-player save on the first ReloadUI of each MainMenu context, and its "newest" is
not reliably the newest file (arm S1 picked another run's autosave). A run that needs a given save uses
`frontend.py prepare` (`--load NAME`, or `--mods ""` and clicks), never the copy's own front end.

## 9. The game data hash computed offline; fork #81: a 5.5.0 save on Vox Populi data newer than 5.5.1 (ticket 5490, 2026-12-11)

Evidence and tools: `server/evidence/5490/` (`hashes.txt`, `offline/`, `acceptance.txt`; the scripts below). The
player's save, report zips and engine database stay local (`C:/c5-64bit-work/5490/`, D83); named here by hash.

**The report** `[C, the player's run-folder zip and report zip of fork #81, read 2026-12-11]`: a GEM (YnAEMP Yagem map),
huge, marathon, 43-civ game at turn 615 (`AutoSave_Post_0615 AD-1440`, 5,364,104 B, SHA-256 `f70528ef...`; body
68,632,613 B written by `Release-5.5-62-g35ed84e905+m43`, 0.1b7h1's m43 x64 pin) loaded on beta 8 (`x64 4973efca...`,
server `da4ba8db...`, proxy `38ddfd9a...`; manifest release Release-5.5.1) under Wine/Proton. Ten mods active: CP v152,
VP v17, (3a) EUI files, (3b) 43 Civs, (4a) Squads, Fast Marathon Train and Construct v4, Gedemon's YnAEMP v25, Ingame
Editor v39, RemoveBanLuxury v1, Units - No Futuristic Units v1 (City Limits v7, named in the report text, was not
active). The DLL logged `Save data hash mismatch` (save `0xcaabd9ac-0x450898da-0x8477f0d9-0xa0adf4fe`, game
`0x7df7a75a-0x08a1e47c-0xa4dc8f46-0xca2b93e5`) and `Potential savefile format mismatch`, read on with **no**
Deserialization Error, used the whole body and asked the EXE's stream for more: `rtE:StreamRead threw a C++ exception`
26.2 s after the start. The server ended on purpose (exit 6, `code: save-mod-mismatch`, section 4); the proxy's stage
`save-mods`, the helper's popup with the mods line; the patch stayed on (D240). The patch did what section 4 and K29
describe; the EXE did not crash.

**The hash, re-implemented** `[C]` (`server/evidence/5490/gamehash.py`, stdlib only): from the DLL's own source (VP,
GPL; `CvGlobals::calcGameDataHash`, `CvDllDatabaseUtility::PrefetchCollection` and `SetGlobalActionInfo`, equal at
35ed84e90 and 22a12e2bc): four 32-bit words start at `0x811C9DC5`; for each of the 74 info vectors in the source's
order, the vector's size and then each entry's hash go into the next word in turn as `word ^= (x ^ 0x811C9DC5) *
0x01000193`. A vector holds its table's rows ordered by ID with an empty slot for every missing ID (hashed as
`0x811C9DC5`); an entry's hash is `FStringHash(Type)` = the CRC-32 of the Type string (checked: `AUTOMATE_TRADE` gives
the source's constant `0x4bdc68d8`). Special cases: Notifications hash `NotificationType`; the turn-timer vector,
`m_pContracts` and (with `ENABLE_ACHIEVEMENTS = 0`) the achievements are empty; the action vector is built from
Commands (first 10), InterfaceModes (first 25), Builds, UnitPromotions, Specialists, Controls (first 48), Automates,
Missions, stable-sorted by `OrderPriority` descending (0 where the column is missing). Check: the player's engine
database (`db/Civ5DebugDatabase.1.db` of the run zip, `0c824877...`) gives exactly the running hash the DLL logged.
The release databases of VP 5.5 (`keep/release-5.5-db`, c5h-55-c's cache) and VP 5.5.1 (c5h-551-a's cache), CP + VP +
EUI each, all give `0x7a94aee6-0xb02f569c-0x3a3a98d4-0xc6c4409a` (the hash section 7 read from VP 5.5 saves): **VP
5.5 -> 5.5.1 changes no hashed table** `[C]` (also by a file diff of the two release trees: the data changes are
art, text, the leader-table SQL form, one promotion prerequisite and one event's `Expires`; no Type added or removed).

**Which data the save was written with** `[C]`: `tablediff.py` (the player's database against VP 5.5's) lists the mods'
effects on hashed tables: 31 JFD culture game options (one of the third-party mods'; which one not checked), no UNIT/UNITCLASS_MECH and _XCOM_SQUAD (Units - No
Futuristic Units), no RESOLUTION_BAN_LUXURY_HAPPINESS (RemoveBanLuxury), and five rows of **upstream #13736 (Better
Lakes)**: FEATURE_LAKE_SALT, RESOURCE_LAKE_FISH, IMPROVEMENT_SALTWORKS, BUILD_SALTWORKS, BUILD_FISHING_BOATS_LAKE, with
BUILD_FISHING_BOATS deleted (the PR's `BuildChanges.sql`: `DELETE FROM Builds WHERE Type = 'BUILD_FISHING_BOATS'`; the
rows match the PR's `NewBuilds.xml` field by field). `combos.py` hashes every combination of these effects undone
(rows removed, removed rows put back at their release position): exactly one gives the save's hash, **the player's
database without the Better Lakes rows and with BUILD_FISHING_BOATS back**. `dropsearch.py` (each single row removed,
each table's tail of 2-80 rows) has no hit, so no other one-row difference explains it. #13736 was merged into
upstream master on 2026-12-08 20:27 UTC (62d05b2d6), 30 minutes after the 5.5.1 release (published 19:57 UTC, tag
7b6fd9864); it is in no Vox Populi release (`NewFeatures.xml` has FEATURE_LAKE_SALT at master only, checked at Release-5.5,
Release-5.5.1 and master through the GitHub API). So the player's (1)/(2) data at the load were **newer than VP 5.5.1**
(master at or after 62d05b2d6), while the save was written on VP 5.5.0's data with the same other mods.

**Why beta 8 took it for 5.5.1** `[C]`: the installer and the helper identify Vox Populi by the SHA-256 of the 32-bit
DLL (`tools/installer/vp_releases.py`), and upstream commits that DLL only at a release: master's `(3b) 43 Civs
Community Patch/CvGameCore_Expansion2.dll` is the same blob as Release-5.5.1's (`4d8b2ed5...`, 10,270,208 B; the
player's `_x86` copy is `892d0763...` = the table's Release-5.5.1 43-civ row). How the player came to master's data (a
copy of the repository, a development build) is not known `[I]`; asked in the reply. Beta 8's x64 DLL (22a12e2bc) does
not carry #13736's DLL part (the `LakeOnly` build flag and the lake yields; held as VP 5.5.2 work), so a game on
master's data with beta 8 also plays without those rules.

**Offline reproduction** `[L offline, 2026-12-11 08:47-08:49 EST, workstation, plain GAP #40535/#40541]`:
`offline_arm.sh` runs beta 8's own m43 bin (x64 DLL `4973efca...`, `VP64Server.exe` `da4ba8db...`, the player's hashes,
copied from 5381's take) in direct mode (`run_server.py --load`, `C5_RELEASE=Release-5.5.1`) on a copy of the save:
- arm `reporter` (the player's database as is): the same two hashes, `Potential savefile format mismatch`, then
  `EXCEPTION 0xE06D7363 in load` in the server's memory stream past the body's end (`srv_save.cpp` ReadBody), 2.8 s;
- arm `nolakes` (`nolakes.py`: the player's database with the 24 rows naming the five Better Lakes types removed,
  BUILD_FISHING_BOATS put back after its release predecessor, IDs compacted as the engine's remap does; hash = the
  save's): no hash mismatch, `body 68632613 bytes ... used up exactly`, and turn 615 -> 616 played (16.9 s), exit 0.
So the save is whole and beta 8 reads it; the five Better Lakes rows alone (one more Feature, Resource and Improvement,
one more Build) put the read out of step.

**The stock game** `[I, strong]`: the hash and the read are the DLL's, and x86 and x64 saves have the same bytes, so
VP's own 32-bit 5.5.1 DLL with the same data reads the same body out of step; section 3's stock arm `[L]` showed VP's
"Game Crash" box for such a load. Not run live: the player's third-party mods come from the Steam Workshop, which agents
do not fetch.

**Plan (not built)**: (1) the reply: install Vox Populi 5.5.1 from its release installer (or keep a copy of the
development data only for games started on it); (2) the installer and the helper could recognise development data
that carries a release's DLL: compare the installed `(1)`/`(2)` `.modinfo` files' SHA-256 with the release's (they
list every data file's MD5; #13736 changed `(2) Vox Populi (v 17).modinfo`), warn at install, and name it in the
report's `[mods]` section and the save-mods popup ("Vox Populi's files are not the 5.5.1 release"). A new ticket for
the MC to number.
*Built 2026-12-11 (ticket 5493): the installer part, by the version table's new `modinfo` column and a warning
page (research/06-tooling-and-workflows/installer-notes.md 4.3 step 5, with its limit); the report and the popup are
ticket 5494.* *Built 2026-12-21 (ticket 5494): every proxy report's `[mods]` section starts with a "Vox Populi data:"
line (the release's files, development data naming the files, or not checked), and the save-mods popup adds one
sentence on development data (installer-notes.md 4.3 step 5, "At run time").*

## 10. A save that the DLL itself refuses: named before the DLL ends the process (ticket 5997, 2026-12-23)

Upstream #13690 (master, d3dd28603; in none of our pins on this date) writes a field after the version string of a save's
body: `0x4D434300 | MAX_MAJOR_CIVS`, int32 (`SAVE_MAJOR_CIVS_TAG`, `CvGameCoreUtils.h`). `CvGame::Read` compares it. Absent
(every save made before) or another count: `ReportMajorCivCountMismatch` (`CvGlobals.cpp`) writes one text with
`CUSTOMLOG`, shows a box unless `AreErrorPopupsSuppressed()` (our server: no box), then `TerminateProcess(..., 1)` `[C]`.
Without a change the player would read "server-death" for an old save.

**The sign is the DLL's own line** `[C]`: every CustomMods.log line passes `SrvLogFile::Write` -> `SrvSaveMods::OnDllLog` on the
reading thread before `CUSTOMLOG` returns (section 4; section 6 ends the server from the same place). While a load runs, a
line that holds "The game will now close" (compared without case and white space, `kRefusalText`) is a refusal; "older version"
in it means the field is absent, else another count. The server does not read the field itself, so no second copy of the
DLL's rule exists. Ticket 5996's gate fails a pin that refuses without this text.

- Route: exit 6, `server-fatal.txt` code and proxy stage `save-refused` (absent) or `save-refused-count` (other count), the
  helper's first line (`SaveRefusedHead`), the server's summary as the second, the reason under "Details". It wins over
  `save-mod-mismatch` on the same load. A read that throws before the refusal (a cut or damaged save) keeps sections 6 and 8's ends.
- The variant check of ticket 0354 stays in front (a 43-civ save on the standard build). Direct (headless) mode: one LOUD line, then the DLL ends with 1. That line needs `srvrender::LogSync`
  after it (`SrvLogFile::Write`): server.log's lines are queued for a writer thread (5054), and a process that ends itself with `TerminateProcess`
  loses the queue: in 3 of 4 refused headless loads of 2026-12-23 06:39 EST the line was missing `[L]`.
- The player's logging option plays no part: `CUSTOMLOG` has no run-time condition and the server always opens
  custommods.log. When that file could not be opened (disk, too many streams, 5126) its lines were lost for the checks of
  sections 4, 6 and 10; since 5997 they get them without the file (`SrvLogFile::Heard`).
- Not covered: #13690's refusal to join a host with another count. The DLL leaves the network game, writes the text "The host plays ..." and does not end
  the process; in our server that is silent (for 5143).
- For the next rebuild: #13690's hunk in `CvDllNetInitInfo::Read` does not apply on our line (our own read of the
  known-players table, 5836); its three lines belong after that loop.

Tests: `python -I server/tests/remote/savehead/test_savehead.py --out <dir>` (synthetic save heads, eleven planted faults, each
noticed); `test_vp64helper.py`, `test_proxy_session.py` (`death-server-fatal-refused`). Evidence: `server/evidence/5997/`.

**Proven and not** (2026-12-23): headless, with a test DLL that holds #13690, all four refusals are named in server.log and the saves with the right count load `[L]`.
In the game (09:25 EST, EXE build 4390913, c5h-551-old, same test DLL) `[L]`: a save without the field and one with 43 each end with one popup that holds
the MC's words, codes `save-refused` and `save-refused-count`; the save with 22 loads. The details name the save "(no file name)" there (since ticket 6030, 2026-12-23, the server looks for the save by its first bytes and names it: `../06-tooling-and-workflows/bug-report-bundle.md` 5.2b). On a real pin with #13690: not run, none exists.

**If upstream drops the check again** (read 2026-12-23, #13947's head 8119252e2, open, not merged) `[C, source]`: that head deletes
#13690's read of the count field from `CvGame::Read` and puts a version prompt in its place, but `CvGame::Write` still writes
the field. Merged like this: no refusal text, so no popup of this section; a 43-civ save on the standard build is read wrongly
(ticket 0354's check in front of the DLL still refuses the ones it recognises); and **every save such a DLL writes is read 4 bytes out of step
by the same DLL**, not only foreign ones `[I: from the source, not run]`. So a gate at a pin move (5996) should also FAIL when a pin that
had the count check loses it, and when only one of the two sides, write or read, holds `SAVE_MAJOR_CIVS_TAG`.
