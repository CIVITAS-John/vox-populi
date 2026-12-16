# Several game clients on one machine with Valve's steam_api.dll (ticket 0934, D332, D333, D334)

Step 1 of ticket 0934, written 2026-11-29 (about 13:45-14:05 EST) by impl-0934 (account B). **Offline only**: no game
instance was started; nothing touched the owner's Steam install, the owner's Steam client, oldpc or the laptop. Sources
are the knowledge base (cited by file and section), the repository's code (cited by path), and Valve's public Steamworks
pages (read 2026-11-29). Confidence: `[C]` decompile, dump, source or file listing; `[L]` seen live; `[I]` inferred,
still to be checked live. Addresses are VAs of DX11 build 4390913 unless marked. Steps 2 and 3 (sections 9.1-9.4) are
the live results.

Goal (the owner, D332): run several game clients on one machine, each test instance keeping the game's own
`steam_api.dll`. Hard limits (ticket 0934, D65, D228, D332, D333): nothing answers, patches, skips or emulates the
Steam check, nothing touches CEG; the real Steam client is running and signed in by the owner; no code write to the EXE
(an import-slot or system-DLL hook in a test-only DLL is allowed); never the workstation's Steam install or Steam
client; tooling only from official sources or written here.

## 0. Result in short

**Step 2 result (2026-11-29, section 9.3) [L]:** design (ii) works on the laptop: three copies with Valve's own
`steam_api.dll` and `steam_appid.txt` ran at once next to one real Steam client (one account), one PID each (no Steam
relaunch), each with its own renamed mutex, one of them in game; the pending Steam update was not triggered and the
Steam install was unchanged. Tooling: `provision.py set-steam` (section 9.1).

**Step 3 result (2026-11-30, section 9.4) [L]:** L7: the HI runner (`hi.py replay` of `release-basic`, in-game part) on
a copy with Valve's `steam_api.dll` reached the game, passed steps 9-11 and stopped at step 12 for a reason unrelated
to Steam. **No D162 journey can pass on the laptop today, for reasons unrelated to Steam:** the laptop's 250 % display
scaling against the DPI-unaware game (the HI tools scale by the physical client), no numpy and no front-end picture
references for the laptop in the HI tools, and tb1/tb2's own `config.ini` (D33's River/Arrows = 1 crash any load on the
`-ia` DLL at VA 0x8CD492). `provision.py create --steam-api valve` makes copies with Valve's file; the testbed default
(commission.py, bases) and the workstation stay open; multiplayer waits for Q4.

1. **The single-copy restriction is the EXE's own gate**, the mutex `Local\Civ5App`, already renamed per instance by
   our own from-scratch shim (section 2), written in this repository. What a copy outside the Steam install needs on
   top of that: (a) `SteamAPI_RestartAppIfNecessary` returns false, so the copy starts at all, (b) `SteamAPI_Init`
   succeeds against a running Steam client signed in to an account that owns the game.
2. **Recommended design: (ii)**, copies of the install that keep **Valve's own `steam_api.dll`** (the 120,616-byte file
   the game ships, SHA-256 `b0fd893e...`), plus a `steam_appid.txt` with `8930`, launched directly by the harness with
   our shim (mutex rename, user-folder redirect) as today, next to the real Steam client signed in to an account that
   owns the game. `steam_appid.txt` is Valve's documented development switch (section 4.2); the ownership check in
   `SteamAPI_Init` and, on build 4390913, the CEG handshake with `steam.exe` run unchanged. Whether that counts as
   "answering the Steam check" is **for the MC to rule against D65** (section 4.2 gives both readings; D334 ruled yes).
3. Under D333 design (ii) can only run on **oldpc and the laptop** (the owner's account, the owner's Steam client
   there), never on the workstation, because every copy with Valve's `steam_api.dll` connects to the Steam client of
   the logged-on Windows user. **The workstation has no multi-client route under today's rules** (section 4.3, 4.4)
   for its six game places (D226), unless the owner allows a second Windows user with its own Steam account there
   (design iii) or allows copies to connect to the owner's workstation Steam client. Owner questions Q1-Q3.
4. **Multiplayer between two clients of one Steam account is probably impossible** `[I]`: Civ V's LAN and Internet
   games run over Steam's game-server, matchmaking and P2P networking interfaces, which identify a peer by Steam ID,
   and both clients would carry the same ID. The earlier two-client joins on one machine (0864, 0915) ran with two
   different Steam IDs (section 5.3). With the real Steam client a second Steam ID means a **second Steam account that
   owns the game and its DLC**, one per machine or per Windows user. Owner question Q4.
5. Live plan (section 6): first check on the laptop, then oldpc, one Steam account, up to 3 clients on one machine,
   then the multiplayer pair if Q4 is answered. Post to dispatcher-B before the first launch (D333).

## 1. What stops or confuses a second copy

Every item, with where it is documented and how design (ii) handles it.

| # | Obstacle | Where | With Valve's `steam_api.dll` (design ii) |
|---|---|---|---|
| 1 | **The EXE's single-instance mutex** `Local\Civ5App`: `CreateMutexA` at 0x006023CC in main FUN_00602380, after `SteamAPI_RestartAppIfNecessary(8930)` and the CEG handshake; `ERROR_ALREADY_EXISTS` makes the second process return 0 silently, before any window `[C]` | `headless-and-parallel-testing.md` 4.5 | our shim renames it to `Local\Civ5App_<id>` (section 2) `[L]` (two at once, 1109; three at once on the laptop, 9.3) |
| 2 | **Steam's relaunch**: `SteamAPI_RestartAppIfNecessary(8930)` returns true when the process was not started by Steam; the EXE then returns 0 and Steam starts **its own** install's EXE, not the copy (Valve: "starts the Steam client if required and launches your game again through it") `[C]` doc, `[L]` relaunches seen with the Steam install (`run-and-drive-the-game.md` "Launching the EXE directly normally makes Steam kill it and start its own copy") | 4.5 item 1; Valve `steam_api` page | Valve's own `steam_api.dll` returns false when `steam_appid.txt` is next to the EXE ("this will return false regardless") `[C]` doc; seen in copies on the laptop 2026-11-29: one PID, no relaunch `[L]` (9.3) |
| 3 | **Steam's "already running" handling** for launches *through* Steam (library Play, `steam://run/8930`): Steam tracks one running app per id and does not start a second through its UI `[I]` (general Steam behaviour; never tried in this project) | none before this file | not used: direct launch by the harness only; design (i) needs it and is rejected (4.1) |
| 4 | **`SteamAPI_Init` with two processes of one app id** on one Steam client: each process opens its own pipe to the client; nothing in Valve's documentation forbids it `[I]`. Failure reasons Valve lists: no running client, no app id (`steam_appid.txt` missing when not started by Steam), the active account does not own the app id, the app not in the library, "not running under the same OS user context as the Steam client, such as a different user or administration access level" `[C]` doc | Valve `steam_api` and SDK pages | live check L2 (section 6): three at once worked on the laptop `[L]` (9.3) |
| 5 | **One account, two machines**: Steam lets one account play on one computer at a time; a second computer's launch asks to end the first session `[I]` (D65 left "whether two machines signed in to one account can run test games at the same time" open). D333: one game per account at a time across machines unless shown otherwise | D65, D333 | binding: oldpc and the laptop may not run clients of the owner's account at the same time until L5 shows Steam allows it |
| 6 | **The per-user `My Games` folder**: the EXE takes Documents and LocalAppData from `SHGetSpecialFolderPathW` only; no switch or ini key moves it; cache, Lua channel files, stats.db, logs, config, saves and `MODS` all live there `[C]` | 4.2, 4.8 | shim redirects CSIDL 5 and 0x1C per instance (`C5_DOCUMENTS`, `C5_LOCALAPPDATA`) `[L]` |
| 7 | **Files relative to the install folder** (`crashlogs\`, `CvAssert.log`, `RendererStats.csv`, the DLL's instrument markers) `[C]` | 4.3 | one install copy per instance; a problem only for design (i) |
| 8 | **Fixed kernel-object names**: the DLL's `Local\VPLuaExec*`, `Local\VPMemSnapshot*`, `TurnByTurn`; the compositor's `Local\VPShellSection` `[C]` | 4.6 | per-instance suffix from `VP_INSTANCE` (1107) `[L]` |
| 9 | **The CEG IPC objects** `STEAM_DRM_IPC`, `STEAM_DIPC_CONSUME`, `SREAM_DIPC_PRODUCE` (build 4390913 only): session-wide by design, held and answered by `steam.exe`; two starts serialise on the PRODUCE semaphore (up to ~30 s each) `[C]`, `[L]` (1108, 1109: handshake <= 0.44 s, harness gate `Local\C5HarnessLaunchGate` keeps starts apart) | 4.6, section 5 | answered by `steam.exe` `[L]`; never renamed; CEG does not depend on which `steam_api.dll` is loaded. Build 26577625 has **no CEG** (`02-exe-internals/new-exe-build-26577625.md` B.3: the names and the IPC imports are gone) `[C]` |
| 10 | **The Steam start request** `Local\SteamStart_SharedMemLock` / `...MemFile` and the `<exe>.<pid>.STEAMSTART` file the EXE writes when no Steam client answers (`quiet-testbed.md` 11.1, 12,564 B) `[C]`, `[L]` | 4.6, quiet-testbed 11.1 | not reached with Steam running |
| 11 | **Windows session**: unprefixed and `Local\` names live in the session's own namespace, so `steam.exe` in session N answers only games in session N (a session-0 game ended after 30 s, quiet-testbed 11.1) `[L]`, `[C]` | quiet-testbed 11.1 | the harness runs in the logged-on session; design (iii) relies on this (4.4) |
| 13 | **New with Valve's `steam_api.dll` and the owner's account** `[I]`, each to be checked in L2-L4: the Steam overlay (`GameOverlayRenderer.dll` loaded into the game; toasts), Steam presence ("playing Civilization V" seen by friends), playtime, achievements and stats (`SteamUserStats`), Steam Cloud saves (`SteamRemoteStorage`; a save with the cloud box ticked goes to the owner's cloud and reaches every machine of the account), Workshop subscriptions (the EXE's `SteamRemoteStorage` mod path unpacks into `%TEMP%\Civ5ModInstaller\` and the user `MODS`, 4.3), `SteamAPI_WriteMiniDump` crash dumps | EXE imports (`research/sources/exe-world-subsystems/imports.txt`, 25 `steam_api` functions) | each a test confounder or a write to the owner's account: see 5.2 |

## 2. Where our launch renames the mutex (exact)

Not in `proxy_session.cpp` (the ticket's guess): `proxy_session.cpp` only reads `g_Civ5App` for the session kind. The
rename is in the **harness's focus guard DLL**, a from-scratch file of this repository `[C, source read 2026-11-29]`:

- `tools/harness/native/src/focus_guard.cpp`, the "c5 shim" (issue 1105), installed when the environment variable
  `C5_ISOLATE_SINGLE_INSTANCE=<id>` is set (`[A-Za-z0-9_-]{1,32}`, otherwise the guard fails closed).
  `g_mutexes` holds exactly `L"Local\\Civ5App"`; `isolatedMutexW()` compares case-insensitively and appends `_<id>`;
  every other name, explicitly the three CEG objects, passes through unchanged and unlogged.
- Detours `d_CreateMutexA/W`, `d_CreateMutexExA/W`, `d_OpenMutexW` (in `kernelbase.dll`) and `d_OpenMutexA` (in
  `kernel32.dll`): **inline `JMP` patches of the process's own copies of the system DLLs**, never of the EXE image
  (the self-test checks `p[0] == 0xE9` jumping to each detour; "mutex hooks 6/6"). That is within D228 (no EXE code
  write); strictly it is a system-DLL inline hook, not an import-slot hook, and is test-only.
- The self-test creates nothing: creating `Local\Civ5App_<id>` early would make the EXE's own `CreateMutexA` see
  `ERROR_ALREADY_EXISTS` and exit. It opens the renamed name through the hooked `OpenMutex` (must not exist: a live
  instance with the same id is refused) and logs whether the shared `Local\Civ5App` exists.
- It runs before the EXE's first instruction: the harness starts the EXE `CREATE_SUSPENDED` and loads the guard
  (import route, 1114/1118), so it is in place before main reaches 0x006023CC.
- The id comes from `tools/harness/instance.py` `Instance.env()`: `C5_ISOLATE_SINGLE_INSTANCE = self.name`, next to
  `C5_DOCUMENTS`, `C5_LOCALAPPDATA`, `C5_SHIM_LOG`, `VP_INSTANCE`, `CIVBG_GUARD`, `CIVBG_CLOAK`.
- Tests: `tools/harness/native/tests/test_shim.py` (stand-in EXE `stand_in.cpp` with `--mutex Local\Civ5App`;
  same id twice refused), `tools/harness/tests/test_core_standin.py`. Live: `Local\Civ5App_c5h-a` and
  `Local\Civ5App_c5h-b` existed at once and no legacy name (1109) `[L]`.

So the owner's suggestion "write something from scratch that does nothing except shim the check for another process"
already exists and needs no change.

## 4. Candidate designs

### 4.1 (i) One install launched through Steam several times

Each start through the Steam client (`steam://run/8930` or the library), each process with the mutex renamed by the
shim, user folders separated.

Needs: Steam to start a second copy of a running app (item 3: not expected `[I]`); our shim and folder redirect in a
process Steam starts, i.e. injected from the first instruction, which a Steam-started process does not allow without
Steam launch options (a setting in the Steam client) or late injection (the nofocus README's residual case 1: a
relaunched process has no guard, the focus can be lost); one install for all clients, so `crashlogs\`, `CvAssert.log`,
`RendererStats.csv` and the installed DLL and patch are shared (no stock-against-main pairs, no A/B of DLLs; item 7).
On the workstation it would be the owner's own Steam install and client (forbidden).

Verdict: **rejected**. Kept only as an L-check on the laptop if (ii) fails for a Steam reason, to learn what Steam
does with a second launch.

### 4.2 (ii) Copies with Valve's own `steam_api.dll` next to the running Steam client (recommended)

What it is: today's instance layout (an install copy and a user-folder copy per instance; shim; `VP_INSTANCE`; the
harness launches the EXE directly), with `steam_api.dll` and `steamclient.dll` left as the game ships them and a
`steam_appid.txt` with `8930` next to the EXE. The Steam client runs in the same Windows session, signed in by the owner
to an account that owns Civilization V (and the DLC VP needs).

What makes `RestartAppIfNecessary` return false for a copy `[C, Valve docs 2026-11-29]`: "One exception is if a
`steam_appid.txt` file is present then this will return false regardless. This allows you to develop and test without
launching your game through the Steam client." `SteamAPI_Init` then needs the running client and "a license for the App
ID on the currently active Steam account". Valve's SDK page: "Create a text file called `steam_appid.txt` next to your
executable containing just the App ID ... This overrides the value that Steam provides. You should not ship this with
your builds."

Does it count as answering the Steam check (D65)? **The MC rules; arguments for both readings:** (D334, 2026-11-29: yes,
test copies may use it; section 9.)

- *Not answering* (impl-0934's reading): the check D65 protects is Steam's copy protection: CEG's start-up handshake
  (answered by `steam.exe`, unchanged) and the ownership check (`SteamAPI_Init` against the signed-in account,
  unchanged). Nothing is patched, emulated or replaced: Valve's unmodified library follows its own documented switch.
  The game still runs only for an account that owns it, on a machine where that account's Steam client runs. The
  project and the owner already use this switch: the owner's Steam install has had a `steam_appid.txt` (6 B) in its root
  since 2026-07-07 16:27 UTC (file listing in `tools/harness/evidence/1106/art-tree-before-summary.txt`, snapshot
  2026-11-10) `[C]`, the `pure_vp` copy carries one (3.1), the civ5-headless host launches "with `steam_appid.txt` in
  the game folder ... (a Steam SDK development launch)" (`research/sources/civ5-headless/user-guide.md`), and earlier
  direct launches of the DX9/Tablet EXEs relied on it (`run-and-drive-the-game.md`).
- *Answering*: `RestartAppIfNecessary` is what makes a game start through Steam; Valve's DRM page offers it as the
  alternative to its DRM wrapper ("Instead of using the DRM wrapper, use SteamAPI_RestartAppIfNecessary"), whose job it
  describes as "verifies game ownership and ensures that Steamworks features work properly by launching Steam before
  launching the game". A file that makes it return false skips the "launched through Steam" part. Counter-point: the
  ownership part still runs in `SteamAPI_Init`, and Valve says "you should not ship this", not "you must not use it".

If the MC rules it out, (ii) has no other way to start a copy outside the Steam install (Steam relaunches into its own
install), and no design remains except (iii) with each client being a Steam install of its own (4.4).

What it needs:
- Ruling R1 (MC) on `steam_appid.txt`; the owner's answers Q1, Q5. (Q6 settled by the MC, #22795, 2026-11-29: the
  copies come from the workstation's golden copy.)
- Provisioning: `tools/instances/provision.py` keeps the source install's own `steam_api.dll`/`steamclient.dll`
  (verified by hash against the source) and writes `steam_appid.txt` (done in 9.1 and 9.4). The copy's source: **the
  workstation's golden copy** (MC ruling #22795, 2026-11-29), never the test machine's own Steam install (same build,
  CEG data generated for the owner's account on build 4390913). The golden copy's `steam_api.dll` is Valve's
  (`headless-and-parallel-testing.md` 3.8a/3.8b record it as `b0fd893e...`).
- Build: the copy's EXE must be the build the machine's Steam has for the owner's account; on build 4390913 the per-copy
  CEG data was generated for that account (3.2), so copies of another account's EXE would fail CEG `[I]`. On build
  26577625 there is no CEG and every copy is the same file (3.8b).
- Off-switches for item 13 where the EXE offers them (5.2), checked live.

Open `[I]`, for the live checks: two processes of one app id on one client (L2), the overlay (L3), what Steam records
(playtime, presence) (L3), Workshop and cloud traffic (L3), stop and crash behaviour (`SteamAPI_Shutdown` of one client
while another runs) (L2).

### 4.3 (ii-w) The same on the workstation

Identical to 4.2 but the copies would connect to the owner's workstation Steam client. D333 and the ticket forbid it
("never the workstation's Steam install or client"). Listed so that the owner can decide it knowingly (Q2): it is the only
way to keep the workstation's six game places (D226) without a second account. Its effect on the owner's
client: the owner's profile shows the game running while tests run, playtime accrues, and a test client and the owner's
own game would both be attached to one client (the owner's game is unaffected as far as known `[I]`).

### 4.4 (iii) Separate Windows logon sessions (a second local user)

A second local Windows user, logged on through fast user switching (Windows 11 Home has fast user switching but no
Remote Desktop host). Its session has its own `Local\` and unprefixed namespace (item 11), so the `Local\Civ5App`
mutex, the CEG objects and the DLL's names never collide with the first session's, without any hook; the shim is still
needed for a second client *inside* that session.

Needs: administrator rights to create the user (ask the owner: AGENTS.md section 4); a Steam client in that session,
signed in to a **second Steam account that owns the game and the DLC** (Valve: `SteamAPI_Init` fails when the process is
"not running under the same OS user context as the Steam client"); a Steam install for that user (sharing the owner's
Steam install folder would touch it, so a separate install); and three things not known `[I]`: whether two Steam
clients run at once in two sessions of one machine; whether D3D11 renders in a session that is not attached to the
console (a disconnected fast-user-switching session); whether our harness can start and drive processes in another
user's session (it would need a helper running in that session, as D64's helper on the test machines).

Use: this is the only route that keeps game clients on the workstation without touching the owner's Steam client, and
it gives the second Steam ID that multiplayer needs. Cost: a second game licence (Civilization V with G&K and BNW) and
the admin step. Verdict: **second choice; needed for the workstation and for single-machine multiplayer** if the owner
wants either.

### 4.5 (iv) Other routes considered

- **AppContainer launch** (process/environment trick, no hook): a process in an AppContainer gets its own named-object
  namespace, so `Local\Civ5App` would not collide. Rejected `[I]`: the same isolation hides the CEG objects from
  `steam.exe` (build 4390913) and the client IPC that `SteamAPI_Init` needs; file access to the install and user copies
  would need ACL grants. Only useful with no Steam contact at all, which the rules exclude.
- **A second user in the same session** (`CreateProcessWithLogonW`, no new logon session): `Local\` is per session, not
  per user, so the mutex still collides; and Valve's `SteamAPI_Init` fails for a process of another user than the Steam
  client's. Running a copy *on purpose* with Init failing would let the game run with no ownership check: rejected as
  skipping the Steam check (D65), whatever the EXE then does.
- **VM, Windows Sandbox, server silos**: not on Windows 11 Home (no Hyper-V, no Sandbox), no GPU in a VM, and one
  Steam account still plays on one computer at a time (the nofocus README's VM rejection, section 2 of the headless
  file). Rejected.
- **Linux machine with Proton** (`remote-test-machines.md`, the Linux box with Steam and Proton): each Proton prefix is
  a Wine session of its own, but all go through the one Steam client and one account; the same questions as (ii) plus
  Proton's own CEG path (`remote-test-machines.md`, "CEG behaviour"). Not pursued now.
- **A stub or wrapper `steam_api.dll` of our own** that forwards to Valve's but returns false from
  `RestartAppIfNecessary`, or anything that answers Steam calls: emulation of the check. Excluded by D65/D332.
- **The `-Nexus` switch** skips the mutex but switches the EXE into the Nexus tool mode (4.5): not a game. Excluded.

### 4.6 Summary table

| Design | Steam check and CEG untouched | Mutex | Machines | New needs | Multiplayer pair | Verdict |
|---|---|---|---|---|---|---|
| (i) one install via Steam | yes | shim (late) | test machines only | Steam to allow a second launch; launch options | no (one ID) | rejected |
| (ii) copies + Valve `steam_api.dll` + `steam_appid.txt` | yes, if R1 says so | shim | oldpc, laptop (D333) | R1; provisioning with Valve's file; item-13 off-switches | no on one account; yes across two accounts | **recommended** |
| (ii-w) same on the workstation | as (ii) | shim | workstation | the owner's word (Q2) | no | owner's call |
| (iii) second Windows user | yes | session namespace + shim | any, incl. workstation | admin, second account and licence, harness helper | **yes** (two IDs) | second choice |
| (iv) AppContainer, same-session other user, VM, stub DLL | no or impractical | | | | | rejected |

## 5. Facts the live step must settle, and how the item-13 effects are contained

### 5.1 Build and CEG

- Build 4390913 (still on oldpc's and the laptop's Steam installs as of 2026-11-19, update only on launch, D200
  note): CEG handshake per process, answered by `steam.exe`; with two clients the starts serialise on the PRODUCE
  semaphore; keep the harness launch gate (one start at a time). The test instances have always depended on
  `steam.exe` for CEG (`headless-and-parallel-testing.md` 4.6) `[L]`.
- Build 26577625 (no CEG `[C]`): no handshake; only `RestartAppIfNecessary`, `SteamAPI_Init` and the mutex remain.
- D333: record the installed EXE build and hashes before and after each session; report any Steam update of the game at
  once. A direct launch does not update the game `[I]`; the Steam client may still download one in the background
  unless the game is set to update only when launched (the MC set that on both machines, D200 note).

### 5.2 Containing the owner's-account effects (item 13)

| Effect | How to contain | Check |
|---|---|---|
| Steam Cloud saves | never tick the cloud box on a save; the HI runner's deny list gets the cloud check box (`human-input-testing.md` deny regions); saves go to the instance's redirected `Saves\` | L3: `userdata\<id>\8930\remote` unchanged on the machine (read-only listing, before and after) |
| Workshop mods | the instances' mod sets come from the user-folder copy; confirm the account has no Civ V Workshop subscriptions, or see whether the EXE downloads them into the instance `MODS` | L3: instance `MODS` and `%TEMP%\Civ5ModInstaller\` before/after |
| Achievements, stats | Civ V turns achievements off while mods are active `[I]`; stock-against-main runs without mods could unlock some on the owner's account | owner's answer Q5; L3 notes any `SteamUserStats` store (the overlay toast) |
| Overlay | Steam settings are the owner's; do not change them. Off-workstation no focus rule applies (D63), so a toast is harmless; it may change frame timings (overlay hooks in the swap chain) | L3: module list (`GameOverlayRenderer.dll` loaded or not); a frame-rate sample (not a timing run) |
| Presence, playtime | unavoidable with the owner's account; tell the owner | Q5 |
| Crash dumps | `SteamAPI_WriteMiniDump` may upload crash reports to Valve with the real client `[I]` | L4: where the dump lands |

### 5.3 Multiplayer `[I]`

The EXE imports `SteamMatchmaking`, `SteamMatchmakingServers`, `SteamNetworking`, `SteamGameServer_Init`,
`SteamGameServerNetworking` (imports list): its LAN and Internet games use Steam's game-server (LAN mode), lobby and P2P
interfaces, which address peers by Steam ID. Civ V has no direct-IP join `[I]`. Two clients of one account have one ID,
so a join between them is not expected to work; two accounts on two machines (or two Windows sessions, 4.4) are.

The earlier two-client joins on the workstation (c5h-55-mpk host, c5h-55-mpk2 joiner, EXE 26577625) ran with a
**different Steam ID on each client** `[L]`: the LOCAL NETWORK join failed (0864, 2026-11-28,
`03-dll-engine-boundary/multiplayer-missing-dlc.md` 5; cause not established) and the INTERNET join worked (0915,
2026-11-29, `03-dll-engine-boundary/multiplayer-host-fog.md` 4a; runbook 3.20a). A join with the same ID on both was
not tried.

What a multiplayer test needs now: two clients with **two different Steam IDs**, each signed in to its own real Steam
client (two accounts; the same machine only through two Windows sessions, 4.4), joining through the INTERNET path
(Valve's lobby servers; L6 checks it) and, as a second check, LOCAL NETWORK (its earlier failure is not explained).
0910's LAN case and the 3.20a recipe move to that setup.

## 6. Live-check plan (step 2; only on the owner's yes (MC #22795) and after R1; post to dispatcher-B before the first launch, D333)

All on test machines through the harness's machine route (`machines`, D105) as START-REQUESTs to dispatcher-B. The
laptop only after 0817 posts "laptop ENDED"; oldpc not while 0895 holds RTSS for timing (no timing in these checks
anyway, D106). Each session: build id from the app manifest and SHA-256 of the three EXEs, `steam_api.dll`,
`steamclient.dll` before and after; a read-only listing of `userdata\<id>\8930` before and after; Steam signed in (if
signed out: post and wait, never enter credentials); never the owner's saves (save copies under their own names).

| Step | Machine | Account | Clients | What | Pass |
|---|---|---|---|---|---|
| L0 | laptop | owner's | 0 | offline: provision one instance with Valve's `steam_api.dll` (from the workstation's golden copy, MC #22795), hash checks; no launch | instance verifies; Steam install unchanged |
| L1 | laptop | owner's | 1 | launch one copy with Valve's `steam_api.dll` + `steam_appid.txt` through the harness (shim on, focus guard as usual) | one process from launch to front end, no Steam relaunch (same PID), `SteamAPI_Init` true (the game reaches the main menu with the account's persona), CEG passes (build 4390913) |
| L2 | laptop | owner's | 2, then 3 | second and third copy started through the launch gate; then stop one while the others run | all reach in game on a VP save copy, mutex names `Local\Civ5App_<id>` only, each `SteamAPI_Init` true, the others unaffected by one client's stop |
| L3 | laptop | owner's | 2 | item-13 audit: modules (overlay), `userdata` diff, Workshop/MODS diff, `%TEMP%\Civ5ModInstaller`, presence as shown in the client's friends list (read by the owner or a screenshot of the client window on the laptop) | no write to the account's cloud or MODS; effects listed |
| L4 | laptop | owner's | 1 | forced crash path not provoked; note where `SteamAPI_WriteMiniDump` would write (static) and, if a crash happens in L1-L3, where the dump went | recorded |
| L5 | laptop + oldpc | owner's on both | 1 + 1 | only if the MC wants it: does Steam allow one account's clients on two machines at once (D333's "unless you show Steam allows more") | recorded; if Steam ends one session, the rule stays one machine at a time |
| L6 | laptop + oldpc | owner's + a second account (Q4) | 1 + 1 | INTERNET game as runbook 3.20a (host INTERNET > Host Game, joiner INTERNET > Refresh > Join), then LOCAL NETWORK (failed before, 5.3); then the same with two copies on one machine and two accounts if (iii) exists | join succeeds, both in one game for 5 turns |
| L7 | laptop | owner's | 2 | the HI runner and one D162 journey on a copy with Valve's `steam_api.dll` | the journey passes |

Then step 2's tooling: `provision.py` with Valve's file (as the default), the harness's preflight checks Steam is running
and signed in on that machine, the pool and `machines` know which machines may run such clients, the runbook gets the
commands, and 0937 can start once the MC confirms the D162 journeys and 0910 run on it.

## 7. Questions for the owner and rulings for the MC

- **R1 (MC, against D65):** may test copies use Valve's own `steam_api.dll` with a `steam_appid.txt` (Valve's
  documented development switch) so that `RestartAppIfNecessary` returns false, with the ownership check and CEG
  unchanged? Recommendation: yes; without it no copy can start outside the Steam install. (Answered yes by D334.)
- **Q1:** confirm design (ii) on oldpc and the laptop under your account (D333 allows the live checks; this asks for
  standing use in the test instances afterwards), with the effects in 5.2: your profile shows Civ V running during tests,
  playtime accrues, the overlay may appear on those machines.
- **Q2:** design (ii) gives the workstation's six game places (D226) no route. Choose: (a) accept it (game clients only
  on oldpc and the laptop; workstation keeps headless and server-only work); (b) let copies with Valve's file connect to
  your workstation Steam client (4.3); (c) a second Windows user with a second Steam account on the workstation (4.4;
  needs admin rights once and a second licence). Recommendation: (a) now, (c) if capacity is short.
- **Q3:** may the project create a second local Windows user (admin rights, AGENTS.md section 4) on a test machine or
  the workstation for design (iii)?
- **Q4:** for the multiplayer join (0934 step 2, 0910): is there, or may we get, a second Steam account that owns
  Civilization V with Gods & Kings and Brave New World? Without it a two-client join is not expected to work on any
  design.
- **Q5:** achievements and stats: tests without mods (stock-against-main) may unlock achievements on your account. Is
  that acceptable, or should those runs keep mods active?
- ~~**Q6:** may an instance be provisioned from the test machine's own Steam install, or from the workstation's golden
  copy?~~ *Settled by the MC (#22795, 2026-11-29): from the workstation's golden copy. Step 2 runs only on the owner's yes.*

## 9. Step 2 (D334, 2026-11-29): the tooling and the laptop plan

Rulings: D334 (the owner, 2026-11-29 14:4x) answered R1 yes (test copies may use Valve's own `steam_api.dll` with
`steam_appid.txt`); MC #22795: the Valve file comes from the workstation's golden copy; L5 not now; L6 waits for Q4.

### 9.1 Tooling (offline, branch `task-0934-step2`, 2026-11-29) [C, unit tests]

- `tools/instances/provision.py set-steam NAME --api valve [--valve-dir D]` puts an existing instance on Valve's
  file: `install\steam_api.dll` from `D` (default the golden copy of the instance's build, `exe_build.golden_install`),
  refused unless its SHA-256 is in `VALVE_STEAM_API_SHA256` (= `b0fd893e...10f`, the same file in both golden copies,
  120,616 B; read 2026-11-29 from `F:\c5-64bit-work\golden\civ5-steam-build{4390913,26577625}-ws.sha256.json`);
  `install\steam_appid.txt` = `8930`; the copy's earlier Steam files and any earlier `steam_appid.txt` move to a folder
  inside the instance (nothing deleted), and their variable leaves the recorded env; `instance.json` gets
  `"steam": {"api": "valve", ...}` with the moved rows, files and env, and `install.manifest.tsv` is rewritten. The
  reverse call moves everything back, each file checked against its recorded hash. Refused while a process runs from
  the instance, and while 1113's import wrapper sits under `steam_api.dll`: nothing of ours stands between the EXE and
  Valve's library, so such an instance launches by the route `"early"` (the guard injected at the loader break, 1105)
  unless a wrapper is put on another DLL later.
- `verify` checks such an instance: Valve's hash, `steam_appid.txt`, none of the moved files back in `install\`.
- `tools/harness/instance.py`: `Instance.steam_api`; `env()` (called only by `launch.py` at launch) refuses an instance
  on Valve's file on the workstation (`winapi.child_guard_wanted()`: the workstation or an unreadable host name) and
  when no `steam.exe` runs in the current Windows session (`tasklist`, read only), before any process exists.
- Tests: `tools/instances/tests/test_set_steam_0934.py` (4 tests: valve and back byte-identical, refusals, verify,
  the env refusals); the whole `tools/instances/tests` (158) and `tools/harness/tests/test_core_instance.py` (25) and
  `test_safety_static.py` (55) pass, 2026-11-29 15:4x.
- The golden copies **do** hold a `steam_appid.txt` (6 B, `8930\n\0`, SHA-256 `5386be5a...`), like the owner's Steam
  install (section 4.2) [C, golden manifests, 2026-11-29]; `headless-and-parallel-testing.md` 3.8a is corrected
  accordingly.

### 9.2 The laptop plan (posted to the MC through dispatcher-B before the first launch, D333)

Machine: the laptop only (0817 posted 'laptop ENDED' 15:23); the owner's account, Steam running and signed in by the
owner (if signed out: post and wait). Route: `tb.py --host laptop submit --headed --slots 2` (the whole host: laptop
`slots` 2), jobs in the owner's session through the session helper (9033). Instances: new copies `tbv1`, `tbv2`, `tbv3`
(`commission.py create-instances --profile mods55 --names ...`; that includes `set-exe`, the laptop's own Steam EXE,
as for every laptop copy since 9033), then `provision.py set-steam tbvN --api valve --valve-dir <job>/valve` with the
golden copy's `steam_api.dll` shipped by `--file`. Never the laptop's saves or Steam folder (read-only listings only).

| Job | What | Pass / record |
|---|---|---|
| J0 | read only: the laptop Steam app manifest's build id; SHA-256 of the three EXEs and `steam_api.dll` of the laptop's Steam install; a listing of `userdata\*\8930`; `steam.exe` in the session. Create and convert `tbv1..3`; verify | instances verify; nothing in the Steam folder changed |
| J1 (L1) | one client `tbv1` to the main menu, then load `REL55-TINY_0008` (copy) and stop by the gated stop | one PID throughout (no Steam relaunch), `Local\Civ5App_tbv1` only, the module list (is `GameOverlayRenderer.dll` loaded), the shim log, the game's own logs |
| J2 (L2) | `tbv1` and `tbv2` through the launch gate, both in game; then `tbv3`; stop one while the others run | all reach the game; each its own mutex; the others unaffected |
| J3 (L3) | after J2: `userdata\*\8930` again, the copies' `MODS` and `%TEMP%\Civ5ModInstaller\`, the module lists | no cloud or Workshop write; effects listed |
| end | J0's read-only records again; the copies kept for L7 (HI runner, one D162 journey) | build and hashes unchanged, or reported at once (D333) |

About 1.5-2 h of laptop time, no timing (D106). Stop at once and post on: a Steam update or download of the game, any
Steam dialog over the game, Steam signed out, a client that exits at start.

*Changed on the day (MC-B #23057, 16:1x): `create-instances` refused (the laptop had 13.0 GB free; a copy needs 8.2 GB
and the floor is 30 GB), so the existing copies `tb1-55` (VP 5.5), `tb1`, `tb2` (VP 5.4.8) were converted and set back.*

### 9.3 Live results on the laptop (2026-11-29 16:01-16:59 EST) [L]

Setup: laptop (Windows 10 Pro 22H2, 16 GB), Steam running in session 1 and signed in to the owner's account; branch
`task-0934-step2` (8e695ad55 and later); jobs `tb.py --host laptop submit --headed --slots 2`, evidence fetched to
`C:\c5-64bit-work\0934\laptop\` (not in git). Every client started directly by the harness (`cli.py launch`, route
`"early"`, the guard and shim from the first instruction), never through Steam.

- **Steam state** (job `20261129-160126-a570` before, `...-165035-dd51` after, and `steam_guard` before every launch):
  app manifest `buildid` 4390913, `StateFlags` 6, `TargetBuildID` 26577625, `BytesToDownload` 10,028,400,
  `AutoUpdateBehavior` 1: **an update to 26577625 is pending on the laptop and was not triggered** by direct launches;
  SHA-256 of `CivilizationV.exe` `56f578be...`, `CivilizationV_DX11.exe` `ba0c491b...` (the laptop's per-copy CEG EXE,
  16,982,584 B), `CivilizationV_Tablet.exe` `567f8239...`, `steam_api.dll` `b0fd893e...` (Valve's, the same as the golden
  copies): unchanged before and after every launch. The laptop's Steam install has no `steam_appid.txt`.
- **L1 (one client, `tb1-55`, job `...-160734-33a1`)**: launched in 10.3 s, **one PID from launch to stop (no Steam
  relaunch)**, `Local\Civ5App_tb1-55` present and `Local\Civ5App` absent, main menu reached (`MainMenu: Restoring
  MainMenu UI`), stopped at the idle front end by the gated stop. Loaded modules: the instance's Valve `steam_api.dll`,
  **Steam's own `steamclient.dll` and `GameOverlayRenderer.dll` from the Steam folder** (so the overlay is injected into
  directly started copies), `focus_guard.dll`. `SteamAPI_Init` ran against the owner's account: the game wrote
  `Logs\achievements_debug.log` (303 achievements with the account's locked/unlocked state). Memory 1 min after start:
  965 MB private, 635 MB working set.
- **L2**: three clients at once at the menu (`tb1-55`, `tb1`, `tb2`, job `...-162804-2fec`): each launched in 11-12 s,
  each its own PID throughout and its own renamed mutex, no shared `Local\Civ5App`; 1,022-1,172 MB private each,
  system memory 65 %; the first stopped while the other two kept running (same PIDs after 30 s). One in game beside one
  at the menu (job `...-164308-1896`): `tb1-55` loaded `REL55-TINY_0008` (copy `C0934-REL55-TINY_0008`, removed after)
  in 119 s, 1,647 MB private, beside `tb2` at the menu; `tb2` stopped first, `tb1-55` kept running. A second client in
  game (`tb1` on its huge save, job `...-163714-21a7`) was **refused by the harness's own memory gate** ("free commit 4.8
  GB is below the floor of 6 GB"): a 16 GB laptop holds three clients at the menu or one Tiny game plus one menu client,
  a capacity limit, not a Steam one.
- **L3** (job `...-164933-29bb` and the records): the account's Steam Cloud files under `userdata\<acct>\8930\remote`
  unchanged; only `remotecache.vdf` got a new mtime (16:48, same size; it had also moved at 11:56 the same day, before
  any of these runs); the copies' `MODS` unchanged; no `%TEMP%\Civ5ModInstaller`. No Steam dialog or download was
  observed (the jobs ran unattended; the Steam window itself was not watched).
- **The copies set back** (job `...-165150-020b`, MC-B #23057): `tb1` and `tb2` came back byte-identical:
  `instance.json` and `install.manifest.tsv` equal to the copies saved before the conversion (hash-checked by
  set-steam), and a SHA-256 list of every file of both copies (job `...-161841-8b45`) equal afterwards except run
  outputs (`Logs\`, the cache databases, `run\`, the three `install\*.lnk` the game rewrites at every start) and the new
  `Logs\achievements_debug.log`. `tb1-55` (converted at 16:06 by the first version of set-steam, before the byte-identity
  copies existed): all 70 moved files back with their recorded hashes, `verify --full` ok; its `instance.json` and
  tsv were rebuilt (rows and format as sealed, `create()`'s key order reconstructed), so those two files are not proven
  byte-identical [I].

Result: **design (ii) works on a test machine**: several copies of one install, each with Valve's own `steam_api.dll`
and `steam_appid.txt`, run at once next to one real Steam client signed in to one account, with the shim's mutex rename
and folder redirect, CEG answered by `steam.exe` as before (build 4390913), and nothing written to the Steam install.
Effects of the real client to keep in mind: the overlay DLL is loaded into every client; the account's achievement
state is read; `remotecache.vdf` is touched.

*Step 2 left open L7, default provisioning, the workstation and L6; step 3 (section 9.4) did L7 and the provisioning
option.*

### 9.4 Step 3: L7 on the laptop and provisioning with Valve's file (2026-11-30 00:07-00:57 EST)

Grant: MC-B #23660/#23682 through dispatcher-B: the whole laptop host, copy **`tb2`** (VP 5.4.8, not `tb1-55`), about
1.5 h, D333/D334 rules. Branch `task-0934-step3`. Evidence fetched to `C:\c5-64bit-work\0934\laptop3\` (not in git).

**Tooling [C, unit tests 2026-11-30]:**
- `server/evidence/0934/job0934.py --phase journey --names N --journey release-basic --vp 5.4.8|5.5 [--start
  menu|ingame] [--from S] [--until S] [--window WxH] [--park none]`: one HI release journey replayed by `tools/hi/hi.py
  replay` (stock route, posted lane) on a testbed copy the way `tools/release/stages/hi_journey.py` plays one replay:
  the start save from the journey index by SHA-256 (searched in `TESTBED_SAVES`, `<job>/bin/saves`, `base/saves55`,
  `base/saves`) made the newest file of `ModdedSaves\single`, `frontend.py prepare --mods`, the job-local pool claim
  `hi-<ticket>-job` (realinput.py job's form), the launch, mod activation (`turns.py frontend` "activation done") or,
  with `--start ingame`, the save loaded by the harness and the load screen dismissed, `hi.py replay`, the journey's
  own exit, the harness stop. Settings files backed up by SHA-256 first and restored by hash; for the run
  `SinglePlayerAutoEndTurnEnabled = 0`, `AutoUnitCycle = 1` (the stage's values) and the stock `[DisableSystems]`
  values (below). A fatal box is closed by the claim owner (`cli.py dismiss --button OK --fatal`, then `stop
  --after-fatal`, D155 part 3); any other box leaves the game for a coordinator (exit 6). `--phase recover --from-job
  JOB` puts an exit-6 job's changes back from that job's own record and pool. Exits: 0 replay passed and restored, 5 the
  game crashed (fatal box closed, restored), 4 the replay failed (restored), 3 not started, 6 a stop refused, 7 a restore
  failed. Tests `server/evidence/0934/test_job0934.py` (8).
- `tools/instances/provision.py create NAME ... --steam-api valve [--valve-dir D]`: the new instance is put on Valve's
  `steam_api.dll` and `steam_appid.txt` right after the copy (`set-steam --api valve`); the default comes from
  `--steam-api`, else env `C5_INSTANCES_STEAM_API` (two values accepted; anything else refused), else the `--like`
  instance's own api (`like_params` now returns `steam_api`), else the earlier default. `--import-wrapper` with valve is
  refused before anything is copied (D65, D334). Tests: `test_set_steam_0934.py` 8 (3 new); `tools/instances/tests` 162
  and `test_safety_static.py` 55 pass (2026-11-30 00:0x).
- **Not done here (outside this ticket's files):** `tools/testbed/commission.py create-instances` passes no
  `--steam-api` and the hosts' bases hold no Valve `steam_api.dll` (step 2 shipped it per job with `--file`); making
  copies with Valve's file the testbed default needs a `bases.json` item for that file and the pass-through (or the env
  value in the runner's environment), plus the pool and `machines` knowing which hosts run such copies.

**Results on the laptop `[L]`** (tb2: VP 5.4.8 mods548, cp,vp,eui, its own DLL `i0ship-26234371-ia`, the laptop's own
Steam EXE `ba0c491b...` (build 4390913), stock route, client 3825 x 2087 physical px, UI 1530 x 835; journey
`release-basic` VP 5.4.8, start save `HI-4506-BASIC-T0` `68ed61e6...` shipped with the job). The jobs before the
conversion (J2) ran on tb2 as it was; the findings in them do not depend on Steam:

| Job | What | Result |
|---|---|---|
| `20261130-000808-74c1`, `-000909-6e15` | J0: SHA-256 of every file of tb2 (15,587 files); Steam records | buildid 4390913, StateFlags 6, TargetBuildID 26577625 (update still pending, not triggered), EXE/`steam_api.dll` hashes as on 2026-11-29 |
| `-001014-c094` | journey from the menu, launch `--mode cloak` | replay exit 3 at session start: "flat frame (std 0.5)": PrintWindow of a cloaked window on the laptop is black. Launch since then on screen (`--mode offscreen --park none`, live_session.py's form) |
| `-001452-42c9` | journey from the menu, on screen | replay exit 5 at step 1 (`front_end single_player`): `ModuleNotFoundError: numpy` in the laptop's runner Python (`runtime\py312-host`), and `frontend_screen.py`'s picture references exist only for the workstation's client sizes (`F:\c5-64bit-work\0392\hi\frontend-refs\<W>x<H>`, not on the hosts). **The journey's front-end steps (1-8, 58, 63-65) cannot be judged on the laptop** |
| `-002156-5d20` | `--start ingame`: the start save loaded by the harness | **the game crashed at the end of the load**: Game Crash box, `CivilizationV_DX11.exe+0x4cc892` (file offset; VA 0x8CD492, RenderBatch::Reset on a NULL batch, the known River/Arrows crash of `disable-systems-and-masks.md`), "write to 0x0000000c", Sub2G 112 MB free. Root cause `[C]`: **tb2's `config.ini` carries D33's `[DisableSystems]` values (River = 1, Arrows = 1, also Decal, Forest, FOW, FluidFOW, YieldIcons, DistanceFog, OverlayDebug, ColorKeyEdit = 1)**, and its `-ia` DLL has no ViewMaskSync. tb2's `crashes.log` holds the same crash on 2026-11-14 00:21 and 2026-11-25 01:43. Not a Steam effect |
| `-003404-59da` | recover, first form | exit 1: `pool.claim` refuses an instance a process runs from; recover now reads the earlier job's pool |
| `-003618-784d` | recover | the box closed by the claim owner (`dismiss --fatal`, crash.collect), `stop --after-fatal` rc 0, frontend restore 0, the save copy removed, settings by hash, `verify` 0 |
| `-003922-8cb9` | `--start ingame --from 9 --until 55`, stock `[DisableSystems]` for the run, before the conversion | in game 114.8 s after launch; steps 9-11 passed (the settler selected by plot, B founded Moscow, the city screen opened); **step 12 stopped (exit 6): "control /InGame/CityView/ReturnToMapButton not found on this client (3825x2087)"**; restored, `verify` 0 |
| `-004422-ef7d` | J2: `set-steam --api valve` with the golden copy's file (`b0fd893e...`), verify | rc 0, 0 |
| `-004520-21d4` | **on Valve's file**: the same journey part as `-003922-8cb9` | in game 112.9 s; **steps 9-11 passed, step 12 stopped with the same reason**; judge at the stop: turn 0, Moscow, city screen open, gold 0, UI 1530 x 835; restored, `verify` 0 |
| `-005015-0aaa`, `-005107-44c7` | J4: `set-steam` back, `verify --full`, hash list; Steam records | rc 0, 0; Steam records as in J0 |
| `-005442-0011` | `--phase autosaves-back --from-job 20261130-000808-74c1` | the game's own two autosaves of the two loads (`ModdedSaves\single\auto\AutoSave_Initial_0000 BC-4000.Civ5Save` and `prev\0ldAutoSave_...`), absent from J0's list, removed; `verify` 0 |

**L7 result `[L]`: the HI runner works on a copy with Valve's `steam_api.dll`** up to step 12, where it stops for a
reason that has nothing to do with Steam; no run reached a journey pass:
- One PID from launch to stop (no Steam relaunch), `Local\Civ5App_tb2` only, `GameOverlayRenderer.dll` and Steam's
  `steamclient.dll` loaded, 1,656 MB private in game; launch 9.0 s (not a timing, D106). The Steam state (build id,
  flags, DX11 EXE hash) was the same before each launch and at the end of the jobs.
- **Why no D162 journey can pass on the laptop today** (each `[L]` above, reasons `[C]` from the code): (1) the front
  end is judged by pictures calibrated per client size, none for 3825 x 2087, and by numpy, absent from the hosts'
  runner Python; (2) the laptop runs at 250 % display scaling and the game is DPI-unaware: the game draws and takes
  input in a 1530 x 835 logical client (the judge's `ui_w`/`ui_h`; PrintWindow returns that back buffer in the top-left
  40 % of a black 3825 x 2087 frame), while `hi.py`'s re-resolution scales the recorded control points by the physical
  client height (seeds at 1054,948 ... 2966,1984 for a button drawn at about 804,733 of the frame), so the control
  search misses; plot and pixel hits that are read back through the judge still worked (steps 9-11). (3) tb1/tb2 crash on
  any load with their own `config.ini` (River/Arrows, above). The real-input lane's laptop runs (human-input-testing.md
  10.2, 15) used traces recorded on the laptop itself, which is why they passed.
- What would make a D162 journey pass there (none of it in this ticket's files): `tools/hi` taking the client size in
  the game's own (logical) pixels, or the copies' EXE run DPI-aware or the laptop at 100 % (a system setting: the
  owner's call); numpy in the hosts' runner Python (a `bases.json` change) and front-end references for the laptop's
  client size; tb1/tb2 re-made or their `[DisableSystems]` set to the stock values (0766's `stock_disable_systems` for
  the 5.5 copies). oldpc (1080p screen, 100 %?) was not tried: the grant was the laptop only.

**tb2 set back `[L]`** (MC-B's condition: byte-identical by hash): `set-steam` proved `instance.json` and
`install.manifest.tsv` equal to the copies it saved before the conversion; `verify --full` 0; the SHA-256 list of all
tb2 files after the clean-up (15,624 files) equals J0's (15,587) except run outputs: 37 new and 33 changed files, all
under `Documents\...\Logs\`, the cache databases, `run\`, `install\crashlogs\` (the crash's minidump and `crashes.log`)
or the `install\*.lnk` files; nothing gone. **Trap:** a journey that loads a game leaves the game's autosave in
`ModdedSaves\single\auto\` (the stage and `verify` do not track it); remove it by the before-list, as `autosaves-back`
does. Laptop Steam: `buildid` 4390913, `StateFlags` 6, `TargetBuildID` 26577625 (pending, not triggered), the three
EXEs and `steam_api.dll` unchanged; `userdata\<acct>\8930`: only `remotecache.vdf`'s mtime moved (same size), as in
step 2. "laptop ENDED" posted to MC-B 2026-11-30 00:57.

## 10. Not verified

Step 3 (2026-11-30): a whole D162 journey on a copy with Valve's file (blocked on the laptop by the three causes of
9.4); the journey on oldpc (not granted); `create --steam-api valve` on a test machine (unit tests only); whether the
laptop's DPI scaling or the HI tools' client-size handling is the better fix.

Everything marked `[I]`: Valve's `steam_api.dll` behaviour in a copy, two processes of one app id on one client, the
overlay, cloud and Workshop behaviour, achievements with mods, one account on two machines, Steam in two Windows
sessions, D3D11 in a disconnected session, multiplayer identity. Valve's statements are quoted from
partner.steamgames.com (`doc/api/steam_api`, `doc/sdk/api`, `doc/features/drm`) as read 2026-11-29; the pages are not in
`research/sources/` (public, Valve's).

## 11. D404: the second Steam account's sign-in on oldpc (one-off, 2026-12-08)

Written 2026-12-08 21:4x-22:4x EST by the D404 sign-in one-off (account A, branch `oneoff-d404-signin`). Purpose: the
second Steam account (D404) for real-Steam multiplayer between the two test machines (epic 5393 T12, this ticket's L6).
No agent types, stores or reads a user name, password or Steam Guard code; the owner signs in personally; no agent
switches, signs out, starts or restarts a Steam client. Records are read-only ssh reads (`steamstate.ps1`, in the MC's
side-session notes folder with the raw JSON; account folders by position, the signed-in account only as zero/non-zero
and its folder position; account folders compared across hosts only by a per-run salted hash; no account id or name left
the hosts).

### 11.1 Layout and time

- **Layout (MC #37403/#37417, 2026-12-08 21:5x-22:2x; the owner's own proposal to the Architect at 22:05; **confirmed by the
  owner in words 2026-12-08 22:37 EST, "Yes, confirmed", to the one-off's question on the layout and the time**):** **oldpc holds the second account for good** (routine work too); **the laptop keeps the owner's
  account and is not touched**. Both machines stay online. No account switching by agents (asked, then withdrawn, not
  granted). So the appointment is **one sign-in: the second account on oldpc, "Remember me"**.
  *Replaced 2026-12-08 22:2x: "new account on the laptop, the owner's on oldpc" (MC #37387). Why it changed: oldpc's
  copies start with no Steam client (11.3) and the laptop's copies run beside the owner's signed-in client, so the laptop
  keeps its account and no laptop copy changes.*
- **Time: Thu 2026-12-10 21:00 EST** (inside the owner's 20:00-24:00 window), fallback Fri 2026-12-11 21:00 if a beta 8
  hotfix pass runs then. lead-5381 #37392 (21:47): beta 8's testbed use (laptop: tb1-551 sweep and flash; oldpc:
  tb1-551/tb2-551 game jobs; Wed about 14:00 to Thu about 06:00) ends Thu 08:00 with the installers; nothing planned
  Thu 20:00-24:00 or later that night. lead-5381 confirms by Thu 12:00 on thread 5381.

### 11.2 Before: both machines' Steam state, 2026-12-08 21:48 EST [L, read-only ssh]

| | oldpc | laptop |
|---|---|---|
| `steam.exe` | **not running**; Steam's `logs\*.txt` last written **2026-11-19 20:42** (closed on D200's day); last boot 2026-11-17 02:04 | running, session 4, since 2026-12-04 17:17 |
| signed in (HKCU `ActiveProcess\ActiveUser`) | 0 | non-zero, the only account folder (position 0) |
| `userdata` account folders | 4 (folder dates 2020-11-09, 2021-12-28, 2022-05-04, 2026-11-12); `8930` data only in **position 2 = the laptop's account, i.e. the owner's** (salted-hash comparison 2026-12-08 22:2x); 6 files, 4,811 KB, newest 2026-05-09 20:07 | 1 (the owner's); `8930` 6 files, 4,811 KB, newest 2026-12-08 01:31 |
| app manifest 8930 | `buildid` **4390913**, `StateFlags` 4, `AutoUpdateBehavior` 1, `LastUpdated` 1623617353 (2021-06-13); **no pending update recorded** (Steam has not run since the update shipped) | `buildid` 4390913, `StateFlags` 6, `TargetBuildID` 26577625, `BytesToDownload` 10,028,400, `BytesDownloaded` 0, `AutoUpdateBehavior` 1: the pending update of 2026-11-29 (9.3), still not triggered |
| installed depots | 23 (8931-8933, 16860-16863, 16865-16868, 99610-99613, 16870, 16871, 235580, 235581, 235584, 235585, 266720, 16873); 19 DLC entries | the same 23 and 19 |
| `CivilizationV_DX11.exe` | `d2ccb491...` 16,982,840 B, 2023-02-18 | `ba0c491b...` 16,982,584 B, 2026-11-11 |
| `CivilizationV.exe` / `_Tablet.exe` | `0d4fe1e3...` 10,602,296 B / `05769301...` 16,991,032 B | `56f578be...` / `567f8239...` |
| `steam_api.dll` in the Steam install | **`a29eee16...`, 18,752,936 B, 2026-04-25: not Valve's** (Valve's is 120,616 B `b0fd893e...`); plus `steam_appid.txt` (4 B, 2026-03-25). It predates this project; not ours [I]; left untouched (MC #37403) | Valve's `b0fd893e...`; no `steam_appid.txt` |
| `Assets\DLC` extra folders | `MP_AUTOPLAY_VP_5_2_3`, `VPUI`, `VT`, `UI_bc1` (besides the stock ones) | stock only |
| free space | C: 28.3 GB, D: 202, E: 104, F: 680 | C: 241.8 GB |

Every test copy on both machines (oldpc `tb1`, `tb2`, `tb1-55`, `tb2-55`, `tb1-551`, `tb2-551`; laptop `tb1`, `tb2`,
`tb1-55`, `tb1-551`) runs **the host's own Steam EXE of build 4390913** (`set-exe`; oldpc `d2ccb491...`, laptop
`ba0c491b...`) with **the test copies' own `steam_api.dll` `665bb50b...`** (16,379,904 B); **none uses Valve's** [L, the
copies' files hashed 2026-12-08 21:5x].

### 11.3 What on oldpc depends on the owner's account (MC #37417 item 1)

- **With no Steam client: nothing** [L]. Steam's logs end 2026-11-19 20:42 and no `steam.exe` runs, yet headed game
  jobs passed on oldpc since (e.g. `20261208-102843-4af5` 5378 J2, the 5384 load-and-turn jobs on `tb1-551`/`tb2-551`
  2026-12-08 16:1x, rc 0). A CEG copy of build 4390913 with the test copies' own `steam_api.dll` starts when no Steam client runs at all.
  headless-and-parallel-testing.md 4.6 ("the test instances therefore need Steam running") holds only where a Steam
  client runs and answers the handshake (1108) [I: the EXE's path without a responder is not decompiled].
- **No oldpc copy uses Valve's `steam_api.dll`** (11.2), so no copy calls `SteamAPI_Init` against oldpc's client.
- **The intermediate tier's `oldexe` stage does not run on oldpc**: it runs on the workstation instance `c5h-a`
  (validation-tiers.md, the stage table).
- **Open, the one real risk [I]:** after the sign-in a `steam.exe` signed in to the **second** account will run on oldpc
  and answer the CEG handshake for EXEs whose CEG data Steam made for the owner's account (oldpc's EXE of 2023-02-18;
  the only account with Civ V data there is the owner's). CEG is at least machine-bound (the workstation's copy failed on
  the laptop with `0x8000DEAD`, quiet-testbed 15.2 try 2); whether it is also account-bound is not known. So oldpc's copies
  may stop starting once the client runs. **Check at the appointment, with the owner still there:** one front-end launch
  of `tb1-551` on oldpc (testbed job, MC-B's grant, about 3 min) right after the sign-in.
  - If it starts: nothing on oldpc depends on the owner's account; done.
  - If it fails: (a) build 26577625 copies on oldpc (no CEG, every copy the same file, headless-and-parallel 3.8b): the
    two builds' golden copies differ in 11 files, **114.8 MB** (the three EXEs, `lua51_Win32.dll`, `Launcher.exe`, the
    database and localization DLLs, the three stock game-core DLLs, `ConquestDeluxeTextures.fpk`; measured from
    `F:/c5-64bit-work/golden/*.sha256.json` 2026-12-08); `commission.py set-exe` only takes the host's own Steam EXE
    today, so a `bases.json` item and a `set-exe --build 26577625` form are needed: about 1-2 h of agent work plus about
    30 min of oldpc time; or (b) the mirror layout (second account on the laptop), which carries the same risk for the
    laptop's copies. (a) is the lasting cure and also what T12 needs (Valve's `steam_api.dll` with the second account
    needs an EXE not tied to the owner). The MC decides.
- **The laptop is unchanged**: owner's client, owner-made CEG EXEs, as since 2026-11-11.

### 11.4 oldpc's build and what Steam does with a new account (item 2) [I until the after-record]

oldpc's Steam install is build **4390913** (manifest and EXE hashes above). Started again after three weeks, Steam will
update its own client (not the game) and learn of build 26577625; with `AutoUpdateBehavior` 1 it should mark the update
pending without downloading, as on the laptop since 2026-11-29. A new account does not by itself re-fetch the game; Steam
re-makes a CEG EXE only when a user launches the game through Steam, which nobody does (D200). If the second account
lacks a DLC the install carries, Steam may drop that depot at the next update of the game. The after-record repeats
11.2 (manifest fields, depots, EXE and `steam_api.dll` hashes) to show what changed. Also: a running Steam client (and its
web helper) adds background CPU on oldpc; the first quiet jobs afterwards should be read against
`quiet_foreign_cores_max` 0.10 [I].

### 11.5 DLC (item 3)

Both installs carry the same 19 DLC entries (both expansions: 16870 Gods & Kings, 235580 Brave New World; the civ, map
and scenario packs). The routine copies use the test copies' own `steam_api.dll` and their own files, so they do not depend on
the second account's licences [I]. T12 (Valve's `steam_api.dll`, real Steam) does: a DLC the account lacks is not
active for it, and the multiplayer staging room refuses Ready when players' DLC differ ("another player is using a DLC
that is not installed", multiplayer-missing-dlc.md). The Complete Edition covers all of it. The owner checks the
account's DLC list in the Steam client at the sign-in.

### 11.6 The owner's checklist (proposed 2026-12-08)

oldpc only (Steam is closed there; the laptop is not touched): 1. start Steam; 2. sign in to the **second account**,
tick **Remember me**, enter its Steam Guard code; 3. if Steam updates itself, let it; 4. Library > Civilization V >
Properties > DLC: all owned; 5. do not press Play or Update on Civilization V; 6. leave Steam running and online
(minimised); 7. optional, the owner's own setting: Settings > Interface > "Run Steam when my computer starts", so it comes
back signed in after a Windows Update restart; 8. tell the one-off "done" and stay about 5 min for the smoke launch;
9. close any VNC viewer to oldpc when done (quiet jobs, 0975).

Not verified, for the owner: how long Steam keeps a remembered sign-in valid without the owner (Steam may ask again after
a long time or a Steam Guard event).

### 11.7 After

(To be written after the sign-in: the same read-only record, the smoke launch, and what changed.)
Written 2026-12-13 by impl-5545: the sign-in happened at about 14:1x; the read-only record, the smoke launch (PASS, CEG
fine under the second account) and the new memory limit it brought (the Steam client takes about 1 GB of commit and
oldpc falls under the harness's 6 GB game floor) are in 13.6 and 13.7.

## 12. `tools/mp/run_pair.py`: a network game between test instances in one command (ticket 5429, epic 5393 T3a)

Written 2026-12-10 by impl-5429 (account B). Code: `tools/mp/run_pair.py`, `tools/mp/pair/`, tests
`tools/mp/tests/test_run_pair.py`; usage in `tools/mp/README.md`. It folds the recipes of runbook 3.20a
(`server/evidence/0860/drv_0860.sh`, `server/evidence/0864/gbe_lan.sh`, `server/evidence/0915/join_arm.sh`,
`waitfog.sh`, `tools/ifcat/live/s8_mp.sh`) into one command for N = 2 to 4 test instances on one machine, by the
INTERNET menus (LOCAL NETWORK still fails between two copies on one machine, runbook 3.20; ticket T10 of the epic).

### 12.1 What it does [C, unit tests with fakes]

Steps and their witnesses (`pair/flow.py`); every step's start and length go to `<out>/pair.json`:

| Step | What | Witness / failure exit |
|---|---|---|
| preflight | the build and installer hashed; no instance running and no process left over; every control's ID found in each instance's XML | 2 |
| claim | the holder read with `pool.py holder` (0.2 s; `pool.py list` took 73 s on 2026-12-10), then `pool.py claim --name I --ticket --address`; a claim the same owner holds is used and kept | 3 |
| backup | user `config.ini`, `UserSettings.ini`, `GraphicsSettingsDX11.ini`, `VP64Options.ini` by SHA-256; `Saves/multi` and `VP64/reports` by folder snapshot; the hash of the DLL in place | - |
| install | `provision.py set-dll` (VP's release DLL), the installer by `run_installer.py` with explicit folders; a layout build's `server.exe` / `shell_composite.dll` over it, originals by hash, manifest rewritten. A `VP64Options.ini` found on the instance is taken out first (by hash; c5h-55-mpk held another ticket's on 2026-12-10, and the installer keeps such values); every instance must then hold the same product hashes | 4 |
| network | the three settings files `gbe_lan.sh` edits, each by hash, in the run folder (`pair/netcfg.py`) | - |
| mapsize | `--map`: the size in the host's own multiplayer defaults file, by hash (`pair/mapsize.py`, 12.3) | 2 (unknown file), 6 |
| launch, menus | `cli.py launch --reuse-load-token` (gates, claim check, dialog watcher), `C5_FRAME_CAP_AFTER=shell_composite.dll` on the modpack form; the launch's start-up watch must say ok (COMMON 14c); `Restoring MainMenu UI` in each `Lua.log` | 4, 5 |
| host | MULTIPLAYER, STANDARD, INTERNET, 14 s, Host Game, Host Game; `I am also the host` in the host's `net_connection_debug.log` | 6 |
| join | per joiner: MULTIPLAYER, STANDARD, INTERNET, Refresh, the first row, Join Game; the host's log `Connection request received from` (k times) and the joiner's `Checking Steam lobby migration`; then the joiner's Ready | 7 |
| start | the host's Fill with AI and Ready; every instance answers the Lua channel with `Game.IsNetworkMultiPlayer()` true, its turn active and the load screen closed; each game has its `server.exe`; the map size is `--map`'s | 10 |
| turns | `CONTROL_FORCEENDTURN` on every instance until each shows turn T with its turn active; sent again after 60 s to an instance still in its old active turn | 11 |
| exit | joiners first: the newest `Saves/multi/auto` file unchanged 10 s, `UI.ExitGame()`; the launcher's stop only if the game stays; a crash code at the end is exit 8 | 4, 8 |
| teardown | the launcher's stop for what still runs (after the autosave settled), swapped files, installer remove, previous DLL, map size file, network files, user files, folder snapshots (new files moved to `<out>/moved/`, never deleted), `provision.py verify --quick`, the claims it took released | 12 |

A box (dialogwatch marker) during any wait ends the run with exit 8, a game that ended with 9; the teardown runs in
every case. `--fail-join J` is the negative test: J's network settings are laid so that its join must fail (exit 7),
with every file still changed and restored.

**An unknown state counts as running** (lead-5393, 2026-12-10). While a game's status cannot be read, or its newest
autosave still changes after 90 s, no exit or stop is sent and no file is put back. The run ends non-zero, keeps the
claims, and `to_restore` in `pair.json` names every file still to be put back with its backup copy and SHA-256. The
same happens under an open box, which the launcher's stop refuses. Once the game has ended,
`run_pair.py --restore <out> --owner <owner>` runs the teardown again from `<out>/state.json`, only under the owner's
own claims.

Four defects of the first version were found by reading it against the real tools, before any game (2026-12-10) `[C]`;
its 19 tests with fakes had passed. Tool output was cut to its last 4,000 characters and then parsed as JSON (a real
`cli.py status --json` is 5.4 KB, `pool.py list --json` 9 KB); a status that could not be read counted as "not
running", so the teardown could have written under a running game; the exit was sent even when the autosave still
changed at the limit; an error in the teardown lost the report. Each has a test that fails when the defect is put back.

### 12.2 Controls without screen fractions [C for the IDs, I for other client sizes]

The front end has no Lua channel (section 2 of human-input-testing.md), so `uimap.rect`'s hover search cannot run
there. `pair/controls.py` finds each control as the HI replayer finds a front-end hit: the control's ID must be in its
screen's XML, resolved at run time in the instance's own install and mods by `uimap.xml_sources` + `uimap.index_xml`
(checked 2026-12-10 on c5h-55-mpk and c5h-55-mpk2: MainMenu.xml and MultiplayerSelect.xml from Expansion, Lobby.xml
and MPGameSetupScreen.xml from the base UI, StagingRoom.xml from the modpack's override); the point is an offset in UI
px from the anchor of the control's panel: the client centre (main menu, multiplayer select: centre stacks) or the
top or bottom edge (lobby, set-up screen, staging room: 960 px wide full-height panels anchored at the bottom), x from
the client centre. The offsets are the earlier live clicks converted at their 2554x1411 client (unit test: within 2 px
of 0915's and 0910's fractions):

| Control | XML ID | Anchor | Offset (UI px) |
|---|---|---|---|
| MULTIPLAYER | MultiplayerButton | centre | 0, -86 |
| STANDARD, INTERNET | StandardButton, InternetButton | centre | 0, -131 |
| lobby Host Game | HostButton | bottom | +312, -38 |
| lobby Refresh | RefreshButton | bottom | -209, -31 |
| the list's first row / its Join Game | ListingStack / JoinButton | top | -255, 372 / +365, 372 |
| set-up Host Game | LaunchButton | bottom | +312, -38 |
| staging Ready | LocalReadyCheck | top | +125, 380 |
| staging Fill with AI | FillAIButton | bottom | +107, -32 |

At 1914x1051 (D158) the same anchors give, for example, Ready at (1082, 380) and Fill with AI at (1064, 1019): not
yet checked live [I].

### 12.3 The map size [C for the cause, L for the staging room: job 2 of 12.4 showed Tiny]

A network game starts on the Small world unless the player changes it on the set-up screen: the INTERNET (and LOCAL
NETWORK) button's handler calls `ResetMultiplayerOptions()` of the install's
`Assets/UI/FrontEnd/Multiplayer/GameSetup/MPGameDefaults.lua`, which sets the world size, the city states, Continents and
the game speed (read in the install's `MultiplayerSelect.lua` and `MPGameDefaults.lua` by impl-5429, 2026-12-10). It
agrees with 0910's games (runbook 3.20c: Continents, Small, Quick), which were taken there for the copy's saved
settings. So a size set before the multiplayer menus never reaches the game. `pair/mapsize.py` puts the wanted size into
the host's own copy of that file, after a backup by hash, with a line for `Lua.log` (`vp64 run_pair: world size ...`),
which is also the witness that INTERNET was pressed. `start` then reads the size in the running game on every instance.

Corrected 2026-12-10 (was: the multiplayer select screen resets only the slots, so a size set in MainMenu.lua after
`PreGame.LoadPreGameSettings()` reaches the game). That version also replaced the host's MainMenu.lua by the
vp-dll-dev skill's, which does not print `Restoring MainMenu UI`: job 1 of 12.4 waited for that line until its limit.

### 12.4 Live runs

All on the workstation, 2026-12-10, c5h-55-mpk (host, C:) and c5h-55-mpk2 (joiner, F:), EXE 26577625, the installer
`VP64-Patch-0.1b7h1-for-VP5.5.exe` (SHA-256 b28b9ef0...) `[L]`. These runs are **0.1b7h1 on VP 5.5, not the current
release** (0.1b8 on VP 5.5.1): the pool had one VP 5.5.1 modpack copy. Milestone runs need the current release.

| Job | Command | Exit | Wall time | What happened |
|---|---|---|---|---|
| 1 | `--map tiny --to-turn 1` | 5 | 1,247 s | both games at the main menu by 13:09; the tool waited 900 s for a line the host's front end did not print (12.3). Stopped by the launcher, everything back by hash |
| 2 | the same with `--fail-join c5h-55-mpk2` (negative) | 7 | 1,024 s | the host's staging room showed Continents, Tiny, Quick, 4 places; the joiner never left the INTERNET / LOCAL NETWORK menu; `join` gave up after its 120 s; both games stopped by the launcher, every file back by hash, claims released |
| 3 | as job 1 | 0 | 494 s | both in one network game, `WORLDSIZE_TINY` 56x36, turn 0 at 399 s and turn 1 on both at 414 s, both ended by `UI.ExitGame`, every file back by hash, claims released |
| 4 (repeat of 1) | as job 1 | 0 | 710 s | as job 3: turn 0 at 422 s, turn 1 on both; slower because writes to C: stood still three times (below) |

After every job the instances' network files, modpack, front end and user folder were compared with hash listings made
before job 1: equal, but for the game's own Logs and cache.

**C: stood still [L, the logs' own lines; cause unknown].** In jobs 2 and 4 single log writes on the host (C:) took 37 to
52 s: ending 13:58:23, 13:59:33, 14:00:30, 14:03:04 and 14:04:13 in job 2, and 14:42:56, 14:44:08 and 14:45:09 in job 4.
The compositor's and the server's log writers (two processes) report the same stalls and come free within 0.1 s of each
other. In the one ending 14:44:08 the host's main thread also read no clock for 24.2 s. The joiner (F:) logged no write
over 0.4 s in any job; jobs 1 and 3 had none on either drive. Job 4's turn took 62 s against job 3's 4 s; the end turn was
sent once in both. The Windows event log and the drive's health were not read (reported on 0136 #38979). To see it in a
run: `grep "a write of" shell_composite.log render.log`.

Job 3's times: preflight to network 47 s, the two launches 52 s, both main menus 138 s, host 50 s, join 69 s (connected
2 s after the click), start 43 s, one turn 14 s, exits 39 s, teardown 41 s. Other work ran on the machine (an ASan test,
a headless save test), so these are not performance figures.

Job 3's one picture of the joiner at turn 1 shows the world without interface and units; the host's shows both. Units:
the picture is of 14:26:55.7 and the joiner's server opened its unit renderer at 14:26:58.2 [L, render.log]; the host's
opened at 14:26:51.0, before its picture. Interface: taken for the known capture artefact (05
terrain-surface-verification.md 13.1: 10.5 % of the captures, 0 of 3,144 presented frames) [I]; one picture cannot show
it, so `turns` now takes three on each instance, at least 5 s apart. In job 4 the joiner showed its interface and units
in all three (another map and start, so it supports the reading and does not prove it for job 3's picture).

What job 2 does and does not show: the failing joiner has no connection, so the game's own `MultiplayerSelect.lua`
disables its INTERNET button (`Network.IsConnectedToSteam()` false) [C for the Lua, I for this run: the picture shows the
menu, and the joiner's `net_connection_debug.log` was not written]. The join fails before the lobby. A joiner that reaches
the lobby and is then refused or finds no game has not been tried.

After a failure the running server holds `custommods.log`, `stopwatch.log`, `xml-perf.log` and `xml.log` of its run
folder open, so jobs 1 and 2 did not save these four; since then `collect` runs again once the games have ended.

### 12.5 Part 2 (ticket 5430, T3b): scripted turns, oracles 1 and 2, the verdict [C, unit tests with fakes; nothing live yet]

Written 2026-12-10 by impl-5430 (account B), offline under the MC's hold #39025 (no game launched). Code:
`tools/mp/oracles/` (`__init__.py`, `gamesigns.py`, `statsdb.py`), `tools/mp/pair/sanity.py` + `sanity.lua`,
`tools/mp/pair/profile.py`, changes in `pair/flow.py` and `run_pair.py`; 88 tests with fakes in
`tools/mp/tests/test_run_pair.py` (none skipped). Usage in `tools/mp/README.md`.

```
python -I tools/mp/run_pair.py --host c5h-551-mpk --join c5h-551-mpk2 --build <0.1b8 installer> --map tiny \
    --turns 10 --script sanity --out <new folder> --owner <you> --ticket <t> --address <you>   # [--profile none] [--oracles all]
```

**New steps.** `statslog` (when an oracle needs the DLL's statistics, oracle 2): `SQLITE_LOGGING` set to 1 in the
installed Community Patch's `Database Changes/NewCustomModOptions.xml` (it is 0 on c5h-551-mpk, read-only check
2026-12-10), the file by hash, and an older `<user>/cache/stats.db` (+ `-journal`) backed up by hash and taken away
(rows would be appended to it; 4989's driver moved it aside for the same reason), all put back before the installer's
remove. `turns` with `--script sanity`: per turn and human an `act` chunk, 2 s, a `prep` chunk, then the end of turn.
`save`: the host's `UI.SaveGame` from a one-shot `Events.LocalMachineAppUpdate` handler (the main thread; the channel's
chunk runs elsewhere, 5125's `not_ui_thread`), the file must appear under `Saves`/`ModdedSaves` and hold still 2 s;
`ModdedSaves/multi` joined the folder snapshots, a save elsewhere is moved into `<out>/moved/<host>/save/` at once.
`verdict` after the teardown.

**The sanity turn** (`pair/sanity.lua`; every order the UI's own way, so it crosses the network: 5303 S8's `mp.lua`
orders are [L] in a two-human game, humanplay's chunk table names the UI file of each call):

| Chunk | What | Why |
|---|---|---|
| act | settler selected + `MISSION_FOUND` until a city stands; one unit (combat first) to a free neighbour plot (land, passable, no unit, no goody hut, no improvement, own or no owner, revealed, within 3 of the first city) by `MISSION_MOVE_TO`; `Network.SendResearch` when no research is set or a free tech waits; `Game.CityPushOrder` (Warrior, Scout, Worker, else the first trainable) for a city with an empty queue | the note's 5.5 content; a home-bound move keeps the unit away from huts and barbarians, whose popups would stop the script |
| prep | production for a city founded since; a blocking policy (branch first, then policy) by `Network.SendUpdatePolicies`; the city screen closed (`Events.SerialEventExitCityScreen`); every ready unit `MISSION_SKIP`; the blocker that remains | the forced end passes one awake unit only (`CvGame::updateMoves`, humanplay `SKIP_EXTRA` [L]); VP-EUI opens a new city's screen and holds the production blocker stale (0345, `proxy-design.md` 29) |
| state | at the last turn, read only | the checks over the whole game |

When an end of turn is sent again (still the old active turn after 60 s), `prep` runs first; a turn that is never
reached names each human's last blocker in the reason. A step answering `error ...`, a Lua error or no answer is exit
15 at once; at the end each human must have acted in every turn, sent one move per turn, have a city, have one moved
unit seen at its target, research and production seen set at least once (exit 15 otherwise).

**Oracle 1, `gamesigns` (exit 14)**, over the collected logs of every machine:

| Sign | Where, text | Confidence |
|---|---|---|
| out_of_sync | EXE `net_message_debug.log`: `City/Unit/Player/Plot out of sync.` | [C] section 3 of `sync-archives-multiplayer.md` |
| missing_object | same: `... which does not exist locally!` (sets the force-resync flag) | [C] same |
| vp_desync | EXE log and the server run's `Logs/net_message_debug.log`: `DESYNC_DETECTED` | [C] design note 5368 2.2 |
| chat | EXE log `NetChat : Player N said "<text>"`: any chat line in a game whose script sent none; labelled `desync warning` / `resync scheduled` when the text is VP's (`TXT_KEY_VP_MP_WARNING_DESYNC` / `..._RESYNC_SCHEDULED`, read from the instance's own `CoreNewChatMessageText.xml` at run time, never stored, D83) | [L] the form: S8's chat lines carry their text; [C] the keys |
| force_resync | EXE log `NetForceResync`; `vpproxy.log` `s_wantForceResync set`; a file `AutoSave_Resync*` among the moved saves | [L] 5125 |
| rng_check | EXE log `Net RECV (P) :NetRandomNumberGeneratorSyncCheck(Player=P, RandomNumberGenerator(seed=S)`: within a machine the k-th checks of all players carry one seed, and every machine saw the same per player | [L] the form |
| other | any other line with `out of sync`, `desync` (any case) or `OOS` in the EXE log, `Lua.log` or the server's net log, minus BENIGN | [I] a net for wordings not seen yet |

It fails when it cannot look: no EXE `net_message_debug.log` on a machine, a log without any `Net RECV` line, or ended
turns without any random-number check line. Checked offline on recorded logs (2026-12-10) `[C]`: clean on 5429 jobs 3
and 4 (`C:/c5-64bit-work/5429/job3`, `job4`, 1 check per player) and on 5303 S8 (`C:/c5-64bit-work/5300/w2b`, 3 checks
per player) with its 2 chat lines counted as sent; with none counted, S8 gives 4 chat signs. Facts from those logs:
every clean EXE network log holds `DBG: Basic MP desync detection enabled` (the one BENIGN line); the seed of S8's
three checks was 24319991 on both machines at every turn, job 3's 13354495 and job 4's 14250019: it differs between
games but did not change between turns of one game, so whether it is the generator's live state is open [I], and with
it how much the check proves. The server's run folder has its own `Logs/net_message_debug.log` (0 bytes in job 3) and
`Logs/randcalls.csv` (job 3: 90 lines on the host, 92 on the joiner; a candidate for T4's digest, not read here).

**Oracle 2, `statsdb` (exit 16)**: `tools/d10/statscmp.py` `compare()` of the host's stats.db with each joiner's
(statscmp's skips only: `Mem*`, `run_dictionary`, `sqlite_*`, `RunId`, `uuid_dictionary.uuid_hex`), with
`--expect-turns 0 T-1` for a game that reached turn T >= 2 (rows for every turn 1..T-1 in every per-turn table;
which turn number the last row carries is [I], and T-1 holds either way). The database is looked for in the collected
server run folder (`VP64-run/<run>/cache/stats.db`) and as the user cache's copy (`<user>/cache/stats.db`, collected
only when written after the launch); exactly one per machine, else it fails. `MASKED` (table -> reason) is empty:
tables that differ legitimately between host and joiner are added only with the lead's approval and a line here.
**Whether both machines of a network game write equal rows is not known yet [I]**: the first live run answers it.

**Plug-in points.** An oracle is a module in `tools/mp/oracles/` with `NAME`, `ORDER`, `EXIT` (14 and 16 to 29;
15 is the script's), `NEEDS_STATS` and `check(run: RunView) -> verdict`; `discover()` finds it, `--oracles` selects
(`all`, `none`, names); one that raises or returns nothing fails. `--profile NAME` loads
`tools/netshape/pairglue.py` (contract in `pair/profile.py`: `API = 1`, `check(profile)` in preflight, `start(ctx)`
after the network step with `ctx.backup(inst).save(rel)` before every file it changes, `handle.stop()` in the
teardown); until 5428 adds the file, any profile but `none` is refused with exit 2.

**The verdict** (`pair.json` `verdict`): `result` PASS exactly when the exit code is 0; `conditions` (game part,
turn reached, no box, clean exits = every exit by `UI.ExitGame`, servers passed = each collected `server.log`'s last
`result:` is `passed` [L: job 3's server.log, 5125's runs], restored, script, one per oracle), each oracle's verdict,
the reasons. Exit order: the game part's code, 12, 17 (not a clean end), the first failing oracle in ORDER.

**Not verified [I] until the live runs (they wait for the hold to lift):** the sanity chunks in a real game (API names
such as `IsGoody`, `CanMoveOrAttackInto`, `GetNumFreeTechs`, the policy and production picks, whether 2 s is enough
for the founding to come back, popups this script does not close); where the host's `UI.SaveGame` writes in a network
game; where the product writes stats.db and whether `SQLITE_LOGGING` in the modpack's XML reaches the server's DLL;
equal rows on both machines (the ticket's [L] finding); the wall time of `--turns 10 --script sanity`; N = 4.

## 13. Ticket 5545: moving the test instances to this method (2026-12-13)

Written 2026-12-13 06:1x-06:4x EST by impl-5545 (account A, branch `task-5545-instances-0934`). **Offline only**: no
game, no test machine, no Steam client touched. The plan went to the MC first (#42669) and the MC answered (#42670).

### 13.1 Where things stand

- **Every test instance still runs on its own test `steam_api.dll`** as of 2026-12-13: all testbed copies (11.2) and
  every workstation `c5h-*` instance. Nothing was converted by this ticket so far. *(Corrected 2026-12-13 15:1x,
  live part: tb2-551 on oldpc was converted for J1 14:45-15:03 and set back; still true of every copy at the hand-back,
  13.7.)*
- **oldpc's Steam client** *(corrected 2026-12-13 15:1x)*: the owner signed oldpc in to the second account at about
  14:1x the same day (D404 done; J0 14:31: `steam.exe` in session 1, signed in yes `[L]`, 13.6). *Replaced: "oldpc has
  no Steam client running ... the D404 sign-in has not happened yet" (the MC's check at 06:2x, #42670).*
- **The laptop's Steam client runs, signed in to the owner's account** (MC-B #42061, 2026-12-12: `steam.exe` and
  `steamwebhelper.exe` among the foreign processes of the laptop's timing jobs) `[L]`.
- **The workstation has no route** under D334 (Valve's file never on the workstation; `instance.py` refuses it). Its
  7 game places (D354) carry the `hi_journey` release stage (D162), RULE A, game SLOTs and `run_pair`. The choice is
  the owner's and outside this ticket (MC #42670 D): (a) game clients only on oldpc and the laptop (about 2 game places
  instead of 7; the laptop allows one game job, ticket 5411); (b) copies on the owner's workstation Steam client (4.3;
  the owner's client would show Civ V as running while tests run [I]); (c) a second Windows user with another Steam
  account on the workstation (4.4; admin rights and a licence). **Until the owner decides, 0937 may say only "not used
  for the D162 journeys and the multiplayer tests"** (MC #42670), never "no longer used".

### 13.2 Rulings for this ticket (MC #42670, 2026-12-13)

- Instances that move: **oldpc `tb2-551`** (the D162 journey), each converted by `provision.py set-steam NAME --api
  valve` for the length of a granted job and set back at the end of every grant (the reverse is byte-identical by hash,
  9.3 and 9.4). Every other copy is untouched.
- **Corrected 2026-12-13 06:3x (impl-5545, after the MC's answer):** the multiplayer smoke cannot use `tb1-551` and
  `tb2-551`: they are profile `mods551`, the mods form (`commission.py` 5384), and the game turns mods off in network
  games, which is why every multiplayer instance is a modpack copy (`c5h-551-mpk`; `run_pair.py` refuses any other).
  No testbed host holds a modpack copy today. The smoke needs **two new copies, `tb1-551mpk` (laptop, host) and
  `tb2-551mpk` (oldpc, joiner)**, of the new testbed profile `modpack551` (13.4), each about 8.5 GB (laptop C: 241.8 GB
  free, oldpc E: 104 GB free on 2026-12-08, 11.2). *Replaced: "laptop `tb1-551` (the multiplayer host)", plan #42669.*
- The D162 journey runs on the **product route**, with 0.1b8h1 for VP 5.5.1 laid by its own installer
  (`VP64-Patch-0.1b8h1-for-VP5.5.1.exe`, SHA-256 `79552f28...1150`), not by the stock route of 9.4.
- **Copies of build 26577625 on a test machine need the owner's word** (D200/D218): if J1 fails on CEG with the
  second account's client, stop and post; no agent provisions that build there.
- Every laptop or oldpc job needs MC-B's per-job grant on desk 0136; the laptop's multiplayer side only in a window
  without OWNER PLAYS.

### 13.3 Facts and risks the live part must settle `[I]` unless marked

| # | What | Why it matters | How it is checked |
|---|---|---|---|
| 1 | One account on two computers (D333 item 5, never tested, L5) | the laptop's copies on Valve's file sign in as the owner; when the owner plays on the workstation at the same moment, Steam may end one of the two sessions | laptop multiplayer jobs only outside OWNER PLAYS; any Steam dialog seen is reported |
| 2 | oldpc's own 4390913 EXE got its CEG data for the owner's account (11.3) | a client signed in to the **second** account may refuse the CEG handshake | J1: one launch to the main menu; on a failure, stop and post (13.2) |
| 3 | Steam's INTERNET lobby search is worldwide: the host's `net_connection_debug.log` shows `RequestLobbies` with filters `assets_hash`, `game_version` and `Distance filter = 3` `[L, 5429 job 3, 2026-12-10]` | other players' games of the same version and assets would be listed beside ours | the joiner keeps only the row with the run's own game name (13.4) |
| 4 | The host's game is public while it waits for the joiner | a stranger with the same version and assets could join | the run then fails on its checks (its own joiner never reaches the staging room or the turn differs); the name is new per game |
| 5 | Real Steam persona names land in the collected network logs (`net_connection_debug.log` names every peer, as `Connection request received from (<persona> [id])`) `[C, the log form, 5429 job 3]` | privacy | the jobs' output folders and `pair` folders are never committed; research cites only the line forms |
| 6 | The host sees the joiner leave as `Connection closed with (<peer>)` `[L, 5429 job 3 host log, 2026-12-10]` | the host's run waits for it before its own exit | `peer_exit` step |
| 7 | numpy in oldpc's runner Python 3.8 | the HI tools' front-end judge needs it (9.4: the laptop's runner had none) | J0's `python` record; if absent, a numpy wheel for 3.8 needs the owner's yes to download (as 9033's wheels had), then a `bases.json` item for oldpc |
| 8 | oldpc's display scale and the client size of a 1920 x 1080 window on its 1920 x 1080 screen | the front-end references exist for 1914 x 1051 and 2554 x 1411 only (`F:/c5-64bit-work/0392/hi/frontend-refs/`) | J0's `display` record; the journey's own client record |

### 13.4 Tooling (offline, 2026-12-13) `[C, unit tests]`

- **`tools/mp/run_pair.py` on Valve's file**: each instance's `steam_api` is read from `instance.json`
  (`Instance.steam_api`, through `Harness.steam_api`); mixed instances are refused (exit 2); on Valve's file the
  `network` step lays nothing (those copies have none of the copies' own network files), and `--fail-join` and
  `--profile` are refused, because both work on those files.
- **`--role host|join`**: one machine's side of a game between two machines, one testbed job per machine.
  - host: `--host H --game-name N [--peers 1]`; steps: gamename, launch, menus, host (witness: `I am also the host` and
    `vp64 run_pair: game name N` in Lua.log), peers (the joiner's `Connection request received from` in the host's own
    log, up to `peer` = 1800 s), start (Fill with AI, Ready), turns, peer_exit (`Connection closed with`, up to
    `peer_exit` = 600 s; not seen = verdict condition `peers_left` false, exit 17), exit;
  - join: `--join J --game-name N`; steps: gamename, launch, menus, join (MULTIPLAYER, STANDARD, INTERNET, then Refresh
    every `listing` = 20 s until Lua.log says `vp64 run_pair: listing N 1 of <all>`, up to `peer`; the first row, Join
    Game; witness: the joiner's own `Checking Steam lobby migration` without `I am also the host`; Ready), start (the
    host starts the game), turns, exit.
  - Only the `gamesigns` oracle (the others compare the two machines' files); `--script sanity` plays on both sides,
    the host saves.
- **`tools/mp/pair/lobbyname.py`**: the host's copy of `MPGameSetupScreen.lua` hosts the game under N (one statement
  after the line that reads the name box); the joiner's copy of `Lobby.lua` keeps only the rows named N before the list
  is sorted and drawn, and prints the count. The file is the highest-priority one of its name in the HI tools' search
  order (`uimap.xml_sources`) and must lie inside the instance; on the VP 5.5.1 modpack copies both are the base UI's
  (`install/Assets/UI/FrontEnd/Multiplayer/...`; checked on `c5h-551-mpk` 2026-12-13); changed by hash, put back by hash.
  Rows are never picked by a Steam persona name (no agent reads Steam names, D404).
- **`server/evidence/5545/job5545.py`** (testbed job; Python 3.8+): `records` (job0934's records plus "signed in" as
  yes/no only, never the account id; display DPI and size; the runner Python and numpy; each copy's `steam_api`),
  `journey` (job0934's journey on the product route: VP's release DLL by `set-dll`, `VP64Options.ini` aside by hash, the
  installer by `run_installer.py` with explicit folders and `--procroot`, then the replay, then the installer's remove and
  `set-dll --previous` before job0934's verify; exit 8 when the product could not be laid), `mp` (`run_pair.py --role`
  with the job's own pool and instance roots; exit 3 without `steam.exe` in the session or off Valve's file).
- **`tools/testbed/commission.py` profile `modpack551`** and `bases.json` item `vpmodpack551` (the 5.5.1 modpack, its
  manifest pinned as in `provision.py`, about 283 MB): `create-instances --profile modpack551 --names tbN-551mpk` runs
  `provision.py create --profile modpack551 --vp-tree <vp551 tree> --dll <vp551-ia> --modpack-src <the item>` on the
  host; test `test_modpack551_copies_and_item_vpmodpack551`.
- **`server/evidence/5545/submit5545.sh`**: the exact `tb.py` submits of J0-J4 (runbook 3.20g); it checks the
  installer's and Valve's file's hashes before shipping them.
- Tests: `tools/mp/tests` 165 passed (16 new in `test_run_pair_roles.py`, 4 of them shown to fail with the new checks
  removed); `server/evidence/5545/test_job5545.py` 11, `tools/testbed/tests/test_commission.py` 26 and `server/evidence/0934/test_job0934.py` 7 passed (2026-12-13).

### 13.5 The live part (J0-J4; waits for the owner's sign-in on oldpc, then MC-B's grants)

| Step | Machine | Command (`submit5545.sh`) | Pass |
|---|---|---|---|
| J0 | oldpc, laptop | `j0`, `hashlist` | records written; nothing changed |
| J1 | oldpc | `convert`, `smoke` | one PID to the main menu, `Local\Civ5App_tb2-551` only, `steamclient.dll` loaded; Steam build fields and EXE hashes unchanged |
| J2 | oldpc | `journey` | `release-basic` 5.5.1 passes whole on the product route; restored by hash |
| J3a | laptop, oldpc | `commission.py --host H ship-bases --only vpmodpack551`, `create-instances --profile modpack551 --names tbN-551mpk`, then `convert` on each | the copies verify; on Valve's file |
| J3 | laptop + oldpc | `mp-host` (laptop `tb1-551mpk`, first), `mp-join` (oldpc `tb2-551mpk`), one `GAME` | both `pair.json` verdict PASS: one game, turn 1 on both, both ended by `UI.ExitGame`, the host saw the joiner leave |
| J4 | both | `back`, `hashlist` | `set-steam` back byte-identical; the hash lists equal J0's but run outputs (9.4's trap: the journey's autosave, removed by job0934 `autosaves-back`) |

Then the MC confirms the method in use for the D162 journeys and the multiplayer tests, which unblocks 0937 within
13.1's limit. Live results in 13.6 (2026-12-13): J0, J3a and J1 done (13.3 items 2, 7 and 8 settled); J2 and J3 not
run, blocked on oldpc's free commit (13.7). Not verified: 13.3 items 1, 3-6, J2, J3.

### 13.6 The live part as run (impl-5545, branch `task-5545-live`, 2026-12-13 from 14:30 EST)

Grants: MC-B #42763 (TB_GRANT 5545-O1 oldpc 14:30-16:30, 5545-L1 laptop 14:30-16:00; functional only). Job outputs in
`C:/c5-64bit-work/5545/live/<job>/` (not committed: they hold network logs and host paths).

**J0 records** (`submit5545.sh j0`, read only) `[L, 2026-12-13 14:31-14:33 EST]`:

| | oldpc (job 20261213-143016-7f3f) | laptop (job 20261213-143138-2638) |
|---|---|---|
| `steam.exe` in the job's session | yes (session 1) | yes (session 4) |
| a Steam account signed in (ActiveUser non-zero; no id read) | **yes**: the owner's D404 sign-in holds | yes |
| app manifest | buildid 4390913, StateFlags 6, TargetBuildID 26577625 (the update is pending, nobody pressed it) | the same |
| userdata `*/8930` | under one account folder, named by position only (`acct2`): 5 cloud saves + `remotecache.vdf` | under `acct0`, the same 5 saves |
| Steam install `steam_api.dll` | `a29eee16...` 18,752,936 B, not Valve's (11.2, unchanged) | `b0fd893e...` Valve's |
| display | 96 DPI (100 %), 1920 x 1080 | 240 DPI (250 %), 3840 x 2160 |
| runner Python | 3.8.5 (anaconda), **numpy 1.24.3 present**: no wheel download needed (13.3 item 7 settled) | 3.12.10, no numpy (as 9.4) |
| `tb2-551` / `tb1-551` | on the copies' own test file (`gbe` in `instance.json`) | the same |

13.3 item 8: oldpc runs at 100 % on a 1920 x 1080 screen, so the 1914 x 1051 front-end references fit a 1920 x 1080
window there if the client area comes out 1914 x 1051 (the journey's own client record says).

**J3a, the two modpack copies** `[L, 2026-12-13]`: `commission.py --host H ship-bases --only vpmodpack551` (2748 files,
283.5 MB, 38 s to oldpc; rc 0 on both) and `create-instances --profile modpack551 --names tb2-551mpk` (oldpc
14:38-14:41) / `tb1-551mpk` (laptop 14:40-14:43): created, sealed, and each host's own DX11 EXE set by `set-exe`
(oldpc `d2ccb491...`, laptop `ba0c491b...`) as on every copy there; about 3 min each. Both copies are on their own test
file; their hash lists (jobs `20261213-144116-8705`, `-144339-bafa`) are J4's baseline.

**J1 on oldpc**: `convert tb2-551` (job `20261213-144505-be10`) rc 0, Valve's `b0fd893e...` in place and verified. The
`smoke` (job `20261213-144639-ba99`) **never launched**: the harness's launch gate refused, "free commit 5.4 GB (floor
6 GB)" (rc 2; no process; appmanifest and DX11 hash unchanged before and after). A read-only probe
(`server/evidence/5545/memprobe.py`, job `20261213-144935-9772`, 14:50) `[L]`: commit limit 20.44 GB, **free commit
5.24 GB**, physical 15.9 GB with 6.9 GB available; summed private bytes per image: mysqld.exe 2428 MB (a service),
explorer.exe 1650 MB (one process), svchost 911 MB, **the Steam client about 1.03 GB** (steamwebhelper.exe 805 MB in
three or more processes, steam.exe 226 MB), MsMpEng 398 MB, the rest under 360 MB each. Reading `[I]`: the second
account's Steam client, new since the last game jobs there (11-12 to 12-12 ran headed games), alone takes oldpc under
the 6 GB game floor; without it free commit would be about 6.3 GB. So **a Steam client on oldpc costs about 1 GB of
commit, and oldpc (16 GB, commit limit 20.4 GB) then needs either a smaller footprint elsewhere or a decision on the
floor before any game runs there** (taken to the MC through MC-B, #42825). Compare quiet-testbed.md 32 (2026-11-24: the
runner's own 3.2 GB leak, the same refusal).

**J1 smoke with the MC's one-off floor override** (MC #42834, J1 only; whole games keep the floor) `[L, job
20261213-145323-918c, 14:54-14:55 EST]`: **PASS**. One launch (8.9 s), PID 17136 at launch and after the 30 s dwell,
`Local\Civ5App_tb2-551` present and the shared `Local\Civ5App` absent, `steamclient.dll`, `GameOverlayRenderer.dll` and
the copy's Valve `steam_api.dll` loaded, the main menu reached (`Restoring MainMenu UI` in Lua.log), no box, the
harness's stop at the front end; app manifest and DX11 hash unchanged. **13.3 item 2 settled: oldpc's 4390913 EXE runs
to the front end with a client signed in to the second account** (CEG answered by that client) `[L]`; an in-game load
was not tried (J2). The game held 677 MB private after 30 s at the menu.
tb2-551's hash list after the smoke (job `20261213-145649-aa87`) against J0: only set-steam's own moves and the
launch's run outputs (`Logs\`, cache databases, `run\`, the three `install\*.lnk`, two `ModUserData\*.db`) and
`GraphicsSettingsDX11.ini`, which the game rewrote; compare script `server/evidence/5545/cmp_hashlists.py`.

**J4 for tb2-551** (MC #42873: back now, hand back with J2/J3 open) `[L, oldpc, 15:02-15:09 EST]`: `submit5545.sh back
tb2-551` (job `20261213-150223-3a79`) rc 0: set-steam back and `verify --full` both 0; `instance.json`,
`install.manifest.tsv` and `install\steam_api.dll` equal J0's hashes. **Trap:** the game rewrites the copy's
`GraphicsSettingsDX11.ini` at a front-end launch (same 3845 B, another hash), and neither set-steam back nor `verify
--full` restores it (the file is not sealed), and job0934's `clients` phase does not back it up. Restored to J0's hash
from the sibling copy that holds the identical file (`tb2-551mpk`, made today) with
`server/evidence/5545/restore_file.py` (job `-150644-0997`; it refuses unless both hashes match). Final hash list
(job `-150803-99d7`) against J0: 0 removed, 1 changed (`run\verify-cache.json`), 44 added, all run outputs (`Logs\`,
cache databases, `run\` logs, the three `install\*.lnk`, two `ModUserData\*.db` of EUI). A later smoke should back the
three settings files up by hash first (as the journey does).

### 13.7 State at the hand-back of the live part (2026-12-13 15:1x EST)

- **On the new method, verified live:** a test copy on Valve's `steam_api.dll` on oldpc runs to the front end next to
  the second account's Steam client (J1). Not verified: a whole game there.
- **Blocked, the owner's step:** J2 (the D162 journey on tb2-551, product route) and J3 (the MP smoke, oldpc joins) both
  need a whole game on oldpc, and the harness's 6 GB game floor refuses it at 5.24 GB free commit (13.6). The MC asked
  the owner (15:1x) for a restart of explorer.exe or of oldpc; then J2 and J3 run under new MC-B grants with
  `submit5545.sh` as in 13.5 (tb2-551 converted again first; tb1-551mpk and tb2-551mpk converted before J3).
- **In place:** `tb2-551mpk` (oldpc) and `tb1-551mpk` (laptop), profile modpack551, sealed, on their own test file,
  hash lists taken. tb2-551 back to its J0 state but for run outputs. Nothing of the Steam installs or clients touched.
- 0937 still says only "not used for the D162 journeys and the multiplayer tests" (13.1), and not even that is shown
  live yet: the method has passed a front-end launch only.

### 13.8 Round 2: J2 and J3 (impl-5545, branch `task-5545-live2`, 2026-12-13 from 18:00 EST)

After the owner's reboot of oldpc (boot 17:42 EST, second account signed in again; quiet-testbed.md 44 resolved).
Grant MC-B #43020 (TB_GRANT 5545-O3, oldpc 18:00-20:15: memprobe, convert tb2-551, J2, J4 of tb2-551, convert
tb2-551mpk). Job outputs in `C:/c5-64bit-work/5545/live2/<job>/` (not committed).

- **memprobe** (job `20261213-175951-06fd`, 18:00 EST) `[L]`: free commit **9.0 GB**, commit limit 18.29 GB (20.44 GB
  before the reboot: the page file is smaller now), physical available 10.0 of 15.9 GB; the Steam client about 1.0 GB
  (steamwebhelper 842 MB summed, steam.exe 182 MB), explorer.exe 208 MB, mysqld.exe 2428 MB. The 6 GB floor holds.
- **convert tb2-551** (job `20261213-180140-f729`, 18:01-18:02) rc 0: set-steam valve and verify both 0.
- **J2, first run** (job `20261213-180255-d6fc`, 18:03-18:07) `[L]`: **exit 4, everything restored** (installer remove
  0, `set-dll --previous` 0, VP64Options.ini by hash, the settings files by hash, frontend restore, `verify` 0; no box,
  no crash). The product laid (proxy `0ca92294...`, compositor `914474cc...`, server `6dd6db1d...`; VP's release DLL
  `68737006...`), launch 7.4 s (free commit 8.4 GB at the gate), mod activation 18:04:42, job0934's signal "activation
  done" 18:05:13, the replay from 18:05:30: **step 1 (`front_end single_player`) ran out after 30 s**, every poll
  "unknown"; the replay's first and last pictures both show **"Configuring Game Data... Please Wait."** over the main
  menu; the Lua channel silent (it serves InGame only). The run folder's logs (read-only copy, job
  `20261213-181004-2419`, `server/evidence/5545/collect_vp64logs.py`): the server's database checks IDENTICAL after each
  step, its Lua registered, then idle with no error until the harness's stop ended the EXE (exit 15, not a crash
  code; server result "the engine is gone", as at every stop). The one sign of trouble is the proxy's title keeper
  (`proxy_pack.cpp`: `SendMessageTimeoutW(WM_SETTEXT, SMTO_ABORTIFHUNG, 250 ms)` once a second): **no answer from the
  game window in 120 s** (error 1460), where on the workstation it gets one 24-60 s after the proxy's start (c5h-551-b,
  four runs 2026-12-11 and 12-13: "set the prefix on the game window ... (24.0 to 59.2 s after the keeper's start)").
  Reading `[I]`: the EXE's UI thread was still busy behind "Configuring Game Data" (1-2 min on the product route,
  installer-notes.md 11) when job0934's activation signal (Lua.log's "activation" line and 10 s of cache quiet) let the
  replay start; oldpc is slower than the workstation. **Fix** (`job5545.py`, commit `1c6d962dc`): before the first
  replay step the job waits until the game window (class `WinClass_FXS` of the game's PID) answers `WM_NULL`
  (`SendMessageTimeoutW`, `SMTO_ABORTIFHUNG`, 1 s) three times in a row, at most `--ui-ready-s` (300) s, then 10 s; the
  record is `ui_ready` in `job5545.json`. Not answering in 300 s would mean a hang.
- **J2, the retry with the UI-ready wait: PASS** (job `20261213-181421-2706`, 18:14-18:26 EST, MC-B #43039 allowed
  one retry) `[L]`: the D162 journey `release-basic` 5.5.1 on the **product route** (0.1b8h1 laid by its own installer
  `79552f28...`, VP's release DLL `68737006...`) on `tb2-551` on **Valve's `steam_api.dll` next to the second account's
  Steam client**: **64 of 64 steps, checkpoints founded, research, turn5, turn10, loaded and menu all ok**, replay
  556 s (wall 571 s), client 1914 x 1051 = the recording's, the journey's own exit ended the game (0.3 s), one PID
  (13296) from launch to exit, `Local\Civ5App_tb2-551` only, Steam's `steamclient.dll` and `GameOverlayRenderer.dll` and
  the copy's own `steam_api.dll` loaded. Launch 7.1 s, mod activation to "done" 81.8 s; the game window answered the
  UI-ready wait 4.1 s after it began (3 polls). Then the installer's remove 0, `set-dll --previous` 0 (the CP DLL back
  to `5b131612...`), VP64Options.ini absent as before, the settings files restored by hash (UserSettings.ini and
  GraphicsSettingsDX11.ini had changed), the two saves the journey made removed, `verify` 0; the app manifest (buildid
  4390913, StateFlags 6, TargetBuildID 26577625) and the DX11 EXE hash `d2ccb491...` unchanged before and after.
  **13.5's J2 is passed: the D162 journey runs whole on the new method on oldpc.** Whether the first run's stall was
  the early start alone is not proven (`[I]`): this time the activation took longer and the window answered at once.
- **J4 for tb2-551 after J2** `[L, 18:40-18:49 EST]`: `submit5545.sh back` (job `20261213-184009-fe6c`) rc 0, but
  **set-steam reported `instance.json` not byte-identical** (`install.manifest.tsv` was): the journey's `set-dll --dll`
  and `set-dll --previous` put the CP DLL back by hash but write their history into `instance.json` (`dll` block,
  `provision.py` set_dll), so set-steam kept its `gbe-off\*.pre` copies. **Trap and remedy:** `instance.json` restored
  from `gbe-off\instance.json.pre` (= J0's `6404029d...`, 8179 B) by `restore_file.py --src tb2-551 --src-rel
  gbe-off/instance.json.pre --drop-pre` (job `-184657-2ac6`; the .pre pair is dropped only when both equal the live
  files, set-steam's own rule); the journey's game left **20 autosaves** (`ModdedSaves\single\auto\AutoSave_000N` and
  `AutoSave_Post_000N`, turns 0-9) removed by `job0934.py --phase autosaves-back --from-job 20261213-143411-ae60`
  (job `-184804-9531`, verify 0). Final list against J0 (job `-143411-ae60`): 0 removed, 1 changed
  (`run\verify-cache.json`), 104 added, all run outputs (`Logs\` incl. `Logs\VP64\run\`, the cache databases,
  `ModUserData\*.db`, the three `install\*.lnk`, `install\crashlogs\instruments.log`, `run\` files incl. set-dll's
  kept `run\dll-original\`); `instance.json`, `install.manifest.tsv`, `install\steam_api.dll` and the three settings
  files equal J0.
- **convert tb2-551mpk** for J3 (job `20261213-185017-de79`) rc 0; it stays on Valve's file until J3's J4.
- **Before J3, two tooling changes** `[C, unit tests 2026-12-13]`: (1) **run_pair on a scaled monitor** (commit
  `dd155a197`): the laptop runs at 250 % and the EXE is DPI-unaware, so its UI is 1530 x 835 in a 3825 x 2087 physical
  client (9.4), but `pair/controls.point` placed the controls' UI-px offsets straight into the physical client (the
  harness is per-monitor aware: `cli.py status` gives physical px and `cli.py click` takes them): every press on the
  laptop would have missed (a centre offset of -86 UI px is -215 physical px). Now `Harness.ui_scale` reads the game
  window's DPI awareness (`GetWindowDpiAwarenessContext`; unaware = 0) and the monitor's effective DPI
  (`GetDpiForMonitor`, asked per-monitor aware on the thread), `flow.press` passes the UI size (client / scale) to
  `controls.resolve`, which maps by `uimap.ui_to_client` and records `ui` in pair.json's `controls`; 1.0 (no change)
  on oldpc and the workstation (100 %) or when unreadable. Tests: `tools/mp/tests` 169 (3 new). Not verified live
  before J3. (2) **`server/evidence/5545/autosaves_back.py`**: job0934's `autosaves-back` looks only in
  `ModdedSaves\single\auto`, but a network game of a modpack copy autosaves to `Saves\multi\auto` (`pair/flow.py`);
  the new job removes `AutoSave_*`/`0ldAutoSave_*` absent from J0's list under `{Saves,ModdedSaves}\{single,multi}\auto`,
  then verify and a job0934-form hash list. The lobby name is a neutral generated one (MC-B #43108: no project, owner
  or ticket name; `v5545-...` of the runbook is not used).
- **J3 not run** (MC-B #43108/#43172/#43225: 5545-L2 laptop + 5545-O4 oldpc, 20:48-21:50 EST) `[L]`: first an OWNER
  PLAYS hold 19:20-19:41 (MC #43127/#43170: no laptop game while the owner plays, the laptop's Steam is his account),
  then w10's 5555-L1 ran to 20:25 (its GRANT END was posted on the 5555 thread, not on 0136: 23 min lost waiting). The
  oldpc memprobe before the join (job `20261213-205017-05e6`, 20:50) read **free commit 5.87 GB, under the 6 GB game
  floor** (commit limit 18.29 GB, physical available 6.83 GB), against 9.0 GB at 18:00, with the processes' private
  bytes about the same (6.5 GB summed vs 6.3: mysqld 2428 MB, steamwebhelper 1027 MB, explorer 196 MB). So about 3 GB
  of commit was held outside any process's private bytes after J2's game (ended 18:26) and the jobs since `[I]`: kernel
  pool or pagefile-backed sections, which memprobe.py does not read. MC-B's terms: no override, so no J3. Both modpack
  copies back: `tb2-551mpk` set back (job `-205240-2a08`, set-steam byte-identical, verify 0; hash list `-205527-f039`
  = J0 `-144116-8705` but `run\steam-api-history.jsonl` and `run\verify-cache.json`); `tb1-551mpk` was never converted
  (hash list `-205837-a0d7` = J0 `-144339-bafa` exactly).
- **Trap (testbed submit):** a `tb.py submit` cut by a local `timeout` during its upload (the laptop's link through
  ProxyJump oldpc is slow: Valve's 0.3 MB file plus the checkout took over 100 s) leaves `incoming/<id>/` on the host:
  `tb.py status` lists it as `submitting`, `tb.py cancel` answers "no such job", and it **counts against the laptop's
  `max_game_jobs` = 1 until its 15-min stall** (`hostsubmit.py` STALL_S), so every game submit there is refused
  (exit 5). Remedy: never wrap a submit in `timeout`; if it happened, `hostsubmit.py release ROOT ID` through
  `tbclient.host_submit(cfg, tr, "release", cfg["root"], ID)` removes the folder (done 2026-12-13 21:0x: ok, removed).

### 13.9 State at the round-2 hand-back (2026-12-13 21:1x EST)

- **Verified live on the new method (oldpc, second Steam account):** a front-end launch (J1) and **a whole D162 journey
  on the product route (J2: release-basic 5.5.1, 64/64 steps)**, with the copy put back by hash.
- **Open: J3** (the two-machine multiplayer smoke, laptop hosts `tb1-551mpk`, oldpc joins `tb2-551mpk`). Needs: oldpc
  at 6 GB free commit or more (a reboot of oldpc restored 9.56 GB at 17:42; the commit drifted down 3 GB in three hours
  of jobs), no OWNER PLAYS, and MC-B's grants. Its tooling is ready and unit-tested (run_pair's scaled-UI placement for
  the laptop at 250 % is NOT verified live; it is the first thing J3 will show in pair.json's `controls`).
- Both modpack copies on their own test file, by hash; tb2-551 back by hash; nothing of any Steam install or client
  touched. 0937 may now say the test copies are "not used for the D162 journeys" on oldpc as shown; the multiplayer
  half waits for J3.
