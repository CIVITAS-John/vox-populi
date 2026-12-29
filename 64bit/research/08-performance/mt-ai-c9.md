# Multithreaded AI port, child C9: the background post-turn autosave (R1) and the reused save buffer (R3) (ticket 5641)

Epic 5628 (D420), child C9, rows R1 and R3 of [multithreaded-ai-port.md](multithreaded-ai-port.md) section 4, merged
with the 5032 design (b1) of [saves-off-the-game-thread.md](saves-off-the-game-thread.md). Written 2026-12-16 from
21:45 EST by impl-5641 (account A, workstation). Confidence: `[C]` read in the source (this repository, the pin
`1ce8dcba5` of `deps/dll.lock`, the build's source copy in `C:/c5-64bit-work/5629/src/`, read only, nothing of it run),
`[T]` offline test run, `[L]` live in the game, `[I]` inferred.

**STATE (2026-12-18 11:10 EST, impl-5641, account B): DONE, handed over for the merge; both keys stay off by default.**
With both keys on, the autosave's share of a turn falls from 0.537 s to 0.276 s on oldpc's Large T200 game, 0.262 s less (95 %
0.244 to 0.279, grade A, section 11). The whole turn's change, -0.13 s (-0.29 to +0.03), is not significant. Both keys work
live (section 9), the files are the stock compressor's output, and two launches' autosaves differ only in the game's update
counter, with the keys as without. D24 passes (section 10) and the build at pin 5e3ed4743 passes its tests (section 5). Not
shown: section 12. The options exist since ticket 5645 (2026-12-23).
*(Earlier states: 2026-12-18 09:05 live done, D24, the new-pin build and oldpc left; 2026-12-18 04:00 built, no game run yet; 2026-12-16 21:50 code written, offline test 74/74; 2026-12-17 06:35 every remaining step scripted, no
place came behind the 5686 hotfix take; 2026-12-17 19:3x no LTO needed any more: the GAP builds on the kept beta 9 pin's
release-pgo deps, MC #46263 and #46322.)*

## 0. In brief

- **No fork branch.** C9 has no DLL code ([mt-ai-c1.md](mt-ai-c1.md): "C9, C11 and C12 have no DLL code and no row").
  Everything is in this repository, branch `task-5641`: the x86 proxy (R1), the server (R3 and R1's worker).
- **R1, key `VP64_BACKGROUND_AUTOSAVE`** (or `[Performance] BackgroundAutosave = 1`, id 71, ticket 5645; the variable wins): `1` or
  `on` = on, `hold` = tests only (the save stays stored), anything else or unset = off. Read once per proxy load.
  During the DLL's post-turn autosave only (`AutoSave(initial=false, postTurn=true)`), single-player only, the EXE
  writes the save at zlib level 0 (a valid "stored" save). A job thread then has the worker
  (`VP64Server.exe --stored-save-repack IN OUT`) re-deflate the body exactly as the game does. The result is checked and
  renamed over the stored file. The final file is **byte-identical to the stock save** `[T]`.
- **R3, key `VP64_AUTOSAVE_BUFFER_REUSE`** (or `[Performance] AutosaveBufferReuse = 1`, id 72, ticket 5645; the variable wins), `1` or `on`: in the
  server, the out-streams of the DLL's save `Write`s served inside the post-turn `AutoSave` use one kept memory buffer
  (at most 64 MB capacity) instead of a new `FMemoryStream` each. Their bytes are sent in place, without a
  `std::string` copy. Same bytes on the wire `[C]`; run live 2026-12-18 (sections 9 and 11).
- **Slow drives** `[L]` (section 13.4): on a hard disk the gain stays whole while Windows caches writes; without caching it is gone
  below about 101 MB/s. Since 2026-12-18 (ticket 5765, section 14) the option times its own writes: after one stored save that was
  written more slowly than it can gain, the session's later autosaves go the stock way.
- **Neither key can change a game result** `[C]`: R1 changes only how the file is compressed (the final bytes are the
  game's), R3 only where the serialized bytes sit before they are sent. Both keys off is the stock code path (one cached
  read of the key per call).

## 1. What the stock code does, and what each item shortcuts

Read for this ticket `[C]`. The EXE's part is from [cut-saves.md](../03-dll-engine-boundary/cut-saves.md) sections
1 and 2 (no EXE bytes or decompiler output here, D83).

**The stock post-turn autosave.**
1. The DLL calls `ICvEngineUtility::AutoSave(false, true)` at the end of a turn. In the product that is an outbound call
   from the server: the proxy's generated `EngFwd_ICvEngineUtility4_AutoSave` calls the EXE on its game-core thread.
2. The EXE names the file `AutoSave_Post_<turn> <date>.Civ5Save` in `Saves\single\auto\` (or `ModdedSaves\single\auto\`
   with mods). It rotates the oldest of them out (a delete or a move, `NumAutosavesKept`).
3. It creates the file (`CreateFileW`, `CREATE_ALWAYS`) and writes the header and the pregame raw, then `u32 2`.
4. It opens a compressing stream: `deflateInit_(level -1, "1.2.3", 56)` from `zlib1.dll`, then calls the DLL's
   `Write` set as served calls (`ICvGame1::Write`, the map, 64 teams, 64 players, `WriteSupportingClassData`). Each
   write is `deflate(Z_NO_FLUSH)`; each full 64 KiB output piece goes out as `u32 len` and its bytes (`WriteFile`).
5. The finish: `Z_SYNC_FLUSH` until done, `deflateEnd`, the rest as one more piece, `CloseHandle`. No final block, no
   Adler-32.

**What R1 changes in that path.**
- **Step 4:** the `deflateInit_` import slot asks zlib for level 0. zlib stores instead of compressing, so the EXE's
  game thread does no deflate work. That is the saving: 5032 measured 0.367 s of game-thread time for one M autosave
  ([saves-off-the-game-thread.md](saves-off-the-game-thread.md) M1) `[L, earlier]`. The EXE writes about 13 to 41 MB
  instead of 0.2 to 2.2 MB (section 5).
- **After step 5:** the job re-deflates on a background thread and a child process, then renames over the file.
- **Skipped or changed side effects**, named:
  - **(a) Between the close and the publication** (job 0.34 s and 0.63 s for the standard and tiny test saves in the
    stand-in, worker 0.88 s for the huge VP55-HUGE_0350-B; one run each on the workstation, not timing grade `[T]`),
    the file on disk is the
    stored form. It is a valid save that loads to the same game. Every EXE call on that path waits for the job:
    `CreateFileW/A`, `_wfopen`/`fopen`, `DeleteFileW/A` and `MoveFileW` on either side. A wait is bounded (15 s). After
    the bound the job is cancelled, the worker is ended, and the call goes on with the stored file.
  - **(b) A program outside the game** that lists the folder in that second sees the larger size.
  - **(c) The published file is a new file** (the temporary renamed over the name). Its creation, access and
    last-write times are set to the stored file's. Its file id is new, and its 8.3 short name may differ. The game
    names autosaves by their long name only `[I]`.
  - **(d) More disk writes:** the stored file plus the temporary, about 2 x the body, freed at the publication. The
    job is refused below 576 MB free on the volume.
  - **(e) Steam Cloud:** autosaves are not in the cloud set in stock `[I, not checked]`. If they were, the cloud would
    see one more change per autosave.
- **R3 skips** one `new FMemoryStream` and its growth per served save `Write` (about 130 per autosave), and the copy of
  each payload into a `std::string` before the push. Side effect: up to 64 MB stays committed in the server between
  autosaves (the measurement plan's "commit growth", section 8).

## 2. R1 design (the port of the author's R1 into the 5032 way (b1))

Taken from OberjarlMagnus's build (`runtime/64bit/proxy/src/steam_autosave_trace.h`, `steam_background_capture.h`,
`steam_background_job.h`; `server/src/steam_save_worker.h`, `steam_stored_save_repack.h`). The adapted files credit
him. The VP64 changes against his version:

| Point | The author's build | VP64 (this port) | Why |
|---|---|---|---|
| Where the scope starts | a generator edit around the generated `AutoSave` | hand-written `EngHook_ICvEngineUtility4_AutoSave` (`proxy/src/proxy_bgsave_hook.cpp`), found by the generator by name | no generator change; the hook pattern of 5642 |
| EXE builds | 26577625 only | any build the table knows (`VpExeBuildProductReady`) | the product already writes import slots on 4390913 (keyboard hook, queue guard, malloc/free); import slots are data (D228) |
| Folders | `Saves\single\auto` | `Saves\single\auto\` and `ModdedSaves\single\auto\` under the folder of `config.ini`, normalised (full path, one trailing `\`) | mods save into ModdedSaves |
| Collisions | one global generation counter: any file touch drops the job | per-path wait: an EXE call on the pending file waits for the job (bounded 15 s, then the worker is ended at once and the call goes on with the stored file) | the AutoSave_Post rotation would otherwise drop jobs; a load must read the final bytes |
| Two autosaves in a row | the second job replaces the first | one job at a time: a save that starts while a job runs is compressed by the EXE as stock | simpler; no queue |
| Worker | `VP64SteamAutosaveWorker.exe` | `VP64Server.exe --stored-save-repack` (the server's own program; `civ5save.exe` has the same verb for the tests) | nothing new to ship |
| Lifetime | a thread pool and a pinned image | `CreateThread`. The job holds a reference on the proxy image and ends with `FreeLibraryAndExitThread`. At the session's end (`SetDLLIFace(NULL)` -> `Shutdown`), `Uninstall(10 s)` waits for a job, then cancels it, then gives the slots back. The image is pinned only if a slot cannot be given back or an EXE call is still inside a wrapper 5 s later (the queue guard's rule) | the proxy unloads and reloads on a mod change |
| Crash or quit mid-job | (not described) | the job object (`KILL_ON_JOB_CLOSE`) ends the worker with the process. The stored file stays (a valid save). The orphaned `~vp64bg-<pid>-<n>.tmp` is removed by the next session's Configure, only if that pid is no longer running | nothing lost |
| Multiplayer | (DLL option) | the hook asks the DLL's pregame: anything but `GAME_SINGLE_PLAYER`, or network, or hot seat, runs stock; an unanswered read counts as multiplayer | play by e-mail is a separate game type |
| Mid-stream flush | accepted | refused in two places. The proxy keeps the save stored if the EXE flushes other than the final sync flush. The worker refuses a stored stream with an empty block before data, or more than two empty blocks at the end | the one-flush re-deflate would not reproduce it (review finding 3) |
| Tests | (none in the copy) | `proxy/tests/bgsave/test_bgsave.py` (section 5) | |

**The slots** (`proxy/src/proxy_bgsave.cpp`): found by name in the EXE's import directory. Each must hold the export's
own address before it is written (compare-and-swap under `VirtualProtect`). Required: `deflateInit_`, `deflate`,
`deflateEnd`, `CreateFileW`, `WriteFile`, `CloseHandle`. Optional: `CreateFileA`, `MoveFileW`, `DeleteFileW/A`,
`_wfopen`, `fopen`. A missing required slot rolls back every slot written and the key stays off with one log line. No
code bytes are written (D228). Every wrapper keeps `GetLastError` and `errno` as the original call left them.

**The capture:** a thread-local `Save` per scope, on the hook's thread. It follows that thread's `CreateFileW/A` of an
autosave path, the `deflateInit_` / `deflate` / `deflateEnd` of that stream, the writes and the close. A job is made
only if all of these hold: level 0 was accepted, only `Z_NO_FLUSH` before one final `Z_SYNC_FLUSH`, the end was clean,
every write was complete, and the close succeeded with the file's identity read.

**The job** (`Process`):
1. Reopen the file (no reparse point, one link). Its id and size must equal those at the close, and it must be at
   most 73 MB.
2. Make a temporary file in the same folder, `~vp64bg-<pid>-<n>.tmp`, delete-on-close unless published.
3. Run the worker with only the two handles inherited, in a job object, `BELOW_NORMAL`, deadline 30 s.
4. Set the file times. The output must be non-empty and smaller than the stored file.
5. Under the gate (the same lock EXE mutations hold): not cancelled, the file unchanged, then rename the temporary over
   the name (`FileRenameInfoEx` with replace + POSIX semantics, else `FileRenameInfo` replace).

**The worker** (`server/src/srv_save_repack.h`, `SrvSaveRepack::Repack`):
1. Split the save (`Civ5Split`).
2. Require the framed stored form (78 01; byte-aligned non-final stored blocks; empty blocks only at the end).
3. Inflate and check the length.
4. Deflate with the server's zlib 1.2.3 writer (`Civ5Pack`, equal to the game's on the corpus: [server-host.md](../03-dll-engine-boundary/server-host.md) section 9).
5. Re-split. Header, pregame and framing must be unchanged, and the result must inflate back to the same body.
6. Write. Exit codes: 0 ok, 2 bad input or handles, 3 refused, 4 write failed. `--probe` exits 0. The proxy's
   Configure probes the worker once and stays off if it does not answer 0 within 10 s, so an older server without the
   verb stays off.

## 3. R3 design (server, `server/src/remote/srv_rt.cpp`)

- In `End()` of an outbound call: if the method is `ICvEngineUtility4::AutoSave` and the key is on, the arguments are
  decoded (handle, `initial`, `postTurn`). For `(false, true)` in a single-player game, the frame is marked
  `reuseSaveBuffer`. The multiplayer test is the same as R1's, through `DllGetGameContext` -> `GetPreGame`.
- `StreamOut` lends the kept buffer when all of these hold: the top frame is marked, the served method's key contains
  `::Write(FDataStream` or `::WriteSupportingClassData(FDataStream`, and no other lend is open on the thread.
  `StreamOutRet` sends `Bytes()[0..EOF)` in place, then truncates the buffer and keeps it (capacity at most 64 MB, else
  it is freed).
- A lent buffer whose `Write` threw is unmarked at the next autosave, so it cannot block later lends (review finding 7).
- One `SrvLog` line per autosave: the call's ms and the counters (reused, fresh, dropped, bytes, kept capacity).
- **Limit:** the buffer grows by doubling. A body above 32 MB can reach a capacity above 64 MB and is then freed each
  time. On the corpus the stored bodies are 12.8 to 40.9 MB (section 5), so the two largest late-game saves are at
  that edge. Measure before promotion.

## 4. Cases (each named in the ticket) and how they are handled

| Case | Handling | Tested |
|---|---|---|
| Quit during compression (in-game exit, `SetDLLIFace(NULL)`) | `Shutdown` -> `Uninstall(10 s)`: waits for the job (published); past 10 s cancels: worker ended, stored file stays | `[T]` drain and drain-cancel; `[L]` 2026-12-18 with a 6 s test delay: the exit waited, the file was published, no temporary left (section 9) |
| Process exit or crash during compression | job object ends the worker; stored file stays (valid); orphan temp removed next session | `[T]` ExitProcess and TerminateProcess; `[L]` not run |
| Load during compression | the EXE's open of that file waits for the job, then reads the final bytes | `[T]` CreateFileW and `_wfopen`, waited 2.8-3.0 s with a 2.5 s test delay; `[L]` 2026-12-18 with a 10 s test delay: the file was read 1.2 s after it was published (section 9) |
| A drive that writes a stored save more slowly than the gain (5765) | that save is finished as usual; the session's later ones are compressed by the EXE as stock (`slow`), one log line (section 14) | `[T]` section 14.4 |
| Two autosaves back to back | the second is compressed by the EXE as stock (`busy`) | `[T]`; `[L]` with TurnsBetweenAutosave 1 the case never came up: each job had ended before the next autosave |
| Rotation (delete / move) during the job | waits, then acts on the final file | `[T]` |
| A wait longer than the bound | job cancelled, worker ended at once, the call meets the stored file | `[T]` (1 s bound in the test) |
| A flush inside the stream | kept stored (valid) | `[T]` |
| Another program hooked a slot | slot left alone, image pinned, LOUD line | `[C]` only |
| Worker missing or too old | Configure off with one line | `[T]` |

## 5. Results so far

- **Offline test** `proxy/tests/bgsave/test_bgsave.py`: **74/74 passed** 2026-12-16 21:40 EST `[T]`. Evidence:
  `server/evidence/5641/test_bgsave-2026-12-16.txt`. The proxy module runs inside a stand-in EXE: x86, VC9 `/MD`,
  importing a `zlib1.dll` 1.2.3 built from the locked tarball, writing saves the EXE's way. The worker is `civ5save.exe`
  with the same verb. The worker part also ran under ASan (canary caught; no report). The proxy module did not run under
  ASan: an x86 ASan DLL in a VC9 host is not a supported mix.
  Command:
  `python -I perf/quietlock/quietlock.py run --light --who <you> --what "..." -- python -I -X utf8 proxy/tests/bgsave/test_bgsave.py --scratch <new dir>`
  (about 2 min; outputs only under `--scratch`; reads `C:/c5-64bit-work/keep/vp55-saves`).
- **C8's corpus, made stored and repacked:** **8/8 byte-identical** to the originals `[T]`
  (`server/evidence/5641/stored-corpus-c8.json`; `civ5save.exe stored-corpus FILE...`). Stored sizes 12.8 MB (tiny
  T8) to 40.9 MB (H551 T200), originals 0.20 to 2.2 MB.
- **Builds:** proxy at the lock (`build_proxy.py --src <lock source> --config release --jobs 2`) OK 2026-12-16 21:41
  EST, after the review fixes (2,083,328 B).
  `srv_rt.cpp` and `srv_main.cpp` compile at the lock with `build_server.py`'s flags (`/W3 /WX`, a compile-only script;
  the full server build waits for an LTO place).
- **The server build (GAP 5641, 2026-12-18 03:52 to 03:57 EST)** `[L]`: `build_server.py --config release` at the lock
  `1ce8dcba5` with the kept `pin-cd49e5a20-release-pgo` deps, exit 0 in 144 s, the proxy included; the composite 114 s;
  the m set 13 s (`mset.txt` `b93c3e85...`); the harness binaries 13 s. `VP64Server.exe` `754f9395...`, proxy
  `a01a5200...`, x64 DLL `3a027f87...` (the kept one, unchanged). All hashes:
  `server/evidence/5641/build-hashes-20261218.txt`. Built from branch head `ab7669b3d` into
  `C:/c5-64bit-work/5641-scratch/b`.
- **The built `VP64Server.exe` as the worker** `[T, 2026-12-18 03:58]` (`server/evidence/5641/verb_5641.py`, the verb with
  two inherited handles as the proxy calls it): the probe answers 0; REL55-TINY_0008 made stored (12,977,670 B) came back
  equal to its original (256,585 B) in 0.27 s, HI-KIT-MEDIEVAL-LARGE-55-T200 (29,468,242 B) equal to its original
  (1,841,527 B) in 0.69 s. One run each on the workstation, not timing grade. Before this only `civ5save.exe` had run the
  verb.
- **The build at the new pin (GAP 2, 2026-12-18 09:37 to 09:45 EST)** `[T]`: head `4f738fb89`, lock `5e3ed4743`, its kept
  release-pgo DLL `69e7688b`, no LTO, no game; server 124 s (`VP64Server.exe` `ba7174b7`, proxy `d9ff1fb1`). All passed:
  bgsave 74/74 with the built `VP64Server.exe` as the worker, the RETURN ring, savemods 79/79 (ASan), preinit 5/5, stdout
  4/4, served exception text, options boot 13/13, the proxy runtime test 359/359 (ASan). Log:
  `server/evidence/5641/gap2-20261218.txt`. No game has run on this build; the live SLOT and the oldpc series ran on the
  build of 03:52.
- **Independent read-only review** (a fresh agent given the code and the requirements, 2026-12-16): 9 findings, no
  blocker. Fixed: 1 (pin on a failed restore or a call still inside a wrapper), 2 (a timed-out wait ends the worker at
  once), 3 (mid-stream flushes refused), 4 (creation and access times kept), 5 (comment), 6 (the sweep spares running
  pids), 7 (stale lend; the 64 MB doubling edge is documented, section 3), 8 (single-player only), 9 (this file).

## 6. Traps met

- **A trailing backslash before a closing quote** in a command line escapes the quote (`"C:\x\"` -> `C:\x"`): the test
  host's `--folder` lost its other arguments. The folders are now normalised in Configure, and the test passes them
  without the backslash.
- **lld-link with `clang-cl /LD /MT`** pulled in both `crt0.obj` and `dllcrt0.obj` from VC9's `libcmt.lib` (duplicate
  `__aenvptr`). Compile with `/c /MD` and link the DLL with `lld-link /DLL`, as `build_proxy.py` does.
- **A job ended by `TerminateJobObject`** exits with `ERROR_CANCELLED` (1223), not the "never resumed" -2: the cancel
  is read from the pending flag, not the exit code.
- **MSVC ASan executables** need the vcvars `PATH` to find their runtime DLL; without it they exit at once with no
  output.
- **A testbed job's environment is a copy.** job5522's `Steps` takes the environment once, at the job's start, and starts
  every harness step (the game's launch too) with that copy. An arm that changes only `os.environ` changes nothing in
  the game. Job 20261218-091437-645a ran both arms with the keys off this way; rc 0 and good-looking autosaves. Set
  `s.env` too, and let the job fail when the launch's logs do not show the arm (`job5641.py` `arm_shown`).
- **`server/src/remote/srv_rt.cpp`:** the served-call record (`t_served`, `t_nServed`, `kServedMax`) is in an unnamed
  namespace inside `SrvRemote`; code in `SrvRt` must qualify it with `SrvRemote::`.

## 7. Files

- Proxy:
  - `proxy/src/proxy_bgsave.h` and `proxy_bgsave.cpp` (R1)
  - `proxy/src/proxy_bgsave_hook.cpp` (the hook)
  - `proxy/src/proxy_rt.cpp` (`Uninstall` at `Shutdown`, `OnUnload` at the detach, `ServerExePath()`) and
    `proxy_rt_internal.h`
- Server:
  - `server/src/srv_save_repack.h` (the worker)
  - `server/src/srv_main.cpp` (the verb)
  - `server/src/civ5save-tool/civ5save_main.cpp` (`stored-corpus`, `make-stored [--mid-flush]`, `stored-repack`, the
    verb)
  - `server/src/remote/srv_rt.cpp` (R3)
- Tests: `proxy/tests/bgsave/` (`test_bgsave.py`, `bgsave_host.cpp`, `bgsave_dll.cpp`, `zlib1.def`).

## 8. What is left (for whoever continues)

1. ~~**Server build**~~ done 2026-12-18 (section 5). The ticket's "fast and release-pgo builds exit 0" is about a DLL
   change; C9 has none (section 0), so the kept release-pgo DLL is the build of record and no DLL is built here.
2. ~~**Live SLOT**~~ done 2026-12-18 (section 9; back to back and a crash during a job did not come up). Its plan was: an F: test copy, with `TurnsBetweenAutosave 1` in that copy's config, test saves only:
   - key off against key on: the autosave files byte-identical turn for turn;
   - `hold`: the stored file loads to the same game;
   - load during compression (open the newest autosave at once);
   - back to back;
   - an in-game quit during compression.
   Check the proxy log lines (`background autosave: ... published`) and the server's R3 line.
3. ~~**D24** with both keys on (`d24_5641.sh`, 8.1): tiny and standard identical.~~ done 2026-12-18 (section 10).
4. **Gain**: done 2026-12-18 (section 11). Its plan was: grade A on oldpc under a TB grant (MC-B's order on 2026-12-17 19:00: 5545-P1d, 5643, 5637, 5705, then this; *was: 5656, 5650, 5646, then this*):
   - first ask the MC whether a viewer is connected (`ssh -o BatchMode=yes oldpc "netstat -ano | findstr :5900"`);
   - measure `budget.save_s` per autosave, key off against key on, at least 6 runs per arm;
   - report the commit growth for R3 (*the kept buffer's size is known, the process's commit was not measured: section 11*).
5. **The 5645 keys** in the options file, the hand-back and the MC's README row for this file.

### 8.2 The plan of the oldpc series, fixed before its first job (impl-5641, 2026-12-18 04:05 EST)

- **The unit is a launch, not an autosave.** The 10 autosaves of one launch share its load, its memory layout and the
  machine's state, so they are not 10 independent values. `an_5641.py` takes one mean per launch and compares the arms
  over the launches (Welch, 95 %).
- **Three launches per arm are enough for the interval** `[I]`. 5032's six runs gave 0.367 s ± 0.005 s
  ([saves-off-the-game-thread.md](saves-off-the-game-thread.md) M1), a standard deviation of about 0.005 s between runs.
  With three launches per arm that spread gives a half-width of 0.011 s (4 degrees of freedom) to 0.017 s (2).
- **They are not enough for grade A.** `docs/briefs/PERFORMANCE.md` section 2, rules 3 and 6, asks for six per arm, and
  only grade A accepts a change. Three per arm is grade B.
- **The rule (MC-B #47041 asked for one):** jobs 1 to 3 run (`fn nf fn`, about 75 min by estimate). Then one look. The
  series ends there only if all six launches are good, every pair of autosaves off against on in a job passes the compare
  below, and the 95 % half-width of on minus off in `budget.save_s@1` is at most 10 % of the difference itself. Otherwise jobs 4 to
  6 run (`N0=3 ORDERS="nf fn nf"`, the same `OUT`) and all the jobs are analysed together. Whether the difference is
  significant is not part of the rule.
- **The compare of two launches' autosaves** (changed 2026-12-18 08:10 EST, agreed by MC-B #47486 on #47485, before any
  oldpc run of C9; the old wording was "every pair of autosaves off against on in a job is identical"). Why: the old
  wording cannot be met by a windowed game, with or without the keys. The save holds the game's update counter, which runs
  with real time ([render-events.md](../03-dll-engine-boundary/render-events.md) and
  [save-load-time.md](../03-dll-engine-boundary/save-load-time.md) 7.3, measured with two runs of one DLL before C9). The
  change was proposed **after** the first live pair had shown exactly this (section 9), so it is stated here with its
  limits. The new rule, `server/evidence/5641/slice_5641.py`:
  - header, pregame and the body's length equal;
  - every differing byte lies at one of the **two named places** where the DLL writes the counter: `CvGame::m_iTurnSlice`
    (8th int of `CvGame::Serialize`, body offset 84) and `CvUnit::m_uiLastPathTurnSlice` (last int of `CvUnit::Serialize`,
    named only when the unit's whole path record stands in front of it and its path ends at its target) `[C, impl-5641,
    read in the source of cd49e5a20]`. At its target means: on the destination, or with the path flag for ring 1 exactly 1
    plot from it, with the flag for ring 2 1 or 2 plots from it, never on it (`CvPathFinder::DestinationReached`,
    `CvAStar.cpp` 1853-1891). An empty path list is written only when the unit already stood at its target
    (`CvUnit::ComputePath`, `CvUnit.cpp` 30610-30626: the record is written only after a path was found, without the start
    node); then the origin must be at the target by the same rule;
  - all of them shifted by the counter's own difference, and the bodies equal once they are set equal;
  - each file is the stock compressor's own output for its content, byte for byte.
  - A differing byte at any other place makes the pair OPEN, not passed, also when it is shifted by the same amount.
  - The failing cases are tested: `test_slice_5641.py`, on a Tiny and a Large pair (one changed byte, an integer elsewhere
    with the same shift, a run of zeros, a copy with another shift, a changed x, y, moves, length, flags, destination or
    origin inside a path record, an empty path far from its destination, an end plot outside the ring with the continue
    flag, a longer body, a changed header, a file that is not the stock compressor's output).
  - **The script had three forms on 2026-12-18 (EST), all before any oldpc job; two came after data was seen.**
    1. 08:11 (bcaf8927a): a path had to end on its destination, an empty path needed origin = destination. Tiny off/on 4 of
       4 pairs passed; the **Large pair off/on was OPEN**, 3 of 3 turns, at 101 bytes outside the named places.
    2. 08:18 (3c4b93c00, sha256 46e89fd7): widened after reading those 101 bytes (told to MC-B in #47507, accepted in
       #47508). It allowed more than the DLL writes: any end plot with the continue flag, and an empty path at any
       distance, which I wrongly called "no path found".
    3. 08:35 (0d9b2a663, sha256 301fdcd3): narrowed to the DLL's rule above (MC-B #47544). Forms 2 and 3 give the same verdict on every pair so far;
       the two tests of the closed places fail on form 2 and pass on form 3. Form 3 is frozen: a byte it leaves open makes
       the pair open, and MC-B is asked.
  - **Control:** the same compare of off against off, on two launches of one job series (the off launches of two jobs) and
    in the live SLOT. It must show the same two places and nothing else; if it does not, the keys stay under suspicion and
    the pair is open.
- A result from three jobs is reported as grade B, which gives the size of the gain of a key that is off. Switching the key
  on by default needs the six.
- **A void job counts for nothing here** (MC-B #47594): 20261218-091437-645a ran both launches with the keys off (section
  11). It is one more off against off control (10 of 10 autosaves equal) and no data of the series.
- **A job that does not end rc 0** stops the series. Since 2026-12-18 09:30 a job also ends with 9 when a launch's logs do
  not show its arm: the on arm must have published autosaves and reused the buffer, the off arm must have done neither,
  and both must have written the turn timers. A `STOP` file in `OUT` ends it before the next job.
- **Checked offline** `[T, 2026-12-18]`, `server/evidence/5641/test_job5641.py`, 10/10 (12/12 since 10:15), no game, no testbed: the settings
  file set and put back by hash, also after an exception or a failed job; each arm's environment; the autosaves moved out;
  the autoplay window's end and its time limit; the stop file. It found two faults, both fixed: the edit of
  `UserSettings.ini` dropped the carriage return of the edited lines, and the job would have put that file back and moved
  autosaves while a game it had left running (a box open, or a stop refused) could still write them. The installer, the m
  set on oldpc's copy and the launch itself are job5522's steps and were not run here.

### 8.1 The scripts of the remaining places (impl-5641b, 2026-12-17; impl-5641, 2026-12-18) `[C]`

The GAP script has run (2026-12-18). The live, D24 and oldpc scripts have only been checked for syntax, so expect
first-run fixes. Faults found by reading them on 2026-12-18 and fixed: the quit case waited on the word "running", which
"not running" also matches; the D24 inputs came from `mtai_id.py inputs`, whose default server bin
(`C:/c5-64bit-work/0986/arms/pin/bin`) no longer exists; `d24ws_mtai.sh` read the desk as account A; the oldpc check needed
a branch with an upstream. Inputs checked to exist 2026-12-17: the lock source
copy `C:/c5-64bit-work/5641-scratch/src` (fingerprint = the lock's), the i0 lock's x86 twin (`<pins_dir>/dlls/
i0ship-99c9aad4`, SHA-256 `0900261c...` = `deps/i0.lock` release), the 0.1b9 VP 5.5.1 installer
(`C:/c5-64bit-work/5569/deliverables/0.1b9/`), `c5h-551-b` (F:, mods551, EXE 26577625; its `UserSettings.ini` already
has TurnsBetweenAutosave 1 and NumAutosavesKept 999), the save HI-KIT-MEDIEVAL-LARGE-55-T200 (`699e9bde...`, the Large
T200 that job5522's series ran on tb1-551 as C5522-LARGE-T200). impl-5643's pin folder
`F:/c5-64bit-work/5643/pin-1ce8dcba5-release-pgo` did NOT exist yet at 06:30 (its LTO is desk place 60). Live-case notes
`[I]`: the Lua channel answers at the top of `CvGame::update`, so a request queued when the stored file appears runs right
after `AutoSave` returns, inside the job's window (0.3-0.9 s); whether `UI.LoadGame` works from the channel in game is
untested (fall back to `PreGame.GetFileHeader`, an EXE open of the pending file, which the proxy counts as a wait)
*(corrected 2026-12-18: no Lua file of the game calls `UI.LoadGame`; the `load` case now uses the in-game load menu's own
`Events.PlayerChoseToLoadGame(file, false)` from a one-shot `LocalMachineAppUpdate` handler, the form proven in
`shell/tests/tap_live.py reload`)*; the quit case may find the job already done (the EXE's exit path may outlast a tiny job), so read the session-end counters
line (`waited for the running job` or `no job running`) rather than assume the drain ran.

All under `server/evidence/5641/`, run from the worktree root of `task-5641` (Git Bash):

| Place | Command | What |
|---|---|---|
| GAP, done | `W=C:/c5-64bit-work/5641-scratch/b bash server/evidence/5641/slot_5641.sh GAP "<text>" bash server/evidence/5641/gap_5641.sh srv shell mset native hashes` | 5 min. `slot_5641.sh` waits for the place, posts START, rechecks, runs the command and posts END (account B). `native` builds this checkout's harness binaries, git-ignored; a copy is kept in `C:/c5-64bit-work/5641-scratch/b/harness-bin`: **in a new worktree** set `C5_HARNESS_BIN` to it for the live SLOT, and copy it to `tools/harness/native/bin` for the oldpc series |
| SLOT (live, about 60 min by estimate) | `W=C:/c5-64bit-work/5641-scratch/live BUILD=C:/c5-64bit-work/5641-scratch/b/srv SH=C:/c5-64bit-work/5641-scratch/b/shell-build bash server/evidence/5641/slot_5641.sh SLOT "<text>" bash server/evidence/5641/live_all_5641.sh` | every case in one run on c5h-551-b: the offline module test with the built `VP64Server.exe`, then 8 launches (`off-t`, `on-t` with the read during the job, `hold-t`, `off-u` = the stored autosave loaded, `on-load`, `on-quit`, `off-l`, `on-l`), then the restore by hash. One RESULT line a case in `$W/live_all.log`. On a box it waits 30 min for `$W/GO` or `$W/ABORT`. Single steps: `live_5641.sh` (its header) |
| GAP 2, after both SLOTs (12 to 15 min by estimate) | `W=C:/c5-64bit-work/5641-scratch/g2 SRC=C:/c5-64bit-work/5641-scratch/src-5e3ed4743 bash server/evidence/5641/slot_5641.sh GAP "<text>" bash server/evidence/5641/gap2_5641.sh` | the merged tree at the lock's pin on the kept `pin-5e3ed4743-release-pgo`, no LTO, no game; then the tests that read C9's changed files: bgsave (both parts, ASan), the RETURN ring, savemods, preinit, stdout, served exception text, options boot, the proxy runtime test with ASan |
| SLOT (D24, about 25 min) | `bash server/evidence/5641/d24_5641.sh run <new work folder>` (the inputs JSON is committed, made from the 2026-12-18 build; `SRV=<b>/srv ... d24_5641.sh inputs` after a new build) | `d24ws_5641.sh` posts its own SLOT START and END on account B; not inside `slot_5641.sh`. x64 DLL `3a027f87`, x86 twin `115de941`, this branch's `VP64Server.exe`, one arm `on` |
| oldpc, TB_GRANT 5641-O1: agreed in principle (MC-B #47041, 2026-12-18), live only after the live SLOT has passed and after impl-5643's oldpc series | `bash server/evidence/5641/oldpc_check_5641.sh <grant>`, then `TB_GRANT=<grant> ORDERS="fn nf fn" OUT=<F: folder> SAVE=C5641-LARGE-T200 SAVEFILE=<copy of HI-KIT-MEDIEVAL-LARGE-55-T200> INSTALLER=<0.1b9 VP 5.5.1 .exe> MSET=<b>/mset/m bash server/evidence/5641/series_5641.sh`, then `python -I -X utf8 server/evidence/5641/an_5641.py <OUT>` | `job5641.py` = job5522 with arms `f` (keys unset) and `n` (keys 1), the m set laid, `UserSettings.ini` TurnsBetweenAutosave 1 for the job (back by hash), 10 autoplay turns a launch, the launch's autosaves moved to `out/<arm>/auto/`; the metric `budget.save_s@1` per turn from `perf/turnstudy/budget/budget.py` |

## 9. The live SLOT (2026-12-18 07:40 to 08:58 EST) `[L]`

Workstation, test copy c5h-551-b, background windows, the GAP build of 03:52 (`VP64Server.exe` `754f9395`, proxy `a01a5200`,
x64 DLL `3a027f87`), VP 5.5.1, TurnsBetweenAutosave 1. 15 launches, no box, nothing ended by force. Tiny is the T8 test
save, Large the T200 save HI-KIT-MEDIEVAL-LARGE-55-T200 (87x63 plots). Evidence: `server/evidence/5641/live-20261218/`.

| Launch | Keys | What it did | Result |
|---|---|---|---|
| off-t, off-t2 | off | Tiny, 4 turns | 4 autosaves each |
| on-t | both on | Tiny, 4 turns | 4 autosaves, published 172 to 218 ms after the EXE closed them; no temporaries, no LOUD line |
| hold-t | `hold` | Tiny, 4 turns, saves stay stored | 4 of 4: header, pregame and body equal to off-t's; the worker's repack is off-t's file byte for byte |
| off-u, off-v | off | load a stored save (hold-t's turn 9) and the stock one (off-t's), play on | both load and play; the 5 pairs of autosaves pass the compare of 8.2 |
| off-w | off | load a save written with the keys on (on-t's turn 9), play on | loads, plays 5 turns, 5 autosaves, no LOUD line |
| off-l, off-l2 | off | Large, 3 turns | 3 autosaves each |
| on-l | both on | Large, 3 turns | 3 autosaves, published 687, 718 and 891 ms after the close |
| on-load, on-loadd, on-loade | both on | load the newest autosave from inside the game; test delay 0, 5 and 10 s | loaded, played on, 5 autosaves each |
| on-quit, on-quitd | both on | quit to the desktop after the first autosave; test delay 0 and 6 s | file published, no temporaries |

- **The old rule of 8.2 ("identical") is NOT met:** every pair of one turn from two launches differs, 2 to 8 bytes on Tiny, 11
  to 303 on Large, off against on and off against off alike.
- **By the rule now in 8.2** (`slice_5641.py`, form 3): off against on 4 of 4 (Tiny) and 3 of 3 (Large; also 3 of 3
  against off-l2). **Control**, off against off: 4 of 4 and 3 of 3, with exactly the same list of places, turn for turn,
  as off against on. All 14 files of off-t, on-t, off-l and on-l are the stock compressor's own output. The first form of
  the script had left the Large pair open (8.2).
- **Load during the job** (on-loade): file closed at about 123.3 s of the session, load asked for 1.1 s after the file
  appeared, published at 133.53 s, the first read of the load at 134.76 s. Without a delay (on-load) the first read comes 5.5 s
  after the close, here it came after 11.4 s. So the load came after the file was final `[L]`; that the EXE's open
  itself waited is `[I]`, since the wait counters are printed only at an orderly exit and this game was stopped. In
  on-loadd (5 s) the first read came 6.7 s after the close, 1.4 s after the publish.
- **Quit during the job** (on-quitd): `shutdown: waited for the running job`, published 6,203 ms after the close, kept
  stored 0, cancelled 0.
- **R3:** 130 writes per autosave into the kept buffer, one into a new one, kept capacity 4,194,208 B on Tiny.
- **LOUD lines:** 0 on Tiny; 20 in each of off-l, on-l and off-l2, all the known "Unit instance is no longer live" line of
  issue 0314, so they are not from these keys.
- **Not timing grade, one launch each:** `save_s` of the first two Large autosaves 1.28 and 0.65 s off, 0.82 and 0.36 s on.
- **Not shown here:** a save written with the keys on in a game without our patch (it was loaded with the patch, keys off;
  its bytes are the stock compressor's output); two autosaves back to back during a job; a crash during a job.
- Compared off-v with off-w the turns after the load (12, 13) do not pass the rule: the loaded save carries path records with
  the other launch's counter, so two shifts stand in one file. That pair was never a judged one.
- **Open, not from the keys: the last 5 launches loaded slowly.** Launch to the loading of the DLL took 68 to 81 s in
  launches 1 to 10 (07:41 to 08:19) and 221 to 267 s in launches 11 to 15 (08:22 to 08:50), with the keys on and off,
  Tiny and Large; that time passes before any code of ours is in the process. The EXE's `stopwatch.log` of the last launch
  has `LoadUnitLibraries via Database` at 96 s (about 7 s on c5h-551-mpk2 and c5h-h on other days) and single mod text
  files at 7 to 15 s, while the processor was idle (MC-B #47549): waits on the F: drive `[I]`, not measured. Whether it is
  the drive or the copy after 10 launches is told by the next load on c5h-551-b. Launch 4 (off-u) took 65 s longer than
  its neighbours between the DLL and the read of the save, cause unknown.
- Faults of the scripts: the first launch waited out its 480 s limit, because the Lua answer comes in quotes (fixed);
  the script's final exit code is 1 from that launch and from the literal compares.

## 10. The D24 SLOT (2026-12-18 09:04 to 09:21 EST) `[T]`

`d24_5641.sh run`, both keys 1 in the environment, x64 DLL `3a027f87` and `VP64Server.exe` `754f9395` against the x86 twin
`115de941`, VP 5.5.1 data: **PASS**, tiny and standard, all three parts, 971 s; report
`server/evidence/5641/d24-report-20261218.txt`.

**What it shows and what not:** neither key's "on" line stands in any server log of the run, because R3 sits in the served
calls of the windowed game (`server/src/remote/srv_rt.cpp`) and R1 in the x86 proxy; the headless server of `run_d10.py`
reaches neither. So this D24 shows that the build's saves are identical with the keys set, not that the keys' code is
safe. That part rests on the live compare (section 9) and the offline tests (section 5). The huge game was not run.

## 11. The oldpc series (TB_GRANT 5641-O1 #47565, 2026-12-18) `[L]`

- **Job 20261218-091437-645a (09:15 to 09:24 EST, order fn) is void:** both launches ran with the keys off and without the
  turn timers (section 6). It is not in the series' analysis. What it does show: two launches of one job with the keys off
  gave 10 of 10 autosaves byte for byte equal, the update counter included, on the testbed's uncapped launches.
- **Jobs 1 to 3 (09:31 to 10:04 EST, orders fn nf fn)**, all rc 0: 20261218-093047-abd3, -094322-62d0, -095622-7b8a. Copy
  tb1-551 (EXE build 4390913), VP 5.5.1, the 0.1b9 installer with the m set of the 03:52 build laid over it, the Large T200
  save, 10 autoplay turns a launch, uncapped. `an_5641.py`, one value per launch, three launches per arm:

  | `budget.save_s@1`, mean of turns 201 to 209 | off | on | on minus off (95 %) |
  |---|---|---|---|
  | the save's share of a turn | 0.538 s ± 0.037 | 0.276 s ± 0.004 | **-0.262 s** (-0.298 to -0.225), -49 % |
  | whole turn | 5.40 s ± 0.22 | 5.26 s ± 0.29 | -0.15 s (-0.41 to +0.12), not significant |

  The window's last turn has no save in it (0 s in all six launches), so the mean over the 8 turns that have one is larger:
  0.605 s off, 0.311 s on (a description, not the metric of the plan).
- **The one look: the rule of 8.2 asks for jobs 4 to 6.** The half-width is 0.037 s, 10 % of the difference 0.026 s. The
  off launches differ more among each other (0.522, 0.541, 0.551 s) than 5032's runs did. Until then this is grade B.
- **Autosaves:** off against on 30 of 30 pairs pass `slice_5641.py`; off against off over the three launches 30 of 30; all 60
  files are the stock compressor's own output. The on launches published every autosave, 579 to 984 ms after the close.
- **The copy:** START list 20261218-091150-227a equals the copy's last END list. END list 20261218-101051-b7fc: DLLs, server,
  proxy, settings and options back; logs, cache and harness files changed. **11 old test autosaves were lost:**
  AutoSave_Post_0200 to 0209 and AutoSave_0200 of an earlier T200 series lay in the copy's autosave folder, and the
  launches wrote over them. `job5641.py` now keeps that folder and puts it back by hash (`autosaves5641.json`). Trap for
  any autoplay job on a kept copy: autosave names repeat from run to run. *Whose they were* `[I]`: most likely ticket
  5415's, closed, whose time job 20261210-155631-7486 played 10 turns from a T200 save on this copy in 12 launches. The
  files are older than 5622's START list (20261217-123944-509b has the same 11 hashes), so 5622, 5643 and 5652 did not
  write them. 5415's evidence (`perf/evidence/5415/`) reads turn times only and names no autosave; no file of this
  repository holds their hashes. Nobody needs them as far as I can see.
- **Jobs 4 to 6 (10:28 to 11:01 EST, orders nf fn nf)**, all rc 0: 20261218-102749-0960, -104127-d4e5, -105317-13ee. Same
  build, save and copy. **All six jobs together** (`an_5641.py`, one value per launch, six launches per arm, interleaved,
  one job at a time):

  | per launch, turns 201 to 209 | off: mean ± sd (median, min to max) | on: mean ± sd (median, min to max) | on minus off (95 %, Welch) |
  |---|---|---|---|
  | `budget.save_s@1` | 0.537 ± 0.016 s (0.534, 0.522 to 0.561) | 0.276 ± 0.007 s (0.275, 0.266 to 0.287) | **-0.262 s (-0.279 to -0.244), -48.7 %** |
  | whole turn | 5.43 ± 0.14 s (5.36, 5.33 to 5.68) | 5.30 ± 0.10 s (5.29, 5.14 to 5.42) | -0.13 s (-0.29 to +0.03), -2.4 %, not significant |

  **Grade A for the save's share** (six interleaved launches per arm, spread and load recorded). For the whole turn the series
  could only have detected a change of about 0.22 s (80 % power), so it does not show that the turn gets shorter; its
  middle value fits a save that is shorter by 0.26 s but does not prove it. Over the 8 turns that have a save in the window
  the means are 0.605 s off and 0.310 s on (a description; the plan's metric is the 9-turn mean).
- **Why it falls** `[I]`: on the game thread the EXE now writes a stored file instead of compressing it (R1) and the server
  fills one kept buffer instead of about 130 new ones (R3). The compression still costs its CPU time, in a child process:
  the finished file appears 579 to 984 ms after the close (60 autosaves). R1 and R3 were only measured together, so the
  series does not say how much each gives.
- **Together with SAVEBLK** ([mt-ai-c8.md](mt-ai-c8.md) section 8, tickets 5646 and 5758) `[I]`: the two save different work. C9 takes
  the EXE's compression off the game thread; SAVEBLK makes the DLL's writing of the save's sections faster, and that work is
  still inside the 0.276 s left here. So the gains should add up. SAVEBLK measured 33 ms less per save on a huge save in the headless server
  (86.6 to 53.3 ms), so about 0.03 s more at most on a Large save, about a tenth of C9's. The two have never run together.
- **The machine:** quiet runs, no other job, no viewer; foreign CPU 0.22 to 0.27 cores in all six jobs, which is over the
  0.1 limit of the testbed, so each is marked `undisturbed False`; it falls on both arms of a job alike. RTSS off. Free commit 23.0 to
  23.7 GB at every launch.
- **Autosaves of all six jobs:** off against on 60 of 60 pairs pass `slice_5641.py` (20 of them byte-identical); off against
  off, job 1 against each other job, 50 of 50; all files are the stock compressor's own output.
- **R3's memory:** the kept buffer is 8,388,480 B on this Large save (1,309 of 1,310 writes of the 10 autosaves went into it), so
  it holds 8.4 MB more until the game ends. The server's commit itself was not compared between the arms.
- **LOUD lines:** none in the proxy's logs; 27 or 28 in the server's log of every launch, in both arms alike (unit instances no
  longer live, and the store's drew-in-one-pass line).
- **Loads:** 91 to 94 s to the game in 11 launches, 110.8 s in the first of job 4 (on). The slow loads of section 9 did not
  come up here.
- **The copy after jobs 4 to 6:** START list 20261218-102518-ee90 equals the last END list; END list 20261218-110224-f3d8: DLLs,
  server, proxy, settings, options and all 22 earlier autosaves back by hash; logs, cache, shortcuts and harness files changed.
- **No ledger run records** (`c5-run/1`): job5522 and job5641 write `result5522.json` instead. The runs are named by their
  testbed job ids; the numbers per launch are in `an6.json`.
- **Evidence:** `server/evidence/5641/oldpc-20261218/` (an3.json the one look, an6.json all six, slice-summary.txt,
  hash-cmp.txt and hash-cmp2.txt, jobs.txt).

## 12. What is not shown

- A save written with the keys on, loaded in a game without our patch (it was loaded with the patch, keys off).
- Two autosaves back to back during a running job, and a crash during a job, live (both pass in the offline test).
- A game on the build at pin 5e3ed4743: live, D24 and oldpc ran on the build of 03:52 (pin cd49e5a20); the new-pin build has run its
  save and proxy tests only.
- R1 and R3 apart from each other; a map larger than Large; multiplayer (the keys do nothing there by design, not run).
- The cause of the slow loads of section 9.

## 13. A slow drive (ticket 5761)

**Question:** with the key on the game writes the stored save (about 29 MB on the Large T200 save) where stock writes 1.9 MB.
Does the gain of section 11 (0.262 s, measured on a SATA SSD) survive a hard disk, and what must a drive sustain?

### 13.1 The drives (read only, 2026-12-18 11:22 EST)

- **oldpc has two mechanical disks:** D: ST3500413AS, 500 GB, an ordinary hard disk, 202 GB free; F: ST8000DM004, 8 TB, shingled, with the
  page file. The root E: is a SATA SSD ([quiet-testbed.md](../06-tooling-and-workflows/quiet-testbed.md) section 2; free space by
  `fsutil`). The laptop has one NVMe disk. The workstation's only hard disk is its D:, which is not for tests (D354).
- **D: lies outside the testbed's root.** The MC allowed one folder, D:/c5-5761 (#47839): under 2 GB, for the job's time only, removed by
  the job. The job refuses to start when it exists and deletes it only when it holds nothing but names the job writes.
- Used here: oldpc's E: and D:. F: (page file, the owner's data) and C: are out (MC-B #47833).

### 13.2 The plan and the rule, fixed before any result (impl-5761, 2026-12-18 11:27 EST)

- **Step A, no game** (`server/evidence/5761/drives5761.py`, one quiet job, about 20 min, 6 rounds). Per save: the file calls the EXE
  makes, timed from the create to the close (`write_ms`, without compression: what the game thread waits for); then the real
  worker and the rename (`job_ms`). Saves: four keys-off autosaves of section 11 and their stored forms. Cells, each once a round:
  E: and D: **cached** (as shipped, a save every 3 s, shorter than a T200 turn), E: and D: **write-through** (nothing cached), E: held to
  **100, 50, 20 MB/s**, and on E: and D: **cold** (the stored file pushed out of the cache, so the worker reads it from the disk while another
  thread writes stored saves to the same drive). The volume's own counters give the bytes that reached the disk.
- **The measure:** `extra` = on less off in one round. `net` = extra less E:'s cached extra of the same round, because the gain
  was measured on E: and already holds that. A cell keeps the gain when net's upper 95 % limit is under 0.262 s, loses it when the
  lower limit is over it, else it is undecided.
- **Break-even without any cache:** (stored - compressed) / rate = 0.262 s + E:'s cached extra.
- **Step B, the game, only if step A leaves the answer open**, that is if on D: any of these holds: net's upper limit of the cached
  write over 26 ms (10 % of the gain); one cached write over 131 ms (half of it); the cold job over 2.65 s (half a T200
  turn); one write-through stored save over 1.3 s (a quarter of a turn, so the drive would not keep up with ease).
- **Step B's design** (`job5761.py`, `series_5761.sh`): section 11's two launches with the whole Documents folder copied to D:.
  First three jobs (fn nf fn): section 11's first three gave a half-width of 0.037 s, a seventh of the gain, so three launches
  per arm tell "kept" from "lost". They are enough when the half-width of on less off is at most 0.065 s (a quarter of the gain);
  else three more (nf fn nf). Three per arm are grade B, six grade A. **Kept:** the interval's upper limit below -0.131 s; smaller but still a
  gain: below 0; lost: the lower limit above 0; else undecided. The whole turn is reported beside it.

### 13.3 If a job still runs at the next autosave `[C, T]`

One job at a time: a save that starts while a job runs is compressed by the EXE as stock (counter `busy`). It costs what stock costs,
nothing waits and no save is lost; only that save's gain is. The offline test covers it (section 4, "two autosaves back to back").

### 13.4 The result (step A, 2026-12-18 12:36 to 12:50 EST) `[L]`

**The gain survives the hard disk, as long as Windows caches the drive's writes, which is the normal setting of an internal drive.**
TB_GRANT 5761 step A (#47944), job 20261218-123600-cf9e on oldpc, rc 0, 6 of 6 rounds. Milliseconds per save that the game thread would wait, measured on a stand-in that makes the EXE's file calls, no game running;
the mean of 6 rounds with its 95 % half-width; off = the compressed save (1.84 MB), on = the stored one (29.5 MB). `net` is what the
drive takes from the gain of 262 ms:

| Drive and mode | off | on (worst save) | net ± 95 % | the gain | background job, median (worst) |
|---|---|---|---|---|---|
| E: SATA SSD (Samsung 860 EVO), cached | 1.0 | 11.8 (16.4) | 0, the reference | kept | 530 (565) |
| **D: hard disk (ST3500413AS), cached** | 2.1 | 13.5 (36.7) | **0.6 ± 2.1** | **kept** | 582 (657) |
| D:, the worker reads from the disk, another writer beside it | - | 11.6 (13.5) | - | - | 1095 (1262) |
| E:, the same | - | 11.2 (12.3) | - | - | 598 (632) |
| E:, written through | 11.6 | 187.4 (215.3) | 165.0 ± 9.9 | smaller, about 0.10 s left | 522 (585) |
| **D:, written through** | 51.5 | 998.0 (1152.0) | **935.6 ± 41.2** | **lost**, 0.67 s a save worse than key off | 589 (627) |
| E: held to 100 MB/s | 18.4 | 294.7 (295.1) | 265.5 ± 0.7 | lost, just | 520 (565) |
| E: held to 50 MB/s | 36.8 | 589.3 (589.7) | 541.7 ± 0.7 | lost | 517 (540) |
| E: held to 20 MB/s | 91.9 | 1473.3 (1474.2) | 1370.5 ± 0.7 | lost | 515 (556) |

- **Step B is not needed.** None of 13.2's four limits is crossed on D:: net's upper limit 2.7 ms (limit 26), the worst cached write
  36.7 ms (131), the worst cold job 1.26 s (2.65), the worst write-through save 1.15 s (1.3). So no game ran from the hard
  disk: the whole turn there was not measured, and the answer rests on the files' cost alone.
- **Break-even without any cache: 101 MB/s** (95 to 109 MB/s over the gain's own interval of 0.244 to 0.279 s): (29.48 - 1.84) MB / (0.262 +
  0.011 s). With the cache the drive's speed does not matter to the game thread; to keep up, the drive must take at most 29.5 + 1.9 MB
  a turn, about 6 MB/s at T200's 5.3 s.
- **Why** `[I]`: a cached write is a copy into memory. The 11 ms more for the stored file are that copy, the same on both drives.
- **Bytes that reached the disk** (the volume's own counters): key on, cached, **2.1 MB a save on D: (2.0 to 2.5), not 29.5**. The finished
  file replaces the stored one about 0.6 s after the close, before Windows has written the stored one out, and its pages are dropped. Only
  written through, or when forced out, does the stored file reach the disk (39.5 MB on D: for two files of 31.3 MB, probably because the small length
  words are written apart `[I]`). So the ticket's "15 to 20 GB more over 500 turns" is the worst case, not the normal one.
  *Trap:* the off cells show about 0 MB, because Windows had not yet written the small files when the cell ended; they are written later
  in a game. Do not read the counters as on against off.
- **One plain sentence for the owner's question:** the option may be on by default for saves on any internal drive, SSD or
  hard disk, with Windows' normal write caching; it costs time instead of saving it only where Windows does not cache writes and the drive is
  slower than about 100 MB/s, such as an external USB hard disk set to "Quick removal".
- **That such USB drives behave like the write-through cells is `[I]`.** A hint, not a measurement: in the GAP's trial (one round, a
  working machine) a USB SSD took 158 ms for a cached stored save and 33 MB a save did reach it.
- **Since ticket 5765** (section 14) such a drive costs at most one slow save a session.
- **Not shown:** a drive without caching in a game; a PC short of memory, where Windows may hold writers back; a Documents folder that
  a sync program or a network share holds; saves over 30 MB (the Large T200 save only); another hard disk.
- **The machine:** no game, no viewer, RTSS off, 22.7 GB free commit, foreign CPU 0.093 cores. Marked `undisturbed False`: 2 of 26
  half-minute windows were over the bound (the Windows virus scanner and services); the cells alternate within each round, so it falls on
  all of them. The first round's cached saves on D: were the slow ones (12.6 to 36.7 ms against 10.8 to 16.3 ms later).
- **The folder D:/c5-5761** was absent before, removed by the job and checked absent after; test copy tb1-551: 16305 files, START list
  20261218-123359-e943 and END list 20261218-125048-aae9 equal.
- **Changed before the first run, the rule's text untouched:** the code read "one write-through stored save over 1.3 s" as the mean; it now
  takes the worst save, as the text says. Evidence: `server/evidence/5761/oldpc-20261218/` (every save's time; `drives5761.py report` prints the table).

## 14. The option watches its own writes (ticket 5765, 2026-12-18)

**In short:** the proxy adds up the time the game thread spends inside the file calls of each stored save. If one save took longer than
it can gain, the rest of the session's autosaves go the stock way and the log says so once. So a drive without write caching costs at
most one slow save a session. Code: `proxy/src/proxy_bgsave.cpp` (`TooSlow`, `JudgeWrite`); no other file of the product changed `[C, impl-5765]`.

### 14.1 What is timed

- **The sum of the time inside the EXE's `WriteFile` and `CloseHandle` calls on the stored file**, by the performance counter, in the
  import-slot wrappers that were there already. Only a save that was written stored counts. A save by the stock way never does.
- **Not the clock from the create to the close.** Between the file calls the game thread runs the DLL's whole serialisation. With the key on the save's share
  of a turn is 0.276 s on Large (section 11), so a limit of 262 ms on that interval would switch the option off in nearly every
  healthy Large game. 5761's `write_ms` had no serialisation in it.
- **Not the create.** Stock makes the same call, so a hard disk that spins up in it costs stock the same.
- **On a healthy drive the sum is near 12 ms** for 29.5 MB (5761: 11.8 ms on the SSD, 13.5 ms on the hard disk, the create included): with Windows' write
  caching a `WriteFile` is a copy into memory, not a wait for the disk.

### 14.2 The limit

**262 ms per 29.48 MB of the stored file (8.9 ms per MB, a drive slower than about 113 MB/s as the game thread sees it), never under 100 ms.**
Three constants in one place: `kGainMs`, `kGainBytes`, `kSlowFloorMs`. The ticket asked for a fixed 262 ms; MC-B agreed to the
rate with a floor (#48043, on #48040).

| Stored file | the gain, in proportion `[I]` | limit | a fixed 262 ms would |
|---|---|---|---|
| 13.0 MB (Tiny T8) | 115 ms | 115 ms | never see a drive of 50 to 113 MB/s, which makes every save up to 0.15 s worse |
| 29.5 MB (Large T200) | 262 ms, measured | 262 ms | be the same |
| 40.9 MB (H551 T200) | 363 ms | 363 ms | switch off drives of 112 to 156 MB/s, where the option still wins |
| 73 MiB (the largest the module takes) | 680 ms | 680 ms | switch off drives of 112 to 292 MB/s |

- **That the gain is in proportion to the size is `[I]`.** The gain is compression time. Signs for it: the worker needed 0.27 s for 13.0 MB
  and 0.69 s for 29.5 MB (section 5), and 5032 put the gain at 0.22 to 0.26 s for a body of about 21 MB. *How to measure it:* section 11's
  series on a Tiny and a Huge save.
- **The gain is oldpc's.** A faster processor compresses faster and gains less, so there the limit is too generous by the same share. Not measured.
- **The floor of 100 ms** is 2.7 times the worst cached write of 5761 (36.7 ms, at 29.5 MB). It binds below 11.3 MB; the smallest stored save seen
  so far has 12.8 MB, so it is for saves smaller than any we know. A small save with one hiccup then does not switch a healthy drive off. The price: a drive that is
  slow on such a save can cost up to the floor less the gain on every save (29 ms at 8 MB) without being noticed.

### 14.3 What one slow write may mean besides a slow drive

A false switch-off is never worse than the key off: the session loses the rest of the gain (0.26 s per Large autosave) and the log says why.

| Cause | Does it trip the limit? |
|---|---|
| A healthy drive, SSD or hard disk, with write caching | No: 72 of 72 stored saves of 5761 took at most 36.7 ms at 29.5 MB, a seventh of the limit at worst. In proportion the largest file (73 MiB) would take 95 ms of 680 |
| A hard disk that spins up (seconds) | Cached writes do not wait for the disk, and a wait in the create is not counted. If a write itself waits, yes, for the session `[I]` |
| The virus scanner | A wait in a write or the close counts. If it scans every save so slowly, stock's small file is the better choice, so the switch is right. A single long scan is a false switch. 5761's hard-disk folder was not under the scanner's one known exclusion (quiet-testbed.md section 2) and showed no such wait |
| A huge save | No: the limit grows with the file |
| A PC short of memory: Windows holds the writer back | Yes, the wait is inside `WriteFile` `[I]`; that PC then writes 2 MB a save instead of 30 |
| A folder held by a sync program or on a network share | Yes when the writes or the close wait; not when only the create does, or when the program opens the file after the close (that can stop the rename: the save then stays stored, section 4) `[I]` |
| The game thread loses the processor in the middle of a write | Counts as a wait (it is wall-clock time); it needs more than 100 ms in all to matter |

**One slow save is enough, so one freak write does switch the option off until the game is restarted.** A second chance (two slow saves in a row) would
cost a really slow drive one more slow save. With 0 of 72 near the limit there is no reason for it yet.

### 14.4 Behaviour and tests

- The slow save itself goes on as every other: the job compresses it and puts it in place.
- A later save returns from `Save::Start` on the same path as a save that meets a running job: the EXE compresses it.
- A session is the time from the first post-turn autosave with the key on to `SetDLLIFace(NULL)`; the next one tries the stored way again.
- The log line (no path, no file name): `background autosave: the stored save took 1005 ms to write to D: (limit 262 ms for 29 MB), longer than it saves: the later autosaves of this
  session are compressed as the game does it`. A folder without a drive letter is called that.
- The counters line has `stock because a stored write was slow N (writes: last N ms, max N ms)`, so the line at the end of any session now
  shows the real write times of a game.
- 5761's SATA SSD written through (187 ms, 157 MB/s) stays under the limit, and rightly: about 0.10 s of the gain is left there.
- **Tests** `[T]` (`proxy/tests/bgsave/test_bgsave.py`, 13 new checks; the waits are put into the file calls by the test DLL): **87/87**
  2026-12-18 14:31 EST on head a65c772e5. The new tests on the module as it was before the rule (154ee9729, the rule a stub): 11 of the 13 fail, every
  older check passes. The other two pass on both: a slow create and slow work between the writes, and a slow save by the stock way, change nothing.
- **On the build** (GAP 5765, 14:23 to 14:28 EST, lock `5e3ed4743`, no LTO): `VP64Server.exe` `b216ef92`, proxy `56cbd1a2`. Passed: the proxy runtime test 359/359
  (ASan), savemods 79/79 (ASan), options boot 13/13, preinit 5/5, stdout 4/4, the RETURN ring, served exception text. The module itself does not run under ASan
  (section 5). In that GAP bgsave had 86/87: the test DLL had left its slow calls in the import slots at a session's end. Only the test DLL (and a comment in
  `proxy_bgsave.h`) changed for the run with 87/87.
- **Key off:** the older checks for it pass unchanged (Configure refuses, no scope, the save equal to the original).
- **Real writes seen in these runs**, not slowed, on the workstation's C: with other work on the machine: 5 to 13 ms for the saves of 13 and 17 MB, **once 45 ms** (limit 115).
  So a hiccup on a healthy drive can reach 40 % of a small save's limit; this is what the floor of 14.2 is for.
- Evidence: `server/evidence/5765/` (`gap-20261218.txt`, `gap2-20261218.txt`). Trap: `Uninstall` writes into the import slots what the module holds as the
  original call, so a test that swaps those must swap them back first.

### 14.5 The sentence for the options text

In docs/OPTIONS.md since ticket 5645 (2026-12-23, `[Performance] BackgroundAutosave`, id 71, off): **"If your drive writes a save more slowly than this option saves time, the patch notices it after one autosave, goes back
to the game's normal way until you restart, and says so in its log."**

### 14.6 Not shown

- A game: no live run was made, neither on a fast nor on a slow drive. The rule was tested with waits put into the file calls of a stand-in, not with
  a slow drive.
- The gain at sizes other than 29.5 MB and on another processor (14.2).
- The causes marked `[I]` in 14.3.
