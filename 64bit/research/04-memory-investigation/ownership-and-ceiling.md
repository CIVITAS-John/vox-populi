# Ownership and the ceiling

Where the 4 GB address space goes, who owns it, and how much of it anyone can name. All figures are
measured unless marked "est".

## 1. The ceiling: 4025 MB of 4095.9, not "3.5 GB"

`CivilizationV_DX11.exe` is large-address-aware (PE characteristics `0x0122`, `IMAGE_FILE_LARGE_ADDRESS_AWARE`
set). Under WOW64 on x64 an LAA process gets the full 4 GB: `Committed + Reserved + Free` = **4095.9 MB in
every sample of every run** (the missing ~0.1 MB is the 64 KB null guard plus a top guard).

Reference point: GameId 62, RunId 1789016075, turn 314 (peak committed of the run that died at t317,
20,340-plot map), measured 2026-09-15:

| | MB at t314 | t0 -> t314 |
|---|---|---|
| Committed | 3514.7 | 1945.4 -> 3514.7, grows |
| Reserved, never committed | 510.6 | 491.9 -> 510.6, **flat** |
| Free | 70.5, in **713** holes, largest **4.0 MB** | 1658.6 -> 70.5, consumed |
| total | 4095.8 | = `lpMaximumApplicationAddress - lpMinimumApplicationAddress` |

The process used **98.3% of every address it was allowed** (it dies at ~4025 MB of address space). There is no
missing headroom; the "3.5 GB" seen in Task Manager is only the committed part.

Earlier ceiling figures, for reconciliation: 3534.3 MB committed+free at GameId 2's t366 death (4095.9 minus
561.6 reserved, 2026-09-07, pre-fix); ~3575 MB used for run 15's death-turn prediction (4096 minus 521 MB
reserved). Reserved ranges 460-563 MB across runs; it is a flat tax present from turn 0 in all of them.

### What is inside the 510.6 MB reserved

| inside the 510.6 MB reserved (t314) | MB | note |
|---|---|---|
| heap segment reserve | 143.8 | 131.1 at t0, flat |
| ...of which heap index 10 alone | 72.0 | reserves 72 MB to hold 14.3 MB busy |
| everything non-heap | 366.9 | 360.8 at t0, **flat from turn 0** |

Decomposed at the two ledger points (2026-09-15; heap reserve from `MemHeapDetail.UncommittedKB`, DLL reserves
from source, the rest from the 2026-09-10 VMMap snap-02 read as size minus committed):

| | small t7 (GameId 77) | huge t344 (GameId 62) | |
|---|---|---|---|
| heap segment reserve | 120.9 | 142.5 | CRT 11.9 / 38.5, **heap 10 72.9 / 73.2**, others 36.1 / 30.8 |
| DLL minidump reserve | 16.0 | 16.0 | exact; release-build `MINIDUMP_EMERGENCY_RESERVE_BYTES` (64 MB in debug) |
| DLL hook node pool, unused | 26.2 | 1.2 | shrinks as the pool fills |
| unowned 128 MB reservation | 127.4 | 127.4 | est, snap-02 |
| thread stacks | 42.3 | 42.3 | est, 146 regions, 48.6 MB reserved, 6.4 committed |
| sections + image tails | 23.5 | 23.5 | est |
| driver write-combined buffers | 30.4 | 30.4 | est |
| **unattributed residual** | **114.2** | **180.3** | |
| total `ReservedKB` | 500.9 | 563.6 | |

Hypotheses answered: thread stacks are real but minor (~70 MB reserved, flat). "The CRT got too small an arena"
is the opposite of the truth: at t314 the CRT heap (index 4) owns **2223.8 MB** of address space (1906.4 busy +
233.7 free-list + 37.5 overhead + 46.2 uncommitted). An NT heap has no fixed arena; it fails only when there is
no 64 KB-aligned contiguous run left for a new segment.

**Charging rule (the owner, 2026-09-15):** reserve with a known owner is charged to that owner (minidump reserve and
node pool to the DLL, write-combined reserve to the driver), never to the generic reserved slice.

### Free but shattered: 70.5 MB

At death 70.5 MB was free in 713 holes, largest 3.97 MB, nothing above 4 MB in the histogram. Of the free
space, 42.1 MB sat in holes <= 1 MB - too small even for the 1.27 MB DangerPlots arrays. At t344 539 of 624
holes are <= 64 KB (17.9 MB, mean 34 KB): `VirtualAlloc` reserves on a 64 KB boundary, so those are dead for the
life of the process, and they were already there at turn 0.

The dust barely grew: 25.6 MB in holes <= 1 MB at turn 0, 42.1 MB at turn 317 (only ~16 MB of small-hole
fragmentation in 317 turns). What collapsed was the single 1622 MB hole of turn 0, eaten by committed growth.
**Growth spent the large holes; fragmentation only decided the leftovers were worthless.**

### Heap slack: 332.6 MB, the only pool that grows

Inside committed at t314: free-list 280.6 + overhead 52.0 = **332.6 MB** (against 61.5 + 16.8 at t0); live data
2248.1 of 3514.7. About **8% of the whole address space is memory the allocator holds and the program does not
use** - and unlike the reserved tax, it is attackable (see leaks-and-growth.md, "free-list tax").

### A cheap death predictor

A single **164.53 MB** CRT-heap block exists from turn 40 onward in GameId 62 (body a repeated `0x26` fill; the
next two are 88.16 MB of zeros and 82.27 MB of `0x25` fill). `LargestFreeKB` fell below 164.5 MB around turn
160 and never recovered, so from midgame that block could never be reallocated larger. Not proven to be the
failing call (no minidump), but logging `LargestFreeKB` against `max(MemTopBlocks.Bytes)` per turn would have
crossed 157 turns before death. Not built.

## 2. The sub-2GB half: saturated from turn 0 (a fixed toll)

**Correction recorded 2026-09-15:** the 2026-09-10 reading that "the wall is sub-2GB exhaustion" and that the
low half runs down was wrong in its dynamics. `LargestFreeLowKB` is **1.06 MB at turn 0 and 1.06 MB at turn
317** in GameId 62, with `CommittedLowKB` pinned at 1596-1657 MB throughout. The low half is a fixed toll paid
before the first turn; it explains why only ~2.4 GB of the 4 GB is available for growth, but the variable that
moves toward death is the high half.

Measured states:
- Throughout a game: committed ~1660 MB, reserved ~365 MB, 15-25 MB free, largest hole 0.5-3.0 MB.
- Small map t7: committed 1615.6, reserved 395.9, free 36.5, largest hole 8.9 MB. Between the two ledger points low
  committed rose 25 MB while total committed rose 897 MB.
- At the 2026-09-10 crashes: 1640 / 1634 MB committed, 24.2 / 26.1 MB free, largest 1.06 / 1.62 MB.
- The mods/graphics runs (GameId 118): claimed below 2 GB flat at ~2,022 MB from turn 0 to 350, 2,019.6-2,022.5 MB
  in every arm.

Consequence: any code that is not LAA-clean (pointer in a signed int, pointer compare with `<`) has zero headroom
from turn 1. "LAA is load-bearing": without the 4 GB patch the game would not run.

### Placed once: the 2026-09-10 VMMap capture (snap-02, PID 31892, turn-390 game, 2486.6 MB committed)

VMMap "Heap ID" = stats.db HeapIndex + 1.

| below 2GB, snap-02 | committed MB | reserved MB |
|---|---|---|
| CRT heap (ID 5) | 805.8 of 1396.2 | heaps together 96.3 |
| process heap (ID 1) | 112.7 of 177.7 | |
| engine pool (ID 2) | 60.8, all | |
| Lua (ID 13) | 50.9 of 109.0 | |
| heap ID 11 + small | 18.8 | |
| images | 455.9 | 2.7 |
| private data | 102.3 of 206.1 | **219.4** |
| shareable + mapped files | 51.5 | 19.8 |
| thread stacks | 6.4 | 42.3 |
| **total** | **1665.1** | **380.4** |

- **The 128 MB unowned reservation:** private, 0.6 MB committed, at 0x10020000 on 2026-09-10 (just above the DLL's
  preferred ImageBase 0x10000000) and at **0x1A020000** on 2026-09-17 - same size, different base. A third of the
  low-half reserve. Naming it needs a `VirtualAlloc` breakpoint with a 128 MB size condition at startup. **Open.**
- **The DLL takes 24-56 MB of the low half itself:** the 16 MB minidump reserve (found at 0x42da0000) and the hook's
  8 MB bucket table (0x39dd0000); its 32 MB node pool could not be pinned down. Since 2026-09-15 the instrument's
  tables are allocated `MEM_TOP_DOWN` so they no longer sit below 2 GB.
- Images below 2 GB (from the 09-10 23:39 dump module list): 162 modules, 459.0 MB, **456.4 MB below 2 GB**. NVIDIA
  user-mode driver 209.0, EXE 101.1 (its `.data` alone 86 MB virtual; loaded at 0x00160000, not 0x400000), Windows
  and other 92.5 (incl. ~7 MB Firaxis CvGameDatabase/CvLocalization), Steam 24.5, DLL 20.8, D3D/DXGI 8.3, VC
  runtimes 2.5. **The driver is ~13% of everything committed below 2 GB.**
- Calibration caveat (2026-09-15): stats.db "private non-heap" ran ~100 MB above VMMap; did **not** reproduce on
  2026-09-17 (5.7 MB).

## 3. Owner split (donuts, 2026-09-15)

Committed memory by owner; the sum closes to committed within 0.02 MB.

| owner | small t7 (GameId 77) | huge t344 (GameId 62, 20,340 plots) |
|---|---|---|
| DLL | 127.5 MB, 5.3% | 295.3 MB, 9.0% |
| Lua | 99.6 MB, 4.2% | 141.2 MB, 4.3% |
| video driver (process memory, not VRAM) | ~298.7 MB, 12.5% | ~298.7 MB, 9.1% |
| EXE and everything else | 1871.5 MB, 78.1% | 2559.1 MB, 77.7% |

- **DLL** = hook tags (database 60.0 both, fixed; danger plots 7.5 -> 60.4; loaded-save data 0 -> 43.8; untagged 15.8
  -> 39.0; AI 3.3 -> 21.6; turn/pathfinder 0.7 -> 11.0; map gen 5.7 -> 0) + image 20.8 + hook side table 13.8 / 38.8.
  Without the instrument: 113.7 / 256.5 MB.
- **Lua** = heap 12 busy + heap 12 slack (18.1 / 45.3 MB).
- **Video driver** = NVIDIA images 209.0 + D3D/DXGI images 8.1 + GPU-mapped write-combine private ~65.6 (est, it
  moves: 44.2 in another snapshot) + NVIDIA shader cache `.nvph` 16.0 (est). Identical in both donuts because nothing
  measured them at either point.
- **EXE and everything else** = EXE image 101.1, engine blocks >= 1 MB (643.9 / 996.3), engine blocks < 1 MB (442.5 /
  614.9), CRT heap slack (38.0 / 188.5, shared with the DLL, unsplittable), engine pool heap 61, Windows process heap
  incl. slack (165.4 / 178.6), other images (123.2 / 119.5), unnamed private (~224.5 / ~228.3), small heaps + shared
  sections + stacks + OS files (~71).

Whole-4 GB pie at a third point (GameId 64, t317, 2026-09-17, 4095.9 MB): DLL 338.8 (8.3%, ~128 MB of it the
diagnostics instrument), Lua 109.5 (2.7%), driver 327.0 (8.0%), EXE+rest 2018.5 (49.3%), reserved 419.0 (10.2%),
headroom 883.0 (21.6%; 29.8 MB below 2 GB, largest hole there 5.56 MB).

Other DLL-share figures and their denominators (do not mix them): **8.9% of heap bytes / 39.8% of heap blocks**
(GameId 47 t250, 151.8 of 1710.1 MB, hook, 2026-09-08); 6.27% of heap at small t7 (95,154 KB of 1,518,251 KB);
6.3% of heap bytes / 17.8% of blocks at small t7 vs **10.8% / 47.7%** at 20k t344, where the DLL owns 67% of the CRT
heap's blocks (1.73 M of 2.59 M). The DLL's weight grows with scale in blocks far more than bytes.

## 4. Coverage audit: how much can be named (2026-09-14)

Committed memory by level of knowledge (GameId 77 t7 small map; GameId 62 RunId 1789075474 t344):

| level | small t7 (2397 MB) | 20k t344 (3294 MB) | what is in it |
|---|---|---|---|
| line of code | 174.5 MB, **7.3%** | 331.7 MB, **10.1%** | DLL (hook) + Lua (heap 12) |
| owner | 617.1 MB, 25.7% | 814.2 MB, 24.7% | images, mapped files, heap free-list + overhead, hook side table |
| contents | 704.5 MB, 29.4% | 1056.9 MB, 32.1% | engine blocks >= 1 MB in the CRT heap, engine pool heap |
| size only | 901.3 MB, 37.6% | 1091.6 MB, **33.1%** | engine blocks < 1 MB (442.5 / 614.9), process heap (148.2 / 160.5), private non-heap (297.6 / 301.4), small heaps |

Plus reserved 500.9 / 563.6 MB (only heap uncommitted 120.9 / 142.5 itemised) and free 1197.6 / 238.0. So "line of
code" covers 7-10% and "size only" about a third. The sub-2GB half is the least attributed part: only images (~456 MB)
are placed there per run.

Stable heap layout in every run: **4** = CRT heap (DLL + engine, role 6), **0** = process default heap, **12** = Lua,
**1** = engine pool (one ~58 MB structured block, ~700 blocks), **10** = unknown (57k small blocks, ~72 MB reserved),
nine more under 1 MB together.

*Added 2026-11-15 (issue 4204, `research/08-performance/metrics-ledger.md` section 5):* these indexes are the DLL's
`GetProcessHeaps` order inside the process and cannot be read from outside on the workstation's Windows 11 build: the
EXE's 32-bit PEB lists only the process heap. A walk from outside finds 13 NT heaps by their segment headers and names
them by fingerprint (CRT the largest, "heap 10" 21.6 MB committed / 77.5 MB reserved, Lua 100-108 MB in game on the
128 x 80 save, pin `i0ship-26234371-ia`) `[L]`. No heap of the engine pool's shape (~60 MB, one large block) exists in
those processes `[L]`.

DLL blind spots of the hook found in the audit: `CvDllGameContext` has its own `HeapCreate` heap (CvDllContext.cpp:231)
used by every `CvDll*` wrapper's class `operator new` (one of the small heaps, < 15 MB together); the crash handler's
16 MB reserve (CvGlobals.cpp:2109).

## 5. The CRT heap is 99.85% attributed (MemoryImports, 2026-09-15)

GameId 80 turn 7, CRT heap 1169.6 MB, walk-verified:

| owner | MB | what it is |
|---|---|---|
| CivilizationV_DX11.exe | **927.0** | 561.3 in blocks > 1 MB, 365.6 under |
| PreDLL (EXE side) | 155.3 | live before the DLL loaded (EXE-side by construction) |
| DLL via operator new | 83.3 | what MemoryHooks already reported |
| Unknown | **1.7** | 0.15% |
| MSVCP90 (all std::string bodies) | 1.0 | |
| CvGameCore_Expansion2.dll direct | 0.8 | its own malloc/_aligned_malloc |
| CvGameDatabase / CvLocalization | 0.4 | |

- **The 442 MB of "engine blocks under 1 MB" is the EXE's.** The DLL's entire CRT footprint is **~85 MB** (83.3 +
  0.8 + 1.0 + 0.4).
- **std::string is not the hidden mass:** 1.0 MB live against 110 MB of churn. The earlier claim that strings were
  the largest thing the hook could not see was wrong by two orders of magnitude.
- Outside the CRT heap (Lua heap, process heap, engine pool), 151.4 MB "Unknown" is correct: those never touch a CRT import.
- The EXE churns 12.2 GB through `_aligned_malloc` by turn 7 (D3D-shaped), invisible to every earlier instrument.
- The engine-blocks-under-1 MB mass is a load-time fixed cost, not growth: G77 t1->t7 -0.17 MB/turn; G62 t318->t344
  +0.28 MB/turn with blocks falling ~750/turn. Splitting it moves the floor, not the death turn.

### The big engine blocks (2026-09-07, GameId 47 t228; heap busy 1699.9 MB in 2,319,907 blocks)

32% of the heap is 15 blocks > 16 MB, all allocated before turn 1 (475.8 MB in 13 blocks at t0; 548.2 MB in 15 at t224).
Of the 817 MB in >= 1 MB blocks, the DLL owns 5.2 MB.

| block | contents | current reading |
|---|---|---|
| 8 x 24.00 MiB | floats `-620, -468, 11.88, 0, 0, 1.324` | **FluidFOW cloud particles**, one `new(0x1800000)` per job thread (`MaxSimultaneousThreads = 8`), map-independent (2026-11-09; the 09-07 "instanced transform buffers" reading is superseded) |
| 118.75 MB | byte 0x26 repeated | attributed 2026-11-09 to the FluidFOW particle grid (see myths-and-measurements.md for the caveats) |
| 59.38 MB | byte 0x25 repeated | same pair, 2:1 |
| 57.69 MB | structured, own heap (~700 blocks) | engine pool (heap index 1) |
| 48.24 / 32.01 / 24.12 MB | all zeros | reserved, never filled |
| 16.00 MB | normalised floats | colour/UV/quaternion-like |
| several 4 MB | ASCII `CivilzationV_Logo.dds`, `Container` | a file-read staging buffer (zeros after the name), **not** texture data |

Blocks <= 1 KB are 94.9% of all blocks and 9.2% of bytes; the mass is the 4 KB-1 MB middle (~731 MB).

## 6. Lua has its own heap (82-99 MB; two lines hold ~75%)

- **Heap index 12 is Lua's dedicated Win32 heap** (VMMap Heap ID 13). Its `BusyKB` equals the Tier 1 `LiveKB` within
  11 KB every turn (GameIds 74, 76, 77), so Lua's size is readable from every run since 2026-09-07 (inferred from the
  identical layout for runs without Tier 1).
- Size: 81.6-83.5 MB small map t7; 82.9 MB on GameId 47 t228 (4.9% of a 1699.9 MB heap); **92.8 / 99.2 / 95.9 MB** on the
  20k map at t255 / t317 / t344 (blocks 381k -> 647k). **Correction 2026-09-14:** Lua is *not* map-independent as claimed
  on 09-11; its share still falls (5.5% -> 4.4%). 49.6 MB right after a load; the first played turn adds ~33 MB; 41.7 MB
  exists before `InitLuaFramework`. Heap 12 slack 18.1 MB at t7, 45.3 MB at G62 t344.
- **Two lines hold three quarters** (Tier 2, GameId 77 t7, complete attribution):

| site | live | share of Lua | what it is |
|---|---|---|---|
| `VPUI_core.lua:71` | 38.8 MB | ~52% | `local v = t[i]` in `GameInfoCache`'s iterator; the engine's C binding materialises each DB row |
| `EUI_core_library.lua:418` | 16.4-17.2 MB | ~22-23% | `cache[k] = v` in a `__index` memo: a fresh table per DB row, filed under both ID and Type, never evicted |

  Both are the game database copied into Lua tables by two caching layers unaware of each other (~55 MB of memoised XML).
  Not per-context duplication: across 129 / 477 / 553 sites in three chunks no line appears twice (one `Proto` per chunk
  process-wide, 69 contexts). Lua does not drive the 256-512 KB class. Churn (`Communitu_79a.lua` 351 MB in map gen,
  `InfoTooltipInclude.lua:1609` 658k allocations for 1.3 MB) is a CPU finding, not a memory one.

## 7. Textures live in VRAM (2026-09-11)

- A DDS-header content scan of all 2640 MB committed found **0.1 MB** of DDS-form data (61 of 62 hits false positives;
  scanner validated 460/460 against real files). None of the 28 Mapped File regions is a game asset (23.0 MB of locale
  tables, .mui stubs and an NVIDIA shader cache) despite 1290 MB of `.dds` and 2264 MB of `.fpk` on disk.
- GPU counters for the process: dedicated (VRAM) 1368.2 MB, shared (system RAM for GPU) 61.6 MB, total committed 1818.0.
  So textures cost ~62 MB of system RAM, ~2.4% of commit; VMMap shows 50.9 MB with Read/Write/WriteCombine.
- Texture names are resident and cheap: 37,549 `.dds` references, 11,383 distinct, 1.38 MB; UI XML 1.7 MB; Lua source 0.8 MB.
- The GPU has 16 GB and the game uses ~1.37 GB: VRAM is not a constraint. Track `Dedicated` + `Shared`, not `Local`/`Non Local`.

## 8. The 73.6% figure

Re-taken with the 32-bit `vmmap.exe` (2026-09-11): Heap **1898.5 MB** of 2579.1 MB total = **73.6%**; Private Data
166.8, Image 454.1. `vmmap64.exe` had reported Heap 0.4 / Private Data 1962.7 and inverted the conclusion. Arguments
that "the interesting memory is driver-side and unreachable" were an artifact of that bug. (VMMap's Heap category
covers every heap, not only the CRT heap; the sources call it "CRT heap"; on 2026-09-07 the shared CRT heap held 1391.6 MB, 81.9% of the process heap.)

## 9. A 43-civ game on the 64-bit path under Wine/Proton: 2516 MB private at the crash (ticket 5772, 2026-12-18)

Source: the player package of fork #114 (0.1b9h1 m43, VP 5.5.1 + EUI, EXE build 26577625, CachyOS with Wine/Proton, map
180x94, 43-civ, turn 645). The figures of 9 itself are read from that package's logs; our own runs of the save are in 9.1.

**EXE private MB by process time [L, the player's logs]:**

| s | boot | 348 | 703 | 1068 | 1600 | 2129 | 2546 | 2854 | 3338 | 3731 | 4145 | 4271 (crash) |
|---|---|---|---|---|---|---|---|---|---|---|---|---|
| MB | 1036 | 2173 | 2211 | 2253 | 2258 | 2258 | 2271 | 2402 | 2415 | 2428 | 2423 | 2516 |

Flat for long stretches, then jumps: +131 MB between 2546 and 2854 s (turns 639-640) and +93 MB in the last 126 s. The +93 fits the
usual rise of an AI turn (section 9.4; corrected 2026-12-18 by 5799, was "what makes a jump is unknown"); the +131 is unexplained.

**What is named and what is not:**

| Part | MB | Mark |
|---|---|---|
| present when the proxy boots | 1036 | L |
| the load (1036 to 2173) | 1137, of which terrain pools 207; about 930 unnamed | L, the remainder by subtraction |
| growth after the load | 343, unnamed | L |
| model capture stagings | at most 64 (the cap); 4.7 in an earlier session of the player (9.4) | C |
| tap data / the IPC section | 12 / 1.2 | L |
| images and mapped files (not private; 2761 committed - 2516) | 245 | L |
| neither committed nor "free" at the crash | 1313 (section 1: about 510 on Windows) | L |

For comparison, own runs on Windows: 42 majors on 180x112 at T300 peak at 1.95 GB on the 64-bit path against 2.81 GB stock
(`../08-performance/memory-cache-matrix.md`, 5104). Part of the player's figure may be DXVK's, which keeps in the process what
a Windows driver keeps elsewhere [I]; not measured.

**TRAP: under Wine our "free" and "largest free block" figures are not the free space.** Wine's i386 `VirtualQuery` reports
everything outside its own reserved areas as `MEM_RESERVE` [C: sources of Wine 10.0 and 11.0 and of Valve's Proton 9.0, 10.0
and 11.0 branches; I that the player runs the i386 layout]; current Wine master probes instead. The log fits: free stood at
22.1-22.7 MB and the largest block at 1.0 MB in all ten samples from 348 to 4145 s while 250 MB more were committed. So in a
Wine report use committed and private MB; "free 22 MB" there neither proves nor excludes exhaustion. **The real figure: 9.2**
(corrected 2026-12-18, ticket 5781; before: "needs trial reservations". It does not).

**Instruments** (`server/evidence/5772/`): `heapcensus.py` reads a running 32-bit process from outside (regions, NT heaps, busy
blocks grouped by first dword); `classnames.py` gives class pointers a hint by the nearest source-file string, since the EXE has
no RTTI for its own classes [C: 45 type names only]; `censusdiff.py` compares censuses; `bigblocks.py` says how blank the large
blocks are and who points at them; `terrainblocks.py` counts one-value terrain blocks. TRAPS [L]: the process's own heap list named
one heap of 13 (the tool searches the segments instead); EngineAllocTrace does not know EXE build 26577625 and stays off.

### 9.1 The player's save run on Windows (SLOT 5772, 2026-12-18 17:03-18:03 EST) [L]

Workstation, c5h-551-a, 1920x1080, NVIDIA driver, EXE build 26577625, the released 0.1b9h1 43-civ installer (proxy `72a2f6ad`,
composite `fafeb1f2`, server `01a5ccaf`), the player's save (turn 645, 180x94, 29 majors and 16 city states alive, 258-259 cities,
about 1765 units) with two stand-in mods. Five launches: the product three times, `ModelCaptureStaging = 0`, the stock 32-bit route
(`vp551-ia-m43` `8af34a59`, patch removed). No crash. All figures MB, from `heapcensus.py` (it covered every MB of 13 heaps).

| after the load | product, 3 runs | capture stagings 0 | stock 32-bit | the player, same build, Wine |
|---|---|---|---|---|
| private at the proxy's boot | 868-872 | 870 | - | 1036 |
| private after the load | 1717 / 1731 / 1741 | 1743 | **2315** | 2173 |
| images + mapped | 736 | 736 | 718 | 245 |
| reserved, not committed | 377-434 | 385 | 422 | not readable under Wine |
| free | 1210-1252 | 1232 | 641 | not readable under Wine |
| change over one turn | -12 to +36 | -4 | -12 to +5 | +343 in ten turns |

The spread of the three product runs is 24 MB in private and 5 MB in the heaps; a difference below 48 MB in private is no finding.
(Run 2 ended after the load: route S's watchdog put up its box, text of a ticket on the board, #48494.)

**Who holds it in the product (1741 private):**

| Holder | MB | Whose | Mark |
|---|---|---|---|
| the EXE's C run-time heap: terrain texel pools (282,240 blocks of 512 B and of 256 B) | 207 | the EXE's | L |
| the same heap: 80 blocks of 576 KB, 97 % of their pages one repeated byte: the item arrays of the renderer's draw lists, 32 of them leaked by the EXE (section 9.3; corrected 2026-12-18 by 5782, was "owner not named") | 45 | the EXE's (stock has the same 80) | L, owner C |
| the same heap: 19 blocks of 4 MB (part of them `UIManager`, section 4 of allocations-and-memory-map.md) | 76 | the EXE's | L |
| the same heap: the other blocks from 64 KB up | about 570 | the EXE's | L |
| the same heap: blocks below 64 KB, and its free part | about 335 | the EXE's | L |
| the process heap (D3D11 runtime, driver, our two DLLs) | 201, stock 167: ours at most 34 | shared | L |
| Lua's heap | 112, stock 108 | the game's | L |
| a fourth heap, mostly uncommitted | 26 | not named | L |
| outside the heaps, mostly 32 MB areas that come and go (the driver's upload areas [I]) | 170, stock 264 | the driver's | L |

- **Ours, all together: about 50 MB** (34 in the process heap, 17 in images and mapped files). Against stock the patch takes **574 MB**
  off (FluidFOW's blocks 306, the 32-bit DLL's data and others). `ModelCaptureStaging` makes no difference here (2 MB).
- **No single action made a jump.** Camera over the whole map +13, again zoomed out -13; trade routes, demographics, diplomacy, economy,
  tech tree 0 to -6; one city screen +25 (17 of it stays in the process heap); a leader's scene +40 to +80 while open, then given back
  *(corrected 2026-12-19, 5807, 9.6: the private bytes are given back; 48 to 115 MB of address space that go with the first screens after a load are not)*;
  a turn: the heaps grow 1 to 5 MB, the rest swings in the 32 MB areas
  (highest 2 s sample 117 above the idle level, given back). The player's +131 and +93 do not occur on Windows.
- **So the player's extra 449 MB after the load and most of the 343 MB of growth are not in the EXE's heaps of this save on Windows** [L]; that
  they are DXVK's and Wine's is [I] (5799, section 9.4: DXVK's figure for system memory stayed at 11 to 71 MB in another session of this player). DXVK keeps memory the game can write to in chunks of up to 16 MB in a 32-bit process and keeps up to 64 MB
  of unused ones [C, DXVK master's `dxvk_memory.cpp`]: growth in steps is what that gives. Other causes: 2560x1440 instead of 1920x1080, ten
  played turns of actions we did not repeat.
- **The ceiling is the root cause [I, strong].** The player's EXE failed at 2761 MB committed. A public guide (CivFanatics thread 705335,
  2026-11-02, read only) reports that under normal Proton Wine's Linux half takes about 1.4 GB of the game's 4 GB and leaves about 2.6.
  4096 - 2761 = 1335 MB fits. On Windows the same build had 1.2 GB free. The stock route of this save commits 3033 MB after the load: under
  such a ceiling it would not even load. The player's boot line does not prove the fixed share: it says free 500 MB, but Wine counts unused
  space as reserved, so the 2330 MB "reserved" there are only an upper bound.
- The guide's remedy, `PROTON_USE_WOW64=1`, moves the Linux half above 4 GB, but is said to crash the game at start unless a small prebuilt
  `msimg32.dll` from the forum lies beside the EXE. Not tested by us, not to be recommended (no third-party binary). Whether the switch works
  alone on a current Proton is a question for a Linux player.

**What can leave the EXE:**

| Candidate | MB | Cost and risk |
|---|---|---|
| Pack the terrain blocks that hold one value (second half of upstream #13810) | **about 131**: 151,870 of 282,240 height blocks (74.2) and 232,025 kind blocks (56.6) counted in the live pools [L] | medium: the server's live terrain writer refuses packed blocks today and must learn to unpack them (`../03-dll-engine-boundary/upstream-13810-terrain-memory.md`); the shrink needs a moment with both copies |
| The draw lists the EXE leaks at a mod change (32 of the 80 blocks of 576 KB and their smaller companions; section 9.3; corrected 2026-12-18 by 5782, was "up to 44, owner unknown") | **28.5 after the first mod change, 28.5 more per further one** | low to medium: the proxy frees them with the EXE's own free functions, which it already calls for the UI draw buffers; no code write |
| The 48 live draw lists with 8,192 places, at most 534 used | at most 20 | medium to high: the EXE fills them without a bounds check; not recommended before a measurement |
| Blank pages in the EXE's other large blocks | at most about 130 | not one fix but many owners; not recommended as a first step |
| Our own share | at most 50 | small pieces; not worth a ticket before the two above |

None is small and safe enough for a hotfix.

### 9.2 How much address space is left under Wine, without reserving anything (ticket 5781, 2026-12-18)

**free = 4096 MB - the process's virtual size + what `VirtualQuery` calls free.** Read from the sources by web fetch (Valve's Wine,
branches `proton_9.0` and `proton_10.0`, and the GitHub mirror's `master`: `dlls/ntdll/unix/virtual.c`, `process.c`,
`dlls/wow64/process.c`; Linux v6.12 `mm/mmap.c`). **No run under Wine has been made** [C for the source, I for a player's system].

| Fact | Where | Mark |
|---|---|---|
| `NtQueryInformationProcess`, class 3 (`ProcessVmCounters`), for the own process reads `/proc/self/status`; `VmSize` goes into `VirtualSize` (all three versions) | `fill_vm_counters` | C |
| `VmSize` counts every mapping, also those without access: Wine's Linux half and its reserved areas | `vm_stat_account` | C |
| on i386 an address without a view is `MEM_FREE` only inside a reserved area, and such an area stays mapped without access after a release; so `VirtualQuery`'s free is part of `VmSize` and is added | `get_memory_region_size`, `unmap_area` | C |
| a falsely reserved region has `Protect` = `PAGE_NOACCESS`; a real reservation has 0 (Windows too, checked by the test) | `fill_basic_memory_info` | C |
| `master` tests each gap itself with a mapping at a fixed address: there `VirtualQuery` is right, nothing may be added | `get_memory_region_size` | C |
| the new WoW64 has no false regions (`#ifdef __i386__`) and cuts the 64-bit virtual size to 32 bits | `put_vm_counters` | C |

The rule (`proxy/src/proxy_addrspace.h`, `Count`): no false region, or `VirtualQuery`'s free is at least 4096 MB - virtual size: take
`VirtualQuery`'s figure. Otherwise add. Never too high; too low by at most the 22 MB or so that `VirtualQuery` shows, and only when nearly
nothing is left. Virtual size 0, over 4096, below committed, larger gap than the false regions, or a highest user address
below 4 GB: "not known", no number.

**Limits.** The largest block is known only as an upper bound ("at most N MB in one piece": the longest stretch of free and false
regions, never above the total). A total near 0 proves the ceiling, hundreds of MB refute it; between them fragmentation stays open.

**Trial reservations were considered and dropped.** The halving search for the largest reservation holds the whole largest
hole at its last success: with little space left another thread's allocation fails then, a crash made by the diagnosis. Trials of
at most 1 MB at fixed addresses would be much safer, not free of risk, and are not needed.

**In the product** (first build after 0.1b9h2): under Wine only, a thread of the proxy takes a sample every 10 s (it reads only);
`vpproxy.log` gets a line `address space left: ...` at the first sample, every 5 minutes and when 32 MB moved; `exe-crash.txt` and
`report.txt` print the newest sample with its age. The old `address space:` figures stay, marked. On Windows nothing changes.

**What the player of fork #114 would have read** cannot be worked out: the log has committed 2761, free 22 and 1313 MB neither, but no
virtual size. The line would have said between 22 MB (virtual size 4096) and 1335 MB (virtual size 2783). Section 9.1's other evidence
points to the low end [I]; the next report decides.

Sources (sections 1 to 8): `research/sources/memory-notes/civ5-memory-investigation-log.md` (section 1; section 3: "Where the ~3530 MB
process ceiling comes from", "The DLL owns 8.9%", "The big memory belongs to the renderer", "Where the textures actually
live", "vmmap64.exe silently mis-classifies", "Lua is a third...", "Coverage audit", "Owner donuts", "Why the ceiling is
~3.5 GB", "The 'engine blocks under 1 MB' are the EXE", "Memory Myths" pie), `civ5-lua-memory-profiling.md`,
`civ5-alloc-hook-instrument.md`, `civ5-exe-disable-systems.md`; `research/sources/shell-gates/GATES.md`.

### 9.3 The 80 blocks of 576 KB: the renderer's draw lists, and a leak of 28.5 MB per mod change (ticket 5782, 2026-12-18)

Read offline: nine full dumps of EXE build 4390913, five of build 26577625 (2026-11-15 to 2026-12-12) and a
decompile of build 4390913. No game was started. Addresses are VAs of 4390913; build 26577625 has the same table with the same
layout. Tool: `server/evidence/5782/drawlists.py` (reads a full dump by itself).

**What they are [C].** The D3D11 renderer keeps a table of **draw lists** at 0x4D0BB58: 64 bytes an entry, entries 1 to 1,022 usable. A
command in the frame's command stream can name a list instead of one draw (the list is the "object" of
`../06-tooling-and-workflows/fork26-worker-planner-crash.md` 6.2). Creator 0x8C6B00 (capacity in items, capacity in data bytes) takes a
free entry (0x8C5EC0) and allocates in 0x8CDDF0 (`..\core\CommandStream.cpp`):

- one block of **2 x capacity x 36 bytes** for the items. 2 x 8,192 x 36 = **589,824 bytes**, the 576 KB;
- one block of 2 x data bytes for the shader constants, 128 KB for nearly every list.

The factor 2 is the double buffer: the game fills one half while the renderer draws the other; 0x8CDEB0 swaps them once a frame.

| Entry field | Meaning |
|---|---|
| +0x00, +0x04 | capacity in items, in data bytes |
| +0x08, +0x30 | items in the half being filled, in the other half |
| +0x0C | the entry's own number |
| +0x10, +0x28 | items, this half and the other |
| +0x14, +0x24 | data, this half and the other |
| +0x18, +0x2C | write position in the data, bytes used in the other half |
| +0x38 | next free list of the same owner |

**Who makes them [C].** The counts follow T, the job-thread count (`MaxSimultaneousThreads` = 8 in config.ini, `[0x6196D54]`), not the map:

| Owner | Creator | Lists | Capacity | MB with data |
|---|---|---|---|---|
| Unit system (0xD02200), start 0x405C70 | 0x7A2470 | 4T = 32 | 8,192 | 22.0 |
| City system (0xCD0D98), start 0x5640A0 | 0x77CCD0 | 2T = 16 | 8,192 | 11.0 |
| the same | 0x5AFE60 | 2T = 16 | 1,024 | 3.1 |
| Landmark system (0xDB13D8), start 0x636590 | 0x5D2840 | 2T = 16 | 4,096 | 6.5 |
| movement path 0x595690, two more pools of 16 lists, waves | | 36 | mostly 1,024 | 8.8 |

A game after one mod change holds 163 to 171 lists, **80 to 85 MB**, on every map and turn seen. The 80 blocks are the Unit start 32,
**the Unit start again 32**, and City 16.

**A third of it is a leak of the EXE [C].** `SetActiveDLCandMods` (0x6B8E50) starts the Unit and Landmark systems again when a mod with
`ReloadUnitSystem` / `ReloadLandmarkSystem` = 1 is active (CP, VP and EUI are). The creators then set the head of their chain of lists to 0
and make a new set; nothing frees the old one. So **each mod change leaves 48 lists = 28.5 MB behind** (32 x 720,896 + 16 x 425,984 bytes):

- In the dumps of one game after one change the first Unit set and the first Landmark set are unused, nothing in the EXE's data points at the old sets' chains (searched
  over all memory of one dump; about 30 scattered values match by chance [I]), and the old 32 item blocks hold only zeros: nothing was
  ever drawn with them. 5772 counted the same on fork #114's save: 31 of the 80 blocks were equal copies of one other block [L].
- Control: two dumps of a run whose Unit system was switched off at the start have one Unit set, 48 blocks and 50 MB of lists.
- **One session with 20 mod changes** (ticket 0812: in and out of the Mods menu ten times, 2026-11-26, dump `end-stuck`) holds
  **1,022 lists, 591 MB, 535 MB of them left behind**: 20 Unit sets, 19 Landmark sets.
- A load from inside a game changes no mods and makes no new set: 0121 measured 1.7 MB a reload (Tiny) and 6 to 10 (huge).
- So a player who leaves the game, switches the mods off and on again (two changes) loses **57 MB** each time; measured 57.7 (9.5) [L]. Stock does the same.
  **Corrected 2026-12-19 [L]:** it is BACK in the Mods menu that changes the mods. Exit to Main Menu, MODS, NEXT and a new game from there change nothing.
- **A modpack-form game is not hit [C]** (ticket 5791): the restart needs a mod with the property that is also ACTIVE in the mods database,
  and a modpack activates none. The one modpack dump (2026-12-12) has one set of each. The mods form, the usual one, is hit. (Until 5791: "open".)

**The table also runs full [C, the effect I].** At the 19th mod change of one process no entry is left. The creator then answers with
entry 0 and initialises it again and again: every list of the new Unit set is the same entry, whose next link is itself (seen in the
dump). **Mended by 5824 (9.8): the numbers are given back.** The lists in use are not those (9.5: the slots keep the first game's lists), so the threads do NOT all share entry 0 at once, as this section
said until 5791; only a pool that runs short takes entry 0 from its chain [C by code, the effect I]. 591 MB are gone by then, so a long game runs
out of address space first.

**Is the memory needed?** The lists are written while units, cities, landmarks and the movement path are collected for a frame and read in
the same or the next frame; they are freed only when the renderer ends (0x8C5760, 0x8C55A0), not at the way back to the menu. A living
list is used far below its size: at most 534 of 8,192 items and 1,271 of 4,096 in fourteen dumps, but the data half was nearly full (65,456 of
65,536 bytes) in late games. The fill routine (0x79A120) has **no bounds check**.

**Can it go?** The leaked part yes, without a code write: the table is in the EXE's data, and the two functions that free the blocks (operator
delete[] and the aligned free) are in the proxy's build table and already called for the UI draw buffers (`proxy/src/proxy_uidraw.cpp`). The
renderer's own end skips an entry whose pointers are 0 [C]. Gain 28.5 MB in every modded game, the same on small, standard and huge maps: 18 MB
(20 MB of address space) go back to Windows at once, because blocks of 576 KB are separate areas; 10 MB become free room in the EXE's heap [I].
**Corrected by 5791:** this section said "the older set goes, tell it by creation order". That rule would free the lists being drawn with from the
second game of a process on; the right rule is in 9.5.

**Not the bytes of ticket 5780** [C]: those are the two terrain pools of 282,240 blocks, other allocations with another owner.

**Trap for dump readers:** a 64-bit debugger writes addresses above 2 GB of a 32-bit game sign-extended. Without cutting them to 32 bits the
dump above seemed to miss 320 MB.

### 9.4 The compositor log of fork #114's player: an earlier session of three hours without a crash (ticket 5799, 2026-12-18)

Read: `shell_composite.20261218-185142.log` (108,723 lines, not in git) and, for the clock and the time of the crash, the package of 9.
Scripts and numbers: `server/evidence/5799/` (`logoverview.py`, `memcourse.py`, `longframes.py`, `turnpeaks.py`, `numbers-5799.txt`).

**The crash is not in this log [C].** It is an earlier session of the same day, whole, and it ends in order. One clock:

| Event | Player's clock (UTC+1) | EST | From |
|---|---|---|---|
| an older session ends (before 0.1b9h1 was out) | 12-17 14:41:00 | 08:41 | one of this log's first lines [C] |
| **this log begins** (process 308) | 12-18 15:43:18 | 09:43 | [C] |
| **this log ends**, `why=exit`, after 11,304 s | 18:51:42 | 12:51 | [C] |
| the crashed session begins (process 316, save of turn 635) | 20:27:47 | 14:27 | name of its run folder [C] |
| the player ends turn 645 (`AutoSave_Post_0645` written) | 21:38:12 | 15:38 | file time in the save's zip [C] |
| **the crash**, 4,271 s after the start, **47 s into the AI turn** | 21:38:59 | 15:38:59 | `exe-crash.txt` [C] |
| the issue is opened | 21:46:14 | 15:46:14 | 20:46:14 UTC on GitHub; one minute after the package was zipped (21:45:16): the offset is one hour [C] |

So "in the AI turn" is now shown [C] (5772 had it open), and the player's words say the same.

**The session [C unless marked].** EXE build 26577625, 2560x1440, RTX 4070 Ti SUPER, map 180x94; a Mods-menu game (the DLL loads from
`MODS`); one map load, one process. `ring_sync=cpu`, `ring_sync_why=exe_wine`. Three LOUD lines, all within 0.2 s of the first picture and
all expected: two held frames at the load, and the CPU sync under Wine. No lost device, no failed allocation, no second start, no crash line; every
wait for the server exact, the longest after the load 93 ms. Mean frame 8.5 ms. Three runs of frames with a moving camera and a standing world (2.2, 1.5,
1.3 s, 17:02 and 17:10). The log holds no turn number. 28 single frames of 0.86 to 0.92 s come every 4.8 to 9.0 min: the end of each AI
turn with its autosave [I: on our own Windows run of the save each of three turns has one such frame, of about 2 s]. So about 28 turns; the crashed
session made ten in 71 min, the same pace.

**Which memory figures the log has.** `vidmem 10s` gives private bytes, working set and video memory. Private is 0.0 in all 1,130 lines: Wine does
not fill it in. Working set under Wine is the resident memory of the whole process, Wine's Linux half included [I, from memory of Wine's source, not
read again]. It is **not** the committed memory of the table in 9, and reserved space is missing from it. All that follows with certainty: free
address space was at most 4096 MB minus the working set.

| from (player's clock) | working set, lowest | highest | free at most | video memory, highest |
|---|---|---|---|---|
| 15:43 load and first turns | 1027 | 2744 | 1352 | 2342 |
| 15:55 | 2535 | 2704 | 1392 | 2071 |
| 16:07 | 2582 | 2706 | 1390 | 2071 |
| 16:19 | 2614 | 2718 | 1378 | 2073 |
| 16:31 | 2627 | 2743 | 1353 | 2081 |
| **16:43** | 2637 | **2919** (16:55:13) | **1177** | 2084 |
| 16:55 | 2661 | 2776 | 1320 | 2086 |
| 17:07 | 2664 | 2785 | 1311 | 2086 |
| 17:19 | 2672 | 2771 | 1325 | 2086 |
| 17:31 | 2675 | 2780 | 1316 | 2086 |
| 17:43 | 2686 | 2804 | 1292 | 2086 |
| 17:55 | 2666 | 2797 | 1299 | 2086 |
| 18:07 | 2667 | 2748 | 1348 | 2086 |
| 18:19 | 2670 | 2820 | 1276 | 2086 |
| 18:31 to the end | 2559 | 2853 | 1243 | 2086 |

- **Memory rises in every AI turn and is given back** (most of it with AI leaders' screens: corrected 2026-12-19 by 5805, 9.4.1). Highest sample of a turn against the level before it: median **+99 MB**, 17 to 321 (the first
  turn, which still holds growth after the load; without it at most 271), 28 turns. The highest sample lies 42 s (median) before the long frame
  at the turn's end. On Windows the same happens with the same save: +50 to +75, 39 s (run A1 of 9.1). A sample every 10 s misses short peaks.
- **The quiet level grows, and not only as an after-effect of the load:** the lowest sample of a turn goes from 2,518 to 2,731 MB, 5.8 MB a turn over
  27 turns; without the first five turns **4.0 MB a turn** (standard error 0.5; 2,615 to 2,731, +116 MB in 22 turns), without the first ten 3.1. The
  session's last turn is left out (the map being taken down). The growth slows, but it does not stop. (A fresh start grows
  by about 40 a turn over its first ten turns: 9.4.1.)
- **This explains the crashed session's last jump [I, strong]:** its +93 MB lie between 4,145 s and the crash at 4,271 s; the AI turn began at
  4,224 s. That is the usual rise of an AI turn, not an unusual event. Its +131 MB between turns 639 and 640 stayed (9.4.1).
- **Length of play alone is not the cause [C for these two]:** about 28 turns in 3 h 8 min went well, and the game failed after ten turns in 71 min from a
  fresh start. A restart is no cure, but it probably gives some room back [I]: the level grew by 116 to 213 MB in this session, about as much as 5780
  would give (131) or one AI turn takes. Measured since (9.4.1): the next start stood
  about 370 MB lower, and that was used up after ten turns.
- **Video memory was not short:** 2.1 GB used of a budget never below 10.8 GB, level for two hours. The other reading of the crash in K82 (no video
  memory) is unlikely [I: same machine and map, but another session].
- **DXVK's own memory in system RAM is small:** the non-local figure is 11 to 71 MB all session. So 9.1's guess that the player's extra 449 MB are
  DXVK's has no support here; video memory that is mapped into the process is not shown by this figure [I].
- Our model capture's stagings hold **4.7 MB**, not the 64 MB of the cap [C].

**What it means for the ceiling (K82).** It does not prove it and does not refute it. The working set stood above 2,761 MB in 62 samples without harm, but it
is another measure than the 2,761 MB committed at the crash. With the 1.3 GB that K82 gives to Wine's Linux half and a committed size like
the crashed session's (2.4 to 2.7 GB), both sessions ran a few hundred MB or less below 4 GB, and an AI turn's rise of 100 to 270 MB decides [I].

| Ticket | Does its remedy fit? |
|---|---|
| 5780, 112.6 MiB (118 MB) for good, measured on this save 2026-12-19 (was "about 131 MB", the estimate before the spares and the marsh reserve) | yes, best of the three: more than the rise of 25 of the 28 turns. Not a guarantee: one turn rose by 271 |
| 5781, free space under Wine in the log | yes, and needed: this log's private figure is empty under Wine. Its line every 10 s catches an AI turn's rise |
| 5791, 28.5 MB per mod change | fits, small: the player starts from the Mods menu, so the ticket's question does not matter here; one load in the process, so 28.5 MB once |

**The one file that helps now:** the compositor log of the crashed session, in the game's `Logs` folder, `shell_composite.20261218-2138NN.log` or `-2139NN`
(the name is the time of its last line), or still `shell_composite.log` if the game was not started since. It shows working set and video memory every
10 s up to the crash. It settles the question of video memory; **the ceiling itself is settled only by a report from a build with 5781.**

**Not proven:** the ceiling; what Wine's Linux half takes; that the failed call had no address space left; what the working set counts; that the 28 long
frames are the turns' ends; that this session ran 0.1b9h1 (the log does not say) and the same game; what rises in an AI turn.

#### 9.4.1 The crashed session's own log (ticket 5805, 2026-12-19)

Read: `shell_composite.20261218-213858.log` (42,114 lines, not in git), beside 5772's package of the same session. Scripts: 5799's four and
`server/evidence/5805/noworld.py`; numbers in `numbers-5805.txt` there. Times are the player's clock (UTC+1).

**What this log corrects in 9.4:**

1. The rise is not evenly "every AI turn": the large rises come with an **AI leader's screen**. Turns with one in the last 100 s: median +84 (9.4's session +91,
   up to 268); turns without: 34 and 48 (9.4's: 8 to 49, six turns). 31 of the 36 rises of 60 MB or more between two samples fall together with such a
   screen, though only 10 % of all samples do. 5772 measured +40 to +80 for a leader's scene on Windows.
2. "The quiet level grows 4.0 MB a turn" holds for a settled session only. Here it went from 2,369 to 2,776 MB in ten turns, about **40 a turn**. 9.4's
   session also took about 290 in its first ten turns.
3. So a restart gives back more than "some room": 2,741 MB at the end of 9.4's session, **2,369 after the next start: about 370 MB** [L; same game I]. Ten
   turns later it was used up.
4. The 0.9 s frame is the end of an AI turn [C]: this log has ten for the ten turns 635 to 644, the last at 21:31:06, the second the server wrote turn 644.

**It is the crashed session [C].** Process 316, first line 20:27:48, last 21:38:58.731; the crash record says 21:38:59.054. Its run folder is
named 20261218-202747-316. The log it found was 9.4's, so no start lies between them. The last line is whole; there is no `why=` line, so the log stops, it does not end in
order. That fits a crash within the next 0.3 s.

**The last minutes:**

| Time | What | Working set |
|---|---|---|
| 21:38:12 | the player ends turn 645 | 2,775 |
| 21:38:23 | an AI leader's screen, about 1 s | **2,890** (+116 within 10 s) |
| 21:38:33 | the highest sample of the session | 2,893 |
| 21:38:35 to 21:38:56 | a leader's screen stands open for 21 s | 2,877 |
| 21:38:56 | the world is drawn again | no sample |
| 21:38:58.7 | last line: 120 frames a second, nothing unusual | no sample |
| 21:38:59.05 | **the crash, about 3 s after the leader's screen closed** | committed 2,761 |

No failure line, no lost device, no refused allocation, no lost fight (the last one ended in order 55 s before), no stall. One unexplained stall
17 min earlier: 21:21:57, 8.4 s in the player's own turn, after which the level stayed **125 MB higher**. Nothing in the three logs names it. The +131 MB
that 5772 saw at 2,854 s is partly a sample taken beside a leader's screen (21:15:21), partly this step [I].

**Leader's screen [C by the code, I for each case]:** frames without the world's UpdateViews, 23 stretches in this log; the proxy counted 24 finished diplomacy requests.

**Video memory played no part that the log can show [L]:** 2,071 MB from 21:22 to the last sample 6 s before the crash, budget 11.3 GB; the non-local
figure was 15 MB. The last 6 s are not covered. K82's other reading (no video memory) can be dropped.

**Address space:** the log has no free figure and no largest block; private is 0.0 under Wine. But this session has both measures. At the proxy's
samples from 1,068 s on the working set is 77 to 132 MB **above committed** (116 at the crash).

**K82 stays open, but narrower.** For it: video memory is out, and no other failure is seen. Against a fixed limit of 2,761 MB: the working
set was 16 MB higher 25 s before the crash, and 42 higher in 9.4's session, which by the same difference is about 2,790 to 2,840 MB committed, without a
crash [I]. So a total alone does not explain it. What fits is that no free piece was large enough (DXVK asks for blocks of 4 MB and more), or that the room left
by Wine's Linux half differs from session to session [I]. **What decides it:** a crash report from a build with 5781 (`address space left:`): near 0
proves it, hundreds of MB refute it.

| Ticket | In this very session |
|---|---|
| 5780, 131 MB | enough for this moment [I]: committed 2,761 becomes about 2,630, less than the 2,647 to 2,673 that the game held for 20 minutes. Not a cure: the level rose by 407 in ten turns, so it buys about three of them |
| 5791, 28.5 MB | not enough alone (2,732); with 5780 about 160 |
| 5781 | the one that decides K82 |

**Not proven:** that the failed call had no address space left; what the 125 MB step is; why a leader's screen takes about 100 MB here; that 5780's bytes come back in pieces DXVK can use.

### 9.5 Which draw lists are left behind, and freeing them from the proxy (ticket 5791, 2026-12-18)

**Rule [C]: what hangs together in a chain of two or more lists that neither its pool's slots nor its free head lead to is dead. Its age says nothing, its numbers neither.**
Addresses are VAs of build 4390913; code read there, checked on the 14 dumps of 9.3 (both builds).

| Pool | At | Slots | List capacity | Set |
|---|---|---|---|---|
| Unit | 0xD02200 + 0xCA0 | 4T, step 0x20 | 8,192 | 4T lists |
| Landmark | 0xDB13D8 + 0xC2C | 2T, step 0x10 | 4,096 | 2T lists |

Pool fields: +0x00 T, +0x08 2T, +0x10 head of the free chain, +0x14 the shortage, +0x18 data capacity, +0x1C item capacity, +0x20 the slots.

1. Frame start of a pool (Unit 0x440250, Landmark 0x5BA950): every slot's list, with what hangs on it, goes to the FRONT of the free
   chain; 0x582E90 makes single new lists for the shortage the last frame had; then each slot takes one list from the front. Job threads that fill a list take another.
2. A system's restart at a mod change (creators 0x7A2470, 0x5D2840) sets the free chain to the new set and does NOT touch the slots.
3. So at the next frame start the slots' old lists go in front of the new set again: **the set the first drawn frame used stays in use for the
   whole process; every later set waits unused at the chain's end**, until the next restart cuts it off.

Game 1 of a process therefore leaves the boot's set behind (never drawn with), and from game 2 on it is the later sets that are lost. "Keep the newest, free
the older ones" (the first text of ticket 5791 and of 9.3) frees the lists in use. Dump proof, 20 changes (0812): in reach are lists 116 to 163, the
first game's, and entry 0; 19 Unit and 18 Landmark sets are out of reach, none of them ever written or named by the last frame.

**What is lost is one linked CHAIN, the free chain as it stood [L] (2026-12-19, SLOT #49721; corrects the sentence above and the first version of the
change, which knew only whole sets with consecutive numbers).** Read from the table of a running game (build 26577625, VP 5.5.1, T = 8, huge map, turn
350) in game 1, 2 and 3 of one process; game 3 entry by entry: `server/evidence/5791/observed-game3.txt`. Out of reach in game 3, five chains:

| Chain, head first | Lists | Drawn with | What it is |
|---|---|---|---|
| 208, 207 ... 178, 164 | 32 units | never | the set of the change "mods off" of trip 1, whole |
| 305, 304 ... 275, 273 | 32 units | never | the same of trip 2 |
| 137, 147, 254 ... 225 | 32 units | 2 of them | the free chain at the end of game 2 |
| 152, 172, 154, 153, 174, 173, 170, 148, 161, 166, 160, 176 | 12 landmarks | all | the free chain at the end of game 1: 28 lists less the 16 in the slots |
| 165, 267, 263 ... 266, 274 | 17 landmarks | all | the free chain at the end of game 2: 33 less 16 |

- **The EXE gives numbers out again:** 164 and 273 were small lists of 9 items in the games before (game 1 counted 164 at another size, game 2 showed 273
  with 0 KB); when those ended, the next set's first list got the number. So a set need not have consecutive numbers.
- **One list is in no chain: 144** (a unit list, 36 items drawn, link 0). Game 1 had 33 unit lists (177 was made when the pool ran short), 32 slots: its free
  chain was one list long, and that was 144 [I by count]. A chain of one is left alone.
- Nobody else links lists of these two sizes: the link is written by the pools' creators, the maker for a shortage (0x582E90), the frame start (0x649380) and
  a thread that takes one more list (0x4D5C50) [C]; the movement path's and the waves' have 1,024 items [L]. **Wrong here until 5824: "City's are single".** They are only once City has drawn; City has
  a pool of the same kind with lists of the Units' size, and this rule alone could free them (K85a). 9.8 has the mended rule.
- With the first version of the change (whole sets only) the lists held 56.4, 108.0 and 158.5 MB in games 1, 2 and 3 [L].

**The live proof [L] (2026-12-19 05:29 to 06:29 EST, SLOT #50144).** Test copy c5h-551-b, EXE 26577625, VP 5.5.1 mods form, published installer 0.1b9h1 with
its shipped options, the same cut's proxy with the change; huge map, turn 350, T = 8; one process per arm. A trip is Exit to Main Menu, MODS, NEXT, BACK (the mods off;
the harness's main menu switches them on again) and the load of the same save. Counted from outside: `server/evidence/5791/dl5791.py`.

| | blocks of 576 KB | all lists, MB | left behind (chains) | given back |
|---|---|---|---|---|
| with the change, game 1 | 49 | 57.1 | none | 48 lists, 28.5 MB |
| game 2 | 80 | 80.0 | none | 62 lists, 34.8 MB |
| game 3 | 80 | 80.0 | none | 96 lists, 57.0 MB in 1.2 ms |
| without (`VP64_DRAWLISTS=0`), game 1 | 81 | 85.2 | 32 + 16 | |
| game 2 | 146 | 142.9 | 32 + 2 + 32, 16 + 11 + 16 | |

- So 28 MB less in the first game, 63 MB less in the second, and no growth after it, where stock loses 57.7 MB with every trip. The heap walk of 5772 counts the same at the
  end of each arm: 80 and 146 blocks. No LOUD line, no box, no crash, both arms stopped in order.
- Game 2 holds 31 blocks more than game 1: the one unused new set in the free chain (below).
- Pictures of game 1 and game 3 are equal by eye (units, two cities, landmarks, improvements; 6 to 10 % of the pixels differ, which is water, units in motion and a tooltip). All
  shots show ONE view: the camera goes back to the selected unit.
- **Where the loss happens for a player:** after a game, MODS and NEXT alone gave no new list number and no second start of the DLL. BACK did. (Seen with the harness's main menu; the
  stock menu's own way was not run.)

**Why a list of such a chain cannot be in use.** A thread gets a list by taking the HEAD off the free chain (compare-and-exchange of the head with the head's
link), and the taken list's link is set to 0, or to the list that was in its slot [C]. Nobody links to a head. So a list that another list of the
chain links to was never taken since it was put there, and the chain's own head, had it been taken, would no longer link into the chain but be 0 or lead to a
slot's list, which is in reach. A chain of two or more lists, all out of reach, that ends in 0 therefore holds no list a thread has taken.

**The change** (`proxy/src/proxy_drawlists.cpp`, tests `proxy/tests/drawlists/`): at the bridge's frame hook (the EXE's main thread) it looks when the last list
number has changed. Each look walks everything anew and is bounded. A dead chain is freed after 30 SUBMITTED frames in which it was out of reach, unchanged byte
for byte and not among the last frame's lists (0x2FE5E40, count 0x3011214); frames are counted by the renderer's own number (+0x33F74 of [0x3010570], counted up in 0x8C5A70 after every submission), because with the server drawing units and landmarks no pool list need swap; one chain a frame, by the EXE's own end of a list (0x8CD4B0), then the
four pointers and the two capacities are set to 0, which is what the EXE's final clean-up skips. Anything unexpected (a chain that changes, leads out of the table, to a list of another kind or to one that two lists lead to, or a block held twice): nothing more is freed, one LOUD line,
the game goes on as without it. `VP64_DRAWLISTS=0` in the EXE's environment switches it off (for tests; not an option for players).

Is the hook a safe moment? The frame's collection, its drawing and the submission are one call tree under the app's render call (0x628230 -> scene
passes 0x5893F0, 0x7492E0 -> 0x7058B0, 0x472540, 0x7A6680; submit 0x8C6B40) [C]; the hook is a Lua event of the app's update [C], on the same thread and
outside that tree. That the collection's jobs are joined before the submission is [I]; if not, one look may miss a list, and the window of 30 looks is the protection.

**Left for a second step:** one unused new set of each pool stays in the free chain from game 2 on (28.5 MB once, no growth): left as it is, by decision (9.8). The freed entries'
numbers were not given back, so the table still filled after about nine such trips: done in 9.8, which also replaces "freed by the EXE's own end of a list, then the pointers set to 0" above.

### 9.6 Leaders' screens: what the EXE keeps for them, and the game's own switch (ticket 5807, 2026-12-19)

**The result: a visit leaves almost nothing. The 21 leader scenes that the EXE loads with every game are what costs: about 160 MB, in stock and with
the patch. The game has its own setting that takes them out, `MaxResidentScenes` in `GraphicsSettingsDX11.ini`. With 1 instead of -1 the EXE holds
150 to 165 MB less [L], and a leader whose scene must be read again opens about 0.15 s later.**

Run: fork #114's save (turn 645, 29 majors) on a test copy, VP 5.5.1 mods form, 43-civ DLL, 0.1b9h1, 1920x1080, RTX 4080, EXE 26577625, 04:36 to 05:28 EST,
one launch per arm. Tools: `server/evidence/5807/` (`live5807.sh`, `visits.py`, `steps.py`; tables in `numbers-5807.txt`).

**How the EXE does it [C, build 4390913; the counts read live on 26577625]:** at game load the handler 0x5985B0 loads one scene for each AI major 1 to 21
and keeps them until the session ends. A list, least recently used first, holds the resident ones (leader object 0xDA2780: count +0x18). When a scene is
loaded (0x543B60) or shown (0x757690) and the count is above the limit at 0xD90F08 (`.data`), 0x467AE0 frees the oldest one's models and textures; only
one per call, so the limit must be set before the load. Showing a freed scene reads it again (0x6EC820). The limit comes from the ini key
`[LeaderheadSettings] MaxResidentScenes` (-1; 0 is turned into no limit). Its own comment there: "Maximum number of scenes to keep in memory."

**After the load, MB [L]:**

| | private | CRT heap | process heap | free address space | largest free block |
|---|---|---|---|---|---|
| patch, -1 | 1,729 | 1,234 | 199 | 1,468 | 1,409 |
| patch, 1 | **1,579** | 1,078 | 194 | **1,656** | 1,597 |
| stock, -1 | 2,303 | 1,754 | 165 | 886 | 823 |
| stock, 1 | **2,138** | 1,599 | 161 | **1,037** | 978 |

- **The holder is the EXE:** its CRT heap is 155 MB smaller on both routes, about 7.7 MB a scene. Nothing of ours, and little of the driver's. After all visits the
  difference is still there (private 1,743 against 1,583). Video memory at rest is the same in both arms (617 to 640 MB).
- **The load is not shorter:** with 1 the EXE still reads all 21 scenes and frees each one (3.8 s against 4.0 with the patch, 3.8 against 3.2 in stock).
- **What 2 or 4 would give [I, from 7.7 MB a scene]:** 1 gives 154 MB, 2 gives 146, 4 gives 131. With 1, two leaders in turn are read again each time; 4 covers
  the usual back and forth for 23 MB.

**Visits** (leader A, A again, B, C, A closed at once, B, C denounces; 10 s open, 25 s rest, 60 s idle before as the control):

| | first visit, while open | stays of the first visit | all later visits together | longest frame at the opening (patch) |
|---|---|---|---|---|
| patch, -1 | +41 private, +190 video memory | +12 private | +4 | 63 to 100 ms |
| patch, 1 | +43 | +12 | +3 | 192 to 247 ms when read again, 75 when resident |
| stock, -1 | +44 | +14 | +9 | not measured |
| stock, 1 | +23 | -4 | +4 | not measured |

- What stays of the first visit lies in the driver's 32 MB areas, not in the heaps (CRT heap +0.3, idle control 0). A second visit to the same leader adds 1, a
  first visit to another 0 to 4. The free address space moves by single 32 MB areas, up and down: no leak over seven visits.
- The screens that AI leaders open by themselves **right after a load** (5 here) go with a fall of the free address space: 54 MB (patch), 48 (patch, 1), 115 (stock), 71 (stock, 1). It
  does not come back, and later visits do not repeat it. The same minutes also hold other first uses (pictures of the interface), not told apart.
- Offline test [L, own program `trimtest.cpp`, RTX 4080]: a burst of texture uploads leaves the same 32 MB areas, also after the textures are released.
  `Flush` and `IDXGIDevice3::Trim` empty them (private 46.6 to 13.9 MB, at most one area returned, 1 to 65 ms a call). Too little for a product change on Windows;
  under Wine it gives nothing: DXVK's Trim is an empty function [C, DXVK master].

**Pictures with the limit at 1:** 17 of 17 looked at show the right leader, complete, not black, the visits the same as with -1 by eye: leaders that opened by themselves,
the visits, one after a screen closed at once, one denouncing [L]. In the AI turn of the same launch three more leaders opened and were read again; no picture of those, no box, no crash.

**Under Wine [I]:** the 155 MB are the game's own heap blocks, so they should be gone there too: fork #114's 2,761 MB committed at the crash would be about
2,605; with 5780 (131) and 5791 (28.5) about 2,445. At the 40 MB a turn of 9.4.1 that is about eight turns, four of them from this. The limit does **not** explain or lower the +84 to +268
MB at a leader's screen (9.4.1): the rise on entering is the same with -1 and 1. That rise is the upload of the shown leader's textures; on Windows most of it
is video memory, under DXVK the copies on their way (up to 48 MB in flight) and its pools lie in the EXE's address space, and unused ones go back
after 20 s [C for DXVK's rules, I for the case].

**The 125 MB step after the 8.4 s stall (9.4.1):** no cause found. In those 8.4 s the proxy's log has no plot read by the EXE's main thread and the server's
log no frame [C], so the EXE's main thread stood still, outside the DLL [I].

**Proposal:** a key of our options file (for example `[Memory] LeaderScenesKept`), written by the proxy into the EXE's `.data` before the game load; build table, the old
value checked: only -1 is replaced, a number the player has set wins. It changes stock's behaviour, so it belongs in the installer (D255). Default: 1 under Wine;
on Windows off until a slow disk has been measured. Built by 5822 (section 9.7), which also settled that the EXE does not write our number into the player's ini. By the code the limit also covers
the 43-civ scenes above slot 21 (`LeaderScenes = 2`, +212 to +233 MB in 5104), which go through the same handler [C]; not run.

**Not proven:** Wine itself; a slow disk (the files were in the system's cache here); two leaders' screens directly after each other without a gap; a long game; more than one
launch per arm.

### 9.7 Our key for it: `[Memory] LeaderScenesKept` (ticket 5822, 2026-12-19)

**The proxy writes the number into the EXE's `.data` before every game load, only where the EXE holds -1, so a number the player has set in
`GraphicsSettingsDX11.ini` always wins. The EXE never writes our number into that file.** Live on Windows [L]: with 1 the EXE held about 150 MB less, one launch
each, as 5807 measured; under Wine it has only been tested offline.

**The option** (id 64, group D: acts at the next game started or loaded; picture only in a network game): -1 to 42. 0, the default, is automatic: 1 under
Wine/Proton, nothing on Windows. -1 = the game's way on both. 1 to 42 = that many. One default serves both systems, and the Windows side can change later
without touching a player's file.

**Where and when [C]:** `proxy/src/proxy_scenes_kept.h`, called from `Before` of `proxy_terrainpool.cpp` (the hooks of ICvGame1::Init and ::Read, as
`[Memory] FreeTerrainReserve`). Both run before the EXE's loading handler reads the leaders' scenes (LoadGameState::Update, after
IsFinalInitialized), and the limit must stand by then, because the EXE frees only one scene per scene loaded or shown. Three entries of the build table
(`lsk_limit`, and the two code places that read it: the start-up check and the load's check); the bytes at both places must be the expected ones and the page must
be writable data, else nothing is written and one line says why. No code byte is written (D228).

| found in the EXE | what happens |
|---|---|
| -1, a number wanted | written; one log line per load: `sceneskept: before ICvGame1::Read: leaders' scenes the EXE keeps (-1 = all): found -1, 1 written (...)` |
| our own number of the load before | the number wanted now replaces it (also -1 when the key was taken back) |
| any other number | the player's: left alone, the line says so |
| unknown EXE build, other bytes, not writable | nothing written, `sceneskept: off before ...: <why>` |

**A mod change forgets whose number it is [C, offline L]:** the EXE unloads the proxy DLL there (FreeLibrary), and its memory with it. The next proxy would take our 1 for the player's. So the
orderly unload puts -1 back, only if our number still stands.

**The player's settings file [C, build 4390913; the same six references in 26577625]:** the limit's address is handed out at one place in the EXE, the start-up reader (0x5D8380, called once from 0x5A6ADB), long before our DLL is
loaded. The settings object (0xCCF068) keeps its own copy of each line and no pointer to the variable. Saving the video options sets single keys in that copy
(FullScreen 0x566000, FSResID 0x597530, WindowResX and WindowResY 0x6C4190) and writes the copy out. No setter exists for MaxResidentScenes. Live
[L]: with the limit at 1, one graphics option turned and saved changed that one key in the file; turned back and saved, the file had its old bytes; `MaxResidentScenes = -1` in every version (two
launches, also after the game had ended). The resolution save was called too, with the same resolution, and the EXE then writes nothing; a changed resolution was not saved live (same writer [C]).

**Wine is known** by `ProxyAddrSpace::DetectWine` (`wine_get_version` of ntdll), as for the keys before it; tested offline with the answer forced.

**Multiplayer:** the number only decides which pictures stay in memory; no game rule, no random number and no net message reads it [C: the six references].

**Offline [L]:** `scenes_kept_unit` 238 of 238 on both build layouts, plain and under AddressSanitizer; nine wrong versions of the code each fail it. Cases: -1 replaced, the player's 4 kept,
the player's number equal to ours, a second load, the key taken back, the unload, unknown build, other bytes, page not writable, 0, negative, Wine against Windows.

**Live [L]** (test copy c5h-551-a, 2026-12-19 07:50 to 08:55 EST, EXE 26577625, VP 5.5.1 mods form, 43-civ DLL, 0.1b9h1 with only the proxy rebuilt from its cut plus this change, fork #114's save at turn 645,
1920x1080, RTX 4080; scripts and tables `server/evidence/5822/`, without 5791's draw list fix):

| | private after the load | after three leaders | free address space after the load | CRT heap | scenes in memory | longest frame when a leader opens |
|---|---|---|---|---|---|---|
| no key (automatic, the game's -1) | 1,872 | 1,882 | 1,445 | 1,235 | 21 | 77 to 95 ms |
| `LeaderScenesKept = 1` | 1,724 | 1,725 | 1,578 | 1,085 | 1 | 225 to 255 ms when read again, 95 when still there |

- About 150 MB less, one launch each, as 5807 measured. No claim on speed.
- **Two leaders by themselves, one directly after the other:** five AI leaders opened their screens right after the load; players 4 and 5, and 8 and 9, followed each other within 7 s. Every one showed the right leader,
  complete (pictures at 0.7 s); no box. Never more than the limit in memory, and no scene was dropped under an open screen.
- Two leaders opened by script in turn without a rest (6, 7, 6, 7): right pictures, one scene in memory, private at most 1,756.
- The same save loaded again from the game: the line says found 1, stays; the limit is 1.
- **Mod change** (exit to the menu, MODS, NEXT, BACK): `detach: sceneskept: the EXE's own -1 is back in place of 1`, then seen twice, and at the next game found -1, 1 written. A new game (ICvGame1::Init): 1 written, 1 of 11 scenes in memory.
- The white line "THERE IS NO SCENE LOADED FOR THIS LEADER!!" at the top left of pictures of screens opened by script is the EXE's own: it stands there with -1 and in stock too (5807's pictures), not on screens that leaders open by themselves.
- Once the server ended at the second boot after a mod change (08:33:43, read of 0x130 at the 43-civ x64 DLL's RVA 0x9EDBF6, boot of the new activation). That is K87 at its exact address: 5772's old stand-in mods on
  the released DLL. The key can not have led to it: the proxy had put -1 back and unloaded cleanly, the crash is in the server process, which the key never reaches, in the read of the mods' database. Without those mods the mod change passed, with a new game after it.
- The player's own 4 in the settings file with our key at 1: `found 4, stays, it is the player's own MaxResidentScenes`; the limit stays 4, 4 scenes in memory, the file keeps its 4.

**How a slow disk would be measured (not done; it decides the Windows default):** a machine with the game on a hard disk or a USB 2 stick, one launch with the key 1. Before each visit the
scene's files must be out of the system's file cache: restart the machine, or read more than the free memory of other files. Then `server/evidence/5807/visits.py`
with five leaders, each opened for the first time after the load, and `steps.py` for the longest frame and "scene current after"; the same five with -1 as the control. 5807's
0.15 s is with the files in the cache. A default of 1 on Windows would be fair if the slowest opening stays under about one second [I].

### 9.8 The lists are given back by the EXE's own release, and City's lists are in use too (ticket 5824, 2026-12-19)

**The EXE can give a list back, memory and number together; it just never does it for the pools of units and landmarks [C].** VAs of build 4390913; the 14 functions read are
equal byte for byte in 26577625. Reading in full: `server/evidence/5824/reading.md`.

| Manager 0x4D0AA00 | |
|---|---|
| +0x00 | spin lock |
| +0x40 | the NEXT new number (9.3 and 9.5 called it the last one given out: it is one higher); 1,022 is the highest a list gets |
| +0x44 + 4n | holders of list n; the count says whether the list exists, the entry does not (an ended one keeps capacities and link) |
| +0x1048 | numbers released, waiting for a frame's end |
| +0x11268, +0x11288 | free numbers (last in, first out) and how many |

- Out: 0x8C5EC0 (a free number first, then the next new one, then 0 = entry 0 = full). Back: 0x8C4060 (entry), under the lock one holder less, at 0 the number is released; the renderer's end of
  a frame 0x8C5A70 -> 0x8C5760, after every submission and in the menus too, ends each released list (0x8CD4B0) and puts its number among the free ones. Used by the waves and the movement path.
- **Menus without a game fill the table as well:** every change of the mods leaves 48 lists (T = 8), so it was full at the 19th change. 5791's look runs only in a game and did not see that. Ticket 0812's session (9.3) was this.
- A full table does not crash by itself; a pool that then runs short can walk an endless chain (entry 0 is its own next) [C by code, never seen].

**Three pools have lists of the two sizes in chains, not two [C].** City (0xCD0D98 + 0x10E4, made by 0x77CCD0) has 2T lists of 8,192 items, slots as the Landmark pool, its frame start 0x472540 -> 0x5BA950. All nine
calls that make lists were read (five pools, the shortage, the single lists); the decompiler's references show eight, a scan of the code finds the ninth (0x45583E, the visual effects' and the path's 32 lists of 1,024 items).

- Until City's first frame its 16 lists hang in ONE chain, which looks like a set left behind. This ticket's first live run gave them back at the start: the EXE wrote to address 0x78 (0x71D898 in build 4390913) at the first
  world picture. 5791 as merged (74a296dc2) has the same gap in two rare forms (K85a): 30 submitted frames in a game without a world picture, or City's pool two lists short and newer unit sets after it. Never seen live: City held exactly 16 of 16 lists
  in all 14 dumps (`server/evidence/5824/cities.py`).
- **Trap:** a model in a test that lays an owner's lists as the author believes them to be proves nothing about that owner. The question "who else makes such lists" is answered by reading every caller of the maker.

**The change** (`proxy/src/proxy_drawlists.cpp`): 5791's rule and window stay. New: City's pool is a root (what it reaches is in use; it is never searched); a dead chain is given back with 0x8C4060, list by list from its head, only when each
has exactly one holder, and each call must answer 0. We write nothing into the table or the manager. Afterwards it checks that the EXE ended every one. And one look is taken at the proxy's start, which lies inside the mod change: whole sets
(4T unit or 2T landmark lists) that were never drawn with and are not in the last frame's array go at once. That needs no waited frame: the only job that may still read lists is the last submitted frame's, and the release only marks; the
memory goes at the end of a later submitted frame, which has waited for that job. Any surprise: one LOUD line, nothing more is touched, the rest of the chain stays whole.

**Live [L]** (2026-12-19 10:49 to 11:29 EST, SLOT #50981; c5h-551-a, EXE 26577625, VP 5.5.1 mods form, 0.1b9h1 with the same cut's proxy plus this change, huge map, turn 350, T = 8; one process, 11 trips MODS, NEXT, BACK = 22 changes after the first; nine of them without a game;
`server/evidence/5824/live5824.sh`, `dl5824.py`):

| | next new number | lists | all lists, MB | free numbers | left behind |
|---|---|---|---|---|---|
| game 1 | 166 | 131 | 57.9 | 34 | none |
| after trip 1 | 228 | 227 | 115.5 | 0 | 64: 32 + 2 units, 14 + 16 landmarks (the next start or game takes them) |
| after trips 2 to 10 | **324, every time** | 227 | 115.5 | 96 (or waiting) | the same 64 |
| game 2 | 324 | 164 | 80.0 | 159 | none |
| game 3, after trip 11 | 324 | 164 | 80.0 | 159 | none |

Without it 96 numbers go with each trip and the table is full in the ninth [by count]. No LOUD line, no box, stopped in order. City's 16 lists (36 to 51) whole at each count. Pictures of games 1, 2 and 3 by eye: the same units, cities, improvements; farm houses and city buildings stand differently in each load
(random per load, `../05-graphics-composition/extras.md`). One look costs about 30 us at a full table (offline).

**Not proven:** a game whose first picture is the strategic view (by the code it no longer matters); a big scene in which City's pool runs short (offline model only); T other than 8 live; multiplayer.
**Left as it is, by decision (MC-B #50450):** the one unused set in each pool's free chain from game 2 on (23 MB, once). Cutting it off would write into a chain the EXE's threads take from; the design is in `reading.md` section 7.
