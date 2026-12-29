# Cut save files: how the game writes a save, how a file ends up cut, and what the server says about it (ticket 5245)

Written 2026-12-05 by the 5245 implementer (account B) for fork #59 (0.1b7, VP 5.5 + EUI, the 43-civ variant, Gedemon's
YnAEMP v25 GEM map, seven extra mods, Wine/Proton). Marks: `[C]` read in code, a decompile or the files, `[L]` live,
`[I]` inferred. Nothing from the EXE is quoted here (D83): behaviour only.

## 1. Fork #59: what the reports and saves show [C, 2026-12-05]

- The report zip holds three run folders, `20261205-154107`, `-154208` and `-154302` (the player's local time). **All three
  are loads**, not the Next Turn crash: each run reaches the load screen (two `GetMapPreview` calls), loads at about 28 s
  and ends 0.06 s later with exit 6, code `engine-exception`: `kRtE_StreamRead` threw a C++ exception inside
  `ICvGame1::Read` (the DLL read past the end of the save's body stream). Build: repository e626876d1, DLL pin
  35ed84e90, `+m43 Copy`; the EXE under Wine/Proton (ring sync on CPU, K56's environment).
- **Both attached saves are cut files.** `AutoSave_0603 AD-1416` (mtime 15:33:44) and `AutoSave_Post_0604 AD-1418`
  (15:38:22) are each 82,053 bytes: header 1,113 + pregame 15,396 + the marker u32 2 + **exactly one** compressed
  piece of 65,536 bytes, and nothing after it. The zlib stream does not end on the sync flush (`00 00 FF FF`); it
  inflates to 302,833 and 302,824 bytes, which stop inside `CvGame`'s own part: the replay messages are complete (the
  list holds 4,096 messages, turns 0-603, body offsets 7,508-181,971), the bytes after them are the deal records, and
  there is no embedded database, map, team or player data. A healthy save ends with a shorter last piece that ends on
  the sync flush (checked: `Release-5.4.8-REF-HUGE_0350`, 39 pieces, 41.8 MB body; `C5H-3000-TINY-T0018`, 4 pieces).
- So **no build, stock or ours, can load these two files**: the load crashes are the files' state, not a fault of the
  load path. The same class as the stock `AutoSave_Post_0026` of 2026-09-06 (`server-host.md` section 9: four full pieces,
  cut in the middle of a block).
- The Next Turn crash itself was not in the first reports (the patch keeps 10 run folders; the zip held the three
  newest). `AutoSave_Post_<t>` is written when the human ends the turn (`../08-performance/saves-off-the-game-thread.md`
  M3), so a crash "on Next Turn" that leaves `AutoSave_Post_0604` cut means the process ended during that autosave.

## 1a. ROOT CAUSE of the Next Turn crash: the 32-bit EXE cannot allocate the map's 21 MB save RETURN [L, 2026-12-05]

The player then sent the crashing session's run folder `20261205-151340-308-1` (the save of turn 601 loaded at 16.6 s,
one crash at 15:38 by the player's word, 1,482 s into the session). Its logs:
- `vpproxy.log` 1482.178: `vpipc: channel 1 (client side): protocol error: out of memory for a 21360124-byte chunked
  payload`, then `call ICvMap1::Write(FDataStream &) const ... failed: ProtocolError`, the D125 report
  (`VP64\reports\20261205-153822`) and `FATAL ... exit code 3`. The server was inside `ICvEngineUtility1::AutoSave` (the
  post-turn autosave of turn 604) and saw the EXE end with exit 3 (`server.log` 1482.308).
- So: the map's `Write` (180 x 94 GEM, 43 civs, turn 604) returns **21,360,124 bytes** in one RETURN; the proxy's
  channel assembles a chunked payload in ONE `malloc(total)` in the 32-bit EXE (`ipc/src/channel.cpp` `try_receive`,
  "out of memory for a %u-byte chunked payload"), and the EXE (under Wine; server peak working set 2,856 MB, the EXE's
  own address space is not logged) had no free 21 MB block. The channel is broken, the proxy ends the game; the save
  file keeps the Game part's first piece: `AutoSave_Post_0604` is cut.
- After a successful receive the proxy copies the same RETURN once more: `KeepReturn` -> `ProxyLogic::ReturnRing::Keep`
  (`proxy_rt_logic.cpp`) `assign`s the whole payload into a ring slot (a second contiguous 21 MB block; a payload above
  64 KiB gets a buffer of exactly its size). A `std::bad_alloc` there leaves `Finish` as a C++ exception, before
  `StreamOutRet`, into the EXE's save writer.
- `AutoSave_0603` (15:33:44, 1,204 s, the same session, which played on): the per-turn call table counts **two**
  `ICvMap1` save writes in turn 603 (42,923,080 bytes) but only **one** save's teams (1,507,232 bytes; a save's 64 team
  writes are about 1.3 MB) and the session counts 8 Game/Map writes against 6 x 64 team and player writes: one save
  stopped right after the map's crossing and the process lived. With `Count` before `KeepReturn` in `Finish`, the
  matching reading is the ring copy's `bad_alloc` caught by the EXE's save code [I, strong]: the save is abandoned
  silently and the file keeps the first piece, as `AutoSave_0603` shows.
- In short, both cut files and the crash have ONE cause: the 64-bit path still moves each save object's whole body
  through the 32-bit EXE as one contiguous payload (twice: the channel's assembly and the RETURN ring), and on a huge
  late 43-civ map the map's body (21.4 MB) no longer finds such a block. The DLL itself is fine; the stock game holds
  the map's body only as the stream it writes.
- Fix: made by ticket 5248, section 4 (a push session: the server pushes a body above 64 KiB in pieces of at most 248
  KiB through the served call `kRtE_StreamWrite` before the RETURN, so the EXE never holds the whole body).
  *(2026-12-05, 5248: replaces "proposed, not yet made"; the proposal named pieces of at most 1 MB, the made fix 248 KiB
  so that a piece fits the channel's data area unchunked.)*

## 2. How the EXE writes a save body [C, build 4390913, read 2026-12-05 in the headless Ghidra project]

- The save's body goes through a **compressing stream** object of the EXE: its write method (VA 0x653F10) runs
  `deflate` with `Z_NO_FLUSH` on **each** write call it gets (on the first call it runs `deflateInit_`, level -1 = 6,
  version "1.2.3"), and each time its 64 KiB output buffer is full it writes `u32 0x10000` and the 65,536 bytes to the
  stream under it. Its finish (VA 0x72D660) runs `deflate(Z_SYNC_FLUSH)` (writing more full pieces while the buffer
  fills), `deflateEnd`, then the rest as `u32 n` and n bytes, then closes the stream under it.
- The save writer (VA 0x7AE0A0, called from 0x698590) writes into that stream, in this order: `ICvGame::Write`, the
  map's `Write`, the 64 teams' `Write`, the 64 players' `Write`, `ICvGame::WriteSupportingClassData`, then the finish.
- So the body is compressed **as the DLL's Write calls hand it over**, and a full piece reaches the file as soon as the
  output buffer fills. In the product each `Write` is one crossing to the server, whose RETURN the proxy writes into
  the EXE's stream in 4 KB pieces (`proxy-design.md` 11.6, 18.5): the EXE deflates each 4 KB piece as it comes.
- *Correction (2026-12-05, this ticket):* `server-host.md` section 9 and `saves-off-the-game-thread.md` section 1 said
  "all input at once with Z_NO_FLUSH". The bytes are the same either way (deflate's output does not depend on how the
  input is split before a flush), which is why the corpus could not tell; the call pattern is per write call.
- Consequence: when the process ends while a save is being written, the file holds header, pregame, marker and every
  full piece written so far, and nothing more. A file that ends on a full 65,536-byte piece without the sync flush is
  the fingerprint of a writer that stopped. Fork #59's files stopped after the first piece, inside `CvGame`'s part
  (about 300 KB of the body): the process ended (or the writer stopped) while the deal records, or at the latest the
  next crossing, were being written [I].

## 3. The server's word for a cut save (ticket 5245, branch task-5245-cut-save) [C, tests]

- `server/src/remote/srv_remote_savemods.cpp`: `BodyCut` (pure) says whether a body's last non-empty piece ends on
  `00 00 FF FF`. `OverrideFatal` checks first, on an end with code `engine-exception` whose reason names
  `kRtE_StreamRead` after a load began: it takes the bytes the DLL has read of the load's body (`SrvRt::PulledBytes`:
  `ICvGame1::Read`'s pull session is marked by `SrvRt::MarkLoadStream` in `srv_remote_savevariant.cpp`, which also sets
  `SetLoadBytesFn`; every later `Read` of the load opens its own pull session and only the newest 4 are kept, so a freed
  session of the marked load leaves its byte count, and the first one its first 64 KiB), finds the save among `ModdedSaves` and `Saves` by their first 64 KiB (0681's `FindSaveByBody`:
  newest first, at most 400 files and 6 s, only each file's first piece inflated), and when that file is cut and the
  DLL read no more than its body holds, the fatal record says code **`save-incomplete`**, the player's summary "This save
  file is incomplete: the game stopped while it was writing this save, ...; Load an earlier save." and a reason naming
  the file, its pieces and the original end. One `save cut:` server.log line either way. Healthy loads never run it.
- The proxy (`proxy_rt.cpp`) gives the report the stage `save-incomplete`; `vp64helper.exe` opens that popup with
  "This save file is incomplete, so the game could not load it: the game stopped while it was writing this save. The
  64-bit patch stays on." (the save-mods layout of 0681: the server's summary next, its reason as Details).
- Not covered: a file cut inside a piece (the piece chain then runs past the end of the file and `Civ5Split` refuses
  it; the game's write pattern makes that rare: each piece is written whole); such a load keeps `engine-exception`.
- Tests: `server/tests/tools/test_save_mod_mismatch.py` (the pure block, 19 checks); `server/tests/remote/
  test_savemods.py` cases `cut`, `cut-whole`, `cut-more`, `cut-other`, `cut-nofn`, `cut-nosave` on our own synthetic save
  (the unit now links `srv_civ5save.cpp` and zlib 1.2.3 through `civ5save_bundle.py`); `proxy/tools/
  test_vp64helper.py` (the stage's popup and failed lines); `proxy/tools/test_proxy_session.py` `death-server-fatal-cut`
  (the loader's record gives stage save-incomplete). Results and the failing-first run: `server/evidence/5245/`.

## 4. The fix: push sessions for stream-out parameters (ticket 5248, 2026-12-05) [C, tests; L offline]

- **Wire** (`proxy/include/vp_wire.h` "stream parameters", `proxy/include/vp_stream_push.h`): an out `FDataStream&` (every
  `Write*`/`write*` method: `ICvGame1::Write`, `ICvMap1::Write`, the teams', players', ...) now carries a **u32 push token**
  in its CALL (the proxy's `StreamOutArg` registers the engine stream under it; 0 = none). When the DLL wrote more than
  `kPushMin` = 64 KiB, the server (`SrvRt::StreamOutRet`) sends the body **before the RETURN** in pieces of at most
  `kPushPiece` = 248 KiB, each one served call `kRtE_StreamWrite` = 0xFFF10011 (args u32 token, bytes; ret nothing). The
  proxy (`ServeStreamWrite`) writes each piece into the engine stream at once, in 4 KB `WriteIt` pieces as the RETURN path
  writes. The RETURN then carries `bytes` (what was not pushed: nothing, or the whole body at or below 64 KiB) and a
  **u32 pushed count**, which the proxy compares with what arrived (LOUD line on a mismatch). Generated code:
  `proxy/gen/gen_runtime.py` `PStream` (caller `ProxyRt::StreamOutArg`, callee `SrvRt::StreamOut(args)`).
- **Why these sizes:** 248 KiB + the 8 bytes of arguments fit the channel's default data area (256 KiB), so a piece is
  never chunked and the proxy's channel never assembles anything; 248 KiB is a multiple of 4 KB, so the engine stream
  sees the same sequence of `WriteIt` calls as from one RETURN (the hutest scenarios count them: 5,215 for 21,360,124
  bytes on both paths). 64 KiB = the RETURN ring's `kKeepMax`: no ring slot ever holds a stream body above it.
- **Memory in the EXE** for a save object of any size: one 248 KiB piece in the channel's data area plus `OnCall`'s copy
  of the arguments (248 KiB, freed after the call). Before: the channel's `malloc(total)` and the ring's copy, two
  contiguous blocks of the body's size (21.4 MB each for fork #59's map).
- **Failure paths:** the engine stream's `WriteIt` throwing inside `ServeStreamWrite` is caught by the proxy's `OnCall`
  (as for `kRtE_StreamRead`: `exe_exception`, the server ends with exit 6, the D118 report). A push call that fails
  otherwise stops the push; the server sends the rest in the RETURN after the pushed part (bytes still in order) and logs
  LOUD. A token whose call failed before its `StreamOutRet` stays in the proxy's table (64 slots, fixed) until it is
  overwritten; a stale or unknown token finds no stream and the served call fails as bad arguments.
- **Rejected alternative (5245's idea A):** keeping a RETURN above 64 KiB in the channel's assembly buffer instead of
  copying it into the ring halves the peak only; the 21 MB assembly stays, and the reader would point into a buffer that
  `ChannelImpl::send` frees (above 4 MiB) as soon as a nested call is made while the RETURN is decoded: a use after free.
  `ipc/src/channel.cpp` is unchanged.
- **The load direction (ticket 5269, 2026-12-06)** `[C, tests]`: a pull session's `kRtE_StreamRead` asks for at most
  `vpw::kStreamReadPiece` = 240 KiB, `n + ahead` together (`proxy/include/vp_wire.h`; the same number as 5252's read-ahead
  block `SrvReadAhead::kBlockBytes`, checked equal at compile time in `srv_rt.cpp`). A DLL `ReadIt` above it is fetched
  in several calls of at most a piece, each answered by one engine `ReadIt` (`PullStream::Ensure` without a load,
  `SrvReadAhead::Load::Fill` with one: each piece is one counted pull and goes through `Took`'s check); the DLL still gets
  the whole read in one `ReadIt` from the session's buffer in the server. The proxy's `ServeStreamRead` refuses
  `n + ahead` above the piece as bad arguments (was: up to 64 MiB each), so its read buffer and its RETURN (240 KiB + 4
  inside the 256 KiB data area: no spill) never hold more than a piece in the 32-bit EXE. Before, one large read made
  the proxy allocate its size twice (the `std::vector` read buffer and the RETURN writer's spill above the data area).
  How large the real reads are: `CvGame::readSaveGameDB` reads the embedded save database in `ReadIt` chunks of at most
  1 MiB `[C, pin bc9f5dde3, CvGame.cpp]` (the database is not one block, as this bullet said before); the other block
  reads are `CvBitfield`s, `FDataStream::Read(count, T[])` of bytes and `ReadAndRemapDataArray`. Live (2026-12-06,
  `save-load-time.md` section 2) the largest read of a load is 3,072 bytes on VP55-HUGE_0350-B and on the m43 save
  HI-0580-LARGE-M43-SCENE-55 `[L]`: real loads stay far below a piece, so the change is a guard, not a speedup. The
  branch's loads of VP55-HUGE_0350-B (read-ahead key 0 and 1) re-save byte for byte as main's but `CvGame::m_iTurnSlice`
  (body offset 83, the idle time before the save) `[L]`. Hutest `loadread` (21,360,124 bytes in one `ReadIt` through the
  fragmented host) fails before 5269 and passes after it (`server/evidence/5269/`).
  *(Replaces, 2026-12-06: "Not changed (related risk, not seen failing): the load direction ... a single large read (the
  embedded save database is read as one block) makes the proxy allocate that many bytes twice ... [I]".)*
- **Tests** (2026-12-05, DLL pin 35ed84e90, release builds of main 418610d8b and of branch task-5248-ipc-stream):
  - `proxy/tools/hutest/build_hutest.py --scenario savewrite` (REAL proxy and server, x86 fake engine): the host cuts its
    own free address space with a 64 KiB reservation every 8 MiB (243 guards; largest free block 8,384,512 bytes;
    `malloc(21,360,124)` fails, else the scenario is void, exit 8), then calls `ICvMap1::Write` nine times (0, 1,000,
    64 KiB, 64 KiB + 1, 248 KiB, 248 KiB + 1, 1 MiB + 3, 21,360,124 and 300 bytes) into an engine stream that checks
    every byte. **Against main: FAILS as fork #59 did** ("channel 0 (client side): protocol error: out of memory for a
    21360128-byte chunked payload", `ICvMap1::Write` ProtocolError, FATAL, host exit 3; `server/evidence/5248/
    failfirst-main-savewrite.txt`). Against the branch: **passes**: every byte of all nine writes, the same 5,215 `WriteIt` calls for the 21 MB body, no protocol error, the proxy logs "stream push (ticket 5248): ... 253953 bytes in 2 pieces, 0 bytes in the RETURN" (`fix-savewrite.txt`).
  - `--scenario savewrite-nofrag` (no cut): passes against main and against the branch, every byte at every size, the
    same `WriteIt` counts (the save's bytes are the same as on today's path).
  - `ipc/tests/test_large_return.cpp` (in the ipc ctest, and by `ipc/tests/asan_large_return.py` under MSVC plain and
    /fsanitize=address, x86 and x64, canary caught): the same cut in one process with a real channel pair and
    `vp_stream_push.h`; the RETURN path gives ProtocolError for 21,360,124 bytes, the push path delivers them with 0
    CHUNKs received; both paths equal at every size: 16/16.
  - Regression against the branch: hutest `--scenario all` 23/23 and the normal run 70/70 checks; ipc ctest 8/8 in
    both clang-cl trees; `test_purity.py` 98/98; `proxy/gen/tests/test_gen_inout.py`, `gen_pure_list.py --check`.
  - Rerun on the branch with main e16e2d2bc merged (2026-12-05 21:0x-22:0x, branch task-5248-merge, release, the same
    pin and deps; server and proxy built fresh): `build_server` OK 613 s, `build_proxy` OK 132 s (proxy SHA-256
    ac455e7b...); hutest `savewrite` PASS (243 guards, largest free block 8,384,512 bytes, `malloc(21,360,124)` failed,
    every byte of all nine writes, 5,215 `WriteIt` calls for 21,360,124 bytes, 0 protocol errors), `savewrite-nofrag`
    PASS, `--scenario all` 23/23, normal run 70/70; ipc ctest 8/8 in both clang-cl trees (`test_large_return` included);
    `test_proxy_rt.py` 245/245; `test_purity.py` 98/98 (its scratch on C:, as F: under load timed it out twice);
    **`asan_large_return.py` 16/16** (MSVC plain and ASan, x86 and x64, canaries caught: the last test-only edit of
    `test_large_return.cpp` is now covered under ASan too). TRAP `[C]`: `--scenario all` failed once on
    `variant-nofit-on43` ("server-report.txt has no ': loads'"): main's 0859 (3b12898fb) changed `_loads()` in
    `build_hutest.py` to require `: loads`, but that scenario goes through unchecked ("count unknown") and never says
    "loads"; it is the same on main. Fixed at the merge: the scenario has its own row without that line (its
    `count unknown` check stays in `SCENARIO_REPORT_MUST_EXTRA`).
- **Live** `[L]` (2026-12-05 17:24-17:44, c5h-55-a: VP 5.5 mods form, EXE 26577625; the branch's server.exe and proxy
  laid by `lay.py`, ServerRenderer 0; a copy of `VP55-HUGE_0350-B`, 128 x 80, turn 350): one `UI.SaveGame` and one End
  Turn wrote the manual save, `AutoSave_Post_0350` and `AutoSave_0350`, all **complete** (`cutsave.py`: end on the sync
  flush, 30-31 pieces, bodies 36.5 MB). The map's `Write` pushed **12,787,880 bytes in 51 pieces**; `ICvMap1::Write` and
  `ICvGame1::Write` RETURNs were 8 bytes each; `kRtE_StreamWrite` 519 calls, 105,489,404 bytes, 1.88 s in all for three
  saves; no protocol error (`server/evidence/5248/live-armA.txt`). The teams' and players' `Write` stayed below 64 KiB
  each (3.9 MB over 192 team RETURNs), so they keep the RETURN path. The manual save loaded again (18:44-18:57: in game
  at turn 350, no engine-exception, no protocol error).
- **Live, 43 civilizations** `[L]` (2026-12-05 19:15-19:31, the same instance; the branch's server.exe and proxy with
  beta 7's m43 x64 DLL of the same pin, `+m43`, SHA-256 1379442f..., the take's record; MC decision G1: server and proxy
  are the same for 22 and 43 civilizations; a copy of `HI-0771-L30M43-55-T200`, 87 x 59, 30 majors, turn 200): the
  manual save, `AutoSave_Post_0200` and `AutoSave_0200` complete (33 pieces, bodies 33.0 MB); the map pushed 6,488,429
  bytes in 26 pieces, the game 268,837 in 2; every `ICvPlayer1::Write` was pushed too (192 RETURNs of 8 bytes);
  `kRtE_StreamWrite` 475 calls, 94,950,888 bytes, 3.97 s for three saves; no protocol error
  (`server/evidence/5248/live-armB.txt`). Fork #59's own map (180 x 94, turn 604, 21.4 MB) was not loaded: the player's
  saves are cut and no complete one exists; the 21 MB case is the hutest `savewrite` scenario's.
- **Compatibility consequence (found by ticket 5282, 2026-12-06):** the change has no version check between proxy and
  server, so a proxy from before 5248 (every released build up to 0.1b7h1) beside a server from after it cannot load any
  save. Section 5.

## 5. A 0.1b7 save "failed to load on main's pin": a mixed proxy and server, not a save break (ticket 5282, 2026-12-06)

**Question (D239: builds of one VP version are save compatible).** impl-5243b's laptop job 20261206-185943-85cb (tb1-55,
EXE 26577625) laid the released 0.1b7 installer and swapped in only its own `server.exe` (repository 9d62b21e7, built
2026-12-06 17:41) and 0960's release-pgo x64 DLL of pin bc9f5dde3 (343333930c...); the copy of
`HI-KIT-MEDIEVAL-LARGE-55-T200` (`C5243-LARGE-T200`, 1,841,527 B, the kit save of `keep/vp55-saves`, SHA-256 699e9bde...)
never reached the map: "save-read: the DLL threw a C++ exception while reading the save in
ICvNetLoadGameInfo1::Read(FDataStream &) (FMemoryStream::ReadIt: read past the end of the stream)". Was it the new DLL
(a beta 8 save break) or the mix?

**Cause: the mix (proxy of 0.1b7 = before 5248, server of main = after 5248)** [C, the job's own logs; code read].
- Logs of that run (5243b's recovery job 20261206-191436-5fb9, the D118 report folder 20261206-190311, `server.log.tail.txt`
  and `vpproxy.log.tail.txt`, kept under `F:/c5-64bit-work/5243/live/recover/`): at 54.419 s the server logged
  `remote: dispatch failed (status 17): ICvNetLoadGameInfo1::Write(FDataStream &): bad arguments`; the proxy logged the same
  failure, then `stream session 1: engine stream ... 0 bytes` and the `ICvNetLoadGameInfo1::Read` call; 64 ms later the
  DLL's `Read` ran off the end of that empty stream and the server ended (exit 2, code server-exception).
- Why `Write` had bad arguments: since 5248 (main 5db70f9cf, 2026-12-05, section 4) every out `FDataStream&` CALL carries
  a u32 push token (`gen_runtime.py` `PStream.caller_enc` -> `ProxyRt::StreamOutArg`; callee `SrvRt::StreamOut(args)`
  reads it). 0.1b7's proxy (built at tools commit e626876d1, before 5248) sends no token, so the server's decoder reads
  past the CALL's end, `args.ok()` is false and the generated callee answers `kStatusBadArguments` before the DLL runs
  (`gen_runtime.py` `callee_body`). Nothing is written into the engine stream, and the EXE's next step reads the slot
  status list back from it (`CvDllNetLoadGameInfo::Read`: `kStream >> m_slotStatus`), which needs at least a count.
- The x64 DLL plays no part: the call fails in the server's argument decoder before any DLL code runs
  (`CvDllNetLoadGameInfo::Read`/`Write` at b2690b0e1 are one `m_slotStatus` vector each way) [C, code read].
- No check catches the mix at the boot: the server compares the DLL's interface version and the proxy's Lua bridge
  version (both 1), not the wire format of stream parameters. Every `Write*` call (game, map, teams, players) would fail
  the same way, so a mixed set cannot save either [I, from the same decoder path]. *(2026-12-06, ticket 5283: true of
  every build up to main 622e6ebbf; since 5283 a wire protocol number on `kRt_Boot` ends such a mix at the first call,
  section 6.)*
- What the product ships: an installer lays proxy, server and DLL of one take together, so a player never has this
  mix. It happens only when a test swaps a `server.exe` built after 5248 into a release built before it (5243b's case).
  Such a test needs a server built at the release's tools commit (5234 v4's route, runbook 1.13), or the proxy of the
  server's commit swapped in as well.

**Live check on oldpc (tb1-55, VP 5.5 mods form, the machine's own EXE; MC-B's grant #33994; `server/evidence/5282/
job5282.py` = `tools/testbed/jobs/product_path.py` with the save shipped; each arm loads a copy `C5282-LARGE-T200` of the
same kit save, 699e9bde..., and plays 2 AI turns, then the harness's stop and the restore by SHA-256 with `provision.py
verify`):**
- Arm B, 0.1b7's released set (from 5083r's payload, the build record's hashes): proxy 94e52d70..., server.exe
  65035121..., x64 DLL b6246f42... (35ed84e90), composite f4871cd3...: **loaded and played** [L, job
  20261206-201443-3b32, 2026-12-06 20:14-20:21]: in game 165.8 s after the launch, turns 200 and 201 ended (45.5 s, 37.0
  s), no save-read or bad-arguments line in any log, stopped, restored (every backup entry equal, `provision.py verify`
  rc 0). product_path's own exit 5 = 20 LOUD lines of issue 0314 in server.log ("a Unit instance ... is no longer live
  for this object", during the AI turns) and 2 lockstep `held_skip` lines in the composite's log, plus a black end shot
  (oldpc's capture, Visual Checks `vc-20261206-202013-oldpc-cb20`, verdict info): none of them is about the load.
- Arm A, the beta 8 candidate set: server.exe and proxy built together from main 24b4427f5 (build_server.py release
  against 0960's release-pgo deps of the lock bc9f5dde3), main's composite, and 5277's release-pgo x64 DLL of pin
  b2690b0e1 (B040F6B4...) put into the bin: **loaded and played** [L, job 20261206-204130-4753, 2026-12-06 20:41-20:47].
  Shipped: server.exe d5f1d0a5... (its log: `build: repo 5c2bf625e dirty=0 dll_pin bc9f5dde3 ... release`, a commit of
  this ticket's branch whose code equals main 24b4427f5: only research, tracker and `server/evidence/5282/` differ),
  proxy fa454338..., composite 3cf513d1..., x64 libraries byte-equal to 0.1b7's (0e2592b9, 946173c3, 30724d6d). In game
  after 139.8 s, turns 200 and 201 ended (45.0 s, 36.4 s), no save-read or bad-arguments line, restored, verify rc 0;
  the same LOUD profile as arm B (22 issue-0314 lines in server.log, 2 `held_skip`, black end shot
  `vc-20261206-204631-oldpc-12c2`, info).

**Verdict (D239):** beta 8's candidate set reads a save that loads on 0.1b7 and plays on; the laptop failure was the
mixed set only (a pre-5248 proxy beside a post-5248 server), which no installer lays. Not a beta 8 release blocker
[L, both arms; C, the cause]. Not covered: a save WRITTEN by 0.1b7's own x64 DLL (this kit save was made by ticket
0836 on 2026-11-27 with 0771's headless c5h recipe, i.e. the 32-bit Release-5.5 DLL, per `keep/vp55-saves/README.md`
and runbook 3.11 [I]; 5243b's "written under 35ed84e90" was not so), and a 43-civ save.

**Saves written by 0.1b7's own x64 DLL (ticket 5284, MC-B #34119/#34124, 2026-12-06; the same oldpc copy, grant
#34124).** `job5282.py --keep-autosaves` runs product_path in its own process and copies every autosave the game wrote
during the job out of `ModdedSaves/single/auto` before product_path's restore removes them.
- Write job 20261206-205122-67ed (20:51-20:57): 0.1b7's standard set (as arm B) loaded the kit save copy and ended turn
  200 (1 turn); kept `AutoSave_0200 AD-1400` (1,845,014 B, eccad293...) and `AutoSave_Post_0200 AD-1400` (1,838,974 B,
  345488b6...). In a proxied game the only game DLL is the x64 DLL in the server, so 0.1b7's x64 DLL b6246f42 wrote them;
  the loading server confirms it: `save variant: save "Release-5.5-62-g35ed84e905 Copy"` (35ed84e90 = 0.1b7's x64 pin;
  the kit save reads "Release-5.5-0-g95a7beb57 Clean", the 32-bit release) [C, server-report.txt of both jobs].
- **Arm C**, `AutoSave_0200` as `C5284-B7X64-T200` on arm A's beta 8 candidate set (server d5f1d0a5, proxy fa454338,
  composite 3cf513d1, x64 B040F6B4): **loaded and played** [L, job 20261206-205812-1e78, 20:58-21:03]: in game after
  139.6 s, turns 200 and 201 ended (36.5 s, 34.3 s), no save-read or bad-arguments line, restored, verify rc 0; the same
  LOUD profile as arms A and B (20 issue-0314 lines in server.log; Visual Checks `vc-20261206-210302-oldpc-d064`, info).
- **Arm D (43 civilizations).** Write job 20261206-210511-5736 (21:05-21:10): 0.1b7's m43 set (5083r's payload m43:
  proxy 94e52d70, server 65035121, x64 1379442f `+m43`, composite 8a0a2703) on the same 22-civ mods copy tb1-55 (the
  proxy layout needs no 43-civ 32-bit DLL there; 5248's live run did the same on c5h-55-a) loaded a copy
  `C5284-M43-T200` of `F:/c5-64bit-work/0771/saves/HI-0771-L30M43-55-T200` (a942b7e5...; the server read it as
  "Release-5.5-0-g16b84be78 Clean", 43 majors: loads) in 146.5 s and ended turn 200; kept `AutoSave_0200 AD-1400`
  (2,137,484 B, 5f8d6e71...) and `AutoSave_Post_0200` (2,131,237 B, fd9719c2...); restored, verify rc 0.
  The beta 8 m43 x64 DLL did not exist (5277 linked 22 civs only): built for this check in one LTO slot (#34167-#34178,
  21:30-21:36) as 5277's release-pgo command plus `--major-civs 43` (b2690b0e1, profile `vp64-b2690b0e1` 163e9654 by
  5277's lock, 16 of 47,492 functions unmatched; version `Release-5.5-83-gb2690b0e1d+m43`; run from a git archive of
  `w-5277-r3`; `server/evidence/5284/build43.sh`): **17aa3ebf...**, 19,501,056 B. With arm A's server, proxy and
  composite (G1: the same for 22 and 43), `AutoSave_0200` as `C5284-B7X64-M43-T200` **loaded and played** [L, job
  20261206-213806-dbe3, 21:38-21:43]: the server read the save as `"Release-5.5-62-g35ed84e905+m43 Copy" has 43 major
  civilizations ... the running DLL 43: loads`; in game after 148.5 s, turns 200 and 201 ended (38.0 s, 38.9 s), no
  save-read or bad-arguments line, restored, verify rc 0; LOUD profile as before (20 issue-0314 lines, held_skip; Visual
  Checks `vc-20261206-214309-oldpc-ce6b`, info). (A first submit, 20261206-213627-52fa, was refused by product_path's
  clean start before any change: W271's 4791 job had a game on tb1-55.)
- **Verdict for 5284 (D239):** saves written by 0.1b7's own x64 DLL, standard and 43-civ, load and play on the beta 8
  candidate set. Not a release blocker [L, arms C and D; C, the writer's version string read by the server].
  Not covered: saves written mid-game by players with other mod sets or maps (any such failure would show as
  save-mod-mismatch, research 03 save-mod-mismatch.md), the beta 8 build as an installer lays it (the arms use the D33
  proxy layout of product_path, not `pack=1`).

**The same saves on VP 5.5.1 with beta 8's set (ticket 5384 item 4, D239/D396, MC GO #37593, 2026-12-09 09:09-09:21 EST,
workstation, c5h-551-a: profile mods551, VP 5.5.1 from the tag's tree, EXE 26577625) [L].** Both of 5284's 0.1b7-written
autosaves were fetched read-only from oldpc's job folders (`tb.py fetch ... --include "*AutoSave_0200*"`: 22 civs
eccad293..., 43 civs 5f8d6e71..., equal to the hashes above) and loaded as copies `C5384-B7X64-T200` and
`C5384-B7X64-M43-T200` on the product route: `server/evidence/0600/lay.py prep` (backup by SHA-256) of one
`build_server.py --config release` build of main f9bd3bb99 (+ 5384's G1 commits, no server code) against impl-4989's
shared h2 pin folder `F:/c5-64bit-work/keep/pin-22a12e2bc-release-pgo` (server aa542071..., proxy f034dfb2...), the
composite of impl-4989's shell build (092f934b...; `shell/` equal on main and 4989's head), `lay.py helper on`.
- **Arm 22**: x64 DLL 5baa1650... (h2 22a12e2bc, release-pgo, 22 civs): the server read `save "Release-5.5-62-g35ed84e905
  Copy" has 22 major civilizations ... the running DLL 22: loads`; in game at turn 201 (Netherlands, 21 majors, 87 x 59),
  turns 201 -> 202 -> 203 ended (15 s, 15 s), no save-read or bad-arguments line; 22 LOUD lines, the known ones only
  (20 issue-0314 "no longer live" during AI turns, 2 database imports), as 5282/5284's arms.
- **Arm 43**: the same set with 5381's rel43 x64 DLL 50b0f537... (h1 077dc9808 `+m43`, release-pgo) in the bin: `save
  "Release-5.5-62-g35ed84e905+m43 Copy" has 43 major civilizations ... the running DLL 43: loads`; in game at turn 201
  (Ottomans, 30 majors, MAX_MAJOR_CIVS 43), turns 201 -> 203 ended (22 s, 23 s), same LOUD profile.
- Each arm: gated stop after the autosave held, `lay.py collect` / `restore` rc 0; the run's autosaves moved to
  `F:/c5-64bit-work/5384/d239/a22|a43/autosaves`, the save copies removed; `provision.py verify c5h-551-a --full` ok.
- **Verdict (D239 across 5.5 -> 5.5.1):** saves written by 0.1b7's own x64 DLL on VP 5.5, standard and 43-civ, load and
  play on VP 5.5.1 with beta 8's set. Not covered: the h2 43-civ DLL itself (h1 rel43 used; h2 adds only #13822's
  CvTeam observer fix, no serialization change [I]), the installer-laid `pack=1` layout.

**Follow-up:** ticket 5283 (MC #34088, p6): one protocol version in `vp_wire.h`, checked at connect; a mismatch ends
with the D118 popup and report instead of a save-read failure deep in a load. Made: section 6.

## 6. The wire protocol version: a mixed proxy and server ends at the first call (ticket 5283, 2026-12-06) [C, code; tests below]

- **The number.** `proxy/include/vp_wire.h` `vpw::kWireProtocol` (1 since 5283: the wire with 5248's push token and
  5252's read-ahead). Raised by one with ANY change to what crosses between proxy and server: a runtime method, an
  argument or RETURN field, a stream convention, the marshalling `proxy/gen/gen_runtime.py` generates (5248's push token
  was such a change). 0 (`kWireProtocolNone`) is what a side older than 5283 shows. The generated interface tables are
  checked separately at attach by the vpipc schema hash (`kAppSchemaHash`, ipc/PROTOCOL.md 7.2; issue 3521's
  handshake codes); the schema hash did not catch 5248 because the tables did not change, only the marshalling.
- **Where it travels.** On `kRt_Boot`, the first call after the attach: the proxy appends u32 `kWireProtocol` after
  its pid and DLL path; the server appends its own u32 after the server pid in the RETURN. Both read the trailing word
  only when present (`Reader::remaining() >= 4`), and both older layouts ignore trailing bytes (the server's `kRt_Boot`
  decoder reads pid and path and never checks the end; the proxy's reads ok, message, handle, pid), so every pairing
  ends with a clear answer: [C, code read of srv_remote_main.cpp and proxy_rt.cpp at main 622e6ebbf]
  - old proxy (0.1b7, none) + new server: the server refuses BEFORE it loads the DLL (`kRt_Boot` ok 0, null handle,
    message `wire protocol mismatch: the patch's proxy (CvGameCore_Expansion2.dll in the game's folder) sends no wire
    protocol number (it is older than this check), the patch's server (VP64\server.exe) speaks wire protocol 1. ...
    Run the VP64 patch installer again.`; server.log `FAILED: kRt_Boot: wire protocol mismatch: ...`). The old proxy
    takes its own `handshake / dll-boot` route, whose report and popup quote that message: the D118 popup and report
    with both numbers and the remedy, written by the new side.
  - new proxy + old server (no number in the RETURN): the proxy refuses whatever the old server answered: stage
    `handshake`, code `protocol-mismatch`, detail and popup summary `The 64-bit part of the patch failed (handshake:
    protocol-mismatch): wire protocol mismatch: ... speaks wire protocol 1, the patch's server (VP64\server.exe) sends
    no wire protocol number ... Run the VP64 patch installer again. The game was ended.`
  - both new, different numbers: the server refuses (as above, both numbers), and the proxy classifies it as
    `protocol-mismatch` from the server's number in the RETURN.
  - matched: one line each side, `boot: wire protocol 1 (the proxy's and the server's: match)` in vpproxy.log and
    `boot: wire protocol 1 (the proxy's and this server's: match)` in server.log; nothing else changes.
- **The raise is enforced.** `proxy/tests/wire_protocol/test_wire_pin.py` (seconds, no build) pins (kWireProtocol,
  SHA-256 of vp_wire.h, vp_stream_push.h, vp_luaraise.h, vp_dbfp.h, gen_runtime.py) in `wire_pin.json`; a change to
  those files without a raised number fails with the fix in its message (raise, add to the `// History:` line,
  `--repin`; `--repin` alone for a change that does not alter the wire, said so in the commit). The number's own line
  and the History line are left out of the hash. MC-B's addition to the plan (#150 on 0136, 2026-12-06 22:0x).
  Repinned alone on 2026-12-22 (ticket 5984): 5872 and 5906 changed gen_runtime.py only on the proxy's own side, the wire stays
  3 `[C]` (`server/evidence/5984/`: the generated code of both sides before and after each commit, compared by a script).
- **Test clients that send `kRt_Boot` themselves** now send the number: `server/src/remote/test/vp_selftest.cpp`,
  `server/tests/remote/exe_crash_standin.cpp` (`incall`, and the new `boot <wire>` mode). Any other hand-written client
  of the server must do the same, or the server refuses it.
- **Tests** (2026-12-06 22:34-22:43, one plain GAP on the workstation, branch task-5283-proto-handshake, build_server
  release `--offline` against 0960's release-pgo deps of the lock bc9f5dde3, OK in 137 s; logs `server/evidence/5283/`):
  - `test_wire_pin.py`: PASS, self-test 0 failures; pin kWireProtocol 1, hash c7fb6bde4c74e53b... [C].
  - `server/tests/remote/test_wire_protocol.py` (the real server.exe, 0418's stand-in in mode `boot`): 15/15; proxy
    `none` and `2` refused before the DLL loaded, both numbers and the remedy in the answer and server.log; the RETURN's
    number read after the older fields; `1` boots as before (ok 1, interface line, context registered) [L, offline].
  - `test_proxy_rt.py` whole suite 262/263, the one failure a test expectation on 0.1b7's proxy (its FATAL line is
    worded "FATAL: the boot failed and there is no game context to return", not the later wording); the check was made
    to accept it and the guard section re-run gave 33/33. In it: the matched pair logs the match line on both sides;
    the fake server answering as an older server (no number) and as a newer one (2) ends on `handshake /
    protocol-mismatch` with both numbers and the remedy in vpproxy.log, report.txt and popup-summary.txt [L, offline].
  - **Released binaries** (`--old-set` = 0.1b7's standard payload from 5083r, proxy 94e52d70, server 65035121, x64
    DLL 35ed84e90): 0.1b7's proxy beside this server: the server refused before loading the DLL; 0.1b7's own route
    wrote the D118 report with `stage: handshake / code: dll-boot` and the server's sentence (both numbers, "Run the VP64
    patch installer again.") under [failure]; its popup summary line is generic ("The 64-bit part of the patch failed
    (handshake: dll-boot); the game was ended."), so on an OLD proxy the remedy is in the report and the helper's
    details, not the popup's first line [L, offline; the helper's popup itself not shown: no vp64helper.exe in the
    layout]. This proxy beside 0.1b7's server: `handshake / protocol-mismatch`, "sends no wire protocol number" [L].
  - Fail first: the same two tests against main's build before 5283 (5282's arm A build, main 24b4427f5): 5/15 and
    guard 20/29: main's server boots a proxy without a number (ok 1), and main's proxy takes the fake's answer and goes
    on (no report) [L].
  - hutest PASS (70 checks, 0 failed, real Documents check passed); `test_exe_crash_report.py --build-out` 142/142
    (its `incall` stand-in sends the number now).
- **Not covered:** a game EXE was not started; the player's popup on an old proxy was not looked at (only report.txt and
  popup-summary.txt); the m43 variant was not paired (the same code path).

## 7. A 0-byte autosave on the load screen (ticket 5792, 2026-12-18; look only) [C, read; seen live [L] in 7.2, ticket 5944]

**Current answer (7.2, 2026-12-22, [L]): the game lists it; a click says the file may be corrupted, Load stays disabled, Delete works
as a button, nothing hangs.** 7.1's "not listed" was a counting error and is withdrawn.

An end inside `ICvGame1::Write`'s first statement (the freeze of fork #116, `proxy-design.md` 43) leaves `AutoSave_Post_NNNN` at 0 bytes.

- **The load screen** (the game's `Assets/UI/FrontEnd/LoadMenu.lua`, test copy c5h-551-a, and VPUI's copy with #13827's fix, 7151a94eb: the
  same here): the list shows every file the EXE's `UI.SaveFileList` returns, by its name (**a 0-byte file
  too [L], 7.2**; 5796 had changed this to "not among them" on 2026-12-20, taken back 2026-12-22 by 5944). On a click `SetSelected` asks `PreGame.GetFileHeader(file)`. With no header
  (nil) it shows the game's text `TXT_KEY_INVALID_SAVE_GAME`, the Load button stays disabled and Delete stays enabled, so the player can
  delete the file there. The load itself (`Events.PlayerChoseToLoadGame`, single player) checks nothing more: the disabled button is
  the only guard in the Lua.
- **Settled by 7.1 and 7.2: `GetFileHeader` returns nil [L]; the file is listed and the click does what is said above [L, 7.2].** Was: "Not read":
  whether the EXE's `GetFileHeader` returns nil for an empty file or a header of empty fields. With a header the button would
  be enabled when its `GameType` fits `[I]`. A look of ten minutes settles it: a 0-byte COPY with its own name in a test copy's save
  folder, `GetFileHeader` from the main menu, then the click.
- **Our side**: neither the proxy nor the server looks at the save folder before a load. If such a file were loaded, the read would end
  at once; `OverrideCut` (section 3) needs 64 bytes of the body to find the file, logs "too few to find its save by", and the end keeps the
  code `engine-exception`, so the report would not say that the save is empty.
- Nothing of ours deletes or renames such a file, and no code should without the owner's word.

### 7.1 The live look (ticket 5796, 2026-12-20): `GetFileHeader` nil, `CanLoadSavedGame` 1 [L]; its "not listed" is withdrawn

**Correction (2026-12-22, ticket 5944, 7.2):** the first and the third bullet below ("The list does not show it", "there is no row to
click") and "What the player sees" are wrong. The job counted the list with `#list`, and the EXE fills that list from index 0, so a
list of one file counts as 0: "0 files" cannot tell none from one, and the 0-byte file may have been that one. That it was
listed there too is `[I]` (the same call lists it in `auto\` `[L]`; the folder `single\` was not looked at again). The two other
readings, on the file's path, stand.

**Result [L, laptop job `20261220-041409-8c29`, 2026-12-20 04:18-04:26 EST by the job clock; tb1-551, VP 5.5.1 + EUI as
mods, EXE 26577625, the patch on: the proxy's `mode=on`, VP64Server.exe of 0.1b9h2 (repo 51ff1e4a6, DLL pin cd49e5a20)
running beside the front end]:**
- **The list does not show it.** With the 0-byte `TBPP-Z5796-AutoSave_Post_0001.Civ5Save` in `ModdedSaves\single`,
  `UI.SaveFileList(list, GAME_SINGLE_PLAYER, false, true)` (the very call `LoadMenu.lua` builds its list from) returned **0
  files**, and with `false` as the fourth argument also 0; the autosave list (`true`) returned only the copy's own
  `auto\prev\0ldAutoSave_Initial_0000 BC-4000`. So the EXE's enumeration leaves the empty file out, and the Load Game
  screen shows "no saved games" for that folder (`NoGames` is hidden only for a listed file, `LoadMenu.lua` 545-560 [C]).
  *(Corrects 7's "the list shows every file by its name", 2026-12-20: it shows every file the EXE lists, and the EXE does
  not list a 0-byte one.)*
- **`PreGame.GetFileHeader(<absolute path>)` returns nil** (the harness block's `header(abs)=false`, twice, once per menu
  pass), and `Modding.CanLoadSavedGame(<path>)` returns **1** (not 0 = loadable; `LoadMenu.lua` has no tooltip for 1).
  Neither call ended or hung the EXE.
- **The click:** there is no row to click, so the player can neither select, load nor delete the file in the game. Had it
  been listed, `SetSelected` with a nil header shows `TXT_KEY_INVALID_SAVE_GAME` with Load disabled (7) [C]. The job's
  own click was not made: it opened Single Player, but the readout block's next step (the Load Game screen and the row's
  place) never ran, as the MainMenu context's update stops once its popup is up [I]; with an empty list the click is moot.
- **The autosave folder** (`single\auto\`, where the frozen autosave of fork #116 lies): looked at in 7.2 (2026-12-22): listed.
  *(Was "Not covered", with the same filter inferred there; there is no filter.)* No picture (the laptop's grabs are black, `quiet-testbed.md` 21.3). The job's `VP_PROXY_PURITY` was not
  expanded by the runner (`%TESTBED_BIN%` in `--env` stays literal), so the proxy ran with `pack=0` and every call
  crossing; that touches nothing on the front end's save list.

**What the player sees, and the proposal** *("invisible in the game" is wrong, see 7.2; the proposal stands)*. After a fork #116 freeze the empty `AutoSave_Post_NNNN` stays on disk,
invisible in the game, until the next autosave of that number overwrites it; it cannot be loaded by mistake. Proposal for
the owner: no product change and no message from the patch; the hang itself is the fault (K84). At most, the player
notes for fork #116 may say that an empty autosave file left by the hang is harmless and can be deleted in Explorer.

**Restore [L]:** the job's `product_path.restore`: backup restored and verified equal by SHA-256, the save copy removed,
`set-proxy --original` rc 0, `frontend.py restore` rc 0, `provision.py verify tb1-551` rc 0; the game was stopped through
the harness (`stop` rc 0), nothing left running (`exit.json`). Fetched to `C:/c5-64bit-work/5796/laptop-8c29/` (Lua.log,
result5796.json, the proxy's and server's logs).

**Method.** One headed testbed job on the laptop's VP 5.5.1 copy `tb1-551` (mods form, EXE 26577625), inside TB_GRANT
#52433. The patch on as a player has it: the 0.1b9h2 installer's `payload/std` (`C:/c5-64bit-work/5768/deliverables/
0.1b9h2/payload/std`) laid as `evidence/5155/job5155.py`'s product route lays it (`product_path.prep` with every changed
file backed up by SHA-256, the player's `config.ini` back, the release options, `vp64helper on` with explicit paths inside
the copy). A 0-byte file is made in the job's work folder and copied into the copy's `ModdedSaves\single` as
`TBPP-Z5796-AutoSave_Post_0001.Civ5Save` (its own name; its time set to now, so it is the newest). The front end is the
vp-dll-dev `MainMenu.lua` with a readout block appended (shipped with the job, not committed): after the auto-load pass
(`frontend.py prepare --mods cp,vp,eui --load TBPP-Z5796-...`, so the skill's search and the harness block ask
`PreGame.GetFileHeader` and `Modding.CanLoadSavedGame` of that file) it prints the lists, the header and
`CanLoadSavedGame`, opens Single Player -> Load Game and prints the screen's Load button, Delete button, `Title` and
`SaveFileName` whenever they change; the job clicks the list's first row once (the stack's place from Lua, UI px scaled to
the physical client) and reads the change. Then the harness's stop and the restore by hash (`provision.py verify`).

### 7.2 The live look in the autosave folder (ticket 5944, 2026-12-22): the game lists a 0-byte autosave; the click says so; the screen stays usable [L]

Workstation, copy c5h-551-a (VP 5.5.1 + EUI as mods, EXE 26577625), the released 0.1b9h3 installer's whole set, patch on (`mode=on`,
`VP64Server.exe` running at the menu), hidden, one game of 08:38-08:42 EST that never left the front end (SLOT #55652). In
`ModdedSaves\single\auto`: `AutoSave_Post_5944 AD-2050` with 0 bytes, the newest file, and as the control `AutoSave_Post_5943
AD-2049`, a whole autosave of the copy's own, one minute older; beside them the copy's 20 autosaves and 39 in `auto\prev`. The rule was
written and pushed before the run (`server/evidence/5944/README.md`).

| Asked | The 0-byte file | The control |
|---|---|---|
| `UI.SaveFileList(.., autosaves = true, true)` | **in the list** | in the list |
| the same with autosaves = false, or the fourth argument false | not in it (as every autosave) | not in it |
| `PreGame.GetFileHeader(path)` | nil | a header, turn 9 |
| `Modding.CanLoadSavedGame(path)` | 1 | 0 |
| the Load Game screen, Autosaves ticked by mouse | **the first row**, by its name | the second row |
| a click on its row | "Can not open save game. File may be corrupted or invalid."; Load disabled, Delete enabled | leader, date, turn; Load enabled |

- **Nothing hung, ended or showed a box.** Every call returned within the same 0.02 s, the screen's 2 s tick never paused, the control
  could be selected after the empty file, Back led to the single-player menu. Delete was not pressed.
- **So a player with fork #116's leftover sees it in the list** and is told that it is invalid; the whole autosaves around it load as
  always. No product change and no message of ours is needed.
- **Trap: the EXE's lists start at index 0 `[L]`.** `UI.SaveFileList` puts the first file at `list[0]`, and the EXE's `ipairs` starts
  there (`server-host.md`, "EXE Lua extras"), so the screen shows every file while `#list` is one too few and `for i = 1, #list`
  misses the first. Here: 3 rows on the picture with `#list` = 2; 61 autosaves on disk with `#list` = 60. Count with `ipairs`.
  This is what misled 7.1. The harness's own search has the same fault: `getSaveToLoad` of the vp-dll-dev `MainMenu.lua` and the
  count of the `c5h:` lines (`tools/harness/frontend.py`) run from 1, so a folder with one save gives "no save files found" and the
  load goes by the absolute path; the comment there ("returned no saves ... although the Load Game screen listed the save") is this
  `[C, read; I for that old case]`.
- **Mended (5958, 2026-12-22) `[C, tests; not yet seen live]`:** the `c5h:` lines count with `ipairs`. `getSaveToLoad` lies outside the repository
  (`<user folder>/.claude/skills/vp-dll-dev/assets/MainMenu.lua`, and a second copy under `.claude-worker/skills`); the change, one line, is in
  `server/evidence/5958/savelist5958.py` and **is not laid yet** (ticket 5958's log says when). `frontend.py prepare` takes the file from
  the skill's folder each time, so once laid it holds from the next prepare on. Until then a search whose newest match is the list's first entry takes the
  next older match without a word (with one match only, the absolute path steps in and the right save loads).
- **Earlier statements that counted from 1 (each figure is one too low where the list was not empty, and "0" may mean 1):** 5796's "a 0-byte
  autosave is not listed" (7.1, withdrawn); 1108's and 1114's "`UI.SaveFileList` returned 0 files" in
  `../06-tooling-and-workflows/run-and-drive-the-game.md` (one save in the folder: no empty list, no cache, corrected there); every
  `c5h: SaveFileList(..) = N` and "N saves visible" line of a Lua.log before this date (there `first=` names the second save).
- **Not covered:** Delete on the empty file; the same file in `single\` itself (7.1); a load forced past the disabled button.

**Restore [L]:** both files moved out of the copy, patch removed by its installer, DLL, four ini files, `LoadMenu.lua`, `auto` (20) and
`auto\prev` (39) equal by SHA-256, `provision.py verify` rc 0. Logs and pictures: `C:/c5-64bit-work/5944/run/`; the readout's lines:
`server/evidence/5944/readout-20261222.txt`; how to run it: `../06-tooling-and-workflows/runbook.md` 3.5s.
