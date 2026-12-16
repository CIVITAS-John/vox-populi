# Upstream #13832 (buffered save reads) against VP64's save-stream read-ahead (ticket 5479)

Ticket 5479, account A (impl-5479), 2026-12-11 02:00-02:2x EST, branch `task-5479-eval-13832`. Marks: `[C]` read in
the pull request, in the fork's source or in this repository's code, or computed from the EXE files; `[L]` measured
live (cited from earlier tickets, not re-run here); `[I]` inferred. Addresses are VAs at ImageBase 0x400000 of EXE build
4390913. No address of build 26577625 is written here (D202: the pull request is open, so its symbols are not yet in
upstream's header). No decompiler text (D83). Nothing was posted or sent upstream.

## 0. In short

1. **What it does** `[C]`: inside the EXE's process the DLL wraps the engine's save stream for the game, map, team,
   player and supporting-class reads of one load in a reader that inflates the save in 64 KB blocks itself, running the
   stream's own record loop on the stream object's own fields (zlib state, input buffer, raw memory stream, record hash)
   and stopping where the raw data ends. Upstream's figure: a turn-150 Huge save reads in about 0.85 s instead of 1.4 s.
2. **Under VP64 it cannot act** `[C]`: the reader attaches only when the stream it is handed IS the EXE's `CvZLibStream`
   object in its own address space. VP64's DLL runs in the 64-bit server and is handed the server's `PullStream`; the
   EXE's stream lives in the EXE's process. In the server the PR could only ever fall back to plain reads.
3. **A straight take does not build on x64** `[C, build]`: the x64 DLL is compiled with `VP_OUT_OF_PROCESS`, which
   compiles the PR's EXE accessors out; the link fails with 11 undefined symbols (section 3). The same class as #13810
   (`../03-dll-engine-boundary/upstream-13810-terrain-memory.md` section 2).
4. **The gain is already ours** `[C]` + `[L]` (5252): the PR saves the EXE stream's per-call inflate work by reading
   it in blocks. VP64's read-ahead (`[Performance] SaveStreamReadAhead`, default 1, D385) already reads the same EXE
   stream in blocks of up to 240 KiB, from the proxy, which is in the EXE's process: about 146 engine `ReadIt` calls carry
   the body after the first 130,000-385,000 exact pulls. They overlap in mechanism; nothing adds.
5. **EXE table** `[C]`: the 13 new symbols and 11 new checks all hold on build 26577625 (DX11, DX9, Tablet). The PR has
   no 4390913 column (upstream's table has none); on 4390913 every entry derives from unique signatures and the
   header's own checks with the same structure offsets. They are not upstream's published symbols yet (D202).
6. **Recommendation: LEAVE** (x64 and i0). If the pins later move onto an upstream master that has merged it, the x64
   line needs an out-of-process guard (section 5). One idea is worth a ticket for the proxy (section 6).

## 1. The pull request `[C]`

- VoxPopuliTeam/Vox-Populi #13832 "Buffer the game core's save reads", author JohnsterID (trusted, D358), opened
  2026-12-11 05:10 UTC, open, not merged when read (2026-12-11 02:0x EST). One commit `3af851168` (authored 2026-12-05),
  base upstream master `0eed0f584`, merge base with master `b9853a10c`; it sits on #13810 (its context has
  `Exe::TryReleaseTerrainReserve`). Read with `gh pr view` / `gh pr diff` and fetched into a scratch clone of the fork
  (`C:/c5-64bit-work/5479/fork`, not in git).
- Nine files, +606 -5: `CvDllGame.cpp`, `CvDllMap.cpp`, `CvDllTeam.cpp`, `CvDllPlayer.cpp` (each section read goes
  through `CvBufferedReadStream::Begin`/`Get`, `End` after `ReadSupportingClassData`), `CvGameCoreUtils.{h,cpp}` (the
  reader, +363), `Exe/CvExeAddresses.h` (+165), `Exe/CvExeApi.{h,cpp}` (+72).
- **The reader** (`CvBufferedReadStream`): on `Begin` it checks that the source's vtable is the EXE's `CvZLibStream`
  vtable, that the raw stream at +0x14 has the EXE's `FMemoryStream` vtable and that the stream is a read stream
  (+0x100C1); it takes `inflate`, `inflateInit_`, `inflateEnd` from the process's `zlib1.dll` by name; if the stream
  hashes its input (+0x18) it needs the hash context (+0x1C) and the EXE's hash update function. Then each refill reads
  records `[u32 length <= 0x10000][deflate data]` from the raw stream into the object's input buffer (+0xC0), hashes
  each record as the EXE would, inflates with `Z_SYNC_FLUSH` through the object's own z_stream (+0x88) into a 64 KB
  buffer, and stops when the raw stream has no bytes left (the bound: the raw stream's real size, not a file). A record
  the stream would refuse puts the raw stream back and hands every later read to the stream itself. Any mismatch at
  attach: one `CustomMods.log` line and every read goes straight to the source. No EXE byte is written (D228-clean in
  kind: heap fields of the EXE's object and an EXE function called by address).
- Behaviour claims (the PR's text): same game state after load and over 40 turns, MP and hot-seat unchanged, damaged
  saves fail as before. Times: DX11 1.45 s -> 0.87 s, DX9 1.34 s -> 0.82 s to read a turn-150 Huge save (22 civs, median
  of 3); "a small part of the whole load".

## 2. The EXE table entries (D202) `[C]`

Script `server/evidence/5479/check_pr_symbols.py` (run by `run_check.sh`; output `symbols-check.txt`), on the six golden
EXEs of `F:/c5-64bit-work/golden/` (builds 4390913 and 26577625, each DX11, DX9 = `CivilizationV.exe`, Tablet), read
only, 2026-12-11 02:0x EST:

- **Published?** None of the 13 names is in upstream master's `CvExeAddresses.h` (0 matches at `0eed0f584`'s tree
  as fetched; 87 symbols and 88 checks there, 100 and 99 in the PR). They are the PR's, not yet upstream's published
  symbols: under D202 this project does not publish their 26577625 values, and none is written here.
- **Build 26577625** (the PR's three columns, picked by the PE stamps 6AF3837D, 6AF3818F, 6AF385BA): the four
  signatures match at their column VAs and all 11 new checks hold, in DX11, DX9 and Tablet (`ALL OK` each). The
  destructor's 12-byte signature matches twice in each EXE (two functions with the same start); upstream's resolver
  compares only at the column's VA and its check pins the vtable, so this is no fault.
- **Build 4390913** (no column: upstream's whole table knows only 26577625, so on 4390913 upstream's DLL logs an
  unknown EXE and the reader never attaches): every entry derives from a unique signature and the header's checks, with
  the same structure offsets as the PR's columns (+0x14, +0x18, +0x1C, +0x88, +0xC0, +0x100C0, +0x100C1):

  | Entry | DX11 | DX9 | Tablet |
  |---|---|---|---|
  | `CvZLibStream_ReadIt` | 0x453C30 | 0x405E20 | 0x68F9B0 |
  | `CvZLibStream_vftable` (from the destructor +0xC; both destructor matches give it) | 0xA77708 | 0xA6CA28 | 0xA7A7D8 |
  | `CvZLibStream_HashUpdate` (call at ReadIt +0x118) | 0x837FC0 | 0x83F850 | 0x8392E0 |
  | `FMemoryStream_ctor` | 0x830C70 | 0x839050 | 0x831FA0 |
  | `FMemoryStream_vftable` (ctor +0x17) | 0xB89728 | 0xB76290 | 0xB8B8C8 |

  Cross-check: `FMemoryStream`'s DX11 vtable 0xB89728 is the read stream's class found by 5380
  (`../03-dll-engine-boundary/sync-archives-multiplayer.md`, the M2 read stream) `[C]`.

## 3. The x64 line (the server) `[C, build]`

- `tools/x64-dll/build.py` puts `VP_OUT_OF_PROCESS` in every x64 configuration; at the pin 623567bc1
  (`deps/dll.lock`, main e963fcddd) `Exe/CvExeApi.cpp`, `CvExeBuild.cpp` and `CvExeSymbols.cpp` compile to nothing under
  it, and `CvExe.cpp` answers every `Exe::` call as for an unknown EXE (as at the earlier pins, 13810 section 2).
- **Trial branch** VoxPopuliTeam/VP64 `trial-5479-pr13832-x64` = the pin + commit `f70b3257b` (author JohnsterID, the
  PR's message). The cherry-pick conflicts only where the PR's base has #13810's table lines; resolved by
  `server/evidence/5479/resolve_take.py` (our side plus the PR's own added blocks), accessors inside the guard.
- **x64 debug build** (`build_all.py --config debug --offline --unlocked`, 2026-12-11 02:10-02:13 EST,
  `server/evidence/5479/x64-debug-build.txt`): every TU compiles (one new warning: `CvGameCoreUtils.cpp(186)` casts a
  pointer to `unsigned int` for its log line); **the link fails, 11 undefined symbols** (`ExeApi::CvZLibStream_*`,
  `ExeApi::FMemoryStream_vftable`, `ExeSymbols::IsResolved`), referenced from the reader, which is not guarded.
- **With stubs it would do nothing**: the server's `ICvGame1::Read` hands the DLL `PullStream`
  (`server/src/remote/srv_rt.cpp` line 269, a subclass of the server's own `FMemoryStream`); no EXE object, no EXE
  vtable, no EXE hash function and no `zlib1.dll` of the game exist in `server.exe`'s process. A stub answering 0 makes
  `AttachToSaveStream` log "symbols not resolved; reading unbuffered" once per load and forward every read: one more
  virtual call per DLL read (14,237,811 on the huge save) and nothing else `[I]`. Without stubs the reader's x86-only
  assumptions would be wrong in a 64-bit process anyway (it compares the low 32 bits of the source's vtable pointer with
  an EXE address and reads 32-bit pointer fields of an x86 object layout).
- **Risk if forced on with stubs** `[I]`: the wrapper overrides `Skip`, `Rewind` and `FastFwd` with an assert and does
  not forward them even in fallback mode; the base class's position bookkeeping is not the source's. The server's own
  `PullStream::SetPosition` path (`save-load-time.md` section 2 pitfall, 5269) runs outside the DLL's calls, so no
  break is known, but a take would have to prove load identity (`civ5save.py compare` of re-saves, D10) again.

## 4. Overlap with VP64's read-ahead (the acceptance's three arms) `[C]` + `[L]` cited

Where each saves time:

- **Stock** (DLL in the EXE): one `CvZLibStream::ReadIt` per DLL scalar read, each running `inflate` for a few bytes;
  the PR removes most of that per-call work.
- **VP64, read-ahead off** (key 0): one cross-process round trip per DLL read (14,237,811 for VP55-HUGE_0350-B), and on
  the EXE side the proxy calls the same `CvZLibStream::ReadIt` once per pull: the PR's per-call cost is still there,
  inside each pull, but the round trip dominates (`../03-dll-engine-boundary/save-load-time.md` 3.2, 7.4).
- **VP64, read-ahead on** (key 1, beta 8's default): after the save file is found by its body, the proxy calls the
  EXE stream's `ReadIt` with up to 240 KiB at a time (146-147 blocks for the 36.5 MB body); only the 130,546-385,102
  exact pulls before the search answers still pay a per-call inflate. The per-call inflate cost the PR removes is
  therefore already gone from about 97-99 % of the body's bytes `[C]`.

The three arms of the acceptance, by construction:

| Arm | What runs in the product | Value (VP55-HUGE_0350-B, oldpc, 5252's grade-A series of 2026-12-06, n = 6 per arm) |
|---|---|---|
| main's pin with beta 8's read-ahead | read-ahead on | DLL Read 0.589 s (sd 0.062); launch to load-screen ready 154.7 s (sd 10.4) `[L]` |
| the same plus #13832 | does not link; with stubs, the same path plus one virtual call per read | = the row above `[C]`; not run |
| #13832 alone (read-ahead off) | key 0; the PR cannot attach in the server | = key 0: DLL Read 8.909 s (sd 0.084); launch to ready 169.7 s (sd 9.9) `[L]` |

- **Overlap or add**: they overlap in mechanism (both amortise the EXE stream's inflate over large blocks) and they do
  not add: under VP64 the DLL is never in the EXE's process, and the EXE stream is already read in blocks by the proxy.
- **The read phase**: with the read-ahead on, the whole DLL Read of the huge save is 0.59 s on oldpc, of it 0.25 s of
  pulls; the PR's own in-process read time for a comparable Huge save is 0.82-0.87 s on its author's machine (not
  comparable machine to machine; it says only that our read phase is already in the same range).
- **Not run**: no live load of a #13832 build. It does not link, and with stubs the code under test cannot run in the
  server. The workstation was under DESK HOLD #40065 (desk 0136, 2026-12-11 01:56) during this ticket; the timing series
  of PERFORMANCE.md belong on the testbed (COMMON 23), which needs MC-B's grant. The MC agreed to skip the series (#40092
  question, #40093 answer): the arms above are 5252's measurement plus the construction argument.

## 5. Recommendation

- **x64 line: leave.** Nothing to gain in the server, and a straight take does not link. If the pins move onto an
  upstream master that has merged #13832 (D348), guard the reader for the out-of-process build: under
  `VP_OUT_OF_PROCESS` make `CvBufferedReadStream::Begin`/`Get` return the source itself and `End` a no-op (no wrapper,
  no log line, no extra virtual call), or wrap `AttachToSaveStream`'s body so it returns false; then x64 debug and
  release builds and one load identity check. Do not add the 11 accessors as stubs: the reader would still wrap every
  read.
- **i0 line: can it act there?** `[C reading; not built, not run]` (MC #40093 asked for this check only). Yes, on build
  26577625 only. The i0 pin `f8326e6d8` (`deps/i0.lock`, branch i0-0.1b8-u2-h2) has the in-process `Exe/` module with no
  out-of-process guard; its `CvExeBuild.cpp` knows exactly the three 26577625 stamps; `ExeSymbols::Get`/`IsResolved`
  depend only on that detection and the signatures and checks (no `MOD_BIN_HOOKS` test on this path), and the 32-bit DLL
  is handed the EXE's own `CvZLibStream` on a stock load. The PR applies there with the same #13810-only conflicts
  (VP64 branch `trial-5479-pr13832-i0`, commit `53d0a5a57`, author JohnsterID, 9 files +606 -5 = the PR's). So stock
  arms on 26577625 instances would load through the PR's reader; on 4390913 instances (c5h-a, oldpc) it logs the unknown
  EXE and reads plainly. In the 32-bit headless host (c5h) the stream is the host's own, so it falls back there too `[I]`.
- **i0 line: leave**, as for #13810 (13810's file section 3): the i0 DLL does not reach players, it is the stock
  reference, and the PR would change the stock arms' load time on one EXE build only. When a Vox Populi release carries
  it, the patch-off path gets it from VP's own DLL.
- **Upstream**: nothing sent (D344). The PR's 4390913 column could be supplied from section 2's table if the owner ever
  asks for it.

## 6. Idea for the proxy (for the MC; not filed, not built)

The PR's bound is the raw memory stream's real end, read from the EXE stream object; VP64's bound is the save file found
by its body (`FindSaveBody`, 0681/5252). The PR's bound would let the proxy read ahead without the file:

- **Gain where the file is found** `[L]` from 5252: the 130,546-385,102 exact pulls made while the search runs
  (0.19-0.27 s search; about 0.25 s of pulls on oldpc per huge load) would become blocks from the first byte.
- **Gain where no file is found** `[I]`: any load whose body is not a file under `Saves`/`ModdedSaves` keeps every
  pull exact today (14.2 M on a huge save: 7-11 s on the measured machines, more where a round trip is slower). Which
  loads those are has not been checked: a multiplayer join or a forced resync (the host sends the game; the joining
  side may load it from memory) is the likely case and multiplayer is supported (D398). Check first: the
  `save stream:` line of the server log for a two-instance join and a resync (`tools/mp/run_pair.py`); only if it says
  `L=0` / exact is the proxy port worth its cost.
- **How** (if the check says so): in the proxy, before forwarding `ICvGame1::Read`, identify the engine stream as
  `CvZLibStream` over `FMemoryStream` by the build table (section 2's rows for 4390913, the local table for 26577625,
  D202), and bound the read-ahead by inflating ahead from the stream's own state in the EXE's process, as the PR does,
  or more simply by the compressed bytes left in the raw stream (an end test, not a length). Needs the MC's word for an
  EXE call by address (the hash update) and EXE heap reads (D170/D136 class), a D255 key, and written from this
  description, not from the PR's code (D83 applies to the EXE; the PR's GPL code could be adapted with its author kept,
  D22/D376-style credit).
