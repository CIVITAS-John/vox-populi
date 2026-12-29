# The multiplayer setup fingerprint: fields, hash, carrier, refused start (design, ticket 5435)

Ticket 5435 (T6a-1 of epic 5393; `architect-2026-12-08-multiplayer-supported-epic.md` section 5.9, the owner's idea of
2026-12-08), written 2026-12-10 15:14-16:3x EST by impl-5435 (account A) on branch `task-5435-setup-fingerprint-design`
from main 2ea9f21bd. **A design: no code, no game run.** Inputs were source reading (this repository, VP 5.5.1's
modpack files as installed on test copies, the DLL source of the pin read-only copy
`C:/c5-64bit-work/keep/pins-5.5/src-x64-a2627c8ac/`) and read-only file listings of test instances.

Marks: `[C]` checked by this ticket in the file named on the line; `[C, by <file>]` recorded by another ticket, cited and
not re-checked; `[L]` measured by this ticket on the workstation (date and instance named); `[I]` inferred or proposed,
with what would confirm it. Nothing here is `[L]` of a game: no game was started. No EXE address is written. Line
numbers of `StagingRoom.lua` are those of Vox Populi Release-5.5.1's modpack copy
`Assets/DLC/VP_MODPACK/Mods/(1) Community Patch/Core Files/Overrides/StagingRoom.lua` (2,128 lines) on test copy
`c5h-551-mpk`.

**Built 2026-12-23 (ticket 5436, part 1): section 11 says what stands in the code and where it differs from the text below.
Where the two disagree, section 11 is current.**

## 1. Result

- **Five fields, each its own hash** (section 2): (1) the VP64 build: the patch's own files; (2) the game DLL in use (the
  x64 DLL the server loads); (3) the modpack: every other file under the modpack's folder, minus a short exclusion list;
  (4) the options that change the simulation (empty until ticket 5434 names them); (5) the EXE build, for information
  only. One SHA-256 per field over a sorted list of `relative path, size, SHA-256` lines, sent truncated to 16 hex digits.
- **The exclusion list is short and proven** (section 3): two installs of one VP release (VP 5.5.1, 2,747 files,
  285,346,481 bytes) are identical file for file [L]; what differs per machine by design is the compositor's `Logs/`
  folder inside the modpack [L, a 5.4.8 copy], and two ini files beside the proxy that the helper or the player edit
  (`vpproxy.ini`, `shell_composite.ini`) [C]. **No persistent hash cache**: the installer gives its files one fixed
  time stamp, so a size-and-time cache could miss a changed file; hashing the whole pack takes 2.1-6.6 s on a test copy
  [L], in a background thread, started when the first network lobby asks.
- **The carrier is a chat line** (section 4). The R1 note's joiner carrier does not exist: the DLL's pregame has no
  per-player named option, and `sendPlayerOption` is an in-game player switch (a hash and a bool) [C]. Game options travel
  only from the host to the joiners [C]. Chat travels both ways, in the staging room and in the game, through the EXE's
  own netcode, and a stock peer sees the line, which tells that player what is wrong.
- **The refused start needs the patch's own interface Lua in the staging room** (section 5): the proxy cannot read chat
  in the front end and cannot stop the host's Launch button of a loaded game. Proposed: one new Lua file of the patch,
  `VP64SetupCheck.lua`, included by Vox Populi's `StagingRoom.lua` through five exact-text edits made by the installer
  (the route of the patch's own Lua fixes, `tools/installer/vp_own_fixes.py`), always on. The proxy computes and compares;
  the Lua sends, reads, shows and refuses. No EXE byte is written (D228).
- **The same file covers an MP save load and a late join** (section 6): the game's in-game interface holds a hidden copy
  of the staging-room context [C], so the check runs in the game too; a late joiner who differs is kicked by the host's
  check. The D118 stop before turn 1 stays as the backstop.
- **Decisions for lead-5393 and the MC** (section 9): the carrier (chat), the always-on edit of a Vox Populi file, the kick
  at a late join, no persistent cache. Tickets 5436 and 5437 refined with exact touches in section 8.

## 2. The fields and their exact definitions

### 2.1 The modpack's root

- **Root** = the Vox Populi modpack folder that holds the running proxy: from the proxy's own path
  (`GetModuleFileNameW` of the proxy's module, as `vp_buildid.h` does [C]) `...\Assets\DLC\<pack>\Mods\(1) Community
  Patch\CvGameCore_Expansion2.dll`, the root is `...\Assets\DLC\<pack>\`, the folder that holds the `.Civ5Pkg` file
  (`MPModsPack.Civ5Pkg` in the VP modpack; its `GameplaySkin` scans `Mods` and `UI` [C, the file on `c5h-551-mpk`]). The
  folder's own name is not hashed. The proxy folder (`<root>\Mods\(1) Community Patch\`) and the x64 folder
  (`x64_dir`, default `VP64` beside the proxy, `proxy_pack.h` [C]) are found the same way.
- **Mods form** (proxy under `...\MODS\`): not the supported form for network games (the epic note's section 4; VP's
  Modpack Maker exists for multiplayer, `docs/INSTALL.md` 2c [C]). The proxy then hashes the proxy folder
  (`(1) Community Patch`) only, and field 3 carries the marker `form=mods`; a mods-form player and a modpack player differ
  in field 3 and are refused [I, proposal].

### 2.2 The hash construction (one rule for fields 1-3)

- (Replaced by 11.2: links are read through, and paths are hashed in lower case.) Walk the folder recursively; regular files only; a reparse point (link or junction) is not followed and is listed as
  `<path>\tlink\t-` (the project never makes them, AGENTS.md section 4; a player's is still visible).
- Relative path with `/`, case as stored; sorted by the UTF-8 bytes of the lower-cased path (Windows paths are
  case-insensitive), the original bytes breaking a tie.
- Per file: SHA-256 of the content. One line per file: `<path>\t<size>\t<sha256 hex>\n`.
- Field hash = SHA-256 of `vp64-setup-v1 <field name>\n` followed by the lines. The full lines are kept in memory for the
  session, so a mismatch can be explained file by file (section 7).
- Why a list of per-file hashes and not one stream over "paths and contents" (the note's wording): the result is just as
  exact, and two machines' lists can be compared file by file to name what differs. The construction was used for the
  measurement of section 3 [L].
- A file that cannot be read gives the field the value `error` with the path and the Windows error in the log; `error`
  never equals anything (D118: loud, never silent).

### 2.3 The fields

| # | Name in the line | Definition | Source in the code [C] |
|---|---|---|---|
| 1 | `b` (build) | The rule of 2.2 over the patch's own files: the proxy image; every file under the x64 folder (`VP64\`: `VP64Server.exe`, `CvGameCore_Expansion2_x64.dll`, the three x64 libraries, `manifest.json`, `purity.tsv`, `release-options.txt`, beta 8's payload [C, the take's payload `C:/c5-64bit-work/5381/take/prov/payload/std`]); and beside the proxy `vp64helper.exe`, `shell_composite.dll`, `shell_composite.sha256`, `VP64-LICENSE.txt`, `VP64-NOTICE.txt`, `VP64SetupCheck.lua` (new, section 5), each when present. Paths relative to the proxy folder. Shown to people as a label: the manifest's `built.tools_commit` cut to 9 digits, `local` added when `built.origin` is set (D338) | `vp_buildid.h` (proxy image SHA-256, already computed for the first log line); `proxy_pack.h` `Manifest` (`toolsCommit`, `forkCommit`, `buildOrigin`) |
| 2 | `d` (DLL) | SHA-256 of the game DLL that plays: on the 64-bit path the file server.cfg's `dll=` names (with `pack=1` the manifest's `x64_dll.file`, whose SHA-256 the boot's pack check already computed and compared; no second read). Also in field 1: field 2 is kept separate so that a report names the DLL directly, and for layouts without a pack (`pack=0`, test layouts) | `proxy_pack.h` (`kHashMismatch` check), `proxy_rt_logic.cpp` `X64DllName` [C, by `installer-notes.md` 15.1] |
| 3 | `m` (modpack) | The rule of 2.2 over the root, leaving out field 1's files and the exclusion list of 3.3. Covers `MPModsPack.Civ5Pkg`, `Override/`, `UI/`, every mod folder under `Mods/`, the player's own 32-bit VP DLL kept as `CvGameCore_Expansion2_x86.dll`, and every Vox Populi file the patch's installer changed (its Lua fixes and own edits, the staging-room edit of section 5) | section 3 |
| 4 | `o` (options) | SHA-256 of the sorted lines `<Section>.<Key>=<effective value>\n` of the options ticket 5434 classifies as changing the simulation or its call order, with the values the proxy and the server actually use (file value or built-in default). Until 5434 delivers its list: `-` (ticket 5436's acceptance; lead-5393 on the thread: never a guessed candidate list, section 9) | `proxy_options.h` (`ReadSet`), `docs/OPTIONS.md` |
| 5 | `x` (EXE) | The EXE build as the proxy knows it: `26577625`, `4390913`, or `unknown-<PE stamp>`. **Information only: never refuses** [I: whether two EXE builds can share a lobby is not known; an EXE difference is named in the verdict when another field differs] | `ProxySession::IsKnownExe` (`proxy_lua.cpp` `ExeGetBuildName` uses it) |

The compare order, and so the word a mismatch is named by: no line, `off`, `error`, field 1, 2, 3, 4. Only the first
differing field is named ("different VP64 build" already implies a different x64 DLL).

## 3. The exclusion list, proven by listing (read-only, 2026-12-10 15:36-15:37 EST)

### 3.1 How it was measured

`hash_pack.py` (a scratch script in the session's temporary folder, not committed: it opens files for reading
only) walked `<instance>/install/Assets/DLC/VP_MODPACK`, hashed every file twice, then checked sizes and
modification times only, and compared instances file by file. Run through
`quietlock.py run --light --who impl-5435`; the lock was free, two other heavy jobs were registered (a unit-test suite and
a full `provision.py verify` of `c5h-551-a` on C:). The workstation had restarted at about 15:10, so the first pass is the
first read since the restart unless another process had read the same files (not known).

No test instance has the VP64 patch installed persistently (none has `Mods/(1) Community Patch/VP64/` or an install
record in its `My Games\VP64\install\` [L, listing of all 16 instances]); the patch's files are laid for a run and
removed after it. So the patch's own per-machine files are taken from the installer's source and the beta 8 payload
(3.3), not from an installed copy.

### 3.2 Results [L]

| Instances (VP release, drive) | Files | Bytes | Compare | First pass | Second pass | Size-and-time check |
|---|---|---|---|---|---|---|
| `c5h-551-mpk` / `c5h-551-mpk2` (5.5.1, F:) | 2,747 / 2,747 | 285,346,481 each | **identical**: no file only on one side, no content difference; both lists hash to `1c1772f2...` | 2.86 s / 2.79 s (100-102 MB/s) | 2.52 s / 2.08 s | 0.28 s / 0.20 s |
| `c5h-55-mpk` (C:) / `c5h-55-mpk2` (F:) (5.5; used for the patched multiplayer runs of ticket 5125) | 2,743 / 2,743 | 284,183,552 each | **identical** (`6d9c0f03...`) | 4.22 s / 4.04 s (67-70 MB/s) | 2.49 s / 2.33 s | 1.73 s / 0.25 s |
| `c5h-mpk` (F:) / `c5h-new-mpk` (C:) (5.4.8) | 2,725 / 2,724 | 288,796,925 / 288,792,138 | `Logs/shell_composite.log` (11,955 B) only on `c5h-mpk`; `Mods/(1) Community Patch/CvGameCore_Expansion2.dll` differs | 5.00 s / 6.60 s (44-58 MB/s) | 2.58 s / 3.01 s | 0.27 s / 0.35 s |

- The 5.4.8 pair's DLL differs because each test copy carries a different 32-bit test DLL laid by provisioning, not by
  a player's install (the 5.5.1 copies carry a 12,446,208-byte DLL where the release's is 10,267,648 bytes:
  `instance.json` `dll` [C]). Not a per-machine difference of a release install.
- `Logs/shell_composite.log` under the modpack root is the compositor's log: the proxy sets `VPSHELL_OUT_DIR` to the
  folder before the last `\MODS\` of the compositor's path, which in the modpack form is `<root>\Mods\` -> `<root>\Logs\`
  [C, by `installer-notes.md` 15, ticket 0620]; dated 2026-11-21 on `c5h-mpk` [L, listing].
- Hashing speed: SHA-256 of a memory buffer runs at 1,374 MB/s in the same Python [L]; the file passes run at 44-137 MB/s,
  so the cost is the 2,700-odd file opens and the disk, not the hash. The instance folders have Defender exclusions
  (COMMON rule 15); a player's machine whose scanner checks each opened file may be slower [I].
- Size of what a player's machine hashes: the 5.5.1 modpack's 283,167,921 bytes in 2,747 files (the release's, from
  `instance.json` `modpack`) plus beta 8's payload beside the proxy, 16 files, 38,484,784 bytes [C, the take's payload],
  of which the proxy replaces VP's DLL (whose 10,267,648 bytes come back as the kept `CvGameCore_Expansion2_x86.dll`):
  about 322 MB in about 2,763 files after an install (the two ini files of 3.3 are left out).

### 3.3 The exclusion list (relative to the root, compared case-insensitively)

| Path | Why it differs per machine | Evidence |
|---|---|---|
| `Logs/` (the whole folder) | the compositor's log and the farm guard's records (modpack form) | [L] 3.2; [C, by `installer-notes.md` 15] |
| `Mods/(1) Community Patch/vpproxy.ini` (the proxy folder's) | `vp64helper on/off` writes `mode=` and `failed=`; the install record treats it as the `ini` kind for that reason | [C, by `installer-notes.md` 9 table and 13.2] |
| `Mods/(1) Community Patch/shell_composite.ini` | the player may edit it (picture settings), the compositor re-reads it live, and removal leaves an edited copy | [C, by `installer-notes.md` 12.4b] |
| `<x64 dir>/run/` | the run root of layouts before ticket 2606; the modpack form writes runs under My Games now | [C, by `diagnostic-report.md` 3 table] (defensive) |
| any `*.log`; `Thumbs.db`, `desktop.ini` anywhere | written by tools or by Windows Explorer, never by an install [I]; not seen on any test copy | defensive |

Outside the root by construction, so never hashed: `VP64Options.ini` (beside `config.ini`, field 4 carries what matters
of it), the run folders and logs (`<My Games>\Logs\VP64\`), the install record and backups (`<My Games>\VP64\install\`),
saves, `config.ini`.

**Not covered** (stated, not hidden): other DLC folders, among them EUI (`Assets/DLC/UI_bc1`) and VPUI
(`Assets/DLC/VPUI`), where the patch's installer may put one fixed file each (`VPUI\FrontEnd\LoadMenu.lua`,
`UI_bc1\GameSetup\PopulateUniques.lua` [C, beta 8's `vpfix.tsv`]); the game's own files; loose mods in the mods form.
These change the interface, not the simulation [I]; the epic note's 5.9 already leaves files outside the modpack out.

### 3.4 No persistent cache (a correction of the epic note's 5.9)

(Accepted by the MC, #39102. As built: nothing on the disk; a cache in memory for the session, 11.2.)

The note proposed caching by file sizes and times. **Rejected:** the patch's installer gives every payload file one fixed
time stamp (`FIXED_MTIME`, [C, by `installer-notes.md` 12.4b]), so two builds whose proxy (or any file) has the same size
would look unchanged to such a cache; a cache would also need a file of its own in My Games and a removal step. The whole
pack takes 2.1-6.6 s here [L]; the hash runs in a background thread of the proxy, started by the first request of a
network lobby (section 5.3), so a single-player session never pays it. The epic note's line "cached by file sizes and
times" is replaced by this paragraph [I, for the lead and the MC to accept].

## 4. The carrier

### 4.1 What can carry a value between machines before turn 1 [C]

| Carrier | Direction | Fit |
|---|---|---|
| Named game option (`CvPreGame::SetGameOption(name, int)`) | **host to joiners only**: the host's `s_GameOptions` vector goes to each joiner in the net init info and is set there (`CvDllNetInitInfo.cpp` 35, 168, 205, 253 [C, pin copy]; `idea-0458-third-extras-category.md` 4.1 [C, by]) | the joiners' fingerprints cannot come back; integer values only (a SHA-256 needs eight options); the value also lands in the save's pregame |
| Per-player named option in the pregame | none: `CvPreGame.cpp` keeps per-game options and the bool vector `s_multiplayerOptions`, no per-player named option [C, `grep -i PlayerOption` of the pin copy] | **does not exist**: the R1 note's 3.5 joiner carrier ("a player option of its own player") is not available in the staging room |
| `sendPlayerOption` / `ResponsePlayerOption` | each player, in the game only | `CvDllNetMessageHandler::ResponsePlayerOption(PlayerTypes, PlayerOptionTypes, bool)` (line 830 [C]) sets a `CvPlayer` switch: a 32-bit key and one bit, after the game started; it also enters the save. Not usable in the staging room |
| Player-info strings (nickname, custom leader and civilization names) | each player, broadcast by `Network.BroadcastPlayerInfo()` | shown to every player as names; misuse |
| **Chat** (`Network.SendChat`) | **every player to all, or to one player** (`Network.SendChat(text, team, player)`, EUI `DiploCorner.lua` 242 [C]); in the staging room and in the game; received by every context's `Events.GameMessageChat(fromPlayer, toPlayer, text, targetType)` (`StagingRoom.lua` 1914, 1942 [C]) | **chosen.** A line of up to 255 characters (the chat box's `MaxLength`, `StagingRoom.xml` 528 [C]); the resync notice of ticket 5125 already travels this way [L, by `multiplayer-missing-dlc.md` 4.4] |

So M6 of the R1 note (that a player option or pregame option of an unknown name reaches every peer) is no longer needed
for the marker: its joiner half has no carrier at all, and the host half is not used. The R1 note's 3.5 marker is taken
over by this design (the epic note says so for T6a); `design-2026-12-08-mp-real-sync-checks.md` 3.5 should point here
(not in this ticket's touches; asked of the MC, section 9).

### 4.2 The line

(As built: one more field, `u=`, before `x=`; 11.3.)

```
[VP64 setup v1] <label> b=<16 hex> d=<16 hex> m=<16 hex> o=<16 hex or -> x=<EXE build>
[VP64 setup v1] off
[VP64 setup v1] error <one word: build|dll|modpack|options>
```

About 110 characters, ASCII. 16 hex digits (64 bits) of each field: enough against honest mismatches, which is the
purpose (the epic note: no protection against a player who wants to cheat). `off` is sent by a machine whose patch files
are installed but switched off (`mode=off`: the proxy forwards everything to the 32-bit DLL [C, `proxy_rt.cpp` 1444, 3578], so its
`RegisterScriptLibraries` hook does not run and the Lua finds no `VP64Setup` table [I], section 5.2). The version tag `v1` lets a later
format be told from this one: an unknown version is "different VP64 build".

### 4.3 Who sends and reads, with files and functions

| Side | Where | What |
|---|---|---|
| Proxy | `proxy/src/proxy_setup_fp.cpp/.h` (new) | the walk and hashes (2.2), the background thread, the line (4.2), parse and compare, the per-session table of peers, the log lines (7) |
| Proxy | `proxy/src/proxy_lua.cpp`, in the `RegisterScriptLibraries` hook beside `ReplaceExeTable` | a global table `VP64Setup` set in the registration state, which the EXE copies into every UI context (`proxy-design.md` 24.2 B1 [L, by]): `Line()` (starts the hash; returns the line, or `nil, "pending"`), `Compare(line)` (returns the verdict word and the EXE note), `Seen(playerID, verdict)` and `Launch(allowed, why)` (log and the backstop's table). Main thread only (`not_ui_thread` otherwise, as the `Exe` answers) |
| Server | none | the fingerprint is not game state; D80/D144 keep everything but the DLL and the world renderer in the EXE's process, and the proxy has every input (its path, the pack, the options). This moves the work out of ticket 5436's drafted `server/src/srv_mp_fingerprint.*` |
| The patch's interface Lua | `VP64SetupCheck.lua` (new file of the patch, shipped beside the proxy; included by VP's `StagingRoom.lua`, section 5) | sends this machine's line when the staging room shows and whispers it to each human who connects later; reads every `[VP64 setup` line in `OnChat`, asks `VP64Setup.Compare`, keeps a per-player state (equal, differs, off, error, waiting), shows the verdict, refuses (section 5) |
| A stock peer (no patch, or VP64 before this feature) | VP's own `StagingRoom.lua` | sends nothing; shows the VP64 machines' lines and verdicts as ordinary chat ("<host>: [VP64] <name>: no VP64 patch ...") |

Message count: each VP64 machine sends one line to all on entering the staging room and one whisper per later arrival;
N humans give N lines plus one per arrival and machine. Lines are consumed by the Lua on VP64 machines (not shown in
the staging room); in the game, EUI's or VP's `DiploCorner.lua` shows them as chat (only at a late join; section 6).

## 5. The refused start, without an EXE write

### 5.1 How the staging room starts a game [C, `StagingRoom.lua`]

- **A new game starts by itself**: `CheckGameAutoStart` (1249-1276, the condition at 1264) starts a 10-second countdown when `m_bLaunchReady`
  (every slot ready: 869-871 for the others, 1082-1085 for the local player) and the teams and player count are valid
  and everyone is connected; at zero the host's `OnUpdate` calls `LaunchGame` (218-237), which calls
  `Matchmaking.LaunchMultiplayerGame()` (260-269). There is no Launch button for a new game.
- **A loaded multiplayer game**: the host's Launch button is shown when `PreGame.GetLoadFileName() ~= ""` and needs
  only everyone connected (`UpdateDisplay` 1219-1243); its callback is `LaunchGame` (271).
- **Ready**: `OnReadyCheck(bChecked)` (377-380) calls `PreGame.SetReady(local, bChecked)` and broadcasts. The DLL refuses
  the local player's ready while `canReadyLocalPlayer()` is false [C, by `multiplayer-missing-dlc.md` 3].
- Chat: `OnChat` (1914-1940) shows a line only while the context is not hidden and the sender has a name; it is the
  listener of `Events.GameMessageChat`. `OnChat(playerID, -1, text)` is also how VP shows local notices (1170, 1197).

### 5.2 The proposal: five exact-text edits of `StagingRoom.lua` and one new file

Made by the installer on Vox Populi's own file (Release-5.5.1's exact bytes), on the route of the patch's own Lua fixes
(`tools/installer/vp_own_fixes.py`: each edit's old text must occur exactly once, else the fix is refused; backed up and
restored by hash), **but not behind the Lua-fixes box**: the check is part of the patch, like the proxy. Vox Populi's
files are GPL-3.0 like this repository (`vp_own_fixes.py` header [C]); the file is not one of the game's (D83).

1. After the include block (4-9): `include( "VP64SetupCheck" );` (the new file defines one global table, `VP64Check`, in
   the staging room's environment; `include` finds files by name in the game's file system, which scans the modpack's
   `Mods` folder [C, the `.Civ5Pkg`; the EXE's DLC scan found `VP64\CvGameCore_Expansion2.dll` there, `installer-notes.md`
   14.9]).
2. First line of `LaunchGame`: `if VP64Check and VP64Check.RefuseLaunch() then return; end` (covers the countdown's call
   and the Launch button of a loaded game).
3. In `CheckGameAutoStart`, the start condition gains `and not (VP64Check and VP64Check.RefuseLaunch())`, so no countdown
   begins while a refusal stands (the countdown text would otherwise run to zero and do nothing).
4. First line of `OnReadyCheck`: when `bChecked` and `VP64Check.RefuseReady()`, uncheck the box and return; the local
   player cannot ready while a human differs, so a stock host cannot auto-start with a refused VP64 joiner either.
5. First line of `OnChat`: `if VP64Check and VP64Check.OnChat(fromPlayer, toPlayer, text, eTargetType) then return; end`
   (consumes `[VP64 setup` lines; everything else goes on as before).

`VP64SetupCheck.lua` (the patch's own, GPL-3.0): runs only in a network game (`PreGame.IsMultiplayerGame()` and not
`PreGame.IsHotSeatGame()` [I: names as Civ V's PreGame library has them; `IsHotSeatGame` is used at 257 [C]]); without
the global `VP64Setup` (patch switched off) it sends `off` and refuses nothing locally; it shows each verdict once
through the staging room's own `OnChat(playerID, -1, text)`; on the host it also sends each verdict once to all (so a
stock player reads why); it listens to `Events.MultiplayerGamePlayerUpdated`, `Events.ConnectedToNetworkHost`,
`Events.MultiplayerGamePlayerDisconnected` (all used by the same file [C, 1174-1204]) to know who is connected.

**Refusal rule** (the epic note's 5.9): the host's start is refused while any connected human (taken or observer slot)
differs, is `off`, `error`, or has sent no line; "no line" is named after 20 s [I, tunable] and blocks at once. A refused
`LaunchGame` shows one local line naming the players and fields. The verdict text, for example
`[VP64] <name>: different modpack - every player needs the same VP64 patch and modpack; the game will not start.`
(names on screen only; the log uses slot numbers, section 7). Player-text rules of ticket 0859 apply (no internal ids).

### 5.3 Why the proxy alone cannot, and why there is no EXE write

- The proxy could answer `ICvPreGame1::canReadyLocalPlayer()` false and refuse `setReady` for the local player (both are
  DLL interface calls it already forwards [C, by `multiplayer-missing-dlc.md` 3]). That blocks a new game's auto-start,
  but (a) VP's tool tip then says "another player is using a DLC that is not installed", (b) the host's Launch button of
  a loaded game does not ask the DLL at all [C, 1228-1229], and (c) above all the proxy cannot read the peers' lines:
  chat reaches Lua listeners, not the DLL, and the proxy's Lua bridge reaches only the in-game context, from Lua calls of
  DLL functions (`proxy-design.md` 24.2 [C, by]). Kept in reserve, not proposed.
- No EXE byte, no EXE data write: everything is Lua (a Vox Populi file edited by the installer, a new Lua file) and the
  proxy's own C functions registered into Lua, the pattern of the proxy's `Exe` table (ticket 0765). D228 holds.

### 5.4 Risks of this route

1. **That the registration's globals reach the front-end contexts.** Shown for the 152 in-game environments (24.2 B1
   [L, by]); the staging room of the front end not yet [I]. First check of ticket 5436, through the Lua channel, before
   any other code: `VP64Setup` visible in the `StagingRoom` environment of the front end and of the in-game copy. If it is
   not: the Lua takes the line from a named game option the proxy sets locally before the lobby (readable by
   `PreGame.GetGameOption` in Lua), and compares in Lua.
2. **Another mod's `StagingRoom.lua`.** The edit is made only on VP's exact file; otherwise the installer names the file
   on its last page (as for its Lua fixes) and the machine has no check (it then sends nothing and is "no VP64 patch" to
   the others: loud, correct as to the rule).
3. **A new VP release changes the anchors**: each edit's old text must occur once, or the installer build refuses
   (`vp_own_fixes.py`), so it is found at build time, not by players.

## 6. The check at a multiplayer save load and at a late join

- **Loading a multiplayer save** goes through the same staging room (`PreGame.GetLoadFileName() ~= ""`), and the Launch
  button calls `LaunchGame` (edit 2). The fingerprint is compared between the machines now present, not with the build
  that made the save (D239: every build of one VP version loads every save of that version).
- **The in-game copy of the staging room** [C]: the game's own `InGame.xml` (base game and both expansions) holds
  `<LuaContext FileName="Assets/UI/FrontEnd/Multiplayer/StagingRoom" ID="StagingRoom" Hidden="1"/>`, and VP's
  `InGame.lua` shows or hides it (1319). The file system resolves the name to VP's override [I: VP's staging-room
  changes are seen in the front end, ticket 0864; the in-game resolution is the same rule]. So `VP64SetupCheck.lua` also
  runs in every network game: `OnChat` (edit 5) is the `GameMessageChat` listener even while the context is hidden; it
  only does not draw.
- **A late join**: the joiner's own machine shows the staging room with its hot-join popup (`OnHotJoinStarted` 276-282)
  and runs the check there; the machines in the game see the arrival by `MultiplayerGamePlayerUpdated` and whisper their
  lines to the joiner, who sends its line to all. On a difference the host's check sends the verdict to all and calls
  `Matchmaking.KickPlayer(playerID)` (the game's own kick, `ConfirmKick.lua` 22 [C]) once the joiner's line differs or
  20 s pass without one; a VP64 joiner that sees the host differ leaves by itself. Kicking is new behaviour that the
  owner's words do not name: a decision for the lead and the MC (section 9); the alternative is the D118 stop of the whole
  game on every machine.
- **The backstop, before turn 1** (ticket 5437): at the first `ICvGame1::Update` of a network game
  (`ICvPreGame1::isNetworkMultiplayerGame()`, as `proxy_resync.h` asks [C, by `multiplayer-missing-dlc.md` 4.3]), the
  proxy ends the game through the D118 report (`ProxyRtInt::MixedLobbyStop`, `proxy_rt.cpp` 2606 [C]) when its table says
  that a human player present at the launch differed or sent nothing (a stock host's Launch button can start a game the
  VP64 joiners refused). When the check never ran in this session (no `VP64Setup.Line()` call: an edited `StagingRoom.lua`
  missing), one LOUD line and no stop; R2's stop at the first sync check remains for a stock peer (ticket 5367).

## 7. The log lines (all in `vpproxy.log` of the run folder)

**This is the design's form, not the built one: the lines part 1 writes are in 11.1** (2026-12-23). The launch and backstop
lines below are 5437's and not built.

`vpproxy.log` is copied into the diagnostic report (every `*.log` and `*.txt` of the newest run folder, up to 256 KB
whole, else head and tail) and its last 64 KB into the error report [C, by `diagnostic-report.md` 3]. Lines (no
nicknames, no paths outside the scrubbed forms; slots are numbers):

```
setup: fingerprint v1 b=<16> d=<16> m=<16> o=<16|-> x=<build> label <label>; files <n> (<bytes> B) in <s> s; parts <part>=<8> ...
setup: player <slot> <equal | differs: <field> | off | error <field> | no line after <s> s> (exe <same|other build>)
setup: launch refused: <slot list with fields>      |  setup: launch allowed: <n> humans equal
setup: LOUD: backstop: game ended before turn 1: player <slot> <reason>
setup: LOUD: the staging-room check is not installed (no VP64Setup.Line() call before this network game)
```

`parts` are the field-3 hashes of each top-level part (`Mods/(1) Community Patch`, `Mods/(2) Vox Populi`, each other mod
folder, `Override`, `UI`, the root's files), so two players' logs name the differing mod folder without a file list.
When this session saw a field-3 difference, the proxy also writes the full list as `setup-files.txt` in the run folder
(about 2,764 lines; it travels in the diagnostic report, head and tail when above 256 KB). Triage (the epic note 5.9):
a multiplayer report is worked on when all players' `setup: fingerprint` lines are equal.

## 8. Tickets 5436 (T6a-2) and 5437 (T6a-3), refined

(Split 2026-12-23 by MC-B: 5436 part 1 = compute, log, compare, section 11; the sending and reading Lua file and the
installer's edits come with 5437.) **5436, compute, log and carry** (8 h): touches `proxy/src/proxy_setup_fp.cpp`, `proxy/src/proxy_setup_fp.h` (new),
`proxy/src/proxy_lua.cpp` (the `VP64Setup` table), `proxy/tools/rt_tests/setup_fp_unit.cpp` and
`proxy/tools/test_proxy_setup_fp.py` (new; the pattern of `test_proxy_pack.py` / `pack_unit.cpp`, the proxy's
toolchain and MSVC ASan), `proxy/lua/VP64SetupCheck.lua` (new: the send and read half and the per-player state; no
refusal yet), `tools/installer/vp_own_fixes.py` and `tools/installer/vp_lua_fixes.tsv` (edits 1 and 5 for
Release-5.5.1), `tools/installer/build_installer.py` (the new Lua file in the payload beside the proxy; the own edit
outside the box), `tools/installer/tests/` (payload and edit tests), `tools/instances/provision.py` (`set-proxy` lays
the Lua file and the edits on a test copy and restores them by hash, so that `run_pair.py` games have the check),
`research/07-architecture-decisions/design-2026-12-10-mp-setup-fingerprint.md` (as built). First step: risk 5.4.1's
check. Acceptance as drafted, with "carried by the chat line", "server" replaced by "proxy", and the measured cost of
the first hash on a whole installed pack.

**5437, check, refusal, load and late join, cases** (8 h): touches `proxy/lua/VP64SetupCheck.lua` (refusal, verdict
lines, kick), `tools/installer/vp_own_fixes.py` and `vp_lua_fixes.tsv` (edits 2, 3, 4), `proxy/src/proxy_setup_fp.cpp/.h`
(the backstop table), `proxy/src/proxy_update.cpp` (the backstop at the first `Update` of a network game),
`proxy/src/proxy_rt.cpp` (the stop's player text beside `MixedLobbyStop`), `tools/export/player_texts.py` allow-list if
its check needs it, `tools/mp/oracles/fingerprint.py`, `tools/mp/tests/test_fingerprint_cases.py`. Live cases as drafted
(equal; one changed modpack file; another VP64 build; patch off; plus a stock peer and a late join if `run_pair.py`
supports it). The player texts (`docs/BETA-TESTERS.md`, `docs/INSTALL.md`) are the MC's T0 follow-up.

Not in either: Vox Populi 5.4.8 (no more 5.4.8 builds, D407); the mods form (2.1).

## 9. For lead-5393 and the MC to decide

1. **The carrier: chat** (4.1), not the R1 note's options. Recommended: it is the only path in both directions before
   turn 1.
2. **An always-on edit of Vox Populi's `StagingRoom.lua`** plus a new Lua file of the patch (5.2). Recommended: no other
   place can read the peers' lines in the lobby or stop a loaded game's Launch button without an EXE write.
3. **The host kicks a late joiner who differs** (6). Recommended over stopping everyone's game.
4. **No persistent hash cache** (3.4), correcting the epic note's 5.9.
5. **Field 4 before ticket 5434**: `-` (as drafted) or the note's three candidates.
6. **The proxy computes, not the server** (4.3), so ticket 5436's drafted `server/src/srv_mp_fingerprint.*` and
   `server/tests/mp/` are replaced by the proxy files of section 8.
7. The R1 note's 3.5 to point here (outside this ticket's touches).

Asked of the MC on the ticket thread (#39093, 2026-12-10 15:46). **lead-5393's view (#39095, for the MC's decision):**
agrees with 1, 2 (always on, the epic's core behaviour, no ini key under D255; shipping a changed VP file is the MC's
call), 3 (kick only the differing joiner, with the loud line), 4 and 6; for 5, field 4 stays `-` until 5434 lands
(never a guessed candidate); offers to add the pointer of 7 on the lead's branch. The MC's answer is not in yet.

## 10. Not verified

- Every statement about a live lobby: that `VP64Setup` reaches the front-end staging room (5.4.1); that the in-game
  staging-room copy resolves to VP's override and receives chat while hidden; that a whisper reaches only its target; that
  `KickPlayer` works on a hot-joining player; the 255-character limit for `Network.SendChat` called from Lua (the limit
  read is the edit box's).
- The per-machine status of the patch's own files on a real install (taken from the installer's source, 3.3; no test copy
  had the patch installed).
- The first-pass times as "cold": the files may have been read since the 15:10 restart by another job.
- A player's machine: other disks, other virus scanners; the 2.1-6.6 s range is this workstation's.

## 11. As built, part 1 (ticket 5436, 2026-12-23, impl-5436)

`proxy/src/proxy_setup_fp.h/.cpp`; tests `proxy/tools/test_proxy_setup_fp.py` with `rt_tests/setup_fp_unit.cpp`; outputs and
the desk place's script in `server/evidence/5436/`. **No game was started with it.** Marks as above;
`[L]` here means measured on the workstation outside a game.

### 11.1 What stands and what does not

- Built: the walk, the hashes, the background thread, the line, the compare, the log lines, the file list.
- **The wiring** is in proxy_rt.cpp, proxy_rt_internal.h, proxy_update.cpp and proxy_lua.cpp. It does three things: the table
  `VP64Setup` with `Start()`, `Line()` and `Compare(slot, text)`; one walk per process started from the update hook in the first
  network game, so that the log names the setup even without any staging-room script; the stop in Shutdown and at the unload.
- **That walk starts only while the real sync checks are on** (MC-B, 2026-12-23; `ProxySetupFp::SyncChecksOn`): this boot's
  `server.cfg` says so with an `mp_sync_send` line (the last wins), or, without a line, the option `[Multiplayer] SyncCheck` is on
  (6046, looked up by name): the server's own rule (`SwitchOn`, 5440). An
  option that counts from the next start of the game is taken as it was at this start, here and in `o=` and `u=`. Off by
  default: a default network game reads no file of the pack and its log has no setup line. **The price: two default players'
  logs cannot be compared by their setup.** `VP64Setup.Start()` is not behind the condition; only 5437's script calls it.
- **The lines it writes** (`LogLines`, `PeerLine`), in place of section 7's first two:
  ```
  setup: fingerprint [VP64 setup v1] <label> b=<16> d=<16> m=<16> o=<16> u=<16> x=<EXE build>; <n> files (<n> bytes, <n> read) in <s> s
  setup: modpack parts: <part>=<8>; <part>=<8> ...
  setup: options that must be the same: <Key>=<value> ...
  setup: options that may change timing: <Key>=<value> ...
  setup: LOUD: <build | dll | modpack>: <why, with the path inside the pack>
  setup: player <slot>: <verdict> (EXE <the same build | another build>, timing options <the same | different>)
  ```
  The last one comes only from `VP64Setup.Compare()`, so from no released script yet. A field that could not be made says `error`.
- Merged to main in 656e686091 (with 5440 and 6046), off by default. Its proofs: 5436's own place on 9d1bb55d1a
  (`server/evidence/5436/gap1-summary.txt`) and, on the joined head 09026c2db2, R1's third place of 2026-12-23
  (`server/evidence/5440/gap-results.txt`): this test 11/11, 15 planted faults 46/46, `test_proxy_rt` 376/376,
  `test_proxy_session` 272/272. No game yet.
- Not built: `VP64SetupCheck.lua`, the installer's edits, the sending, the refusal (5437).
- **Unproven, needs one single-client run:** that `VP64Setup` reaches the front end's staging room (5.4.1). The run: a client
  with the patched proxy, the multiplayer staging room opened, `type(VP64Setup)` asked in the `StagingRoom` state through the
  Lua channel; then the same in the in-game copy.

### 11.2 Where the walk differs from section 2 and 3, and why

- **Paths are hashed in lower case** (2.2 said as stored). Windows keeps the old case of a name when an installer writes over
  a file, so two equal installs with a different history could differ in case only.
- **Links are followed** (2.2 listed them as `link`, which would call two different targets equal). What the game reads is
  hashed. By the code `[C]`, not by a test (no agent makes links): a junction in the pack counts as a plain folder and a file
  link as a plain file, with the target's content under the link's path; a target that is gone makes the field `error`; a folder
  loop ends as `error` at 32 levels or 50,000 files. A linked file is read again at every walk.
- **The session's cache** (in memory only): a second walk (the next lobby) reads the folder listings and takes a file as
  unchanged when size, modification time **and the file system's change time** are the same. The change time closes 3.4's hole
  (the installer's one fixed modification time): the test puts the old times back after a change of the same size and the
  change is found. Where the file system gives no change time the file is read again.
- An unreadable file: the field is `error`, the log names the path **below the pack** and Windows' error number, at most five
  per field. No path above the pack, no user name and no machine name is in the line or the log.
- The parts of field `m` are logged with 8 digits per mod folder, so that two logs name the folder that differs.
- The thread runs below normal priority, opens files with every sharing right, and stops between two reads of 256 KB. When the
  process ends in the middle nothing is left behind and no line is logged (test `cut`).

### 11.3 Which options count

The options table's own field `multiplayer` decides (`options/include/vp64_options.h`; 5434 owns the sorting), so a new key is
in the right list as soon as its row is right. Two hashes: `o=` must be the same (another value is the verdict `options`);
`u=` may change how long the game waits (the table's `unknown`): another value is **said** beside the verdict and is no
reason by itself, so neither a false "equal" nor a needless refusal. 5437 or 5434 may turn it into a reason.

(The MC confirmed on 2026-12-23, #57699, that field `o` is filled from the table now; it replaces #39102 point 5's `-` until 5434.)

**5434's finding on the ten keys the table calls unknown** (`../03-dll-engine-boundary/mp-options-audit.md` 3 and 4, 2026-12-23,
`[C]` with one premise open, `[I]`: only network messages change the DLL's state from outside): none of them must match by the code;
`ServerRenderer` is picture only outright, the other nine wait for a live run. So `u=` stays a thing that is said, and field `o` needs no key of the ten. A key moves to `o=` only if its live arm (5434's section 5)
shows a difference and the lead takes the host's value for it: then its row in the options table changes, no code here. The keys
of `o=` were not judged there; they stay until they have live runs of their own. `DeferAIDiplomacy` changes nothing in a network
game there too, so leaving it out stands.

**The value that acts is hashed, not the line in the file**: an extra whose category is off counts as 0.

| Option | List | Why |
|---|---|---|
| HiddenEmbarks | `o` | the DLL leaves out calls to the EXE; meant to be the same result, not proven in a network game |
| AiSkipVisualDrain | `o` | when the next AI player's turn starts on this machine |
| AiDrainUnordered | `o`, 0 while AiSkipVisualDrain is 0 | does nothing alone (docs/OPTIONS.md) |
| GameEventsOneCrossing, PlotYieldsOneCrossing, LeanLuaCrossing | `o` | same answers by design, other order or form of the calls; the table says must match until 5434 |
| ServerRenderer, ServerUnits, ServerCombat | `u` | the server's fights may hold the game; ServerCombat 0 without ServerUnits, that 0 without ServerRenderer |
| QuickCombatAnimations, AirAnimationMaxSeconds, FixHitlessCityStrike | `u`, 0 unless the server plays the fights and their category is on | length of a fight |
| ExperimentBriefMovement | `u` | length of a walk |
| AiUpdateTickMs | `u` | how often the AI's moves are asked for |
| DeferAIDiplomacy | **left out**, though the table says must match | the DLL never does it in a network game (`VP64DeferAIDiplomacy.inl` `IsDeferred`, pins 90095357a and 197833007) `[C]` |
| EnableBugfixes, EnableVisualAdditions, EnableGameplayChanges | **left out** | they act only through their members, and each member that counts is in with its acting value; else a player with one picture extra would differ |
| SyncCheck (6046, id 75) | `o` | the table says must match |
| all others (49 rows, and 5645's five new keys, ids 70 to 74) | left out | the table says picture only |

Not covered by field 4: keys of `vpproxy.ini` and `server.cfg` that no player sets, `mp_sync_send` among them.

### 11.4 The cost `[L]`

2026-12-23 13:54 EST, workstation, other jobs running (6039's suite, builds), read-only on test copies plus 0.1b9h3's `VP64`
folder: 2,755 files, 319,265,960 bytes. One run each, no statistics; not a speed claim.

| Copy | First walk | The same in a new process, files in memory | Second walk in the session |
|---|---|---|---|
| `c5h-551-mpk`, `-mpk2` (VP 5.5.1, F:) | 3.0 s, 3.0 s (processor 1.4, 1.3 s) | 0.7 s, 0.7 s | 0.05 to 0.07 s |
| `c5h-55-mpk` (VP 5.5, C:) | 3.1 s (processor 1.5 s) | 1.2 s | 0.07 to 0.09 s |

The two 5.5.1 copies gave the same line. Whether the first pass was cold is not known. **Not measured:** the effect on a
running game, a slow disk, a virus scanner that checks each file.

### 11.5 For 5437 and the MC

- **The installer's Lua-fixes box changes field `m`.** Two players with the same patch and the same VP, one with the box
  unticked, are different, and that is right: the fixes include rules files (`AssignStartingPlots.lua` in 5.4.8's list). The
  player text must name the box.
- The kept 32-bit DLL (`CvGameCore_Expansion2_x86.dll`) is in field `m` as section 2.3 says, though it never plays. The manifest
  accepts several (`x86_dlls`); a player with another accepted one would be refused for a file that does not matter. **Decided
  (the MC, 2026-12-23, #57699): 5437 leaves it out of field `m`**, with the test that a pack with another such file is equal; the
  line's version goes up if a build with part 1 has reached players by then. Part 1 still has it in.
- Decided in the same post: field `o` is filled now from the options table's multiplayer field (it replaces #39102 point 5's
  empty field until 5434).
- **The test's place in a release take is stage `proxytests`** (offline, nothing of the build), not `proxysuites`, whose suites
  need a default tool each and whose own tests name the list. One `HostSuite` line there and the script's name in
  `tools/release/tiers/store.py`'s `proxytests` sources.
- A test program must not be called `setup...exe`: Windows asks for administrator rights for a 32-bit program of that name
  (error 740).
