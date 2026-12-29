# Multiplayer oracles: telling that two machines diverged (epic 5393)

The multiplayer epic's four oracles, cheapest first, are listed in the Architect's note
(`research/07-architecture-decisions/architect-2026-12-08-multiplayer-supported-epic.md` 5.4): the game's own signs,
`statscmp.py` over both stats.db, the turn digest in the server, and `savecmp.py` over both saves. This file covers the
oracles as they are built. Section 1 is oracle 3, the turn digest (ticket 5431, T4a). Section 2 is the digest comparer
`tools/mp/digestcmp.py` and the oracle files for oracles 3 and 4 (ticket 5432, T4b, offline part); the two-machine
check and the forced divergence (5432's live part) are open (2.7). Section 3 is the two-machine verdict (ticket 5621): the oracles over the
fetched jobs of a host and a joiner on two test machines (D419), and what each side's `run_pair.py --role` run prepares
for it.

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
  Corrected 2026-12-15 (ticket 5621): on a split role (`--role host|join`) run_pair now sets it itself, step
  `digestkey` (section 3.3); a one-machine run (`--role both`) still does not.

### 2.4 Oracle 4: `tools/mp/oracles/savediff.py` (NAME savediff, ORDER 40, EXIT 19, DEFAULT False)

- **Which saves:** each machine's turn-start multiplayer autosaves `AutoSave_*` that the run's folder snapshot moved to
  `<out>/moved/<name>/Saves_multi/` or `ModdedSaves_multi/`, paired by the header's turn (names may differ between
  machines). `AutoSave_Post_*` is left out: it is written when the local human ends the turn, while the others may still
  move, so two machines' Post saves need not hold one state [I]. `AutoSave_Resync*` is oracle 1's. The latest turn every
  machine holds with exactly one autosave is compared; a later turn with two on a machine is passed over and named. No
  autosave on a machine, no common turn or an unreadable header fails.
- **Comparison (since 2026-12-18, ticket 5750):** `tools/d10/savecmp.py compare` (unchanged), then each side's own masks: the masked
  fields are located in each body alone, replaced there by a fixed text, and the two results compared, so a field that is longer on one
  machine shifts nothing. The pregame is judged field by field. `savediff-<host>-<joiner>.txt` holds savecmp's text and the mask lines with
  their bytes; pair.json's pair has `masked`, `residue` and the first differing runs at their own offsets in both files. A
  masked field that cannot be located in one of the saves raises `Unlocated`: exit 19 in a one-machine run, "unreadable" (exit 42) in the
  two-machine verdict, never a pass. Before: ranges that had to stand at one offset in both files, which named a shift of 12 bytes as 5,057
  differences (2.9).
- **Masks:** the ones below, and M1 to M5 and P1 to P3 of 2.9's table, with the locators named at its end (save-determinism.md section 2's writers; source at
  623567bc1 for these two):

| Mask | Writer | Locator | Mark |
|---|---|---|---|
| G1 game-id | `CvGame::m_strGameId` (CvGame.cpp 213: `CoCreateGuid` formatted `%08lX-%04X-%04X-%02X%02X-%02X%02X%02X%02X%02X%02X`; saved CvGame.cpp 11108) | a u32 36 followed by 8-4-4-4-12 upper-case hex | [C] |
| G2 map-guid | `CvMap::m_guid` (CvMap.cpp 1272; saved 2208) | the embedded save database (u32 size, then `SQLite format 3\0`, `CvGame::writeSaveGameDB`, the last thing `CvGame::Write` writes) ends where `CvMap::Write` starts (it is `Serialize` alone, 2272-2276); `m_guid` follows 7 ints and 2 bools: 30 bytes | [C]; the 1308 save map measured postDB 30 on 5.4.8 [L] |
| N1 own-notices (ticket 5764) | a notice made for the machine's own (active) player only; the kinds and their writers are in the table below | the player's whole list is judged and then replaced, see below | [C, L] |
| S1 supply-stamp (ticket 5894) | the low 9 bits of `CvPlayer::GetUnitSupplyForSave` (5867; CvPlayer.cpp 45902-45909 at 90095357a, saved in place of m_iUnitGrowthMaintenanceMod, 46173): `((supply + 1) << 20) \| ((supply with war weariness + 1) << 9) \| (getTurnSlice() & 511)`, so M1's counter & 511 of the machine that saved. `RestoreUnitSupply` takes the cache only if the bits equal the loading game's own slice: a stamp, not game state | a differing run inside the low 2 bytes of an int whose two values hold the same supply parts (bits 9 to 30, each part 1 to 2047, bit 31 clear) and each side's own counter & 511 below them; a run reaching past bit 15, another supply part or a stamp that is not that side's own counter stays a difference | [C, L] |
| U1 path-slice (ticket 5764) | `CvUnit::m_uiLastPathTurnSlice` = `CvGame::getTurnSlice()` at the unit's last path search (CvUnit.cpp 30615, saved 29391): a copy of M1's counter. Its one reader, `HaveCachedPathTo` (31860), takes the cached path only within the same time slice, so a loaded or older value only means a new search | a differing run of at most 4 bytes that lies in the int behind the same path record on both sides, byte for byte (count, nodes, origin, destination, flags; 5641's locator), 1 to that side's own counter | [C, L] |
| (header-local, removed 2026-12-18) | the header's `civilization`, `leaderName`, `civName`, `playerColor` | - | refuted (2.9): both machines write player 0's; the header is compared whole |

- **Notices that only one machine has (N1, ticket 5764, 2026-12-18)** `[C, sources at cd49e5a2; L, 5750-P1's eleven pairs]`. One may stand on one side only if the list is that
  machine's own player's (each side's own player is its pregame's s_activePlayer; without it `Unlocated`), the kind has a writer in `WRITERS`, and the notice
  has that writer's form. The rest of the two lists must then be equal notice by notice and in order, m_iLookupIndex after the shift by the allowed ones in
  front, the current index too. When the own machine's list is full (149 of 150 slots), as many oldest notices may be missing there as allowed ones stand in it.
  The result names every allowed notice with side, player, turn and kind, also when the saves are equal.

| Kind | Writer, for the active player only | Form | Seen in a pair |
|---|---|---|---|
| NOTIFICATION_TECH | `CvPlayer::foundCity` (CvPlayer.cpp 14350), `doResearch` (44479): `chooseTech()` | no plot, data 0, extra -1 (after a discovery the extra is the technology, and every machine has it) | yes, 5750-P1 |
| NOTIFICATION_CITY_TILE | `NotificationPanel.lua` 780 (EUI), `GameEvents.CityBoughtPlot` | data = the plot's index of x, y (the DLL's own has the city's id) | yes, 5750-P1 |
| NOTIFICATION_CITY_GROWTH | `NotificationPanel.lua` 760 (EUI), `GameEvents.SetPopulation` above 5 | data = the plot's index (the DLL's own has the city's id) | not yet |
| NOTIFICATION_GOODY (-597231081, 5894) | `CvPlot::setRevealed` (CvPlot.cpp 12513 `eTeam == eActiveTeam`, Add at 12556): ruins seen for the first time | a plot on the map, data -1, extra -1 (the observer's own, CvPlayer.cpp 13603, has no plot and is not allowed) | yes, 5876 games 1 and 2 |
| NOTIFICATION_DISCOVERED_STRATEGIC_RESOURCE (2094204588, 5894) | a resource on a plot whose owner is the active player: `CvTeam` tech reveal (CvTeam.cpp 6574, Add 6603), `CvPlot` improvement (8846), `CvCity` gift (14071); artifacts CvTeam.cpp 6901 | a plot on the map, data = the resource (0 or more), extra -1 | yes, 5876 game 2 |
| NOTIFICATION_DISCOVERED_BONUS_RESOURCE (2117152609, 5894) | the same writers | the same form | yes, 5876 games 1 and 2 |
| NOTIFICATION_INSTANT_YIELD (1336378135, 5894) | `CvPlayer::doInstantYield`: the texts are built only under `GetID() == getActivePlayer()` (CvPlayer.cpp 27873), the Add at 27979ff; its per-turn summary from those texts (10609, 10621); great person progress (29173) | extra -1 and either a city's plot with data = the city's id (0 or more), or no plot with data -1 (no city) or data = the list's own player (the summary) | yes, 5876 game 2 |

  Left out: NOTIFICATION_PRODUCTION. `CityView.lua` 1316 (EUI) makes one for the active player when the last item of a queue is taken out, but `CvCity::chooseProduction` (CvCity.cpp
  7837) makes the same form on every machine, so a missing shared one could not be told from it: it stays a difference. **Limits, each a FAIL, not a pass:** an own
  notice that has already fallen out of a full list (its kind cannot be read any more, the index shift remains), and a path record that one machine alone renewed.

  **Known gap of the two DISCOVERED kinds (5894, 2026-12-20) [C, 90095357a]:** unlike NOTIFICATION_PRODUCTION they are taken in on the ticket's order, although three writers made on
  every machine have the same form: `CvPlayer::processPolicies` (CvPlayer.cpp 45564, a policy reveals a resource on the player's own plots), `CvCity` excess consumption
  (CvCity.cpp 2565, STRATEGIC, the city's plot) and the wonder bonus (CvCity.cpp 9746, 9759, BONUS, the city's plot). A shared notice of these that one machine lacked would be
  allowed on the own player's side, never on the other's. The digest (oracle 3) still sees every synchronised value, so a game difference behind it would not pass the pair.
  The other DISCOVERED writers (CvPlayer.cpp 39818-39888, 40182: no plot) and the INSTANT_YIELD ones are not in an allowed form or are made only for the active player.
  INSTANT_YIELD's type is `FStringHash("NOTIFICATION_INSTANT_YIELD")` = 1336378135 in the save; CvNotifications.h 21 defines another value (0x69B207DE) that no Add uses.
  In a team game GOODY and the tech reveal go to every player of the active team: a teammate's list is not the own player's, so such a notice stays a difference.
- **Seen in a 30-turn pair (ticket 5876, 2026-12-20, impl-5876b; batch 6's DLL 0AED11EA over 0.1b9h2) [C, L]; in WRITERS and masked since ticket 5894 (2026-12-20, impl-5894).** Before 5894 each item made savediff exit 19 although the game was the same on both machines.
  Digest, statsdb and gamesigns were equal over 31 turns. `server/evidence/5876/results.md` has both games.
  - Own-player notices in four more kinds (FStringHash = ~crc32 of the type name), now rows of the N1 table above:
    - NOTIFICATION_GOODY (-597231081). Corrected by 5894: the own player's comes from the DLL's `CvPlot::setRevealed` (CvPlot.cpp 12513, 12556) [C], not from the interface (5876 wrote [I]: "the DLL's is for an observer only").
    - NOTIFICATION_DISCOVERED_STRATEGIC_RESOURCE (2094204588) and NOTIFICATION_DISCOVERED_BONUS_RESOURCE (2117152609): only for a plot of the active player (CvTeam.cpp 6574, CvPlot.cpp 8846, CvCity.cpp 14071).
    - NOTIFICATION_INSTANT_YIELD (1336378135): `GetID() == getActivePlayer()` (CvPlayer.cpp 27873).
  - Batch 6's (5867) per-player save field `CvPlayer::GetUnitSupplyForSave` (CvPlayer.cpp 45902) packs `getTurnSlice() & 511` into its low 9 bits.
    - The supply values above those bits are equal on both machines, but the bits are each machine's own M1. This gives one run of 1 to 2 bytes per player record: 11 runs at turn 25, 12 at turn 30.
    - Every network save of a DLL with 5867 differs there: mask S1 above. The int stands about 245 fields into `CvPlayer::Serialize`, among zero ints, so the mask is found from the run and both values, as U1 is, not by walking the record.
  - **Result with 5894 [L, offline on the kept autosaves, 2026-12-20]:** `twomachine.py --oracles savediff` on Game-aa8f2b: exit 0 PASS, turn 30, S1 24 bytes (12 fields), 15 notices allowed (9 on A, 6 on B; GOODY, STRATEGIC, 3 x INSTANT_YIELD, BONUS among them).
    Game-1a84f5: savediff ok at turn 25, S1 11 bytes (11 fields), 13 notices allowed; the verdict stays 41 only because both sides' runs ended with exit 11 (the sanity.lua fault above).
    Forced in a copy of the joiner's turn-30 save (`C:/c5-64bit-work/5894/force.py`): supply + 1, war-weariness supply + 1, stamp + 1, the field 0: each judged different, the field named as a run left outside the masks.
    Tests: `tools/mp/tests/test_savediff_5894.py`, 26 cases, 16 of them fail on the savediff before 5894.
    Every common turn (`server/evidence/5764/p1pairs_5764.py`, GAP #53869, 21:54 to 22:04 EST): Game-aa8f2b 31 of 31 turns equal, Game-1a84f5 26 of 26; S1 masks 11 to 12 fields a turn where the
    stamps differ; the damage check (m_iOwnedPlots, a shared notice's turn) is judged different in both. The whole `tools/mp/tests` suite: 364 passed (122 s).
  - Script fault met in the same pair: `tools/mp/pair/sanity.lua` reopened an open branch at the second policy, so the turn stalled with exit 11. `CanUnlockPolicyBranch` does not test `IsPolicyBranchUnlocked`. Mended in 9cca30970.
- **Not masked:** U1/U2 (save-determinism.md's names, not U1 above) of a used notification slot (of a free one they are M3, masked since 2026-12-18); U3/U4 (fixed at the pin: the
  holy-city constructor sets -1, `upstream-dll-takes.md`); U5 (fixed, save-determinism.md 2a); N1-N5 (great-person
  names: game content, a real divergence between machines); every pregame field but P1 to P3; the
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
  not appear while the map guid differs shows as a body run 16 bytes long right after the database. Checked 2026-12-18: 30 holds [L, 2.9].

### 2.7 Open: the live part (waits for HOLD #39025 and its own START-REQUEST)

1. A clean 2-instance network game of 10 turns with `mp_turn_digest=2` on both (vpproxy.ini `server_cfg_extra`, 1.2) and
   `--oracles all,savediff`: equal on all four oracles (risk 6), or the legitimately differing variables named from the
   dump and masked by name. This is also 1.6's contents check over the 1,286 variables.
   Done on two machines 2026-12-18 (3.9): gamesigns, statsdb and digest equal, no variable differs; savediff exit 19, all of it named, no mask yet.
2. A forced divergence: a Lua change on one machine only (gold to one player on one side), named by digestcmp at the
   right turn, kind, object and variable (`--sync-src` the pin's source).
3. The digest's cost per turn end, key on against off (1.10 item 2), in that network game.
4. Whether the header-local mask and MAP_GUID_AT hold on VP 5.5.1 saves (2.4, 2.6). Answered 2026-12-18 (2.9): the mask no, the offset yes.
5. `server/run_server.py` still has no option for an arbitrary server.cfg line (1.11).

### 2.8 Results log

- 2026-12-10 17:09 EST, impl-5432, branch task-5432-digestcmp @122d63b02: `PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I
  -m pytest tools/mp/tests -q -rs`: 149 passed (61 + 88), 0 skipped, exit 0, 28 s.

### 2.9 The first real pair, field by field (ticket 5749, 2026-12-18, impl-5749, account B, offline)

**Result: no sign of a desync at turn 0 or turn 1.** Every differing byte of the two machines' turn-start autosaves lies in a field that
is local by design or that the DLL never sets. With those fields taken out on each side, the bodies are equal byte for byte.
That covers the map, teams, players, units, cities, technologies, gold, the save database and all player state after the first
end of turn. The game's own "no out-of-sync" agrees. One pair, one turn, Tiny map, 4 majors, no city founded yet: it says
nothing about later turns.

Inputs: the pair of [mp-transport.md](mp-transport.md) 6.3 (host oldpc = player 0, joiner laptop = player 1; product 0.1b8h2, VP 5.5.1; the body
names its DLL `Release-5.5-144-gb13925c16`). Source read: a copy of exactly that commit, fingerprint v1 75b788fc..., 507 files, as in 0.1b8h2's lock. Field names and write order
`[C, that source]`; values, counts and places `[L, the four files]`. Tool: `server/evidence/5749/pairmask_5749.py A B` (exit 0 equal after the
masks, 1 different, 2 not locatable), 6 s a pair.

| Where | Field | Turn 0 | Turn 1 | Why it differs | Kind |
|---|---|---|---|---|---|
| body, `CvGame` | G1 `m_strGameId` | 29 bytes | 29 | a GUID made in each process | local |
| body, `CvMap` | G2 `m_guid` | 16 | 16 | the same | local |
| body, `CvGame` | M1 `m_iTurnSlice`, version string's end + 28 | equal (0) | 1 byte (533 / 586) | the update counter runs with real time (`render-events.md`) | local |
| body, `CvGameTrade` | M2 `m_aaiTechDifference`, `m_aaiPolicyDifference` (2 x 22 x 22 ints) | 1,603 | equal | never initialised: neither the constructor nor `Reset` sets them; `DoTurn` does at the first end of turn | not set |
| body, 22 majors | M3 `m_iExtraGameData` and `m_ePlayerID` of free notification slots | 5,419 | 5,419 | `Notification::Clear` leaves both (U1/U2 of save-determinism.md); all 3,300 slots were free | not set |
| body, players 0 and 1 | M4 `m_kUnitCycle`, the "next unit" order of the interface | 3 ids / none, none / 3 ids | the same | `CvUnitCycler` is filled only for the machine's own player (`getActivePlayer()`) | local |
| body, players 0 and 1 | M5 `m_eEndTurnBlockingType`, `m_iEndTurnBlockingNotificationIndex` | 16 | equal (-1, -1) | what the end-turn button asks for; set by `CvGame::updateTestEndTurn` for the own player, cleared at its turn's end | local |
| pregame | P1 `s_activePlayer` | 0 / 1 | 0 / 1 | the machine's own player | local |
| pregame | P2 `s_playableCivs`, players 22 to 62 | 41 flags 1 / 0 | the same | set only through the EXE (`setPlayable`; the host's lobby filled all slots `[I]`); the DLL reads it only for a world-builder map (`isPlayable`) | local |
| pregame | P3 `s_GameOptions`: 48 / 39 entries in another order | the length, 283 bytes | the same | see below | local |
| header | - | equal | equal | - | - |

- **The 5,057 runs were mostly a shift, not differences.** The host's list of 3 unit ids (M4, 12 bytes) stands in player 0, the joiner's in player
  1. So everything between the two lists (148 KB: the rest of player 0 and all of player 1 up to its list) lies 12 bytes apart
  and looks different at equal offsets: 2,804 of the 5,061 runs at turn 1 (8,112 of 13,395 bytes). The total length is equal only
  because both players had 3 units. With another number of units the bodies differ in length and savediff compares nothing.
- **Random-number state: equal** `[L]`. `m_mapRand` (body 5,477) and `m_jonRand` (5,493): seed, call count and reset count are the same on both machines at
  both turns; the map generator had 296,181 calls at turn 0 and 296,244 at turn 1, the other none.
- **Game options (P3).** All 39 options of the joiner hold the host's values. The 9 that only the host lists hold 0, and the VP 5.5.1
  database's default for each is 0 `[L, the database of two VP 5.5 test builds, not of these two machines]`. A missing option is read as that default (`GetGameOption`, CvPreGame.cpp
  920-953, which also appends it to the list), so both machines play by the same options. A one-sided option with another
  value than its default would be a real desync cause; the tool reports it.
- **M2 is harmless here but not clean.** The values are read for a trade connection (CvTradeClasses.cpp 2816, 2875, 2910, 2933 and the scores at 6863-7001) and
  by two Lua calls of the interface. A trade route weighed before the first end of turn would be weighed with a different garbage value on
  each machine `[I]`; no such unit exists at the start of a normal game. Setting both arrays in `CvGameTrade::Reset`, and the two notification fields in
  `Notification::Clear`, removes M2 and M3 at the source. Both gaps are still in the pin 5e3ed4743 `[C]`.
- **Corrections to 2.4 and 2.6.** (a) `MAP_GUID_AT` = 30 holds on VP 5.5.1 `[L]`. (b) The header-local mask is not needed: both headers name player 0's civilization,
  leader and colour, on the joiner too `[L]`. Its premise "each machine writes its own player" is wrong for this
  pair, and the mask could hide a real difference: remove it.
- **Expected later, not seen yet:** `CvUnit::m_uiLastPathTurnSlice` (a copy of M1 in each unit with a stored path; `server/evidence/5641/slice_5641.py`
  on task-5641 locates it) `[C]`; `m_bDismissed` of used notification slots, when a player clicks one away on their own machine `[I]`. Neither is masked:
  the tool reports them, and they are named then. Since 2026-12-18 `server/evidence/5750/pairsaves_5750.py` names both, at the place, over every
  common turn of a pair, and does not hide them (3.9).

**Why savediff could not simply take these as ranges, and the change it needed** (done 2026-12-18 by ticket 5750 in `tools/mp/oracles/savediff.py`,
tests in `test_digestcmp.py`; on this pair savediff now says equal at turn 0 and turn 1, residue empty):
1. `noise()` returns ranges that must lie at one offset in both files, so M4 is out of its reach. Replace it by one locator a side
   (`body_masks(body)`), replace each range by a fixed text (`normalise`), then compare the two results for equality. `compare()` judges `all_runs` of the
   normalised bodies, also when the raw lengths differ, and reports offsets through `original()`.
2. Judge the pregame with `compare_pregame` instead of "pregame differs".
3. Empty `MASKED_HEADER`.
4. A field that cannot be located, or a mask that only one side has, is a failure (exit 19), never a pass.

All four exist as functions in `pairmask_5749.py` and can be moved as they are. The locators use structure only, no fixed offsets except
those counted from the version string: the notification blocks of players 0 to 21 (150 slots each that parse), the treasury and the research queue
for M5, and for M4 the request list and the five yield arrays whose shape (17 yields; 4, 48, 25, 57, 9 rows at this pin) must be found exactly
once for each of the 22 players. M2 is masked only while `m_iElapsedGameTurns` is 0, M3 only in a slot of type -1.

Evidence `server/evidence/5749/`: the tool, `test_pairmask_5749.py` (made-up saves; a changed byte on either side of every mask is caught), `beside_5749.py` (the same on the
real pair), `results.txt`. No save and no game-derived table is in the repository.

Results log, 2026-12-18 (`results.txt`): both pairs "equal after the masks"; `test_pairmask_5749.py` 10 passed (GAP 5749, #47554 to #47558); `beside_5749.py`, the
first mask of each kind on the real pair: 7 masks at turn 0 and 6 at turn 1, 0 changed bytes missed. Some of these are caught as a refusal
(exit 2: the structure beside the mask no longer parses), not as a named difference. The first run of the tests had 8 failures from a
mistake in the made-up data (one unit id twice in a list, which the locator refuses); the tool was not changed for it.

**M2 and M3 fixed in the DLL source, 2026-12-18 (ticket 5754, impl-5754); in the pins x64 f3ecf56a4 and i0 3892d6efc since the same day (ticket 5757).** `CvGameTrade::Reset` calls `ResetTechDifference` and
`ResetPolicyDifference` (-1, the class's own "undefined", which `DoTurn` also writes first), `Notification::Clear` sets `m_ePlayerID` = `NO_PLAYER`
and `m_iExtraGameData` = -1 `[C]`. x64 e0dc5eefd with its `#line` commit 6c1b7f88c on 5e3ed4743, i0 c416c58f0 on ef8e8971d. **For
a pair whose game was started on these pins or later, the masks M2 and M3 of `tools/mp/oracles/savediff.py` can go** (named here, not done: the tool
still has them, 5757); they stay for saves started on an older DLL (a load keeps what the file holds).
`server/evidence/5754/fields_5754.py set SAVE` says whether a save holds set values: in this pair's turn-0 saves all 968 table ints and all 6,600 slot
ints were not -1 `[L]`. Runs with the fix, 2026-12-18 `[L]`: two new games
of one spec are equal in both fields before turn 0 and later (the old DLL: 1,728 table and 104 slot bytes differ on Tiny), play is identical to the
pin's, D24 tiny + standard passes: the results log of [save-determinism.md](save-determinism.md) 2b. The real pair has not been run with the fix.

## 3. The two-machine verdict (ticket 5621, offline, 2026-12-15, impl-5621, account B)

With D419 the two players of a network game run on two test machines: the laptop hosts copy `tb1-551mpk`, oldpc joins
copy `tb2-551mpk`, each as its own testbed job (`server/evidence/5545/submit5545.sh mp-host|mp-join`, `job5545.py --phase
mp`, which runs `tools/mp/run_pair.py --role host|join`). A side's run can check only its own logs; the oracles that
compare the two machines' files run afterwards over the two fetched job folders. Everything here is `[C]` (code and unit
tests, branch `task-5621-two-machine-verdict`); nothing of it has met a live two-machine game yet (3.6).

### 3.1 What each side's job leaves, and where `[C, flow.py and job5545.py read 2026-12-15]`

`job5545.py --phase mp` gives run_pair `--out %TESTBED_OUT%/pair` and writes `%TESTBED_OUT%/job5545.json` (its args,
`exit`, `run_pair_rc`, `refused`); `tb.py fetch JOB --out <dir>` brings `out/` back as `<dir>/out/...` (out files up to
5 MB each by default; larger ones are only listed on the console as "left on the host", not in a file, and come with
`--include GLOB`). Under `out/pair/`:

| File | Written by | Oracle |
|---|---|---|
| `pair.json` | run_pair: `role`, `game_name`, `to_turn`, `exit`, `instances.<name>.turn`, `steps`, `verdict`, `oracles_prepared` (3.3) | the side's own result |
| `inst-<name>/logs/net_message_debug.log` (+ Lua.log, net_connection/transport logs) | `collect`, from the user `Logs/` | gamesigns |
| `inst-<name>/logs/VP64-run/<run>/` | `collect`: the newest server run folder (server.log, cache/stats.db, mp-digest.tsv, mp-digest-dump.tsv) | statsdb, digest |
| `inst-<name>/logs/stats.db` | `collect`: the user cache's, only when written in the run | statsdb |
| `moved/<name>/Saves_multi/auto/AutoSave_*.Civ5Save` (or `ModdedSaves_multi`) | the teardown's folder snapshot moves each new multiplayer autosave out | savediff |
| `moved/<name>/save/` | `host_save` (`--script sanity`, the host only, when the save lies outside the snapshot folders) | none |

Before step 2 (3.3), a `--role` run collected the folders above but **wrote neither stats.db nor the digest**: run_pair
set SQLITE_LOGGING only when it ran statsdb itself, which a split role refused, and nothing set `mp_turn_digest`
(`[C]`; the end-to-end test `test_role_runs_without_preparation_read_as_missing` reproduces that state with
`--oracles gamesigns`: statsdb missing on both sides, digest skipped).

### 3.2 `tools/mp/pair/twomachine.py`

```
python -I tools/mp/pair/twomachine.py --host-job <fetched host job> --join-job <fetched join job> --out <new dir>
    [--oracles all|none|NAME,...]
```

- Each job folder may be the fetch folder, its `out/` or the run_pair folder itself (the first holding `pair.json`, else
  one holding an `inst-*` folder: a run cut before its report). The copy's name comes from pair.json (`host`, `joiners`),
  else job5545.json `args.names`, else the single `inst-*` folder.
- It builds one `oracles.RunView` of two instances from the two folders (`logs`, `moved`, `turns` from each pair.json;
  `install` empty: the copies are on the other machines, so gamesigns names a chat line generically) and runs
  `oracles.run_all` unchanged. `--oracles` has run_pair's one-machine meaning (`all`: gamesigns, statsdb and digest;
  savediff only when named); without `--oracles` it runs `all` plus every oracle either side's pair.json lists in
  `oracles_prepared` (so savediff runs when the sides prepared it). Gamesigns over both sides adds what neither side alone can see: the random-number seeds
  each machine received, compared across the machines (`rng_signs`). Equal copy names on both machines become
  `<name>-host` and `<name>-join`.
- `pair.json` in `--out`: `sides` (per side the folder, copy, run_role, game_name, job and run_pair exit, verdict, turn
  reached, `passed` and why not, its own oracles, the files found, `missing`, `notes`), `oracles` (each verdict as the
  oracle gives it plus `status`: equal, skipped, differ, missing, unreadable), `missing` (each absent file with the side,
  copy, oracle and cause), `first_divergence` and `verdict` (`result` PASS exactly when the exit is 0, `conditions`,
  `reasons`). The oracles' own reports (`statscmp-`, `digestcmp-`, `savediff-<host>-<join>.txt`) go beside it.
- `status`: a verdict that starts "cannot compare" / "cannot look" is `missing` when the inventory found a file of that
  oracle absent on a side, else `unreadable`; digest pairs with digestcmp exit 3 are `differ`, exits 4 (truncated or
  malformed) and 5 (not lined up) `unreadable`; statsdb is `differ` only with differing tables (an implausible database
  is `unreadable`); savediff is `unreadable` when savecmp could not read a save.
- `first_divergence`: per differing oracle its start (digest: turn, kind, object and variable index from the dump when
  both sides wrote one; statsdb: the first differing table's first differing turn; savediff: the compared autosave's
  turn; gamesigns: the first sign, no turn), and of those the earliest turn (the digest first on a tie).
- Missing-file causes named: no stats.db and no `statslog` step in that side's pair.json (its `--oracles` did not name
  statsdb); a file written but not fetched (the 5 MB rule: fetch again with `--include`); server.log saying the digest
  is on without the file; no autosave; no network log; no pair.json (a truncated run).
- **A digest key the server did not obey is missing, not skipped** (lead-5393's review, 2026-12-15): when a side's
  pair.json lists digest in `oracles_prepared` (or its copy has `digest_key`) and no collected server.log says
  `mp-digest: on`, the side gets a `missing` entry for digest ("the digest key was set, but the server did not turn the
  digest on: a build without the turn digest (5431, e.g. 0.1b8h2), or server_cfg_extra not honoured"), the digest's
  status is `missing` even where the oracle itself says skipped, and the exit is 42. Why: the 0.1b8h2 product was cut
  from 5f60e939a, which does not hold 5431's turn digest (e97d06e44); the beta 9 cut 2f40f079f does `[I, lead-5393's
  reading of the cuts]`. Without this, two sides on 0.1b8h2 would PASS with the digest silently not compared. Only
  when no side set the key is the digest `skipped`.
- Exit codes, first match wins: **2** usage or refused (a folder missing, both the same, `--out` holding a pair.json, an
  unknown oracle); **43** not one game (a side's pair.json or job role is not its folder's, or the game names differ);
  **14 / 16 / 18 / 19** the first oracle in ORDER whose status is `differ` (run_pair's own codes); **41** a side's own run
  did not pass (run_pair exit or job exit not 0, its verdict not PASS, its turn short of `to_turn`, or no pair.json);
  **42** an oracle could not compare (missing or unreadable); **0** PASS; **1** an unexpected error. A divergence ranks
  above a failed side because a desync can be what made the side fail.
- Python 3.8 syntax (oldpc's runner), standard library; it imports only `tools/mp/oracles/` (and through it statscmp,
  digestcmp, savecmp).

### 3.3 Step 2: what a split role prepares (`tools/mp/pair/flow.py`, lead-5393's request on thread 5621)

- `--oracles` on `--role host|join` is no longer refused for statsdb, digest or savediff (before: exit 2, "compare the
  machines' files"). The side runs only gamesigns (`pair.json` `oracles`), and the others are listed in
  `oracles_prepared` with "prepared, checked by the two-machine verdict (tools/mp/pair/twomachine.py)"; `oracles_plan`
  gives every asked oracle with "checked here" or that text. On a split role, no `--oracles` and `all` mean every
  oracle: gamesigns checked, statsdb, digest and savediff prepared (lead-5393 #44451, 2026-12-15). An oracle a split
  role can neither check nor prepare (a later oracle file with no preparation in `PREPARABLE`) is refused with exit 2
  before any change, never dropped. A one-machine run (`--role both`) is unchanged. Corrects impl-5545's finding of
  2026-12-15 (thread 5545 #44451): main's run_pair turned `all` on a split role silently into gamesigns alone, and
  refused a named cross-machine oracle.
- statsdb: the existing `statslog` step (SQLITE_LOGGING = 1 by hash, in the installed Community Patch's options AND, since
  2026-12-18, in the modpack's database dump `Assets/DLC/VP_MODPACK/Override/CIV5Units.xml`, 3.9; an
  older user-cache stats.db set aside by hash), and `collect` as before.
- digest: new step `digestkey` after the install and before the launch: the file `<out>/digest/server_cfg_extra-<name>.cfg`
  holds `mp_turn_digest=1`, and the installed `vpproxy.ini` (`Assets/DLC/VP_MODPACK/Mods/(1) Community Patch/`) gets one
  line `server_cfg_extra=<that file>` appended in the ini's own line ending, every other byte kept. The ini is backed up
  by SHA-256 first (backup kind `cfg`) and put back by hash in the teardown before the installer's remove; pair.json
  `instances.<name>.digest_key` records the key, the file and the ini's hash before and after. An ini that already names
  `server_cfg_extra` is not changed (exit 4: those lines would be lost). The proxy reads the key at boot whatever its
  mode, pack mode included (`proxy_rt.cpp` 2220-2238: a file it cannot read is a boot failure, each appended line is
  logged LOUD) `[C]`. `C5_MP_DIGEST_KEY=2` in the run's environment sets key 2 instead (2026-12-18). Key 1 writes `mp-digest.tsv` only; the dump (key 2, `DIGEST_KEY` in flow.py) would name the
  object and variable but is several MB per turn on a big map (1.10) and over the fetch's 5 MB default `[I]`.
- savediff: nothing to set. Each machine's EXE writes its own turn-start multiplayer autosaves and the teardown's
  folder snapshot already moves them to `moved/<name>/Saves_multi/` (`[C]` for the move; `[I]` that the joiner's EXE
  autosaves at the same turn changes as the host's, as on one machine, 2.4). Nothing that changes the game is added.
- Tests (`tools/mp/tests/test_twomachine.py`, with the fake harness extended: its installer lays a CRLF `vpproxy.ini`
  and removes it, its server reads `server_cfg_extra` at launch and writes the digest): the key appended with the
  ini's CRLF kept and seen by the fake proxy at launch, the restore row `cfg vpproxy.ini` before `installer remove`,
  the instance byte-identical afterwards, `mp-digest.tsv` and `cache/stats.db` collected under `VP64-run/<run>/`; an
  ini that already names an extra file refused and restored; the steps and `oracles_prepared` for four oracle lists;
  no `digestkey` in a one-machine run; and the end-to-end: two `--role` runs on the fakes judged PASS on gamesigns,
  statsdb and digest.

### 3.4 Tests

`PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -m pytest tools/mp/tests -q`: `test_twomachine.py` 40 (an equal pair with
5432's recorded digest and dump and savecmp-format saves with masked noise; forced divergences on each oracle, the
digest one naming turn 31, kind cities, object 0.8193, variable 1; missing stats.db, autosaves, digest and network log;
a digest key set but not obeyed by the server (both sides, one side) and none set;
a run cut before its report with a truncated digest; a side short of its turn; a refused job; not one game; usage; the
command line's exit code; the module parsed as Python 3.8; step 2's flow tests: the key by hash and back, a refused
ini, seven oracle lists and their `oracles_plan`, an unservable oracle refused, no key in a one-machine run; and the
end-to-end of 3.3). Result: 3.7.

### 3.5 How the live legs use it

After the two jobs (`submit5545.sh mp-host` and `mp-join`, the same GAME), fetch each and judge:

```
python -I tools/testbed/tb.py --host laptop fetch <host job> --max-mb 64 --out C:/c5-64bit-work/<ticket>/<host job>
python -I tools/testbed/tb.py --host oldpc fetch <join job> --max-mb 64 --out C:/c5-64bit-work/<ticket>/<join job>
python -I tools/mp/pair/twomachine.py --host-job C:/c5-64bit-work/<ticket>/<host job> \
    --join-job C:/c5-64bit-work/<ticket>/<join job> --out C:/c5-64bit-work/<ticket>/verdict-<game>
```

`--max-mb 64` because stats.db and the autosaves can pass the 5 MB default (impl-5545's job5545.json `collected` lists
each file's size, branch task-5545-live3); a file still listed as "left on the host" comes with `--include`. For a meaningful statsdb window play `--turns 2` or more: at `--turns 1` statscmp checks only that every
per-turn table has rows (`expect_window` needs turn 2) `[C, statsdb.py]`.

### 3.6 Open (live, for 5430, 5432 and 5433)

1. The first two-machine game judged by this step; whether stats.db and the digest are equal across the machines
   (MASKED stays empty until a live run names a table or kind, with the lead's approval). Answered 2026-12-18 (3.9): both
   equal over ten turns, MASKED stays empty.
2. Whether the header-local savediff mask and MAP_GUID_AT hold on VP 5.5.1 saves (2.7 item 4), and whether the joiner's
   autosaves line up by turn with the host's. Answered 2026-12-18 (2.9): the mask no, the offset yes, the turns yes (0 and 1).
3. The size of the fetched files on a tiny map (stats.db, digest, autosaves) against the fetch's 5 MB default. Answered 2026-12-18: the dump is
   19.8 MB for 11 turns at key 2, so `--max-mb 64`.
4. The digest's cost per turn on oldpc and the laptop (1.10 item 2). Key 2: 3.9; key on against off is still open.
5. Ticket 5651: one pair session's `vpproxy.log` on both machines with 0 lines `Archive::~Archive was called` (3.8).

### 3.7 Results log

- 2026-12-15 21:1x EST, impl-5621, branch task-5621-two-machine-verdict @922a7820b (step 1): `tools/mp/tests` 191 passed
  (168 + 23), 45 s.
- 2026-12-15 21:2x EST, @448de166a (step 2): `tools/mp/tests` 198 passed, 58 s.
- 2026-12-15 21:3x EST, @fb8286d18 (`all` on a split role, refusal, `oracles_plan`): `tools/mp/tests` 203 passed
  (`test_twomachine.py` 36), 53 s.
- 2026-12-15 21:5x EST, the unobeyed digest key as missing: `tools/mp/tests` 207 passed (`test_twomachine.py` 40), 57 s.

### 3.8 The sync archive's `Archive::~Archive` LOUD line is a static destructor, not an EXE call (ticket 5651, 2026-12-17)

- `[C, code and logs, 2026-12-17 09:3x EST, impl-5651]` The proxy's four sync archive look-alikes
  (`proxy/src/proxy_sync_archive.cpp`, `KindState g_ks[4]`, each holding an `Archive` by value) are static objects. The C
  runtime destroys them at the proxy's `DLL_PROCESS_DETACH` whether or not a sync check ever ran, and `~Archive` writes
  5439's `multiplayer: LOUD: the sync archive look-alike's Archive::~Archive was called ...` once. It reaches
  `vpproxy.log` only when the process ends with the proxy still loaded (`ExitProcess`). In that case the proxy's
  `DllMain` does nothing (reserved not NULL) and the log is still open. hutest's host ended that way, so the line came
  last, after the totals (0.1b9h1 take 5686, `std/hot-scratch/offline/hutest-scenarios/run-scn-loadread/vpproxy.log`,
  08:41). That failed the four save/load scenarios (beta 9's G1b offline, #44887; again in 5686, #45848). The EXE unloads
  the proxy with `FreeLibrary` at its exit (`../06-tooling-and-workflows/known-crash-causes.md` K24 `[C]`).
  `DetachOnUnload` (`proxy_rt.cpp`) then closes the log before the static destructors run, so in the game the line
  goes nowhere. A run stopped by the launchers' terminate runs no destructor at all.
- Fix (test host only, product unchanged): `proxy/tools/hutest/hutest_host.cpp` `UnloadAsTheExe` frees the proxy
  before `main` returns, as the EXE does. The four scenarios also require the unload line `detach: after the orderly
  shutdown; endpoint released` (`build_hutest.py` `UNLOADED`). Offline guard: `proxy/tools/hutest/test_unload_as_exe.py`.
- `[L]` 2026-12-17 09:45-09:47 EST, workstation, task-5651 at 3760eb447, on the 0.1b9h1 take's own build (5686
  `std/hot/build/x64-cd49e5a2`): `hutest --scenario all` PASS (31 scenarios), the plain `hutest` PASS, `--break --no-build`
  PASS. 0 `Archive::~Archive` lines in all 33 run folders' `vpproxy.log`. The unload line is in each of the four
  save/load scenarios. The failing-first arm is the take's own run with main's host: the same build at 08:41 failed on
  the four (`server/evidence/5651/gap1-summary.txt`; script `gap.sh` there). `test_unload_as_exe.py` 4/4.
- Not done: the pair session of open item 5. It waits for the oldpc and laptop reboots and lead-5393's per-job grants.
- What a pair session's 0 lines proves: no slot-0 call (the scalar deleting destructor) through the archive's vtable
  during play, which is 5439's claim (`sync-archives-multiplayer.md` 3.2). The line is written once per process, so a
  real EXE call shows it before the exit lines. It is meaningful only for a session in which a sync check arrived
  (`GetSyncArchive` called, `mp_sync_send=1`). It says nothing about the exit itself: the line cannot reach the log on
  either way out.

### 3.9 Ten scripted turns with two sides that act differently (ticket 5750, 2026-12-18, impl-5750, account B)

**What was missing before a ten-turn pair could mean anything, and what was added** `[C]`, tests in `tools/mp/tests` and, on a real Lua 5.1 state over
a small made-up game, `server/evidence/5750/test_sanity_lua_5750.py`:

- **A pair had no stats.db, whatever the switch said** `[L, the pair of 2026-12-18; C, the files]`. `statslog` set SQLITE_LOGGING to 1 in
  `NewCustomModOptions.xml` of the installed Community Patch and reported "0 -> 1"; neither machine wrote a `stats.db`. A modpack game does not read that file:
  its database is the Modpack Maker's dump of the whole database, `Assets/DLC/VP_MODPACK/Override/CIV5Units.xml` (23.8 MB), where
  `<Name>SQLITE_LOGGING</Name>` is followed by `<Value>0</Value>`. The step now changes both by hash and puts both back; an instance without
  either is refused before any change. The same holds for any custom mod option an experiment wants to change on a modpack copy.
- **Both sides played the same turn.** `tools/mp/pair/sanity.lua` now takes the side (1 the host, 2 a joiner) and has a fixed table of choices:
  research, production, the order in which neighbour plots are tried, the pantheon. Each turn also orders a second unit away from home.
- **Blockers.** CONTROL_FORCEENDTURN ends a turn only when the AI is done and the blocker is none or UNITS (CvGame.cpp 3933). The `prep`
  chunk answers production, research, policy, promotion, stacked units and a pantheon, and dismisses the notice of any other blocker. The game names the next
  blocker only at its next update, so `prep` runs again every 2 s, at most 5 times, until nothing is left.
- **A turn can end by itself:** `MultiplayerAutoEndTurnEnabled` = 1 in the copies' UserSettings.ini. Every chunk and the end of the turn name their
  turn and do nothing in another one (`late=turn N`).
- `pair.json` keeps every order and its answer of each side (`script_rows`), also of a run that ended early. "none ..." is an order that could not be given:
  recorded, the game goes on; "error ..." ends the run (exit 15).
- `--peers 0` lets a host play alone: a rehearsal of the clicks, the script and the collecting on one machine. It says nothing about two machines.
- Every turn's saves: the copies keep an autosave of each turn (`TurnsBetweenAutosave` 1, `NumAutosavesKept` 999); oracle 4 judges the latest common
  turn, `python -I -X utf8 server/evidence/5750/pairsaves_5750.py --host-job <dir> --join-job <dir> --slice <slice_5641.py>` all of them.

- **What an order may assume** `[C; L, the rehearsals]`: an order given in a Lua chunk is carried out at the game's next update, after the chunk. So research cannot be
  chosen in the chunk that founds the first city (`CvPlayerTechs::IsResearch` asks whether a city was founded, CvTechClasses.cpp 1347), and a plot another unit was
  just sent to still looks free. `unit:CanMoveOrAttackInto` reads its options as ints: a boolean raises a Lua error. A `pcall` around a question to the
  game must report the error, never take it for a no: every refused call now comes back as `luaerror=error ...` and stops the run.

The plan and the meaning of every outcome, written before any host started: `server/evidence/5750/acceptance.txt`; results in order: `results.txt` there.

**The rehearsal, one machine (laptop, VP 5.5.1, product 0.1b9h1, Tiny, LOCAL NETWORK, `--peers 0`), 2026-12-18** `[L]`: the first try ended at turn 0 on
the two faults above; the second (job 20261218-104607-46bd) passed ten turns, 322 s from launch to the end of run_pair. A turn took 5 to 10 s from act to act,
the turn change 1 to 2 s; the game ended the turn by itself in 7 of 10 turns, each time after the side's orders. Digest at key 2: 17 to 43 ms a turn (2,058 to
2,073 objects, 19,607 to 24,857 variables, 0.49 to 0.72 MB hashed), dump 19.8 MB for turns 0 to 10. stats.db: 14 tables, 1,319 rows. Blockers met:
production, research, units; policy, promotion, stacked units and pantheon did not come up in ten turns, so their answers are tried only on the made-up game.

**The pair, 2026-12-18** `[L]`: oldpc (copy `tb2-551mpk`) hosting, the laptop (`tb1-551mpk`) joining, LOCAL NETWORK, VP 5.5.1, product 0.1b9h1 (DLL pin cd49e5a2), Tiny,
digest key 2, jobs 20261218-120022-7094 and 20261218-120330-ce3f. Ten turns, both runs exit 0. Two-machine verdict exit 19, from savediff alone:

| oracle | result |
|---|---|
| gamesigns | clean on both, 10 random checks of each of the two streams on each machine |
| statsdb | equal, 14 tables, 1,301 rows |
| digest | equal over turns 0 to 10; the dump of every synchronised value (19.8 MB) is the same file by SHA-256 on both |
| savediff | turn 0 equal; turns 1 to 10 differ in what is local to each machine, all of it named below |

No sign of a desync in ten early turns with these orders; not a proof (what it does not show: acceptance.txt section 6).

**Which notices only one machine's save holds** `[C, the sources at cd49e5a2; L, the pair's eleven saves]`. A player's `CvNotifications` list is saved whole, but not every
notice in it is made on every machine. Found so far, each only in the list of that machine's own (active) player:

- NOTIFICATION_TECH, "choose research": `CvPlayer::foundCity` (CvPlayer.cpp 14350) and `doResearch` (44479) call `chooseTech()` only when
  `GetID() == getActivePlayer()`. Every pair has it from turn 1's save on.
- NOTIFICATION_CITY_TILE: VP's `NotificationPanel.lua` (EUI) adds it on `GameEvents.CityBoughtPlot` when a border grew by culture and the player is
  `g_activePlayerID`, with `g_activePlayer:AddNotification`; its game data is the plot's index. The same file adds NOTIFICATION_PRODUCTION and
  NOTIFICATION_CITY_GROWTH (a city above 5 citizens) for `g_activePlayer` too: expected one-sided in a longer game, not seen in ten turns.

Each shifts `m_iLookupIndex` of the later notices in its list and, through its texts, every byte behind it, so savediff (2.4) calls the masked fields or the
lengths different. With the lists cut out, all eleven turns are equal apart from `CvUnit::m_uiLastPathTurnSlice` (a copy of the update counter).
`python -I -X utf8 server/evidence/5750/pairslots_5750.py --host-job <dir> --join-job <dir> --slice <slice_5641.py>` does this for every common turn and
leaves anything else OPEN. It is an analysis, not the verdict. Since ticket 5764 (2026-12-18) savediff
judges such notices by its N1 and the unit's counter by U1 (2.4): P1's eleven pairs, ten of them different before, are equal, each notice named.

Digest cost at key 2 `[L]`: oldpc 9 to 17 ms a turn, the laptop 20 to 51 ms. Turns took 3 to 12 s, median 9 (host) and 11 (joiner).

