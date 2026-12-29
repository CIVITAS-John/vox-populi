# Epic 5628 C8: save writing in blocks (item G22 of the "VP64 Multithreaded AI" build), ticket 5640

Written 2026-12-16 by impl-5640 (account A, workstation). Fork VoxPopuliTeam/VP64 branch `mt-ai-c8` on the x64 0.1b9d
pin `cd49e5a20`, behind the define `VP64_MT_AI_C8` and the run-time key `[Performance] SaveWriteBlocks` (id 70 since ticket 5645, 2026-12-23: the server sets the variable from the option; before:
the environment variable `VP64_SAVE_WRITE_BLOCKS`, 1 or on = on), off by default. Confidence marks: `[C]` read in the
code, `[L]` run here, `[I]` inferred. The inventory row is G22 of [multithreaded-ai-port.md](multithreaded-ai-port.md).

## 0. In brief

- **Ported**, as the build has it plus a key: fork `mt-ai-c8` `1e6752573` (pushed; 3 commits on `cd49e5a20`: the port
  `94a6af57d` and the header move `d5bac0b7b` with OberjarlMagnus as author, our test-counter fix `1e6752573`). Off by
  default; stock in multiplayer. Builds exit 0: fast `8e70f8b3...` (84 s), release-pgo `a01096ca...` (305 s, the pin's
  profile `vp64-cd49e5a20.profdata` 175a9855..., `--profile-unlocked`) `[L, 2026-12-16 10:1x-10:29 EST]`.
- **Save corpus: byte identical** `[L, 2026-12-16 10:3x EST, workstation, release-pgo a01096ca]`: 8 project test saves
  (no owner save), each loaded headless and saved at once and after one turn, key off against key on: the body, the
  pregame and the compressed `.Civ5Save` of both saves identical in all 8; the writes the buffers passed to the server's
  stream identical in number and in the order of their sizes (FNV hash); the blocks ran (on the huge save 284,560 blocks
  of 8.29 M values and 1.31 M plot rows per two saves; 308 rows written value by value at a buffer end).
- **D24 PASS** (run_d10 tiny + standard, `--allow-subset --jobs 1`, key on against the pin's i0 twin `115de941`,
  966 s; its counters show 129 of 129 scopes open per save and the blocks taken).
- **Gain, grade C** (workstation SLOT, not a quiet machine): the DLL's Map + 64 Team + 64 Player serialization of the
  huge save (36.5 MB body) **133.7 -> 74.2 ms per save, -59.6 ms (95 % CI -73.1 .. -46.1), -45 %**, 6 interleaved
  rounds per arm, same DLL. Per save, not per turn (a headless host does not save; a client autosaves every 10 turns
  by default). Grade A on oldpc (ticket 5646, 2026-12-18, section 8): G22 -25.2 ms (-30.5 %), our SAVEBLK -33.3 ms (-38.5 %); **SAVEBLK is the pick, G22 alone is closed**.

## 1. What the build does, and what was taken `[C]`

The author's form (source zip of gameplay revision `676ffbfeb`, read only from `C:/c5-64bit-work/5629/src/`; nothing
of it built or run): two thread-local "active stream" pointers (`MidnightSaveArrays`, `PlotTeamSave`) set by scopes in
`CvDllMap::Write`, `CvDllPlayer::Write` and `CvDllTeam::Write` around the pin's `CvBufferedWriteStream` (64 KB, the
section buffer the pin already has). While one is set:

- `FDataStream.h` (C arrays, `FDataStream::Write(int, const T[])`, `ArrayWrapper`, `ArrayWrapperConst`,
  `Firaxis::Array`), `FStlContainerSerialization.h` (`std::vector`, not `vector<bool>`) and `CvSpanSerialization.h`
  (both span forms) send a run of 2 or more values of the types `char`, `unsigned char`, `INT16`, `UINT16`, `INT32`,
  `UINT32`, `unsigned long`, `INT64`, `UINT64` to `CvBufferedWriteStream::WriteScalarSpan` instead of one
  `operator<<` per value;
- `CvPlot::Serialize` builds each plot's 64 team rows (16 bytes each: eight 1-byte values and the two char-held enums
  as 4-byte ints) and hands them to `CvBufferedWriteStream::WritePlotTeamRows`.

Taken over (commit author OberjarlMagnus, under their GitHub noreply address, the form mt-ai-c5 used): all of
it, renamed `VP64SaveBlocks`, with one active-stream pointer for both kinds of block. Changed for VP64: the scope opens
only with the key on and outside multiplayer (`GC.getGame().isGameMultiPlayer()`, as C5); every insertion is behind
`VP64_MT_AI_C8` with the stock text in `#else` and `#line` after each block (`perf/evidence/0562/5322/linecheck55.py`
OK on 9 files); the declarations are in `VP64MtAiC8.h` (the marker 5632's define row looks for), the code in
`VP64MtAiC8.inl` (included in `CvGameCoreUtils.cpp`). Not taken: nothing else of the build is in these files' G22
hunks (the `CvMap.cpp` `LabFirst` lines belong to G12, the `CvPlot.cpp` sight lines to G18).

Test counters (`VP64_MT_AI_C8_DIR` = a folder; `VP64MtAiC8-<pid>.txt` at DLL unload): scopes opened, blocks and their
values and bytes, plot rows whole and split, every write the buffered streams pass to their targets with an FNV-1a hash
of their sizes in order, and the time inside the scoped sections. The target-write count and its size hash are counted
with the key off too, so the two arms can be compared write for write.

## 2. The stock functions it shortcuts, and their side effects `[C]`

- `FDataStream::Write(const T&)` for the nine types: in the x64 DLL this is the clean-room FireWorks stub
  (`tools/x64-dll/closedlib-stubs/FireWorks/fw_datastream.cpp`): one `WriteIt(sizeof(T), &v)` of the value, byte-swapped
  only when the stream's endianness is not the machine's. No counter, no position, no other state. `Write(const bool&)`
  writes `value ? 1 : 0` (so bool is not on the list); `float`, `double`, `WCHAR`, GUID and every enum stay on the
  element loop.
- The enum operators of `ImprovementTypes` and `RouteTypes` (`closedlib-stubs/CvGameCoreDLLUtil/util_enums.cpp`,
  `CV_INT_ENUM_SERIALIZATION`): `static_cast<int>(value)` written as one `INT32`. The row holds the same sign-extended
  int (`static_cast<int>(static_cast<ImprovementTypes>(char))`, the expression `CvStreamSaveVisitor::as` evaluates).
- `CvStreamSaveVisitor::operator()` and `as<>`: `m_stream << value`, nothing else.
- `CvBufferedWriteStream::WriteIt` (the pin): if the value does not fit whole in the 64 KB buffer, flush the buffer to
  the target, then copy. `WriteScalarSpan` copies the largest number of whole values that still fit, flushes, and goes
  on; a plot row that does not fit whole is written value by value through `WriteIt`. So the target receives the same
  writes of the same bytes in the same order. **Skipped side effects: none** (no cache fill, counter or RNG draw in any
  skipped call).

## 3. Results

### 3.1 Builds `[L, 2026-12-16]`

`server/evidence/5640/build_5640.sh` (`CL=-DVP64_MT_AI_C8`, `build.py --unlocked`, stubs
`C:/c5-64bit-work/keep/pins-5.5/deps-x64-release/stubs`, `C5_RELEASE=Release-5.5.1`): fast of the working tree at 02:49
(d89e5f4e, functional check only), then at the committed head 1e6752573 in the `lto` SLOT: fast rc 0 84 s
`8e70f8b38e977d42...`, release-pgo rc 0 305 s `a01096ca8452891e...` (17,195,520 B). With 5632's define rows in
`tools/x64-dll/build.py` the marker `VP64MtAiC8.h` turns the define on by itself. Define off: every insertion is inside
`#if defined(VP64_MT_AI_C8)` with `#else` stock text and `#line` (linecheck55 OK, 9 files), so the define-off preprocessed
source is the pin's line for line `[C]`; no define-off binary was built.

### 3.2 The save corpus, key off against key on `[L, 2026-12-16 10:3x-10:4x EST]`

`server/evidence/5640/corpus_5640.sh` inside `slot_5640.sh id`: a copy of 0986's pin server bin (server.exe
`ee255619...`) with the release-pgo DLL; per save `run_server.py --load <copy> --turns <turn+1> --save-at-start start
--save-out end --dll-log-flags 0`, `VP64_MT_AI_C8_DIR` = the run folder, arm off (key unset) then on
(`VP64_SAVE_WRITE_BLOCKS=1`). Saves (copies checked by SHA-256): VP55-HUGE_0350-B `87fbdfec`, H551-T200 `3229379c`,
HI-0771-LC21B55-T200 `3a660ea8`, HI-KIT-MEDIEVAL-LARGE-55-T200 `699e9bde`, AUTO-POST-0300-55D (an EXE-written autosave
of c5h-55-d, `48f3ea32`), MPK55-STD-T0019 (modpack form) `fefe04b7`, REL55-TINY_0008 `6d1f3a10`, HI-0766-BASIC55-T0
`70c9bb15`. Result (`server/evidence/5640/corpus-cmp.txt`): **all 8 IDENTICAL**: `start` and `end` `.body.bin` (12.8 to
40.9 MB), `.pregame.bin`, `.Civ5Save` and `final-summary.txt`; target writes the same (huge: 1,270 writes, size hash
`437ed63c...`, in both arms); on arm: every scope open, blocks and plot rows taken, rows split at a buffer end 65 to
391 per save pair; off arm: no scope open, no block. Every run exit 0 (`corpus-runs.txt`).

Not in the corpus: a 43-civ save (needs a `--major-civs 43` build), a VP 5.4.8 save, a save written by the EXE's own
writer through the proxy in a live client (the product's autosave path goes through the same DLL Write calls into the
server's stream `[I]`).

### 3.3 D24 `[L, 2026-12-16 10:33-10:49 EST]`

`server/evidence/5640/d24_5640.sh on` (5636's form): run_d10 tiny + standard, `--allow-subset --jobs 1`, x64 release-pgo
`a01096ca` with `VP64_SAVE_WRITE_BLOCKS=1` in a copy of the pin bin against the pin's i0 twin `115de941` (i0-0.1b9d-pins
9c47a68cc): **PASS**, parts 1-3 on both games, 966 s, no `refused` line (`d24-on-report.txt`). The x86 twin runs the
pin's code, so this is also key on against key off. Counters: 20 files, 2,580 scopes open, 2.17 M blocks.

### 3.4 Save time `[L, 2026-12-16 10:4x EST, grade C]`

Same SLOT, after the corpus: 6 rounds on VP55-HUGE_0350-B (turn 350), arm order rotated per round, one run = load, save,
one turn, save. Metric: `scope_seconds` of the counters file (QueryPerformanceCounter inside the Map, Team and Player
scopes, the buffered stream's flush included; the counters-file writes are after the scope), divided by the two saves of
a run. Off 133.7 ms (sd 16.1, 120.8-157.2), on 74.2 ms (sd 6.3, 68.3-82.9); paired difference **-59.6 ms (95 % CI -73.1
.. -46.1), -45 %**. Why it moved: the counts show what the blocks replace per huge save pair: 8.29 M values that went
through one out-of-line `Write(const T&)` and one virtual `WriteIt` each, plus 1.31 M plot rows of ten such calls, now
284,560 block copies and about 1.31 M row copies; at a few ns per call (5038 measured about 4 ns on oldpc) that is the
order of the gain `[I]`. Grade C: the workstation was shared (no quiet hold; other agents' work beside), a fast-moving
machine load moves single runs (off spread 16 %). Not a turn-time gain: the default client autosaves every 10 turns.

## 4. Overlap: our own 5038 `VP64_SPEED_SAVEBLK` (missed by the inventory)

Ticket 5038 (2026-11-24, [speedup-p0-shares.md](speedup-p0-shares.md) "Save serialization in blocks") built a superset
of G22 on the 0.1b pin: every plain value of the Map, Team and Player writes appended in place into a 256 KB block
(5.9 M values per M save), plain arrays in one write, 79 int-copy enums. Grade A on oldpc: the DLL's serialization
-55 % (M -31 ms, H -69 ms per save); 0730 ran the full run_d10 PASS. Its pin step was never done: the commits are only
in `C:/c5-64bit-work/5038/fork` and `perf/evidence/5038/fork-patches/`, on 1b87dd185, before the pin had
`CvBufferedWriteStream`. G22 covers only plain arrays and the plot team rows. Raised to the MC on 5640's thread
(#44701). The MC's answer (#44713): finish G22's checks here; a follow-up ticket forward-ports SAVEBLK onto the current pin
behind the same key, A/B against G22 on oldpc, the faster one ships and the other is dropped.

## 5. Traps met (2026-12-16) `[L]`

- `CL=/DVP64_MT_AI_C8` from Git Bash becomes a path (`C:/Program Files/Git/DVP64_MT_AI_C8`) and the PCH step fails in
  under a second; use `CL=-DVP64_MT_AI_C8` (25 s lost).
- `grep -iF` aborts (core dump, exit 134) in this Git Bash for any input; a privacy grep built on it reports "clean"
  without having run. Lower-case both sides with `tr` and use `grep -F` (`server/evidence/5640/privacy_5640.sh`).
- The server ends with `TerminateProcess`, so a DLL's static destructor never writes a test file there (5636 found it
  first): the counters file is rewritten after every save section instead (fork 1e6752573).
- `sed -i` in Git Bash rewrites a CRLF file with LF endings; restore CRLF before committing to the fork (the files have
  `eol=crlf`).
- The owner's first name is a prefix of the project's handle: a name grep over commit identities must leave the handle
  identity lines out first.

## 6. Not verified

- The client's autosave path through the proxy (only the server's own save was timed and compared).
- 43-civ and VP 5.4.8 saves; the lane count is irrelevant (single-threaded item).
- Multiplayer: the scope stays closed when `isGameMultiPlayer()` `[C]`; not run.

## 7. Scripts

`server/evidence/5640/`: `patch_c8.py` (the byte-level edits), `build_5640.sh` (fast, release-pgo), `slot_5640.sh`
(the two desk places: `lto`, `id`), `corpus_5640.sh` (prep, run, cmp), `d24_5640.sh` (5636's form), `privacy_5640.sh`.

## 8. SAVEBLK forward-ported against G22 (ticket 5646, 2026-12-16/18; finished)

impl-5646. Marks as above. **Result (2026-12-18, oldpc, grade A by the rule of 8.5): the pick is SAVEBLK**, fork `mt-ai-c8-saveblk` `78668c9a0`;
`mt-ai-c8` (G22 alone) is closed, its three commits are contained in SAVEBLK's branch (8.12).

- The time inside the save sections of the huge save falls from 86.6 to **53.3 ms per save with SAVEBLK (-33.3 ms, -38.5 %)** and from 82.7 to 57.4 ms
  with G22 (-25.2 ms, -30.5 %), each against the key-off arm of its own DLL. SAVEBLK against G22, both on: **-4.2 ms (95 % -5.7 .. -2.6), -7.2 %**.
- **In the whole save the two forms cannot be told apart** (about 553 ms each, stock 586 ms): either takes about 30 to 35 ms, 5 to 6 %, off it.
- **With the key off, the default, SAVEBLK's DLL is 3.9 ms per save slower than G22's** (+2.2 .. +5.6). The rule would have sent the pick to the
  MC had that been 4.16 ms. It missed by 0.25 ms, far less than the series can resolve (8.11).
- Saves are byte-identical key off and on (8 of 8 test saves, 8.8; all 68 runs of the series) and D24 passes.
- **It holds for builds whose training saves** (8.5): the pin's profile does not yet; ticket 5747 is about that.

The order of work, for a like series: 8.5 the rule, 8.6, 8.9 and 8.10 the builds, 8.8 identity, 8.11 the series, 8.12 what bringing it onto the pin needs.

### 8.1 The form `[C]`

Fork VoxPopuliTeam/VP64 branch **`mt-ai-c8-saveblk` `78668c9a0`** (pushed 2026-12-17; privacy check and fork_identity
clean) = `mt-ai-c8` `1e6752573` + one own commit. It keeps G22's define `VP64_MT_AI_C8`, its marker header, its key
`SaveWriteBlocks` and its Scope, and puts 5038's design **inside the pin's `CvBufferedWriteStream`** instead of 5038's
own 256 KB block:

- `VP64SaveBlocks::Sink` (FDataStream.h): a thread_local struct (stream, buffer, bytes in use, size) that
  `Scope` points at the section's buffer (`CvBufferedWriteStream::OpenSink`; only a stream in the machine's byte order)
  and restores on close.
- `FDataStream::operator<<(const T&)`: a value of a plain type (bool as 0 or 1, char, unsigned char, INT16, UINT16,
  INT32, UINT32, unsigned long, INT64, UINT64, float) on the thread's open section is copied into the buffer **when it
  fits whole**; otherwise the stock `Write`, whose `WriteIt` flushes first. So the target stream receives exactly
  the writes it receives with the key off (G22's flush rule, the property 5640's corpus compares by size hash). 5038's
  own block spilled at 256 KB and so changed the target writes; this form does not.
- The save visitor (CvSerialize.h) does the same through a sink reference cached at construction, and writes the 79
  int-copy enums as their int (5038's list, checked against this pin on 2026-12-16: 59 in the clean-room
  CvGameCoreDLLUtil stubs' `CV_INT_ENUM_SERIALIZATION`, 20 `WriteBasicEnum<int>` in CvGameCoreEnumSerialization.cpp; no
  other writer of them).
- G22's array blocks (`WriteScalarSpan`) and plot team rows stay: SAVEBLK as forward-ported here is G22 plus the
  in-place values and enums, so the A/B asks whether that extra is worth its code.
- Key off or multiplayer: the sink is never set; the off path pays a thread_local load and a compare per plain value
  (the A/B's arm `off` on this DLL against `g22off` on G22's measures that).
- `VP64_MT_AI_C8_COUNT` (test builds only) counts the in-place values (`puts N bytes N` in the counters file); every
  build of the branch writes `form saveblk-5646` there, which the job uses to check the arm's DLL.
- `#line` after every new block, linecheck55 OK on 10 files against `cd49e5a20`. One-TU compile checks without PCH
  (`server/evidence/5646/tu_check.py`, build.py's fast flags plus the defines, quietlock `--light`): CvGameCoreUtils.cpp
  rc 0 in 8 s and CvPlot.cpp rc 0 in 13 s, no warning in the new code `[L, 2026-12-16 22:04]`. No full build yet.

### 8.2 What is prepared and how to finish (all in `server/evidence/5646/`, run from the repository root)

1. Places: `bash server/evidence/5646/wait_5646.sh <deadline HH:MM>` polls desk_slots and runs `slot_5646.sh lto`
   (fast build with the counting define, release-pgo of `mt-ai-c8-saveblk`, release-pgo rebuild of `mt-ai-c8` for the
   G22 arm; profile `vp64-cd49e5a20` 175a9855) and then `slot_5646.sh id` as the GAP (5640's 8-save corpus off vs on
   with `form`, target-write and size-hash checks; one counting run; D24 tiny + standard key on vs the i0 twin
   `115de941`; a 4-run local smoke of the oldpc job). Fork clone
   `C:/c5-64bit-work/5646-fork` (handle identity set), G22 worktree `C:/c5-64bit-work/5646-g22`, outputs
   `C:/c5-64bit-work/5646-run`. The scripts read desk_slots with `--account B` (`C5_ACCOUNT` overrides).
   **Inputs moved (2026-12-17 22:3x `[L]`)**: `C:/c5-64bit-work/0986/` (the pin server bin and two corpus saves) and
   `C:/c5-64bit-work/5636/x86/` (the twin) no longer exist. Own copies, checked by SHA-256 against 5632's recorded
   inputs: `C:/c5-64bit-work/5646-run/inputs/pinbin/` (server.exe `ee255619`, CvGameDatabase_x64 `0e2592b9`,
   CvLocalization_x64 `946173c3`, lua51_x64 `30724d6d`, from `C:/c5-64bit-work/5632/d24ws/layout/bin`),
   `.../inputs/x86/` (`115de941`, from `C:/c5-64bit-work/5632/in/x86`), `.../inputs/saves/` (H551-T200 and
   AUTO-POST-0300-55D); the huge T350 save and HI-0771-LC21B55-T200 from `F:/c5-64bit-work/0771/saves/` (hashes as in
   `corpus_5646.sh`). Any other epic 5628 child that still names `0986/arms/pin/bin` (5632's `mtai_id.py`, 5640's and
   5636's scripts) finds it missing.
2. oldpc (TB grant from MC-B): `tb5646.py arms g22|sb --dll ...`, `tb5646.py inputs g22 sb --save
   F:/c5-64bit-work/0771/saves/VP55-HUGE_0350-B.Civ5Save`, commit and push, then `bash server/evidence/5646/oldpc_go.sh
   <grant> "5646 SAVEBLK vs G22" 60 -- --rounds 16` (memprobe, tb status, RTSS, VNC ESTABLISHED check, submit
   `--quiet`). `job5646.py`: arms off (SAVEBLK DLL, key unset), g22off (G22 DLL, key unset), g22, sb; per run one
   server load of the huge save (turn 350), a save at the start and one at the end with no turn played; metric
   scope_seconds / 2 of the counters file per save; bodies hashed, identity per DLL over all runs. 1 warm-up + 12 rounds,
   order rotated (16 rounds since 2026-12-18, 8.5). `analyze_5646.py job5646.json --windows quiet/windows.tsv` gives per-arm statistics and paired differences.
3. Decision rule (the ticket): the faster of G22 and SAVEBLK by a margin outside the 95 % interval of their paired
   difference ships under the key; otherwise G22 (the simpler). The loser's branch is closed here with the reason.

### 8.3 Not verified

See 8.13 (2026-12-18; until then this said that nothing was measured).

### 8.4 Offline review of the form (2026-12-17 22:2x EST, `[C]` by reading `78668c9a0` at the pin)

- Flush rule equal to stock: `CvBufferedWriteStream::WriteIt` flushes when `m_uiUsed + byteCount > 64 KB`
  (CvGameCoreUtils.cpp); the sink's `PutBytes` declines on the same `n + sizeof(T) > uiSize`, so a value that would
  fill the buffer exactly is appended in both forms and the target writes are the same sequence.
- Each `Plain` type's stock `FDataStream::Write` is one `WriteIt` of `sizeof(T)` bytes (the clean-room stubs,
  `tools/x64-dll/closedlib-stubs/FireWorks/fw_datastream.cpp`; bool as one byte 0 or 1); the byte swap there only runs
  for a stream not in the machine's order, and `OpenSink` sets no sink for such a stream.
- The sink holds `&m_uiUsed`, so `Flush()` (which zeroes it) and the in-place appends see one count. The Scope is built
  after the stream and destroyed before it in `CvDllMap/CvDllTeam/CvDllPlayer::Write`, and `Flush()` runs with the Scope
  open, so the sink never outlives its buffer. A write to any other stream inside the section (`k.pStream != this`)
  takes the stock path.
- A miss in the visitor calls `s << value`, which tries the sink once more before `Write`: a second compare on the
  flush path only, never a double write.

### 8.5 Before the desk places (2026-12-18 06:53-07:02 EST)

- **The base stays `cd49e5a20` (the 0.1b9d pin) for both arms** `[C, git diff, 2026-12-18]`, although the x64 pin moved to
  `5e3ed4743` (beta 10's batch 2, 5652) the same night. The eight commits between the two pins change six files
  (CvGlobals.cpp, CvPlayerAI.cpp, CvTacticalAI.cpp/.h, VP64SpeedP3.h, VP64SpeedVerify.h), none of the twelve that
  SAVEBLK and G22 change, and no line that reads or writes a save. `git merge-tree` of `5e3ed4743` and `78668c9a0` is
  clean. Both arms share one base, one profile (`vp64-cd49e5a20` 175a9855) and one server bin, and D24's twin
  `115de941` belongs to that base; a rebase would change all three and say nothing more about which form is faster. The winner is built
  once on the pin it is taken into, with that pin's retrained profile, by the ticket that takes it.
- The profile was trained without either form. (Corrected 2026-12-18 07:16; replaces "both arms have the same handicap `[I]`",
  which is wrong: 8.6.)
- **Inputs of 8.2 checked by hash, 2026-12-18 07:00:** all there except `C:/c5-64bit-work/5423/in/bin`, from which
  `tb5646.py` took the server bin (cleaned away). It now takes the same four files (equal hashes) from `5646-run/inputs/pinbin`.
- **Scripts changed:** `wait_5646.sh` needs a deadline and refuses a past one (its default was 07:00), and only ends
  between two places; `slot_5646.sh` checks the profile and the DLLs before its START (a failure there left a START
  open), posts PAUSED before the END of a stand-down, and runs corpus, counting run and D24 (`--jobs 3`) side by side, the
  smoke only after all three pass; `oldpc_go.sh` pushes without `-u`. linecheck55 OK (10 files), privacy clean.

**The rule of the oldpc series, fixed before its first result (2026-12-18 07:02 EST).** `analyze_5646.py` applies it;
`test_analyze_5646.py` 8/8 on made-up series.

- **Metric:** `scope_seconds` / 2, the time inside the Map, Team and Player save sections per save, huge save turn 350.
  One value per run (a run is one server process and two saves). Every other number is described, not tested.
- **Series:** one quiet job, arms off, g22off, g22, sb, 1 warm-up round and 16 timed rounds, the order rotated per round; one
  run at a time. Comparisons are paired by round, 95 % t interval.
- **Pick:** SAVEBLK if SAVEBLK - G22 (both on) lies below 0 with its whole interval and SAVEBLK is below its own off arm
  with its whole interval. Otherwise G22, the simpler form, if G22 is below its own off arm with its whole interval. Otherwise
  neither. If the SAVEBLK DLL with the key **off** is slower than the G22 DLL with the key off (whole interval above 0) by at
  least as much as SAVEBLK wins with the key on, the pick goes to the MC, since the key is off by default.
- **Foreign load**, from the job's `quiet/windows.tsv` (about 30 s each): a round is marked when one of its runs overlaps a
  window more than 0.15 core above the lower quartile of the job's windows. On oldpc's five headless jobs of 2026-12-16 and 12-18 (5630, 5637, 5639) 0 to 20 % of the
  windows were that high `[L]`. Nothing is left out of the main result; a second line leaves the marked rounds out.
- **Grade A** only if both lines give the same pick with at least 6 rounds each, the arms' mean foreign loads lie within 0.1 core of
  each other, every run is covered by a window, and the lower quartile is at most 0.3 core. Else grade B, said so.
- **Not sound, no judgement:** a run that fails, a body that differs inside one DLL, or a series that does not end.
- **The DLLs of the series (changed 2026-12-18 07:27 EST on MC-B's #47439, before the second LTO and before any timing).** Both forms are
  built release-pgo on the pin's profile plus two training runs of their own pgo-instr build, the same for both: the
  huge save loaded and written twice (after the load and at the end), no turn, once with the key off and once on. So neither the
  stock path nor a form's blocks are compiled as never run. Reason: the question is which form ships, and it ships with a profile whose
  training saves, if ticket 5747 (a training window that writes a save) holds. The plan of 07:16, a training run that only
  loads, would have answered for builds nobody gets; it was dropped before anything was built or timed with it.
- **The result holds for builds whose training saves.** If 5747's window is not taken, the choice has to be looked at again.
- **Stock is the key-off arm of the same DLL** (off for SAVEBLK, g22off for G22), trained the same way, so the gain against stock is not
  overstated by the training. It is stock's write path behind the form's closed switch, not the pin's own DLL.
- **A DLL is used only if** at most 10 of its functions stay unmatched, and WriteIt, `VP64SaveBlocks::Write`, WritePlotTeamRows and the
  save visitor have counts (corrected 07:42, before any timing: it said WriteScalarSpan, 8.9) (`match_5646.sh`, `savecold_5646.py --want counts`); the figures of both arms are printed in 8.6.
- **No second series** because of the size, the sign or the significance of the result. A repeat after an unsound series is
  judged alone, never pooled.

### 8.6 The LTO place, and why the first pair of DLLs is not timed (2026-12-18 07:02-07:16 EST)

Built, all rc 0 `[L]` (LTO START #47358, 699 s): SAVEBLK `78668c9a0` fast with the counting define `220a5cb2` (78 s) and
release-pgo `31170c21` (319 s); G22 `1e6752573` release-pgo `fb5b87fd` (300 s; not 5640's `a01096ca`: a rebuild
of the same commit).

- **The pin's profile knows no saving** `[C, savecold_5646.py: llvm-profdata's block counts, functions sorted by name]`: all
  421 save-side functions (save visitor, buffered stream, `FDataStream` `<<`, `SerializeFrom*`) are at 0, while 314 of the
  411 load-side ones have counts. The same in the profile of today's pin `5e3ed4743` (489e012d). The training games load
  saves and never write one. So clang treats the save code of every release-pgo build as cold code `[I]`.
- **The two forms differ in how many functions lose their match** `[C, build-summary.json, compile.log]`: SAVEBLK 449 of 30,175
  (over the 1 % retrain rule), 424 of them on the save side; G22 55, of them 50. SAVEBLK puts code into every value written, so
  its save functions change shape. Without a match they are compiled as if no profile existed, not as cold code `[I]`. A timing
  of these two DLLs would mix that with the form, in an unknown direction that may favour SAVEBLK, and the next
  training would remove it: its records for save code would be zeros again.
- **So the oldpc series uses a second pair** (asked #47389; MC-B's yes #47399; its training changed by #47439 after impl-5747's
  #47437): per form a pgo-instr build, two short runs that save, their records merged into 175a9855, and the release-pgo
  build again (`slot_5646.sh match`, `match_5646.sh`). 8.5 has the reason and the conditions.
- **The simpler form is G22**, said before the series: it ships if the two differ by less than the rule can show. SAVEBLK contains
  all of G22 and adds one commit on it (5 files, +230 lines), with a test in every plain value written, also with the key off, and
  a list of 79 enums that must follow every change of the enum writers. G22 touches arrays and plot rows only.
- **For any other A/B on a pin's profile:** read `pgo_retrain.unmatched` of both arms' `build-summary.json` before timing;
  arms far apart there are not comparable.

### 8.7 What a training window that writes a save needs (now ticket 5747; not tested here)

- **Why before either form ships** (MC-B #47399): with real counts the save code would no longer be compiled as cold. That may shorten saves with no
  code change, and may shrink or turn the difference between off, G22 and SAVEBLK `[I]`. Measure it on the pin as it is first.
- **Cold today** `[C]`: the 421 save-side functions above, in both profiles read (175a9855, 489e012d). List them with
  `savecold_5646.py`'s `SAVE` pattern. zlib and the server's header code are in `server.exe`, not in the DLL's profile.
- **The window:** VP 5.5 trains on G (huge, 350-355), L (200-210) and S (new Standard game, 0-50), `tools/x64-dll/pgo/runs.py`. Two
  ways: (a) `--save-out end` on G, one save after its last turn; or (b) a fourth window that loads the huge save, writes it at once and
  plays no turn. (b) is recommended: the other windows' runs stay as they are, and it can be left out to compare.
- **Cost:** (b) is one more instrumented run. The uninstrumented form of it took 7 s on the workstation (5640's corpus, load, two
  saves and one end) `[L]`; instrumented about twice that `[I]`. The whole training took 83 s for 5652. G, L and S cost nothing more.
- **To check:** one save writes millions of values, yet the profile's highest count is 1.19 billion, so the save code may
  come out neither hot nor cold `[I]`; read the counts with `savecold_5646.py` (its exit 1 is then the wanted answer). Turn
  times must not get worse: the turn loop's functions keep their counts, but inlining budgets are shared `[I]`. D24 as at every pin.

### 8.8 The GAP place: identity, counts, D24 (2026-12-18 07:26-07:34 EST, START #47444) `[L]`

Workstation, headless, SAVEBLK release-pgo `31170c21` (first pair, not timed), all rc 0; evidence in `server/evidence/5646/`.

- **Save corpus: byte identical, 8 of 8** (`corpus-cmp.txt`): body, pregame and `.Civ5Save` of the save at the start and after one turn, key off
  against on; the writes passed to the server's stream are equal in number and size order, and equal to 5640's G22 figures of 2026-12-16 for all
  eight saves.
- **The extra of SAVEBLK** (`count-on.txt`, fast counting DLL `220a5cb2`, two saves of the huge game): 6,828,095 single values, 18.1 MB,
  appended in place, beside G22's blocks (284,560 blocks of 8.29 M values, 32.1 MB) and 20,480 plots' team rows.
- **D24 PASS** (`d24-on-report.txt`, tiny and standard, `--allow-subset --jobs 3`, key on against the i0 twin `115de941`): 453 s; 2,580 Scopes open
  in its 20 server runs, none refused.
- **The oldpc job's code runs** (`job-smoke.txt`, one round on the workstation, 4 to 6 s a run). Its times are no result: wrong pair, shared machine, one run.

### 8.9 The second LTO place, first try: stopped by my own check (2026-12-18 07:34-07:40 EST, START #47464) `[L]`

- SAVEBLK pgo-instr `a95536c7` rc 0 in 299 s. Both training runs: bodies and target writes equal, key off and on (1,270 writes, 73,014,910 B = twice
  8.8's start body, since no turn is played).
- The merged profile: 554 of 673 save-side functions have counts (421 and 0 before), WriteIt 29.3 M (hot: the limit is 99,532), the
  load side as before.
- **Stopped at step 4, after 1 of 4 links:** the check wanted a count on `WriteScalarSpan`. The compiler inlines it into its one
  caller, `VP64SaveBlocks::Write`, before it adds the counters, so its own record stays 0. The caller has 284,604 calls, exactly the
  blocks the key-on run counted. The training was right and the check named the wrong function. Corrected; the finished link and
  runs are kept, 3 links are left (about 16 min).

### 8.10 The second pair of DLLs, finished (2026-12-18 09:21-09:36 EST, LTO START #47591) `[L]`

Evidence `match-figures.txt`, `builds.txt`, `cold-functions.txt` in `server/evidence/5646/`. Three links, 15 min, all rc 0; both arms passed every check of 8.5.

| | SAVEBLK `78668c9a0` | G22 `1e6752573` |
|---|---|---|
| pgo-instr build | `a95536c7` (07:34, 299 s) | `e1f71076` (286 s) |
| merged profile | `bb9da6a3` | `1f13024c` |
| **release-pgo DLL of the series** | **`8ccde3b2`** (299 s) | **`b5ad8d65`** (285 s) |
| functions without a match | **0** of 30,633 (first pair 449) | **0** of 30,258 (first pair 55) |
| save-side functions, with a count | 673, 554 | 459, 353 |
| below the cold limit (10), of them at 0 | 179, 119 | 138, 106 |
| WriteIt, highest block count (hot from 99,532 / 101,074) | 29,331,346 | 36,158,374 |
| `VP64SaveBlocks::Write` / WritePlotTeamRows | 284,944 / 20,776 | 284,944 / 20,776 |
| save visitor, highest | 1,310,720 | 1,310,720 |

- The two trainings are alike: per arm key off and on give equal bodies and target writes (1,270 writes, 73,014,910 B), and both arms' key-on runs
  counted the same blocks (284,604), values (8,294,326) and plot rows. WriteIt runs 6.83 M times less often in SAVEBLK's training:
  the values it appends in place (8.8).
- **The save functions that stay cold** are the ones the huge save has little or nothing for, or that only the Game section or replays use: replay, league,
  votes, contracts, trade connections, requests, single-object `<<` wrappers of containers that are written elsewhere, plus the stream's unused virtuals
  (`cold-functions.txt`, all by name `[C]`; the reason read from the names `[I]`). `OpenSink` and WriteScalarSpan stand there at 0 although they ran: inlined
  into their callers before the counters go in (8.9; for OpenSink `[I]`).

### 8.11 The series on oldpc (2026-12-18 10:17-10:21 EST) `[L]`

TB_GRANT #47472, START #47657; job 20261218-101512-bef6, rc 0, `job5646.py` at `42a945cd7`, quiet, alone; inputs equal to `inputs.json` by SHA-256 on oldpc
before the first run; Intel Family 6 Model 94, 8 logical processors, 23.2 GB free commit at the start and the end. 1 warm-up and 16 timed rounds, 68 runs of about 4 s, all ok, bodies
equal in every run of a DLL and equal to those of the workstation's training runs (8.10). Every value: `server/evidence/5646/oldpc/` (`job5646.json`, `analysis.txt`,
`rounds.txt`, `windows.tsv`).

**The metric: ms per save inside the Map, Team and Player sections**, huge save turn 350, n 16 per arm:

| arm | DLL | key | mean | sd | median | min | max | 95 % interval |
|---|---|---|---|---|---|---|---|---|
| off | SAVEBLK `8ccde3b2` | off | 86.589 | 2.487 | 85.828 | 83.928 | 92.457 | 85.263 .. 87.914 |
| g22off | G22 `b5ad8d65` | off | 82.679 | 1.794 | 82.030 | 81.013 | 87.876 | 81.723 .. 83.635 |
| g22 | G22 | on | 57.442 | 1.707 | 56.909 | 55.219 | 62.249 | 56.533 .. 58.352 |
| sb | SAVEBLK | on | 53.282 | 1.857 | 52.572 | 51.398 | 58.280 | 52.293 .. 54.272 |

| paired by round, n 16 | mean, ms | 95 % interval | |
|---|---|---|---|
| J1 G22, on - off | -25.236 | -26.714 .. -23.758 | -30.5 % |
| J2 SAVEBLK, on - off | -33.306 | -34.473 .. -32.139 | -38.5 % |
| **J3 SAVEBLK - G22, both on** | **-4.160** | **-5.723 .. -2.597** | -7.2 %; below 0 in 14 of 16 rounds; detectable 2.2 |
| J4 SAVEBLK's DLL - G22's, both off | +3.910 | +2.197 .. +5.622 | +4.7 %; above 0 in 15 of 16 rounds; detectable 2.4 |

**The other numbers, described and not judged** (the server's own clock, whole ms):

| arm | save at start, mean (95 %) | final save, mean (95 %) | run, s |
|---|---|---|---|
| off | 585.9 (580.4 .. 591.5) | 589.1 (579.5 .. 598.6) | 3.854 |
| g22off | 583.5 (575.2 .. 591.8) | 579.6 (575.1 .. 584.0) | 3.896 |
| g22 | 556.3 (551.7 .. 560.9) | 553.2 (549.2 .. 557.1) | 3.793 |
| sb | 552.5 (548.8 .. 556.2) | 553.7 (549.5 .. 557.9) | 3.810 |

SAVEBLK - G22 in the whole save: -3.8 ms (-10.4 .. +2.8) at the start, +0.5 (-5.8 .. +6.8) at the end: no difference shown. SAVEBLK on - off: -33.4 and -35.4 ms, both significant, as
large as in the sections, so nothing is lost elsewhere in the save.

**Judged by 8.5, unchanged since before the first run:** J3 and J2 lie below 0 with their whole intervals, so the pick is SAVEBLK. The
clause for the key's cost: J4's interval lies above 0, and its mean 3.910 is below J3's 4.160, so the pick does not go to the MC by the rule. **Grade A**: no
round marked (no window above 0.36 core), so both lines are the same; mean foreign load per arm 0.219 to 0.259 core (spread 0.040, limit 0.1); 64 of 64 runs covered; lower
quartile 0.21 (limit 0.3). The load was oldpc's virus scanner for the most part.

**How close that last clause was** (computed after the judgement, `extra_5646.py`, decides nothing): gain minus cost, paired by round, is 0.25 ms with a 95 % interval of -2.4 to +2.9. So the series
proves that SAVEBLK is faster with the key on and slower with it off; it does not prove that the one is larger than the other. For a product with
the key off by default, SAVEBLK's DLL is the slower of the two, by about 4 ms in the save sections (in the whole save, 585 ms:
slower by 2.4 ms at the start and 9.5 at the end, both intervals reaching over 0, so not proven there). SAVEBLK is the better form where the key is on.

**Why the numbers moved.** Calls of the stream's `WriteIt` per save, counted in the training runs (`writeit-counts.txt`) `[L]`: key off 14.31 M in both DLLs, G22 on 3.77 M, SAVEBLK on
0.35 M. Stock sends every value through a virtual `Write` and `WriteIt` with its own size check and copy.
- J1: G22 takes 10.55 M of these calls away (4.15 M array values in 142,302 blocks, the rest the plots' team rows): 25.2 ms, 2.4 ns a call `[I]`.
- J3: SAVEBLK takes the 3.41 M single values away too (8.8), 1.2 ns each `[I]`. That is less per value than in J1, because SAVEBLK still tests and copies each one by itself.
- J4: with the key off SAVEBLK's code tests the thread's section pointer at every plain value, 14.3 M per save: 3.9 ms is 0.27 ns each `[I]`.
- 5038 measured -69 ms (-55 %) on oldpc for the same idea in November. Less is left to gain now: the pin has had `CvBufferedWriteStream` since, and this stock arm's training saves `[I]`.

**Limits.** One save (huge, 350 turns), one machine, headless server, no client. The arms follow each other in the same cyclic order in every round (off, g22off, g22, sb, the start rotated), so each has its
place in the round balanced, but mostly the same arm before it. J3 and J4 compare two builds, one of each form: what another code layout does to the time is in them and not in their
intervals; J1 and J2 compare a DLL with itself. The stock arms are stock's write path behind a closed switch in trained builds; the pin's own DLL was not in the series.

### 8.12 Bringing SAVEBLK onto the pin: what a later ticket needs

1. **After ticket 5747**, or together with it. If its training window is not taken, the choice has to be looked at again (8.5).
2. **Take** `cd49e5a20..78668c9a0` (4 commits: `94a6af57d`, `d5bac0b7b` by OberjarlMagnus, kept as theirs; `1e6752573`, `78668c9a0` ours), 12 files, +705 lines. Their merge with today's pin
   `5e3ed4743` is clean `[C, git merge-tree, 2026-12-18 about 08:50]`; the layer (D429) is the MC's. Nothing has been pushed to the fork since 2026-12-17.
3. **The define** comes by itself: `tools/x64-dll/build.py` sets `VP64_MT_AI_C8` when the source has `VP64MtAiC8.h` (its list at line 725).
4. **The key** `[Performance] SaveWriteBlocks` exists since ticket 5645 (2026-12-23, id 70; the server sets `VP64_SAVE_WRITE_BLOCKS` from it before it loads the DLL, a variable already set wins). Off by default was the rule for this epic (D255, D420).
   **Open for the MC:** shipped off, SAVEBLK is the slower form by about 4 ms per save; it pays only where the key is on. Either the key is on by default (the owner's word) once D24 and the
   corpus have passed on the pin, or the key-off test goes away (one test per section instead of one per value), or the item stays out of the build.
   **The third way is written and has passed: section 9 (ticket 5758, 2026-12-18/19), fork `ea024e075` on top of `78668c9a0`, replaces SAVEBLK** (9.9, grade A). Item 2 then reads `cd49e5a20..ea024e075` (5 commits); items 3 and 6 stay as they are. Shipped off it costs about 1.5 ms per huge
   save against the pin (SAVEBLK about 3.8), on it saves about 30 ms of 570. So the item can stay in the build with the key off; on by default is the owner's word. *(Corrected 2026-12-19; "if its series passes" before.)*
5. **Check the enum list again**: (with section 9's form only the 7 enums of a plot are left, and `CvSerialize.h` is the pin's) SAVEBLK writes 79 enums as plain ints (8.1). A new or changed enum writer in upstream's CvGameCoreEnumSerialization.cpp or the stubs must be compared with the list in
   `CvSerialize.h`; the corpus catches a wrong one only if a save holds such a value.
6. **Build** release-pgo with that pin's retrained profile, and read `savecold_5646.py <profile> <build> --want counts` and `match_line_5646.py`: at most 10 functions unmatched. A profile trained before the
   port leaves about 449 without a match (8.6).
7. **Prove** on that build: `corpus_5646.sh` (8 saves, byte identity), D24 tiny and standard with the key on (`d24_5646.sh on`), the 43-civ build (not done here), and one live autosave through the client.
   These scripts name this ticket's folders and the twin `115de941`; change them to the new pin's. No new oldpc series is needed unless 5747 or the pin changes the save path.
8. **Files kept** until then: fork clone `C:/c5-64bit-work/5646-fork`, `C:/c5-64bit-work/5646-run/` (`match/` both DLLs, profiles and training records; `inputs/`; `oldpc/`).

### 8.13 Not verified

- The whole-save difference between the forms, and whether SAVEBLK's gain outweighs its key-off cost (8.11).
- Corpus and D24 ran on the first SAVEBLK build (`31170c21`); the timed one (`8ccde3b2`) is the same source with another profile, and only its huge-save bodies were compared (equal).
- A build with the pin's own training: there the save code is cold and unmatched (8.6); nothing was timed there.
- Other saves than the huge one for time (identity: eight), VP 5.4.8, the 43-civ build, the client's autosave path, multiplayer (the scope stays closed there `[C]`).
- The per-value figures of 8.11 are divisions, not a profile.

## 9. The key once per save section (ticket 5758, 2026-12-18/19; proven equal, timed on oldpc: PASS, 9.9)

impl-5758. Marks as above. The question left by 8.11: SAVEBLK's DLL is 3.9 ms per huge save slower than G22's when the key is off, and off is the default.

### 9.1 Where the values come from `[C, counts of 5646's key-off training run of G22's DLL, two saves; read with llvm-profdata]`

A section's values reach the buffer by three ways: the save visitor (`visitor(x)`, one per object, 118 places that all read `CvStreamSaveVisitor serialVisitor(kStream);
Serialize(*this, serialVisitor);`), the containers' stream operators (arrays, spans, vectors, pairs, maps), and single `<<` in free operators. The first two end in `FDataStream::operator<<(const T&)`, then
`Write(T)`, then the virtual `WriteIt`. SAVEBLK tested the thread's section at the first step of all three, also for the 14.3 M values that a key-off save writes.

Most of SAVEBLK's extra 3.41 M single values per save come from few places: the replay entries of the players (335,713 entries of two ints, one free operator in `CvPlayer.cpp`), `vector<bool>` (613,848 bytes), the
plots (10,240, about 60 single values each) and arrays of bools in teams, players, techs and policies.

### 9.2 Designs compared on paper

| design | off path | on path | places to carry at each rebuild (D429) |
|---|---|---|---|
| S: two stream classes, the fast one with its own `WriteIt` | the pin's, no test | keeps `Write` and a virtual `WriteIt` per value, the cost SAVEBLK removed: about G22's time `[I]` | fewest |
| T: the section's writer as template parameter through every serializer | the pin's, no test | best | every `Write(FDataStream&)`, every container operator, every explicit use: hundreds; not carryable |
| V: a second visitor type at all 118 places | one test per object | SAVEBLK's, without the containers' values | 118 changed places |
| **B (taken): arrays as blocks, a second visitor type for plots only** | the pin's per value; one test per array (G22 has it) and one per plot (G22 has it too) | runs of bools and replay entries become blocks, cheaper than SAVEBLK's one by one; plots in place | `CvPlot.cpp` (include, `write`), `CvPlayer.cpp` (one operator), G22's own blocks in `FDataStream.h` and `FStlContainerSerialization.h`; `CvSerialize.h` is the pin's again, the list of 79 enums is gone (7 enums of a plot remain) |

The form: fork branch `mt-ai-c8-section` (local clone, not pushed), one own commit on `78668c9a0`; new file `VP64MtAiC8Visitor.h` (`CvBlockSaveVisitor`). The key is read by the `Scope` once per section, as before.
"The writer chosen once per section" is meant this way: no value is tested any more; what remains is G22's question "is this stream the open section?" once per array and once per plot.

**How near the off path is to the pin's** `[C, codecmp_5758.py on objects of the no-LTO build, CvPlot.cpp and CvPlayer.cpp, 2026-12-18 10:55 EST]`: with the per-value test gone, every function of the two files
has G22's machine code, bytes and relocation targets, except the six that were edited or call an edited one. `CvPlayer::Serialize` (key-off visitor) is 23,981 B at the pin, 15,933 B in G22, **56,384 B in SAVEBLK** and 13,501 B
in the new form; `CvPlot::Serialize` 2,400, 2,560, **8,288** and 2,288 B, and the new plot visitor adds 4,176 B that only run with the key on.

### 9.3 The rule of the oldpc series, fixed before its first run (2026-12-18 10:58 EST)

- **Metric:** 8.5's, `scope_seconds` / 2 in ms per save, huge save turn 350, one value per run. Everything else is described, not judged.
- **Arms (5):** `g22off` and `sboff`, `sb` (5646's kept DLLs `b5ad8d65` and `8ccde3b2`, checked by SHA-256), `newoff` and `new` (the new form, built and trained as 8.5 says, on the same base `cd49e5a20`, profile and server).
- **Series:** one quiet oldpc job, 2 warm-up and **40 timed rounds**, each round every arm once. The order is a Williams design (10 sequences, four times), so that every arm follows every other
  equally often (8.11 named the fixed neighbour as a limit). Differences are paired by round.
- **E, "off costs nothing": the 90 % t interval of newoff - g22off lies whole inside -2.0 .. +2.0 ms** (two one-sided tests at 5 %). Reason for 2.0: about half of the 3.9 ms this ticket is about, 2.4 % of the
  sections' time and 0.34 % of a whole save (585 ms), below what 8.11 could see in the whole save at all (6 to 10 ms). An absent significance alone does not pass.
- **N, "on as fast as 5646's SAVEBLK": the upper end of the same interval of new - sb lies below +1.5 ms** (one-sided 5 %). Reason for 1.5: 4.5 % of SAVEBLK's gain of 33.3 ms, and it keeps well over half of the 4.2 ms that
  SAVEBLK won over G22. Faster is allowed; whether it is faster is said from the two-sided 95 % interval.
- **P, the control:** sboff - g22off must lie above 0 with its whole 95 % interval. If the series cannot see the known 3.9 ms, E means nothing and the series is not sound.
- **Verdict:** PASS if E, N and P hold. E fails with the interval reaching past +2.0: "not shown to be free"; with the whole interval above +2.0: "costs", a negative result. The same words for N.
- **Why 40 rounds:** resampling 5646's 16 rounds (sd of the paired differences 3.2 and 2.9 ms) gives E a 97 % chance when the true difference is 0, 90 % at 0.5 ms, 64 % at 1.0; N 94 % and 67 %.
- **Foreign load, grade A, soundness, no second series:** as 8.5, word for word (both lines must give the same verdict). New runs are judged alone, never pooled with 5646's.
- **A DLL is used only if** at most 10 of its functions stay unmatched and the save path has counts (8.5; WriteIt, `VP64SaveBlocks::Write`, WritePlotTeamRows, a stock and a block visitor function).
- **What it cannot say:** E and N compare different builds, so what another code layout does to the time is in them. The machine-code comparison of 9.2 stands beside E for that reason.
- **Profile:** as 8.5, the pin's profile plus two saving runs of the form itself. If ticket 5747's training is taken, the shipped profile is of this kind; if not, the save code stays cold and neither E nor N is shown.

### 9.4 The load rule after 5664's traps (2026-12-18 22:10 EST, before any DLL of this series was built or timed)

On MC-B's word (ticket 5758's thread, 22:0x EST). 9.3's bounds E, N and P, the arms, rounds and intervals do not change. Taken over from [mt-ai-c10.md](mt-ai-c10.md) 5.2.3 and 5793's design (queue #49171, 5.3.4):

- **False alarm of long windows.** In a window of more than 45 s the CPU that Windows books to no process does not count as foreign load (5664: 3.7 of 4.05 cores in a window of 132 s across a game's end). In a window of at most 45 s it counts, as before;
  that is stricter than 5793's rule, which drops it also when a game ended in the window: here a server process ends about every 4 s, in every window and in every arm alike. Long windows are listed by name.
- **Blind and whole.** `analyze_5758.py --load-only` says from the windows and the runs' clock times alone which rounds are OUT; its output is kept beside the data and is written before any time of an arm is read. A round goes OUT whole, with all five arms, never a single run.
- **Two verdicts**, all rounds and rounds IN. If their words differ (PASS, NOT PASS with its letters, NOT SOUND), the verdict is **OPEN**. (9.3, through 8.5, had grade B for that case.) Other numbers with the same word are not a difference.
- **One job.** 5793's other point, running an OUT job again, has no place here: the series is one job, and no second series follows (8.5).

### 9.5 First place: code, bytes and counts (GAP 2026-12-18 22:08-22:25 EST, START #49194; nothing timed) `[L]`

x64 builds without LTO of the new form `ea024e075`, G22 `1e6752573`, the pin `cd49e5a20`, and a counting build (the form plus counters, branch `count-5758-ea`, never carried).

- **Off path, whole DLL** (`codecmp_5758.py`, machine code and relocation targets per function): against G22 48,013 functions are the same and 32 differ; against the pin 47,887 are the same and 107 differ. All that differ write arrays, plots, replay entries or the sections, or hold the version text.
- **Bytes:** key off and on equal, start and end body of the huge save; 1,270 writes to the target stream, the same sizes.
- **Single values per save, huge save** (calls of `WriteIt`): key off 14.23 M; key on 1.35 M, of which 0.15 M are the blocks themselves; 12.9 M values went as blocks or in place. SAVEBLK left 0.35 M. The rest are units 0.29 M, weighted vectors 0.19 M, cities 0.18 M, what a plot's
  containers write 0.11 M, vector counts 0.09 M, the tactical AI 0.08 M (sampled, every 61st call, `samples_5758.py`).
- **What the new blocks held** (key on, all 8 corpus saves): `VP55-HUGE_0350-B` has all 7 plot enums, 0.92 M bools (25,308 of them true) and 0.67 M replay values per save; `H551-T200` all but great works; `HI-0766-BASIC55-T0` hardly any replay values (63).

**Units, weighted vectors and counts left as they are** (a further commit, `ef9f9364e`, branch `mt-ai-c8-section-more`: the block visitor for `CvUnit`, the pairs of `CvWeightedVector` as a block, a vector's count in place). It compiles and was never run. MC-B's condition
(#49220): it stays only if it saves about 5 ms a save, as it adds `CvUnit.cpp` and `CvWeightedVector.h` to what is carried at each rebuild. It cannot: it moves 0.57 M values. With the key off a value costs 82.7 ms / 14.23 M = 5.8 ns, the reading of the game's data included, so 0.57 M values are worth at most **3.3 ms** `[I]`.
The likely gain is about 1 ms `[I]`: SAVEBLK moved 3.41 M values for 4.16 ms, 1.2 ns each (8.11). So `ea024e075` is the form that is built and timed.

**The trees come from a clone of VP64 from GitHub** since 22:46 EST (`C:/c5-64bit-work/5758/vp64`; runbook section 0, 5719): the first clone took objects from the owner's. All trees have the same hashes as before.

### 9.6 A sixth arm: the pin itself (2026-12-18 23:35 EST, on MC-B's word, before any release-pgo build of this ticket and before any timing)

5638's LTO log showed four functions that lost their PGO profile through hooks, in its key-off arm too. So 9.3 alone would say what the key off costs against G22's DLL, not against what a player has today. Added:

- **Arm `pinoff`:** the pin `cd49e5a20` with nothing but the sections' clock (branch `pin-timer-5758`, `419225480`: one `Scope` in `CvDllMap.cpp`, `CvDllPlayer.cpp` and `CvDllTeam.cpp`; a test build, never shipped), because the pin's own code has no clock and the server's whole save phase shows only differences of 6 to 10 ms (8.11).
  It is built as the other arms are: the pin's profile plus two saving runs of its own pgo-instr build. **Not the released DLL `3a027f87`** (kept): its training never saved, so its save code is compiled as never run, and the form would look better than it is.
- **Z, what a player pays with the key off:** newoff - pinoff. FREE when the 90 % interval lies inside -2.0 .. +2.0 ms (9.3's bound E); COSTS when the 95 % interval lies above 0 and it is not FREE; FASTER when it lies below 0; else OPEN. It is a number of its own: PASS and NOT PASS of 9.3 do not depend on it. Where the words of the two lines of 9.4 differ, it is OPEN.
- **Order and rounds:** six arms need 6 sequences for a Williams design: 2 warm-up and **42** timed rounds (9.3 said 40), 264 runs, about 19 min. Every arm follows every other 7 times in the timed rounds and stands 7 times in each place.
- **Profiles that no longer fit** are listed by name from the build logs (`stale_5758.py`), twice: for the DLLs of the series (own training, at most 10 allowed) and for the form compiled on the pin's shipped profile without a new training (no link). The second list is what a pin change without retraining would lose. The pin's own log has none (0 of 30,175).

### 9.7 The two release-pgo builds (2026-12-19, STARTs #49565 01:24 and #49635 01:46 EST; nothing timed) `[L]`

| arm | source | DLL (SHA-256) | profile | functions whose profile no longer fits |
|---|---|---|---|---|
| `newoff`, `new` | the form `ea024e075` | `a0be6f48f1ac30a327ea5bae348b1d98e5ebb09e29fb785999abde14d05cadc6` | `55605152` | **0** of 30,274 |
| `pinoff` | the pin with the clock, `419225480` | `830167ba303306a3c62d12cde2956a84eab0677faa0b2221261bc9800c8f6c2f` | `5db177dc` | **0** of 30,180 |
| (for comparison) the released pin `3a027f87` | `cd49e5a20` | | `175a9855` | 0 of 30,175 |

Each profile is the pin's shipped one (`vp64-cd49e5a20`) plus two saving runs of the arm's own pgo-instr build (the huge save, loaded and written twice, no turn). In those runs the bodies are equal with the key off and on, with the same 1,270 target writes (73,014,916 bytes in all).
The key is seen as meant: 258 sections, 0 of them open with the key off, 258 with it on; on: 11.49 M values in 308,402 blocks, 20,480 plots.
The save path has counts in both profiles. Files: `C:/c5-64bit-work/5758/run/match-ea024e075` and `match-419225480` (`pgo/`, `profile/`, logs). The clock's values in those folders are from instrumented builds beside other work and say nothing about speed.

**Compiled on the pin's shipped profile without a new training** (`stale_5758.py`, STALE list `[C]`; no link): 57 functions by name lose their profile (67 in the build's own count of 30,175; the pin itself 0). 46 are new
or newly made functions of the block writer and its array operators, 11 are changed ones (`CvBufferedWriteStream::WriteIt`, `Flush`, its destructor; `CvDllMap`, `CvDllPlayer`, `CvDllTeam`, `CvGame`, `CvTeamTechs` and `CvPlot` `Write`; the replay and popup operators).
All of them write saves, **none runs in a turn's own work**. So a pin change that takes this form without a training that saves costs no turn time, but leaves the writer compiled as never run, key on or off: take it together with 5747.

### 9.8 Identity on the release-pgo build (2026-12-19, GAP STARTs #49707, 02:09-02:22, and #49826, 03:05-03:08 EST) `[L]`

DLL `a0be6f48`. `server/evidence/5758/corpus_5758.py`: 5646's 8 saves, each loaded, saved, played one turn, saved again.

- **D24 PASS**, tiny and standard, key on, against the i0 x86 twin `115de941`: 2,580 sections, all open, no refused line, 670 s.
- **Key off and key on: all 8 saves byte for byte equal** (bodies, pregame, `.Civ5Save`, summary, number, bytes and sizes of the target writes).
- **Crosswise:** the form (key on) loads the pin's save, the pin loads the form's, one turn each: what both write then is equal in all 8, but for the version text and the path of the loaded file, which the pregame keeps.
- **Key off against the released pin `3a027f87`:** 5 of 8 equal (but for the version text). In the other three, bytes of bools differ: `HI-KIT-MEDIEVAL-LARGE-55-T200` 2, `HI-0766-BASIC55-T0` 28, `REL55-TINY_0008` 844, the same in the start and the end save. At every one of them the released pin has 1 and the new DLL a value above 1.
  The values stand in the corpus saves themselves, with the same neighbours: bools that older DLLs never set and saved as they lay in memory ([save-determinism.md](../03-dll-engine-boundary/save-determinism.md) U5), read back verbatim. A bool that holds neither 0 nor 1 is undefined in C++, so the compiler may write it as it is or as 1.
- **It is the training, not the form:** the pin arm `830167ba` (the pin's code, trained with saves as the form is) writes **all 8 saves byte for byte as the form does** (but for the version text), those raw bools included. So any pin whose training saves, 5747's too, writes such a
  byte back as it read it, where a pin whose save code was compiled as never run writes 1. What it means: a byte comparison of old saves between two pins with different trainings can show such bytes; `corpus_5758.py` counts them apart. Loading gave the same game either way in these 3 saves. The pins
  set those elements since 2026-11-30 (save-determinism.md 2a), so only older saves hold such bytes.
- **The oldpc job's own round** (local, 6 runs, foreign load beside it): all arms ran, bodies equal per DLL, job check OK. Its times are not read: they count for nothing.

**Not proven yet:** the 43-civ build, and a live autosave through the client (8.12 item 7). (The times: 9.9.)

### 9.9 The oldpc series: PASS, grade A (2026-12-19 04:15:42-04:32:58 EST, TB_GRANT #49970) `[L]`

Job `20261219-041413-85ce` on `task-5758-b` `d4f9fa0ad`: 2 warm-up and 42 timed rounds of six arms, 264 runs, all rc 0. oldpc, runner 5808.1, tooling `ccdbeb395`; free commit 23.6 GB at the start, 23.9 at the end; no contact with the machine from the submit to the end.

Time inside the Map, Team and Player sections, ms per save, huge save turn 350 (36.5 MB), n 42:

| arm | mean | sd | median | 95 % interval |
|---|---|---|---|---|
| `pinoff` (the pin with the clock) | 76.90 | 2.70 | 75.34 | 76.09 .. 77.72 |
| `g22off` | 77.20 | 3.06 | 75.26 | 76.27 .. 78.12 |
| `sboff` | 80.74 | 2.86 | 78.86 | 79.87 .. 81.60 |
| `newoff` (the new form, key off) | 78.42 | 3.00 | 76.51 | 77.51 .. 79.33 |
| `sb` | 48.47 | 3.42 | 46.59 | 47.43 .. 49.50 |
| `new` (the new form, key on) | 46.74 | 2.66 | 45.46 | 45.94 .. 47.55 |

| judged by 9.3, 9.4, 9.6 | all 42 rounds | 38 rounds IN | word |
|---|---|---|---|
| **P**, sboff - g22off, 95 % above 0 | +3.54 (95 % +3.07 .. +4.02) | +3.60 (+3.06 .. +4.14) | holds |
| **E**, newoff - g22off, 90 % inside -2.0 .. +2.0 | +1.22 (90 % +0.94 .. +1.50) | +1.16 (+0.90 .. +1.42) | holds |
| **N**, new - sb, 90 % upper end below +1.5 | -1.72 (90 % -2.28 .. -1.16; 95 % -2.37 .. -1.07) | -1.46 (-1.97 .. -0.96; 95 % -2.07 .. -0.85) | holds, faster |
| **Z**, newoff - pinoff, 90 % inside -2.0 .. +2.0 | +1.52 (90 % +1.10 .. +1.93; 95 % +1.03 .. +2.00) | +1.28 (+0.92 .. +1.65; 95 % +0.85 .. +1.72) | FREE within 2.0 ms, but not zero |

**Verdict: PASS, grade A.** With the key off the new form costs nothing beyond the bound of 2.0 ms; it is not free to the last millisecond: 1.2 ms against G22 and 1.5 ms against the pin are real (39 of 42 rounds each), 2 % of the sections and 0.3 % of a whole save.
SAVEBLK's 3.5 ms were seen again (8.11 had 3.9). With the key on it is as fast as SAVEBLK, and 1.7 ms faster.

- **Against the pin, key on:** -30.16 ms per save in the sections (95 % -30.53 .. -29.79), -39 %. The server's whole save phase: 572.3 -> 542.7 ms at the start (-29.6; -33.1 .. -26.1), 570.4 -> 542.1 at the end (-28.3; -30.5 .. -26.0), about -5 %.
- **Whole save phase, key off, described only:** newoff - pinoff -0.0 ms (-2.9 .. +2.9) at the start, +4.1 (+1.1 .. +7.1) at the end. The second is larger than the sections' difference and has one run of 622 ms in it; the phase does more than write the sections, and its spread is 10 ms. The rule judges the sections only.
- **Load:** 34 windows of 30.5 s, none longer; lower quartile 0.08 core; every run covered; arms' mean load 0.107 to 0.128 core. OUT whole: rounds 13, 14, 15, 16 (two windows from 04:21:18, 0.67 and 0.38 core, Windows Defender 0.3 in both). The list was written and pushed (`ca4835407`) before any time of an arm was read.
- **A step in the machine's level:** rounds 0 to 14 lie about 6 ms higher in every arm than rounds 15 to 43 (mean of the six arms 70.9 to 72.8, then 65.8 to 67.5); hence means above medians. It falls together with the end of the Defender burst; the cause is not known. The differences are paired by round, and both halves
  of the series give the same signs: newoff - g22off +1.17 and +1.28, newoff - pinoff +1.84 and +1.19, new - sb -2.44 and -1.00, sboff - g22off +3.38 and +3.71.

**Why the numbers moved.** Key off: SAVEBLK asked about the key at each of the 14.2 M values of a save; the new form does not, and its machine code is G22's but for 32 functions (9.5) `[C]`. That takes away 2.3 of SAVEBLK's 3.5 ms. The rest, 1.2 ms against G22, sits in those 32 functions (arrays, plots, replay entries), in the other
training and in the code's layout; which of them was not separated `[I]`. Key on: 12.9 M of the 14.2 M values go as blocks or in place (9.5). SAVEBLK moved 1.0 M values more, but one by one with a test each, where the new form writes runs of bools and replay entries as blocks `[C for the paths, I that this is the 1.7 ms]`.

**Correction to the script after its first run, with the numbers already on the screen.** `analyze_5758.py` first printed "NOT SOUND" and no judgement (`analysis-first-run.txt`, commit `4306bdea1`). The rule's reasons for that are a failed run, a body that differs inside one DLL, and a series that does not end (8.5); none was there. The
script also wanted the same target writes in **all** DLLs. These are 1,270 writes in each, but 73,014,910 bytes in `g22` and `sb` and 73,014,916 in the new form: every save carries its DLL's version text, 29 characters there (`0.1b5h3-133-g78668c9a06 Clean`), 32 here (`Release-5.5-175-gea024e075 Clean`), two saves a run.
Without that text the huge save's bodies, start and end, are the same bytes in all four DLLs (SHA-256 `6fc023d2...` and `dca6233e...`, local bodies with the hashes of the series) `[L]`. The check now compares inside one DLL; metric, bounds, rounds and load rule are untouched, and every number of the first output is unchanged.

**What it does not say:** other saves, VP 5.4.8, the 43-civ build, the client's autosave path, another machine; a pin whose training does not save (the save code is cold there, 9.7). Per save, not per turn: a client autosaves every 10 turns by default, so no turn gets shorter by this.

Files: `server/evidence/5758/` (`load.txt`, `analysis.txt`, `analysis-first-run.txt`, `windows-85ce.tsv`); the job with all run files `C:/c5-64bit-work/5758/run/oldpc-85ce` (`job5758.json` SHA-256 `50f38806...`).
