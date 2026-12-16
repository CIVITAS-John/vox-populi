# Windows 11 on ARM: the installer, and what is not known (ticket 5084, fork #24, 2026-12-02)

Fork issue #24 (2026-12-01, an outside reporter, VP 5.5.0 non-EUI): "Will not launch installer." on Windows 11 on ARM.
The reporter adds that stock Civilization V and Vox Populi already run on that machine (device not named; not
verified here). There is no ARM machine in the project: nothing below has run on ARM, and nothing is claimed to work
there. Marks: `[C]` from a document, the source or a run here, `[I]` inferred, `[R]` the reporter's word.

## 1. Why the installer did not start [C]

- `tools/installer/patch64.iss` had `ArchitecturesAllowed=x64`. The installer is built with Inno Setup **6.2.2**, pinned by
  SHA-256 in `tools/installer/build_installer.py` (`ISCC_SHA256`).
- Inno Setup 6.2.2's own help (`ISetup.chm` of the installed compiler, topics `topic_setup_architecturesallowed.htm` and
  `topic_isxfunc_processorarchitecture.htm`, read 2026-12-02): the valid values are `x86`, `x64`, `arm64`, `ia64`; "if a
  user's processor architecture is not one of those specified in this directive, Setup will display an error message
  and exit"; the architecture is the **native** processor architecture (`ProcessorArchitecture`, `paARM64` on ARM64
  Windows). So `x64` alone refuses ARM64 Windows with `Default.isl`'s `OnlyOnTheseArchitectures` message ("This program
  can only be installed on versions of Windows designed for the following processor architectures: x64") before
  the first page. That matches the report `[R]`.
- **Correction to the ticket's wording:** `x64compatible` (and `x64os`) are Inno Setup **6.3** names; 6.2.2 does not
  have them. In 6.2.2 the form is `ArchitecturesAllowed=x64 arm64`. Moving to 6.3 would change the pinned compiler
  (its hash, the reproducible-build record) and was not done.

## 2. What changed (ticket 5084, 2026-12-02) [C: source; hermetic tests]

- `ArchitecturesAllowed=x64 arm64`. No `ArchitecturesInstallIn64BitMode`: the installer stays in 32-bit install mode,
  as before (the runtime check names `HKLM64` itself; nothing else depends on the mode).
- On ARM64 (Inno's `IsARM64`) a page right after the welcome, "Windows on ARM: an untested platform", says in one
  sentence what is unknown, how to report a failure (the error report's "Open folder", or `vp64helper.exe`'s
  diagnostic report, attached to an issue at the fork's issues page) and that Remove gives the game without the patch;
  Next goes on, Cancel stops before anything is changed (exit 2). The sentence:
  > The 64-bit patch was never tested on Windows on ARM: Civilization V and Vox Populi are known to run there, but
  > whether the patch's 64-bit program (run by Windows' x64 emulation) and the picture it shares with the game work on
  > this computer is not known.
- Every run on ARM64, silent or not, logs `WARNING: untested platform: Windows on ARM (ARM64). <the sentence>` followed
  by `(Silent install: going on.)` or `(The page after the welcome asks whether to go on.)`. A silent run goes on.
- x64 Windows: no page, no line; every other step unchanged.
- Test switches (test mode `/P64TEST=1` only): `/P64ARCH=arm64` fakes the native ARM64 check; `/P64ARMPAGETEST=<file>`
  writes `skip|0|1` and the page's text (`text|<line>`), at InitializeWizard, without a window.
- Tests: `tools/installer/tests/test_arm64.py` (static checks of the script; silent stub-installer runs with and without
  the fake: the line, the install going on, a refusal still refusing, the page text and its skip). Run on the
  workstation 2026-12-02 23:55-23:59 EST (stub installers built by `build_installer.py --test-build` with the pinned
  ISCC 6.2.2, so the script compiles with `x64 arm64`; hidden silent test-mode runs), each through `quietlock.py run`:
  `test_arm64.py` 11 passed, `test_ignore_running.py` 3, `tools/installer/tests/test_both_forms.py` 16,
  `tools/harness/tests/test_installer.py` 67 (the x64 paths unchanged); no skips `[C]`.
- The page-text test takes the support link from the script's `AppSupportURL=` line. Since ticket 5382 (2026-12-08)
  that line is `{#P64Issues}`, an ISPP define, so the test expands the script's string `#define`s first (ticket 5489,
  2026-12-11; before that it failed on main, expecting the literal `{#P64Issues}` on the page). `test_arm64.py`
  12 passed (one new static check: no unexpanded `{#`), workstation, 2026-12-11 `[L]`.

## 3. What else on that path assumes an x64 Windows (none of it run on ARM)

| Part | What it does | On Windows 11 on ARM |
|---|---|---|
| The installer itself | Inno Setup's 32-bit x86 setup program | runs under Windows' x86 emulation `[I]`; it reached its architecture refusal for the reporter `[R]` |
| `IsWin64` in `RuntimeState` | the runtime check reads nothing when it is False | 6.2.2's help: True on "a 64-bit version of Windows" `[C: help]`; True on ARM64 `[I]` |
| The VC++ runtime check | reads `HKLM64\SOFTWARE\Microsoft\VisualStudio\14.0\VC\Runtimes\x64` (`Installed`, `Major`, `Minor`, `Bld`); missing or old: interactive Continue/Stop, silent exit 7 | Microsoft: "The X64 Redistributable package contains both ARM64 and X64 binaries ... when the X64 Redistributable is installed on an ARM64 device" (learn.microsoft.com, *Latest supported Visual C++ Redistributable downloads*, page updated 2026-08-04, read 2026-12-02) `[C: Microsoft's page]`, so the installer's link (`vc_redist.x64.exe`) is the right download there. Whether that package writes the `Runtimes\x64` key on ARM64, and whether a 32-bit process's `HKLM64` view is the view x64-emulated programs use, are `[I]` (expected yes): if not, the check says "missing" although the runtime is present, and an interactive player can still choose Continue |
| The game (`CivilizationV_DX11.exe`, 32-bit) and VP's 32-bit DLL | run under x86 emulation | run there `[R]` |
| The proxy DLL (32-bit, inside the EXE) | hooks in the EXE, the Lua channel, starts `server.exe` and `vp64helper.exe` with `CreateProcessW` (`proxy/src/proxy_rt.cpp`, `proxy/src/proxy_session.cpp`) | x86 code hooking x86 code inside the emulated process: expected to work as on x64 `[I]`; an x86 process starting an x64 program on ARM64 is normal Windows 11 behaviour `[I]` |
| `server.exe` and the 64-bit DLL (x64) | the game state, AI and world renderer | under Windows 11's x64 emulation (Windows 10 on ARM has none) `[I]`. No AVX flags in the project's build scripts (grep of 2026-12-02 for `/arch:`, `-mavx`, `-march`: none; the DLL's flags carry `-msse3`, `proxy/gen/toolchain.py`) `[C]`, so the emulator's instruction set should suffice `[I]`. Speed under emulation is unknown |
| The shared picture | the server draws into a D3D11 texture created `SHARED_NTHANDLE \| SHARED_KEYEDMUTEX` (`server/src/render/srv_v3_sink.cpp`); the compositor in the EXE opens it; a `Local\VPShellSection` header (`research/05-graphics-composition/shared-texture-and-compositor.md`) | the least known part: a texture shared between an x64-emulated and an x86-emulated process through an ARM GPU's D3D11 driver was never tried `[I]`. The notice names it |
| `vp64helper.exe` (x86, `/MACHINE:X86`, `proxy/build_proxy.py`) | the off switch, status, reports | under x86 emulation `[I]` |
| The reports | `proxy/src/proxy_report.cpp` and `proxy/helper/vp64helper.cpp` write `processors: N (native architecture <n>)` from `GetNativeSystemInfo` | from an emulated process this value may read 9 (AMD64) or 0 (x86) instead of 12 (ARM64) `[I]`; a report from ARM may not show ARM. A later change could add `IsWow64Process2`'s native machine (not done here: outside 5084) |

## 4. If the reporter tries it

What a failure would look like and what to send is the page's second paragraph: the error report (the popup after a
failure of the 64-bit path, "Open folder": `Documents\My Games\Sid Meier's Civilization 5\VP64\reports\<time>\`) or a
diagnostic report on demand (close the game, double-click `vp64helper.exe` in Vox Populi's `(1) Community Patch`
folder, answer Yes; it writes a zip and opens Explorer on it), attached to the fork's issue. Removal: run the installer,
choose Remove. `tools/installer/README.md`, "Where players find the reports".

## 5. Fork #67: an illegal instruction in `d3d11.dll` on Windows 11 ARM in VMware (ticket 5363, 2026-12-08)

The first report from ARM (the reporter of #24, 2026-12-07 20:35 local; fork #67, opened 2026-12-08 04:38 UTC). Read
2026-12-07 23:54 to 2026-12-08 00:3x EST by impl-5363 (account B) from the VP64 report (`C:/c5-64bit-work/reports/fork-67/`,
outside git, untrusted data, D308), the product source at main 62510625f and two public Microsoft and Windows-internals
pages. No ARM machine, no game run. Marks as in section 1; `[R]` the reporter's report.

### 5.1 What the report shows [C: the report's files]

- Setup `[R]`: VP 5.5 + EUI, no other mods; 0.1b7 (repository e626876d1, DLL pin 35ed84e90, `shell_config` i3, so the
  compositor `shell_composite.dll` is in the pack); EXE build 26577625; Windows "10.0 build 26300" (an Insider build of
  Windows 11); 4 processors (the 64-bit server reads native architecture 9, AMD64: the emulated value section 3 predicted);
  8 GB; display adapter "VMware SVGA 3D" (driver 9.17.11.3, 4 MB dedicated video memory) and "Microsoft Basic Render Driver".
- Timeline of the EXE's main thread 2624, which is the proxy's boot thread (vpproxy.log, seconds since the proxy loaded):
  1.2856 the compositor loaded (16 ms); 1.2895 the proxy's white fog mask loaded `White.dds` through the EXE's own texture
  loader (an EXE call into `d3d11.dll` on the EXE's device, which returned); 1.30, 2.30, 3.30 the title keeper's
  `WM_SETTEXT` to the game window timed out (the main thread pumped no messages: it was inside the DLL's database calls);
  4.70-5.01 `CacheGameDatabaseData`, the script libraries, the Lua channel (5.0087); **5.8909 the crash**:
  `0xC000001D EXCEPTION_ILLEGAL_INSTRUCTION at d3d11.dll+0x9C3A0`, thread 2624. The 64-bit server ran on (its device on
  "VMware SVGA 3D", feature level 11_0 = `b000`, flags 0) and wrote the D119 report 6.4 s later.
- `exe-crash.txt` (ticket 5142's code-address lines): `d3d11.dll+0x9C3A0` itself sits in four stack slots (esp+0x14,
  +0x110, +0x374, +0x3E4), `d3d11.dll+0x1781AC` at esp+0x3B4, one EXE code address at esp+0x3AC and again as the return
  address of the one frame of the `ebp` chain (esp+0x6C8); nothing of the proxy or the compositor on the stack.
- The faulting offset 0x9C3A0 is 16-byte aligned: the usual start of a compiled function. A fault at a function's first
  byte, reached from the EXE, is what a corrupted entry looks like; a bug inside `d3d11.dll`'s own code would more often
  fault mid-function `[I]`.
- The report's `[system]` block says the composite's device adapter is "not known": `shell_composite.log` had no
  `host adapter '...'` line, which the compositor writes only in `AdoptTarget` (`shell/composite/shell_composite.cpp`
  5538-5559), at the first `Present` (or swap-chain creation) of the EXE after the compositor loaded. So the EXE presented
  no frame between the compositor's load and the crash `[C: the report line; the code]`. The D119 report does **not**
  attach `shell_composite.log` (its attachments list has no such file), and the proxy's copy into the run folder
  (`proxy/src/proxy_rt.cpp` 532-559, ticket 0930) runs at a fatal end or shutdown of the proxy's own, not in the
  unhandled-exception filter; the one log that names every hooked `d3d11.dll` target is therefore missing from the package.

### 5.2 The EXE's frame [C: tools/exebuild/addr_match.py; the name I]

The EXE code address of the record maps (`addr_match.py <26577625 golden EXE> <4390913 golden EXE>`, method bytes16,
confidence high, 2026-12-07 23:58 EST; the 26577625 value stays in the local scratch `C:/c5-64bit-work/5363/map.csv`, D202)
to **build 4390913 VA 0x8CFCF4**. That is 0x5C bytes before 0x8CFD50 (the shader-constant CPU block staging, `addresses.md`)
and 0xCC before 0x8CFDC0 (the per-frame staging allocator, `camera-extras.md`), in the EXE renderer's buffer and constant
layer (render batches 0x8CD490, streams 0x8CE150, vertex and index buffer creation 0x8C6140-0x8C63A0, texture creation
0x8C6450-0x8C79D0).

**The call [C: Ghidra decompile and listing of 0x8CFCA0, build 4390913, read-only on an own copy of the analysed
project, 2026-12-08 00:06 EST, under the MC's GO #35802; output in scratch only, D83].** 0x8CFCF4 is the return address
of an indirect `call` in **0x8CFCA0**, a 141-byte `__thiscall` (two stack arguments, `ret 8`; callers 0x8CFF50 and
0x8CFE60) of the EXE's DX11 constant-set code (its allocation names the source file `DX11ConstantSet.cpp`). It stores
its arguments in the object (+0x18 a flag or pointer, +0x0C and +0x10 a size), then calls **vtable slot 3 of the
EXE's own `ID3D11Device` (`[0x301057C]`, `addresses.md`): `ID3D11Device::CreateBuffer`**, with a descriptor of byte width
= the size argument, usage 2 (`D3D11_USAGE_DYNAMIC`), bind flags 4 (`D3D11_BIND_CONSTANT_BUFFER`), CPU access 0x10000
(`D3D11_CPU_ACCESS_WRITE`), misc 0, stride 0, **no initial data**, and the new `ID3D11Buffer*` written to the object's
first field; then, when the first argument is non-zero, it allocates a CPU copy of the same size (16-byte aligned) through
0x813A80 and clears a dirty byte at +0x08. So the EXE was **creating a dynamic constant buffer on its own device**, the
direct caller of `d3d11.dll` (the return address follows the `call` at once). Build 26577625's function is taken to be
the same: the bytes from the return address match uniquely [C], the whole function was not compared [I]. The first `read` of this item had been
refused at 00:05 when started without the desk's GO (entry #35787); the MC granted it at 00:05 (#35802) and it ran once.

### 5.3 What the patch changes on that call compared with stock [C: the source at 62510625f]

| Part | Stock | Under the patch (0.1b7, `shell_config` i3) | Where |
|---|---|---|---|
| The EXE's device | created by the EXE at start-up | unchanged: created before the proxy loads; the patch creates, wraps or re-flags no device of the EXE (no `D3D11CreateDevice*` hook, no creation-flag change in `proxy/src` or `shell/composite`) | grep of 2026-12-08 |
| **Code of `d3d11.dll` and `dxgi.dll`** | untouched | **the compositor writes MinHook inline hooks (a 5-byte `jmp` over the first bytes) on the implementation functions behind the swap chain, factory, device and context vtables**, found first on a dummy device of its own at load, then on the EXE's device at adoption. On by default: `mode=composite`, `hook_present` ... `hook_exec`, `hook_units` (Draw*, Create/Set VS/PS) and `hook_models` (CreateBuffer, CreateTexture2D, Map, Unmap, UpdateSubresource, CopyResource, CopySubresourceRegion) = 1 | `shell/composite/shell_composite.cpp` 4-16 (design), 4557-4608 (`HookTarget`: `MH_CreateHook` on targets in d3d11.dll/dxgi.dll only), 4611-4626 (`CommitHooks`), 6570-6618 (`DiscoverWithDummy`, `CommitHooks("dummy device")` at 6607), 6916 (at load); `shell/composite/shell_composite.ini` 17, 57-72 |
| A second device in the process | none | the compositor's dummy device and swap chain on two hidden 16x16 windows (hardware, WARP if that fails), created and released on the compositor's control thread at load | `shell_composite.cpp` 6570-6618 |
| Thread freeze | none | each `MH_ApplyQueued` suspends every thread of the process while it writes the jumps (MinHook `Freeze`) | `shell/third_party/minhook/src/hook.c` 328-348, 459 |
| Calls on the EXE's main thread | the EXE's own | the proxy calls the EXE's texture loader once at boot (white fog mask, D136; returned fine at 1.2895 s) | vpproxy.log; `proxy/src/proxy_shell.cpp` (white mask) |
| The swap chain's vtable | the EXE's | a private copy for Present/Present1/ResizeBuffers (`vtable_hook=1`, ticket 0895): dxgi, not the faulting `d3d11.dll` | `shell_composite.cpp` 200, 4808 |
| Compiler flags of the x86 parts | - | no `/arch` in `shell/build.cmd` (MSVC x86 default SSE2); the fault is in `d3d11.dll`, not in the compositor | `shell/build.cmd` 119-171 |

So the one patch-side difference that writes into `d3d11.dll`, the faulting module, is the compositor's inline hooks;
the EXE's own calls into `d3d11.dll` run through them once they are committed. **The method the EXE called,
`ID3D11Device::CreateBuffer` (5.2), is one of them**: `hook_models` (default 1) hooks `VT_Device_CreateBuffer`
(`shell_composite.cpp` 108, detour `D_CreateBuf` 4528, body `UnitFilter_CreateBuffer` in `unit_filter.cpp`), on the
implementation function the dummy device's vtable names, which is the same function as the EXE's device's when both
devices have one feature level (here 11_0 is the adapter's highest, so both should `[I]`). The timeline fits a first call: the hooks
were committed on the compositor's control thread shortly after 1.2856 s (the code's own note at `shell_composite.cpp`
6894-6895 puts discovery at "~200 ms" on x64; on the player's machine not logged in the package `[I]`), the main thread made no `d3d11.dll` call between then and the end of the database work (it pumped no
messages and presented no frame, 5.1), and the crash came 0.9 s after it returned to the EXE's loading.

### 5.4 Likely cause class [I]

Microsoft (Learn, "Hotpatch updates", updated 2026-06-02, read 2026-12-08): "CHPE (Compiled Hybrid Portable Executable) is
a type of binary that improves the performance of 32-bit (x86) applications running on Arm64 devices. CHPE binaries
include both native Arm64 and x86 code"; the CHPE OS binaries are in `%SystemRoot%\SyChpe32`, used unless an administrator
sets `HKLM\SYSTEM\CurrentControlSet\Control\Session Manager\Memory Management` `HotPatchRestrictions=1` (or the
`DisableCHPE` policy) and restarts `[C: Microsoft's page]`. A Windows-internals write-up (wbenny, "WoW64 internals",
2018) shows a CHPE function's x86-visible start as "a regular x86 function prologue, immediately followed by x86 function
epilogue and then jump somewhere", the "somewhere" being the function's ARM64 code `[C: that page]`. Whether
`d3d11.dll` is among the CHPE DLLs on build 26300 is not known here.

Ranked, with what would confirm each:

1. **The compositor's inline hook meets a CHPE `d3d11.dll` under x86 emulation (patch-side, the likely one).** MinHook
   decodes a hook target's first bytes as x86 and overwrites them with `E9 rel32`. If the vtable slot the compositor read
   points at ARM64 code (or at a stub the emulator short-cuts to its ARM64 body), the 5 bytes land in ARM64 instructions
   and the next call runs them natively: an illegal instruction at the function's first byte, reached from the EXE,
   exactly as recorded. Had the emulator run the bytes as x86, the `jmp` would have reached the compositor's detour (the
   fault would then be in the compositor or in MinHook's trampoline buffer, outside any image), so a fault at the hooked
   entry itself points at native execution `[I]`. The EXE's call was `CreateBuffer`, a hooked method (5.2, 5.3), and the
   proxy's own `CreateTexture2D` through the EXE's loader at 1.2895 s, 4 ms after the compositor loaded and so most likely
   before its hooks were committed, returned fine `[I]`. The x86 stand-in and every x64 test machine have pure-x86 `d3d11.dll`s, so no test here could
   meet it. Confirms it: a `hook ID3D11Device::CreateBuffer var N target ... (d3d11.dll+0x9C3A0) orig ...` line in the
player's `shell_composite.log` (its `orig` bytes also show whether the entry held x86 or ARM64 code)
   (`Documents\My Games\Sid Meier's Civilization 5\Logs\shell_composite*.log`); a `C:\Windows\SyChpe32\d3d11.dll` on
   that machine; the crash moving or gone with `hook_models=0` in `[composite]` of `shell_composite.ini` (CreateBuffer and
   the other model-tap methods unhooked; the city and landmark filter then off, a diagnostic only), gone with
   `mode=composite` -> `mode=off` (no hooks at all; the server's world is then not drawn), or with CHPE turned off.
2. **The x86 emulator itself meets an instruction in `d3d11.dll`'s path that it does not support (platform).** Then the
   stock game would crash on the same path; the reporter said under #24 that stock Civilization V and Vox Populi run on
   their ARM machine `[R]`, and the patch does not change the EXE's device or its calls (5.3). Confirms it: the same
   crash with the patch removed (asked in the first reply).
3. **VMware's 3D driver (platform).** The fault is in `d3d11.dll`, not in a driver module, and the x64 server's device
   on the same adapter works; a driver fault would more often show in the user-mode driver's module `[I]`. Confirms it:
   the crash with "Accelerate 3D graphics" off (Basic Render Driver) gone, with the patch on.

No K row in `known-crash-causes.md`: no cause is confirmed and no fix is known. A fix for class 1, if confirmed, is a
design decision (Architect, COMMON rule 30): for example the vtable route of ticket 0895 (private vtable copies, no write
into `d3d11.dll`) for every hook on ARM64, or the compositor's hooks skipped when `IsWow64Process2` names an ARM64 host.

### 5.5 Gaps found on the way (for the MC)

- The server's exe-crash report (D119, stage `exe-crash`) does not attach `shell_composite.log`, although it reads it for
  the adapter block; for any crash in `d3d11.dll` or `dxgi.dll` that log is the one file that names the hooked targets.
- The report's processor line reads the emulated architecture (9) on ARM64, as section 3 predicted; `IsWow64Process2`'s
  native machine would show ARM64 (0xAA64).

> *Closed 2026-12-08 by ticket 5365 (`../03-dll-engine-boundary/error-report-exe-crash.md` 11):* the server's reports
> attach `shell_composite.log.tail.txt` (the last 64 KB of the session's compositor log, scrubbed), and the processor
> line of the server's, the proxy's and the helper's reports adds the native machine from `IsWow64Process2` (e.g.
> `native machine ARM64 (0xAA64)`).

### 5.6 Draft second reply (for the MC; no internal ids, D95; the coordinator footer is the MC's, D388)

> Thank you again. We have looked deeper into the package. The crash comes right after the patch's picture layer has
> attached itself to Direct3D 11 in the game's process, at the game's first Direct3D call after that (the game was
> creating a graphics buffer, one of the calls the patch attaches to). On Windows on ARM,
> parts of Windows' own 32-bit libraries are built as "hybrid" code (x86 and ARM64 together), and our way of attaching
> may not be compatible with that; the stock game does not attach anything, which would explain why it runs and the
> patch does not. We cannot confirm it without an ARM machine, so two more things would help a lot:
>
> 1. The file(s) named `shell_composite.log` (or `shell_composite.<number>.log`) in
>    `Documents\My Games\Sid Meier's Civilization 5\Logs\`, from the session that crashed (the newest one if you have not
>    started the game with the patch since).
> 2. Whether the file `C:\Windows\SyChpe32\d3d11.dll` exists on that Windows installation.
>
> The answers to the three questions of our first reply still matter, above all whether the game runs with the patch
> removed. Until this is solved, the patch should be considered not working on Windows on ARM; the "Remove 64bit patch"
> button of the error popup gives you the normal game back.

### 5.7 The reporter's answers (2026-12-08 00:22 EST, fork #67) [R]

- "Game works fine without VP64 and only Vox Populi"; VMware's "Accelerate 3D Graphics is on". The VMware version and the Windows build were not given (the report reads 26300).
- So class 2 (the emulator meets an instruction on the stock game's own path) and class 3 (VMware's 3D driver alone) are unlikely: the stock game on the same machine, adapter and acceleration runs `[R]`. Class 1 (the compositor's inline hooks on a CHPE `d3d11.dll`) stays the lead and is still `[I]` until the reporter's `shell_composite.log` (the hook line for `d3d11.dll+0x9C3A0` and its `orig` bytes) or the `SyChpe32\d3d11.dll` check comes in (asked 2026-12-08 00:1x and again 00:4x).
