# Building the game core DLL under Wine (Linux)

The Wine build (`build_vp_clang_wine.py`) runs Windows `clang-cl` / `lld-link`
against the Windows SDK and VC9 headers and libs. On Linux this is done by
running the build script itself inside Wine, in a dedicated prefix that holds the
Windows toolchain. This file documents what the prefix must contain and how to
invoke the build.

## Why Wine at all

`lld-link` links against prebuilt VC9 (VS2008) static objects that ship in this
repo, and the DLL's embedded manifest pins
`Microsoft.VC90.CRT 9.0.21022.8 / x86`. The 32-bit MSVC import libraries and STL
headers used to satisfy them are Windows-only, so the compiler driver has to be
the Windows one (`clang-cl.exe`) with the Windows SDK on disk. Wine provides the
Win32 API they expect.

## Prefix layout

The prefix is **not** the default `~/.wine`, so every Wine invocation must set
`WINEPREFIX`. The default `z: -> /` mapping is used, so the repository keeps its
Linux path inside Wine.

Required in the prefix (paths below are Wine paths):

| Component | Path | Notes |
|---|---|---|
| Windows Python | `C:\Program Files\Python311\python.exe` | Python 3.11. Runs the build script. On `PATH`. |
| LLVM (clang-cl + lld-link) | `C:\tools\clang23\bin` | Needs both `clang-cl.exe` and `lld-link.exe`. On `PATH`. |
| Windows SDK 7.1 | `C:\Program Files\Microsoft SDKs\Windows\v7.1` | Needs `Include`, `Lib`, `Bin`. |
| Visual Studio 9.0 (VC9) | `C:\Program Files (x86)\Microsoft Visual Studio 9.0\VC` | Needs `include` and `lib`. Provides the STL headers, `msvcrt.lib` (the `MSVCR90.dll` import lib plus the DLL CRT startup objects) and the CRT static libs. |
| Git for Windows | `C:\Git\cmd\git.exe` | On `PATH`. Used to derive the version identifier. |

`PATH` is set **inside the prefix** (registry), so the build script finds
`clang-cl.exe` / `lld-link.exe` / `git.exe` without any shell setup.

`INCLUDE` and `LIB` are **not** set in the prefix: `build_vp_clang_wine.py`
exports them itself in `set_environment()`, from `SDK_VERSION` and the VC9 path.
That means the SDK version and install location in the script must match what is
installed:

```python
SDK_VERSION = '7.1'
INCLUDE_PATHS = [rf'C:\Program Files\Microsoft SDKs\Windows\v{SDK_VERSION}\Include', ...]
```

If your SDK lives under `C:\Program Files (x86)\...`, adjust accordingly.

Note that `set_environment()` builds the `INCLUDE`/`LIB` env vars from
`C:\Program Files (x86)\Microsoft SDKs\Windows\v{SDK_VERSION}`, while
`INCLUDE_PATHS` / `LIB_PATHS` use `C:\Program Files\...`. When the SDK is
installed under `Program Files`, those env vars point at a directory that does
not exist, and the build works anyway: the compiler gets its system includes
from the `/imsvc` flags built out of `INCLUDE_PATHS`, and the linker from
the `/LIBPATH:` flags built out of `LIB_PATHS`. When setting up a new prefix, it
is `INCLUDE_PATHS` / `LIB_PATHS` that must match the install.

The SDK/VC9 includes must be passed with `/imsvc`, not `-external:I`: the latter
puts VC9's `vadefs.h` ahead of clang's own `vadefs.h`, whose `va_start` override
is what keeps inlined `sprintf_s` and `CvString::format` working. Without it the
Release DLL crashes on mod load (same fix as `build_vp_clang_sdk.py`, #13562).

## In-repo prerequisites

The build links these prebuilt VC9 binaries from the repository. They are
expected to exist; the script logs `Warning: Library file "..." does not exist.`
per missing entry, and the link fails.

```text
CvWorldBuilderMap/lib/CvWorldBuilderMapWin32.obj
CvGameCoreDLLUtil/lib/CvGameCoreDLLUtilWin32.lib
CvLocalization/lib/CvLocalizationWin32.lib
CvGameDatabase/lib/CvGameDatabaseWin32.lib
FirePlace/lib/FireWorksWin32.obj
FirePlace/lib/FLuaWin32.lib
ThirdPartyLibs/Lua51/lib/lua51_Win32.lib
```

## Running the build

Replace the placeholder paths below with your checkout and your dedicated Wine
prefix. `WINEPREFIX` is required and must **not** be the default `~/.wine`. Run
from the repository root:

```bash
cd /path/to/Community-Patch-DLL
WINEPREFIX=/path/to/wine-build-vp \
  wine 'C:\Program Files\Python311\python.exe' -u build_vp_clang_wine.py --config release
```

- `-u` keeps progress visible; without it the Windows Python block-buffers
  stdout when not attached to a TTY, so a long compile looks stalled.
- Wine's own diagnostics (`winediag`, `fixme:`) are noise here:
  `2>&1 | grep -v -e winediag -e fixme`
- A from-scratch build compiles the precompiled header and all 177 translation
  units, then links. Compiles run in parallel and finish in well under a minute;
  the Release link (LTCG with `/OPT:REF /OPT:ICF`) is the slowest step. Measured:
  Release ~3 min total, Debug well under a minute. Times vary with hardware and
  load.

### Configurations

| `--config` | Preprocessor | Optimisation | Link | Output |
|---|---|---|---|---|
| `release` | `STRONG_ASSUMPTIONS NDEBUG VPRELEASE_ERRORMSG` | `/Ox /Ob2 /Zo -flto` | `/LTCG /OPT:REF /OPT:ICF /FORCE:MULTIPLE` | `clang-output/Release` |
| `debug` | `VPDEBUG` | `/Od /Oy-` | `/LTCG /FORCE:MULTIPLE` | `clang-output/Debug` |

Each configuration has its own build directory (`clang-build/<name>`), so the
precompiled header and objects are not shared between them.

## Checking the result

The DLL is a 32-bit i386 library exporting exactly one symbol:

```bash
llvm-readobj --coff-exports clang-output/Release/CvGameCore_Expansion2.dll
# Expect: Ordinal 1, Name DllGetGameContext
```

## Expected warnings

- `lld-link: warning: Cannot use debug info for '<lib>(<obj>)' [LNK4099]` —
  benign, ~25 occurrences. The prebuilt Firaxis VC9 objects reference PDBs on
  Firaxis build machines (`d:\firaxis_oldserver\...`) that do not exist here.
  Only debug info is lost, not code.
- `wine-staging ... is a testing version containing experimental patches` — Wine
  banner.
- `fixme:msvcrt:_set_abort_behavior _WRITE_CALL_REPORTFAULT unhandled` — Wine
  msvcrt stub during parallel compiles. Harmless.

## Version identifier

`commit_id.inc` is generated from git before compilation and defines
`CURRENT_GAMECORE_VERSION`, e.g.

```c
const char CURRENT_GAMECORE_VERSION[] = "Release-5.5-29-ge0be729c4 Dirty"; //autogenerated, do not commit this file
```

The build script generates this **in Python** (`update_commit_id()`), by running
`git status --untracked-files=no --porcelain`, `git rev-list --abbrev-commit -n 1 HEAD`
and `git describe --tags --long --match 'Release-*' --match 'vd-x64-*' HEAD`. It is a byte-identical port of
`update_commit_id.bat`, which stays in the repo because `VoxPopuli.vcxproj` runs
it as its MSVC pre-build step. Two cmd output quirks are mirrored in
`write_commit_id()`: the redirect writes a **CRLF** terminator, and `echo` keeps
the **space that precedes `>`**, so the line ends with a trailing space. Parity
check (from the repository root, same `WINEPREFIX` as above):

```bash
# 1. capture what the batch file produces
WINEPREFIX=/path/to/wine-build-vp wine cmd /c update_commit_id.bat && cp commit_id.inc /tmp/from_batch.inc
# 2. run the build; the Python port rewrites commit_id.inc
WINEPREFIX=/path/to/wine-build-vp \
  wine 'C:\Program Files\Python311\python.exe' -u build_vp_clang_wine.py --config debug
# 3. compare
cmp /tmp/from_batch.inc commit_id.inc
```

The script does **not** shell out to the `.bat`: Wine's `CreateProcess` resolves
a bare `lpApplicationName` through `PATH` only, not through the current
directory, so calling the batch file by name from Python fails with
`FileNotFoundError: [WinError 2]` even though the file sits next to the script
and `wine cmd /c update_commit_id.bat` runs it fine. `git` is invoked in list
form (`['git', ...]`), which resolves through `PATH` and needs no cmd.exe, so
the build has no cmd dependency at all.

## Deploying to the game

The output DLL carries an embedded manifest requesting
`Microsoft.VC90.CRT 9.0.21022.8` (`x86`, `publicKeyToken=1fc8b3b9a1e18e3b`) and
imports `MSVCR90.dll` / `MSVCP90.dll`. The prefix that runs the game must provide
that side-by-side assembly (VC 2008 redistributable) plus the game's own
`CvGameDatabaseWin32Final Release.dll`, `CvLocalizationWin32Final Release.dll`
and `lua51_Win32.dll`. The build prefix and the game's Proton prefix are
separate; the manifest is identical across all build configurations, so CRT
resolution is not a variable when comparing builds.

For crash analysis of a load-time failure, see `docs/minidumps.md`.