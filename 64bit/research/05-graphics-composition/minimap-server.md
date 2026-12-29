# The server draws the minimap (epic 0377)

## 1. Milestone 1 premises (R1, ticket 5200)

Run 2026-12-01 02:28-02:56 EST by lead-0377-w1 (account B) on c5h-a under MC-B's GO #25155; no product code. All
results below are **[L]**, one run per launch, unless marked otherwise.

**Summary.** The EXE's Minimap system keeps its texture and its broadcast with view bit `0x80000` cleared, but the
click mapping and the ping go with the render:

| premise | verdict | fallback of the brief that applies |
|---|---|---|
| M1 (bit cleared: no render, texture kept, broadcast, clicks) | **partly fails.** Render stops [L]; texture kept: the panel keeps the last drawn picture (frozen) when the bit is cleared after a render, and is dark when it is cleared from the load [L]; the broadcast is still answered [L]; clicks still raise `MinimapClickedEvent` and move the camera **only with a view rectangle the render made earlier**: cleared from the load, no click moved the camera [L] | M3b's: the server must keep the EXE's view rectangle current (or let the render run once per box change), or M1's: render on and copy over it. Back to the MC (brief section 3) |
| M3 (clicks from the map size alone) | **fails, as expected**: clicks map the panel onto the EXE's explored box, padded and fitted to the aspect, not onto the map | section 4.4 as answered by the MC (C1 Q3): the server's view follows the EXE's box (0727-corrected) |
| M3b (with the bit cleared, the click mapping follows the box as it grows) | **fails**: after a reveal with the bit cleared the clicks keep the old box; when the bit is set back, the next render takes the new box and the clicks follow it | the server must keep the EXE's view rectangle current, or clicks drift: back to the MC |
| M4 (pings drawn by the render and gone with it) | **holds**: the ping blinks with the bit kept, is absent with it cleared, and is back when it is set back | nothing to do (the server draws the pings, section 4.5) |

### 1.1 Set-up

- Instance c5h-a (EXE build 4390913: PE stamp 0x546CD0A8 checked before each launch), VP 5.4.8 + EUI,
  2554 x 1411 client, the panel 320 x 190 at 2225,1217 of it. For the run the player DLL was the VP 5.4.8 tag
  (sha256 262aee88...); the instance's own DLL (3c2f47da...) was put back after it and checked by hash.
- Product layout: the beta 5 std 5.4.8 release installer `VP64-Patch-0.1b5-std-only-for-VP5.4.8.exe` (sha256
  830026e4...), installer defaults, no option edited (ServerRenderer = 1, [Extras] FixMinimapUnexplored = 1 default),
  laid and removed by `run_installer.py` (removal: 0 differences outside run outputs).
- Save: 0552's `C5H-0552-T0` (79196993...) was no longer on the workstation (its work folders were cleared; F: holds only
  its pictures), so the first launch started a **new Small Continents game** (`server/evidence/0683/prep_0683.py new`:
  cp, vp, eui, 4 AIs, quick speed; 66 x 42, wrapping) and saved it at turn 0 as `C5H-0377-R1-T0` (sha256
  c2ccbc4f...); the other two launches loaded that save by hash. At turn 0 the EXE's box of explored plots is
  low 56,26 high 61,33 (6 x 8 plots of 66 x 42; 2740 of 2772 cells unexplored).
- Launches, each with the harness stop at its end (no box, no crash in any):
  - **ctl** (02:30-02:39): the product as installed; view bit `0x80000` kept (vpproxy: `config 0xffec3f67 ...
    view 0xffffffff -> 0xffcc3f66`, then `0xffcc3766`).
  - **clr** (02:41-02:46): the same plus the test switch `crashlogs\viewmask.enabled` = `clear=0x80000` at boot
    (vpproxy: `keep=0x00000000 clear=0x00080000 (test switch ...)`, `view ... -> 0xffc43f66 (cleared 0x003bc099)`,
    later `0xffc43766`: bit `0x80000` cleared from before the first frame).
  - **mid** (02:48-02:54): the test switch at boot with `clear=0x0` (nothing extra cleared: the picture equals ctl's),
    then `clear=0x80000` written while the game runs (`clear changed: 0x00000000 -> 0x00080000` 2 s later), then
    `clear=0x0` again (`set back 0x00080000: view 0xffc43766 -> 0xffcc3766`). The proxy re-reads the marker every 2 s
    only when the test switch was on at boot (`proxy/src/proxy_shell.cpp` `Mask::OnUpdate`, `MARKER_EVERY_MS`) [C by
    reading; L for the lines above]. No build switch gates the marker: the release proxy honours it [L].
  - The marker was absent before the run and `crashlogs\viewmask.log` was backed up (sha256 05092144...); after the
    run the marker is absent again and the log restored by hash. Saves restored by hash (`saves_snap.py`), `provision.py
    verify --quick` ok, `cli.py leftovers` clean, c5h-a released 02:56 (post #25227 on 0136).
- Driver (`server/evidence/5200/`): `drv_0377_r1.sh` (phases), `run_arm.sh` (ctl / clr end to end), `run_mid.sh`
  (the live clear and set-back), `r1_probe.py` (panel crops, 9 clicks with the hex under the centre, ping sampling),
  `r1_models.py` (least-squares click fit against the two models), `r1_setup.lua` (units asleep, counters on
  `Events.MinimapTextureBroadcastEvent` and `Events.MinimapClickedEvent`), `r1_request.lua`
  (`UI.RequestMinimapBroadcast()` on the main thread), `r1_read.lua` (`UI.GetMouseOverHex()` with the cursor posted to
  the client's centre, the counters); 0552's `mm_block.lua reveal` and `mm_cells.py` (the box, read only).
- Clicks: posted, client fractions (`tools/harness/input.py`), at panel fractions; 1.5 s, cursor to 0.5,0.5, 0.7 s,
  then the hex under it. The hex under the centre sits about -1..-2 plots from the look-at point (0177's offset), so
  differences of 1-2 plots are not model errors.
- Pictures (Visual Checks, issue 0377, all DIAGNOSTIC, D112; files under F:/c5-64bit-work/0377/w1/shots, not in git):
  PrintWindow captures; flat grey (84,84,84) and cloud-only frames are the joined window's glitch frames (E9) and are
  not counted.

### 1.2 Results

**M1: the system with bit `0x80000` cleared.**

| launch, moment | panel | broadcast (`RequestMinimapBroadcast` -> counter, args) | clicks |
|---|---|---|---|
| ctl, load and after clicks | drawn: the explored box zoomed in (the parchment for unexplored, the camera frame trapezoid); `vc-20261201-023648-workstation-7b2d` | 0 -> 1, `1931 320 190 3` (handle, width, height, paddingX) | move the camera (below) |
| clr, load | dark (about RGB 20,24,26, no picture, no frame) in every non-glitch frame; `vc-20261201-024429-workstation-e35d`, `-024453-workstation-b3a3` | 0 -> 1, `1931 320 190 3`; again after the reveal 1 -> 2 | **none moved the camera**: 18 clicks (9 at turn 0, 9 after the reveal), the hex under the centre stayed 59,29; `vc-20261201-024425-workstation-96d5`, `-024521-workstation-56cb` |
| mid, bit cleared live after a drawn frame | **frozen**: identical (100.0 % equal pixels) before and after 9 clicks and after the reveal, the camera frame does not follow the camera; the selected unit's white dot frozen on; `vc-20261201-025130-workstation-bb45`, `-025235-workstation-02b2` | 0 -> 1, `1931 320 190 3` | raise `MinimapClickedEvent` (counter 10 -> 27, its arguments are panel pixels: 0.40,0.25 of 320 x 190 gave `128 47`) and **move the camera with the turn-0 mapping** (below) |
| mid, bit set back live | drawn again, with the box after the reveal (the start area left, the revealed block right); `vc-20261201-025348-workstation-49f3` | - | follow the new box (below) |

- The bridge's `minimap` record count was not read: vpproxy's `ui bridge: gen ..., records ... minimap N` line did
  not appear in any launch (it is written every 3600 Updates, and no launch logged one; not investigated). The
  game's own event, counted in the `InGame` state by `r1_setup.lua`, is the evidence for the broadcast.
- What the texture holds with the bit cleared from the load is the panel's own picture of an undrawn texture (dark);
  whether it is the EXE's cleared target or never-written memory was not read (R2 logs the desc).

**M3: what a click maps to (bit kept).** ctl at turn 0, 9 clicks on the inner grid (panel fractions 0.40/0.50/0.60 in x,
0.25/0.50/0.75 in y), each moved the camera; mid's 9 clicks before the clear gave exactly the same hexes:

| fx, fy | 0.40,0.25 | 0.50,0.25 | 0.60,0.25 | 0.40,0.50 | 0.50,0.50 | 0.60,0.50 | 0.40,0.75 | 0.50,0.75 | 0.60,0.75 |
|---|---|---|---|---|---|---|---|---|---|
| hex under the centre | 57,32 | 59,32 | 60,32 | 57,29 | 58,29 | 60,29 | 57,27 | 58,27 | 60,27 |
| map model (fx * 66, (1 - fy) * 42) | 26,32 | 33,32 | 40,32 | 26,21 | 33,21 | 40,21 | 26,11 | 33,11 | 40,11 |

- Fit (`r1_models.py`): hex_x = 50.9 + 15.0 * fx, hex_y = 34.3 - 10.0 * fy: the panel centre maps to 58.4,29.3 = the
  box's centre (58.5,29.5), and the panel spans **15 x 10 plots** for a 6 x 8 box: the box padded and fitted to the
  panel's aspect. The map model (centre 33,21, span 66 x 42) is off by 25 plots at the centre. **The click handler maps
  by the EXE's explored box (M3 fails, the expected case).** 0177's huge-map reading (2.5 px per plot = the map width)
  is the same rule on a map whose box was nearly the whole map.
- The first ctl click round (`vc-20261201-023513-workstation-0d39`) clicked the corners and edge midpoints (fractions
  0.04/0.5/0.96): at turn 0 those are unexplored plots and **the camera did not move for any of them**: a click on an
  unexplored plot of the panel does not move the camera (as `UI.LookAt` does not go to an unrevealed plot, 0683).
- After the reveal (ctl and mid set back): the box is low 56,26 high 94,33 (the 8 x 6 block at 21..28 x 26..31 joined
  across the wrap, column 94 = 28 + 66), the panel zooms out (start area at panel x 0.07-0.20, block at 0.76-0.93),
  and clicks follow: (0.10,0.45) -> 57,31, (0.85,0.50) -> 25,29, (0.90,0.55) -> 27,28, (0.80,0.58) -> 22,27: about 45
  plots per panel width for the 39-column box, centre at column 75 = 9 (mod 66) = the box's centre.

**M3b: with the bit cleared, does the mapping follow the box when it grows?** mid, bit cleared, then the reveal (box
56..61 -> 56..94, read by `mm_cells.py` in the running EXE), 9 clicks on the post-reveal grid
(`vc-20261201-025306-workstation-e59c`):

| fx, fy | 0.10,0.45 | 0.13,0.52 | 0.17,0.58 | 0.15,0.45 | 0.80,0.45 | 0.85,0.50 | 0.90,0.55 | 0.80,0.58 | 0.88,0.42 |
|---|---|---|---|---|---|---|---|---|---|
| bit cleared (hex) | 53,30 | 53,29 | 56,26 | 54,30 | no move | no move | no move | no move | no move |
| old box (turn-0 fit) predicts | 52,30 | 53,29 | 54,29 | 53,30 | 63,30 (unexplored) | 64,29 (unexplored) | 64,29 (unexplored) | 63,29 (unexplored) | 64,30 (unexplored) |
| bit set back (hex) | 57,31 | 58,29 | 60,27 | 59,31 | 22,31 | 25,29 | 27,28 | 22,27 | 27,32 |

- With the bit cleared the clicks keep the **turn-0 box** (the left clicks land within 0-3 plots of the old fit; the right ones
  fall on unexplored plots of the old mapping, so the camera stays), although the EXE's box in memory has grown. The
  `MinimapClickedEvent` counter rose by one per click in both rows. **The view rectangle the clicks use is made only
  inside the render** (the view step, observer-switch-minimap.md 6.2) [L for the behaviour; C for where, from 0552's
  decompile]. As soon as the bit is set back, the next render takes the new box and the same clicks go to the block.
- So with the bit cleared from the load (clr) there is no rectangle at all, which is why clr's clicks did nothing.

**M4: the ping.** `AddNotification(NOTIFICATION_GENERIC, ..., 58, 29)` (the start plot), the panel captured every
~0.25 s for 6 s:

| launch, moment | non-glitch frames | frames with the yellow dot (s after the call) | strip |
|---|---|---|---|
| ctl, turn 0 | 9 of 20 | 7: 1.1-2.4 and 4.6-4.9 (blinking, white and yellow alternately at the plot) | `vc-20261201-023756-workstation-014b` |
| clr, turn 0 | 10 of 21 (dark panel) | 0 | `vc-20261201-024439-workstation-1570` |
| mid, bit cleared | 18 of 20 (frozen picture) | 0 | `vc-20261201-025215-workstation-ad6b` |
| mid, bit set back (after the reveal) | 15 of 19 | 9: 0.6-4.6 | `vc-20261201-025357-workstation-b368` |

The ping is drawn by the render and goes with it [L]: M4 holds.

### 1.3 What this means for step B (for the lead and the MC)

- Clearing the bit (the memory and true-absence step) takes the click mapping with it unless the EXE's view rectangle
  is kept current. Options, not measured: (a) let the EXE render once whenever its box changes (set the bit for one
  frame, then clear it again: the rectangle and the box are the EXE's own, the copy-over at Present hides that frame);
  (b) write the rectangle the view step would make as data from the box (needs the view step's padding and aspect rule
  as numbers: ticket 5201's section 2); (c) M1's fallback, render left on and the server's picture copied over it
  (no memory gain). The texture itself stays and keeps its handle (1931 in every launch), so R2's copy target exists in
  all three.
- The server's layout must follow the box as the EXE has it, including the wrap (box columns past the map width).
- A click on an unexplored plot of the panel does not move the camera; the server's picture must show the same box so
  that what looks explored is what the handler accepts.

### 1.4 Not verified

- Build 26577625 (the confirm row after the beta 6 take, MC C1 Q4). Corrected 2026-12-01 (lead-0377-w6): run on
  26577625 with VP 5.5 in 1.6; see 1.6 for what it confirmed and what is still open.
- The late huge save (C5H-VP8P-HUGE_0350): only the turn-0 Small game was run.
- The bridge's own minimap record count (no stats line in the logs).
- One run per launch; no back-buffer dump (PrintWindow only: grey and cloud glitch frames dropped by eye and by the
  panel's spread).
- Whether `UI.RequestMinimapBroadcast` makes the EXE rebuild anything (only that it answers).

### 1.5 R2 probe (code)

Premise M2 (the broadcast handle resolves through the view table to a texture that `CopyResource` may write) is tested by
a probe behind the composite's TEST switch `minimap_probe` (ticket 5200, lead-0377-w3, 2026-12-01, branch
`task-5200-r2-probe`; no VP64Options key, default 0; the code reaches main inside ticket 5203, with the magic-check fix of
1.6, lead-0377 2026-12-01). Everything below is the code and its offline test; nothing here is
`[L]`. Corrected 2026-12-01 (lead-0377-w6; was "The live row (R2) is not run yet"): R2 ran live on 26577625 in 1.6; on
the product's ring handover the proxy side as written never writes the block (1.6, the magic check), fixed in 5203.

**What it does.**

| part | file | with `minimap_probe` = 1 | = 2 |
|---|---|---|---|
| proxy | `proxy/src/proxy_ui_bridge_rt.cpp`, `proxy_ui_bridge.cpp` | reads the key the way the composite does (`VPSHELL_MINIMAP_PROBE` in the EXE's environment, else `[composite] minimap_probe` of `shell_composite.ini` beside the proxy); installs a "minimap only" listener of `Events.MinimapTextureBroadcastEvent` in the InGame context (the generic listener of `ui_bridge=1` is then left out: one kind-3 record per broadcast, still posted to the server); each call writes handle, width, height, paddingX and the install generation (a new InGame context = a new load) into `VPShellMinimap` of the main section (`VPSHELL_SECTION`, opened, never created; written once its header is initialised, else kept and retried every 60 frames) | the same |
| shared block | `shell/common/shell_shared.h` `VPShellMinimap` | offset 640 of the main section (between the mode block, 512 + 72, and the camera block, 1024), 64 bytes, seqlock `seq` (proxy, main thread), `version` 1; `VPSHELL_VERSION` stays 3 | |
| composite | `shell/composite/minimap_copy.cpp/.h`, called from `shell_composite.cpp` at Present after the overlay tap | checks the EXE once per process (the build, symbols `pxw_tex_views`, `bake_texcreate_viewtab`, `bake_viewtab_view2`, and the view table's byte pattern: the same row as `fow_models.cpp`); at every new block sequence resolves the handle (`pxw_tex_views + 12 h`, guarded reads; a word is used only when its vtable is a D3D11 texture, SRV or RTV made on the EXE's device; the texture must belong to that device) and logs ONE line: handle, size, paddingX, the two table words, which word and its kind (SRV / RTV / texture) and view format, the texture's whole description (size, mips, array, format, samples, usage, bind, CPU and misc flags), whether `CopyResource` may write it (not IMMUTABLE, not DYNAMIC, one sample, no depth), and whether its size equals the broadcast | also makes one DEFAULT-usage texture of the target's description holding the test pattern (every mip: an 8 x 8 checker of light grey 230,230,230 and blue 40,60,200, the top-left cell green 0,200,0, a 1-px red border; R and B swapped in memory for a B8G8R8A8 target, so the panel shows the same colours) and copies it into the EXE's texture at every Present; one line at the first copy and then at most one a minute with the count |

Failures: a resolve that fails, a size that differs from the broadcast, a texture `CopyResource` may not write, a format
the pattern does not cover (anything but R8G8B8A8 / B8G8R8A8), a failed copy or an exception: one `minimap_probe: LOUD:`
line, the target released, and the probe stays off until a block of another load generation. A refused EXE (not validated
by the composite, unknown build, pattern mismatch): one LOUD `REFUSED` line, off for the process, nothing of the EXE read.
`minimap_probe=0` (the default, re-read with the ini) releases everything; the composite's resource release (resize,
retarget, unload) drops the target and resolves the current block again at the next Present. The functions 5203 reuses
are `MinimapCopy_Resolve`, `MinimapCopy_Copyable`, `MinimapCopy_SourceDesc`, `MinimapCopy_SourceFits`,
`MinimapCopy_CopyInto` and `MinimapCopy_ReadBlock` (part 1 of `minimap_copy.h`; the pattern is part 2 only).

**Offline test** `[C]` (2026-12-01, lead-0377-w3, a real D3D11 device on WARP; shell build of this branch):
`shell/tests/test_minimap_copy.py` runs `minimap_copy_host.exe` (the pattern on fake images of both known builds; a
synthetic view table in the host's memory: SRV, RTV and texture words resolved; handle 0, a handle past the bound, an
empty entry, a non-D3D11 object, a faulting object, an unreadable table and another device's texture refused; the copy
rules; the pattern copied and read back texel by texel; the block's seqlock; the probe end to end: one resolve and line
per broadcast, a copy per Present, wrong size LOUD and off until the next load, each failure LOUD, B8G8R8A8, probe 1 and
1 -> 2 at run time, a resize, an unvalidated EXE refused), the wiring, no EXE address literal, and the row against both
golden EXEs: the host `OK 101 checks`, the file 6 passed (2026-12-01 03:27). With it on the same build:
`test_config_defaults.py`, `test_build_cmd.py`, `test_exe_tables_shell_b.py`, `test_composite_log.py` passed,
`test_overlay_tap.py` 24 passed (with `C5_OVERLAY_READER` from `server/tests/render/overlay/test_reader_build.py`, which
also compiles a server source that includes `shell_shared.h` with the server's `/W3 /WX`); `test_landmark_box.py::
test_composite_wires_the_landmark_box` fails the same on main (it looks for `LandmarkBox_TapBox(&bf, bx, &bc);`, which
`unit_filter.cpp` spells `j.box`; not this change). The proxy side is covered by the existing
`proxy/tests/ui_bridge/test_ui_bridge.py` building and passing with the change (9/9, 176/176 checks under the proxy
toolchain and under ASan) and `build_proxy.py` OK; the minimap listener itself has no offline case yet (that folder is
outside 5200's touches; the case to add is in 5200's hand-back).

**How to run the live row R2** (one test instance, a product-path layout with the shell build of this branch and
the proxy built from it; the switch is a line in the installed `shell_composite.ini` beside the proxy, backed up and
restored by hash, AGENTS.md 4):

```
[composite]
minimap_probe=2
```

Arm `ctl`: the product as laid (view bit `0x80000` kept). Arm `clr`: the same plus R1's test switch
`crashlogs\viewmask.enabled` = `clear=0x80000` at boot (1.1). Per arm: load the R1 save `C5H-0377-R1-T0`, wait for the
map, call `UI.RequestMinimapBroadcast()` once through the Lua channel (`r1_request.lua`), take back-buffer pictures of the
panel (DIAGNOSTIC, D112). Expected lines (vpproxy log): `LOUD: TEST ONLY: minimap_probe=2 ...`, `ui bridge: minimap on
...`, `ui bridge: gen N: minimap: Events.MinimapTextureBroadcastEvent listener added (minimap only), hook set`,
`ui bridge: MinimapTextureBroadcastEvent call 1 (gen N): handle 1931, 320 x 190, paddingX 3, 4 arguments ...`,
`minimap probe (ticket 5200): broadcast 1 written to the main section: ...`; (shell_composite.log) `minimap_probe: on
(minimap_probe=2 ...)`, `minimap_probe: EXE pattern matches (1) ...`, `minimap_probe: broadcast 1 (load gen N, block seq
2): handle 1931, 320 x 190, paddingX 3 -> view table words ..., word 0 a shader resource view (view format F), texture
320 x 190, mips M, ...; CopyResource ALLOWED ...; size equals the broadcast`, `minimap_probe: test pattern made ...`,
`minimap_probe: 1 copies ...`. M2 holds when that line says ALLOWED and the panel shows the checker with the green cell
top-left and the red border. `clr`: the EXE never renders the minimap, so the pattern should stay on the panel. `ctl`:
the EXE's render writes the texture every frame and the copy at Present lands after the UI drew the panel, so the
panel is expected to show the EXE's picture (or flicker); the log lines still answer M2 [I]. A LOUD line names the
failure and the brief's fallback applies (section 3, M2: back to the MC).

### 1.6 R2 live and the 26577625 confirm row [L]

Run 2026-12-01 04:47-05:40 EST (the instance 04:57-05:24) by lead-0377-w6 (account B) on c5h-55-c under MC-B's GO #25364; branch
`task-5200-r2-live` (the probe branch 24ca7ccb3 with main merged). One run per launch. Build-26577625 addresses, offsets
and patterns are not written here (D202): composite and proxy lines are quoted with `<addr>`.

**Set-up.**
- Instance c5h-55-c (EXE build 26577625 by the pool and the installer's own check), VP 5.5 as mods + EUI; the
  instance's VP 5.5 DLL (sha256 fd2fc01f..., instance.json `dll.original_sha256`) kept as the player DLL (no set-dll).
- Product layout: `VP64-Patch-0.1b6-for-VP5.5.exe` (sha256 845a18ed...), installer defaults (variant std,
  configuration i3, ServerRenderer = 1, FixMinimapUnexplored default), laid and removed by `run_installer.py`.
- The probe build swapped in after the lay, each laid file backed up by SHA-256 first and put back by hash before the
  removal: `shell_composite.dll` (shell build of the branch), `CvGameCore_Expansion2.dll` and `vp64helper.exe`
  (`build_proxy.py --src` a copy of the 126d6de1a pin source), `shell_composite.sha256` rewritten by
  `proxy/tools/shell_manifest.py write` (check OK). `minimap_probe=2` added under `[composite]` of the laid
  `shell_composite.ini` (backup by hash, restored by hash).
- Save: a new Small Continents game (`prep_0683.py new`: cp, vp, eui, 4 AIs, quick; 66 x 42), start plot 55,14, saved
  at turn 0 as `C5H-0377-R2-T0` (sha256 3681fb34...), kept in `C:/c5-64bit-work/0377/w6/inputs`; the instance's saves
  snapshot (81 files) taken before and restored by hash after.
- Driver: `server/evidence/5200/drv_5200_r2.sh` (R1's phases plus `swap`/`swapback` and `ini on|restore`; its `log`
  phase masks every 6-8 digit hex number as `<addr>`); `r1_probe.py` takes the row's labels from `R5200_*` variables.
- The composite's log on this layout is `Documents/My Games/Sid Meier's Civilization 5/Logs/shell_composite.log` (not
  in the run folder, which holds vpproxy.log, render.log and server.log).

**A fault of the probe on the product path (found live, fixed for this row only).** First launch (05:00, arm ctl): the
proxy logged `LOUD: TEST ONLY: minimap_probe=2 ...`, `ui bridge: minimap on ...`, `ui bridge: gen 1: minimap:
Events.MinimapTextureBroadcastEvent listener added (minimap only), hook set`, `MinimapTextureBroadcastEvent call 1 (gen
1): handle 1931, 320 x 190, paddingX 0` and `call 2 ... paddingX 3` (both at the load), `call 3 ... paddingX 3` (the
`UI.RequestMinimapBroadcast()`), but each write ended in `minimap probe (ticket 5200): the main section (VPSHELL_SECTION)
is not open or not initialised yet: broadcast seq N kept` (three lines, then silent by design) and never in `written to the
main section`; the composite logged `minimap_probe: on (minimap_probe=2, ...)` and `minimap_probe: EXE pattern matches
(1): the view table is read through the build table` and nothing more. Cause [C by reading]: `MinimapTryWrite`
(`proxy/src/proxy_ui_bridge_rt.cpp`) required `VPShellHeader::magic == VPSHELL_MAGIC`; only `srv_v3_sink.cpp` and
`shell_server.cpp` (the version-3 path and the stand-in) write that magic, and the product's server runs the ring handover
(render.log `render host: handover ring, section 'Local\VP64Shell_<pid>'`), whose `Scene::attach` makes the main section
without it. The offline test's host set the magic, so it could not see this (EFFECTIVENESS item 14). The composite's
`MinimapCopy_ReadBlock` does not check the magic. Change for the live row (lead-0377's yes, #25405; NOT committed here:
the probe code belongs to 5203's touches, which carries the real fix): `if (!MinimapOpenMain() || g_mmHdr->magic !=
VPSHELL_MAGIC)` -> `if (!MinimapOpenMain())`; the fixed proxy `CvGameCore_Expansion2.dll` sha256
c867b2ab5d011e517edbe1e903b38cdb6f406d19193977520a7dd1498cfcbdfc (build_proxy OK 05:06, the same pin source), swapped in
by hash for the arms below (the first build was 48f6afc2...). With it the proxy logs `minimap probe (ticket 5200):
broadcast N written to the main section: handle 1931, 320 x 190, paddingX 3, load gen 1, flags 0x0 (block seq 2N)`.

**Launches** (each loaded `C5H-0377-R2-T0` but the first, which made it; harness stop at each end; no box in any, the
marker read at every step; no crash):

| launch | layout | vpproxy view mask at boot |
|---|---|---|
| new (05:00-05:07) | as laid + probe build (first proxy, the fault above), `minimap_probe=2` | (as ctl) |
| ctl (05:07-05:12) | as laid + probe build (fixed proxy), `minimap_probe=2`; bit `0x80000` kept | `view 0xffffffff -> 0xffcc3f66 (cleared 0x0033c099)` (R1's ctl value) |
| clr (05:12-05:17) | the same + `crashlogs\viewmask.enabled` = `clear=0x80000` at boot | `keep=0x00000000 clear=0x00080000`, `view 0xffffffff -> 0xffc43f66 (cleared 0x003bc099)` (R1's clr value) |
| mid (05:17-05:23) | the same, `minimap_probe` back to the laid ini (probe off); marker `clear=0x0` at boot, `0x80000` live (05:19:58), then `0x0` (05:21:43) | viewmask.log `clear changed: 0x00000000 -> 0x00080000`, then `0x00080000 -> 0x00000000` and `set back 0x00080000: view 0xffc43766 -> 0xffcc3766` (R1's values) |

**M2 (the broadcast's handle is a texture `CopyResource` may write): HOLDS on build 26577625 [L].** ctl and clr gave the
same composite lines (view table words are heap pointers of the run, written `<ptr>`):

```
minimap_probe: on (minimap_probe=2, TEST ONLY, ticket 5200): resolve and log the minimap texture, copy the test pattern into it at every Present
minimap_probe: EXE pattern matches (1): the view table is read through the build table
minimap_probe: broadcast 2 (load gen 1, block seq 4): handle 1931, 320 x 190, paddingX 3 -> view table words <ptr> <ptr>, word 0 a shader resource view (view format 28), texture 320 x 190, mips 1, array 1, format 27, samples 1/0, usage 0, bind 0x28, cpu 0x0, misc 0x0; CopyResource ALLOWED (from a DEFAULT-usage source of the same description); size equals the broadcast
minimap_probe: test pattern made (320 x 190, 1 mips: an 8 x 8 checker of light grey and blue, the top-left cell green, a 1-px red border); copied into handle 1931 at every Present
minimap_probe: 1724 copies of the test pattern into handle 1931 (1723 since the last line)      (ctl, about 60 s)
minimap_probe: 3490 copies of the test pattern into handle 1931 (1800 since the last line)      (clr, 60 s)
```

- The texture: 320 x 190, one mip, `DXGI_FORMAT_R8G8B8A8_TYPELESS` (27) seen through an `R8G8B8A8_UNORM` (28) shader
  resource view, DEFAULT usage, bind shader resource + render target (0x28), no CPU access, one sample. The handle is
  1931 in every launch (as on 4390913), and the size equals the broadcast. The load gives two broadcasts (paddingX 0,
  then 3, within 1 ms); the composite resolves the second; `UI.RequestMinimapBroadcast()` gives a third, same values.
- **clr: the panel shows the pattern** in all 3 back-buffer dumps (05:14:47-05:14:57): the checker of grey and blue, the
  green cell top-left, the red border, filling the panel (`r2_bbcrop.py`: grey 47.7 %, blue 49.2 %, green 1.5 % = one
  cell of 64, red 1.7 %, verdict `pattern`). So with the bit cleared a texture the composite writes at Present is what
  the panel draws: the server's copy-over route works as designed.
- **ctl: the panel shows the EXE's own picture** in all 4 dumps (05:10:50-05:11:35: the parchment, the explored start
  area, the river, the camera frame; verdict `no pattern`) although every Present copied the pattern: the EXE's render
  rewrites the texture each frame before the UI draws the panel, so a copy at Present is overwritten. With the render
  left on (the brief's M1 fallback), the copy would have to land after the EXE's minimap render and before the UI's
  draw of the panel, not at Present [I, from this result].
- PrintWindow on this layout gave only glitch frames for the panel (flat grey 84,84,84 or clouds, E9) in 4 of 5 tries;
  the composite's back-buffer dump (`shell_composite.shot`, `r2_dumps.sh`) gave a full frame every time.

**R1's premises on build 26577625 (confirm row) [L].**
- **M3 (clicks from the map size alone): fails, as on 4390913.** First launch, bit kept, 9 inner-grid clicks, each
  moved the camera (`r2_fit.py`): hex_x = 47.9 + 15.0 * fx, hex_y = 18.2 - 8.7 * fy, centre 55.4,13.9 = the start area
  (start plot 55,14), span 15 x 8.7 plots on a 66 x 42 map; the map model's centre 33,21 is 22 plots off. The clicks
  follow the EXE's explored box, padded to the panel's aspect (R1's rule: 15 plots across at turn 0 on both builds).
  The box itself was not read (mm_cells.py knows 4390913 only).
- **M1, clicks with the bit cleared from the load: as on 4390913.** clr, 9 clicks: `MinimapClickedEvent` raised 9 times
  (counter 0 -> 9, last arguments `192 143`), the camera never moved (hex under the centre 55,13 throughout).
  Broadcast still answered (counter 0 -> 1, `1931 320 190 3`). The panel with the bit cleared could not be judged
  "dark" here: the probe's pattern was on it.
- **M4 (the ping goes with the render): as on 4390913.** ctl: `AddNotification` at 55,14, 17 samples, the yellow dot in 3
  (1.1, 2.7, 4.7 s, panel 162,120); clr: 23 samples, 0 (with the pattern over the panel, so this clr row alone does not
  separate "not drawn" from "overwritten"; mid's rows below do).
- **M1, the bit cleared live after a render: as on 4390913.** mid: the panel (back-buffer dumps, probe off) is
  **frozen**: 100.0 % equal pixels from the first dump after the clear through 9 clicks, the ping and the reveal (6
  dumps, 05:20:07-05:21:14), while the camera moved. The 9 inner-grid clicks with the bit cleared went to exactly the
  hexes of the bit-kept round before (54,16 ... 57,12): the turn-0 mapping is kept. Ping with the bit cleared: 22
  samples, 0 with the dot; with the bit set back: 22 samples, 9 with the dot (1.2-5.4 s) (**M4 holds**).
- **M3b (with the bit cleared the clicks follow the box as it grows): fails, as on 4390913.** After `mm_block.lua
  reveal` (47 plots, an 8 x 6 block half a map from the start) with the bit cleared, R1's post-reveal grid: the left
  clicks (fx 0.10-0.17) landed on 50,14 / 51,14 / 51,13 / 51,14, the turn-0 fit predicts 49.4-50.5 (old box); the
  five right clicks (fx 0.80-0.90, predicted 60-61 by the old fit: unexplored) did not move the camera (stayed 51,13).
  With the bit set back the same clicks went to the new box: left 54,15 / 55,13 / 57,11 / 56,15 (the start area),
  right 20,16 / 22,14 / 24,12 / 19,11 / 24,16 (the revealed block across the wrap), and the panel zoomed out to show
  both (start area left, block right, as R1's set-back picture). `MinimapClickedEvent` rose by one per click in every
  round (counter 36 after 36 clicks).

**Verdicts on 26577625** (with R1's on 4390913 in 1.2: no premise differs between the builds):

| premise | 26577625 (this row) | same as 4390913? |
|---|---|---|
| M1 | partly fails: render stops with the bit, texture and handle kept, broadcast answered, panel frozen after a live clear, clicks only through the last render's rectangle (none when cleared from the load) | yes |
| M2 | **holds**: handle 1931 resolves to a 320 x 190 R8G8B8A8 DEFAULT texture (SRV + RTV), `CopyResource ALLOWED`, size equals the broadcast; with the bit cleared the panel shows what the composite copies at Present | 4390913 not run for M2 (R2 ran only here) |
| M3 | fails as expected: explored-box mapping (15 plots across at turn 0) | yes |
| M3b | fails: the rectangle is made only in the render | yes |
| M4 | holds: the ping is drawn by the render and goes with it | yes |

So the brief's step-B route stands on 26577625 as R1 found it on 4390913: the server's picture copied into handle
1931 at Present works with the bit cleared (M2), and the click mapping still needs the EXE's view rectangle kept current
(1.3's options a-c). With the render left on (M1's fallback), a copy at Present is overwritten every frame (ctl), so that
fallback needs a copy point between the EXE's minimap render and the UI's panel draw, which this row did not look for.

**Differences from R1's run (not from the builds):** VP 5.5 mods (R1: 5.4.8), the 0.1b6 installer (R1: 0.1b5 for
5.4.8), another map (start 55,14; R1 58,29), the probe build's composite and proxy instead of the laid ones, the probe's
pattern over the panel in ctl and clr (so clr's "dark panel" of R1 was not seen here), back-buffer dumps instead of
PrintWindow, no box read.

**Not verified (this row).** The EXE's box in memory on 26577625 (0552's `mm_cells.py` has no 26577625 row; the box is
inferred from the click fit and the pictures); M2 on 4390913 (the probe's build table row exists, not run live); the late
huge save; a copy point that survives the EXE's render (ctl); whether `minimap_probe=1` alone behaves (only 2 was run);
the proxy fix as committed code (it lives in 5203; this row ran a local build of the one-condition change); one run per
launch. Pictures (DIAGNOSTIC, D112; Visual Checks entries from `r1_probe.py`, dumps and crops under
F:/c5-64bit-work/0377/w6/shots, not in git). Logs kept in C:/c5-64bit-work/0377/w6/out (not in git: they print
build-26577625 table values).

## 2. The EXE's Minimap render (build 4390913) [C]

Written 2026-12-01 02:19-03:05 EST by lead-0377-w2 (ticket 5201, branch `task-5201-minimap-render`), from headless
Ghidra reads of build 4390913 (own project copy, read only; the decompiler output stayed in scratch, D83), the
MiniMapShader programs of that EXE's `.shader` section disassembled by `render/tools/shaderdump` (scratch), data values
read from the golden EXE's `.data`/`.rdata`, and the game's colour XML. Every statement is behaviour in words; a port
writes its own code from it. Addresses are build 4390913's (D202: none of 26577625's here). Confidence per statement:
[C] read in the decompile or the shader, [L] checked against a recorded stock picture (section 2.11), [I] inferred.
Background: `observer-switch-minimap.md` 6.2 and 6.6 (the system's blocks, cells, box and fog handler), the epic brief
`docs/briefs/epic-0377-minimap.md` sections 2 and 4.

### 2.1 The objects and the render's entry [C]

| object | 4390913 | what |
|---|---|---|
| MiniMap_System | 0x1A0C670 | +0x18 bit 0 the defer bit, **+0x1C the redraw word**, +0x20 a byte the dot remover tests; its render entry 0x72C310 |
| the minimap renderer ("R" below) | **0x1A0C028** | the render 0x46E550 and every drawing method run with this object; offsets below are R's |
| the minimap data ("D") | 0x1A0C338 | +0 active slot, +8 block list (6.2), **+0x10 + 8 p: player p's colour A (RGBA bytes), +0x14 + 8 p: colour B**, +0x210/+0x214 mountain list (8-byte x, y) and count, +0x21C/+0x220 city list (16 bytes) and count, +0x228 the grid object (0xD91270), +0x22C **the dot half size** (float, world units), +0x230 the map's wrap byte, +0x234 camera frame count, +0x238.. frame boxes, +0x278.. frame corners (48 bytes per view) |
| RiverVisSystem | 0x1A0C694 | +0x1C, +0x20, +0x28: the river mesh's vertex buffer, index buffer and triangle count, also drawn by the minimap |
| polar ice | 0xD68F9C | +0xFF1C..+0xFF28 the ice mesh's box, +0xFF2C/+0xFF30 its chunk array (`polar-ice.md` 3) |

- **The entry** (0x72C310, called every frame from 0x5893F0 and 0x7492E0): when the system's redraw word is not 0 it calls
  the render on R with the word, counts a frame and clears the word; else nothing. So a frame with no input change costs
  nothing, and **any non-zero word re-renders the whole texture** (2.7) [C].
- **Set-up at app Startup** (0x54E670 on R, its parameter block at 0xB9D164, six values: **320, 190, 10.0, 1.0, 20.0,
  1.0**): R+0x100/+0x104 the texture size 320 x 190, +0x118 the frame line width 10.0, +0x11C the frame threshold 1.0,
  +0x120 the padding in panel pixels 20.0, +0x30C the fog alpha / clear alpha 1.0; R+0xFC the panel aspect 320/190;
  R+0x10C paddingX = 0, R+0x110 the drawn width = 320, R+0x114 the drawn aspect. It creates the render target
  "Minimap" (320 x 190, R+0), and **when the MSAA setting (0xD90F84) is above 1 a second target "Minimap_AA" with that
  many samples** (R+4) that the render draws into and resolves into "Minimap" at its end; loads seven textures
  (`assets\Minimap\MiniMapGrass.dds` R+0x3C, `MiniMapWater` +0x40, `MiniMapFog` +0x44, `MiniMapCulture` +0x48,
  `MiniMapShallowWater` +0x4C, `MiniMapMountain` +0x50, `MiniMapIce` +0x54; read from the player's install at run time,
  never committed), a constant buffer (R+8), the camera frame's vertex buffer (R+0xF4, 3 x 12 vertices) and index
  buffer (R+0xF8, 3 x 48 indices, 2.6) [C]. The format of "Minimap" is RGBA8 [L, 0177]; the creation's format argument
  was not decoded.
- **Set-up at each game start** (StartupGame 0x549DF0, then 0x5D39C0 on R) [C]:
  - R+0x2C8..+0x2F4: **the six hex corners relative to the hex centre** in world units, from the corner table (cube
    fractions of 1/3 and 2/3 at 0xB9CF00): k0 (32, -18.475), k1 (32, 18.475), k2 (0, 36.950), k3 (-32, 18.475),
    k4 (-32, -18.475), k5 (0, -36.950) (pointy-top hexes, y up = north) [C table, values with the grid's 64-unit
    spacing and sy 0.866; L 2.11]. R+0x2F8..+0x304: their bounding box (-32, -36.95)..(32, 36.95); R+0x308 the edge
    length |k1 - k0| = 36.95.
  - R+0x2B4..+0x2C0: **the map rectangle**: centre (grid +0xB4, grid +0xB8) (the grid's offsets ox, oy) plus and minus half
    the grid's world size (grid +0xC0, +0xC4, the floats at 0xD91330 / 0xD91334). With ox = W x 32 and oy = H x 27.71
    (`world-systems-and-stubs.md`) its centre is (ox, oy), **while plot centres lie round (0, 0)**: the rectangle is offset
    from the world by (ox, oy) [C fields, I meaning; its effects match the pictures, 2.2 and 2.11]. **The world size is not
    simply 64 W x 55.43 H:** on Small Continents 66 x 42 the drawn width is 314 (paddingX 3, below), so there
    width / height lies in [1.6500, 1.6553), not 1.815 [L: W1's broadcast `1931 320 190 3` on c5h-a, ticket 5200, and 0552's
    shot fitted exactly with 3 / 314, 2.11]; a port reads the two floats from the grid record, it does not compute them.
    A port that wants stock's picture keeps this offset rectangle and these sizes.
    *Correction 2026-12-01 (lead-0377-w8, ticket 5205, 4.11): the grid's oy is 32 (H + 4) x 0.866, not H x 27.71 (the grid
    has two margin rows north and south; camera-and-picking.md 5 [L], W7's live block 1274.75 on 66 x 42), and its world
    size +0xC0/+0xC4 is 64 W x 0.866 x 64 (H + 4) (4224 x 2549.5 on 66 x 42, aspect 1.6568). The plot-centre rule of 2.11
    (55.43 r - oy) holds with oy = H x 27.71 = the grid's oy less its hex-to-world y translation (128.0033 x 0.866). With
    that size the drawn width 314 fits truncation (190 x 1.6568 = 314.79), not the rounding below [I; L since 2026-12-02,
    ticket 5207 6.4: 60 x 40 gives 299.17 -> 299 and paddingX 10, the EXE's panel matches only with 299]. Replaced: "With
    ox = W x 32 and oy = H x 27.71" and the interval [1.6500, 1.6553) as the grid's own aspect.*
  - The drawn area: when the map's world aspect (width / height of that rectangle) is at least 320/190, paddingX = 0
    and the drawn width = 320; else the drawn width = trunc(320 x mapAspect / (320/190)) (*"round" until 2026-12-21, 4.11*), paddingX = (320 - drawn width)
    / 2 (integer halving), and R+0x114 = drawn width / 190. Every "Minimap" pass uses the viewport (paddingX, 0, drawn
    width, 190); the bars beside it keep the clear colour [C]. Huge 128 x 80: 320 / 0 [L, 2.11]; Small 66 x 42: 314 / 3
    [L].
  - D+0x22C, **the dot half size** = 0.5 x (the larger of the two world sizes) / (the larger of W and H): 32 world units on
    any map wider than tall [C; L 2.11].
  - Per player slot 0..63 the two colours (D+0x10 / +0x14 + 8 p) from the player's PlayerColor, each channel as
    (byte)(int)(value x 255), alpha 255: **for a major civ colour A = PrimaryColor (the icon colour) and colour B =
    SecondaryColor (the background colour); for a city-state the two are swapped** (colour B = COLOR_PLAYER_MINOR_ICON,
    black) [C the swap on a test of the colour entry, L which is which, 2.11]. The colours are fixed at game start [I].
  - The mountain list: the world centre of every plot whose plot type is 0 (mountain), once [C].
  - The cells of every block (`observer-switch-minimap.md` 6.2): byte 0 (owner + 1) = 0; **byte 1 low two bits = the
    terrain class: 1 for TERRAIN_COAST (5; lakes are coast), 2 for TERRAIN_OCEAN (6), 0 for every other terrain**; byte 1
    bits 2-7 set where the neighbour in direction d (bit d + 2) has another class; byte 2 = 1 (unexplored); byte 3 = 0. The
    spare cell (+0x400A0) gets class 3 and unexplored. Nothing changes the class or its edge bits later: a terrain change
    in play reaches the minimap only at a reload [C; I that nothing else writes them, all ten handlers read].
  - At its end StartupGame raises `MinimapTextureBroadcastEvent` (event 0x5F) with the texture handle R+0, 320, 190 and
    **paddingX R+0x10C**; `UI:RequestMinimapBroadcast()` (0x710F97) raises the same values. Stock's
    `MiniMapPanel.lua` uses only the handle and the size [C].

### 2.2 The view step: the explored box to the rectangle shown (0x48B3F0) [C, L]

Run by the render whenever its word has any of bits 0x1, 0x2, 0x4 (2.7); it is the only writer of the rectangle that
the click handler reads (2.8). Inputs: the active block's box (low column L, low row Rl, high column Hc, high row Rh;
`observer-switch-minimap.md` 6.6, a wrapping box may run below 0 or past W - 1).

1. The plots (L, Rl) and (Hc, Rh) are turned into world centres p0, p1 (offset to cube as q = column - (row >> 1),
   r = row, then the grid's hex-to-world, `camera-and-picking.md` 5; the column is not wrapped). The box in world units
   is x from p0.x - 32 to p1.x + 32 and y from p0.y - 36.95 to p1.y + 36.95 (the hex bounding box R+0x2F8..+0x304).
   Its centre (cx, cy), width w, height h.
2. **Aspect fit with padding.** When w / h is at most the drawn aspect A (R+0x114): pad = h / 190 x 20 (20 panel pixels
   at the unpadded scale); if the map rectangle's height is not more than h + 2 pad, pad = max(0, (map height - h) / 2).
   y runs from ymin - pad to ymax + pad, and x is centred on cx with width (that height) x A. Otherwise (the box is
   wider): pad = w / (drawn width) x 20, the same clamp against the map rectangle's width, x from xmin - pad to xmax + pad,
   y centred on cy with height (that width) / A.
3. **Vertical alignment:** when the result covers the map rectangle vertically (its top at or above the map's top and its
   bottom at or below the map's bottom) both its y ends are lowered by (its half height - the map's half height). With
   the offset map rectangle of 2.1 this does not fire on a normal map (2.11: the centre equals the box's) [C, L].
4. **The detail of the curves:** s = the larger of drawn width / rectangle width and 190 / rectangle height (pixels per
   world unit); N = max(2, ceil(R+0x308 x s x 0.25)) is stored at R+0x124 and 1 / (N - 1) at R+0x128: the number of
   points each curved hex edge gets (2.4). On the huge save N = 2 [C, L].
5. Stored as rectangle 0: min (R+0x12C, +0x130), max (R+0x144, +0x148); count R+0x15C = 1.
6. **Wrap copy:** when the map wraps (D+0x230) and the rectangle's left edge lies left of the map rectangle's left edge,
   rectangle 1 = rectangle 0 moved right by the map width (stored at +0x134/+0x138 and +0x14C/+0x150, count 2); else when
   its right edge lies right of the map's right edge, moved left by the map width. With the offset map rectangle this is
   true whenever the view's left edge is left of the world's centre, so stock nearly always has two [C; L: two on the
   huge save]. Rectangle 1 only repeats the river, sprite and frame layers (2.5); its copies fall outside the panel there.
7. **No explored plot yet** (the block's "no plot yet" byte): the step does not test it; it uses whatever box the block
   holds (a new block starts with 0x100 / 0xFFFFFF00 placeholders) [C reads; I what that draws].

Panel pixel to world: x = rect.xmin + (px - paddingX) / drawnWidth x rect.width, y = rect.ymax - py / 190 x
rect.height (y up). **The rectangle's x scale and y scale are equal** (aspect fit) [C, L].

### 2.3 The layers, in draw order [C]

The render (0x46E550) runs these groups each time the redraw word is not 0. All passes are material 66 MiniMapShader
(`evidence/2900/2903/material_table.txt`; eleven passes, 2.9). The projection maps a rectangle to the target:
clip = (world - centre) x 2 / size, y up.

| # | group, viewport, rectangle | what | pass, texture (slot), constants |
|---|---|---|---|
| 0 | "ColorClear", whole target | clear (0, 0, 0, alpha R+0x30C = 1) [I argument order] | - |
| 1 | "Minimap", drawn area, rectangle 0 | one quad over the whole rectangle: **deep water** | 7: MiniMapWater (t2), uv = world x 0.002 + 211, alpha 1 |
| 2 | | **class 1 cells** (coast, lakes) as polygons (2.4) | 4: MiniMapShallowWater (t5), uv = world x 0.002 + 211, alpha = the texture's |
| 3 | | **class 0 cells** (all land, hills and mountains included) as polygons | 1: MiniMapGrass (t1), uv = world x 0.002 + 100, alpha = the texture's |
| 4 | | **territory**: per owner (in the order owners were first met in the rectangle), that owner's land cells as polygons with the owner edges | 2: MiniMapCulture (t4), uv = world x 0.002 + 176, times **colour B** of the owner (each byte / 255, then to the power 2.2 on the CPU; the shader returns to gamma 1/2.2), alpha 1 |
| 5 | | **polar ice**: each chunk of the ice mesh whose box meets rectangle 0 moved by -mapWidth, 0 and +mapWidth (the map rectangle's width) | 9: the ice mesh's own vertices mapped from [-1, 1] into the ice box (+0xFF1C..+0xFF28) plus the shift; MiniMapIce (t6), uv = world x 0.01 + 48, alpha 1 |
| 6 | "Minimap", drawn area, **each rectangle** (1 or 2) | **rivers**: the River system's whole mesh | 3: MiniMapShallowWater (t5), uv = world x 0.002 + 211, alpha = the texture's |
| 7 | | **sprites** (2.5): city dots, then the pings and the selected-unit dot, then mountains | 5 (dots), 6 (mountains) |
| 8 | "Minimap", **whole target**, rectangle 0 | **unexplored cells** as polygons with the fog edges | 0: MiniMapFog (t3) sampled at the **panel** position (u = clip.x / 2 + 0.5, v = 0.5 - clip.y / 2: a texture fixed to the panel, not to the world), alpha R+0x30C = 1 |
| 9 | "Minimap", drawn area, each rectangle, **only when** max(rect width / frame box width, rect height / frame box height) > 1.0 (R+0x11C; the frame box of view 0, 2.6) | the camera frame | 8 |
| 10 | | when MSAA: resolve "Minimap_AA" into "Minimap" | - |

*Correction 2026-12-01 (ticket 5202, section 3.5) to row 8's "whole target" [L]: in 0552's Small Continents shots the
columns outside the drawn area (0-2 and 317-319) keep the clear colour (0, 0, 0) beside unexplored cells, and the fog
texture's place fits a uv taken over the drawn area (78.36 % of the masked fog texels equal, 98.63 % within 2 levels).
So what reaches the picture is the fog drawn in the drawn area, its uv the position inside the drawn area; the
viewport call the decompile shows for group 8 was not re-read.*

- Every texture slot uses sampler state 2 (linear, wrap) [C]. Whether the textures are read through an sRGB view
  (`asset-pipeline.md` 3.1 "second view") was not read [I]; every pixel shader ends by raising the colour to 1/2.2, so
  the target holds gamma-encoded values. *(Answered 2026-12-01 by ticket 5202, section 3.5 [L]: through sRGB views;
  decoded as plain UNORM only 17.24 % of the huge save's texels are equal, through sRGB 87.66 %.)*
- The blend is source alpha / inverse source alpha on the gamma-encoded target [L: the ping's and the frame's partial
  pixels, 2.11]; the blend state objects were not read [I for the passes not checked].
- **Not drawn at all [C]:** units (except the selected-unit dot), resources, improvements, roads, routes, features other
  than ice and mountains, hills, terrain types (all land is one texture), plot yields, the grid, a seen/visible
  difference (the fog handler treats fog bytes 1-3 alike, `observer-switch-minimap.md` 6.1). Unowned water is never
  tinted: the owner handler (0x498930) gives an owner only to class 0 cells.
- The group-8 fog layer is drawn over the rivers and sprites, so nothing shows on unexplored plots; the rows and columns
  outside the map read the spare cell (class 3, unexplored) and show the fog texture: on the huge save a band of
  8.37 px above and below the map [C, L].

### 2.4 The cell polygons and the curved edges [C, L]

The geometry is rebuilt (0x461700 then 0x41AC00) when the word has bit 0x1, 0x2 or 0x4. Cells are visited over rectangle
0's hex range (its two corners turned to hexes, one more column and row on each side), the cell read with the block's
lookup (column modulo W when the block wraps, the spare cell outside), **the polygon placed at the unwrapped column**
(so the geometry runs across the seam). Four lists, each cell's polygon with its own edge bits:

| list | cells | edge bits |
|---|---|---|
| fog | byte 2 bit 0 set (unexplored) | byte 2 bits 2-7 (explored neighbour) |
| class 1 | byte 1 & 3 = 1 | byte 1 bits 2-7 (another class) |
| class 0 | byte 1 & 3 = 0 | byte 1 bits 2-7 |
| owner o | byte 0 = o + 1 (one list per owner) | byte 3 bits 2-7 (another owner byte; water's is 0) |

The directions d (bit d + 2) and their cube steps: 0 NE (0, 1, -1), 1 W (-1, 0, 1), 2 SE (1, -1, 0), 3 SW (0, -1, 1),
4 E (1, 0, -1), 5 NW (-1, 1, 0); the edge facing d joins the corners NE k1-k2, W k3-k4, SE k5-k0, SW k4-k5, E k0-k1,
NW k2-k3 (corners of 2.1).

- **A cell without edge bits** is a plain hex: a fan from its centre over the six corners [C].
- **Otherwise** the polygon is a fan from the centre over the directions in the order E, NE, NW, W, SW, SE; a direction
  whose bit is clear adds its two corners (E: k0 then k1; NE: k1, k2; NW: k2, k3; W: k3, k4; SW: k4, k5; SE: k5, k0); a
  direction whose bit is set adds N points of the boundary curve (N of 2.2 step 4); the fan closes from the last point of
  one direction to the first of the next [C].
- **The boundary curve of edge d** [C; L the variant, 2.11]:
  1. (*Corrected 2026-12-22, section 8: only where the edge has no entry in the edge database; a land / coast edge inside
     the map takes the shoreline's points.*) Quarter points: an edge e of a hex gives two points, at 1/4 and 3/4 of the way from its first corner F(e) to its
     second S(e): F / S = NE k2 / k1, W k4 / k3, SE k0 / k5, SW k5 / k4, E k1 / k0, NW k3 / k2.
     *Correction 2026-12-22 (ticket 5922) [C, build 4390913; L on one map, `server/evidence/5922/coast-20261222.txt`]: that holds for the **fog** list
     only. In the class and owner lists an edge first asks the GameSplineDatabase (0xBA3BC8); where it has an entry, the edge's two points are the
     entry's, and only without one the quarter points (0x645100 -> 0x43F950; the fog's caller 0x648790 never asks). The database is filled while the
     terrain is made: for each edge between land and water two successive points of the live terrain's shoreline, after its smoothing and its random
     shift (`c5r::liveterrain::coastPolylines`, the map's random seed, gives the same points), and for river edges two points of the river's shifted
     centre line (0x6D51D0 -> 0x484BD0; it matters for territory borders along rivers). So stock's coast on the minimap is the world's own shoreline,
     **on every map, wrapping or not**. `c5r::minimap` does the same since ticket 5946 (section 8). An edge at the map's rim (the hex across is outside)
     keeps the quarter points [C, L]: the store function drops an edge whose neighbour is outside the MAP's rows, or, without wrap, outside the MAP's columns; the
     grid's rows and columns, margins included, play no part (section 8.1).*
  2. The chain: the edge before (P) is E for NE, NW for W, SW for SE, W for SW, SE for E, NE for NW; the edge after (X)
     is NW for NE, SW for W, E for SE, SE for SW, NE for E, W for NW. When P is not a boundary of this hex (its bit
     clear), P is replaced by the hex across P and that hex's edge "before" the direction opposite P ((P + 3) mod 6);
     the same for X with "after". The chain is: P's second quarter point, d's two quarter points, X's first quarter
     point; one step more on each side (P's first, X's second) for the smoothing.
  3. Smoothing: each of the four chain points becomes 1/4 its predecessor + 1/2 itself + 1/4 its successor.
  4. The curve: the uniform quadratic B-spline over those four control points (basis (1 - t)^2 / 2, (1 + 2t - 2t^2) / 2,
     t^2 / 2), evaluated at parameter 2u for u = 0, 1/(N-1), .., 1 (at 2 the last segment at t = 1). With N = 2 the edge
     becomes the segment from the midpoint of the first two smoothed points to the midpoint of the last two.
  5. Points are in the grid's sample space and taken to world with the grid's scale and offsets (as plot centres). *2026-12-22 [C]: quarter points,
     centres and spline points all go through the same hex-to-world matrix, scale and offsets, on a map without wrap too.*
- *The spare cell's edge bits are 0 and stay so (0x549DF0; the fog handler clears them) [C], so a hex outside the map is a plain hex in the fog list:
  along the map's outer edge the fog ends in straight hex sides and the land behind shows as tips at the corners [L, 5922]. `c5r::minimap` draws
  them plain since ticket 5946 (section 8; until then curved). North and south edges of wrapping maps are concerned as well [C].*
- Neighbouring cells of different classes build the same curve from both sides (same chain), so land and water meet
  without a gap [I].
- The vertex stream holds x, y only (8 bytes); the index lists are split into draws of at most 0x3000 indices [C].

### 2.5 Dots and mountains (the sprite layer, 0x6DCD30) [C, L]

Rebuilt when the word has bit 0x4, 0x8 or 0x10. Three lists, in this order; an entry is kept when its centre, widened
by the hex bounding box, meets any view rectangle; each becomes a square of half size s around its centre (corner
uv (0,0) at (x - s, y + s), (1,0), (1,1), (0,1) clockwise from top-left) with one colour; consecutive entries of the
same pass and texture share a draw. The layer is drawn once per rectangle (rectangle 1 shows the copies across the seam).

| list | entries | half size | colour | pass |
|---|---|---|---|---|
| cities (D+0x21C) | one per city: its plot's world centre; added or updated by the city event (0x5F7E10, also recolours an existing entry), recoloured by the city-owner event (0x70CAE0), removed by the city-removed event (0x740520, last entry moved into the gap) | D+0x22C (32) | **colour A** of the owner | 5 |
| dots (the active block's +0x400A4, 32-byte entries) | pings and the selected unit (below) | the call's size x D+0x22C | the call's RGB, alpha 255 or 0 (blink) | 5 |
| mountains (D+0x210) | every mountain plot | D+0x22C | white, texture MiniMapMountain | 6 |

- **Pass 5, the round dot:** d = 2 x the distance of the uv from (0.5, 0.5); alpha = colour alpha x (1 - smoothstep from
  d = 0.8 to d = 1.0) (cb2 row 2 = (0.8, 1.0)); colour = the entry's RGB (to the power 2.2 in the vertex shader and back
  in the pixel shader, so the bytes come out unchanged). On the huge save a dot is 2.49 px across [C, L].
- **Pass 6:** the sprite texture (t7) times the colour, alpha = texture alpha x colour alpha [C].
- **The dot event** (handler 0x6831C0; acts only when the grid's ready byte (+9) is set): fields id, plot, R, G, B, a blink
  period, a size factor, a length. An entry with that id is updated in place (its age kept), else appended with age 0
  and alpha 255. Its end time = age + length when the length is not 0, else none. Bit 0x10 [C].
- **Per frame** (0x4BEAB0, with the frame time): every entry's age grows; when its period is above 0 the alpha becomes
  255 while floor(age / period) is even and 0 while odd (bit 0x10 set on each change); an entry whose end time is
  above 0 and reached is removed (bit 0x10) [C]. The removal event (0x618AB0) removes by id [C; who sends it, I].
- **`GameplayMinimapNotification(x, y, id)`** (engine utility slot 200, 0x44C560): id = the call's id, colour (1, 1, 0)
  = **yellow (255, 255, 0)**, period **0.2 s** (on 0.2 s, off 0.2 s), size 1.0, length **5.0 s** [C; L 2.11, 0192].
- **`GameplayMinimapUnitSelect(x, y)`** (slot 199, 0x61AF80): id 0 (one entry, moved by each call), colour (1, 1, 1)
  **white**, period **0.5 s**, size 1.0, length 0 (stays until removed) [C; L only that a white dot blinks, 0177].
- Draw order inside the layer: cities, then dots, then mountains (a mountain sprite over a dot that overlaps it) [C].

### 2.6 The camera frame [C, L]

- **Input:** the camera event (handler 0x52A570, bit 0x20) carries per view (count at +0x810, one per wrap view; 0x60
  bytes each from +0x270) four planes; the frame's four corners are the intersections of two side planes with two other
  side planes and **the ground plane z = the grid's water height (0xD91274; 10.1167 on the huge save)**. Corner 0 =
  planes (+0x280, +0x290), 1 = (+0x280, +0x2A0), 2 = (+0x270, +0x290), 3 = (+0x270, +0x2A0) of each view. The frame box
  (D+0x238.. min, D+0x258.. max) is the corners' bounding box. In the panel: **0 near-left, 1 far-left, 3 far-right,
  2 near-right** (the trapezoid's bottom-left, top-left, top-right, bottom-right on the panel) [C; L the assignment].
- **Geometry (0x58EC90, rebuilt on bit 0x20):** per view 12 vertices: the four corners with colour 1, four inner
  vertices (each corner moved towards the opposite corner) and four outer ones (moved away from it), all with colour 0.
  The move is along the two diagonals 0-3 and 1-2, **5 panel pixels long** (R+0x118 / 2; the diagonal measured with the
  rectangle's pixel scale). 16 triangles (the index table at 0xA35DC0): along each side two between the corners and the
  inner pair, two between the corners and the outer pair; for the side 0-1 the inner pair is split on the diagonal 0-v5
  (inner of 1) and the outer pair on 0-v9 (outer of 1), the same pattern round the ring 0-1-3-2 (`server/evidence/5201/
  check_panel.py` builds it) [C; L: the other corner assignment misses the right side].
- **Shading (pass 8):** colour c interpolated over the triangles; output RGB = c (no gamma step), alpha = sqrt(c);
  blended over the panel. So a white line on the trapezoid's sides, fading to nothing about 3-5 px on each side (the
  perpendicular part of the 5 px diagonal move) [C, L: 1,080 of 1,080 band pixels within 8 levels, median 0.2].
- Drawn for each view rectangle, only while the minimap rectangle is larger than the frame box on at least one axis
  (2.3 group 9) [C].

### 2.7 The redraw word and what the render keeps [C]

| bit | set by | the render rebuilds |
|---|---|---|
| 0x01 | the fog handler, every event (`observer-switch-minimap.md` 6.6) | view step + cell geometry (2.2, 2.4) |
| 0x02 | the owner handler (a land cell's owner changed) | view step + cell geometry |
| 0x04 | the fog handler when the box changed | view step + cell geometry + sprites |
| 0x08 | the three city handlers | sprites |
| 0x10 | the dot event, the dot remover, the per-frame blink and end (2.5) | sprites |
| 0x20 | the camera event | the frame vertices |
| all | the active-player handler (writes 0xFFFFFFFF) | everything |

Kept between frames: the GPU buffers of the four cell lists, the sprite draws and the frame; **no cached base image**:
every non-zero word clears the target and draws every layer of 2.3 again. **FR2 ("the EXE redraws it in full on every
camera record") is confirmed**: a camera move sets only 0x20 and rebuilds only the frame's 12 vertices per view, but the
whole texture is drawn again. Also: while a unit is selected its dot toggles every 0.5 s, so the panel is redrawn at
least twice a second even with no camera move; while a notification ping lives, every 0.2 s.

### 2.8 The click: MinimapClickedEvent (M3 / M3b) [C, L]

- The panel's Lua (`MiniMapPanel.lua`) raises `MinimapClickedEvent(x, y)` with the mouse position in the control. The
  system's handler (0x717A90, deferred like the others while the defer bit is set) turns it into a world point with
  0x7220D0 on R and hands (x, y, z = 0) to the camera's look-at call (the table at 0x2A102D8 + view x 0x600) [C].
- **The mapping (0x7220D0):** (when the event's flag byte is set the inputs are first multiplied by 320 and 190, as
  fractions); the click counts only when paddingX <= x <= paddingX + drawn width; world x = rect0.xmin + (x - paddingX) /
  drawnWidth x rect0.width, world y = rect0.ymax - y / 190 x rect0.height (y not range-checked) [C].
- **M3 answer [C]: the click maps through rectangle 0 cached by the render's view step (R+0x12C..+0x148), not through the
  map size.** It equals the map size only when the explored box covers the map (0177's huge save: rectangle width 8,224 =
  128 plots, hence the 2.5 px per plot measured). [L: 0035's two clicks give the described rectangle within 0.12 world
  units, 2.11.]
- **M3b answer [C]: with the render off the rectangle is never updated.** The view step runs only inside the render
  (its only caller), and the render runs only from the entry, which the view bit gates. The box keeps growing (the fog
  handler runs) but the clicks keep using the last rectangle the render computed: the one from before the bit was
  cleared, or all zeros if the render never ran in this game (R lies in `.bss`; then every click asks for world (0, 0),
  the middle of the map). paddingX and the drawn width stay right (set at game start). **So with bit 0x80000 cleared the
  server must keep R's rectangle current** (plain data writes, D228, computed by 2.2 from the same box) or let the render
  run (below). [L, W1 on c5h-a 2026-12-01, ticket 5200 section 1: with the bit cleared after a render the clicks kept the
  turn-0 mapping after a reveal grew the box; cleared from the load no click moved the camera. Both as read: the zero
  rectangle sends every click to world (0, 0), and W1 also saw that a click whose target plot is unexplored never moves
  the camera (the camera's own refusal, not the minimap's [I]); on that Small map (0, 0) is in unexplored land at turn 0.]
- W1's fit (`hex_x = 50.9 + 15.0 fx`, `hex_y = 34.3 - 10.0 fy` for a 6 x 8 box, fx and fy fractions of 320 and 190):
  2.2 gives 10.09 rows (the tall case: 8 rows' height 461.9 plus 2 x 48.6 padding) and 924.0 world units = 14.44
  plots over the drawn 314 px, i.e. 14.71 plots per 320 panel px; the panel centre at the box centre (W1: 58.4, 29.3 for
  the box centre 58.5, 29.5). Agreement within the fit's own error (three click columns 0.4-0.6 apart) [L].

**What the click needs, field by field (answers lead-0377, 2026-12-01 03:05) [C]:**

| R (0x1A0C028) + | type | written by | read by the click |
|---|---|---|---|
| 0x100, 0x104 | int | app Startup: 320, 190 | only to turn fraction inputs into pixels (the flag byte; the Lua sends pixels) |
| 0x10C | int | game start (0x5D39C0): paddingX | yes: the accepted x range starts here |
| 0x110 | int | game start: drawn width | yes: the range's length and the x divisor |
| 0x12C, 0x130 | float, world units (the same units as plot centres: 64 per column) | the view step only | rectangle 0's xmin, ymin |
| 0x144, 0x148 | float, world units | the view step only | rectangle 0's xmax, ymax |
| 0x15C | int | the view step only (1 or 2) | no (only the sprite, river and frame layers loop over it) |
| 0x134, 0x138, 0x14C, 0x150 | float | the view step (the wrap copy) | no |

- There is **no valid flag**: the handler (0x717A90) calls 0x7220D0 and, when it returns true (x inside the drawn range),
  passes (world x, world y, z 0) to the camera's look-at entry of the active view (the function pointer at 0x2A102D8 +
  0x600 x the view index, with its context at 0x2A102DC + the same); nothing else of R is read [C].
- **Writing rectangle 0 (four floats) as plain data is enough for clicks with the render off** [C]: compute it from the
  block's box with 2.2 steps 1-3 (box corners to world with the grid's hex-to-world, plus 32 / 36.95, the 20-pixel padding
  and its clamp against the grid's world sizes, the aspect fit with R+0x114 and R+0x104, the vertical alignment), and
  write it whenever the box changes (0727 already detects that). Write the count (R+0x15C) and rectangle 1 too only
  if the render may run later from that state: the render recomputes them itself, so they can be left alone. Not run
  live [C only].
- **Running the render once instead:** the handlers keep setting the redraw word while the render is off (the fog
  handler ORs 0x1 on every event, 0x4 on a box change; the owner, city and dot handlers theirs), and the word is cleared
  only by the render entry. So setting view bit 0x80000 for one frame after a box change makes the entry run once with
  the accumulated word: it redoes the view step (rectangle and curve detail), the cell geometry and the sprites, draws the
  texture once and clears the word [C for the word; L for the gate: W1 saw the render stop with the bit cleared and take
  the new box at the next render after it was set back; where the caller (0x5893F0 / 0x7492E0) tests the bit was not
  read]. If the word were 0 at that frame nothing would be drawn; after a box change it holds at least 0x5. The texture is
  then overwritten by the EXE for that frame (the server's copy at the next Present covers it). Cost: one full minimap
  render (all layers) per box change [I: not timed].

### 2.9 The shader passes (MiniMapShader, material 66) [C]

Constant buffers: cb1 (per rectangle, 0x50E2D0): row 0 = centre x 2 / size, row 1 = 2 / size, row 2 = min, row 3 = max;
cb2 (the material's, 0x578E80): row 0 / row 1 = the ice box (0xD78EB8..), row 2 = (0.8, 1.0), row 3 = (0.002, 100),
row 4 = (0.002, 211), row 5 = (0.002, 176), row 6 = (0.01, 48), row 7.x = R+0x30C (1.0); cb0 (per draw): row 0 = the ice
shift, row 1 = the owner colour. Vertex shaders: passes 0-4 world x, y in (clip from cb1, uv1 = the panel position);
5-6 position, uv, colour (colour to the power 2.2); 7 the rectangle quad from cb1 rows 2-3; 8 position and one colour
value; 9 the ice mesh (2.3 #5); 10 a pre-transformed quad with texture t0 (not used by the render) [C].

| pass | used for | pixel |
|---|---|---|
| 0 | fog | t3 at the panel uv, gamma 1/2.2, alpha cb2[7].x |
| 1 | land | t1 at world x cb2[3].x + cb2[3].y, gamma, texture alpha |
| 2 | territory | t4 at world x cb2[5] times cb0[1], gamma, alpha 1 |
| 3, 4 | rivers, coast | t5 at world x cb2[4], gamma, texture alpha |
| 5 | dots | round dot (2.5) |
| 6 | mountains | t7 x colour |
| 7 | deep water | t2 at world x cb2[4], gamma, alpha 1 |
| 8 | frame | RGB c, alpha sqrt(c) |
| 9 | ice | t6 at world x cb2[6], gamma, alpha 1 |

A port may run the EXE's own passes read from the player's `.shader` section at run time (as the terrain sets do) or its
own shaders following this table.

### 2.10 The panel around the texture [C]

The frame art around the minimap is the UI's (`MiniMapPanel.xml`: an image `LowerRightCorner_MiniMap.dds` and the
320 x 190 button `Minimap`), not part of the texture. The parchment-like areas at the panel's top and bottom are the fog
texture over the spare cells (2.3), not panel art. paddingX is 0 when the grid's world aspect is at least 320:190
(huge 128 x 80) and above 0 otherwise (Small Continents 66 x 42: 3, drawn width 314) [C, L; 2.1]. Stock's Lua ignores
paddingX: the texture is shown whole, with 3 px of the clear colour at each side on that map [C].

### 2.11 Numbers checked against recorded stock pictures (2026-12-01) [L]

Data: 0035's stock2 captures of the huge save `C5H-VP8P-HUGE_0350` (turn 350, 128 x 80, wrapping; c5h-c, the 32-bit pin
i0ship-26234371-ia, Vibrant Textures; `F:/c5-64bit-work/0035/captures/huge/stock2`: the load picture, the two click
pictures, three ping strips and the camera records) and 3608's plot states of the same save (`plots.json`). 3608's own
stock picture equals stock2's panel in 60,790 of 60,800 pixels. Scripts (numbers only, no pictures):
`python -I server/evidence/5201/check_panel.py --cap <stock2> [--stock3608 <picture>]`,
`python -I server/evidence/5201/ping_dot.py <stock2>`, `python -I server/evidence/5201/coast_check.py <stock2>
<plots.json>` (each a few seconds).

| number | described | recorded | result |
|---|---|---|---|
| rectangle 0 of the huge save (the box was not read live: a wrapped whole map, 128 columns and rows 0..79, taken as columns -1..126 with the low row even and the high row odd, the parity chosen to fit xmin; padding clamped to 0) | x -4160.00..4064.00 (width 8,224.00), centre y -27.71 | from the two clicks at panel x 80 / 240 (camera look-at at z 0): width 8,223.88, xmin -4160.00, centre y -27.61 | width and centre y equal within 0.12 world units (0.005 px); xmin by construction |
| the vertical alignment step | does not fire (the offset map rectangle) | the centre equals the box centre | yes |
| bands outside the map (spare cells, fog texture) | 8.37 px at the top and the bottom | rows 0-8 and 181-189 without one ocean pixel, rows 9 and 180 the first | yes |
| hex corners, the plot centre rule (64 q + 32 r + 32 - ox, 55.43 r - oy) | the ping at plot (64, 42) centred at panel (163.11, 89.61) | the ping's pixels (162-163, 89-90) | yes (2.5's alpha within 0.03, below) |
| dot radius 32 world units = 1.245 px, falloff 0.8-1.0, blend in gamma space | alphas 1, 1, 1, 0.75, 0.18 at five pixels | 1, 1, 1, 0.72, 0.20 (all three channels alike) | within 0.03 |
| ping colour, blink, length | (255, 255, 0), on/off 0.2 s, 5 s | exactly (255, 255, 0); 0192: on and off about every 0.4 s for about 5 s, never after 5.4 s | yes |
| frame: frustum on z = 10.1167, white, alpha sqrt(c), 5 px along the diagonals, ring 0-1-3-2 = bl-tl-tr-br | per pixel over click1's panel | 1,080 of 1,080 pixels within 8 levels, median 0.2, max 2.1; z = 0 or 12, 4.5 or 5.5 px, or the other assignment are worse | yes |
| territory = colour B, majors' SecondaryColor (the BACKGROUND colours), city-states' COLOR_PLAYER_MINOR_ICON | England (108,2,0), Germany (179,177,184), Aztec (161,57,34), Maya (197,140,98), Egypt (255,251,3), Ottoman (247,248,199), city-states (0,0,0) | each present exactly (513-2,087 px) | yes |
| city dots = colour A, majors' PrimaryColor (ICON), city-states' SecondaryColor | Germany (36,43,32), Maya (23,62,65), Aztec (136,238,212), Egypt (82,0,208), Ottoman (18,82,30), England (255,255,255); city-states' light colours | each present exactly in small clusters (17-83 px) | yes |
| curved land edges (2.4) against straight hexes | land / water class of 47,244 pixels away from fog and sprites | curves as read 98.96 % agree, straight hexes 98.34 %, the quarter points reversed 98.81 % | the curve as read fits best (*2026-12-22: the rest is at least in part the coast's own points, 2.4 step 1 [I]; not measured again*) |
| the view step with padding (not clamped), the drawn width and the fog curves on a small box: 0552's stock 'revealed' shot (`F:/c5-64bit-work/0552/shots/c5h-a-s-revealed.png`, Small Continents 66 x 42, box low (11, 20) high (49, 25) from mm_cells, the block 42..49 x 20..25 explored; `python -I server/evidence/5201/fog_check.py <shot> 3 314`) | paddingX 3, drawn width 314 (W1's broadcast): rectangle x -1569.02..1281.02, y -779.13..945.41 (wide case, pad 161.0), 0.11017 px per unit, N = 2 | land green / water blue against the fog texture in the panel window x 215-319, y 55-134 | **8,400 of 8,400 pixels agree** (curves as read; straight hexes 98.36 %, quarter points reversed 99.29 %; with paddingX 0 / 320 only 97.14 %, a 2-3 px x shift: the drawn width matters) |
| the fog texture | fixed to the panel, not to the world | 0552's shots: the parchment with the game's logo at the same panel place in every state | yes |
| the frame's threshold (drawn only while the minimap rectangle is larger than the frame box) | t0 of 0552 (a box of 7 x 5 plots, rectangle 603 units wide): no frame | no frame in the t0 shot; a frame in the revealed shot | yes |

*Correction to 0177 (`research/02-exe-internals/disable-systems-and-masks.md` section 5, "fog (black unexplored plots)"):
the black areas of that picture are city-states' territory (colour B = COLOR_PLAYER_MINOR_ICON, black); unexplored
plots show the fog texture, a light parchment-like texture fixed to the panel. The lead carries the one-line correction
there (outside this ticket's touches).*

**Not checked** (no recorded data for them, or not measurable in these pictures): the textures' contents and the uv
scales and offsets (0.002 / 100, 211, 176; ice 0.01 / 48) and whether they are read as sRGB; the clear colour; the MSAA
path; N above 2 (0552's t0 box gives N = 5, but its explored cells were not recorded); the grid's world sizes
themselves (only their aspect on Small, from paddingX); the alignment step firing; the second rectangle's copies at the
seam; the ice and river layers' geometry; the mountain sprite and its size; a city dot's shape (same code as the ping);
the frame threshold's exact value (1.0); the selected-unit dot's period and colour; the dot removal event's sender;
behaviour with no explored plot; build 26577625 (0727: the view step and the render entry are byte-equal outside
relocations; the rest not compared). A fresh DIAGNOSTIC capture that would close most of these: a Small map at T0 with
`mm_cells.py` cell and box dumps beside 4-5 panel pictures (load, after `mm_block.lua reveal`, a selected unit, a ping,
a camera move), the texture files copied to scratch for the uv check.

## 3. The server's pass: c5r::minimap (ticket 5202) [C code, L offline against step A]

Written 2026-12-01 03:47-04:40 EST by lead-0377-w4 (ticket 5202, branch `task-5202-minimap-c5r`), from section 2's
description only (D83: no decompiler, no EXE bytes; the seven Minimap textures are read from the player's install at
run time). Code: `render/include/c5r/minimap/minimap.h`, `render/src/minimap/{inputs,textures,draw}.cpp`; tests
`render/tests/minimap/`, `server/tests/render/scenebundle/minimap_inputs_test.cpp`. It adds no option key: the feature's
option is `[Renderer] ServerMinimap` (id 51, default 0), owned by 5203 (D255).

### 3.1 The interface 5203 calls

- **CPU raster, not GPU.** 320 x 190 texels and a few hundred thousand small triangles (the huge save's ice mesh is
  427,774 of them); a CPU raster gives the same bytes on every machine, so the tests compare texel by texel, and it needs
  no device on the render thread. The server copies `rgba()` into the shared texture only when `sequence()` moved. Its
  cost was not timed (D106: no timing on the workstation); the whole comparison tool (game textures loaded once, four
  states drawn twice each) ran in 10 s wall on the workstation under load [I: an upper bound, not a measurement].
- **Inputs** (`c5r::minimap::Inputs`, a plain struct, all values the feed and the camera block can give):
  `panel` (width, height, paddingX, drawnWidth from the EXE's MinimapTextureBroadcast and 2.1's rule), `map` (W, H, wrap,
  the grid's world size and offsets; `setDefaults()` gives 64 W x 55.4256 H and W x 32, H x 27.7128 when they are 0),
  `box` (the active block's explored box as the EXE holds it, read as 0727 and `mm_cells.py` read it, or recomputed
  with 0727's rule: the MC's Q3, the view follows the EXE's box), `plots` (W x H of `Plot`: terrain class 0 land /
  1 coast and lakes / 2 ocean, flags mountain and explored (the current fog), the owner on land cells, the river edge
  bits), `colours[64]` (colour A and B per player as bytes), `cities` (plot, owner, in the EXE's list order), `dots`
  (pings and the selected-unit dot as drawn now: plot, RGBA, size factor), `iceTriangles` (the polar ice mesh as world
  triangles), `frame` (per view the four ground corners, 0 near-left, 1 far-left, 2 near-right, 3 far-right).
- **How 5203 fills them** (`minimap_inputs_test.cpp` `FillPlots` does it from the feed): terrain class from the
  PlotRecord's terrain (5 coast, 6 ocean, else land); mountain = plot type 0; explored = fow bit 0; owner only when land;
  river edges only when `known` bit 2 is set (ticket 0631). Colours from the PlayerRecord's `colour` (PlayerColors row):
  each channel **(int)(float32 value x 255)**, so a database value 0.0509803921568627 gives 13, not 12 (Assyria's icon,
  checked against the picture [L]); a major: A = PrimaryColor, B = SecondaryColor; a city-state (PlayerRecord flags
  bit 0): swapped (2.1). Cities: the feed has no city plot (PlotRecord flags bit 4 is never set, `srv_feed.h`), so 5203
  needs a source for them (epic brief 4.5). The frame: `groundCorners(invView, p00, p11, waterZ, out)` from the camera
  block's inverse view and projection at the grid's water height (2.6). The dots: `DotList` keeps the EXE's dot clock
  (`ping(id, plot)` yellow 0.2 s / 5 s, `selectUnit(plot)` id 0 white 0.5 s, `set`, `remove`, `advance(seconds)` returns
  true on a blink or an end, `fill(dots)`).
- **Calls:** `Textures::load(GameFiles)` (NotFound names a missing file; no stand-in texture, D118), `Minimap::init(tex,
  Options)`, then each frame `Minimap::update(inputs, &changed)`; `rgba()` (R8G8B8A8_UNORM rows top-down, alpha 255),
  `sequence()`, `counters()`, `statsLine()`. `viewStep(inputs)` gives rectangles 0 and 1 and N (2.2), the same numbers
  the click mapping needs if route (b) writes the rectangle as data.

### 3.2 The layers as implemented (2.3's order)

| # | layer | as section 2 says | deviation |
|---|---|---|---|
| 0 | clear (0, 0, 0, 1) | yes | - |
| 1 | deep water quad over rectangle 0 | uv = world x 0.002 (the +211 offset is a whole number: no shift) | - |
| 2, 3 | coast, land cells: polygons with 2.4's curved edges, N from 2.2 step 4 | yes, texture alpha | - |
| 4 | territory per owner in first-met order, culture texture x colour B (to 2.2 and back) | yes | - |
| 5 | polar ice: each triangle at -W, 0, +W when it meets rectangle 0 | uv = world x 0.01 | per triangle, not per chunk box |
| 6 | rivers | the River system's mesh is not an input | **stand-in [I]:** each river edge bit becomes a quad 10 world units wide in the shallow-water texture. *Since 2026-12-02 (ticket 5207, 6.1): the River mesh is an input (`Inputs::riverMesh`, C5MM version 2) and drawn as the EXE does; the stand-in only without it* |
| 7 | sprites: cities (colour A, half size 32), dots, mountains (MiniMapMountain), per view rectangle | yes, dot falloff 0.8-1.0 | - |
| 8 | unexplored cells with the fog edges, MiniMapFog at the panel position | drawn in the **drawn area**, uv over the drawn area | the correction in 2.3 |
| 9 | the camera frame (12 vertices, 16 triangles, RGB c, alpha sqrt(c)) when the rectangle exceeds the frame box | yes, per view and rectangle | - |

Sampling: linear, wrap, mips (trilinear with the LOD of the panel's texel footprint), **through sRGB views** (3.5), the
result raised to 1/2.2; blending source alpha over, rounded to 8 bits after every draw; filter weights to 8 fraction
bits (`Options::filterWeightBits`; 0, 6, 8 and 9 bits give 83.55-84.50 % equal on the load state before the colour fix,
8 the best). Triangles are rasterized at pixel centres with 1/256-pixel snapping and a tie rule that gives a shared edge
to one triangle. Not drawn, as the EXE: unit dots (other than the selected-unit dot), resources, improvements, roads.

### 3.3 FR2: the cached levels and the counters

The picture is kept in two cached levels below the frame. `update()` keys them on the inputs' C5MM bytes (the ice
compared on its own, 10 MB on the huge save): **layers 0-6** (water, coast, land, territory, ice, rivers) on everything
but the fog bit, the cities, the dots and the frame; **layers 7-8** (sprites, fog) on everything but the frame.
- a change of the terrain classes, owners, colours, river bits, ice, the box, the panel or the map: every layer
  (`fullRedraws`);
- a change of the fog, the cities or the dots (a ping's or the selected unit's blink, 2 to 5 times a second in stock):
  layers 7-8 over the kept layers 0-6 (`partialRedraws`);
- the frame corners alone (a camera move): the frame over a copy of the cached base (`frameOnlyRedraws`);
- nothing: `changed = false`, the sequence number kept (`unchanged`).
`statsLine()`: `minimap: seq S full F partial P frame-only R unchanged U`, the line the server logs. Checked: unit
tests `fr2_counters` and `draw_layers_synthetic` (a partial and a frame-only picture each byte-equal to a fresh full
draw of the same inputs) and, on the recorded states, one pass object over the four states in name order gives
`seq 4 full 2 partial 0 frame-only 2 unchanged 0` with **every picture byte-equal to a fresh full draw** (click1 ->
click2 -> load share their base). The EXE redraws everything on every camera record and every blink (2.7).

### 3.4 The inputs' file form 'C5MM' version 1 and the scene-bundle member

Little-endian, fixed layout: 16-byte header (magic `C5MM` 0x4D4D3543, version 1, header bytes 16, reserved 0); panel
4 x i32; map W, H i32, wrap u32 (0/1), gridWorldW, gridWorldH, ox, oy f32; box 4 x i32; counts u32 plots, cities, dots,
views (<= 4), ice triangles; colours 64 x (A RGBA, B RGBA) = 512 B (608 B so far); then per plot 4 B (class, flags,
owner i8, river bits), per city 8 B (plot, owner i32), per dot 12 B (plot i32, RGBA, size f32), per view 32 B (four
corners x, y f32), per ice triangle 24 B. Refused: short header or fixed block or records (`Truncated`), magic
(`BadMagic`), version (`BadVersion`), header bytes or reserved, wrap flag above 1, a count out of range, bytes after the
last record, and anything `validate()` refuses (`BadLayout`, the field named). Member test:
`server/tests/render/scenebundle/minimap_inputs_test.cpp` (positives, a negative per check, then the huge library
bundle's feed filled as 5203 will, written as C5MM, read back byte-equal, drawn with the install's textures, FR2 checked).
**Taken over by 5203 (rule A, lead-0377 #25304):** the recorder writing the member, the player (`sceneshot`) replaying
it, its manifest kind and the `format_version` raise, when server.exe can draw the minimap.

### 3.5 Results against step A's texture (2026-12-01, workstation) [L offline]

Data: the library bundle `C5H-0301-HUGE_0350_20261122-124422_workstation` (feed.bin's first whole plot table, equal to
3608's huge `plots.json` in 10,240 of 10,240 plots for land / water and revealed: the same game state as 0035's stock2
captures; the PLAYERS records; the database copy `units/gen0000000001.db` for PlayerColors and Colors; the ice member
for the ice mesh), 0035's stock2 panels (load, click1, click2) with their camera records, 0552's
`c5h-a-s-revealed.png`; textures from the owner's pure_vp install (Vibrant Textures present, D94). City plots: the
recording has no city list, so **the city plots are taken from the load picture** (the centre of each cluster of texels
exactly equal to an owner's colour A, on a land plot of that owner: 122 cities). Rivers: no river edge bits in a 2026-11-22
recording (before 0631), so the river layer is empty in these states. The box (-1, 0, 126, 79) and the grid size
8192 x 4434.05 are 2.11's.

| state | texels | equal | within 2 levels | within 8 | beyond 8 levels by layer (pass's own layer ids) |
|---|---|---|---|---|---|
| huge_load (stock2 panel_load, load camera) | 60,800 | 53,297 (**87.66 %**) | 60,177 (98.98 %) | 60,208 (99.03 %) | coast 162, territory 286, land 66, fog 29, ice 21, water 10, sprites/frame 18 |
| huge_click1 (camera moved) | 60,800 | 53,353 (**87.75 %**) | 60,175 (98.97 %) | 60,206 (99.02 %) | coast 162, territory 288, land 66, fog 29, ice 21, water 10, sprites/frame 18 |
| huge_click2 | 60,800 | 53,241 (**87.57 %**) | 60,169 (98.96 %) | 60,200 (99.01 %) | coast 162, territory 290, land 66, fog 29, ice 21, water 10, sprites/frame 22 |
| small_revealed (0552, fog and bars only, explored areas masked) | 52,808 | 41,380 (**78.36 %**) | 52,082 (98.63 %) | 52,083 (98.63 %) | 725, all on the camera frame (no camera record for that shot); bars 1,140 of 1,140 equal |

Causes of the rest, by count:
- **+-1 level (about 11 % of texels; the bulk of "unequal"):** every layer, both signs (huge_load: water B channel -1 in
  1,537 texels, +1 in 636; fog +1 in about 520 per channel). GPU arithmetic (the filter, the sRGB decode, the 1/2.2
  power) against the CPU's float; 8-bit filter weights did not change it. [I: the GPU's own rounding was not read.]
- **Beyond 8 levels, huge_load's 592 texels** (scratch classification by the nearest plot): 333 at a land / coast /
  ocean class edge (single texels along the curved coast, the sub-pixel place of a 2.5-px-per-plot curve), **180 on
  plots with a river (the River mesh is not in the recording)**, 20 on city plots (dots placed from the picture), 59 other.
- **Not checked by these states:** the river layer (stand-in, above), pings and the selected-unit dot (no recorded
  picture with its inputs), N above 2 (the huge save's N is 2; 0552's small box N = 2 too), the alignment step firing.
- Variants measured on huge_load: textures decoded as plain UNORM (no sRGB): 17.24 % equal; colour bytes truncated in
  double instead of float32: Assyria's 47 city texels and its territory missed (84.46 % equal before the fix).

### 3.6 Tests and commands

| what | command | result (2026-12-01) |
|---|---|---|
| unit tests (ctest `c5r_minimap_test`: view step on the huge and the small box against 2.11's numbers, validate, the file form and its refusals, the dot clock, ground corners, every layer on synthetic textures, FR2 counters and the frame threshold, the install's seven textures) | `python -I perf/quietlock/quietlock.py run --who <t> --what "minimap tests" -- python render/build.py --build-dir C:/c5-64bit-work/<t>/rb --test -R c5r_minimap` (or `--target c5r_minimap_test` and run the exe with C5R_GAME_DIR and C5R_WORK) | 9 run, 0 failed checks, 0 skipped |
| the same under ASan (MSVC /W4 /WX too) | `python -I perf/quietlock/quietlock.py run --who <t> --what "minimap asan" -- python render/build.py --asan --build-dir C:/c5-64bit-work/<t>/rb-asan --test -R c5r_minimap` | `render/build.py: tests passed, 0 skipped, 0 ASan reports` |
| the recorded states (scratch, never in git) | `python -I render/tests/minimap/mkstate.py --out F:/c5-64bit-work/<t>/states --bundle C:/c5-64bit-work/scene-library/bundles/C5H-0301-HUGE_0350_20261122-124422_workstation --stock2 F:/c5-64bit-work/0035/captures/huge/stock2 --shots0552 F:/c5-64bit-work/0552/shots` | 4 states, about 1 min |
| step A comparison (built, not a ctest test) | build `--target c5r_minimap_compare`, then `C5R_GAME_DIR=<install> <rb>/tests/minimap/c5r_minimap_compare.exe <states> [--state NAME] [--srgb 0] [--weight-bits N] [--diff-out <scratch>]`; no folder: `SKIP: ...`, exit 77 | the table in 3.5; `FR2: minimap: seq 4 full 2 partial 0 frame-only 2 unchanged 0; every picture equal to a fresh full draw: yes` |
| scene-bundle member | `python -I perf/quietlock/quietlock.py run --who <t> --what "scenebundle minimap" -- python -I server/tests/render/scenebundle/build_scenebundle_tests.py --out C:/c5-64bit-work/<t>/sb --run --only minimap_inputs_test` (C5R_EXE, C5R_GAME_DIR set; C5_SCENE_LIBRARY optional; builds its own c5render, about 3 min) | `huge bundle: 10240 plots, land 2689, mountains 66, explored 9808, owned land 2516, players 33`, `minimap: seq 4 full 2 partial 1 frame-only 1 unchanged 1`, `RESULT: 31 passed, 0 failed, 0 skipped`; last line `build_scenebundle_tests: OK: 1 test program(s) passed in ...\sbin` |

### 3.7 Not verified

- Live: nothing here ran in a game; the integration, the copy and the click agreement are 5203 / 5204.
- The river layer (a stand-in), pings and the selected-unit dot against a picture, MSAA's resolve, N above 2, the
  vertical alignment step, the second rectangle's copies at the seam (drawn, not compared: they fall outside the panel).
- Build 26577625: the description is 4390913's; the pass takes no address.
- The pass's CPU time (D106).

## 4. The server's minimap on the product path (ticket 5203) [C code, L offline; live smoke: 4.9]

Written 2026-12-01 07:27-... EST by lead-0377-w5 (ticket 5203, branch `task-5203-minimap-int`). Own code from sections 1-3
(D83); no EXE address, offset or pattern of build 26577625 anywhere (D202); no code write to the EXE (D228): the view mask
bit is the proxy's existing data path, the box is read, the texture is written by `CopyResource` on the EXE's own device.

### 4.1 Data flow

| step | where | what |
|---|---|---|
| option | `[Renderer] ServerMinimap` (id 51, default 0, `docs/OPTIONS.md`); `proxy/src/proxy_shell.cpp` `MinimapLines` | with ServerRenderer = 1 and this boot writing the render lines: `render_minimap=1` in server.cfg, `ProxyUiBridgeRt::RequestMinimap()`, and the view mask may clear bit `0x80000` (`Mask::g_bMinimap`, set in OnBoot only with the composite loaded); otherwise one line `shell: [Renderer] ServerMinimap = 1: ...` says why and nothing changes |
| broadcast | `proxy/src/proxy_ui_bridge_rt.cpp` `MinimapHook` / `MinimapTryWrite` | the bridge's minimap listener (5200's) writes `VPShellMinimap` at offset 640 (handle, size, paddingX, the bridge's install generation = the load) |
| box | `proxy/src/proxy_minimap_fog.cpp` `ReadActiveBox` (ticket 0727's checked block walk, a read-only reader armed apart from the fix: it works with FixMinimapUnexplored off) | every EXE frame on the main thread (the bridge's frame hook, after 0727's apply): the active slot's box low/high, the slot, the "no plot yet" byte, the block's size and the handler's wrap byte |
| route (a) | `proxy/src/proxy_ui_bridge.cpp` `UiBridge::MinimapRoute` (pure, unit-tested), glue `RouteFrame`, view mask `ProxyShellMinimap::SetClear` | 4.3 |
| proxy part | `VPShellMinimapLive` at offset 704 (`shell_shared.h`), seqlock `seqP` | the box, `boxGen` (+1 at every change of box or slot), the load generation; counters `bitCleared`, `boxChanges`, `pulses`, `pulseWaits`, `rePulses`, `liveLosses` |
| server pass | `server/src/render/srv_minimap.cpp` `MinimapPass` (render thread: `feed` after every drain, `tick` after the polls, `releaseDevice` with the device) | fills `c5r::minimap::Inputs` (4.2), `Minimap::update` (FR2: draws only on change), writes `rgba()` into the older of two shared textures, publishes it (4.5) |
| server part | `VPShellMinimapLive`, seqlock `seqS` | pid, state (NONE / PUBLISHING / WAITING / FAILED), epoch of the two textures, size, format, newest slot, `picSeq`, `picBoxGen`, `picLoadGen`, `heartbeatQpc` (every tick), pictures, skipped |
| compositor | `shell/composite/minimap_copy.cpp` part 3 `MinimapServer_OnPresent` (every Present of the target swap chain, after the probe's place; never with `minimap_probe` not 0) | resolves the broadcast's handle through the view table (5200's `MinimapCopy_Resolve`, the EXE checked by the same pattern row as the probe), opens the server's two textures by name, copies the newest into the EXE's texture (4.4), writes the compositor part |
| compositor part | `VPShellMinimapLive`, single stores | `copyState` (NONE / LIVE / WAITING / FAILED), `ackServerPid`, `ackEpoch`, `ackLoadGen`, `copies`, `copyFailures`, `ackPicSeqLo`, `liveQpc` (one 64-bit interlocked store at every Present while LIVE) |

### 4.2 The inputs (minimap-server.md 3.1's recipe)

- Plots: `SrvFeed::CopyPlots` (the live feed, re-read at a new snapshot generation or changed plots) -> `MinimapFillPlots`
  (terrain 5 coast, 6 ocean, else land; plot type 0 mountain; fow bit 0 explored; owner on land; river edges when known
  bit 2). The pass does not read through the recording feed: no new PLOTS caller, the feed's read order is unchanged.
- Colours: the drains' player rows (`PlayerRecord::colour` = the PlayerColors row ID) and the game database copy
  (`SrvFeed::GetUnitDatabase`; the host asks for it with `SrvFeed::SetModelDatabaseWanted(true)` when render_minimap=1):
  PlayerColors (ID, PrimaryColor, SecondaryColor) and Colors (Red, Green, Blue), each byte `(int)(float32 x 255)`
  (`MinimapColourByte`; 0.0509803921568627 -> 13), A = primary and B = secondary for a major, swapped for a city-state.
- Cities: the feed's kinds 4-6 now carry the city's x, y in a[3] (ticket 5203 (B), `SrvFeed::PackCityXY`: x in bits 0-15,
  y + 1 in 16-30, 0 = not known; read by ICvCity1::GetX / GetY, the plain member reads ticket 5062 audited). The pass keeps
  the EXE's list rule (2.5): a created city appended, a captured one recoloured in place (owner a[0]), a destroyed one
  replaced by the last entry; the list cleared at kLoadBegin. Keyed by the plot (a captured city gets a new id).
  Consumers of kinds 4-6 at the change: none on the render side before 5203 (`srv_remote_feed.cpp` writes them,
  `srv_minimap.cpp` is the only reader); a[3] = 0 keeps every older reader's meaning.
- Panel: `VPShellMinimap` (width, height, paddingX; drawn width = width - 2 paddingX).
- Box: the proxy part (route (a)'s box, so view, picture and clicks follow ONE box: the EXE's own, 0727-corrected when
  that fix is on). Chosen over recomputing it from the plot records because the EXE grows its box incrementally (and
  keeps the first plot for the wrap side), which 0727's from-all-cells rule reproduces only after a re-fog; the click
  rectangle is made from the EXE's box, so the picture must use exactly that box.
- Map: W, H from the plot table; wrap = the handler's wrap byte; ox, oy and the grid's world size from the camera block's
  grid constants by `MinimapFillMap` (4.11: oy = the grid's oy less 128.0033 x sy, the size samplesX x sx by samplesY x
  sy). *Correction 2026-12-01 (ticket 5205, 4.11): 5203 passed the grid's oy itself (2 rows off: the frame 2 plots north
  of the land, W7 #25845) and a height of width x 190 / drawn width (2556 on 66 x 42) or 55.4256 H; replaced: "ox, oy from
  the camera block's grid constants; the grid's world width 64 W and height = width x 190 / drawn width when the panel is
  padded, else setDefaults (55.4256 H)".*
- Frame: per view of the camera block (status OK) the inverse of `view[v]` (affine) and `proj[0]`, `proj[5]` ->
  `groundCorners` at z = `kMinimapWaterZ` 10.1167 [I: 2.6's huge-save value, not read per map]; in the strategic view
  the last frame stays (as the EXE's).
- Not drawn (gaps, ticket 5204): pings and the selected-unit dot (policy rows 407/408 are consumer exe: no feed path
  without new override work), the polar ice (the ice tap's mesh is not handed to the pass), the River mesh (3.2's
  stand-in quads from the river edge bits). *Corrected 2026-12-02 (ticket 5207, section 6): all four are drawn now; the
  ice and River mesh hand-off in srv_render_host.cpp waits for the MC (6.1, held file). Also: the panel's drawn width is
  not width - 2 paddingX when width - drawn is odd (6.4, `MinimapDrawnWidth`).*

### 4.3 Route (a) (MC #25231): the pulse and its counters

The EXE's click maps through the rectangle its own render's view step writes (1.2, 2.8), so bit `0x80000` may stay
cleared only while that rectangle was made from the current box. `UiBridge::MinimapRoute::Step`, once per EXE frame:
- not live (the option not in effect, the box not readable, or the compositor not LIVE for the proxy's load generation
  with a liveQpc younger than 1000 ms): the bit is kept; the EXE renders whenever its redraw word is set, i.e. with the
  box of that frame. A LIVE -> not live change while the bit was cleared is counted (`liveLosses`).
- live: the bit is cleared, except for ONE frame (a pulse) whenever the box the EXE rendered last differs from the
  current box: a box change, a new GameViewState (the view mask's `ViewGen`, +1 at every GameViewState it takes, which also
  drops the clear at once), or going live in the frame the box changed. The pulse waits until the server's newest
  picture is of the current `boxGen` (`picBoxGen >= boxGen` for the same load), at most `kPulseWaitFrames` = 30 frames
  (`pulseWaits` counts the pulses that did not wait for it), so the panel never shows a picture of another box than the
  clicks use. A box that changes again inside the pulse frame gets another pulse at once (`rePulses`), never a second
  render inside one frame (MC condition 3).
- The view mask applies a change at once on the main thread (`Mask::MinimapApplyGuarded`, under the mask's lock and
  SEH), so the pulse reaches this frame's minimap entry; the 10 ms watcher and the Update hook apply the same rule
  (`ClearBits`: + `0x80000` while `g_bMinimap && g_bMinimapClear`); after its first 20 writes the route's writes log no
  line (the counters do).
- The compositor copies again after every pulse frame (the proxy's `pulses` counter moved: `pulseCopies`), because the
  EXE's pulse render overwrote the texture; until that Present the panel shows the EXE's own picture of the same box
  for one frame. Whether that one frame is visible at 60 and 144 Hz is MC condition 1: live smoke (4.9).
- Re-fog (0727) and the observer switch: 0727's apply recomputes the box and sets the redraw bits; the reader sees a new
  box (or another active slot), so the route pulses like any box change [C by construction; live: 4.9].
- Lines: `minimap route (a) (ticket 5203): LIVE ... / not live ...` at each change (at most 60), and every 3,600 Updates
  `minimap route (a): LIVE|not live, steps S (live L), went live W, box gen G, box changes C, pulses P (waited for the
  server Q, again in the pulse frame R), live losses X, broadcasts written N, load gen Y, bit now B`.

### 4.4 The compositor copy and the readiness rule

- Readiness of the broadcast block (the probe's fault, 1.6 and 5200 #25405): the proxy writes `VPShellMinimap` as soon as
  the main section OPENS; the header's magic is not required. The block is the proxy's alone, the section is zero-filled
  when made and no producer of either hand-over clears it (Scene::attach of the ring hand-over and srv_v3_sink.cpp create
  or open it and write only their own fields), and the reader accepts the block by its own seq and version. The ring
  hand-over never writes `VPSHELL_MAGIC`, so the old rule never wrote the block on the product path. The offline case
  that covers it: the compositor host's section 4 runs on a section whose header magic is 0 (`memset`), as the ring's is.
- The copy: the newest slot under its keyed mutex (`AcquireSync(1, 0)`, `CopyResource`, `ReleaseSync(1)`; busy: retried
  at the next Present, counted `busy`), only when `picSeq` changed, the proxy gave a pulse, the target was resolved
  anew, or (since 5205, 4.11) the proxy's bit is cleared again after a Present saw it set or `liveLosses` moved (the
  return to live: `reliveCopies`); the source's format must be in the target's R8G8B8A8 typeless group (`MinimapCopy_SameRgba8Family`: the server's
  TYPELESS into the EXE's TYPELESS / UNORM), the size and mips equal. The server's picture of another load generation is
  not copied (`picLoadGen`). Reset: a new broadcast seq or load generation re-resolves the handle; the composite's resource
  release (resize, retarget, unload) drops target and textures (`MinimapServer_Shutdown`); a new server epoch (a new size
  or a rebuilt server device) reopens by the new names. A failure (no resolve, a size or format the target does not take,
  a failed copy, an exception) is one LOUD line (at most 40) and FAILED until another load or epoch: the proxy keeps the
  EXE's own minimap. `[composite] minimap_server=1` (default; 0 = a kill switch).
- The server writes the slot that is not the newest (`AcquireSync(0 or 1, 0)`, `UpdateSubresource`, `ReleaseSync(1)`,
  `Flush`); a held slot is skipped (`skipped`) and the picture written at the next tick.

### 4.5 The server's states and lines (render.log)

`minimap: render_minimap=1 ...`, `minimap: the seven Minimap textures loaded from the install`, `minimap: player colours
from the database copy ...`, `minimap: two shared textures 320 x 190 R8G8B8A8_TYPELESS made (epoch E ...)`, `minimap:
waiting: <reason>` at each change of reason (render.log only), and every 60 s when it changed the FR2 line `minimap: seq S
full F partial P frame-only R unchanged U; published N, skipped K (slot held), waits: broadcast A, box B, plots C, load D;
cities N (events E, without x,y X); epoch E; state publishing|waiting|FAILED`. Textures missing or the shared textures not
made: one LOUD line and FAILED (the compositor never goes LIVE; the EXE draws its own: the stock picture, no report).

### 4.6 Rule A: the member minimap.c5mm (format version 12)

`server/src/render/srv_scene_bundle.*`: kind `minimap_inputs`, path `minimap.c5mm`, content check `decodeInputs`;
`kFormatVersion` 12 (`kMinimapFormatVersion`; versions 9-11 still read); render_config `render_minimap` "1" needs the
member or a note starting `gap: minimap` (`kMinimapNote`); the member while render_minimap is not "1" is refused.
`srv_scene_recorder.*`: `setMinimap` (the host sets it with render_minimap=1) writes the C5MM bytes of the inputs of the
newest picture at the span's end, or the gap note. `srv_scene_sources.*`: `LoadMinimapMember` (the player's loader).
Outside 5203's touches: `server/tools/sceneshot/sceneshot.cpp` does not call `LoadMinimapMember` yet (a follow-up line
for 5204 or the MC).

### 4.7 Tests and commands (2026-12-01, workstation) [L offline]

| what | command | result |
|---|---|---|
| route (a), the bridge's minimap case and the broadcast block on a magic-0 (ring) section | `python -I proxy/tests/ui_bridge/test_ui_bridge.py --scratch <dir>` | `test_ui_bridge: 9/9 passed` (207/207 checks, proxy toolchain and ASan) |
| the member (rule A), the server's fill, the player's loader | `python -I server/tests/render/scenebundle/build_scenebundle_tests.py --out <dir> --run --only minimap_inputs_test` (C5R_EXE, C5R_GAME_DIR, C5_SCENE_LIBRARY) | `RESULT: 45 passed, 0 failed, 0 skipped` |
| server.exe | `server/build_server.py --src <pin copy> --deps <pin deps> --config release --offline --no-proxy --out <dir>` (C5_RELEASE=Release-5.5) | `build_server: OK in 425 s` |
| every builder of the changed shared sources | `bash server/evidence/5203/allb_5203.sh 1`, then `2` (runbook 2.10) | 4.10 |
| the live smoke | `server/evidence/5203/drv_5203.sh` (lay, swap, opt, remove, restore) and `run_smoke.sh INSTANCE` (one arm), `mmlive_read.py <section>` | 4.9 |
| the box reader | `python -I proxy/tests/minimap_fog/test_minimap_fog.py --scratch <dir>` | `test_minimap_fog: 15/15 passed` (142/142 core, 166/166 binding, ASan) |
| the compositor copy | shell build (runbook 1.5), then `C5_SHELL_BUILD=<build> PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -m pytest -q shell/tests/test_minimap_copy.py`; the host alone `<build>/bin/minimap_copy_host.exe` | `6 passed`; `minimap_copy_host: OK 133 checks` (section 4: a fake server's two named keyed-mutex textures on WARP, LIVE, busy, pulse copy, stale heartbeat, resize, new load, new epoch, size and resolve failures, a missing name, the kill switch) |
| the option | `python -I ipc/build.py --arch x64 --target test_options`, then `build/x64/Release/options/test_options.exe docs/OPTIONS.md <scratch>` | `1462 passed, 0 failed` |
| the proxy | `python -I -X utf8 proxy/build_proxy.py --src <pin copy at deps/dll.lock> --out <dir>` | `build_proxy: OK` |

### 4.8 Not verified

- Live (4.9 ran one arm): MC condition 1 (the pulse frame's visibility at 60 and 144 Hz), condition 2 (box changes per
  turn on an early and a late save, the re-fog and the observer switch), condition 3 beyond the one box change seen, a
  reload, the cost of a full redraw.
- The grid's world height on unpadded maps and `kMinimapWaterZ` per map (4.2 [I]).
- The order of the EXE's city list after a capture against the pass's rule (2.5 [C], not compared live).
- The player (sceneshot) drawing minimap.c5mm (4.6).

### 4.9 Live smoke [L] (2026-12-01 08:24-08:4x EST, c5h-55-c, MC-B's GO #25646)

Set-up: instance c5h-55-c (EXE build 26577625, VP 5.5 mods + EUI, the instance's own VP DLL kept); the 0.1b6
installer (sha256 845a18ed...) laid by `run_installer.py` with its defaults (ServerRenderer = 1, the release option set);
then swapped in by SHA-256 backup: `VP64/server.exe` (96d06574...), the proxy `CvGameCore_Expansion2.dll` (5250759d...)
and `vp64helper.exe` from build_proxy, `shell_composite.dll` (71dd91c0...) with its manifest rewritten (all built from
b2376c436); `VP64Options.ini` `[Renderer] ServerMinimap = 1` (the laid file backed up by hash). Save: W6's turn-0 Small
Continents game (66 x 42, start 55,14) copied as `C5H-5203-T0` (sha256 3681fb34...). Driver
`server/evidence/5203/drv_5203.sh` + `run_smoke.sh` (one arm), counters `mmlive_read.py`. One launch; no box, no crash.

| what | result |
|---|---|
| option and boot | vpproxy: `shell: [Renderer] ServerMinimap = 1: server.cfg gets render_minimap=1 ...`, `minimap box reader: on (Steam build 26577625 ...)`, `ui bridge: minimap on ...`, the view mask's rule names `Minimap (0x80000) cleared while the server's minimap is live` |
| readiness on the ring hand-over | `minimap broadcast (tickets 5200, 5203): broadcast 1 written to the main section: handle 1931, 320 x 190, paddingX 0, load gen 1` and broadcast 2 (paddingX 3) at the load, broadcast 3 at `UI.RequestMinimapBroadcast()`: the probe's fault (1.6) is gone |
| server | render.log: the seven textures loaded, colours (150 PlayerColors rows, 244 Colors rows), `two shared textures 320 x 190 R8G8B8A8_TYPELESS made (epoch 1 ...)`; the FR2 lines over 5 min: `seq 15 full 3 partial 1 frame-only 11 unchanged 12049; published 15, skipped 0`; waits before the load's broadcast 1297 passes, box 1 |
| compositor | `minimap_server: broadcast 2 (load gen 1): handle 1931 resolved, 320 x 190, mips 1, array 1, format 27 ... bind 0x28 ...`, `the server's two textures opened`, `first copy of load gen 1: picture seq 1, slot 0`, `LIVE (load gen 1 ...)` 2.5 s after the broadcast; at the end (block): copyState LIVE, copies 23, copyFailures 0 |
| route (a) | vpproxy: `LIVE: ... (load gen 1, box 53,11..57,17 slot 0, box gen 1)`; after `mm_block.lua reveal` (47 plots, the block across the wrap) the block's counters: boxGen 2, box 53,11..91,17, boxChanges 1, **pulses 1**, pulseWaits 0 (the server's picture of box gen 2 came first), rePulses 0, liveLosses 0, bitCleared 1 |
| the panel (D112 DIAGNOSTIC, composite back-buffer dumps, `F:/c5-64bit-work/0377/w5c/shots/s5203-*`, not in git) | turn 0: the explored start area (land, the river), the fog parchment with the game's logo, the camera frame; after the reveal: zoomed out, the start area left and the revealed block right (R1's set-back picture) |
| clicks (9 inner-grid, turn 0) | every click moved the camera: 55,13 56,16 57,16 / 54,14 55,14 57,14 / 54,12 55,11 57,12, around the start plot 55,14 (the box mapping, as stock) |
| clicks after the reveal (R1's post-reveal grid) | left 54,15 55,13 57,11 56,15, right 20,16 22,14 24,12 19,11 24,16: **the same hexes as W6's bit-set-back row on the same save (1.6)**: the one pulse frame made the EXE's rectangle from the new box |
| ping (`AddNotification` at 55,14, 22 samples) | **no yellow dot**: with the bit cleared the EXE's ping is not drawn and the server draws none (the 5204 gap, 4.2): a visible difference from stock while ServerMinimap = 1 |

Not verified in this smoke: MC condition 1 (whether the one pulse frame shows the EXE's own picture visibly; the
instance ran with the harness's 30 fps cap, and no frame-by-frame capture was taken), condition 2 over turns on an early
and a late save (one box change only, turn 0), the re-fog (0727) and the observer switch, cities (none at turn 0), a
reload (a second load generation), the server's CPU cost (D106).

### 4.10 Every builder of the changed shared sources (2026-12-01, b2376c436 and later)

`bash server/evidence/5203/allb_5203.sh 1`, `2` and `3` (the list from `tools/exebuild/compiled_by.py`; render-unit
builders with the server build's c5render; `GAME` = the install outside the pool, `C5R_EXE` its EXE), 08:40-09:2x:

| builder | last line |
|---|---|
| `server/tests/render/build_render_tests.py` | `build_render_tests: OK` |
| farm fields, forest, fow, overlay scene, scene shadow, unit shadow | `test_farmfields_build: OK`, `test_forest_build: OK`, `test_fow_build: OK`, `test_scene_build: OK`, `build_scene_shadow: OK`, `build_unit_shadow: OK` |
| units, units extras (`test_units_extras`), unitfeed, sceneshot (`--smoke`) | `build_units_tests: OK`, `build_units_extras_tests: OK`, `build_unitfeed: OK`, `build_sceneshot: OK` |
| `server/tests/feed/run_feed_test.py`, `run_remote_feed_test.py`, `run_ui_record_test.py` (the MC's condition for (B)) | `run_feed_test: OK (0 failing)`, `run_remote_feed_test: OK (0 failing)`, `run_ui_record_test: OK (0 failing)` |
| `proxy/tools/test_proxy_rt.py --only-shell` (proxy_shell.cpp; `--build` must hold `proxy/bin`) | `test_proxy_rt: 137/137 checks passed` |
| `options/test_asan.py` | `test_asan: OK` |
| `tools/installer/tests/test_options_schema.py` (id 51 pinned, b2aff4166, outside 5203's touches) | `Ran 31 tests ... OK` |
| scene-bundle programs, first pass (before 57ca658fd) | recorder_test `276 passed`, minimap_inputs_test `45 passed`; bundle_format_test failed on the literal `"format_version": 11` (fixed in 57ca658fd), sceneshot_test the same literal and one hw-adapter SettleTimeout |
| `server/tests/render/run_all.py --only scenebundle-programs --only scenebundle-py --only offline-equals-live` (09:07-09:37) | **offline-equals-live PASS 18 passed** (rule A: the library's recorded bundles, versions 9-11, replay under format 12); scenebundle-py `PASS 42 passed`; scenebundle-programs: sceneshot_test `374 passed` (hw adapter PASS: the first pass's SettleTimeout did not come back), recorder_test 276, minimap_inputs_test 45, sources_test 24, bundle_format_test 1306 passed and the case `neg_minimap_in_v11` failed (the writer always writes kFormatVersion: the test now rewrites scene.json's version, as a recorded v11 bundle has it) |
| `build_scenebundle_tests.py --only bundle_format_test --run` after that fix (and the "newer version" case's target 12 -> 13, which the literal raise had made equal to the current version) | `RESULT: 1314 passed, 0 failed, 0 skipped`, `build_scenebundle_tests: OK: 1 test program(s) passed` |

Trap for the next format raise (5203, 2026-12-01, 20 min lost): `bundle_format_test.cpp` and `sceneshot_test.cpp` hold the
current version as a literal (`"format_version": N` and `kFormatVersion == N`); a raise changes every one of them, and
the "newer version" case's target must become N + 1 (a blind replace makes it equal to N); a test of an older bundle must
rewrite scene.json's version after `Writer::finish`, which always writes kFormatVersion.

### 4.11 Two faults of 5203 found live by 5204, fixed (ticket 5205, 2026-12-01)

Written 2026-12-01 10:40-11:xx EST by lead-0377-w8 (ticket 5205, branch `task-5205-minimap-fix`), from the knowledge base
only (D83: no decompiler output, nothing from the EXE; D202: no 26577625 address). The faults: W7's live rows on 5204
(c5h-55-a, EXE 26577625, Small Continents 66 x 42 save C5H-5204-T0; #25845, #25856; section 5.2/5.3 on 5204's branch).

**Fault 1: the camera frame 2 plots north of the land, the land texture's uv phase shifted** (49.57 % of the texels equal
to the EXE's, 70.24 % within 2 levels; the frame 40-43 px north, a pure y translation).
- Root cause [C by the descriptions, L by W7's numbers]: the camera block's `ox`, `oy` are the grid record's +0xB4/+0xB8
  (`shell_shared.h`), and the grid has **two margin rows north and south**: samples 64 W x 64 (H + 4), oy = 32 (H + 4) x
  sy with sy = 0.866 (camera-and-picking.md 5 [L]: 2327.808 on 128 x 80, 1108.48 on 56 x 36; W7's live block on 66 x 42:
  oy 1274.75, samplesY 2944). A plot's world centre is the grid's hex-to-world (its translation row (32.0007, 128.0033))
  scaled by (sx, sy) less (ox, oy) (asset-pipeline.md 4.2 point 5, city-renderer.md 5.2: y = (64 r + 128) 0.866 -
  32 (H + 4) 0.866). c5r::minimap's rule (55.4256 r - oy, 2.11) therefore needs **oy = the grid's oy - 128.0033 x 0.866 =
  the grid's oy - 110.851 = H x 27.71 within 0.07**. 5203 passed the grid's oy itself: every plot centre, the view
  rectangle made from them and the land texture's world uv sat 110.85 units (2 rows) south of the world, while the frame's
  ground corners (from the camera's own matrices) were true world points, so in the panel the frame came out 2 rows north
  of the land. On 5203's live box 53,11..57,17 (the tall case, pad 20 px, rectangle 492 units high) 110.85 units are
  **42.8 panel px**: W7 measured 40-43 px [L]. Section 2.1's "oy = H x 27.71" came from world-systems-and-stubs.md's
  older statement ("offsets W*64/2, H*64*0.866/2", corrected for the row count in asset-pipeline.md 4.2 on 2026-11-11 but
  not there); corrected in 2.1 and 4.2 above. *For the lead: world-systems-and-stubs.md's line still says H*64*0.866/2
  (outside 5205's touches; its one-line correction is (H + 4)*64*0.866/2).*
- **Why 5202's offline compare gave 87.7 %:** `render/tests/minimap/mkstate.py` wrote its states with oy = 55.4256 H / 2
  = H x 27.71 (the right plot offset) and the camera records' corners: plot centres and frame were in the same world. It
  used a grid height of 55.4256 H (4434.05 on huge) where the grid has 55.4256 (H + 4) (4655.6); that height only feeds
  the padding clamp (wide boxes use the width) and the vertical alignment (not fired), so it did not change those numbers.
- **The grid's world height (4.2's [I] 2556):** the grid record's +0xC4 = samples Y x 0.866 = 2549.5 on 66 x 42 (not
  2556 from the drawn aspect, not 42 x 55.43 = 2328). It feeds only the padding clamp, the vertical alignment and the dot
  size on a tall map; on W7's box none of these fired, so it was not a cause of fault 1. Side result [I]: with 4224 /
  2549.5 = 1.6568 the EXE's drawn width 314 (paddingX 3, [L]) needs the truncation of 190 x 1.6568 = 314.79, not the
  rounding 2.1 writes (315, paddingX 2); not read in the code.
- **Fix:** `srvrender::MinimapFillMap(cam, W, H, &map)` (`server/src/render/srv_minimap.cpp`): with the camera block's
  grid valid for this map (samplesX = 64 W, samplesY a multiple of 64 and at least 64 H, sx and sy plausible): ox =
  cam.ox, oy = cam.oy - h2w[13] x sy (h2w[13] = 128.0033 [L]; 64 x margin rows if it is not within 1 of that), grid size
  samplesX x sx by samplesY x sy; otherwise `MapInfo::setDefaults()`. A torn camera read keeps the last values of the
  same map (no full redraw from a default differing in the last digit). In c5r::minimap (`inputs.cpp`, `minimap.h`):
  `kGridMarginRows` = 2; the default grid height is 55.4256 (H + 4); the map rectangle of the view step (2.1, 2.2 steps
  2-3, 6) is centred on (ox, oy + 2 rows), the grid's own offsets, not on the plot offset. MapInfo's oy is documented as
  the plot-centre offset; the C5MM form is unchanged (version 1), and **a minimap.c5mm member recorded by a 5203 build
  carries the grid's oy (2 rows off)**: replay such a member only after subtracting 110.851 from its oy.
- **Offline case** (`server/tests/render/scenebundle/minimap_inputs_test.cpp` `TestGridFromCamera`): camera blocks as the
  EXE holds them for 66 x 42 (padded), 128 x 80 (unpadded) and 56 x 36: plot offset 1163.901 / 2216.957 / 997.629,
  grid size 4224 x 2549.504 / 8192 x 4655.616 / 3584 x 2216.96; every plot centre on the height field's world rule
  within 0.25 units (the matrix's 64.0019 against 64); 5203's fill 110.85 units south (the fault, pinned); the defaults
  within 0.1 of the camera's; a grid of another width or not valid never taken; on 66 x 42 the drawn width 314.79 ->
  314 truncated (paddingX 3), and the fault on 5203's live box = 42.8 px (40-44 checked). `render/tests/minimap/
  minimap_test.cpp`: the default height 55.4256 x 46 and oy 27.7128 x 42 on 66 x 42; 2.11's huge and small numbers
  unchanged.

**Fault 2: the EXE's picture left in the panel after a Present held over 1 s** (each back-buffer dump; liveLosses 2).
- Root cause [C by reading, L W7]: while the compositor's `liveQpc` is older than 1000 ms the proxy's route (a) is not
  live and sets view bit 0x80000 back, so the EXE draws its own picture into the texture whenever its redraw word is set;
  when live again the proxy clears the bit without a pulse (the box did not change), and the compositor copied only on a
  new `picSeq`, a pulse or a new target: the EXE's last picture stayed until the server's next picture. The same gap
  existed after the first copy of a load (the bit is cleared only after the compositor is LIVE, so the EXE may draw
  between the first copy and the clear) and after a stale server heartbeat.
- **Fix** (`shell/composite/minimap_copy.cpp` part 3, no proxy change, no layout change): at each Present the compositor
  reads the proxy's `bitCleared` and `liveLosses`; once a Present has seen the bit set (0), the first Present that sees
  it cleared (1) copies the newest picture again, and so does a Present that sees `liveLosses` moved since the last copy
  made with the bit cleared (a loss and a return between two Presents). A busy slot keeps it pending. Counted as
  `MinimapServerStats::reliveCopies`, logged `minimap_server: the proxy's bit is cleared again (live losses N): picture
  seq S copied again over the EXE's own` (the first 20). Not done: the one frame between the proxy's clear and the
  next Present still shows the EXE's own picture (as for a pulse, 4.3).
- **Offline case** (`shell/tests/minimap_copy_host.cpp` section 4): the first clear after copies made with the bit set
  -> one copy; steady -> none; a live loss with the EXE's picture in the texture (cleared target) -> no copy while the bit
  is set; the return -> one copy, the picture restored; a loss and return between two Presents (liveLosses only) -> one
  copy; the return while the server holds the slot -> busy, then the copy at the next Present; pulse copies unchanged.

| what | command | result (2026-12-01, workstation) |
|---|---|---|
| c5r::minimap unit tests | runbook 1.6b's first line (`--build-dir C:/c5-64bit-work/<t>/rb --test -R c5r_minimap`) | `100% tests passed, 0 tests failed out of 1`, `render/build.py: tests passed, 0 skipped` |
| the scene-bundle member and the grid case | runbook 1.6b's last line | `grid from the camera block: 66 x 42 oy 1163.901 (grid 1274.752), fault 42.81 px`, `RESULT: 68 passed, 0 failed, 0 skipped` (45 before), `build_scenebundle_tests: OK: 1 test program(s) passed` |
| step A comparison on 5202's four states (F:/c5-64bit-work/0377/w4/states, read only) | runbook 1.6b's compare lines | unchanged from 3.5: huge_load 87.66 %, huge_click1 87.75 %, huge_click2 87.57 %, small_revealed 78.36 % equal; `FR2: minimap: seq 4 full 2 partial 0 frame-only 2 unchanged 0; every picture equal to a fresh full draw: yes` |
| the compositor host and its suite | runbook 1.5, then `<build>/bin/minimap_copy_host.exe` and `C5_SHELL_BUILD=<build> PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -m pytest -q shell/tests/test_minimap_copy.py` | `minimap_copy_host: server copy: done (11 copies)`, `minimap_copy_host: OK 144 checks` (133 before); `6 passed` |
| server.exe, the proxy | runbook 1.2 (`--offline --no-proxy`, C5_RELEASE=Release-5.5, the lock's 126d6de1a copy) and 1.4 | `build_server: OK in 369 s`, `build_proxy: OK in 70 s` |
| every builder of the changed shared sources (`tools/exebuild/compiled_by.py` on srv_minimap.cpp/.h: 5203's phase 1 list; c5r::minimap through c5render, the shell build above) | `C5_ALLB_OWNER=<t> C5_5203_W=<work>/allb C5_5203_R=<server build>/render C5_5203_SRV=<server build> GAME=<install> C5R_EXE=<exe> bash server/evidence/5203/allb_5203.sh 1`, then `C5_RENDER_TEST_BUILD=<work>/allb/rtests/bin C5R_GAME_DIR=<install> PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -m pytest -q -p no:cacheprovider server/tests/render/test_render_host.py` (11:05-11:54) | `PHASE 1 OK`: build_render_tests, farm fields, forest, fow, overlay scene, scene shadow, unit shadow, units, units extras, unitfeed, sceneshot `--smoke` all OK; scene-bundle suite `5 passed` (bundle_format 1314, minimap_inputs 68, recorder 276, sceneshot 374, sources 24); test_render_host `174 passed in 310.22s` |

Not verified: live (W7 re-runs 5204's row 1 on this build); the vertical alignment step firing with the moved map
rectangle (no recorded picture of a map that wide). *(The truncation of the drawn width, listed here until 2026-12-21, is
read now: [C], next paragraph.)*

**A map that does not wrap (ticket 5922, 2026-12-21): which world size stock's minimap uses.** *The grid record's own,
margin columns included: 64 (W + 4) x 0.866 x 64 (H + 4).* [C, build 4390913, read as instructions on 2026-12-21; L]
- The game's start (0x549DF0) sets D+0x22C and D+0x230, then calls 0x5D39C0, which makes the map rectangle, the aspect, the
  drawn width and paddingX from the grid object's +0xB4, +0xB8, +0xC0 and +0xC4 alone. No step in either tests the wrap or
  takes a margin off. The view step (0x48B3F0) clamps its padding against that rectangle's width and height, wrap or not.
- The grid is (W + 4) x (H + 4) plots on such a map (fog-of-war.md 15.2: its size helper 0x6D10D0, case 0 [C]; 36 x 24 on
  the owner's 32 x 20 map [L]).
- [L, the owner's run 20261219-154229-51960-1 (0.1b9h2, EXE 26577625, 32 x 20, wrap 0), read-only copy]: the EXE's 16
  broadcasts all say `320 x 190, paddingX 0`. 36 x 24 has the aspect 1.732 (at least 320 / 190 = 1.684: paddingX 0); the
  server's old defaults, 32 x 24, have 1.540 and would give drawn width 292, paddingX 14. (The run does not tell 36 x 24
  from 32 x 20, 1.848; the read does.)
- The drawn width is **truncated** (the conversion runs in round-to-zero mode) [C]: 2.1's "round(...)" is wrong, 4.11's and
  5207's [I, L] were right.
- The dot half size D+0x22C = 0.5 x (the larger grid world size) / (the larger of **the map interface's** W and H,
  the two getters that also size the 32 x 20 block, not the grid's) [C]: on 32 x 20 without wrap 0.5 x 2304 / 32 = **36** units, not 32. `c5r::minimap` (`draw.cpp`)
  computes the same from MapInfo, so it follows the grid width.

**Before 5922** `MinimapFillMap` asked `samplesX == 64 W`, refused that grid and took the defaults (64 W wide). Plot centres came
out right; the dot size (32 for 36), the padding clamp and, where the panel is padded, one pixel of the drawn width did not:
85 x 68 (Europe.lua) needs 271 at paddingX 24 and got 320 - 2 x 24 = 272. On 32 x 20 with everything explored the rectangle is
2304 units wide in stock and was 2080 (the padding clamped to 0): the land about 11 % larger.
**Fix** [C code; tested offline 2026-12-22, below]: `MinimapFillMap` reads `MapInfo::wrapX` and uses 5850's rule
(`c5r::heightfield::marginCols`, `marginLeft`): samplesX = 64 (W + marginCols); the world size is the grid's; ox = the grid's ox
less (the hex-to-world x translation - 32) x sx = 32 W + 32 (*32 W until 2026-12-22, wrong by 32 units, live row below*). Without a camera block the width is 64 (W + marginCols)
too, and the tick's torn-read test uses the same number (that line has no offline case).
**Live, the fix alone changes nothing** [L, the same run; C]: the server's minimap **never goes live on a map that does not
wrap**. vpproxy.log: `minimap route (a) (ticket 5203): the EXE's box: not of the loaded map's size (ticket 5206: not live, the EXE
draws its own minimap) (slot 0, block 32 x 20, box 6,5..13,10, map 36 x 20)`, and the run has no `LIVE` line, where the wrapping
run after it has them. Cause: the proxy's `UiBridge::MapSizeFromGrid` (5206) takes the grid's columns for the map's. So the
player saw the EXE's own minimap there, not a wrong one of the server's. The two belong together: with the proxy mended alone
the server would show the picture described above. **Both halves are on 5922's branch and merge together** (the MC's route (a), #54986,
2026-12-21; until then the proxy's half was a patch file): `MapSizeFromGrid` takes the camera block's `wrapX` and leaves 4 columns
off when it is not 1.
**Offline** [L, 2026-12-22 02:50-03:05 EST, workstation, commit da666cf65, `server/evidence/5922/results-20261222.txt`]: minimap_inputs_test
149 of 149, plain and under ASan; on main's `srv_minimap.cpp` exactly the 11 wanted checks fail; 18,802 cases of maps that wrap
give the same bytes on both. ui_bridge 253 of 253, plain and ASan; on main's proxy exactly the 3 wanted checks fail.
**The merge's live row** (a condition of the merge; RUN 2026-12-22, **FAILED**, results below): 5921's job on a new 32 x 20 Boreal map, arm m = this branch over
0.1b9h3. **`[Renderer] ServerMinimap` ships as 0** [C, 0.1b9h3's options table], and 5921's arm m does not set it: with that job as it is
both arms would show the EXE's own minimap and agree for the wrong reason. `job5922.py` sets it to 1; `panel5922.py` asks for the
LIVE line, the broadcast's size and paddingX, and measures the box of the map, the box of the land and the scale against stock. By the rule
the map's box on the panel is columns 16-303, rows 17-172; the fault (clamped to 2048 units, drawn 320 wide) 0-319, 9-180, the
land 1.11 times as large [C, computed]. A stock that used 32 columns throughout would give 14-305, 17-172, paddingX 14.
**Stock's picture agrees with the rule** [L, 2026-12-22, 5921's stock arm, job 20261222-000422-933b, oldpc tb1-551, EXE 4390913, seed
5921, every plot revealed, panel5922.py]: the map's box is columns 16-303, rows 18-172, in both open views.
**Live, 2026-12-22** [L, oldpc tb1-551, EXE 4390913, job 20261222-032809-c551, this branch's set mset.txt 7b928ce3 over 0.1b9h3, ServerMinimap 1,
against 5921's stock arm; `server/evidence/5922/live-20261222.txt`]: **the server's minimap goes LIVE on a map that does not wrap for the first
time** (`box 11,5..16,11, map 32 x 20`, no refusal), 320 x 190 at paddingX 0; the map's and the land's box are within 1 px of
stock's and the scale is 1.00, so the grid's world size is right. **The picture is not stock's:**
- **The camera frame and the rivers stand 32 units (half a plot) left of stock's**: 4 px in the open views, about 12 px at the
  start. Cause [L]: the EXE's hex-to-world matrix on this map has the x translation **127.9986** (composite log, `grid constants
  read`), where a map that wraps has 32.0007. The margin does not add 64 x 2 to the 32: it is 128 in all. The camera says the
  same: over plot (16, 0) it stands at x = 0.0, by this section's rule 32. So a plot's centre is 64 q + 32 r + 128 - 1152, and with
  `plotCentre`'s own 32 the offset is ox = the grid's ox - (h2w[12] - 32) x sx = **1056 on 32 x 20, not 1024**. y has been taken from
  h2w[13] since 5205's fault.
  **Mended 2026-12-22** (commit 0284ec9b2) [C: the grid's set-up 0x535BF0 shifts the layout by 2 columns and 2 rows with a cube step that comes to
  64 + 64 = 128 in x without wrap, 32 with it; L against the recorded pictures; live 2026-12-22, below]: `MinimapFillMap` takes ox from h2w[12]
  (128 where it is not within 1 of that) on a map that does not wrap; without a camera block 32 W + 32. The camera's x falls on stock's pixel within
  0.1 px in the start, N-open and S-open pictures (it was 12.4, 4.4 and 4.5 px left). 18,802 cases of maps that wrap: the same bytes as before.
- **The coast's shape differs** [L]. **Cause found 2026-12-22** [C, L; `server/evidence/5922/coast-20261222.txt`, `coast5922.py`]: stock takes the points of a
  land/water edge from the live terrain's shifted shoreline, not from the hex edge's quarter points (2.4 step 1, corrected). On this map, where the two
  rules differ, stock's picture agrees with the shoreline in 546 of 552 pixels at the start, 554 of 705 and 550 of 698 in the open views (the rest: rim
  edges, rivers); with the shoreline of another seed it agrees less than with the quarter points. The blue tips at the outer edge are the second,
  smaller fault: 2.4, the spare cell. **It is not special to maps that do not wrap** (until 2026-12-22 this list called that likely): 5204's start view had
  no coast in it (5.7), and 5201's 98.96 % (2.11) was not looked into. Seen on a wrapping map since: 8.6 [L].
  The two earlier leads: (1) curve points and centres in two different transforms: **wrong** [C]; (2) edge bits toward the spare cell: right for the tips
  only. **Mended by ticket 5946** (section 8), live on a wrapping map; on this map with both changes: below.
- What the judge's land overlap (0.95 asked) becomes, computed by moving the layers of our own recorded picture [I]: x offset mended 0.957 (N-open) and 0.947 to
  0.950 (S-open, on the limit); the plain fog hexes too 0.962 and 0.954; the coast too 0.978 and 0.971. The same model gives the run's own 0.932 and 0.894.
- The mountains (overlap 0.98 as they are) and the fog's edge agree with stock.
- **Second live run, both changes in (2026-12-22)** [L, build 4390913, VP 5.5.1; job 20261222-065617-2ac2, build d2de38d40, the same map and seed against the same
  stock arm; `server/evidence/5922/live2-20261222.txt`]: **every row of the rule pushed before it holds.** Land overlap 0.998 (N-open) and 1.000 (S-open), shift 0, 0
  px; the camera frame at most 0.02 px off in the seven views that have one, the rivers 0 px; 208 shoreline edges with the map's seed; no refusal. With the
  blinking dot at the player's start in the same state, 0 to 3 of the panel's 60,800 pixels differ by more than 24 levels in every view.
Commands: runbook 1.6b, `server/evidence/5922/gap5922.sh`.

### 4.12 The observer toggle: the server's minimap stopped while route (a) stayed live; fixed (ticket 5206, 2026-12-01)

Written 2026-12-01 16:5x-... EST by lead-0377-w10 (ticket 5206, branch `task-5206-minimap-observer`), own code (D83); no
EXE address, offset or pattern of build 26577625 (D202); no code write to the EXE (D228); no new option key (D255: a fix
of code behind ServerMinimap = 1, default 0). The fault: 5204's W9 live (section 5.10 below, c5h-55-a, EXE
26577625, VP 5.5 late save C5H-5204-L200, 87 x 59 plots, 2026-12-01 15:04-15:11): after the observer toggle on and off
the proxy's block followed the active slot 0 -> 21 -> 17, whose blocks hold 256 x 256 (slot 21 with box 0,0..86,58,
slot 17 with 0,0..255,255); the proxy's box gen went 42 -> 49 while the server's newest picture stayed of box gen 42
for 7 minutes (until an in-game reload); route (a) stayed LIVE (LIVE again after each compositor loss: 21 -> 35), so the
panel showed the server's picture of box gen 42 and, at each loss, the EXE's own picture of slot 17's block for a frame.

**Root cause [C by reading; the EXE side [I]].**
- The reader: `ProxyMinimapFog::ReadActiveBox` (`proxy/src/proxy_minimap_fog.cpp`) walks the EXE's per-slot block list
  for the active slot with 0727's checked walk (`FindBlockAt`) and reports that block's own width, height and box. Its
  only size check is the walk's 1..256 limit; nothing compares the block with the loaded map, so a 256 x 256 block read
  `kBoxOk` and the proxy published `boxState OK` with mapW x mapH 256 x 256. Why the block of a slot that was not the
  human's at the load holds 256 in those fields is [I] (5.10a: the EXE still draws the observer's block
  correctly, so the fields the reader takes as width and height do not mean the map's size for every block).
- The server: `srv_minimap.cpp` waits (code 4, "the box, the broadcast and the plots are of different loads") while the
  proxy's mapW x mapH differ from the plot table's, and publishes no picture; `picBoxGen` stays at the last box gen it
  drew.
- The route: `UiBridge::MinimapRoute::Step` (`proxy/src/proxy_ui_bridge.cpp`) was live whenever the option, the box state
  and the compositor's liveness were; the server's `picBoxGen` only timed the pulse (after `kPulseWaitFrames` = 30 Steps
  it pulsed anyway, `pulseWaits`, and cleared the bit again, which put the server's older picture back), and a return
  from a compositor loss never looked at the picture.
- Where the proxy knows the loaded map's size: before 5206 nowhere but the block itself. Now from the camera block's grid
  constants in the same main section it maps for the minimap blocks (`VPShellCamera`, written by the composite at every
  Present under its seqlock): `samplesX` = 64 W and `samplesY` = 64 (H + 4) (the grid's two margin rows north and south,
  4.11), `gridValid` 1 while the grid is made for a map. W x H is the plot table's size (87 x 59, 66 x 42), the size the
  human's block has (5204's live blocks), never the grid's 63 or 46 rows.
- Where the server's picture box generation reaches the proxy: `VPShellMinimapLive`'s server part (seqlock `seqS`:
  `picSeq`, `picBoxGen`, `picLoadGen`), read every EXE frame by `ReadServerPart` in `RouteFrame`
  (`proxy/src/proxy_ui_bridge_rt.cpp`) into `MinimapRouteIn.picValid` / `picBoxGen`.

**The fixes (proxy only; no change of `shell_shared.h`, the server or the compositor).**
- (a) `ReadActiveBox(out, mapW, mapH)`: a block whose width or height differs from the loaded map's returns
  `kBoxNotMap` (the block's own size and box still filled in, counted `Test::ReaderNotMap`; not a refusal: no LOUD line,
  the reader stays on and the next slot or load is read again). The glue takes mapW x mapH from the grid
  (`UiBridge::MapSizeFromGrid`; a torn camera read keeps the last size, a grid not valid or never written gives 0 x 0 =
  no check, as before 5206) and publishes `kBoxNotMap` as `boxState` NO_BLOCK (the server waits with code 2, as for a
  slot without a block); `mapW`, `mapH` in the proxy part stay the block's own. The route is not live and the EXE draws
  its own minimap: in observer mode its correct picture of the whole world (5.10a), for a 256 x 256 slot after the
  toggle off whatever the EXE draws for it (stock's own behaviour [I]).
- (b) `MinimapRoute::Step`: while live, the server's newest picture may be of an older box for at most
  `kPulseWaitFrames` Steps in a row (the pulse's own wait); beyond that the route goes not live (`picLags`, counted
  also as a live loss: the bit kept, the EXE draws its own picture of the current box); from not live it goes live only
  once the server's picture of the current box is there (no more returns to an older picture after a compositor loss).
  "Current" compares `picBoxGen` with the box gen at which the box's four values last changed: a change of only the
  slot or the "no plot yet" byte gives the server no new picture (its draw key holds the box's values, so `update`
  reports unchanged and `picBoxGen` does not move), and its picture of the same values stays current (live throughout;
  that pulse still comes after `kPulseWaitFrames`, as before). Normal play is unchanged: a box change whose picture
  comes within the pulse wait gives one pulse frame and no live loss (5204's 30 turns: `pulseWaits` 0, 5.8). The 5203 behaviour "the pulse after `kPulseWaitFrames` without the server's picture" is replaced on purpose:
  that pulse let the EXE render the new box and then put the server's older picture back.
- The vpproxy lines: `minimap route (a) (ticket 5203): the EXE's box: not of the loaded map's size (ticket 5206: not
  live, the EXE draws its own minimap) (slot S, block W x H, box ..., map W x H)` at each change of the reader's result
  (it now names the block size, box and map in every such line); the 3,600-Update stats line adds `live losses X (the
  server's picture behind P), box reads not of the map's size N (map W x H)`.
- ServerMinimap = 0 is unaffected [C]: `RouteFrame`, the reader (armed only by `EnableReader` in `RequestMinimap`) and
  `MinimapRoute` run only after `RequestMinimap` (the option in effect); 0727's fix keeps `FindBlock` and its apply
  unchanged (its 15 offline cases green), and the reader's new parameters default to "no check".

**Tests and commands (2026-12-01, workstation) [L offline].** Red before the fix, green after; the logs are in
`server/evidence/5206/` (`test_minimap_fog-red.txt`, `-green.txt`, `test_ui_bridge-red.txt`, `-green.txt`).

| what | command | red (before) | green (after) |
|---|---|---|---|
| (a) the reader (`CaseBoxNotMap`: 87 x 59 and 66 x 42 maps; the human's block OK; the observer's 256 x 256 block with box 0..86 x 0..58 and the next player's with 0..255 not OK; width alone, height alone; no LOUD line, reader on; back to slot 0 OK; another slot of the map's size OK; no size = no check) | `python -I proxy/tests/minimap_fog/test_minimap_fog.py --scratch <dir>` | `9/15 passed` (8 failing checks, 4 per map; the normal blocks OK) | `15/15 passed` (162/162 core, 186/186 binding, ASan) |
| (a) the grid's map size (87 x 59 from 5568 x 4032, W7's live 4224 x 2944 -> 66 x 42, 128 x 80; not valid, not of the form -> 0 x 0); (b) the route (normal play with the picture 0..30 frames after the change: one pulse each, no loss; 5204's observer sequence; a return from a loss with an older picture; a slot-only and a none-only change; no picture of this load) | `python -I proxy/tests/ui_bridge/test_ui_bridge.py --scratch <dir>` | `7/9 passed` (13 failing checks; the normal-play and slot-only cases passed, as meant) | `9/9 passed` (225/225, proxy toolchain and ASan) |
| the builders of the changed sources (`tools/exebuild/compiled_by.py` on the five files: build_proxy, the two test programs, test_check_provenance; `shell/tests/test_minimap_copy.py` reads the proxy sources) | runbook 1.4 (`--src` = 5204's lock copy of 126d6de1a), `PYTEST_DISABLE_PLUGIN_AUTOLOAD=1 python -I -m pytest -q -p no:cacheprovider tools/export/tests/test_check_provenance.py`, `C5_SHELL_BUILD=<build> ... shell/tests/test_minimap_copy.py` | | `build_proxy: OK in 51 s`; `19 passed`; `6 passed` |
| the live row's builds (`C:/c5-64bit-work/0377/w10/build_all_w10.sh`: harness, build_server with the proxy, shell through the quiet lock; the proxy rebuilt after the grid helper) | runbook 1.2 and 1.5 | | `build_server: OK in 118 s`, `BUILD OK`; sha256 `VP64/server.exe` 0105147d..., proxy `CvGameCore_Expansion2.dll` 2ddfdb27..., `vp64helper.exe` d35b5f25..., `shell_composite.dll` b2635bdf... |

**Live row [L] (2026-12-01 17:20-17:56 EST, c5h-55-a, MC-B's GO #26338).** Set-up as 5204's 5.6: EXE build 26577625
(checked before each launch), VP 5.5 mods + EUI, the copy's own VP DLL fd2fc01f...; the 0.1b6 installer (845a18ed...) laid
by `run_installer.py` with its defaults; swapped in by SHA-256 backup: `VP64/server.exe` 0105147d..., the proxy
`CvGameCore_Expansion2.dll` 2ddfdb27..., `vp64helper.exe` d35b5f25..., `shell_composite.dll` b2635bdf... (manifest
rewritten, check OK), all from this branch (the proxy and helper from 02a2c2906's tree; server and shell from the same
work tree, whose server and shell sources are main b1f9c0254's); `VP64Options.ini` `[Renderer] ServerMinimap = 1` and the composite's `shot_dir` on C: (both laid files
backed up by hash). Saves put in by `saves_snap.py` after a snapshot: C5H-5206-T0 (W6's Small Continents turn 0, 66 x 42,
3681fb34...) and C5H-5206-L200 (the VP 5.5 kit save HI-KIT-MEDIEVAL-LARGE-55-T200, Large, 87 x 59, turn 200,
699e9bde...). Drivers `server/evidence/5206/prep_5206.sh`, `run_5206.sh` (launch 1), `run_5206_obs.sh` (launch 2), the
blocks per step and the grid's map size the proxy reads (`camgrid.py`) in `server/evidence/5206/live-rows.txt`. Two
launches (5 min and 6 min to the map), hidden, the harness's own D155 watcher; no box, no crash; each ended by the harness
stop (exit 0). Back-buffer dumps (DIAGNOSTIC, D112) under `C:/c5-64bit-work/0377/w10/shots/`, not in git.

| step | slot | block | grid -> map | box state | box | boxGen / picBoxGen | live (bit cleared) | live losses | the panel (dumps) |
|---|---|---|---|---|---|---|---|---|---|
| L1 early save, fresh load | 0 | 66 x 42 | 4224 x 2944 -> 66 x 42 | OK | 53,11..57,17 | 1 / 1 | yes | 0 | the server's picture |
| L1 reveal (0552's block) | 0 | 66 x 42 | 66 x 42 | OK | 53,11..91,17 | 2 / 2 | yes | 0 | zoomed out, the block at the right; pulses 1, waits 0 |
| L1 unreveal | 0 | 66 x 42 | 66 x 42 | OK | 53,11..57,17 | 3 / 3 | yes | 0 | as at the load; pulses 2, copies 11, copy failures 0 |
| L1 in-game load of the late save, 2 AI turns (200 -> 202) | 0 | 87 x 59 | 5568 x 4032 -> 87 x 59 | OK | -2,0..79,54 | 4 / 4 | yes | 3 (hitches, re-copied) | the server's picture with the cities |
| L1 observer ON (active 21, autoplay on, turn 203), +20 s | 21 | 256 x 256 | 87 x 59 | NO_BLOCK (not the map's) | 0,0..86,58 | 4 / 4 | **no** | 4 | **the EXE's own: the whole world with the polar ice, the camera frame** (as stock, 5.10a) |
| L1 observer OFF (control back to player 0, turn 208), +20 s | 0 | 87 x 59 | 87 x 59 | OK | -2,0..79,54 | 4 / 4 | **yes** | 4 | the server's picture (a popup dimmed the screen) |
| L1 2 reveal/unreveal cycles | 0 | 87 x 59 | 87 x 59 | OK | -2,0..79,54 (no change) | 4 / 4 | yes | 4 | the server's picture |
| L1 in-game reload (load gen 4), +15 s | 0 | 87 x 59 | 87 x 59 | OK | -2,0..79,54 | 4 / 4 | **yes** | 6 | **the server's picture** |
| L2 late save fresh, 5 AI turns (200 -> 205) | 0 | 87 x 59 | 87 x 59 | OK | -2,0..79,54 | 1 / 1 | yes | 7 | the server's picture; copy failures 0 |
| L2 observer ON (active 21, turn 206) | 21 | 256 x 256 | 87 x 59 | NO_BLOCK | 0,0..86,58 | 1 / 1 | **no** | 8 | the EXE's own whole world |
| L2 observer OFF: **control to player 14** (5204's slot-17 case), 4 reads over 2 min | 14 | **256 x 256** | 87 x 59 | NO_BLOCK | **0,0..255,255** | 1 / 1 | **no** (all 5 reads) | 8 (no flapping) | **the EXE's own picture of slot 14's block** (a squashed strip of the map at the top-left with camera frames, the picture W9 saw at its live losses); never the server's older picture |
| L2 in-game reload (load gen 3), +15 s | 0 | 87 x 59 | 87 x 59 | OK | -2,0..79,54 | 1 / 1 | **yes** | 9 | **the server's picture** |

- vpproxy: `the EXE's box: not of the loaded map's size (ticket 5206: not live, the EXE draws its own minimap) (slot 21,
  block 256 x 256, box 0,0..86,58, map 87 x 59)` at each observer ON, then `not live`; `the EXE's box: read (slot 0, block
  87 x 59, box -2,0..79,54, map 87 x 59)` and `LIVE` after the toggle off to player 0 and after each reload. Launch 1's
  stats line: `box changes 3, pulses 2 (waited for the server 0, again in the pulse frame 0), live losses 6 (the
  server's picture behind 0), box reads not of the map's size 1442 (map 87 x 59)`. render.log: `waiting: no explored box
  from the proxy yet` while the block was not the map's (no picture of another box published), pictures again at once
  after the toggle off to player 0 and after each reload.
- **PASS** (MC route (a) condition 2 through the toggle): at no step did the panel show a stale server picture; it showed
  the server's picture of the current box or the EXE's own. The early and the late save's slot 0 stayed LIVE (the grid's
  map size equals the human's block on both). The regression (launch 1, early save): box changes = pulses (2 = 2),
  `pulseWaits` 0, copy failures 0 on both launches.
- Fix (b) did not fire live (`picLags` 0): fix (a) takes the observer's and the next player's blocks out first, and in
  normal play the server's picture came within the pulse wait. (b) is the backstop for any other lag (offline only).

**Not verified:** whether stock shows the same squashed picture as the EXE's own for player 14 after the toggle off
(not compared on a stock arm; the not-live frames are the EXE's own render, so it is likely [I]); fix (b) live (no case
produced a lag); the toggle off to another player on the early save; 144 Hz; a hot-seat game (another human's slot: its
block's size was not read live; the human's block at the load is the map's size [L], another human's [I]).

## 5. The acceptance live (ticket 5204) [L]

Run 2026-12-01 from 10:12 EST by lead-0377-w7 (account B) on c5h-55-a under MC-B's GO #25790; branch
`task-5204-minimap-accept` (main 2b10e9366 + 5203's `task-5203-minimap-int` ef7e1b7b5; 5204 adds no product code).
PAUSED at 11:00 (5.5): rows 1 and 2 done, row 3 to turn 18, the rest not run. RESUMED 13:18-17:18 EST (instance released) by lead-0377-w9
on c5h-55-a under MC-B's GO #26149, on main + 5205's fix (5.6 onward).

### 5.1 Set-up

- Instance c5h-55-a (test copy on F:, EXE build 26577625, VP 5.5 as mods + EUI; the instance's VP 5.5 DLL sha256
  fd2fc01f... kept as the player DLL). 2554 x 1411 client; the panel 320 x 190 at 2225,1217 (drawn 1:1, so a panel pixel is
  a texel). Hidden (cloaked) window, the harness's 30 fps cap unless a row says otherwise.
- Product layout: `VP64-Patch-0.1b6-for-VP5.5.exe` (sha256 845a18ed...) laid by `run_installer.py` with its defaults
  (ServerRenderer = 1, the release option set), then swapped in by SHA-256 backup (put back by hash at the end), all built
  from this branch's tree (pin 126d6de1a, `build_server.py --config release` with the proxy, shell `build.cmd`):
  `VP64/server.exe` 207f8fb8..., the proxy `CvGameCore_Expansion2.dll` ec637067..., `vp64helper.exe` f9b36655...,
  `shell_composite.dll` 4525cea9... (manifest rewritten, check OK). The only option edited is `[Renderer] ServerMinimap`
  (0 = arm 0, the EXE's own minimap; 1 = arm 1, the server's picture), the laid `VP64Options.ini` backed up by hash
  (ea65d1ac...) and put back by hash.
- Saves (copies under their own names, put in and taken out by `saves_snap.py`): `C5H-5204-T0` = W6's
  `C5H-0377-R2-T0` (sha256 3681fb34...; Small Continents 66 x 42, start 55,14, turn 0); `C5H-5204-L200` = the VP 5.5 kit
  save `HI-KIT-MEDIEVAL-LARGE-55-T200` (sha256 699e9bde...; Large, 21 majors, turn 200).
- Drivers: `server/evidence/5204/` (`drv_5204.sh` phases; `run_r12.sh` rows 1-2 per arm; `run_r3.sh` rows 3, 4 and 5b on
  the early save; `run_late.sh` rows 1 and 5b on the late save; `run_mem.sh` row 5; `turns_5204.py` the per-turn record;
  `cmp_panels.py` the texel compare; `play_prep.lua` / `play_read.lua`; `setkey.py`; `mkreload.py`). Panel pictures are
  the composite's back-buffer dumps (`server/evidence/5200/r2_dumps.sh`), DIAGNOSTIC (D112), under
  F:/c5-64bit-work/0377/w7/shots, not in git.
- A load of C5H-5204-T0 on this copy takes 6-9 min from the launch to the map (most of it the mods' activation,
  "activating 3 mods - this rebuilds the game database" in Lua.log; F: is the copy's drive) [L].

### 5.2 Row 1: the server's panel against the EXE's on a fresh load (texel compare)

Arm 0 (launch 10:12, ServerMinimap 0) and arm 1 (launch 10:24, ServerMinimap 1), each a fresh load of C5H-5204-T0 with no
input before the dumps (the same camera: the two world pictures are the same view, the clouds aside); 3 back-buffer dumps
per arm 20 s after the map; `cmp_panels.py` on the panel crops (a panel pixel is a texel here). Arm 1's first dump
(10:30:26) is the server's picture; its dumps 2 and 3 are the EXE's own (see the live loss below), and equal arm 0's
dumps (99.22 % and 100.00 %: the EXE's picture is the same in both arms, the white dot blinking aside).

| arm 1 dump 1 against arm 0 dump 1 (320 x 190 = 60,800 texels) | texels | equal | within 2 levels | beyond 8 |
|---|---|---|---|---|
| all | 60,800 | 30,140 (**49.57 %**) | 70.24 % | 10,779 |
| fog (the parchment of unexplored cells, the logo) | 35,704 | 79.67 % | **100.00 %** | 0 |
| land (explored, green in both) | 13,151 | 2.99 % | 38.62 % | 1,163 |
| line (the camera frame's lines and the white dot, 3 px around them in either picture) | 11,327 | 11.42 % | 15.66 % | 9,206 |
| river | 612 | 1.31 % | 24.02 % | 404 |
| all but the line class | 49,473 | 58.31 % | 82.73 % | 1,573 |

Causes of the rest, named [L for the place, I for the cause]:
- **The camera frame is drawn about 40-43 px (about 2 plots) north of the EXE's**, with the same shape: the EXE's near edge
  at panel row 181, the server's at 138; the server's widths at rows 20/60/100 (247/221/194 px) equal the EXE's at rows
  60/100/140 (249/223/...). A pure translation in y. Cause: the pass's `oy` is the heightmap's, 2 rows (110.8 units)
  off the hex grid's (the root-cause paragraph below, [L] numbers; corrected 2026-12-01 10:5x, was "the grid's world
  height [I]").
- **The land texture is 3-8 levels off over the whole land** (2.99 % equal, 38.6 % within 2) with the blotches of the land
  texture at slightly other places: the land texture's uv phase differs (uv = world position x 0.002, the same 2-row
  offset of the plot centres).
- **The river is 5202's stand-in** (quads 10 world units wide along the river edge bits: a wider, zig-zag line against the
  EXE's thin River mesh), 3.2 [C].
- **The selected unit's white dot is not drawn** by the server (the named gap of 4.2): 503 texels at the start plot.
- The fog matches within 2 levels everywhere (79.7 % exactly).
- Offline (3.5, the huge map) the pass gave 87.7 % equal; on this small map the frame and the land uv dominate. The share
  printed above is the live number of this save; the two [I] causes are one fix's work for the pass (not in 5204's
  touches).

**A live loss on every slow dump, and the EXE's picture kept after it [L, C].** Each back-buffer dump on this copy took
5-16 s (the BMP is written to the copy's F: inside Present). vpproxy: `LIVE` at 125.1 s, `not live` at 178.6 s, `LIVE`
at 184.2 s (during dump 2); the block's `liveLosses` 1 after the load dumps, 2 after the ping dumps. While not live the
bit is kept and the EXE draws its own picture (stock, with its dots); **when the route is live again the compositor does
not copy the server's picture again**: `MinimapRoute::Step` counts `wentLive` but gives no pulse (the rendered box equals
the current one), and `MinimapServer_OnPresent` copies only when `picSeq` or `pulses` changed (`minimap_copy.cpp`, the
`want` test) [C by reading, branch ef7e1b7b5]. So the panel keeps the EXE's last own picture, frozen (its camera frame
does not follow the camera; its dots stay as they were), until the server's next picture (any camera move or fog change):
arm 1's dumps 2-5 show it. Fix to consider (5203's owner): count `wentLive` in the block and copy once when it moves, or
give a pulse at each return to LIVE. A Present held over 1 s by anything else (a long hitch) has the same effect.

### 5.3 Row 2: clicks and the ping

- **Clicks as stock [L]:** R1's 9 inner-grid fractions, the hex under the screen centre after each (`r1_probe.py clicks`),
  arm 0 then arm 1 on the same save: 54,16 56,16 57,16 / 54,14 55,14 57,14 / 54,12 55,11 57,12 in **both arms (9 of 9
  equal)**, and equal to W6's bit-kept round (1.6) and 5203's smoke (4.9).
- **The ping [L]:** `AddNotification(NOTIFICATION_GENERIC, ..., 55, 14)` and 5 dumps. Arm 1's first dump after the call
  (10:32:09, the server's picture) shows **no yellow ping dot and no white selected-unit dot**: the named gap (4.2: policy
  rows 407/408 are consumer exe; the server draws neither). Its dumps 3-5 (the route not live during the slow dumps, the
  EXE drawing) show the EXE's yellow ping dot above the white unit dot, which is what stock shows. Arm 0's 5 dumps (one
  every 3-4 s) show the white unit dot and caught no yellow phase. Pictures (DIAGNOSTIC, D112):
  `F:/c5-64bit-work/0377/w7/a0-sheet.png`, `a1-ping-sheet.png`, `cmp-load-1.png` (A | B | difference).

**Root cause of the frame offset and the land uv phase [L numbers, C code] (10:4x, `camread.py` on the r3 launch).** The
camera block of C5H-5204-T0 (66 x 42) holds `ox` 2112.0, `oy` 1274.75, `samplesY` 2944 = 64 x (42 + 4), `worldHeight`
2548.64, aabb y -1274.32..+1274.32: the heightmap has 2 extra rows on each side. `srv_minimap.cpp` (ef7e1b7b5, line 470)
passes `cam.oy` as the pass's `map.oy`, and `plotCentre` places row r at y = 55.4256 r - oy; the hex grid's own centre
is 55.4256 x 42 / 2 = 1163.94 (`setDefaults`' value). The difference is 110.81 = exactly 2 rows: every plot centre is 2
rows off the true world, so the frame (from the camera's true world corners) lands 2 rows north of the land, and the land
texture's uv (world x 0.002) is phase-shifted by the same 110.8 units. `ox` agrees (2112 = 64 x 66 / 2). This replaces
the grid-height guess above: `gridWorldH` (2556 here from the padded aspect, 2548.6 the heightmap's) enters only the pad
clamp and the vertical alignment (`viewStep`), which this small box does not reach [C]. Fix (for 5203's rework, W8):
`oy = cam.oy - 2 x 55.4256` (or the default), checked against 3.5's huge-map oy. Not re-run on a fixed build here (5204
paused, 5.6).

### 5.4 Row 3 (partial: 18 of 30 AI turns), route (a) per turn, the in-game reload [L]

Launch 10:33 (c5h-55-a, ServerMinimap 1, `--timing` launch with `[Performance] MaxFrameRate = 60`: composite `frame cap:
max_fps=60`; no timing number taken), C5H-5204-T0. The first try's founded capital blocked every end turn on
ENDTURN_BLOCKING_PRODUCTION although the city had an order (Game.CityPushOrder, the notification not cleared by
DismissNotification either; not pursued), so the game was **reloaded in game** (`drv_5204.sh reload`,
Events.PlayerChoseToLoadGame of the same save copy, 10:51) and played without a city: the units sent towards unrevealed
land 5-12 plots away at every turn start (`play_hook.lua`), the AI turns by `turns_5204.py` (turns.py end and wait, the
blocks per turn from the main section after each turn). Stopped at turn 18 by the pause (5.6).

- **The reload (a second load generation):** broadcasts 3 and 4 written with `load gen 2` (handle 1931, 320 x 190,
  paddingX 3); route (a) `not live` / `LIVE` twice within 2 s around the load (the two `liveLosses` of the reload);
  composite `first copy of load gen 2: picture seq 42` and `LIVE (load gen 2 ...)`; then normal. No fault.
- **Per turn (rows 1-18, `out/r3-turns.jsonl`, `turns_table.py`):** box changes 0 in turns 1-9 (the units idle until the
  hook at turn 9), then 1 per turn in 8 of the 9 turns 10-18 (box 52,11..59,18 -> 52,6..62,27); **pulses = box changes in
  every turn (8 = 8), pulse waits 0, re-pulses 0**; the server's pictures 0-45 per turn (a turn with camera moves:
  frame-only redraws), the compositor's copies = pictures + pulses (148 = 140 + 8), copy failures 0. Server FR2 line at
  the stop: `seq 187 full 31 partial 9 frame-only 147 unchanged 82754; published 187, skipped 0; cities 8 (events 9,
  without x,y 0)` (the feed's city x,y in use: 8 cities known, none without a position).
- **Live losses in the turns: 2** (vpproxy 1313.3 s and 1335.3 s, each 12-16 ms not live; composite `not live ... the
  server's heartbeat is stale` at 10:57:52, LIVE 10 ms later): the server's heartbeat went stale for over 1 s during an
  AI turn. After each the panel holds the EXE's own render of that frame until the server's next picture (5.2's rule).
- **No fault:** no box (the D155 marker read after every turn), no crash; copyState LIVE at the stop (187 copies).
- MC condition 3 (no double render): `rePulses` 0 and `pulseWaits` 0 in every turn; the EXE renders only in the pulse
  frames and the not-live frames. Condition 1 at 60 Hz: the run presented at the composite's 60 fps cap, 8 pulses, no
  picture of a pulse frame was taken (dumps avoided during the counter turns at lead-0377's word); not verified.

### 5.5 Not run (paused 2026-12-01 11:00 EST, lead-0377 #25899 relaying MC #25899: c5h-55-a given to 5093)

Turns 19-30 of row 3; row 4 (0552's re-fog: reveal, then unreveal, with the blocks and dumps; `run_r3.sh` after the
turns); row 5b on the late save (`run_late.sh`: the copy of HI-KIT-MEDIEVAL-LARGE-55-T200, texel compare with cities,
5 turns, the observer switch on and off, a reload) and the pulse frame at 60 / 144 Hz with dumps that do not hold the
Present (`compini.sh shotdir` puts the dumps on C:; `bbdumps.sh`); row 5 (`run_mem.sh`: ABAB, n = 5, private bytes at
turn 0 and after 10 AI turns; the per-turn private bytes of row 3 are in `out/r3-turns.jsonl`, 1352 -> 1407 MB over 18
turns of one launch, no arm 0 counterpart); a row-1 re-run on a build with the `oy` fix. The instance was put back by
hash (swaps, options, installer removed: tree identical outside run outputs; saves snapshot restored; DLL fd2fc01f;
leftovers clean; provision verify ok) and released 11:04. Logs kept in C:/c5-64bit-work/0377/w7/logs (the three run
folders, the r3 composite log), counters in C:/c5-64bit-work/0377/w7/out, pictures under F:/c5-64bit-work/0377/w7.
*Corrected 2026-12-01 by W9: what is still left after the resume is in 5.12.*

### 5.6 The resume: set-up (W9, 2026-12-01 13:18-17:18 EST) [L]

- Branch `task-5204-minimap-accept` with origin/main merged (`git merge --no-edit`, merge 8f866833e of main c9f1a989d,
  which holds 5203 and 5205; the code and the 5203 ticket taken from main, W7's commits touch only the 5204 files). Local branch name
  `w9-5204-minimap-accept` (W7's worktree still holds the local name), pushed to `origin/task-5204-minimap-accept`.
- Builds from this tree through the gates (`C:/c5-64bit-work/0377/w9/build_all_w9.sh`, 13:20-13:29: `build_server: OK in
  197 s` with the proxy, shell `BUILD OK`), against 5204's own pin copies (`C:/c5-64bit-work/0377/w7/pins`, read only,
  fingerprint v1 1b1ee243... = `deps/dll.lock` 126d6de1a): `VP64/server.exe` 3cd94c30..., the proxy
  `CvGameCore_Expansion2.dll` 1ce3d861..., `vp64helper.exe` f0197f9c..., `shell_composite.dll` 60518911... (carries 5205's
  oy fix and the re-copy after a live loss, 4.11).
- Instance c5h-55-a as 5.1 (0.1b6 laid by `run_installer.py`, the four files swapped in by SHA-256 backup, options by
  backup), saves C5H-5204-T0 (3681fb34...) and C5H-5204-L200 (699e9bde...) put in by `saves_snap.py` after a snapshot. New:
  the composite's `shot_dir` points to C: (`compini.sh c5h-55-a shotdir C:/c5-64bit-work/0377/w9/bb`, the laid
  `shell_composite.ini` backed up by hash): a back-buffer dump then holds the Present far under 1 s (W7's dumps to the copy's
  F: held it 5-16 s and took route (a) out of LIVE, 5.2). The EXE build checked before every launch
  (`server/evidence/5204/exestamp.py`, PE stamp and image size by `tools/harness/exe_build.py`: 26577625).
- Drivers (`server/evidence/5204/`): `prep_w9.sh INSTANCE prep|restore`, `run_w9_early.sh INSTANCE ARM [N] [K]`,
  `run_w9_late.sh INSTANCE ARM [N] [K]` (`INGAME5204=1`: an in-game load of the late save inside a running launch),
  `mem_w9.sh INSTANCE ARM LAUNCH N`, `bbsample.sh` (dumps as often as the composite takes them, while pulses happen),
  `pulse_scan.py` (flags a panel that is not the server's picture), all reading `env_w9.sh`; W7's `drv_5204.sh` (owner from
  `OWN5204`, the EXE check in `load`), `bbdumps.sh`, `turns_5204.py` (a Lua answer tried 3 times), `cmp_panels.py`.
- **A launch of this copy took 18 min to the map** in the afternoon (13:40:25 launch, 13:58:39 in game; W7 saw 6-9 min in
  the morning; F: shared with another team's render build at the time) [L]. So the resume used in-game loads
  (`drv_5204.sh reload`, Events.PlayerChoseToLoadGame of the same copy) inside a launch where a fresh launch was not the
  point: row 5b's late save in both arms, and row 5's loads 2 onward (lead-0377 #26203: the launch's own fresh load is the
  primary memory figure; in-game loads are a secondary figure, compared only with each other, by load index).

### 5.7 Row 1 re-run on the fixed build: the server's panel against the EXE's (texel compare) [L]

Arm 0 (launch A1 13:40, ServerMinimap 0, the harness's 30 fps cap) and arm 1 (launch B1 14:29, ServerMinimap 1, composite
cap 60 fps, `--timing` launch, no timing number taken), each a fresh load of C5H-5204-T0, 3 back-buffer dumps 20 s after
the map with no input before (the same camera); `cmp_panels.py` on the panel crops (a panel pixel is a texel), by
`server/evidence/5204/cmp_w9.sh early`. Arm 1's dumps 2 and 3 (frames 2701, 3049) are the server's picture and equal to
each other (100.00 %); arm 1's dump 1 (frame 2128) is the EXE's own (see the live loss below).

| arm 1 dump 2 against arm 0 dump 1 (320 x 190 = 60,800 texels; arm 0's dump 1 caught the blinking unit dot off) | texels | equal | within 2 levels | beyond 8 |
|---|---|---|---|---|
| all | 60,800 | 44,148 (**72.61 %**) | **98.66 %** | 438 |
| fog (parchment, logo) | 38,752 | 79.64 % | 100.00 % | 0 |
| land | 14,501 | 79.85 % | 100.00 % | 0 |
| line (the camera frame, 3 px around it) | 6,929 | 22.33 % | 94.20 % | 28 |
| river | 612 | 25.98 % | 33.99 % | 404 |
| edge | 6 | 0 | 0 | 6 |
| all but the line class | 53,871 | 79.08 % | 99.24 % | 410 |

Against arm 0's dump 2 (unit dot on): 71.98 % equal, 97.90 % within 2, beyond 8 894 (the 456 texels of the white dot
at panel 148..171 x 104..127 added). W7's run on the 5203 build (5.2): 49.57 % equal, 70.24 % within 2, beyond 8 10,779.

- **The camera frame now lies on the EXE's** (5205's oy fix, 4.11): the line class is within 2 levels in 94.2 % (15.7 %
  before); what is left of it is a 1-px yellow edge (3-8 levels) along the frame's outer side, sub-pixel placement [L place,
  I cause]. The land texture's uv phase is right (land 100 % within 2; 38.6 % before).
- **The rest, named [L place, I cause]:** (1) about 20 % of the fog and land texels differ by 1-2 levels, spread evenly
  as single texels over the whole panel (no shape: rounding of the blend or filter, not a placement); (2) the river is
  5202's stand-in, a wider zig-zag line (404 texels beyond 8, 3.2 [C]); (3) the EXE's white selected-unit dot is not
  drawn by the server (456 texels; the named gap, 4.2); (4) 6 texels at the panel's edge.
- Equal share against the offline 87.7 % (3.5, the huge map): live 72.6 % on this small map; within 2 levels 98.7 %.
  The difference is the 1-2 level texel noise of (1), which the offline compare (the same renderer on both sides of
  step A) did not have [I].

**The re-copy after a live loss works (5205) [L]**, and the one frame it leaves was caught. A 2.2 s hitch of the EXE
(composite stats window to 14:35:42.892: `ft_max=2225.595`; the dump trigger's own request is logged at 14:35:42.727,
after it, and the dump was written 165 ms later) took route (a) out of LIVE (vpproxy `not live` at 205.42 s, `LIVE` at
205.57 s); arm 1's dump 1 is frame 2128, the first Present after the hitch: **the EXE's own picture, 100.00 % equal to
arm 0's outside the line class, with the white unit dot**; the compositor's `the proxy's bit is cleared again (live losses
1): picture seq 4 copied again over the EXE's own` at 14:35:43.074 (182 ms later by the log's clock), and dumps 2 and 3
show the server's picture. In the launch's first 30 AI turns: `reliveCopies` 4 (lines at 14:35:01.752 after the first
copy, 14:35:43.074, 14:36:16.790, 14:36:44.060), each after a frame of 0.9-4.5 s (`ft_max` 949.8 / 924.8 / 4548.9 ms).
So after a hitch the panel shows the EXE's own picture from the first frame after the hitch until the next Present that
copies (4.11 "not done": one frame or a few at the slow frame rate right after a hitch), then the server's picture
again; W7's stale picture that stayed until the next server picture is gone.

### 5.8 Row 3: 30 fresh AI turns on the fixed build, route (a) per turn [L]

Launch B1 (14:29, ServerMinimap 1, composite cap 60 fps), C5H-5204-T0 fresh, no city (W7's try 4: `play_hook.lua` sends
the units towards unrevealed land at every turn start), 30 AI turns by `turns_5204.py` 14:36:22-14:46:50 (7-71 s a turn),
the blocks after each turn (`C:/c5-64bit-work/0377/w9/out/r3-turns-w9.jsonl`, `turns_table.py`). 30 fresh turns rather
than W7's turns 19-30: the fixed build needs a launch of its own, and W7 saved no turn-18 game.

- **Box changes 22, pulses 22 (one per box change in every turn), pulse waits 0, re-pulses 0** (box 53,11..57,17 ->
  44,7..63,40; 1 change before row 0 from the hook's first moves, 21 over the turns; turns 5, 10, 15 and 25-30 without a
  box change, none with more than one).
- The server's pictures 362 (FR2 at 14:47:00: `seq 362 full 52 partial 30 frame-only 280 unchanged 39886; published 362,
  skipped 0`; waits: broadcast 3312 (before the load's broadcast), box 3), the compositor's copies 406 = the pictures 362 + 44
  (22 pulse copies and 22 re-copies), **copy failures 0**, copyState LIVE throughout. The re-copy of 5205 fires after
  every pulse frame too, not only after a live loss: the pulse sets the bit for that one frame, so the next Present sees
  it cleared again (`bitSetSeen`) and copies once more [L: 20 `copied again` lines logged by 14:41:23 (the log's limit)
  at 8 live losses; C by reading `minimap_copy.cpp`]: one extra 320 x 190 copy per pulse, harmless.
- **Live losses 8** (1 at the load's 2.2 s hitch, 7 in the turns: turns 6, 7, 9, 25 and 3 in turn 30), each after an EXE
  frame of 0.6-4.5 s during an AI turn; each followed by a re-copy (`reliveCopies`), so the panel showed the server's
  picture again at the next Present.
- **Cities**: the server's list `cities 10 (events 10, without x,y 0)` by turn 30 (the AI's cities met; the feed's city
  x,y in use, none without a position).
- **No fault**: no box (the D155 marker read after every turn), no crash; private bytes 1347.5 MB at row 0, 1411.4 MB at
  turn 30 (not a memory figure: row 5 is).
- MC condition 3 (no double render): `rePulses` 0 and `pulseWaits` 0 in every turn [L].

### 5.9 Row 4: 0552's re-fog (reveal, then unreveal) shows the current fog [L]

Same launch after turn 30 (`drv_5204.sh reveal` / `unreveal`, 0552's `mm_block.lua`: 47 plots of an 8 x 6 block half a
map away set revealed, then exactly those set unrevealed, the deferred fog flushed each time), the blocks and 2 dumps
after each:

| step | box | boxGen | boxChanges | pulses | pulseWaits | the server's picture | the panel (dump 2) |
|---|---|---|---|---|---|---|---|
| turn 30 | 44,7..63,40 | 23 | 22 | 22 | 0 | seq 362 of box gen 23 | the explored land |
| reveal | 44,7..91,40 | 24 | 23 | 23 | 0 | seq 364 of box gen 24 | zoomed out, the block at the right (1,132 texels beyond 8 against turn 30, 14,725 from the zoom) |
| unreveal | 44,7..63,40 | 25 | 24 | 24 | 0 | seq 366 of box gen 25 | **100.00 % equal to the turn-30 panel**: the current fog, nothing of the block left |

The two dumps of each step are equal to each other (100.00 %). Then 8 more reveal/unreveal cycles (14:49:47-14:57, for
condition 1, 5.10): every one gave its box change and pulse (`c1-end` block), no wait, no re-pulse. DIAGNOSTIC (D112):
a "Ruins Explored!" popup was open during these dumps and dimmed the screen (D114 not met for these pictures; the
compares are panel against panel under the same dim). Pictures: `C:/c5-64bit-work/0377/w9/shots/e-a1-{t30,reveal,
unreveal}-*`, `cmp-r4-*.png`.

### 5.10 Row 5b on the late save: cities, turns, the observer switch (a FAULT), a reload [L]

*(2026-12-01: the observer-switch fault below is fixed by 5206, section 4.12.)*

The late save C5H-5204-L200 (VP 5.5 kit, Large, 87 x 59 plots by the proxy's block, 21 majors, turn 200) by an **in-game
load inside each arm's launch** (5.6): arm 0 in launch A1 (14:25, after its memory loads), arm 1 in launch B1 (14:57,
after rows 3 and 4; composite cap 60 fps). Arm 1's load: route (a) box -2,0..79,54 (wrap), load gen 2, the box change of
the load fell in not-live frames (no pulse, the EXE drew its own with that box), the server's first picture of load gen 2
at once; `cities 105 (events 115, without x,y 0)`.

**Row 1 with cities** (`cmp_w9.sh late`, arm 1 dump k against arm 0 dump k, 3 pairs, all three alike):

| arm 1 against arm 0, late save | texels | equal | within 2 levels | beyond 8 |
|---|---|---|---|---|
| all | 60,800 | 49,100 (**80.76 %**) | **98.00 %** | 1,202 (312 clusters) |
| fog (parchment and the owner colours the class rule puts here) | 47,109 | 81.32 % | 99.98 % | 7 |
| land | 3,371 | 91.63 % | 99.38 % | 18 |
| line (frame, dots) | 3,991 | 66.90 % | 81.91 % | 718 |
| river (blue-dominant: the coast and ocean water here) | 6,298 | 79.88 % | 93.19 % | 429 |
| all but the line class | 56,809 | 81.73 % | 99.14 % | 484 |

The cities' dots, the owner colours, the coast and the camera frame match (`cmp-late-1.png`). The rest [L place, I cause]:
the EXE's **polar ice strip along the south edge** is not drawn by the server (the named gap, 4.2: the ice tap's mesh is
not handed to the pass; the red band along the bottom of the land in the difference), single texels along owner borders
and coasts (1-px edge placement), the white unit dots, and the 1-2 level noise of 5.7.

**5 AI turns** (turn 200 -> 205, `late-turns-w9.jsonl`): no box change (the late player's box is the explored world
already), live losses 7 (each after an AI-turn frame of 0.6-4.5 s, each re-copied), the server's pictures 34, copies 41,
copy failures 0, no box, no crash. Private bytes 1717.9 -> 1771.1 MB (not a memory figure).

**The observer switch: the server's minimap stops while route (a) stays LIVE (FAULT; the fix is ticket 5206,
lead-0377 #26291).** 0683's `mt_observer.lua` (Game.DoControl(CONTROL_TOGGLE_OBSERVER_MODE)) at 15:04:21,
then again until `Game.GetAIAutoPlay()` was 0 (3 tries, 15:06:5x; control then went to player 17 at turn 206, the DLL's
rule: the first alive major whose turn is active):

| block | slot | box | mapW x mapH | boxGen | boxChanges | pulses | liveLosses | server pictures (picBoxGen) |
|---|---|---|---|---|---|---|---|---|
| after 5 turns | 0 | -2,0..79,54 | 87 x 59 | 42 | 41 | 40 | 17 | 437 (42) |
| observer on | 21 | 0,0..86,58 | **256 x 256** | 43 | 42 | 40 | 21 | 438 (42) |
| observer off (player 17) | 17 | **0,0..255,255** | **256 x 256** | 49 | 46 | 40 | 31 | 438 (42) |
| after 6 reveal/unreveal cycles | 17 | 0,0..255,255 | 256 x 256 | 49 | 46 | 40 | 33 | 438 (42) |
| in-game reload (load gen 3) | 0 | -2,0..79,54 | 87 x 59 | 50 | 47 | 40 | 35 | 441 (50) |

- render.log 15:04:35.727 `minimap: waiting: the box, the broadcast and the plots are of different loads` and no picture
  after seq 438 until the reload (15:11:46); vpproxy's route lines name slots 13, 21 and 17 with box 0,0..255,255 and box
  gens 46-49, LIVE again after each loss.
- **What the player sees [L]:** the panel keeps the server's picture of box gen 42 (the whole world, revealed by the
  observer) while the EXE's click rectangle comes from its own render of a later box (the box changes fell in not-live
  frames, so the EXE rendered them); and at every live loss the EXE's own picture of the 256 x 256 block shows for a frame
  or more (2 of the 27 dumps taken 15:07:32-15:10:13: a squashed strip of the map at the top-left with two camera frames,
  `late-a1-c1-60-s017`, `-s020`), then the re-copy puts the stale server picture back. MC condition 2 fails at the
  observer switch. The reveal/unreveal cycles in that state made no box change (the block of slot 17 is not the one the
  reveal touches).
- **Root cause [C reading, L numbers, I for the EXE side]:** `ProxyMinimapFog::ReadActiveBox` (proxy/src/
  proxy_minimap_fog.cpp) walks the EXE's per-slot block list for the active slot (`FindBlockAt`) and reports that block's
  own width, height and box; it accepts any size within its limits and never compares it with the map, so the route
  reports `boxState OK` for slot 21 / 17 with 256 x 256 [C]. The server (`srv_minimap.cpp`, the wait rule `pl.mapW !=
  plotW || pl.mapH != plotH` -> wait 4) then waits, while route (a) (`MinimapRoute::Step`) stays LIVE because it tests the
  box state and the compositor's liveness, not whether the server's picture is of the current box [C]. That the EXE's
  block of a slot that was not the human's at the load is 256 x 256 with a 0..255 box (an unset block) is [I].
- **Fix options** (5203's owner, not 5204's touches): (a) the reader reports the box not readable (route not live: the
  EXE draws its own) when the block's size differs from the map's; (b) route (a) goes not live while the server's
  `picBoxGen` lags `boxGen` beyond `kPulseWaitFrames`. What stock (arm 0) shows after the same switch: 5.10a.
- **The reload** after it recovered at once: broadcast of load gen 3, slot 0, the server's picture of box gen 50.

**5.10a What stock shows at the observer switch (arm 0, launch A2, 15:40-15:45) [L].** The same in-game load of
C5H-5204-L200 (turn 201, no turns before), `run_w9_obs.sh c5h-55-a 0`: observer on (active player 21, autoplay
2147483646) -> the EXE's own panel shows **the whole world with the polar ice at the top and bottom, the camera frame
in place** (`obs-a0-on-*`, 3 dumps alike): the EXE draws the observer slot's block correctly although the proxy's reader
(arm 1) read that block as 256 x 256 with box 0,0..86,58, so the reader's size fields do not mean the map's size for every
block (the [I] above narrows to: the observer's block, and slot 17's, hold 256 in the fields the reader takes as width and
height). Off again at the first try: control back to player 0 (turn 204; in arm 1 it went to player 17 at turn 206, a
different game state after 5 AI turns), the panel as before the switch (`obs-a0-off-*`). So stock shows a correct,
current picture in observer mode where arm 1 showed the server's last picture of box gen 42 (the revealed world without
the polar ice, close to stock while nothing moved) and, after the switch off to player 17, flickered between that stale
picture and the EXE's own squashed picture of slot 17's block. Whether stock also shows that squashed picture for player
17 after the switch is not verified (arm 0 went back to player 0); the not-live frames of arm 1 are the EXE's own render,
which suggests it does [I].

### 5.11 Row 5: the EXE's private bytes, ServerMinimap 0 against 1 (MC #25651) [L]

Memory only, no timing number and no "faster" claim (D106; PERFORMANCE.md). Same save C5H-5204-T0, the harness's 30 fps
cap, the same build and layout (5.6), the EXE's private bytes (`GetProcessMemoryInfo` PrivateUsage, `turns_5204.py
--mem-only`) 20 s after the map (turn 0) and after 10 AI turns (turn 10); the heavy jobs of other owners at each load
recorded (`quietlock.py check`; other teams' builds and games ran beside every load, as on any afternoon). Records:
`C:/c5-64bit-work/0377/w9/out/mem-w9.jsonl`, table by `server/evidence/5204/mem_table.py`.

**The MC's form (#25651, n = 5 fresh loads per arm, ABAB) was reached** (A2-A6 against B2-B6; MC-B #26352 kept A6).
What differs from it, as lead-0377 asked to state (#26203): the first launch took 18 min to the map, so launches A1,
B2, A2 and B3 also made in-game loads 2-3 of the same copy (a secondary figure, compared only in-game with in-game, by
load index); once launches were back at 6-13 min the series went on with one fresh load per launch (A3 ... A6). The
primary figure is each launch's own fresh load (load 1).
A1's load 1 had the 3 row-1 dumps before it and was measured 4 min after the map (the others 20 s): listed, and the arm's
median is given with and without it.

Launch order (2026-12-01): A1 13:40, B2 15:15, A2 15:28, B3 15:46, A3 16:02, B4 16:11, A4 16:18, B5 16:25, A5 16:39,
B6 16:57, A6 17:09 (A = ServerMinimap 0, B = 1); every load played its 10 turns, no box, no crash.

| launch | arm | load | private bytes turn 0 (MB) | after 10 AI turns (MB) |
|---|---|---|---|---|
| A1 | 0 | 1 (fresh, after dumps) | 1318.6 | 1362.2 |
| B2 | 1 | 1 | 1316.6 | 1358.8 |
| A2 | 0 | 1 | 1322.6 | 1360.8 |
| B3 | 1 | 1 | 1320.4 | 1361.9 |
| A3 | 0 | 1 | 1319.7 | 1362.0 |
| B4 | 1 | 1 | 1313.9 | 1355.5 |
| A4 | 0 | 1 | 1320.9 | 1361.4 |
| B5 | 1 | 1 | 1317.9 | 1355.4 |
| A5 | 0 | 1 | 1319.8 | 1341.7 |
| B6 | 1 | 1 | 1319.2 | 1361.7 |
| A6 | 0 | 1 | 1321.6 | 1359.9 |
| A1 / A2 | 0 | 2 (in game) | 1337.3 / 1339.4 | 1348.3 / 1348.2 |
| B2 / B3 | 1 | 2 (in game) | 1333.7 / 1338.5 | 1365.0 / 1373.4 |
| A1 / A2 | 0 | 3 (in game) | 1348.1 / 1342.4 | 1375.1 / 1372.6 |
| B2 / B3 | 1 | 3 (in game) | 1341.9 / 1347.9 | 1372.9 / 1377.4 |

**Primary figure (fresh loads, n = 5 per arm, A2-A6 against B2-B6):** turn 0 median **1320.9 MB** (spread 1319.7-1322.6)
with ServerMinimap 0 against **1317.9 MB** (1313.9-1320.4) with ServerMinimap 1; after 10 AI turns **1360.8 MB**
(1341.7-1362.0) against **1358.8 MB** (1355.4-1361.9). With A1: arm 0 1320.3 / 1361.1 (n = 6). The medians differ by
-3.0 MB at turn 0 and -2.0 MB at turn 10 (ServerMinimap 1 lower), within the arms' overlapping spreads: **no difference
in the EXE's private bytes is shown** at this n [L]. Expected by construction: with ServerMinimap 1 the EXE keeps its
own minimap texture and opens the server's two 320 x 190 shared textures (about 0.5 MB) and stops rendering into its
texture [C by 4.4]; the server's own memory was not part of this row. Secondary (in-game loads, n = 2 per arm and
index, an indication only): loads 2-3 start 14-30 MB above the fresh load in both arms (the process grows across
in-game loads); after 10 turns load 2 reads 1348.2-1348.3 (arm 0) against 1365.0-1373.4 (arm 1), load 3 1372.6-1375.1
against 1372.9-1377.4: no conclusion at n = 2.

### 5.12 What is left after the resume (2026-12-01 17:20)

- **The observer-switch fault** (5.10): a fix in the proxy's reader or route (a) (ticket 5206), then the observer row again in both arms with the same game state (control to the same player).
- **MC condition 1 by a captured pulse frame**: needs a frame-exact capture of the pulse frame (for example a composite
  trigger that dumps the back buffer of the next frame in which the proxy's `pulses` counter moves: product code, outside
  5204's touches); today it rests on the code reading and the frame after a hitch (5.10). Not run at 144 Hz.
- The gaps named in 4.2 and seen here: the white selected-unit dot and the yellow ping (5.3), the polar ice (5.10), the
  River mesh (the stand-in, 5.7); the 1-2 level texel noise of 5.7 (cause not read).
- Row 2 (clicks, ping) was not re-run on the fixed build (W7's 9 of 9 equal, 5.3, was on the 5203 build; the click
  rectangle is the EXE's own and 5205 changed only the server's picture and the compositor's copy, so the clicks are not
  expected to move [I]).
- A pulse-frame and observer check with D114 met (popups closed): row 4's dumps had a popup open (5.9).
- The resume's pictures were not entered into the visual-check feed (COMMON rule 27); they are DIAGNOSTIC (D112) under
  `C:/c5-64bit-work/0377/w9/shots` (back-buffer BMPs, panel crops, difference sheets), not in git.

The instance was put back at 17:17-17:18 by `server/evidence/5204/finish_w9.sh c5h-55-a` (composite ini, options and
the four swaps by hash; 0.1b6 removed, My Games tree IDENTICAL outside the run outputs, DLC identical; saves snapshot
restored; the player DLL fd2fc01f by hash; `cli.py leftovers` clean; `provision.py verify` ok; no dialog marker) and
released 17:18 (#26359 on 0136, #26360 on 5204).

### 5.13 Commands of the resume, and the time lost

Build, lay, run and put back (Git Bash, from the worktree root, the instance claimed; each driver's header has its usage):
`bash C:/c5-64bit-work/0377/w9/build_all_w9.sh all` (harness native, server + proxy, shell; 9 min), `bash
server/evidence/5204/prep_w9.sh c5h-55-a prep` (snapshot, saves in, 0.1b6 laid, swap, composite shot_dir on C:; 10 min,
most of it the tree lists of the F: copy), `bash server/evidence/5204/run_w9_early.sh c5h-55-a 0|1 [N] [K]`,
`INGAME5204=1 bash server/evidence/5204/run_w9_late.sh c5h-55-a 0|1 [N] [K]`, `bash server/evidence/5204/run_w9_obs.sh
c5h-55-a ARM`, `bash server/evidence/5204/run_w9_mem.sh c5h-55-a ARM LABEL N` and `mem_series_w9.sh c5h-55-a A3:0 B4:1
...`, then `cmp_w9.sh [early|late]`, `python -I server/evidence/5204/mem_table.py <out>/mem-w9.jsonl`, `python -I
server/evidence/5204/pulse_scan.py <shots> <prefix>`; at the end `bash server/evidence/5204/prep_w9.sh c5h-55-a restore`.
A launch of the F: copy to the map: 6-18 min; an in-game load (`drv_5204.sh reload`): 1.5-5 min; 10 AI turns of the
early save: 1.5-5 min.

Time lost (W9): the brief's 10 fresh memory launches did not fit at 18 min a launch, found only after the first launch
(about 15 min re-planning; a launch time measured on the day first would have prevented it); `bbsample.sh` had an
apostrophe inside `${VAR:?...}` and failed at its first run, so the early save's condition-1 sampling took no dumps
(`bash -n` on every new script before a run would have caught it; about 10 min of launch time); the first memory run
failed on one Lua answer right after the dumps (`turns_5204.py` now tries 3 times; 2 min).

**MC condition 1 (the pulse frame) [C reading, L by the frame after a hitch].** The compositor copies the server's
picture in its Present hook (`MinimapServer_OnPresent`, called before the back-buffer dump in `shell_composite.cpp`), after
the EXE's UI has drawn the minimap texture into the back buffer; so a frame in which the EXE renders its own minimap (the
pulse frame, or a frame with the bit kept) is presented with the EXE's own picture, and the copy shows from the next frame
[C]. Live: arm 1's row-1 dump 1 (5.7) is such a frame (the frame after a hitch, the bit kept), presented with the EXE's
own picture, 100 % equal to arm 0's outside the frame lines [L]. So each pulse shows the EXE's own picture of the same box
for exactly one frame: 16.7 ms at 60 Hz, 6.9 ms at 144 Hz; with 5205's oy fix it differs from the server's only by the
1-2 level noise, the river, and the white unit dot that is on in the EXE's frame (5.7: 98.7 % within 2 levels). A dump
aimed at the pulse frame was not possible: the composite's trigger watcher polls every 500 ms (`Sleep(500)` in its control
loop) and a pulse comes a variable number of frames after a box change, so `bbsample.sh` (dumps as often as the watcher
allows) can only sample; on the early save its dumps were lost to a script fault (5.13), on the late save the observer
state left no pulses to sample. Not run at 144 Hz.

## 6. Toward a default: the gaps of 4.2 closed (ticket 5207)

Written 2026-12-02 from 20:43 EST by impl-5207 (account B, branch `task-5207-minimap-default`), own code from sections 2-5
(D83: no decompiler, nothing from the EXE; D202: no 26577625 address; D228: no code write). ServerMinimap stays 0 (the
owner decides the default from 6.6).

### 6.1 What changed

| gap (4.2, 5.12) | now | where |
|---|---|---|
| the polar ice (layer 5) | the scene's ice tap mesh (`RenderScene::iceMesh()`, issue 4308) as world triangles: VB stride 8, R16G16_SNORM in [-1, 1] mapped into the box Ice+0xFF1C, R16 indices per chunk from its start index and base vertex (5202's mkstate.py rule); converted once per ice generation | `srvrender::MinimapIceTriangles`, `MinimapPass::meshes` (`server/src/render/srv_minimap.*`) |
| the River mesh (layer 6) | the water tap's river records (system 1: the draw's VB, stride 32, world x, y as its first two floats; R32 indices; water-system.md 9.2) as world triangles, drawn as the EXE does (pass 3: MiniMapShallowWater at world x 0.002, the texture's alpha, per view rectangle); 5202's stand-in quads only while no water image is accepted | `srvrender::MinimapRiverTriangles`; c5r::minimap `Inputs::riverMesh` / `riverTriangles`, `draw.cpp` layer 6 |
| the white selected-unit dot and the yellow pings | the DLL's `GameplayMinimapUnitSelect(x, y)` (CvGame::selectUnit, CvUnit::setXY of a selected unit) and `GameplayMinimapNotification(x, y, id)` (CvNotifications) are overridden in the server's engine utility (they still cross to the EXE unchanged) and queued for the pass (`srvrender::MinimapDotCall`, a lock and a push; nothing while the pass is off); the pass keeps the EXE's dot clock (`c5r::minimap::DotList`: id 0 white 0.5 s, pings yellow 0.2 s for 5 s; 2.5), cleared at a load | `server/src/remote/srv_remote_objects.cpp`; `proxy/model/consumers.tsv` rows 407/408 now `both` (apply_consumers.py: policy-table.tsv, model.json) |
| the scene bundle's member | C5MM **version 2**: after the ice records u32 flags (bit 0 the River mesh given), u32 river triangle count, 24 B per triangle; version 1 still read (no river mesh: the stand-in); `encodeInputs` only when the recorder asks (the ice made the per-picture copy 10 MB) | `render/src/minimap/inputs.cpp`; `MinimapPass::lastInputs` |
| FR2's key | `Inputs::meshKey`: the caller's generation of the two meshes; `update()` compares it instead of 10 MB of triangles every tick (0: by content, as before) | `draw.cpp` |
| the pulse frame (MC condition 1) | DIAGNOSTIC dump: with `C5_MMPULSE_DUMP=<folder>` in the game's environment the compositor writes the EXE's minimap texture at the first 40 Presents where the proxy's pulse count moved (`pulse-NNN-pre.bmp`: the EXE's own render that this frame presents) and after the server's copy (`-post.bmp`) | `shell/composite/minimap_copy.cpp` (`PdOn`, `PdWrite`) |

**Held file (MC #28227):** the hand-off `h.minimap.meshes(h.scene.iceMesh(), h.scene.iceGeneration(), water reader's
records, accepted)` before `h.minimap.tick` in `server/src/render/srv_render_host.cpp` (held by 5106) is NOT on the
branch: it is `server/evidence/5207/host-5207.patch`, applied only in the live build tree. Without it the pass gets no
mesh (the ice is not drawn, the rivers stay the stand-in): the MC applies it when 5106 has merged.

### 6.2 Offline results (2026-12-02, workstation) [L offline]

- The huge library bundle (`C5H-0301-HUGE_0350_20261122-124422_workstation`): ice member 8 chunks, **427,774 triangles**,
  box -4097.7,-2317.8..4159.9,2262.5; water member `load0003.wtap`: **1 river draw, 27,480 triangles** (water-system.md 9.2's
  [I] for the huge save, now [L]); every converted point inside the box / the map's world.
- 5202's step A compare (3.5's four states, `mkstate.py` now writes the bundle's River mesh, file form 2; `--no-rivers`
  gives the old states):

| state | equal (stand-in -> mesh) | within 2 levels | beyond 8 levels |
|---|---|---|---|
| huge_load | 87.66 % -> **87.89 %** | 98.98 % -> **99.27 %** | 592 -> **418** (territory 286 -> 127, land 66 -> 57, sprites/frame 16 -> 9) |
| huge_click1 | 87.75 % -> 87.98 % | 98.97 % -> 99.26 % | |
| huge_click2 | 87.57 % -> 87.79 % | 98.96 % -> 99.25 % | |
| small_revealed (fog only) | 78.36 % (unchanged) | 98.63 % | |

  The River mesh removes most of 3.5's "180 on plots with a river": the stand-in's zig-zag quads were drawn over the
  territory and land along every river; what is left beyond 8 levels is the coast's single texels (164) and the 1-2
  level noise (6.3).
- Tests: `c5r_minimap_test` 10 run (the new `river_mesh_layer`: the mesh drawn, the stand-in gone, a mesh-free map, the key's
  redraw and no-redraw, a picture equal to a fresh keyless draw; the file form 2 round trip, a version-1 file read as no
  river mesh, five refusals of the river block); `minimap_inputs_test` `RESULT: 89 passed, 0 failed, 0 skipped` (68
  before: `TestMeshes`, the bundle's ice and River mesh converted and drawn, six refusals each on synthetic copies).

### 6.3 The 1-2 level texel noise (item 4) [L offline; the live dump in 6.5]

`server/evidence/5207/noise_fog.py` models the fog layer alone (pass 0: MiniMapFog at the drawn-area position, sRGB view,
trilinear, 1/2.2) against 0552's stock shot (5202's `small_revealed` state, 50,943 fog texels). The Minimap textures are
**uncompressed** (`c5r_minimap_compare --dump-textures`: water, shallow water, grass, culture, fog B8G8R8A8_UNORM 256 x 256
with 9 mips in the file; ice B8G8R8X8 128 x 128 one mip; mountain 128 x 128, 8 mips), so a BC decoder is not the cause.
The fog is 256 x 256 over 314 x 190 px: rho 1.3474, LOD 0.4301, a trilinear blend of the file's mips 0 and 1.

| model | equal | within 1 |
|---|---|---|
| c5r::minimap as built (8-bit filter weights, round half up) | 78.99 % | 100.00 % |
| exact weights / round to even / gamma literal 0.4545 | 78.85 / 78.99 / 78.58 % | 100 % |
| fp16 filtered value, fp16 texels, fp16 shader output | 78.43 / 78.46 / 76.78 % | 100 % |
| linear texels or the filtered value on a 10-16 bit fixed grid, rounded or truncated | 76.3-80.5 % | 100 % |
| texel coordinates truncated to 1/2^6 .. 1/2^12 | 73.7-79.0 % | 99.95-100 % |
| mip 0 alone / mip 1 alone (no trilinear) | 10.4 / 7.1 % | 48 / 39 % |

**Where the unequal channels lie:** by the distance of the exact value (before rounding) from the rounding boundary,
39.6 % of the channels within 0.05 level of it are unequal, 22.0 % at 0.05-0.10, 9.7 % at 0.10-0.15, 4.6 % at 0.15-0.20,
1.4 % at 0.20-0.25, under 0.5 % beyond 0.25. So the formula, the texture, the mip selection and the place are right
(mip 0 or 1 alone puts half the texels off by more than 1); what differs is the GPU's arithmetic precision, an error of
about +-0.1 level that flips the rounding of values near a half level. No single fixed-point or fp16 step of the pipeline
reproduces it (all within 1.5 points of the float model), so it is not one quantization the CPU raster could copy cheaply
[L offline; I: the texture unit's internal filter and sRGB precision, which is the GPU vendor's]. Not fixable by a
formula change; a GPU draw of the same passes would reproduce it on the same GPU only. The live dump (6.5) separates
the EXE's texture from the presentation.

### 6.4 Live window 1 (2026-12-02 21:19-22:xx EST, c5h-55-c, MC-B's GO #28243) [L]

Set-up: c5h-55-c (test copy, EXE build 26577625 checked before each launch, VP 5.5 mods + EUI, the copy's VP DLL
fd2fc01f...); the **0.1b6h1** installer (ff72a8aa..., pin d351d20b3 = the lock's) laid by `run_installer.py`, then swapped
in by SHA-256 backup: this branch's `VP64/server.exe`, proxy `CvGameCore_Expansion2.dll`, `vp64helper.exe`,
`shell_composite.dll` (built by `server/evidence/5207/build_5207.sh` against take 5087's read-only d351d20b3 source and
deps, runbook 4745; the held host hand-off in the build tree only); the composite's `shot_dir` on C:. Saves: copies of the
kit saves `HI-0766-BASIC55-T0` (60 x 40, turn 0) as C5H-5207-T0 and `HI-KIT-MEDIEVAL-LARGE-55-T200` (87 x 59) as
C5H-5207-L200 (5204's T0 save was not kept). Drivers: `server/evidence/5207/run_5207.sh` (5204's drv/bbdumps copies on the
h1 layout), `cmp_5207.sh` (5204's `cmp_panels.py`), `run_5207_pulse.sh`, `pulse_cmp.py`. **Launches took about 2 min to
the map** (one launch per arm: the early save fresh, then the late save by an in-game load). No box, no crash; every stop
safe. Pictures DIAGNOSTIC (D112), `C:/c5-64bit-work/5207/shots`, not in git; four in the Visual Checks feed.

| row | arm 1 against arm 0 (a panel pixel is a texel) | equal | within 2 levels | beyond 8 |
|---|---|---|---|---|
| early save, load (first arm-1 run: the drawn width as width - 2 paddingX) | all | 24.06 % | 78.06 % | 3,571 |
| early save, load, **with the drawn-width fix** (both dumps with the white dot on) | all | **81.57 %** | **99.83 %** | 102 |
| | fog / land / dot / river classes | 80.96 / 84.01 / 84.87 / 64.80 % | 100 / 100 / 100 / 86.67 % | 0 / 0 / 0 / 100 |
| late save after an in-game load (cities, ice, rivers) | all | **81.86 %** | **99.26 %** | 440 (247 clusters: single texels on coasts and borders; the line class 115) |
| | without the frame and dot class | 81.99 % | 99.42 % | 325 |
| 5204's numbers on the 5205 build, for scale (5.7, 5.10) | early 66 x 42 / late | 72.61 / 80.76 % | 98.66 / 98.00 % | 438 / 1,202 |

- **A fault of 5203 found here, fixed (`srvrender::MinimapDrawnWidth`):** on 60 x 40 the broadcast's paddingX is 10 and the
  EXE's drawn width **299**: the grid's world aspect 3840 / 2438.7 = 1.5746, 190 x 1.5746 = 299.17 truncated, and
  paddingX = (320 - 299) / 2 = 10 by integer halving. 5203 took width - 2 paddingX = 300, so the fog texture's panel uv
  (and the view's x scale) drifted by up to one pixel to the right (24 % equal, the "TION" of the logo doubled). Now the
  drawn width comes from the grid's aspect, truncated, whenever that gives the broadcast's paddingX back (66 x 42: 314; 87 x
  59: 302; 128 x 80: 320), else width - 2 paddingX. This confirms 4.11's [I] truncation [L: 60 x 40, 66 x 42]. Unit case in
  `minimap_inputs_test` (six checks, two negatives).
- **(1) The polar ice strip [L]:** the late save's bottom strip is drawn (render.log `minimap: the polar ice: 162856
  triangles (ice generation 2)`); 5204's red band along the south edge (5.10) is gone from the difference sheet.
- **(2) Rivers from the River mesh [L]:** `the River mesh: the tap's, 4280 triangles` (early) / `16720` (late); the river
  class 86.67 % within 2 on the early save (5204: 33.99 %), the river lines in place. The 100 texels beyond 8 on the early
  save are ONE cluster of 92 texels: a thin wedge along the north-west shore of the lake at the panel's bottom right,
  water in the server's picture where the EXE's is land. Cause not read: the coast polygon's curve with N > 2 points
  (this box is small: 2.11 "N above 2 not checked") or the river mesh's mouth into the lake [I].
- **(3) The white dot and the pings [L]:** `dots 1 (unit selects 1 ...)` at the load: the server draws the white
  selected-unit dot (449 texels against the EXE's 456, blinking at 0.5 s; compared only with both dumps in the "on" phase);
  with a ping every second (`AddNotification`) every arm-1 dump shows the yellow dot (506-536 texels; `pings 30`). One
  ping alone was missed by the dumps: arm 1's dumps came 8-12 s apart, longer than a ping's 5 s.
- Route (a) as before: late load box -2,0..79,54, pulses = box changes, live losses 2 at the in-game load (re-copied), copy
  failures 0.
- Not seen yet: whether stock removes the white dot on deselection (the EXE's dot removal event's sender is [I], 2.5; the
  pass keeps the dot until the next select or a load).

### 6.5 The pulse frame (item 5) and the noise in the EXE's own texture [L, C by dump]

`run_5207_pulse.sh c5h-55-c 0 4` (21:45-21:49, the harness's frame cap, `C5_MMPULSE_DUMP` set): the early save, 4 reveal /
unreveal cycles: **box changes 8, pulses 8, pulse waits 0, re-pulses 0**, 8 pulse dumps (pre and post, each about 2 ms).
`pulse_cmp.py`: the pulse frame's texture (the EXE's own render of the same box, what that frame presents) against the
server's picture copied over it at the same Present (what the next frame presents): 80.22-81.57 % equal, **98.80-99.83 %
within 2 levels**, beyond 8: 101-111 texels (the lake wedge of 6.4) or 714 (the white dot's blink phase differing between
the two renders). So a pulse frame shows a picture that differs from its neighbours only by that wedge, the 1-2 level noise
and the dot's phase, for one frame.

**The noise is in the EXE's texture itself [C by dump]:** the pre/post pair of pulse 8 (the EXE's texture and the server's,
read from the GPU, no UI in between) gives 81.57 % equal and 99.83 % within 2, the same numbers as the back-buffer panels
of the same state (6.4: 81.57 % / 99.83 %). The presentation adds nothing; the EXE's own render differs from the CPU raster
by +-1 level near the rounding boundary (6.3's distribution): the GPU's filtering and sRGB arithmetic [I for which unit
step]. A CPU raster cannot copy it without the vendor's exact texture-unit arithmetic; not fixed (not cheap).

### 6.6 What is left, for the owner's default decision (2026-12-02 22:0x)

- **The 144 Hz pulse launch** (item 5's "at 144 Hz"): not run; MC-B #28283 put it in a window after hotfix 5148's tier
  (`bash server/evidence/5207/run_5207_pulse.sh c5h-55-c 144 4` after `run_5207.sh c5h-55-c prep` and `swap`, then
  `pulse_cmp.py C:/c5-64bit-work/5207/pulse-144`, `run_5207.sh c5h-55-c restore`). At the harness cap it showed what a
  pulse frame holds (6.5); 144 Hz shortens the frame to 6.9 ms and changes nothing in the copy logic [C by reading].
- **The held hand-off** (`server/evidence/5207/host-5207.patch`, srv_render_host.cpp): without it on main the ice is not
  drawn and the rivers stay the stand-in.
- The lake wedge of 6.4 (92 texels on the early save; N > 2 curve points or the river mouth [I]); single texels along
  coasts and borders on the late save (325 beyond 8 outside the frame and dots); the 1-2 level noise (6.3, 6.5: the
  GPU's arithmetic, not fixable cheaply on the CPU).
- The white dot's removal on deselection (2.5's removal sender [I]): the pass keeps the dot until the next select or a load.
- Measured: arm 1 against arm 0 on two saves: 81.57 % / 81.86 % equal, 99.83 % / 99.26 % within 2 levels; the gaps 4.2
  named are closed. Pixel-faithful is not reached (the noise alone keeps about 18 % of the texels 1 level off).

### 6.7 Commands (2026-12-02)

| what | command | result |
|---|---|---|
| c5r::minimap unit tests (and under ASan) | runbook 1.6b (`render/build.py --build-dir C:/c5-64bit-work/<t>/rb --test -R c5r_minimap`; `--asan`) | `100% tests passed`, `render/build.py: tests passed, 0 skipped` |
| the scene-bundle member and the mesh conversions | runbook 1.6b's last line | `RESULT: 95 passed, 0 failed, 0 skipped` (89 + the drawn width's six) |
| step A with the River mesh | `python -I render/tests/minimap/mkstate.py --out <states> --bundle <huge bundle> --stock2 ... --shots0552 ...` (`--no-rivers`: file form 1), then `c5r_minimap_compare.exe <states>` | 6.2's table |
| the Minimap textures for a study (scratch only) | `C5R_GAME_DIR=<install> c5r_minimap_compare.exe --dump-textures <scratch>` | formats and mips printed (6.3) |
| the fog noise study | `python -I server/evidence/5207/noise_fog.py --tex <scratch> --state <states>/small_revealed` | 6.3's tables |
| the live builds | `bash server/evidence/5207/build_5207.sh all` (harness native, server + proxy against take 5087's d351d20b3 copies, shell) | about 6 min |
| the live rows | `run_5207.sh INSTANCE prep`, `run_5207.sh INSTANCE 0`, `... 1`, `cmp_5207.sh`, `run_5207_pulse.sh INSTANCE FPS K`, `pulse_cmp.py <dumps>`, `run_5207.sh INSTANCE restore`; a rebuilt server swapped in by `swap_5207.sh INSTANCE` | 6.4, 6.5 |

**Builders of the changed shared sources (2026-12-02 22:01-22:3x, branch state without the held host patch):** `C5_ALLB_OWNER=impl-5207
C5_5203_W=C:/c5-64bit-work/5207/allb C5_5203_R=<server build>/render C5_5203_SRV=<server build> GAME=<install> C5R_EXE=<exe>
bash server/evidence/5203/allb_5203.sh 1`: `PHASE 1 OK` (render tests, farm fields, forest, fow, overlay scene, scene
shadow, unit shadow, units, units extras, unitfeed, sceneshot, the scene-bundle suite: bundle_format 1337, minimap_inputs
95, recorder 276, sceneshot 374, sources 24, all passed); `srv_remote_objects.cpp` is compiled only by build_server
(`compiled_by.py`; built OK in 225 s); the shell build and `shell/tests/test_minimap_copy.py` `6 passed`,
`minimap_copy_host: OK 144 checks`; `server/tests/render/test_render_host.py` (C5_RENDER_TEST_BUILD = the phase's rtests) `174 passed in 284.68s`; `server/tests/feed/test_consumers.py` `20 passed`; `proxy/tools/test_policy_table.py
--src <d351d20b3 copy>` `13/13 passed` (the consumer column of both models applied by `apply_consumers.py`).

## 7. InGame Editor+'s "Glance at map" leaves the server's minimap unrevealed (ticket 5472, 2026-12-10)

The owner's play report (2026-12-10 23:5x EST): "when using IGE, glance at map doesn't reveal the minimap". Read by
impl-5472 (account B) 2026-12-10 23:20-23:40 EST, while the owner played: reading only, no game, no build.

### 7.1 What IGE+ does [C, IGE+'s public source]

Source: InGame Editor+ from its own public repository (`n-core/InGame-Editor-Plus`, GPL v3, commit cd00ebeff of
2023-06-02), cloned read-only into `C:/c5-64bit-work/5472/ige-src/` (not committed, nothing of IGE in the repository).
Whether this is byte-equal to the owner's installed IGE+ is not checked (the owner's MODS folder is not read, D380).

- "Glance at map." is the IGE window's top-bar button `RevealMapButton` (`IGE_Window.xml` line 63, tooltip
  `TXT_KEY_IGE_GLANCE_AT_MAP_BUTTON_HELP`: "This will let you see the whole map but won't trigger diplomatic contacts and
  such. The fog will be restored after you close IGE."). Its click (`IGE_Window.lua` 623-627) toggles `IGE.revealMap` and
  raises `LuaEvents.IGE_ToggleRevealMap`.
- `IGE_Controller_Fog.lua` `Update` (38-49) then calls `HideFog` (27-35): `FOW_SetAll(0)`, `Game.UpdateFOW(true)`,
  `UI.RequestMinimapBroadcast()`. So **Glance at map is exactly the path 0865 called IGE's "Reveal map"**
  (`fog-of-war.md` 13.1; its `server/evidence/0865/ige_reveal.lua` is this function). Closing IGE (`IGE_Closing`,
  `IGE_Show_Fail`) or taking another player's seat calls `RestoreFog` (9-24): `FOW_SetAll(1)`, `Plot:UpdateFog()` on every
  plot, `Game.UpdateFOW(true)`, `UI.RequestMinimapBroadcast()` (0865's "Cover map").
- The DLL's reveal state is not changed by either (13.1). The players panel's own "Reveal map" (`IGE_PlayersPanel.lua`
  422, `IGE_ForceRevealMap(true, true)`) is a different path: `SetRevealed` and `ChangeVisibilityCount` on every plot,
  then `UpdateFog`: DLL events, which the server's minimap follows already.
- IGE's window has a minimap of its own (`BulkUI/IGE_MiniMap.lua`): a control that shows the EXE's minimap texture by
  the handle of `MinimapTextureBroadcastEvent` (it calls `UI:RequestMinimapBroadcast()` when IGE opens). It is the same
  texture as the main panel's, so it shows whatever the compositor copied into it.

### 7.2 The owner's run [L, the owner's own VP64 log, read-only, D380]

Run folder `Logs/VP64/run/20261210-231617-2920-1` (EXE build 26577625, a 140 x 88 map): `vpproxy.log`
`options: [Renderer] ServerMinimap = 1 (from the file)` (the option's default is 0), `FixMinimapUnexplored = 1
(default)`, `minimap route (a) ... LIVE`.

| vpproxy.log / render.log | what |
|---|---|
| 303.229 `ui bridge: HexFOWStateChanged whole-map call 3: hex a table, fowType number 2` | the Glance (`FOW_SetAll(0)` arrives as fowType 2, visible) |
| render.log 23:21:21.093 `fog: an EXE-side whole-map fog event (fowType 2, visible; record 3, ticket 0865)` | the server's world fog takes 0865's override: the world is revealed |
| 304.459 / 304.573 `minimap route (a) ... box 0,0..139,87 slot 0, box gen 6` then `LIVE` | the EXE's minimap handler set its box to the whole map (6.6 of observer-switch-minimap.md, "every plot"); route (a) pulsed once and stayed LIVE: **the panel shows the server's minimap** |
| render.log 23:24:35.894 `fog: the EXE-side whole-map fog state ends (every plot had a per-plot event after it ...)` and 500.023 `minimap fog: slot 0: 12282 cell(s) marked unexplored ...; box first 124,41 low 124,37 high 129,46` | IGE closed: RestoreFog; the world's fog and the EXE's cells are back to the DLL's state (0727's fix) |

**The few revealed frames the owner saw, and what paints over them** (the owner's detail, MC #39786: "Glance at map DOES
reveal the minimap for one or a few frames, then it is blanked out again"). Frame order [L: the log's times; C: route (a),
4.3]: (1) the Glance's whole-map event reaches the EXE's minimap handler, which marks every cell explored and sets its box
to the whole map; (2) the proxy's box reader sees the new box (gen 6) and route (a) sets the Minimap view bit back
(304.459 `not live: the Minimap view bit kept, the EXE draws its own minimap`): the EXE draws its OWN minimap, revealed;
(3) 114 ms later (304.573, about 7 frames at 60 Hz) route (a) is LIVE again: the bit is cleared and the compositor copies
the server's newest picture of box gen 6 over the EXE's texture at the next Present: the server's picture, drawn from the
DLL's fog bits, blanks the unexplored plots. 0727's re-marking is not involved: its only line of the run is at IGE's close
(500.023). The same short "not live" window shows at every box change of the run (253.110 to 253.173, 63 ms).

### 7.3 Root cause [C, srv_minimap.cpp and srv_fow_scene.cpp at main 1a2f1fccc; L for the owner's options]

Ours, not stock's. With `ServerMinimap = 1` the minimap picture is the server's (`MinimapPass::tick`), and its plots come
only from the DLL's table: `SrvFeed::CopyPlots` -> `MinimapFillPlots`, explored = `PlotRecord::fow` bit 0. 0865's EXE-side
whole-map override (kinds 9 and 10 of the Lua bridge) lives only in `FowScene` (`m_over`, `m_overState`, applied in
`readTable`), which the minimap pass never reads. So after the Glance the server's minimap keeps the DLL's fog while its
box (the EXE's, read by the proxy) grows to the whole map: the panel zooms out to the whole map and shows the fog
parchment over everything the player has not explored. With `ServerMinimap = 0` (the default) the panel is the EXE's own
minimap, whose fog handler marks every cell explored on the whole-map event: as stock (0865, `fog-of-war.md` 13.1 [L]).
The click mapping is not affected (the EXE's box, route (a)).

### 7.4 The stock reference [C, observer-switch-minimap.md 6.6; L for 0865's stock arm]

The EXE's minimap handler: a whole-map event with an explored state (fowType 1 or 2) clears every cell's unexplored bit
and sets the box to the whole map; an unexplored state (fowType 0, IGE's RestoreFog `FOW_SetAll(1)`, a load's own reset)
changes no cell and no box. A per-plot event in an explored state clears that one cell. So stock's minimap after the Glance
shows the whole map, and after RestoreFog keeps showing it (the stock bug that 0727's fix corrects from the DLL's
`GameplayFOWChanged(unexplored)` calls, which RestoreFog's `UpdateFog` makes for every unrevealed plot).

### 7.5 Fix route proposed (PLAN to the MC, 2026-12-10; no code before its OK)

The server's minimap takes the fog scene's override, explored states only:
- `MinimapFillPlots` gains an optional override view (a per-plot "takes the override" mask and whether the override's
  state is explored); a plot under an explored override (fowType 1 or 2) is drawn explored, every other plot as today. An
  unexplored override (fowType 0) is not taken, as the EXE's handler ignores it; RestoreFog's plots leave the minimap by
  the DLL's per-plot events, as today.
- `FowScene` gets a read-only accessor of `m_over` and `m_overState` (with the table's size); `MinimapPass::tick` takes it
  from the render host (`srv_render_host.cpp` `TakeInputs`: `h.minimap.tick(..., &h.scene.fow())`), used only when the
  fog's table size equals the minimap's plot table. The fog is drained before the minimap in `DrainFeed`, so both see the
  same batch.
- No option (D255: it restores stock parity, no extra cost); no new record kind, no proxy change, no C5MM format change
  (the override is applied before the inputs, so `minimap.c5mm` records what was drawn).
- Tests first: a `MinimapFillPlots` unit case (no override, an explored override, an unexplored override, a plot released
  by its per-plot event, a table of another size) that fails on main, and a render-host case that feeds a kind-9 record
  and checks the published picture's explored count.
- Live: stock (patch removed) against the fixed build on a VP 5.5.1 test copy with IGE+, ServerMinimap = 1 and 0, the
  Glance, IGE closed, and 0865's Reveal / Cover map as controls.

The MC accepted the plan as written (#39799, 2026-12-10 23:4x EST).

### 7.6 The fix as built (ticket 5472, branch `task-5472-ige-glance-minimap`) [C code; tests 7.7]

- `srv_minimap.h`: `struct MinimapFogOverride { const uint8_t* plots; uint32_t width, height; bool explored; }`;
  `MinimapFillPlots(t, w, h, in, over = nullptr)` sets `kExplored` on a plot when its DLL fow bit 0 is set **or** the
  override is explored, of the table's size (w x h) and holds the plot; `MinimapPass::tick(dev, ctx, hdr, fog = nullptr)`.
- `srv_fow_scene.h`: `exeOverrideMask()` (the per-plot `m_over`) and `exeOverrideState()` (`m_overState`), read-only.
- `srv_render_host.cpp` `TakeInputs`: while the minimap is on and the fog's override is on with a mask of the table's
  size, the view goes to `tick` (explored = the override's state is not Unexplored). The fog drains each batch before the
  minimap (`DrainFeed`), and `tick` runs after the drain, so the minimap's fill and the world's fog see the same records.
- render.log: `minimap: the fog's EXE-side whole-map override (ticket 5472): taken | unexplored: not taken | of another
  table size: not taken | none: the DLL's fog only (fog table WxH, plots WxH)` at each change, at most 40.
- Unchanged: no option (D255: stock parity, no extra cost), no proxy or record-kind change, C5MM unchanged (the override
  is in the plots' flags, so `minimap.c5mm` records what was drawn), the EXE's box and route (a) as before.
- **Tests** (`server/tests/render/scenebundle/minimap_inputs_test.cpp` `TestFogOverride`, 2026-12-10, workstation, a plain
  GAP below normal with ninja at 2 jobs while the owner played, MC #39805) [L]: RED at the failing-first stage 83efb5e34
  (the argument not taken): `RESULT: 100 passed, 2 failed` (`the Glance: 5 of 24 explored`, `released plots: 5 explored
  (want 22)`); the cases that must not change (no override, an unexplored override, another size, a null mask) passed
  there too; GREEN with the fix (c73f14982 and later): `RESULT: 102 passed, 0 failed, 0 skipped` (23:55 EST; the common
  objects, srv_render_host.cpp among them, compile with clang-cl /WX). Command: `C:/c5-64bit-work/5472/sb.sh <tree> <out> [--c5render <out>/c5render]` = runbook 1.6b's last line
  with `CMAKE_BUILD_PARALLEL_LEVEL=2`, `C5R_GAME_DIR`, `C5R_EXE`, `C5_SCENE_LIBRARY` set, under `cmd.exe /c "start /b
  /belownormal /wait ..."`. A `git archive` tree for the RED stage needs `exebuild/`, `proxy/`, `ipc/` and the top
  `CMakeLists.txt` beside server, shell, render, models, options, tools, perf, deps (two failed starts without them).
- **The builders of the changed shared sources and the render-host suite** [L, 2026-12-11 01:04-01:32 EST, plain GAP #40010,
  MC GO #40006, branch head 6990c31f3 with main merged]: `bash server/evidence/5472/allb5472.sh` (below normal, ninja 4):
  build_render_tests OK, `server/tests/render/test_render_host.py` **197 passed** (282 s), test_fow_build, farm fields,
  forest, overlay scene, scene shadow, units, units extras, unitfeed and sceneshot `--smoke` all OK (`END fails: none`);
  the fog scene cases (`server/tests/render/fow/test_fow_scene.py`, every case of test_fow_scene.exe) 3 passed (205 s).
- **The server for the live arms** [L, 2026-12-11 00:24-00:28 EST, plain GAP #39908-#39913, MC GO #39906]: VP64Server.exe of
  beta 8's cut fa640f42e (the owner's build: `build: repo fa640f42e` in the owner's run log) with the four files of the fix
  applied (`git diff fa640f42e HEAD` of them holds only this ticket's change), against the shared pin 22a12e2bc (runbook 1.1):
  `bash server/evidence/5472/buildrel5472.sh tree` then `build` (below normal, `--jobs 2`): `build_server: OK in 232 s`,
  sha256 03bfc89cb518b637..., `C:/c5-64bit-work/5472/srv-rel/bin` (swapped into an installed 0.1b8 by `drv5472.sh swap`).
- Limits [I]: a plot released by its own per-plot event during the Glance (a DLL event, e.g. a unit's sight) follows the
  DLL's table again, as the world's fog does (13.5), while the EXE's own minimap would keep it explored; a scene bundle
  whose recording starts while an override is on does not carry the override (13.5's gap), but its `minimap.c5mm` does.

### 7.7 Live arms: stock, 0.1b8 and 0.1b8 with the fix (2026-12-11 01:58-02:17 EST) [L]

Copy c5h-551-b (F:, VP 5.5.1 by the provision route, EXE 26577625, mods cp, vp, eui and InGame Editor+ v46 from its public
source cd00ebeff laid into the copy's MODS only), a new Small Continents game per arm (new games are random maps, so the
arms compare approximately, not the same view), single player, hidden through the harness; desk SLOT #40073-#40099 (MC GO
#40014, excepted by DESK HOLD #40065). Pictures: the Visual Checks feed, issue 5472 (back-buffer dumps `bb-*`, `drv5472.sh bb`).

- **IGE+ v46 does not open on VP 5.5.1** [L]: its top-bar button (and Ctrl+I) shows its own popup "IGE couldn't start":
  `IGE_API_Data.lua:1138: attempt to call field 'Improvement_AdjacentImprovementYieldChanges' (a nil value)` from
  `SetImprovementsData` / `IGE_TerrainPanel.lua: 48 (InitializeData)`. The public repository has no newer commit than
  cd00ebeff (2023-06-02). The owner's copy of IGE (not read, D380) evidently opens, so it is another version. The arms
  therefore ran IGE's own HideFog / RestoreFog code (7.1) on the main thread through the Lua channel
  (`server/evidence/5472/ige5472.lua glance | unglance`, as 0865's `reveal_main.lua`): the same three calls the button makes.
- **Stock (patch off)**: after HideFog the world is revealed and the EXE's minimap shows the whole map; after RestoreFog the
  world's fog is back and the EXE's minimap still shows the whole map (7.4's stock leak).
- **0.1b8 as released** (installer `VP64-Patch-0.1b8-for-VP5.5.1.exe`, sha256 0c155d8bd89c31c8076c..., installed over the
  VP 5.5.1 release DLL because it refuses the copy's test DLL, exit 7; `ServerMinimap = 1` added under `[Renderer]`, the
  installer writes no such line): after HideFog the fog draws every plot revealed (render.log `fog 1s: revealed=2772`,
  `an EXE-side whole-map fog event (fowType 2, visible; record 2, ticket 0865)`), the world is revealed, and the
  server-drawn minimap shows only the explored start: **the owner's bug reproduced** (feed `vc-20261211-020935-...`, fail).
- **0.1b8 with the fixed VP64Server.exe** (03bfc89cb518b637..., 7.6, swapped in by hash): after HideFog the world is
  revealed and the server-drawn minimap shows the whole map (feed `vc-20261211-021443-...`, pass); render.log at the same
  millisecond as the fog's override line: `minimap: the fog's EXE-side whole-map override (ticket 5472): taken: ... (fog table
  66x42, plots 66x42)`. After RestoreFog: `unexplored: not taken`, then `none: the DLL's fog only` when the DLL's per-plot
  events end the override (300 ms later); the minimap shows the explored plots again, as the world's fog does. Stock's EXE
  minimap keeps the whole map there; the server's does not copy that leak (FixMinimapUnexplored's intent, 0727).
- Not run: the fixed server with `ServerMinimap = 0` (the server minimap is off there, the EXE draws its own, and the fix
  touches only `MinimapPass::tick`); IGE's own window and button (it does not open on 5.5.1, above).
- Copy restored [L]: server.exe back by hash, options back by hash, patch removed (the tree differs from the pre-install
  tree only in Logs and cache), the copy's DLL back by hash (5b1316123998322d), IGE+ removed, config.ini and
  GraphicsSettingsDX11.ini by hash; the arms' autosaves (ModdedSaves/single/auto) stay on the copy.
- Camera note [L]: the 0.1b8 arm's first view after the new game sat at the map's north edge (polar ice and the off-map
  cloud), which made the world look fogged after the Glance; `ige5472.lua look` (UI.LookAt the first unit) gives a view of
  the revealed land. PrintWindow gave interface-less frames for two of the shots; the back-buffer dump has none of that.

## 8. Which points a boundary edge takes: the shoreline, the quarter points, the plain hexes outside (ticket 5946, 2026-12-22)

Read on build 4390913 (ImageBase 0x400000) and tested on recorded pictures by impl-5922 / impl-5946. This section replaces
2.4 step 1 where it says that every edge gives its quarter points, and 2.4's table where it lets the fog list's cells
outside the map have edge bits. Build 26577625 was not read. The mend is in `c5r::minimap` and the server since this ticket (8.4), proven offline and in one live run (8.6).

### 8.1 The rule, edge by edge

A hex of a list asks for two points for each of its boundary edges and for each neighbour edge of the chain (2.4 steps 1
and 2). Each edge picks its source on its own, so one chain may mix both sources.

| list | edge | source | confidence |
|---|---|---|---|
| fog | any boundary edge between two hexes of the map | quarter points; this list never asks the edge database (0x648790) | [C, L] |
| fog | every edge of a hex outside the map | none: the hex is plain (the spare cell's edge bits stay 0) | [C, L] |
| class 0, class 1, owner | an edge with an entry in the edge database (0xBA3BC8; asked by 0x43F950 > 0x5369A0 > 0x786260) | the entry's two points | [C, L] |
| class 0, class 1, owner | an edge without an entry | quarter points (0x702220) | [C, L] |

Which edges have an entry:

| edge | entry | confidence |
|---|---|---|
| land / coast (`coastlines.cpp` line type 0), both hexes in the map | the shoreline's two points for that edge, after smoothing and jitter | [C, L] |
| the same across the seam of a wrapping map | the same: both hexes are in the map | [C]; no recording with land at the seam |
| land / ocean without a coast plot between, coast / ocean (type 1), owner borders on land or water | none | [C] |
| a map plot / a hex outside the map | none (below) | [C, L] |
| an edge with a river | the river's own jittered points (0x484BD0, called by 0x6D51D0 after the coast step). It matters to owner borders along rivers only. The order of the points was not read, and our code has no source for them: **not in 5946** | [C] that they are stored, [I] the rest |

**Why the rim keeps the quarter points [C, L].** The store function 0x5C8030 first brings the edge's own hex into the map
(0x56EDA0, modulo the MAP's width and height), steps across the edge, and drops the entry when the neighbour's row is
outside 0..H-1 (0x4BFBC0, on every map) or, on a map that does not wrap (0xD90FBC = 0), its column is outside 0..W-1
(0x4B7A00). The layout it asks (0xD91130, made by 0x535BF0) has the map's W and H, not the grid's W + 4 and H + 4 (that is
0xD911D0). So the north and south rims have no entries on any map, the west and east rims have none on a map that does not wrap.

**Order of the two points: as the quarter points, the F(e) end first, then the S(e) end [C, L].** The shoreline is walked
from the S end for a forward edge, and 0x5C0630 hands each pair on reversed. An entry is stored for a hex and its
directions 0..2; for d = 3..5 the neighbour's entry (d - 3) is read and its points are swapped. Wrong pixels on 5921's
stock pictures with F first | S first: start 319 | 388, north 403 | 559, south 397 | 556.

**Place [C].** A point is stored relative to its hex centre and added to the centre of the hex asked for at its unwrapped
column, so the copies across the seam get it too. World = (x, 0.8660 y) of the sample units. The chain, the smoothing
and the spline of 2.4 follow unchanged.

**Life [C].** The database is emptied at the start and the end of a world (0x5DACB0, called at 0x581033 and 0x7A236B) and
filled only by CreateTerrain: the lines are those of the load. A plot changed later does not move them.

### 8.2 Measured against stock's pictures (2026-12-22) [L, offline]

- **5921's stock job** (oldpc, tb1-551, 32 x 20, no wrap, map seed 5921; classes read from the pictures), panel pixels on
  which the two rules disagree, right with the shoreline | with the quarter points: start 546 | 7, north 551 | 21, south
  547 | 23. Outer fog hexes, plain | curved: 612 | 54 and 610 | 56.
- **The wrapping map** `C5H-VP8P-HUGE_0350` (128 x 80, map seed 109008130; 5202's states, real textures), texels beyond
  8 levels in `huge_load`, before | with the mend (its scratch trial, same rule): coast 162 | 101, land 66 | 63, territory 286 | 277,
  fog 29 | 1; within 8 levels 99.03 % | 99.20 %. `small_revealed` counts are unchanged. In a Python drawing the wrong
  land / water pixels away from fog, ice, sprites and frame are 204 with the map's seed and 226 to 270 (mean 248, sd 11)
  over 40 other seeds; the quarter points give 209. At 26 world units a pixel the whole-map picture hardly tells
  the two rules apart; the seed test and the coast texels do.
- **No zoomed stock picture of a wrapping map** with known plots and seed was found. The live run brings the first.

### 8.3 The cases

`render/tests/minimap/coast_test.cpp` with `coast_cases.inl`, made by `server/evidence/5946/cases5946.py` (numbers only).
Pixels right of those listed:

| case | expected from | main 0de2b6899 | the mend | wanted |
|---|---|---|---|---|
| flat-start / north / south | stock's picture | 12 of 553, 61 of 572, 63 of 570 | 553, 571, 569 | 535, 540, 536 |
| fog-north / south | stock's picture | 63 of 666, 65 of 666 | 627, 627 | 599, 597 |
| huge-coast (box 98,24..112,33) | the shoreline, drawn by the script | 0 of 785 | 785 | 770 |
| seam (5921's map taken as wrapping, box -5,4..5,11) | the shoreline, drawn by the script | 0 of 189 | 189 | 186 |

The server's own way from the feed's records and the EXE's grid block gives the same counts
(`server/tests/render/scenebundle/minimap_shoreline_test.cpp`). `coast_test.cpp` also checks that every land / coast edge inside
each of the three maps has an entry and no other edge has one, and the refusals of 8.5.

### 8.4 The mend (built 2026-12-22) [C code, L offline]

- `liveterrain::coastEdgePoints(frame, plotFlags, seed, out)` (coastlines.cpp): the walk and the jitter of `coastPolylines`,
  given per type-0 edge {x, y, d 0..2, two points}. The other callers of the walk do not pay for it (asked for by a flag).
- `minimap::Inputs::shoreline`: `ShoreEdge` {plot, d, two points in world units from the plot's centre}, 24 bytes; 1,545 edges on
  the huge map = 37 KB. Compared by `meshKey` like the meshes, so no byte is added to the three keys `update()` encodes each tick.
- C5MM: version 3 (u32 count, 24 bytes an edge, after version 2's river block), written only when a shoreline is given. Files
  without one stay version 2 byte for byte; readers before this ticket refuse a version 3 file (BadVersion).
- The extraction took 5.2-5.5 ms on the huge map (three runs, workstation in use), once a load, on the render thread.
- **Where the server reads the seed and the plots [C]:** from the live terrain's own journal of the load
  (`Scene::liveTerrain()->journal()`): the table, `CvPreGame::mapRandomSeed` and the grid block its producer was given when the
  field was handed over (`liveTerrainStep`, step 2). There is no second read, so the two cannot part. Thread: the render
  thread, for the terrain's write and the minimap's read. Complete when the journal is open: the EXE has built the load's field,
  which it does after the DLL has read the save or made the map. The table stays the load's, as stock's database does (8.1).
- **A load in the running game, a second game (`MinimapShore`):** the feed's load begin drops the coast at once. The old journal,
  still there under the load screen, is not taken for the new game (its load number is the old one) unless its land, coast
  and ocean plots are the new table's, plot for plot: the same save loaded again. The new load's journal is always taken when it comes.
  Left open [I]: two games of the same land with another seed would show the old coast until the new
  field comes: the player would see land and sea in the right hexes with the coast line off by less than a hex, for the seconds before
  the field is there, most or all of them behind the load screen. Not seen, not tested live.
- **`ServerMinimap = 0`:** the host's call stands inside `if(h.minimap.on())`, and an off pass keeps nothing it is handed.
  Switched off in a running game, the list is freed; switched on, it is made from the load's journal.
- Everything else as main's: `server/evidence/5946/same5946.sh` draws 5202's four recorded states on origin/main's tree and on
  this one. Outside the outermost row of hexes (and, with the shoreline, outside hexes at a coast) the pictures are equal
  byte for byte, and so are the C5MM bytes and the coast and farm lines.
- Proven offline 2026-12-22 (GAP #55218 at fc50d61bc) `[L]`: c5r_minimap_test, c5r_minimap_coast_test and the coast tests of
  liveterrain and farmfields (6 of 6), minimap_inputs_test 121 and minimap_shoreline_test 20,138 checks, plain and ASan; the two
  minimap tests of c5render under ASan built by themselves against the ASan c5render.lib (runbook 1.6b says why).

### 8.5 No shoreline, or a bad one: the quarter points and one log line

| what | where it is caught | line |
|---|---|---|
| no producer in this load, no seed, seed 0, a table or grid block that does not fit | `MinimapShoreline` | `minimap: load seq N: no shoreline for the coast (why): the hex edges' quarter points are drawn (ticket 5946)`, once a load |
| no live terrain, or still the load before, after 10 s of ticks | `MinimapShore::step` | the same without the load number, once a load |
| a count over 3 a plot, a plot or direction out of range, a point not finite or over 256 units from its plot | `checkShoreline`, by the pass before each full redraw | `Minimap::shoreNote`; the server logs it once |
| a version 3 tail cut short, with a wrong count, an edge out of range or bytes after it | `decodeInputs`: `Inputs::shoreError` | `Minimap::shoreNote`, and at the end of `Minimap::statsLine`, which a replay prints |

A bad list is left out whole; the picture itself is never refused for it. With `C5_RENDER_LIVE_TERRAIN=0` or
`C5_RENDER_LIVE_LANDWATER=0` (test switches) there is no journal or no seed, so the quarter points are drawn.

### 8.6 The live run on a map that wraps (2026-12-22) [L]

Lakes at duel size, 24 x 16, seed 5946, five land / water edges across the seam; oldpc, VP 5.5.1, build 4390913, stock against the build of
fc50d61bc with ServerMinimap = 1 (job 20261222-054234-45ed; numbers in `server/evidence/5946/live-20261222.txt`). The land overlaps
stock's by 1.000 (start), 1.000 (seam) and 0.999 (every plot revealed), scale 1.00, shift 0, 0 px; 2, 1 and 13 pixels of the panel's
60,800 differ by more than 24 levels. The server named 199 edges with the map's seed; no refusal. **By the rule written before the run the
verdict is FAIL, by one row:** the camera frame in the view with every plot revealed. The row's finder (panel5922.py) does not know a frame that passes over the panel's
sides, as it does on a map that wraps, and stock's own first and third picture fail it as well (11 px). The frame's corner and leg that lie
inside the panel agree within 0.01 px. **With the finder mended after the run** (`judge5946.py` frame_in: the line and its legs followed round the panel's
sides) the row passes: 0.01, 0.01 and 0.05 px in the three views, limit 1 px. Before it read our arm it was proven on drawn frames (a move of
1, 4 or 6 px fails, wrapped or not) and on stock against stock (9 pairs, 0.00 px). Not measured live: the quarter points on this map, a load in a running game.
