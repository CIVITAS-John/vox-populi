# Upstream #13894 (multiplayer with Mods-menu mods) under VP64: what it changes, what reaches the server, take or wait

Ticket 5704 (epic 5393's area), account B, impl-5704, 2026-12-17 18:02-18:2x EST, branch `task-5704`. Reading only: no
build, no game run, no product code. Marks: `[C]` read in the pull request, in the fork's source at the pins or in this
repository's code; `[L]` seen live (none here); `[I]` inferred, with what would confirm it. **No EXE address is written
here, and the EXE symbols the pull request adds to upstream's `CvExeAddresses.h` are described by role, not named**
(D202/D218: the pull request is open, so they are not yet in upstream's header; the same rule as
`upstream-13810-terrain-memory.md`). No decompiler text (D83). Nothing was posted upstream (D344, D95).

## 0. In short

1. **What it does** `[C]`: makes multiplayer work with mods activated in the Mods menu (VP "as mods", the *mods form*).
   The EXE turns those mods off at the network launch and when hosting a save; the DLL, in the EXE's process, detaches
   the engine's active mod list around the EXE's own call that would reload the game data, so the EXE sees no change.
   The front-end Lua publishes the host's mods and DLC, makes every player confirm them over hidden room chat, and the
   game browser gets a Mods column (Match / Differ / No) from a key the DLL registers on the engine's lobby. A fifth
   commit hardens the join data's reader (a crash when joining a host on the base game) and adds a marker to it.
2. **For VP64's supported multiplayer (D398: same patch and modpack) almost nothing changes** `[C reading; I: not run]`.
   Every Mods-menu path in the Lua is gated on "Mods-menu mods are active" (`Modding.GetActivatedMods()` non-empty),
   which is false in the modpack form. What remains for modpack players: the browser's Mods column, which under VP64
   shows "?" for every game (section 3.3; join stays enabled), and the join data's new 4-byte marker (section 3.4).
3. **The EXE-access half cannot run in the server** `[C]`: the x64 DLL is built with `VP_OUT_OF_PROCESS`, under which
   none of the new address code compiles, and the mechanism needs the caller's return address inside the EXE, which an
   IPC crossing never gives. A straight take **does not link** without eight out-of-process stubs (section 3.1).
4. **The mods form in multiplayer stays unsupported under VP64** (D398; the fingerprint design marks it `form=mods`).
   With the stubs, the Mods menu's Multiplayer button shows but is disabled with upstream's "BIN_HOOKS off or this version
   is not supported" tool tip: a correct refusal with an imprecise reason, acceptable.
5. **Recommendation: WAIT.** Not now: the pull request is unmerged (ready for review since 2026-12-18 04:43 UTC, no review
   as of 2026-12-19; it was a draft when 5704 read it, corrected 2026-12-19 by ticket 5849), and stacked on upstream master past the pins,
   on #13690 (held, H2: breaks save compatibility both ways; `upstream-dll-takes.md` 19) and #13810 (left out,
   `upstream-13810-terrain-memory.md`). **When it lands:** take it only with the pin move onto a VP release that contains
   it and #13690, plus the eight stubs, a re-cut of 5437's staging-room edits, and one pair run (section 5). Do not build
   a proxy-side port of the keep-mods or lobby-key mechanism (out of D398's scope). **One part deserves its own small
   ticket now** (MC's call): the join-data length guard of commit 5, a crash fix for a VP64 player who joins a host on the
   base game; it applies without #13690 once cut down (section 4).

## 1. The pull request `[C]`

- VoxPopuliTeam/Vox-Populi #13894, "Play multiplayer with the mods activated in the Mods menu", author JohnsterID
  (trusted, D358), opened 2026-12-17 21:08 UTC, **draft, open, no review, no comment** when read (2026-12-17 18:0x EST);
  CI: only "Extract Version" ran (success), the build and Lua checks were skipped. Branch `mods-menu-multiplayer`,
  **head `8199978bab26f0945b53b2abbc637cd3c54b32ba`**, base upstream master `1301e9ec5` (2026-12-14). 18 files, +3274 -11.
  (Since then, read 2026-12-19 20:47 EST by ticket 5849: ready for review since 2026-12-18 04:43 UTC, two more commits,
  **head `35519379f7a314b995935c42c6cb175d6eed937e`**, same base, 18 files, +3503 -11, every CI job a success, still no
  review; the two commits are section 8.)
- Five commits:

  | Commit | Subject | DLL files | Lua / data files |
  |---|---|---|---|
  | `c4d82e776` | Keep the Mods-menu mods through a network launch | `CvDllPreGame.cpp` +5, `Exe/` 4 files +614 | - |
  | `ca9e8e19a` | Play multiplayer with the mods activated in the Mods menu | - | new `ModdedMultiplayer.lua`, `JoiningRoom.lua`, `ModsMenu.lua`, `ModsMultiplayer.lua` overrides; `StagingRoom.lua` +51 -8; texts; `.modinfo`, `.civ5proj` |
  | `2b772a3d5` | Show in the game browser whether a game's mods match | `CvDllPreGame.cpp` +75, `Exe/` 4 files +373 | new `Lobby.lua` / `Lobby.xml` overrides (Mods column); texts |
  | `f5e354905` | Don't confirm mods that the launch would drop | `CvDllPreGame.cpp` +20 -6 | `ModdedMultiplayer.lua`, `ModsMenu.lua`, texts |
  | `8199978ba` | Read the settings of a host that plays the base game | `CvDllNetInitInfo.cpp` +30 -2 | `ModdedMultiplayer.lua`, `StagingRoom.lua` -2 |

- Read with `gh pr view` / `gh pr diff` and `git fetch <upstream> pull/13894/head` into a `--shared` scratch clone of the
  fork (`C:/c5-64bit-work/impl-5704-pr13894/fork`; the diff as `pr.diff` beside it). Nothing pushed or posted.

## 2. What the DLL side does, by part `[C]`

### 2.1 Keeping the mods at the launch (commit 1, refined by 4)

- **The problem** (PR text, confirmed by the code's comments): the EXE's network launch, which every player runs (host,
  LAN, Internet, hot seat), and hosting a saved game both pass the engine's set-active-DLC-and-mods call an empty mod list,
  so the engine turns every Mods-menu mod off and reloads the game data. The engine skips the reload when both lists
  equal the active ones.
- **The mechanism.** `CvDllPreGame::GetDLCAllowed`, `civilizationKey`, `loadFileName` and `Destroy` now pass
  `_ReturnAddress()` to new `Exe::OnPreGame*` functions. The EXE reads `GetDLCAllowed` just before that call and
  `civilizationKey` (launch) or `loadFileName` / `Destroy` (hosting a save) just after. When the return address equals a
  verified call site + the call's length, and the active DLC equals PreGame's allowed DLC (so the engine will not reload
  for DLC), the DLL unlinks the nodes of the engine's active-mod `std::list` (VC9 layout: head node, size) so the list
  reads empty; on the "after" call it links them back, unless the engine changed the list meanwhile (then it logs and
  drops them). A network launch keeps the mods only if the host published its list (the PreGame option `MODMP_MODS`).
- **Writes**: heap fields of the engine's modding object only; no code byte (D228 class: data write, like D136).
- **Guards**: `MOD_BIN_HOOKS`, every new symbol verified by signature or check, `IsReadable` on each node; refusals go to
  `CustomMods.log` through the existing `Refuse`.

### 2.2 The game browser's key (commit 3)

- The host registers a `"mods_hosted"` string (format tag, hash of mods and DLC, count, short per-mod keys, at most 300
  bytes so that a LAN answer stays in one datagram) on the engine's current lobby object through its vtable; each listed
  game's value is read back through another vtable slot. The engine's string type is built by hand as a fixed string
  over a DLL buffer, and the result is freed the engine's way.
- Front-end Lua has no game Lua state, so it reaches this through four **reserved PreGame option names** that
  `CvDllPreGame::GetGameOption` / `SetGameOption` intercept and never store: `MODMP_CAN_KEEP` (1 if the launch can keep
  the mods), `MODMP_LOBBY_MODS=<value>` (publish), `MODMP_LOBBY_READ=<serverID>` (read, returns the length; "nil if this
  EXE cannot"), `MODMP_LOBBY_BYTES=<i>` (three bytes per call).

### 2.3 The address table (commits 1 and 3)

- `Exe/CvExeAddresses.h` +303: **24 new symbols with 16 new run-time checks**, by role: the modding framework's global
  and the offset of its app-side object; the two list offsets in it and the size field; the set-active-DLC-and-mods
  function (with signature); four code sites in the network launch and five in hosting a save (each with a signature,
  used for the return-address comparisons and for the checks that tie the global and the function to them); the network
  proxy's global, its lobby field and three lobby vtable offsets; three engine functions that vouch for those offsets; the
  shared empty-string function of the engine's string class. The free function the read uses already existed.
- **Columns: build 26577625 only** (DX11, DX9, Tablet), as all of upstream's table (`multiplayer-missing-dlc.md` 4.1).
  Build 4390913 is an unknown EXE to it: in-process the feature refuses there.

### 2.4 The join data (commit 5, `CvDllNetInitInfo.cpp`)

- `Read`: the known-players table is now read as a length plus elements, and **left empty when the length exceeds
  `MAX_PLAYERS`**. The PR's reason: the base game's DLL writes one more field (its advanced start points) before the game
  mode and no table, so a CP DLL took other bytes for the table's length and could crash while joining such a host.
- After the number of major civs (added by #13690) a 4-byte marker follows; `Write` always sends it. With the Community
  Patch activated in the Mods menu (`gDLL->IsModActivated(<CP mod id>)`) the number counts only when the marker follows;
  otherwise (modpacks) it is read as before. Earlier builds ignore the marker.

## 3. Under VP64

### 3.1 The x64 line (the server) `[C unless marked]`

- **The define.** Every x64 configuration has `VP_OUT_OF_PROCESS` (`tools/x64-dll/build.py`, `SHARED_PREDEFS`;
  `upstream-13810-terrain-memory.md` 2). At the x64 pin `1ce8dcba5` (`deps/dll.lock`, branch `x64-0.1b10a-pins`)
  `Exe/CvExe.cpp` still has the shape described there: in-process helpers inside `#if !defined(VP_OUT_OF_PROCESS)` (lines
  46-273), the out-of-process branch of `Exe::` stubs (287-378, each `Can*` answering `unsupported_exe` or
  `bin_hooks_off`, each `Try*` through `Refuse`), the in-process definitions after `#else` (378-1230).
- **Cherry-pick onto the pin** (`--no-commit`, scratch worktree, 2026-12-17): `CvDllPreGame.cpp` applies; all five
  `Exe/` files conflict. Every conflict has an empty or one-line pin side: the PR's context holds upstream master code the pin
  does not carry in that form (#13810's terrain functions, #13832; neither commit is an ancestor of the pin), so the conflicts are positional and the PR's own hunks are self-contained.
  The helpers it uses exist at the pin (`IsReadable`, `HasSymbols`, `Refuse`, `ExeSymbols::IsResolved`, the reasons, the
  check kinds, the existing free function's symbol). `_ReturnAddress` is declared for x64 too (`<intrin.h>` in
  `CvGameCoreDLLPCH.h`). The same five files conflict on the i0 pin `99c9aad42`.
- **A straight take does not link** `[C reading; I: not built]`: `CvExe.h` declares eight new functions unguarded,
  `CvDllPreGame.cpp` calls all of them unconditionally, and the PR defines them only in in-process regions. Stubs needed:
  `CanKeepModsAtLaunch`, `OnPreGameGetDLCAllowed`, `OnPreGameCivilizationKey`, `OnPreGameLoadFileName`,
  `OnPreGameDestroy`, `CanUseLobbyMods`, `TryPublishLobbyMods`, `TryReadLobbyMods`. The four `OnPreGame*` must be silent
  no-ops (`civilizationKey` is called often; a `Refuse` line per call would flood `CustomMods.log`), and
  `TryReadLobbyMods` must not log (called once per listed game, as upstream's own comment says). `CanKeepModsAtLaunch` and
  `CanUseLobbyMods` answer like the existing stubs (`MOD_BIN_HOOKS ? unsupported_exe : bin_hooks_off`), with no log.
- **Even compiled, the mechanism could not work in the server** `[C]`: the EXE's `ICvPreGame1` calls reach the server
  through the proxy's generated forwarders (`proxy/model/policy-table.tsv`: `GetGameOption`/`SetGameOption` `sync`;
  `civilizationKey`, `loadFileName`, `GetDLCAllowed` carry `mirror` in the table, but `proxy/src/proxy_hooks_local.cpp`
  answers only `slotStatus`, `civilization`, `playerColor` and `isNetworkMultiplayerGame` locally, so these cross too).
  In the server `_ReturnAddress()` is the server's own dispatch code, never the EXE call site, and the engine's mod list
  lives in the EXE's heap. Nothing in the server could read or write it.

### 3.2 The mods form (VP as mods) in multiplayer `[C reading; I: not run]`

- Today (pin, no PR): upstream's Mods menu hides its Multiplayer button; D398 supports only the modpack form, and the
  fingerprint design (`../07-architecture-decisions/design-2026-12-10-mp-setup-fingerprint.md` 2.1) refuses `form=mods`.
- With the PR and the stubs: `PreGame.GetGameOption("MODMP_CAN_KEEP")` crosses to the server, the stub answers
  `unsupported_exe`, the option reads 0: the Mods menu shows Multiplayer **disabled**, tool tip
  `TXT_KEY_MODMP_CANNOT_KEEP` ("... the Community Patch's BIN_HOOKS option is off, or this version of Civilization V is
  not supported. To play without mods, use Multiplayer in the main menu."). A room entered with Mods-menu mods active
  leaves with the same text. The refusal is right for VP64; the stated reason is not (BIN_HOOKS is on and the EXE is
  known): acceptable for an unsupported form, no VP64 text change proposed.
- **A VP64 port** would have to live in the proxy (the one VP64 module in the EXE's process): hooks on the four PreGame
  methods with the EXE-side return address, the engine list detach, and the 4390913 addresses for every symbol of 2.3.
  It is allowed in principle (data write, D228/D136 class) but outside D398's scope. Not proposed.

### 3.3 The modpack form (VP64's supported multiplayer) `[C reading; I: not run]`

- `ModdedMP.IsActive()` is `#Modding.GetActivatedMods() > 0`; in the modpack form no Mods-menu mod is active, so the
  staging room, joining room and launch take the unchanged route: `ModdedMP.ActivateAllowedDLC` calls the stock
  `Modding.ActivateAllowedDLC`, `CanLaunch` answers true, `HostPublish` / `CheckHost` / the 20 s removal do nothing. The
  PR's own table agrees ("modpack built with this PR, no Mods-menu mods ... both sides reach the map with no errors").
- **The browser's Mods column.** For each listed game the Lua reads `MODMP_LOBBY_READ=<id>`; under VP64 the call crosses
  to the server, the stub refuses, `GetGameOption` returns false, Lua gets nil, and `LobbyCheck` shows **"?"** with
  `TXT_KEY_MODMP_LOBBY_UNKNOWN` ("The mods of this game cannot be compared here. The room checks them after you join.")
  and Join enabled. Upstream's in-process build would show "No". Cosmetic; one crossing per listed game per refresh.
  A proxy-side answer (read the lobby key in the EXE's process) would fix it but needs both builds' addresses for the
  network proxy global and the lobby slots: not worth it (an idea at p1 at most, D275).
- **The join data marker.** Both VP64 sides write it (same DLL, D398). The server reads `ICvNetInitInfo1::Read` from a
  stream crossing; its pull stream answers `AtEnd()` false always (`server/src/remote/srv_rt.cpp`, class `PullStream`),
  so the `!AtEnd()` guards never stop a read there, exactly as for the number of major civs that #13690 already reads
  that way. In the modpack form `IsModActivated(<CP id>)` (a `sync` crossing to the EXE) is false, so the number is
  taken as before whatever the marker reads. `[I]`: a join, a launch and an MP save load on a build with the take
  confirm it (section 5).
- **VP64's own staging-room check (tickets 5436/5437, blocked)** plans five exact-text edits of `StagingRoom.lua` by the
  installer (design 5.2). The PR changes two of their anchors: it adds an `include` to the include block (edit 1) and
  rewrites the start condition of `CheckGameAutoStart` (edit 3, the PR adds `bModsConfirmed`). Edit 5 (first line of
  `OnChat`) still has its anchor, but the PR inserts its own first line there: VP64's check would run before
  `ModdedMP.OnChat`, which is harmless (different chat tags, `~MODMP~ ` and `[VP64 setup`). The installer refuses an edit
  whose old text is not found exactly once, so a VP release with #13894 fails loud, not silent; the edits must be re-cut
  against that release before it is supported.

### 3.4 The i0 line `[C]`

- The i0 pin is in-process; with the PR the feature would run as upstream tested it on 26577625 and refuse on 4390913.
  The i0 DLL does not reach players (it is the stock reference of the tests, `upstream-13810-terrain-memory.md` 3) and the
  test instances run modpacks or VP as mods in single player, so taking it there buys nothing before a pin move.

## 4. The join-data crash guard: a candidate take of its own

- **What it fixes** `[C, PR text and code]`: a CP DLL joining a host on the base game's DLL reads the known-players
  table's length from misaligned bytes; with upstream master that crashed the joining player (the PR's table: "modpack
  ... joining a LAN host on the base game (no mods): master: the player's game crashes while joining").
- **At VP64's pins** `[C]`: `CvDllNetInitInfo::Read` ends with `kStream >> m_aiKnownPlayersTable;` (no length check) and
  has no number of major civs (#13690 is not in either pin). The pin also removed Advanced Start (`8beb4bfbb`), the field
  the PR names as the misalignment's cause, so the same misread is expected `[I: not reproduced]`. (Corrected 2026-12-17,
  ticket 5705: Advanced Start's removal changed nothing here: the field is in the base game's writer, not in ours; the
  misread is shown by the stand-in test in 4.1 `[C]`. In the server the read does not end in a failed allocation: each
  entry pulls more engine bytes through the crossing until the engine gives fewer, then the x64 stream raises
  `std::runtime_error` on the read past the end, 4.1. Was: "pull that many bytes ... then fail the allocation".)
- **The cut-down take**: only the length guard (read the count, keep the table empty above `MAX_PLAYERS`), without the
  marker and without the number of major civs. About ten lines in one file; no wire change for VP64-to-VP64 games (the
  writer is unchanged; a valid length reads the same). `git apply --check` of commit 5's whole hunk fails on both pins
  because its context includes #13690's lines; the guard alone has to be applied by hand.
- **Scope**: joining a base-game host is outside D398's support, but a crash of the player's game is a crash (D223-D225:
  known crash fixes before players; D401: base-game MP bugs may be fixed; D405: crashes are not held at p4). For the MC:
  a small ticket on both lines, with a repro first (a base-game host and a VP64 joiner on oldpc + laptop under MC-B's
  grant, D419), then the guard, then the same run. Corrected 2026-12-19 (4.2 `[L]`): with the guard the joiner
  does not crash and is NOT turned away; it gets into the room. (Was: "would then be turned away by the version check instead of crashing,
  as upstream's table shows"; here only the guard was taken, and the EXE's version check compares the program's version alone.)

### 4.1 Result: the guard on both lines, the misread shown offline (ticket 5705, impl-5705, account B, 2026-12-17 and 2026-12-18); live between two machines in 4.2 (ticket 5779, 2026-12-19)

**The bytes** `[C, read in the fork]`:
- The base game's writer is Firaxis' `CvDllNetInitInfo::Write` as the fork's first commit `84de31bf1` ("Base DLL Files
  (Firaxis)") holds it: after `m_iNumMinorCivs` it writes `m_iNumAdvancedStartPoints` (int), `m_eMode` (4 bytes),
  `m_bStatReporting` (1 byte) and nothing else of the DLL's. **Its constructor never sets `m_bStatReporting`**: the byte is
  whatever the heap held. (The CP side's constructor at the pins does not set it either; it does not matter there, the
  reader reads what the writer wrote.)
- VP64's reader at both pins (x64 `1ce8dcba5`, 5.4.8 `d8c97f749`; `CvDllNetInitInfo.cpp` and `.h` are byte-identical in
  the two) reads after `m_iNumMinorCivs`: `m_eMode` (= the host's advanced start points), `m_bStatReporting` (= the low byte
  of the host's game mode), then the table through FireWorks' `SerializeToSequenceContainer`: a 32-bit count, then one
  element per `push_back`, no bound (only the count `0xFFFFFFFF` is skipped). **The count is (host's game mode >> 8) |
  (the flag byte << 24)**. Corrected 2026-12-19 `[L, 4.2]`: in the host's waiting room the game mode is not set yet (-1), so three of its
  bytes make the count at least 16,777,215 whatever the flag byte is (read live with flag byte 0). This line said "0 when the flag byte
  is 0 and the mode is below 256, else at least 16,777,216": true of the arithmetic, but a host in its room never has such a mode.
- Entry width: `KnownPlayersBitArray` is `uint32` with `MAX_MAJOR_CIVS` 22 (the standard build) and `uint64` with 43
  (`CvDllNetInitInfo.h`). VP64's writer sends `MAX_MAJOR_CIVS` entries (`CvPreGame.cpp` `s_knownPlayersTable.resize
  (MAX_MAJOR_CIVS)`), never more than `MAX_PLAYERS` (64), so the guard never drops a table a VP64 host sent.
- In the server (x64): the pull stream answers `AtEnd()` false and pulls more engine bytes for each entry until the engine
  gives fewer (`server/src/remote/srv_rt.cpp` `PullStream::Ensure`); the x64 `FMemoryStream::ReadIt`
  (`tools/x64-dll/closedlib-stubs/FireWorks/fw_datastream.cpp`) then raises `std::runtime_error("... read past the end of
  the stream")`. The server takes that raise for a failed save read (`srv_rt.cpp` `IsSaveRead`: every method named
  `::Read(FDataStream`), writes one line and ends on purpose with exit 2; the game ends with the patch's popup `[C, L: 4.2]`.
- Whether the stock 32-bit FireWorks writes an uninitialised `bool` as its raw byte or as 0/1 is not known `[I]` (our x64
  stub normalises to 0/1); either way a non-zero byte gives a count of at least 16,777,216, and 0 gives no misread.

**The fix** `[C]`: upstream's length guard alone, by hand (commit 5's hunk needs #13690's lines): read the count into an
`unsigned int`, clear the table, and read the entries only when the count is at most `MAX_PLAYERS`; no marker, no number of
major civs, `Write` unchanged (no wire change between VP64 players). New VP64 branches, author JohnsterID (upstream's
commit `8199978ba`), committer the handle, one commit each, patch ids equal (`0da20c04`):

| Branch | Off | Commit |
|---|---|---|
| `task-5705-join-length-guard-551` | `x64-0.1b10a-pins` `1ce8dcba5` (beta 10's 5.5.1 pin) | `99d570459` |
| `task-5705-join-length-guard-548` | `x64-548-0.1b8h2` `d8c97f749` (the 5.4.8 hotfix line) | `b44478245` |

Pushed 2026-12-17 19:4x EST (`server/evidence/5705/push.log`), identity and privacy check first (`privacy.log`). The
file has no SMALLHEAP `#line` package (no `#line` in it, included by nothing), so no numbers commit. The i0 (32-bit) line
was not given a branch: it does not reach players (3.4); the same commit applies there if the MC wants it.

**Failing first, offline** `[C, stand-in]`: `server/evidence/5705/test_join_guard_5705.py` cuts `CvDllNetInitInfo::Read`
and FireWorks' sequence reader verbatim from the fork at a commit into an MSVC x64 host with the header's member types and
a stream shim with the x64 stub's end rule (or, in the `zeros` mode, a stream that does not stop), built at 22 and 43
majors, and feeds it the base game's tail or a VP64 host's tail, then 0 or 64 bytes more. 2026-12-17 19:3x EST:
- At the pins (both lines, both widths): flag byte 0: count 0, no misread; flag byte 1 or `0xCD` with the stream ending:
  the raise on the first entry; with 64 more bytes: 16 (`uint32`) or 8 (`uint64`) entries taken from the bytes after the
  host's data, then the raise; in a stream that does not stop: a table of 16,777,216 entries (64 MB or 128 MB).
- At the fix commits: the table stays empty in every base case, no raise, the stream stops at the end of the DLL's data.
- A VP64 host's table of 0, 22, 43 or 64 entries: the same at pins and fixes, entry for entry, to the end of the data. A
  count of 65 (no writer sends it): the pin reads 65, the fix keeps none.
- 98 checks pass (`test-steps.txt`); the fix's expectations against the pins fail 20 of them (`test-steps-failing-first.txt`).
- **The x86 (i0) line needs a 32-bit host** `[L, offline, 2026-12-19 06:27 EST, ticket 5817]`: its `SerializeToSequenceContainer` reads the count as
  `ContainerType::size_type`, 4 bytes in the 32-bit DLL and 8 in the test's x64 host. There every base case raises and `base zeros` hangs, at old pin and fix
  alike: the host's fault, not K83. `server/evidence/5817/guard_x86_5817.py` runs the same file in an x86 host: `461a7ac0b` passes, `3892d6efc` fails the same
  10 checks (22 and 43 majors) as the x64 pin `f3ecf56a4`. So the x86 DLL has the fault too, and the guard mends it there.

**At today's pins and built** `[C, offline, workstation, 2026-12-18 17:52-17:56 EST; server/evidence/5705/builds-2026-12-18.txt]`:
`CvDllNetInitInfo.cpp` is byte-identical at the new 5.5.1 pin `f3ecf56a4` (`x64-0.1b10c-pins`) and at `1ce8dcba5`, so the misread
is still there; the fix cherry-picks onto `f3ecf56a4` without a conflict and keeps its patch id (a local commit, not
pushed). The stand-in passes at both pins and the fix commits (122 steps; `test-steps.txt` is now this run), and the
fix's expectations fail 20 steps at the pins (failing first). x64 `build.py --config fast --shorten` with the guard on
`f3ecf56a4` (5.5.1) and on `d8c97f749` (5.4.8): 0 errors, 0 unresolved symbols, 0 new narrowing sites, each. **The guard is in
no pin yet** (2026-12-18; for the pins since then see 4.2): it goes into each line's next pin batch (the MC's, D223).

**The live repro** was not run by 5705; it ran on 2026-12-19 (4.2). Of the three obstacles named here then, one stands: Steam's INTERNET
list filters on `assets_hash` and `game_version` (`../06-tooling-and-workflows/multi-client-on-one-machine.md` 13.3 row 3, 5429 job 3 `[L]`), so a
base-game host is expected not to be listed to a VP64 joiner there `[I]`. LOCAL NETWORK works with oldpc as host ([mp-transport.md](mp-transport.md)
6.3), and a modpack copy hosts on the base game while its `VP_MODPACK` folder is moved aside (4.2).

### 4.2 Live between two machines: the fault every time, the guard, and what the guard does not do (ticket 5779, impl-5779, account B, 2026-12-19)

Setup `[L]`: LOCAL NETWORK, EXE 26577625 on both machines. Host: oldpc, the modpack copy tb2-551mpk with `VP_MODPACK` and its `cache` folder
moved aside by a rename, so the game runs on the base game's DLL (EUI stays installed). Joiner: the laptop, tb1-551mpk with the released
0.1b9h1 for VP 5.5.1. One waiting host for D, P1 and P2; a second host start for S. Rule written first (`server/evidence/5779/README.md`),
results in `server/evidence/5779/results-2026-12-19.md`.

| Arm | Joiner's x64 DLL | What happened `[L]` |
|---|---|---|
| D | f3ecf56a4 + the guard + one log line | mode read as 0, flag read as 1, **table length 16,777,215**, limit 64; in the host's room for 60 s |
| P1 | 0.1b9h1's own (pin cd49e5a20, no guard) | 0.06 s after the joining screen opened: `LOUD: save-read: the DLL threw a C++ exception ... in ICvNetInitInfo1::Read(FDataStream &) (FMemoryStream::ReadIt: read past the end of the stream)`, server exit 2, the game ended, the patch's popup ("The 64-bit server crashed, so the game had to end.") |
| P2 | release DLL of b44ba16e5 (the guard as 7f9a17a52) | no stop, no box; in the host's room for 60 s, Ready accepted |
| S | as D; the host presses Ready | both enter the game, on **two different maps**; 4 min at turn 0, no message, no box, no stop |

- **The fault is not now and then.** The length is (host's mode >> 8) | (next byte << 24). The host's mode in its waiting room is -1 `[I, from the
  arithmetic: low byte 0xFF read as the flag, three bytes 0xFF as the length's low bytes]`, and the byte that follows was 0 in all three
  readings (D once, S twice). A join in the room therefore meets it whatever that byte is. A mode below 256, which 4.1 took for the usual case,
  was never seen.
- **The joiner is not turned away** `[L; C for the reason]`. The DLL's GUID in VP is the base game's own (`MOD_DLL_GUID` {BF9BF7F0-...}), both
  sides print the same App version and GameCore in `net_message_debug.log`, and no `version mismatch` event came.
- **What the joining player can see**: the lobby row says DLC "Yes" like any other; in the room the joiner's list shows "No Tech Brokering" and
  "Enable Vassalage", which the host's own room does not list. No warning.
- **S: one lobby, two games.** Each machine runs its own map script: start plots (12,17) and (46,19) on the host, (43,14) and (44,27) on the
  joiner; 6 lakes against 2; every logged city-state plot differs (`Lua.log`, "Map Script"). The out-of-sync check said nothing in 4 min at turn 0.
  Nobody ended a turn: what the first turn change or a resync does is **not known**.
- **So the guard ends the stop, not the mistake.** Refusing such a join belongs to the setup check (5436, 5437,
  `../07-architecture-decisions/design-2026-12-10-mp-setup-fingerprint.md`). Its rule 5.2 refuses on the host's side only; here the host
  is the side without the patch, so the joiner needs its own refusal.
- **Where the DLL knows it, for the refusal (5836)**:
  - Function: `CvDllNetInitInfo::Read(FDataStream&)` (`CvDllNetInitInfo.cpp`), on the JOINER's side, at the guard's test `uiNumKnownPlayers <= MAX_PLAYERS`: 16,777,215
    read against 64 `[L]`. The base game's data ends with 9 bytes (advanced start points 4, mode 4, flag 1); VP64 reads them as mode 4, flag 1, length 4 `[C]`.
    The joiner's `m_eMode` is therefore the host's advanced start points (0 read) `[L]`.
  - When, by S's `net_message_debug.log` and `Lua.log` `[L]`: **twice**. First during the joining screen: after `NetRegister` of both sides (+0.03 s),
    before `ConnectedToNetworkHost`'s "connection complete" (+0.08 s) and before the staging room opens (+0.22 s). Second at the launch: 0.30 s after `NetStartLaunch`,
    0.05 s before `NetLaunchGame`. A refusal at the first read comes before the player sees the room.
  - The host's side never knows: it is the base game, and it reads nothing from the joiner's table `[I]`.
  - A length over 64 is a sure sign: a VP64 host sends `MAX_MAJOR_CIVS` entries or an empty table `[C]`. A length of 0 is NOT a sign of a good host: a base-game
    host whose mode is below 256 and whose next byte is 0 would give it `[C, arithmetic]`; never seen here.
  - **A popup** from there: possible `[C]`. The read runs inside a served call in the server; a raise there already ends in `SaveReadThrew`, exit 2 and the
    patch's popup (P1 `[L]`), with a text for crashes. A plain sentence needs its own reason on that path, or a flag the proxy reads after the call. `Read`'s
    own return value is the way taken (4.3): the EXE drops it. (Was, the same day: "no way out yet: what the EXE does with `false` is not known".)
  - **A refused Ready**: possible in the DLL alone `[C]`, not tried: `CvPreGame::setReady` takes the local player's Ready only when `canReadyLocalPlayer()` is true
    (`CvPreGame.cpp`), so a flag set at the read and tested there would hold it. VP's tool tip then names a missing DLC (design note 5.3), so it needs its own text,
    and the flag must be cleared when the player leaves the room. Whether the host can start all the same is not known.
- **Where the guard is** `[C, git blobs of CvDllNetInitInfo.cpp]`: not in cd49e5a20 (0.1b9h1, 0.1b9h2), f3ecf56a4 or d8c97f749 (the 5.4.8 hotfix line); in pin batch 4
  on both lines (5817: x64 7f9a17a52 in b44ba16e5, x86 e69c460c1 in 461a7ac0b). The 5.4.8 line gets b44478245 only if a 5.4.8 hotfix is made.
- **Not proven here** (the ordinary VP64-to-VP64 join with the guard on both sides was run live with 5836, section 4.3): the
  INTERNET list; the 43-civilization build; any turn after turn 0 of S.
- **Stopping such a host**: a base-game host in a started game answers no Lua. Since ticket 5839 (2026-12-20) `cli.py stop` ends it after 60 s of still
  save folders (`[C]`, offline tests; `run-and-drive-the-game.md` 16). Until then it took "only the base game's DLL loaded" for the front end and ended
  with rc 6; `server/evidence/5779/submit5779.sh stop-nolua` (the harness's `stop_nolua.py`) was the stop for it.

### 4.3 The joiner is told, and never plays on silently (ticket 5836, impl-5836, account B, 2026-12-19)

**What the player sees.** In the host's room, at the first read, the patch's popup opens, one sentence: "The host of this multiplayer game does not run the same
patch and modpack as you: please leave this game, because you and the host would play two different games." The game stays open: the player goes Back and can
join another room. When the player stays and the host starts the game, the second read ends the game before a map is made (exit code 3), with: "The host of this
multiplayer game does not run the same patch and modpack as you, so the game was ended before you and the host could play two different games." Both popups show
only the sentence and the report's path, with the buttons Open folder and Close: no Remove button (the patch off would not help), no request to send anything.

**How it works** `[C]`:
- **DLL, both lines** (fixes layer, `server/evidence/5836/x64-join-answer.patch` and `i0-join-answer.patch`, the same patch id; for the next pin batch):
  `CvDllNetInitInfo::Read` answers **false** when the length is above `MAX_PLAYERS`, with one line in `CustomMods.log`. It answered true for every input before.
  What is read and what is sent do not change.
- **The EXE drops that answer.** In build 4390913 the handler of the net init info (90 bytes, read in the decompiler) takes an object, calls `Read` and goes on to
  the next step whatever it returns; its caller drops `Commit`'s answer too. The same 90 bytes (its two calls masked) are in build 26577625 exactly
  once. So `false` is harmless in the 32-bit game and free as a sign for the proxy. (4.2 said "what the EXE does with `false` is not known".)
- **The proxy** (`proxy/src/proxy_join_guard.{h,cpp}`) has a hook on `ICvNetInitInfo1::Read` and `Commit`. Read refused and `CvPreGame::gameStarted()` false: report
  (stage `multiplayer-host`, code `base-game-host`) and popup, the game goes on. Read refused and the game started, or the host's own "started" taken over by the
  Commit after a refused Read: report, popup, end. The order Read then Commit is the key, not the object: the EXE takes a new wrapper for each call.
  No message, interface or protocol number changes; a good Read costs one test of a bool.
- **Once per room, not once per process**: a hit while the popup of an earlier one is still open, or less than 5 s after one was started, raises no second
  window; any later one does. A server that is gone answers nothing (a default `false`): that is told apart and stays with its own failure route.

**Where it is hit** `[L, 5779's arm S]`: twice, in the room before its screen opens and at the launch, as 4.2 says. No other call of `Read` was seen in 60 s in a room.

**What is not touched**, by the test `[C]` (`server/evidence/5836/test_join_guard_5836.py`, the DLL's own text in an x64 and an x86 host, 22 and 43 major civilizations):
tables of 0, 22, 43 and 64 entries answer true at the pins and at the fix, entry for entry. A host on an older patch version (tag 0.1b9h1) is read the same: its `Write`
is the same text as today's. A player's own room, a hot seat game and a loaded multiplayer save go through the same two functions with this DLL's own writer, so
their length is 0 or `MAX_MAJOR_CIVS` `[C]`.

**The 32-bit (x86) DLL** has the same commit: the read is stopped as before, `false` goes to the EXE, which drops it, and the only trace is the line in
`CustomMods.log`. There is no popup, because there is no proxy. That DLL reaches no player of VP64 (it is the reference of the identity checks); a stock 32-bit VP
player who joins a base-game host has upstream's own DLL, with the crash of K83.

**Limits**:
- The sign is the length alone. A base-game host whose game mode is below 256 and whose next byte is 0 sends a length of 0 and is **not seen** `[C, the test's row
  "mode 0 and flag 0"]`; in a new game's room the mode is -1 `[L, three readings]`. A base-game host that loaded a save was not tried `[I]`.
- It says "base game", not "another version": two VP64 players on different versions or mod sets are the setup check's case (5436, 5437).
- "Started" is the DLL's own flag. An earlier game of the same process does not leave it set: the Multiplayer screen calls `PreGame.Reset()` when it opens `[C,
  MultiplayerSelect.lua]`, but not while the Reconnect button is shown; there a left-over flag would give the end at once instead of the popup in the room `[I]`.
- A refused Ready (4.2's other way) was left out: a flag in the DLL that the room must clear, and the popup already says what to do.

**Proofs**: live, oldpc (the base game, LOCAL NETWORK) and the laptop (this build over 0.1b9h1), EXE build 4390913 `[L, 2026-12-19]`: popup 1 in the room, closed, the room
works; Back, the same host joined again: popup 2; the host starts: the joiner's game ends with exit code 3, 0.4 s after the read, popup 3, with no `NetLaunchGame` and
no map. An ordinary game of two players on this build (tiny, 3 turns): both sides pass, the turn digest equal over turns 0 to 3, no popup, no line of the guard.
Details: `server/evidence/5836/results-2026-12-19.md`. Offline: `proxy/tests/join_guard/test_join_guard.py` 27 of 27, and 8 of 8 in its
failing-first form (the pin's DLL: silent); `test_join_guard_5836.py`; D24 tiny pass. **Not proven live**: the end at `Commit` (a host whose game had already started
when the player joins; unit test only), hot seat, a loaded multiplayer save, a host on 0.1b9 itself, EXE build 26577625, the INTERNET list, the 43-civilization build.

## 5. Recommendation and what a take needs

**WAIT** for upstream's merge; take it only with the pin move that brings #13690 (a VP release tag that contains both,
since #13690 is held for save compatibility, `upstream-dll-takes.md` 19). Then:

1. The pin moves onto that release (upstream's Lua and texts arrive in the players' modpack with it; VP64 ships no VP
   Lua of its own here).
2. **Eight out-of-process stubs** in `Exe/CvExe.cpp`'s `VP_OUT_OF_PROCESS` branch (3.1): silent `OnPreGame*` and
   `TryReadLobbyMods`; `CanKeepModsAtLaunch` / `CanUseLobbyMods` like the existing ones; `TryPublishLobbyMods` through
   `Refuse`. Plus #13810's four stubs if that pin also carries #13810 (`upstream-13810-terrain-memory.md` 5).
3. **Re-cut 5437's staging-room edits** 1 and 3 against the release's `StagingRoom.lua` (3.3), and the installer's own
   Lua-fix anchors (`tools/installer/vp_own_fixes.py`) checked against it, as for every VP release.
4. **One pair run** on oldpc + laptop (D419) with the take's build: LAN join, launch, a few turns, an MP save load, a
   late join; plus one look at the Mods menu with VP as mods (button disabled with the tool tip) and at the browser
   (column "?", Join enabled). Epic 5393's `run_pair.py` / `twomachine.py` cover the pair.
5. Nothing of the PR goes to the proxy. No EXE address of it enters VP64's tables.
6. (Added 2026-12-19, ticket 5849, for head `35519379f`, section 8.4.) In the run of step 4 and on the harness's
   mods-form instances: the first open of the Mods menu after the pin move may renumber `cache\Civ5ModsDatabase.db` and
   activate the mods a second time (one more proxy boot); look once with VP plus one mod that changes the same data, and
   expect no new stubs and no new staging-room anchors from these two commits.

Not to do: a proxy port of the keep-mods mechanism or of the lobby key (3.2, 3.3), and any take into the i0 line ahead
of the pin move (3.4).

## 7. Another route to the same end: the log manager's vtable (schnetziomi5's comment, 2026-12-18; ticket 5705 for 5704)

Source: the comment of 2026-12-18 17:33 EST on #13894
(<https://github.com/VoxPopuliTeam/Vox-Populi/pull/13894#issuecomment-7855210598>), read only; the code was never published,
so nothing of it has been read or run. Marks as above; **[A]** = the author's own claim, not checked by us. The PR's
head is unchanged (`8199978ba`, still a draft).

**What it is** [A]: the EXE's function that sets a game's active DLC and mods (the one whose reload throws the Mods-menu mods
away at a network launch, 2.1) calls, right at its start, a virtual function of the EXE's single log manager object. He gave
that object a copy of its vtable with that one function replaced; the replacement looks whether the call comes from the
set-up function, and if so cleans up that function's frame and returns to its caller, so the set-up never runs;
otherwise it goes on to the real function. The object is an export of the EXE, so he needed no EXE address. He did not
publish it because the order in which mods load was not predictable; today's launcher modpacks are reproducible, and he
argues for shipping VP as a modpack only.

**What our tools say about it**
- The object is reachable without an address `[C]`: the exports `GetLogFileMgr` and `PeekLogFileMgr`
  (`../02-exe-internals/addresses.md`, engine objects) return it; it is a small heap object made on first use and deleted at the
  EXE's shutdown. `PeekLogFileMgr` was called live in build 26577625 `[L]` (`../02-exe-internals/new-exe-live-mechanism-check.md` 1).
- A swapped vtable pointer in a heap object is a data write, so a base-product tool under D228, not a "Full EXE
  Optimizations" extra `[C, the rule]`. The same class of write on another engine object held through 50 AI turns on 26577625
  `[L, the same table]`. The copy is our memory; the EXE's own vtable in `.rdata` is not touched.
- **Our proxy does nothing with this object** `[C, grep of proxy/src and proxy/include, 2026-12-18]`. The x64 DLL's log calls go
  to the server's own log manager (`server/src/srv_ifaces.cpp` `SrvLogFileMgr`) and never reach the EXE's. Under VP64 the swap
  would have to be made in the EXE's process, so in the proxy (as 3.2 says of the PR's mechanism).
- The proxy is unloaded when the mods are turned off (`proxy-design.md` 38, 39) `[L]`, while the log manager lives to the EXE's
  end `[C]`: a swap that is not undone before the unload leaves the EXE calling freed memory at its next log line `[I]`.

**Compared with #13894's route**

| | #13894 (2.1 to 2.3) | the log manager route |
|---|---|---|
| What it changes | heap fields of the engine's mod list, for the length of one call `[C]` | the vtable pointer of one heap object, for as long as it is in place [A] |
| What the EXE then does | runs its own function, which sees nothing to change and takes its own early exit `[C, the PR's text and code]` | never runs the function: our code returns in its place [A] |
| EXE addresses | 24 symbols, for 26577625 only; 4390913 refused `[C]` (the browser's column, not the mod keeping, needs several of them) | none for the object, on both builds `[C: both have the exports]`. But knowing that the caller is the set-up function, and undoing its frame, need facts of that build: where its code is, what it has saved and built at that point, how it returns `[I]`. How he finds the caller is not said |
| Telling the launch from the other uses | nine verified call sites `[C]` | not said. The same function also runs at boot, when mods are activated and when they are turned off (`../02-exe-internals/load-sequence.md` 2, the `SetActiveDLCandMods` rows `[L]`), and those must not be ended `[I]` |
| On an unknown build | refuses, with a log line `[C]` | a wrong frame layout corrupts the stack: a crash, not a refusal `[I]`, unless the code is checked first |

**What ending the call early skips** besides turning the mods off `[L for the steps, load-sequence.md 2; I for the consequence]`:
everything the function does: the database rollback and the mods' data, the reload of the game DLL, the database cache, the map script
scan, the unit library load and the audio reload. When the active set is already right, all of that is wanted gone (it is also the
tens of seconds of the activation). When it is not, for example when the room allows other **DLC** than the player has active, the
game starts with the wrong set and nobody is told. #13894 keeps the mods only when the active DLC equals the room's `[C]`; a
log manager version would need the same check, and the author does not say whether his had it.

**Unknown**: his code; which log function it replaces; whether the function really logs first on both builds (stopwatch.log has a
line for it `[L]`, which fits, but we have not looked); how it behaves with CEG on 4390913 (the product's own heap writes run clean there `[L, the same live check, run O1]`,
this one was not tried); whether another thread logs while the frame is being undone.

**What it means for D398** (multiplayer is the modpack form only): **nothing changes.** Either route would only make it
*possible* for the mods form to reach a multiplayer game without the reload. Neither brings what D398 rests on: every player
having the same mods, in the same order, and a check of it before the start (the check planned in 5436 refuses the mods form).
The author's reason for not publishing is that same point, and his preference is D398's: modpack only. If the mods form were
ever wanted, #13894's route is the safer base `[I]`: the EXE's own code runs to its own end, and every site is checked.

## 8. The load-order commits (head `35519379f`, ticket 5849, 2026-12-19)

Ticket 5849, account A, impl-5849, 2026-12-19 20:45-20:55 EST, branch `task-5849-reread-13894-load-order`. Reading only:
`gh pr view`, `gh api` of the two commits' diffs and of the PR's comments; the fork clone's `CvDllNetInitInfo.cpp` at
`f3ecf56a4` (same `Read` field order as today's pin `e90b3913f`, which adds only 5836's answer, `deps/dll.lock`); the
modpack copy `F:/c5-instances/c5h-551-mpk`. No build, no game run. Nothing posted (D344, D95). Marks as above; **[A]** =
the author's claim, not checked by us.

### 8.1 What came in `[C]`

- The reply: JohnsterID, 2026-12-19 19:55 UTC (14:55 EST), answering schnetziomi5's load-order point (section 7) and
  calling it a real gap. His test [A]: two installs with the same mod files but a different install history applied two
  mods that change the same value in opposite orders, so played with different values, and the PR's check (mods and
  versions, not order) let both into one game.
- `383acc2e4` "Activate the mods in the same order on every computer": `ModsMenu.lua` +128 (CP's override) and the
  `.modinfo` md5. **Lua only.** The cause, by the commit text and code comments: the EXE applies activated mods in the
  RowID order of `Mods` in `cache\Civ5ModsDatabase.db`, which is the order this machine first saw each mod; a declared
  dependency does not reliably reorder them [A for the EXE's behaviour; not checked in our decompile]. The fix, in the Mods
  menu's show handler (inside `pcall`): `ATTACH` the mods database through the front end's `DB.Query` (folder from
  `PRAGMA database_list`), read `Mods`, `ModProperties` (Name) and `ModRelationships` (types 1 and 2), compute one order
  (enabled mods first; a mod after the enabled mods it depends on or refers to; otherwise by name, then ID, then version,
  byte order; then the not-enabled mods by name), rewrite the RowIDs in one transaction (`+1000000`, then 1..n), read the
  rows back, and only if they stuck and `Modding.GetEnabledModsByActivationOrder()` now differs, call
  `Modding.DeactivateMods()` then `Modding.ActivateEnabledMods()` once. Author's claim [A]: CP + VP alone (with or without
  the EUI files) keep the same order, so no second activation and the same game data; overlapping mods get one winner on
  every machine, in single player too, possibly another winner than before.
- `35519379f` "Check that the mods load in the host's order": `ModdedMultiplayer.lua` +114 -19, two texts, the
  `.modinfo`. **Lua and text only.** The host publishes one more PreGame game option per mod, `MODMP_M<i>_P` (its place
  in `GetEnabledModsByActivationOrder`, 0 when unknown); the hash a player sends and the lobby value's hash now include the
  order (`|` then the IDs in load order, or `?` when unknown); a player with the same mods in another order leaves the room
  with `TXT_KEY_MODMP_ORDER_MISMATCH` ("go back to the list of mods and press Next"), `Lua.log` lists each moved mod's
  place; the browser's tool tip gets `TXT_KEY_MODMP_LOBBY_ORDER`, and `LobbyCheck` accepts the hash with or without the
  order (a host that could not publish it).
- **No DLL file, no `Exe/` file, no `StagingRoom.lua` change** in either commit (`gh api .../commits/<sha>` file lists).

### 8.2 Can VP64 players (the modpack form, D398) meet the order fault? No `[C for the files; I for the EXE's load path]`

- The fault lives in the Mods-menu activation: the RowID order of `Civ5ModsDatabase.db`. The modpack form activates no
  Mods-menu mod (`Modding.GetActivatedMods()` empty, section 3.3), so `ModdedMP` stays off and nothing is ordered at run time.
- The modpack carries the result of the mods' data already merged: on `c5h-551-mpk` (`Assets/DLC/VP_MODPACK`), `Override/`
  holds 587 XML files, 585 of them empty (they blank the base game's files of the same name) and `CIV5Units.xml`
  (23,845,600 bytes) one `<GameData>` with 802 `<Table>` definitions and their rows (it starts with `AICityStrategies`'s
  schema), plus `CIV5Units_Mongol.xml` (7,292,162 bytes, the texts as `<Language_en_US>` `<Replace>` rows); `MPModsPack.Civ5Pkg` has only a `GameplaySkin` over `Mods` and `UI`. So whatever order the mods
  were merged in was fixed when the modpack was built `[C, the files]`; that the EXE loads the data from this dump and not
  from the mods' own SQL under `Mods/` is `[I]` (the standard modpack mechanism; not traced in our decompile).
- Two VP64 players are in one game only with the exact same modpack (D398), and the planned setup check hashes the whole
  modpack root, the dump included (`../07-architecture-decisions/design-2026-12-10-mp-setup-fingerprint.md` 2.3 field 3).
  Two modpacks built in different mod orders either have equal bytes (same data) or differ and are refused there.
  **So the order fault needs no VP64 measure in the modpack form.**
- Side effect in the modpack form `[C reading; I: not run]`: the PR adds `ModsMenu.lua` to CP's `Core Files/Overrides`
  (`import="1"`); today's modpack has no such file (CP's `.modinfo` on `c5h-551-mpk` does not list it). A modpack built
  from a release with the PR would carry it under `Mods/`, which the package's `GameplaySkin` scans `[I]`, so a modpack
  player who opens Mods and presses Next would run the renumbering on `Civ5ModsDatabase.db`; with no mod
  enabled there the enabled list is empty before and after, so no second activation, at most one rewrite of the RowIDs of
  disabled mods.

### 8.3 Does the host's order message meet 5836's join guard? Same carrier, no overlap `[C]`

- The new `MODMP_M<i>_P` values are PreGame game options. Game options travel in the join data:
  `CvDllNetInitInfo::Read` reads `m_aGameOptions` (a counted sequence) well before `m_iNumMinorCivs`, `m_eMode`,
  `m_bStatReporting` and the guarded `m_aiKnownPlayersTable` (fork `f3ecf56a4`, the same order at `e90b3913f`). So the
  order message rides in the setup line 5836 reads, but in an earlier counted field: more options move nothing the guard
  tests, and the guard's sign (a table length above `MAX_PLAYERS`, section 4.3) is unchanged.
- The two never fire for the same host: 5836 fires on a host on the base game's DLL, which has no CP Lua and publishes no
  `MODMP_*` option; the order check runs only between players with Mods-menu mods (`ModdedMP.IsActive()`), which VP64's
  modpack players are not. A VP64 modpack player in the room of an upstream mods-form host is, as before the new commits,
  removed by that host after 20 s for sending no hash (section 3.3); 5836 stays silent there: that host writes a real table, and #13690's number of major civs
  and the marker come after it (commit `8199978ba`'s `Read`), where VP64's reader stops.
- Under VP64 `PreGame.SetGameOption` crosses to the server (`sync`, section 3.1), so the extra options would be stored in
  the server's PreGame like the PR's other `MODMP_*` options; nothing new in the proxy's policy table.

### 8.4 What it changes for our MP rule and for the next pin's take

- **D398: unchanged.** The commits are upstream's answer to the point section 7 ends on (same mods, same order, checked
  before the start), for the mods form only. VP64 keeps refusing the mods form in network games (`form=mods`) and keeps
  its own check in 5436/5437; nothing here is a reason to support the mods form.
- **The take (section 5): no new stubs, no new EXE symbol, no new staging-room anchor** (no DLL or `StagingRoom.lua`
  change). Still the eight stubs and the re-cut of edits 1 and 3. The installer's own Lua fixes do not touch
  `ModsMenu.lua` or `ModdedMultiplayer.lua` (grep of `tools/installer`, `proxy/src`, `server/src`, `tools/release`: no hit).
- **One new behaviour to look at when it lands** `[I]`: in the mods form (single player under VP64, and the harness's
  mods-form test instances), when a machine's order differs from the new one, opening the Mods menu calls
  `DeactivateMods` and `ActivateEnabledMods` once. Under VP64 that is the proxy's unload and a second boot (path B), the
  same cycle as the Mods menu's Back then Next, which works since ticket 0805 (`proxy-design.md` 38, row 1 `[L]`: second
  boot, new run folder, `SetActiveDLCandMods` 36.85 s). Expect one extra run folder and about 37 s at the first open on such
  machines; a harness check that counts boots or run folders could see it. Added as step 6 of section 5.
- **Game data in the mods form** may change once for players whose mods overlap (another winner) [A]; with CP + VP alone,
  none [A]. A comparison across that pin move on an instance with overlapping mods names it.
- The `DB.Query` used for the `ATTACH` is the EXE's own front-end binding (`ui-lua-lock-holds.md` 6.1: `DB.Query` is the
  EXE's C function over the database module); the product proxy hooks nothing there (that section's hook was the
  measuring scratch build only), so the write runs on the EXE's connection, as upstream tested it `[C reading]`.
- **No ticket proposed**: nothing to do before the pin move; the one check is folded into the take's list (section 5,
  step 6). #13896 (`upstream-13896-one-dll-43-civs.md`) contains #13894; its re-read should take the new head into account.

**Not verified**: the EXE's RowID-order rule and the dependency claim (the author's, not decompiled here); the claim that
CP + VP alone keep their order; how the modpack's dump is loaded (`[I]`); any live run of the new Lua.
