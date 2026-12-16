# Multiplayer oracles: telling that two machines diverged (epic 5393)

The multiplayer epic's four oracles, cheapest first, are listed in the Architect's note
(`research/07-architecture-decisions/architect-2026-12-08-multiplayer-supported-epic.md` 5.4): the game's own signs,
`statscmp.py` over both stats.db, the turn digest in the server, and `savecmp.py` over both saves. This file covers the
oracles as they are built. Section 1 is oracle 3, the turn digest (ticket 5431, T4a). Section 2 is the digest comparer
`tools/mp/digestcmp.py` and the oracle files for oracles 3 and 4 (ticket 5432, T4b, offline part); the two-machine
check and the forced divergence (5432's live part) are open (2.7).

Marks: `[C]` read in source or code; `[L]` seen live; `[I]` inferred. Source reads are of the DLL fork at the lock
623567bc1 (`deps/dll.lock`, describe Release-5.5-143-g623567bc16, a source copy whose fingerprint matches the lock), on
2026-12-10, by impl-5431. A number taken from another file names that file.

## 1. Oracle 3: the turn digest (ticket 5431, 2026-12-10, impl-5431, account B)

### 1.1 What it is

At every turn change the server writes, per kind (players, cities, units, plots, the random seed), one line: the turn,
the kind, the object count and a 64-bit hash over every object's full sync-archive values, in a fixed object order. Two
machines in step write equal lines. The first line that differs names the turn and the kind; the per-object dump names
the object and the variable. It needs no EXE change and no R1 (D228, D83). The DLL's own list of what must be equal is
used as it stands.

Code: `server/src/srv_mp_digest.{h,cpp}` (the format is in the header). Hook lines: `server/src/remote/srv_rt.cpp`
`SrvRt::LeaveUpdate` (remote mode, the product) and `server/src/srv_main.cpp`'s turn loop (direct mode). Host test:
`server/tests/mp/`.

### 1.2 The key: server.cfg `mp_turn_digest` (off by default)

| Value | What happens |
|---|---|
| `0` (default; also any value other than 1 and 2) | Nothing is read from the game, nothing is written, nothing is logged. The hook costs one test of a cached value after the first call, when the key is read. |
| `1` | At each turn change: 5 lines in `mp-digest.tsv` and one row of time and size in `mp-digest-cost.tsv` (run folder), plus one `mp-digest: on ...` line in server.log at the first block. |
| `2` | As 1, plus every object's variables in `mp-digest-dump.tsv` (the second pass of digestcmp). |

It is a tester's key, not a player option. VP64Options.ini keys live in `options/include/vp64_options.h` and
`options/src/vp64_options.cpp`, a table shared with the proxy, which writes every key into each player's file.
`srv_options.cpp` only reads that table. So the key is a server.cfg key and changes neither of those files (lead-5393
#39078, 2026-12-10). How to set it:
- product game on a test instance: a file with the line `mp_turn_digest=1` (or `2`), named by vpproxy.ini
  `server_cfg_extra=` (TEST ONLY, issue 0307; `proxy/tools/live/set_ini.py`, or `server/evidence/0600/lay.py cfgextra`,
  runbook 3.3). The proxy appends the line to the server.cfg it writes and logs it LOUD.
- direct mode (`server/run_server.py`): the run folder's server.cfg. `run_server.py` has no option for an arbitrary
  server.cfg line today [C, its argument list], so a direct run needs that option first (named for T4b).
A player key ([Logs] or [Extras]) would come only if the MC ships the digest on in network games, once its cost is
known (ticket 5431 premises; D255 installer key then).

### 1.3 What is hashed [C, srv_mp_digest.cpp]

- **Objects.** Players: every slot 0..MAX_PLAYERS-1 with `IsEverAlive()`. Cities and units: those of the same players,
  through `FirstCity/NextCity` and `FirstUnit/NextUnit`. Plots: indexes 0..`NumPlots()`-1. Random: one object, the
  game generator's seed (`ICvGame1::GetRandomNumberGenerator()->GetSeed()`, the 8 bytes little-endian).
- **Per object:** the key (owner, id; owner -1 for players, plots and the seed), the number of variables, and per variable
  in the archive's list order its length and bytes. The bytes are what the variable's own `save()` writes:
  `CvSyncVarBase<T>::save` is `saveTo << m_value` (`CvSerialize.h`), the full current value, never the delta.
  No address enters the hash. The list is read from `FAutoArchive::m_contents` (protected; read through a member
  pointer taken in a derived struct, with no copy and no call into the archive).
- **Order:** the objects of a kind are sorted by (owner, id), and equal keys by their own hash, before the kind is
  hashed. So the order in which the DLL's containers hand them out does not count (host test: every permutation gives
  one hash).
- **Hash:** FNV-1a 64. Object hash = FNV over (owner i32, id i32, n u32, per variable len u32 and bytes). Kind hash =
  FNV over (kind i32, count u64, per object in order key u64 and object hash u64).
- **Formats** (header comment of `srv_mp_digest.h`): `mp-digest.tsv` has a `#` comment, then `turn kind count hash`,
  then `<turn>\t<kind>\t<count>\t<16 hex>`. A kind that could not be read gives `<turn>\t<kind>\t-1\tfailed`.
  `mp-digest-dump.tsv` has `turn kind object var value`; per object first a row `n` with its number of variables, then
  one row per variable with the value bytes in hex. The object is `<id>`, or `<owner>.<id>` for cities and units.
  `mp-digest-cost.tsv` has `turn ms objects vars bytes`. Files are opened `wb` (LF only) with `_SH_DENYWR` and flushed
  after each block.
- **Turn:** `<turn>` is the game turn read after the Update in which it changed. In remote mode the first block also
  comes after the first Update of a load. One block per turn: a second call for the turn last written does nothing.

### 1.4 The hook site and how it was chosen [C]

`SrvRt::LeaveUpdate` is already the server's turn boundary in remote mode: it reads `GetGameTurn()` after every
`ICvGame1::Update`, with the game-core lock held by its `ICvGame1` wrapper, and feeds turn-times.tsv (`SrvBudget::AtTurn`)
and the renderer's feed. The digest's line sits after the feed's, before the wrapper's `Destroy`. Direct mode: the turn
loop's `t != iTurn` branch, beside `SrvRenderEvents::TurnDone`.

Why not the EXE's own sync calls:
- `ICvNetworkSyncronization1::Clear*Deltas` are not called once per turn in single player. The headless engine
  contract counts 3 calls of `ClearPlayerDeltas` per run ("newgame,turnloop",
  `research/sources/civ5-headless/engine-contract.md` 917).
- `Sync{Players,Cities,Units}` run only in network games (`tools/ifcat/evidence/5303/seen.tsv`: only runs s8h and s8j).

What the state is at that point: `CvGame::update` (CvGame.cpp 1641) runs `doTurn()` (1707-1708, under
`gDLL->CanAdvanceTurn()`) and then `updateMoves()` (1717) in the same Update. So the digest is the state after the
turn's end and the first automatic moves of the new turn. [I] that this point is equal on two machines of one game:
T4b shows it over a clean two-machine game before the digest is trusted (risk 6 of the Architect's note).

### 1.5 DLL calls made, and why they change no game state [C, at 623567bc1]

All are made only with the key on. On the D30 purity list (`proxy/model/pure-methods.tsv`): `ICvGame1::GetPlayer`,
`ICvGameContext1::GetMap`, `ICvPlayer1::IsEverAlive`, `ICvCity1::GetID`, `ICvUnit1::GetID`, `ICvUnknown::Destroy`.
Audited for this ticket (server-only; the proxy's list is not changed):

| Call | DLL code | Effect |
|---|---|---|
| `ICvPlayer1::FirstCity` / `NextCity`, `FirstUnit` / `NextUnit` | CvDllPlayer.cpp 264-275 (and the unit pair); `CvPlayer::firstCity` etc. CvPlayer.cpp 42120-42157, 42479-42504 | set the caller's index, `m_cities` / `m_units` `.GetAt(i)`; a `CvDllCity` / `CvDllUnit` wrapper (freed by `Destroy`) |
| `GetSyncArchive` (player, city, unit, plot) | CvDllPlayer.cpp 359-362, CvDllCity.cpp 204, CvDllUnit.cpp 336, CvDllPlot.cpp 382 | a reference to the object's `m_syncArchive` |
| `FAutoVariableBase::save` (virtual, const) | `CvSyncVarBase<T>::save`, CvSerialize.h | `saveTo << m_value` into the server's own `FMemoryStream`; the previous value and the archive's delta set are not touched |
| `ICvMap1::NumPlots`, `GetPlotByIndex` | CvDllMap.cpp 133-136, 163-170; CvMap.h 248, 312-315 | `numPlots()`, bounds-checked `&m_pMapPlots[i]`; a `CvDllPlot` wrapper |
| `ICvGame1::GetRandomNumberGenerator`, `ICvRandom1::GetSeed` | CvDllGame.cpp 210-213; CvDllRandom.cpp 110-113; CvRandom.cpp 169-172 | a `CvDllRandom` wrapper over `getJonRand()`; `return m_ullRandomSeed`; nothing is drawn |

The server's `FMemoryStream` is the closed-library replacement the server already links
(`tools/x64-dll/closedlib-stubs/FireWorks/fw_datastream.cpp`: `Truncate` empties, `GetEOF` is the size, `CopyToMem`
copies from the position). The vtable of `FAutoVariableBase` has no conditional entries
(`FirePlace/include/FireWorks/FAutoVariableBase.h`). Its `FINAL_RELEASE` members change only the data layout, which the
digest does not read.

### 1.6 Finding: outside a network game the archives are empty [C]

The sync variables are created only under `isNetworkMultiPlayer()`: in the constructors `CvCity::CvCity` (CvCity.cpp
546), `CvUnit::CvUnit` (CvUnit.cpp 524) and `CvPlot::CvPlot` (CvPlot.cpp 124), and in `CvPlayer::gameStartInit`
(CvPlayer.cpp 2319, after `destroySyncVars()` at 2307). In single player every object therefore has 0 variables, and
the digest compares the object counts, the ids and the seed only.
- The single-player [L] check of the ticket (one save, 10 turns, twice, equal logs) proves the plumbing, the counts, the
  ids and the seed, not the variables (lead-5393 #39078).
- The contents check and the cost measurement belong to a network game, the 2-instance game of T4b (5432). A
  single-player late-game cost would be near zero and not representative.

Sizes at this lock [C, `SYNC_ARCHIVE_VAR` lines between `SYNC_ARCHIVE_BEGIN` and `_END`]: player 580, city 345,
unit 360, plot 1. These are the numbers of the R1 design note 2.2 (pin b2690b0e1), unchanged.
`SYNC_ARCHIVE_VAR_COMPARE_ONLY`: 7 in CvPlayer.h and 10 in CvCity.h (17, as the design note says).

### 1.7 Things that may differ legitimately (for T4b, risk 6) [I unless marked]

- `CvCity::m_miInstantYieldsTotal` is a `std::tr1::unordered_map<YieldTypes,int>` (CvCity.h 2511 [C]). Its saved bytes
  follow the map's iteration order. That order is equal for one binary and one insertion history, and it may differ
  for equal contents built in another order. If T4b sees a city differ only there, the dump shows it.
- A variable that holds a machine-local value (interface state of the active player): found by T4b over a clean
  two-machine game and masked by name, never by guess (ticket 5431 premises).
- The 17 compare-only variables are not written by a received sync check. In an all-VP64 game no sync check is
  sent, so they cannot drift from it (`sync-archives-multiplayer.md` 2).

### 1.8 Host test [L, 2026-12-10]

```
python -I perf/quietlock/quietlock.py run --who <t> --what "5431 digest test" -- python -I -X utf8 server/tests/mp/run_mp_digest_test.py --asan --out C:/c5-64bit-work/<t>/t
```
It compiles `test_mp_digest.cpp` with `srv_mp_digest.cpp` under `/DSRV_MP_DIGEST_NO_DLL`, so the core and the gate run
against a fake game, with `SrvCfgInt` and `SrvLog` as stubs. Checks: FNV-1a reference values; order independence (all
6 permutations); sensitivity to a value byte, a value length, the id, the owner, the kind, one object or one variable
more or less; no address in the hash; the line and dump formats; key 0 and an unknown value (7): no call into the
game, no file, no log line, the fake game unchanged, the key read once; key 1: 5 lines per turn, one block for a
repeated turn, the cost file, no dump; key 2: the dump in (owner, id) order; two runs over the same game collected in
opposite orders give byte-equal files; a kind that cannot be read is written as `failed`. Result 2026-12-10 15:5x EST
(impl-5431, branch task-5431-mp-turn-digest @0bd174784): clang-cl x64 121 passed, 0 failed; MSVC ASan x64 (canary
caught) 121 passed, 0 failed; about 1 min with ASan.

### 1.9 Server build [C]

Compile check (not the build of record; lead-5393 #39115): `server/build_server.py --config release --src <git archive
of the fork at 623567bc1, fingerprint = the lock> --deps <copy of keep/pins-5.5-8459e414d/deps-x64-release>
--no-proxy`. It compiles and links server.exe against the pin's headers with the hook lines in. Its `bin/` carries
8459e414d's DLL, so it is no build of record. Result (OK, 113 s): section 1.11.
The build of record (runbook 1.2 without `--deps` = build_all with the DLL's LTO link) waits for an LTO slot and
MC-B's yes.

### 1.10 Not yet run: the live parts (HOLD #39025: no game of any kind for this ticket)

Written before the run; what is expected is `[I]`.

1. **Single player, 10 turns, twice from one save, equal logs (ticket acceptance [L]).** Instance: a VP 5.5.1 modpack
   test copy (pool, runbook 3.1), a mid-game single-player save copy. Steps per run: lay the build of record (runbook
   3.3 `lay.py prep` and `helper on`); write `C:/c5-64bit-work/5431/extra.cfg` with `mp_turn_digest=2`; `lay.py cfgextra
   <inst> --work <W> --file C:/c5-64bit-work/5431/extra.cfg`; launch and load the save (runbook 3.5); play 10 turns
   with `turns.py` (account B may, D177); exit; `lay.py collect`; `lay.py restore` (unset the extra first). Compare:
   `mp-digest.tsv` and `mp-digest-dump.tsv` of the two runs byte for byte (`cmp`); `mp-digest-cost.tsv` is not
   compared. Expected: equal files, every object with `n 0` in the dump, 11 blocks (the load's first Update and 10
   turn changes), the `random` line changing each turn. Any difference is itself a finding (a single-player game run
   twice from one save is identical on statscmp, `save-determinism.md`).
2. **Cost per turn end.** The ticket asks for the median and p95 over the turns, key on against off, on a late-game
   save. Per 1.6, this is measured in the 2-instance network game of T4b. Arms: key 0 and key 1 (and 2 for the dump's
   own cost), each over the same turns. Read: `mp-digest-cost.tsv` (the digest's own time per turn) and turn-times.tsv
   with `VP64_TURN_BUDGET=1` (the turn's wall time, on against off). Expected order [I]: a late Huge game with about
   60 players, 500 cities, 3,000 units and 10,000 plots (the object counts of `design-2026-12-08-mp-real-sync-checks.md`
   5) has 60 x 580 + 500 x 345 + 3,000 x 360 + 10,000 x 1 = about 1.3 M variables per turn (the counts of 1.6), several MB
   of values. Each variable's `save` is a virtual call into the DLL plus a stream write, and FNV-1a takes about 1 ns
   per byte, so the expected total is some tens to about 100 ms per turn end. On top come one wrapper allocation per
   city, unit and plot, a few ms in all. Key 2 adds the hex dump: about 3 bytes of text per value byte, written once
   per turn.
3. **The product path.** The hook lines on the product path get one short live run (a few turns, key 1) before the
   digest is relied on in T4b (EFFECTIVENESS rule 14). It waits for the hold too.

### 1.11 Results log

- 2026-12-10, impl-5431: host test 121/121 under both builds (1.8).
- 2026-12-10 15:59-16:02 EST, impl-5431, compile check (1.9) as one plain GAP (0136 #39134 / #39137) through
  `quietlock.py run`: `python -I -X utf8 server/build_server.py --src C:/c5-64bit-work/5431/src --deps
  C:/c5-64bit-work/5431/deps-8459e414d --config release --no-proxy --offline --out C:/c5-64bit-work/5431/srv-check`.
  Result: `build_server: OK in 113 s`, build id repo_commit 42da2b251, repo_dirty 0, dll_pin 623567bc1, src copy;
  `srv_main.cpp`, `srv_mp_digest.cpp` and `srv_rt.cpp` compiled with `/W3 /WX`; `VP64Server.exe` sha256
  a16673b0...ba7c09. This is not a build of record: its `bin/` DLL is 8459e414d's.
- Still open (2026-12-10 16:15 EST, lead-5393 #39176):
  - the build of record: MC-B said yes (#39139), but the LTO slot was blocked by another job. It is done together
    with the live part after HOLD #39025, on the pins of that day;
  - the live parts of 1.10;
  - `server/run_server.py` has no option for an arbitrary server.cfg line, so the direct-mode hook cannot be switched
    on from it yet. A `--cfg KEY=VALUE` (or a `mp_turn_digest` option) is a follow-up for T4b (5432) or its own ticket.
- 2026-12-11 02:1x-10:3x EST, impl-5431 (account A): the plan, driver and code-read cost of 1.12 committed; the three
  desk steps (LTO, GAP, SLOT; DESK REQUEST #40095) did not get a turn while the desk was booked for hotfix 0.1b8h1 and
  RULE A runs; handed back on the MC's word (#40627) with the driver ready. Nothing ran live; the build of record does
  not exist yet. The source copy `C:/c5-64bit-work/5431/src` (lock 623567bc1, fingerprint checked 2026-12-11) is kept
  for the next worker.

### 1.12 The build of record and the single-player live check (2026-12-11, impl-5431, account A)

Written before the run (what is expected is `[I]`); results go into 1.11. Single player only: no pair game (HOLD
#39025). Driver: `server/evidence/5431/live_5431.sh` (modes in its header; after
`server/evidence/0454/4938/smoke_4938.sh`), helper `server/evidence/5431/digest_5431.py` (collect, compare, selftest).

**Build of record (COMMON 18).** The lock is x64 623567bc1 (`deps/dll.lock`, branch x64-0.1b9-pins, release config
`release-pgo`, profile `vp64-623567bc1.profdata` sha256 71f784ac..., in `C:/c5-64bit-work/keep/pgo`). No keep folder
holds a build_all at that commit (searched 2026-12-11 02:0x: `C:` and `F:/c5-64bit-work/*` to depth 5, and `keep/`), so:
1. `live_5431.sh deps` (an LTO turn on desk 0136): `C5_RELEASE=Release-5.5 python -I -X utf8 tools/x64-dll/build_all.py
   --src C:/c5-64bit-work/5431/src --out C:/c5-64bit-work/5431/deps-623567bc1 --config release-pgo --offline` through
   `quietlock.py run`. The source copy is 1.9's (`src_fingerprint.py`: v1 10fadc66... 507 files, matches the lock,
   2026-12-11 02:0x).
2. `live_5431.sh build` (a plain GAP): `server/build_server.py --src <that copy> --deps <that folder> --config release
   --offline --out C:/c5-64bit-work/5431/bor/srv` (server and proxy; `bin/build.json` must say `deps_config:
   release-pgo`), then the composite of the same checkout (`shell\build.cmd`, `C5_SHELL_BUILD`), `SHA256.txt`, `HEAD.txt`.

**Live check.** Instance c5h-551-a (C:, VP 5.5.1 mods form, EXE 26577625), the build laid by `lay.py prep` with the
composite and `helper on`, CP's `SQLITE_LOGGING` 1 (stats.db per arm, XML backed up by SHA-256). Save: a copy
`C5431-HUGE_0350` of `F:/c5-64bit-work/keep/b-cleanup-2026-12-08/VP55-HUGE_0350-B.Civ5Save` (sha256 87fbdfec..., Huge
128 x 80, turn 350; a VP 5.5 save, which 5.5.1 loads, runbook 1.15 note of 5384). Four arms, each
`perf/profilekit/acceptance.py run --turns 10 --no-ledger` (autoplay 350 -> 360) with `VP64_TURN_BUDGET=1` in the
game's environment (server turn-times.tsv), in the order d2a, off, d1, d2b:

| Arm | server.cfg via vpproxy.ini `server_cfg_extra` | Read |
|---|---|---|
| d2a, d2b | `mp_turn_digest=2` | mp-digest.tsv and mp-digest-dump.tsv byte for byte (the acceptance [L]); cost.tsv |
| d1 | `mp_turn_digest=1` | mp-digest.tsv equal to d2a's (the line file does not depend on the mode); cost.tsv without the dump |
| off | none (unset) | no digest file, no `mp-digest` line; the turn's wall time |

`live_5431.sh compare`: the digest checks, cost per turn end (median, p95, max over the 11 blocks and over the 10
after the first, which opens the files right after the load), the turn's wall time per arm (server turn-times.tsv;
acceptance's per-turn.csv polls every 5 s and is coarse), and `statscmp.py` of d2a against each other arm (the key
changes no game state).

Expected `[I]`: 11 blocks per arm with the key on; every object `n 0` in the dump (1.6: no sync variables outside a
network game); the random line differing between turns; d2a = d2b = d1 on mp-digest.tsv; statscmp IDENTICAL for all
arms. This is NOT the network-game cost (1.10 item 2: about 1.3 M variables per late Huge turn), which stays with T4b
(5432).

Cost read from the code before the run (`srv_mp_digest.cpp` `TurnWith`, `DllSource`, `AppendDump`; MC #40098 asked for
it while the desk is held) `[C]` for the steps, `[I]` for the times:
- The timer (`QueryPerformanceCounter` t0 .. t1) covers the collection of the five kinds, the sort and hash per kind,
  the line text, the dump text (key 2) and both `fwrite` + `fflush`; not the cost row itself, and not the first call's
  key read. The first block also opens the files.
- Per object in single player: one interface wrapper made by the DLL and freed by `Destroy` (plots by
  `ICvMap1::GetPlotByIndex`; cities and units by `FirstCity/NextCity`, `FirstUnit/NextUnit`; players by `GetPlayer`,
  which is also called once more per kind for cities and units), `GetSyncArchive`, a read of an empty `m_contents`
  (no `save` call: 0 variables, 1.6), one `Object` moved into a vector. Then a sort by (owner, id) and FNV over 20
  bytes per object. Huge is 128 x 80 = 10,240 plots, so plots dominate; with some hundreds of cities and a few thousand
  units, about 12,000-15,000 objects per turn end.
- Key 2 adds per object one dump row `<turn>\t<kind>\t<id>\tn\t0\n` (about 20 bytes for a plot), so about 0.25-0.3 MB
  per block and about 3 MB for 11 blocks, written with the block.
- Expected `[I]`: some hundred ns per object (two small heap operations in the DLL's wrapper plus the server's vector
  work), so about 1-5 ms per turn end with key 1 and a few ms more with key 2; against a late Huge turn of tens of
  seconds this is below the turn time's own spread, so the on/off difference in the turn's wall time is expected to be
  unmeasurable on the workstation, and the cost file is the number that counts.

## 2. digestcmp and the oracle files for oracles 3 and 4 (ticket 5432, offline part, 2026-12-10, impl-5432, account B)

Written under HOLD #39025 (no game on the workstation): tools and unit tests only. Everything in this section is `[C]`
(code and tests) unless marked; nothing of it has met a live network game yet (2.7).

### 2.1 `tools/mp/digestcmp.py`

```
python -I tools/mp/digestcmp.py <host mp-digest.tsv> <joiner mp-digest.tsv>
    [--dump-a <host mp-digest-dump.tsv> --dump-b <joiner mp-digest-dump.tsv>] [--sync-src <DLL source of the pin>]
    [--ignore KIND,...] [--max 20] [--json OUT]
```

- **Lines the logs up by turn and kind** (the formats of 1.3). Each log is checked whole first: the column line, four
  fields per line, the five kinds of a block in the writer's order (players, cities, units, plots, random), turns
  increasing, the last line ending in a newline and the last block complete. Then the turns both logs cover are compared
  in order; turns only one log has before or after that span are named in a note and not compared.
- **First difference:** the first turn whose count or hash differs for some kind; every differing kind of that turn is
  listed, the first in kind order is "the" kind.
- **Dump pass** (both dumps given, key 2): the rows of that turn and kind are read (streamed; a dump holds every turn)
  and compared object by object: objects only on one side, then per object the differing variables, with both values
  in hex and read as a little-endian integer when 1, 2, 4 or 8 bytes long.
- **Each dump is checked against its own digest line**: `rehash` recomputes the kind's count and hash from the dump rows
  exactly as `srv_mp_digest.cpp` `HashObject` and `DigestKind` do (owner -1 for players, plots and the seed). A dump
  that does not reproduce its line is named in a note (it is not the state that was hashed). On the 5431 host test's own
  output (its fake game, turns 30-32, written by the real writer) all 15 kind lines reproduce; the test file carries
  those files verbatim with their SHA-256.
- **Variable names (`--sync-src`):** the sync list is the `SYNC_ARCHIVE_VAR`, `_COMPARE_ONLY` and `_NAMED` lines
  between `SYNC_ARCHIVE_BEGIN` and `SYNC_ARCHIVE_END()` of `CvPlayer.h`, `CvCity.h`, `CvUnit.h` and `CvPlot.h`, in
  declaration order. That order is the archive's: each `CvSyncVar` member is constructed in declaration order, and
  `FAutoVariableBase`'s constructor calls `owner.add(*this)`, a `push_back` into `m_contents`
  (`tools/x64-dll/closedlib-stubs/FireWorks/fw_autoarchive.cpp` 33-36, 90-98; `CvSerialize.h` macros at 623567bc1).
  The member name is used (`m_iX`, not the `_NAMED` text). The random kind's one variable is `seed`. On the source copy
  of 623567bc1 the parser reads 580 / 345 / 360 / 1, the counts of 1.6. A list whose length is not the dump's
  variable count is not used (a note says so: another pin). A preprocessor line inside a list is refused (the order
  could not be read).
- **`--ignore`** leaves whole kinds out (a masked kind, 2.3); the logs are still checked whole.

Exit codes: **0** equal over N turns; **2** usage or a file that cannot be read; **3** a difference (turn and kind, and
with the dumps the object and the variable); **4** a log malformed or truncated (mismatched kinds included: a kind out
of order, missing, repeated or unknown); **5** the logs do not line up (a turn missing on one side inside the common
span, no turn in common, a kind the server wrote as `failed` before any difference). The first event in turn order
wins: a difference at turn 5 is exit 3 even when turn 9 is missing.

### 2.2 The plug-in point: `DEFAULT` (tools/mp/oracles/__init__.py)

An oracle module may set `DEFAULT = False`: it is then not in the default set (`--oracles all`, or no `--oracles`) and
runs only when named. `all` may be combined with names: `--oracles all,savediff`. Lead-5393's route B (#39258);
run_pair.py itself does not change. Exit codes now: 14 gamesigns, 16 statsdb, 18 digest, 19 savediff (17 is
run_pair's "not a clean end", so it was skipped).

### 2.3 Oracle 3: `tools/mp/oracles/digest.py` (NAME digest, ORDER 30, EXIT 18, in the default set)

- Per machine it reads the collected server run folders (`<out>/inst-<name>/logs/VP64-run/<run>/`): the key is on when
  `mp-digest.tsv` is there or server.log has the `mp-digest: on` line.
- **Key off on every machine:** ok, with `details.skipped = "key off"` (a setting of the run, not missing evidence).
- **Fails (cannot compare):** the key on for some machines and off for others; server.log says on but no file was
  collected; an `mp-digest: LOUD` line (a file could not be opened); two run folders with a digest on one machine.
- Otherwise digestcmp compares the host with each joiner (with the dumps when both machines wrote one) and writes
  `digestcmp-<host>-<joiner>.txt` into the run folder; any exit but 0 fails the oracle with digestcmp's verdict, the
  first object and variable index (sign `digest_differs` for exit 3, `digest_unreadable` otherwise). The verdict
  carries the digestcmp command to re-run with `--sync-src`: a run folder does not hold the pin's source, so the oracle
  names variables by index only.
- `MASKED` (kind -> reason), empty: a kind is added only with the lead's approval and the research line naming why it
  differs by design. A single variable that differs legitimately is found with the dump and fixed or masked in the
  server's digest, not here.
- Setting the key on test instances: 1.2 (vpproxy.ini `server_cfg_extra`). run_pair has no option for it today; the
  live part sets it per instance before the run.

### 2.4 Oracle 4: `tools/mp/oracles/savediff.py` (NAME savediff, ORDER 40, EXIT 19, DEFAULT False)

- **Which saves:** each machine's turn-start multiplayer autosaves `AutoSave_*` that the run's folder snapshot moved to
  `<out>/moved/<name>/Saves_multi/` or `ModdedSaves_multi/`, paired by the header's turn (names may differ between
  machines). `AutoSave_Post_*` is left out: it is written when the local human ends the turn, while the others may still
  move, so two machines' Post saves need not hold one state [I]. `AutoSave_Resync*` is oracle 1's. The latest turn every
  machine holds with exactly one autosave is compared; a later turn with two on a machine is passed over and named. No
  autosave on a machine, no common turn or an unreadable header fails.
- **Comparison:** `tools/d10/savecmp.py compare` (unchanged), then the masks below; `savediff-<host>-<joiner>.txt` holds
  savecmp's text and the mask lines. Every body run is judged (`savecmp.all_runs`, not savecmp's first 200). A run is
  masked only when it lies wholly inside a range its locator found at the same offset in both bodies.
- **Masks** (save-determinism.md section 2's writers; locators read in the DLL source at 623567bc1):

| Mask | Writer | Locator | Mark |
|---|---|---|---|
| G1 game-id | `CvGame::m_strGameId` (CvGame.cpp 213: `CoCreateGuid` formatted `%08lX-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X`; saved CvGame.cpp 11108) | a u32 36 followed by 8-4-4-4-12 upper-case hex | [C] |
| G2 map-guid | `CvMap::m_guid` (CvMap.cpp 1272; saved 2208) | the embedded save database (u32 size, then `SQLite format 3\0`, `CvGame::writeSaveGameDB`, the last thing `CvGame::Write` writes) ends where `CvMap::Write` starts (it is `Serialize` alone, 2272-2276); `m_guid` follows 7 ints and 2 bools: 30 bytes | [C]; the 1308 save map measured postDB 30 on 5.4.8 [L] |
| header-local | the header's `civilization`, `leaderName`, `civName`, `playerColor` | savecmp's header fields by name | [I] that each machine writes its own player there; the live part confirms or removes it |

- **Not masked:** U1/U2 (unused notification slots: `Notification::Clear()` still leaves `m_ePlayerID` and
  `m_iExtraGameData` at 623567bc1, CvNotifications.cpp 64-77; no locator without a save map; a game loaded from one save
  carries the same bytes on every machine, a game started in each process does not [I]); U3/U4 (fixed at the pin: the
  holy-city constructor sets -1, `upstream-dll-takes.md`); U5 (fixed, save-determinism.md 2a); N1-N5 (great-person
  names: game content, a real divergence between machines); the pregame (it may hold machine-local slot data [I]); the
  embedded database's content. Anything found legitimately different in the live part is masked by name with the
  lead's approval.

### 2.5 Tests

`PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -m pytest tools/mp/tests -q`: `test_digestcmp.py` 61 tests (recorded logs
from the 5431 host test with their SHA-256; crafted logs re-hashed from changed dumps; the negatives for a missing
turn, a truncated log and mismatched kinds each check the output and the exit code, through `main` and through a
subprocess; savediff on saves built in code in savecmp's container format), plus `test_run_pair.py` 88 with its
oracle-set lines updated for digest and the `DEFAULT` set. Result: section 2.8.

### 2.6 What the numbers here rest on

- The counts 580 / 345 / 360 / 1: parsed by `sync_names` from the source copy `C:/c5-64bit-work/5431/src` (623567bc1,
  2026-12-10), equal to 1.6. [C]
- The 15 recorded kind lines reproduced by `rehash`: the 5431 host test's case folders of 2026-12-10 13:52 EST
  (digest SHA-256 72a92cf6..., dump 68569822..., failed-kind digest 5891fcc5...). [C]
- MAP_GUID_AT = 30: CvMap::Serialize at 623567bc1 [C] and save-determinism.md run 11 (postDB 30, 16/16) [L, 5.4.8].
  Not checked against a VP 5.5.1 save (none was opened, D83 and the hold); the live part checks it: a G2 mask that does
  not appear while the map guid differs shows as a body run 16 bytes long right after the database.

### 2.7 Open: the live part (waits for HOLD #39025 and its own START-REQUEST)

1. A clean 2-instance network game of 10 turns with `mp_turn_digest=2` on both (vpproxy.ini `server_cfg_extra`, 1.2) and
   `--oracles all,savediff`: equal on all four oracles (risk 6), or the legitimately differing variables named from the
   dump and masked by name. This is also 1.6's contents check over the 1,286 variables.
2. A forced divergence: a Lua change on one machine only (gold to one player on one side), named by digestcmp at the
   right turn, kind, object and variable (`--sync-src` the pin's source).
3. The digest's cost per turn end, key on against off (1.10 item 2), in that network game.
4. Whether the header-local mask and MAP_GUID_AT hold on VP 5.5.1 saves (2.4, 2.6).
5. `server/run_server.py` still has no option for an arbitrary server.cfg line (1.11).

### 2.8 Results log

- 2026-12-10 17:09 EST, impl-5432, branch task-5432-digestcmp @122d63b02: `PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I
  -m pytest tools/mp/tests -q -rs`: 149 passed (61 + 88), 0 skipped, exit 0, 28 s.
