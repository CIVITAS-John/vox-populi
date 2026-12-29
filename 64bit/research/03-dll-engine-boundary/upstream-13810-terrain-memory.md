# Upstream #13810 (free the EXE's terrain memory) under VP64: what it does in each DLL line, and the route to the shell

Ticket 5296, account A, 2026-12-07 07:26-07:5x EST. Reading only: no build, no game run, no product code. Marks: `[C]`
read in the pull request, in the fork's source at the pins or in this repository's code; `[L]` seen live (cited, not
re-run); `[I]` inferred. Addresses are DX11 VAs at ImageBase 0x400000 of build 4390913 (D263). No address of EXE build
26577625 is written here, and the EXE symbols the pull request adds to `CvExeAddresses.h` are described by role, not
listed (D202: the pull request is open, so its symbols are not yet in upstream's header). No decompiler text (D83).

## 0. In short

1. **What it does** `[C]`: in the EXE's process, the DLL (a) frees the terrain texel pools the EXE reserves at startup
   for the largest supported map (152 x 96 plots, 243,200 blocks, 178 MiB) before a game is set up or loaded, by
   calling the EXE's own pool resize with 0; and (b) after the EXE has built the map, turns every 16 x 16 block whose
   texels all hold one value into an inline directory entry, packs the remaining blocks and shrinks both pools with the
   same EXE resize, keeping spare blocks for the marsh stamp. No code byte is written; it writes heap fields of the EXE's
   terrain object and calls two EXE functions by address. Upstream claims ~134 MB less on Huge.
2. **x64 line (the server)** `[C]`: the x64 DLL is built with `VP_OUT_OF_PROCESS`, under which the PR's code compiles to
   nothing, but the four new `Exe::` functions get **no definition** in the out-of-process branch while `CvDllGame.cpp`
   and `CvDllContext.cpp` call them unconditionally: a straight take **does not link** `[C reading; I: not built]`. With
   stubs it would do nothing: the server has no EXE image and no terrain sampler, so nothing could be read or written
   at an EXE address in the server's process. There is nothing to save in the server.
3. **i0 line (32-bit, in the EXE)** `[C]`: the PR applies cleanly and would run as upstream intends on build 26577625
   (the only build the i0 table knows) and refuse on 4390913. But the i0 DLL does not reach players, it is the stock
   reference for the tests, and its compaction changes the EXE field that this project's stock-route tools assume.
4. **The shell still holds this memory under VP64** `[C]`: the EXE reserves the pools at startup and builds the field on
   every load (the composite taps it after `CreateTerrain`, the server's live terrain writes into it). The saving can
   reach the shell only through the proxy, the one VP64 module inside the EXE's process, as #13406 (0487) and the resync
   flag (5125) did.
5. **Recommendation**: leave #13810 out of the x64 line and out of the i0 line now. Add four out-of-process stubs only if
   the pins later move onto an upstream master that contains it. Take its first half (free the startup reserve) into
   the proxy as a follow-up ticket, after the MC's word under D170/D136; draft in section 6. Its second half (inline
   blocks) conflicts with VP64's live terrain writer, which refuses inline tiles, and waits until that writer can handle
   them.

## 1. The pull request `[C]`

- VoxPopuliTeam/Vox-Populi #13810, "Free the terrain memory the engine reserves or does not use", author JohnsterID
  (trusted, D358), opened 2026-12-07 10:55 UTC, **merged upstream 2026-12-08 23:48 UTC** as `30c62b947f` with the head named
  below unchanged, and no later change to it by 2026-12-18 (ticket 5780; was "open, not merged" on 2026-12-07). Branch
  `terrain-pool-reservoir`, **head `359122734367abd35b547727eafa92fd0633cdf3`**, two commits on upstream master
  `525c91ea3e6a` (2026-12-05):
  - `8b16605dfd57` "Free the engine's unused terrain reserve before a game" (2026-12-06);
  - `359122734367` "Free the memory of terrain blocks that hold one value" (2026-12-07).
- Seven files, +881 -0: `CvDllContext.cpp` +8, `CvDllGame.cpp` +4, `Exe/CvExe.cpp` +466, `Exe/CvExe.h` +21,
  `Exe/CvExeAddresses.h` +290, `Exe/CvExeApi.cpp` +76, `Exe/CvExeApi.h` +16.
- Fetched read-only (`gh pr view` / `gh pr diff`, and `git fetch <upstream> pull/13810/head` into a scratch clone of the
  fork under `C:/c5-64bit-work/5296/`). Nothing was pushed or posted upstream. Notes: `server/evidence/5296/`.

### 1.1 The call sites

| Where | When | Call |
|---|---|---|
| `CvDllGame::Init` | before `m_pGame->init` (new game) | `Exe::TryReleaseTerrainReserve()` |
| `CvDllGame::Read` | before `m_pGame->Read` (load) | `Exe::TryReleaseTerrainReserve()` |
| `CvDllGameContext::SetGraphicsInitialized(true)` | the EXE sets it on its main thread after building the map's terrain, before play | `Exe::TryCompactTerrain()` |

### 1.2 What the two functions do

- **The object.** The PR's terrain sampler global holds two block pools (2 bytes per texel for heights, 1 byte for
  terrain kinds), each `{ block array, size, capacity }` and each the tail of a block grid with an 8-byte directory
  entry per 16 x 16 block (`{ WORD state, WORD, DWORD }`; state 1 = inline, the DWORD is every texel's value; state 0 =
  the DWORD indexes a pool block), a free chain head and a live count. This is the object this knowledge base calls
  **GridHeightmap** (0xD91270 on 4390913; `../02-exe-internals/camera-and-picking.md`, the dump of 2026-11-11):
  the same 8-byte directory with "word +0 != 0 -> constant tile", u16 and u8 layers, and the capacity field +0x9C set at
  app startup from `MAX_SUPPORTED_MAP_X/Y` (`../02-exe-internals/allocations-and-memory-map.md` 6) `[C: the PR's
  startup function stores its block count at +0x9C; the layouts agree]`.
- **Live facts already here that agree with the PR** `[L, 2026-11-11, camera-and-picking.md]`: capacity +0x9C =
  **243,200** on a Huge save (128 x 80) and on a Tiny one, and "every tile was a pool tile on both maps (0 constant
  tiles)". 243,200 = (4 x 152) x (4 x (96 + 4)) blocks; at 512 + 256 bytes per block that is 186,777,600 B = 178.1 MiB
  `[C arithmetic]`.
- **`TryReleaseTerrainReserve`** `[C]`: refuses without `MOD_BIN_HOOKS` or the verified symbols; refuses `busy` while a
  pool still holds blocks (size != 0, the last game not shut down); else resizes both pools to 0 with the EXE's own
  resize (frees the arrays) and logs `Exe: TryReleaseTerrainReserve: freed ...` to `CustomMods.log`. The EXE then
  allocates exactly what the next map needs when it builds it (the grid init grows the pool to the map's block count).
  No thread check.
- **`TryCompactTerrain`** `[C]`: refuses without `MOD_BIN_HOOKS` or the symbols, and `not_ui_thread` on the core
  thread. Then for the height grid, then the kind grid: only on a grid exactly as the EXE's map build leaves it (every
  entry in the pool, one block each, none free, live = size), else `unavailable` and nothing changed. Each block whose
  texels are all equal becomes inline; the others are moved to the front in order; size and live are set; the pool is
  shrunk with the EXE's resize to kept + spare (heights: max(256, 2 %); kinds: one spare per inline block whose height
  lets the marsh stamp write it, because the EXE grows a full pool by doubling during play and an allocation failure
  there writes past the old array). If the resize could not allocate, the old capacity is written back. Debug builds
  hash every texel before and after. One log line with blocks, capacities, KB freed and ms.
- **The address table** `[C]`: one data symbol, nine offsets, two pool resize functions, the grid init, the byte texel
  setter and the marsh stamp site, with 21 run-time checks; columns for build 26577625 (DX11, DX9, Tablet) only, as all
  of upstream's table (`multiplayer-missing-dlc.md` 4.1). Build 4390913 is an unknown EXE to it.
- **D228** `[C]`: no write to `.text` or `.rdata`; heap fields of the EXE's object, the EXE's own allocator through its
  resize function. It is a data-write-plus-EXE-call feature, the D136/D144 class, not a code write.

## 2. The x64 line: what the code does in the server `[C unless marked]`

- **The define.** `tools/x64-dll/build.py` line 101 puts `VP_OUT_OF_PROCESS` in `SHARED_PREDEFS`, so every x64
  configuration (debug, release, fast, pgo-instr, release-pgo) has it. The x64 build compiles `Exe/CvExe.cpp`,
  `Exe/CvExeApi.cpp`, `Exe/CvExeBuild.cpp` and `Exe/CvExeSymbols.cpp` (the fork's `build_vp_clang.py` lines 152-155 at
  the pin, read by `build.py` `read_cpp_list`).
- **The guards at the x64 pin `b2690b0e1`** (deps/dll.lock; the release pin `x64-vp55-0.1b7` `35ed84e90` has the same
  `Exe/`, `CvDllGame.cpp` and `CvDllContext.cpp`, `git diff --stat` empty): `CvExeApi.cpp`, `CvExeBuild.cpp`,
  `CvExeSymbols.cpp` are wrapped whole in `#if !defined(VP_OUT_OF_PROCESS)` (line 5 of each). `CvExe.cpp` has three
  regions: the in-process helpers inside the anonymous namespace (lines 46-273), an out-of-process branch of `Exe::`
  stubs (lines 287-378: "Every feature answers as for an unknown EXE, and nothing reads or writes another module's
  memory", each `Can*` = `MOD_BIN_HOOKS ? unsupported_exe : bin_hooks_off`, each `Try*` = `Refuse(...)`, one
  `CustomMods.log` line), and the in-process definitions (`#else`, lines 378-1230). Port commit 47c6a3ce6
  (`x64-dll-port.md`, the master port table).
- **`MOD_BIN_HOOKS`** is a run-time option, not a macro switch: `CustomMods.h` line 42 `gCustomMods.isBIN_HOOKS()`,
  default `BIN_HOOKS` = 1 in `(1) Community Patch/Database Changes/NewCustomModOptions.xml` line 32. So in the server the
  stubs answer `unsupported_exe`.
- **The PR on the pin.** Cherry-picked with `--no-commit` onto `b2690b0e1` in a scratch worktree: both commits apply
  with no conflict. Every hunk of `CvExe.cpp` lands in an in-process region: the two symbol lists (patched lines 144,
  155) and `CanMarshWriteBlock` / `CompactTerrainGrid` (359, 405) inside the namespace's `#if !defined(...)` that ends
  at 601; the four `Exe::` definitions (946-1035) in the `#else` branch after 706. `CvExeApi.cpp`'s accessors fall inside
  its whole-file guard (lines 202-272 of 491). The out-of-process branch (615-706) gains nothing.
- **So a straight take does not link** `[C reading; I: not built]`: `CvExe.h` declares `CanReleaseTerrainReserve`,
  `TryReleaseTerrainReserve`, `CanCompactTerrain`, `TryCompactTerrain` unguarded; `CvDllGame.cpp` lines 301 and 514 and
  `CvDllContext.cpp` line 986 (patched) call two of them unconditionally; no out-of-process definition exists, so
  lld-link reports unresolved externals. A take needs four stubs in the out-of-process branch.
- **Would it touch EXE addresses in the server?** No. With the define, none of the PR's address code is compiled. It
  could not be compiled for x64 without the define either: it casts pointers to `DWORD` and calls `__thiscall`
  function pointers, x86-only constructs. The out-of-process `GetBuildName()` is "Unknown" and nothing resolves
  `ExeSymbols` in the server; there is no EXE image in `server.exe` to read. No wrong-process write is possible.
- **Would the calls run in the server?** Yes, through the stubs: `ICvGame1::Init`, `ICvGame1::Read` and
  `ICvGameContext1::SetGraphicsInitialized` are engine-to-DLL calls the proxy forwards to the server
  (`proxy/model/policy-table.tsv` line 957, `sync`; `proxy/model/exe-call-verdicts.tsv` lines 617, 654, 807, verdict A,
  seen in live journeys), and the server calls `SetGraphicsInitialized(true)` itself in its headless set-up
  (`server/src/srv_main.cpp` line 856). With `Refuse`-style stubs each new game or load writes two
  `Exe: ... refused: unsupported_exe (Unknown EXE)` lines to `CustomMods.log`; silent stubs write none.
- **Benefit in the server: none.** The server holds no copy of the EXE's pools; its own height field is the composite's
  C5HF copy in 64-bit memory (`../05-graphics-composition/live-terrain.md` P1).

## 3. The i0 line `[C unless marked]`

- The i0 pin `536ab00f1` (deps/i0.lock; release pin `i0-vp55-0.1b7` `74b8a6bf1`, same files) has the in-process
  `Exe/` module without out-of-process guards (its four `Exe/` files differ from x64's only by them). Both PR commits
  cherry-pick onto it with no conflict, and the helpers they use exist there (`IsReadable`, `ReadDword`,
  `ExeSymbols::IsResolved`, `ThisCall`, the reasons `busy`, `not_ui_thread`, `unavailable`).
- Its `CvExeBuild.cpp` knows only build 26577625's three PE stamps (6AF3837D, 6AF3818F, 6AF385BA). On 26577625 the code
  would run in the EXE as upstream tested it; on 4390913 it refuses as an unknown EXE.
- **The i0 DLL does not reach players**: with the patch off the player runs Vox Populi's own 32-bit DLL, and the i0 pin
  serves the release take's tests (stock arms, parity, save tests) (`../06-tooling-and-workflows/known-crash-causes.md`,
  fact 1). Its value is to behave as stock with known fixes. Compaction would change the EXE field the stock-route
  live-terrain tools assume (every tile pooled; `fieldwrite.py` and the 4905 writer refuse constant tiles,
  `live-terrain.md` 2.4, 8.13), and both halves change the stock memory baseline of the reference arms `[I]`.
- When the x64 line next merges i0 (as every x64 pin does), anything taken into i0 arrives in x64 and needs the stubs of
  section 2 anyway.

## 4. Does the shell keep these arrays under VP64, and can the saving reach it?

- **Yes, the shell keeps them** `[C]`. The reserve is made at app startup before any DLL is loaded (PR comment;
  `allocations-and-memory-map.md` 6), so the proxy changes nothing about it. The EXE still builds the field on every
  load: the composite DLL copies it once per load after `CreateTerrain` into the C5HF section the server draws from
  (`shell/composite/shell_composite.cpp` lines 2771-2780), and the EXE's own readers (`HexToWorld`, flags, picking,
  unit placement) use it, which is why rule R4 (D132) keeps it as the placement reference. D80 moved the drawing to the
  server, not this data.
- **Size of the waste, by map** `[I: arithmetic from the layout above, assuming the map build grows a freed pool to
  exactly the map's blocks, as the PR describes]`. Blocks = 4W x 4(H + 4); 768 B per block:

  | Map (plots) | Blocks | Pools for the map | Freed by part (a) alone |
  |---|---|---|---|
  | Duel 40 x 24 | 17,920 | 13.1 MiB | 165.0 MiB |
  | Tiny 56 x 36 | 35,840 | 26.3 MiB | 151.9 MiB |
  | Small 66 x 42 | 48,576 | 35.6 MiB | 142.5 MiB |
  | Standard 80 x 52 | 71,680 | 52.5 MiB | 125.6 MiB |
  | Large 104 x 64 | 113,152 | 82.9 MiB | 95.2 MiB |
  | Huge 128 x 80 | 172,032 | 126.0 MiB | 52.1 MiB |

  Part (b) then frees the single-value blocks (open sea, flat land); upstream's total on Huge is ~134 MB, so about
  80 MB of it is part (b) `[I]`. Maps above 152 x 96 grow the pools past the reserve; part (a) saves nothing there.
- **The only route is the proxy** `[C]`: on the product route the proxy is the one VP64 module inside the EXE's process
  (`upstream-13406-product.md` 0 item 3). It sees all three triggers: `ICvGame1::Init` and `ICvGame1::Read` before it
  forwards them, and `SetGraphicsInitialized(true)` (the proxy already has local hooks on `ICvGameContext3`,
  `proxy/src/proxy_hooks_local.cpp` line 190). Precedents: #13406 as `[Renderer] UiDrawListGrowth` (0487: EXE allocator
  calls by address, heap fields written) and the force-resync flag (5125: a `.data` byte through the build table).
- **Within the rules**: D228, no code byte: met by the design (heap fields and the EXE's own resize). D136/D144 allow an
  EXE call by address with the word given for it; D170 says any EXE height-field write or EXE call goes to the MC first:
  **this port needs the MC's word before code**. D202: the addresses come from the local build table for both builds
  (4390913 and 26577625), checked by pattern and PE stamp; the proxy reads none of upstream's columns. D83: written from
  this description, not from the PR's code; its GPL source may be read for behaviour (D332's clean-room rules apply to
  closed libraries, not to the DLL source), but our proxy is our own code.
- **Part (b) conflicts with VP64 today** `[C]`:
  - The server's live terrain writer (D170/D173, always on) writes windows into this field and **refuses any window that
    touches an inline tile**: `server/src/render/srv_liveterrain_exefield.cpp` lines 527-530 ("a constant tile is never
    written"), called from `srv_liveterrain_scene.cpp` line 748. After a compaction most sea and flat tiles are inline,
    so most live changes (every coast change) would wait for a reload. The writer would have to give an inline tile a
    pool block (free chain or append within capacity) from a spare the marsh stamp does not count on, or the byte pool
    can be forced to grow during play, the failure the PR's spare rule exists to avoid.
  - The composite's tap reads inline entries correctly (`shell_composite.cpp` lines 2919-2929, 2847) but refuses a layer
    with pool size 0 (line 2913), which an all-uniform layer after compaction would have `[I: possible on a tiny
    all-water map only]`. It runs on a worker thread some frames after the ready byte; a compaction on the main thread
    must finish before it copies, or the tap's change check must catch it `[I]`.
- **Part (a) has no such conflict** `[I]`: it changes only capacities while no map exists; after the map build every
  block is pooled exactly as today, so the tap, the live terrain writer and the stock readers see what they see now.

## 5. Recommendation

- **x64 line: leave out.** It brings nothing to the server, and taken as is it does not link. If the pins move onto an
  upstream master that has merged #13810 (D348), add four stubs to the out-of-process branch of `Exe/CvExe.cpp`: the
  named guard is `#if defined(VP_OUT_OF_PROCESS)` stubs for `Can/TryReleaseTerrainReserve` and `Can/TryCompactTerrain`,
  returning `MOD_BIN_HOOKS ? REASON_UNSUPPORTED_EXE : REASON_BIN_HOOKS_OFF` without a log line (they run at every game
  start and load, unasked; the other stubs log because Lua asked). Check by building x64 debug and release.
- **i0 line: leave out.** The i0 DLL does not ship; it is the stock reference, and the PR changes the stock field and
  memory the reference arms measure. Revisit only if upstream merges it and a VP release carries it (then the patch-off
  path runs it on 26577625 inside Vox Populi's own DLL, without our doing).
- **The shell: take part (a) into the proxy** as a follow-up ticket (draft below), after the MC's word (D170). Do not
  port part (b) until the live terrain writer can un-inline tiles safely; file that as a second ticket only if part (a)'s
  measured gain leaves a need.

## 6. Draft: the follow-up take ticket

> **Title**: Proxy: free the EXE's 178 MiB terrain pool reserve before each game (upstream #13810 part one, VP64 route)
>
> **Why**: the EXE reserves its terrain texel pools at startup for a 152 x 96 map (243,200 blocks, 178.1 MiB) and keeps
> them all session; a map needs 13-126 MiB of it (Duel to Huge). Upstream #13810 frees the reserve from the DLL, which
> under VP64 runs in the server and cannot reach the EXE (research/03-dll-engine-boundary/upstream-13810-terrain-memory.md).
> The proxy is inside the EXE's process and sees the same triggers.
>
> **Needs before code**: the MC's word under D170 (EXE call by address into the terrain pool resize, writes to the
> GridHeightmap pool fields), as 0487 had under D136/D144.
>
> **Scope**: (1) build-table rows (`exebuild/symbols/proxy.tsv`, local tables per D202) for the GridHeightmap object's two
> pools (array, size, capacity), the two pool resize functions and one cross-check site that ties them to the object
> (the startup call site), carried to 26577625 by `gen_table.py`; patterns checked at run time with the PE stamp and
> SizeOfImage. (2) In the proxy, on the EXE's main thread, before forwarding `ICvGame1::Init` and `ICvGame1::Read`:
> if both pools have size 0 and capacity > 0, call each pool's resize with 0; else do nothing. Any unknown build, failed
> pattern or non-empty pool: nothing written, one log line per session. (3) Option `[Memory] FreeTerrainReserve`
> (D255: a change to stock behaviour gets a key), default 1 once the live checks pass; the installer lists it.
> (4) Usage line per load in the proxy log: blocks and MiB freed, the capacity the map build then made.
> No code byte (D228), no decompiler text (D83), written from the research file's description, not from the PR's code.
>
> **Acceptance**: offline unit test against a fake EXE image (layout mismatch, unknown build, non-empty pool, resize
> that fails); ASan once (COMMON 9). Live on both builds (4390913 and 26577625, DX11): Huge and Standard loads, a second
> load of a larger map from a running game, a new game after a load; the private-bytes and lowest-free-address-space
> drop matches section 4's table within 5 %; game state identical to the option off over 10 turns (D164 like with like);
> the composite's tap and a live terrain change (D170) still pass on the loaded map. No change in the server.
>
> **Not in scope**: part two of #13810 (inline single-value blocks): it conflicts with the server's live terrain writer,
> which refuses inline tiles (srv_liveterrain_exefield.cpp 527-530); a separate ticket if part one's gain is not enough.
>
> **Priority**: p5 (memory of the shell, D303 order: after user bugs; near the frame-rate work). **Estimate**: 6-10 h.
> **Touches**: `proxy/src/` (a new `proxy_terrainpool.cpp`), `exebuild/symbols/proxy.tsv`, `options/`, the installer's
> option list, `research/03-dll-engine-boundary/upstream-13810-terrain-memory.md` (as built).

## 7. Not verified

- No build: the x64 link failure of a straight take is read from the source, not seen.
- No live run: the saving table is arithmetic; the claim that the EXE's map build grows a freed pool to exactly the
  map's block count is the PR's description, not measured here. *(2026-12-07, ticket 5297: now `[C]` from the EXE's
  grid set-up, section 8.2; the live numbers are in section 8.5.)*
- The thread on which the EXE calls `ICvGame1::Read` during a load was not checked; the PR's release function has no
  thread check, and the proxy port should run it only on the EXE's main thread. *(Ticket 5297: section 8.5.)*

## 8. As built: the proxy's free of the reserve (ticket 5297, impl-5297a, account A, 2026-12-07)

The MC's word under D170 is in the ticket (`tracker/issues/5297-proxy-free-terrain-pool-reserve.md`). Branch
`task-5297-terrain-reserve`. Written from this file's description and the EXE read below, not from the PR's code (D83).

### 8.1 The EXE's reserve and the pools `[C]`

Read of build 4390913 with the analysed Ghidra project (runbook "A headless Ghidra read of build 4390913"; a copy under
`C:/c5-64bit-work/5297/ghidra`, output in scratch only, D83) and the golden DX11 EXE's bytes, 2026-12-07 08:1x EST.
VAs of 4390913:

- **App start-up** `0x476018`: `mov ecx, 0xD91270` (the GridHeightmap object, `shell.tsv` `cam_grid`), `call 0x64C620`
  with the count computed just before from the largest supported map (section 4: 243,200 for 152 x 96). One such call
  site in the EXE (byte search of `mov ecx, imm32; call` to it on build 26577625: 1).
- **The reserve function** `0x64C620` (thiscall: object, count; `ret 4`, 46 bytes): stores the count at **+0x9C**; then
  for the height pool at **+0x28** and the byte pool at **+0x68** (each `{ array, size, capacity }`, so the capacities
  are **+0x30** and **+0x70**): if the capacity is below the count, the pool's resize with the count. So +0x9C is the
  reserve count, not a pool's capacity (camera-and-picking.md's "+0x9C capacity 243,200" is this count; on a stock
  session the pool capacities equal it).
- **The two resize functions** `0x5D73A0` (height pool, 512-byte blocks) and `0x6CFE10` (byte pool, 256-byte blocks):
  thiscall (pool, n), `ret 4`, look-alikes that differ only in the block shift (`shl 9` / `shl 8`) and their call
  operands. Behaviour: size = min(size, n). For n != 0: allocate n blocks with the EXE's aligned allocator
  (`uid_malloc_aligned` 0x813A80, alignment 4), store capacity = n before the null check, on success copy `size`
  blocks, free the old array (`uid_free_aligned` 0x813CF0) and store the new one; on failure restore the old size and
  keep the old array **with capacity n** (the hazard the PR's spare rule is about). For **n == 0**: capacity 0, free the
  array, array 0. It cannot fail for 0.
- The callers of the resizes are only the reserve function and the grid set-up of section 8.2 (references, Ghidra).

### 8.2 The map build grows a freed pool to exactly the map's blocks `[C]`

`GridHeightmap::Init` `0x47E350` (callers 0x709B50 CreateTerrain, 0x40B410, 0x74D1A0) computes blocks = (samplesY/16)
x (samplesX/16) and calls each layer's set-up (`0x798CB0` height, `0x5F84D0` byte). Each set-up sets width and height
0, frees the directory, sets the free head to 0x0FFFFFFF, **size 0 and in-use 0**, then **resizes the pool to the
block count only when the capacity is below it**; then it allocates a new directory and marks every entry constant
(state 1) with the default value. Back in Init every constant entry is given a pool block (0x654550 / 0x62D490, the
block allocators) and filled, so after Init every block is pooled and size = in-use = blocks (camera-and-picking.md's
"0 constant tiles" live). Consequences:
- After a free (capacity 0) the set-up allocates exactly the map's blocks: the table of section 4 holds as arithmetic,
  with no spare block.
- Without a free (capacity 243,200) no resize happens and the reserve stays.
- A second, larger map in the same session grows the pool to its own count; a smaller one keeps the larger capacity.
- No pool block is added during play in stock (every entry is already pooled), so the missing spare does not reach the
  allocator's doubling path; part two of #13810 (inline blocks) would change that.

### 8.3 What the proxy does (`proxy/src/proxy_terrainpool.h`, `.cpp`) `[C, code]`

- **Hooks**: `ProxyHook_ICvGame2_Init` and `ProxyHook_ICvGame2_Read` run `ProxyTerrainPool::BeforeGame` and then
  forward the call unchanged (`ProxyFwd_`); `ProxyHook_ICvGameContext3_SetGraphicsInitialized` forwards, then with
  `true` writes the usage line (`AfterMapBuild`, reads only). A spin lock serialises the three.
- **Option** `[Memory] FreeTerrainReserve` (id 59, table default 0, D255; `docs/OPTIONS.md`; the installer's page lists
  it in its own `[Memory]` section). Off: one line per session, nothing read.
- **Main thread only**: the hook runs only on the proxy's ui channel (the boot thread, which called
  `DllGetGameContext`); elsewhere one line per session naming the thread, nothing read or written.
- **The image check** (once per module base, one line): known build (PE stamp + SizeOfImage), seven symbols carried
  (`cam_grid`, `tpr_startup_site`, `tpr_reserve`, `tpr_resize16`, `tpr_resize8`, `uid_malloc_aligned`,
  `uid_free_aligned`), four patterns: the start-up site (`B9 R(cam_grid) E8 C(tpr_reserve)`) ties the object to the
  reserve function; the reserve function's whole body ties the offsets +0x28, +0x68, +0x9C, the capacity reads (+8,
  +0x70) and both resize functions (C tokens); each resize function's body to its zero path ties its block shift, its
  allocator and its free (C tokens), and the n == 0 path (capacity 0, free, array 0). Any failure: `terrainpool: off:
  <why>`, nothing written for the session.
- **Before a game**: read both pools and their layers' in-use counts (+0x24, +0x64). Refusals, each one line per
  session: fields out of bounds (size above capacity, capacity above 16 M blocks, an array 0 with capacity) =
  `layout`; any size or in-use != 0 = `busy` (a guard: never met live. *Corrected 2026-12-07 after the live runs (8.5):
  at a second game's `ICvGame1::Read` or `Init` in one EXE session the EXE has already emptied both pools (size and
  in-use 0, the last map's capacity kept), so the proxy frees that capacity; was "the last game's map is still built:
  a second load from a running game".*)
  No capacity in either pool = `empty` (silent). Else each pool with capacity is resized to 0 by its EXE resize
  (thiscall through `__fastcall` with an unused EDX) and read back: array, size and capacity must be 0, else `FAILED`
  and off for the session (the byte pool is not touched after a failed height pool). One line: `terrainpool: freed
  before ICvGame1::Read: height N + byte N blocks, X MiB (the start-up reserve count N; free k of this session)`, with
  the process's private bytes and free address space just before and after the two calls.
- **After the map build**: `terrainpool: usage: the map build made height s/c + byte s/c blocks (size/capacity), X MiB;
  Y MiB freed before it; without the free the pools would hold S MiB (the start-up reserve or the session's largest
  map), so the EXE holds Z MiB less`, or `nothing was freed before it (busy|empty)`. S is per pool the larger of the
  reserve count and every capacity seen this proxy boot (the EXE only grows a pool), so Z = S - X. *Corrected
  2026-12-07 (commit d823ef065): Z was Y - X, which said 0.0 MiB for a Huge map after a Standard one (27.2 MiB true).*
- No code byte, no import slot (D228): an EXE function called by address after the check, and reads of the object's
  fields; the EXE frees with its own free. The server is unchanged.

### 8.4 Build table `[C]`

Rows `tpr_startup_site` 0x476018, `tpr_reserve` 0x64C620, `tpr_resize16` 0x5D73A0, `tpr_resize8` 0x6CFE10 in
`exebuild/symbols/proxy.tsv`; `proxy/src/proxy_terrainpool.h` in `exebuild/patterns.txt`. `gen_table.py --identity`:
316/316 patterns OK, 502 symbols. The carry to 26577625 first refused (`tpr_resize16` ambiguous: its first 16 masked
bytes stand twice, it is the look-alike of `tpr_resize8`; exe-build-table.md 3). The answer in the local
`<exe_tables>/26577625/hand-review.tsv` is the reserve function's first call target, checked on the golden copy (the
reserve function found once by its bytes; its first call lands on the matcher's caller-vote candidate, its second on
the carried `tpr_resize8`); then 316/316 patterns OK on 26577625 (the C tokens confirm both calls), 502 of 502 carried.
No 26577625 address here (D202).

### 8.5 Tests and live numbers

**Offline** `[C]`, 2026-12-07 08:39-08:57 EST (GAP 5297 part 1, workstation, `C:/c5-64bit-work/5297/scripts/gap1.sh`):
- `proxy/tools/test_proxy_rt.py --only-terrainpool --asan`: `terrainpool_unit: 262/262 checks passed on 2 build layouts`
  (4390913 and 26577625 from the local tables), the `--expect-fail` negative, and the same under MSVC
  `/fsanitize=address` (x86) with the canary caught; 9/9 runner checks.
- Options `test_options.exe` 1632/1632 on x86 and x64 and under `options/test_asan.py`; installer
  `tools/installer/tests/test_options_schema.py` 35/35 (`[Memory]` sits between `[Compatibility]` and `[Shell]` on the page).
- `tools/exebuild/tests`: `test_call_target_pattern_refuses_a_swap` now counts five BAD rows (the destructor's three and
  `tpr_resize16` / `tpr_resize8`, whose `C(uid_free_aligned)` also refuses the swapped answers). Two failures there are not
  this ticket's: `test_no_generated_table_is_tracked` and `test_a_table_json_cannot_be_staged` see the tracked
  `tools/ifcat/static/hand-review.tsv` (5300) as a forbidden table file, on main too.
- Builds: server+proxy for VP 5.5 (beta 7's pin 35ed84e90 `--unlocked`, reused deps) 112 s, VP 5.4.8 (e11d5b9ef) 251 s;
  the proxy model unchanged.

**Live** `[L]`, 2026-12-07 09:26-11:06 EST (GAP 5297 part 2), DX11, the product path (ServerRenderer = 1; this branch's
proxy and composite with the server of the same build, laid by `server/evidence/0600/lay.py`; `server/evidence/5297/
drv_5297.sh`, runbook 4.39): build 4390913 on c5h-a (VP 5.4.8 mods form, proxy 7459a1e8 of 26064648b), build 26577625
on c5h-55-c (VP 5.5 mods form, proxy 0bce70f6 of d823ef065, which has the corrected usage line). Saves: 5.4.8
TS0438-M-T150 (79 x 53) and TS0438-H-T300 (140 x 88); 5.5 REL55-TINY_0008 (Tiny), HI-KIT-MEDIEVAL-LARGE-55-T200 (87 x 59)
and VP55-HUGE_0350-B (128 x 80); copies with their own names. Work folders `C:/c5-64bit-work/5297/live-<inst>` (not in git).

- **Thread**: every free and usage line came from the proxy's boot thread (the thread of its `boot:` lines; in proxy
  boot 2 the same thread); `not_ui_thread` was never logged. 8.6's open question is answered: `ICvGame1::Init` and
  `Read` reach the proxy on the EXE's main thread on both builds.
- **The free** (each start of a game with the option on): the first game of a proxy boot frees the start-up reserve,
  243,200 + 243,200 blocks = 178.1 MiB, on both builds, before `ICvGame1::Read` (a load) and before `ICvGame1::Init` (a
  new game: 26577625, a fresh Standard Continents game; 4390913, PLAY NOW after a load, which freed the loaded map's 72,048 blocks). The process's own counters around the two calls: private bytes
  -178.5 MiB and free address space +178.2 or +178.3 MiB every time (the largest free block unchanged: the arrays were
  not the largest block). A second game in the same EXE session (the game menu's load, or Exit to Main Menu + proxy
  boot 2 + PLAY NOW) found both pools already emptied by the EXE (size and in-use 0, the last map's capacity kept) and
  freed that capacity: 52.8 MiB (79 x 53) and 64.2 MiB (87 x 59), private bytes -52.9 / -64.4 MiB, free +52.8 / +64.3.
  `busy` and `empty` never occurred.
- **The map build** made exactly section 4's block count for every map: 4W x 4(H + 4) per pool. 79 x 53 -> 72,048
  (52.8 MiB), 140 x 88 -> 206,080 (150.9 MiB), Tiny -> 35,840 (26.3), 87 x 59 -> 87,696 (64.2), 128 x 80 -> 172,032
  (126.0), Standard 80 x 52 -> 71,680 (52.5), Duel 40 x 24 -> 17,920 (13.1). So the EXE holds, against its reserve,
  125.4, 27.2, 151.9, 113.9, 52.1, 125.6 and 165.0 MiB less (the 4390913 proxy, older than d823ef065, printed 0.0 and 39.6 for its second games; the figures here are by the corrected rule): section 4's table to the 0.1 MiB where the map is in it
  (Tiny, Standard, Huge, Duel).
- **Whole-process A/B** (one sample 60 s after the load screen closed, an off session against an on session with the
  same steps; `mem.jsonl` in the work folders), off minus on, expected = the saving above:

  | Build, case | Private bytes | Free address space | Expected |
  |---|---|---|---|
  | 4390913, 79 x 53 first load | 130.5 (+4.1 %) | 129.4 (+3.2 %) | 125.4 |
  | 4390913, 140 x 88 first load | 27.7 (+1.8 %) | -20.6 | 27.2 |
  | 4390913, 140 x 88 after 79 x 53 in game | 29.3 (+7.7 %) | 34.4 (+26 %) | 27.2 |
  | 26577625, 87 x 59 first load | 106.3 (-6.7 %) | 113.3 (-0.5 %) | 113.9 |
  | 26577625, 128 x 80 after 87 x 59 in game | 44.8 (-14 %) | 52.5 (+0.8 %) | 52.1 |
  | 26577625, 128 x 80 first load | 52.9 (+1.5 %) | 20.1 | 52.1 |

  Within 5 % in 6 of 12 cells. The rest is session-to-session spread of single samples (other allocations of the
  load differ by up to about 30 MiB in free address space and 8 MiB in private bytes between two sessions of the same
  steps); the free itself matches to 0.3 % in the in-process counters every time, and the capacity the build makes is
  exact. A tighter whole-process figure needs repeated pairs (PERFORMANCE.md statistics); the lowest free address space
  over a session was not sampled.
- **Game state** (D164, E1 10 turns, `tools/d10/statscmp.py`): option on against off IDENTICAL on 4390913
  (TS0438-M-T150, turns 150-160: 15 tables, 32,293 rows) and on 26577625 (REL55-TINY_0008, turns 8-18: 15 tables, 1,574
  rows).
- **Composite and live terrain**: the composite's height-field tap READY on every load of both arms (FAILED 0),
  including the 140 x 92 and 128 x 84 tap areas after an in-game load; the server's live terrain writer wrote a
  plot raised to hills on the freed path (4390913: 1 rect, 672 tiles; 26577625: 1 rect, 1,020 tiles), nothing refused.
- **Found on the way, not this ticket's**: a new game on a smaller map after a load in one EXE session ends in
  `render-decals` with the option on AND off (known-crash-causes.md K66, ticket 5342).
- **Not run**: the 5.4.8 copy with the corrected usage line (its proxy predates d823ef065; the corrected figure for its
  second games is reproduced by the 26577625 runs and the unit test), a `busy` pool live, Duel or Huge as the second
  map on 26577625.

### 8.6 Not verified yet

- *Answered 2026-12-07 `[L]` (8.5): both calls arrive on the main thread on both builds. Was: "The thread of
  `ICvGame1::Init` and `ICvGame1::Read` on the product route ... `[I]` the load runs on the main thread".*
- The shipping default of `[Memory] FreeTerrainReserve` (the table default is 0) is the owner's (D255).
- Whole-process memory to 5 % needs repeated A/B pairs; one pair per case is in 8.5.

## 9. Part two by the VP64 route: the one-value blocks packed (ticket 5780, impl-5780, account B, 2026-12-18)

"Packed" here means: directory state 1, the value in the entry, no pool block ("inline" in sections 1 to 8). The idea and the
facts of the form are JohnsterID's (#13810); the code is ours, written from this file (D83).

### 9.1 Who writes the field in play, and how readers read it `[C]`

Ghidra read of build 4390913, 2026-12-18 18:3x EST (output local). VAs of 4390913:
- The kind setter `0x775130` and the height setter `0x5A3490` (thiscall: layer, value, sample pair) both handle a packed block:
  state 0 first, then a block from the allocator, filled with the entry's old value, then the index into the entry. No caller writes
  a pool block without them. In play only the marsh stamp `0x6B5A50` calls one (kinds, heights strictly between 13,000 and 18,000);
  adding and removing a marsh are the same routine (callers 0x630B70 and 0x7620B0). Heights are never written in play by the EXE.
- The allocators `0x654550` / `0x62D490`: the free chain's head first; else the block at `size`; when `size` = capacity the pool is
  doubled first (`0x412C00` / `0x5AC1F0`). A doubling that cannot allocate restores the capacity and returns, and the allocator then
  writes one block past the array: the hazard behind the marsh reserve.
- Every read compares the entry's state word first and loads the value or index after it (getter `0x5BCE00` by its listing; the marsh
  stamp's own height read the same). So an entry may change from packed to pool in one aligned 8-byte write under a reader: at
  worst that one read gives the low 16 bits of the index as a height. The other direction is unsafe in play: a reader that has
  seen "pool" would use the value as an index and read past a shrunk pool. Rule: **in play no entry ever goes from pool to
  packed**, not in a roll back either.
- Nothing reads a whole pool as texels except by the directory: the dense export `0x493DD0` (no callers) goes by the entries, the
  resize copies `size` blocks as bytes, the static destructor frees. So marked spare blocks are never seen as texels.
- Readers of heights reached through `[0xD90FC4]`: HexToWorld `0x6851C0` > `0x6D8B60` > `0x5BCE00` (24 callers: Lua, flags, unit and city
  placement, picking), and the functions that step over it. Which thread each runs on was not traced `[I: the main thread]`; the
  writer's order does not depend on it. A unit keeps the height it read until its next move (live-terrain.md 2.4), so the
  one wrong read can stay visible that long; the same unit stands on its old height after every live change anyway.

### 9.2 The server's live terrain writer handles packed blocks (half 1) `[C]`

`srv_liveterrain_exefield.cpp`; was: "a constant tile is never written", the whole window refused.
- **Where a pool block comes from**: spare blocks the proxy leaves inside each pool (below `size`, counted in use, named by no
  entry, not in the free chain), each starting with a 16-byte mark (`proxy/include/vp_terrainspare.h`: magic, layer, index). The EXE's
  allocator cannot hand one out, the server changes no counter, and it finds them by the directory and the marks at each call: no
  channel between proxy and server, and a restarted server finds them too.
- **One window**: a packed block's old content is its value (compared with the server's field as before). New content of one value:
  only the entry's value is written. Mixed content: a spare is taken. A packed kind block whose heights come into the marsh range
  for the first time also takes one, because the proxy's reserve did not count it. Order: texels into the pool blocks, read back;
  the entries re-read (a marsh stamp meanwhile = roll back); then each entry in one 8-byte write (two halves, value side first, when
  the directory is only 4-byte aligned); read back. Too few spares: refused before any write, LOUD, the change waits for the reload.
- **The window that stays**: whether the EXE's main thread is held while the server writes is not shown, so a marsh stamp could fall
  between the last check of an entry and its flip. Its effect: the marsh kinds of that one 16 x 16 block in the EXE's field are lost
  and one pool block is unused until the next load; heights cannot be hit (no writer in play), nothing can crash (MC-B #49076, #49079).
- **Roll back**: an entry that already names its spare goes on naming it, and the block gets the old value in every texel.
- The kind pool's `size` may grow during a call (a marsh stamp elsewhere); a moved pool is still "the object changed".

### 9.3 The proxy packs after the map build (half 2) `[C, code]`

`proxy/src/proxy_terrainpack.h`, called by the `SetGraphicsInitialized(true)` hook of `proxy_terrainpool.cpp` after its usage line, on the
main thread; key `[Memory] PackTerrain` (id 63, default 0), its value taken when the game is started or loaded. No new EXE address:
the image check, `cam_grid` and the two resizes of section 8. The steps, the order (kinds first, so that the moment with two
copies costs about the new kind pool, not the new height pool) and the refusals are in the header's comment. Differences to
upstream: the order, the spares (tiles / 32, 1,024 to 8,192 per pool), 256 free height blocks instead of 2 %, the check of the largest free
address block, a hash of every texel before and after in every run.
- **Other threads at that moment**: every map-build writer on a job thread is waited for inside CreateTerrain `[C]`; a search of the job vtables'
  bodies (18 slots, build 4390913) for a path to the two getters found none, but it misses virtual calls and functions Ghidra has not made `[I]`.
  Hence the live probe of 9.5.
- **The marsh reserve costs part of the gain**: one free kind block per packed kind block with a height in the marsh range. On tapped
  fields (`server/evidence/5780/packcensus.py`): 128 x 80 (172,032 blocks): one value in 120,244 height and 155,105 kind blocks =
  96.6 MiB; reserve 24,889 blocks = 6.1 MiB. 56 x 36 (35,840 blocks): 18.8 MiB, reserve 1.2 MiB.
- **The next map**: the EXE empties directory and pools before it and its set-up marks every entry packed and fills it again (8.2), so a
  packed map leaves nothing behind.
- **Upstream's own code cannot meet this one in a process** `[C, the merged CvExe.cpp]`: it runs inside the 32-bit DLL in the EXE. With the
  patch on there is no 32-bit DLL in the EXE (the proxy stands in its place, the DLL runs in the server, where our fork's out-of-process
  branch compiles the EXE part to nothing and needs the stubs of section 5); with the patch off there is no proxy. If both ever ran, the
  second would find the pools not as a map build leaves them and do nothing.

### 9.4 Who reads or writes the EXE's field in our code `[C]`

| Code | Reads packed blocks? |
|---|---|
| `shell/composite/shell_composite.cpp` `TapReadBand`, `TapCheckDir` (the tap, once per load) | yes; a layer with pool size 0 is refused (never 0 with the spares) |
| `server/src/render/srv_liveterrain_exefield.cpp` (the only writer) | yes since 5780 |
| the EXE's getters under HexToWorld, flags, picking, unit and city placement, `Ice_Reload`, `Waves_Reload` (proxy_livereload) | yes |
| `cut_tap.cpp`, `ice_tap.cpp`, `water_tap.cpp`, `exe_camera.h` | read only the object's header (samples, origin, water height) |
| `proxy_terrainpool.h` | reads only counters |
| the server's bake, fog picture, height queries, picking | work on the tapped copy, not on the EXE's field |
| `render/src/heightfield/heightfield.cpp` `flattenTiles` (tools, tests) | yes |
| `render/evidence/0465/4901/fieldwrite.py` (old test tool) | refuses them |

### 9.5 Live, 2026-12-19 (SLOT 5780, 00:39-03:23 EST) `[L]`

Copy c5h-551-a, EXE build 26577625, VP 5.5.1 with the 43-civ DLL of 0.1b9h1, fork #114's save (turn 645, 180 x 94, 29 majors, 16
city states, 259 cities, 1,766 units), a test build of 0.1b9h1's cut with this change (proxy a2132b41, server 355fcfd3; it also holds the
test probe, which no product source includes). Runs: `server/evidence/5780/runs5780.sh`.

| What | Pack off | Pack on |
|---|---|---|
| EXE private bytes after the load, at rest | 1,890.0 MB | 1,770.6 MB (-119) |
| the same after six live terrain changes | 1,895.6 and 1,895.0 MB (two launches) | 1,785.5 MB (-110) |
| the proxy's own line around the pack | - | private bytes -112.8 MiB, free address space +112.6 MiB |

- **The saving is 112.6 MiB, not the 131 MB of the ticket**: the pools go from 282,240 blocks each to 110,527 (kinds) and 137,477 (heights).
  Of the one-value blocks (233,658 and 153,211) the marsh reserve keeps 53,753 kind blocks (13 MiB) and the live terrain 2 x 8,192 spares (6 MiB).
  Single runs, not a statistic; the proxy's line is the exact number, the process figures have 24 MB of noise.
- **Time**: 13 packs on this map, the largest we have: 375 to 953 ms, median 500 (the aim was under 500: 6 of 13 were over it; another
  game and its server ran on the machine at the time). Once per load.
- **At what moment, and does the player see it** (read 2026-12-19 from run C's kept logs, `server/evidence/5780/packgap.py`, the composite sees every
  Present): all ten packs lie inside ONE frame of the load in which the EXE shows no new picture for 3.8 to 7.2 s, the load screen still up (it closes
  only on its button, and the game's first Update comes 13 to 18 s after the pack). With the pack off the same frame stands too: 5.1 s on the
  same save, 5.0 s on a 128 x 80 map (5811's run). The whole load has six such frames, 55 s together. So the pack makes one
  standstill of the load-screen picture about 0.5 s longer (the probe's 0.4 s is in run C's figures as well) and adds none; in play nothing stands still.
- **Largest free block**: it moved between -27 and +228 MiB per pack, so the pack gives address space, not always one large piece.
- **Every texel the same** by the hash in every load. **Live terrain**: six changes (two lakes, two hills, two flattened hills) gave the same
  SHA-256 of the server's field with the pack off and on, each one; with it on 24 to 139 entries changed per
  window, no refusal, no roll back; a window's write took 5 to 19 ms against 2 to 13 ms. The six changes used 127 height and 230 kind spares of
  8,192 each, so roughly 200 such changes fit between two loads; after that a change waits for the reload (LOUD).
- **Pictures** at the same cameras before and after the changes, pack off against on: in all six pairs the open ground shows no difference;
  what differs is trees, animals, water with its surf and one farm field's furrows (20 random tree layouts per session, `../05-graphics-composition/trees.md`).
- **More loads in one process**: a load from the running game after a packed map packs again with the same numbers (the free of part one
  takes the smaller pools before it: 94.1 MiB).
- **Does another thread read while the pack runs?** The test probe closes the directories and both pools to every access for 0.4 s right
  before the pack and records each thread that touches them; it must catch its own deliberate read to count. **11 loads (2 from the
  menu, 9 from the running game, the reserve kept): no touch by another thread, the own reader caught each time.** No kind of failure line
  in those logs that the runs without the probe do not have. This is strong evidence, not a proof: the static search (9.3)
  is incomplete, and a reader that comes once in many loads would be missed.
- **Ten loads in one process, pack on against pack off** (runs C and O, 2026-12-19; private MB at rest just before each next load, `judge_growth.py`, its
  rule set before run O; corrected: an earlier text said "about 27 MiB more per reload", read before each pack and not at rest):

  | After load | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 |
  |---|---|---|---|---|---|---|---|---|---|---|
  | pack on | 1789 | 1844 | 1866 | 1881 | 1886 | 1927 | 1929 | 1944 | 1960 | 1980 |
  | pack off | 1887 | 1951 | 1938 | 2015 | 2018 | 2052 | 2044 | 2070 | 2083 | 2080 |

  Growth per reload from load 2 to 10: 17.1 MB on, 16.0 +- 24.8 MB off; on minus off 1.1 +- 25.5 MB. **Verdict by the rule: OPEN** (closed by 9.5.1, 2026-12-20) (the off run's own growth was not
  surely above 0 by the mean of its steps). The same growth stands there without the pack, and nothing points to growth of the pack's. The reading after load 3 was taken
  after a pause of 4 min (the driver's false stop; 1987 at the moment of the stop, 1938 after the pause), which widened the interval.
  After the fact, not the verdict: a straight line through the nine rests gives on 16.6, off 18.1 +- 6.2, on minus off -1.5 +- 6.0 MB per reload,
  so at most about 4.5 MB per reload could be the pack's. To settle it: 15 reloads per arm judged by that line (about +- 2.5 MB), one SLOT of 2 h;
  wanted before the key is ever on by default. The pack gives back the same 112.8 MiB at every load.
- **A new game after a packed map, then a load** (run N, 2026-12-19 06:54 to 07:16, VP 5.5.1's standard layout, a save of turn 200, 140 x 88; one launch
  with the start-up reserve freed, one with it kept): load, Exit to Main Menu, MODS, NEXT, PLAY NOW (a new map of the same size, turn 0), load again from the
  running game. All six packs: every texel the same, 250 to 437 ms, 93.6 to 96.4 MiB (120.8 MiB where the reserve was kept: it goes as well, 27.2 MiB),
  no LOUD line of the terrain, no crash record, the second boot in the same process. Pictures looked at: both new games' first view and the same
  coast with a city after both reloads: ground, water, roads and fog whole (the other views show unexplored land only). The reload packs to the same
  capacities as the first load of that save (56,448 and 89,245 blocks).
- **The game is the same** (run D2, 4 turns of one save with the pack off and on, statistics database on): 15 tables, 41,610 rows, identical.
- LOUD lines in run N that are not this change: "decals: in play: an image was refused" in the second proxy boot (also in the first SLOT's run R, the released
  0.1b9h1 files); "ice GRID MISMATCH" when another map of the same size is loaded from the running game (known since 2026-12-11 without this change,
  [server-host.md](server-host.md) 22.7). No run of N's click path was made with the pack off.
- **Not tested**: players' other mods, Wine, a map above 180 x 94, the growth per reload was open here and is answered in 9.5.1.

### 9.5.1 The growth per reload: the pack is not its cause (ticket 5827, 2026-12-19 and 2026-12-20) `[L]`

**Run 2, 2026-12-20 05:49 to 08:26 EST, gives the verdict.** Testbed machine, test copy of VP 5.5.1 (EXE build 4390913), released 0.1b9h1 for 43 civilisations with
the files of `server/evidence/5857/set5857.txt` over it (ticket 5857's mend, so that no load ends the game), fork #114's save c44092be, `FreeTerrainReserve = 0`; pack on
with 30 reloads (job 20261220-054940-7039), then pack off with 15 (20261220-073109-8907), 25 s of rest before each reading. Both exit 0, the copy equal by hash
after each. Judged by the rule frozen before the run (`server/evidence/5827/judge_line.py`, exit 0):

| EXE private memory at rest | Per reload, 95 % interval |
|---|---|
| pack on, loads 2 to 31 | +12.5 +- 0.4 MB |
| pack off, loads 2 to 16 | +14.0 +- 0.7 MB |
| on minus off | **-1.5 +- 0.8 MB: question 1 PASSED, the pack does not add to the growth** |
| pack off, against zero | **question 2 PROVEN: the game with VP64 grows at each reload** |

With the pack on, the largest free block fell by 13.6 +- 2.5 MB a reload (1,572 MB after load 1, 1,030 after load 31), the server's memory went from 4,202 to 4,709 MB. The sag at
load 19 and the last point are in the fit. The intervals assume independent residuals; those of the off arm are not (lag-1 correlation 0.55), so its interval is too narrow.
What grows is read from the heap censuses after loads 2 and 16 (off), 2 and 31 (on), `server/evidence/5827/run2-20261220/census.txt`: in both arms about 1,100 to 1,200 objects of
1,672 bytes and as many d3d11.dll objects a reload (2.2 MB together), about 20,500 `Proxy_ICvPlot1` objects of our own proxy (24 bytes, 0.47 MB), the rest in many small
groups.

**The game without VP64** (32-bit route, same save and copy, 5 loads, job 20261220-085720-3987, not part of the rule): 2,289, 2,318, 2,343, 2,354 and 2,361 MB, **+14.2 +- 12.5 MB a
reload** over loads 2 to 5. With VP64 over the same loads: +17.9 +- 1.7 (pack off), +17.9 +- 7.5 (pack on). So the game grows without us too; four loads are too few to say
whether VP64 adds to it. *(Answered 2026-12-21, ticket 5873, 9.5.2: over 10 loads by the same driver the game without VP64 grows +11.6 +- 2.0 MB a reload,
VP64 with the plot wrappers and the walls given back +11.4 +- 1.3: no measurable difference.)* The 500 MB that the game without VP64 holds more are the known difference of the two routes (`../04-memory-investigation/ownership-and-ceiling.md` 9.1). Part of the growth is the EXE's lost city-wall buffers [I]
(`../02-exe-internals/renderer-handle-pools.md`). *(2026-12-21, 5873: with 5872's mend the 1672-byte and d3d11 groups fall from 1,100 a load (stock) to 612
(VP64 with the mend), so about 490 a load are the walls [I by the difference of two arms]; the "20,500 Proxy_ICvPlot1" were our own plot block's, given back
since 5873; 9.5.2.)*

**Run 1, 2026-12-19 14:06 to 14:56 EST, the pack-on arm only** (no verdict, kept for its numbers):

Set: testbed machine, test copy tb1-551 (EXE build 4390913), released 0.1b9h1 for VP 5.5.1 with the 43-civ DLL, over it proxy 2e7747d8, server
225e2999 (a61036e4f), compositor 2bd0d698 (f174d829b), x64 DLL 65c9bab4; fork #114's save c44092be; `PackTerrain = 1`, `FreeTerrainReserve` as
shipped, statistics log off; each load from the running game, 25 s of rest before each reading, no pause. Tools: `server/evidence/5827/`.

Private MB at rest, loads 1 to 15: 1678.7, 1756.9, 1773.9, 1798.1, 1810.6, 1818.8, 1835.6, 1849.0, 1861.9, 1876.7, 1884.8, 1898.0, 1913.3,
1918.6, 1938.9. Line over loads 2 to 15, per reload, with 95 % intervals:

| Quantity | Per reload |
|---|---|
| EXE private memory | **+13.35 +- 0.67 MB** (residual sd 4.7; first half 15.0, second half 12.3) |
| EXE free address space | -14.95 +- 2.42 MB |
| EXE largest free block | -12.92 +- 2.14 MB |
| Server private memory | +11.58 +- 3.43 MB (4,159 to 4,537 MB) |

All 16 packs gave the same 112.6 MiB. At the last sample 1,321 MB were free, the largest block 1,234 MB; the line reaches 0 at about load 103
(free space) or 110 (largest block), an extrapolation far past the data.

**What it shows:** in this run the game with VP64 and the pack on grew by about 13 MB a reload and was still growing at load 15. **What it does
not show:** how much of that is the pack's (the pack-off arm was not run), and anything about the game without VP64 (that needs stock files). The
server ended the game in the rest after load 16 (another fault: `../05-graphics-composition/city-renderer.md` 13.15), so the arm is cut short and by
the ticket's rule gave no verdict for run 1. Run 2, above, did.

### 9.5.2 What stays at each reload, ours first: the plot wrappers (ticket 5873, 2026-12-21)

**Who keeps the plot wrappers: our proxy, not the EXE** `[C]`, read 2026-12-21 in `proxy/src/proxy_local.cpp` at main eeab00745 (impl-5873). The plot block
(tickets 0951, 5111) answers the EXE's `ICvMap1::GetPlot` with a proxy wrapper over the server's plot object. Every load from the running game moves the
plot generation (`PlotGenBefore`/`PlotGenAfter`, at `ICvGame1/2::Init/Uninit/Read`, `ICvMap1::Init/Uninit/Read` and the four calls of the canonical
generation), and the server registers new plot objects with new handles (`srv_remote_objects.cpp` `PlotBatch`: "the old objects stay alive and registered,
so no handle is ever reused"). Before 5873 nothing of the old generation's wrappers was given back; the comment said "never freed, as every wrapper". Per
plot wrapper made, the 32-bit process kept (VC9 block sizes, 8-byte heap header, 8-byte granularity):

| Census group (5827 run 2, arm o, +per load over loads 2 to 16) | What it is | Size |
|---|---|---|
| `CvGameCore_Expansion2.dll+0x1652C4`, +20,457 | the `Proxy_ICvPlot1` object (vptr + handle, 12 bytes); the 32-bit "CvGameCore_Expansion2.dll" is our proxy; named `Proxy_ICvPlot1` by 5827 | 24 |
| `data 40`, +19,114 | its node in ProxyRt's `g_wrappers` (`std::map<const void*, Handle>`: 3 links + 12 + 2 flags = 28 bytes); the thread pool's `g_local` nodes are the same size `[I]` by size | 40 |
| `data 32`, +18,653 | its handle's node in `g_canonHandles` (`std::set<pair<u32,i32>>`: 3 links + 8 + 2 = 24) `[I]` by size | 32 |
| `data 16`, +18,810 | its `PlotWrap` (pointer + flag, 8 bytes) `[I]` by size | 16 |
| `data block 16781312` (arm o, once), `33558528` (arm p, once) | `g_plotWraps`, the address table of every plot wrapper ever made: 2^20 and 2^21 slots of 16 bytes, doubled at half full | 32 per wrapper, in steps |

Together about 2.2 MB a load plus the table's steps (about 1.2 MB a load on average): roughly a quarter of the 14 MB. The four counts are near equal because
each wrapper makes one of each; `Proxy_ICvPlot1` is the largest because the thread pool's wrappers (made while the plot's pooled one is lent) have no
`PlotWrap`. **The 32-bit DLL without VP64 does not leave the same** `[C]` by the same reading: in process the DLL's `CvDllPlot` wrapper is freed at the
EXE's `Destroy` of its last reference, and the plot block's wrappers are the proxy's own. `[L]` (arm f below): at each of the 10 ends the EXE held
none of them (`0 still held`, `late releases 0`): it releases every plot it took through `GetPlot`.

**The mend** (branch `task-5873-reload-memory-growth`, 2b71977f5): `proxy/src/proxy_plotwrap.h` keeps the ledger. A pooled wrapper the EXE has released stays
for reuse while its generation lasts (5111's reuse unchanged); at the generation's end it is given back; one the EXE still holds then is given back at its
release; one made over a handle whose generation ended meanwhile (the attach race) goes at its release too. The thread pool's plot wrappers go at the
thread's next pool use after the end (another thread's list is never touched). **Corrected 2026-12-21 (ticket 5913):** as merged (31c4d236b) the ledger
kept its own copy of the generation, which was 0 until the first end while the proxy's counts from 1, so a release BEFORE the first end was taken for a late one
and freed a wrapper still in use; the ledger now compares with the caller's generation and keeps no copy (`known-crash-causes.md` K92; no game reached it).
The thread-pool and handle parts are as they were. The ended generation's plot handles leave `g_canonHandles` (a wrapper the
EXE still holds then crosses, as any other object's). Every wrapper is deleted after `g_cs` is left, without a crossing (a release of these wrappers never
crossed), and out of ProxyRt's table first, as the generated `Destroy` does. The proxy logs `local: plot wrappers (ticket 5873): generation N (before|after):
G given back at the end, H still held ...` at each call that ended a generation with wrappers in it, and the totals with the shutdown report.
Offline: `proxy/tests/plotwrap/test_plotwrap.py` (ten simulated loads; the failing-first arm `-DPLOTWRAP_TODAY` fails 9 of 9 marked checks: live wrappers
at load 10 5.0 times load 2's (23,001 against 4,601); clang-cl -m32 16/16; MSVC x86 ASan 16/16; 23/23 in all, 2026-12-21). Not mended here, the server's side of the same design:
the 64-bit server keeps every generation's plot objects registered (one `CvDllPlot` of the x64 DLL and a registry entry per plot and load); part of the
server's +11.6 MB a reload `[I]`.

**Live, arm f, 2026-12-21 13:30 to 14:05 EST** `[L]`: oldpc, copy tb1-551 (EXE build 4390913), released 0.1b9h1 (VP 5.5.1, 43-civ) with the set of
`server/evidence/5873/set5873.txt` (5872's set, this proxy cd97569a...), `FixWallBuffers 1`, `PackTerrain 0`, `FreeTerrainReserve 0`; fork 114's save c44092be,
10 loads (the first and 9 from the running game), 25 s of rest, heapcensus after loads 2 and 10; job 20261221-133021-8928 (`job5873.py --order f`), exit 0,
the copy equal by hash after it. Evidence: `server/evidence/5873/live-20261221.txt`.
- The proxy's line at each load: **18,454 plot wrappers given back, 0 still held**; at the end made 184,540, given back 184,540, late releases 0, live 0;
  the thread pool made 85 and gave back 78. The wall mend gave back 245 cities' buffers at each end.
- EXE private MB at rest after loads 1-10: 1789 1850 1863 1877 1895 1904 1917 1920 1932 1942: **+11.4 +- 1.3 MB a reload** over loads 2-10
  (5827 run 2's pack-off arm without either mend: +14.0 +- 0.7).
- The census groups, a load (change from load 2 to 10, / 8): the 16-, 32- and 40-byte groups of the plot wrappers are gone from the list (+1,428 32-byte
  blocks a load is what is left of all three); `g_plotWraps`' big table no longer appears.
  **`Proxy_ICvPlot1` (`CvGameCore_Expansion2.dll+0x1772C4` in this build) still grows by 2,092 a load** (21,916 after load 2, 38,651 after load 10):
  not the plot block's (its ledger has none left); they are the generated wrappers returned by the crossing plot getters that the EXE never Destroys.
  The proxy's call table of the job: engine -> DLL calls that return a plot (`ICvUnit1::GetPlot` 38,310, `ICvMap1::GetPlotByIndex` 8,920,
  `ICvCity1::Plot` 2,640, `ICvCombatInfo1::GetPlot` 500, `GetCvPlotInstance` 29, `ICvMap1::GetPlot` crossing 3: 50,402) against 29,532 `Destroy`s of
  plots: 20,870 not destroyed in 10 loads = 2,087 a load, the census's number `[L]`; which call sites of the EXE keep them is not read.
  The same for the canonical objects' thread-pool wrappers of earlier canonical generations (`Proxy_ICvPlayer3` +177 a load, `Proxy_ICvTeam1` +129,
  `Proxy_ICvPreGame2` +114, `Proxy_ICvFeatureInfo1` +34, `Proxy_ICvTerrainInfo1` +23; names by the PDB): ours, about 0.08 MB a load together, below the
  ticket's 0.3 MB line, not mended here.

**Live, arm t: the game without VP64, the same driver, 2026-12-21 14:06 to 14:52 EST** `[L]`: same copy and save, VP 5.5.1's instance-aware 43-civ DLL
(the shipped one has no Lua channel), job 20261221-140622-3c5b, exit 0, the copy and the DLL put back by hash. Its exit ended in the known `-ia` exit crash
(`CvGameCore_Expansion2.dll_unloaded`, the test DLL's time stamp; proxy-design.md 21.5), after the last reading.
- EXE private MB at rest after loads 1-10: 2286 2321 2342 2358 2370 2386 2393 2401 2406 2419: **+11.6 +- 2.0 MB a reload**; VP64 with both mends
  **+11.4 +- 1.3**. With the plot wrappers and the walls given back, VP64 adds nothing measurable to the growth of the stock game (the intervals assume
  independent residuals, so they are too narrow, 9.5.1).
- **The undestroyed plots are the EXE's, and the stock DLL leaves the same** `[L]`: the -ia DLL's group `+0x9DD284` (24-byte objects, `CvDllPlot` by size
  and count `[I]`, its PDB has no publics) grows 4,174 -> 20,870, **+2,087 a load**: the same 20,870 as arm f's undestroyed crossing plots.
  In process `CvDllUnit::GetPlot` returns `new CvDllPlot(plot)` (CvDllUnit.cpp:165-169 at the pin e90b3913f) `[C]`; the EXE does not `Destroy` about
  2,087 of them a load (0.05 MB). Which call sites: not read.

**What stays a load, by group (change from load 2 to 10, / 8)** `[L]` unless marked. "EXE's" = grows in the game without VP64 too; "VP64's" = only with VP64.

| Group | VP64 + mends | without VP64 | Maker |
|---|---|---|---|
| `data 1672` (+ as many `d3d11.dll+0x2F20`) | 612 (0.98 + 0.27 MB) | 1,100 (1.75 + 0.48 MB) | EXE's; about 490 of the 1,100 are the walls' buffers that 5872's mend gives back (the difference of the two arms `[I]`); the other 612 pairs: the maker is not named |
| `data 584` | 816 (0.45 MB) | 1,285 (0.72 MB) | EXE's; maker not named |
| `data block 8261632` | 0 | 1 a load (0.98 MB) | stock only; maker not named |
| `data 80` | 13,917 (1.06 MB) | -19 | **VP64's** (only with it); maker not named: not one of the plot block's allocations (all four are gone) |
| `data block 2101248` (2 MiB) | 1 a load (2.25 MB) | 0 | **VP64's**; also in 5827 run 2 (+11 in 14 loads off, +13 in 29 on); maker not named, no 2 MiB constant in the proxy's source |
| `data block 163856` | 3 a load (0.53 MB) | 0 | **VP64's**; maker not named |
| `Proxy_ICvPlot1` / `CvDllPlot` | 2,092 (0.05 MB) | 2,087 (0.05 MB) | the EXE's undestroyed crossing plots (above) |
| plot block (before the mend: 24 + 16 + 32 + 40-byte groups and the table) | 0 | - | ours, given back since 5873 |

Not named by an allocation stack: the three VP64-only groups (about 3.8 MB a load together; with the slope equal to stock's they may be balanced by
groups that VP64 does not grow, e.g. 1672-byte and 584-byte objects fewer than stock) and the EXE's groups. A stack for each needs a heap breakpoint on
that size in a live game (cdb on oldpc, quiet-testbed.md "A live game, cdb and RenderDoc"): proposed as a follow-up of 5873 (ticket 5906, 9.5.3).

### 9.5.3 Who makes the three VP64-only groups: allocation stacks (ticket 5906, 2026-12-21)

**Method** `[C, code; L on a stand-in]`: `server/evidence/5906/`. One oldpc job (`job5906.py`, TB_GRANT #54399) is 5873's arm f (the same set,
save, options and driver) with 5 loads. Before reload 3 is asked for:
- a non-invasive x86 cdb (`-pv`) disassembles `ntdll!RtlAllocateHeap` and `ntdll!RtlReAllocateHeap` (`uf`, kept as `out/trace/uf.txt`) and
  gives the 32-bit `ntdll!DbgUiRemoteBreakin`;
- then an INVASIVE x86 cdb (`-pd`) sets software breakpoints only on the functions' `ret 0Ch` / `ret 10h`. There the arguments are still on the stack
  (the functions read their size slot and never write it; the job checks that in `uf`'s text) and eax is the block. A request of 65..72 bytes (the
  census's 80-byte blocks: an 8-byte header, 8-byte steps) or of 128 KB or more (163841..163848 bytes are the 163856-byte blocks; a request near
  2 MiB is the 2101248-byte VirtualAlloc'd block) prints its thread, block, size and 64 stack dwords. Every other hit continues at once (`gc`).
  There is no hardware breakpoint, no breakpoint in the EXE's code and no byte of the EXE written.
- The window ends 20 s after load 3 is in game, at the latest 30 min after the attach. cdb is detached by a remote thread at the 32-bit
  `DbgUiRemoteBreakin`, `bd *` and `g`, then a second break-in, `bc *` and `qd`; it is never killed. `heapaddrs5906.py` (heapcensus's walk, read
  only) lists the user address of every block of the three groups at the window's end, after load 4 and after load 5. `an5906.py` keeps a
  window allocation whose address is in all three lists and groups those by their stack's module+offset words (other stack words are dropped,
  D83). It names each group's first frame outside ntdll and the C runtimes, and its first four such frames.
- **Found on the way** `[L, workstation, 2026-12-21]`: `DebugBreakProcess` called from a 64-bit process on a WOW64 target starts a 64-bit thread,
  and the x86 cdb does not stop on it (it logs the thread's create and exit, then nothing). A remote thread started at the 32-bit
  `ntdll!DbgUiRemoteBreakin` does stop it.
- **Proof on a stand-in** `[L, workstation, 2026-12-21 16:21]`: `try5906.py` runs the whole cycle on a 32-bit program of its own (`standin5906.c`:
  70-byte blocks made and freed, every tenth kept, one 163844-byte block kept a second). Attached, 8,471 hits of 70 bytes in 8 s, detached (cdb rc 0),
  and the stand-in ran to its own end with exit 0. The keeping stack: 770 of 770 stayed; the freeing stack: 2 of 7,701; the 160 KB stack: 8 of 8.
  With a static C runtime the first frame is its `calloc` for both paths, so the four-frame stacks are what part them.

**Job A, 2026-12-21 16:24-17:16 EST** (`[L]`, oldpc tb1-551, job 20261221-162414-91e3, exit 0, the copy's lists EQUAL, provision verify 0):
**a method defect, no stacks of the three groups.** The pre-pass `uf` found RtlAllocateHeap's one `ret 0Ch` (0x774060C2 on oldpc's ntdll) and
RtlReAllocateHeap's `ret 10h` (0x77402938), and neither function writes its size slot. But the ret parser also took the line cdb prints for the
stopped thread at a non-invasive attach: `ntdll!NtWaitForSingleObject+0xc: 7743320c ret 0Ch`. So a third breakpoint broke on every wait of the
game: 611,346 junk "big" hits whose "sizes" are pointers. Load 3 took 1,878 s (64 s untraced), and the 30-min cap detached cdb (17:04:08, cdb rc 0,
the game went on) about 40 s before the load ended. The load's last work, at full speed, was not traced. What job A shows `[L]`:
- The detach path works on the game: a 32-bit break-in thread, `bd *`, `bc *`, `qd`, cdb rc 0; the game played loads 4 and 5 and left by its
  in-game exit.
- The three groups by heap (heapaddrs5906, after the window, load 4 and load 5): 80-byte blocks 47,577 -> 62,201 -> 75,585; 160 KB 18 -> 22 -> 25;
  2 MiB 9 -> 10 -> 10. The growth is all in one heap, base 0x08DF0000 in that process: 43,046 -> 57,672 -> 71,052 of the 80-byte blocks (+14,626 and
  +13,380 a load), all the 160 KB blocks and 6 of the 2 MiB ones. The process heap (0x00760000) and the other heaps stay flat.
- Of the 3,674 allocations of 65..72 bytes that were traced, 418 stayed through both later loads. 291 of 371 came from the EXE's Lua allocator
  (`CivilizationV_DX11+0x2CE4AA`, inside the allocator at VA 0x6CE440 of addresses.md) called from lua51_Win32: **Lua objects of a Lua state that
  outlives the load** `[L, a first hint]`. 64 stack dwords ended inside lua51's frames, so who runs that Lua is not in the words. 2,982 of the 3,674
  requests were exactly 72 bytes. The traced 2 MiB requests (two of 2,097,152 bytes) did not stay; no 160 KB request was traced.
- Fixed for job A2 (3846bce39): `uf`'s listing only (`ret_sites` checks it in `job5906.py --selftest`), the window from the load-3 request to the
  load-4 request (load, leaders' screens and rest), a 40-min cap, 128 stack dwords, and a grouping by the frames past the allocator and Lua.

**Job A2, 2026-12-21 17:25-18:26 EST** (`[L]`, oldpc tb1-551, job 20261221-172501-6316, exit 0, lists EQUAL; set: 5873's `m`, proxy
cd97569a... built at 5873's commit, its PDB used to name the frames): cdb attached 17:35:03 with the two right breakpoints only, detached by the
40-min cap at 18:15:09 (cdb rc 0); load 3 took 2,442 s under the trace (80 s untraced) and ended about 40 s after the detach, as in job A.
Censuses (window end, after load 4, after load 5): 80-byte 48,794 -> 62,079 -> 76,094; 160 KB 19 -> 22 -> 25; 2 MiB 10 -> 13 -> 16.
- **80-byte group: the proxy's Lua token index** `[L]`. 1,723 of the 1,725 traced 65..72-byte requests made by the proxy stayed through both
  later loads, all from `std::map<std::pair<std::string,uint64_t>,uint32_t>::operator[]` -> `_Insert`, with the map's address in the next
  stack word: `g_tokenIndex` of `proxy_lua.cpp` (`TokenFor`, one entry per (type name, server pointer) ever pushed to Lua, never removed).
  One entry is one 72-byte request under the VC9 headers the proxy builds with (luacrossing test's `info index` line). The group grows only in
  heap 0x09480000 of that process (+13,284 and +14,013 a load), the heap these nodes come from. The traced window caught only 1,725 of the
  load's ~14,000 new tokens: most objects are first pushed to Lua after the load, by the in-game interface, past the detach.
- **160 KB group: the token store's chunks** `[C by size, L by heap and rate]`. `TokenStore::Append` takes `new Entry[4096]` (40-byte
  entries with a destructor, so a 4-byte count in front): 163,844 bytes, the census's 163,856-byte blocks. They grow in the same heap, +3
  a load = 12,288 tokens, the rate of the index's growth. No 160 KB request fell in the traced window (fewer than 4,096 tokens were made in it).
- **The other stayed 80-byte blocks** (about 1,400 of 3,120): Lua objects through the EXE's Lua allocator (VA 0x6CE4AA and 0x6CE506 inside
  0x6CE440, called from lua51_Win32; some from the EXE's text lookup, VA 0x7117D3 < CvLocalization). Lua frees only at a collection, so a
  block that stayed may be garbage not yet collected; they are in other heaps than the growing one. Not a VP64 group `[I]`.
- **2 MiB group: grows in another heap**, 0x075F0000 (4 -> 7 -> 10; the six 2 MiB blocks of heap 0x09480000 stay). The three 2 MiB requests
  in the window (2,097,152 bytes) came through the EXE's engine operator new (VA 0x82C0D5 inside 0x82C090, addresses.md) and did not stay;
  the growing ones were made during load 4 and 5 at full speed. Maker not named by a stack; job B reads the module pointers in their
  first 4 KB (heapaddrs5906 `shape2m`).

**The mend** (43d1d5532, `proxy_luacrossing.h` `TokenIndex`, `proxy_lua.cpp` `LuaTokenIndexDrop`, called by `ProxyLocal::PlotGenAfter`):
the index gives its nodes back at each map generation's end (Game/Map Init, Uninit, Read: a load or a new game; never inside a game). The
store is kept: a token an old Lua value holds keeps resolving, a later push of an object gets a new token. So the 160 KB group (about 0.5 MB
a load) still grows, by design: freeing store entries needs proof that no Lua value holds a token of an ended generation. luacrossing test:
15/15 (the `-DTOKENINDEX_TODAY` arm fails exactly its three `[5906]` checks; proxy toolchain and ASan 32/32).

**Job B, 2026-12-21 18:43-19:18 EST** (`[L]`, oldpc tb1-551, job 20261221-184304-f5e4, exit 0, lists EQUAL, no box): 5873's arm f
(`job5906b.py`, 10 loads of fork 114's save, census after loads 2 and 10) with set m2 = 5873's set and the 5906 proxy (8842173f..., built at
5872's wire + 5873 + 5906's two mends; set mset.txt b04116b7...). Change from load 2 to load 10, / 8, beside 5873's arm f and 5873's stock arm t:

| group | 5873 arm f | 5906 job B | stock |
|---|---|---|---|
| data 80 | 35,817 -> 147,151: **+13,917 a load, +1.06 MB** | 22,031 -> 22,337: **+38, +0.00 MB** | -19 |
| data block 163856 (token store) | +3 a load, +0.53 MB | +4, +0.59 MB (kept, as designed) | 0 |
| data block 2101248 | +1 a load, +2.25 MB | +1, +2.76 MB | 0 |
| `Proxy_ICvPlayer3` / `ICvTeam1` / `ICvFeatureInfo1` / `ICvTerrainInfo1` | 417->1,834 / 322->1,355 / 69->340 / 46->230 | 176->177 / flat / 33->35 / flat | - |
| `Proxy_ICvPreGame2` | 321->1,230 | 317->1,156 (+105 a load, 0.002 MB) | - |
| `Proxy_ICvPlot1` (5873's 9.5.2: EXE never Destroys) | 21,916->38,651 | 22,589->39,697 | - |

- The proxy's lines: `lua: token index (ticket 5906): map generation N ended: ~15,225 index entries given back` at each load (11 lines, 15,224
  and 15,226 at the first two reloads); `local: canonical pool (ticket 5906)` on threads 1620, 4272 and 17880 (20 lines). EXE private MB at rest
  after loads 1-10: 1791 1852 1872 1885 1901 1904 1915 1930 1933 1946, **+11.0 +- 1.5 MB a reload** (5873's arm f +11.4 +- 1.3; stock +11.6 +- 2.0).
- **The 80-byte group is flat; the canonical pool is flat** for four of its five classes. `Proxy_ICvPreGame2` still grows (+105 a load):
  `GetPreGame` is answered locally 1.78 M times in the run; those wrappers are not in the sweep's pools, likely held by the EXE `[I]`.
- **2 MiB group, maker not named** by a stack *(2026-12-23: that heap is the process's default heap, and the blocks are the compositor's: 9.5.4)*. It grows in the second heap of the process (0x07510000 in this run: 14 blocks at the end,
  against 6 in the proxy's heap 0x095E0000, which stay); its blocks carry no module pointer in their first 4 KB (heapaddrs5906 `shape2m`):
  plain data. The only 2 MiB requests traced (job A2) came through the EXE's engine operator new. Ours or the EXE's on VP64's behalf: open.
  A full-speed way to catch it: a breakpoint on `ntdll!NtAllocateVirtualMemory` (rare calls; a 2 MiB heap block is one), which needs its own grant.

### 9.5.4 The 2 MiB group is the compositor's: row arrays of its pooled record lists (ticket 5916, 2026-12-22 and 2026-12-23)

**Result `[L]`: the blocks are ours.** Arm n (oldpc tb1-551, 5857's set, 6 loads of fork 114's save, no debugger, job 20261222-235944-fa0d, exit 0, lists EQUAL):
after each load the reader `own5916.py` compared every large block of the default heap with the pointers in the compositor's record lists.
- 2 MiB blocks after loads 2 to 6: 3, 5, 6, 7, 8. **All 5 new ones are the row array (`MList.r`) of a list**, +1.25 a load. One more 2 MiB block has no owner found and does not grow.
- **It looks like a pool that fills up, not an endless leak** (`[L]` for these 6 loads of one save, `[I]` beyond them): 20 lists were read after every load and always 20 row arrays of 512 KB or more; only their sizes move up (512 KB / 1 MB / 2 MB:
  12/6/2 after load 2, 5/8/7 after load 6). With no array above 2 MB and no more than 20 lists the rows end at 20 x 2 MB = 40 MB `[I]`; the pool itself may hold up to 96 lists, so a scene with more lists has a higher end. The lists' draw arrays of 512 KB grow too (3 -> 9).
  All large blocks of that heap together: 35.0 -> 46.5 MB, +2.9 MB a load.
- **By a stack: NOT DECIDED** (the rule written before the runs). Arm g (the same with the tracer, job 20261223-002404-5e0d, exit 0, lists EQUAL, cdb detached, 786 s traced) had no new 2 MiB
  block at all: 5 after load 2 and 5 after load 6. Its row arrays moved from 512 KB to 1 MB instead (10/4/4 -> 1/13/4). How many reach the top step in 4 loads differs by run
  (5906's job A: +1 in 3 loads); whether the tracer had a part in it is open. A load took 74 to 79 s traced, 62 to 64 s untraced, against 40 min with 5906's breakpoint.
- **The reread of arm g's log, AFTER THE FACT, not part of the rule** (job 20261223-005937-f463, no game, exit 0, 2026-12-23 01:00 EST): for the 1 MB step all 9 new
  blocks matched a traced call, and by the census all 9 are row arrays `[L]`. **It still names no maker:** no kept stack word of the 9 calls is a frame in `shell_composite`. Beyond
  `ntdll` they are single words in the graphics driver, the EXE and other DLLs; the EXE's were not checked for a call before them, and several are plainly data, so they do not
  point to the EXE. Why the compositor is missing is open: `Grow` calls `realloc`, and the 256 words (1 KB) kept a call may end inside ntdll's frames `[I]`, or the reread dropped
  the frame (it does not print whether the compositor was in the log's module list). A next trace should keep more words and check that first. No 512 KB or 2 MB block was new.
- **The mend (ticket 5987, 2026-12-23):** the pool is emptied when the camera block's `gridSeq` changes (`ListPoolAtNewMap`, `shell/composite/unit_filter.cpp`): at the old map's end and at the new one's start.
  In arm n's log every reload has both, 16.7 to 17.9 s apart, with no model draw between them `[L]`; no other signal in the filter marks a load: the server keeps asking for the records (`tap_bits` stays 0x6)
  and only `drop_bits` goes to 0, about 2 s after the new grid. Lists in use are never touched, and nothing is freed in play. By the estimate above it saves at most about 40 MB of address space, once, not per load `[I]`;
  the frames after a load still grow some lists to 1 or 2 MB, which stay until the next load. The log line `modelfilter lists totals: grows= pooled= pooled_kb= freed= freed_kb=` counts it. Offline (2026-12-23, plain and ASan):
  at a new map the large arrays go, 200 steady frames free nothing, and a pool emptied at every Present changes no tap image. Run in the game since: the next point.
  Evidence: `server/evidence/5987/`.
- **With the mend the climb is gone in the one arm run** `[L, one arm = a trend, not a proof]` (ticket 5993, 2026-12-23, oldpc tb1-551, job 20261223-052418-92bd: arm n again, 6 loads, with only the
  compositor replaced: the set's own source 9baef7fc6 plus 5987's change). Row arrays of 512 KB and more, MB after loads 2 to 6: **15.0, 14.5, 14.0, 14.0, 15.5 (+0.5)**; without the mend 16.0 to 24.5 (+8.5,
  arm n) and 17.0 to 21.5 (+4.5, arm g). `freed` rose by 17 lists at each of the 5 reloads, 13 to 18 MB of arrays each time. After load 6 the row arrays hold 15.5 MB against 24.5 and 21.5, all
  large blocks of the default heap 34.5 against 46.5 and 40.5. Both groups that 9.5.5 lays partly on these lists stand still: 2 MiB blocks 4 -> 4 (without: 3 -> 8, 5 -> 5), 262,152-byte blocks 27 -> 26
  (24 -> 32, 26 -> 27). The 163,856-byte blocks (token store) grow as before, 15 -> 28. The process's private memory still grew 1,862 -> 1,921 MB (+14.7 MB a load; arm n without: +17.8; one run
  each, so the difference is not a measured saving). Table and judge: `server/evidence/5993/`.

- **Worth of the mend** `[I]`, address space of the 32-bit process (4 GB in all, `../04-memory-investigation/ownership-and-ceiling.md`): the row arrays held 24.5 MB after load 6 (5/8/7);
  at most 40 MB at 20 lists and 192 MB at the pool's 96, for the rows alone (the draw arrays come on top: 9 of 512 KB after load 6). 96 lists were never seen. Once, not per load.

**What the rest of the growth is.** Arm n's private memory at rest grew 1,860 -> 1,931 MB over loads 2 to 6, **+17.8 MB a load**. That is one run, 4 steps, in the steep first loads and with
5857's set, which has none of the mends of 5872, 5873 and 5906. 5827's arms over loads 2 to 5: +17.9; over 14 loads: +14.0. The table puts group sizes from OTHER runs
beside it (8 to 14 loads), so it is an estimate, not a balance of arm n:

| Part | MB a load | State |
|---|---|---|
| this group (all large blocks of the default heap, arm n) | 2.9 | ours; owner known, no stack; not mended |
| plot wrappers and their table (5873) | 2.2 + about 1.2 in steps | ours; mended on main |
| Lua token index (5906) | 1.06 | ours; mended on main |
| Lua token store (5906) | 0.5 to 0.6 | ours; stays by design |
| city-wall buffers (5872) | about 1.0 `[I]` | the EXE's; given back by the mend |
| the other 612 pairs of 1672 bytes + d3d11 | 1.25 | grows in the stock game too; **maker not named** |
| `data 584` | 0.45 | grows in the stock game too; **maker not named** |
| **together** | **about 10.6** | |
| **no group named at all** | **about 7 of the 17.8** | **nobody has explained it** |

With the three mends (5906's job B, loads 2 to 10) the growth is +11.0 +- 1.5 MB a load: 2.8 this group, 0.6 token store, about 1.7 the two groups with no named maker (sizes from 5873's
arm f), so **about 6 of the 11 are in no named group**. The stock game grows +11.6 +- 2.0 (5873's arm t), of which its listed groups are about 4.0, so about 7.6 are open there too. VP64 with
the mends adds nothing measurable to stock. That the open part is the same thing in both is not shown.

*(2026-12-23, ticket 5988: the "in no named group" part is mostly not a group at all but free space in the heaps and memory outside them: 9.5.5.)*

What was read first, 2026-12-22, from the records of 5827, 5873 and 5906 and in the code:

- **"The process's second heap" of 9.5.3 is the process's default heap** `[L, census]`: in every census it is the one heap with the flags of the default heap
  (2; every other has 0x1002, a heap made by `HeapCreate`). It comes first or second in the address order by chance.
- **The game without VP64 has no large (VirtualAlloc'd) block of any size in that heap** `[L]`: 0 after load 2 and 0 after load 10 (5873's stock arm, job
  20261221-140622-3c5b); with VP64 43 to 59. So the stock game does not do this there. The ten 2 MiB blocks of the stock game are in another heap and stay ten.
- **The 2 MiB requests that 5906 traced are not this group's** `[I]`: they came through the EXE's operator new and did not stay. 5906's trace could not see the
  group's: its breakpoint on every heap call made load 3 take 40 min, the cap detached it about 40 s before the load ended, and the blocks came later.
- **The group is the top step of a doubling family** `[L, census]`: blocks of 512 KB, 1 MB and 2 MB in the default heap, never one of 4 MB:

| run (loads between the two censuses) | 512 KB | 1 MB | 2 MB | together |
|---|---|---|---|---|
| 5906 job B (8) | 27 -> 30 | 9 -> 5 | 3 -> 14 | 28.7 -> 48.2 MB |
| 5873 arm f (8) | 28 -> 25 | 5 -> 5 | 4 -> 13 | 27.1 -> 43.7 MB |
| 5827 run 2, pack off (14) | 30 -> 30 | 5 -> 3 | 5 -> 17 | 30.2 -> 52.2 MB |
| 5827 run 2, pack on (29) | 29 -> 35 | 8 -> 1 | 5 -> 19 | 32.7 -> 56.7 MB |

  The growth slows down: +1.1 to +1.4 blocks a load over 8 loads, +0.9 over 14, +0.5 over 29. It looks like a pool that fills up, not a leak without end `[I]`.
- **What fits** `[C, code]`, confirmed as the owner by arm n: `shell/composite/unit_filter.cpp`. The compositor links the static C runtime (`/MT`), whose heap is the default heap.
  Its record lists (`MList`) grow each array by doubling (`Grow`), and a finished list goes back to a pool of up to 96 (`kListPool`) "cleared with their
  capacity": a list that once met a heavy frame keeps its largest arrays for good, so load by load more lists of the pool reach the top step. The rows (16 bytes
  each) and draws of a frame are limited to half a slot, 2 MiB with `model_tap_slot_kb=4096`: that is why no row array needs 4 MB. The ceiling would be the
  number of lists in use times 2 MiB for each such array.
- **How it is to be proven**: `server/evidence/5916/RULE.txt`, two arms on oldpc: the owner of each block read from outside without a debugger, and a stack by one
  breakpoint in `ntdll!NtAllocateVirtualMemory`. 5872's composite (5873's and 5906's set) has no PDB left; 5857's set has one, so the arms use that set.
- **How the heap asks for a large block** `[L, oldpc's 32-bit cscript, 2026-12-22 23:52 EST, job 20261222-235138-55ec]`: one call of `NtAllocateVirtualMemory` a block
  (20 calls, 20 blocks of 2,101,248 bytes in 10 s), with *base 0 and a size of the block plus 0x20 plus 0 to 15 pages; the block then lies at a page inside. So a breakpoint
  on the function's entry sees the call but cannot say which block it made (0 of 20 matched: the red pre-flight); the base is known at its `ret 18h` only. The
  attach, the detach and the program's own end were clean. With the breakpoint on the ret (job 20261222-235800-6f0b): 20 of 20 matched, each stack through the known caller.

### 9.5.5 What the reload growth consists of, VP64 and stock (ticket 5988, 2026-12-23)

**Result `[L]` of three new runs** (oldpc tb1-551, fork 114's save, 10 loads, no debugger; VP64 with 5906's set m2: 20261223-012836-b092; stock with our instance-aware DLL:
20261223-021509-e14c and 20261223-031348-8fae; exit 0, lists EQUAL, the stock files checked by SHA-256). Numbers: `server/evidence/5988/result.txt`, rule: `RULE.txt` there.

| MB a load (census after the rest, load 2 to 10) | VP64 | stock 1 | stock 2 |
|---|---|---|---|
| all | 7.0 | 11.2 | 11.2 |
| large blocks | 2.0 | 1.0 | 0.9 |
| blocks in use | 4.2 | 4.9 | 5.1 |
| free inside the heaps | 2.3 | 3.2 | 1.8 |
| outside the heaps | -1.4 | 2.3 | 3.7 |
| line through the nine rests | 10.9 +- 2.0 | 10.9 +- 1.0 | 11.5 +- 1.5 |

- **By the rule nothing can be called "only on one side"**: that needs three runs a side, and the kept stock run (5873's arm t) had to be left out (584-byte blocks after load 2: 5.1 % off
  the new runs, limit 5 %; the copy had changed since). The counts below are what was seen, not that verdict.
- **Grow on both sides:** the 1672-byte blocks (VP64 +609 to 612 a load, stock +1,100) with about as many `d3d11.dll+0x2F20` objects, the 584-byte blocks (0.45 to 0.62 MB against 0.83 to
  0.87), the 4104-byte blocks (0.12 against 0.24). Stock grows more in each.
- **Seen to grow with VP64 and not in stock's runs:** 2 MiB blocks (+8 to 11 in 8 loads; stock 0), 163,856-byte blocks (+27 to 30; stock 0: the token store's chunks, 9.5.3), 262,152-byte
  blocks (+5 to 10; stock 0), 30,864-byte blocks (0.16 to 0.19 MB a load). Stock instead gains one block of 8,261,632 bytes; its maker is not named.
- **Owners.** `d3d11.dll+0x2F20`: objects of the D3D11 runtime, by class. 1672 bytes: at offset 8 of 96 to 98 % of the blocks read stands an address in NVIDIA's `nvwgf2um.dll`, on both sides, but
  not one single address in 80 % of them, so by the rule's letter not named; that they are the driver's part of the D3D11 objects is `[I]`. Who creates and keeps those objects is not
  read. 262,152 bytes: 13 of 34 are held by 616-byte blocks at offsets 0 and 0x18, which are the compositor's record lists (`MList`, fields `d` and `ref`) `[I]`, and 10 of 18 of the
  2 MiB blocks by the same at 0x0C (`r`), which agrees with 9.5.4; so ticket 5987's mend should cover both. **584 and 4104 bytes: not named.** (In the 584-byte blocks a value that looks like an EXE
  address stands at 0x30 in 57 to 83 %; it is under the 80 % in most readings and may be plain data. It names nobody.)
- **Free space:** the largest part is emptied 584-byte places in the default heap, 0.50 to 0.60 MB a load on both sides `[L]`.
- **No new fix ticket by the rule:** the growth that is ours and above 0.3 MB a load is the record lists (5987) and the token store (kept by design, 9.5.3).

**What the kept censuses had shown before the runs:**

`server/evidence/5988/kept.txt` splits private committed memory of the kept censuses (loads 2 and 10) into kinds that add up to within 0.15 MB a load `[L]`:

| MB a load | VP64, three mends (5906 job B) | VP64, two mends (5873 arm f) | stock (5873 arm t) |
|---|---|---|---|
| all | 10.7 | 10.6 | 7.5 |
| large blocks | 2.4 | 2.0 | 1.0 |
| blocks in use | 4.4 | 5.1 | 4.7 |
| free inside the heaps (front end + free blocks) | 2.7 | 2.8 | 4.5 |
| outside the heaps | 1.4 | 0.9 | -2.6 |

- **The "about 6 MB in no named group" of 9.5.4 (job B)** is about 2.7 free space inside the heaps, 1.4 outside the heaps, 1.4 in many small groups and 0.5 in other blocks of 16 KB and
  more. Free space is no object and has no maker; why it grows is not read.
- **One run's end points are weak for the total** `[L]`: private memory at rest moves by 37 to 48 MB within 40 s, and the census after load 2 was taken at the start of the rest, the
  one after load 10 past its end. So stock's 7.5 here and its +11.6 by the line through nine rests do not contradict each other. Group counts are steady: the 1672-byte group grew by 612 a
  load in both VP64 runs, and the 584-byte group by 1,108 and 816.
- **Not named yet:** the 1672-byte blocks with as many `d3d11.dll+0x2F20` objects (1.25 with VP64, 2.2 in stock) and the 584-byte blocks (0.5 to 0.7 on both sides). *(the runs above say more)*

**On the way, not this change** (9.5's live run of ticket 5780): the server died in a second proxy boot `[L]`

Fork #114's save with the two stand-in mods of ticket 5772, Exit to Main Menu, MODS, NEXT, BACK: access violation in `CacheGameDatabaseData` (read of
0x130, 43-civ x64 DLL 3450273c, RVA 0x9EDBF6), the error report popup. 3 of 3: pack on, pack off, and the released 0.1b9h1 files with nothing of
5780. Clean: the standard layout 2 of 2, the 43-civ DLL without the stand-ins 1 of 1. Ticket 5812 found the cause (offline, the released files):
`CREATE TEMP TABLE ... AUTOINCREMENT` in the stand-in mods' SQL; see there. The "engine's database and the server's copy differ" line (table
`sqlite_sequence`) stands in every boot of this layout, the good ones too, so it alone is no sign of the crash.
