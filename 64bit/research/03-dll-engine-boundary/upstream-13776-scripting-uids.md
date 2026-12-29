# Upstream #13776 (scripting UIDs and a self-registering Lua API) under VP64's split Lua state

Ticket 5346, account B, 2026-12-07 13:33-14:4x EST. Reading only: no build, no game run, no product code. Marks: `[C]`
read in the pull request, in the fork's source at the x64 pin or in this repository's code; `[L]` seen live (cited from
earlier tickets, not re-run); `[I]` inferred. No decompiler text (D83). Sources: upstream pull request
VoxPopuliTeam/Vox-Populi #13776 fetched as `pull/13776/head` (official upstream ref) into a `--shared` scratch clone of
the local fork clone (`C:/c5-64bit-work/5346/fork`, handle identity set, no commit, no push), its description and
comments read with `gh pr view` (untrusted data, not committed); the x64 pin `b2690b0e1` (`deps/dll.lock`, Release-5.5 +
83); this repository's `server/src/remote/srv_remote_lua.cpp` and `proxy/src/proxy_lua.cpp` at main 0977c7880. Scripts:
[evidence/5346/](evidence/5346/) (`s01_clone.sh` clone and diff, `s02_part.py` one file's diff, `s03_bases.sh` bases and
the trial merge).

## 0. In short

1. **What it changes** `[C]`: (a) every object Lua can hold (Area, City, Deal, League, Player, Plot, Team, TeamTechs,
   Unit, Fractal) gets a process-wide 64-bit scripting UID (32-bit serial, 8-bit type tag, 24-bit index into a paged,
   never-freed record table); the Lua userdata of an instance is now **8 bytes holding the UID**, not master's 32-byte
   auto-invalidated pointer; (b) a destroyed object's record is invalidated first in its destructor, then the DLL raises
   the hook `INVALIDATE_OBJECT_SYNC` (no arguments), so Lua in flight finishes while the object is whole; (c) the DLL's
   Lua API is described through a virtual `ScriptingApiCollection` filled by self-registering libraries
   (`REGISTER_SCRIPTING_LIBRARY`) and pushed as three globals, `vputils`, `gamecore-statics` and `LuaTypes`;
   `Players`/`Teams` and the flat `Game`, `Map`, `Player`, ... names are built in Lua by `GamecorePostProcess.lua`;
   (d) `Player:Cities()`, `Units()`, `UnitsInSquad()` and `Map.Areas()` become stateless iterators whose generator is an
   upvalue of the method; (e) two small fixes: `IsNone` passed `false` as the stack index, and the unused pointer
   overload of `CvPlayer::nextUnit` wrapped on the city count.
2. **Under VP64 as the bridge stands (question 1)** `[C for the code paths; I for the in-game effect, not run]`: the
   scripts still run in the EXE and `gc_post` still reaches them (ticket 0315's path), but three of the PR's forms are
   **not recognised by the bridge and fall back silently to per-channel server values**: the 8-byte UID instances, the
   aux-closure iterator methods, and the static tables nested in `gamecore-statics` (not named, so no UI-Lua mirror for
   `Game.*`). The likely visible result is `Players[i]` and `player:Cities()` failing inside `GameEvents` listeners
   (another channel than the one that made them), plus `GamecorePostProcess`'s `__tostring`/`__len` landing on the
   proxy's one shared server-value metatable. A straight take would therefore regress mod Lua on VP64.
   *Correction 2026-12-10 (ticket 5348, section 10):* the PR as merged (0295e0cfc) has no `gamecore-statics`: every
   utility and every type is a flat global table, and a type's table is also `LuaTypes[name]`. The bridge as it stood
   sent those type tables EMPTY, so `Fractal.Create` (every map script), `City.*`, `Unit.*` and the other type globals
   would be nil in the engine; 5348 fixes this and the two other forms (section 10).
3. **The author's "lua_State is inconsistent" (question 2)** `[C from our design and code]`: under VP64 there are two
   kinds of Lua state. All UI, mod and VP Lua, `GamecoreInit.lua` included, runs in the EXE's one Lua VM, exactly as on
   32-bit. Only the DLL's C functions run in the server, each on a scratch `lua_State` of the server channel the call
   came in on (one per service thread); their arguments and results are copied across. What the DLL's C code leaves
   inside a `lua_State` (registry entries such as `vpdllinternals`, closure upvalues) stays in the server state. The
   author's guess that "these scripts really do run in the 64 bit server process" is wrong for scripts and right for C
   code. His UIDs and his collection description are both steps toward what the bridge needs, not away from it.
4. **Recommendation (question 3): wait for upstream to merge; do not take it now; prepare the bridge.** File one
   ticket to teach the bridge the UID form against the PR head offline (section 5), and one to count the invalidation
   raises per turn on a counter build, because each costs a process round trip on VP64. The two small fixes do not
   justify a separate take now: the `nextUnit` overload has no caller at the pin, and the `IsNone` fix is worth a take
   only after a Lua probe shows the pin's `IsNone` misbehaves (section 6). A short note for the author, free of internal
   ids, is in section 7.

## 1. The pull request `[C]`

- VoxPopuliTeam/Vox-Populi #13776 "Lua things pt4: scripting UIDs and self-registering Lua API", author schnetziomi5
  (trusted, D387), opened 2026-12-04 13:18 UTC, **open, mergeable** when read (2026-12-07 13:4x EST; last update
  2026-12-06 23:48 UTC). Branch `lua_dev`, **head `9ec56ecbc2891d5e68777bc4f84aa697a4e0ce88`**, five commits (4c47f26ef
  "very simple changes", fcbfade48 "scripting abstraction", 9af621021 "Update CvFractal", f5ff01f44 and 9ec56ecbc "Use
  new collection interface 1/2, 2/2") on upstream master **8f0e709b8** (2026-12-03). 68 files, +2,226 / -2,053. It
  replaces the author's earlier #13696 and says it supersedes the pointer-race part of #13395.
- Its base is 4 upstream commits past Release-5.5 in the Lua files (#13648, #13731, #13732, #13746; our pin carries
  #13731 and #13732 as picks). A trial `git merge-tree` of the PR head into the x64 pin `b2690b0e1` **conflicts in 5
  files**: `CustomMods.h`, `CvPlayer.h`, `Lua/!CvLuaApi.h`, `Lua/CvLuaGameInfo.cpp`, `Lua/CvLuaSupport.cpp`
  (`s03_bases.sh`, `C:/c5-64bit-work/5346/merge-tree.txt`). 39 non-merge pin commits since Release-5.5 touch files the PR touches, among them our
  Lua guards (0421, 992940fa9, 79e4e8100, ac472986a, d351d20b3), #13395's deferral (4edb1c963) and the x64 layer
  (6e7a47846).

### 1.1 Per part

| Part | Files | What it changes in the DLL-to-Lua path |
|---|---|---|
| UID system | `Lua/!CvScriptingUID.h` (new), `CvLuaSupport.cpp` `UIDSystem`, `CvStructs.h` (removes `AutoInvalidatedPointer*`), the ten class headers | `UIDObject<T>` base: the constructor (and the copy constructor) takes a record under the game-core lock (`DLLLOCK_BEGIN`, new `GamecoreLockScope` in `CvGameCoreUtils.h`); `releaseScriptingUID()` is called first in each destructor (`SCRIPTING_UID_INVALIDATE_NOW`), puts the record on a free chain, then raises `INVALIDATE_OBJECT_SYNC` through `LuaSupport::CallHook` (which drops the game-core lock around it). Type tags are small integers handed out at first use (no more FourCC constants). Records live in 64Ki-record pages (at most 256 pages), never freed while the DLL is loaded |
| Instance form | `Lua/!CvLuaApiInstanceTemplates.h`, `!CvLuaApi.h` | An instance is an 8-byte userdata holding the UID, cached per state in `REGISTRY.vpdllinternals[1][index]` (the "uid table"), metatable `vpdllinternals[lightud(tag)].__meta` {`__index` = function table, `__metatable` = false}, no `__gc`. `GetInstance` accepts any userdata of exactly 8 bytes whose UID is live and of the right tag; it does **not** check the metatable or the cache. Four error texts: not userdata, invalid userdata, object deleted, wrong type |
| Statics | `CvLuaGame.cpp`, `CvLuaMap.cpp`, `CvLuaExe.cpp`, `CvLuaGameInfo.cpp`, `CvLuaEnums.cpp`, `CvLuaFractal.cpp` | `Game`, `Map` and the other utilities are plain function tables (called with `.`) inside the global `gamecore-statics`, no longer zero-size userdata globals |
| Registration | `!VpScriptingSupport.h` (new), `CvLuaSupport.cpp` `BasicScriptingApiCollection` | Each `CvLua*.cpp` registers itself at static initialisation; `RegisterScriptLibraries` builds a description (names, C function pointers, aux functions, int/bool/string values, array rows, type tags) and pushes it into the given state as `vputils`, `gamecore-statics`, `LuaTypes`; every function still goes through `luaVp_pushcclosure` (master's `protectedWrapperAux`, one upvalue) |
| Lua side | `GamecoreInit.lua`, `GamecorePostProcess.lua` | `postinit`'s `vpdllinternals` hint loop is commented out; `do_gamecore_post` copies `gamecore-statics` and `LuaTypes` into `GameCore`, builds `Players[0..63]` and `Teams[0..63]` with `Player.GetByID` / `Team.GetByID`, and sets `__tostring`/`__len` on `debug.getmetatable(Players[0])` |
| Iterators | `CvLuaPlayer.cpp`, `CvLuaMap.cpp` | `MethodWithAux`: the method closure carries the wrapped generator as upvalue 1 (`luaEx_pushAux`); the generator takes (owner, previous object) and calls `nextCity(pkCity)` / `nextUnit(...)`, no per-iteration state |
| Fractal | `CvFractal.cpp/.h` removed, `CvLuaFractal.cpp` | the class moves into the Lua file and becomes a UID type (`Fractal`) |
| Fixes | `CvLuaArea/City/League/Plot/Team/Unit.cpp`, `CvPlayer.cpp` | `GetInstance(L, false)` -> `GetInstance(L, 1, false)` in `IsNone`; `nextUnit(const CvUnit*, bool)` uses `m_units.GetCount()` |

## 2. Question 1: does VP64's split keep each part working?

How the bridge works today (`proxy-design.md` 11.5, 24, 32, 35, 36): the proxy answers the EXE's
`RegisterScriptLibraries` by asking the server, which runs the DLL's own registration on its scratch state of that
channel and encodes the globals; DLL functions cross as `kLCFunc` ids (also inside master's wrapper, learnt by
`LearnWrapper`), master-form instances as `kLInstance(type, object pointer)` (`EncodeMaster`), everything else the DLL
returns as a server value (`kLSRef`) that works on its own channel only. A file the DLL loads on its own thread runs in
the EXE (`LoadFile` forwarded), and the engine calls the DLL makes during its registration (`gc_post`) are kept and made
by the proxy after each engine registration (0315).

| Part | Bridge today with the PR | Mark |
|---|---|---|
| Registration globals | `vputils`, `gamecore-statics`, `LuaTypes` are tables of DLL functions: they encode and arrive in the engine, functions as `kLCFunc` once the wrapper is learnt (`LearnWrapper` still finds thousands of wrapper closures in `vpdllinternals[tag].__meta.__index`) | `[C]` code, `[I]` not run |
| `GamecoreInit.lua` / `gc_post` / `vputils` | unchanged path: the file runs in the EXE, `gc_post` is kept and made per engine registration, `vputils` arrives with every registration now (the PR sets it in `push`, `RegisterSupportStuff` is empty) | `[C]`; `[L]` for the path on master, 0315 36.4 |
| Type learning | `LearnMasterTypes` still learns each `vpdllinternals[lightud tag]` entry (`__hint`, `__meta` with only `__index`/`__metatable`); the new numeric key `1` (the uid table) has no `__hint` and is skipped | `[C]` `srv_remote_lua.cpp` 901-939 |
| **Instances** | `EncodeMaster` requires `lua_objlen == sizeof(MasterUd)` (32 on x64) and returns false for the 8-byte UID userdata before any log line: **every Player, City, Unit, Plot, ... crosses as a server value of the calling channel**, silently. The proxy's master-form userdata, identity cache and the UI-Lua mirror's instance keys are not used; `DecodeMaster`/`ResolveFrame` (pointer at offset 8, getters under an exception guard) do not apply | `[C]` 1148-1170 |
| `Players` / `Teams` | built in the engine by `do_gamecore_post` through `Player.GetByID(i)` thunks, so they hold server values of the channel that ran `gc_post`; a `GameEvents` listener (raised on the core channel) that uses `Players[i]` would hand a value of the other channel back to the server ("server value ... of channel 0 used on channel 1", the 0315 r1 failure class) | `[C]` the path, `[I]` which channel, not run |
| `__tostring` / `__len` | `debug.getmetatable(Players[0])` returns the proxy's one shared metatable of every userdata server value in that state (`PushSRef`: `PushMeta(L, &kKeySRefMt, true)`), so all server-value userdata there would get Player's `__tostring`/`__len` | `[C]` proxy_lua.cpp 495-560, `[I]` effect |
| **Iterator methods** | `WrappedFunc` returns NULL when the wrapped function has upvalues of its own (srv_remote_lua.cpp 262-266), so `Player.Cities`, `Units`, `UnitsInSquad`, `Map.Areas` are not `kLCFunc` and cross as server values in the type description, valid on one channel | `[C]`, `[I]` effect |
| Statics | `Game`, `Map`, ... arrive as plain tables of `kLCFunc` thunks (calls work); `NameFuncs` names only one level of a global table (`NameTableFuncs` is flat), so `gamecore-statics.Game.*` get no names: no pure-call ids, the UI-Lua mirror (0313, 5043) cannot answer `Game.*`/`Map.*`. *Correction 2026-12-10 (5348):* in the merged form `Game`, `Map` are flat globals again, named one level deep as before; the type globals are the new problem (section 10.2) | `[C]` 560-671 |
| `LuaTypes.X` identity | the engine's `LuaTypes.Player` (a codec copy) is not the `__index` table of the instances' metatable (built from `kRt_LuaDescribeType`); a mod adding a method to `Player` would not reach instances (it does on 32-bit, where the two are one table) | `[I]` |
| `INVALIDATE_OBJECT_SYNC` | a DLL-to-engine `CallHook` per destroyed UID object, from whichever server thread destroys it: on VP64 one round trip per raise (`CallHook` 24.5 us per call with no listener on the workstation, `speedup-p2-gameevents.md` 9.3, indication only) plus `CreateArgs`/`DestroyArgs` unless the one-crossing raise is on. Raised also for temporary `CvDeal` copies (`CvDeal` is a UID type, its copy constructor takes a record; `vector<CvDeal>` `DealList`) and for every plot at map teardown. The count per turn is not known. *Answered 2026-12-10 (5349, section 12): 0 a turn early, 261 on G, 7,104 (max 27,998) on a 21-major Large game, 92-99.5 % temporary deal copies* | `[C]` source, `[I]` cost |
| The race it closes | the destructor's raise waits for the EXE's Lua lock in the EXE (the proxy makes the call there), so UI Lua waiting on a server call finishes first, as on 32-bit; on VP64 the game-core lock is server-local and released around the raise as before | `[I]` |
| Fixes | `IsNone` and `nextUnit`: plain DLL code, no bridge involvement | `[C]` |

So: the scripts and the registration survive; **instances, iterators and the static names do not**, and all three
fail quietly (no LOUD line), which is the worst kind for a release.

## 3. Question 2: what "the lua_State is inconsistent" means under VP64

From the author's comment (2026-12-06 23:46 UTC): he holds back interface-side Lua work (distributing GameInfo, CPK,
VPUI and an `include` override to every context through `GamecoreInit.lua`) because "in the 64 bit patch these scripts
really do run in the 64 bit server process". What the DLL sees, per call `[C, proxy-design.md 11.5, 24.2, 36; L for the
paths named there]`:

| Call | `lua_State` the DLL gets | Where the Lua around it runs |
|---|---|---|
| `RegisterScriptLibraries(L)` from the EXE | a server scratch state of the channel that serves the request; its globals are copied to the EXE's short-lived registration thread, which the EXE copies into each UI context | EXE |
| A DLL function called from Lua (UI, mods, map scripts, `GameEvents` listeners) | the server scratch state of the calling channel (ui or core service thread); arguments decoded into it, results encoded back | EXE |
| `CreateLuaThread` by the DLL (`!VPDLL`, map script) | a server scratch thread S; the EXE makes the real thread T; S's missing globals are fetched from T | T in the EXE |
| `LoadFile(S, file)` (`GamecoreInit.lua`) | forwarded to T: **the file runs in the EXE** | EXE |
| `CallFunction` / `CallCFunction` / direct `lua_*` on S (map generation, `executeSupportEvent`) | S in the server; engine functions fetched from T are stubs that call into the EXE | mixed |

So "inconsistent" means: the DLL's C code and the scripts around it run in different processes and different Lua
states, and what crosses between them is copied by a codec (scalars, tables, DLL functions as ids, known instances as
handles, everything else as one channel's server value). What does not cross: registry content the DLL writes
(`vpdllinternals` and its caches exist per server state; the EXE gets a mirror from the proxy, 0315), closure upvalues,
light userdata, anything a C function keeps in "its" state for a later call. The author's planned work (a Lua script
that installs metatables on `_G.Threads` and copies tables into contexts) runs entirely in the EXE on VP64, exactly as
on 32-bit, provided the files are loaded with `LoadFile` on a DLL thread or by the EXE.

**Would a VP64 change let him go on?** Yes, with two parts on our side and none on his `[I]`: (1) the bridge adaptation
of section 5, so his API's new shapes cross as well as master's do now; (2) a stated contract we can give him: DLL C code
reaches Lua only through the registration description and through function arguments and results, and keeps no
per-state Lua values between calls. His `ScriptingApiCollection` already has this shape: a plain description that a
bridge could read directly instead of running the registration on a scratch state and scanning the result. His UID makes
instances process-wide, which removes our per-channel identity problem: any server state can rebuild an instance from
its UID, and a stale UID is refused by the DLL with "Object deleted!" instead of dereferencing a pointer.

## 4. Question 3: take, adapt or wait

**Wait for upstream to merge; do not take #13776 into the pins now** `[I, judgement]`:
- It is open and under review, on a base newer than the pin, and conflicts in five files with our Lua guards and #13395.
- Taken as is, it silently turns instances, iterators and static names into per-channel server values (section 2): a
  regression for mod Lua in `GameEvents` handlers and for the UI-Lua mirror, found by no existing check (no LOUD line).
- What players would gain today is small: the destroyed-object race it closes is already covered on the pins by the
  #13395 deferral and the Lua guards (`upstream-fix-batch-2.md` 2.4a, K8 in `known-crash-causes.md`); the `nextUnit`
  fix touches dead code; `IsNone` see section 6.
- When upstream merges it (or a VP release carries it), take it with the pin move, behind the bridge adaptation of
  section 5 and D387's empirical test (master-port verify leg, hutest, a live `GameEvents` listener probe).

## 5. What the bridge needs for the UID form (a follow-up ticket, offline first) `[I, design]`

1. **Encode/decode by UID** (`srv_remote_lua.cpp`): an 8-byte userdata whose metatable is a learnt `__meta` ->
   `kLInstance(type, uid)` (the UID fits the existing u64 field; the proxy keeps tokens as now). Decode: the DLL's cached
   userdata at `vpdllinternals[1][uid & 0xFFFFFF]` of this state when its 8 bytes equal the UID, else a new 8-byte
   userdata with the UID and `vpdllinternals[tag].__meta` (the DLL's `GetInstance` checks only size, liveness and tag).
   No resolver, no exception guard, valid on every channel. Keep the master-form path for the 5.5 pins; choose by the
   userdata size.
2. **Iterator methods**: let `CFuncIdAt` give an id to a wrapper closure whose inner function has exactly one upvalue
   that is itself a wrapped DLL function (record the aux pair, rebuild both closures on decode).
3. **Names**: `NameFuncs` one level into `gamecore-statics` (`Game.X`, `Map.X`), so purity ids and the mirror keep
   working.
4. **Identity of `LuaTypes.X`**: build the engine-side instance metatable's `__index` from the very table that arrives
   as `LuaTypes[X]`, so methods added by Lua reach instances as on 32-bit.
5. **hutest**: a fake DLL in the UID form (8-byte instances, an aux iterator, statics in `gamecore-statics`) with
   checks for each item and a `--break` arm; then the master-port verify leg on the PR head.
6. **Measure** the `INVALIDATE_OBJECT_SYNC` raises per turn (M and H saves) with a counter, before deciding whether
   the server should answer it locally when no listener exists (the listener-presence mirror, P15) or whether to ask
   upstream to raise it only for objects that were ever pushed to Lua.

## 6. The two small fixes `[C source at the pin b2690b0e1]`

- `CvPlayer::nextUnit(const CvUnit*, bool)` wraps on `m_cities.GetCount()` at the pin (CvPlayer.cpp 42558-42580). A
  search of the pin for calls of that overload finds none (only the `int*` iterator overload is used, e.g.
  `CvDllPlayer.cpp` 305): no runtime effect today.
- `IsNone` in `CvLuaArea` (`bExists`), `CvLuaCity`, `CvLuaLeague`, `CvLuaPlot`, `CvLuaTeam`, `CvLuaUnit` calls
  `GetInstance(L, false)`, i.e. stack index 0 with errors raised (`GetInstance(lua_State*, int idx = 1, bool
  raise_error = true)`). Index 0 is not a valid Lua 5.1 stack index; what it reads is whatever lies at the stack top
  `[I]`, so `IsNone` can raise instead of answering. Worth a six-line take only after a Lua probe (`unit:IsNone()` on a
  live and on a killed unit, stock route and product route) shows the pin misbehaving.

## 7. Factual note the MC can use if the owner answers the author (no internal ids)

> Thanks for the UID work. Some facts from the 64-bit patch side, in case they help:
> 1. In the 64-bit patch only the DLL's C functions run in the 64-bit process. All UI and mod Lua, including
>    GamecoreInit.lua and GamecorePostProcess.lua, runs in the game's own 32-bit Lua VM: a file the DLL loads with
>    LoadFile on its own thread is loaded there. A C function gets a stand-in lua_State in the 64-bit process; its
>    arguments and results are copied across (numbers, strings, booleans, tables, DLL functions, and known DLL objects
>    as typed handles). So the lua_State a C function sees is not the one the calling script runs in, and anything it
>    keeps in that state (registry entries, upvalues) stays in the 64-bit process.
> 2. That means a script like GamecoreInit.lua that hooks the Threads table and gives GameInfo, CPK or VPUI to every
>    context runs in the game's VM in the 64-bit patch too; today's GamecoreInit.lua gives the same Lua.log lines there
>    as in the 32-bit game.
> 3. UIDs help us: a 64-bit UID is valid in every lua_State of the process, so objects can cross as UIDs instead of
>    pointers. ScriptingApiCollection is also close to what a bridge wants: a plain list of names, functions and
>    values.
> 4. Two shapes in this PR need work on our side before we can use it (the 8-byte UID userdata, and iterator methods
>    that keep their Aux function as an upvalue). We would adapt to them once it is merged.
> 5. One cost note: INVALIDATE_OBJECT_SYNC is raised for every destroyed UID object, temporary CvDeal copies and every
>    plot at map teardown included. Each raise enters the engine's Lua lock in the 32-bit game and is a process round
>    trip in the 64-bit patch. Raising it only for objects that were ever pushed to Lua would avoid most of them.

## 8. Not verified, open

- Nothing was built or run: every effect in section 2 marked `[I]` is from reading the code paths. The adaptation
  ticket's hutest and verify leg are the test.
- The number of `INVALIDATE_OBJECT_SYNC` raises per turn, and how often the AI copies `CvDeal` objects. *Answered
  2026-12-10 by 5349, section 12.*
- Whether `IsNone` at the pin really misbehaves in the game (section 6). *Updated 2026-12-11 (ticket 5496): the same
  `GetInstance(L, false)` is at Release-5.5.1 and the x64 pin 623567bc1; an offline probe with the server's Lua 5.1
  shows index 0 holding the slot above the arguments (nil or a table at the call sites of upstream #13689), so a guard
  `unit:IsNone()` raises for a live unit; #13689 is therefore not shipped until a pin has the fix
  (`research/06-tooling-and-workflows/installer-notes.md` section 30). Still not run in the game.*
  *Updated 2026-12-11 (ticket 5498): the `CvLuaUnit::lIsNone` hunk alone is on VP64 branch `task-5498-isnone-551`
  (`5981b3456`, author kept, off the pin 623567bc1; fast build 0 new narrowing sites); 5496's probe evaluated against
  that source answers false for a live and true for a gone unit at #13689's three sites, the pin raises at all of them
  `[L, offline]`. The other five `IsNone` (Area inverted as well) stay with the whole take; merged with 5459's
  `take/upstream-13776-x64` the tree is that branch's own. `upstream-dll-takes.md` section 24. Still no game run.*
- Whether #13395's deferral is still needed once #13776 is in: they act at different moments (a hook during a capture
  against a destroyed object under Lua); dropping our carry needs its own test.
- The PR may change before it merges; this reading is of head 9ec56ecbc only.

## 9. The author's answer to our note (2026-12-07 16:33, read by the fork watcher at 16:44) `[C, the PR's thread]`

Our note (issuecomment-7494783138, 2026-12-07) got an answer from schnetziomi5 (trusted, D387). In short:
- #13776 is preparatory work on the scripting interface for the 32-bit DLL as it is, not the final form of their larger
  scripting-interface plan.
- Their aim is to abstract Lua away from the DLL completely. A server may link lua5.1.dll itself (for map-script speed);
  the DLL will not.
- A defined threading model is meant to cut round trips and make operations safer.
- Their caveat: in today's 32-bit setup any Lua operation may still be running and touch a DLL object, with or without
  a UID, while it is deleted and possibly after. INVALIDATE_OBJECT_SYNC makes that rarer and does not prevent it.

For VP64: the caveat confirms section 8's open point on keeping #13395's deferral. Do not drop our carry because of
#13776. The "Lua leaves the DLL" plan fits our boundary design (research/03, the bridge), but nothing has landed yet.
Act again only when a later PR in their series changes the interface; the fork watcher follows them (D387).

2026-12-07 17:00: the author "slightly tweaked and rebased" #13776, head 8278c9895 (was 9ec56ecbc, the head this study read). Not re-read yet; re-read when it merges or when we take it (D387).
*Update 2026-12-10 (5348):* merged 2026-12-08 20:20 UTC as squash 0295e0cfc on upstream master; re-read in section 10.

## 10. Ticket 5348 (2026-12-10): the bridge learns the merged form, offline

Ticket 5348, account A, 2026-12-10 09:07-09:55 EST, branch `task-5348-bridge-upstream-13776-forms`. Marks as above.
Source read: upstream master `b9853a10c` (fetched 2026-12-10 09:1x EST), which contains #13776's squash merge
**0295e0cfc** (2026-12-08 20:20 UTC; PR head 8278c9895, which rebased away 9ec56ecbc) and #13824's unload fix
e0f9e3811 after it; scripts [evidence/5348/](evidence/5348/) (`s01_clone.sh` shared clone of the local fork clone with
the PR heads fetched read-only, `s02_extract.sh` the Lua files into `C:/c5-64bit-work/5348/src`, `s03_gap.sh` the
builds and hutest runs). No push anywhere, no comment upstream.

### 10.1 What the merged form is `[C, 0295e0cfc / b9853a10c]`

- `Lua/CvLuaSupport.cpp` `LuaScriptingCollection` (8278c9895 "replace BasicScriptingApiCollection") writes the API
  straight into the registration state's globals: `addGamecoreUtility(name)` (Game, Map, ...) and `addGamecoreType(name,
  tag)` (Area, City, Deal, League, Player, Plot, Team, TeamTechs, Unit, Fractal) each make one global table; a type's
  table T is also `LuaTypes[name]` and the `__index` of `vpdllinternals[lightud(tag)].__meta` (`{__index = T,
  __metatable = false}`, no `__gc`; `__hint` = name, so CvPlayerAI is "Player" and there is no "PlayerBase").
  `gamecore-statics` and `vputils` are gone (`addUtility` has no caller). Type tags are 1, 2, ... in order of first use.
- Instances: `CvLuaDynamicInstance::Push` pushes the userdata cached at `vpdllinternals[1][index]` when it holds a
  valid UID, else a new 8-byte userdata (`luaVp_pushCreateUIDObject`) cached there. `GetInstance` (`LuaUID::fromStack`)
  checks type userdata, size 8, `validObject(tag)` and answers "Invalid type!(lua)", "Invalid userdata!", "Object
  deleted!", "Wrong object type!(dll)"; it never looks at the metatable or the cache.
- UID layout (`!CvScriptingUID.h`): bits 0-23 record index (1-based), 24-31 type tag, 32-63 serial (one counter for
  all records, so a record's serial only grows); a released record keeps only its index.
- `registerFunctionWithAux(name, f, aux)`: `lua_pushcclosure(aux, 0)` then `lua_pushcclosure(f, 1)`, both through
  `luaVp_pushcclosure`, so the method is W{f{W{aux}}} (W = `protectedWrapperAux`); `lCities` returns (W{aux}, player),
  `lAreas` returns W{aux}; users: Player.Cities, Units, UnitsInSquad, Map.Areas.
- `Fractal` is a UID type whose table also holds the statics `Create`, `CreateRifts`, `DestroyAll`.
- `GamecorePostProcess.lua`: `core.Players[i] = core.LuaTypes.Player.GetByID(i)` (and Teams), then
  `debug.getmetatable(core.Players[0])` gets `__tostring`/`__len`; `GamecoreInit.lua` no longer reads `vpdllinternals`.

### 10.2 The bridge as it stood (main 63ca83c10) against the merged form `[C path; L hutest, 10.4]`

| Form | What happened | Effect in a game `[I]` |
|---|---|---|
| Type globals | `EncodeTable` sends every `LuaTypes` type table EMPTY (the pin form builds them in the proxy per type); the proxy fills only `Team` and `Player` (its pin-form alias), as pin-form type tables | `Fractal.Create` nil in every map script (map generation fails), `City.*`, `Unit.*`, `Plot.*`, `Area.*`, ... nil |
| Instances | `EncodeMaster` wants 32 bytes: every UID userdata crosses as a server value of the calling channel | `Players[i]` (made by `gc_post` on one channel) fails in a `GameEvents` listener on the core channel |
| Aux methods | `WrappedFunc` refuses an inner function with an upvalue: a server value of one channel | `for c in pPlayer:Cities()` fails on any other channel |
| `__tostring`/`__len` | `debug.getmetatable(Players[0])` is the proxy's one shared server-value metatable | every server-value userdata gets Player's `__tostring` |

### 10.3 What 5348 changed `[C, this branch]`

- `server/src/remote/srv_remote_lua.cpp`: `LearnMasterTypes` marks a type UID form when `vpdllinternals[1]` is a
  table and its `__meta.__index` is `LuaTypes[__hint]` (per type, so master's 0314 form and the pin's form are
  unchanged and can coexist); `EncodeMaster` sends an 8-byte UID userdata of such a type as `kLInstance(type, UID)`
  (LOUD and a server value when the size, index or tag does not fit); `DecodeUid` pushes the state's cached userdata of
  that UID, else makes one with the tag's `__meta` and caches it unless the cache holds a later serial at that index
  (valid on every channel; a deleted object's UID gets the DLL's own "Object deleted!"); `kRt_LuaDescribeType`
  describes a UID type with `__vpproxy_form = "uid"`; `AuxShape`/`FuncDesc.aux` give an aux method a `kLCFunc` id
  (rebuilt as W{f{W{aux}}}; named like any function; `proxy-lua-names.tsv` marks it `wrapped = 2`); the stale-instance
  guard (0576) is off when UID types exist (the DLL checks each UID); one report line of UID counters.
- `proxy/src/proxy_lua.cpp`: `TypeForm` (2 = "uid"); `PushUidTypeTable` makes one engine-side table per UID type and
  global state; `SetUidTypeGlobals` makes it the global `<name>` and `LuaTypes[name]` at each registration (before
  `gc_post`); `PushMasterMeta` uses it as the instances' `__index` (so a function a mod adds to `Player` reaches every
  player, as on 32-bit); instances are the userdata of 0314 with the UID as token; the shutdown's inert step drops the
  new registry key.
- `proxy/tools/hutest/`: the fake DLL registers three UID types (UPlayer with the aux method Cities, UCity, UArea), the
  utility UMap with the aux method Areas and helpers UHt.City/Forget/Kill, all as the merged code builds them; 15 host
  checks `lua_uid_*` (run + 8 on the ui channel, run + 5 on a second thread bound to the aux channel that uses the ui
  channel's values; each form under its own `pcall`) and 2 in `build_hutest.py` (`lua_uid_aux_named`,
  `lua_uid_server_counts`); 7 of them are expected failures under `--break`.

### 10.4 Results `[L hutest, 2026-12-10 09:27-09:42 EST, workstation, one plain GAP on MC GO #38642]`

Pin 22a12e2bc's shared source and deps, `--config release`; `evidence/5348/acceptance.txt` (s04_acceptance.py) has
every check line.

| Run | Result |
|---|---|
| build_server, branch (server/proxy source of c22856441) | OK in 237 s (proxy 146 s, purity test 98/98) |
| build_server, main 63ca83c10 from a `git archive` copy | OK in 150 s |
| hutest, branch | PASS: 87 checks, 0 failed (all 17 `lua_uid_*` and every 0313/0314 `lua_wrapped_*`/`lua_master_*` check); server report passed, 0 unserved; names `UPlayer.Cities` 2, `UMap.Areas` 2, `UPlayer.GetByID` 1, `UHt.City` 1; UID counters sent 16, found in a uid table 23, made and cached 3, made uncached 0, refused 0 |
| hutest `--break`, branch | PASS: 29 expected failures (22 before + the 7 UID ones), none unexpected |
| the same hutest on MAIN's server and proxy (failing-first) | FAIL as intended: 14 of the 17 new checks fail, every older check passes (so master's 0313/0314 forms are unchanged on both). Per form: type globals (`lua_uid_type_one_table`, `lua_uid_identity`: `UPlayer.GetByID` is nil, the table arrives empty); instances (`lua_uid_instance`: a server value, metatable not `false`; `lua_uid_xchan_call`, `_identity`, `_deleted`: the ui channel's server values are nil on the aux channel; `lua_uid_forget_made_again`: once the DLL's cache lost the userdata, a new push is another engine value); aux methods (`lua_uid_aux_is_dll_function`, `lua_uid_xchan_aux_static`, `lua_uid_xchan_iterator`, `lua_uid_aux_iterator`); plus `lua_uid_aux_named`, `lua_uid_server_counts`. The 3 that pass on main are the two chunk runs and `lua_uid_aux_static` (an aux method of a utility works on the channel that made it) |

Not verified: no x64 build of upstream master with #13776 and no game (the ticket says no live run; the PR merged
two days before, so the live legs of 10.5 item 2 can now be scheduled); contract D with a UID instance (10.5 item 5);
no `/fsanitize=address` run (the bridge's codec has no unit harness; hutest runs it in the real server and proxy).

### 10.5 What a take of #13776 still needs `[I]`

1. **The take itself**: #13776 (0295e0cfc) with #13824 (e0f9e3811, our x64 DLL is a clang build) onto the x64 pin; 5346
   counted 5 conflicting files at 9ec56ecbc (`CustomMods.h`, `CvPlayer.h`, `!CvLuaApi.h`, `CvLuaGameInfo.cpp`,
   `CvLuaSupport.cpp`): recount at 0295e0cfc, our Lua guards and #13395's deferral among them (keep the deferral: section 9).
2. **Live legs on the product path** (D387 and For workers item 14), none run here: the master-port verify leg (Tiny 0-50)
   on an x64 build with the take, checking `gc_post` builds `Players`/`Teams` (`POSTPROCESS!` in Lua.log), the server's
   UID counter line and the `RegisterScriptLibraries ... UID form` proxy line; a map generation (`Fractal.Create` in the
   map script; before 5348 it would be nil); a live `GameEvents` listener probe that uses `Players[i]` and
   `pPlayer:Cities()` on the core channel; hutest; the UI-Lua mirror's counts with a purity file of the new DLL.
3. **`INVALIDATE_OBJECT_SYNC`**: its raises per turn on M and H saves (5349) before deciding a local answer when no
   listener exists (P15) or an upstream request to raise it only for objects that were pushed to Lua. *Done 2026-12-10
   (5349, section 12): up to 28,000 raises a turn on a 21-major game, almost all deal copies; recommended: raise only for
   records ever pushed to Lua, and exempt the name from #13395's deferral (12.5).*
4. **Proxy tokens**: one token per (type, UID) ever pushed to Lua, never freed (as for master's pointers, but a UID is
   never reused, so the table grows with every unit, city or deal a script ever saw): measure on a long game (H save,
   hundreds of turns) and free tokens of released UIDs if it matters. *2026-12-21, ticket 5906: the token index (`TokenFor`'s map, one 72-byte node per token) now gives its nodes back at
   each map generation's end (a load or new game; `ProxyLuaCrossing::TokenIndex`); the store's 40-byte entries (163,844-byte chunks)
   still stay. Measured per load on fork 114's save: `upstream-13810-terrain-memory.md` 9.5.3.*
5. **Contract D** (`ICvScriptSystemUtility1::Push/Get*Instance`) with UID instances goes through the same
   `EncodeMaster`/`DecodeUid`, but the fake DLL's contract-D City is master's 0314 form: covered by the live legs only.
6. **The EXE's copy of the registration globals into contexts**: the one-table identity holds per global state; if the
   EXE deep-copied type tables per context, a mod's added method would reach only its own context's copy (not seen on
   the pin's forms; check once in the live leg with a method added in one context and called in another).
7. **Purity**: functions new in #13776 (`Player.GetByID`, `Team.GetByID`, the aux methods) need rows in the purity model
   when the pin moves (proxy-design 17.5b, `derive_purity.py`).

## 11. Ticket 5450 (2026-12-10): 5348's bridge live on the pin, before against after `[L laptop, 2026-12-10 14:17-15:09 EST]`

Leg 1 of 5450: does 5348 change anything in real games on the pin without #13776 (22a12e2bc, VP 5.5.1)? Every check
line, SHA-256 and job id: [evidence/5450/acceptance.txt](evidence/5450/acceptance.txt). Scripts in
[evidence/5450/](evidence/5450/): `build5450.sh` (both arms), `job5450.py` (the testbed job), `submit5450.sh`,
`cmp5450.py` (the judge), `test5450.py` (20 offline tests; plain `python`, lupa in the user site), `mod/` (the probe mod).

**Arms.** before = server and proxy of main 63ca83c10 (the commit before 5348); after = main with 5348 (0f29388eb). Both
with beta 8's x64 DLL of the pin (9dc38795) and its purity file; the window leg with beta 8's composite (07ba3837). Only
the server and the proxy differ (checked over the two shipped folders).

**Set-up.** Headless: `proxy/tools/run_proxy_game.py --mode proxy`, Tiny fixed-seed Continents (its map script and VP's
FeatureGenerator call `Fractal.Create`), strict, the UI-Lua mirror on, 20 turns. Window: the real EXE on the laptop's
`tb1-551` through `tools/testbed/jobs/product_path.py`, a NEW Tiny Continents game with fixed map and sync seeds, CP, VP,
EUI and the probe mod (an InGameUIAddin: a `GameEvents.PlayerDoTurn` listener and an `ActivePlayerTurnStart` handler walk
`Players[i]`, `p:Cities()`, `p:Units()`, plots and team techs; the handler re-uses objects the listener kept; it adds a
method to `Player` and calls it on an instance; `UI.GetHeadSelectedUnit`, `UI.LookAt`, `UI.GetScratchDeal` for contract
D), 21 turns ended by the turns harness, the option file of beta 8's `release-options.txt` plus `ServerRenderer = 1`.

**Results** `[L]`:

| Leg | Result |
|---|---|
| headless pair, job 20261210-142037-e2f7 | PASS: 15 statistics tables, 3,039 rows equal, turns 1-20; Lua.log 573/573 lines, the same 15 error lines (the headless host's `GamecoreInit.lua:30`); 0 failed or unimplemented proxy calls; 155 Lua functions with equal call counts, `Fractal.Create` crossed 10 times |
| window, before (job 20261210-145453-1bb8) against after (job 20261210-150250-d871) | PASS: 15 tables, 2,350 rows equal; Lua.log 1,587/1,587 lines, the same 22 error lines (one `Invalid instance!`, 21 `bad argument #3 ... got boolean`, both known); the probe's 530 compared lines equal in order; the same 9 LOUD lines of 4 kinds |
| UID counters (after) | sent 0, received 0, made 0, refused 0 in both legs: the new path is idle on this pin, as intended |

Verdict: 5348 changes nothing observable on the pin. A method a mod adds to the `Player` table reaches an instance in
the real EXE (probe "added method 0"), and `Fractal.Create` is a function in the UI context.

**Lessons** (each cost a failed run, kept as FAILED in the evidence):
- The laptop's headless host of 2026-11-16 (bb8d3542) crashes at shutdown (K35, ticket 0833). Ship the fixed host
  (86bd1fd9) with a headless job until the test machines' kits carry it.
- A job that writes `VP64Options.ini` itself must write `[Renderer] ServerRenderer = 1` (vp64helper adds it); without it
  the patch refuses the boot (`options-renderer-off`), as designed. The fixed job writes the release's whole option set.
- A window job whose game is gone must restore at once: `product_path.py` keeps asking a dead game until its limit (25 min).
- LOUD line kinds must take bare pointers out (`000001BB069BB020`), not only `0x` values, or one message counts as two
  kinds between runs.
- In the game's UI context, `getfenv(1)` inside `pcall` raises (the probe's load line read `error` for every global in
  both arms); plain Lua 5.1 does not. Probe globals by direct reference instead `[L; cause not traced]`.

**Open:** leg 2, the live legs of 10.5 item 2 and contract D with UID instances (item 5), need an x64 build of upstream
master with #13776 (10.5 item 1); the MC schedules that take.

## 12. Ticket 5349 (2026-12-10): how many `INVALIDATE_OBJECT_SYNC` raises a turn, and what they would cost on VP64

Ticket 5349, account A, 2026-12-10 15:5x-19:4x EST (16:1x-19:2x waiting for the desk), branch `task-5349-count-invalidate-object-sync`. Scripts and
the counter patch: [../../perf/evidence/5349/](../../perf/evidence/5349/). Marks as above. No push anywhere, no comment
upstream. (The workstation's clock showed MST after a restart that afternoon; times here are EST.)

### 12.1 What raises it, read in the merged code `[C, upstream master b9853a10c = #13776 0295e0cfc + #13824 e0f9e3811]`

- Ten classes derive from `UIDSystem::UIDObject<T>` (`Lua/!CvScriptingUID.h`): `CvArea`, `CvCity`, `CvDeal`, `CvPlayer`
  (as `UIDObject<CvPlayerAI>`), `CvPlot`, `CvTeam`, `CvTeamTechs`, `CvUnit`, `CvLeague` and `CvFractal` (now inside
  `Lua/CvLuaFractal.cpp`). `UIDObject`'s constructor **and its copy constructor** take a record (`syncAcquireUID`, under
  the game-core lock); assignment takes none. So every object made, a temporary copy included, holds a record.
- `syncReleaseUID` (`Lua/CvLuaSupport.cpp`) runs from `SCRIPTING_UID_INVALIDATE_NOW()` at the top of nine destructors and
  from `~UIDObjectBase` (Fractal; a no-op for the others, whose record pointer is already NULL). For a held record it
  frees the record under the lock, then, unless `gDLL` is NULL (#13824: static tactical-AI plot holders at unload) or
  `GetScriptSystem()` is NULL, calls `LuaSupport::CallHook(pkScriptSystem, "INVALIDATE_OBJECT_SYNC", args, bResult)`
  with an empty args object. There is no listener check, no "was it ever pushed to Lua" test, no batching. Nothing in
  upstream listens to the name (`s06_grep_listeners.sh`: the whole tree of b9853a10c names it only at the raise): the
  raise exists for its side effect, entering the engine's Lua lock.
- So **raises = destructor runs of the ten classes while the DLL and its script system are up**, one each.
- On VP64 the hook goes the normal raise path (`CallHook` drops the game-core lock, the server's script system makes
  the crossing, the proxy calls the EXE's `CallHook`, which takes the EXE's Lua lock and calls the `GameEvents`
  dispatcher: `../08-performance/speedup-p2-gameevents.md` 11.1). With the release option set
  (`GameEventsOneCrossing = 0`) that is three crossings per raise (`CreateArgs`, `CallHook`, `DestroyArgs`), one with it.
- **On the pins, #13395's deferral changes its meaning** `[C, pin 623567bc1]`: `LuaSupport::CallHook` first offers every
  hook to `DeferHook`; inside a `DeferredHookScope` on its thread (`CvCity.cpp` 2240, a city's kill; `CvPlayer.cpp` 3990)
  a hook with no arguments is always deferrable, so an object destroyed there would raise its sync only at the scope's
  end, after the object is gone. A take must decide whether `INVALIDATE_OBJECT_SYNC` bypasses the deferral (12.4).

### 12.2 Method: a counter in the ten destructors on the x64 pin `[C]`

- **Why not the take itself.** A trial cherry-pick of 0295e0cfc onto the x64 pin 623567bc1 (`s03_trypick.sh`) conflicts
  in 4 files, 9 hunks: `CvPlayer.h` 2 (`CvReplayTurnData`), `Lua/!CvLuaApi.h` 1 (`luaEx_pushtag`), `Lua/CvLuaGameInfo.cpp`
  1 (the pin's sorted `GameInfoTypes`), `Lua/CvLuaSupport.cpp` 5 (against #13395's deferral and the trade package's lock
  yield). Resolving them is the take's own work (10.5 item 1), and upstream master itself cannot load a 5.5 save since
  #13690 (`upstream-dll-takes.md` section 19) and has no x64 layer. Since 12.1 makes the raises equal the destructor runs,
  the counter build counts those on the pin, whose game the take would run.
- **Same objects with and without the take** `[C]`: outside `Lua/` the squash changes no line that makes, copies or frees
  an object of the ten classes (`s04_lifecycle_diff.sh`: the only hits are comments and a removed `push_back` inside the
  moved `CvFractal.cpp`); the `Lua/` changes are registration, instance pushing and the iterators, none of which makes
  or frees such an object. So the counts below are the raises the take would make on these games `[I, strong]`, except
  the few objects of the unload path that #13824 skips (counted in `no_hook` only when the script system is gone).
  *Confirmed 2026-12-10 (ticket 5459, 13.5): a counter build of the take itself raises the same (G mean 261, L 7,104,
  max 27,998) `[L]`.*
- **The counter** (scratch fork branch `scratch-5349-counter` 27555ee44 = pin 623567bc1 + one commit, local, never pushed;
  `counter-5349.patch`): each of the ten destructors calls `Vp5349Dtor(class)` on its opening-brace line (no line moves,
  so the pin's `#line` numbers stay right); counters are interlocked; per class it counts every run, those with `gDLL`
  or the script system NULL (`no_hook`: no raise), those inside a `DeferredHookScope` on that thread (`deferred`), and
  those on another thread than the one that runs `CvGame::doTurn` (`off_thread`). `CvGame::doTurn` writes one row of
  the deltas since the last row into `vp5349-uid.tsv` in the server's working folder; `CvGame::uninit` and the DLL's
  exit write one each.
- **Build and windows**: `s07_build.sh` (x64 `fast` config, no LTO: functional only, never timed, D107; stubs of
  `keep/pins-5.5/deps-x64-release`), layout = server.exe and the x64 libraries of the pin's PGO template bin with the
  counter DLL; `s08_run.sh S|G|L`: headless direct mode (`server/run_server.py`, `C5_RELEASE=Release-5.5.1`, AI logging
  off, no proxy): S = the Standard fixed-seed game 0 -> 20 (the D24 and PGO set S), G = `VP55-HUGE_0350-B` 350 -> 370 (the
  5.5 huge reference; the worst case on 5.5: no 5.5 save of D157's stress map exists), L = `HI-0771-LC21B55-T200`
  200 -> 220 (Large, 21 majors). Save copies under `C:/c5-64bit-work/5349/saves`, checked by SHA-256 against
  `tools/x64-dll/pgo/runs.py`. Direct mode counts the DLL's own object traffic; UI Lua and the proxy are absent, so
  objects that only the UI makes (a scratch deal of the trade screen) are not in these counts.

### 12.3 Counts `[L, 2026-12-10 19:24-19:30 EST, workstation, one plain GAP on the MC's desk order #39222/#39344]`

Counter DLL `c924e609...` (fast), server.exe `ee255619...`, every window exit 0, `result: passed`, Lua errors 0. Rows,
summary and SHA-256: [../../perf/evidence/5349/acceptance.txt](../../perf/evidence/5349/acceptance.txt) and
`results/vp5349-uid-{S,G,L}.tsv`. "Full turns" excludes the first row (the load or the new game's set-up plus its turn).

| Window | full turns | raises a turn: mean | median | min | max | by class | at the load or set-up | at teardown (game exit) |
|---|---|---|---|---|---|---|---|---|
| S, Standard Continents, 8 majors, 0 -> 20 | 1-19 | 0.1 | 0 | 0 | 1 | Unit | 238 (Area 204, Unit 23, Fractal 11: map script) | 4,551 (Plot 4,160) |
| G, Huge Continents, 8 majors, 350 -> 370 | 351-369 | **261** | 188 | 168 | 654 | Deal 91.8 %, Unit 8.1 % | 1,586 (Deal 1,565) | 11,529 (Plot 10,240, Unit 803) |
| L, Large Communitu, 21 majors, 200 -> 220 | 201-219 | **7,104** | 7,510 | 1,362 | **27,998** (turn 211) | Deal 99.5 %, Unit 0.5 % | 5,488 (Deal 5,444) | 6,542 (Plot 5,133, Unit 951) |

- **Almost every raise is a `CvDeal` that no Lua ever saw** `[C for the sources, I for their share]`: `DealList` is
  `vector<CvDeal>` (`CvDealClasses.h` 289); `CvGameDeals` copies whole lists by value (`DealList tempDeals(m_ProposedDeals)`
  in `FinalizeDeal`, more `tempDeals` at 5470 and 5550, `push_back` reallocations) and `CvDealAI` copies a deal to
  evaluate it (`CvDeal kDeal = *pDeal`, 221, 423, 688). Each copy takes a record and raises on destruction. The count grows
  with the number of majors and the deal history: 21 majors give 27 times G's 8-major count.
- Units 20-34 a turn, cities under 1, no Player, Team, TeamTechs, League or Area in play; Fractal only in map generation.
- `deferred`: 7 (G) and 3 (L) raises in 19 turns fell inside a `DeferredHookScope` (a city kill); `no_hook` 0;
  `off_thread` 0 in play (the whole teardown runs on another thread than `doTurn`, as the server unloads).
- The Standard window is early game (turns 0-20): no deals yet. No VP 5.5.1 Standard save in mid or late game exists in
  the kept sets (PGO set M is 5.4.8 only); L is the mid-game measure, G the late-game huge one.

### 12.4 Price on VP64 `[the per-raise costs are L from earlier tickets, cited; the products are I]`

Not re-measured here: this run is a count, made on a `fast` build in direct mode (no proxy, no EXE), and the workstation
had C: write stalls that day (#38979), so no timing of it is a claim. The per-raise costs are the measured ones of
`../08-performance/speedup-p2-gameevents.md` (workstation, 2026-11-17, an indication, D106), for a raise with no
listener, as this one always is:
- **one crossing, wait-free part 6.9 us** (11.3: IPC 4.98 + proxy 0.36 + create/destroy 0.31 + the EXE's dispatch 1.29;
  n = 16,062 raises a turn without a listener over 10 turns; the EXE's whole `Call*` median 0.7 us, p90 2.2, p99 13.2);
- **the release set, three crossings, 27.7 us mean** (9.3, `GameEventsOneCrossing = 0`: `CreateArgs` 2.0 us over 155,736,
  `CallHook` 24.5 us over 10,587, `DestroyArgs` 1.2 us over 161,767);
- **with the wait for the EXE's Lua lock, 43.0 us mean** (11.3, one crossing; the wait sits in a few raises: 7.9 a turn
  over 10 ms carry 0.571 of 0.589 s).

| Window | mean turn at 6.9 / 27.7 / 43.0 us | worst turn at the same |
|---|---|---|
| G | 0.002 / 0.007 / 0.011 s | 0.005 / 0.018 / 0.028 s |
| L | **0.049 / 0.197 / 0.305 s** | **0.194 / 0.776 / 1.204 s** |
| teardown (one game exit or load over a running game) | S 0.03 / 0.13 / 0.20 s; G 0.08 / 0.32 / 0.50 s; L 0.05 / 0.18 / 0.28 s | |

So on a 21-major mid game the raises would add about 0.05 s a turn at their least and about 0.2 s with the release
option set (about 7 % of the 2.8 s headless turn of L), up to 0.8-1.2 s in a heavy turn;
on G (8 majors) they are negligible. On upstream's own 32-bit game each raise also enters the EXE's Lua lock (0.7 us
median, plus waits behind UI Lua), so the cost is not VP64's alone `[I]`.

### 12.5 Recommendation to the MC (answer to the ticket's question 2) `[I, judgement]`

- **A fast path is needed before a take; batching is not the right one.** A batched raise would come after the objects
  are gone, which defeats the hook's purpose (Lua in flight finishes while the object is whole, 12.1).
- **The fix that fits: raise only for a record that was ever pushed to Lua.** Mark the record when
  `CvLuaDynamicInstance::Push` / `luaVp_pushCreateUIDObject` hands its UID to a Lua state; `syncReleaseUID` raises only for
  marked records. No Lua can hold a UID that was never pushed, so the hook's guarantee is kept, and the temporary
  `CvDeal` copies (99.5 % of L's raises, 92 % of G's) are never pushed. This is the change 5346's note to the author
  already suggested (section 7, point 5). Under D344/D346 it goes upstream only if someone asks; otherwise it is a carry
  on the take's fork branch (one flag in `UID_RECORD` or a bit of its index field, set in the push path).
- **A server-local answer for this name (P15-like) is not enough alone**: P15 was stopped (4812, not merged), and the
  raise's purpose is the EXE's Lua lock, so answering it locally removes the guarantee on VP64; with the pushed-flag the
  remaining raises (units, cities, pushed deals: tens a turn) cost under 2 ms a turn and need nothing more.
- **The take must decide the deferral** (12.1): inside #13395's `DeferredHookScope` the sync would run after the object is
  gone. Exempt `INVALIDATE_OBJECT_SYNC` from `DeferHook` (raise it at once), since its point is to come before the free;
  it was 3-7 raises in 19 turns here.
- **Teardown**: 4,500-11,500 raises at a game exit or a load over a running game (0.03-0.5 s); mostly plots, many of which
  UI Lua has pushed, so the pushed-flag cuts this less. Measure it in the take's live leg (10.5 item 2) before acting.

### 12.6 Not verified

- The counts come from the pin with a counter, not from a build of #13776 itself: equal by 12.1 and 12.2 `[C reasoning]`,
  not run. The take's live leg (10.5 item 2) can confirm with one line: the server's `CallHook` count of the name.
- One run per window, direct mode, no UI: UI-made objects (scratch deals, the trade screen) and the proxy are absent.
- The prices are products of today's counts and November's per-raise costs; no timing was taken here.
- Which deal copies make L's turn 211 peak (27,998) was not traced; the sources in 12.3 are read, not attributed.

## 13. Ticket 5459 (2026-12-10): the take on the x64 pin, with a fast path for `INVALIDATE_OBJECT_SYNC`

Ticket 5459, account B, 2026-12-10 19:44- EST, branch `task-5459-invalidate-fast-path`. Scripts, logs, tests and the
counter patches: [../../perf/evidence/5459/](../../perf/evidence/5459/). Scratch clone `C:/c5-64bit-work/5459/fork`
(a `--shared` clone of the local fork clone, handle identity set by `tools/fork/fork_identity.py`), upstream master and
VP64's `x64-0.1b9-pins` fetched read only (`s01_clone.sh`). Nothing upstream (D344/D346): no PR, issue or comment.

### 13.1 The fork branch `take/upstream-13776-x64` `[C]`

| commit | author | what |
|---|---|---|
| `623567bc1` | | the x64 pin (`deps/dll.lock`, Release-5.5-143) |
| `39a55edc6` | upstream's (#13776, author date kept) | `git cherry-pick 0295e0cfc` without `-x` (no cherry-pick line, D95), the 9 conflict hunks resolved by hand (13.2) |
| `5d869f75a` | upstream's (#13824) | `git cherry-pick e0f9e3811`, clean: `syncReleaseUID` returns when `gDLL` is NULL |
| `49cce2b20` | handle | numbers only: the speed packages' `#line` numbers in the 9 files the picks move (22 numbers: `CvCity.cpp` 4, `CvDealClasses.cpp` 4, `CvDealClasses.h` 2, `CvGame.h` 1, `CvMap.cpp` 3, `CvUnit.cpp` 1, `CvUnit.h` 1, `Lua/CvLuaSupport.cpp` 5; 5423's `renum_wt_5423.py`, `s10_renum.sh`), plus the one `#line` that is not a package block: `CvTeam.cpp`'s `#line 3080` after VP64's observer-team log block, now 3082 (#13776 adds 2 lines to `~CvTeam` above it) |
| `f60fd48a3` | handle | the fast path (13.3) and its own 5 `#line` numbers in `Lua/CvLuaSupport.cpp` |

`renum_wt_5423.py --check` reports 0 numbers to set at `49cce2b20` and at `f60fd48a3`. The take changes, besides the
DLL source, `(1) Community Patch/Gamecore/GamecoreInit.lua` and `GamecorePostProcess.lua` (#13776 builds `Players` and
`Teams` there now), `CvGameCoreDLLUtil/include/CvStructs.h` (`AutoInvalidatedPointer*` gone) and the two clang build
scripts (`CvFractal.cpp` gone). **A DLL of this branch needs its two Gamecore Lua files in the game's VP mod folder**:
with 5.5.1's own files `Players` is never built. The test windows use a copy of the 5.5.1 test game folder with the
take's two files (`s16_gamedir.sh`, `C:/c5-64bit-work/5459/game551`); a release would ship them with the DLL.

### 13.2 The 9 conflict hunks `[C, s02_pick.log, s08_review.sh]`

5349 counted them at the same pin (12.2); the same 9 in 4 files:
- `CvPlayer.h` (2): the pin's `CvReplayTurnData` class (replaces `std::map` as `TurnData`) kept before the class;
  #13776's `class CvPlayer : public UIDSystem::UIDObject<CvPlayerAI>`, its private constructor and destructor with
  `friend class CvPlayerAI` and `getTypeName()` taken; `typedef CvReplayTurnData TurnData` kept in place of upstream's
  `std::map` line.
- `Lua/!CvLuaApi.h` (1): `luaEx_pushtag` takes #13776's `uid_ttag_t` and `(size_t)` cast (the pin's `(UINT_PTR)` was
  the x64 layer's answer to a `DWORD` tag; `size_t` is pointer-wide too) and its `luaEx_pushAux`.
- `Lua/CvLuaGameInfo.cpp` (1): #13776's `pRegisterTypesInfo(ScriptingApiCollection*)` with the pin's sorted insertion
  (types in name order, so `GameInfoTypes` is built the same way by every build) kept around `map.namedValue`.
- `Lua/CvLuaSupport.cpp` (5): #13776 moved the Lua support functions into `namespace LuaSupport { }`. Kept from the pin
  inside it: #13395's deferral (`DeferHook`, `DeferredHookScope` now defined without the `LuaSupport::` prefix) and the
  trade package's `VP64Trade::LockYield()` block in each of the five `Call*`; taken from #13776: everything else
  (`TrackDllFinalizer` and `clearDllFinalizers` are gone upstream: no `__gc` any more; no other caller in the tree).
- The Edit tool emptied whitespace-only lines of these CRLF files (runbook trap, 5322); `s09_tabfix.py` and
  `s12_wsfix.py` put the tabs back, so the hunks differ from upstream only where the pin does.
- No other file of the pin uses a name #13776 removed (`AutoInvalidatedPointer`, `m_PointerList`, `TypeGlobals`,
  `luaVp_pushCreateObject`, `luafsq_`; grep of the take's tree).

### 13.3 The fast path `[C, f60fd48a3]`

- `UID_RECORD` gets `volatile long lua_seen` (x64 record 16 -> 24 bytes; a page of 65,536 records 1.0 -> 1.5 MB;
  x86 stays 16, the field fills the padding before the 8-byte UID).
- `CvLuaDynamicInstance::Push`, the only place the DLL hands a UID to a Lua state (the cached and the new userdata
  alike; contract D's `Push*Instance` and the bridge's encoding go through it), calls `UIDSystem::markLuaSeen(uid)`:
  lock-free, it sets the flag with `InterlockedExchange` when the record still holds that UID.
- `syncAcquireUID` clears the flag under the game-core lock; `syncReleaseUID` reads and clears it with
  `InterlockedExchange` in the same locked section that invalidates the record, and raises `INVALIDATE_OBJECT_SYNC` only
  for a flagged record (after #13824's `gDLL` test and the script-system test, as before).
- `DeferHook` never queues `INVALIDATE_OBJECT_SYNC` (12.1, 12.5): inside a #13395 `DeferredHookScope` it now runs at
  once, before the free, as everywhere else.

**Why the guarantee holds for every object Lua can reach** `[C reasoning]`: Lua code reaches a DLL object only through
a UID userdata, and every such userdata is made by `Push` (the bridge's `DecodeUid` in the server only re-makes a
userdata for a UID the EXE got from a server push). A UID that was pushed before the release has its flag set, and the
flag is read in the release's locked section, so its release raises and waits for Lua in flight, as on #13776. The
races: a push that reads the UID before the release but sets the flag after it lands on an invalid record (its UID
already fails `validObject`, so Lua cannot use it; Lua gets "Object deleted!"); a late mark on a record taken again by
a new object costs that object one extra raise. Neither weakens the guarantee.

**What it does not cover, and why that is no regression** `[C for the pin, I for the effect]`: #13776's unconditional
raise also made the AI wait for an interface Lua call ALREADY RUNNING inside a DLL Lua function that holds a raw pointer
it found in game structures (not through a UID), e.g. a city lookup by ID while the AI frees that city. For an object
never pushed, the fast path drops that wait. The pin has no such wait for any object (master's
`AutoInvalidatedPointer` only cleared the userdata; the raises at GameEvents are the only ordering points, 2.4a of
`upstream-fix-batch-2.md`), and upstream before #13776 had none either, so the fast path keeps #13776's gain for every
object Lua holds and the pin's behaviour for the rest. If the owner wants #13776's full wait back for unpushed objects
too, the cheapest form is an in-flight count of DLL Lua functions (an interlocked increment and decrement in
`protectedWrapperAux`, around its `lua_pcall`, decremented before `lua_error` on every path) and a raise when the
record was seen OR the count is above 0; not built here (an idea for the MC, no ticket).

**The deferral exemption and #13395** `[C, upstream-fix-batch-2.md 2.4a]`: #13395 queues the hooks raised while a city
is captured or destroyed, assuming that the game-core lock the DLL lets go of around a raise is what lets interface
scripts in; 2.4a showed interface Lua takes no game-core lock (a few EXE bindings that build a `CvDllGame` wrapper do).
Raising the sync at once inside the scope therefore lets in only those few bindings for its duration, the same as any
hook there did before #13395, and keeps the sync's purpose (it comes before the free). In 5349's windows 3-7 raises in
19 turns fell inside a scope (12.3).

### 13.4 Tests, written and pushed before the fast path `[C]`

- **Counter build** (scratch branches of the scratch clone, never pushed; `counter-5459.patch`, written once and picked
  onto both arms; `counter-5459-marks.patch` on F only): `syncReleaseUID` reports each release (its UID, its type tag,
  whether `gDLL` and the script system were up) and each raise it makes; `CvLuaDynamicInstance::Push` reports each UID
  it hands out, kept in the counter's OWN set (so the columns mean the same with and without the fast path); `DeferHook`
  reports a queued sync; `markLuaSeen` its first marks (F). `CvGame::doTurn` writes one row of deltas into
  `vp5459-uid.tsv` (and `CvGame::uninit`, the DLL's exit). Arms: **T** = `49cce2b20` (#13776 as merged on the pin) +
  counter (`scratch-5459-counter-take` 78cdd77e5); **F** = `f60fd48a3` (with the fast path) + counter + marks
  (`scratch-5459-counter-fast` f90e632b3).
- **`judge_5459.py`** over a counter file, full turns only (the first `turn` row holds the load): R1 raises ==
  seen_releases every turn; R2 no seen record released unraised (every row); R3 no sync queued (every row); R4 no raise
  for an unseen record. #13776 as merged fails R1 and R4 wherever a record Lua never saw is released, and R3 when an
  object dies inside a deferral scope; the fast path passes all four. `test_judge_5459.py`: 14 offline tests (each
  rule broken alone, both arm shapes, the first-turn exclusion, 7 error paths ending with exit 2) `[L, 14 passed]`.
- **`probe_5459.lua`** (`--lua-probe`, direct mode): a `GameEvents.INVALIDATE_OBJECT_SYNC` listener counts the raises
  that reach Lua; K1 kills a unit of a live major handed to Lua by `Player:Units()` and wants at least one raise during
  the kill and "Object deleted!" from the userdata afterwards; K2 the same for a city of a city state (`CvCity::kill`
  holds a deferral scope); a `PlayerDoTurn` listener prints the raises per turn. Both arms must pass K1 and K2 (the
  guarantee). `luacheck_5459.py` compiles it and runs both outcomes against a fake API `[L, lupa]`.

### 13.5 Results `[L, 2026-12-10 20:13-20:41 EST, workstation, one plain GAP on the MC's GO #39469 and MC-B's #39498]`

Every line, hash and judge verdict: [../../perf/evidence/5459/acceptance.txt](../../perf/evidence/5459/acceptance.txt);
the counter rows `results/vp5459-uid-<arm>-<window>.tsv`, the set-up and teardown rows `results/rows-setup-teardown.txt`
(`s24_rows.py`), the probe lines `results/probe-{T,F}.txt`.

**Builds** (`s17_build.sh`; x64 `fast`, no LTO: functional only, never timed, D107; 5.5 pin stubs; server.exe
`ee255619...` of the pin's PGO template bin):

| arm | source | result | DLL SHA-256 |
|---|---|---|---|
| T | `78cdd77e5` = `49cce2b20` + counter | 1st build stopped at the narrowing gate: exactly #13776's 7 new `-Wshorten-64-to-32` sites (`build-T-gate.log`); 2nd with a baseline COPY that adds them (`s20_baseline.py`, which refuses any other new site): OK, 147 s | `ae4a1aa6...` |
| F | `f90e632b3` = the fast path + counter + marks | 1st build: compile error in the fast path itself (`bLuaSeen` declared inside `DLLLOCK_BEGIN()`'s block and read after `DLLLOCK_END()`; `build-F-compile-error.log`), fixed and the local commit amended `3d735826c` -> `f60fd48a3` (`s21_amend.sh`; never pushed before); 2nd: a link error in the scratch counter only (`build-F-link-error.log`); 3rd OK, 132 s | `fe29e12c...` |
| take | `f60fd48a3`, the branch head alone (no counter) | OK, 132 s; 0 unresolved; narrowing 798 sites, 0 new against the copy, 18 gone | `d0cceefd...` (13,899,264 B) |

**The 7 new narrowing sites** `[C, read]`, all bounded: `CvLuaGameInfo.cpp` `addGamecoreArray("GameInfoActions",
infos.size())` (the action count, hundreds); `CvLuaPlayer.cpp` `lUnitsInSquadAux` `lua_tointeger(L,4)` and `(L,5)` (the
squad number and the DLL's own iteration index, which the aux keeps in its state table); `CvLuaSupport.cpp`
`lua_rawgeti/rawseti(L,..,index)` (a UID record index, below 2^24 by `INDEX_BITS`) and `lua_rawgeti/rawseti(L,tableid,row)`
(an array row below the row count). The 18 gone are the old Lua support code #13776 removed. The repository's baseline is
not changed here: that is the pin move's step (13.6).

**Windows** (`s18_run.sh`, `s23_series.sh`; headless direct mode, `run_server.py`, VP 5.5.1's test database, the game
folder copy with the take's Gamecore Lua, AI logging off): all 8 exit 0, `result: passed`, **Lua errors 0** (so
`GamecorePostProcess.lua` builds `Players`/`Teams` from `Player.GetByID` and the map script's `Fractal.Create` works on
this DLL, direct mode). Raises a turn over the full turns:

| window | T: #13776 as merged, mean / median / max | F: fast path, mean / max | Lua-seen releases a turn (both arms) | judge T / F |
|---|---|---|---|---|
| S, Standard, turns 1-19 | 0.1 / 0 / 1 | 0.0 / 0 | 0 | FAIL (R1, R4: 2 unit deaths) / PASS |
| G, Huge 8 majors, 351-369 | **260.8** / 188 / 654 | **0.0** / 0 | 0 | FAIL (R1, R3, R4) / PASS |
| L, Large 21 majors, 201-219 | **7,104.3** / 7,510 / 27,998 | **0.0** / 0 | 0 | FAIL (R1, R3, R4) / PASS |
| P, G + probe, 351 | 192 | 0 | 0 | FAIL / PASS |

- **T reproduces 5349's counts exactly** (G mean 261, L 7,104, max 27,998, in-scope 7 on G and 3 on L): the take raises
  what 5349 predicted from the pin's destructor counter (12.2's `[I, strong]` is now `[L]`).
- **Both arms play the same game**: every row's `releases` and per-class releases are equal on T and F (the fast path
  changes no game state; it only skips raises).
- **In play no object Lua had seen died in these windows** (direct mode has no interface Lua: Lua pushed 192-210 UIDs in
  the G and L windows, the players, teams and a few more, and 462,143 in S, where the map script walks every plot); so the
  Lua-visible raises a turn are 0 and F's raises are 0. In a game with interface Lua the units, cities and plots the UI
  has handed to Lua will raise when they die (not measured here: 13.7).
- **Load and teardown** (`rows-setup-teardown.txt`): the load's 1,586 (G) / 5,488 (L) releases (deals of the save) raise
  0 on F; the game's teardown 11,529 (G) / 6,542 (L) releases raise 160 / 169 on F (the pushed players, teams, team techs,
  areas and the like); S's teardown raises 4,341 of 4,551 (the map script pushed the plots).
- **The guarantee** (probe, `results/probe-{T,F}.txt`): on both arms K1 (a pushed unit killed from Lua) raises 1 during
  the kill and the userdata answers "Object deleted!" afterwards; K2 (a pushed city of a city state killed from Lua,
  inside `CvCity::kill`'s deferral scope) raises during the kill on both arms (T 2: the city and one unseen object; F 1:
  the city only) and answers "Object deleted!". The counter's set-up row of F-P: 2 raises = 2 Lua-seen releases, 1 of
  them inside a deferral scope, **0 queued** (T-P: 2 queued, raised after the free): the exemption works.
- No timing was taken (the counter build is `fast`, direct mode; the workstation had C: write stalls that day, #38979):
  **no speed claim** is made from these windows. The price of what F no longer raises is 12.4's arithmetic on these counts
  (about 0.05-0.3 s a turn on L at November's per-raise costs) `[I]`.

### 13.6 A PLAN for the take into the pins (the MC's decision; nothing here moves a pin) `[I, from 13.1-13.5]`

1. **Source**: pick the four commits of `take/upstream-13776-x64` (`39a55edc6`, `5d869f75a`, `49cce2b20`, `f60fd48a3`) onto
   the next x64 pin in that order; on a pin other than 623567bc1 run `renum_wt_5423.py --check` (the `#line` numbers) on
   every file the picks touch and redo `CvTeam.cpp`'s observer `#line` by hand (not a package block).
2. **The game's Lua** (a product decision, Large): a DLL with #13776 needs #13776's `GamecoreInit.lua` and
   `GamecorePostProcess.lua` in the player's VP mod folder `(1) Community Patch/Gamecore/`; VP 5.5.1's own files never
   build `Players` with it. So the take can ship only with an installer that also writes those two files (and puts them
   back on removal), or after a VP release that carries them. Before that the take cannot reach players.
3. **Repository at the pin move**: the narrowing baseline (+7 sites of 13.5, -18 gone; `--write-narrowing-baseline` or
   5381's union), `proxy/gen/regen_model.py --write`, the purity re-audit (`Player.GetByID`, `Team.GetByID`, the aux
   methods; runbook "The purity re-audit after a pin move"), the PGO profile retrained (D338), rule A and D24.
4. **Live legs** (10.5 item 2 and 5450's part 2, product path through the proxy and 5348's bridge): `Players`/`Teams`,
   `Fractal.Create`, `pPlayer:Cities()` in a `GameEvents` listener on the core channel, contract D, the UI-Lua mirror;
   and the raises a turn with interface Lua (units, cities and plots the UI handed to Lua), the teardown's raises on a game
   exit or a load over a running game, and the proxy's token table on a long game (10.5 item 4).
5. **i0**: no 32-bit take was made; the x64 and i0 pins carry the same upstream code otherwise, so a pin batch that takes
   #13776 on x64 decides the i0 side too (the same four commits, its own `#line` state).

### 13.7 Not verified

- No interface Lua and no proxy: direct mode only. How many objects the UI hands to Lua, and so how many raises a turn
  remain with the fast path in a real game, is not measured (13.6 item 4).
- The in-flight raw-pointer window for never-pushed objects (13.3) is argued from the code, not exercised.
- No release (LTO, PGO) build, no save written by the take read back on the pin (D239), no D24, no 32-bit build.
- `markLuaSeen`'s races (13.3) are argued, not provoked; no ASan run of the counter or the take.

### 13.8 A draft for the MC, if someone asks for an upstream suggestion (D344: nothing is sent unless asked) `[I]`

Free of internal ids (D95); the numbers are this project's own measurements, stated as such:

> `INVALIDATE_OBJECT_SYNC` is raised once per released scripting UID, and every object of the ten UID classes takes one,
> temporary copies included. Counting destructor runs on a 21-major Large game (turns 200-220) gave about 7,100 a turn
> (up to 28,000), almost all `CvDeal` copies made by the deal AI (`DealList tempDeals(...)`, `CvDeal kDeal = *pDeal`);
> no Lua state ever sees those. Each raise enters the engine's Lua lock. A small change keeps the guarantee for every
> object Lua can reach and skips the rest: a flag in `UID_RECORD` that `CvLuaDynamicInstance::Push` sets (lock-free,
> `InterlockedExchange`) when it hands the UID to Lua, cleared by `syncAcquireUID`, read and cleared by `syncReleaseUID`
> in its locked section; raise only when it was set. Lua can only reach an object through a pushed UID. A copy made by
> the copy constructor gets its own record, unflagged. (A branch with it is available.)
