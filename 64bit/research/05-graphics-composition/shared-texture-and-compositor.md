# Shared texture and compositor (Gate 3 prototype)

Built and measured 2026-11-09 on branch `claude/shell-gates-d8e422` (`experiments/shell-gates/compositor/`).
Three programs: `shell_server.exe` (x64, renders the "world"), `shell_composite.dll` (x86, loaded into the game,
draws the world into the game's frame), `test_host.exe` (x86 stand-in for `CivilizationV_DX11.exe`). The server
draws a **test scene** (animated hex grid, spinning quad, a magenta bar moving one pixel per frame, a 32-cell
frame-counter barcode top-left), not the game's world, and not with the game's camera.

**Where the code lives now (correction 2026-11-10, issue 3001):** the source was copied into this repository under
`shell/` (`composite/`, `server/`, `standin/`, `common/`, `tools/`; origin commit c60138b82 named in every file) and is
built by `cmd /c shell\build.cmd` into `D:\c5-64bit-work\3000\shell-build\bin` (rule 15). The stand-in test
`shell/tests/test_standin.py` runs server + `test_host.exe` + DLL on a hidden desktop [L 2026-11-10]. Paths below
that say `experiments/shell-gates/compositor/`, `src/`, `bin\`, `runs/` or `shots/` refer to the origin branch
(replaced: "the only copy is the unpushed fork worktree"). The prototype's log files are now opened shared
(`_wfsopen(_SH_DENYNO)`) so tests can read them while the processes run.

## 1. Data flow

```
 shell_server.exe (x64)                          CivilizationV_DX11.exe / test_host.exe (x86)
 own D3D11 device (adapter by LUID               game device + immediate context + swap chain
 or the one with most VRAM)                         | Present / ResizeBuffers   (IDXGISwapChain vtable, dxgi.dll)
   render scene -> private RT                       | Clear / OMSetRenderTargets / ExecuteCommandList
   AcquireSync(0)  [or (1): overwrite]              |   (per-object ID3D11DeviceContext vtable)
   CopyResource -> shared texture  ==NT handle, named==>  shell_composite.dll at the insertion point:
   write frame# + QPC into section                    AcquireSync(1, timeout) -> read frame# + QPC
   ReleaseSync(1)                                     CopyResource -> local texture, ReleaseSync(0)
                                                      save state -> fullscreen triangle -> restore state
 Local\VPShellSection (4 KB):
   texture name/size/generation (seqlock); frame counter + frame QPC (under the mutex);
   heartbeat QPC; resize requests (client -> server)
```
(condensed from compositor-README.md "Design")

## 2. Server (`shell_server.exe`, x64)

| Aspect | What it does |
|---|---|
| Adapter | `--luid HEX`, else the non-software adapter with the most dedicated VRAM; logs every adapter with its LUID. The client writes its own adapter LUID into the section; the server logs a MISMATCH warning if they differ (a shared texture cannot be opened across adapters). |
| Texture | private render target, then copied into a shared `B8G8R8A8_UNORM` texture created with `D3D11_RESOURCE_MISC_SHARED_NTHANDLE \| D3D11_RESOURCE_MISC_SHARED_KEYEDMUTEX`, exported with `IDXGIResource1::CreateSharedHandle` as `Local\VPShellWorld_<pid>_<generation>` |
| Header section | `Local\VPShellSection`, 4 KB: texture name/size/generation under a seqlock, frame counter + frame QPC (written while holding the mutex), heartbeat QPC, client resize requests. Layout in `src/shell_shared.h`, checked x86 = x64 with `static_assert`s. |
| Keyed mutex | `AcquireSync(0,0)`; if that fails `AcquireSync(1,0)` (client did not take the last frame: overwritten, counted); if both fail for 50 ms the frame is skipped. Copy, write counter + QPC, `ReleaseSync(1)`. |
| GPU sync | `--gpu-sync 1` (default): waits for its copy to finish before releasing, so the QPC is GPU-complete time and the client never waits on server GPU work; the mutex is held for one copy, not a whole render. |
| Never blocks | the server never blocks on a client that stopped presenting (minimised, hung); the client never waits on the server (timeout 0). |
| Rate | `--rate 60` (default; high-resolution waitable timer + spin) or `--rate 0` (free-running); GPU work in flight capped at 2 frames with event queries (no swap chain throttles it). |
| Resize | the client writes the wanted size and bumps `reqSeq`; the server recreates both textures under a new generation number and name and publishes them under the seqlock. A restarted server starts at the client's last requested size. |
| Heartbeat | the server writes a heartbeat QPC into the section; the client reports `server STALE` 1 s after it stops, and reopens the texture after the next heartbeat of a relaunched server. |
| Logs | per second: rendered / published / overwritten / skipped, max acquire wait; every 10 s private bytes, working set, process video memory. |
| CLI seen in sources | `bin\shell_server.exe [--size 1920x1080] [--rate 60\|0] [--luid HEX] [--seconds N]`, plus `--gpu-sync 1` |

## 3. Composite DLL (`shell_composite.dll`, x86)

### Loading into the game

- The VP DLL's `ShellHelperLoader.{h,cpp}` (branch `claude/shell-gates-d8e422`, commit 0a7795fdf): if
  `crashlogs\shell.helper` exists, its first line (UTF-8 or UTF-16 LE with BOM; blanks and quotes trimmed) is an
  absolute DLL path, loaded once with `LoadLibraryW` from `DllGetGameContext`; `crashlogs\shell.log` gets
  `loaded <path> at 0x...` or `FAILED to load <path>: GetLastError N` (126 = wrong path, 193 = a 64-bit build).
  *Added 2026-11-13 (9040):* on the proxy route the x86 proxy does the same from its own boot (`proxy/src/proxy_shell.cpp`,
  same marker and log, plus a line in vpproxy.log); the x64 DLL in the server cannot. Live: proxy-route-compositor.md.
- **Location of the marker - the sources disagree.** GATES.md and alloc-trace-README.md put it in the **install**
  folder (`<install>\crashlogs\shell.helper`, i.e. `C:\Program Files (x86)\Steam\steamapps\common\Sid Meier's
  Civilization V\crashlogs\`, beside `crashes.log` and the other markers; "paths are relative to the game's working
  directory, not My Games"). compositor-README.md, written before the live run, says
  `<My Games>\Sid Meier's Civilization 5\crashlogs\shell.helper`. The live runs followed GATES.md; treat the install
  folder as correct and check `crashlogs\shell.log` when in doubt.
- `DllMain` only pins the module (hooks point into it; never `FreeLibrary` it), opens the log and starts a control
  thread. All hooking happens on that thread after the loader lock is released. Loading long after the device exists
  is the normal path; loading before device creation also works (stand-in run 17).
- Dependencies: `d3d11.dll`, `user32.dll`, `kernel32.dll` only; static CRT (`/MT`). Built by `build.cmd` with
  VS 2022 (MSVC v143) and Windows SDK 10.0.26100.0 (`fxc`, shader model 4.0).
- `shell_composite.ini` and `shell_composite.log` live next to the DLL, so put it in a writable folder outside the
  Steam install.
- Cost in the 32-bit address space (stand-in estimate; "not yet measured inside the game"): a dummy device and two
  16x16 swap chains for a few ms at load; afterwards ~0.5 MB static data, a few state objects, 24 queries and two
  back-buffer-sized GPU-only textures (the opened shared one and the local copy).

### What it hooks

**Correction 2026-11-10 (issue 3006):** the table below is the prototype as run live on 2026-11-09. The DLL in
`shell/composite/` now uses MinHook inline hooks on the implementation functions instead of vtable patches, also hooks
`ClearDepthStencilView`, `FinishCommandList` and `CreateDeferredContext[1-3]` and the deferred contexts themselves,
and has the insertion mode `insert=tagged` (hooks-overlays-and-ceg.md section 2, insertion-point-and-frame-structure.md
section 8). The vtable re-assert after Present/ResizeBuffers, the `slot_rewrites` counter and the swap-chain
step-aside no longer exist.

| Object | Slots | How |
|---|---|---|
| `IDXGISwapChain` vtable in `dxgi.dll` | `Present` (8), `ResizeBuffers` (13), `Present1` (22) | read from a dummy device + one blit-model and one flip-model swap chain on hidden windows (same vtable for both on this machine), then patched |
| The game's immediate `ID3D11DeviceContext` | `OMSetRenderTargets` (33), `ClearRenderTargetView` (50), `ExecuteCommandList` (58) | patched from the **real** context at the first `Present` of the target swap chain (`GetDevice -> GetImmediateContext`), because on Windows 11 the context vtable is per-object heap memory (see insertion-point-and-frame-structure.md) |
| `IDXGIFactory::CreateSwapChain` / `CreateSwapChainForHwnd` | - | added during the live run to step the swap-chain hooks aside while the game creates a swap chain (see hooks-overlays-and-ceg.md) |

Slot numbers come from the SDK's C declarations (`src/vtable_index.c`), not hard-coded. Each hook looks up its
original by `(vtable, slot)`; if someone else re-points a slot, the hook chains to the new target (this chaining is
what later fought the Steam overlay).

**Target swap chain:** the first one that presents is adopted (logged with size, format, buffer count, swap
effect, samples, window, title); others are logged once and ignored; if the target is silent for 2 s the next
presenting chain becomes the target. This rule is the source of the 2 s retarget gap after a resolution change.

### Insertion modes (`insert=` in the ini, `nth=` for N)

| insert | Fires | Draws into |
|---|---|---|
| `clear` (default) | after the first `ClearRenderTargetView` of the back buffer in the frame | that RTV |
| `nthclear` | after the N-th `ClearRenderTargetView` of any RTV in the frame | that RTV (viewport = its size) |
| `omset` | after the N-th `OMSetRenderTargets` binding the back buffer at slot 0 | that RTV |
| `exec` | after the N-th `ExecuteCommandList` on the immediate context | own RTV on buffer 0 |
| `present` | just before `Present` (on top of everything; debug) | own RTV on buffer 0 |

The back buffer is recognised by comparing an RTV's resource with the raw pointer of swap-chain buffer 0 (no
reference kept, so `ResizeBuffers` is never blocked). Calls on deferred contexts are ignored by the clear/omset
hooks; their work reaches the immediate context only through `ExecuteCommandList`, hence `exec`.

### At the insertion point

Open the texture by name if `(server pid, generation)` changed (`ID3D11Device1::OpenSharedResourceByName`); check
the section's frame counter first (skips the kernel call when nothing new was published); `AcquireSync(1,
timeout_ms)` (default 0); read counter + QPC (consistent with the pixels because the server writes them while
holding the mutex); `CopyResource` into a local `B8G8R8A8_TYPELESS` texture; `ReleaseSync(0)`; draw. On timeout the
previous copy is drawn; on `WAIT_ABANDONED` (server died holding the mutex) or an error the texture is closed and
re-opened when the server publishes again.

### State save and restore around the draw

Saved and restored: IA input layout + topology (no vertex/index buffer; the triangle comes from `SV_VertexID`);
VS, PS, GS, HS, DS with class instances (GS/HS/DS nulled during the draw); PS SRV slot 0 and sampler slot 0; RS
state, all viewports, all scissor rects; OM blend state + factor + sample mask, depth-stencil state + stencil ref,
all 8 RTVs + DSV; predication. The draw binds only the target RTV (no DSV), depth/stencil off, cull none, opaque
blend (or straight alpha with `blend=alpha`). sRGB RTVs: the local copy is sampled through a
`B8G8R8A8_UNORM_SRGB` view so decode and encode cancel (pixel-identical to UNORM). MSAA targets are drawn into
directly (all samples get the same value). **Not covered:** UAVs bound through
`OMSetRenderTargetsAndUnorderedAccessViews` (restoring RTVs with `OMSetRenderTargets` may unbind them) and
stream-out targets.

### Robustness machinery

- Every hook body runs under **SEH**; an exception or unexpected D3D failure sets `DISABLED` and the hooks keep
  passing calls through.
- Hooks check `ctx ==` the target's immediate context and a thread-local re-entrancy flag (the DLL's own
  `OMSetRenderTargets` goes through its own hook).
- `ResizeBuffers` on the target releases every D3D object of the DLL (shared and local textures, own back-buffer
  RTV) before calling the original, then re-reads buffer 0 and asks the server for the new size.
- The context slots are re-asserted after every original `Present` and `ResizeBuffers` returns, because the runtime
  rewrites `ClearRenderTargetView` (insertion-point-and-frame-structure.md).

### Config, triggers and logs

- `shell_composite.ini` next to the DLL; every key overridable by environment `VPSHELL_<KEY>`; re-read when its
  timestamp changes, so `mode` / `insert` / `nth` switch live. `mode=off` unpatches every slot (within 0.5 s);
  other modes re-patch. Modes seen: `off`, `passthrough` (hooks, no draw), `composite`.
- Trigger files next to the DLL: `shell_composite.shot` (dump the next presented back buffer to BMP, `shot_dir=`;
  MSAA resolved first), `shell_composite.trace` (log every clear / OMSetRenderTargets / ExecuteCommandList of the
  next frames, `[trace] frames=N`, default 2). The first `trace_frames` frames after adopting a swap chain and after
  every `ResizeBuffers` are always traced.
- `shell_composite.log` (or `VPSHELL_LOG`): one `stats` line per second - frames, Present-to-Present frame time
  (mean/p99/max), CPU inside the insertion (`comp_*`), `AcquireSync` CPU (`acq_*`), GPU time from timestamp
  queries (`gpu_draw_*`, `gpu_copy_*`, `gpu_syncwait_*`), latency server-release to client-Present (`lat_*`),
  `age_mean`, `srv_new`, `srv_drop`, `dup`, mutex timeouts, `missed_ins`, `slot_rewrites`, clears per frame,
  staleness, texture and back-buffer sizes.
- Kill switches: delete the marker (takes effect at the next start) or `mode=off` in the ini while running.
- Stand-in tools in `compositor/tools/`: `run_pair.ps1`, `ab.ps1`, `soak.ps1`, `stats_summary.ps1`, `ab_table.ps1`,
  `shot.ps1` (refuses CivilizationV*).
- Live tools in `shell-gates/tools/` (copied to `research/sources/shell-gates/tools/`):
  - `ab_live.py <live dir> <seconds per mode> <rounds> mode:insert:nth ...` - rewrites `mode/insert/nth` in the
    ini, waits 3 s to settle, collects the `stats` lines per window, prints mean of per-second means and max of
    p99s. Example from its docstring: `python ab_live.py %USERPROFILE%/Documents/shell-gates-live 20 3
    off:exec:34 passthrough:exec:34 composite:exec:34`.
  - `scan_exec.py <live dir> <out dir> 1 2 3 ... | --range A B` - sets `insert=exec` and each `nth`, triggers a
    `.shot`, scores the fraction of the map area showing the server's hex palette and saves a 640x353 thumbnail
    per N. This is how the 33/34 boundary was found.

## 4. Stand-in host measurements (`test_host.exe`, RTX 4080, Windows 11 26100)

The real game was running on the same GPU during these runs (another agent's probes): the main noise source.

### Functional matrix (8 s runs, 165 Hz vsync, 1280x720, server 60 Hz)

| Run | Swap chain / host | insert | Composite visible, UI on top | DLL CPU mean / p99 (ms) | Latency mean / p99 (ms) | Missed |
|---|---|---|---|---|---|---|
| 10 | blit DISCARD, 1 buffer, RGBA8 | clear | yes | 0.17 / 0.73 | 3.1 / 7.2 | 0 |
| 11 | flip DISCARD, 2 buffers | clear | yes | 0.15 / 0.60 | 3.4 / 6.0 | 0 |
| 12 | blit | nthclear N=1 | yes | 0.18 / 0.74 | 3.1 / 6.0 | 0 |
| 13 | blit | omset | yes | 0.28 / 1.13 | 5.3 / 9.2 | 0 |
| 14 | blit | present | yes, on top of the UI (by design) | 0.23 / 0.94 | 3.6 / 8.0 | 0 |
| 15 | blit, 4x MSAA | clear | yes | 0.24 / 0.90 | 3.4 / 6.6 | 0 |
| 16 | blit, R8G8B8A8_UNORM_SRGB | clear | yes, colours identical to run 10 | 0.17 / 0.63 | 4.6 / 10.7 | 0 |
| 17 | blit, DLL loaded before device creation | clear | yes | 0.15 / 0.75 | 3.5 / 6.9 | 0 |
| 18 | flip DISCARD, 3 buffers, BGRA8 | clear | yes | 0.14 / 0.55 | 3.5 / 6.2 | 0 |
| 19a | blit, clear on a deferred context + ExecuteCommandList | clear | **no** (never fires) | - | - | all |
| 19b | same | exec N=1 | yes | 0.12 / 0.53 | 3.2 / 6.7 | 0 |

### Frame-time A/B (uncapped, back buffer 2560x1440, blit, server 60 Hz at 2560x1440; 3 rounds x 20 s per mode, first 3 s dropped)

| Mode | Frames | Host frame time mean (ms) | Spread of run means | p99 (ms) | fps | DLL CPU mean / p99 (ms) | AcquireSync CPU mean (ms) | GPU draw-only (ms) | GPU copy+draw (ms) |
|---|---|---|---|---|---|---|---|---|---|
| no DLL | 556,148 | 0.0927 | 0.0821 - 0.1063 | 0.2959 | 10,784 | - | - | - | - |
| off (DLL loaded, no hooks) | 549,789 | 0.0944 | 0.0819 - 0.1119 | 0.3101 | 10,597 | - | - | - | - |
| passthrough | 550,803 | 0.0927 | 0.0893 - 0.0968 | 0.2906 | 10,787 | - | - | - | - |
| composite, clear | 584,818 | 0.0873 | 0.0844 - 0.0907 | 0.2892 | 11,459 | 0.0053 / 0.0116 | 0.126 | 0.0143 | 0.0777 |
| composite, present | 582,290 | 0.0877 | 0.0848 - 0.0915 | 0.2895 | 11,403 | 0.0051 / 0.0103 | 0.130 | 0.0135 | 0.0748 |

Mode differences (< 0.01 ms) are below the run-to-run spread (up to 0.03 ms). Direct costs: ~5 us CPU per frame,
+0.13 ms `AcquireSync` per new server frame (60 per second); GPU 14 us for the draw, ~70-75 us with the 14.7 MB
copy.

At display rate (165 Hz vsync, 2560x1440): passthrough 6.08 / p99 7.98 ms (run 33, 30 s, 4,441 frames); composite
clear 6.10 / p99 9.69 ms, DLL CPU 0.118 / 0.494 ms, AcquireSync 0.248 / 0.450 ms (run 30, 60 s, 9,339 frames). CPU
costs are higher at display rate because the CPU sits in low clock states between frames.

**GPU timestamps across the keyed mutex are not a cost measure at display rate.** At 165 Hz the copy span read 5.1
ms (p99 7.7) against 0.070 ms uncapped (draw-only 0.26 vs 0.014 ms). `AcquireSync` makes the runtime submit the
command buffer and queue a wait on the shared sync object, so later commands land in the next submission; the span
is mostly idle GPU time. Consequences: one extra command-buffer split per new server frame (60/s); GPU cost must be
measured on a busy GPU or with GPUView/PIX. `gpu_syncwait` is 9-44 us; with or without `--gpu-sync` the spans were
the same (runs 34/35: 5.9 vs 6.2 ms).

### Latency server frame -> client Present (CPU time; excludes GPU execution and scan-out)

| Run | Host | Server | lat mean / p99 (ms) | age mean (ms) | Server frames shown | Dropped | Repeats |
|---|---|---|---|---|---|---|---|
| 30 | vsync 165 Hz, 2560x1440 | 60 Hz | 4.03 / 7.79 | 8.72 | 3,376 in 56 s (60.3/s) | 0 | 5,849 |
| 31 | vsync 165 Hz, 2560x1440 | free-running (~4,000/s) | 0.27 / 0.80 | 0.89 | 3,867 | 128,371 | 379 |
| 32 | uncapped (~3,700 fps), 2560x1440 | free-running | 0.33 / 0.63 | 0.43 | 53,518 | 31,324 | 42,247 |

GATES.md summarises this as "3-4 ms mean / 6-8 ms p99 at 60 Hz (0 dropped); 0.3 / 0.8 ms free-running".

### Robustness (stand-in)

| Event | Result |
|---|---|
| minimise / restore | Present returns `DXGI_STATUS_OCCLUDED`, host drops to 33 fps, composite keeps running |
| window resize 1280x720 -> 1024x640 -> back | DLL releases everything before ResizeBuffers (0.6 ms, S_OK), server recreates (generation +1), new texture opened 0.25 s later; old one drawn stretched in between |
| ResizeBuffers 1920x1080 <-> 2560x1440 | same path, S_OK |
| server killed (TerminateProcess) | 1 s later `server STALE`; last frame keeps showing; host unaffected |
| server relaunched | new texture `Local\VPShellWorld_<newpid>_1` opened within 0.3 s |
| DLL before / after device | both work |
| live mode switch | applied at the next Present |
| fullscreen toggle | not run (would take the foreground) |

### 10-minute soak (stand-in)

`tools/soak.ps1`: server 60 Hz, host 165 Hz vsync, insert=clear, ResizeBuffers every 20 s cycling
1280x720 -> 1920x1080 -> 2560x1440 (29 resizes, 31 texture generations), 600 s.

| Process | Private at 30 s | at 120 s | Range 120-600 s | at 600 s | Handles 120 -> 600 s |
|---|---|---|---|---|---|
| test_host.exe (with DLL) | 33.92 MB | 34.20 MB | 34.08 - 34.86 MB | 34.82 MB | 435 -> 441 (range 432-445) |
| shell_server.exe | 65.32 MB | 82.39 MB | 82.34 - 82.52 MB | 82.50 MB | 441 -> 435 (range 433-441) |

Process video memory identical at minute 1 and minute 10 (host 56.47 MB, server 50.45 MB, both at 2560x1440).
98,074 frames, 35,383 server frames shown, 2 dropped, frame time 6.09 / p99 8.40 ms, DLL CPU 0.150 / p99 0.574 ms,
latency 3.9 / p99 7.1 ms, no DLL errors. The soak exposed one bug: `ResizeBuffers` also restores the
ClearRenderTargetView slot, so the first frame after each resize missed its insertion (29 `missed_ins`); fixed by
re-asserting after ResizeBuffers too (`runs/23-robust-v2`: 0 missed).

## 5. Live in the game (2026-11-09 21:25-22:20)

Setup: B4 `[DisableSystems]` preset (17 world systems off; the EXE's map is black), huge save `VP8P-HUGE_0350` at
turn 350, the Release-5.4.8-based experiment DLL; `shell_server.exe --rate 60` (x64, RTX 4080 by LUID);
`shell_composite.dll` loaded by `crashlogs\shell.helper` at `DllGetGameContext`; game started by
`civ_bg.py launch --park bottom` (cloaked, full frame rate). Logs: `live/` and
`%USERPROFILE%\Documents\shell-gates-live\shell_composite*.log`.

- The frame: blit-model swap chain, 1 buffer, `R8G8B8A8_UNORM` 2554x1411, no MSAA, windowed. No immediate-context
  clears of the back buffer; ~47 `ExecuteCommandList`s per frame in game, 2 on the load screen. `insert=clear`
  never fires (`missed_ins` = every frame).
- Sharing works in-process: `insert=present` covers the whole frame with the server's world
  (`live/g3_present.png`); the server texture was resized to the back buffer on request.
- Under the UI: `insert=exec nth=34` (boundary 33/34, `live/scan/compare_34_47.png`); details and caveats in
  insertion-point-and-frame-structure.md.

### Cost (60 s per mode, 3 interleaved rounds, `live/g3_ab.txt`, produced by `ab_live.py`)

| Mode | n (s) | fps | Frame time mean (ms) | p99 max (ms) | Composite CPU mean (ms) | AcquireSync mean (ms) | Latency mean / p99 (ms) | GPU copy / draw (ms) | Missed |
|---|---|---|---|---|---|---|---|---|---|
| off | no rows: "off" removes the hooks, so the DLL logs nothing | | | | | | | | |
| passthrough, exec 34 | 60 | 284 | 3.561 | 7.564 | - | - | - | - | 0 |
| composite, exec 34 | 60 | 283 | 3.565 | 6.633 | 0.1633 | 0.6059 | 2.50 / 6.48 | 0.2721 / 0.0174 | 0 |
| composite, present 1 | 60 | 279 | 3.605 | 6.912 | 0.2171 | 0.8520 | 1.72 / 4.80 | 0.1462 / 0.0195 | 0 |

The difference is inside run-to-run noise (as on the stand-in, where off = passthrough). GATES' verdict phrases it
as "+0.004 ms frame time, 0.16 ms CPU, ~0.3 ms GPU copy", 2.5 ms latency. *Corrected 2026-11-11 (3008, W7): with six
interleaved windows per arm under the lock, the tagged composite costs +0.108 ms mean frame time (95 % CI +0.001 to
+0.215) and +0.31 ms p99 at 260 fps (section 9.2); the 3 x 60 s run above could not resolve that.*

### Robustness in the game

| Event | Result |
|---|---|
| minimise / restore without activation | composite continued, 0 missed (a real alt-tab was not possible without taking the owner's focus) |
| window resize from outside | the game does not call ResizeBuffers (it stretches); composite unaffected |
| server killed | stale after 1 s, last frame kept |
| server relaunched | new texture opened 0.1 s after its first heartbeat |
| game's own resolution change 2560x1440 -> 1920x1080 -> back (via OptionsManager on the main thread) | the game creates a NEW swap chain (and window); the compositor retargets after 2 s; the server delivers the new size in 0.25 s (`live/g3_after_reschange_1080.png`: world under the UI at 1914x1051), and back. Getting there cost four crashes (hooks-overlays-and-ceg.md) |
| AI turns 350 -> 352 with composite on | passed; four AI diplomacy screens answered by posted click |

### 15-minute soak (22:09-22:25, 15.5 min, composite exec 34)

Two AI turns 350 -> 352 with four diplomacy screens, then idle.

| Measure | Value |
|---|---|
| Per-second stats lines | 934 |
| Missed insertions | 1 |
| Stale seconds | 0 |
| DISABLED | 0 |
| Frame time | 3.5-5 ms idle; spikes to ~200 ms only inside AI turns and leader screens, as without the composite |
| Game private bytes | 1,663 -> 1,734 MB (+70 MB over two AI turns; B4 without the compositor grew +81 MB over three) |
| Game largest free block | 1,477 -> 1,421 MB (`live/mem_g3_soak_game.csv`, via `tools/addrspace.py`) |
| Server | 87 MB private, 464 handles, at start and end |
| Game handles | 1,855, responding |

## 6. Open points recorded by the sources

- `AcquireSync` costs 0.1-0.6 ms CPU per new server frame on the game's render thread (0.61 ms mean live, exec 34).
  A shared `ID3D11Fence` or a ring of textures "would be cheaper" (compositor-README; untested idea).
- Not hooked: `IDXGISwapChain3::ResizeBuffers1`, `ClearView`, `OMSetRenderTargetsAndUnorderedAccessViews`,
  `ResolveSubresource` (slot 57) / `CopyResource` as insertion points, deferred contexts themselves.
- Only the first presenting swap chain is composited.
- Do not run RenderDoc and the helper in the same session: RenderDoc wraps the device, so the DLL would patch
  RenderDoc's wrapper vtables (compositor-README checklist step 0). A RenderDoc capture of one B4 frame, alone, is
  the recommended first step for the insertion-point work (GATES condition 1).
- Drawing with the game's real camera: *corrected 2026-11-11 (issue 3007)*: built and tested on the stand-in
  (section 7: the DLL publishes the EXE's camera in the section, the server's `--scene grid` draws a hex grid with
  it); not yet run in the game. (Was: "not done; readable per frame by static analysis only".)

Sources: `research/sources/shell-gates/compositor-README.md`, `GATES.md` (Gate 3: Prototype, Measurements, Live in
the game, Gate 3 verdict, Camera ownership), `ab_table.md`, `g3_ab.txt`, `alloc-trace-README.md` section 6,
`tools/ab_live.py`, `tools/scan_exec.py`, `BRANCH-COMMITS.txt`.

## 7. Camera block and grid scene (issue 3007, 2026-11-11) [L stand-in; run in the game 2026-11-11, section 8]

Code: `shell/common/shell_shared.h` (`VPShellCamera`), `shell/common/exe_camera.h` (addresses, byte patterns, the
consistency checks shared by DLL and server), `shell/composite/shell_composite.cpp` (section "EXE camera"),
`shell/server/shell_server.cpp` (`--scene grid`), `shell/standin/test_host.cpp` (`--fake-exe`), tests
`shell/tests/test_camera.py` (stand-in) and `shell/tests/test_camera_offline.py` (ground truth). How the EXE side
is read and why option B: `research/02-exe-internals/camera-and-picking.md` section 10.

**Section layout (version 2).** `Local\VPShellSection` stays 4096 bytes. `VPShellHeader` (376 bytes, unchanged) at
offset 0; `VPShellCamera` (712 bytes) at offset **1024** (`VPSHELL_CAMERA_OFFSET`), written by the DLL, read by the
server. `VPSHELL_VERSION` 1 -> 2. The offsets are pinned by `static_assert`s (identical on x86 and x64) and mirrored by
`shell/tests/camblock.py`, which `test_layout_matches_server` checks against `shell_server.exe --print-layout`.

| Offset | Field | Meaning |
|---|---|---|
| 0 | `seq` | seqlock: odd while the DLL writes, even when stable, 0 = never written |
| 4 | `status` | NONE 0, OK 1, OFF 2 (kill switch), REFUSED 3 (EXE failed validation), NO_GVS 4, BAD_GVS 5 (GVS+0x48 is not the FCamera vtable), NOT_MAP 6 (view mode != 1), INCONSISTENT 7, TORN 8, EXCEPTION 9 |
| 8 | `presentCount` | target Presents seen by the DLL; written atomically at **every** Present, outside the seqlock |
| 16 / 24 | `frameStamp` / `readQpc` | presentCount and QPC of the Present the block was read at |
| 32..47 | `exeBase`, `viewMode` (GVS+0x758), `numViews` (g_NumViews), `flags` (1 = g_Proj differs from PerspectiveFovRH of the GVS fov/aspect/near/far, info only; 2 = test corruption) |
| 48 / 112 / 368 | `proj[16]`, `view[4][16]`, `camWorld[16]` | g_Proj, g_View[0..3], GVS+0x78; D3DX row-major, `clip = (x, y, z, 1) * view[i] * proj` |
| 432..471 | `fovDeg aspect nearZ farZ`, `vpX vpY vpW vpH vpMinZ vpMaxZ` | GVS+0x50/+0x54/+0x118/+0x11C; D3DVIEWPORT9 0x2DD1FB8 |
| 472 | `bbW bbH` | the composite's target back buffer (the server scales the viewport to its texture) |
| 480..499 | `consistRot consistTrans tornRetries readsOk readsBad` | the DLL's own check results and counters |
| 500..707 | grid: `gridSeq gridValid wrapX wrapPeriod aabbMin[3] aabbMax[3] worldHeight w2h[16] h2w[16] sx sy heightScale ox oy samplesX samplesY heightmapAddr` | 0xD90FBC..0xD91328 and GridHeightmap +0x09/+0x0C/+0x10; `gridSeq` increments when they change (a map load) |

**DLL side.** At every Present of the target, right after the target check (before any insertion work):
`presentCount++`; read (section 10 of camera-and-picking.md); publish the whole block under `seq`. Ini keys (live,
`VPSHELL_<KEY>` overrides as for every key): `camera=1` (0 = kill switch: status OFF, nothing read), `camera_test=`
(`stall`: count Presents, publish nothing; `corrupt`: shift view 0 by 40 units and still say OK; tests only). The
stats line gains `cam=<status> cam_ok cam_bad cam_retry cam_views cam_mode cam_grid cam_log_suppressed cam_us_mean
cam_us_p99`; status changes are logged as `camera: status A -> B (...)` (at most 20 per stats interval, the rest
counted), the first OK read once with fov/aspect/near/far/position/viewport and the Present thread id, grid changes as
`camera: grid constants read (grid seq N): ...`.

**Server side (`--scene grid`).** Clears to transparent black (composite with `blend=alpha` to see the lines over the
game) and draws the hex outlines of every plot (W = samplesX / 64, H = samplesY / 64 - 4) as a line list built once
per `gridSeq` on the CPU (corner = centre + scale * ((centre + n_i + n_i+1) / 3 - centre), neighbours by
`HexToWorld` through `h2w`, sx, sy, ox, oy; z from `--heightmap` (a `gt_reader.py heights` dump) along 4 segments per
edge, else `--flat-z`, default 12), once per view i < numViews with `view[i] * proj` in the vertex shader, viewport =
the EXE's viewport scaled to the texture. Colours: view 0 yellow, 1 cyan, 2 green, 3 white. States, logged as
`grid: state A -> B (...)` and per second as `grid 1s: state=... drawn blocks transient srv_incons snap_fail lag_max
views status grid_seq`:
- OK: the block says OK, passes the server's own check (camWorld * view0 = I within 2e-3 / 0.5 units, wrap views =
  Translation(+-period) * view 0 within 1 unit, finite projection), and is not stale.
- STALE: `presentCount - frameStamp > --stale-frames` (default 15): the DLL counts Presents but stopped publishing.
  `--grid-stale tint` (default) draws the last good camera in red, `hide` draws nothing. A host that stops presenting
  (minimised, loading) does not advance presentCount, so it is not STALE (tested).
- SRV_INCONSISTENT: a block that says OK fails the server's check; nothing drawn.
- HIDDEN: status OFF / REFUSED / NO_GVS / BAD_GVS / NOT_MAP / EXCEPTION, or INCONSISTENT / TORN for `--bad-frames`
  (default 3) frames or more; shorter runs of INCONSISTENT / TORN keep the last good camera (counted as `transient`).
- NO_GRID: the grid constants are not valid (no map loaded).
`--dump PATH --dump-after N` writes the server's own frame as a BMP and exits; `--print-layout PATH` writes the
camera-block offsets as JSON. The old test scene stays the default (`--scene test`).

**Stand-in results (2026-11-11, RTX 4080, Windows 11 26100, build of this branch, hidden desktop).** 16 tests in
`test_camera.py`: read path and first read (fov 29.01, near 50, far 4000, viewport 1280x720, grid 56 x 36 plots from
the Tiny ground-truth constants), every frame OK (`cam_ok == frames`), wrap view drawn beyond the seam (cyan pixels
with g_NumViews 2, none with 1), kill switch live both ways, STALE detected (lag > 15 frames) with tint and with hide,
no STALE when the host stops presenting, the corrupted view caught by the server's check (trans 40), frozen view
globals -> INCONSISTENT -> hidden, view mode 2 -> NOT_MAP -> hidden, a nonstop writer on another thread never
produced an OK block that failed the server's check (one 9 s run: 109,326 OK, 52,573 TORN/INCONSISTENT, 269,585
re-reads, 0 server-side failures; the shares are a property of this deliberately hostile writer, not of the game), and REFUSED for a wrong TimeDateStamp, a wrong pattern byte and
the real test_host image (composite unaffected). Offline accuracy against the EXE's own hex outlines: section 10 of
camera-and-picking.md.

**Ini race fixed (2026-11-11).** The control thread took the ini's timestamp only after hook discovery (about 200 ms
after the first read), so an ini change made in that window was never applied (seen as a test that set
`camera_test=stall` 20 ms after the first Present and saw no `config file changed`). The timestamp is now taken
before the first read.

## 8. Live in the game with the tagged insertion and the camera (issue 3008 first half, 2026-11-11 03:58-04:39 EST) [L]

Setup: c5h-b (test instance, cloaked, no Steam overlay), DLL `i2-shell-test` b92373aeb (SHA-256 638B5E21...8CC83B4),
CP/VP/EUI, huge save `C5H-VP8P-HUGE_0350` t350, D33 configuration (run 3: D33 + Overlay on, one switch), 2554x1411
blit back buffer; `shell_composite.dll` of this branch (SHA-256 775181A0...6A41206) from `D:/c5-64bit-work/3000/live/w5/dll`
via `crashlogs\shell.helper`; `shell_server.exe` on a hidden desktop (`shell/tools/server_keeper.py`), `--scene test`
then `--scene grid --grid-scale 0.9 --heightmap <3004 huge dump>`, `blend=alpha`. Rule: `insert=tagged`,
`tag_rule=after`, `tag_match=clear_bb` (insertion-point-and-frame-structure.md section 9). Driver
`shell/tools/live3008.py`; evidence `shell/evidence/3000/live/` (names below), full data
`D:/c5-64bit-work/3000/live/w5/r{1,2,3}/`. Three launches: run 1 03:58 (hung 04:11 by the strategic view, see below),
run 2 04:23-04:32, run 3 04:33-04:38.

| Check | Result | Evidence |
|---|---|---|
| Under landmarks, cities, units, UI: zoom 11 / 17 / 20.5 at Memphis | pass: test image over the scene clear, every model, unit, flag, banner, tooltip and the HUD on top; 0 missed, 0 outside the window | `3008_zooms_11_17_20.5_test_scene.jpg`, `3005_city_zoomin_after_clear.jpg` |
| Pan across the map seam (x 118 -> 127 -> 0 -> 9, y 40, zoom 17) | pass: `cam_views=2`, `cam=OK` in all 24 s, 0 bad camera reads, server `lag_max=0`, 0 server inconsistencies; cyan wrap-view grid continues the yellow one across the seam | `3008_seam_pan_grid.jpg`, `3008_seam_pan_summary.json` |
| Strategic view on/off | **not done: the toggle hangs the EXE with StrategicView off** (main thread in an endless loop in UpdateViews' view-mode-2 path; disable-systems-and-masks.md section 5; bug 3010). The composite DLL is not involved (no frame of it on the stack, no Present after the call) | `shell/evidence/3000/live/hang/` |
| Leader screen (Isabella, peace, opened by `DoBeginDiploWithHuman`, closed by its own OnClose after 12 s) | pass: during the screen no list clears the back buffer, so every frame is `miss_nomatch` (nothing drawn over the leader: correct); camera `OK`, views 1, mode 1 throughout (the leader scene does not touch the globals, as [C] predicted); normal insertion from the first frame after close | `3008_leader_screen.jpg/.json` |
| Resolution change 2554x1411 -> 1914x1051 -> back, `OptionsManager.SetWindowResolution_Cached` + `CommitResolutionOptions` on the main thread (one-shot LocalMachineAppUpdate) | pass: **adopted at the new chain's first Present 35 ms (there) / 67 ms (back) after `CreateSwapChain`, the previous server texture drawn (stretched) from 55 / 93 ms, the server's new-size texture from 311 / 349 ms: the 2 s black gap is gone**; exactly 1 missed insertion per change (the new chain's first frame: its lists were recorded before the chain was adopted, so the scene clear of the new back buffer was not recognised); same window handle. *Corrected 2026-11-11 by verifier 9031: the "back" step (`SetWindowResolution_Cached(0, 0)`) did not go back to 2554x1411 but to a **130x10** swap chain (this run's own `3008_reschange.json` stats); (2560, 1440), the instance's `WindowResX/Y`, does go back (adopted 34 ms after creation, re-verified live; shell-foundations-verification.md section 6)* | `3008_reschange.json`, `3008_reschange_adoption_lines.txt`, `3008_reschange_1914x1051.jpg` |
| Minimise / restore without activation (`ShowWindow` SW_SHOWMINNOACTIVE / SW_SHOWNOACTIVATE from outside) | pass: the cloaked game kept presenting while iconic (132-158 fps), 0 missed, not foreground, not seen by the owner | `D:/.../r2/minimize/` |
| Server stopped (`server_keeper --stop`) | caught: `server STALE (heartbeat age 1001 ms)` 1.0 s later, `stale=1`, last frame kept, insertion still fires; relaunched server's texture opened 4 ms after its first heartbeat | run-1 log 04:08:03-04:08:34 |

**Kill switches, live** (`3008_kill_switches.json`; first 5 bytes of every one of the 18 hook targets read from the game
with ReadProcessMemory after each switch): each `hook_<group>=0` put exactly its own targets back to the original
prologue (`8B FF 55 8B EC`) and no other (present 2, resize 1, create_swapchain 2, create_deferred 4, clear 2,
clear_dsv 2, omset 2, finish 1, exec 2); `=1` re-hooked them. Effects: `hook_clear=0` and `hook_finish=0` -> every frame
`miss_nomatch` (no tags), `hook_exec=0` -> `miss_noexec` (0 lists seen), `hook_present=0` -> no stats; the others had no
visible effect in this frame (expected). `mode=off`: all 18 prologues original; `mode=composite`: all re-hooked.
`camera=0`: `camera: status OK -> OFF`, server `grid: state OK -> HIDDEN`; `camera=1`: back to OK in 1 frame.

**Negative tests, live** (`3008_negative_wrong_rule_and_stale_matrix.jpg`, `3008_neg_*.json`): `tag_match=dsv_fmt=999`
-> 1,128 of 1,128 frames `missed_ins`/`miss_nomatch`, nothing drawn, units and UI intact; `tag_match=bogus_tag` -> logged
"(UNKNOWN TOKEN: matches nothing)", 1,054 of 1,054 frames missed; `camera_test=stall` -> server `grid: state OK -> STALE`
within 0.3 s (16 frames), grid drawn red, back to OK at once when cleared.

**Missed insertions, every one explained** (all three runs, 1,202 stats seconds): (a) load sequence, identical in each
run (41 frames: load-screen frames without a list or without a back-buffer clear, and 33 frames of 115 lists with no
clear just before the map appears), before the in-game UI is up; (b) the deliberate windows: rule scans past the frame's
list count (run 1, 04:04), kill switches `hook_clear/finish/exec=0`, the wrong-rule negative tests; (c) the leader
screen (no scene clear in its frames, nothing to draw under); (d) 1 per resolution change (above). **In normal map
frames: 0.** Not run: the one-hour soak and 30 AI turns (left for the next worker).

**Costs seen in passing (not a measurement, PERFORMANCE.md not applied):** camera read 2.3 us per Present (run 3 mean of
207 stats lines); composite CPU 0.03-0.18 ms per frame, AcquireSync 0.25-0.61 ms per new server frame, latency
2.2-2.3 ms; game 130-570 fps depending on view. Frame cost composite vs passthrough (six interleaved windows per arm,
quiet-machine lock): section 9 (2026-11-11, W7).

## 9. Live: thirty AI turns, one-hour soak, frame cost (issue 3008 second half, 2026-11-11, W7) [L]

Setup as section 8: c5h-b, DLL `i2-shell-test` b92373aeb (SHA-256 638B5E21...8CC83B4, rule 18 build of the team's DLL
branch), CP/VP/EUI, huge save `C5H-VP8P-HUGE_0350` t350, D33 (`darkred.py config --arm d33`, marker `clear=0x1`),
2554x1411 blit back buffer, windowed, cloaked (no overlay); `shell_composite.dll` built from this branch at
06:03 (SHA-256 E5899A19...BD5B67A4) from `D:/c5-64bit-work/3000/live/w7/dll`, ini `mode=composite insert=tagged
tag_rule=after tag_match=clear_bb blend=alpha camera=1`; `shell_server.exe --scene test --rate 60` on a hidden desktop
(`server_keeper.py`). One launch, 06:05:15 (pid 41160). Drivers: `shell/tools/turns_soak.py` (turns, soak),
`turns_explain.py` (missed insertions against the 1116 handler's leader-screen log), `ab_frames.py` (frame cost). Full
data `D:/c5-64bit-work/3000/live/w7/`; evidence `shell/evidence/3000/live/3008_w7_*`.

### 9.1 Thirty AI turns (t350 -> t380, 06:20:39-06:34:48)

| Measure | Value |
|---|---|
| Turns | 30 of 30, every `turns.py wait` exit 0; 42 AI leader screens, all answered by the 1116 handler in game (no click, no exit 6/8) |
| Seconds per AI turn | wall time from `turns.py end` to turn T+1 active (includes the 42 leader screens of about 2 s each, the handler's own pace): mean 26.0 s, sd 3.6, median 26.1, min 19.6, max 32.8. Not the host's own per-turn time (PERFORMANCE.md 2.5); grade C (busy machine: epic 9020's headless huge series ran at the same time) |
| Frames / stats seconds | 220,568 frames in 778 stats lines |
| Missed insertions | 19,511 frames, all `miss_nomatch`; **all inside or within 4 s of the 42 leader screens** (`turns_explain.py`, 0 unexplained seconds; with a +-1.5 s window 7 seconds / 579 frames were outside, all within 4 s of a screen: the handler's time stamp has 1 s resolution and the screen fades); 0 `noanchor`, `noexec`, `notready`. A leader screen's frames have no scene-clear list, so nothing is drawn over the leader (correct, as in section 8). Outside leader screens: **0 missed** |
| Stale seconds / DISABLED / EXCEPTION | 0 / 0 / 0; camera `OK` in every stats line, `cam_bad` 0 |
| AcquireSync busy (`timeouts`) | 64 frames of 220,568: the server held the keyed mutex at that instant, the previous copy was drawn (`timeout_ms=0`) |
| Game private bytes / handles | 1,649.4 MB / 1,822 at the start -> 1,807.8 MB / 1,837 at the end (+158 MB over 30 turns); largest free block 1,536.7 -> 1,390.0 MB; committed 1,995 -> 2,153 MB |
| Server private bytes / handles | 77.3 MB / 439 at start and end (unchanged) |

Comparison [I]: section 5's B4 run grew +81 MB over three turns without the compositor; the +158 MB over 30 turns here
is most likely the game's own growth on this save; it was not separated from the composite by an A/B.

### 9.2 Frame cost: composite against passthrough (06:52:00-07:06:01, quiet-machine lock held) [L, grade A]

Same process, after the 30 turns: **turn 380, not 350** (the lock was held by other teams' running jobs while the game
was at t350; 06:08-06:20 waited, then the turns went first), camera put back on the load-default view (`UI.LookAt` on
the capital (101, 25), position within 1 unit of the t350 load default (2431.9, -1243.5, 424.3), zoom 14.26). Both arms
keep every hook installed and the same tagged rule; `passthrough` skips the AcquireSync, the copy and the draw
(`acq_n=0`, `srv_new=0`), while the camera read and publish run in both arms (`cam_us_mean` 1.9-2.0 us). `shell/tools/ab_frames.py`: 6 rounds, arm order
alternated per round, 10 s settle after each ini switch, 60 s window, per-window frame-weighted mean of the DLL's
per-second stats; `quietlock.py run --take --who 3000 --what "3000 frame cost"`. Server `--scene test --rate 60`.

| Arm (6 windows each) | Frame time mean (ms): mean, sd, min-max, 95 % CI | fps | p99 (median of the window's per-second p99s) | p99 max | Composite CPU per frame | AcquireSync per new server frame | GPU copy / draw | Latency | Total CPU / game CPU (% of machine) |
|---|---|---|---|---|---|---|---|---|---|
| composite | 3.856, sd 0.100, 3.670-3.959, [3.751, 3.960] | 260.0 | 5.05 (sd 0.06) | 6.06 | 0.128 ms | 0.419 ms (60 per s) | 0.302 / 0.057 ms | 2.42 ms | 23.0 / 13.9 |
| passthrough | 3.748, sd 0.021, 3.724-3.777, [3.726, 3.770] | 267.3 | 4.74 (sd 0.10) | 6.46 | - | - | - | - | 23.1 / 14.4 |
| **composite - passthrough** | **+0.108 ms (+2.9 %), 95 % CI [+0.001, +0.215], Welch df 5.4; smallest detectable difference 0.14 ms** | -7.3 fps [-14.7, +0.1] | **+0.31 ms [+0.20, +0.42]** | | | | | | -0.1 % [-1.4, +1.2] / -0.44 % [-0.71, -0.17] |

Per window (round, arm, frame time): 0 comp 3.858, 0 pass 3.750, 1 pass 3.748, 1 comp 3.959, 2 comp 3.921, 2 pass
3.777, 3 pass 3.724, 3 comp 3.855, 4 comp 3.869, 4 pass 3.725, 5 pass 3.761, 5 comp 3.670. Missed insertions 0 in
every window. Free commit 35.4 GB at the start, 35.3 GB at the end.

Machine load and disturbance (the tool's release summary): 167 samples, total CPU max 38.0 %, mean 23.1 %; new busy
processes: chrome.exe x2 (06:55:38-07:05:38, peak 22 % of one CPU), one PowerShell (07:03:43, 5 %), and
**`civ5save.exe corpus` of another team (2800's tool for 9028) at 07:05:03-07:05:58, 100 % of one CPU, inside the last
composite window** (07:05:01-07:06:01, which is also the fastest composite window, 3.670 ms; without it the composite
mean is 3.892 ms and the difference +0.145 ms). That tool is not a gated launch point. No registered heavy job of
another owner overlapped (the take was immediate).

**Verdict:** the composite costs about **0.1 ms per frame (+3 %) at 260 fps** in this view, at the edge of what six
windows can resolve (detectable 0.14 ms; the interval excludes zero only just), and **+0.3 ms on the p99 frame time**
(clearly resolved). Why: the composite's own CPU on the presenting (main) thread is 0.128 ms per frame (bind, draw,
state save/restore) plus AcquireSync 0.42 ms on the 60 frames per second that bring a new server frame (0.42 x 60 / 260
= 0.10 ms per frame on average, inside comp_mean or beside it); the frames that pay an AcquireSync are the slow tail,
hence the larger p99 shift. The game's CPU share drops slightly with the composite because it makes fewer frames.
The composite windows also spread five times more than the passthrough ones (sd 0.100 vs 0.021 ms) [I: the server's
60 Hz frames beat against the game's 260 fps]. GATES' "+0.004 ms" (section 5, exec 34, B4, 3 x 60 s, no statistics)
is superseded for the tagged insertion: the cost is real but small. At 60 fps (16.7 ms frames) it is 0.6 %. A shared
fence or a texture ring instead of the keyed mutex (section 6) is the lever if the p99 matters.

### 9.3 One-hour soak (06:20:39-07:20:51, 60.2 min, same process) [L]

The hour covers the 30 AI turns (06:20-06:35), the map at rest, the frame-cost series (06:52-07:06: half of those
14 min in passthrough) and rest again. `turns_soak.py soak`: one sample a minute (61) and the stats of the interval.

| Measure | Value |
|---|---|
| Stats lines | 3,564 (one per second; 1,028,880 frames; mean of per-second frame times 4.29 ms) |
| Missed insertions | 19,511, **every one of them inside the AI turns** (the leader screens of 9.1); **0 in the 45 min outside the turns** |
| Stale seconds / DISABLED / EXCEPTION / WARNING | 0 / 0 / 0 / 0; camera `OK` in every stats line, `cam_bad` 0 |
| AcquireSync busy (`timeouts`) | 69 frames |
| Game private bytes / handles | 1,649.4 MB / 1,824 -> 1,804.4 MB / 1,746 (peak 1,835 MB at 06:32, in the turns; flat at 1,802-1,807 MB from 06:38 to the end: no growth at rest) |
| Game largest free block / committed | 1,536.7 -> 1,390.0 MB / 1,995 -> 2,150 MB |
| Server private bytes / handles | 77.3 MB / 439 at every one of the 61 samples |

Evidence `shell/evidence/3000/live/3008_w7_soak.json` (samples and summary), `3008_w7_turns.json`,
`3008_w7_turns_missed_explained.json`, `3008_w7_turns_diplo_log.json`, `3008_w7_frame_cost.json`,
`3008_w7_frame_cost_disturbance.txt`.

### 9.4 Map change in the same process: exit to the main menu, load the Tiny save (07:21-07:25) [L]

`Events.ExitToMainMenu()` on the main thread (`shell/tools/mapchange.py exit`, one-shot LocalMachineAppUpdate handler).
**The Lua channel does not answer in the front end** (`lua.py`: "The channel is dead in the front end"), so the load
could not be issued through it; and `cli.py stop` would refuse there (`turns.py frontend`: "BUSY a game was loaded or
is loading in this run": the front-end rule is sticky once a game was loaded, so a stop from the menu needs a
coordinator override). The Tiny save `C5H-3000-TINY-SETUP` (the instance's own) was loaded instead by posted clicks on
the game's own menus (SINGLE PLAYER, LOAD GAME, the save row, Load Game; each checked on a back-buffer shot before the
next click; no dialog), the load screen dismissed by `frontend.py dismiss`, and the game was then stopped normally
in game. The compositor and the camera across it: `camera: grid constants read (grid seq 4): valid 0` at the exit
(07:21:10), the main menu with the camera block still `OK` (the EXE's view globals keep the huge map's last camera;
views 1, mode 1: the block is stale but self-consistent, and the server's grid stays out because the grid is not
valid), seq 5 (pointer set, period 3583) at 07:23:33, **seq 6 `valid 1 ... samples 3584x2560 (map 56x36 plots)` at
07:23:35**, `OK -> INCONSISTENT` for 4 frames and back to `OK` at 07:23:38; no EXCEPTION in the whole run. Missed
insertions over the change: 23 (1 `noexec` at the exit, 22 `nomatch` in the Tiny load sequence). The server's grid
(`--scene grid --heightmap <3004 Tiny dump>`) rebuilt for seq 6 (56 x 36 plots) and lies on the Tiny hexes: against
the EXE's own highlight shots of 3004 at the identical camera (view 0 within 0.0064 units), grid pixels on the
outlined hexes **median 0.0 px, 99.7 % within 1 px** (`3008_w7_item11_*`; camera-and-picking.md section 10, item 11).

## 10. AddressSanitizer run and negative tests (issue 3013, 2026-11-11 09:19-10:15 EST, W8, offline) [C stand-in]

**Build.** `cmd /c shell\build.cmd asan`: the three programs and MinHook with MSVC 14.43.34808 `/fsanitize=address`
into `D:/c5-64bit-work/3000/shell-build-asan`, `/MD` (one ASan runtime per process: test_host.exe and the composite
DLL it loads are both instrumented and share `clang_rt.asan_dynamic-i386.dll`), no `/SAFESEH`, the runtime DLLs copied
beside the binaries. 18 s for everything. A test variant only, never loaded into the game. A GUI program has no stderr,
so reports go to `ASAN_OPTIONS=log_path="D:/.../asan"` (the value must be quoted: ASan splits options at the drive's
colon); a canary (heap overflow in a `/SUBSYSTEM:WINDOWS` x86 program) proved the path catches them [C].

**Run 1 (09:23-09:28, the code as merged at 019b7a8, 37 tests, memory cap 6 GB, peak 1,027 MB): 0 ASan reports**
[C]; 36 passed, 1 failed: `test_grid_drawn_with_fake_camera` counted the frames before the first OK camera read. Not
a memory error: the ASan server needs about 0.7 s to its section, the DLL's first `OpenFileMapping` came 75 ms before
it, and the DLL maps the section at most once per second, so the first second had no camera block. Fixed in the tests
(the assertion counts from the first OK read; `Run.start_server` now waits for the server's first texture before the
host starts). The same race made `test_tagged_rule_under_units_and_ui[inlist]` count one `notready` miss in run 2.

**Run 2 (09:47-09:55, with the 56 new negative tests, 93 tests): 1 ASan report, a false positive of ASan with SEH** [C]:
`test_camera_read_exception` faults on purpose inside the camera read (`g_Civ5App` = 0x10); `__except` in
`SafeCamRead` catches it, but the unwound instrumented frames (`CamRead`, `CamReadRaw`) never ran their epilogues, so
their stack redzones stayed poisoned below the handler. The next `CreateTexture2D` in `OpenSharedTexture` reused that
stack inside d3d11.dll, d3d11's `memcpy` (intercepted by ASan) touched it, and ASan's own description of the address
failed `CHECK ptr[0] == kCurrentStackFrameMagic` (report `shell/evidence/3000/3013/asan.15744_seh_stale_poison.txt`).
`RaiseException` is intercepted by ASan (it unpoisons the stack itself), so the `fault_test` faults did not show it;
only hardware exceptions do. Fix: every `__except` in the DLL first calls `AsanAfterSeh()`, which in the ASan build
unpoisons the 64 KB of dead stack below the handler (`__asan_unpoison_memory_region`) and is empty otherwise. Lesson
for any ASan build of code that catches access violations with SEH: do the same, or expect false reports later.
**2026-12-22 (5961) [C]: the same test is red under ASan again, every time:** ASan (MSVC 14.43) now reports the deliberate read itself (`global-buffer-overflow` at 0xD0 in `CamReadRaw`), the report is cut off and the host stops at the next deliberate
fault. 20 of 20 on main's composite (ea0fdd219f) and 20 of 20 on 5961's; it was green in the runs above and on 2026-11-15 (4312). The plain build passes. (Until 5973 this line said that what changed is not known.)
**Cause and mend (5973, 2026-12-22): a false report on the test's own read, no product fault.** MSVC's x86 ASan (14.43.34808) registers every `__declspec(thread)` variable as a global whose address is its offset in the DLL's TLS block, a small
number, so the red zone behind it poisons the shadow of the first pages [C: the nine such records of the composite, 0x20 to 0x1A0, read by impl-5973 with `server/evidence/5973/tls_globals.py`; L: `tls_probe.cpp` finds poisoned ranges near 0
with thread variables and none without]. `t_ctx` of `unit_filter.cpp` lies at 0xC0 and poisons 0xC8..0xE0; the stand-in's bad pointer was 0x10, so the camera read went to 0x10 + 0xC0 = 0xD0. `t_ctx` and `t_slot` came with 35d68822b0
(epic 0040, 2026-11-17): the commit that turned it red [I: before it the last thread variable ended below 0xD0; no build of that date was run]. The report is cut off because printing it faults, and the product's `__except` catches that
fault and logs it as the read's own [I: the report file is 9 to 36 ms older than the EXCEPTION line in three runs]. Mend: the stand-in's `--fake-cam-bad unmapped-app` (`shell/standin/test_host.cpp`) points at reserved, never committed memory;
product, test and ASan settings are unchanged. Measured 18:21-18:33 EST [L stand-in]: main's stand-in 4 of 4 red at 0xD0; the mended one 20 of 20 green, no report file; a second bad read planted in the composite's `CamReadRaw`
(4 bytes past a heap block) 4 of 4 red with a whole heap-buffer-overflow report; `test_errors.py` under ASan 62 of 62, 0 report files; the plain build's case 4 of 4. Repeat: `server/evidence/5973/gap5973.py` (steps in its header).
**Rule for tests under x86 ASan:** a deliberate wild pointer is reserved memory (`VirtualAlloc`, `MEM_RESERVE`, `PAGE_NOACCESS`), never a small number: which small addresses are poisoned changes with every thread variable added to the DLL.
The empty report file 5961 once saw in `test_unusable_tag_rule_matches_nothing` is another test and stays unexplained.
Run 2 also failed `test_abandoned_keyed_mutex` by timing (the slow ASan server's start put a resize to generation 2 in
the same 33 ms as the planned abandon, so the DLL never opened the abandoned texture; the test now starts the server at
the host's size).

**Run 3 (10:05-10:13, the fixes above, 93 tests): 93 passed, 0 skipped, 0 ASan reports, 492 s, peak committed
memory of the whole process tree 1,000 MB** [C]; the normal build, same code, just before it: 93 passed in 457 s.
Logs `shell/evidence/3000/3013/run3_asan_suite.log`, `run3_plain_suite.log`. So the composite DLL, the server, the
stand-in and MinHook have no memory error that the suite reaches: every path of the table in `shell/README.md` that is
marked tested ran under ASan, including the deliberate faults, the refusals, the abandoned mutex, resize and the
camera's broken-state cases. Not covered by ASan: the paths marked "not tested" there, and the EXE's own memory
(the camera read goes into uninstrumented EXE memory in the game; on the stand-in the fake image is VirtualAlloc'd).

**Error paths found wanting and fixed (no ASan needed):** `shell_server.exe` ran with 0 or a default on a malformed
value (`--size abc` at 1920x1080, `--rate x` at full speed, `--scene grids` as the test scene, a stray word ignored):
every option now needs a value, numbers are parsed whole and range-checked, exit 2 with the reason before anything
starts. `--dump` that was never written (unwritable path, nothing drawn) and an unwritable `--print-layout` exited 0:
now exit 1. The DLL's camera refusal for a module base of 0 logged an empty reason. The DLL now terminates the texture
name it copies from the section. WAIT_ABANDONED of the keyed mutex is reachable and handled: a server that terminates
holding key 0 with a new frame announced makes the client's `AcquireSync(1, 0)` return 0x80 [C, `--test-abandon`];
a server that terminates while the client opens a new generation gives `OpenSharedResourceByName` 0x80070057 instead.
The inventory of every error path and its test is `shell/README.md`, "Error paths and their tests".

## 11. The height-field tap transport (issue 3203, epic 3200, 2026-11-11, W2)

Decision D58 point 5: the composite DLL copies the EXE's height field (asset-pipeline.md 4.3) once per map load into a
named section in the C5HF format (`render/include/c5r/heightfield/heightfield.h`). Code: `shell/composite/
shell_composite.cpp` section "Height-field tap", block `VPShellTap` at offset 2048 of the main section
(`shell/common/shell_shared.h`, states, fail reasons and the ack protocol in its comment), ini keys `tap`, `tap_*`
(`shell/composite/shell_composite.ini`). Consumer stand-in and checker: `shell/tests/tapcheck.py` (the server's reader is
issue 3205's); live driver `shell/tests/tap_live.py`; tests `shell/tests/test_tap.py`.

**When.** The camera block's grid seq changes (CamReadGrid: a map load), gridValid is 1 (`[0xD90FC4]` = 0xD91270 and the
ready byte +0x09 is 1), and the camera has been `OK` for `tap_delay_frames` Presents (default 30). The ready byte alone
is not enough: GridHeightmap::Init sets it at the start of CreateTerrain, before the blend, coast and river steps fill
the field (asset-pipeline.md 4.1 steps 2-7) [C]; the camera becomes `OK` only when the map view is up (GVS present, view
mode 1), which is after the load. One copy per load; a failed copy is not retried (a new load or `requestSeq` makes the
next one).

**How [C, code; stand-in L].** A worker thread (not the render thread):
1. reads the object (0xC8 bytes at 0xD91270, rebased on the module base) and checks it: the checks of
   `c5r::heightfield::parseGridObject` (ready byte, samples a multiple of 64 and at most 256 plots, finite positive
   scales, both layers' width/height equal to the samples and tile counts = samples / 16), plus null directory or pool
   pointers and ranges that wrap past 4 GB; the payload limit `VPSHELL_TAP_MAX_BYTES` (256 MiB) before any further read;
2. copies both tile directories (8 bytes per tile; Huge 1.3 MiB each) into its own memory and checks every entry
   (state 0 with a pool index below the pool size, or state 1 = constant) before any pool read;
3. creates a pagefile-backed section `Local\VPShellTap.<EXE pid>.<load>.<copy>` of the payload rounded up to 64 KiB,
   publishes WRITING, then flattens one band of 16 sample rows at a time from the EXE's pools into a local buffer
   (512 KB at most), hashes it (FNV-1a 64 over the payload in order) and writes it through a view of at most
   `tap_chunk_kb` (4 MiB) that is unmapped as soon as the next band lies outside it: the 32-bit process never holds
   more than one 4 MiB view of the section;
4. re-reads the object and `[0xD90FC4]`: any change = FAILED CHANGED (a load started during the copy);
5. publishes READY (hash, payload size, copy time) and waits for the ack (`ackLoadSeq == loadSeq` and `ackCopySeq ==
   copySeq`), the timeout (`tap_ack_timeout_ms`, default 60 s: FAILED ACK_TIMEOUT) or a newer load (FAILED CHANGED),
   then closes its handle. A named section disappears with its last handle, so after RELEASED the name no longer opens.
Every read of EXE memory is inside `__try` (`TapSafeCopy`, `TapReadBand`; a fault = FAILED EXCEPTION, never a crash),
and the whole worker runs under a second `__try`. Nothing of the EXE is written. The C5HF header carries sx, sy, sz, ox,
oy (object +0xA8..+0xB8), the water z (+0x04 = 0xD91274), M_h2w (0xD91030) and the wrap flag (0xD90FBC); mapSeed is 0
(not tapped). A restarted server that finds RELEASED in a section the DLL kept mapped increments `requestSeq` for a new
copy of the same load.

**Stand-in results (2026-11-11 13:18 EST, RTX 4080 machine, build of branch team-3200-w2) [L stand-in].** test_host
has no field, so `tap_test=synth` builds a synthetic GridHeightmap in the DLL's own memory (the Tiny ground-truth size
56 x 40 plots, both directory states, pool order permuted by k -> 7919 k mod n) and runs the whole path: the tap equals
the synthetic field bit for bit (u16 and u8 layers, header fields); 27,525,248 bytes in 214.5 ms (pool reads 28.6 ms,
FNV-1a 107 ms = 0.26 GB/s; seven 4 MiB views); without the byte layer 18,350,208 bytes in 146 ms (twenty 1 MiB views);
RELEASED and the section gone after the consumer's ack. The Python consumer takes about 5 s for 27.5 MB (its FNV is a
byte loop in Python). Negative tests, each asserting state, fail reason, the log line and that the host and the
composite run on: ACK_TIMEOUT with the section closed; a new load superseding an unacknowledged copy; `requestSeq`
giving copy 3 of the same load with the same hash; `tap=0` -> OFF; GRID_INVALID for samples not a multiple of 64, tiles
not covering the samples, directory state 5, a pool index past the pool, a null directory, a pool range wrapping past
4 GB, ready byte 0, and the real path on test_host's fake EXE image (no samples at +0xA0); EXCEPTION for a directory and
for a byte pool in reserved, uncommitted memory; TOO_BIG for a 256 x 256-plot object (805,306,496 bytes); CHANGED for an
object modified half way through the copy; SECTION for a name `CreateFileMapping` refuses. Consumer checks (crafted
sections): wrong main-section version, C5HF magic / version / layout / flags / reserved words, a section smaller than
the payload, a payload shorter or longer than the header announces, a stale loadSeq, a map size that differs from the
camera block or the tap block, a hash mismatch, a section that does not open, FAILED / OFF / WRITING blocks; each with
its exit code and the ack result written back. 55 tests in `test_tap.py` for 3203 and 3208 together (42 for the tap);
under MSVC `/fsanitize=address` (`shell\build.cmd asan`, 2026-11-11 14:39 EST): 55 passed, 0 ASan reports, peak 996 MB.
Whole shell suite 14:22-14:34 EST: 147 passed, 1 failed (`test_camera.py::test_layout_matches_server` still expects
section version 2; the version is 3 since the lead's layout commit, not a defect of the tap).

**The scene-clear gate (added 2026-11-11 13:50 after reading section 9.4) [C, L].** On a reload in the same process the
camera block stays `OK` through the load screen (the view globals keep the last map's camera), so "camera OK for 30
Presents" alone could start the copy while CreateTerrain still fills the field. The copy therefore also waits for
`tap_scene_frames` (default 30) frames that executed the scene-clear list (one deferred list tagged clear_bb and
clear_dsv; insertion-point-and-frame-structure.md 9.1 phase D), which the load screen does not have. Live (below) the
reload's grid became valid at 13:58:36 and the copy started only at 13:59:15, after the map was drawn. Stand-in: copies
with `test_host --game` (it has such a list), none in 3 s without it (negative test).
*Changed 2026-11-16 by ticket 0408: the gate now applies to reloads only. On the first load in a process (the camera
never OK on a valid grid before, and not OK when the new grid became valid) the copy starts after
`tap_first_delay_frames` (3) Presents with the camera OK, under the load screen, because there the gate held the copy
until 30 scene-clear frames after the player's click (0404: an empty map for 6-12 s). The rule, why the camera is a safe
signal there, and the live numbers are in `terrain-surface-verification.md` 14.1. Replaced: the gate on every load.*

**Live (2026-11-11 13:52-14:17 EST) [L].** c5h-d, DLL `i2-shell-test` b92373aeb (SHA-256 638B5E21...8CC83B4),
CP/VP/EUI, D33 (`[DisableSystems]` of darkred.py, marker `clear=0x1`), 2554x1411; composite DLL of branch team-3200-w2
(SHA-256 104D31D5...CBB895, `mode=passthrough tap=1 section=Local\VPShellSection_3200w2`), no server: the consumer
`tap_live.py consumer` created the main section and took every tap. Saves: `C5H-3200-HUGE_0350` (copy of
`C5H-VP8P-HUGE_0350`, SHA-256 c499d3c6..., the save of epic 3000's huge dump) and `C5H-3200-TINY` (copy of
`C5H-3000-TINY-SETUP`, 8ce90063..., the save of 3000's Tiny dump). Data: `D:/c5-64bit-work/3200/w2/live/run{1,2,3}/`
(taps `tap_l<load>_c<copy>.c5hf`, `consumer.jsonl`, raw blocks `raw/`, the difference lists `diff_*.txt`,
`union_huge.txt`).

| Run | What | Copy (DLL worker) | Ack | Result |
|---|---|---|---|---|
| 1 (pid 37064) | huge, first load (load seq 3) | 132,120,704 bytes in 561.7 ms (pool reads 51 ms, FNV-1a 408 ms), 34 views of 4 MiB | 23.2 s (the Python consumer's FNV) | RELEASED, section gone |
| 1 | huge, second load in the same process (`tap_live.py reload`: `Events.PlayerChoseToLoadGame` from a one-shot InGame handler; it works in game) | load seq 5, 630.9 ms | 23.4 s | RELEASED |
| 2 (pid 61740) | huge, second launch | 497.4 ms | 23.6 s | RELEASED |
| 3 (pid 41480) | Tiny | 27,525,248 bytes in 99.9 ms | 4.7 s | RELEASED |

**P3, the layout flattens correctly from real memory blocks: holds [L].** In runs 1 and 3 the raw blocks were also read
from outside by ReadProcessMemory (`tap_live.py rawdump`: object, both directories, both pools, M_h2w, the wrap flag)
and decoded by render's own flattener (`hfbake decode` = `c5r::heightfield::gridFromMemory`): equal to the DLL's tap
bit for bit (`hfbake compare --tol 0` exit 0), heights and byte layer, huge and Tiny. Live layout facts [L]: huge
directories at 0x64752020 / 0x6D29A020, pools at 0x386CA024 / 0x3FD9B024 (GridHeightmap at 0x00F41270: module base 0x005B0000), 172,032 tiles in each pool, pool capacity 243,200, free-list head 0x0FFFFFFF, 0 constant tiles (every
tile pooled, as Init leaves it); water z 10.1167.

**Against epic 3000's dump: not bit for bit; 37 samples (huge) and 8 (Tiny) differ by 1 [L].** `hfbake compare --tol 0`
of the live tap against the 3004 dump (stock configuration, instance c5h-b, 2026-11-11 00:35, converted to C5HF by
`tapcheck.py r16-to-c5hf`): huge 37 of 44,040,192 samples differ, all by exactly 1 u16 (0.00078 world units); Tiny 8 of
9,175,040, all by 1. The dump holds only the reassembled u16 grid, so the byte layer was not compared with it.

**P4, two loads give the same field: does not hold bit for bit [L]; the differences are located.** Four huge fields of
the same save (3000's dump, run 1 load 1, run 1 reload, run 2): 64 samples vary across them, in 25 64x64-sample blocks
(plots), 63 by 1 and one by 46 (sample (7211,3060), 9851 against 9897, 0.036 world units, in the reload only); pairwise
28 to 43 samples. The byte layer is identical in every pair (0 differing). 50 of the 64 have material byte 37 (75 % of
the map has it); 50 of 64 lie below the water height (u16 12,899 = z 10.12), i.e. under the EXE's water plane. The same
blocks recur in every pair (for example (78,23), (29,26), (33,35), (108,29), (51,23)), with alternating signs. Cause
[I, not traced]: the order of writes or floating-point accumulation in the EXE's multithreaded load jobs (the block
blend and the coast-strip jobs of asset-pipeline.md 4.1 steps 5-6 run in the job system; overlapping coast strips that
write the same samples would make the result depend on which job finishes last), since one save in one configuration
gives different fields in one process. Consequence: a tap must be taken from the running process (as this one is);
any comparison of a tap with an older dump, and a future re-bake, needs a tolerance rather than 0.
*Corrected 2026-11-13 by verification 9038 (`terrain-surface-verification.md` 3) [L]: on another save copy (turn 359) a
reload in one process changed 31 samples, 29 by 1 u16 but two by **240 and 264 u16** (0.19 and 0.21 world units;
samples (3072, 814) and (6921, 1847), both on the ocean floor far below the water plane, as 25 of the 31). So single
under-water samples jump by up to at least 264: a fixed `hfbake compare --tol 1` does not separate them from real
errors; compare land samples at tol 1 and count under-water outliers separately. Replaced: "a tolerance of 1 u16 at a
few dozen samples (the 46-step outlier: 0.036 units) rather than 0; `hfbake compare --tol 1` separates these from real
errors".*

**Memory [L].** The section is pagefile-backed shared memory: it does not appear in the EXE's private bytes or address
space. EXE private / committed / largest free block (tools/harness/memory.py): run 1 at WRITING 1,572.8 / 1,922.9 /
1,645 MB, at READY 1,570.2 / 1,916.3 / 1,649 MB, 3 s after RELEASED 1,541.2 / 1,887.3 / 1,646.7 MB; the reload 1,636.9 /
1,986.9 / 1,588 MB -> 1,590.3 / 1,936.3 / 1,594 MB. The largest free block does not drop during the copy (the 4 MiB
views and the 2.6 MiB directory copies are released at once); the private-bytes drops of 29-46 MB between READY and
RELEASED are the game's own (the load finishing), not the tap. After every RELEASED the section name no longer opens
(`section_open: false`).

## 12. The EXE's depth at the insertion and the server's depth (issue 3208, epic 3200, 2026-11-11, W2)

Decision D58 point 2: this epic finds the EXE's depth facts, publishes the server's depth as a second shared texture
(`VPShellDepth`, offset 3072) and proves the conversion offline; it does not write into the EXE's depth.

**P8, the EXE's depth at the insertion [L, 2026-11-11 13:57:48-13:58:04 EST].** Setup as section 11's run 1 (huge save
t350, D33, load view, in game), ini `depth_probe=1` for 10 s (`shell_composite.cpp` "Depth probe": Get* calls from the
existing ClearDepthStencilView, FinishCommandList and ExecuteCommandList hooks only; log
`D:/c5-64bit-work/3200/w2/live/run1/depth_probe.txt`). Per 5 s (1,557-2,916 frames):
- **Clears:** exactly two ClearDepthStencilView per frame, both on deferred contexts, both `D3D11_CLEAR_DEPTH` only
  (flags 1), depth **1.0**, stencil not cleared: the D24_UNORM_S8_UINT (45) 2554x1411 view of the scene clear and the
  D24S8 1024x1024 view of phase C (insertion-point-and-frame-structure.md 9.1).
- **Depth-stencil state of every list that has a depth view bound, at its last draw:** depth test on, **LESS_EQUAL**,
  write ALL, **stencil off** (masks 0xFF, ops KEEP, func ALWAYS, ref 0), viewport depth 0..1; one state for all 3D lists
  on the back-buffer depth (29,274 lists per 5 s) and one for the 1024x1024 lists (14,381). Only the last draw of each
  list is seen without a new hook class, so a state used by an earlier draw of a list is not excluded [I]; that the
  stencil is never cleared makes stencil use unlikely [I].
- **Restore flags:** every FinishCommandList and every ExecuteCommandList with `RestoreDeferredContextState` /
  `RestoreContextState` FALSE (146,039 of 146,039).
- **The immediate context at the insertion** (after the scene-clear list was executed): no render target or depth view
  bound and the null depth-stencil state (the runtime's reset after ExecuteCommandList(FALSE)). So a writer at the
  insertion binds the EXE's DSV itself; it is reachable only as the view bound inside the scene-clear list (the deferred
  OMSetRenderTargets hook sees it; keep a reference per frame, as 9.3 of insertion-point-and-frame-structure.md said).
Consequence for the next epic [I]: the server's depth converted to the EXE's D24 value and written with ALWAYS / write
on at the insertion is then tested by the EXE's own LESS_EQUAL lists; equal values pass (LESS_EQUAL), so landmarks and
units drawn exactly on the terrain are not cut off by rounding of 1 step in their favour.

**The projection [C on 3004's camera dumps, L].** g_Proj at all six ground-truth cameras equals
`D3DXMatrixPerspectiveFovRH(fov, aspect, 50, 4000)` within 2e-6 (P22 = -1.0126582 = 4000/(50-4000), P32 = -50.632912 =
50*4000/(50-4000)), D3DX row vectors, depth 0 at the near plane and 1 at the far plane (not reversed, not -1..1);
w_clip = z_eye. The EXE's depth of a point is d = -P22 + P32 / z_eye.

**The conversion, proven offline [C] (`shell/tests/test_tap.py` `test_depth_*`, helper `shell/tests/tap_depth.py`,
2026-11-11 13:16 EST).** Every 4th heightmap sample of the 3004 dumps that the camera sees (6,884 to 20,176 points per
camera): z_eye -> d by the formula -> D24 against the float64 value of the same matrices: at most 1 D24 step at all six
cameras. Against the EXE-like float32 computation (clip = p * (View * Proj)): at most 3-5 steps, which is the float32
computation's own distance from the float64 value (3-5 steps, mean 0.6-1.3). One D24 step is 0.00018 world units at
z_eye 390 (zoomed in) and 0.0005 at z_eye 650 (default zoom); the largest disagreement is 0.0025 world units. The R32
transport of z/w (encoding NDC_Z) is exact. Negative tests: z_view instead of z_eye, a reversed-Z formula, a GL-style
-1..1 formula and swapped near/far each miss by more than 1,000 steps.



## 13. The server's terrain scene (issue 3205, epic 3200, 2026-11-11, W4; placed by the lead) [C stand-in; live: 3206]

`shell_server.exe --scene terrain --exe EXE` links c5render (decision D58 point 4; the x64 server builds `/MD`) and draws
`c5r::terrain::Renderer` into its private BGRA8 target, which the existing keyed-mutex publish copies into the shared
texture.

- **Tap input (section 11).** When the tap block is READY and `loadSeq` is new, the server checks that the camera block's
  grid belongs to that load (`gridValid`, `gridSeq == loadSeq`; else ackResult **-3 = stale**), opens `sectionName`
  read-only, maps it (size from VirtualQuery), refuses `payloadBytes` above the view or below 128, checks the FNV-1a 64
  (-1), parses with `readTap` (its c5r::Err code), checks the map size against the tap block and the camera block's
  samples, unmaps and closes, writes ackServerPid, ackResult, then ackLoadSeq, and only then builds the tiles
  (setHeightField: about 0.9-1.1 s on Huge with 2-plot tiles; *live with the EXE's 1-plot tiles 1.8-2.5 s: W5 1,836.7 ms,
  verification 9038 2,381-2,463 ms, 2026-11-13*), so the EXE's section is released first. Open failure is -2. After a map
  change the old field is not drawn until the new load's tap arrives. `--tap-file PATH` replaces the block offline.
- **Cache input (terrain-rendering-inventory.md section 5).** When the bake-tap block is ACTIVE and `manifestSeq` moved,
  the manifest is mapped once per name and checked (magic, version, slot size, slot count against the block and the
  section); each slot is read under its seqlock; a slot whose generation changed has its two textures opened through
  `OpenSharedResourceByName` (plain NT-handle shared textures, no keyed mutex) and set with `setTileCache`. A tile
  without a slot keeps the fallback colour (`--fallback material|constant|height|normal`, `--constant-rgba`; the live
  run uses constant magenta 0xFFFF00FF so `shell/tools/terrain_compare.py --fallback-rgb 255,0,255` can take those
  pixels out of the colour mask, MC decision 2026-11-11 13:36). The block's tilePlots (live: 1 plot = 64 samples per
  tile, tile+0xd4 = 65) is adopted unless `--tile-plots` is given.
- **Camera and pacing (D58 point 6).** view[0], proj and camWorld of the camera block at the target size (the renderer
  draws the wrap copies itself). The loop polls every 0.5 ms and draws and publishes only when the block's frameStamp
  changed, the field or caches changed, or the target was resized: never more often than the game presents, and a new
  camera is drawn within about 0.5 ms plus the draw. `--rate HZ` adds an upper cap. A stale camera (presentCount -
  frameStamp above `--stale-frames`, default 15) or a status other than OK keeps the last frame, and every Present shown
  with it is counted. Whether this keeps the effective camera age within 3000's 10-22 ms is measured in 3207 [I].
- **Depth (section 12).** `--depth 1`: the server's D32 depth is copied in the same keyed-mutex cycle into a shared
  R32_FLOAT texture and VPShellDepth (encoding NDC_Z) is rewritten with the colour frame's frameCounter.
  *Corrected 2026-11-13 (issue 9039) [C, L]: the block's camFrameStamp, proj22, proj32, nearZ and farZ, documented in
  shell_shared.h, were never written (0 live); fixed in commit f7bdbba, test_depth_published checks them
  (lockstep-probe.md 3.3).*
- **Stats** once a second (draws, camera blocks, stale / hidden Presents, draw errors, GPU ms mean and max from the
  renderer's timestamps, CPU ms in draw(), tiles drawn / culled / without cache, tap and bake state and counters), a
  totals line at exit. Draw errors are logged and counted, never fatal. **Exit codes:** 0; 1 runtime (or a requested
  `--dump` not written); 2 command line; 3 test-abandon; 4 renderer init (EXE missing or without shaders); 5
  `--tap-file` unreadable or refused.
- **Stand-in results [C, 2026-11-11].** Tiny's ground-truth field through `--tap-file` and the camera block at camera v1
  (2554x1411) gives exactly terrainshot's pixel counts (terrain 2,152,064, water 1,451,630). One-off probe on Huge (not a
  PERFORMANCE.md series, no game running, machine not controlled): 1,749 camera blocks and 1,749 draws in 30 s at 60
  blocks/s, GPU per draw 0.73-1.66 ms (per-second means), CPU in draw() 0.18 ms, server private 689-711 MB, process
  video memory 513-559 MB (log `D:/c5-64bit-work/3200/w4/probe_huge/server.log`). Tests `shell/tests/test_terrain_scene.py`
  (59, every input check with a negative case asserting ackResult, log, counters and exit code).

## 14. Live terrain in the frame (issue 3206, epic 3200, 2026-11-11 15:00-16:50 EST, W5) [L]

Setup of every [L] here: test instance c5h-d, DX11 EXE (TimeDateStamp 0x546CD0A8), game DLL `i2-shell-test`
b92373aeb (SHA-256 638B5E21..., the Community Patch mod's DLL), D33 (`shell/tools/darkred.py` set via `shell/tests/tap_live.py
config --arm d33`, marker `viewmask.enabled` `clear=0x1`), composite DLL of branch team-3200-w5 (SHA-256
739CA1AB9C5ACC33D06DD75A087BE5648DB87C8A6DF265F6A8D01B6FCA7EF9AA, folder `D:/c5-64bit-work/3200/w5/live/dll/`) with
`tap=1 bake_tap=1 insert=tagged tag_rule=after tag_match=clear_bb blend=opaque`, `shell_server.exe --scene terrain --exe
<instance EXE> --fallback constant --constant-rgba 0xFFFF00FF --save-tap ...` on a hidden desktop, save copies
`C5H-3200-HUGE_0350` (huge, turn 350) and `C5H-3200-TINY` (turn 18), RTX 4080, 2554 x 1411 back buffer. Raw data:
`D:/c5-64bit-work/3200/w5/` (`huge1`, `huge2` with `views/`, `soak/`; `tiny1`; `huge_stock`, `tiny_stock`; `*_census`;
`pantrial`); 512-px evidence `shell/evidence/3200/w5_*`.

**The end-to-end path works [L].** Load -> the DLL's height-field tap (copy 132,120,704 B huge / 27,525,248 B Tiny, READY)
-> the server opens the section, checks the FNV-1a 64, reads it, writes ackResult 0, ackCopySeq, ackLoadSeq -> the DLL logs
`RELEASED ... ack from pid <server>, result 0, 536 ms after READY; section closed` (huge, 15:21:06) -> the server builds
the field (`field 128x84 plots (8192x5376 samples, wrap 1, water z 10.117) as 128x84 tiles of 1 plots in 1836.7 ms`;
Tiny 56 x 40 in 435.6 ms) -> the bake manifest is ACTIVE and every slot's caches open (`bake manifest seq 243 applied:
121 slots, 121 opened, 0 missing`; Tiny 51 of 51) -> one draw per camera block (state OK) -> the composite inserts the
server's frame after the scene clear in every map frame. Pictures: `w5_huge_<view>_pt_terrain_512.jpg` (D33
passthrough left, D33 + terrain right; tiles without a cache in magenta).

**Two integration defects found live and fixed in the server (`shell/server/shell_server.cpp`, tests in
`shell/tests/test_terrain_scene.py`):**
1. The server never wrote `ackCopySeq` (W2's protocol field, shell_shared.h step 3). The DLL accepts an ack only with
   `ackCopySeq == copySeq`, so the first live run (15:15:26 READY) ended in `tap: FAILED ACK_TIMEOUT (load 1 copy 1): no ack
   within 60000 ms; section closed` although the server had read the field 1.4 s after READY. Fixed: WriteTapAck writes it
   before ackLoadSeq (test `test_ack_carries_copy_seq`).
2. Every cache texture was "missing": the tap shares its copies in the EXE cache's own format **BC1_TYPELESS (70)**
   (terrain-rendering-inventory.md 5.2), and `CreateShaderResourceView(tex, nullptr)` fails on a typeless texture.
   `bake_reader.py` opened the same names without an error (it creates no view). Fixed: the view names the typed format
   (BC1_UNORM for BC1_TYPELESS, the EXE's own view record says BC1_UNORM; TypedViewFormat in the server); the log line
   now names the failing call and HRESULT; stand-in `--scene bakefake --fake-typeless 1` (test
   `test_cache_textures_typeless`). Whether the EXE samples t0 through an sRGB view is not known [I]: the colour results of
   terrain-surface.md 5 show no gamma-like bias at v1 (signed mean live - stock +0.6/+0.6/+0.4).
3. Added for a restarted server: protocol step 4 (requestSeq). A server that finds the tap RELEASED or FAILED
   ACK_TIMEOUT and has no field of the current load increments requestSeq once per copy; the DLL makes a new copy
   (`tap: copy 2 of load 1 started (... request 1 ...)`, live 15:21:05; tests `test_new_copy_requested_when_tap_gone`,
   `test_no_request_for_other_failures`). Before this, a server started after the 60-s ack window never got a field.

**DoD 4, the tap the server acknowledged against the 3004 dump [L, C].** `--save-tap` (new) wrote the payload the server
acknowledged: `hfbake compare acked_l1.c5hf huge_3004.c5hf --tol 1` exit 0, 26 of 44,040,192 samples differ, all by 1 u16
(max |d| 0.000784 world units), byte layer 0 differing; `--tol 0` exit 3 (26 over). Against W2's run-1 tap: 27 differ, all
by 1. The two copies of this session (copy 1, 15:15, and copy 2, 15:21, of the same load) are byte-identical. This is
P4's known non-bit-exactness (section 11, explanation [I]); no difference above 1.

**Server figures in the game (huge, D33, 400 fps class).** Per view (`terrain 1s` lines): load view 102 tiles drawn of
10,752 (78 without a cache), v1 104 (48), v2 42 (16), v3 42 (24), i.e. 24, 56, 26 and 18 cached tiles, the coverage W3
predicted for v2 and v3 exactly and v1 within 2 (58). GPU per draw 0.76-0.81 ms at ~100 tiles, 0.27-0.31 ms at 42 tiles;
CPU in draw() 0.43-0.58 ms. Server private bytes 1,267 MB after the huge field (stable over the 30-minute run), video
memory 856 MB after the build, 174 MB later (the driver demoted unused tile textures [I]). Composite at the same time:
comp_mean 0.24 ms, acq_mean 0.19 ms, gpu_copy_mean 0.36 ms, lat_mean 1.08 ms, **age_mean 1.57 ms** (texture age at the
insertion), srv_new 329 of 412 frames in one second (the rest re-used the previous server frame).

**30 minutes, 10 AI turns and pans (definition of done 5) [L].** 2026-11-11 15:27:01-15:57:03 on the huge save, turns
350-359 (`shell/evidence/3200/w5_soak.py`: turns_soak.py's turn driver redirected to c5h-d, then 365 posted arrow-key
pans of 0.5-2 s and 146 UI.LookAt jumps). Composite: 1,785 stats seconds, **532,951 frames, 5,976 missed insertions, all
`miss_nomatch`, all explained by the AI's leader screens** (`shell/tools/turns_explain.py`: 5,841 inside the default
window; the other 135 frames are one stats second, 15:29:29.6-30.6, the tail of Bismarck's screen of turn 355 answered
at 15:29:28, explained with `--post 3`: 5,976 of 5,976). 0 missed frames in the 25.5 minutes of pans after the turns. 0
stale seconds, cam_bad 0, cam always OK, no DISABLED, WARNING or EXCEPTION line. `timeouts` 14,468: frames whose
AcquireSync(0) found the server's texture busy and reused the previous frame (timeout_ms=0). Server over the same 1,801
seconds: **529,208 draws for 529,208 camera blocks**, 0 stale, 0 hidden, 0 draw errors, GPU per draw mean of the
per-second means 0.33 ms (max 2.68 ms), CPU in draw() 0.48 ms. Game private bytes 1,585 -> 1,709 MB over the 10 turns
(largest free block 1,600 -> 1,473 MB), server 1,267 MB and 665-671 handles throughout. No crash, no hang. Raw:
`D:/c5-64bit-work/3200/w5/huge2/soak/` (soak.json, turns.json, explain*.json).
*Added 2026-11-13 by verification 9038 (`terrain-surface-verification.md` 5), from the same raw log: frames over 100 ms
fall in 62 stats seconds, 58 of them in the AI-turn phase (15:27:01-15:31:33); the largest, 1,959.9 ms (15:31:27), and the
next six (1.7-1.8 s) are end-of-turn stalls of the EXE's main thread [I; no stock soak compared]. The 14,468 `timeouts`
are 2.7 % of the frames, spread over 1,287 of 1,785 seconds (median 3 per second): the server, drawing once per camera
block, holds the keyed mutex for its copy when the next game frame wants it, so those frames reuse the previous server
picture (one frame older) [I]: a second, small source of pan lag that issue 3022 would remove. The verifier's own
12-minute run: 4.0 % of frames, 0 missed insertions outside leader screens.*

**Pan-lag trial of the 3207 method [L, trial, not a series].** The EXE draws no hex highlight in D33 (0 magenta pixels in
every D33 highlight shot of this run; the Overlay system is off), so W7's method (camera-and-picking.md 10) runs in the
stock configuration: `--scene terrain --overlay-grid 1 --heightmap <huge ground truth> --grid-scale 0.75 --color constant
--constant-rgba 0x00000000 --water 0` (the terrain drawn per camera block, transparent, the grid's outlines on top with the
same camera), composite `insert=present blend=alpha`, zoom 17, `stock_acc.py pan` through
`shell/evidence/3200/w5_pan_3207.py`, `pan_offset.py`. Six mid-pan frames (16:08-16:10): screen speed 1,470-1,990 px/s,
offset 8.2-24.4 px, **effective camera age 4.1-16.3 ms** (median 12.9 ms; RIGHT 4.1, 16.3, 6.4; LEFT 14.1, 11.6, 13.7),
static offset not subtracted. Inside the 10-22 ms band of the grid scene at 60 Hz; the series is 3207's.

**Two limits found.** (1) UI.LookAt to the same plot does not reproduce the camera across sessions: the view matrices of
the ground-truth runs, this D33 run and this stock run differ by up to 0.076 (largest element), 0 only for the load view
(no camera move). Pixel comparisons across sessions carry this as a 1-2 px misregistration. *(2026-11-13, issue 3310: at the cameras of renderer-in-server-design.md 4.10, view-matrix differences up to 0.06 moved ground points by at most 0.04-0.63 px between launches, measured by projecting plot centres with each launch's camera; the 1-2 px here is this run's estimate, not a general bound.)* (2) `insert=present`
comparisons in stock need the terrain transparent; `--color constant` with alpha 0 does give alpha 0 (test
`test_overlay_grid_over_transparent_terrain`).

## 15. Frame rate, memory and pan lag with the server's terrain (issue 3207, old pins) [L, grade A where stated]

**Old pins** (MC decision 2026-11-11 15:28): DLL i2-shell-test b92373aeb (SHA-256 638B5E21...83B4, deps/i2-shell-test.lock)
in `MODS/(1) Community Patch/`, not the current i0-ship pin; do not compare with numbers on the new pins. Measured
2026-11-12 20:43-22:57 EST on the workstation (RTX 4080, window 2554 x 1411), instance c5h-d, save copy
**C5H-3200-HUGE_0350** (huge, turn 350), statistics logging as provisioned on c5h-d. Builds: composite DLL
`D:/c5-64bit-work/3200/w5/live/dll/shell_composite.dll` (SHA-256 739CA1AB9C5ACC33..., team-3200-w5 build of 2026-11-11
16:53), server `D:/c5-64bit-work/3200/w5/shell-build/bin/shell_server.exe` (SHA-256 559BA487127CDB4F..., same build).
Quiet-machine lock held per block (`quietlock.py run --take`, at most 30 min per hold, 10 min between holds; the main
checkout's queue read before each take: empty every time). Raw: `D:/c5-64bit-work/3200/w8/` (huge/relaunch.jsonl,
huge/server_r*/, huge_inproc/, huge_pan/, b1-b5.log with each release's disturbance summary); tables
`shell/evidence/3200/w8_series_3207.json` from `shell/evidence/3200/w8_tables_3207.py`.

Arms: **stock** = config.ini without the D33 set, composite loaded at `mode=passthrough` (it only measures), no server;
**D33 + terrain (d33t)** = D33 set (`tap_live.py config --arm d33`, viewmask marker `clear=0x1` present), composite
`mode=composite insert=tagged tag_rule=after tag_match=clear_bb tap=1 bake_tap=1`, `shell_server.exe --scene terrain
--fallback constant --constant-rgba 0xFFFF00FF` on a hidden desktop; **D33 passthrough (d33pt)** = the d33t process with
`mode=passthrough,camera=0` (camera block stopped, the server goes HIDDEN and draws nothing). View: `UI.LookAt` plot
(100, 30) (huge ground-truth camera v1's plot; zoom as loaded), no camera move during a window.

Holds and machine load (each release's disturbance summary): b1 20:43:57-20:49:22 (stock r0; then the d33t launch failed
at a missing import, fixed) total CPU mean 27.8 %, max 60.5 %; b2 20:59:35-21:25:20 (the take waited 20:59-21:00:26 for
a heavy job of owner 9033, provision/testbed unit tests started 20:55:38, inside the window) mean 25.2 %, max 52.2 %,
busy others: chrome.exe x10 (peak 107 % of one CPU), tvnviewer.exe (58 %), python.exe x14 (172 %, mostly the harness);
b3 21:35:43-21:59:08 mean 19.7 %, max 44.6 %, nothing else busy; b4 22:09:28-22:32:06 mean 25.3 %, max 50.8 %,
chrome.exe x5 (60 %); b5 22:42:26-22:49:00 mean 25.5 %, max 46.0 %, chrome.exe x2 (137 %), Discord.exe (21 %). The game
itself is up to ~680 % of one CPU at load. Free commit 40.0-45.2 GB throughout.

### 15.1 Frame rate and frame cost, stock against D33 + terrain: 12 launches [L, grade A]

`shell/evidence/3200/w5_series_3207.py relaunch --arms stock,d33t --rounds 6 --window 60 --settle 20` (W5's script;
W8 added `--round-from/--round-to/--skip/--max-launches` so a 30-min hold runs part of the rotation, and the missing
`shell/tests` import path): one launch per arm and round, order rotated per round, front end prepared before every
launch, in game -> 20 s -> LookAt -> 10 s -> memory -> one 60-s window of the composite's per-second stats -> harness
stop (no turn ended, no autosave). Launches 20:43-22:14 in four holds.

| Arm (6 launches each) | Frame time mean (ms): mean, sd, min-max, 95 % CI | fps | p99 (max of the window's per-second p99) | Missed insertions | Total CPU / game CPU (% of machine) |
|---|---|---|---|---|---|
| stock | 5.384, sd 0.172, 5.200-5.675, [5.203, 5.565] | 186.4 (sd 5.8) | 8.86 (sd 1.62) | - | 33.2 (sd 6.7) / 18.1 (sd 0.2) |
| D33 + terrain | 4.323, sd 0.037, 4.286-4.376, [4.284, 4.362] | 231.8 (sd 2.0) | 7.12 (sd 0.68) | 0 in all 6 windows | 27.6 (sd 2.4) / 12.8 (sd 0.3) |
| **d33t - stock** | **-1.061 ms (-19.7 %), 95 % CI [-1.246, -0.876], Welch df 5.5; detectable 0.245 ms** | +45.4 fps [+39.2, +51.6] | -1.73 [-3.48, +0.02] | | -5.5 [-12.7, +1.6] / **-5.28 [-5.63, -4.93]** |

Per launch (round, arm, ft_mean): 0 stock 5.420, 0 d33t 4.376, 1 d33t 4.351, 1 stock 5.675, 2 stock 5.432, 2 d33t
4.333, 3 d33t 4.286, 3 stock 5.351, 4 stock 5.200, 4 d33t 4.286, 5 d33t 4.305, 5 stock 5.224.
*Verification 9038, 2026-11-13: recomputed from the raw composite log with own code, -1.066 ms [-1.250, -0.882] (equal
within the window edges). Stock round 0 ran at 44.3 % total CPU (others 24-38 %) and its d33t partner 16 min later after
a failed launch; the stock arm's frame time follows the load (5.42-5.68 ms at 33-44 %, 5.20-5.35 ms at 27-28 %). Without
stock round 0 the difference is -1.05 ms, without rounds 0 and 1 -0.98 ms: the sign and grade stand, the size is good to
about 0.1 ms.*
**Server GPU time per frame** (d33t, the server's `terrain 1s:` gpu_ms over the window's seconds, one draw per camera
block): **0.775 ms** (sd 0.007, 0.767-0.785, n 6) at ~232 draws per second; 104 tiles drawn, 46 of them without a cache
(fallback magenta), 135 cache slots open, 0 missing. Composite CPU on the presenting thread in d33t (`comp_mean`):
0.54-0.62 ms per frame (stats lines 21:58:58-21:59:06); the bake tap's own cost 0.067-0.071 ms per Present (its
1000-Present lines). Free commit 42.0-45.2 GB throughout.

**Why D33 + terrain is faster than stock:** the D33 set switches off the EXE's own terrain, water, overlay and other
systems (disable-systems-and-masks.md), so the EXE's frame shrinks by more than the composite adds (copy + draw of the
server texture, ~0.55 ms of composite CPU) [I from the arms; no profile taken]. The game's CPU share falls by 5.3 % of
the machine (resolved), i.e. the EXE does less work per second while making 24 % more frames. Definition of done 6
("not slower than stock at the same views"): **met at this view, grade A** (at camera v1's plot, huge save; the other
ground-truth cameras and the Tiny save were not run).

### 15.2 D33 passthrough against D33 + terrain, same process [L]

`shell/evidence/3200/w8_inproc_3207.py` (one D33 launch with the server, in game 22:17:07, LookAt (100, 30)), then
`shell/tools/ab_frames.py --rounds 6 --settle 10 --window 60 --arm d33pt=mode=passthrough,camera=0 --arm
d33t=mode=composite,camera=1`, windows 22:17:47-22:31:00, arm order alternated per round. Free commit 44.8 -> 43.7 GB.

| Arm (6 windows) | Frame time mean (ms) | fps | p99 (median of per-second p99) | Composite CPU / frame | AcquireSync / frame | GPU copy / draw (ms) | Latency | Server GPU ms / draw | Total / game CPU |
|---|---|---|---|---|---|---|---|---|---|
| d33pt | 3.530, sd 0.020, 3.518-3.571, [3.508, 3.551] | 283.8 | 4.82 | - | - | - | - | none (HIDDEN) | 28.3 / 15.0 |
| d33t | 4.199, sd 0.036, 4.150-4.236, [4.162, 4.237] | 238.7 | 5.66 | 0.581 | 0.52-0.54 | 0.48 / 0.10 | 2.11 ms | 0.776 (sd 0.007) | 29.6 / 12.9 |
| **d33t - d33pt** | **+0.670 ms (+19 %), 95 % CI [+0.630, +0.710], df 7.9; detectable 0.054 ms** | -45.1 [-47.5, -42.8] | +0.84 [+0.66, +1.01] | | | | | | +1.3 [-1.3, +4.0] / -2.1 [-2.4, -1.8] |

Grade A (6 interleaved windows per arm, lock held, load recorded). Per window (round, arm, ft_mean): 0 pt 3.571, 0 t
4.235, 1 t 4.150, 1 pt 3.523, 2 pt 3.521, 2 t 4.236, 3 t 4.220, 3 pt 3.518, 4 pt 3.525, 4 t 4.174, 5 t 4.181, 5 pt
3.520; missed insertions 0 in every window. **Why it moved:** the terrain server draws once per camera block, so
**every** game frame brings a new server frame: the composite pays the keyed-mutex AcquireSync (0.52-0.54 ms per frame)
and the copy (GPU 0.48 ms) on each frame, where the grid scene at 60 Hz paid it on 60 of 260 frames (section 9.2:
+0.108 ms per frame). `comp_mean` 0.58 ms is almost all of the +0.67 ms; the rest is the bake tap's scan (~0.07 ms per
Present). The game's CPU share falls because it makes fewer frames. The lever is the one named in 9.2: a shared fence or
a texture ring instead of the keyed mutex, or capping the server to fewer draws than the game's frames [I]. The total
against stock is still -1.06 ms (15.1): D33 removes more from the EXE's frame than the composite adds.

### 15.3 Memory after load [L]

From the same launches (`tools/harness/memory.sample` 10 s after the LookAt; server `mem periodic` line):

| Arm (6 launches) | EXE private MB | EXE largest free block MB | largest free below 2 GB MB | Server private MB | Server video memory (local) MB |
|---|---|---|---|---|---|
| stock | 2039.0 (sd 14.4, 2025.8-2066.5) | 1200.6 (sd 28.9) | 5.97 (sd 1.80) | - | - |
| D33 + terrain | 1622.5 (sd 3.9, 1615.8-1625.7) | 1594.9 (sd 21.5) | 5.46 (sd 2.59) | 1142.6 (sd 7.0) | 873.2 (sd 0.0) |
| **d33t - stock** | **-416.6 [-432.2, -400.9]** | **+394.3 [+361.1, +427.6]** | | | |

D33 passthrough (one process, not a relaunch arm: the in-process launch above, sampled after the last d33pt window,
22:31:42): EXE private 1632.5 MB, largest free block 1602.3 MB (in d33t in the same process after load 1624.4 MB and
1602.3 MB): the EXE side of the composite and the tap adds nothing measurable after the tap's release [L, one sample per
arm]. Server in that process: private 1147.8 MB in both arms; **video memory 873.2 MB while drawing, 69.3 MB while
HIDDEN** (d33pt) [L, one sample]. Below 2 GB the EXE has 1.5-7.8 MB largest free block in every arm (the huge save fills
the low 2 GB; the free space is above 2 GB, large-address-aware EXE).
The tap's transient section was released after the server's ack in all six d33t launches (composite log `tap: RELEASED
load 3 copy 1: ack from pid ..., result 0`, 273-519 ms after READY; 132,186,112-byte section `Local\VPShellTap.<pid>.3.1`
closed). Definition of done 7: **met** (numbers above; the EXE keeps ~0.4 GB more address space in D33 + terrain than
stock, the server carries 1.14 GB private and 0.87 GB video memory instead).

### 15.4 Pan lag with the terrain scene's pacing [L]

`shell/evidence/3200/w8_pan_3207.py` (one launch 22:42, in game 22:45:24; stock configuration because the EXE draws its
hex highlight only there; `--scene terrain --overlay-grid 1 --heightmap <huge ground truth> --grid-scale 0.75 --color
constant --constant-rgba 0x00000000 --water 0`, composite `insert=present blend=alpha`; W5's trial method, section 14).
Per pan: `stock_acc.py zoomto` plot (100, 30), highlight on the five plots around it, key held 1,500 ms, one back-buffer
shot 0.35 s after the key (mid-pan), `pan_offset.py` (centroid offset highlight -> grid per hex, median of 5 hexes);
two static frames first (hold 300 ms, shot 1.5 s after the key, camera at rest). 6 x RIGHT + 6 x LEFT = **12 mid-pan
frames**, all 5 hexes found in each, camera `OK` throughout.

**Deviation:** `zoomto` overshot to **zoom 18.26** (wheel tick 16.26 -> 18.26) and every pan ran there, not at 17; screen
speed at the shot (camera read every ~4 ms, +-60 ms window) **1,518-1,847 px/s** (mean 1,677), a little under W7's
~1,900 px/s. The age is offset / speed, so the zoom changes the pixels, not the milliseconds [I].

| 12 mid-pan frames | mean | sd | median | min-max | 95 % CI |
|---|---|---|---|---|---|
| median offset (px) | 10.13 | 4.77 | 9.36 | 4.0-19.9 | [7.1, 13.2] |
| **effective camera age, raw (ms)** = offset / speed | **6.10** | 3.05 | **5.66** | **2.6-13.1** | [4.2, 8.0] |
| age with the static offset (7.8 px, median of the two rest frames 6.4 and 9.2 px) subtracted (ms) | 1.88 | 2.50 | 0.94 | 0.0-7.9 | [0.3, 3.5] |

Per frame (pan, speed px/s, offset px, raw age ms): R1 1834 7.40 4.0; L1 1583 12.95 8.2; R2 1751 5.18 3.0; L2 1713
11.35 6.6; R3 1780 7.67 4.3; L3 1614 8.77 5.4; R4 1547 4.00 2.6; L4 1518 19.85 13.1; R5 1692 9.95 5.9; L5 1540 11.42
7.4; R6 1708 5.87 3.4; L6 1847 17.16 9.3. LEFT pans lag more than RIGHT (raw 8.3 vs 3.9 ms mean) [L; cause not
established: the static offset is direction-dependent too, 6.4 / 9.2 px]. Game 82-152 fps during the pans (the shots
slow it); server 33 draws per second at the last stats second with 293 tiles (zoomed out), GPU 2.5 ms per draw.

*Reanalysed 2026-11-13 by verification 9038 (`terrain-surface-verification.md` 7): the "raw age" uses the LENGTH of the
median offset, and at rest the grid already sits 6-9 px (city hex 43 px) off the highlight, so it is mostly the static
error. With the offset vectors, each hex's rest offset (static frame of the same key, same screen region) subtracted and
the component along the pan taken, the age is -2.4 ms (RIGHT) and +0.65 ms (LEFT), all 12: mean -0.87 ms, 95 % CI
[-2.35, +0.60]: below the method's resolution (one game frame 6.6-12 ms at these fps). The LEFT/RIGHT difference below is
the static offset vector adding to or subtracting from the motion. The 6.1 ms is an upper bound, not the lag; the
definition of done holds a fortiori.*
**Definition of done 8: met** [L]: every one of the 12 frames is at or below 13.1 ms, the median 5.7 ms raw, against
3000's 10-22 ms (grid scene at 60 Hz) and W5's trial 4.1-16.3 ms. **What keeps it there:** the terrain scene draws once
per camera block (no fixed rate; polls the block every 0.5 ms, section 13 and camera-and-picking.md 10), so the
"up to one server period" term of 3000 (16.7 ms) is gone; what remains is the draw (~1-2.5 ms GPU), the composite's
pick-up at the next frame, and up to one game frame. **What would cut it:** reprojection in the shell (decision D58 2,
next epic) to the camera of the frame being drawn; a server already at the game's frame rate is what this pacing is.
Not done: the 1,900 px/s / zoom 17 condition exactly (zoom overshoot), and the static offset is not understood (it is the
same order as in W7's run over land).

### 15.5 Not run in this window

Tiny save (series item 4) and the clean-plot colour mask at huge v1 (item 5, MC decision D67): not run, the window was
used up by items 1-3 (the 10-minute gap between 30-minute holds costs ~30 min of a 150-min window). The colour item
stays with issue 3019.

### 15.6 Repeated on the new pin bbfacca1a (issue 3021, 2026-11-13) [L, grade B: holds disturbed]

**Pin:** test DLL `i2-shell-test-bbfacca1` 5412d1ecf = i0-ship bbfacca1a + merge of i0-view-mask 48d581df2 + b92373aeb
(cherry-pick), SHA-256 FF648358...BDB7, "Release-5.4.8-55-g5412d1ecf5 Clean" (`tracker/issues/3021-*.md`); composite
DLL and server built from this repository 2026-11-13 04:21 (composite SHA-256 3c9d234d...5c7d, server 08d9a7f2...a070,
own section `Local\VPShell3021`). Same instance (c5h-d), save copy `C5H-3200-HUGE_0350`, view plot (100, 30), arms and
script as 15.1 (copy `shell/evidence/3021/series3021.py`: only the server's section name differs), 6 rounds x 2 arms,
04:23-06:03 EST in three holds (`--who 4000` / `4000-3021`, each taken with `--overlap` because another owner's game ran
on c5h-b the whole time: DISTURBED; hold totals CPU mean 20.2 % in holds 2 and 3). Two differences from 15.1: **D33 now
keeps StrategicView on** (bug 3010, config mask 0xFF040663), and the composite carries the 3014-3018 fixes (default
`timeout_ms` 0 path unchanged). Raw: `D:/c5-64bit-work/4000/3021/huge/`; per launch `shell/evidence/3021/relaunch.jsonl`,
summary `relaunch_summary.json`. Guard self-test ok and start-up watch ok in all 12 launches; every stop rc 0; 0 missed
insertions.

| Arm (6 launches) | Frame time mean ms: mean, sd, min-max | fps | game CPU % of machine | EXE private MB | largest free MB |
|---|---|---|---|---|---|
| stock | 5.097, sd 0.199, 4.941-5.472 | 196.9 | 18.1 (sd 0.7) | 2103.4 (sd 4.7) | 1116.3 (sd 30.3) |
| D33 + terrain | 3.605, sd 0.129, 3.471-3.829 | 279.2 | 13.8 (sd 0.3) | 1687.1 (sd 12.2) | 1514.5 (sd 12.5) |
| **d33t - stock** | **-1.491 ms (-29 %), 95 % CI [-1.714, -1.269], Welch df 8.6; detectable 0.30 ms** | +82.2 [+70.6, +93.8] | -4.3 | **-416.3** | **+398.2** |

Server (d33t): private 1,139.7-1,163.6 MB, video memory 873.0-873.1 MB. Per launch (round, arm, ft_mean): 0 stock 5.472,
0 d33t 3.513, 1 d33t 3.471, 1 stock 5.157, 2 stock 4.941, 2 d33t 3.540, 3 d33t 3.643, 3 stock 5.043, 4 stock 4.976,
4 d33t 3.638, 5 d33t 3.829, 5 stock 4.992. One d33t window (round 5) had one second with a 1.98 s frame (p99 column of
that launch), not repeated. **Disturbance:** another team-4000 worker's x86 runs overlapped hold 2 (rounds 2-3) for about
10 min (same owner name then, so the take did not wait); rounds 2-3 are not slower than the others (total CPU 23-30 %
against 39-43 % in round 0-1); without round 2 the difference is -1.509, without round 0 -1.398, without 0 and 2 -1.397 ms.

**Against 15.1 (old pin, b92373aeb):** memory is unchanged (-416.3 against -416.6 MB private, +398 against +394 MB largest
free block). The stock arm is 0.29 ms faster (5.10 against 5.38; load-dependent, 15.1's note), the D33 + terrain arm
**0.72 ms faster (3.61 against 4.32)**, so the gain grows from -1.06 to -1.49 ms. Why the d33t arm moved is not
established [I]: the arm changed in three ways at once (the DLL's upstream batch bbfacca1a, StrategicView on in D33, the
composite build), and the series was not designed to separate them; a d33t-only A/B of the two DLLs in one session is
needed to attribute it. *(Done 2026-11-13, 15.7: the DLL accounts for about 0.13 ms of the 0.72 ms; the rest is
StrategicView on and/or the composite build, not separated.)* Not repeated here: 15.2 (in-process passthrough) and 15.4 (pan lag); c5h-e not moved (claimed by
another owner; moved 2026-11-13 09:25 to the i2-white-mask-bbfacca1 DLL, 15.7).

### 15.7 Which part of 15.6's faster D33 + terrain arm is the DLL: old against new test DLL (issue 3021, 2026-11-13) [L, grade B: holds disturbed]

**Question.** Between 15.1 (old pin) and 15.6 (new pin) the D33 + terrain arm got 0.72 ms faster (4.32 -> 3.61 ms) while
three things changed at once: the test DLL (b92373aeb on i0-ship ccfd6dd4d -> 5412d1ecf on bbfacca1a, upstream fix
batch 1), StrategicView kept on in D33 (bug 3010, mask 0xFF040663), and the composite/server build. This A/B holds the
composite, the server and the configuration fixed and switches only the DLL.

**Why not "i2-shell-test against i2-white-mask"** (the brief's first wording): the two commits that make i2-white-mask-bbfacca1
(179f5cd22, 9acd8d7a1) touch only `ViewMaskSync.cpp/.h`, and their code runs only when the viewmask marker carries
`whitemask=1|2` [C: `git diff 5412d1ecf 9acd8d7a1` in the fork]. Under the D33 marker (`clear=0x1`) the two DLLs run the
same code, so that A/B is a null test; with `whitemask=2` it measures the white mask, not 15.6's shift. The A/B that
attributes the shift is old DLL against new DLL.

**Set-up.** Instance **c5h-e** (`D:/c5-64bit-work/instances`), save `C5H-VP8P-HUGE_0350` (the instance's own copy, byte
for byte `C5H-3200-HUGE_0350`, SHA-256 c499d3c6...), view plot (100, 30), arm d33t of 15.1 in both arms (D33 config with
StrategicView on, marker `clear=0x1`, composite `mode=composite insert=tagged tag_rule=after tag_match=clear_bb tap=1
bake_tap=1`, `shell_server.exe --scene terrain --fallback constant`), composite DLL **3c9d234d...5c7d** and server
**08d9a7f2...a070** (the same files as 15.6; own section `Local\VPShell3021e`). Arms: **oldpin** = i2-shell-test
b92373aeb `D:/c5-64bit-work/3000/dlls/i2-shell-test-b92373a/` SHA-256 638B5E21...83B4 (a labelled comparison arm, old
pin); **newpin** = i2-shell-test-bbfacca1 5412d1ecf `D:/c5-64bit-work/4000/3021/i2-shell-test-bbfacca1/` SHA-256
FF648358...BDB7. The DLL is switched before every launch with `provision.py set-dll` and checked by hash. Script
`evidence/4000-3021/series3021e.py` (15.6's script with DLL arms), 7 rounds x 2 arms, arm order alternated per round,
same per-launch steps as 15.1 (in game -> 20 s -> LookAt -> 10 s -> memory -> one 60-s window -> harness stop, no turn
ended). Workstation (RTX 4080), 2026-11-13 09:29-10:41 EST in three holds (`--who 4000-3021`, all taken with `--overlap`:
DISTURBED). Free commit 33.7-40.9 GB. Start-up watch ok and stop rc 0 in all 14 launches; 0 missed insertions.

Holds and load (release summaries, `evidence/4000-3021/hold*-disturbance.txt`): hold 1 09:29-09:57, total CPU mean 26.6 %
(max 77.4 %): three other games (c5h-a, c5h-c, c5h-d) ran until ~09:37, so **round 0's oldpin launch ran at 71.9 %**
total CPU (5.147 ms); hold 2 09:57-10:21, mean 16.0 % (three builds of other owners began in the 8 s between holds 1
and 2); hold 3 10:21-10:41, mean 19.5 % (one functional chain of 3300-w6). **Rule stated before the numbers of holds 2-3**
(issue 3021 log, 09:58): a launch above 35 % total CPU is disturbed; the primary result uses the rounds where both arms
are at or below it, a seventh round replaces round 0. Primary = rounds 1-6 (window CPU 19.6-31.2 %).

| Arm (rounds 1-6) | Frame time mean ms: mean, sd, min-max, 95 % CI | fps | p99 (max per window) | game CPU % | EXE private MB | largest free MB | server GPU ms/draw |
|---|---|---|---|---|---|---|---|
| oldpin (638B5E21) | 3.862, sd 0.104, 3.766-4.042, [3.753, 3.972] | 259.6 (sd 6.9) | 6.13 | 13.75 | 1618.5 | 1580.4 | 1.78 (1.02-2.08) |
| newpin (FF648358) | 3.735, sd 0.087, 3.570-3.824, [3.643, 3.826] | 268.4 (sd 6.4) | 6.19 | 14.05 | 1620.1 | 1589.8 | 2.06 (1.99-2.10) |
| **newpin - oldpin** | **-0.128 ms (-3.3 %), 95 % CI [-0.253, -0.002], Welch df 9.7; detectable 0.17 ms**; paired per round -0.128 [-0.235, -0.020], detectable 0.14 | +8.8 [+0.1, +17.5] | | +0.31 [-0.12, +0.73] | +1.6 [-13.7, +16.9] | | |

All 7 rounds (round 0's 71.9 % launch included): -0.297 ms [-0.761, +0.168], oldpin sd 0.495: the load, not the DLL.
Per launch (round, arm, ft_mean, total CPU %): 0 old 5.147 71.9; 0 new 3.836 19.3; 1 new 3.729 20.1; 1 old 3.916 19.6;
2 old 3.816 19.8; 2 new 3.747 21.9; 3 new 3.762 21.7; 3 old 3.774 21.5; 4 old 4.042 21.3; 4 new 3.776 20.8; 5 new 3.570
31.2; 5 old 3.766 26.5; 6 old 3.860 21.9; 6 new 3.824 21.5.

**Answer.** The DLL change (i0-ship ccfd6dd4d -> bbfacca1a with the view-mask merge rebuilt on it) makes the D33 +
terrain frame about **0.13 ms faster** (CI 0.00-0.25 ms) at this view [L]; memory is the same (EXE private +1.6 MB, n.s.).
That is about a fifth of the 0.72 ms by which 15.6's d33t arm beat 15.1's; **the remaining ~0.6 ms comes from StrategicView
on in D33 and/or the composite and server build** (15.1: composite 739CA1AB, server 559BA487 of 2026-11-11; 15.6/15.7:
3c9d234d / 08d9a7f2 of 2026-11-13) and from day-to-day differences between sessions [I: not separated; a d33t A/B of
the two composite/server builds, or of the D33 mask with and without StrategicView, on one DLL would do it]. Why the new
DLL is faster per frame is not established (no profile; the upstream batch changes game code, and the game thread's
per-frame work includes DLL calls) [I]. The newpin arm here (3.735 ms on c5h-e) is within 0.13 ms of 15.6's d33t
(3.605 ms on c5h-d) [L, across sessions and instances].

Side observation [L]: the server's GPU time per terrain draw is 1.8-2.1 ms in both arms here (15.6 1.1-2.0 ms), against
0.775 ms in 15.1 with the older server build; one oldpin launch (round 4) drew at 1.02 ms. Not investigated; it does not
change the A/B (same server in both arms). *Answered 2026-11-13 by issue 3307 (renderer-in-server-design.md 4.9): not a
build regression - 15.1's shell_server.exe 559BA487 and the 3300 branch's B8634672 both draw at 0.825 ms on this arm in
one quiet game (huge t350, 106 tiles), and server.exe's renderer at 0.73-0.80 ms; 1.7 ms was seen again only with other
teams' games on the GPU (3307's dry runs), so these holds' 1.8-2.1 ms are the GPU shared with other games [I].*

Raw: `D:/c5-64bit-work/4000/3021/huge-e/` (relaunch.jsonl, server_r*/); per launch and statistics
`evidence/4000-3021/relaunch.jsonl`, `ab_summary.json` (from `analyze_e.py`, which uses `shell/tools/ab_frames.py`'s
summary and Welch functions). c5h-e ends on i2-white-mask-bbfacca1 (2E433216..., issue 3021).

## 16. The game's MSAA (`MSAASamples` > 1) on the product path (ticket 0804, 2026-11-26)

Beta 4 player report (relayed by the owner 2026-11-26): with `MSAASamples = 8` in `GraphicsSettingsDX11.ini` the whole
map is grey and the game ends after about 10 s; `MSAASamples = 1` works. Every frame measured before this ticket was
single-sampled (insertion-point-and-frame-structure.md, the swap chain row); trees.md 11.5 records that stock with MSAA
draws its scene straight into a multisampled swap-chain back buffer (RTV `TEXTURE2DMS`).

### 16.1 What the composite did with a multisampled target (code read 2026-11-26 at main 8d54fa230) [C]

- The adopted swap chain's sample count is read and logged (`adopted swap chain ... samples N`, `back buffer resource
  ... samples N`); the composite's own back-buffer RTV is made `TEXTURE2DMS` when N > 1 (`GetBbRtv`); the `.shot` dump
  resolves first. Nothing else in `shell/` reads a sample count except the taps' refusals of their own sources
  (overlay, shadow, bake, fow masks: single-sample only, independent of the back buffer).
- The insertion's colour draw (`DrawSourceOn`, a full-screen triangle) goes into the N-sampled RTV as is; every sample of
  a pixel gets the same colour.
- **The depth write refused every multisampled scene depth**: `LkDsvUsable` wanted `D3D11_DSV_DIMENSION_TEXTURE2D` and
  sample count 1 and logged `lockstep: depth NOT written: the scene-clear DSV ... is multisampled (depth N, target N)` (at
  most 5 times); the frame then counts `depth_refused` and the server's world is drawn without its depth.

### 16.2 The stand-in with `test_host.exe --msaa N` (2026-11-26 12:33, shell build of main 8d54fa230) [L stand-in]

`shell/tests/test_msaa.py` (lockstep_server `--region 0,0,580,720 --depth-value 0.5`, the host's units list after the
insertion; `test_lockstep.py`'s depth case with `--msaa N`). On the unchanged composite: N = 1 passes; N = 2, 4, 8 fail
with `depth_refused` = every frame (e.g. 272 of 272 lockstep frames in a second at N = 8) and the host's yellow quad
(z 0.8) drawn over the server's depth 0.5 inside the region. The server's colour IS drawn at N = 8 (pixel (100, 100):
(6, 8, 52), the server's frame colour; at N = 1 (6, 8, 69)): **on the stand-in the colour reaches a multisampled back
buffer; the missing depth alone does not make the world grey there.**

**The depth fix (branch task-0804-msaa, 2026-11-26).** `LkDsvUsable` now accepts a `TEXTURE2DMS` view whose texture has
the target's sample count (and still refuses a read-only view, another size, another sample count than the target's,
or a view dimension that does not match the texture's sample count); the depth pass is unchanged (one `SV_Depth` per
pixel, which D3D11 writes to every covered sample). The `depth target` line now names the sample count. Stand-in
2026-11-26 12:57, shell build of the branch: `test_msaa.py` 5 passed (N = 1, 2, 4, 8 with the server's depth in the
host's N-sampled D24S8, and depth_write=0 at N = 8) [L stand-in]. Stock's look kept: the EXE's own later draws (units,
cities, UI) keep their MSAA; the server's world is one colour per pixel in every sample [C]. *Corrected 2026-11-30
(ticket 0809, 16.15): since 0809 the server draws its world at the scene's sample count and resolves it before
publishing, so the inserted colour is anti-aliased at its edges (was: "the server draws single-sampled, as it does at
N = 1").*

### 16.3 Live on the workstation: the beta 4 installer layout at MSAASamples = 8 (2026-11-26 13:09-13:31) [L]

Instance c5h-new-b (EXE build 26577625, VP 5.4.8 mods form, player DLL VP 5.4.8's own), the 0.1b4h1 installer
(`VP64-Patch-0.1b4h1-std-only-for-VP5.4.8.exe`, SHA-256 99a406bd...) laid by `shell/evidence/0804/drv_0804.sh install`,
the copy's `GraphicsSettingsDX11.ini` (SHA-256 f1d9cf01...) set to `MSAASamples = 8`, windowed 2560x1440 (back buffer
2554x1411), Tiny save C5H-0167-TINY_0008, RTX 4080 (16 GB), the frame cap's 30 fps. Arm `A8-b4h1` (`arm_0804.sh`, 120 s
watched after about 6 min at the load screen and in game):
- The swap chain is 8-sampled: `adopted swap chain ... samples 8`, `back buffer resource ... samples 8`.
- The frame's lists are those of a single-sampled frame (the composite's trace at 13:21:56: 38 lists, the scene clear
  `clear_bb|clear_dsv|bind_bb_dsv` is list #20 and the insertion fires after it); `ins_checked` = frames, `missed_ins` 0,
  lockstep exact every frame (33,168 exact, 2 none over the session).
- **Only the depth write fails**: `lockstep: depth NOT written: the scene-clear DSV ... is view dimension 5 mip <garbage>`
  (5 = `TEXTURE2DMS`; the mip printed is the union's other member), `depth_refused` = every frame.
- **Not reproduced: the world is drawn (not grey) and the game ran to the stop** (Visual Checks vc-20261126-132315-workstation-2cbe,
  a diagnostic picture of the installer layout); no LOUD line of the server, render.log or vpproxy.log; server.log ends
  with the stop's `the engine is gone`.
- Arm `A8P-b4h1` (13:33-13:43, same layout and save, 300 s of key pans and wheel-ins in game; the wheel-outs failed, 16.8): the same; no grey, no
  end, `depth_refused` every frame, lockstep exact (11,692 exact, 2 none).
- So on this machine MSAA 8 costs only the depth write (the EXE's later draws are not hidden by the server's terrain
  where they should be); the player's grey world and end after about 10 s are not explained by anything the composite
  does with a multisampled target [L for this GPU and setting; the player's case is open: the MC asked the reporter for
  the report folder, the GPU and the display mode on 2026-11-26 (#17634)]. The harness cannot run exclusive full screen
  (`launch.check_launchable` refuses `FullScreen = 1`), so that setting is not covered by any arm here.

### 16.4 Test machines with fix 1 at MSAASamples = 8 (2026-11-26 13:51-13:57) [L]

`shell/evidence/0804/msaa_job_0804.py` (product_path.py with `MSAASamples = 8` and the window size written after
product_path's SHA-256 backup; its restore put the file back by hash, `restore ok`), the branch's VP 5.5 build (server
72eb3551..., proxy ac86b69c..., composite da57668e...), instance tb1-55, the copy of VP55-HUGE_0350-B, 3 AI turns:

| Job | Host, GPU | Back buffer (window clamped to the screen) | Result |
|---|---|---|---|
| 20261126-135100-9fe7 | laptop, Quadro P3000 (6 GB) renders, Intel HD 630 drives the panel | 1530x835, 8 samples | in game 164 s, 3 turns, server alive at the end, world drawn; `depth target ... 8 samples is written`, depth every frame, `depth_refused` 0 |
| 20261126-135152-d21e | oldpc, RTX 2080 (8 GB) | 1914x1051, 8 samples | the same (165 s, 3 turns) |

Both jobs exit 5 for LOUD lines that have nothing to do with MSAA (server.log: issue 0314's unit identity lines; the
composite: the load's `held_skip` lines). The end pictures have a tech popup over the map (D114), so they are
diagnostics (Visual Checks vc-20261126-135657-laptop-98e8, vc-20261126-135726-oldpc-81c3, amended to info). So **fix 1
works live on two GPUs and none of the four 8x arms (16.3 and these) shows the grey world or the end** [L].
ASan (shell build `asan`, the same day): `test_msaa.py` + `test_lockstep.py -k "depth or ring_handover"` 11 passed, no
ASan report [L stand-in]. Open: the reporter's case (GPU, display mode, report folder); exclusive full screen is not
armable with the harness.

### 16.5 The root cause: with AllowLeaderAA = 1 the EXE draws an MSAA scene into its own target (the reporter's logs, 2026-11-26) [C logs; L see 16.6]

The reporter's files (three D125 reports and the matching composite logs; read 2026-11-26 14:0x, kept outside git
because they carry the reporter's user name and paths): RTX 4070 SUPER 12 GB, EXE build **4390913** DX11, windowed
2560x1600 (back buffer 2554x1565), `MSAASamples = 8`, VSync off. In each:
- `adopted swap chain ... 2554x1565 fmt 28 ... samples 1`: the swap chain is single-sampled;
- in game every second `missed_ins` = `miss_nomatch` = frames (e.g. 796 of 796), `comp_n` 0, lockstep `noins` = `pub_uv`:
  **no list clears the back buffer, the `clear_bb` rule never matches and the server's world is never drawn** (the grey
  map is the EXE's own frame without terrain);
- the server ends the game 10 s after the first map frame: `LOUD: fog of war: no overlay pair yet (overlay WAITING)
  10001 ms of the fog's own wait after the first frame of the map ...`, then the D125 route (`stage server-death`,
  popup "The 64-bit server could no longer draw the fog of war, so it ended the game.").

So with MSAA the EXE keeps a single-sampled swap chain, draws its scene into an 8-sampled target of the back buffer's
size (with an 8-sampled depth) and resolves it into the back buffer before the interface. *Corrected 2026-11-26 14:40
by 16.6: this was first read as build 4390913's behaviour (16.3's arms on 26577625 had an 8-sampled swap chain); the
path is selected by `AllowLeaderAA = 1` in the reporter's ini, on build 4390913 as well (was: "build 26577625 instead
makes the swap chain itself 8-sampled").* Without AllowLeaderAA the swap chain itself is 8-sampled, which the
clear_bb rule finds. Why the overlay pair never comes
without the insertion is [I] (the fog waits for the overlay tap's pair of the same frame; the pair's other half belongs
to a frame with an insertion). **Fix 2** (branch task-0804-msaa): a render-target view of dimension `TEXTURE2DMS` whose
texture has the back buffer's size while the back buffer is single-sampled is the scene target (`IsMsScene`): its
clear tags the list `clear_bb` (and `clear_dsv` with it), its binds `bind_bb` / `bind_bb_dsv`, and the insertion draws
the server's colour and depth into that target and its depth (fix 1 writes the multisampled depth) instead of into the
back buffer, which the resolve would overwrite. Logged once: `scene target: the EXE draws its scene into a N-sample WxH
texture ...`. A single-sampled game pays only the RTV `GetDesc` it already made.

### 16.6 The path forced live, and fix 2 on it (c5h-a, 2026-11-26 14:24-14:5x) [L]

Instance c5h-a (EXE build 4390913, VP 5.4.8 mods form), the 0.1b4h1 installer layout, Tiny save
C5H-0167-TINY_0008, windowed 2560x1440 (back buffer 2554x1411), RTX 4080; the copy's GraphicsSettingsDX11.ini backed up
by SHA-256 (f1d9cf01...) and set per arm (`drv_0804.sh msaa 8`, `LEADERAA=1`):
- **R8** (`MSAASamples = 8`, `AllowLeaderAA = 0`, beta 4 composite, 14:24-14:29): swap chain 8-sampled, the game plays
  (as on build 26577625 in 16.3). So the build is not what selects the path.
- **L8** (`MSAASamples = 8`, `AllowLeaderAA = 1` = the reporter's ini, beta 4 composite, 14:33-14:35): `adopted swap
  chain ... samples 1`; in game `frames=30 comp_n=0 missed_ins=30 miss_nomatch=30` every second; 13 s after the load
  screen closed the server ended the game with the reporter's signature (`stage server-death`, `code render-fog`, `fog
  of war: no overlay pair yet (overlay WAITING) 10008 ms ...`) and the patch's popup (closed by its owner after the
  game had ended, COMMON 29). **The beta 4 report is reproduced: the trigger is MSAA together with `AllowLeaderAA = 1`**
  (the ini's own comment: "Allows leaderhead MSAA ... the game will use an FP16 swap chain ... you may not get AA"; the
  swap chain stays R8G8B8A8, the scene goes into an 8-sampled `R16G16B16A16_FLOAT` target).
- **F8L** (as L8 with fix 2's composite f353c7d3... swapped in by hash and its manifest rewritten by
  `proxy/tools/shell_manifest.py`, both put back by hash at the end; 600 s of key pans and wheel-ins; the wheel-outs failed, 16.8): `scene target:
  the EXE draws its scene into a 8-sample 2554x1411 texture (format 10) ...` once; `depth target: ... 2554x1411, 8
  samples is written`; every second `comp_n` = `ins_checked` = frames, `missed_ins` 0, lockstep exact, depth every frame;
  the world is drawn (Visual Checks, diagnostic picture of the installer layout with the swapped composite)); 600 s of play
  ended by the arm's stop with the game alive (14:39-14:51; 21,956 exact lockstep frames, 2 none; `depth_refused` 0;
  no LOUD line beyond the load's two `held_skip` and the farm guard's page note). Afterwards the composite, its manifest
  and the ini were put back by hash, the installer removed (tree diff: only run outputs and the run's `VP64/reports`
  folder, moved out to the evidence folder), `provision.py verify --quick` ok, c5h-a released.

### 16.7 Fix 2b: a single-sampled offscreen scene (the Architect's second case, 2026-11-26) [C; L stand-in]

**Correction (2026-11-27, ticket 0844): this rule is removed.** Its only live match was an AI leader screen's own FP16
target and depth, which drew the server's world into the leader room (16.12). It read: the rule below, current until 0844.

Asked for by the Architect through the MC (#17795): the insertion must also find a scene drawn into a single-sampled
offscreen target that the EXE copies or resolves into the back buffer (not seen in a game: no trace on the workstation
instances' composite logs of 2026-11-2x has a list clearing an offscreen render target and a depth of the back
buffer's size without clearing the back buffer; the only offscreen RT + depth clears there are 1024x1024 and 2048x2048,
`F:/c5-64bit-work/0804/survey_traces.sh`). Rule (`SsSceneAtFinish`, at FinishCommandList, so the order of the clears in
the list does not matter): a list that does not clear the back buffer, clears a single-sampled `TEXTURE2D` render target
of the back buffer's size (mip 0, one slice) and clears a depth view of the back buffer's size: that target stands for
the back buffer (its clear is `clear_bb`, the insertion draws into it; its texture is remembered so its binds tag as
`bind_bb`; forgotten when a new back buffer is adopted). Logged once: `scene target: the EXE clears a single-sampled
WxH texture ...`. A back-buffer-sized target cleared without a depth (the FP16 target of 16.3's trace) is not taken.
Stand-in: `test_host --scene-msaa 1` (the scene in a single-sampled target copied into the back buffer before the UI).
*2026-11-27 CORRECTION (ticket 0846 item 4, 16.11) [C logs]: the rule DOES fire in a game, on the leader screen: on
the laptop's beta 5 runs (MSAASamples 1, AllowLeaderAA 0) the `scene target: the EXE clears a single-sampled 1530x835
texture (format 10)` line comes at the first AI trade-offer leader screen of every product run. The format-10 target
the line names is the leader room's FP16 target, and 0844's root cause is this latch (lead-0673 #19582). The earlier
statement above ("not seen in a game", from the workstation's map-only traces) held only for traces without a leader
screen.*

### 16.8 Fix 2b live at 2x, 4x and 8x with AllowLeaderAA = 1 (c5h-a, 2026-11-26 15:30-16:3x) [L]

The same set-up as 16.6 (EXE 4390913, the 0.1b4h1 installer layout re-laid, `AllowLeaderAA = 1`), the composite of the
fix 2b build (91fb3e0e...) swapped in by hash with its manifest rewritten:

| Arm | MSAASamples | Play | Result |
|---|---|---|---|
| F2L-fix2b | 2 | 180 s pans and wheel-ins | swap chain samples 1; `scene target: ... 2-sample 2554x1411 texture (format 10)`; depth written at 2 samples; every second `comp_n` = frames, `missed_ins` 0; 11,321 exact; alive |
| F4L-fix2b | 4 | the same | the same at 4 samples; 9,195 exact; alive |
| F8L-fix2b | 8 | 120 s | the same at 8 samples; 11,222 exact; alive |
| F8Z-fix2b | 8 | 300 s pans, wheel-ins and wheel-outs (3 zoom cycles, 0 failed wheel calls) | the same; 11,508 exact, 2 none; `missed_ins` 0; the world drawn zoomed out (Visual Checks, diagnostic); alive |

**Correction (2026-11-26 16:12):** the zoom-outs of every arm before F8Z failed silently: `drv_0804.sh zooms` called
`cli.py wheel 0.5 0.5 -- -1` (0673's form), which today's `cli.py` refuses ("the following arguments are required:
ticks"); `cli.py wheel 0.5 0.5 -1` works. So 16.3, 16.6 (F8L, 10 min) and the first three rows here had pans and
zoom-ins only (the camera starts near the closest zoom, so the zoom-ins changed little); F8Z is the arm with real zooms.

After the arms c5h-a was put back (composite and manifest by hash, the ini by hash f1d9cf01..., the installer
removed, `provision.py verify --quick` ok) and released (16:27).

### 16.9 Acceptance arms on VP 5.5 with fix 2b (c5h-55-c, 2026-11-26 16:46-18:0x) [L]

Instance c5h-55-c (EXE build 26577625, VP 5.5 mods form), the branch's VP 5.5 layout by `lay.py` (server
72eb3551..., proxy ac86b69c..., composite 91fb3e0e... of fix 2b) with the 0.1b4h1 installer's option set, a copy of
REL55-TINY_0008 under its own name, windowed 2560x1440, RTX 4080; `shell/evidence/0804/accept_0804.sh` (the ini backed
up by SHA-256 once, set per arm, put back by hash at the end); 600 s per arm of key pans, wheel-ins and wheel-outs (no
failed wheel call in any arm):

| Arm | MSAASamples / AllowLeaderAA | Swap chain | Scene target | Result |
|---|---|---|---|---|
| A55-8x-L1 | 8 / 1 | 1 sample | 8-sample FP16 (IsMsScene) | depth at 8 samples; 12,356 exact, 2 none; 5 zoom cycles; alive |
| A55-8x-L0 | 8 / 0 | 8 samples | the back buffer | depth at 8 samples (fix 1); 22,464 exact; alive |
| A55-4x-L1 | 4 / 1 | 1 sample | 4-sample FP16 | depth at 4 samples; 22,379 exact; alive |
| A55-2x-L1 | 2 / 1 | 1 sample | 2-sample FP16 | depth at 2 samples; 19,883 exact; alive |
| A55-1x-L1 | 1 / 1 | 1 sample | the back buffer (no scene-target line: AllowLeaderAA alone does not move the scene off the back buffer) | depth at 1 sample; 21,570 exact; 4 zoom cycles; alive |

So the AllowLeaderAA path occurs on build 26577625 too (16.5's first reading named 4390913 only), and the world, the
depth and the lockstep hold at every sample count on both paths. Pictures: Visual Checks issue 0804 (diagnostic: the
lay.py product layout with the branch's builds, not an installer take; acceptance pictures of the full shipped system
come with the beta 5 take).
Afterwards the ini came back by hash (f1d9cf01...), `lay.py restore` ok, the save copy removed, `provision.py verify --quick`
ok, c5h-55-c released (18:0x).

### 16.10 The error text when the insertion is never found (ticket 0813, 2026-11-26) [C; results below]

0804's reporters read `fog of war: no overlay pair yet (overlay WAITING)` and the popup "could no longer draw the fog of
war" (16.5) when the real fault was that no command list matched the composite's insert rule. What tells the two apart
(code read 2026-11-26 at main be30b81ec) [C]:
- **`framesDrawn` alone does not.** While the fog holds its install, the server holds every frame (0691); the composite's
  insertion of such a frame takes the held path (`LkHeldSkip`, counted in `VPFramePublish::heldSkips`) and returns before
  `framesDrawn++`. So in a normal install wait with a real missing overlay pair `framesDrawn` is 0 too.
- **An insertion that ran moves one of five counters** of the publish block: `framesDrawn` (drawn), `framesExact` (an exact
  frame, also when hidden as stale), `heldSkips` (held by the server), `misses` (no or an older frame at the deadline, also
  when it did not wait) or `waitOffFrames` (after a give-up or a hung end). Only an early return before them moves none
  (`EnsureResources` or the ring source failing; each has its own LOUD line). With no insertion at all none moves.
- So the server's rule (`srv_fow_scene.cpp`, at the end of the fog's install wait): frames published at UpdateViews
  (`source` = 1, the newest `frameId` above the one at the wait's start) and the sum of the five counters unchanged since
  the wait's start (or since their first read in it) = **no insertion**: the failure's reason is `NoInsertionText`
  ("scene insertion: the 64-bit patch never found where the game draws its map ...", the known cause MSAASamples > 1 with
  AllowLeaderAA = 1 on 0.1b4 and earlier, the workaround AllowLeaderAA = 0 or MSAASamples = 1, the counters and the fog's
  own wait). `FatalWords` (srv_exe_crash.cpp) gives a reason that starts `scene insertion:` its own token
  `render-insertion` and the popup's summary "The 64-bit patch never found where the game draws its map, so it ended the
  game. A known cause is anti-aliasing (MSAASamples above 1 with AllowLeaderAA = 1); AllowLeaderAA = 0 or MSAASamples = 1
  avoids it."; the full reason is in report.txt's details. Published at Present (no UpdateViews hook), frame ids not
  advancing, or no counters read: the fog's own text, as before. Only the fog's install wait uses the rule; the other
  modules' first-frame waits (overlay, decals, shadow, ice, units, models, forest) keep their own texts. In 16.5 and 16.6 the
  fog's wait was the first to end (10 s); a module whose wait ends first would still name itself.
- The host copies the counters every pass (`FowScene::setComposite`, `srv_render_host.cpp` `CompositeToFow`).
- The composite's own LOUD line (`LkNoInsertionRun`): 300 map frames in a row published at UpdateViews without an
  insertion, once per process: `LOUD: insertion: 300 map frames in a row were published at UpdateViews and none had an
  insertion (insert=tagged tag_rule=after tag_match='clear_bb'...)`.
- Test switch `test_no_scene_clear=1` (ini key or `VPSHELL_TEST_NO_SCENE_CLEAR`; tests only, not in the shipped ini nor in
  "values used"): no clear or bind is known as the scene's (the back buffer's are tagged `clear_rt` / `bind_rt`, no scene
  target is taken), so the insertion never runs: the frame structure of 16.5 on any setting.

Stand-in and unit results (2026-11-26, branch task-0813-no-insertion-text, builds on F:/c5-64bit-work/0813) [L stand-in]:
- `test_fow_scene.exe` (WARP, `C5R_EXE` = c5h-a's 4390913 copy): 36/36 cases, the new `no_insertion_text` with 7 arms:
  (a) published at UpdateViews and the counters still -> the no-insertion text, one fatal, code 5; (b) `heldSkips` moving,
  (c) `misses` moving, (d) no counters, (e) published at Present, (f) frame ids still -> the fog's own text; (g) counters
  read first at the 20th check -> the no-insertion text.
- `shell/tests/test_msaa.py`: 14 passed (2:50); new: the switch on a single-sampled back buffer and on the 8-sampled scene
  target: no exact or older frame, noins >= pub_uv (3948 >= 3823: the host's frames before its first publish count too),
  the LOUD line once naming the rule and the switch; without the switch an exact frame every frame and no LOUD line.
  First run found the host's UI panel (17, 17, 22), not its grey, at the server's pixel, and a scene-target line from the
  bind hook: the switch now untags binds too.
- `server/tests/remote/test_exe_crash_report.py --out <dir>`: 108/108, the new cases: `scene insertion: ...` ->
  `render-insertion` with its words; `scene insertions: x` -> `render` (the prefix is exact).

The forced run live (c5h-55-c: EXE build 26577625, VP 5.5 mods form; 2026-11-26 21:47-22:18; the branch's
server and proxy built on the 5.5 pin `keep/pins-5.5`, server.exe 97b0ab1c..., proxy d5c69d8b..., composite 1d8b6cec...;
the harness's 30 fps cap; save REL55-TINY_0008 through `frontend.py prepare --load`; the instance's own GraphicsSettingsDX11.ini,
not touched) [L]:
- Layout: `server/evidence/0600/lay.py prep` with `--composite-ini` = this build's shell_composite.ini plus
  `test_no_scene_clear=1`, `lay.py helper ... on`, the 0.1b4h1 installer's VP64Options.ini (0804's copy), and **`lay.py pack`**
  with a test pack (`tools/release/pack.py --layout <server build> --out <dir> --x86-dll <the instance's own 32-bit DLL>
  --x86-origin "test only: ..." --release 0813-test`). **Without the pack (4967's lay.py alone, run 1 at 21:48) there is no
  report and no popup**: vpproxy.ini has no `pack=1`, so the proxy's failure route is `on_server_death=exit` (exit 3) [L].
- Run 2 (launched 22:08:40, load screen closed 22:11:04): the composite's line `LOUD: insertion: 300 map frames in a row
  were published at UpdateViews and none had an insertion (insert=tagged tag_rule=after tag_match='clear_bb';
  test_no_scene_clear=1) ...` at 22:10:45.500; the server's `LOUD: scene insertion: the 64-bit patch never found where the
  game draws its map ...` at 22:10:46.168 (301 frames published in the fog's wait, newest frame id 335, drawn / exact /
  held / missed / wait-off 0, `no overlay pair yet (overlay WAITING)`, 10021 ms of the fog's own wait, 293 map frames
  presented); `server-fatal.txt` code `render-insertion`; the proxy's report `VP64/reports/20261126-221046`: report.txt
  `stage: server-death`, `code: render-insertion`, the server's reason in full; the popup (`VP64HelperPopup`, title
  "Vox Populi 64-bit patch: error report") opens with the reason ("The game's 64-bit server stopped with this error: scene
  insertion: the 64-bit patch never found where the game draws its map ...", cut after the counters with `[...]`) and
  shows the summary under "Details:". Closed by the claim's owner after the game had ended (`cli.py dismiss --button Close
  --patch-popup`). Run 1 had the same server text and the composite's LOUD line 0.4 s before the server's (21:50:42.737,
  21:50:43.139).
- **The composite's LOUD line comes only about 0.4-0.7 s before the server ends the game** at the 30 fps cap: its 300
  frames and the fog's 10 s wait start together. Below about 30 fps over the wait the fog's text ends the game first and
  the composite's line is not written; the server's text names the same fault, so nothing is lost for the report [L at
  30 fps; below it I].
- Afterwards: `frontend.py restore`, `lay.py restore` (ok, provision verify ok), the instance's DLL back by hash
  (63e997c1...), c5h-55-c released 22:18. Run outputs: F:/c5-64bit-work/0813/inst-c5h-55-c (outside git; the report
  folder holds the instance's paths). The driver: F:/c5-64bit-work/0813/live_0813.sh (scratch, outside git: lay / launch
  / watch / collect / close / unlay, the phases of shell/evidence/0804/drv_0804.sh).

### 16.11 The 0804 latch on the laptop's runs: the owner's laptop sighting of 0844 (ticket 0846 item 4, 2026-11-27) [C logs; I for what the owner saw]

The question: whether the laptop's hibernation (15:43:49-15:48:24 on 2026-11-27, a false critical-battery reading,
research/06 quiet-testbed.md) explains the owner's laptop sighting of 0844 ("I also glanced upon this happening a few
times on the laptop test game though I don't think it had the leaderscreen onset"). **No.** It was 0844's own cause,
on leader screens that the harness answered within 2 s.

Evidence (impl-0846, offline, from 0831's laptop runs, `C:/c5-64bit-work/0831/lap/` and `lap2/`: tb1-55, VP 5.5, beta 5
re-take std build, save VP55-HUGE_0350-B, ModelStore 1, `MSAASamples = 1`, `AllowLeaderAA = 0` in each run's collected
GraphicsSettingsDX11.ini):
- **The latch fired in every product run.** In shell_composite.log of 20261127-125726-18aa (13:02:10.708),
  -131225-f129 (13:16:41.035), -153849-f83c (15:42:51.845) and -155319-ab89 (15:57:33.041) there is the one-time line
  `scene target: the EXE clears a single-sampled 1530x835 texture (format 10) and a depth of the back buffer's size ...`
  (16.7's `SsSceneAtFinish`; format 10 = R16G16B16A16_FLOAT, the leader room's target). The stock runs (-124152-e66f,
  -152259-84d9) have no composite.
- **It fires at the first leader screen.** The harness's `c5h-diplo` answers every AI diplomacy screen
  (`LeaderHeadRoot: c5h-diplo: seen ... done`, 2.0 s apart in Lua.log); while the screen is up the composite publishes
  frames without a world (`lockstep 1s` `nopub` > 0). Each product run has one window of `nopub` frames (26-40 frames,
  about 2 s) for each `c5h-diplo` screen. Screens against windows: 8/8 in 18aa, 8/8 in f129, 8/8 in ab89 and 2/2 in f83c. The gaps between
  the windows equal the gaps between the screens (18aa: +45.5, +28.5, +101.6, +42.4, +45.8, +97.1, +93.1 s against
  Lua.log's +46.0, +27.9, +102.1, +42.0, +45.5, +97.1, +93.8 s). The latch line is in the first window in every run
  (Selassie's trade offer, turn 350).
- **What the owner then saw** [I, from 0844's root cause]: from the latch on, every leader screen of that process has
  the world drawn into the leader room's HDR target: the 0844 picture (washed out, white tile-shaped blocks, the room's
  models as cut-outs). On the laptop each such screen was up about 2 s, during the AI's turn, and the harness answered
  it without any leader-room picture first. The four runs have 26 leader screens: the four that latched and 22 more after
  them. This matches "a few times" and "no leaderscreen onset". The map view between screens is not
  affected: impl-0831's per-frame scan of the recorded cases (`C:/c5-64bit-work/0831/wash.py`, wash1.txt and
  wash2.txt) found no near-white frames (white share <= 0.005 in every case).
- **Why not the hibernation**: during a hibernation the display is off, so nothing is shown. The server's render loop ran
  again at 15:48:22.86, before Power-Troubleshooter's resume event at 15:48:24, so the window never hung while the
  laptop was awake. The 10:46:48 hibernation was before the first 0831 laptop run (12:41). The leader screen just
  before the second hibernation (Pacal, 15:43:37) was 12 s earlier and was answered normally.

So 0844's fix covers the laptop sighting as well. 0844's acceptance item (4) needs no ticket of its own.

### 16.12 Leader screens drawn into the world: both scene-target rules took the leader room (ticket 0844, 2026-11-27) [L, C]

**The fault (beta 5 showstopper).** The owner's playtest of 0.1b5 (repo 7b58a8214, the C5 cut, EXE build 26577625, VP 5.5,
ServerRenderer 1, `[Proxy] LeaderScenes = 0`): every AI leader screen (trade request, discussion) showed the server's world
at the map camera where the leader room should be, the room's props (canopy, columns, candelabras, drapes, a head) as
white or line-art cut-outs, washed-out areas and white tile-shaped blocks; from the first leader screen on, on every later
one. Deterministic on the owner's save Catherine_0205 AD-1450 (its first screen after the load is England's request), also
after a restart.

**Cause [L + C].** 0804's fix 2 (e3b5831e4, in beta 5) let the composite take an offscreen render target's clear for the
scene clear (16.6-16.8). The EXE draws its leader room into an offscreen target of the back buffer's size with its own
depth, so both of 0804's rules match it:
- **MSAA 1 (the owner's setting: MSAASamples = 1, AllowLeaderAA = 0, read by the MC from the owner's
  GraphicsSettingsDX11.ini):** the leader room's list clears a single-sampled 2554x1411 `R16G16B16A16_FLOAT` (format 10)
  texture and a back-buffer-sized depth and does not clear the back buffer: 16.7's single-sampled rule (`SsSceneAtFinish`).
  The owner's `shell_composite.log` (their later repro run, about 15:5x) has the rule's once-line at 15:52:49.305: `scene
  target: the EXE clears a single-sampled 2554x1411 texture (format 10) and a depth of the back buffer's size in one list
  that does not clear the back buffer` [L, owner]. The texture then stayed remembered (`g_ssSceneRes`) as the scene for the
  rest of the process, which is why every later leader screen showed it too.
- **MSAA 8 + AllowLeaderAA 1:** the leader room draws into the map's own 8-sample FP16 scene target and depth, so
  `IsMsScene` (16.6) takes its clear as well [L, below].
The composite then inserted the newest server frame into the leader room's HDR target and wrote the server's depth into the
room's depth view (`depth_write=1`, 0490): the room's own draws failed the depth test where the world was nearer (the
cut-outs), and the room's HDR resolve and tone mapping of the inserted LDR world gave the washed-out and white areas.
16.9's acceptance arms never opened a leader screen. The owner's sighting on the laptop test game without a leader screen at hand (the ticket's item 4) is the same cause:
the rule's line is in impl-0831's laptop product runs at their first AI leader screen (16.11, ticket 0846). Lead (a) of the ticket, 0789's model store, is not involved: the
insertion is the composite's; the store only fills the inserted frame.

**The discriminator [L].** In every frame of a leader screen the EXE does not run the world's UpdateViews: the composite's
`lockstep 1s` lines read `pub_uv=0 pub_present=N` (nopub = N) for the whole screen (product arm 16:20:01-16:21:12, 72 s;
the MSAA 8 arm likewise 16:26-16:27), against `pub_uv` = frames in map frames, back on the first map frame after the
screen closed (16:21:13 `pub_uv=7 pub_present=24`, then `pub_uv=31`).

**Live arms [L]** (c5h-55-a: EXE build 26577625, VP 5.5 mods form, cp + vp as the save lists; the 0.1b5 release
installer laid by `server/evidence/0844/drv_0844.sh install`, SHA-256 34f0a9c9...; the owner's save copy as
`C5H-0844-CATHERINE`, SHA-256 46b0d2f4...; RTX 4080, windowed, back buffer 2554x1411, the harness's 30 fps cap; pictures
in Visual Checks issue 0844, diagnostic; outputs `C:/c5-64bit-work/0844/inst-c5h-55-a-run1/`):

| Arm | Settings | Composite's scene-target line | First screen after the load |
|---|---|---|---|
| p2 product as shipped | MSAA 1, AllowLeaderAA 0 | 16:20:00.992 `clears a single-sampled 2554x1411 texture (format 10)` (the leader scene's first frames) | Elizabeth's request over the server's world, room as white cut-outs, white blocks: the owner's picture |
| p3 | MSAA 8, AllowLeaderAA 1 (ini backed up and put back by SHA-256, f1d9cf01...) | 16:24:42 `draws its scene into a 8-sample 2554x1411 texture (format 10)` (map frames at the load) | the same picture |

After REFUSE the map on the owner's turn looked right in p2. The instance's mod set raises a `Texture Load Error`
(`DC45_WorkerPlanner.dds`, carried only by the EUI compatibility mod (3a), asked for by CP 5.5's WorkerPlanner.lua) at every
load of this save with cp + vp: not part of 0844's picture. While it is open the EXE presents nothing, and after 120 s the
fog's slow-load bound ends the game (the first launch, 16:13:50); lead-0673 allowed pressing its OK (#19552). (Narrowed
2026-12-01 by ticket 5091: only a box that opens before the fog's install does this; one opened after it was held 201 s
without an end. Which installs raise it and the fix: `terrain-bake-slow-first-use.md` 7.8.)

**Fix (ticket 0844, `shell/composite/shell_composite.cpp`) [C].** (1) The single-sampled rule is removed (`SsSceneAtFinish`,
`IsSsScene`, the remembered texture, the candidate tag): no map frame of any setting used it (16.7, 16.9), its only live
match was the leader room. What is lost: a game that drew its map into a single-sampled offscreen target would get 0813's
no-insertion line and popup (16.10), which name the cause, instead of a world. (2) `IsMsScene`'s clear is the scene clear
only in a frame in which the world's UpdateViews ran (`SceneTargetGuard`, at `SafeExecBefore` on the immediate context:
the UpdateViews hook's count moved since the last Present); otherwise the list counts as an ordinary render-target clear:
no insertion, no scene frame, no clear..3D window. Counted per stats interval as `scene_target_no_uv`, one log line
`scene target: its clear in a frame without the world's UpdateViews (an AI leader screen) is not the scene clear`. With
the UpdateViews hook off (refused) the 0804 rule stands as it was, one line. The back buffer's own scene clear is untouched:
leader screens never clear the back buffer with a depth (miss_nomatch, 9.1). Tests: `shell/tests/test_leader_scene.py`
(new), `test_msaa.py` (its samples=1 case went with the removed rule). The guard skips the one frame in which the
UpdateViews hook is enabled (the hook was off at that frame's start, so its UpdateViews may be uncounted; a stand-in run
refused one frame there before this was added).

**Stand-in [L stand-in, 2026-11-27].** `test_leader_scene.py` with `test_host --game --fake-uv --scene-msaa N
--fake-uv-every 2` (every other frame without UpdateViews, as a leader screen's): on 7b58a8214 before the fix 2 of 3 fail
(the 8-sample frames without UpdateViews are inserted, kind nopub; the single-sampled target is taken, its line logged), the
map case passes; with the fix all pass on 7b58a8214 and on main, with `test_msaa.py` (counts in the ticket's hand-back).
The first frames of a run can have UpdateViews and still be published at Present (the lockstep source not yet open), so
the test reads rows from 300 on.

**Live check of the fix, arm F1 (MSAA 1, AllowLeaderAA 0) [L, 2026-11-27 16:43-17:05].** The 0.1b5 installer layout on
c5h-55-a with the composite built from 7b58a8214 + the fix swapped in by hash (`drv_0844.sh composite`, manifest
rewritten), the owner's save copy, `lc_0844.sh` and `stats_0844.py` (pictures `C:/c5-64bit-work/0844/inst-c5h-55-a-run1/lc-F1-msaa1-fix/`,
Visual Checks 0844, diagnostic): Elizabeth's request after the load, two AI leader screens back to back in the AI turn
(Boudicca, Hiawatha) and Suleiman opened on the owner's turn all look as stock; no `scene target` line. Per step: every map
step has comp_n = pub_uv and miss_nomatch 0 (key pans 305, wheel zooms 973, a far jump 275, the city screen in 208 + 208 and
out 185, the Civilopedia popup 425, the World Congress popup 369 + 153, the AI turn's map frames 85 + 63); every leader
step has comp_n 0 and miss_nomatch = its frames (Elizabeth 244, the AI turn's screens 137,195, Suleiman 3,276).

**Arm F2 (MSAA 8, AllowLeaderAA 1; the composite of 7b58a8214 + the amended fix, SHA-256 9985d511...) [L, 2026-11-27
17:08-17:19].** The scene target is taken at the load (`draws its scene into a 8-sample 2554x1411 texture`) and the guard's
line follows in the leader screen's first frame. Elizabeth's request, Suleiman and Sejong opened back to back on the owner's
turn, and Boudicca and Hiawatha in the AI turn all look as stock (`lc-F2-msaa8-l1-fix/`). Per step: scene_target_no_uv is
0 in every map step (key pans 275 frames, wheel zooms 615, the far jump 184, the city screen 181 + 116 / 93, the World
Congress popup 276 + 122, the AI turn's map frames, the map after it 1,065), each with comp_n = pub_uv and miss_nomatch 0;
in the leader steps it equals their frames published at Present (Elizabeth 334 + 75, Suleiman 388, Sejong 330, the AI
turn's screens 10,608 + 627 + 15), with no insertion in them.

**Arm P4, the same steps with the shipped 0.1b5 composite (MSAA 8, AllowLeaderAA 1) [L, 2026-11-27 17:22-17:27].** Every
leader step is inserted (Suleiman: comp_n 366 of which 338 frames published at Present; Sejong 364 / 314) and the leader
screens show the 0844 picture; the map steps are the same as F2 (comp_n = pub_uv, miss_nomatch 0). The map pictures of
F2 and P4 (`M1`-`M4`, half size) differ only where the scene moves (mean absolute difference 6.5-8.6 of 255, 6.5-9 % of
pixels above 24: water, clouds, units' idle animation; no region of the map changed) [L, by eye and `PIL` difference].

After the arms: the composite and its manifest back by hash, GraphicsSettingsDX11.ini back by hash (f1d9cf01...), the save
copy out by hash, the installer removed (tree identical to before outside the run outputs, once the first launch's patch
report folder `VP64/reports/20261127-161350` had been moved to the evidence folder), the runs' two autosaves moved out,
`provision.py verify --quick` ok, `cli.py leftovers` clean.

**The strategic view (lead-0673's review check) [L, 2026-11-27 17:37-17:55].** Four loads on c5h-55-a with the 0.1b5
installer layout (`server/evidence/0844/sv_0844.sh`: REFUSE on Elizabeth's request, `ToggleStrategicView()` on, key pans
and wheel zooms in it, off; outputs `C:/c5-64bit-work/0844/inst-c5h-55-a-sv/`): S1 the fixed composite at MSAA 1, S2 the
fixed composite at MSAA 8 + AllowLeaderAA 1, S3 the shipped composite at MSAA 8 + AllowLeaderAA 1, S4 the shipped
composite at MSAA 1.
- **The strategic view's frames have no world UpdateViews** (pub_uv 0, every frame published at Present, in all four arms),
  but they clear the scene target and depth like a map frame: at MSAA 1 the back buffer, so the composite inserts the
  server's newest frame in every strategic frame with or without the fix (S1 and S4 alike: comp_n = frames); at MSAA 8 +
  AllowLeaderAA 1 the 8-sample target, which the shipped composite takes (S3: comp_n = frames) and 0844's guard refuses
  (S2: scene_target_no_uv = every strategic frame, e.g. 364 in the pans step and 458 in the zooms step, comp_n 0).
- **No visible difference:** the strategic view's own draws cover the whole picture. The fixed and the shipped pictures of
  the same setting are the same: S1 against S4 mean absolute difference 0.00 on the entered and the zoomed pictures and
  1.07 of 255 after the pans (0.57 % of pixels above 24); S2 against S3 0.24-0.87 (0.35-0.65 %), the differing pixels being
  one-pixel hex outlines and interface icons (the pans' end position and the icons' animation), no filled region. The map
  after leaving the strategic view is inserted again at once (pub_uv = comp_n) in every arm.
- The MSAA 1 shipped arm (S4) logged 0804's single-sampled line at Elizabeth's screen, as before; no arm logged a scene
  target in the strategic view itself.
- **Correction (2026-11-28, ticket 0866):** "no visible difference" held only with the hex grid off, as in all four arms.
  With the grid on, the grid lines are gaps between the strategic view's hexes, and the inserted world showed through
  them (fork issue #12). See 16.13, which also covers the fix.

### 16.13 The strategic view's hex grid showed the server's world: the back buffer's scene clear in frames without UpdateViews (ticket 0866, 2026-11-28) [L, C]

The root-cause text below is impl-0866's hand-back, taken word for word (step 1, merged at c355fd3f3). The fix (step 2)
follows it in 16.13.1 to 16.13.4.

Fork issue #12 (beta 5 for VP 5.5, EUI): in the strategic view the hex grid was see-through and showed a map ("a leader screen without the leader, the map around that leader's capital"). **Live [L]** on c5h-55-c (EXE 26577625, VP 5.5 mods form, cp,vp,eui, MSAA 1 / AllowLeaderAA 0, a copy of HI-KIT-MEDIEVAL-LARGE-55-T200; `server/evidence/0866/`): with the patch removed the strategic view draws the grid (key G) as black lines; with the 0.1b5 re-take installer (c49187ee...) the lines show the server's world, also with no leader screen before. Black pixels in the strategic area: grid on, stock 4.2 % / patch 1.1 %; grid off, 1.0 % / 1.0 %. **Cause [C, L counters]:** the strategic view's frames have no world UpdateViews (published at Present, camera NOT_MAP, the server HIDDEN) but clear the back buffer with a depth, so `clear_bb` matches and `CompositeSource` draws `want = 0`, the server's newest frame (kind nopub, since 3304), under the strategic view's draws. The grid lines are gaps between its hexes, where stock shows the cleared black. In the patch arm every strategic step has comp_n = nopub = pub_present and every map step comp_n = exact = pub_uv. **Why a leader's capital [L]:** opening an AI leader screen moves the map camera to that AI's capital (stock too); the server draws that camera while the screen is up (terrain drawn 30/s, camera OK), so a strategic view after a leader screen shows that capital's surroundings through the grid. **0844:** its guard refuses only the multisampled scene target (MSAA > 1 + AllowLeaderAA 1), which therefore does not show this; MSAA 1 and MSAA > 1 + AllowLeaderAA 0 insert into the back buffer in every strategic frame. 0035 and 0844's strategic checks had the grid off, where the strategic view covers every pixel. Fix: ticket 0866's hand-back (SceneTargetGuard for the back buffer's clear, or no draw when want = 0 and the camera is NOT_MAP).

Not verified in step 1 (impl-0866's list): the MSAA > 1 settings live (their status comes from code and 0844's
counters); the AI-initiated trade-offer route; the player's 22 UI mods; their AMD GPU. That the camera jump to the AI's
capital is the EXE's own behaviour, not EUI's, is [I]. It happens the same way with the patch removed, so it is not the
patch.

#### 16.13.1 The fix: no world in a frame without UpdateViews while the camera is not the map's [C]

Step 2, branch `task-0866-fix-strategic-grid` (2026-11-28), the narrow form MC-B and the MC chose (#20934, #20948); a
parity fix back to stock, with no option key (D255).
- **Rule.** `CompositeSource` (`shell/composite/shell_composite.cpp`) draws no world when the frame has no world
  UpdateViews (`want == 0`) and the EXE's view mode (GVS+0x758) is not 1. The mode is read at the insertion itself
  (`SafeCamViewModeNow`: g_Civ5App, the GVS, its camera vtable checked as `CamRead` checks it, under SEH), not taken from
  the last Present's status. So the first strategic frame after a map frame is covered too: the last read there was the
  map frame's UpdateViews read, status OK. When the camera is not read in the process (camera=0, refused, not validated,
  disabled after faults, no GVS, another vtable), the mode is unknown and the frame is drawn as before.
- **Unchanged.** Frames with UpdateViews (every map frame, research 16.12 and 0866 step 1's counters). Frames without
  UpdateViews while the mode is 1: they are still drawn as nopub. Leader screens opened from the map keep mode 1, and
  most of their frames have no insertion at all (miss_nomatch, 0844). The version-3 path (`Composite` without a frame
  source) is unchanged.
- **Why mode != 1 never shows the world in stock [C].** UpdateViews sets up the 3D map views only when GVS+0x758 is 1.
  For mode 2 it sets up the strategic view's 2D views, and other modes skip both paths
  (research/02-exe-internals/camera-and-picking.md section 4, the 3007 note). A frame with mode != 1 therefore has no 3D map
  view to draw, and the back buffer's scene clear is the only "world" it has. The live stock arm in 16.13.3 checks this view
  by view.
- **Outputs.** The row kind `notmap` = 6 in `shell_composite.lockstep.csv`; its header now names `5 held,6 notmap`, and 5 was
  missing from it before. The per-second counter `notmap=` is at the end of the `lockstep 1s:` line's counters, before the ring's
  fields. The line `insertion: frame N: no world drawn: the camera is not the map's (view mode M) in a frame without UpdateViews`
  is written at the start of each run of such frames, and `... the server's world is inserted again (...) after N frames
  without it` at its end, 20 lines at most per process. A notmap frame counts as not shown in the pacing numbers (0688's
  `shown`: exact, older and nopub only).
- **Not chosen:** the wider form (0844's `SceneTargetGuard` for the back buffer's scene clear in every frame without
  UpdateViews). It would also stop the insertion in mode-1 frames without UpdateViews, which the stock check below did not
  need. (Correction 2026-12-02, ticket 5140: mode-1 frames without UpdateViews do occur, in static-picture leader screens
  (16.16); the composite now draws no world in them while the UpdateViews hook counts, kind `nouv`, 16.17. The notmap
  rule above is unchanged and still decides first.)

#### 16.13.2 Stand-in tests [L stand-in]

- `shell/tests/test_leader_scene.py::test_single_sampled_back_buffer_strategic_view_draws_no_world` sets up the
  strategic view's form at MSAA 1 (or MSAA > 1 with AllowLeaderAA 0). test_host draws its scene into the back buffer itself
  (no `--scene-msaa`), with `--fake-uv-every 2` and `--fake-cam-mode-at 0.001:2` (GVS+0x758 = 2 from the first frames).
  Every frame published at Present is kind notmap, with nothing taken. The frames with UpdateViews are inserted as before
  (exact, older or none, at least 90 % with a frame taken). nopub is 0, the `notmap=` sum covers the Present frames, and the
  run's start line is written. On the stand-in the fake UpdateViews still runs in mode 2, and its frames are drawn without a
  wait; in the game, strategic frames have no UpdateViews at all (step 1's counters).
- `test_lockstep.py::test_frames_without_updateviews_do_not_wait` now also asserts the map's case: the camera's mode is 1,
  the frames without UpdateViews stay nopub, and none is notmap.
- Run on 2026-11-28 16:10-16:13, through `quietlock.py run`, on the shell build of branch `task-0866-fix-strategic-grid`
  @faa05be67 (code at 8912771b9) in `C:/c5-64bit-work/0866-fix/shell-build`, with `C5_FRAME_BUILD` from
  `shell/frame/build.cmd`: `test_leader_scene.py`, `test_msaa.py` and the lockstep case together, **18 passed** in 166 s
  (`PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -X utf8 -m pytest -q -p no:cacheprovider shell/tests/test_leader_scene.py
  shell/tests/test_msaa.py "shell/tests/test_lockstep.py::test_frames_without_updateviews_do_not_wait"`). The new test
  was not run on a build without the fix, so it has no failing control.

#### 16.13.3 Live: the views the rule reaches, against stock [L]

The live check ran 2026-11-28 16:37-17:01 on c5h-55-a (F:, EXE 26577625, VP 5.5 mods form, mods cp,vp,eui,
MSAASamples 1 / AllowLeaderAA 0, windowed 2560x1440). It has the same form as step 1's c5h-55-c, on another instance. Each arm
was one load of a copy of HI-KIT-MEDIEVAL-LARGE-55-T200 (SHA-256 699e9bde...) as C5H-0866-MEDIEVAL, with the steps of
`server/evidence/0866/seq_0866fix.sh`:
- the map with the grid on;
- the tech tree (F6) over the map and over the strategic view;
- the capital's city screen opened from the map and from the strategic view;
- the strategic view entered cold, with the grid on and off, and key pans;
- an AI leader screen opened from the map, and one opened from inside the strategic view.
The arms:
- **stock**: no patch, with the vp55-ia DLL (63e997c1) for the Lua channel;
- **shipped**: the 0.1b5 release installer (c49187ee...) over VP 5.5's release DLL (fd2fc01f);
- **fix**: the same layout with the fix's `shell_composite.dll` (361e0ad9..., the branch's shell build) and the manifest
  rewritten.
Outputs: `C:/c5-64bit-work/0866-fix/inst-c5h-55-a/` (pictures DIAGNOSTIC, local only), and the text in
`server/evidence/0866/step2-*`.
- **Where the rule acts** (the fix arm's per-step counters, `step2-stats-fix.tsv`): nopub is 0 in every step. Every frame
  without UpdateViews in these views is notmap: the strategic view (grid on, grid off, pans), the tech tree over the
  strategic view, the city screen opened from the strategic view (it stays in mode 2: `InStrategicView()` true, every
  frame published at Present), and the leader screen opened from the strategic view (8 and 82 notmap frames in its steps;
  most of its frames have no insertion). Altogether 4,264 notmap frames and 0 nopub in the run. In the map's views (the map,
  the tech tree over the map, the city screen from the map) every frame has UpdateViews and is exact, as before. The leader
  screen opened from the map has mode 1: 463 frames are published at Present, with no insertion and no notmap frame. The
  first frame after F10 is notmap too: the steps that cross into the strategic view, such as `M2-map-after-city` (pub_uv 33,
  notmap 150), have nopub 0. The shipped arm's counters for the same steps: nopub = pub_present in every strategic step
  (`step2-stats-shipped.tsv`), as in step 1. The composite logged two runs of no-world frames (3,185 and 1,079 frames),
  each ended by the first frame with UpdateViews after F10 (`step2-fix-notmap-lines.txt`).
- **Black pixels in the strategic area** (`blackpix_0866.py`: the central box x 25-75 %, y 15-70 % of the half-size
  pictures; a pixel is black when its largest channel is at most 12; `step2-blackpix.tsv`). These are against the stock
  arm's PrintWindow pictures. The fix arm's composite back-buffer dumps and its PrintWindow pictures give the same numbers.

  | picture | stock | shipped | fix |
  |---|---|---|---|
  | S1 strategic view, grid on, cold | 3.86 % | (black capture) | 3.86 % |
  | S2 grid off | 0.98 % | (black capture) | 0.98 % |
  | S3 grid on, after key pans | 33.44 % | 9.70 % | 32.84 % |
  | S4 grid on, after a leader screen | 3.82 % | (black capture) | 3.86 % |
  | S5 after a leader screen opened in the strategic view | 3.82 % | 0.98 % | 3.86 % |
  | S6 after the city screen opened in the strategic view | 3.82 % | 0.98 % | 3.86 % |
  | C2 city screen opened in the strategic view | 4.51 % | (black capture) | 4.50 % |

  The fix is within 0.05 points of stock in every strategic picture except S3, which is 0.60 points off. S3's key pans
  end a little differently in each arm; the picture shows the same black area beyond the map's edge as stock. The shipped
  arm fills the grid lines (0.98 % against 3.82 %, step 1: 1.1 % against 4.2 %). Its S3 fills the whole area beyond the
  map's south edge with the server's 3D world, units and cities, where stock and the fix show black: 9.70 % against
  33.44 %. With the grid off (S2), both arms read 0.98 %. The map pictures are within 0.12 points of stock in every arm.
  The tech tree pictures (P1, P3) differ from stock by 2-8 points in every patched arm, with no world in them: the tree's
  own scroll and animation differ from load to load.
- **Stock check of every view the rule reaches [L]:** the views above with notmap frames are the strategic view, the
  tech tree over it, the city screen opened from it, and the leader screen opened from it. In each of them the stock
  arm's picture shows no 3D world: the strategic view's own hexes, black grid lines, and black beyond the map's edge. The
  tech tree, the city screen and the leader room show their own picture. This agrees with the code reading in 16.13.1.
  So the narrow form is enough, and the wider SceneTargetGuard form was not needed.
- **Trap [L]:** on the product path, the harness's PrintWindow `shot` gave all-black pictures for 5 of 9 strategic-view
  pictures in the shipped arm. `shot` retakes only one-colour pictures that are not black. It gave none in the fix arm
  or the stock arm. `seq_0866fix.sh` retakes a black capture up to 4 times. On the product path it also takes the
  composite's back-buffer dump (the trigger file `shell_composite.shot` beside the composite, the BMP in `Logs`), and that
  dump is the picture to judge (run-and-drive-the-game.md 4.1).

#### 16.13.4 Not verified

- MSAA > 1 settings: AllowLeaderAA 0 inserts into the back buffer like MSAA 1, by code. AllowLeaderAA 1 is 0844's guard,
  and 16.12's S2 shows no insertion in strategic frames. Neither was run live with the fix.
- The new stand-in test has no failing control: it was not run on a build without the fix.
- The player's own setup (22 UI mods, an AMD GPU), other popups over the strategic view (only the tech tree was run), and
  the AI-initiated trade-offer route.
- Other view modes than 1 and 2: the code reading says they draw no 3D world, but none was seen live.

### 16.14 A reload straight into the strategic view ended the game: the held run's wall clock ran across frames without UpdateViews (ticket 0880, 2026-11-28) [L, C]

**The fault [L, impl-0874, laptop tb1-55, 2026-11-28; city-renderer.md 11 "A second fault of the same class"].** An in-game
reload, then the strategic view within 0.5 s of the load screen's close, before the new load's field (render.log `terrain:
state NO_FIELD -> HIDDEN`), 75 s idle, back to the map: the composite wrote `LOUD: lockstep: the server's HOLD is STUCK:
server held frame 13432 for EXE inputs for 80.5 s while the EXE presented 21 frames (hold reasons 0x00000020 no-field)` and
the proxy ended the game (`FATAL: the server hung in a D33 session ... exit code 3`). The same on the released 0.1b5 (job
20261128-171607-a12a: 80.3 s, 27 frames). Fork issue #12's reporter's path.

**Cause [C, `shell/composite/shell_composite.cpp` at main ce7ed93c5, `LkHeldSkip` / `LkHeldRunEnd`, ticket 0691].** A held
run starts at the first held skip and ends at the first lockstep frame the server did not hold. The run's clock was the
wall time since its first held frame. Frames without a lockstep UpdateViews are neither held nor drawn by the lockstep:
`CompositeSource` sees `want = 0` (0866's notmap frames in the strategic view; noins frames of a leader screen) and calls
neither function. So the clock ran on across the whole strategic stretch. The no-field hold itself is expected there: the
composite's tap gives the server the new load's field only after 30 Presents with the camera OK (0691's reload gate), so the
hold lasts until a few map frames after the return. The 21 held frames were the few before the strategic view and the few
after it; the 80.5 s were almost all strategic time.

**The fix [C, branch `task-0880-lockstep-held-run`].** The held run's clock counts only its lockstep frames; parity fix, no
key (D255).
- `LkOnPresent` calls `LkHeldRunNoLockstepFrame(now)` at the Present of every frame that was not a lockstep frame
  (`!(g_lkUvF && g_lkUvWait)`: no world UpdateViews, or one the composite does not wait at because the camera status is not
  OK). During a run it adds the time since the last held frame (that frame's own time), counts the frame, and pauses the
  clock. The next held frame (`LkHeldSkip`) resumes it without adding the paused stretch. A lockstep frame not held still
  ends the run (`LkHeldRunEnd`).
- The fault compares the counted time with `lockstep_hung_ms`. A stuck hold in the map view counts every map frame and
  is still fatal at the same bound. Its reason text (to the proxy's sink, 256 bytes) is 0691's, with the counted time in it.
  The LOUD line adds `the run's clock counts its lockstep frames only (X s wall, N frames without UpdateViews not counted;
  ticket 0880)`.
- New lines: `lockstep: held run paused at frame F: a frame without a lockstep UpdateViews ...` and `lockstep: held run
  resumed at frame F: its clock counts again (... ms counted, ... ms wall, N frames without UpdateViews not counted ...)`,
  20 at most per process. The `held_skip` LOUD line ends `(held run: n frames, t ms counted, w ms wall)`. The end line is
  `held run ended at frame F: n frames held, t ms counted, w ms wall, N frames without UpdateViews not counted`.
- Also covered by the rule: an AI leader screen during a held run (its frames have no UpdateViews either, 16.12). A leader
  screen right after a reload, before the field, left open for 30 s, would have taken the same fatal path [I: not run].
- In a stretch where only some map frames have UpdateViews, the clock counts the frames that have it, so a stuck hold
  there reaches the bound later than its wall time [C, not seen live; the game's map frames all have UpdateViews,
  16.13.3].

**Stand-in tests [L stand-in]** (`shell/tests/test_lockstep.py`; new test-only switches: `test_host.exe
--fake-strategic-on PATH`, which while PATH exists sets view mode 2 and leaves out the fake UpdateViews, and
`lockstep_server.exe --hold-until PATH`, which ends a hold when PATH exists):
- `test_exact_held_run_paused_across_60s_of_strategic_view`: a hold started in the map view, 60 s of strategic view,
  back to the map, the hold ended 0.5 s later. `lockstep_hung_ms` 3000. Expected: no HOLD is STUCK, held_faults 0, one
  pause line and one resume line, an end line under 3 s counted and over 60 s wall.
- `test_exact_stuck_hold_after_the_strategic_view_stays_fatal`: the same with 6 s of strategic view and a hold that never
  clears. Expected: one HOLD is STUCK line after the resume line, at 3.0-4.5 s counted and over 7.5 s wall, and the proxy's
  call once.
- Results: see 16.14.1.

#### 16.14.1 Results

**Stand-in [L stand-in, workstation, 2026-11-28 17:50-18:03 EST].** The shell build of this branch is in
`C:/c5-64bit-work/0880/shell-build` and the frame build in `C:/c5-64bit-work/0880/frame-build`. Each run went through
`quietlock.py run` with `PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -X utf8 -m pytest -q -p no:cacheprovider
shell/tests/test_lockstep.py -k "held_frames_are_not or unreported_hold or stuck_hold or held_run or
frames_without_updateviews"`. Result: **6 passed in 151 s**.
- The 60 s case, from the composite's own lines: paused at 402 ms counted; resumed after 60,506 ms wall with 384,460
  frames without UpdateViews not counted (the stand-in runs at about 6,400 fps on the hidden desktop); ended with 553
  frames held, 1,019 ms counted and 61,124 ms wall. No fault.
- The stuck case: paused at 399 ms; resumed at 6,502 ms wall; `HOLD is STUCK ... for 3.0 s while the EXE presented
  1663 frames ... (9.1 s wall, 45210 frames without UpdateViews not counted; ticket 0880)` 2.6 s after the resume; the
  proxy's call once with the 0691 text.

**Failing control [L stand-in].** The same two tests ran against a shell build whose `shell_composite.cpp` is main's
ce7ed93c5 (the new stand-in programs, `C:/c5-64bit-work/0880/shell-build-before`). Both **failed** on the fault itself:
- the 60 s case: `HOLD is STUCK: server held frame 460543 for EXE inputs for 60.5 s ...` at the first held map frame
  after the return. This is the laptop's fault, reproduced on the stand-in.
- the stuck case: `... for 6.5 s while the EXE presented 217 frames`, at the return instead of 3 s of map time later.

**Stand-in fault found and fixed [C, L stand-in].** On the first rerun `test_exact_stuck_hold_takes_the_failure_route_once`
(0691's test, unchanged) failed once: one exact frame (frame 2507, pub_f 2508, no wait) in the middle of a hold that never
clears. Cause: `lockstep_server.cpp` took two camera snapshots per pass. When the first `SnapCamera` failed (the
composite was writing the block), the hold was skipped, and the second snapshot drew the held frame. The server now takes
one snapshot per pass for both decisions. It is a fault of the test program only; the product's server holds through
`FowScene::admit`.

**ASan [L stand-in]:** the same 6 cases on `shell\build.cmd asan` passed (2026-11-28 18:17-18:21), with no report.
The whole `test_lockstep.py` + `test_leader_scene.py` gave 57 of 58. The one failure was
`test_multisampled_scene_target_every_frame_with_updateviews_is_unchanged` (exact share 91 % against 95 %, no hold in
it). Interleaved, it failed 1 of 5 runs on main's composite and 1 of 5 on this fix, with another owner's game running:
the share is load-sensitive, and the failure is not this change.

**Live [L, laptop tb1-55, 2026-11-28 18:38-18:45, job 20261128-183811-35fb].** The run used impl-0874's job unchanged
(`server/evidence/0874/svjob_0874.py --seq reload --idle 75`, capture_job's product arm, VP 5.5 cp,vp,eui, a copy of
the kit save HI-KIT-MEDIEVAL-LARGE-55-T200). server.exe, the x64 DLL and the proxy were built on main's pins 8459e414d
(not h2's cut); the composite was this branch's.
- The steps: the leader screen opened and closed, the strategic view, the in-game reload, and the strategic view again
  at 18:42:44.4, before the field (`NO_FIELD -> HIDDEN`). Then 75 s idle and back to the map.
- The run paused at frame 1107 with 1,560 ms counted, after 26 held no-field frames. It resumed at frame 3418: 1,560 ms
  counted, 80,322 ms wall, 2,310 frames without UpdateViews not counted.
- The field came at 18:44:05.9 (`NO_FIELD -> OK`). The run ended at frame 3459: 67 frames held, 4,549 ms counted,
  83,311 ms wall.
- **No HOLD is STUCK and no FATAL.** The job's 20 s in the map view after that ended with fatal=false. The same path
  before the fix ended with "for 80.5 s" and exit code 3 (0874's jobs).
- The 4.5 s of counted time are the no-field hold's own map frames: about 1.5 s before the strategic view, about 3 s
  after it until the tap's reload gate gave the field. They are far under `lockstep_hung_ms` 30000.
- The instance was restored and verified by hash. Details: `server/evidence/0880/acceptance.txt`.

### 16.15 The server's world at the game's MSAA (ticket 0809, 2026-11-30) [C; L stand-in; L live diagnostic]

**The gap.** Until 0809 the server drew its world single-sampled at every `MSAASamples`: 0804 made the colour and the
depth reach the EXE's N-sampled target (16.1-16.9), but every sample of a pixel got the same server colour, so the
edges the server draws (terrain silhouettes, landmarks, trees, and the units and cities of route S) had no
anti-aliasing while stock's had.

**The design (route "render N-sampled and resolve before publishing") [C].**
- The contract (`shell/common/vp_frame.h`; layout and `VPFRAME_VERSION` unchanged, both fields from `reserved`):
  `VPFramePublish::reqSamples` (offset 212) is the composite's scene sample count, written with
  `reqWidth`/`reqHeight` before `reqSeq` (0 from an older composite = 1); `VPFrameRing::drawSamples` (offset 112, under
  `seq`) is the count the generation's world is drawn with (0 from an older server = 1). The slots stay
  single-sampled `B8G8R8A8_UNORM` + `R32_FLOAT`, so the composite's draw (`DrawSourceOn`, the depth pass of 0804 fix 1)
  is unchanged.
- The composite (`LkEnsureSource`, `SceneSamples()`): the scene's count is the multisampled scene texture's when
  `IsMsScene` found one (MSAA with `AllowLeaderAA = 1`, 16.5; set at its first clear, `g_msSceneSamples`), else the
  back buffer's. `RingSource::setSamples` sends it with the size request; a change after the first request (the
  AllowLeaderAA path: the scene texture is seen only at its first clear) asks for one more generation. Line once per
  change: `lockstep: ring source: the scene target has N samples: the server is asked for its world at N (ticket 0809)`;
  the generation line gains `, world drawn at N samples (asked M)` when either is above 1.
- The ring sink (`shell/frame/ring_sink.cpp`): per generation `pickSamples` takes the request's count, capped by
  `SinkConfig::maxSamples` (server.cfg `render_msaa_max`, 1..8, default 8; 1 = single-sampled as before) and lowered to
  the largest count `CheckMultisampleQualityLevels` supports for both `B8G8R8A8_UNORM` and `D32_FLOAT`. With N > 1 it
  makes private N-sample targets (colour `B8G8R8A8_UNORM` RT + SRV; depth `R32_TYPELESS` DSV `D32_FLOAT` + SRV
  `R32_FLOAT`), gives them to the host at `begin()` (`FrameTargets::samples` = N) and at `end()` resolves them into the
  slot with one full-screen pass of two targets (the slot depth gains `BIND_RENDER_TARGET` in such a generation):
  colour weighted by each sample's alpha (rgb = sum(c a) / sum(a), a = mean(a)), so the composite's straight-alpha
  draw of the texel equals the mean of drawing each sample on its own (a plain mean darkens the world's transparent
  edges); depth = the nearest sample (the EXE's later draws lose to a server edge covering any part of the pixel; the
  EXE's depth gets one value per pixel, as at 1x). *Gap found 2026-12-02 (ticket 5153, fork #37) [C]: a pixel whose
  samples all have alpha 0 but a colour (the polar ice's underwater skirt: IceShader returns alpha 0 there and its blend
  copies it, `polar-ice.md` 14) resolves to black, and the shipped composite draws `blend=opaque`, so the player sees
  black bands under the floes at MSAA > 1; the weighting is right only for `blend=alpha`. **Corrected 2026-12-02 by
  5153: the resolve takes the plain mean of the samples (rgb and alpha)**; the alpha-weighted sentence above describes
  0809's form (beta 6, 0.1b6h1). Tests and reasons: `polar-ice.md` 14.*
  The pass saves and restores the pipeline state it touches. Its GPU
  time is timed with timestamp queries read without waiting; the host writes `msaa 1s: samples=N resolve_timed=n
  resolve_gpu_ms=x` while N > 1. Failures are LOUD and fall back to single-sampled: `LOUD: ring sink: the multisample
  resolve program was not made ...` / `LOUD: ring sink: N-sample targets WxH not made ...`. Line per answer:
  `ring sink: generation G: the world is drawn at N samples and resolved into the slots (the composite's scene target
  has M; render_msaa_max K) (ticket 0809)`.
- No pass of the scene reads the frame's colour or depth as a shader resource (code read of server/src/render and
  render/src, 2026-11-30: the path's and the fog's depth copies take the source's description, sample count included);
  every pass binds the frame's RTV with the frame's DSV or its own targets without it, so the scene draws unchanged
  into N-sample targets. The D3D debug layer agrees (16.15.1, 16.15.2).
- **Rule A.** The recorder (`render_test_record`) caps the sink at 1 sample (its frame dumps read the targets as
  single-sampled textures and the offline player draws single-sampled), logged once (`render: the recorder is on: the
  world is drawn single-sampled whatever MSAASamples is ...`), and scene.json's render_config gains `render_msaa = 1`.
  So bundles and offline-equals-live are unchanged; a live frame at MSAA > 1 differs from its offline replay at
  geometric edges by design. *Gap note for offline-scene-harness.md (held by epic 0042; text for the MC): "Bundles are
  recorded and replayed single-sampled: with render_test_record the ring draws at 1 sample whatever MSAASamples is
  (ticket 0809); live frames at MSAA > 1 differ from the replay at geometric edges only."*
- The v3 sink (`render_handover=v3`) is not changed: single-sampled as before.

**16.15.1 Stand-in [L stand-in, 2026-11-30, workstation RTX 4080].** `shell/frame/tests/test_ring.py` 42 passed
(`test_msaa_world_resolved_into_the_slots[1,2,4,8]`: `ring_consumer --samples N --verify --edge-check` against
`ring_producer --edge`, whose transparent corner triangle has partial-alpha texels only at N > 1, each with the frame's
own rgb within 1; every frame reads back exactly; `test_msaa_capped_by_the_server`: `--max-samples 1` answers 8 with 1).
`shell/tests/test_msaa.py` 18 passed, of them the five new `test_ring_world_drawn_at_the_scene_sample_count`
(render_host_test.exe with `render_handover=ring` and `render_test_d3d_debug=1` against the composite in
`test_host --msaa N` / `--scene-msaa N`, N = 1, 4, 8: the lines above, `msaa 1s` with timed resolves, no `LOUD: d3d
debug: ` line, the server's terrain on screen; needs `C5_RENDER_TEST_BUILD` as test_join_ring.py). Also passed on the
branch: test_farm_guard, test_join_ring, test_leader_scene (with test_msaa: 37 passed), `test_lockstep.py -k ring` 12
passed, run_all `--only render-host --only scenebundle-py` (298 + 41 passed). Builds: shell (`shell\build.cmd`), frame,
server + proxy (build_server.py at the pin 79e4e8100), render tests: all OK.

**16.15.2 Live: stock against product at 1x, 4x and 8x (c5h-55-mpk, 2026-11-30 02:34-03:24) [L, DIAGNOSTIC pictures].**
Test instance c5h-55-mpk (EXE build 26577625, VP 5.5 modpack form), a copy of MPK55-STD-T0019 (SHA-256 fefe04b7...)
as M0809-STD-T0019, windowed 2560x1440 (back buffer 2554x1411), RTX 4080, the harness's 30 fps cap; the ini set per arm
from its SHA-256 backup (f1d9cf01...) and put back by hash. Stock = no layout; product = this branch's server, proxy and
composite laid by `server/evidence/0865/laympk.py` (composite 1d5caa79..., server 2b2766b0...), so the pictures are
diagnostic, not an installer take (D112). Scripts `server/evidence/0809/drv_0809.sh`, `arm_0809.sh`; per arm a picture
at the save's camera before any input (t0), one after three wheel steps in at the centre (zin), 30 s of key pans and
wheel zooms, the harness stop. Pictures and logs outside git: `C:/c5-64bit-work/0809/live/inst-c5h-55-mpk/`.
- Every product arm at N > 1 logged the sink's and the source's lines with N and `msaa 1s` every second; P8L
  (AllowLeaderAA 1) found the 8-sample FP16 scene texture at its first clear and asked for the second generation in
  the same frame; no `LOUD: ring sink` line; every arm alive to the stop.
- **Edges (`server/evidence/0809/edges_0809.py`, crop 0.05-0.80 x 0.12-0.80 of the picture):** `stair` = the share of
  strong-edge pixels with no intermediate value in their 3x3 neighbourhood (an aliased step), `aa_drop` = the
  high-frequency energy MSAA removes against the same system's 1x:

  | shot | S1 | S4 | S8 | S8L | P1 | P4 | P8 | P8L |
  |---|---|---|---|---|---|---|---|---|
  | t0 stair | 0.021 | 0.014 | 0.013 | 0.013 | 0.022 | 0.015 | 0.014 | 0.015 |
  | zin stair | 0.033 | 0.014 | 0.013 | 0.013 | 0.036 | 0.017 | 0.015 | 0.016 |
  | t0 aa_drop (% of 1x) | - | 4.6 | 5.1 | - | - | 3.8 | 4.3 | - |
  | zin aa_drop (% of 1x) | - | 4.0 | 4.7 | - | - | 4.5 | 4.7 | - |

  The product's edges at 4x and 8x step like stock's (stair within 0.001-0.003 of stock at the same count, against
  0.021-0.036 at 1x on both), and MSAA removes about as much edge energy from the product's picture as from stock's. By
  eye (crop of the selected unit's spears and shields, zin): 1x aliased on both, 8x smooth on both. Stock against
  product at the same count differ by the same amount at every count (mean absolute difference 9.4-10.3 of 255; 10-14 %
  of pixels above 24: the fog's clouds and the units' idle animation, as 16.12's P4/F2 pair), so MSAA adds no
  difference between them. This file had no compare threshold for edges before; these two measures are the ones
  proposed (product within 0.005 stair of stock at the same count).
- **D3D debug layer, live (arm P8D, `render_test_d3d_debug=1` through vpproxy.ini `server_cfg_extra`, TEST ONLY, put
  back by hash):** no ERROR or CORRUPTION message at 8x; WARNING #9/#7 (`Resource being set to OM RenderTarget slot 0
  is still bound on input`, `Forcing PS shader resource slot 6 to NULL`, about one a frame after the post-load
  bake-ahead) and #3146081 (`Pixel Shader expects a Render Target View bound to slot 1/2`) come at 1x too in the same
  numbers (control arm P1D: 2,683 / 2,683 / 134 against P8D's 2,606 / 2,606 / 124), so they are not 0809's
  (pre-existing; which pass leaves slot 6 bound is not traced here).
- **Frame cost at 8x: a workstation indication from the server's own timers (D106; not a PERFORMANCE.md measurement;
  `server/evidence/0809/cost_0809.py`):** p50 / p90 per second over the arm, ms:

  | arm | terrain pass GPU | fog GPU | resolve GPU |
  |---|---|---|---|
  | P1 | 0.32 / 2.39 | 0.13 / 0.49 | - |
  | P4 | 0.67 / 1.06 | 0.35 / 0.57 | 0.14 / 0.37 |
  | P8 | 0.82 / 1.06 | 0.55 / 0.75 | 0.27 / 0.42 |
  | P8L | 1.24 / 2.43 | 0.65 / 1.10 | 0.41 / 0.58 |

  So at 8x, 2554x1411, RTX 4080: about +0.5 ms terrain, +0.4 ms fog and +0.3 ms resolve at the median; the passes
  without a GPU timer (water, trees, units, models) are not in it. A quiet measurement (oldpc or the laptop, ABBA) is a
  follow-up.

### 16.16 Static-picture leader screens show the server's world: the back buffer's scene clear in mode-1 frames without UpdateViews (ticket 5128, fork issue #35, 2026-12-02) [L, C]

**The report.** Fork issue #35 (VP 5.5 + EUI, many custom civilizations): a major whose leader has static art (a `.dds`)
shows a "transparent" diplomacy screen with the patch; no crash, music and diplomacy work.

**How static leaders are made [C, the install's files].** The leader's `ArtDefineTag` names a LeaderScene XML whose only
content is a fallback picture: `<LeaderScene FallbackImage="X.dds"></LeaderScene>`. The game's own scenario leaders use
this form (`Assets/DLC/DLC_04/Scenarios/1066Scenario/*_Scenario_Scene.xml`, the Steampunk and Civil War scenarios). Every
stock 3D scene also carries a `FallbackImage` (for example `Celts_Boudicca_Scene.xml`: `FallbackImage="Boudicca.dds"`
beside its models), and `GraphicsSettingsDX11.ini` `UseScreenShots = 1` ("use static screenshots of leaders, the default
for min-spec machines") makes the EXE show that picture for every leader. So the fault is not limited to custom
civilizations: **every leader screen of a player with UseScreenShots = 1 has it too** [L, below]. This is a different
path from VP's Lua fallback for players above 21 (`../03-dll-engine-boundary/player-limits.md` 3.2), which covers the
screen with a UI texture.

**Live [L]** (c5h-55-mpk, modpack form of VP 5.5, EXE build 26577625, MSAA 1, AllowLeaderAA 0, LeaderQuality 3,
windowed; MC-B GO #27590, 14:04-14:46 EST; new Tiny games with 1 AI, the AI met by Lua and its screen opened by
`DoBeginDiploWithHuman`; commands in `server/evidence/5128/README.md`; pictures DIAGNOSTIC in Visual Checks issue 5128).
The test mod "(9) 5128 Static Leader Test" is our own: one SQL statement pointing every civilization's leader at a scene
XML with only `FallbackImage="alexander.dds"` (a texture the Community Patch ships); no file of any third-party mod was
used.

| Arm | Build | Leader art | What the screen showed | Composite per second while it was up |
|---|---|---|---|---|
| A | patch off (instance-aware VP 5.5 DLL) | stock, UseScreenShots = 1 | Kamehameha's static picture, the interface over it | (no composite) |
| A | patch off | test mod (FallbackImage only) | Catherine's screen with the alexander.dds picture | (no composite) |
| B | 0.1b6h1 installed (ServerRenderer 1) | stock, UseScreenShots = 1 | the server's world (fog, the AI's capital) under the diplomacy text and buttons | `nopub` = presents (about 30/s) in both windows (14 s, 122 s) |
| B | 0.1b6h1 | test mod | the same: Oda's screen over the world | `nopub` = presents, 129 s |
| B control | 0.1b6h1 | stock 3D scene (UseScreenShots = 0) | Catherine's 3D room, correct | `noins` = presents, `miss_nomatch` = frames, `comp_n` 0, 109 s |

Noted only: arm B's first picture (9 s after the first opening, 14:20:09) shows the static picture without the
interface, while that second's counters already say `nopub` with an insertion in every frame; a harness picture is not
necessarily a presented frame (runbook 4.10) [I]. Every later picture of a static screen shows the world, as the
reporter's does.

**Cause [C, `shell/composite/shell_composite.cpp` at main 03659f034; L counters].** A static-picture leader screen's
frames have no world UpdateViews (`pub_uv` 0) and keep view mode 1 (`notmap` 0), but unlike the 3D leader room (which
draws into its own target and never clears the back buffer: `noins`, 16.12) they clear the back buffer with a depth, so
the shipped rule (`tag_rule=after`, match `clear_bb`) matches in every frame. `CompositeSource` then has `want = 0` and
stops only when the mode is not 1 (0866's rule, 16.13.1); in mode 1 it draws the server's newest frame (kind `nopub`)
over the back buffer and writes its depth (`depth_write=1`). 0844's guard (16.12) does not apply: it turns away only the
multisampled scene target's clear (`t.clearScene`), never the back buffer's. The EXE's picture is lost under the world
[L]; whether it is drawn in the same list before the insertion, or after it and refused by the server's depth, is not
traced [I] (with no insertion it stays as stock has it either way). The server draws the camera that the EXE moved to the
AI's capital when the screen opened (stock moves it too, 16.13), hence "the map around that leader's capital".

**Fix proposal (not made by 5128, a repro-and-proposal ticket).** A parity fix back to stock, no options key (D255):
- **R1 (recommended): no world in a frame without UpdateViews while the UpdateViews hook is on and counting, whatever
  the view mode** (0866's "wider form", left out there only because its stock check did not need it). In
  `CompositeSource`, when `want == 0` and `g_lsOn && g_lsOnAtPrev && g_lsUvCount == g_lsUvAtPrev` (the conditions of
  0844's `SceneTargetGuard`), draw nothing (kind notmap, or a new kind with its own counter and run lines). Basis: the
  game's map frames all have UpdateViews (16.13.3 [L]; `nopub` 0 over every recorded turn series, e.g.
  `overlay-system.md`, `fog-of-war.md`, `arrows-and-path-line.md`), so in a real game the rule reaches only frames that
  show no 3D world in stock: the strategic view (already covered), leader screens, and their first frame. With the hook
  off or refused every frame is published at Present and is still drawn (no change). One stand-in test encodes the
  current choice and changes with it: `shell/tests/test_lockstep.py::test_frames_without_updateviews_do_not_wait`
  (`--fake-uv-every 2`: map-mode frames without UpdateViews expected `nopub`, no `notmap`). New stand-in case: a mode-1
  back-buffer clear without UpdateViews draws no world. Live acceptance: the arms B above (UseScreenShots = 1, the test
  mod) show the picture; the 3D control, 0866's strategic steps and map frames unchanged (`exact`, no `notmap` in map
  stretches).
- **R2 (narrower, more parts):** no world while the EXE's leader-head object has a current scene (`+0x680C`,
  `../02-exe-internals/leader-scene-player-limit.md` 2; non-zero for 3D screens [L], for a FallbackImage scene [I], not
  read here). It needs the address in the build table for both EXE builds and a validated read like the camera's; it
  keeps the synthetic map-mode `nopub` frames drawn.
- Not a route: a run-length rule (stop after N frames without UpdateViews): the first N frames of every static screen
  would still show the world.

**Player workaround [I, not run]:** none that keeps the world renderer; `UseScreenShots = 0` helps stock leaders only,
not civilizations whose art is a picture only. (2026-12-02: R1 made by ticket 5140, section 16.17.)

### 16.17 The fix: no world in a frame without UpdateViews while the UpdateViews hook counts (ticket 5140, fork issue #35, 2026-12-02) [C, L stand-in, L]

R1 of 16.16, a parity fix back to stock with no options key (D255), branch `task-5140-no-world-without-uv`.

**Rule [C, `shell/composite/shell_composite.cpp` `CompositeSource`].** In a frame with no lockstep publish at UpdateViews
(`want == 0`), after 0866's notmap check (view mode known and not 1: kind `notmap`, unchanged), the composite draws no
world when the UpdateViews hook is on and counting: `g_lsOn && g_lsOnAtPrev && g_lsUvCount == g_lsUvAtPrev`, the
conditions of 0844's `SceneTargetGuard` (the hook enabled since the last Present, and its count not moved since then).
Such a frame is the new kind `nouv` = 7: nothing taken, no wait, not shown in the pacing numbers (0688's `shown` is
exact, older and nopub). Unchanged:
- every frame with UpdateViews, published or not: a frame whose UpdateViews ran but was not published at it (the
  lockstep source not open yet in the first frames, UpdateViews on another thread, the camera read refused) has a
  moved count and is drawn as before (nopub);
- every frame with the hook off or refused (the camera off, lockstep and the probe off, a refused call site): all frames
  are published at Present and drawn as before (`test_no_hook_publishes_at_present`);
- the frame in which the hook is enabled (`g_lsOnAtPrev` 0): drawn as before;
- the version-3 path (`Composite` without a frame source).
**Outputs.** `shell_composite.lockstep.csv` kind 7, its header `... 6 notmap,7 nouv`; `nouv=` in the `lockstep 1s:`
line after `notmap=`; the lines `insertion: frame N: no world drawn: a frame without the world's UpdateViews while the
UpdateViews hook counts (view mode M: a leader screen, a static-picture one included; ticket 5140 ...)` at the start of
each run and `insertion: frame N: the server's world is inserted again (...) after K frames without UpdateViews (ticket
5140)` at its end, 20 lines at most per process (view mode -1 = not read).
**Why this reaches only frames without a 3D world in stock.** Every map frame of the game has UpdateViews (16.12's F1/F2
steps, 16.13.3 [L]); the frames without it are the strategic view's (notmap, decided first), the 3D leader room's (no
insertion at all, `noins`: the back buffer is not cleared with a depth) and the static-picture leader screens' (16.16).

**Stand-in [L stand-in, workstation, 2026-12-02].** Shell builds of this branch (`C:/c5-64bit-work/5140/shell-build`)
and of main cf1422156's composite (`shell-build-before`, the same tree with `shell_composite.cpp` from main), each
through `quietlock.py run`.
- Failing first: `test_lockstep.py::test_frames_without_updateviews_do_not_wait` (now expecting kind nouv for every
  frame published at Present from row 300, nothing taken, no nopub or notmap, `nouv=` summing to those frames, the run
  line) **fails on main's composite**: the frames without UpdateViews are kind 3 (nopub) (15:4x, 8.5 s).
- With the fix: that case, `test_leader_scene.py` and the lockstep cases selected by `-k "frames_without_updateviews or
  no_hook or another_thread or held_run or held_frames_are_not or unreported_hold or stuck_hold"`: **12 passed** in
  218 s (15:4x). Then the whole `test_lockstep.py`, `test_leader_scene.py` and `test_pacing.py`: **69 passed** in 743 s
  (15:58-16:10, beside other owners' games and a render build). `test_msaa.py` (with `C5_RENDER_TEST_BUILD` from
  `build_render_tests.py`): **18 passed** in 267 s (17:0x). Rule A: below.
- The proxy (`proxy/build_proxy.py` at the lock d351d20b3, a plain source copy) built OK in 51 s (purity test cached);
  it does not compile the composite. `tools/harness/tests/test_safety_static.py` 55 passed.

**Live [L, 2026-12-02 16:10-16:30, MC-B GO #27784].** c5h-55-mpk (EXE build 26577625, VP 5.5 modpack form, MSAA 1,
AllowLeaderAA 0, LeaderQuality 3, windowed 2560x1440, the harness's 30 fps cap), the 0.1b6h1 installer laid
(`drv_5128.sh install`, its composite 23d27d8f... kept by hash), the composite swapped by hash per arm with the
manifest rewritten (`server/evidence/5140/drv_5140.sh composite`): **P** main cf1422156's composite (9564ccad...), **F**
this branch's (260458fc...). New Tiny games with one AI (5128's `new`), per arm: 11 key pans and 6 wheel steps on the
map with a picture, then the AI's screen opened by Lua (`leader_5140.py`) and closed by Goodbye; F3 also the strategic
view by Lua for 8 s. Pictures DIAGNOSTIC (Visual Checks, issue 5140; outside git:
`C:/c5-64bit-work/5140/run/inst-c5h-55-mpk/`). Counters per window from the composite's per-second lines
(`counts_5140.py`; text in `server/evidence/5140/live-counts.tsv`, `live-run-lines.txt`):

| Arm | Leader art | Picture of the leader screen | While the screen was up (frames) | Map pans |
|---|---|---|---|---|
| P (main) | stock, UseScreenShots = 1 | the server's world under the diplomacy UI (Casimir) | nopub 306, pub_uv 60 (the seconds around opening) | exact 734 = pub_uv, nopub 0 |
| F1 (fix) | stock, UseScreenShots = 1 | Harald's static picture, as stock | **nouv 349**, nopub 0 | exact 934 = pub_uv, nouv 0 |
| F2 (fix) | 5128's test mod (FallbackImage only) | the mod's picture (alexander.dds), as stock | **nouv 350**, nopub 0 | exact 915 = pub_uv, nouv 0 |
| F3 (fix) | stock 3D scene (UseScreenShots = 0) | Maria's 3D room, correct | noins 299, miss_nomatch 299, nouv 0 (as 16.12) | exact 699 = pub_uv, nouv 0 |
| F3 (fix) | the strategic view, 12 s | (DIAGNOSTIC picture) | notmap 293 + 3, nouv 0 (0866's rule decides first) | the map after it exact 149 |

The composite's lines: F1 `insertion: frame 2064: no world drawn: ... (view mode 1: a leader screen ...)` and `frame
2413: the server's world is inserted again (a frame with UpdateViews) after 349 frames`; F2 the same at 2413 / 2765 (352
frames). The windows are per-second lines, so the second in which a screen closed is counted in the next window (P's 27
nopub and F2's 2 nouv after "leader-closed").
**The load.** Every fix arm has one more nouv run at the load: frames 1 to about 27, 5 to 9 frames with the view mode not
read yet (-1), before the first UpdateViews. In arm P (and 5128's logs) the same frames are kind `none` (no server frame
to take: 3 + 1 + 1), so they drew no world before either; no world frame is lost.
**Restored:** composite and manifest back by hash, the installer removed, the release DLL back (fd2fc01f), the ini back
by hash (f1d9cf01), the test mod out by hash, `ModdedSaves/single/auto` and `auto/prev` back to the snapshot exactly
(the runs' autosaves moved to the evidence folder), `provision.py verify --quick` ok, `leftovers` clean. Trap [L]: on a
modpack instance a game without mods autosaves to `Saves/single/auto`, not `ModdedSaves`; that folder was not in the
snapshot, and its two earlier test autosaves (6aef1b3a..., 715dde52...) were overwritten by arms P, F1 and F3. Snapshot
both folders before a new game on a modpack copy.

**Not verified.** MSAA > 1 settings live (by code the rule is the same; 0844's guard already turns the multisampled
scene target's clear away in these frames); custom civilizations' own art (only our test mod's form); the reporter's
EUI and AMD setup; the AI-initiated trade route (the screens here were opened by Lua, as the diplomacy list opens them).

## 17. Linux and Proton: textures by handle, CPU sync, depth slots as render targets (2026-11-28)

**Contributed by Alpakinator** (an upstream Vox Populi contributor) in fork PR #7
(one commit 0dbc764fb against the exported `64bit/` tree), ported
into this repository's source paths by ticket 0862 (account B, impl-0862, branch `task-0862-proton-handles`). The text
from here to 17.1 is the contributor's as the PR wrote it (kept; checked by 0862 against the code, its one correction
marked); 17.1 to 17.3 are 0862's port and Windows check.

Three things stopped the product path under Proton (Proton 11.0, DXVK v2.7.1-504, Wine 10; the same in Experimental,
Hotfix and DXVK master as of 2026-11-25) [L, the contributor's runs; not reproduced here: no Linux machine]:

1. DXVK has no `OpenSharedResourceByName` (E_NOTIMPL, 0x80004001). The overlay and shadow readers refused every slot,
   the fog never got its overlay pair, and the server ended the game (0.1b5 on VP 5.5: `FAILED: fog of war: no overlay
   pair yet` after 10 s). Fixed: every creator publishes its own NT handle value next to the name (`VPFrameRing::slotHandle`,
   `VPShellOverlaySlot::ntHandle`, `VPShellShadowSlot::ntHandle`, `VPShellFowMaskSlot::ntHandle`, all from reserved words,
   no layout or version change), and the reader duplicates it from the creator (`shell/common/vp_shared_tex.h`) and opens
   it with `OpenSharedResource1`. By name stays the fallback. The v3 hand-over and the bake tap (both off in the shipped
   ini) still open by name.
2. Proton 11 cannot import a fence another process shared: `OpenSharedFence` ends the EXE inside
   `vkImportSemaphoreWin32HandleKHR` (0xC0000028 with old WoW64, an access violation in win32u with new WoW64), so it
   cannot be tried and caught. The ring source asks for `VPSYNC_CPU` by default when ntdll exports `wine_get_version`.
   Update 2026-12-28 [C]: a launcher can now set `VPSHELL_WINE_SHARED_FENCE=1` for a verified backend. On
   SiliconCellar Wine 11.0 (sc-26.3.0-5), stock DXMT v0.80 returns E_INVALIDARG in the x86 premise test;
   a build passing the Metal event name through a shared D3DKMT resource imports the x64 fence successfully.
   This does not change the Proton diagnosis or the explicit CPU setting.
3. DXVK copies the private D32 depth into the slot's R32_FLOAT texture with a draw, which needs the destination to be a
   colour attachment, and a shared image cannot be re-created with that usage: the copy did nothing (`copyImageFb:
   Unsupported images`, every frame; 648 to 2,290 lines a run on beta 4). The ring's depth textures are now also render
   targets, the private depth also a shader resource. **(0862: under Wine only, 17.1; on Windows the bind flags are
   unchanged.)**

Checked 2026-11-28 on Proton 11.0 (RTX 3050 Laptop, NVIDIA 615.78.08), Steam build 26577625, VP 5.5 with EUI, windowed on a
nested X server: a new Tiny Continents game, 10 turns with new WoW64 and 30 with old WoW64, server `result: passed`,
the ring, overlay and shadow opened by handle, 0 `copyImageFb` lines [L, the contributor]. The ring stand-ins under
Proton 11's DXVK: every frame once, resize, close and reopen, slot holds: 0 verify failures [L stand-in, the contributor].

Not a patch fault, noted for stand-in runs: DXVK flushes a deferred clear of a shared image at submission only when
the image is already in a non-default layout, so a frame that only clears the slot (`ring_producer --passes 0`) reads 0
in the other process. With one draw pass every frame verifies. The server never publishes a clear-only frame (a frame
without a field is held, not drawn) [C, the contributor].

### 17.1 What the port changed against the PR, and what each change does on Windows [C, 0862]

Read as untrusted code (no instruction in the PR followed); every hunk checked for its Windows effect:

- **Handle publish** (`vp_frame.h`, `shell_shared.h`, `shell_shadow_tap.h`, `shell_fowmask.h`): each new field takes the
  first reserved words; every old offset and size keeps its `static_assert` and a new one pins the field (ring
  `slotHandle` at 72 of 136, overlay `ntHandle` at 308 of 336, shadow 348 of 368, fog mask 336 of 368). An older
  producer leaves 0 there and its reader opens by name as before. Each creator keeps the NT handle open for as long as
  it publishes the texture, and clears the value under the slot's seqlock before it closes the handle (overlay and shadow
  `ReleaseAll`/`ReleaseSlots`, fog mask `dropSlots`); the ring sink publishes `slotCount = 0` under the ring's seqlock
  before `releaseTextures()` closes them.
- **The reader** (`vp_shared_tex.h` `VPOpenSharedTexture`): `OpenProcess(PROCESS_DUP_HANDLE, creator pid)` +
  `DuplicateHandle` into the reader + `OpenSharedResource1`, then the copy closed; on any failure the old
  `OpenSharedResourceByName`. On Windows this is the mechanism the fence already used the other way round (the server
  duplicates its fence into the EXE, section 2 of `vp_frame.h`), the same user and integrity on both sides, so the
  handle path is the one taken [L, 17.2]. A value can be stale (the creator closed it and the value names something else):
  the ring source re-reads the ring's seq after the opens and drops the generation when it moved; the overlay, shadow and
  fog-mask readers re-snap the slot and keep the bound pair when its epoch or handle changed; every reader still checks
  the opened texture's description. A wrong object gives a failed `OpenSharedResource1` and the name path.
- **The Wine check** (`ring_common.h` `ring::UnderWine`): `GetProcAddress(ntdll, "wine_get_version")`, never present on
  Windows, so the ring keeps fence sync there.
- **Depth slots as render targets: gated by 0862.** The PR made every ring depth texture `SHADER_RESOURCE |
  RENDER_TARGET` and the private depth `DEPTH_STENCIL | SHADER_RESOURCE` on every system. The port sets the two extra
  flags only when `ring::UnderWine()` is true in the server (which runs under the same Wine as the EXE), so under Proton
  the textures are exactly the PR's and on Windows exactly as before: a depth buffer that is also a shader resource can
  lose depth compression on some Windows drivers, and that is a performance claim this ticket would have had to measure
  (D40). Not tested under Wine by 0862 [I: same flags as the contributor's run].
- **Log lines**: the overlay and shadow readers' open line keeps its earlier form and appends the path, `opened (epoch N,
  format 27, 2048 x 2048, 12 mips), by handle` (the PR put the path before the parenthesis, which broke 0858's
  `test_overlay_detail_low_target_installs` regex, 17.2); the ring source's `generation G of pid P opened: ...` line ends
  `, textures by handle|by name`; a failure line is `OpenSharedResourceByName('<name>') failed 0x...` as before, followed by
  `; by handle 0x.. of pid P failed 0x...` when a handle was published.
- Applied on top of 0858's overlay changes (the PR was written before them): the two hunks of `srv_overlay_tap.cpp` that
  0858 moved were placed by hand; the rest applied as written.

### 17.2 Windows check (2026-11-28, the workstation, branch `task-0862-proton-handles` from main 7c39ce15b) [L]

Builds and suites, each through the quiet lock, beside other teams' work on a loaded workstation; driver scripts
`server/evidence/0862/build_0862.sh`, `suites_0862.sh`, `allb_0862.sh` (outputs on `C:/c5-64bit-work/0862/`, not
committed):

| Check | Result |
|---|---|
| `shell/build.cmd` (composite, c5render), `shell/frame/build.cmd`, `server/build_server.py --config release` (server.exe + the proxy, pin a98c277ed; no LTO link) | all OK (11:39-12:3x) |
| `shell/frame/tests/test_ring.py`, every variant | 34 passed (87 s). Kept logs of the every-frame, resize and unopened-names cases: every generation `opened: ... sync fence|cpu, textures by handle` (x86 consumer from the x64 producer); the fake server without handles: `OpenSharedResourceByName('...') failed 0x80070057`, once, as before |
| `shell/tests/test_overlay_tap.py` | 24 passed (8 min) after the log-line change; the first run, with the PR's line form, failed only `test_overlay_detail_low_target_installs` on its regex (the line read `opened by handle (epoch 2, format 27, 1024 x 1024, 11 mips)`): fixed in the reader's line, 17.1 |
| `shell/tests/test_shadow_tap.py` | 39 passed (14 min) |
| `shell/tests/test_fow_models.py` | 32 passed (7 min); every slot open in the kept logs `opened, by handle` (31 lines). A first run beside heavy builds failed `test_patterns_match_in_an_image_of_each_build[4390913]` on its 10 s wait (hook commit took 5.2 s under load; the case reads no shared texture); passed in the rerun |
| `run_all.py` render-host, overlay-reader, shadow-reader, fow-scene, overlay-scene, shadow-ice-scene (4390913 copy) | 283, 41, 40, 3, 3, 6 passed; `run_all: OK`; the two reader suites again with the final line form: 41 and 40 passed |
| Rule A, `run_all.py --only offline-equals-live --sb-timeout-scale 2` (C: library checked, `mods548-vt`) | 18 passed, 0 failed, 0 skipped, 885 s (12:27-12:48, MC-B's grant #20613) |
| Every other builder `tools/exebuild/compiled_by.py` names for the changed sources (`allb_0862.sh`): units, units extras, farm fields, forest, sceneshot, unitfeed, scene bundle, cities, cut tap, decal, ice, logwriter, unit shadow, water, liveterrain, liveterrain derived, extras (run), the proxy's effect_player, route_s and sound_exec tests (VS 2008 toolchain), plus render's `bakecompare` | `SUMMARY 20 linked, 0 failed`; bakecompare linked. The partner-only entries not run (the feed, trigger-emitter and combat-hold tests, the exe_field and pages liveterrain builders) compile none of the changed files |

**Live product game (2026-11-28 13:02-13:22 EST, c5h-55-c, MC-B's grant #20726) [L].** Instance c5h-55-c (VP 5.5 in the mods form, EXE build 26577625), the branch's server build (proxy, server.exe) and shell build (composite)
laid by `research/02-exe-internals/evidence/4967/lay.py` with the helper on (`VP64Options.ini`: `ServerRenderer = 1`, the
other keys at the patch's defaults), `GraphicsSettingsDX11.ini` backed up by SHA-256 and only `OverlayLevel` changed
(ShadowLevel 3, TextureQuality 1), the saves snapped by hash (`saves_snap.py`), save `REL55-TINY_0008`, hidden launch
with a watcher, 120 s watched per arm, the harness's safe stop. Driver `server/evidence/0862/drv_0862.sh`.

| Arm | OverlayLevel | Opens (composite and server logs) | LOUD | Outcome |
|---|---|---|---|---|
| M | 1 (Medium) | ring `generation 1 ... opened: 4 slots 2554x1411 sync fence, textures by handle`; overlay slots 0-2 `opened (... 2048 x 2048, 12 mips), by handle`; shadow slots 0-2 `opened (... format 56, quality 3), by handle`; fog mask slots 0-2 `opened, by handle`; `overlay_tap: INSTALLED`, `first pair bound`, `fow_models: first mask copied` | server and render logs 0; composite 2: `lockstep: held_skip` at frames 25-26 of the load (reasons `fog-no-pair fog-install`, 0 and 62 ms) | alive after 120 s, no box |
| L | 0 (Low) | the same, overlay slots at 1024 x 1024, 11 mips | the same 2 held_skip lines (0 and 39 ms) | alive after 120 s, no box |

The two held_skip lines are the server's hold while the fog installs at the load, logged by every product-path load
(`../03-dll-engine-boundary/ui-lua-lock-holds.md` 6.5: "2 lockstep held_skip at the load, as in every product-path
huge run"); no other LOUD line. Fence sync stayed on (no Wine). After the arms: the ini back by hash (f1d9cf01...),
`lay.py restore ok` (`provision.py verify --quick` ok), the saves verified by hash (47 files, none moved or put back),
the claim released 13:22. Logs on `C:/c5-64bit-work/0862/run/` (not committed).

**Conclusion:** on Windows the port changes only the open path (every shared texture of the ring, the overlay, the shadow
and the fog mask now opens by handle; by name stays the fallback, exercised by `test_ring.py`'s server without
handles) and the readers' log lines; the textures, the sync and the pictures (rule A) are unchanged.

### 17.3 Not verified

- **Proton or Wine itself**: no Linux machine here; the Proton results above are the contributor's. The Wine-only bind
  flags and the CPU-sync switch were not run by 0862.
- The `fence` variants of `test_ring.py` report CPU sync under Wine by design (the contributor's note); not run under Wine.
- The installer under Wine (the contributor did not test it either).

## 18. The ring's CPU-sync fallback is LOUD, with its reason in the logs and the reports (ticket 0875, 2026-11-28)

Epic 0686 F1 (research/08 [frame-rate-phase2.md](../08-performance/frame-rate-phase2.md) 4.1 item 3). Before 0875 a
driver that refused the shared fence moved the ring to `VPSYNC_CPU` with one plain log line on one side; forced on NVIDIA
that costs about +2.8 ms a frame (handover 0.23 -> 3.03 ms, lockstep wait 0.11 -> 2.63 ms, lead-0686), and no report
could show it. Account B, impl-0875, branch `task-0875-ring-cpu-fallback-loud`. No behaviour change: every decision of
fence or CPU is as before; only the reason is carried, logged and reported.

### 18.1 The reason crosses the section [C]

`shell/common/vp_frame.h` `VPFrameSyncWhy` (from reserved words: layout and `VPFRAME_VERSION` unchanged, a side
before 0875 leaves 0):

| value | token (`ring_sync_why=`) | step | code |
|---|---|---|---|
| 0 | `none` | fence in force | - |
| 1 | `config` | `ring_sync=cpu` / `render_sync=cpu` (a choice, not a fallback) | - |
| 2 | `exe_no_ctx4` | the EXE's device answers no `ID3D11Device5` / `ID3D11DeviceContext4` | the QueryInterface HRESULT |
| 3 | `exe_wine` | the EXE runs under Wine/Proton without the shared fence opt-in (section 17) | - |
| 4 | `exe_open_fence` | the EXE's `OpenSharedFence` refused the server's handle | its HRESULT |
| 5 | `srv_no_ctx4` | the server's device answers no `ID3D11Device5` / `ID3D11DeviceContext4` | the QueryInterface HRESULT |
| 6 | `srv_create_fence` | the server's `CreateFence(D3D11_FENCE_FLAG_SHARED)` refused | its HRESULT |
| 7 | `srv_shared_handle` | the server's `ID3D11Fence::CreateSharedHandle` refused | its HRESULT |
| 8 | `srv_duplicate` | `OpenProcess` / `DuplicateHandle` of the fence handle into the EXE failed | GetLastError |
| 9 | `srv_no_exe_pid` | the request named no EXE pid | - |

- The composite writes its reason and code with every request (`VPFramePublish::reqSyncWhy` / `reqSyncCode`, offsets
  184/188, before `reqSeq`). An `OpenSharedFence` refusal is the override's reason and wins over the local one.
- The server answers each generation with the reason in force (`VPFrameRing::syncWhy` / `syncWhyCode`, offsets 104/108,
  under the ring's seqlock): its own failing step, or the request's reason when CPU was asked.
- Text and tokens: `shell/frame/ring_common.h` `SyncWhyText`, `SyncWhyToken`; `SyncWhyIsFallback` is true from 2 on.

### 18.2 The lines [C]

- **Server log** (`ring_sink.cpp`, through `RNote` into server.log and render.log): the generation line gains the reason,
  `ring sink: generation N: 4 slots WxH sync cpu (<step>, hr 0x........) ...`, and the first generation of each distinct
  reason writes `LOUD: ring sync: generation N runs CPU sync, not the fence: <step> (hr|error 0x........; the server's own
  step | the EXE's request named it); the server's whole GPU time of every frame is now on the lockstep chain, about +2.8 ms
  a frame on NVIDIA (ticket 0875)`. The fence back after one: `ring sync: generation N runs the fence again (...)`.
- **shell_composite.log** (`ring_source.cpp`): `ring source: generation N of pid P opened: ... sync cpu (<step>, hr
  0x........)`, and once per distinct reason `LOUD: ring sync: cpu, not the fence (generation N of pid P): <step> (hr
  0x........; found in this process | the server's step, from its answer); ...`. A resize (a new generation with the same
  reason) adds no second LOUD line. The error report already quotes the compositor's last LOUD line (0858).
- **`pacing totals:`** (shell_composite.cpp `PcTotalsLine`, after `qpc_now=`): `ring_sync=fence|cpu|none
  ring_sync_why=<token> ring_cpu_fallbacks=N`, N = generations opened with CPU sync by a fallback in the run (kept across a
  re-made source). `perf/pacing/pacing_report.py`'s parser takes the words as strings.
- `RingSourceStats::cpuFallbacks`, `RingSource::syncWhy()` / `syncWhyCode()`, `RingSink::syncWhy()` /
  `syncWhyCode()` / `cpuFallbacks()`.

### 18.3 The reports [C]

- **Error report** (`proxy/src/proxy_report.cpp` `SystemText`, in the EXE): a last `[system]` line `frame hand-over: ring
  generation N, sync fence (the GPU fence: normal); ...` or `... sync CPU by a FALLBACK: <step> (hr 0x........); about
  +2.8 ms a frame on NVIDIA; M generation(s) with CPU sync by a fallback so far`, asked of the compositor by its new export
  `VPShell_RingSync(char*, unsigned)` (cdecl; 1 = a generation open, 0 = none, the text says why). Without a compositor:
  `frame hand-over: no compositor in this process`; an older compositor: `... has no VPShell_RingSync`. The values are
  copied from the ring source on the main thread once per stats interval (`RingStateCopy`).
- **Diagnostic report** (`vp64helper report`, `proxy/helper/vp64helper.cpp` `CheckRingSync`), after the overlay lines of
  `[system]`: `frame hand-over of the last game (shell_composite.log): <the last "ring source: generation" line>` (or `no
  ring generation in the log`), `  its last pacing totals: ring_sync=... ring_sync_why=... ring_cpu_fallbacks=...`, and
  `  CPU-sync fallback lines (LOUD: ring sync): <n or none>` with up to 3 distinct lines.
- Not changed: the server's EXE-crash report (`srv_exe_crash.cpp`) and `vp64helper status`.

### 18.4 Tests [C; results in 18.5]

- `shell/frame/tests/test_ring.py`: stand-in switches `ring_producer.exe --test-refuse-fence HR` (CreateFence answers
  HR) and `--test-no-ctx4 HR`, `ring_consumer.exe --test-no-ctx4 HR`; results carry `cpu_fallbacks`, `sync_why`,
  `sync_why_code`. New: `test_refused_shared_fence_is_loud_on_both_sides` (DXGI_ERROR_UNSUPPORTED, every frame verified in
  CPU sync, one LOUD line each side across a resize), `test_exe_without_context4_is_loud_on_both_sides`,
  `test_server_without_context4_is_loud`; extended: `test_every_frame_once_in_order` (no LOUD in a configured mode),
  `test_unopenable_fence_handle_falls_back_to_cpu` (reqSyncWhy 4 with the HRESULT),
  `test_fence_requested_by_an_unknown_process_falls_back_to_cpu` (syncWhy 8 and one LOUD line).
- `shell/tests/test_pacing.py` (the v3 host: `ring_sync=none`), `shell/tests/test_join_ring.py` (render host + composite:
  `ring_sync=<sync> ring_sync_why=none|config ring_cpu_fallbacks=0`, no LOUD line).
- `proxy/tools/rt_tests/session_unit.cpp` (`SystemText` ends with the no-compositor line), `proxy/tools/test_vp64helper.py`
  `ring_sync_cases` (a log without ring lines, and one with a CPU generation, two equal LOUD lines and a totals line).

### 18.5 Results (workstation, 2026-11-28 20:41-21:2x, account B; branch `task-0875-ring-cpu-fallback-loud` from main e6603d9dc) [L stand-in]

Each through `quietlock.py run --who impl-0875`, outputs on F: (`F:/c5-64bit-work/0875/`), with impl-0868's game stages
running on the same machine (load):
- `shell/frame/tests/test_ring.py`: 37/37 (80 s). A first full run had 2 of 37 red, both timing under load and both
  passing alone or red on main too: `test_killed_consumer_then_new_consumer` (passed on rerun) and
  `test_wait_ends_at_its_deadline` (ABAB against main's stand-ins built from e6603d9dc: main 23 late ends, branch 16, then
  both green twice: the machine, not 0875).
- `shell/tests/test_lockstep.py -k ring`: 12/12 (66 s), with the new `test_ring_refused_fence_is_loud_in_the_composite`:
  the composite under a server that refuses the shared fence wrote one line,
  `LOUD: ring sync: cpu, not the fence (generation 1 of pid P): the server's CreateFence(D3D11_FENCE_FLAG_SHARED) refused
  (hr 0x887A0004; the server's step, from its answer); ...`, across 3 generations (two resizes), and `pacing totals: ...
  ring_sync=cpu ring_sync_why=srv_create_fence ring_cpu_fallbacks=3`.
- `shell/tests/test_pacing.py`: 7/7 (59 s). `proxy/tools/test_proxy_session.py --only unit`: session_unit 202/202.
  `proxy/tools/test_vp64helper.py`: 297/297 (with the 2 `ring_sync_cases`).
- Builds: `shell/frame/build.cmd` (no warning at /W4), `shell/build.cmd`, `server/build_server.py` of runbook 1.2 on the
  8459e414d pins with the proxy (OK, 199 s; build_proxy 69 s); the 11 other builders of `ring_sink.cpp` (runbook R13 minus `test_render_host.py`): all OK, 21:05-21:31,
  `C:/c5-64bit-work/0875/scripts/builders.sh` (not kept).
- `shell/tests/test_join_ring.py -k server_ring_to_composite_ring` (render_host_test.exe, the real server sink through
  `RNote`, with the composite): 2/2 (fence and cpu): `ring_sync=<sync> ring_sync_why=none|config ring_cpu_fallbacks=0`, no
  LOUD line in either log, also after the composite's end.

**Found live and fixed in the same ticket** [L]: the first lockstep run showed a LOUD line in the producer's (server's)
log at every game's end: when the EXE ends, its fence completes to UINT64_MAX, `tick()` regenerates for the same request,
and `DuplicateHandle` into the ended EXE fails (error 5) -> a CPU generation. Not a fallback: the sink now checks the
EXE's process (`ProcessAlive`: no such pid, or its handle signalled) and writes a plain line `... CPU sync for this
generation (that process has ended)`, no LOUD line, no count. Checked by `test_killed_consumer_then_new_consumer` and
`test_ring_handover_lockstep` (no LOUD line in the producer's log).

### 18.6 Not verified

- A real driver that refuses the shared fence (no such machine; the refusal is the stand-in's test switch) and an AMD
  machine. `srv_duplicate` into a live EXE that refuses (only the ended-EXE form is tested).
- `VPShell_RingSync` called by a real proxy in a game (the proxy's line is tested only in its no-compositor form; the
  composite's values behind it are the ones `pacing totals:` shows in the stand-in runs).
- The ASan variants, a game run (no game was started: MC-B's grant was builds and suites only).

### 18.7 A CPU-sync frame past the 2 s GPU wait is drawn again, not lost (ticket 5167, K55, fork #40, 2026-12-03)

The cause (ticket 5166, [known-crash-causes.md](../06-tooling-and-workflows/known-crash-causes.md) K55) [C]: in CPU sync
`RingSink::end` spun on the frame's `D3D11_QUERY_EVENT` and gave the frame up after `kCpuWaitLimitMs` = 2000 ms
(`abandon()`, `SinkStatus::Error`); `DrawFrame` only counted the error, and `Scene::draw` had already set
`m_lastDrawnStamp = N`, `m_dirty = false`, so `Scene::decide` never returned camera N again. Under exact lockstep the EXE
holds still for frame N (no new camera), so the composite's no-progress rule ended the game at `lockstep_hung_ms` (30 s).
The same code is in the C5 cut 7b58a8214 that 0.1b5h1 was taken from (`kCpuWaitLimitMs`, the `sinkErrors++` paths and
`m_lastDrawnStamp = f.frameId` all present there) [C].

**The fix** (branch `task-5167-cpu-sync-redraw`, 506e14064) [C]:
1. Host (`server/src/render/srv_render_host.cpp` `NotPublished` / `PublishedAgain`): a frame `Scene::draw` drew that the
   sink did not publish (an `end()` other than `Ok` / `DeviceLost`, or a failed scene draw with the device fine) marks the
   scene dirty, so the next pass's `decide()` returns the same camera (`SkipRedraw` does not skip it: `lastDrawnFrameId`
   is still the frame before). The first 3 attempts of an episode skip the 100 ms event wait (a 1 ms wait instead: no
   camera comes while the composite waits for that frame). Lines: `host: frame N was not published (sink end: error): the
   scene is marked dirty, its camera is drawn again (ticket 5167)` once per episode, and `host: frame M published after K
   unpublished attempt(s) in X ms (the episode's first frame N; ticket 5167)` at its end; the summary line counts `not
   published N`. Busy / NotReady before the draw need nothing: `m_lastDrawnStamp` is not set then.
2. Sink (`shell/frame/ring_sink.cpp` `LockstepDeadline`): when the publish block says `lockstep = 1` for this frame id
   (read under its seqlock), the CPU wait runs to the later of 2 s and the block's `deadlineQpc` (exact mode: publish +
   `lockstep_hung_ms`). The bounded mode's deadline is publish + the bound (at most 10 ms), so it keeps 2 s. While the
   wait spins the server's busy watch (0922) reports busy with a moving progress word, so the composite keeps waiting. Lines:
   `ring sink: GPU wait for frame N passed 2 s; the composite waits for it under lockstep: waiting up to its deadline, X s
   more (ticket 5167)`, then `ring sink: GPU of frame N done after T ms (...)`; the failure line gains `after T ms`.
   A wait that reaches the deadline itself still ends the game (busy ends, no frame): a GPU 30 s behind is not covered.
   Since ticket 5927 (2026-12-21) the 2 s and the deadline count the render thread's running time (a standstill inside the
   wait counts 1 s; `ipc/src/run_clock.h`): before, a sleep inside the wait gave the frame up and its redraws had 2 s each,
   which ended the game on a GPU slower than 2 s a frame ([route-s-outer-bound.md](route-s-outer-bound.md) 10.6).
3. TEST ONLY keys (server.cfg; `RingSink::testCpuWait`): `render_test_cpu_wait_fail_at=N` (the sink's N-th CPU-sync wait
   reports its timeout at once), `render_test_cpu_wait_slow_at=N` with `render_test_cpu_wait_slow_ms=MS` (default 2500:
   that wait's GPU counts as busy for MS ms). One `LOUD: TEST SWITCH render_test_cpu_wait_...` line at the sink's creation
   and `ring sink: TEST: render_test_cpu_wait at frame F (CPU wait N): ...` at the hit.

**Tests** (`shell/tests/test_join_ring.py`: render_host_test.exe + the composite, `ring_sync=cpu`, key at wait 200;
exact cases with `lockstep_hung_ms=3000`, `hung_sink_test=1`) [L stand-in, workstation, 2026-12-03, account B]:
- Failing first at 75394c588 (keys and tests, no fix; rt build `C:/c5-64bit-work/5167/rt-main`): `test_cpu_wait_timeout_redraws_the_frame`
  red with `LOUD: lockstep: the server is HUNG: no frame delivered for 3.0 s, heartbeat alive` (K55 on the stand-in);
  `test_cpu_wait_slow_gpu_under_lockstep[exact]` red (frame 315 abandoned at 2000.2 ms of sink end), `[bounded]` red (no
  redraw line).
- With the fix (506e14064): the whole file 7/7 (160 s). Fail case: frame 339's wait failed after 0 ms, `published after 1
  unpublished attempt in 14 ms`, the composite took 339 exactly, hung_ends 0. Slow exact: `passed 2 s ... 1.0 s more`,
  `done after 2500 ms`, sink errors 0, the frame taken exactly (its wait asserted 2.3-3.0 s). Slow bounded: the wait failed
  after 2000 ms, the camera drawn again (the next camera, 1545, published 1 ms later).
- ASan (MSVC `/fsanitize=address` builds: `shell/frame/build.cmd asan`, `build_render_tests.py --asan`): test_ring 46/46 (144 s) and the 3 `cpu_wait` join cases (67 s), 0 ASan reports. The 13 other builders of the changed sources (R13 + `shell/frame/build.cmd`; `test_render_host.py` in rule A) linked: `server/evidence/5167/allb_5167.sh` 1, 2, asan/asant, 16:37-17:09. Rule A (phase 3, alone, 18:07-19:00): render-host 319, scenebundle-programs 5, scenebundle-py 42, offline-equals-live 18, 0 failed, 0 skipped.
- `shell/frame/tests/test_ring.py` 46/46 (135 s, alone). A first run beside a render-test build had 2 red, the same two
  load-sensitive fence-sync cases 18.5 names (`test_killed_consumer_then_new_consumer`, `test_wait_ends_at_its_deadline`).

**Live smoke on the product path** (c5h-55-c, mods55, EXE 26577625, MC-B GO #29054; main's layout by lay.py with this
branch's server.exe and proxy, main's composite with `ring_sync=cpu`, `vpproxy.ini server_cfg_extra`, a fresh Tiny game,
hidden; 2026-12-03 16:48-16:56) [L]: the ring ran `sync cpu (CPU sync configured ...)` at 2554x1411.
- `render_test_cpu_wait_fail_at=600`: `GPU wait for frame 625 failed (0x00000001) after 0 ms`, `host: frame 625 was not
  published ...`, `host: frame 625 published after 1 unpublished attempt in 13 ms`; the composite: 0 HUNG lines,
  `hung_ends=0`, game alive 60 s after.
- `render_test_cpu_wait_slow_at=600 slow_ms=2500`: `GPU wait for frame 625 passed 2 s; ... 28.0 s more`, `GPU of frame
  625 done after 2500 ms`, `busy watch: the render loop was away 2504.9 ms: 20 samples busy, the progress word moved in
  19`; 0 HUNG lines; alive 60 s after.
- Driver: `server/evidence/5167/drv_5167.sh` (README in its header); the instance came back by hash (lay.py restore,
  `VP64` aside and back equal by hash, the auto and auto/prev autosaves made equal to their snapshot: 72 files).

### 18.8 Not verified (5167)

- A real refused fence with a slow GPU (VMware SVGA 3D): the slow frames are the test key's. Why the reporter's GPU took
  1.3-2 s per frame for seconds at a time is not established [I]; see 18.9 for what changed since 0.1b5h1.
- A GPU that stays behind past the whole deadline (30 s): ends the game as before (no change intended).

### 18.9 Regression check against 0.1b5h1 (the reporter: "worked on 0.1b5h1"; ticket 5167 item 6, 2026-12-03)

- **The wait and the lost redraw are not new** [C]: 0.1b5h1 = the C5 cut 7b58a8214 plus 0844, 0736, 9081 and 0850. At
  7b58a8214 `ring_sink.cpp` has `kCpuWaitLimitMs = 2000.0` and the same abandon, `srv_render_host.cpp` the same
  `sinkErrors++`-only paths, `srv_render_scene.cpp` the same `m_lastDrawnStamp = f.frameId` in `Scene::draw`, the proxy
  the same `render_handover=ring` line, and exact lockstep (0691, 2026-11-23) was already the default. The sink commits
  since (0862 Wine handles and bind flags under Wine only, 0875 LOUD reason, 0809 MSAA, 5153 resolve colour) do not touch
  the CPU wait [C, `git log 7b58a8214..bffaf9bd4 -- shell/frame/ring_sink.cpp`]. So on 0.1b5h1 a frame past 2 s would
  have ended the game the same way: what changed is how often a frame got there.
- **0809 (MSAA) is not the reporter's cause, and MSAA off is no workaround** [C]: all three reports' own
  `GraphicsSettingsDX11.ini` say `MSAASamples = 1`, and their render.log tails have no `msaa 1s:` line (written only
  while the ring draws with more than one sample). At 1 sample 0809 draws into the slot directly, as before 0809.
- **What 0809 adds on CPU sync, measured on the stand-in** (`server/evidence/5167/test_msaa_cpu_sync_5167.py`: the join
  path, `ring_sync=cpu`, exact lockstep, 2560x1307 as the reporter, `test_host --scene-msaa 0` (the back buffer =
  MSAASamples 1) against `--scene-msaa 4`, 3 runs each alternating, 10 s each, the server's `host 1s: submit_ms` = scene
  draw to the end of the CPU wait; workstation GPU, 2026-12-03 17:09-17:13, quietlock hold taken with `--overlap`:
  DISTURBED by two other owners' builds and from 17:11 by impl-5169's rule A; records
  `server/evidence/5167/msaa_cpu_sync_2026-12-03.jsonl`) [L stand-in, indicative only]: MSAA off median of the per-second
  means 0.646 / 0.639 / 0.631 ms (max 0.94-1.00 ms); 4x 0.687 / 14.875 / 0.690 ms with the resolve's GPU time 0.066 ms
  (0.217 ms in the middle run, which ran beside the other rule A and is left out). So at 4x 0809 adds about 0.05 ms
  (+7 %) a frame here, all published, all frames exact. The stand-in's world is the synthetic field in one colour; the
  multisampled cost of a real scene grows with its content and is not measured. Not a workaround for the reporter in
  any case (they already run 1 sample). `--scene-msaa 1` (a 1-sample offscreen scene) published nothing on the stand-in
  (no insertion found), so the off arm is `--scene-msaa 0`.
- **What else raised the server's GPU work per frame since C5** (renderer commits `7b58a8214..bffaf9bd4`, 54, read by
  subject; none measured on an emulated GPU) [I]: the reporter's options draw units, cities, landmarks, farm fields and
  combat on the server (`[Renderer]` of the reports' `VP64Options.ini`), and these grew between the cuts (0791 meshes kept,
  0838 prop bones, 0845, 0870 fog cells at FOWLevel 0 only, 0892/0979 road rubble, route S fight work); the reports' terrain
  draw was small (`terrain 1s: gpu_ms=0.034`). On CPU sync the sink's wait also covers the EXE's own GPU work queued on the
  same (emulated) adapter, so a busy spell of the EXE's frames counts too [I]. Which of these made the reporter's frames
  reach 1.3-2 s is not established; with 5167 it no longer matters for the game's survival below 30 s.

### 18.10 Exact waits when Present is suppressed (fork PR #110 by CIVITAS-John, ticket 5712, 2026-12-17)

The contributor's text (commit `Prevent exact frame waits from stalling when Present is suppressed`, taken with
`git am` under the author's name; the review, the workstation's results and what is open follow in 18.10.1 to 18.10.5; his second commit's text is the "Live follow-up" paragraph):

A DXGI wrapper that returns success without presenting can leave the shell's event queries unsubmitted [I].
RingSource::complete polls with DONOTFLUSH. When every slot except the latest is claimed, RingSink::begin
cannot draw the requested frame. An exact wait then prevents the shell from reaching another Present [C].
The symptom is server-hung: no-frame with the server spending the wait in slot selection [I].

Stand-ins on Windows, Radeon RX 7900 XT system, master a545ce0fb, no save: ring_producer and ring_consumer
with matching --sync cpu or fence, consumer --no-present --frames 24 --bound-us 150000 (640x360, four slots).
Without submission both modes delivered four exact frames then missed 20 waits. With RingSource::pollExact
both delivered 24 exact frames and released 24 uses. The test omits readback because mapping can submit work.
After 2 ms the current insertion thread flushes, at most once per exact wait with pending queries and no free
candidate. Bounded waits retain their quiet window. The lockstep line counts these
submissions in ring_exact_flushes. The regression test allows 500000 us per frame for slow machines.
The flush submits work; completion checks still govern reuse [C].

Live follow-up (Steam 4390913): the shell opened the source and waited for frame 205 on different
threads. The opener-only poll recorded zero releases and zero flushes [L]. With --no-present now opening
on a separate thread, fence mode reproduced 4 exact and 20 missed waits. Polling on the serialized
insertion thread delivered and released 24/24 in both modes [L]. Exact waits keep polling every 0.25 ms
even after the bounded deadline; the server may still be waiting for a slot [C].

#### 18.10.1 Review against the exact lockstep (D242, ticket 0691; code read 2026-12-17, the first commit alone) [C]

(The second commit, taken 2026-12-20, changes two points below: the poll and the flush run on the thread of the insertion, not
only on the opener's, and an exact wait polls for as long as it lasts: 18.10.3.)

- **Which frame is waited for does not change.** The flush sits inside the `ready()` predicate's poll step of
  `CompositeSource` (`shell_composite.cpp`, the `if (ring)` branch): `want`, the `src->newest() >= want` test, the
  `LkHeld(want)` test (0691's held frames), `LkExactWait` with its dead and hung ends (0691, 0922, 0997) and the take
  (`acquire(g_ctx, want, f)`) are untouched. `RingSource::pollExact` only adds one `ID3D11DeviceContext::Flush()` on the
  EXE's immediate context after `poll()`; it reads and writes no frame id and releases no slot itself (the release stays
  in `complete()`, `GetData(DONOTFLUSH)` == S_OK). So the composite still waits for the server's picture of the same
  camera, and only a dead or hung server ends the wait.
- **When it fires:** exact mode only (`lockstep_mode=exact`, the shipped default; bounded mode keeps `poll()`), on the
  context's owner thread only (the immediate context is not thread-safe), at most once per wait (`submitted` is local to
  the wait), only with uses pending (`m_pendN > 0`), only 2 ms after the wait began, and only when every slot except the
  ring's `latestSlot` has an open claim (`m_out[s] > 0`), i.e. when the server has no slot to draw the wanted frame into
  (the server never draws into `latestSlot`, `vp_frame.h` slot rule). `latestSlot` is read without the ring's seqlock;
  an aligned 32-bit read, and a stale value only moves the flush to the next poll (0.25 ms later) or adds one harmless
  flush [C].
- **Cost on the normal path:** none measured, and none expected: with a Present every frame the release queries of the
  previous frame are submitted by that Present, the ring has free slots and the condition is false (18.10.2: 0 flushes in
  600 exact-wait frames with Present). A flush that does fire submits the EXE's commands queued so far in the frame a
  little early; it waits for nothing.
- **Why it matters beyond wrappers [I]:** the knowledge base already held the premise: an event query whose commands are
  never submitted stays incomplete under `GetData(DONOTFLUSH)` ([renderer-in-server-design.md](renderer-in-server-design.md)
  4.4 "Event queries need later work to complete", 3302). Any path where the EXE's frame does not reach a Present while
  the composite waits exactly (a wrapper that swallows Present, a capture or overlay layer that does) ends in
  `server-hung: no-frame` after `lockstep_hung_ms` without this flush.
- The 1 s line grows by ` ring_exact_flushes=N` at its end (buffer 256 -> 384 bytes). No parser in the repository reads the
  ring fields strictly: `perf/evidence/0686/m1440/an_m1440.py` takes any `ring_\w+=` [C].

#### 18.10.2 Results on the workstation (2026-12-17 21:1x-21:3x EST, RTX 4080, driver 610.88, task-5712 2e057b4ae) [L stand-in]

Builds: `shell/frame/build.cmd` of the branch (no warning) and a failing-first arm, the same tree with only
`pollExact`'s `m_ctx->Flush()` removed (then `noflush.sh`, since 2026-12-20 `shell/evidence/5712/arms.py noflush`; its counter still counts the flushes it would
have made). Runs: `shell/evidence/5712/standin_ab.sh`, the contributor's commands, 640x360, four slots, both syncs,
interleaved, 3 repetitions; result lines in `shell/evidence/5712/standin_ab_500k.txt`.

| arm, `--no-present --frames 24 --bound-us 500000` | fence (3 of 3) | cpu (3 of 3) |
|---|---|---|
| with the flush (PR) | 24 exact, 0 missed, 24 released, 0 flushes, max frame 16.5-17.4 ms | 24 exact, 0 missed, 24 released, 5 flushes, max frame 46.7-47.1 ms |
| flush removed | 24 exact, 0 missed, 24 released (0 would-be flushes) | **10 exact, 14 missed** (each at the 500 ms bound), 24 released, 16 would-be flushes |

- The stall reproduces on this machine **under CPU sync only**: under fence sync the NVIDIA driver completed the release
  queries without a Present or a flush (the condition never held, 0 flushes in both arms). Why [I]: the consumer's
  `ID3D11DeviceContext4::Wait` on the server's fence at each take likely submits the queued work on this driver; the
  contributor's Radeon stalled in both modes. CPU sync is the Wine/Proton route and the fallback (section 17, 18), so the
  fix matters most there.
- `shell/frame/tests/test_ring.py`: 48 passed (135 s) on the branch's build, the contributor's two new cases among them;
  on the flush-removed build `test_exact_without_present[cpu]` fails (`waits_missed` != 0) and `[fence]` passes, as the
  table: the new test is a failing-first case for CPU sync on this GPU, not for fence sync.
- `--exact-wait --passes 2 --iters 32 --frames 100 --slots N` with Present, N = 2, 3, 4, both syncs, both arms: 100
  exact, 0 missed, 100 released, **0 flushes** everywhere (`standin_exactwait_slots{2,3,4}.txt`).
- The branch's shell build (`shell/build.cmd`, no warning) with `shell/tests/test_lockstep.py -k "ring or exact_"`: 31
  passed (424 s; the stand-in composite with the change, exact and ring cases).

#### 18.10.3 The second commit, read again against D242 and D118 (2026-12-20, task-5712-2 on main 87abd7f81)

PR #110's second commit (2026-12-17 21:33 EST): `RingSource::pollRender()`, the poll on the calling thread; `poll()` keeps the
opener check for callers outside an insertion; `CompositeSource` uses `pollRender` / `pollExact`.

- **Why it is needed.** Before it, `poll()` on a thread other than the opener's only checked the server: no slot was given back, with or
  without a Present (`release()` polls only when 32 uses are pending), so the first commit alone could not help there [C].
- **Which thread may touch the context** [C]. No lock covers the poll and the flush; D3D11's rule for an immediate context does: any
  thread, one at a time. Every insertion runs inside a call the EXE itself makes on that context (`shell_composite.cpp`: the
  `ExecuteCommandList` hook, which sends every other context away at `if (c != g_ctx)`; the clear and bind hooks, only with
  `c == g_ctx`; Present), so the calling thread has the context until the hook returns, and it already draws there. The composite's
  five worker threads make no call on the game's context. In every game of ours looked at, opener and insertion are one thread
  (32 kept `shell_composite.log` files of three test copies, 2026-11-20 to 2026-12-10) [L]; also lockstep-probe.md section 2.
  Not covered by a lock, before the PR and after it: the main thread closing the ring (`LkEnsureSource`, `ResizeBuffers`) while another
  thread waits in an insertion, which would need an EXE that overlaps its frames; none was seen. Since 5712 the composite logs once
  `lockstep: the insertion runs on thread N, the target presents on M`.
- **An exact wait now polls past the bounded mode's deadline** [C]. Before, the poll stopped 0.5 ms before `lockstep_bound_us` (8 ms)
  also in exact mode, so a slot whose use ended later came back only at the next insertion, which an exact wait could hold off.
- **D242** [C]: the frame waited for, the `newest() >= want` test, the held frames and the take are unchanged. **D118** [C]: the dead,
  hung and busy-cap ends are decided in `LkExactWait`, which the poll does not feed; a server that never delivers still ends as before.

#### 18.10.4 Results of 2026-12-20 (RTX 4080) [L]

Builds: frame and shell of the branch, plain and with AddressSanitizer, no warning. Arms by `shell/evidence/5712/arms.py` (the branch's
objects, only `ring_source.cpp` changed): `noflush` = both commits without the `Flush()`; `opener` = the polls back on the opener's thread
(the first commit alone); `main` = both. CORRECTED 2026-12-20: the arms change `ring_source.cpp` only; `shell_composite.cpp` is the branch's in
all of them, so the `main` arm is not main itself: its exact waits still poll past the bounded deadline. All in one GAP, 08:13-09:27 EST, four other GAPs beside it.

**Stand-ins, `--no-present --frames 24 --bound-us 500000`, 3 of 3 each** (the consumer now draws on another thread than it opens):

| arm | fence | cpu |
|---|---|---|
| branch | 24 exact, 24 released, 0 flushes | 24 exact, 24 released, 5 flushes, max frame 48 ms |
| noflush | 24 exact, 24 released | **9-10 exact, 14-15 missed** |
| opener, main | **4 exact, 20 missed, 0 released** | **4 exact, 20 missed, 0 released** |

**The composite in the test host**, `test_lockstep.py -k gets_its_slots_back`, 6 s, exact frames (flushes):

| case | branch | noflush | opener | main |
|---|---|---|---|---|
| no Present, fence | 3751 (0) | 3683 | 3656 | 3711 |
| no Present, cpu | 2417 (605) | **153** | 2323 (581) | **153** |
| no Present, second thread, fence | 3282 (0) | 3177 | **3, hung** | **3, hung** |
| no Present, second thread, cpu | 2178 (544) | **154** | **3, hung** | **3, hung** |
| Present, second thread, fence | 3129 (0) | 2541 | **3, hung** | **5, hung** |
| Present, second thread, cpu | 3144 (0) | 3091 | **5, hung** | **3, hung** |

- **The thread is the larger half of the fix**: with a source opened on one thread and drawn on another, main hangs even WITH Presents.
- **The flush matters under CPU sync without a Present**: 16 times the frames. The composite does not hang there without it, so the case
  checks the pace (more than 400 exact frames); with that check `noflush` fails 2 of 6, `opener` 4, `main` 5, the branch 0.
- With Presents the flush never ran (0 in every case of both tables and in 600 stand-in frames with 2, 3 and 4 slots).
- Suites: `test_ring.py` 48 passed plain and under ASan; `test_lockstep.py -k "ring or exact_"` 37 passed plain; `-k ring` under ASan: 18
  cases, each passed, over two runs; no ASan report. Two tests started their host before the ASan stand-in server served the section and
  counted dead ends (`frame section magic 0`): `wait_served()` in `test_lockstep.py` ends that race.
- **Missed waits with a Present** [L]: the repeats of the stand-ins with Presents missed 43 of 2,200 waits on the branch (12 of 22 runs) and
  21 of 2,100 on the `main` arm (6 of 21), at a test bound of 500 ms, 0 flushes, at most 3 of 4 slots pending, the branch first in every round.
  This is **not explained by the change**: with a Present, one thread and no flush both arms run the same code but for one comparison of
  thread ids [C]. It is not a pass either. The registered repeat (`shell/evidence/5712/repeat5712.py`: alternating order, the product's
  30 s bound, the rule committed before the run) ended **UNDECIDED** in round 3 of 16 by a fault of the script (see its history); its five
  whole pairs: no wait gave up in either arm (D242), late frames (over 100 ms) 12 on the branch and 11 on the `main` arm of 1,500 each.
- **Where the pauses come from** [I]: writes to F:. That morning F: took 0.3 to 1 s a request. All runs with misses, and the one ASan run with a
  hung end after 3.0 s, kept their logs on F:; the sampler `shell/evidence/5712/threadstate.py` saw both stand-ins in kernel waits
  (WrResource, Executive), never READY (starved), and stood still itself, its output on F: too. On 2026-12-17 the same runs on C: missed none of
  1,200. (Corrected the same day: first taken for pauses of the whole machine.) Keep the logs of anything timed off a busy drive.

**Live** [L] (2026-12-20 09:49-10:23 EST, `shell/evidence/5712/live5712.sh`, c5h-551-a, hidden, VP 5.5.1 with 0.1b9h2's standard files laid
by hash, save C5762-B, T350, fence sync, the harness's 30 fps cap; one launch an arm, only the composite changed; predictions written before):

| arm | exact | older / hung / dead | given back | flushes | before the turn step |
|---|---|---|---|---|---|
| arm `main` (see the correction) | 7,733 | 0 / 0 / 0 | 7,732 | 0 | 143 s: 31 presents/s, worst frame of a second 35.9 ms (median), wait 0.75 ms |
| branch | 8,382 | 0 / 0 / 0 | 8,381 | 0 | 165 s: 31 presents/s, 35.5 ms, wait 0.79 ms |
| branch, `present_skip_test=1` | 19,833 | 0 / 0 / 0 | 19,832 | 0 | 66 s, no cap without a Present; a turn ended, 350 to 351 |

- Opener and insertion were one thread in all three. Not shown live: the flush at work (fence sync on this GPU needs none), the CPU sync
  route, and a turn end in the first two arms (the script's end-turn call was wrong, then blocked by an empty production queue).
- Pictures: two shots of one launch differ in 11.3-11.5 % of the pixels by more than 16 (animation), `main` against the branch in
  16.9-19.8 %. By eye the rest is farm buildings, field styles, routes and tree layouts, which the EXE draws at random on every load
  (terrain-decals.md 2.2 and 2.4, trees.md). So the pictures show no fault, and they cannot prove equality pixel by pixel.

**Live, main itself against the branch** [L] (2026-12-20 14:33-14:46 EST, `TRUNK=1 live5712.sh`, the same copy, save and cap; main's composite =
arm `trunk` of `arms.py`, `shell_composite.cpp` and `ring_source.*` of 87abd7f81; one launch an arm, a turn ended in both; the prediction was
committed before as 26e0a2bee and held):

| arm | exact | older / hung / dead | given back | flushes | waits | before the turn step |
|---|---|---|---|---|---|---|
| main itself | 4,749 | 0 / 0 / 0 | 4,748 | none exist | 1,729, mean 1.45 ms, longest 80.7 ms | 57 s: 31 presents/s, worst frame of a second 36.4 ms (median) |
| branch | 5,098 | 0 / 0 / 0 | 5,097 | 0 | 1,747, mean 1.54 ms, longest 74.6 ms | 67 s: 31 presents/s, 36.6 ms |

- The code differs here only in waits past 7.5 ms, which go on polling (`GetData` every 0.25 ms). Seconds with a p99 wait past 7.5 ms: 4 of 161 on
  main, 10 of 173 on the branch. Frames over 60 ms while panning and zooming: 1 against 5; in the morning's pair (arm `main`, the same
  polling in both) 3 against 1. No pattern, and one launch an arm is too few to exclude a small difference in hitches.
- The branch's longest frame, 137 ms at the turn step, was no wait of the ring: the longest wait in that second was 2.4 ms.

#### 18.10.5 Not verified

- A difference in rare hitches smaller than the launches above can show (see the last table), and frame times without the 30 fps cap.
- The contributor's own wrapper was not run here; the composite's test key `present_skip_test=1` stands in for it.
- Why the fence route needs no flush on NVIDIA (the `Wait` submission, 18.10.2) is inferred, not traced.
- Why the EXE opened and inserted on two threads in the contributor's run is not known; no game of ours did.

## 19. The unit filter's latch across a freeze of the EXE: the 1-s clear makes one frame drawn twice (ticket 5886, 2026-12-20)

Written 2026-12-20 by impl-5886 (account B), branch `task-5886`, from code reading and the kept compositor log of 5547's arm A; no
build, no game. The design with its estimate table: `server/evidence/5886/DESIGN.md`. Corrects the cause named in
wonder-placement.md 7.10.11 (the heartbeat rule).

### 19.1 The cause `[L, C]`

- **Seen** `[L]` (`F:/c5-instances/c5h-551-b/.../Logs/VP64/old/20261220-110526/shell_composite.log`, VP 5.5.1, EXE 26577625, 5547 arm A,
  save S5547LIVE): a back-buffer dump held Present D 10.6 s (10:48:08.7 to 19.314); the control thread logged at 10:48:10.880
  "unit_filter: no Present of the target for 1 s: the latch is cleared"; the one frame after it (Present D+1, 19.360) dropped no unit
  (`dropped=0`) and 0 of 27 landmark instances, while the server drew that frame from tap D (exact lockstep): every unit, city and
  landmark twice; in the next second the 0788 hold passed 53 model draws once more (the EXE's form alone for a frame). The same line at
  the next dump (10:48:23.755). `ignored_stale=0` and `latched=0x17` throughout: the heartbeat rule did not fire.
- **The rule** `[C]`: `UnitFilter_ControlTick` (`shell/composite/unit_filter.cpp`, about line 4722; the control thread's loop in
  `shell_composite.cpp` about line 7032, `Sleep(500)`) clears the latch (`g_dropNow`, `g_setNow`, the mask bits, the model bits
  `g_mDropBits`) when the last latch (`g_latchQpc`, taken in `OnPresent`) is older than 1000 ms. Since epic 0040 (35d68822b,
  2026-11-17). Its purpose (`unit_filter.h`): "no Present of the target meanwhile: the Present hook switched off, the target gone".
- **How short a freeze** `[C]`: a stop of the EXE's main thread of 1.0 to 1.5 s or more between a Present's latch and the next frame's
  draws, whatever stops it (a long EXE frame, a step inside the Present hook after the latch, a stop of the machine). The server's
  heartbeat plays no part. Long frames are common enough: 7577 ms with the same line in 5728's copy (2026-12-18 08:09:26.481), 5670's run
  2026-12-17 18:15:30.895; `ft_max` 27386 ms in 5547's arm A.
- **The heartbeat rule** (`OnPresent`, about line 4540) `[C]`: after a freeze of the EXE alone it cannot fire (ticket 0997: a gap of over
  1 s between two Presents is a thaw, and the age counts from it). Under exact lockstep it can fire only when a server render-loop pass of
  over 1 s without a busy beat began before the EXE's previous Present (a narrow window), and in frames not waited for (held, without
  UpdateViews, not the map, a load's end) after a pass of over 1 s. Not seen in 5547; unchanged by the design.
- The server's model writer (`srv_models_mode.h`, no tap frame within 500 ms of step time) kept its bits through both freezes
  (latched word 0x17 at Present D+1): a frozen EXE publishes nothing new and the tap stays caught up.
- **Concerned** `[C; I marked in the design]`: every bit of the latch: units and unit shadow masks (one frame twice) and cities and
  landmarks (one frame twice, then one frame the EXE's form alone, the 0788 hold). Visible where the server's form differs from the EXE's:
  WonderPlacement's moved wonders, RoadLayout's moved bridges, units in mid-move or placed otherwise, the other server-drawn extras.

### 19.2 Keep, not wait; the design `[I, design]`

- Keeping the latch over a freeze is right for a live server: under exact lockstep (D242) frame D+1's insertion waits for the server's
  frame D+1, drawn from tap D, which holds every object the latch drops. A wait in Present would be a second wait beside the insertion's
  one; rejected. D118: a server that died or hung during the freeze must still get the clear, so the keep checks the server first.
- **Design A (recommended, 10-13 h):** the tick keeps the 1-s age as its first condition and clears only when a premise of the latch has
  ended: (1) the draw counters moved in each of the last three ticks with no Present of the target (a lost or switched-off Present hook,
  frames presented elsewhere; a frozen EXE draws nothing); (2) the target dropped, a chain waiting for adoption, or another chain presented
  since the latch; (3) the composite or the filter switched off; (4) the server not live by the latch's own rule (one shared function),
  its age counted from the later of the heartbeat and the control thread's own thaw. Else the latch is kept, with a line and the counters
  `kept_by_tick` / `cleared_by_tick`. Failing-first host cases: `--stall 8:before` with a heartbeat thread during the stall keeps (main
  clears); without the beat, with draws during the stall, with another chain, with a live switch-off it clears as today.
- **Alternative B (5-7 h):** under `lockstep_mode=exact` the age limit is `lockstep_hung_ms` (30 s) instead of 1 s. Risk: a lost Present
  hook or frames on another chain keep the drops up to 30 s.
- Not chosen: a wonder-only exception (7.10.11), a longer `stale_ms` (not the cause).

### 19.3 Design A built: the latch kept while what it relies on lives (ticket 5889, 2026-12-20) `[C; L stand-in]`

Written 2026-12-20 by impl-5889 (account B), branch `task-5889` from origin/main 027924c53. Code and offline tests only; the live
proof is ticket 5890. No server, DLL or option key (a fault fix of the base product, D255).

- **The tick** (`shell/composite/unit_filter.cpp` `UnitFilter_ControlTick`, control thread, every 500 ms): the 1-s age of the last
  latch stays the first condition. A latch older than 1 s is then cleared only when, checked in this order:
  1. `drawing`: the filter's draw counters (every draw entry of every context, plus the untracked ones) moved in each of the last three
     ticks with no latch between (the Present hook lost or off, frames presented elsewhere). A frozen EXE draws nothing; the one frame
     after a freeze moves them in at most two ticks.
  2. `target`: `UnitFilter_PremiseEnded(why)` was called since the latch. `shell_composite.cpp` calls it in `DropTarget`, in
     `OnSwapChainCreated` (a chain created through the factory now waits for adoption), at every Present of another swap chain, in
     `CloseFrameSection` (when the frame section was mapped) and before the main section is unmapped (section change). A creation is
     taken as an event, not a state: a chain that was pending before the latch had the target present after it.
  3. `switched`: the control thread's newest config (`mode == composite` and not `g_disabled`, `unit_filter`, `model_filter`) or the
     hook switches `g_swOn[SW_UNITS]` / `g_swOn[SW_MODELS]` (as `ApplySwitches` wrote them) differ from the values the latch was taken
     under (`UnitFilterTick`, filled by `UnitFilterTickNow` in `shell_composite.cpp`).
  4. `server-<reason>`: the server is not live by the latch's own rule. The liveness code of `OnPresent` is now one function,
     `Liveness` (section, magic, mode block writer pid, ring state, heartbeat against `stale_ms`, `compositeOn`), used by the latch
     with the main thread's thaw as before and by the tick with the inputs of the last latch (main header, ring flag, frame-section
     server block, `stale_ms`) and the control thread's own thaw (`lkhung::Thaw` over the ticks: a gap of over 1 s between two ticks is a
     stop of the whole process, and the heartbeat's age counts from it). The tick's read runs under `__try`: a mapping closed under it
     reads as no section (the composite calls `UnitFilter_PremiseEnded` before every unmap, and the tick checks the call count again
     after the read).
  Otherwise the latch is kept: one line per kept latch, at most 20 per process (`unit_filter: no Present of the target for N s, the
  latch kept: the target, the hooks and the server unchanged (...; ticket 5889)`). A clear re-checks that no Present latched meanwhile
  (the latch's QPC unchanged) and logs `unit_filter: no Present of the target for N s: the latch is cleared: <reason> (every draw passes
  until the next Present; ticket 5889)`; it now also logs and counts a clear of the model bits alone (before 5889 that one was silent).
  The tap mark of 5728 (`VPMTAP_LATCH_CLEARED_*`) is set only by a real clear, as before.
- **Counters**: the `unitfilter 1s:` / `totals:` lines gain `kept_by_tick` (latches the tick kept at least once), `cleared_by_tick`
  (latches it cleared) and `tick_clear` (the last clear's reason: `none`, `drawing`, `target`, `switched`, `server-<stale|pid|...>`),
  before ` progs `.
- **No second wait** (D242): nothing in Present waits; the keep only leaves the latch as it was. D118: a dead or hung server still
  clears by condition 4, now when its heartbeat is over `stale_ms` old (before: when the latch was over 1 s old), at most one tick
  later than before.
- **Host and tests**: `shell/tests/unit_filter_host.cpp` gains `--stall-ms N` (default 1800, the old stall), `--stall-beat` (the
  heartbeat every 100 ms during the stall), `--stall-draw` (the unit cells drawn on the immediate context every 100 ms during the stall,
  no Present), `--stall-other-chain` (a second swap chain, own window and device made before the composite loads, presents once 300 ms
  into the stall) and `--stall-ini KEY=VALUE` (written into the composite's ini 300 ms into the stall). New cases, all with a 3-s stall
  in frame 8: `test_model_filter.py` `test_freeze_keeps_the_latch[before|after]` (word 7: units, cities, landmarks), `test_freeze_clears_when_the_server_is_silent`,
  `test_freeze_clears_when_drawing_on`, `test_freeze_clears_on_another_chain`, `test_freeze_clears_when_switched_off`
  (`unit_filter=off`); `test_unit_filter.py` `test_freeze_keeps_the_latch_units[v3|ring]` and `test_freeze_clears_for_a_silent_server_units[v3|ring]`.
  `test_one_second_rule_marks_the_tap` (5728) is unchanged: without the beat the stand-in's heartbeat ages through the 1.8-s stall, so
  the tick still clears and marks (condition 4, at the first or the second tick past 1 s).
- **Results** (workstation, 2026-12-20 21:55-22:4x EST, account B, GAP on 0136 under DESK OVERRIDE #53867; branch `task-5889`
  50f1cda8b's code; chain and log in `server/evidence/5889/`) `[L stand-in]`:
  - failing first: main 027924c53's `unit_filter.cpp`, `unit_filter.h` and `shell_composite.cpp` with this branch's host and tests,
    `-k "freeze_ or one_second_rule"`: the 10 new cases FAILED, the two 5728 cases passed (62 s);
  - this branch, `test_model_filter.py` + `test_unit_filter.py`: 260 passed in 629 s plain, 260 passed in 710 s ASan (no ASan report);
  - `test_lockstep.py -k "exact_ or stall"` (plain): 26 passed in 424 s;
  - `test_proxy_rt.py --only-shell` (shell_unit and the loader cases) on `build_server.py` from this tree (5876's std pin source
    `90095357a` and its deps, read only; 156 s): 151/151 checks passed (81 s).
  The chain and its log are kept in `server/evidence/5889/` (`chain.sh`, `chain.log`).
- **Not proven**: the live freeze (5890); condition 1 against a real lost Present hook and condition 2 against a real resolution change
  are proven by the stand-in only; a server that dies during a freeze is proven by the stand-in's silent heartbeat only.

### 19.4 The live proof: ten freezes of 2 s in the running game (ticket 5890, 2026-12-21)

Written 2026-12-21 by impl-5890 (account A), branch `task-5890-latch-kept-live-proof` from main 22826fa1a; kit in `server/evidence/5890/`.

- **Set-up**: oldpc, copy `tb2-551` (VP 5.5.1, EXE 26577625), TB_GRANT #54337. One headed testbed job per arm (`submit5890.sh arm A|B`,
  `job5890.py`, which is job5522's arm m with job5827's popup clear and ticket 5770's list of the whole copy by SHA-256): 0.1b9h2 for
  VP 5.5.1 laid silently, the arm's `shell_composite.dll` laid by hash over it (the m set), `[Extras] EnableVisualAdditions = 1` and
  `WonderPlacement = 1`, `lockstep_csv = 1`; the save S5670LIVE (f758c757...) with `server/evidence/5547/wonders5547.lua` run once in
  game (S5547LIVE). The arms differ only in the composite: B = main 22826fa1a (with 5889), A = the same tree with 5889's three composite
  files from 9df7ccb84^ (`build5890.sh`; A's DLL has no `kept_by_tick` string). The server, proxy and helper are 0.1b9h2's (cut 51ff1e4a6,
  not main): the section protocol between them is additive (version 3, single bits, `shell_shared.h`), and both arms share it.
- **The freeze**: a Lua chunk queues a function on `Events.LocalMachineAppUpdate` (the EXE's main thread) that spins 2.0 s on `os.clock`;
  0.9 s after the channel's answer the job writes the composite's trigger file `shell_composite.shot` (taken by the control thread within
  500 ms, the dump made in the Present detour), so the dump is the first frame presented after the freeze. The lockstep CSV's
  `present_qpc` shows the stop (a gap of at least 1.8 s) and the dump line `shot: wrote ... frame N` names the frame (both count
  `g_frameIndex`). Ten freezes, 6 s apart, the camera on the first moved wonder of class 4; two rest dumps before. Arm B then ends the
  EXE's own `VP64Server.exe` 1 s into a 4-s freeze (D118).
- **The rule** (written before the results, `judge5890.py`): B passes with at least 9 of 10 freezes counted (gap and first-frame dump),
  a `latch kept` line per counted freeze, no clear but the server's end, `kept_by_tick` >= the counted freezes and `cleared_by_tick` 0 before
  the end, and the server's end cleared with a `server-*` reason, the EXE ended by itself and the patch's popup seen. A shows the fault with
  9 of 10 counted and a `latch is cleared` line per counted freeze. Pictures: each dump against the rest dump, reported and looked at.
- **Results** (2026-12-21 15:11-15:34 EST; jobs 20261221-151102-106f arm A, 20261221-152454-5faf arm B, both exit 0 with the whole
  copy's SHA-256 lists equal before and after; numbers in `server/evidence/5890/results.txt`) `[L]`:
  - **A Lua chunk stops the EXE's main thread** `[L]`: each chunk spun 2.000 s (its own `os.clock`); the lockstep CSV shows a gap of
    2031-2036 ms between two Presents at each of the 20 freezes, and every dump is the frame right after its gap (20 of 20 counted).
  - **Arm A (without 5889) shows the fault**: the old line `no Present of the target for 1 s: the latch is cleared` in every freeze
    (logged in the same control tick that took the shot trigger), no kept line; every first frame after a freeze shows Stonehenge at BOTH
    spots (the EXE's model at its stock spot beside the server's moved one) and the units twice: the stock-spot box differs from the rest
    dump in 5611-6222 px (more than 10 levels) against 110 px between the two rest dumps.
  - **Arm B (with 5889) passes**: `no Present of the target for 1.0-1.5 s, the latch kept: the target, the hooks and the server unchanged
    (units dropped, model bits 0x6; ticket 5889)` once per freeze (latched word 0x17), `kept_by_tick=10 cleared_by_tick=0 tick_clear=none`,
    no clear; every first frame after a freeze shows one Stonehenge and the units once (box 336-2567 px against 1469 between its rest
    dumps, which are not dimmed: animation; looked at in the crops `sheet5890.png` of the Visual Checks feed).
  - **D118** `[L]`: arm B ended the EXE's own `VP64Server.exe` 1 s into a 4-s freeze; the latch was kept at 1.2 s and cleared at 2.2 s,
    `the latch is cleared: the server is not live (stale)`; the EXE ended by itself 4.0 s after the server, and the patch's popup ("Vox
    Populi 64-bit patch: error report", `server-death: Disconnected`, a report folder) came; closed by `patchpopup.clear` after the game's end.
    The composite's last `unitfilter` line came before that clear (the process ended first), so `cleared_by_tick` stays 0 in the log.
  - LOUD lines: the two `lockstep: held_skip` at the load and render.log's `the scene pass's store drew N instance(s)` (27 and 38) in both
    arms alike; nothing of the latch.
- **Not shown live**: RoadLayout's bridges (none in view; they are landmark rows, the bit 0x4 that the latch kept whole here, by
  landmark-renderer.md's pontoon line `[I]`); HiddenEmbarks, FixAirBases and the farm buildings (none in the scene at turn 0); the frame
  after the first (the 0788 hold, "the EXE's form alone"): the dump takes only one frame, and that frame follows from a latch never cleared
  (`[C]` from `OnPresent`, `[L]` counters). The server, proxy and helper were 0.1b9h2's, not main's. Arm A's pictures carry the save's
  "Ruins Explored!" popup (arm B's job closed popups first, D114). The picture measure was chosen after arm A's first picture.
