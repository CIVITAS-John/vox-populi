# Save-load and new-game time under the patch, and fork #47's four changes (ticket 5209)

Ticket 5209, 2026-12-04, account B. Fork #47 (YANYVDU, 2026-12-04) built a 64-bit build of their own DLL
(CIV5MPDLL, branch `SP64bit`) on this patch, found entering a game slow, and offered four changes. This file holds
our own load and new-game times on large saves (where the time goes), each of the four changes read against our code,
and the fix drafts for the MC. No code landed under 5209. Their branch was read on GitHub only (never built or run).

Confidence marks as in `research/README.md`: `[C]` read in source or a dump, `[L]` measured live, `[I]` inferred.

## 1. Result

State 2026-12-05 11:10 (final; live part measured 2026-12-05 10:15-10:59 on the workstation, section 3.2):

- `[L]` A save load under the patch crosses the process boundary once per scalar DLL read (section 2): **14,237,811
  round trips** for the huge save VP55-HUGE_0350-B (36.5 MB body) and **11,512,371** for the 43-civ large save
  HI-0580-LARGE-M43-SCENE-55 (33.0 MB), the same count in every load. On the workstation they cost **11.4 s** (0.80 us
  each) of a 13.5 s DLL read, and 9.4-9.9 s (0.82-0.86 us) of 11.3-11.8 s, in a launch-to-ready time of 154-164 s and
  151-158 s. A new Huge game takes 132 s and makes no pulls. So on this machine the pulls are about 7 % of a load from
  the launch, 13 % of it from the proxy's boot.
- Of fork #47's four changes only the save-body prefetch (4) applies to us, and it is drafted in our own form as F1
  (section 5). The DLL block reads (1) are superseded by F1, and (2) and (3) do not apply to VP or our server
  (section 4).
- F1's gain is the pull time: about 11 s a huge load on the workstation; 3.0 s where a round trip spins (0.21 us);
  92 s at fork #47's 6.5 us a pull `[I]`; 188 s where a round trip falls back to the kernel event (13.2 us). The rest
  of a load (section 3.2: about 70 s from the launch to the proxy's boot, 50 s from the boot to the first read with
  the database 17-22 s of it, 20-26 s after the last read) is not touched by F1.
- Corrected 2026-12-05: the interim note of 2026-12-04 gave "about body size / 4" round trips and a "41.4 MB body" for
  an older run folder (10,357,714 pulls, 7.57 s); its byte count was the pull count x 4 (a misread column, section
  3.2), and the real average is 2.6 bytes a read.

## 2. How a save body reaches the DLL under the patch `[C]`

- The EXE hands the save body to the DLL through one engine stream that has no size: `GetSizeLeft()` 0x7FFFFFFF and
  `ReadIt` never short; it throws a C++ exception on a read past its end (`load-sequence.md` section 6,
  `proxy-design.md` 15.2 item 3, 0359). The EXE calls `Read(FDataStream&)` on the game, map, 64 teams, 64 players and
  `ReadSupportingClassData`: 131 calls on the same engine stream per load.
- Each such call is a **pull session** (`proxy/src/proxy_rt.cpp` `StreamInArg`, `kRt_StreamOpenPull`; server
  `server/src/remote/srv_rt.cpp` `PullStream`). The server's stream fetches from the proxy exactly the bytes each
  DLL read asks for (`PullStream::Ensure`, `kRtE_StreamRead`, one cross-process round trip each) and never reads
  ahead, because a read-ahead past what the DLL consumes cannot be put back into the engine stream, and one past the
  stream's end throws.
- *(2026-12-06, ticket 5269)* One `kRtE_StreamRead` asks for at most `vpw::kStreamReadPiece` = 240 KiB (`n + ahead`): a
  larger DLL read is pulled in pieces, so the proxy in the EXE never holds more than a piece (`cut-saves.md` 4, "The load
  direction"). Largest single DLL read of a load **3,072 bytes** on both measured saves `[L]` (2026-12-06, workstation,
  c5h-55-d VP 5.5 mods form, EXE 26577625, server+proxy of branch task-5269-load-read-pieces at DLL pin bc9f5dde3, read-ahead
  key 1; the server's report line "save stream reads: largest DLL read N bytes"): VP55-HUGE_0350-B (body 36,507,416 B,
  589,885 pulls) and HI-0580-LARGE-M43-SCENE-55 with 0.1b7's m43 x64 DLL (body 33,003,345 B, 645,484 pulls); no read
  was above a piece, so the pieces path never ran live. Which read is 3,072 B is `[I]`: likely the embedded save
  database in one `readSaveGameDB` chunk (`srv_remote_savevariant.cpp` notes every database examined is 3,072 B or
  more). A key-0 load on the same build pulls 14,237,811 times, as main's key-0 count (7.3): no read was split.
  Pitfall `[L]`: FireWorks' `FDataStream::SetPosition` moves through the virtual `Skip`, so a stream class that counts
  `Skip` as a read must exclude seeks (`PullStream::SetPosition`, `m_seeking`): the first counter reported 12,787,880
  bytes, the length of the load's second pull session (proxy offsets 214,250 to 13,002,130), from the server's own
  `SetPosition` at the call's end. Evidence `server/evidence/5269/live/`.
- The DLL reads the body one scalar at a time: VP's serialization (`CvSerialize.h` visitors, the
  `operator>>(FDataStream&, T(&)[N])` loop of `FirePlace/include/FireWorks/FDataStream.h`, `CvPlot::Serialize`) reads
  each element of every per-player and per-team array with its own `ReadIt` (checked at the pin d351d20b3,
  `C:/c5-64bit-work/5087/src-x64-d351d20b`). So a load makes one round trip per scalar read: 14,237,811 for the
  huge save's 36,507,416-byte body, about 2.6 bytes a read on average (many reads are 1-byte bools and chars) `[L]`
  (section 3.2). Corrected 2026-12-05 (replaced "about the body's size / 4", which counted 4 bytes a read).
- The stream code of the released 0.1b6h2 (tools commit bffaf9bd4) equals main's at 1243804ba (`git diff --stat`
  over `srv_rt.cpp`, `proxy_rt.cpp`, `srv_remote_main.cpp`, `ipc/src`: empty).

## 3. Measurements (A)

### 3.1 Method

- **Product:** the released 0.1b7 installer (`VP64-Patch-0.1b7-for-VP5.5.exe`, SHA-256 132c61b1...44cc; tools
  commit e626876d1, x64 DLL commit 35ed84e90; changed 2026-12-05 from the 0.1b6h2 installer the plan first named: the
  stream code of `srv_rt.cpp`, `proxy_rt.cpp`, `srv_remote_main.cpp` and `ipc/src` is identical in 0.1b6h2 bffaf9bd4,
  0.1b7 e626876d1 and main 9743e98d6, `git diff --stat` empty) laid on the VP 5.5 test copy c5h-55-a (F:) by
  `server/evidence/0860/drv_0860.sh install` (player DLL = VP 5.5's release DLL, so the standard variant; for the 43-civ arm VP 5.5's release 43-civ DLL
  `vp-Release-5.5/extras/43civ`, so the installer lays its m43 variant), removed after. Its load path equals main's
  (section 2).
- **Saves** (copies with their own names, in and out by SHA-256): VP55-HUGE_0350-B (87fbdfec..., Huge, turn 350,
  CP + VP, 1,977,604 B on disk, body 36,507,416 B inflated, 30 pieces); 43-civ: HI-0580-LARGE-M43-SCENE-55
  (bf7ab4bd..., Large, turn 200, CP + VP, body 33,003,345 B) or C5H-0900-M43-T20 (cbdf3283..., Huge, turn 20, CP
  only, body 27,855,747 B) (`server/tools/civ5save.py unpack`, 2026-12-04).
- **Driver:** `server/evidence/5209/drv_5209.sh` (`load TAG SAVE` / `new TAG SIZE`: quietlock check, prepare, launch,
  in game or load screen ready, times; `collect`, `metrics`). **Metrics:** `server/evidence/5209/metrics_5209.py`
  from the run folder: the server's call table (`proxy-calls.tsv`: the engine->DLL `Read` rows and `kRtE_StreamRead`,
  each with calls and seconds measured in the server around the call), the proxy's log (when the first and the last
  pull session opened, on the proxy's clock from its boot) and the driver's wall times (launch to ready).
- **Quality:** workstation indications (COMMON 23; MC #30078): one game at a time, started only when `quietlock.py
  check` listed no heavy job of the beta takes (MC-B #30086), no lock held. The pull COUNT and the body size are exact
  and machine-independent; the seconds are this machine's. MC #31194 (2026-12-05): the loads run after the rule A
  queue of that morning, never beside a rule A run. The copy's `config.ini` had six patch session keys at 1 with no
  layout (5230's verify failed); they were set to 0 after a SHA-256 backup before the first install
  (`server/evidence/5209/cfgfix-c5h-55-a.txt`). In fact they ran in a gap of that queue, granted by MC #31204 and
  #31210, with `quietlock.py check` listing 0 jobs before every arm and a watcher ready to stop the series at a rule A
  start (none came).
- **Mods:** `cp,vp,eui` for every load (frontend.py's default on this EUI instance). The 43-civ save with `cp,vp` (the
  first plan) raised the EXE's `Texture Load Error ... DC45_WorkerPlanner.dds` box at the load (the runbook trap of a
  VP 5.5 load without the EUI compat mod on an EUI instance); that load (M1) was discarded, the box pressed under MC
  #31213 and the game stopped.

### 3.2 Results `[L]`

2026-12-05 10:15-10:59 EST, workstation (i9-13900KS), test copy c5h-55-a on F: (EXE build 26577625), the released
0.1b7 installer (std variant, then m43 over VP 5.5's release 43-civ DLL), its default options, hidden game, one at a
time. Rows from `server/evidence/5209/live/metrics.tsv` (`metrics_5209.py`) and `phases.tsv` (`phases_5209.py`: the
proxy's boot taken from its run folder's name, so +/- 1 s); the call tables of L2 and M2 are beside them.

| Run | Save | Launch to ready | Launch to proxy boot | Boot to first read | Reads (first to last session) | Last read to ready | DLL Read | Pulls | Pull s | us a pull |
|---|---|---|---|---|---|---|---|---|---|---|
| L1 | huge std | 163.6 s | 73.4 | 50.5 | 13.6 | 26.1 | 13.67 s | 14,237,811 | 11.53 | 0.81 |
| L2 | huge std | 153.5 s | 67.4 | 48.8 | 13.4 | 24.0 | 13.45 s | 14,237,811 | 11.42 | 0.80 |
| L3 | huge std | 156.1 s | 70.8 | 49.4 | 13.6 | 22.3 | 13.55 s | 14,237,811 | 11.44 | 0.80 |
| N1 | new Huge game, 11 AIs | 131.8 s | 68.5 | - | - | 63.3 (boot to ready) | - | 0 | - | - |
| M2 | 43-civ large, m43 | 151.0 s | 69.9 | 50.0 | 11.3 | 19.8 | 11.30 s | 11,512,371 | 9.44 | 0.82 |
| M3 | 43-civ large, m43 | 157.6 s | 71.3 | 54.4 | 11.8 | 20.2 | 11.80 s | 11,512,371 | 9.89 | 0.86 |

- **The DLL read** (the engine's `Read` calls on the game, map, 64 teams, 64 players and the supporting classes, 131
  pull sessions in every load): the map 6.5-6.9 s (std) and 3.5-3.6 s (m43), the players 6.1-6.8 s and 7.3-7.7 s, the
  teams 0.34-0.36 s. 84-85 % of it is the pulls (11.4 of 13.5 s; 9.4-9.9 of 11.3-11.8 s).
- **The pull count is exact and repeats**: 14,237,811 in all three huge loads, 11,512,371 in both m43 loads. For the
  inflated bodies (36,507,416 B and 33,003,345 B, section 3.1) that is 2.56 and 2.87 bytes a read on average.
- **Bytes on the wire:** `proxy-calls.tsv`'s `bytes_out` of `kRtE_StreamRead` is the 8-byte request (token, want) and
  `bytes_in` the reply: a u32 length and the data rounded up to 4 bytes (`vpipc` `Writer::bytes`). So the data cannot
  be read off exactly: 57,428,808 B (huge) and 46,313,592 B (m43) are upper bounds, consistent with the bodies. The
  check the 2026-12-04 plan named (pulled bytes equal to the body) is therefore NOT verified; that the engine stream
  carries the DLL's body and nothing else stays `[C]` from the code (section 2). `metrics_5209.py` read `bytes_out`
  until 2026-12-05, which gave pulls x 4 (the "41.4 MB body" of the interim note).
- **The rest of the time** (not F1's): launch to the proxy's boot 67-73 s (the EXE's start, the front end's mod
  activation and load screen; the harness's launch command is 18-19 s of it); boot to the first read 49-54 s, of
  which the server's database work (`ICvDLLDatabaseUtility1`) is 17-22 s and the runtime rows 11-13 s; after the last
  read 20-26 s to the load screen's Continue button. A new Huge game: 68.5 s to the boot and 63.3 s to ready
  (3,136,654 Lua calls, 4.5 s; database 17.7 s).
- **Not measured here:** stock (no patch) load times on the same copy (the ticket asks for the patch's split, and a stock
  arm needs the copy's own config; left for F1's ticket); quiet-machine figures (F1's quiet oldpc pair, MC #30078).

## 4. Fork #47's four changes against our code (B)

Read on GitHub on 2026-12-04 12:20-12:50 (`gh api`, the commit diffs and the files of d6414840 that bear on loading;
nothing built or run). Their DLL is CIV5MPDLL (the "Super Power" mod DLL, a fork of Apeiria01/CIV5MPDLL), not Vox
Populi; their patch tree `sp64/` is a copy of this repository's `64bit/` export.

**Licence `[C]`.** Neither YANYVDU/CIV5MPDLL nor its parent Apeiria01/CIV5MPDLL has a licence file at its root
(GitHub reports no licence; the root listings of `SP64bit` and the parent's default branch have no LICENSE or
License.rtf). Commits 1-3 (DLL code) therefore give us no licence to copy them: any taking is our own form, written
from the described behaviour (D22). Commit 4's `sp64/` carries this repository's own GPL-3.0 text (`sp64/LICENSE`,
"VP64 ... Copyright (C) 2026 VP64 contributors") and is derived from our code; its prefetch code is GPL-3.0 and could
be taken with the author kept, but the form drafted in section 5 is our own and differs where it matters (verification).

| # | Commit | What it does (their words in short) | Our code | Verdict |
|---|---|---|---|---|
| 1 | 96d8a1ba (2026-11-28) "read the save's hot arrays in blocks (one load 85 s -> 40 s)" | `FDataStreamReadBlock`: a run of plain scalars read with ONE `ReadIt` (C arrays, `Firaxis::Array`, `FFastVector`, `FStaticVector`, `ArrayWrapper`, `std::vector` of scalars; `CvPlot::read`'s player/team arrays, `CvPlayer`'s plot values, `CvDangerPlots`). Their count: 14.7 million round trips per load before | Same cost `[C]`: VP reads every element with its own `ReadIt` (`FDataStream.h` `operator>>(T(&)[N])` loop, `CvSerialize.h` visitors, `CvPlot::Serialize`; pin d351d20b3). Their code does not apply as is (VP's serialization is the visitor form, not CIV5MPDLL's `read()` functions) | **Not taken.** A transport fix (section 5, F1) removes almost all round trips for every read, VP's and any mod DLL's, with no DLL change and no save-format risk; after it, block reads would save only in-process virtual calls (about 9 million x a few ns) |
| 2 | 2f197620 (2026-11-28) "save format, Lua instance form and out-of-bounds fixes" | (a) every count written to the save as 32-bit (x64 `size_t` writes); (b) a type table as `LuaTypes[<Type>]` and the shared metatable of its instances; (c) `m_aiSpyAssignment` indexed by a city-state's or barbarian's owner past `MAX_MAJOR_CIVS` (their `getCrimeFromSpy`, coup chance with `GetAlly` = `NO_PLAYER`, `HasCounterSpy`, `SetSpyResult`); (d) `CvGlobals::init` caches the database the host injects first | (a) done long ago in our fork's x64 branch: 32-bit and x64 saves cross-load and re-save identically (D10, `x64-dll-port.md`, `d10-save-identity-test.md`) `[C]`; (b) VP master's own instance form (upstream #13489), which our proxy already serves (issue 0314) `[C]`; (c) VP's `GetSpyAssignment`/`SetSpyAssignment` carry a `PRECONDITION(ePlayer < MAX_MAJOR_CIVS)`, `HasCounterSpy` returns false for a non-major owner first, the coup path checks `eAllyPlayer != NO_PLAYER`, and the defending-spy read at `CvEspionageClasses.cpp:1157` runs only for a major's counter-spy (pin d351d20b3) `[C]`; the crime-from-spy code does not exist in VP; (d) our server's host order works (every product load) `[L]` | **Does not apply** to VP or our server |
| 3 | 80b1fb00 (2026-11-28) "size_t for the 2D array allocation and the estimated-cities count after a load" | (a) `CvDatabaseUtility::Initialize2DArray(table names)`'s byte count from `unsigned int` to `size_t`; (b) `CvWorldInfo::readFrom` takes `EstimatedNumCities` from the database (it is not serialized; their warmonger AI read 0 after a load) | (a) the same line exists at the pin (`CvDatabaseUtility.cpp:367`), but the product `iCount1 * sizeof(int*)` is already computed in 64-bit `size_t` and only the sum is stored; it is truncated only above 4 GB (table row counts are in the hundreds), so no wrong size `[C]`; the other overload (line 395) is `size_t` already; (b) `m_iEstimatedNumCities` is not serialized in VP either, but no code of VP's DLL calls `GetEstimatedNumCities` (grep at the pin: only its definition) `[C]` | **Does not apply** (3a is type hygiene with no effect; 3b has no reader in VP). 3a could go upstream as hygiene only if the owner asks (D344) |
| 4 | d6414840 (2026-12-03) "separate the 64-bit patch sources from the VP tree" (the save-stream work itself is in their commits of 2026-11-28/30 inside it) | A save-body prefetch in the proxy (`proxy_civ5save.cpp` `Civ5FindSaveBody`, `proxy_rt.cpp` `SaveBodyAttach`/`ServeStreamRead`/`StreamInRet`): the proxy reads the stream's first 64 bytes, finds the save under `ModdedSaves`/`Saves` whose inflated body begins with them (newest first, up to 400 files: our server's `FindSaveByBody` of ticket 0681 moved into the proxy), inflates it in the EXE's process, and serves the server's pulls from that copy at the absolute position the server names, with a 256 KB read-ahead; at each session's end the engine stream is advanced by exactly what the DLL consumed (read and discarded). The wire `kRtE_StreamRead` gains `absPos` and `want`. Their measured cost before it: 3.1 million pulls, 20 s for one load (6.5 us a pull) | Same cost `[C]` (section 2): our pull session fetches exactly what each DLL read asks. Their first try, an unbounded 256 KB read-ahead from the engine stream (2026-11-28), "crossed the stream's end and lost bytes": the bound matters | **The change that applies.** Taken in our own form (section 5, F1): the same idea (the save file's body tells the length), but (a) in the 64-bit server, not the 32-bit EXE (one inflated body is 28-41 MB; the EXE's address space is the patch's scarcest resource, `proxy-design.md` 17.10, bug 0102); (b) the DLL is served the ENGINE stream's own bytes, never the file's: their discarded bytes are never compared with what was served, so a wrong file (two saves of the same game and turn share their first bytes) would load a different game silently; (c) a mismatch turns the read-ahead off, it never ends the load |

Their own numbers (from their commit messages and code comments, `[I]` for us): 85 s -> 40 s for one load with the
block reads (14.7 M round trips before), 3.1 M pulls and 20 s for one load before the prefetch.

## 5. Fix drafts for the MC (C)

The text a ticket can take is in `server/evidence/5209/fix-drafts.md`. In short:

**F1 (proxy + server, behind a D255 key; the one that applies): a read-ahead of the save stream bounded by the save
file's body length, served from the engine stream's own bytes.**

1. The server keeps, per engine stream and load, the bytes already taken from the engine stream (a carry over
   sessions; the 131 sessions of a load read one stream back to back). The proxy names the engine stream and its
   absolute start in `kRt_StreamOpenPull` (it tracks the DLL's position itself, since the EXE's stream reports
   `GetPosition()` 0; their `g_streamLogical` is the same idea). A new load begins at the server's `ICvGame1::Read`.
2. After the first exact pulls of a load have given 4096 bytes, the server finds the save by its body's first bytes
   (`SrvSaveMods`' `FindSaveByBody`, ticket 0681: newest first under `ModdedSaves` and `Saves`, read-only, at most
   400 files and 6 s) and inflates it in the 64-bit process (`srv_civ5save.cpp`, about 0.1-0.3 s for 28-41 MB `[I]`).
   Its body length L is the bound; its bytes are the check.
3. `PullStream::Ensure` then asks for `max(n, 1 MB)` bytes but never past L (`kRtE_StreamRead` gains one field, the
   number of bytes the proxy may read beyond n); the proxy answers with ONE engine `ReadIt` of that size. Every block
   is compared with the file's body at the same offset: on a difference the bound is dropped for the rest of the load
   (exact pulls, as today); the bytes already in hand are the engine's own, so the DLL never reads a byte the engine
   stream did not give. The engine stream is never read past L, so it never reaches its end before the DLL does
   when the file is the save that was opened.
4. Nothing found, a file that does not inflate, the key off: exact pulls as today. One log line per load: the file,
   L, pulls, blocks, bytes, mismatches. Residual risk: a wrong file whose body equals the real stream up to the real
   stream's end and continues past it would make a block read cross the end; the EXE's throw is caught (0359) and the
   load ends with the save-read report (5134). Two saves sharing every byte to one's end do not occur in practice `[I]`.
5. Expected gain from section 3.2's counts (`[L]` counts and workstation seconds, `[I]` for other machines): the
   round trips of a load fall from 14,237,811 (huge, 36.5 MB body) or 11,512,371 (43-civ large, 33.0 MB) to about
   body/1 MB + the prefix pulls (some 40 + about 1,000). The time saved is the load's pull time less the file search
   and inflate (well under 1 s) and the block copies (36.5 MB through the channel, tens of ms `[I]`). Per machine, at
   the per-pull cost: workstation 0.80-0.86 us (measured): **11.4 s** a huge load, 9.4-9.9 s an m43 large load; a
   spinning round trip 0.21 us (README key numbers): 3.0 s and 2.4 s; fork #47's 6.5 us: 92 s and 75 s; the
   kernel-event round trip 13.2 us: 188 s and 152 s. On the workstation that is about 7 % of the 154-164 s from the
   launch to ready.
6. Proof for its ticket: a quiet oldpc pair (key off/on, PERFORMANCE.md; MC #30078), the pull counts, and a load
   identity check (the server's state after the load identical with the key off and on: `run_d10`-style save
   re-write, or a turn played and the re-saves compared).

Not drafted: commit 1's DLL block reads (superseded by F1, section 4), commits 2 and 3 (do not apply).
Alternative noted for F1's bound, not chosen: the EXE keeps the opened file's name (the DLL's pregame
`loadFileName` is empty in remote mode, 0681 arm 2 `[L]`); reading it from the EXE's memory needs a build-table
address and is not needed while the body-prefix search finds the file.

## 6. Reply draft for fork #47 (D)

`server/evidence/5209/reply-fork47.md`.

## 7. Ticket 5252: the read-ahead as built (F1)

Ticket 5252, 2026-12-05, account B (impl-5252), branch `task-5252-save-readahead`. F1 of section 5 in code, behind the
D255 key `[Performance] SaveStreamReadAhead` (default 1: the owner's decision D385, 2026-12-06; option 58). Since ticket 5739
(2026-12-23) a change of the key in a running game acts at the next load; a load that has begun keeps its value `[C]`. Every options hunk
(the key, its row, docs and schema test) is ONE commit at the branch's tip (MC-B #31630; the options files are shared
with 5247 and 5260), so the branch without it touches no options file; it takes the next free id at the merge (58 on the
branch). Without that commit the proxy sends the flag 0 (the product reads exactly as 0.1b7); the server's TEST ONLY
`server.cfg` line `test_save_read_ahead=1` (through `vpproxy.ini`'s `server_cfg_extra`) switches the read-ahead on
whatever the flag, and the hutest scenarios use it. The idea of
using the save file's body for the save stream comes from YANYVDU's fork (fork #47, their commit d6414840); the code is
our own (section 4's licence note) and the commits credit them (D376).

**Licence update `[C]` (2026-12-05 21:5x, MC #31802 via MC-B #31810).** YANYVDU/CIV5MPDLL now has a `LICENSE` at its
root (branch `master`, last changed in commit 5cd5f315, 2026-12-06 01:54 UTC; read with `gh api`, nothing cloned or
built): part A, the 32-bit DLL tree, is under whoward69's DLL-VMC terms (credit, no financial gain: not compatible with
our GPL-3.0); part B, `sp64/` (where their save prefetch lives), is GPL-3.0 with the section 7 additional permission in
`sp64/LICENSE`, whose text equals our root `LICENSE`'s (same permission paragraphs, "Copyright (C) 2026 VP64
contributors"): compatible with ours (D22). So code from their `sp64/` may be adapted with their authorship kept. 5252
took none: its design (section 7.1) was written from section 5's description before the licence appeared and differs
where it matters (served bytes from the engine stream, the bound and check in the 64-bit server); their code was not
read for it. Their reporter says their latest version prefetches the save in their own 64-bit server too.

### 7.1 What it does `[C]`

- **Why the bound is safe.** The EXE's save-body reader (0x71BFE0, `server-host.md` 17.1) reads the body only through
  the DLL: `ICvGame1::Read`, `ICvMap1::Read`, 64 team and 64 player `Read`s, `RecalculateLandmasses` (no stream read),
  `ReadSupportingClassData`, back to back on one stream, and the body is used up exactly (`server-host.md` 3: 13,553,328
  of 13,553,328 bytes in the headless host). So reading the engine stream ahead up to the body's length L takes no byte
  the EXE would read itself, and never crosses the stream's end when L is the loaded body's.
- **Proxy** (`proxy/src/proxy_rt.cpp`): per engine stream of pull sessions the bytes the DLL consumed (`g_pullLogical`,
  advanced in `StreamInRet`; the EXE's stream reports no position, and with the read-ahead the stream itself is ahead of
  the DLL). `kRt_StreamOpenPull` sends, after the token, the stream's key (its address), the session's absolute start
  (that count) and flags (bit 0: the options key). `kRtE_StreamRead` may carry a third field `ahead`: one engine
  `ReadIt(n + ahead)`, under 0359's catch. Both fields are read only when present (an older peer works as before), and
  the server sends `ahead` only when it is > 0, so an exact pull crosses byte for byte as before.
- **Server** (`server/src/remote/srv_save_readahead.{h,cpp}`, pure, unit-tested; wiring in `srv_rt.cpp`): a `Load` is
  opened by `ServerHook_ICvGame2_Read` before the save-variant check reads (so its pieces get blocks too) on that
  session's absolute start; a later pull session joins it only when its key and start continue exactly where the load's
  sessions stopped. Each session keeps its own bytes (after each call exactly what the DLL consumed, so 5245's
  `PulledBytes` keeps its meaning); bytes a block brought past a session's end are a carry for the next one. The load
  closes after the served `ReadSupportingClassData`, at the next load or at the server's end, with one report line:
  `save stream: '<file>' L=<bytes>: <P> pulls (<B> blocks, <E> exact), <T> bytes taken, <C> consumed; search <s> s;
  read-ahead <state> (ticket 5252) (<when>)`.
- **The bound.** Once 4096 bytes are in, `SrvSaveMods::FindSaveBody` (0681's `FindSaveByBody`: newest first under
  `ModdedSaves` and `Saves`, at most 400 files and 6 s, read-only, plus a whole `Civ5Inflate`) runs on a thread of its
  own; meanwhile the pulls stay exact and their bytes are kept. When it answers, every byte taken so far is compared with
  the file's body; then each pull asks for `min(240 KiB - n, L - end)` more, and every byte the engine gives is compared
  with the body at its offset. A difference, or a byte past L, drops the bound for the rest of the load (the line names
  the byte); no file, a file that does not inflate whole, or the key at 0: exact pulls as before. The DLL always gets
  the engine stream's own bytes, never the file's.
- **Block size.** 240 KiB of `n + ahead`, inside the channel's 256 KiB data area (`vpipc` `ChannelConfig::dataBytes`):
  the proxy's answer never spills into a buffer of its own, so the EXE's address space holds only the transient read
  buffer it held before (one `std::vector` per pull). About 150 blocks for the huge save's 36.5 MB body instead of the
  draft's 1 MB blocks (about 40); the per-pull cost (about 1 us) is what the read-ahead removes, so the block count
  hardly matters.
- **Residual risk** (section 5 item 4): a file whose body equals the loaded one to the loaded one's end and goes on
  lets the last block cross the stream's end; the engine throws, and 0359's catch ends the load with the save-read
  report. Two saves that differ inside the stream are caught at the first differing byte (hutest `readahead-wrong`),
  and the load goes on exactly.

### 7.2 Tests `[L]` (offline, workstation, 2026-12-05; details `server/evidence/5252/offline-results.md`)

- **Unit** (`server/tests/readahead/run_readahead_test.py --asan`): 93/93 with clang-cl /W3 /WX and with MSVC ASan (no
  report): key off (one pull per DLL read), bound with the search inline and on its thread, a file differing at byte k
  (also before the search answered), a longer file (the engine's throw in a block), a shorter file (dropped at its
  end), no file, a reused session, a session reading back, a load under 4096 bytes; the engine stream is never read past
  L when the bound holds.
- **hutest** (`proxy/tools/hutest`, scenarios `readahead-*`: a 629,110-byte body in 8 records read 1/2/4/1/4/2/8 bytes a
  read, 275,231 DLL reads, through the sizeless fake stream; the save written into the run's own Documents): found
  1,774 pulls (3 blocks; 1,771 exact pulls before the search's 4,096 bytes), async 3,948 (search 0.35 s), wrong at
  byte 300,000 dropped there (60,183 pulls), longer = 0359's path (host exit 3), nofile and off 275,231 pulls (one per
  read); every DLL digest equal to the body; the line's pull count equal to `proxy-calls.tsv`'s. `--scenario all`
  27/27 on the build with the key.

### 7.3 Live `[L]` (workstation, c5h-55-a, 2026-12-05 22:13 - 2026-12-06 00:21; `server/evidence/5252/live/README.md`)

One load per arm of VP55-HUGE_0350-B on the 0.1b7 layout with this branch's server.exe and proxy, on a heavily loaded
machine (an indication, grade C; stopped there on the owner's word, MC #31965: no workstation games until 5229):
- key 0: 14,237,811 pulls (as 5209), **36,507,416 bytes taken = consumed = the body**: the DLL uses the body up
  exactly, so the bound L takes nothing the EXE reads itself. DLL Read 16.88 s, of it the pulls 13.76 s (0.97 us each).
- key 1: the save found by its body in 0.19 s (on its own thread; 130,546 exact pulls meanwhile), then 147 blocks:
  130,693 pulls, bound held to the end. DLL Read 0.75 s, pulls 0.22 s.
- The two re-saves after the load differ only in `CvGame::m_iTurnSlice` (body offset 83, 2 bytes: 14,568 vs 14,047),
  a counter of the game's updates after the load (the games idled different times); every other byte of the 36.5 MB
  bodies, the header and the pregame are identical. A second key-0 load (the natural spread) and the m43 save are left
  for oldpc or the laptop.
### 7.4 The grade-A series on oldpc `[L]` (2026-12-06 02:00-02:41; `server/evidence/5252/oldpc/`)

Testbed job 20261206-020008-e289 (`server/evidence/5252/load_series_5252.py`, MC-B TB_GRANT #32151): oldpc, instance
tb1-55 (VP 5.5, oldpc's own EXE 4390913), save VP55-HUGE_0350-B, the D33 product path with the branch build at
4d5abf625 (server.exe, x64 DLL release at 35ed84e90 non-PGO, proxy) and 0.1b7's composite (`f4871cd3...`), 6 rounds x 2
cold loads, arms rotated (off,on / on,off), statistics logging and AI logging as the copy has them (the same in both
arms; no turn is played). One headed quiet job, alone (runner: no other job; 1,005 samples with the logged-on session,
foreign cores mean 0.136, so not "undisturbed" by the runner's strict test: a logged-on oldpc, as PERFORMANCE.md 4
describes). Restore: prep's backup by hash, set-proxy --original, provision verify ok, the 22 autosaves untouched.

| Metric (n = 6 per arm) | key 0 mean (sd) [95 % CI] | key 1 mean (sd) [95 % CI] | on - off [95 % CI] (Welch) | detectable |
|---|---|---|---|---|
| DLL Read seconds (engine->DLL Read rows, in the server) | 8.909 (0.084) [8.821, 8.997] | 0.589 (0.062) [0.523, 0.654] | **-8.320 [-8.417, -8.224]** | 0.13 |
| kRtE_StreamRead seconds | 7.086 (0.032) | 0.247 (0.037) | -6.839 [-6.884, -6.794] | 0.06 |
| kRtE_StreamRead calls | 14,237,811 (0) | 385,102 (58,301; 146 blocks each) | -13.85 M | |
| us a pull | 0.498 (0.003) | 0.640 (0.014) | +0.14 | |
| launch to load screen ready | 169.7 s (9.9) [159.3, 180.1] | 154.7 s (10.4) [143.8, 165.6] | -15.0 s [-28.3, -1.7] | 18.2 |

- **Why it moved.** With the key off every DLL read is a round trip: 14,237,811 of them at 0.50 us = 7.09 s, plus the
  server's own work per pull (re-pointing the session's memory stream after each append, about 1.5 s more: 8.91 s DLL
  Read in all). With the key on the save file is found in 0.27 s (oldpc's saves folders; on its own thread), the pulls
  made meanwhile stay exact (about 385,000, all before the bound arrives), then 146 blocks of up to 240 KiB carry the
  rest of the 36.5 MB body: 0.25 s of pulls, 0.59 s of DLL Read. A block pull costs more than an exact one (0.64 us a
  pull on average, the block copies included), but there are 37 times fewer. The saving is the DLL Read's: **8.3 s per
  huge load on oldpc** (CI [8.22, 8.42]). The launch-to-ready times move by -15.0 s, but their CI is wide (the
  harness's ready poll answers only every 10-12 s while the load runs, and the front end's own times vary): the DLL
  Read difference is the measurement, the launch time only agrees with it.
- **Identity** (`oldpc-identity.txt`, `resave_cmp_5252.py`): the 12 re-saves made by `UI.SaveGame` right after each
  load screen was ready are byte-identical, key 0 and key 1 alike (header, pregame and the 36,507,457-byte body; 0
  differing runs). The workstation pair's 2 bytes (7.3) were `m_iTurnSlice` from the different idle times before its
  re-saves.
- What is left out: the m43 large save (11.5 M pulls; the same code path, `[I]` a similar saving) and a stock-EXE
  comparison; the workstation is closed for games (MC #31965).
