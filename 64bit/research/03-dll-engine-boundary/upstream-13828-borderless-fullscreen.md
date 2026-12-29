# Upstream #13828 (borderless fullscreen in the modpack) against VP64

Ticket 5400 (p4, account A, impl-5400), 2026-12-10. A compatibility check, not a take: #13828 changes stock behaviour
(D255), so VP64 does not take it ahead of upstream; it reaches players with a VP release, and VP64 must be ready then.
The Wine half of the same commit is ticket 5397's ([upstream-dll-takes.md](upstream-dll-takes.md) section 20).

**Verdict, 2026-12-10:** the product (proxy, compositor, server) needs **no change** for #13828: read, then checked
live with the 0.1b8 release, the PR's Lua and a stand-in of its window watcher (section 5: borderless at the start,
unticked, a resolution change, ticked again, minimise and restore all right, one missed insertion per resolution
change, clicks exact) [L for the stand-in; the real DLL in the server is not run]. Two weaknesses of the DLL part matter more under VP64 than in the 32-bit game
and are drafted for upstream in section 6: the game window is found by class alone (with several games on one desktop a
server can restyle **another game's** window), and the comparison of the settings' size with the monitor's assumes both
processes see the same DPI scaling. Our **test harness** is affected when a pin moves to a VP release with #13828: every
workstation instance is set to "windowed at the monitor's size", which #13828 reads as "Fullscreen ticked" (section 4).

## 1. The pull request

[C, `gh api` and `gh pr diff`, 2026-12-10 18:2x EST] VoxPopuliTeam/Vox-Populi #13828 by Alpakinator (trusted list, D358),
"Borderless fullscreen in the modpack, and fix clicks above the cursor on Linux", OPEN, not merged, one commit
**`221df818e`** (the ticket's text named `81bb43e18`, an earlier head), base upstream master `b9853a10c`, 8 files,
+2129 / -2. One review comment (azum4roll): the EUI (`UI_bc1`) changes may not be needed, "they aren't even loaded by
the game"; no answer yet.

| File | Change |
|---|---|
| `CvGameCoreDLL_Expansion2/CvGlobals.cpp` | +286: `StartWindowWatch()` in `CvGlobals::init`, `StopWindowWatch()` in `uninit`; one thread for borderless and the Wine rule |
| `VPUI/FrontEnd/BorderlessFullscreen.lua` | new, 168 lines: all the Lua logic |
| `VPUI/FrontEnd/FrontEnd.lua`, `UI_bc1/FrontEnd/FrontEnd.lua` | +7 each: `include("BorderlessFullscreen")`, `BorderlessFullscreen.CheckAtStart()` |
| `UI_bc1/Options/OptionsMenu.lua` | +13 / -2: calls into it (Fullscreen check box, countdown, update function) |
| `VPUI/Options/OptionsMenu.lua` | new, 1619 lines: the game's Options screen with the same calls |
| `VPUI/VPUI_Options.Civ5Pkg` | new: loads `VPUI/Options` at priority 240 (EUI's 250 wins when EUI is there) |
| `.luacheckrc` | the global `BorderlessFullscreen` |

**The DLL part, borderless half** [C, reading `221df818e`]. On only when the DLL's own path holds `\assets\dlc\`
(lower-cased; the modpack form). The thread waits on `FindFirstChangeNotificationW(<My Games folder>, FALSE,
FILE_NOTIFY_CHANGE_LAST_WRITE)` (non-recursive) and, under Wine only, on two desktop-wide WinEvent hooks; 500 ms after
a wake (and once 500 ms after the start) it checks once:
- `FindWindowA("WinClass_FXS", NULL)`; skipped when not visible or iconic. Reads `GraphicsSettingsDX11.ini`
  (`GraphicsSettingsDX9.ini` only when the process is `CivilizationV.exe`) `[UserSettings] FullScreen`, `WindowResX`,
  `WindowResY`; "borderless" = `FullScreen = 0` and the window size equal to the monitor's (`MonitorFromWindow`
  NEAREST, `rcMonitor`).
- A window with a caption and the settings say borderless: `SetWindowLongA(GWL_STYLE)` without caption, thick frame
  and maximize box, plus `WS_POPUP`; `SetWindowLongA(GWL_EXSTYLE)` without the edge bits; `SetWindowPos` onto
  `rcMonitor` with `SWP_NOZORDER | SWP_NOOWNERZORDER | SWP_NOACTIVATE | SWP_ASYNCWINDOWPOS | SWP_FRAMECHANGED`.
- A `WS_POPUP` window and the settings say a smaller window: the caption back and the window centred in `rcWork` at
  the settings' size, same flags.
- Logs each action with `OutputDebugStringA` ("Game window at (l,t)-(r,b) made borderless on its monitor").

**The Lua part** [C, reading]. Available only when `GameInfo.CustomModOptions` exists and the Community Patch is not an
activated mod (the modpack form). "Fullscreen ticked" = `SetFullscreen_Cached(false)` plus the window resolution =
`OptionsManager.GetMaxResolution()`; the exclusive fullscreen is no longer offered and a player on it is moved off it at
the first main menu (left first, then borderless at the screen's own size). After the start or an Apply,
`BorderlessFullscreen.Step` checks 1 s later and then every 2 s and calls `OptionsManager.CommitResolutionOptions()`
**at most four times** while the drawn size (`UIManager:GetScreenSizeVal()`) is not the expected one. Unticked: the
largest listed window size that leaves 120 px for the taskbar, else three quarters of the screen.

The author's table (in the PR text, not re-measured): VP64 (Release-5.5 pin) + #13828 on Linux, Proton 11, all pass;
VP64 + "an earlier version of this" on Windows 11 at 100 % and 125 % scaling, all pass; 32-bit + #13828 on Windows 11 at
1920x1080 and 954x1040, the DLL acting 0.3-0.6 s after the settings are written [I for us].

## 2. Where it runs under VP64, and what it meets there

### 2.1 The watcher is in the server, and the modpack test is right there

[C by reading] The DLL runs in the x64 server, a child process of the EXE (the proxy starts it with `CreateProcessA`;
`server/src/srv_guard.cpp` header). In the modpack form the server loads
`<game>\Assets\DLC\VP_MODPACK\Mods\(1) Community Patch\VP64\CvGameCore_Expansion2_x64.dll` (server.cfg `dll=`,
[installer-notes.md](../06-tooling-and-workflows/installer-notes.md) 14.12 [L 2026-11-17]); its path holds
`\assets\dlc\`, so the borderless half is **on** in the server. In the MODS form the x64 DLL is under
`My Games\...\MODS\...\VP64\`: off, which matches the Lua's `IsAvailable()` (false when the Community Patch is an
activated mod). With the patch off (`mode=off`), the proxy loads `CvGameCore_Expansion2_x86.dll` from the same
`(1) Community Patch` folder (`proxy/src/proxy_rt_logic.h`): the stock 32-bit behaviour, as upstream intends.
`GetModuleFileNameW(NULL)` in the server is `VP64Server.exe`, not `CivilizationV.exe`, so it reads
`GraphicsSettingsDX11.ini`: right, the shell is the DX11 EXE.

### 2.2 The settings path

[C by reading] `GetUserConfigIniPath` takes `gDLL->GetCacheFolderPath()` first; under VP64 that call crosses to the EXE
and names the EXE's own `My Games` folder ([proxy-design.md](proxy-design.md) 11.2, [server-host.md](server-host.md));
`ReadCrashOptOuts` already uses the same path at the same point of `init` (5397's reading). So the server watches the
right folder, also on a test instance with its own Documents. The watch is not recursive: VP64 writes into that folder
only `VP64Options.ini` (installer, helper) and its logs under `Logs\VP64\` (a subfolder), so the patch adds no wake-ups
worth naming [I].

### 2.3 Cross-process window calls and lockstep

[I by reading; the cross-process behaviour of these calls is documented Windows behaviour] `FindWindowA`,
`GetWindowLongA`, `GetWindowRect`, `GetMonitorInfoA` and the `SWP_ASYNCWINDOWPOS` move work on another process's window
on the same desktop without waiting. **`SetWindowLongA(GWL_STYLE / GWL_EXSTYLE)` waits**: it sends
`WM_STYLECHANGING` / `WM_STYLECHANGED` to the window's thread, the EXE's main thread. The proxy's waits for the server do
not pump messages (no `MsgWaitForMultipleObjects` in `proxy/src` or `ipc/`; checked 2026-12-10), so while the EXE's
main thread waits for the server (lockstep, D242), the watch thread waits for the EXE's main thread. That is no deadlock:
the watch thread holds no lock and no other server thread waits for it. Seen live [L, section 5]: the stand-in's second
`SetWindowLongA` of a check waited about 0.85 s for the EXE's main thread during the load. One narrow risk at the end [I]:
`StopWindowWatch()` gives the thread 5 s, then closes the handle; if the server unloads the DLL while the watch thread
is still inside `SetWindowLongA` (a check that falls on the exit, while the EXE's main thread waits for the server's
`uninit`), the thread returns into unloaded code. The check runs only 500 ms after a settings write or the start, so this
needs an Apply within half a second of leaving the game. Not seen; not tested.

### 2.4 The compositor

- **The DLL's style and size change** is an outside resize: the game does not call `ResizeBuffers`, it stretches its
  frame into the new client area, and the composite is unaffected [L, 2026-11-10,
  [shared-texture-and-compositor.md](../05-graphics-composition/shared-texture-and-compositor.md) 9 "window resize from
  outside"]. No product code moves the game window or changes its style (only `shell/standin/test_host.cpp`, to its
  own window; grep of `proxy`, `shell/src`, `render`, `server`, `ipc` for `SetWindowPos`, `SetWindowLong`,
  `MoveWindow`, 2026-12-10).
- **Each Lua re-apply** is the game's own resolution change: a new swap chain on the same window, adopted at its first
  Present 35-67 ms after `CreateSwapChain`, the old server texture drawn stretched meanwhile, the server's new-size
  texture from 311-349 ms, one missed insertion per change [L, 2026-11-11, 3008,
  [hooks-overlays-and-ceg.md](../05-graphics-composition/hooks-overlays-and-ceg.md) 5]. #13828 makes up to four such
  changes, 2 s apart, after the start or after an Apply in the Options screen; seen live: two at the start, two per
  Fullscreen toggle, one per plain size change (section 5 [L]).
- The Lua runs `CommitResolutionOptions` from UI contexts' update functions, on the main thread: not the Lua-channel
  deadlock of hooks-overlays-and-ceg.md 4 (that was the DLL's channel on the game-core thread).
- #13828 removes exclusive fullscreen from the modpack form. VP64's compositor has never run exclusive fullscreen live
  (hooks-overlays-and-ceg.md 6, "Exclusive fullscreen ... not run"; the harness refuses `FullScreen = 1` on the
  workstation, ticket 0915): for modpack players the PR replaces an untested path of ours by the tested windowed one.

### 2.5 DPI scaling

[C by reading `server/build_server.py`] `VP64Server.exe` embeds a manifest with the UTF-8 code page only (ticket 0920),
no `dpiAware` / `dpiAwareness` element, and no source file calls a DPI-awareness function: the server is DPI-unaware,
like the EXE. Both then see the same virtualised coordinates at any scaling, so the size comparison holds [I]; the
author's 125 % run on VP64 agrees. **Open [I, not checked]:** the PR suggests the HIGHDPIAWARE compatibility flag for
the EXE. Whether that flag reaches the server (a compatibility layer set for the EXE's path is passed to child processes
through `__COMPAT_LAYER` in the environment, which the server inherits) was not checked. If it does not, at a scaling
other than 100 % the EXE writes physical-pixel sizes into the settings and the server measures the monitor in logical
pixels: never "borderless", and a popup window could be given a caption at the wrong size. Section 6 drafts a fix that
does not depend on it.

### 2.6 Several games on one desktop

[C by reading] `FindWindowA("WinClass_FXS", NULL)` returns the first window of that class on the desktop, whatever its
process. In the 32-bit game that is a limit for two games at once; under VP64 it also hits **our own test set-ups**: the
workstation runs up to 7 game places at once (D354) and runbook 3.20a runs two clients on one machine. With #13828 in
the pin, instance A's server, on a settings write of A, can strip the caption from instance B's window and move it to
B's monitor, while A's own window keeps its caption [I: the scenario is read from the code, not run]: A's Lua then re-applies four times without effect and gives up,
and A stays a captioned window of the monitor's size (client 6 px narrower and 29 px lower than its draw size on this
workstation, so a stretched picture). The fix belongs upstream (section 6); for our tests see section 4.

### 2.7 Lua files under VP64

[C, 2026-12-10] VP64 ships no UI Lua (no `.lua`, `.xml` or `.Civ5Pkg` of the product in the repository outside test
tools). The 5.5.1 copies on `c5h-551-mpk` (`Assets/DLC/VPUI/FrontEnd/FrontEnd.lua`, `UI_bc1/FrontEnd/FrontEnd.lua`,
`UI_bc1/Options/OptionsMenu.lua`) are, with line ends folded, the PR's pre-images (git blobs `00559c92096` twice and
`e9555821a02`), so the PR's files lay onto VP 5.5.1 unchanged. The harness patches only
`Assets/UI/FrontEnd/MainMenu.lua` and `FrontEnd.lua` (`tools/harness/frontend.py`); VPUI's and EUI's `FrontEnd.lua`
override the base one, so `CheckAtStart()` runs in harness launches too [I].

## 3. What does not change

No game state, save, network or multiplayer effect: the thread reads and writes no game object [C by reading]. No new
interface method between the EXE and the DLL; nothing for the proxy's model or the server's remote calls. The x64 DLL
already links `user32.lib`; the borderless half adds `SetWindowLongA`, `FindFirstChangeNotificationW`,
`FindNextChangeNotification`, `FindCloseChangeNotification` and `GetPrivateProfileIntW` to what 5397's x64 compile of
the Wine half already resolved (2026-12-10, exit 0, 0 new narrowing sites) [I: the full commit was not compiled here].

## 4. Our test instances when a pin carries #13828

[C, 2026-12-10] Every workstation instance read (`c5h-551-mpk`, `c5h-new-mpk`, `c5h-551-a`, `c5h-a`) has
`GraphicsSettingsDX11.ini` `FullScreen = 0`, `WindowResX = 2560`, `WindowResY = 1440`, and the primary monitor is
2560x1440 (two more monitors, 1920x1080 at x -1920 and 1080x1920 at x 2560). In the modpack form that reads as
"Fullscreen ticked". Once the pin's VP release and DLL carry #13828 (seen live with the stand-in, section 5 [L]):
- at the first main menu the PR's Lua re-applies the resolution, and **the EXE's own window-mode set moves the window
  out of civ_bg's off-screen park to (0,0) of the primary monitor**; the server then makes it borderless there. It stays
  cloaked (cloaked = 1 in every reading), so nothing showed on the owner's desktop and no focus was taken
  (`SWP_NOACTIVATE`; never foreground); but a window on a monitor renders at the monitor rate where the off-screen park
  gave about 32 fps (run-and-drive-the-game.md 3), so the frame cap matters more;
- the client area and so every picture goes from 2554x1411 to 2560x1440: pictures and references of the modpack form
  taken before and after the pin move do not compare;
- **`cli.py shot` (PrintWindow) of the borderless window gives the world without the interface every time** (6 of 6):
  a picture that must show the interface needs the composite's back-buffer dump;
- two resolution changes in the first seconds at the main menu (up to four), while `frontend.py`'s auto-load may
  already start the load (seen: they came at 19:22:04 and 19:22:07, during the load, without harm);
- with several modpack games running, section 2.6.

The mods-form instances are not affected (the borderless half is off there). Before such a pin, the instances need a
decision: keep "borderless" and re-take the references, or set a window size other than the monitor's (the MC's call; a
ticket is proposed in 5400's hand-back).

## 5. Live check

**[L, 2026-12-10 19:20-19:28 EST, `c5h-551-mpk` (modpack 5.5.1, F:, EXE 26577625), MC GO #39375, SLOT START #39392 /
END #39401; PASS in every step.]** Set-up: the **0.1b8 release installer for VP 5.5.1** laid (the player's form;
composite `07ba3837...`, proxy `38ddfd9a...`), the PR's five Lua files from `221df818e` laid into the copy's
`Assets/DLC/VPUI` and `UI_bc1` (originals kept and put back by SHA-256), a copy of `MPK55-STD-T0019` loaded, windowed
through the no-focus launcher (cloaked, frame cap). The DLL part ran as a **stand-in** (`watch5400.py`): #13828's
window block compiled unchanged into an x64 console program, run beside the game as its own DPI-unaware process (the
server's situation), with three substitutions: the window found by the game's pid instead of `FindWindowA`'s first
window (section 2.6: the real block could have restyled another game on the shared desktop), the modpack test answered
yes, the debug output to a log. Settings at the start: `FullScreen = 0`, 2560x1440 on a 2560x1440 monitor (= ticked).
Driver `tools/release/evidence/5400/drv5400.sh`; the Options steps (`opt5400.lua`) call EUI's in-game Options screen's
own functions (`OnFullscreen`, `OnApplyRes`, `OnCountdownYes`) on the main thread in the Lua state `OptionsMenu`
(context `OptionsMenu_InGame`, the PR's `BorderlessFullscreen.IsAvailable()` true).

| Step (EST) | Window (outer; client) | Drawn size | Who did what |
|---|---|---|---|
| start 19:21:06 | captioned 2560x1440 at (0,0), then parked off-screen by the launcher; client 2554x1411 | 2554x1411 | the EXE creates it; first swap chain adopted 19:22:02.698 |
| 19:22:04 (FrontEnd's `CheckAtStart`) | back at (0,0), captioned | 2554x1411 (chain #1) | the PR's Lua re-applies; the EXE's window-mode set moves the window out of the launcher's park |
| 19:22:07.666 | popup, no caption, 2560x1440; client 2560x1440 | 2560x1440 (chain #2, 19:22:07.608) | the stand-in "made borderless" (logged 19:22:08.514: its second `SetWindowLongA` waited about 0.85 s for the EXE's busy main thread, section 2.3); the Lua re-applies once more |
| untick + Yes 19:23:59 | popup 1920x1200 centred, then caption back: 1920x1200 at (320,120); client 1914x1171 | 1920x1200 (chain #3), then 1914x1171 (chain #4) | the EXE resizes the popup; the stand-in "given its title bar back" 19:24:01.604 (put it at y 96, the work area's centre; the EXE moved it back to y 120 0.5 s later); the Lua re-applies |
| "res 1600 900" + Yes 19:24:43 | captioned 1600x900 at (480,270); client 1594x871 | 1594x871 (chain #5) | the EXE alone; the stand-in does nothing |
| tick + Yes 19:25:29 | captioned 2560x1440, then popup 2560x1440 | 2554x1411 (chain #6), then 2560x1440 (chain #7) | the EXE, the stand-in "made borderless" 19:25:31.473, the Lua re-applies |
| minimise / restore 19:27:19-19:27:34 (without activation, instead of Alt+Tab) | iconic, then popup 2560x1440 again | 2560x1440 | no one re-applies; nothing needed |

- **The compositor** [L]: 7 new swap chains on the same window, each adopted at its first Present 18-47 ms after
  `CreateSwapChain`, 0 `ResizeBuffers`; **exactly one missed insertion per resolution change in game** (5 changes, 5
  stats lines with `missed_ins=1`), as 3008 measured; the server's ring answered a new size 43 ms after the chain
  (`ring sink: generation 4: 4 slots 1920x1200` 19:24:01.095). `shell_composite.log` has 2 LOUD lines, both
  `lockstep: held_skip ... fog-install` during the load, which 5455's run of the same release on the same copy without
  #13828 also has (baseline). `render.log` has 3 `LOUD: record ahead: the shadow step handed the terrain another map than
  predicted` at 19:24:01, 19:24:02 and 19:24:44, at in-game resolution changes (the shadow map is made again; the code
  drops the recorded lists and draws them inline, `server/src/render/srv_render_scene.cpp` `raCheckPrediction`): a
  property of any in-game resolution change, not of #13828; #13828 makes two changes per Fullscreen toggle where stock
  made one. The other render LOUD lines are the known `models: ... drawn tap` class (0789 R3). No FALLBACK, no box, no
  crash, a safe stop; `Lua.log` has no runtime error.
- **Clicks** [L]: in borderless, `cli.py move` to 0.25/0.75, 0.5/0.5 and 0.9/0.1 of the client gave
  `UIManager:GetMousePos()` 640,1080 / 1280,720 / 2304,144 of a 2560x1440 draw: exact.
- **Pictures** [L]: the composite's back-buffer dumps (`shell_composite.shot`) of the borderless window show the
  interface and the server's world at 2560x1440 (Visual Checks `vc-20261210-192712-workstation-f6bf`,
  `vc-20261210-192756-workstation-b477`); the captioned windows' PrintWindow pictures also show both. **PrintWindow of
  the borderless popup gave the world WITHOUT the interface 6 times in 6** (the 0401 artifact, here every time): pictures
  of a borderless instance must come from the back-buffer dump.
- **Not verified**: the real DLL in the server (the stand-in replaces it; the server's timing of `CvGlobals::init`
  against the front end, the `GetCacheFolderPath` path and the `\assets\dlc\` test are read, not run); the old
  exclusive fullscreen moved to borderless at the first main menu (the launcher refuses `FullScreen = 1` on the
  workstation); a real Alt+Tab and the taskbar (the owner's focus); scaling other than 100 % (the workstation is at 96
  DPI; changing it is a system setting); the Wine rule; a whole turn after the steps.

## 6. Draft for upstream (for the MC; nothing posted, D344)

Two points on #13828's `CvGlobals.cpp`, both cheap:

1. **Pick the game's own window.** `FindWindowA("WinClass_FXS", NULL)` takes the first such window on the desktop. With
   two games running (two clients on one PC for a multiplayer test, or the 64-bit patch's test machines), one DLL can
   strip the title bar from the other game's window and leave its own alone. Suggested: enumerate the top-level windows
   of class `WinClass_FXS` and take the one whose process (`GetWindowThreadProcessId`) is the current process, or, in
   the 64-bit patch where the DLL runs in a child process of the game, the current process's parent (from a toolhelp
   snapshot at `StartWindowWatch`, once). The same applies to the Wine rule.
2. **Measure in the window's DPI context.** The settings' size (written by the game) is compared with the monitor's
   size measured by the DLL's thread. In the 64-bit patch that thread is in another process; if the game's process and
   the DLL's process differ in DPI awareness (for example the HIGHDPIAWARE flag set on the game EXE only), the two sizes
   are in different units at a scaling other than 100 %. Suggested: on the watch thread, before measuring,
   `SetThreadDpiAwarenessContext(GetWindowDpiAwarenessContext(hWnd))` (Windows 10 1607 and later, looked up with
   `GetProcAddress` so older systems keep the current behaviour).

Two minor ones, for the author's judgement. When the caption comes back, the DLL centres the window in the work area
(`rcWork`, y 96 on a 1440-pixel screen with a 48-pixel taskbar) and the game centres it on the monitor (y 120); seen
live, the window jumps 24 px about 0.5 s later (harmless). And `StopWindowWatch()` closes the thread handle after 5 s even if the thread is
still inside `SetWindowLongA` waiting for a busy game thread; if the DLL is then unloaded, the thread returns into
unloaded code. Waiting without a limit, or skipping the style change when `IsHungAppWindow` says the window's thread is
busy, avoids it.

## 7. PLAN: the harness and capture tools under modpack borderless (ticket 5460, 2026-12-11)

Plan only; **no code until a pin carries #13828** (the VP release with the PR, and the DLL build the instances run).
Sources: 5400's live check (section 5) and a read of the tools on `main@a0ee82dfc`, 2026-12-11 [C by reading; no game
run]. A change is needed only for **modpack-form instances whose `WindowResX/Y` equal the monitor's** (the four
workstation instances `c5h-551-mpk`, `c5h-new-mpk`, `c5h-551-a`, `c5h-a`, all 2560x1440 on the 2560x1440 primary
monitor, section 4). **Not affected:** the mods form (the borderless half is off); the HI journeys, which write
`WindowResX/Y` 1920x1080 (`tools/release/stages/hi_journey.py` `set_key`, D158) and are not "ticked" on a 2560x1440
monitor (client 1914x1051 stays); the release tiers' `liveterrain` stage, which only reports the file (`gfx_change`).
Test machines whose monitor is 1920x1080 would be "ticked" at 1920x1080: oldpc (1080p screen,
multi-client-on-one-machine.md) is affected for journeys at 1920x1080; the laptop (250 % scaling, section 2.5) is a
separate DPI question [I: monitor sizes of oldpc and the laptop not re-read].

### 7.1 Decision first (the MC's, before any code)

**Decided 2026-12-11 01:2x EST by the MC: option A** (a non-monitor window size for modpack instances, 2400x1350 by default); ticket 5481 does the work once a pin carries #13828.

Two ways to keep the workstation instances' pictures and references unchanged:
- **A (recommended): give the instances a window size other than the monitor's** (for example 2400x1350, or the
  journeys' 1920x1080). Then #13828 reads "not ticked" and only 7.2 (the shot route) matters for any window that does
  become borderless. Cost: every reference and calibration point at 2554x1411 is re-taken once (7.3), and the
  pixel-compare arms must use one size on both sides.
- **B: keep 2560x1440 "borderless"** and re-take references at 2560x1440 once; every item in 7.2-7.6 is needed.
Either way, instances must not mix: a stock or old-pin run at 2554x1411 and a new-pin run at 2560x1440 do not compare
(section 4); a comparison names the client size (D94 like with like).

### 7.2 Pictures: PrintWindow loses the interface of a borderless window

| File | Break | Change |
|---|---|---|
| `tools/harness/shot.py` `shot()` / `capture_hwnd()` (callers: `cli.py:508`, `checklist.py:444`, `humanplay/humanplay.py:114,163`, `i0b/run_1900.py:239`, `testbed/jobs/live_session.py:332`, `perf/profilekit/acceptance.py:187`) | PrintWindow of the borderless popup gave the world without the interface 6 of 6 (section 5); the `is_flat` retake does not catch it (the frame is not flat) | Add a back-buffer route to `shot()`: when the composite is active (`tools/hi/capture.py` `composite_active`), take the picture by `_dump` (trigger `shell_composite.shot`, BMP `backbuffer_*.bmp`, size check `cw*ch*4+54`) and use PrintWindow only as the fallback, recorded in the result (`"source": "backbuffer"` or `"printwindow"`). Cleanest: move `_dump`, `composite_active`, `cp_dir` from `tools/hi/capture.py` into a small module of `tools/harness/` that both import, so `tools/hi` and `shot.py` share one implementation |
| `tools/hi/capture.py` `grab()` / `_printwindow` | Uses PrintWindow "before mod activation" and on the stock route; a borderless modpack window has the glitch from the first frame | Route choice stays; when the window has no `WS_CAPTION` (`GetWindowLong` `GWL_STYLE`) and the composite is not yet active, mark the picture `source_glitch_risk`; the existing top-band retake rule catches a UI-less frame |
| `tools/harness/dialogwatch.py:854` (box pictures, `client_only=False`) | Boxes are separate captioned windows | none |
| `tools/capture/capture_job.py` (model-compare frames) | Already takes its frames by the back-buffer route (`"backbuffer"` in its pixel record, line 1577) | none for the route; size in 7.3 |

Acceptance when coded: on a borderless modpack instance 10 of 10 pictures by `cli.py shot` show the top bar; the
result carries the route.

### 7.3 Picture size 2554x1411 to 2560x1440

With B each of these needs the new size; with A they stay valid:
- `tools/hi/sweep.py:79` `CONTINUE_POINTS` = `{(2554,1411): (2216,972), (1914,1051): (1656,792)}`: add `(2560,1440)`
  after one live measurement (`click_continue` posts nothing for an unknown size, so the load screen would wait, 0916).
- `tools/hi/frontend_screen.py` `refs_for` (reference directory per `WxH` under `DEFAULT_REFS`, nearest-size transfer
  for a screen lacking one): cut the references at 2560x1440 once; the transfer rule covers the gap until then, so a
  re-take and no code change [I].
- `tools/compare/model_checks.py:266-267` `ui_extra` scales by `w/2554`, `h/1411`: correct at any size, no change.
- `tools/harness/dialogs.py:27-51` `TEMPLATE_SCALE = 1021/2554` with a +-3 % scale search: 2560 is +0.2 %, inside it;
  no change, re-check the match score once on a 2560x1440 picture.
- `tools/harness/input.py:136` (retired answer point) and `tools/capture/capture_job.py:266` (a comment): no change.
- References, ledger rows and Visual Checks pictures taken before the pin move at 2554x1411 are labelled "pre-#13828
  size" and never compared pixel for pixel with 2560x1440 (D94, D164).

### 7.4 The off-screen park (`tools/harness/guard.py`, `launch.py`, `winapi.py`)

5400 saw the EXE's own window-mode set (from the PR's Lua re-apply at the first main menu) move the window from the
park (`winapi.park`: left of every monitor) to (0,0) of the primary monitor. In `--mode cloak` (default) the window
stays DWM-cloaked, so nothing shows and no focus is taken; in `--mode offscreen` it was uncloaked on purpose and would
appear on the owner's screen (correction, MC 2026-12-17: since 5689 offscreen on the workstation stays cloaked from
creation to exit; only off the workstation is the window uncloaked, after the park; run-and-drive-the-game.md 7.2 item 5).
- `tools/harness/launch.py` `keep_parked(inst, settle_s)` re-parks only for `--settle` seconds after the launch; the
  re-apply comes at the first main menu, usually later. **Change:** `check_launchable` refuses `--mode offscreen` for a
  "ticked" modpack instance on the workstation ("use cloak"), like the `FullScreen` refusal of 0915 (3 lines, with
  tests next to the existing `check_launchable` ones). `tools/capture/capture_job.py:1870` launches `offscreen --park
  0,0` deliberately on screen (owner away): it keeps working but needs `--settle 15` so the re-applies are past
  before its first frame.
- `tools/harness/guard.py` `WindowWatch`: in cloak mode nothing changes. Add one log line (not a failure) of the main
  window's rect and style at the end of the front-end phase, so a borderless instance shows in `harness.log`.
- A window on a monitor renders at the monitor rate where the park gave about 32 fps (section 4): the frame cap
  (`tools/harness/framecap.py`, default 30) bounds it; no change, but frame-rate and timing measurements on a
  borderless instance are labelled (D94, `docs/briefs/PERFORMANCE.md`).
- The EXE's later 24 px re-centre (section 5) is harmless; no code.

### 7.5 The re-applies in the first seconds

Up to four resolution changes at the first main menu, while `frontend.py`'s auto-load may start (harmless during the
load, section 5).
- A client size read once at launch is stale after the re-apply (2554x1411 to 2560x1440). `tools/hi/capture.py:179` and
  `actions.py:177` read it per call; **audit `sess.client` caching at `tools/hi/actions.py:170`** and make it a fresh
  read within 10 s of a launch.
- Add a wait to the harness' front-end step (`tools/harness/frontend.py`): after the first main menu, wait until
  `winapi.client_size` has stayed unchanged 5 s (polled at 0.5 s) before the first pixel-coordinate click or reference
  compare.
- The compositor takes one missed insertion per change (section 5): up to four `missed_ins=1` stats lines in the first
  minute are expected; audit that `tools/harness/checklist.py`'s shell_composite.log rules do not count them as findings
  [I: not read in detail].

### 7.6 Provisioning and settings

- `tools/instances/provision.py:1578` forces `FullScreen = 0`: unchanged and correct. Since the "ticked" test is
  size-based, **add to `provision.py verify`** a warning "modpack-form instance whose window size equals the verifying
  host's primary monitor: borderless under #13828" (decision 7.1), from `GetSystemMetrics`.
- Option A: `provision.py` writes a non-monitor `WindowResX/Y` default for modpack instances (2400x1350);
  `hi_journey` already writes 1920x1080.
- The PR's Options screen writes `GraphicsSettingsDX11.ini` at each Apply; the SHA-256 backup and restore of
  `harness/backup.py`, `tools/hi/realinput.py:2142`, `tools/mp/pair/flow.py:78` and `liveterrain.py` `_graphics_back`
  already cover it: no change.

### 7.7 Several modpack games on one desktop (section 2.6)

Set-ups with two or more modpack clients (runbook 3.20a, multi-client, the 7 game places of D354) meet
`FindWindowA("WinClass_FXS")`: one server may restyle another instance's window. Until upstream takes section 6's fix
(the MC's call), run them under option A (no instance "ticked", the watcher never acts) or on a pin carrying that fix.

### 7.8 Order of work when the pin arrives (about 4 h)

1. MC decision A or B (7.1). 2. `shot.py` back-buffer route and the shared module, tests stubbing the trigger and BMP.
3. `check_launchable` refusal and `--settle` in `capture_job.py`; `provision.py verify` warning and the A default.
4. (B only) `CONTINUE_POINTS` and the references. 5. One live check on `c5h-551-mpk` with the pin's release (DESK
REQUEST and GO): borderless start, `cli.py shot` 10 of 10 with the interface, a journey to the load screen's Continue,
the window rect line. 6. Replace this section's [C] by [L] results.

### 7.9 Not verified

Nothing here was run: a read of the code on `main@a0ee82dfc` plus 5400's [L] facts. Not read in detail:
`checklist.py`'s composite-log rules (7.5), the client caching in `tools/hi/actions.py`, the monitor sizes of oldpc and
the laptop, and whether `provision.py verify` can read the monitor size on a remote host.
